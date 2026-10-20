"""pick_main.py <tag> <kind> [n=6] [maxclass=2] [mindist=150] : sites of a defect kind that lie on (within 12 m of) roads of class <= maxclass, worst first, as 'x y' lines."""
import json, sys, math, collections
import numpy as np
tag, kind = sys.argv[1], sys.argv[2]
n = int(sys.argv[3]) if len(sys.argv) > 3 else 6
maxc = int(sys.argv[4]) if len(sys.argv) > 4 else 2
mind = float(sys.argv[5]) if len(sys.argv) > 5 else 150.0
D = 'D:/HimalayanTruckSim_UE/scratch/uk_out/%s/' % tag
q = json.load(open(D + 'quality.json'))['defects']
net = json.load(open(D + 'net_prepared.json'))
pts = []; cl = []
for r in net['roads']:
    if r['cls'] > maxc: continue
    p = np.asarray(r['pts'])
    for a, b in zip(p[:-1], p[1:]):
        L = math.hypot(b[0] - a[0], b[1] - a[1]); m = max(1, int(L / 6.0))
        t = np.linspace(0, 1, m, endpoint=False)
        pts.append(np.stack([a[0] + t * (b[0] - a[0]), a[1] + t * (b[1] - a[1])], 1)); cl.append(np.full(m, r['cls']))
P = np.concatenate(pts)
cell = 40.0
grid = collections.defaultdict(list)
for i, (x, y) in enumerate(P): grid[(int(x // cell), int(y // cell))].append(i)
def near(x, y):
    cx, cy = int(x // cell), int(y // cell)
    for dx in (-1, 0, 1):
        for dy in (-1, 0, 1):
            for i in grid.get((cx + dx, cy + dy), ()):
                if math.hypot(P[i, 0] - x, P[i, 1] - y) < 12.0: return True
    return False
sel = []
for d in sorted((d for d in q if d['kind'] == kind and d['sev'] >= 2), key=lambda d: -abs(d['measure'])):
    if not near(d['x'], d['y']): continue
    if any(math.hypot(d['x'] - s['x'], d['y'] - s['y']) < mind for s in sel): continue
    sel.append(d)
    if len(sel) >= n: break
for d in sel:
    print('%.1f %.1f   # %s sev %d measure %.2f: %s' % (d['x'], d['y'], d['stage'], d['sev'], d['measure'], d['reason'][:120]))
