"""Why are the mesh audit's buried / floating blobs there? For every blob of Data/Generated/audit_mesh.json on an ordinary road, compares the
road height with the BASE terrain (before the carve) and the CARVED terrain at the blob centre and files it under one cause:
  cut not dug      carved ground is still about the base ground, road far below: the carve did not lower it (band limit, ownership, pad area)
  raised by fill   carved ground is well ABOVE the base: a neighbouring road's embankment or pad buried this road
  dug too deep     carved ground well BELOW the base and the road is above it: the road floats over a trench someone else dug
  fill not built   carved ground ~ base, road far above (floating): the embankment of this road is missing
Prints counts per cause and depth class with the worst examples (with the road uids near the blob).
Usage: python -I Tools/roads/diag_blobs.py [--min 1.0]"""
import collections, json, math, os, sys
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(HERE, '..', 'kumaon'))
import geo
import gen_roads as g
from build_roads import Terrain
GEN = g.GEN


def main():
    min_depth = float(sys.argv[sys.argv.index('--min') + 1]) if '--min' in sys.argv else 1.0
    a = json.load(open(os.path.join(GEN, 'audit_mesh.json')))
    slots = ('NH', 'SH', 'MDR') if '--main' in sys.argv else ('NH', 'SH', 'MDR', 'ODR', 'VIL', 'TRK')
    blobs = [b for b in a['blobs'] if not b.get('span') and abs(b['worst']) >= min_depth and b['slot'] in slots]
    d = json.load(open(os.path.join(GEN, 'kumaon_roads.json')))
    R = d['roads']
    G = 32.0
    grid = collections.defaultdict(list)
    for i, r in enumerate(R):
        p = np.asarray(r['pts'])
        dd = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(p[:, :2], axis=0).T))])
        s = np.arange(0.0, dd[-1] + 1e-6, 3.0)
        q = np.stack([np.interp(s, dd, p[:, k]) for k in range(3)], 1)
        for row in q: grid[(int(row[0] // G), int(row[1] // G))].append((i, row))
    ground = g.Ground(); base = Terrain()
    cause = collections.Counter(); examples = collections.defaultdict(list)
    for b in blobs:
        x, y = b.get('wx', b['x']), b.get('wy', b['y'])                      # the worst vertex, not the centre of the blob
        best = None
        for di in (-1, 0, 1):
            for dj in (-1, 0, 1):
                for i, row in grid.get((int(x // G) + di, int(y // G) + dj), ()):
                    dist = math.hypot(row[0] - x, row[1] - y)
                    if best is None or dist < best[0]: best = (dist, i, row)
        if best is None or best[0] > 14.0: cause['no road near'] += 1; continue
        dist, i, row = best
        zr = float(row[2]); zc = ground.at(x, y); zb = float(base.sample(np.array([x]), np.array([y]))[0])
        r = R[i]
        if b['kind'] == 'buried':
            if zc > zb + 1.0: c = 'raised by fill'
            else: c = 'cut not dug'
        else:
            if zc < zb - 1.0: c = 'dug too deep'
            else: c = 'fill not built'
        near_pad = b.get('pad_dist', 999) < 30
        key = (b['kind'], c, 'near pad' if near_pad else 'free road', 'deep' if abs(b['worst']) >= 5 else 'mid')
        cause[key] += 1
        examples[key].append((abs(b['worst']), x, y, r['uid'], r['cls'], zr, zc, zb, r.get('max_cut'), r.get('max_fill')))
    for k, v in sorted(cause.items(), key=lambda kv: -kv[1]):
        print(v, k)
        if isinstance(k, tuple):
            for e in sorted(examples[k], reverse=True)[:3]:
                print('     %.1f m at (%.0f, %.0f) road uid %s cls %d: road z %.1f, carved %.1f, base %.1f, road max_cut %s max_fill %s' % e)


if __name__ == '__main__':
    main()
