"""Step 6 of the Kumaon map build: rivers from OpenStreetMap as Unreal Water-plugin river splines.

Named rivers (waterway=river) inside Kumaon + the border buffer are joined into long polylines, compressed to game space,
smoothed, and laid in the valley floor: each point snaps to the lowest ground within 12 m sideways and the profile is
forced to run downhill. Width: real rivers are 20-150 m wide but valleys shrink 19x, so the game width is
clamp(class width / 3, 5, 24) m. Writes Data/Generated/kumaon_rivers.json: [{name, pts: [[x, y, z, width]], ...}].
"""
import json, math, os, sys, collections
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import geo, mapspec as ms
from build_roads import kumaon_mask, douglas_peucker, chaikin, resample

OUT = geo.GEN
MAJOR = {'Kali': 90, 'Sharda': 120, 'Gori': 60, 'Saryu': 60, 'Ramganga': 70, 'Kosi': 55, 'Gaula': 50, 'Pindar': 50,
         'Ladhiya': 35, 'Dhauliganga': 45, 'Gomti': 30, 'Panar': 30, 'Jakandi': 25}


def main():
    inside = kumaon_mask()
    r = json.load(open(geo.water_json(), encoding='utf-8'))
    z = np.load(os.path.join(OUT, 'kumaon_base_z.npy'), mmap_mode='r')      # natural terrain: carve.py cuts the bed later
    def ground(x, y):
        i = np.clip(((np.asarray(x) - ms.LS_CORNER) / ms.LS_QUAD_M).round().astype(int), 0, ms.LS_SIZE - 1)
        j = np.clip(((np.asarray(y) - ms.LS_CORNER) / ms.LS_QUAD_M).round().astype(int), 0, ms.LS_SIZE - 1)
        return np.asarray(z[j, i], np.float64)
    by_name = collections.defaultdict(list)
    for e in r['elements']:
        t = e.get('tags', {})
        if e['type'] != 'way' or t.get('waterway') != 'river': continue
        name = (t.get('name:en') or t.get('name') or '').split(' (')[0].replace(' River', '').replace(' Nadi', '').strip()
        lat = np.array([p['lat'] for p in e['geometry']]); lon = np.array([p['lon'] for p in e['geometry']])
        x, y = geo.to_xy(lat, lon)
        if not inside(x, y).any(): continue
        # a river that leaves the landscape is cut at its border (each run inside is its own piece): a region map takes every river of the square
        lim = (ms.LS_SIZE - 1) * ms.LS_QUAD_M * 0.5 * ms.H_SCALE - 60.0
        inland = (np.abs(x) < lim) & (np.abs(y) < lim)
        i = 0
        while i < len(inland):
            if not inland[i]: i += 1; continue
            j = i
            while j + 1 < len(inland) and inland[j + 1]: j += 1
            if j > i: by_name[name or '?'].append(np.stack([x[i:j + 1], y[i:j + 1]], 1))
            i = j + 1
    rivers = []
    for name, parts in by_name.items():
        width_real = next((w for k, w in MAJOR.items() if k.lower() in name.lower()), 20)
        width = float(np.clip(width_real / 3.0, 5.0, 24.0))
        for part in parts:
            gx, gy = ms.real_xy_to_game(part[:, 0], part[:, 1])
            p = np.stack([gx, gy], 1)
            p = douglas_peucker(p, 6.0); p = chaikin(p, 2); p, s = resample(p, 25.0)
            if len(p) < 4 or s[-1] < 150: continue
            # snap sideways to the valley floor
            for k in range(1, len(p) - 1):
                t = p[k + 1] - p[k - 1]; t /= max(1e-6, np.hypot(*t)); n = np.array([-t[1], t[0]])
                offs = np.linspace(-12, 12, 13)
                cand = p[k][None, :] + offs[:, None] * n[None, :]
                p[k] = cand[int(np.argmin(ground(cand[:, 0], cand[:, 1])))]
            g = ground(p[:, 0], p[:, 1]); zz = g - 0.4
            if zz[0] < zz[-1]: p = p[::-1]; zz = zz[::-1]; g = g[::-1]   # flow downhill
            for k in range(1, len(zz)): zz[k] = max(min(zz[k], zz[k - 1]), g[k] - 6.0)   # monotone, never > 6 m under ground
            rivers.append(dict(name=name, width=width, pts=[[round(float(a), 2), round(float(b), 2), round(float(c), 2), width] for (a, b), c in zip(p, zz)]))
    json.dump(dict(rivers=rivers), open(os.path.join(OUT, 'kumaon_rivers.json'), 'w'))
    total = sum(sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(rv['pts'], rv['pts'][1:])) for rv in rivers)
    names = collections.Counter(rv['name'] for rv in rivers)
    print(f'{len(rivers)} river splines, {total / 1000:.1f} km game; largest: {names.most_common(10)}')


if __name__ == '__main__':
    main()
