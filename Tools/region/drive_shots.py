"""drive_shots.py <ref or uid> <x0> <y0> <radius> <step_m> <max_n> <out_prefix> [cab_h=2.7] [look_ahead=45] : driver-view screenshots along a road of the prepared network
(game metres). The road is picked by ref (e.g. NH109) or uid, restricted to points within radius of (x0, y0) (the region loaded in the editor); the camera sits cab_h above the
road surface, looks look_ahead metres ahead along the road at the road height + 1.5 m. Prints the picture list."""
import json, math, os, sys
import numpy as np
sys.path.insert(0, 'D:/HimalayanTruckSim_UE/HimalayanTruckSim/Tools')
import uecapture

ref, x0, y0, rad, step, maxn, prefix = sys.argv[1], float(sys.argv[2]), float(sys.argv[3]), float(sys.argv[4]), float(sys.argv[5]), int(sys.argv[6]), sys.argv[7]
cab = float(sys.argv[8]) if len(sys.argv) > 8 else 2.7
ahead = float(sys.argv[9]) if len(sys.argv) > 9 else 45.0
net = json.load(open('D:/HimalayanTruckSim_UE/scratch/uk_out/uk16/net_prepared.json'))
if ref.startswith('CLS'):                                   # CLS0 / CLS1 / CLS2: any road of at most that class
    maxc = int(ref[3:])
    roads = [r for r in net['roads'] if r['cls'] <= maxc and not r.get('tunnel')]
else:
    roads = [r for r in net['roads'] if (r.get('ref') == ref or str(r['uid']) == ref) and not r.get('tunnel')]
if not roads: raise SystemExit('no road ' + ref)
best = None
for r in roads:
    p = np.asarray(r['pts'])
    inside = np.hypot(p[:, 0] - x0, p[:, 1] - y0) < rad
    if int(inside.sum()) < 2: continue
    q = p[inside]
    L = float(np.hypot(np.diff(q[:, 0]), np.diff(q[:, 1])).sum())
    if best is None or L > best[0]: best = (L, r, inside)
if best is None: raise SystemExit('no road inside the radius')
n, r, inside = best[0], best[1], best[2]
p = np.asarray(r['pts'])[inside]
print('road uid', r['uid'], 'ref', r.get('ref'), 'cls', r['cls'], 'points inside', n)
seg = np.hypot(np.diff(p[:, 0]), np.diff(p[:, 1])); s = np.concatenate([[0], np.cumsum(seg)])
total = s[-1]
def at(d):
    d = min(max(d, 0.0), total)
    i = int(np.searchsorted(s, d, side='right') - 1); i = min(i, len(p) - 2)
    t = (d - s[i]) / max(seg[i], 1e-6)
    return p[i] + (p[i + 1] - p[i]) * t
out = []
k = 0
d = 5.0
while d < total - 5.0 and k < maxn:
    a = at(d); b = at(d + ahead)
    yaw = math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))
    dz = (b[2] + 1.5) - (a[2] + cab)
    pitch = math.degrees(math.atan2(dz, math.hypot(b[0] - a[0], b[1] - a[1])))
    f = '%s_%02d.png' % (prefix, k)
    uecapture.capture(f, a[0] * 100, a[1] * 100, (a[2] + cab) * 100, pitch, yaw, settle=1.2)
    out.append(f); k += 1; d += step
print('road length inside %.0f m, %d pictures' % (total, len(out)))
print(' '.join(out))
