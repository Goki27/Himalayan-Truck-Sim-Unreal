"""Counts roads whose own legs lie closer together than the road is wide (hairpins squeezed 1:19: the two legs of the bend lie on top
of each other). For every point of a road the nearest point at least 30 m further along the same road must be at least the footprint
width away. Usage: python -I Tools/roads/selfoverlap.py [--roads path]"""
import collections, json, os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(HERE, '..', 'kumaon'))
import geo
from roadspec import CLASSES
GEN = os.path.join(geo.ROOT, 'Data', 'Generated')


def self_overlap(r):
    p = np.asarray(r['pts'], np.float64)[:, :2]
    if len(p) < 8: return 0.0, 0.0
    d = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(p, axis=0).T))])
    t = np.arange(0.0, d[-1], 2.0)
    q = np.stack([np.interp(t, d, p[:, 0]), np.interp(t, d, p[:, 1])], 1)
    foot = 2.0 * (r['width'] * 0.5 + CLASSES[r['cls']]['shoulder'])
    dd = np.hypot(q[:, None, 0] - q[None, :, 0], q[:, None, 1] - q[None, :, 1])
    far = np.abs(t[:, None] - t[None, :]) >= 30.0
    dd = np.where(far, dd, np.inf)
    m = dd.min(axis=1)
    bad = m < foot * 0.9
    return float(bad.sum() * 2.0), float(m.min()) if np.isfinite(m.min()) else 0.0


def main():
    path = sys.argv[sys.argv.index('--roads') + 1] if '--roads' in sys.argv else os.path.join(GEN, 'kumaon_roads.json')
    roads = json.load(open(path))['roads']
    n = collections.Counter(); tot = collections.Counter(); worst = []
    length = collections.Counter()
    for i, r in enumerate(roads):
        tot[r['cls']] += 1
        if len(r['pts']) > 400: continue
        m, dmin = self_overlap(r)
        if m > 0:
            n[r['cls']] += 1; length[r['cls']] += m
            worst.append((m, i, r['cls'], r['pts'][len(r['pts']) // 2][:2]))
    print('roads with legs closer than their own width:', {k: n[k] for k in sorted(n)}, 'of', dict(sorted(tot.items())), '| overlapped length (m):', {k: round(v) for k, v in sorted(length.items())})
    worst.sort(reverse=True)
    for m, i, c, xy in worst[:5]: print('  road %d class %d: %.0f m overlapped near (%.0f, %.0f)' % (i, c, m, xy[0], xy[1]))


if __name__ == '__main__':
    main()
