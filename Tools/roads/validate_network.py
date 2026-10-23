"""HtsRoads network validator: checks the final network (Data/Generated/kumaon_roads.json) before any mesh is built.

  overlap     two roads claiming the same ground (footprint = carriageway + shoulders, 2 m raster), outside junction pads and
              within 8 m of a road's own ends (where it legitimately joins); reported as cells, pairs and the worst places
  connection  every road end must sit inside a junction pad, on another road's end (a joint) or be a true dead end; dead ends
              of long roads are listed
  grade       steepest 5 m step per road against the class limit (roadspec.py)
  curve       tightest 3-point radius per road (hairpins below ~10 m are listed: the truck cannot turn that tight)
Writes Data/Generated/roads_validation.json. Usage: python -I Tools/roads/validate_network.py [--roads path]
"""
import collections, json, math, os, sys, time
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', 'kumaon'))
import geo, mapspec as ms
from roadspec import CLASSES

GEN = geo.GEN
RES = 2.0
END_EXEMPT_M = 8.0


def menger(p):
    a, b, c = p[:-2, :2], p[1:-1, :2], p[2:, :2]
    ab, bc, ac = b - a, c - b, c - a
    cross = np.abs(ab[:, 0] * bc[:, 1] - ab[:, 1] * bc[:, 0])
    den = np.hypot(*ab.T) * np.hypot(*bc.T) * np.hypot(*ac.T)
    return 1.0 / np.maximum(2.0 * cross / np.maximum(den, 1e-9), 1e-4)


def main():
    t0 = time.time()
    path = sys.argv[sys.argv.index('--roads') + 1] if '--roads' in sys.argv else os.path.join(GEN, 'kumaon_roads.json')
    data = json.load(open(path))
    roads, juncs = data['roads'], data.get('junctions', [])
    n = len(roads)
    print(f'{n} roads, {len(juncs)} junction pads')

    # ---- overlap raster: min / max road id per cell
    N = int(math.ceil((ms.LS_SIZE - 1) * ms.LS_QUAD_M / RES)) + 2
    lo = np.full((N, N), np.iinfo(np.int32).max, np.int32); hi = np.full((N, N), -1, np.int32)
    xs, ys, ids, rad = [], [], [], []
    for ri, r in enumerate(roads):
        p = np.asarray(r['pts'], np.float64)
        d = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(p[:, :2], axis=0).T))])
        L = float(d[-1])
        t = np.arange(0.0, L + 1e-6, 1.0)
        t = t[(t > END_EXEMPT_M) & (t < L - END_EXEMPT_M)]
        if len(t) == 0: continue
        xs.append(np.interp(t, d, p[:, 0])); ys.append(np.interp(t, d, p[:, 1]))
        ids.append(np.full(len(t), ri, np.int32))
        rad.append(np.full(len(t), r['width'] * 0.5 + CLASSES[r['cls']]['shoulder'], np.float32))
    xs = np.concatenate(xs); ys = np.concatenate(ys); ids = np.concatenate(ids); rad = np.concatenate(rad)
    rmax = int(math.ceil(float(rad.max()) / RES))
    for dj in range(-rmax, rmax + 1):
        for di in range(-rmax, rmax + 1):
            sel = (np.hypot(dj, di) * RES <= rad)
            if not sel.any(): continue
            j = ((ys[sel] - ms.LS_CORNER) / RES).astype(int) + dj
            i = ((xs[sel] - ms.LS_CORNER) / RES).astype(int) + di
            ok = (i >= 0) & (i < N) & (j >= 0) & (j < N)
            np.minimum.at(lo, (j[ok], i[ok]), ids[sel][ok]); np.maximum.at(hi, (j[ok], i[ok]), ids[sel][ok])
    conflict = (hi >= 0) & (lo != hi)
    # junction pads legitimately hold several roads
    for jn in juncs:
        rr = jn['r'] + 3.0
        i0 = max(0, int((jn['x'] - rr - ms.LS_CORNER) / RES)); i1 = min(N, int((jn['x'] + rr - ms.LS_CORNER) / RES) + 2)
        j0 = max(0, int((jn['y'] - rr - ms.LS_CORNER) / RES)); j1 = min(N, int((jn['y'] + rr - ms.LS_CORNER) / RES) + 2)
        if i1 <= i0 or j1 <= j0: continue                     # the pad lies outside the landscape
        X = ms.LS_CORNER + (np.arange(i0, i1) + 0.5) * RES; Y = ms.LS_CORNER + (np.arange(j0, j1) + 0.5) * RES
        m = np.hypot(X[None, :] - jn['x'], Y[:, None] - jn['y']) <= rr
        conflict[j0:j1, i0:i1] &= ~m
    jj, ii = np.nonzero(conflict)
    pairs = collections.Counter(zip(lo[jj, ii].tolist(), hi[jj, ii].tolist()))
    area = len(jj) * RES * RES
    print(f'overlap: {len(jj)} cells ({area:.0f} m2) claimed by 2+ roads, {len(pairs)} road pairs ({time.time() - t0:.0f} s)')
    worst = []
    for (a, b), c in pairs.most_common(15):
        pa = roads[a]['pts'][len(roads[a]['pts']) // 2]
        worst.append(dict(a=a, b=b, cells=c, cls=[roads[a]['cls'], roads[b]['cls']], x=pa[0], y=pa[1]))
        print(f"   roads {a} (class {roads[a]['cls']}) x {b} (class {roads[b]['cls']}): {c} cells near ({pa[0]:.0f}, {pa[1]:.0f})")

    # ---- connections
    jx = np.array([[j['x'], j['y'], j['r'] + 1.0] for j in juncs]) if juncs else np.zeros((0, 3))
    e_xy, e_id = [], []
    for ri, r in enumerate(roads):
        e_xy.append(r['pts'][0][:2]); e_id.append(ri); e_xy.append(r['pts'][-1][:2]); e_id.append(ri)
    e_xy = np.array(e_xy); e_id = np.array(e_id)
    G = 25.0
    jgrid = collections.defaultdict(list)
    for k, (x, y, r_) in enumerate(jx): jgrid[(int(x // G), int(y // G))].append(k)
    egrid = collections.defaultdict(list)
    for k, (x, y) in enumerate(e_xy): egrid[(int(x // 4.0), int(y // 4.0))].append(k)
    kinds = collections.Counter(); dead = []
    for k, (x, y) in enumerate(e_xy):
        in_pad = any(math.hypot(x - jx[q, 0], y - jx[q, 1]) <= jx[q, 2] + 1.5
                     for di in (-1, 0, 1) for dj in (-1, 0, 1) for q in jgrid.get((int(x // G) + di, int(y // G) + dj), ()))
        if in_pad or any(math.hypot(x - jx[q, 0], y - jx[q, 1]) <= jx[q, 2] + 4.0 for di in (-1, 0, 1) for dj in (-1, 0, 1) for q in jgrid.get((int(x // G) + di, int(y // G) + dj), ())):
            kinds['at a pad'] += 1; continue
        joint = any(m != k and e_id[m] != e_id[k] and math.hypot(x - e_xy[m, 0], y - e_xy[m, 1]) <= 1.5
                    for di in (-1, 0, 1) for dj in (-1, 0, 1) for m in egrid.get((int(x // 4.0) + di, int(y // 4.0) + dj), ()))
        if joint: kinds['joint'] += 1; continue
        kinds['dead end'] += 1
        r = roads[e_id[k]]
        L = float(np.hypot(*np.diff(np.asarray(r['pts'])[:, :2], axis=0).T).sum())
        if L > 150.0: dead.append(dict(road=int(e_id[k]), cls=r['cls'], len_m=L, x=float(x), y=float(y)))
    print(f'connection: road ends {dict(kinds)}; dead ends of roads longer than 150 m: {len(dead)} ({time.time() - t0:.0f} s)')

    # ---- grade and curvature
    steep = []; tight = []
    for ri, r in enumerate(roads):
        p = np.asarray(r['pts'], np.float64)
        if len(p) < 3: continue
        sl = np.abs(np.diff(p[:, 2])) / np.maximum(np.hypot(*np.diff(p[:, :2], axis=0).T), 0.5)
        lim = CLASSES[r['cls']]['grade']
        if sl.max() > lim * 1.10: steep.append((ri, float(sl.max()), lim, r['cls'], float(np.hypot(*np.diff(p[:, :2], axis=0).T).sum())))
        R = menger(p)
        if R.min() < 10.0 and len(p) >= 4: tight.append((ri, float(R.min()), r['cls']))
    print(f'grade: {len(steep)} roads exceed their class limit by > 10 % ({sum(s[4] for s in steep) / 1000:.1f} km), worst {max((s[1] for s in steep), default=0) * 100:.0f} %')
    print(f'curve: {len(tight)} roads have a curve tighter than 10 m radius, tightest {min((t[1] for t in tight), default=0):.1f} m')
    by = collections.Counter(CLASSES[r['cls']]['name'] for r in roads)
    km = collections.Counter()
    for r in roads: km[CLASSES[r['cls']]['name']] += float(np.hypot(*np.diff(np.asarray(r['pts'])[:, :2], axis=0).T).sum()) / 1000
    print('network: ' + ', '.join(f'{k} {by[k]} roads {km[k]:.0f} km' for k in km))
    json.dump(dict(overlap_cells=int(len(jj)), overlap_m2=area, pairs=len(pairs), worst_pairs=worst, ends=dict(kinds), dead_ends=dead[:200],
                   steep=[dict(road=s[0], grade=s[1], limit=s[2], cls=s[3]) for s in steep[:300]], tight=[dict(road=t[0], radius=t[1], cls=t[2]) for t in tight[:300]]),
              open(os.path.join(GEN, 'roads_validation.json'), 'w'), indent=0)
    print(f'done in {time.time() - t0:.0f} s')


if __name__ == '__main__':
    main()
