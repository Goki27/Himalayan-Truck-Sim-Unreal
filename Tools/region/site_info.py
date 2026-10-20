"""Network pieces around a site: python -I site_info.py x y [radius]  (reads Data/Generated/kumaon_roads.json)"""
import json, math, sys
import os
d = json.load(open(os.environ.get('NETF', 'D:/HimalayanTruckSim_UE/HimalayanTruckSim/Data/Generated/kumaon_roads.json')))
cx, cy = float(sys.argv[1]), float(sys.argv[2]); R = float(sys.argv[3]) if len(sys.argv) > 3 else 40.0
roads = {r['uid']: r for r in d['roads']}
def L(r):
    p = r['pts']; return sum(math.hypot(p[k+1][0]-p[k][0], p[k+1][1]-p[k][1]) for k in range(len(p)-1))
print('junctions within %.0f m:' % R)
for i, j in enumerate(d['junctions']):
    if math.hypot(j['x']-cx, j['y']-cy) < R:
        print('  J%d (%.1f, %.1f) z %.1f r %.1f cls %d core %.1f arms %s' % (i, j['x'], j['y'], j['z'], j['r'], j['cls'], j.get('core_r', 0), j['arms']))
        for (uid, side) in j['arms']:
            r = roads.get(uid)
            if r:
                e = r['pts'][0 if side == 0 else -1]
                print('      arm road %d side %d cls %d w %.2f len %.0f end (%.1f, %.1f, %.1f) dist to node %.1f' % (uid, side, r['cls'], r['width'], L(r), e[0], e[1], e[2], math.hypot(e[0]-j['x'], e[1]-j['y'])))
print('roads with a point within %.0f m:' % R)
for r in d['roads']:
    pts = r['pts']
    if any(math.hypot(p[0]-cx, p[1]-cy) < R for p in pts):
        a, b = pts[0], pts[-1]
        print('  road %d cls %d w %.2f pts %d len %.0f start (%.1f, %.1f, %.1f) end (%.1f, %.1f, %.1f) br %s tun %s dual %s' % (r['uid'], r['cls'], r['width'], len(pts), L(r), a[0], a[1], a[2], b[0], b[1], b[2], r.get('bridge'), r.get('tunnel'), r.get('dual')))
