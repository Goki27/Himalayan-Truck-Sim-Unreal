"""Connectivity of the roads with one ref (or a class limit) in a network json, with the gaps between the pieces.
usage: python -X utf8 -I ref_connect.py <network.json> <ref> [join_m=1.5]
Prints the components of that ref (length, bounding box, ends) and, for each, the nearest end of ANY other road (class <= 2) and the distance."""
import json, sys, math, collections

path, ref = sys.argv[1], sys.argv[2]
join = float(sys.argv[3]) if len(sys.argv) > 3 else 1.5
d = json.load(open(path, encoding='utf-8'))
roads = d['roads']
sel = [i for i, r in enumerate(roads) if r.get('ref', '') == ref]
print('%s: %d roads with ref %r' % (path, len(sel), ref))
par = {i: i for i in sel}


def find(a):
    while par[a] != a:
        par[a] = par[par[a]]
        a = par[a]
    return a


def union(a, b):
    a, b = find(a), find(b)
    if a != b: par[a] = b


def length(r):
    p = r['pts']
    return sum(math.hypot(p[k + 1][0] - p[k][0], p[k + 1][1] - p[k][1]) for k in range(len(p) - 1))


grid = collections.defaultdict(list)
for i in sel:
    for k in (0, -1):
        x, y = roads[i]['pts'][k][0], roads[i]['pts'][k][1]
        grid[(int(x // 4), int(y // 4))].append((i, x, y))
for (gx, gy), lst in grid.items():
    for dx in (-1, 0, 1):
        for dy in (-1, 0, 1):
            for (i, x, y) in lst:
                for (j, u, v) in grid.get((gx + dx, gy + dy), ()):
                    if i < j and math.hypot(x - u, y - v) <= join: union(i, j)
# a junction pad joins the roads that arm it
uid_idx = {int(r.get('uid', i)): i for i, r in enumerate(roads)}
for jn in d.get('junctions', []):
    m = [uid_idx.get(int(a[0])) for a in jn.get('arms', [])]
    m = [a for a in m if a in par]
    for a in m[1:]: union(m[0], a)
comp = collections.defaultdict(list)
for i in sel: comp[find(i)].append(i)
rows = []
for ids in comp.values():
    L = sum(length(roads[i]) for i in ids)
    xs = [p[0] for i in ids for p in roads[i]['pts']]
    ys = [p[1] for i in ids for p in roads[i]['pts']]
    rows.append((L, ids, (min(xs), min(ys), max(xs), max(ys))))
rows.sort(key=lambda r: -r[0])
tot = sum(r[0] for r in rows)
print('%d components, %.1f km total; biggest %.1f km' % (len(rows), tot / 1000, rows[0][0] / 1000 if rows else 0))
# the free ends of every component (an end that no other road of the network touches within join)
allgrid = collections.defaultdict(list)
for i, r in enumerate(roads):
    for k in (0, -1):
        allgrid[(int(r['pts'][k][0] // 4), int(r['pts'][k][1] // 4))].append((i, r['pts'][k][0], r['pts'][k][1]))
padarms = set()
for jn in d.get('junctions', []):
    for a in jn.get('arms', []): padarms.add((int(a[0]), int(a[1])))
for L, ids, bb in rows[:12]:
    ends = []
    for i in ids:
        r = roads[i]
        for side, k in ((0, 0), (1, -1)):
            if (int(r.get('uid', i)), side) in padarms: continue
            x, y = r['pts'][k][0], r['pts'][k][1]
            touch = 0
            for dx in (-1, 0, 1):
                for dy in (-1, 0, 1):
                    for (j, u, v) in allgrid.get((int(x // 4) + dx, int(y // 4) + dy), ()):
                        if j != i and math.hypot(x - u, y - v) <= join: touch += 1
            if touch == 0: ends.append((x, y, i, side))
    print('  %.2f km  %d roads  bbox (%.0f,%.0f)-(%.0f,%.0f)  free ends: %s' % (L / 1000, len(ids), bb[0], bb[1], bb[2], bb[3], [(round(e[0]), round(e[1])) for e in ends[:6]]))
    # nearest road end of anything else
    for (x, y, i, side) in ends[:4]:
        best = None
        for j, r in enumerate(roads):
            if j in ids or int(r['cls']) > 2: continue
            for k in (0, -1):
                dd = math.hypot(x - r['pts'][k][0], y - r['pts'][k][1])
                if best is None or dd < best[0]: best = (dd, j, r.get('ref', ''), int(r['cls']))
        print('      free end (%.0f, %.0f): nearest other main-road end %.1f m away (road %d ref %r class %d)' % (x, y, best[0], best[1], best[2], best[3]))
