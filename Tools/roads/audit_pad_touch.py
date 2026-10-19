"""Which junction pad pieces touch no road strip (isolated slabs) or only one (a pad with one arm)? Welds vertices within 1 cm per cell and counts, for every
welded JUNCTION piece, the welded vertices it shares with the other surface slots (the seam rows of the road strips). Usage: python -I audit_pad_touch.py [--cells DIR]"""
import collections, json, os, sys, time
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, os.path.join(ROOT, 'Tools', 'roads')); sys.path.insert(0, os.path.join(ROOT, 'Tools', 'kumaon'))
from audit_mesh import read_hrc
GEN = os.path.join(ROOT, 'Data', 'Generated')


def weld(P):
    key = np.round(P).astype(np.int64)
    _, inv = np.unique(key, axis=0, return_inverse=True)
    return inv.reshape(-1)


def pieces(tris):
    parent = {}
    def find(a):
        while parent.setdefault(a, a) != a:
            parent[a] = parent[parent[a]]; a = parent[a]
        return a
    for t in tris:
        a, b, c = find(int(t[0])), find(int(t[1])), find(int(t[2]))
        parent[b] = a; parent[find(c)] = find(a)
    groups = collections.defaultdict(list)
    for i, t in enumerate(tris): groups[find(int(t[0]))].append(i)
    return list(groups.values())


def main():
    cells_dir = os.path.join(GEN, 'roads_cells')
    if '--cells' in sys.argv: cells_dir = os.path.abspath(sys.argv[sys.argv.index('--cells') + 1])
    man = json.load(open(os.path.join(cells_dir, 'manifest.json')))
    slots = man['slots']
    jslots = {i for i, s in enumerate(slots) if s.startswith('JUNCTION')}
    road_slots = {i for i, s in enumerate(slots) if s in ('NH', 'SH', 'MDR', 'ODR', 'VIL', 'TRK', 'STRUCT')}
    t0 = time.time(); n = 0; iso = []; one = []
    for rec in man['cells']:
        P, idx = read_hrc(os.path.join(cells_dir, rec['file']))
        ox, oy = rec['origin_m']
        w = weld(P)
        road_v = set()
        for slot, tris in idx:
            if slot in road_slots and len(tris): road_v |= set(np.unique(w[tris]).tolist())
        for slot, tris in idx:
            if slot not in jslots or len(tris) == 0: continue
            wt = w[tris]
            for grp in pieces(wt):
                n += 1
                vs = set(np.unique(wt[grp]).tolist())
                shared = len(vs & road_v)
                cx = float(np.mean(P[tris[grp].reshape(-1), 0]) / 100.0 + ox); cy = float(np.mean(P[tris[grp].reshape(-1), 1]) / 100.0 + oy)
                if shared == 0: iso.append((round(cx, 1), round(cy, 1), len(grp)))
                elif shared <= 6: one.append((round(cx, 1), round(cy, 1), len(grp), shared))
    print('%d pad pieces in %.0f s: %d touch no road strip, %d touch only one (<= 6 shared vertices)' % (n, time.time() - t0, len(iso), len(one)))
    print('isolated:', iso[:12])
    print('one arm :', one[:8])
    json.dump(dict(isolated=iso, one_arm=one), open(os.path.join(GEN, 'pad_touch.json'), 'w'))


if __name__ == '__main__':
    main()
