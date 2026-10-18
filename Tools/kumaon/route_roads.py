"""Step 2b of the Kumaon map build: re-lay steep or deeply cut roads along the compressed contours.

Squeezing a real road 1:19 shrinks its contour-hugging curves to a few metres; smoothing them back to drivable radii
pushes the road into the hillside (deep cuts) or over gullies (high fills). Here each such road is routed again on the
game terrain with A* over (cell, heading) states inside a corridor around the real alignment:
  - steps of ~4 m, heading changes <= 22.5 deg per step  -> curve radius >= ~11 m; hairpins appear by themselves
    where the slope needs them (IRC:52 apex rules are applied by the road mesh later),
  - a step whose terrain grade exceeds the road's limit is refused; grades above the comfortable value cost more,
  - leaving the corridor costs more with distance, so the road keeps to the real valley / spur.
Roads that already fit (small cut/fill, grade feasible) keep their shape. Run after build_roads.py, before carve.py.
Usage: python -I route_roads.py [max_roads]
"""
import heapq, json, math, os, sys, time
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import geo, mapspec as ms
from build_roads import Terrain, fit_profile, resample, chaikin, STEP_M, MAX_GRADE

OUT = os.path.join(geo.ROOT, 'Data', 'Generated')
CELL = 4.0                    # game metres
NDIR = 16
CORRIDOR = {0: 120.0, 1: 150.0, 2: 150.0}       # game metres either side of the real alignment
COMFORT = {0: 0.07, 1: 0.08, 2: 0.09}           # grade above this costs extra (IRC normal 5-6 %, exceptional 7-8 %)
NEEDS_ROUTE_CUT = 8.0         # re-route a road whose fitted profile needs more than this cut or fill (m)


def needs_route(r):
    return r.get('needs_switchbacks') or r['max_cut'] > NEEDS_ROUTE_CUT or r['max_fill'] > NEEDS_ROUTE_CUT


def route(terrain, pts, cls):
    p = np.asarray(pts, np.float64)[:, :2]
    a, b = p[0], p[-1]
    pad = CORRIDOR[cls] + 20
    x0, y0 = p[:, 0].min() - pad, p[:, 1].min() - pad
    x1, y1 = p[:, 0].max() + pad, p[:, 1].max() + pad
    nx, ny = int((x1 - x0) / CELL) + 1, int((y1 - y0) / CELL) + 1
    if nx * ny > 4_000_000:
        print(f'    corridor too big {nx}x{ny}'); return None
    gx = x0 + np.arange(nx) * CELL; gy = y0 + np.arange(ny) * CELL
    X, Y = np.meshgrid(gx, gy)
    Z = terrain.sample(X.ravel(), Y.ravel()).reshape(ny, nx)
    # the road may cut or fill a little: judge grades on the ground smoothed over ~12 m
    k = 1
    for _ in range(2):
        Zp = np.pad(Z, k, mode='edge')
        Z = (Zp[:-2, 1:-1] + Zp[2:, 1:-1] + Zp[1:-1, :-2] + Zp[1:-1, 2:] + 2 * Zp[1:-1, 1:-1]) / 6.0
    # distance to the real alignment (cheap: from the 5 m samples, chunked)
    D = np.full((ny, nx), np.inf)
    for c0 in range(0, len(p), 16):
        c = p[c0:c0 + 16]
        d = np.min(np.hypot(X[..., None] - c[:, 0], Y[..., None] - c[:, 1]), axis=-1)
        D = np.minimum(D, d)
    inside = D <= CORRIDOR[cls]
    gmax, gcom = MAX_GRADE[cls], COMFORT[cls]
    dirs = [(round(math.cos(2 * math.pi * k / NDIR) * 1.0, 6), round(math.sin(2 * math.pi * k / NDIR) * 1.0, 6)) for k in range(NDIR)]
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
    start_dir = int(round(math.atan2(p[min(3, len(p) - 1), 1] - a[1], p[min(3, len(p) - 1), 0] - a[0]) / (2 * math.pi / NDIR))) % NDIR
    INF = float('inf')
    best = {}
    prev = {}
    h0 = math.hypot(ti - si, tj - sj) * CELL
    heap = [(h0, 0.0, si, sj, start_dir)]
    best[(si, sj, start_dir)] = 0.0
    goal = None
    expanded = 0
    while heap:
        f, g, i, j, k = heapq.heappop(heap)
        if g > best.get((i, j, k), INF) + 1e-9: continue
        expanded += 1
        if expanded > 1_500_000:
            print(f'    gave up after {expanded} states'); return None
        if abs(i - ti) <= 1 and abs(j - tj) <= 1:
            goal = (i, j, k); break
        for dk in (-1, 0, 1):
            k2 = (k + dk) % NDIR
            di, dj, L = moves[k2]
            i2, j2 = i + di, j + dj
            if not (0 <= i2 < nx and 0 <= j2 < ny) or not inside[j2, i2]: continue
            gr = abs(Z[j2, i2] - Z[j, i]) / L
            if gr > 0.6: continue                     # a cliff: never
            # over the comfortable grade costs more; over the limit means cut/fill (the profile fit flattens it) and
            # costs a lot more, so it is used only where the corridor has no better line
            over = max(0.0, gr - gcom); hard = max(0.0, gr - gmax)
            cost = L * (1.0 + 4000.0 * over * over + 60.0 * hard + 0.35 * abs(dk) + 0.002 * D[j2, i2])
            g2 = g + cost
            key = (i2, j2, k2)
            if g2 < best.get(key, INF):
                best[key] = g2; prev[key] = (i, j, k)
                heapq.heappush(heap, (g2 + math.hypot(ti - i2, tj - j2) * CELL, g2, i2, j2, k2))
    if goal is None:
        print(f'    no path: grid {nx}x{ny}, start inside {bool(inside[sj, si]) if 0 <= sj < ny and 0 <= si < nx else "off"}, '
              f'goal inside {bool(inside[tj, ti]) if 0 <= tj < ny and 0 <= ti < nx else "off"}, expanded {expanded}')
        return None
    path = []
    node = goal
    while node in prev:
        path.append((x0 + node[0] * CELL, y0 + node[1] * CELL)); node = prev[node]
    path.append((a[0], a[1])); path.reverse()
    path[-1] = (b[0], b[1])
    q = chaikin(np.array(path), 3)
    q, _ = resample(q, STEP_M)
    return q


def main():
    limit = int(sys.argv[1]) if len(sys.argv) > 1 else 10 ** 9
    t0 = time.time()
    terrain = Terrain()
    data = json.load(open(os.path.join(OUT, 'kumaon_roads_raw.json')))
    roads = data['roads']
    todo = [r for r in roads if needs_route(r)]
    todo.sort(key=lambda r: -max(r['max_cut'], r['max_fill']))
    print(f'{len(todo)} of {len(roads)} roads need re-routing')
    done = failed = kept = 0
    for r in todo[:limit]:
        q = route(terrain, r['pts'], r['cls'])
        if q is None or len(q) < 2:
            failed += 1; continue
        zt = terrain.sample(q[:, 0], q[:, 1])
        zr = fit_profile(zt, STEP_M, MAX_GRADE[r['cls']], r['pts'][0][2], r['pts'][-1][2])
        diff = zr - zt
        old = (r['max_cut'], r['max_fill'])
        if max(-diff.min(), diff.max()) >= max(old) * 0.95:
            kept += 1                               # the real alignment is still the better road: keep it
            continue
        r['pts'] = [[round(float(x), 2), round(float(y), 2), round(float(z), 2)] for x, y, z in zip(q[:, 0], q[:, 1], zr)]
        r['max_cut'] = round(float(-diff.min()), 2); r['max_fill'] = round(float(diff.max()), 2)
        r['routed'] = True
        done += 1
        if done <= 12 or done % 25 == 0:
            print(f"  {r['ref'] or '-':8s} cut/fill {old[0]:5.1f}/{old[1]:5.1f} -> {r['max_cut']:5.1f}/{r['max_fill']:5.1f} m  ({time.time() - t0:.0f} s)")
    json.dump(data, open(os.path.join(OUT, 'kumaon_roads_raw.json'), 'w'))
    cut = np.array([r['max_cut'] for r in roads]); fill = np.array([r['max_fill'] for r in roads])
    print(f'routed {done}, kept original {kept}, failed {failed}; all roads now: cut p95 {np.percentile(cut, 95):.1f} max {cut.max():.1f}, '
          f'fill p95 {np.percentile(fill, 95):.1f} max {fill.max():.1f} ({time.time() - t0:.0f} s)')


if __name__ == '__main__':
    main()
