"""Shape audit of the junction pad meshes: spikes (sharp outward corners), notches (sharp reflex corners), slabs (long thin pads), per welded JUNCTION piece.
Reads the cells of Data/Generated/roads_cells (read only). Usage: python -I audit_pad_shape.py [--top 25] [--cells DIR]"""
import collections, json, math, os, sys, time
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, os.path.join(ROOT, 'Tools', 'roads')); sys.path.insert(0, os.path.join(ROOT, 'Tools', 'kumaon'))
from audit_mesh import read_hrc
GEN = os.path.join(ROOT, 'Data', 'Generated')
SPIKE_DEG = 35.0; SPIKE_EDGE_M = 2.0
SLAB_ASPECT = 3.0; SLAB_LONG_M = 16.0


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


def boundary_loop(tg, pm):
    """Longest boundary loop as an ordered (n, 2) array of welded-vertex positions, or None."""
    cnt = collections.Counter()
    for t in tg:
        for a, b in ((t[0], t[1]), (t[1], t[2]), (t[2], t[0])):
            cnt[(min(a, b), max(a, b))] += 1
    adj = collections.defaultdict(list)
    for (a, b), c in cnt.items():
        if c == 1: adj[a].append(b); adj[b].append(a)
    best = None; seen = set()
    for s in list(adj):
        if s in seen: continue
        loop = [s]; seen.add(s); prev = None; cur = s
        while True:
            nxt = [v for v in adj[cur] if v != prev and v not in seen]
            if not nxt: break
            prev, cur = cur, nxt[0]; loop.append(cur); seen.add(cur)
        if best is None or len(loop) > len(best): best = loop
    if best is None or len(best) < 3: return None
    return np.array([pm[v] for v in best])


def obb(xy):
    """Long and short side of the minimum-area oriented box of points (m)."""
    c = xy - xy.mean(axis=0)
    best = None
    for a in np.linspace(0, math.pi, 36, endpoint=False):
        u = np.array([math.cos(a), math.sin(a)]); v = np.array([-u[1], u[0]])
        pu = c @ u; pv = c @ v
        L = float(pu.max() - pu.min()); W = float(pv.max() - pv.min())
        if best is None or L * W < best[0]: best = (L * W, max(L, W), min(L, W))
    return best[1], best[2]


def main():
    cells_dir = os.path.join(GEN, 'roads_cells')
    if '--cells' in sys.argv: cells_dir = os.path.abspath(sys.argv[sys.argv.index('--cells') + 1])
    top = int(sys.argv[sys.argv.index('--top') + 1]) if '--top' in sys.argv else 25
    man = json.load(open(os.path.join(cells_dir, 'manifest.json')))
    slots = man.get('slots') or ['NH', 'SH', 'MDR', 'ODR', 'VIL', 'TRK', 'JUNCTION', 'SKIRT', 'STRUCT']
    jslots = {i for i, s in enumerate(slots) if s.startswith('JUNCTION')}
    t0 = time.time(); flagged = []; npieces = 0; kinds = collections.Counter()
    for rec in man['cells']:
        P, idx = read_hrc(os.path.join(cells_dir, rec['file']))
        ox, oy = rec['origin_m']
        for slot, tris in idx:
            if slot not in jslots or len(tris) == 0: continue
            w = weld(P); wt = w[tris]
            pos = {}
            for t_src, t_w in zip(tris, wt):
                for s_, w_ in zip(t_src, t_w): pos.setdefault(int(w_), P[s_])
            pm = {k: v[:2] / 100.0 for k, v in pos.items()}
            for grp in pieces(wt):
                tg = wt[grp]; npieces += 1
                loop = boundary_loop(tg, pm)
                if loop is None: continue
                why = []
                n = len(loop)
                area2 = float(np.sum(loop[:, 0] * np.roll(loop[:, 1], -1) - np.roll(loop[:, 0], -1) * loop[:, 1]))
                sgn = 1.0 if area2 > 0 else -1.0
                area = abs(area2) / 2.0
                worst = None
                for i in range(n):
                    a = loop[i - 1] - loop[i]; b = loop[(i + 1) % n] - loop[i]
                    la = float(np.hypot(*a)); lb = float(np.hypot(*b))
                    if la < SPIKE_EDGE_M or lb < SPIKE_EDGE_M: continue
                    ang = math.degrees(math.acos(float(np.clip(a @ b / (la * lb), -1, 1))))
                    cross = (loop[i][0] - loop[i - 1][0]) * (loop[(i + 1) % n][1] - loop[i][1]) - (loop[i][1] - loop[i - 1][1]) * (loop[(i + 1) % n][0] - loop[i][0])
                    reflex = cross * sgn < 0
                    if ang < SPIKE_DEG and (worst is None or ang < worst[0]): worst = (ang, reflex, min(la, lb), max(la, lb))
                if worst:
                    why.append('%s %.0f deg (edges %.1f / %.1f m)' % ('notch' if worst[1] else 'spike', worst[0], worst[2], worst[3]))
                    kinds['notch' if worst[1] else 'spike'] += 1
                L, Wd = obb(loop)
                if L >= SLAB_LONG_M and L / max(Wd, 0.5) >= SLAB_ASPECT:
                    why.append('slab %.0f x %.0f m' % (L, Wd)); kinds['slab'] += 1
                if why:
                    cx, cy = float(loop[:, 0].mean() + ox), float(loop[:, 1].mean() + oy)
                    flagged.append(dict(x=round(cx, 1), y=round(cy, 1), why='; '.join(why), area=round(area, 1), n=n))
    print('%d junction pieces checked in %.0f s: %d flagged %s' % (npieces, time.time() - t0, len(flagged), dict(kinds)))
    for f in sorted(flagged, key=lambda f: -f['area'])[:top]:
        print('  (%.0f, %.0f): %s, area %.0f m2' % (f['x'], f['y'], f['why'], f['area']))
    json.dump(flagged, open(os.path.join(GEN, 'audit_pad_shape.json'), 'w'))


if __name__ == '__main__':
    main()
