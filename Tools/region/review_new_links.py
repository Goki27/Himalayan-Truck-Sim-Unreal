"""diff_new_links.py <old tag> <new tag> : the road pieces of class 0-2 in the new prepared network that have no counterpart in the old one (the links that a plugin change added), with length, steepest grade and ends"""
import json, math, sys
S = 'D:/HimalayanTruckSim_UE/scratch/uk_out/'
old, new = sys.argv[1], sys.argv[2]
mincls = int(sys.argv[3]) if len(sys.argv) > 3 else 2
A = json.load(open(S + old + '/net_prepared.json'))
B = json.load(open(S + new + '/net_prepared.json'))
G = 4.0
grid = {}
for r in A['roads']:
    if r['cls'] > mincls: continue
    for q in r['pts']:
        grid.setdefault((int(q[0] // G), int(q[1] // G)), []).append((q[0], q[1]))
def near_old(x, y, tol=3.0):
    cx, cy = int(x // G), int(y // G)
    for dx in (-1, 0, 1):
        for dy in (-1, 0, 1):
            for (px, py) in grid.get((cx + dx, cy + dy), ()):
                if abs(px - x) <= tol and abs(py - y) <= tol: return True
    return False
rows = []
for r in B['roads']:
    if r['cls'] > mincls or len(r['pts']) < 2: continue
    p = r['pts']
    cov = sum(1 for q in p if near_old(q[0], q[1])) / len(p)
    if cov >= 0.5: continue
    L = sum(math.hypot(p[i + 1][0] - p[i][0], p[i + 1][1] - p[i][1]) for i in range(len(p) - 1))
    mg = max((abs(p[i + 1][2] - p[i][2]) / max(math.hypot(p[i + 1][0] - p[i][0], p[i + 1][1] - p[i][1]), 0.5)) for i in range(len(p) - 1))
    dz = p[-1][2] - p[0][2]
    rows.append((L, r, mg, dz, cov))
rows.sort(key=lambda t: -t[0])
print('%d new pieces of class <= %d (coverage by the old network < 50 %%)' % (len(rows), mincls))
for L, r, mg, dz, cov in rows[:60]:
    p = r['pts']
    print('  uid %7d cls %d %-8s len %5.0f m  dz %+5.1f  steepest seg %3.0f %%  cov %.2f  (%.0f,%.0f,%.1f) -> (%.0f,%.0f,%.1f)%s' % (r['uid'], r['cls'], r.get('ref', ''), L, dz, 100 * mg, cov, p[0][0], p[0][1], p[0][2], p[-1][0], p[-1][1], p[-1][2], ' bridge' if r.get('bridge') else ''))
