"""Connectivity of a road network JSON (roads + junction pads): components per class limit, biggest one, the small ones.
usage: python -X utf8 -I net_connect.py <network.json> [maxcls=2] [list_n=15]
Roads are joined where they share a node key (a / b) or a junction pad (arms). Lengths are game metres."""
import json, sys, math, collections

path = sys.argv[1]
maxcls = int(sys.argv[2]) if len(sys.argv) > 2 else 2
list_n = int(sys.argv[3]) if len(sys.argv) > 3 else 15
use_all = len(sys.argv) > 4 and sys.argv[4] == 'all'      # components over every class, lengths counted for classes <= maxcls only
d = json.load(open(path, encoding='utf-8'))
roads = d['roads']
uid_of = {}
for i, r in enumerate(roads):
    uid_of[int(r.get('uid', i))] = i

par = list(range(len(roads)))


def find(a):
    while par[a] != a:
        par[a] = par[par[a]]
        a = par[a]
    return a


def union(a, b):
    a, b = find(a), find(b)
    if a != b:
        par[a] = b


def length(r):
    p = r['pts']
    return sum(math.hypot(p[k + 1][0] - p[k][0], p[k + 1][1] - p[k][1]) for k in range(len(p) - 1))


node = {}
for i, r in enumerate(roads):
    for key in (tuple(r['a']), tuple(r['b'])):
        if key in node:
            union(i, node[key])
        else:
            node[key] = i
# the ends of roads that touch (same position within 1.5 m) also count: the plugin snaps them
grid = collections.defaultdict(list)
for i, r in enumerate(roads):
    for k in (0, -1):
        x, y = r['pts'][k][0], r['pts'][k][1]
        grid[(int(x // 3), int(y // 3))].append((i, x, y))
for (gx, gy), lst in grid.items():
    for dx in (-1, 0, 1):
        for dy in (-1, 0, 1):
            other = grid.get((gx + dx, gy + dy))
            if not other: continue
            for (i, x, y) in lst:
                for (j, u, v) in other:
                    if i < j and math.hypot(x - u, y - v) <= 1.5:
                        union(i, j)
for jn in d.get('junctions', []):
    arms = [uid_of.get(int(a[0])) for a in jn.get('arms', [])]
    arms = [a for a in arms if a is not None]
    for a in arms[1:]:
        union(arms[0], a)

comp = collections.defaultdict(lambda: [0, 0.0, []])
for i, r in enumerate(roads):
    c = comp[find(i)]
    if int(r['cls']) > maxcls:
        if use_all: c[2]      # the component exists even when none of its roads counts
        continue
    c[0] += 1
    c[1] += length(r)
    c[2].append(i)
tot = sum(c[1] for c in comp.values())
print('%s: classes <= %d: %d roads, %.0f km, %d components' % (path, maxcls, sum(c[0] for c in comp.values()), tot / 1000.0, len(comp)))
comp = {k: v for k, v in comp.items() if v[2]}
big = sorted(comp.values(), key=lambda c: -c[1])
cum = 0.0
for k, c in enumerate(big[:list_n]):
    cum += c[1]
    r0 = roads[c[2][0]]
    xs = [roads[i]['pts'][0][0] for i in c[2]]
    ys = [roads[i]['pts'][0][1] for i in c[2]]
    refs = collections.Counter(roads[i].get('ref', '') for i in c[2] if roads[i].get('ref'))
    print('  #%d: %5d roads %7.1f km (%.0f%%)  centre (%.0f, %.0f)  refs %s' % (k + 1, c[0], c[1] / 1000.0, 100.0 * c[1] / max(tot, 1), sum(xs) / len(xs), sum(ys) / len(ys), dict(refs.most_common(4))))
small = [c for c in comp.values() if c[1] < 1000.0]
print('  components under 1 km: %d (%.1f km together)' % (len(small), sum(c[1] for c in small) / 1000.0))
