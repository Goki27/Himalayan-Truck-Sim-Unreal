"""HtsRoads network builder v2: every road class in the OSM data -> one clean game network.

Replaces build_roads.py for the all-roads map (it reuses that file's tested geometry helpers). Input: Data/Raw/osm/roads.json
(trunk, primary, secondary, tertiary, unclassified + links, with their tags). Output: Data/Generated/kumaon_roads_raw.json in
the same format finalize_roads.py reads, with extra per-road fields (class, surface, tunnel, bridge, lanes, ref, name).

Per road: compress 1:19 -> simplify -> smooth (sigma per class) -> resample every 5 m -> drape on the base terrain and fit a
vertical profile within the class's design grade, ends pinned to the shared junction height.
Then the step that matters most for "no overlapping roads": at 1:19 two roads that run 40 m apart in real life are 2 m apart in
the game, so they would lie on top of each other. Roads are laid in priority order (class, then length) onto an occupancy
raster of their corridors; a lower-priority road that runs inside an earlier road's corridor (other than within 16 m of its own
ends, where it legitimately joins) is dropped, so no two roads ever overlap except at true junctions.
Usage: python -I Tools/roads/network.py [--classes 0,1,2,3,4]
"""
import collections, json, math, os, sys, time
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', 'kumaon'))
import geo, mapspec as ms
from roadspec import CLASSES
import build_roads as br

OUT = os.path.join(geo.ROOT, 'Data', 'Generated')
OSM2CLS = {hw: cls for cls, spec in CLASSES.items() for hw in spec['osm']}
STEP_M = br.STEP_M
SIMPLIFY_M = br.SIMPLIFY_M
CELL = 3.0                        # occupancy raster cell (game metres)
JOIN_EXEMPT_M = 16.0              # a road may overlap another within this distance of its own ends (that is a junction)
MIN_KEEP_M = 12.0


def way_tags(t):
    return dict(ref=t.get('ref', ''), name=t.get('name:en') or t.get('name', ''), surface=t.get('surface', ''),
                lanes=t.get('lanes', ''), tunnel=t.get('tunnel', '') in ('yes', 'building_passage', 'avalanche_protector'),
                bridge=t.get('bridge', '') in ('yes', 'viaduct', 'movable', 'covered', 'aqueduct'), oneway=t.get('oneway', ''),
                roundabout=t.get('junction', '') == 'roundabout', tracktype=t.get('tracktype', ''), smoothness=t.get('smoothness', ''))


def merge_chains_kind(segs):
    """br.merge_chains, but only joins segments of the same class AND kind (tunnels and bridges stay their own roads)."""
    for s in segs:
        s['_k'] = (s['cls'], s['dual'], s['tunnel'], s['bridge'], s['surface'])
    ends = collections.defaultdict(list)
    for i, s in enumerate(segs):
        ends[s['a']].append(i); ends[s['b']].append(i)
    used = [False] * len(segs)
    out = []
    def other(s, k): return s['b'] if s['a'] == k else s['a']
    def oriented(s, start):
        if s['a'] == start: return s['lat'], s['lon']
        return s['lat'][::-1], s['lon'][::-1]
    for i, s in enumerate(segs):
        if used[i]: continue
        used[i] = True
        lat, lon = s['lat'], s['lon']; a, b = s['a'], s['b']
        for direction in (0, 1):
            while True:
                tip = b if direction == 0 else a
                nxt = [j for j in ends[tip] if not used[j]]
                if len(ends[tip]) != 2 or len(nxt) != 1 or segs[nxt[0]]['_k'] != s['_k'] or a == b: break
                j = nxt[0]; used[j] = True
                la, lo = oriented(segs[j], tip)
                if direction == 0:
                    lat = np.concatenate([lat, la[1:]]); lon = np.concatenate([lon, lo[1:]]); b = other(segs[j], tip)
                else:
                    lat = np.concatenate([la[::-1][:-1], lat]); lon = np.concatenate([lo[::-1][:-1], lon]); a = other(segs[j], tip)
        o = {k: v for k, v in s.items() if k not in ('lat', 'lon', 'a', 'b', 'keys', '_k')}
        o.update(a=a, b=b, lat=lat, lon=lon)
        out.append(o)
    return out


class Occupancy:
    """Raster of the corridors of the roads accepted so far (owner index, -1 = free)."""

    def __init__(self):
        self.n = int(math.ceil((ms.LS_SIZE - 1) * ms.LS_QUAD_M / CELL)) + 2
        self.owner = np.full((self.n, self.n), -1, np.int32)

    def idx(self, x, y):
        return ((np.asarray(y) - ms.LS_CORNER) / CELL).astype(int), ((np.asarray(x) - ms.LS_CORNER) / CELL).astype(int)

    def test(self, pts, self_id):
        """Owner id at each point (and its 8 neighbours): -1 if free, else the first foreign owner found."""
        j, i = self.idx(pts[:, 0], pts[:, 1])
        out = np.full(len(pts), -1, np.int32)
        ok = (i >= 1) & (i < self.n - 1) & (j >= 1) & (j < self.n - 1)
        for dj in (-1, 0, 1):
            for di in (-1, 0, 1):
                v = np.full(len(pts), -1, np.int32)
                v[ok] = self.owner[j[ok] + dj, i[ok] + di]
                take = (out < 0) & (v >= 0) & (v != self_id)
                out[take] = v[take]
        return out

    def paint(self, pts, radius, rid):
        r = max(1, int(math.ceil(radius / CELL)))
        j, i = self.idx(pts[:, 0], pts[:, 1])
        for dj in range(-r, r + 1):
            for di in range(-r, r + 1):
                if math.hypot(dj, di) > r + 0.5: continue
                jj, ii = j + dj, i + di
                ok = (ii >= 0) & (ii < self.n) & (jj >= 0) & (jj < self.n)
                cur = self.owner[jj[ok], ii[ok]]
                free = cur < 0
                sel = np.flatnonzero(ok)[free]
                self.owner[jj[sel], ii[sel]] = rid


def main():
    t0 = time.time()
    wanted = set(range(6))
    if '--classes' in sys.argv:
        wanted = {int(c) for c in sys.argv[sys.argv.index('--classes') + 1].split(',')}
    inside = br.kumaon_mask()
    raw = json.load(open(os.path.join(geo.RAW, 'osm', 'roads.json'), encoding='utf-8'))
    key = lambda p: (round(p['lat'], 7), round(p['lon'], 7))
    ways = []
    for e in raw['elements']:
        t = e.get('tags', {})
        if e['type'] != 'way' or 'highway' not in t or not e.get('geometry'): continue
        hw = t['highway'].replace('_link', '')
        cls = OSM2CLS.get(hw)
        if cls is None or cls not in wanted: continue
        g = e['geometry']
        lat = np.array([p['lat'] for p in g]); lon = np.array([p['lon'] for p in g])
        x, y = geo.to_xy(lat, lon)
        if not inside(x, y).any(): continue
        dual = False
        if cls <= 2 and t.get('oneway') in ('yes', '1', 'true') and not t['highway'].endswith('_link') and t.get('junction') != 'roundabout':
            if (x[-1] - x[0]) + 0.3 * (y[-1] - y[0]) < 0: continue
            dual = True
        ways.append(dict(cls=cls, dual=dual, keys=[key(p) for p in g], lat=lat, lon=lon, **way_tags(t)))
    print(f'{len(ways)} ways ({time.time() - t0:.0f} s): ' + ', '.join(f'class {c}: {sum(1 for w in ways if w["cls"] == c)}' for c in sorted({w["cls"] for w in ways})))
    deg = collections.Counter()
    for w in ways:
        for k in w['keys']: deg[k] += 1
        deg[w['keys'][0]] += 1; deg[w['keys'][-1]] += 1
    segs = []
    for w in ways:
        start = 0
        base = {k: v for k, v in w.items() if k not in ('keys', 'lat', 'lon')}
        for i in range(1, len(w['keys'])):
            if deg[w['keys'][i]] >= 3 or i == len(w['keys']) - 1:
                segs.append(dict(base, a=w['keys'][start], b=w['keys'][i], lat=w['lat'][start:i + 1], lon=w['lon'][start:i + 1]))
                start = i
    print(f'{len(segs)} raw segments ({time.time() - t0:.0f} s)')
    segs = merge_chains_kind(segs)
    print(f'merged into {len(segs)} roads between junctions ({time.time() - t0:.0f} s)')

    terrain = br.Terrain()
    roads = []
    stats = collections.defaultdict(lambda: dict(real_km=0.0, game_km=0.0, n=0))
    for s in segs:
        spec = CLASSES[s['cls']]
        x, y = geo.to_xy(s['lat'], s['lon'])
        if not inside(x, y).any(): continue
        real_len = float(np.hypot(np.diff(x), np.diff(y)).sum())
        gx, gy = ms.real_xy_to_game(x, y)
        p = np.stack([gx, gy], 1)
        p = br.douglas_peucker(p, SIMPLIFY_M)
        p = br.chaikin(p, 2)
        p = br.smooth_line(p, spec['sigma'])
        p, sdist = br.resample(p, STEP_M)
        if len(p) < 2: continue
        zt = terrain.sample(p[:, 0], p[:, 1])
        za = br.junction_z(s['a'], terrain); zb = br.junction_z(s['b'], terrain)
        if s['tunnel']:
            # a tunnel does not follow the ground: a straight grade between the portals' heights
            zt = np.interp(np.arange(len(p)), [0, len(p) - 1], [za, zb])
        zr = br.fit_profile(zt, STEP_M, spec['grade'], za, zb)
        diff = zr - zt
        steep = np.abs(np.diff(zr)) / STEP_M > spec['grade'] * 1.02 if len(zr) > 1 else np.zeros(1, bool)
        st = stats[s['cls']]
        st['real_km'] += real_len / 1000; st['game_km'] += sdist[-1] / 1000; st['n'] += 1
        w = spec['width'] * (2.0 if s['dual'] else 1.0)
        roads.append(dict(cls=s['cls'], ref=s['ref'], name=s['name'], dual=s['dual'], width=w, real_m=round(real_len, 1),
                          needs_switchbacks=bool(steep.any()), a=list(s['a']), b=list(s['b']),
                          surface=s['surface'], lanes=s['lanes'], tunnel=bool(s['tunnel']), bridge=bool(s['bridge']),
                          roundabout=bool(s['roundabout']), tracktype=s['tracktype'], smoothness=s['smoothness'],
                          pts=[[round(float(a), 2), round(float(b), 2), round(float(c), 2)] for a, b, c in zip(p[:, 0], p[:, 1], zr)],
                          max_cut=round(float(-diff.min()), 2), max_fill=round(float(diff.max()), 2)))
    print(f'{len(roads)} roads built ({time.time() - t0:.0f} s)')

    # ---- remove overlaps: priority = class, then length
    order = sorted(range(len(roads)), key=lambda i: (roads[i]['cls'], -roads[i]['real_m']))
    occ = Occupancy()
    kept = []
    dropped = collections.Counter(); dropped_km = collections.Counter(); kept_km = collections.Counter()
    for rid in order:
        r = roads[rid]
        p = np.asarray(r['pts'])
        # test on a 2.5 m resample of the centre line
        d = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(p[:, :2], axis=0).T))])
        L = float(d[-1])
        n = max(2, int(L / 2.5) + 1)
        t = np.linspace(0, L, n)
        q = np.stack([np.interp(t, d, p[:, 0]), np.interp(t, d, p[:, 1])], 1)
        owner = occ.test(q, rid)
        inner = (t > JOIN_EXEMPT_M) & (t < L - JOIN_EXEMPT_M)
        bad = float(np.mean((owner[inner] >= 0))) if inner.any() else 0.0
        if inner.any() and bad > 0.15 and r['cls'] > 0:
            dropped[r['cls']] += 1; dropped_km[r['cls']] += L / 1000
            continue
        kept.append(r)
        kept_km[r['cls']] += L / 1000
        half = r['width'] * 0.5 + CLASSES[r['cls']]['shoulder'] + 0.8
        occ.paint(q, half, rid)
    print('overlap removal: kept %d roads, dropped %d (%s)' % (len(kept), sum(dropped.values()),
          ', '.join('%s: %d roads / %.0f km' % (CLASSES[c]['name'], dropped[c], dropped_km[c]) for c in sorted(dropped))))
    for c in sorted(stats):
        st = stats[c]
        print(f"class {c} {CLASSES[c]['name']}: {st['n']} roads, real {st['real_km']:.0f} km -> game {st['game_km']:.1f} km (1:{st['real_km'] / max(st['game_km'], 1e-6):.0f}), kept {kept_km[c]:.1f} km")
    json.dump(dict(roads=kept, junctions=[], step_m=STEP_M, note='game metres; x east, y south, z road surface'),
              open(os.path.join(OUT, 'kumaon_roads_raw.json'), 'w'))
    print(f'{len(kept)} roads written to kumaon_roads_raw.json ({time.time() - t0:.0f} s)')


if __name__ == '__main__':
    main()
