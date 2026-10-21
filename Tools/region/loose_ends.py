"""loose_ends.py <network.json> [maxcls=2] : the loose ends (an end that is no arm of a pad and touches no other road end within 3.5 m) of the main roads and what lies within reach of each:
a pad (distance from its edge), another road's end, the side of another road. Says which join rule is missing."""
import json, math, sys, collections
path = sys.argv[1]
maxcls = int(sys.argv[2]) if len(sys.argv) > 2 else 2
d = json.load(open(path))
roads = [r for r in d['roads'] if len(r['pts']) >= 2]
armed = set()
for j in d['junctions']:
    if len(j['arms']) >= 2:
        for a in j['arms']: armed.add((a[0], a[1]))
G = 24.0
pg = collections.defaultdict(list)
for j in d['junctions']:
    pg[(int(j['x'] // G), int(j['y'] // G))].append(j)
eg = collections.defaultdict(list)
for i, r in enumerate(roads):
    for k in (0, 1):
        e = r['pts'][0] if k == 0 else r['pts'][-1]
        eg[(int(e[0] // 8), int(e[1] // 8))].append((i, k, e))
sg = collections.defaultdict(list)
for i, r in enumerate(roads):
    p = r['pts']
    for a, b in zip(p[:-1], p[1:]):
        for gx in range(int(min(a[0], b[0]) // 8), int(max(a[0], b[0]) // 8) + 1):
            for gy in range(int(min(a[1], b[1]) // 8), int(max(a[1], b[1]) // 8) + 1):
                sg[(gx, gy)].append((i, a, b))
cats = collections.Counter(); ex = collections.defaultdict(list)
tot = 0
for i, r in enumerate(roads):
    if r['cls'] > maxcls: continue
    for k in (0, 1):
        if (r['uid'], k) in armed: continue
        e = r['pts'][0] if k == 0 else r['pts'][-1]
        touch = False
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                for (i2, k2, f) in eg.get((int(e[0] // 8) + dx, int(e[1] // 8) + dy), ()):
                    if i2 != i and math.hypot(e[0] - f[0], e[1] - f[1]) <= 3.5: touch = True
        if touch: continue
        tot += 1
        # pad within reach
        bp = 1e9
        for dx in (-2, -1, 0, 1, 2):
            for dy in (-2, -1, 0, 1, 2):
                for j in pg.get((int(e[0] // G) + dx, int(e[1] // G) + dy), ()):
                    dd = math.hypot(e[0] - j['x'], e[1] - j['y']) - j['r']
                    if dd < bp: bp = dd
        # side of another road within reach
        bs = 1e9
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                for (i2, a, b) in sg.get((int(e[0] // 8) + dx, int(e[1] // 8) + dy), ()):
                    if i2 == i: continue
                    abx, aby = b[0] - a[0], b[1] - a[1]
                    L2 = abx * abx + aby * aby
                    t = max(0.0, min(1.0, ((e[0] - a[0]) * abx + (e[1] - a[1]) * aby) / L2)) if L2 > 1e-9 else 0.0
                    dd = math.hypot(e[0] - (a[0] + abx * t), e[1] - (a[1] + aby * t))
                    if dd < bs: bs = dd
        cat = 'pad within 8 m of its edge' if bp <= 8 else 'road side within 8 m' if bs <= 8 else 'pad within 25 m' if bp <= 25 else 'road side within 25 m' if bs <= 25 else 'nothing within 25 m'
        cats[cat] += 1
        if len(ex[cat]) < 6: ex[cat].append((r['cls'], r.get('ref', ''), round(e[0]), round(e[1]), round(bp, 1), round(bs, 1)))
print('%d loose ends of class <= %d' % (tot, maxcls))
for c, n in cats.most_common(): print('  %-28s %5d   e.g. %s' % (c, n, ex[c][:3]))
