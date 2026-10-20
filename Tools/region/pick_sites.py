"""Picks sites from a plugin defect register: python -I pick_sites.py quality.json kind [n=12] [stage=] [mindist=60] [skip=0] [minsev=0]
prints x,y pairs (for montage_net.py / site3d.py), then one line per site with its reason."""
import json, sys, math

q = json.load(open(sys.argv[1], encoding='utf-8'))
kind = sys.argv[2]
n = int(sys.argv[3]) if len(sys.argv) > 3 else 12
stage = sys.argv[4] if len(sys.argv) > 4 else ''
mind = float(sys.argv[5]) if len(sys.argv) > 5 else 60.0
skip = int(sys.argv[6]) if len(sys.argv) > 6 else 0
minsev = int(sys.argv[7]) if len(sys.argv) > 7 else 0
sel = []
for d in sorted(q['defects'], key=lambda d: (-d['sev'], -abs(d['measure']))):
    if d['kind'] != kind or d['sev'] < minsev: continue
    if stage and d['stage'] != stage: continue
    if any(math.hypot(d['x'] - s['x'], d['y'] - s['y']) < mind for s in sel): continue
    sel.append(d)
sel = sel[skip:skip + n]
print(' '.join('%.1f,%.1f' % (d['x'], d['y']) for d in sel))
for d in sel:
    print('  (%.0f, %.0f) sev %d measure %.2f road %d junction %d [%s] %s' % (d['x'], d['y'], d['sev'], d['measure'], d['road'], d['junction'], d['stage'], d['reason'][:170]))
