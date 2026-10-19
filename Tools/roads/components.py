"""Connectivity of the final road network: which roads can a truck reach from which. Roads join where their ends are within 1.5 m or
both ends lie in the same junction pad (pad radius + 8 m). Prints the components for the classes you ask for (default: NH + SH + MDR)
and writes the biggest ones' roads to Data/Generated/roads_components.json.
Usage: python -I Tools/roads/components.py [--classes 0,1,2] [--roads path]"""
import collections, json, math, os, sys
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(HERE, '..', 'kumaon'))
import geo
from roadspec import CLASSES

GEN = os.path.join(geo.ROOT, 'Data', 'Generated')


def main():
    classes = {0, 1, 2}
    if '--classes' in sys.argv: classes = {int(c) for c in sys.argv[sys.argv.index('--classes') + 1].split(',')}
    path = sys.argv[sys.argv.index('--roads') + 1] if '--roads' in sys.argv else os.path.join(GEN, 'kumaon_roads.json')
    d = json.load(open(path))
    roads = [r for r in d['roads'] if r['cls'] in classes]
    juncs = d.get('junctions', [])
    n = len(roads)
    parent = list(range(n))
    def find(a):
        while parent[a] != a: parent[a] = parent[parent[a]]; a = parent[a]
        return a
    def union(a, b):
        a, b = find(a), find(b)
        if a != b: parent[b] = a
    G = 32.0
    grid = collections.defaultdict(list)
    for i, r in enumerate(roads):
        for e in (r['pts'][0], r['pts'][-1]):
            grid[(int(e[0] // G), int(e[1] // G))].append((i, e))
    for cell, items in grid.items():
        for di in (-1, 0, 1):
            for dj in (-1, 0, 1):
                for i, e in items:
                    for k, f in grid.get((cell[0] + di, cell[1] + dj), ()):
                        if k > i and math.hypot(e[0] - f[0], e[1] - f[1]) <= 1.5: union(i, k)
    uid_idx = {r.get('uid'): i for i, r in enumerate(roads) if r.get('uid') is not None}
    for j in juncs:
        if j.get('arms'):
            ids = [uid_idx[u] for u, _ in j['arms'] if u in uid_idx]
            for m in ids[1:]: union(ids[0], m)
            continue
        gi, gj = int(j['x'] // G), int(j['y'] // G)
        members = set()
        for di in (-1, 0, 1):
            for dj in (-1, 0, 1):
                for i, e in grid.get((gi + di, gj + dj), ()):
                    if math.hypot(e[0] - j['x'], e[1] - j['y']) <= j['r'] + 8.0: members.add(i)
        members = list(members)
        for m in members[1:]: union(members[0], m)
    comp = collections.defaultdict(list)
    for i in range(n): comp[find(i)].append(i)
    def km(ids): return sum(float(np.hypot(*np.diff(np.asarray(roads[i]['pts'])[:, :2], axis=0).T).sum()) for i in ids) / 1000.0
    sizes = sorted(((km(v), len(v), k) for k, v in comp.items()), reverse=True)
    total = sum(s[0] for s in sizes)
    print('classes %s: %d roads, %.0f km in %d components' % (sorted(classes), n, total, len(sizes)))
    for s in sizes[:12]:
        c = [roads[i] for i in comp[s[2]]]
        xs = np.array([r['pts'][len(r['pts']) // 2][:2] for r in c])
        print('  %6.1f km, %4d roads, centre (%.0f, %.0f), extent %.0f x %.0f m' % (s[0], s[1], xs[:, 0].mean(), xs[:, 1].mean(), np.ptp(xs[:, 0]), np.ptp(xs[:, 1])))
    small = [s for s in sizes if s[0] < 1.0]
    print('  %d components under 1 km (%.1f km together)' % (len(small), sum(s[0] for s in small)))
    json.dump([dict(km=s[0], roads=comp[s[2]]) for s in sizes[:30]], open(os.path.join(GEN, 'roads_components.json'), 'w'))


if __name__ == '__main__':
    main()
