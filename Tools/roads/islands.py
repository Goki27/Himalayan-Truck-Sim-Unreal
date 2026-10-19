"""Isolated road islands: groups of roads that nothing else reaches (ends within JOIN_M of each other, or arms of one junction pad).

A few hundred metres of road with a free end at both sides and no way in or out is not a road a truck can use, it is a floating strip in the
landscape (producer, 2026-10-19: "disconnected junction fragments", "floating road strips"). finalize_roads drops them before the junction
pads are written; this module is also run on the finished network by the audit.
Usage: python -I Tools/roads/islands.py [roads.json]      (prints the islands of the final network)"""
import collections, json, math, os, sys
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(HERE, '..', 'kumaon'))

JOIN_M = 1.5
ISLAND_MIN_M = {'main': 150.0, 'minor': 400.0}         # a component with a class 0-2 road must be this long to stay; otherwise this
GRID_M = 32.0


def _len(p):
    a = np.asarray(p)[:, :2]
    return float(np.hypot(*np.diff(a, axis=0).T).sum())


def components(roads, junctions):
    """Union-find over the roads: shared ends and shared pads. Returns a list of index lists."""
    n = len(roads)
    parent = list(range(n))
    def find(a):
        while parent[a] != a: parent[a] = parent[parent[a]]; a = parent[a]
        return a
    def union(a, b):
        a, b = find(a), find(b)
        if a != b: parent[b] = a
    grid = collections.defaultdict(list)
    for i, r in enumerate(roads):
        for e in (r['pts'][0], r['pts'][-1]):
            grid[(int(e[0] // GRID_M), int(e[1] // GRID_M))].append((i, e))
    for cell, items in grid.items():
        for di in (-1, 0, 1):
            for dj in (-1, 0, 1):
                for i, e in items:
                    for k, f in grid.get((cell[0] + di, cell[1] + dj), ()):
                        if k > i and math.hypot(e[0] - f[0], e[1] - f[1]) <= JOIN_M: union(i, k)
    uid_idx = {r.get('uid'): i for i, r in enumerate(roads) if r.get('uid') is not None}
    for j in junctions:
        members = {uid_idx[a[0]] for a in j.get('arms', ()) if a[0] in uid_idx}
        members = list(members)
        for m in members[1:]: union(members[0], m)
    comp = collections.defaultdict(list)
    for i in range(n): comp[find(i)].append(i)
    return list(comp.values())


def island_roads(roads, junctions):
    """Indices of the roads that belong to an island too small to keep, and the list of (length, class set, indices) of those islands."""
    drop = []; info = []
    for ids in components(roads, junctions):
        length = sum(_len(roads[i]['pts']) for i in ids)
        main = any(roads[i]['cls'] <= 2 for i in ids)
        if length < ISLAND_MIN_M['main' if main else 'minor']:
            drop += ids; info.append((length, sorted({roads[i]['cls'] for i in ids}), ids))
    return drop, info


def main():
    import geo
    path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(geo.ROOT, 'Data', 'Generated', 'kumaon_roads.json')
    d = json.load(open(path))
    drop, info = island_roads(d['roads'], d.get('junctions', []))
    comps = components(d['roads'], d.get('junctions', []))
    sizes = sorted((sum(_len(d['roads'][i]['pts']) for i in ids) for ids in comps), reverse=True)
    print('%d components; biggest %s km; %d islands below the keep limit (%.1f km together)' %
          (len(comps), [round(s / 1000.0, 1) for s in sizes[:5]], len(info), sum(x[0] for x in info) / 1000.0))
    for length, cl, ids in sorted(info, reverse=True)[:8]:
        r = d['roads'][ids[0]]; p = r['pts'][len(r['pts']) // 2]
        print('  island %.0f m, classes %s, %d roads, near (%.0f, %.0f)' % (length, cl, len(ids), p[0], p[1]))


if __name__ == '__main__':
    main()
