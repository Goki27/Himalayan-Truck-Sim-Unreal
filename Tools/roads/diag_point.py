"""What is at a point of the road network: the roads and pads within R metres, each road's centre-line height next to the base terrain and
the carved terrain along it. Used to find out WHY a blob of the mesh audit is buried or floating.
Usage: python -I Tools/roads/diag_point.py X Y [R=40] [--roads path]"""
import json, math, os, sys
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(HERE, '..', 'kumaon'))
import geo, mapspec as ms
import gen_roads as g
from build_roads import Terrain
from roadspec import CLASSES

GEN = g.GEN


def main():
    a = [x for x in sys.argv[1:] if not x.startswith('--')]
    cx, cy = float(a[0]), float(a[1]); R = float(a[2]) if len(a) > 2 else 40.0
    path = sys.argv[sys.argv.index('--roads') + 1] if '--roads' in sys.argv else os.path.join(GEN, 'kumaon_roads.json')
    d = json.load(open(path))
    ground = g.Ground(); base = Terrain()
    print('point (%.0f, %.0f): base terrain %.2f, carved %.2f' % (cx, cy, float(base.sample(np.array([cx]), np.array([cy]))[0]), ground.at(cx, cy)))
    for j in d['junctions']:
        if math.hypot(j['x'] - cx, j['y'] - cy) < R + 20:
            print(' PAD (%.1f, %.1f) z %.2f r %.1f n %d cls %d arms %s' % (j['x'], j['y'], j['z'], j['r'], j['n'], j['cls'], j['arms']))
    for i, r in enumerate(d['roads']):
        p = np.asarray(r['pts'])
        dist = np.hypot(p[:, 0] - cx, p[:, 1] - cy)
        if dist.min() > R: continue
        s = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(p[:, :2], axis=0).T))])
        zb = base.sample(p[:, 0], p[:, 1]); zc = np.array([ground.at(x, y) for x, y in p[:, :2]])
        print(' ROAD idx %d uid %s cls %d %s%s width %.1f len %.0f, max_cut %.1f max_fill %.1f' % (i, r.get('uid'), r['cls'], 'bridge ' if r.get('bridge') else '', 'tunnel ' if r.get('tunnel') else '', r['width'], s[-1], r.get('max_cut', 0), r.get('max_fill', 0)))
        k0 = int(np.argmin(dist))
        for k in sorted(set([0, max(k0 - 6, 0), max(k0 - 3, 0), k0, min(k0 + 3, len(p) - 1), min(k0 + 6, len(p) - 1), len(p) - 1])):
            print('    s %6.1f at (%7.1f, %7.1f)  road z %7.2f  base %7.2f  carved %7.2f  (road - carved %+6.2f)%s' % (s[k], p[k, 0], p[k, 1], p[k, 2], zb[k], zc[k], p[k, 2] - zc[k], '  <- nearest' if k == k0 else ''))


if __name__ == '__main__':
    main()
