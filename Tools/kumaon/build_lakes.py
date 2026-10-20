"""Step 8 of the Kumaon map build: lakes and reservoirs from OpenStreetMap as Unreal Water-plugin lakes.

Closed natural=water ways (water = lake / pond / reservoir / basin; river areas and canals are not lakes) of at least
MIN_AREA_HA real inside Kumaon + the border buffer. The polygon is compressed to game space (Naini Lake becomes about
75 x 25 m, like ETS2's lakes); the water level is the 15th percentile of the natural ground along the shore minus 0.2 m
(it never floods the shore); depth 2.5 m game for 10 ha and up, else 1.5 m. carve.py cuts the bed. Writes
Data/Generated/kumaon_lakes.json: {lakes: [{name, z, depth, area_ha, pts: [[x, y], ...]}]} (open ring, game metres).
"""
import json, math, os, sys
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import geo, mapspec as ms
from build_roads import kumaon_mask, douglas_peucker

OUT = geo.GEN
MIN_AREA_HA = 1.0


def main():
    inside = kumaon_mask()
    r = json.load(open(geo.water_json(), encoding='utf-8'))
    z = np.load(os.path.join(OUT, 'kumaon_base_z.npy'), mmap_mode='r')
    def ground(x, y):
        i = np.clip(((np.asarray(x) - ms.LS_CORNER) / ms.LS_QUAD_M).round().astype(int), 0, ms.LS_SIZE - 1)
        j = np.clip(((np.asarray(y) - ms.LS_CORNER) / ms.LS_QUAD_M).round().astype(int), 0, ms.LS_SIZE - 1)
        return np.asarray(z[j, i], np.float64)
    lakes = []
    for e in r['elements']:
        t = e.get('tags', {})
        if e['type'] != 'way' or t.get('natural') != 'water': continue
        if t.get('water', 'lake') not in ('lake', 'pond', 'reservoir', 'basin'): continue
        g = e.get('geometry', [])
        if len(g) < 4 or (g[0]['lat'], g[0]['lon']) != (g[-1]['lat'], g[-1]['lon']): continue
        lat = np.array([p['lat'] for p in g]); lon = np.array([p['lon'] for p in g])
        x, y = geo.to_xy(lat, lon)
        if not inside(x, y).any(): continue
        lim = (ms.LS_SIZE - 1) * ms.LS_QUAD_M * 0.5 * ms.H_SCALE - 60.0
        if np.mean((np.abs(x) < lim) & (np.abs(y) < lim)) < 0.9: continue     # a lake that mostly lies beyond the landscape belongs to the neighbouring map
        area = abs(np.sum(x[:-1] * y[1:] - x[1:] * y[:-1])) / 2
        if area < MIN_AREA_HA * 1e4: continue
        gx, gy = ms.real_xy_to_game(x, y)
        p = douglas_peucker(np.stack([gx, gy], 1), 1.0)
        if np.allclose(p[0], p[-1]): p = p[:-1]
        if len(p) < 3: continue
        # shore ground sampled every 2 m along the ring
        ring = np.vstack([p, p[:1]])
        seg = np.hypot(*np.diff(ring, axis=0).T); n = np.maximum(1, (seg / 2.0).astype(int))
        sx = np.concatenate([np.linspace(ring[k, 0], ring[k + 1, 0], n[k], endpoint=False) for k in range(len(seg))])
        sy = np.concatenate([np.linspace(ring[k, 1], ring[k + 1, 1], n[k], endpoint=False) for k in range(len(seg))])
        level = float(np.percentile(ground(sx, sy), 15)) - 0.2
        area_ha = area / 1e4
        name = (t.get('name:en') or t.get('name') or '').strip()
        lakes.append(dict(name=name, z=round(level, 2), depth=2.5 if area_ha >= 10 else 1.5, area_ha=round(area_ha, 1),
                          pts=[[round(float(a), 2), round(float(b), 2)] for a, b in p]))
    lakes.sort(key=lambda l: -l['area_ha'])
    json.dump(dict(lakes=lakes), open(os.path.join(OUT, 'kumaon_lakes.json'), 'w'))
    print(f'{len(lakes)} lakes; largest: ' + ', '.join(f"{l['name'] or '?'} {l['area_ha']:.0f} ha" for l in lakes[:8]))


if __name__ == '__main__':
    main()
