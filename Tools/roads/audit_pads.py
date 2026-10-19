"""Audit of the junction-pad / cap geometry in the generated cells: holes (a pad whose outline has more than one boundary loop: terrain
shows through a missing triangle), spikes (long needle triangles that read as wedges), and oversized pads (extent far beyond the roads
that meet there). Welds vertices within 1 cm per cell, so ribbons, cores and skirts of one pad form one piece.
Usage: python -I Tools/roads/audit_pads.py [--cells DIR] [--top 20]
Writes Data/Generated/audit_pads.json (world x, y of every flagged piece, for the proof-shot list)."""
import collections, json, math, os, struct, sys, time
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(HERE, '..', 'kumaon'))
import geo, mapspec as ms
from audit_mesh import read_hrc
GEN = os.path.join(geo.ROOT, 'Data', 'Generated')
SPIKE_ASPECT = 14.0
SPIKE_EDGE_M = 10.0
BIG_EXTENT_M = 60.0


def weld(P):
    key = np.round(P).astype(np.int64)                       # P is in cm: 1 cm weld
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


def boundary_loops(tris):
    """Number of closed boundary loops of a triangle set (edges used once)."""
    cnt = collections.Counter()
    for t in tris:
        for a, b in ((t[0], t[1]), (t[1], t[2]), (t[2], t[0])):
            cnt[(min(a, b), max(a, b))] += 1
    edges = [e for e, c in cnt.items() if c == 1]
    adj = collections.defaultdict(list)
    for a, b in edges: adj[a].append(b); adj[b].append(a)
    seen = set(); loops = 0
    for a, b in edges:
        if a in seen: continue
        loops += 1
        stack = [a]
        while stack:
            v = stack.pop()
            if v in seen: continue
            seen.add(v); stack += adj[v]
    return loops


def main():
    cells_dir = os.path.join(GEN, 'roads_cells')
    if '--cells' in sys.argv: cells_dir = os.path.abspath(sys.argv[sys.argv.index('--cells') + 1])
    top = int(sys.argv[sys.argv.index('--top') + 1]) if '--top' in sys.argv else 20
    man = json.load(open(os.path.join(cells_dir, 'manifest.json')))
    slots = man.get('slots') or ['NH', 'SH', 'MDR', 'ODR', 'VIL', 'TRK', 'JUNCTION', 'SKIRT', 'STRUCT']
    jslots = {i for i, s in enumerate(slots) if s.startswith('JUNCTION')}          # JUNCTION and the per-class pad slots JUNCTION_<class>
    t0 = time.time()
    flagged = []; npieces = 0
    for rec in man['cells']:
        P, idx = read_hrc(os.path.join(cells_dir, rec['file']))
        ox, oy = rec['origin_m']
        for slot, tris in idx:
            if slot not in jslots or len(tris) == 0: continue
            w = weld(P)
            wt = w[tris]
            for grp in pieces(wt):
                tg = wt[grp]; npieces += 1
                verts = np.unique(tg)
                # representative position per welded vertex
                pos = {}
                for t_src, t_w in zip(tris[grp], tg):
                    for s_, w_ in zip(t_src, t_w): pos.setdefault(int(w_), P[s_])
                V = np.array([pos[int(v)] for v in verts]) / 100.0      # m
                cx, cy = V[:, 0].mean() + ox, V[:, 1].mean() + oy
                ext = float(np.hypot(np.ptp(V[:, 0]), np.ptp(V[:, 1])))
                why = []
                loops = boundary_loops(tg)
                if loops > 1: why.append('holes x%d' % (loops - 1))
                # spikes
                pm = {int(v): pos[int(v)] / 100.0 for v in verts}
                for t in tg:
                    a, b, c = pm[int(t[0])], pm[int(t[1])], pm[int(t[2])]
                    e = sorted([np.linalg.norm(a - b), np.linalg.norm(b - c), np.linalg.norm(c - a)])
                    area = 0.5 * np.linalg.norm(np.cross(b - a, c - a))
                    if e[2] > SPIKE_EDGE_M and area > 1e-6 and e[2] * e[2] / (2.0 * area) > SPIKE_ASPECT:
                        why.append('spike %.0f m' % e[2]); break
                if ext > BIG_EXTENT_M: why.append('extent %.0f m' % ext)
                if why: flagged.append(dict(x=round(float(cx), 1), y=round(float(cy), 1), why=', '.join(why), tris=int(len(tg)), extent=round(ext, 1)))
    kinds = collections.Counter(w.split(' ')[0] for f in flagged for w in f['why'].split(', '))
    print('%d junction / cap pieces checked in %.0f s: %d flagged %s' % (npieces, time.time() - t0, len(flagged), dict(kinds)))
    for f in sorted(flagged, key=lambda f: -f['extent'])[:top]:
        print('  (%.0f, %.0f): %s, %d tris, extent %.0f m' % (f['x'], f['y'], f['why'], f['tris'], f['extent']))
    json.dump(flagged, open(os.path.join(GEN, 'audit_pads.json'), 'w'))


if __name__ == '__main__':
    main()
