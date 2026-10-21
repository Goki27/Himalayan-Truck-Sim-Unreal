"""gap_hist.py <tag> [maxcls=4] [min_km=0.3] : for every component of the road graph (class <= maxcls) outside the biggest one, the distance to the nearest road of ANOTHER component (point to point,
road points every ~6 m), as a histogram; and the 25 biggest gaps' ends. Shows how many of the pieces are separated by a short gap (a processing artefact) and how many by a long one."""
import json, math, sys, collections
S = 'D:/HimalayanTruckSim_UE/scratch/uk_out/'
tag = sys.argv[1]
maxcls = int(sys.argv[2]) if len(sys.argv) > 2 else 4
min_km = float(sys.argv[3]) if len(sys.argv) > 3 else 0.3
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
big = length.most_common(1)[0][0]
print('%d roads, %d components, biggest %.1f km' % (len(roads), len(length), length[big] / 1000))
# points of every road every ~6 m
GP = 40.0
pg = collections.defaultdict(list)
pts_of = collections.defaultdict(list)
for i, r in enumerate(roads):
    c = find(i)
    p = r['pts']
    acc = 0.0
    last = None
    for q in p:
        if last is None or math.hypot(q[0] - last[0], q[1] - last[1]) >= 6.0:
            pg[(int(q[0] // GP), int(q[1] // GP))].append((c, q)); pts_of[c].append(q); last = q
def nearest_other(c, q, maxd=1500.0):
    best = (maxd, None)
    cx, cy = int(q[0] // GP), int(q[1] // GP)
    for rad in range(0, int(maxd // GP) + 1):
        for dx in range(-rad, rad + 1):
            for dy in range(-rad, rad + 1):
                if max(abs(dx), abs(dy)) != rad: continue
                for (c2, f) in pg.get((cx + dx, cy + dy), ()):
                    if c2 == c: continue
                    dd = math.hypot(q[0] - f[0], q[1] - f[1])
                    if dd < best[0]: best = (dd, f)
        if best[1] is not None and best[0] <= rad * GP: break
    return best
res = []
for c, ln in length.items():
    if c == big or ln < min_km * 1000: continue
    bd = (1e9, None, None)
    for q in pts_of[c][::3] + pts_of[c][-1:]:
        dd, f = nearest_other(c, q)
        if dd < bd[0]: bd = (dd, q, f)
    res.append((bd[0], ln, bd[1], bd[2]))
res.sort()
bins = [30, 60, 100, 200, 400, 800, 1500]
cnt = collections.Counter()
for dd, ln, q, f in res:
    for b in bins:
        if dd <= b: cnt[b] += 1; break
    else: cnt['more'] += 1
print('components >= %.1f km: %d; nearest other component within: %s' % (min_km, len(res), ', '.join('%s m: %d' % (b, cnt[b]) for b in bins) + ', more: %d' % cnt['more']))
print('km of road in components whose gap is <= 100 m: %.1f; <= 200 m: %.1f; all: %.1f' % (sum(ln for dd, ln, _, _ in res if dd <= 100) / 1000, sum(ln for dd, ln, _, _ in res if dd <= 200) / 1000, sum(ln for _, ln, _, _ in res) / 1000))
for dd, ln, q, f in res[-25:][::-1] if False else res[:25]:
    print('  gap %5.0f m, piece %5.2f km: (%.0f,%.0f) -> (%.0f,%.0f)' % (dd, ln / 1000, q[0], q[1], f[0], f[1]))
