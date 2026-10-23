"""The numbered-road skeleton of a region: every OpenStreetMap way of class 0-2 (trunk, primary, secondary and their links), and every lower way that carries a highway number (NH / SH / MDR in its ref),
built exactly as network.py builds a road (same dual-carriageway rule, border cut, chains, simplify / smooth / resample, terrain profile) but WITHOUT the overlap removal and without the lower classes.
So it is the complete and connected main-road network of the data (the OSM data is: Data/Raw/osm/<region> holds one piece of trunk / primary / secondary ways that reaches every place of the map),
and the plugin takes back from it what the thinning of the chain cut out (HtsWorldGen: HtsNetworkOps::RestoreMainRoads, register row I112; Docs/ROAD_CONNECTIVITY.md).
Roads that share an OSM node end at the very same point (a and b are the node keys, as in kumaon_roads_raw.json); there are no cut pieces, so no fake keys.
Output: Data/Generated/<region>/kumaon_roads_numbered.json (layout of kumaon_roads_raw.json, plus "uid"; a slip road has "link": true and "|link" at the end of its surface text, the plugin's loader reads that one).
Usage: HTS_REGION=<region> python -I Tools/roads/numbered_roads.py      (needs Data/Raw/osm/<region>/roads.json and Data/Generated/<region>/kumaon_base_z.npy; about 1 minute)"""
import collections, json, os, re, sys, time
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', 'kumaon'))
import network as nw
import geo, mapspec as ms
import build_roads as br
from roadspec import CLASSES

NUMREF = re.compile(r'(?:^|[^A-Z])(NH|SH|MDR)', re.I)


def main():
    t0 = time.time()
    inside = br.kumaon_mask()
    raw = json.load(open(os.path.join(geo.RAWOSM, 'roads.json'), encoding='utf-8'))
    key = lambda p: (round(p['lat'], 7), round(p['lon'], 7))
    ways = []
    for e in raw['elements']:
        t = e.get('tags', {})
        if e['type'] != 'way' or 'highway' not in t or not e.get('geometry'): continue
        link = t['highway'].endswith('_link')
        cls = nw.OSM2CLS.get(t['highway'].replace('_link', ''))
        if cls is None or (cls > 2 and not NUMREF.search(t.get('ref', ''))): continue
        g = e['geometry']
        lat = np.array([p['lat'] for p in g]); lon = np.array([p['lon'] for p in g])
        x, y = geo.to_xy(lat, lon)
        if not inside(x, y).any(): continue
        inland = (np.abs(x) < nw.HALF_REAL_M) & (np.abs(y) < nw.HALF_REAL_M)
        if not inland.all():
            best = (0, 0, 0); i = 0; n = len(inland)
            while i < n:
                if not inland[i]: i += 1; continue
                j = i
                while j + 1 < n and inland[j + 1]: j += 1
                if j - i > best[0]: best = (j - i, i, j)
                i = j + 1
            if best[0] < 1: continue
            i0, i1 = best[1], best[2] + 1
            g = g[i0:i1]; lat = lat[i0:i1]; lon = lon[i0:i1]; x = x[i0:i1]; y = y[i0:i1]
            if not inside(x, y).any(): continue
        dual = False
        if cls <= 2 and t.get('oneway') in ('yes', '1', 'true') and not link and t.get('junction') != 'roundabout':
            if (x[-1] - x[0]) + 0.3 * (y[-1] - y[0]) < 0: continue
            dual = True
        w = dict(cls=cls, dual=dual, keys=[key(p) for p in g], lat=lat, lon=lon, **nw.way_tags(t))
        if link: w['surface'] = w['surface'] + '|link'            # keeps slip roads apart from the carriageway in the chain merge
        ways.append(w)
    print(f'{len(ways)} numbered ways ({time.time() - t0:.0f} s): ' + ', '.join(f'class {c}: {sum(1 for w in ways if w["cls"] == c)}' for c in sorted({w["cls"] for w in ways})))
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
    segs = nw.merge_chains_kind(segs)
    print(f'{len(segs)} roads between junctions ({time.time() - t0:.0f} s)')
    terrain = br.Terrain()
    roads = []
    for s in segs:
        spec = CLASSES[s['cls']]
        link = s['surface'].endswith('|link')
        s['surface'] = s['surface'][:-5] if link else s['surface']
        x, y = geo.to_xy(s['lat'], s['lon'])
        if not inside(x, y).any(): continue
        real_len = float(np.hypot(np.diff(x), np.diff(y)).sum())
        gx, gy = ms.real_xy_to_game(x, y)
        p = np.stack([gx, gy], 1)
        p = br.douglas_peucker(p, nw.SIMPLIFY_M)
        p = br.chaikin(p, 2)
        p = br.smooth_line(p, spec['sigma'])
        p, _ = br.resample(p, nw.STEP_M)
        if len(p) < 2: continue
        zt = terrain.sample(p[:, 0], p[:, 1])
        za = br.junction_z(s['a'], terrain); zb = br.junction_z(s['b'], terrain)
        if s['tunnel'] or s['bridge']:
            zt = np.interp(np.arange(len(p)), [0, len(p) - 1], [za, zb])
        zr = br.fit_profile(zt, nw.STEP_M, spec['grade'], za, zb)
        r = dict(uid=len(roads), cls=s['cls'], ref=s['ref'], name=s['name'], dual=s['dual'], width=spec['width'] * (2.0 if s['dual'] else 1.0), real_m=round(real_len, 1),
                 a=list(s['a']), b=list(s['b']), surface=s['surface'] + ('|link' if link else ''), lanes=s['lanes'], tunnel=bool(s['tunnel']), bridge=bool(s['bridge']), roundabout=bool(s['roundabout']),
                 tracktype=s['tracktype'], smoothness=s['smoothness'], link=bool(link),
                 pts=[[round(float(a), 2), round(float(b), 2), round(float(c), 2)] for a, b, c in zip(p[:, 0], p[:, 1], zr)])
        roads.append(r)
    km = collections.Counter()
    for r in roads: km[r['cls']] += sum(np.hypot(np.diff([q[0] for q in r['pts']]), np.diff([q[1] for q in r['pts']]))) / 1000
    print(f'{len(roads)} roads, game km by class: ' + ', '.join(f'{CLASSES[c]["name"]} {v:.1f}' for c, v in sorted(km.items())) + f' ({time.time() - t0:.0f} s)')
    out = os.path.join(geo.GEN, 'kumaon_roads_numbered.json')
    json.dump(dict(roads=roads, junctions=[], step_m=nw.STEP_M, note='game metres; x east, y south, z road surface; the numbered-road skeleton, no overlap removal'), open(out, 'w'))
    print('written', out)


if __name__ == '__main__':
    main()
