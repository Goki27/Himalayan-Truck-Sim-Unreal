"""Writes the inputs of the plugin's buildings stage into Data/Regions/<region>/:
  building_places.json  the places of the map (kumaon_places.json) with two size hints from OpenStreetMap: how many buildings are mapped around the place (bld) and how many shops, banks, hotels,
                        restaurants, fuel stations ... (com), counted within a real radius that follows the type of the place
  building_pois.json    the marketplaces and bus stations of OpenStreetMap in game metres (shops stand in rows there)
  building_kits.json    the buildings the placer may use: the footprint of every mesh (measured in the editor with StaticMesh.get_bounds, pivot at the bottom centre), how they are weighted in the hills and on
                        the plains, the wall colours, the hue shifts of the walls of the blue and green kits, the limits of the ground under them
Usage: HTS_REGION=uttarakhand python -X utf8 -I Tools/kumaon/export_building_inputs.py"""
import collections, json, math, os, sys
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import geo

GEN = geo.GEN
REG = os.path.join(geo.ROOT, 'Data', 'Regions', geo.REGION)
RAWOSM = os.path.join(geo.RAW, 'osm', geo.REGION)
TYPES = ('city', 'town', 'suburb', 'village', 'hamlet', 'isolated_dwelling', 'locality')
REAL_R = {'city': 3000.0, 'town': 1500.0, 'suburb': 800.0, 'village': 500.0, 'hamlet': 250.0, 'isolated_dwelling': 120.0, 'locality': 300.0}     # real metres
COMMERCIAL = ('marketplace', 'restaurant', 'bank', 'hotel', 'fuel', 'cafe', 'bus_station', 'post_office', 'guest_house')
MARKET_KINDS = ('marketplace', 'bus_station')

# wall colours as sRGB multipliers of the white parts of the texture (the material multiplies them in linear space)
PALE = [[1.00, 0.97, 0.90], [1.00, 0.93, 0.76], [1.00, 0.95, 0.66], [0.84, 0.94, 0.80], [0.80, 0.90, 1.00], [1.00, 0.83, 0.86], [1.00, 0.86, 0.72], [0.95, 0.82, 0.55], [0.88, 0.86, 0.95], [0.93, 0.86, 0.72]]
NEUTRAL = [[1.00, 1.00, 1.00], [1.00, 0.96, 0.90], [0.92, 0.98, 1.00], [0.98, 0.92, 0.85]]
HUES = [0.0, 0.08, -0.12, -0.22, 0.30, 0.42]
VILLAGE = '/Game/HimalayanTruckSim/Indian/Village/'
KITS = [
    dict(mesh='SM_IN_House_Village_B', kind='house', half=[4.18, 5.68], height=6.5, weight_hill=1.0, weight_plain=0.3, max_cut=3.0, wall_mode=0, tints=PALE),
    dict(mesh='SM_IN_House_Village_C', kind='house', half=[4.11, 4.08], height=5.0, weight_hill=0.9, weight_plain=0.5, max_cut=3.0, wall_mode=2, tints=NEUTRAL),
    dict(mesh='SM_IN_House_Plains_A', kind='house', half=[5.02, 6.03], height=6.5, weight_hill=0.0, weight_plain=1.0, max_cut=3.0, wall_mode=0, tints=PALE),
    dict(mesh='SM_IN_Shop_TinShed_A', kind='shop', half=[2.92, 2.98], height=3.6, weight_hill=0.8, weight_plain=0.6, max_cut=2.0, wall_mode=1, tints=NEUTRAL, hue_shifts=HUES),
    dict(mesh='SM_IN_Shop_Kirana_A', kind='shop', half=[3.83, 2.71], height=4.0, weight_hill=0.7, weight_plain=0.9, max_cut=2.0, wall_mode=1, tints=NEUTRAL, hue_shifts=HUES),
    dict(mesh='SM_IN_Shop_TeaStall_A', kind='stall', half=[1.24, 0.57], height=3.2, weight_hill=0.5, weight_plain=0.4, max_range=0.35, terrace=False, wall_mode=0, tints=PALE,
         setback=[0.1, 1.0], max_offset=2.5, cull=450.0),
]


def cell_index(x, y, cell):
    return (np.floor(x / cell).astype(np.int64) + 100000) * 200003 + (np.floor(y / cell).astype(np.int64) + 100000)


class Counter:
    """Counts points within a radius of a place (grid of 500 m cells, exact distance)."""
    def __init__(self, x, y, cell=500.0):
        self.x = x; self.y = y; self.cell = cell
        key = cell_index(x, y, cell)
        self.order = np.argsort(key, kind='stable')
        ks = key[self.order]
        u, st = np.unique(ks, return_index=True)
        en = np.append(st[1:], len(ks))
        self.slices = {int(k): (int(a), int(b)) for k, a, b in zip(u, st, en)}

    def count(self, cx, cy, r):
        c = self.cell
        ids = []
        for gx in range(int(math.floor((cx - r) / c)), int(math.floor((cx + r) / c)) + 1):
            for gy in range(int(math.floor((cy - r) / c)), int(math.floor((cy + r) / c)) + 1):
                s = self.slices.get((gx + 100000) * 200003 + (gy + 100000))
                if s: ids.append(self.order[s[0]:s[1]])
        if not ids: return 0
        i = np.concatenate(ids)
        return int(((self.x[i] - cx) ** 2 + (self.y[i] - cy) ** 2 <= r * r).sum())


def real_xy(lat, lon):
    return (np.asarray(lon) - geo.LON0) * geo.M_PER_DEG_LON, (np.asarray(lat) - geo.LAT0) * geo.M_PER_DEG_LAT


def main():
    os.makedirs(REG, exist_ok=True)
    places = [p for p in json.load(open(os.path.join(GEN, 'kumaon_places.json'), encoding='utf-8'))['places'] if p['type'] in TYPES]
    d = np.load(os.path.join(RAWOSM, 'buildings.npz'))
    bx, by = real_xy(d['lat'], d['lon'])
    bc = Counter(bx, by)
    pois = json.load(open(os.path.join(RAWOSM, 'pois.json'), encoding='utf-8'))['elements']
    com = [e for e in pois if (e.get('tags', {}).get('amenity') or e.get('tags', {}).get('tourism') or e.get('tags', {}).get('shop')) in COMMERCIAL and 'lat' in e]
    cx_, cy_ = real_xy([e['lat'] for e in com], [e['lon'] for e in com])
    cc = Counter(cx_, cy_)
    out = []
    for p in places:
        rx, ry = real_xy(p['lat'], p['lon'])
        r = REAL_R[p['type']]
        out.append(dict(id=str(p['id']), name=p.get('name', ''), type=p['type'], importance=p.get('importance', 4), x=p['x'], y=p['y'], z=p['z'], population=int(p.get('population') or 0),
                        bld=bc.count(float(rx), float(ry), r), com=cc.count(float(rx), float(ry), r)))
    json.dump({'places': out, 'note': 'kumaon_places.json with bld (OpenStreetMap buildings) and com (shops, banks, hotels ... ) counted within a real radius by place type, tools/kumaon/export_building_inputs.py'},
              open(os.path.join(REG, 'building_places.json'), 'w'), separators=(',', ':'))
    mk = []
    for e in pois:
        t = e.get('tags', {})
        k = t.get('amenity')
        if k in MARKET_KINDS and 'lat' in e:
            x, y = geo.to_xy(e['lat'], e['lon'])
            mk.append(dict(kind=k, name=t.get('name', ''), x=round(float(x), 2), y=round(float(y), 2)))
    json.dump({'pois': mk}, open(os.path.join(REG, 'building_pois.json'), 'w'), separators=(',', ':'))
    kits = []
    for k in KITS:
        k = dict(k); k['asset'] = VILLAGE + k['mesh']; kits.append(k)
    json.dump({'kits': kits, 'note': 'footprints measured in the editor (StaticMesh.get_bounds, pivot at the bottom centre, the front looks along +Y); tints are sRGB multipliers'},
              open(os.path.join(REG, 'building_kits.json'), 'w'), indent=1)
    cnt = collections.Counter(p['type'] for p in out)
    big = sorted(out, key=lambda p: -p['bld'])[:5]
    print('%d places %s; %d marketplaces / bus stations; %d kits' % (len(out), dict(cnt), len(mk), len(kits)))
    print('most mapped buildings:', [(p['name'], p['type'], p['bld'], p['com']) for p in big])
    print('places with mapped buildings: %d, with commercial points: %d' % (sum(1 for p in out if p['bld'] > 0), sum(1 for p in out if p['com'] > 0)))


if __name__ == '__main__':
    main()
