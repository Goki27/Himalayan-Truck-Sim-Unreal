"""comp_ends.py <tag> <town> [maxcls=4] : the component of the road graph that holds a town, its free ends with the plugin's note why they stayed free, and the nearest road of ANOTHER component
(distance in plan and in height) - which breaks keep the town away from the rest of the network."""
import json, math, sys, collections
S = 'D:/HimalayanTruckSim_UE/scratch/uk_out/'
tag, town = sys.argv[1], sys.argv[2]
maxcls = int(sys.argv[3]) if len(sys.argv) > 3 else 4
d = json.load(open(S + tag + '/net_prepared.json'))
q = json.load(open(S + tag + '/quality.json'))['defects']
notes = [e for e in q if e['kind'] == 'free_end' and e['stage'] == 'network']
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
armed = set()
for j in d['junctions']:
    prev = None
    for a in j['arms']:
        i = byuid.get(a[0])
        if i is None: continue
        armed.add((a[0], a[1]))
        if prev is not None: union(prev, i)
        prev = i
G = 4.0
grid = collections.defaultdict(list)
for i, r in enumerate(roads):
    for k, e in ((0, r['pts'][0]), (1, r['pts'][-1])):
        grid[(int(e[0] // G), int(e[1] // G))].append((i, k, e))
touch = set()
for (cx, cy), lst in list(grid.items()):
    for dx in (-1, 0, 1):
        for dy in (-1, 0, 1):
            for (i, k, e) in lst:
                for (i2, k2, f) in grid.get((cx + dx, cy + dy), ()):
                    if i != i2 and math.hypot(e[0] - f[0], e[1] - f[1]) <= 3.5:
                        union(i, i2); touch.add((i, k))
P = json.load(open('D:/HimalayanTruckSim_UE/HimalayanTruckSim/Data/Generated/uttarakhand/kumaon_places.json'))['places']
t = [p for p in P if p['name'] == town and p['type'] in ('city', 'town')][0]
best = (1e9, None)
for i, r in enumerate(roads):
    for p in r['pts'][::2]:
        dd = math.hypot(p[0] - t['x'], p[1] - t['y'])
        if dd < best[0]: best = (dd, i)
comp = find(best[1])
members = [i for i in range(len(roads)) if find(i) == comp]
tot = sum(sum(math.hypot(roads[i]['pts'][k + 1][0] - roads[i]['pts'][k][0], roads[i]['pts'][k + 1][1] - roads[i]['pts'][k][1]) for k in range(len(roads[i]['pts']) - 1)) for i in members)
print('%s (%.0f, %.0f): nearest road %.0f m, component of %d roads, %.2f km' % (town, t['x'], t['y'], best[0], len(members), tot / 1000))
# the other components' points
GP = 30.0
pg = collections.defaultdict(list)
for i, r in enumerate(roads):
    c = find(i)
    if c == comp: continue
    last = None
    for p in r['pts']:
        if last is None or math.hypot(p[0] - last[0], p[1] - last[1]) >= 5.0:
            pg[(int(p[0] // GP), int(p[1] // GP))].append((i, p)); last = p
def near(p, maxd=800.0):
    b = (maxd, None, None)
    cx, cy = int(p[0] // GP), int(p[1] // GP)
    for rad in range(0, int(maxd // GP) + 1):
        for dx in range(-rad, rad + 1):
            for dy in range(-rad, rad + 1):
                if max(abs(dx), abs(dy)) != rad: continue
                for (i, f) in pg.get((cx + dx, cy + dy), ()):
                    dd = math.hypot(p[0] - f[0], p[1] - f[1])
                    if dd < b[0]: b = (dd, i, f)
        if b[1] is not None and b[0] <= rad * GP: break
    return b
CLS = ['NH', 'SH', 'MDR', 'ODR', 'VIL', 'TRK']
for i in members:
    r = roads[i]
    for k in (0, 1):
        if (i, k) in touch or (r['uid'], k) in armed: continue
        e = r['pts'][0] if k == 0 else r['pts'][-1]
        note = ''
        for n in notes:
            if abs(n['x'] - e[0]) < 2.5 and abs(n['y'] - e[1]) < 2.5: note = n['reason'][:150]; break
        dd, i2, f = near(e)
        o = ('nearest other road: %s %s at %.0f m plan, dz %+.1f' % (CLS[roads[i2]['cls']], roads[i2].get('ref', ''), dd, f[2] - e[2])) if i2 is not None else 'no other road within 800 m'
        print('  free end of %s %-8s uid %d at (%.0f,%.0f,%.1f): %s | %s' % (CLS[r['cls']], r.get('ref', ''), r['uid'], e[0], e[1], e[2], o, note))
