"""Continuity gaps of the final network: free road ends (not joined to another road end or a junction pad) that lie close to another
road, i.e. places where a road stops a few metres short of the road it should join or of its own other half. Those are the "road ends
short" artifacts in the viewport; real dead ends (a village lane's last house) have nothing within reach.
Usage: python -I Tools/roads/gaps.py [--classes 0,1,2] [--reach 90] [--roads path]"""
import collections, json, math, os, sys
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(HERE, '..', 'kumaon'))
import geo
GEN = os.path.join(geo.ROOT, 'Data', 'Generated')
JOIN_M = 1.5


def main():
    classes = {0, 1, 2}
    if '--classes' in sys.argv: classes = {int(c) for c in sys.argv[sys.argv.index('--classes') + 1].split(',')}
    reach = float(sys.argv[sys.argv.index('--reach') + 1]) if '--reach' in sys.argv else 90.0
    path = sys.argv[sys.argv.index('--roads') + 1] if '--roads' in sys.argv else os.path.join(GEN, 'kumaon_roads.json')
    d = json.load(open(path))
    roads = d['roads']; juncs = d.get('junctions', [])
    G = 32.0
    # road ends and what they touch
    ends = []                                                # (road index, side, x, y)
    for i, r in enumerate(roads):
        for side, e in ((0, r['pts'][0]), (1, r['pts'][-1])): ends.append((i, side, e[0], e[1]))
    grid = collections.defaultdict(list)
    for k, (i, side, x, y) in enumerate(ends): grid[(int(x // G), int(y // G))].append(k)
    in_pad = set()
    for j in juncs:
        for u, sd in j.get('arms', ()): in_pad.add((u, sd))
    uid_idx = {r.get('uid'): i for i, r in enumerate(roads)}
    pad_ends = set()
    for u, sd in in_pad:
        if u in uid_idx: pad_ends.add((uid_idx[u], sd))
    joined = np.zeros(len(ends), bool)
    for k, (i, side, x, y) in enumerate(ends):
        if (i, side) in pad_ends: joined[k] = True; continue
        gi, gj = int(x // G), int(y // G)
        for di in (-1, 0, 1):
            for dj in (-1, 0, 1):
                for m in grid.get((gi + di, gj + dj), ()):
                    if ends[m][0] != i and math.hypot(ends[m][2] - x, ends[m][3] - y) <= JOIN_M: joined[k] = True
    # points of all roads, every ~4 m, for the nearest-road query
    pts = []; owner = []
    for i, r in enumerate(roads):
        p = np.asarray(r['pts'])
        dd = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(p[:, :2], axis=0).T))])
        s = np.arange(0.0, dd[-1] + 1e-6, 4.0)
        q = np.stack([np.interp(s, dd, p[:, 0]), np.interp(s, dd, p[:, 1])], 1)
        pts.append(q); owner += [i] * len(q)
    pts = np.vstack(pts); owner = np.asarray(owner)
    pg = collections.defaultdict(list)
    for m, (x, y) in enumerate(pts): pg[(int(x // G), int(y // G))].append(m)
    res = []
    for k, (i, side, x, y) in enumerate(ends):
        if joined[k] or roads[i]['cls'] not in classes: continue
        best = (1e9, None)
        gi, gj = int(x // G), int(y // G)
        rr = int(math.ceil(reach / G))
        for di in range(-rr, rr + 1):
            for dj in range(-rr, rr + 1):
                for m in pg.get((gi + di, gj + dj), ()):
                    if owner[m] == i: continue
                    dist = math.hypot(pts[m, 0] - x, pts[m, 1] - y)
                    if dist < best[0]: best = (dist, owner[m])
        res.append((best[0], i, side, x, y, best[1]))
    free = len(res)
    near = [t for t in res if t[0] <= reach]
    print('classes %s: %d free ends, %d of them within %.0f m of another road (gaps)' % (sorted(classes), free, len(near), reach))
    hist = collections.Counter(int(t[0] // 15) * 15 for t in near)
    print('  distance histogram (m):', dict(sorted(hist.items())))
    by = collections.Counter(roads[t[1]]['cls'] for t in near)
    print('  gaps by road class:', dict(sorted(by.items())))
    for t in sorted(near)[:10]:
        print('  gap %.0f m at (%.0f, %.0f): road %d (cls %d) side %d  ->  road %d (cls %d)' % (t[0], t[3], t[4], t[1], roads[t[1]]['cls'], t[2], t[5], roads[t[5]]['cls']))
    json.dump([dict(dist=round(t[0], 1), road=int(t[1]), side=int(t[2]), x=round(t[3], 1), y=round(t[4], 1), other=int(t[5]) if t[5] is not None else None) for t in near],
              open(os.path.join(GEN, 'road_gaps.json'), 'w'))


if __name__ == '__main__':
    main()
