"""Step 2b of the Kumaon map build: re-lay steep or deeply cut roads along the compressed contours.

Squeezing a real road 1:19 shrinks its contour-hugging curves to a few metres; smoothing them back to drivable radii
pushes the road into the hillside (deep cuts) or over gullies (high fills). Here each such road is routed again on the
game terrain with A* over (cell, heading) states inside a corridor around the real alignment:
  - steps of ~4 m, heading changes <= 22.5 deg per step  -> curve radius >= ~11 m; hairpins appear by themselves
    where the slope needs them (IRC:52 apex rules are applied by the road mesh later),
  - a step whose terrain grade exceeds the road's limit is refused; grades above the comfortable value cost more,
  - leaving the corridor costs more with distance, so the road keeps to the real valley / spur,
  - cells that another road already occupies are closed (except within 18 m of the road's own ends): a re-laid road never
    lands on top of its neighbours.
Roads that already fit (small cut/fill, grade feasible) keep their shape. Runs in parallel (one process per core) with a time
budget; the worst roads (class, then cut / fill) go first. A last pass checks every road against the final alignments of the
higher-priority roads and puts back the original line (or drops the road) where a re-laid line ended up overlapping.
Run after build_roads.py / Tools/roads/network.py, before finalize_roads.py and carve.py.
Usage: python -I route_roads.py [--workers N] [--budget-min M] [--limit N]
"""
import collections, heapq, json, math, os, sys, time
import multiprocessing as mp
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', 'roads'))
import geo, mapspec as ms
from roadspec import CLASSES
from build_roads import Terrain, fit_profile, resample, chaikin, STEP_M

OUT = os.path.join(geo.ROOT, 'Data', 'Generated')
CELL = 4.0                    # game metres
NDIR = 16
MAX_GRADE = {c: s['grade'] for c, s in CLASSES.items()}
CORRIDOR = {0: 120.0, 1: 150.0, 2: 150.0, 3: 110.0, 4: 90.0, 5: 80.0}     # game metres either side of the real alignment
COMFORT = {0: 0.07, 1: 0.08, 2: 0.09, 3: 0.10, 4: 0.12, 5: 0.14}          # grade above this costs extra (IRC normal 5-6 %, exceptional 7-8 %)
NEEDS_ROUTE_CUT = 8.0         # re-route a road whose fitted profile needs more than this cut or fill (m)
MIN_ROUTE_PTS = 9             # roads shorter than 40 m cannot switch back: leave them
OCC_FILE = os.path.join(OUT, '_route_occupancy.npy')
OCC_CELL = 3.0



ROUTE_RMIN = {0: 12.0, 1: 11.0, 2: 10.0, 3: 9.0, 4: 8.0, 5: 8.0}      # a road with a curve tighter than this (m) is laid again with the router's own minimum radius (~10 m)


def min_radius(pts):
    """Tightest 3-point radius along a polyline (ignores the first / last point: pad ends)."""
    p = np.asarray(pts, np.float64)[:, :2]
    if len(p) < 5: return 1e9
    a, b, c = p[:-2], p[1:-1], p[2:]
    ab, bc, ac = b - a, c - b, c - a
    cross = np.abs(ab[:, 0] * bc[:, 1] - ab[:, 1] * bc[:, 0])
    den = np.hypot(*ab.T) * np.hypot(*bc.T) * np.hypot(*ac.T)
    R = 1.0 / np.maximum(2.0 * cross / np.maximum(den, 1e-9), 1e-4)
    return float(R[1:-1].min()) if len(R) > 2 else 1e9


def needs_route(r):
    if len(r['pts']) < MIN_ROUTE_PTS: return False
    p0, p1 = r['pts'][0], r['pts'][-1]
    if len(r['pts']) >= 12 and math.hypot(p1[0] - p0[0], p1[1] - p0[1]) > 15.0 and min_radius(r['pts']) < ROUTE_RMIN[r['cls']]:
        r['tight'] = True                                  # a hairpin the road is too wide for: lay it out again with a real radius
        return True
    return r.get('needs_switchbacks') or r['max_cut'] > NEEDS_ROUTE_CUT or r['max_fill'] > NEEDS_ROUTE_CUT


def route(terrain, pts, cls, rid=-1, owner=None):
    p = np.asarray(pts, np.float64)[:, :2]
    a, b = p[0], p[-1]
    pad = CORRIDOR[cls] + 20
    x0, y0 = p[:, 0].min() - pad, p[:, 1].min() - pad
    x1, y1 = p[:, 0].max() + pad, p[:, 1].max() + pad
    nx, ny = int((x1 - x0) / CELL) + 1, int((y1 - y0) / CELL) + 1
    if nx * ny > 2_000_000:
        return None, 'grid too big'
    gx = x0 + np.arange(nx) * CELL; gy = y0 + np.arange(ny) * CELL
    X, Y = np.meshgrid(gx, gy)
    Z = terrain.sample(X.ravel(), Y.ravel()).reshape(ny, nx)
    # the road may cut or fill a little: judge grades on the ground smoothed over ~12 m
    k = 1
    for _ in range(2):
        Zp = np.pad(Z, k, mode='edge')
        Z = (Zp[:-2, 1:-1] + Zp[2:, 1:-1] + Zp[1:-1, :-2] + Zp[1:-1, 2:] + 2 * Zp[1:-1, 1:-1]) / 6.0
    # distance to the real alignment (from the 5 m samples; chunked, small chunks when the grid is big)
    D = np.full((ny, nx), np.inf)
    chunk = 16 if nx * ny < 300_000 else 4
    for c0 in range(0, len(p), chunk):
        c = p[c0:c0 + chunk]
        d = np.min(np.hypot(X[..., None] - c[:, 0], Y[..., None] - c[:, 1]), axis=-1)
        D = np.minimum(D, d)
    inside = D <= CORRIDOR[cls]
    if owner is not None:
        # cells of other roads are closed, except near this road's own ends (that is where it joins them)
        oj = ((Y - ms.LS_CORNER) / OCC_CELL).astype(int); oi = ((X - ms.LS_CORNER) / OCC_CELL).astype(int)
        ok = (oi >= 0) & (oi < owner.shape[1]) & (oj >= 0) & (oj < owner.shape[0])
        own = np.full((ny, nx), -1, np.int32)
        own[ok] = owner[oj[ok], oi[ok]]
        foreign = (own >= 0) & (own != rid)
        near_end = (np.hypot(X - a[0], Y - a[1]) < 18.0) | (np.hypot(X - b[0], Y - b[1]) < 18.0)
        inside &= ~(foreign & ~near_end)
    gmax, gcom = MAX_GRADE[cls], COMFORT[cls]
    # each heading moves to the nearest grid neighbour pattern that approximates it (knight moves for the odd ones)
    moves = []
    for k in range(NDIR):
        ang = 2 * math.pi * k / NDIR
        best = None
        for di in range(-2, 3):
            for dj in range(-2, 3):
                if di == 0 and dj == 0: continue
                L = math.hypot(di, dj)
                if L > 2.3: continue
                err = abs(math.atan2(math.sin(math.atan2(dj, di) - ang), math.cos(math.atan2(dj, di) - ang)))
                if best is None or err < best[0] - 1e-9 or (abs(err - best[0]) < 1e-9 and L < best[3]):
                    best = (err, di, dj, L)
        moves.append((best[1], best[2], best[3] * CELL))
    si, sj = int(round((a[0] - x0) / CELL)), int(round((a[1] - y0) / CELL))
    ti, tj = int(round((b[0] - x0) / CELL)), int(round((b[1] - y0) / CELL))
    inside[max(0, sj - 1):sj + 2, max(0, si - 1):si + 2] = True       # the ends are always open
    inside[max(0, tj - 1):tj + 2, max(0, ti - 1):ti + 2] = True
    start_dir = int(round(math.atan2(p[min(3, len(p) - 1), 1] - a[1], p[min(3, len(p) - 1), 0] - a[0]) / (2 * math.pi / NDIR))) % NDIR
    INF = float('inf')
    best = {}
    prev = {}
    h0 = math.hypot(ti - si, tj - sj) * CELL
    heap = [(h0, 0.0, si, sj, start_dir)]
    best[(si, sj, start_dir)] = 0.0
    goal = None
    expanded = 0
    Zl = Z.tolist(); Dl = D.tolist(); insl = inside.tolist()
    while heap:
        f, g, i, j, k = heapq.heappop(heap)
        if g > best.get((i, j, k), INF) + 1e-9: continue
        expanded += 1
        if expanded > (2_500_000 if cls <= 2 else 900_000):
            return None, 'search limit'
        if abs(i - ti) <= 1 and abs(j - tj) <= 1:
            goal = (i, j, k); break
        zc = Zl[j][i]
        for dk in (-1, 0, 1):
            k2 = (k + dk) % NDIR
            di, dj, L = moves[k2]
            i2, j2 = i + di, j + dj
            if not (0 <= i2 < nx and 0 <= j2 < ny) or not insl[j2][i2]: continue
            gr = abs(Zl[j2][i2] - zc) / L
            if gr > 0.6: continue                     # a cliff: never
            # over the comfortable grade costs more; over the limit means cut/fill (the profile fit flattens it) and
            # costs a lot more, so it is used only where the corridor has no better line
            over = max(0.0, gr - gcom); hard = max(0.0, gr - gmax)
            cost = L * (1.0 + 4000.0 * over * over + 60.0 * hard + 0.35 * abs(dk) + 0.002 * Dl[j2][i2])
            g2 = g + cost
            key = (i2, j2, k2)
            if g2 < best.get(key, INF):
                best[key] = g2; prev[key] = (i, j, k)
                heapq.heappush(heap, (g2 + math.hypot(ti - i2, tj - j2) * CELL, g2, i2, j2, k2))
    if goal is None:
        return None, 'no path'
    path = []
    node = goal
    while node in prev:
        path.append((x0 + node[0] * CELL, y0 + node[1] * CELL)); node = prev[node]
    path.append((a[0], a[1])); path.reverse()
    path[-1] = (b[0], b[1])
    q = chaikin(np.array(path), 3)
    q, _ = resample(q, STEP_M)
    return q, 'ok'


_T = None
_OWN = None


def _work(job):
    global _T, _OWN
    if _T is None:
        _T = Terrain()
        if os.path.exists(OCC_FILE): _OWN = np.load(OCC_FILE, mmap_mode='r')
    idx, pts, cls = job
    try:
        q, why = route(_T, pts, cls, idx, _OWN)
        return idx, q, why
    except Exception as e:                                    # one bad road must not stop the run
        return idx, None, 'error ' + type(e).__name__


def build_occupancy(roads, order):
    """Owner raster (3 m cells) of the corridors of the roads as they are now; first painter wins."""
    from network import Occupancy, corridor_half
    occ = Occupancy()
    for rid in order:
        r = roads[rid]
        p = np.asarray(r['pts'])
        d = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(p[:, :2], axis=0).T))])
        n = max(2, int(d[-1] / 2.5) + 1)
        q = np.stack([np.interp(np.linspace(0, d[-1], n), d, p[:, 0]), np.interp(np.linspace(0, d[-1], n), d, p[:, 1])], 1)
        occ.paint(q, corridor_half(r), rid)
    return occ


def main():
    args = sys.argv[1:]
    def opt(name, default):
        return type(default)(args[args.index(name) + 1]) if name in args else default
    workers = opt('--workers', max(1, (os.cpu_count() or 4) - 4))
    budget = opt('--budget-min', 45.0) * 60.0
    limit = opt('--limit', 10 ** 9)
    t0 = time.time()
    data = json.load(open(os.path.join(OUT, 'kumaon_roads_raw.json')))
    roads = data['roads']
    order = sorted(range(len(roads)), key=lambda i: (roads[i]['cls'], -roads[i].get('real_m', 0.0)))
    occ = build_occupancy(roads, order)
    np.save(OCC_FILE, occ.owner)
    todo = [i for i in range(len(roads)) if needs_route(roads[i])]
    todo.sort(key=lambda i: (roads[i]['cls'], -max(roads[i]['max_cut'], roads[i]['max_fill'])))
    todo = todo[:limit]
    print(f'{len(todo)} of {len(roads)} roads need re-routing; {workers} workers, budget {budget / 60:.0f} min ({time.time() - t0:.0f} s)', flush=True)
    done = failed = kept = tight_fixed = 0
    terrain = Terrain()
    for r in roads: r['pts0'] = r['pts']
    jobs = [(i, roads[i]['pts'], roads[i]['cls']) for i in todo]
    finished = 0
    outcome = collections.Counter()
    with mp.Pool(workers) as pool:
        for idx, q, why in pool.imap_unordered(_work, jobs, chunksize=2):
            finished += 1
            r = roads[idx]
            outcome[(r['cls'], 'ok' if q is not None else why)] += 1
            if q is not None and len(q) >= 2:
                zt = terrain.sample(q[:, 0], q[:, 1])
                zr = fit_profile(zt, STEP_M, MAX_GRADE[r['cls']], r['pts'][0][2], r['pts'][-1][2])
                diff = zr - zt
                old = (r['max_cut'], r['max_fill'])
                earth = max(-diff.min(), diff.max())
                if (r.get('tight') and earth <= max(old) * 1.5 + 2.0) or earth < max(old) * 0.95:
                    r['pts'] = [[round(float(x), 2), round(float(y), 2), round(float(z), 2)] for x, y, z in zip(q[:, 0], q[:, 1], zr)]
                    r['max_cut'] = round(float(-diff.min()), 2); r['max_fill'] = round(float(diff.max()), 2)
                    r['routed'] = True
                    done += 1
                    if r.get('tight'): tight_fixed += 1
                else:
                    kept += 1                           # the real alignment is still the better road: keep it
            else:
                failed += 1
            if finished % 100 == 0:
                print(f'  {finished}/{len(jobs)} routed {done}, kept {kept}, failed {failed} ({time.time() - t0:.0f} s)', flush=True)
            if time.time() - t0 > budget:
                print(f'  time budget reached after {finished} roads', flush=True)
                pool.terminate(); break

    print('route outcomes by class: ' + ', '.join(f'{CLASSES[c]["name"]} {w}: {n}' for (c, w), n in sorted(outcome.items())), flush=True)
    # final pass: nothing may lie on top of a higher-priority road
    from network import Occupancy, JOIN_EXEMPT_M, ADJ_EXEMPT_M, DROP_FRACTION, DROP_FULL, corridor_half
    occ = Occupancy()
    reverted = dropped = 0
    keep = []
    node_roads = collections.defaultdict(set)                 # same rule as network.py: roads that share an end node lie inside each other's corridor near it
    for rid_, r_ in enumerate(roads):
        node_roads[tuple(r_['a'])].add(rid_); node_roads[tuple(r_['b'])].add(rid_)
    for rid in order:
        r = roads[rid]
        adj_a = list(node_roads[tuple(r['a'])] - {rid}); adj_b = list(node_roads[tuple(r['b'])] - {rid})
        def overlap(pts):
            p = np.asarray(pts)
            d = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(p[:, :2], axis=0).T))])
            L = float(d[-1]); n = max(2, int(L / 2.5) + 1); t = np.linspace(0, L, n)
            q = np.stack([np.interp(t, d, p[:, 0]), np.interp(t, d, p[:, 1])], 1)
            owner = occ.test(q, rid)
            inner = (t > JOIN_EXEMPT_M) & (t < L - JOIN_EXEMPT_M)
            if adj_a: inner &= ~((t < ADJ_EXEMPT_M) & np.isin(owner, adj_a))
            if adj_b: inner &= ~((t > L - ADJ_EXEMPT_M) & np.isin(owner, adj_b))
            return (float(np.mean(owner[inner] >= 0)) if inner.any() else 0.0), q
        bad, q = overlap(r['pts'])
        if bad > DROP_FRACTION[r['cls']] and r.get('routed'):
            r['pts'] = r['pts0']; r['routed'] = False; reverted += 1
            bad, q = overlap(r['pts'])
        if bad > DROP_FULL[r['cls']]:
            dropped += 1; continue
        occ.paint(q, corridor_half(r), rid)
        keep.append(r)
    for r in keep: r.pop('pts0', None)
    data['roads'] = keep
    json.dump(data, open(os.path.join(OUT, 'kumaon_roads_raw.json'), 'w'))
    cut = np.array([r['max_cut'] for r in keep]); fill = np.array([r['max_fill'] for r in keep])
    print(f'routed {done} ({tight_fixed} of them for a hairpin that was too tight), kept original {kept}, failed {failed}; final pass: {reverted} re-laid roads put back, {dropped} roads dropped; '
          f'{len(keep)} roads: cut p95 {np.percentile(cut, 95):.1f} max {cut.max():.1f}, fill p95 {np.percentile(fill, 95):.1f} max {fill.max():.1f} ({time.time() - t0:.0f} s)')


if __name__ == '__main__':
    main()
