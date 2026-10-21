"""town_connect.py <tag> [maxcls=2] : the main roads (class <= maxcls) of a plugin run as a graph (road ends within 3.5 m and junction arms are joined); prints the biggest components and, for the
towns and cities of the places layer, the component of the nearest main road and the distance to it - which towns are connected to which by main roads."""
import json, math, sys, collections
S = 'D:/HimalayanTruckSim_UE/scratch/uk_out/'
tag = sys.argv[1]
maxcls = int(sys.argv[2]) if len(sys.argv) > 2 else 2
d = json.load(open(tag if tag.endswith('.json') else S + tag + '/net_prepared.json'))
roads = [r for r in d['roads'] if len(r['pts']) >= 2 and r['cls'] <= maxcls]
byuid = {r['uid']: i for i, r in enumerate(roads)}
par = list(range(len(roads)))
def find(a):
    while par[a] != a:
        par[a] = par[par[a]]; a = par[a]
    return a
def union(a, b):
    a, b = find(a), find(b)
    if a != b: par[a] = b
for j in d['junctions']:
    prev = None
    for a in j['arms']:
        i = byuid.get(a[0])
        if i is None: continue
        if prev is not None: union(prev, i)
        prev = i
G = 4.0
grid = collections.defaultdict(list)
for i, r in enumerate(roads):
    for e in (r['pts'][0], r['pts'][-1]):
        grid[(int(e[0] // G), int(e[1] // G))].append((i, e))
for (cx, cy), lst in list(grid.items()):
    for dx in (-1, 0, 1):
        for dy in (-1, 0, 1):
            for (i, e) in lst:
                for (k, f) in grid.get((cx + dx, cy + dy), ()):
                    if i != k and math.hypot(e[0] - f[0], e[1] - f[1]) <= 3.5: union(i, k)
length = collections.Counter()
for i, r in enumerate(roads):
    p = r['pts']
    length[find(i)] += sum(math.hypot(p[k + 1][0] - p[k][0], p[k + 1][1] - p[k][1]) for k in range(len(p) - 1))
comps = length.most_common()
print('%d main roads, %d components; biggest: %s' % (len(roads), len(comps), ', '.join('%.1f km' % (v / 1000) for _, v in comps[:8])))
cid = {c: n for n, (c, _) in enumerate(comps)}
# nearest main road point of each place
P = json.load(open('D:/HimalayanTruckSim_UE/HimalayanTruckSim/Data/Generated/uttarakhand/kumaon_places.json'))['places']
towns = [p for p in P if p['type'] in ('city', 'town')]
pg = collections.defaultdict(list)
for i, r in enumerate(roads):
    for q in r['pts'][::2]:
        pg[(int(q[0] // 50), int(q[1] // 50))].append((i, q))
rows = []
for t in towns:
    best = (1e9, None)
    cx, cy = int(t['x'] // 50), int(t['y'] // 50)
    for rad in (1, 2, 4, 8):
        for dx in range(-rad, rad + 1):
            for dy in range(-rad, rad + 1):
                for (i, q) in pg.get((cx + dx, cy + dy), ()):
                    dd = math.hypot(q[0] - t['x'], q[1] - t['y'])
                    if dd < best[0]: best = (dd, i)
        if best[1] is not None: break
    if best[1] is None: rows.append((t['name'], t['type'], None, None)); continue
    rows.append((t['name'], t['type'], cid[find(best[1])], best[0]))
keys = sys.argv[3].split(',') if len(sys.argv) > 3 else None
if keys:
    for n, ty, c, dd in rows:
        if n in keys: print('%-12s %-5s component %s (%s km), nearest main road %s m' % (n, ty, c, '%.1f' % (comps[c][1] / 1000) if c is not None else '-', '%.0f' % dd if dd is not None else '-'))
    sys.exit(0)
by = collections.defaultdict(list)
for n, ty, c, dd in rows: by[c].append((n, ty, dd))
for c in sorted(by, key=lambda c: (c is None, c)):
    print('component %s (%.1f km): %d places: %s' % (c, (comps[c][1] / 1000) if c is not None else 0, len(by[c]), ', '.join('%s%s' % (n, '' if dd is None or dd < 150 else ' (%.0f m)' % dd) for n, ty, dd in by[c][:30])))
