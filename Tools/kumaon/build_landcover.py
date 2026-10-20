"""Land cover raster of a map from OpenStreetMap: forests, scrub, meadows, fields, built-up land, bare rock, wetland (environment phase).

Reads <region raw folder>/landcover.json (Tools/osm/pbf_extract.py: closed ways and multipolygon outer rings with landuse / natural / leisure tags) and writes
Data/Generated/<region>/kumaon_landcover.npy: uint8 RES x RES over the whole landscape (row 0 = north, like the biome texture), and kumaon_landcover.json with the share of each class.
Classes: 0 not mapped, 1 forest / wood, 2 scrub / heath, 3 grass / meadow / park, 4 farmland / orchard, 5 built-up (residential, commercial, industrial, military ...), 6 bare (rock, scree, sand, quarry,
landfill), 7 wetland. Painted in this order, so built-up land and bare rock win over forests and fields.
Usage: HTS_REGION=uttarakhand python -I Tools/kumaon/build_landcover.py
"""
import json, os, sys, time
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import geo, mapspec as ms

OUT = geo.GEN
RES = 4096
NAMES = ['not mapped', 'forest', 'scrub', 'grass', 'farmland', 'built-up', 'bare', 'wetland']
LANDUSE = {'forest': 1, 'meadow': 3, 'grass': 3, 'village_green': 3, 'recreation_ground': 3, 'farmland': 4, 'orchard': 4, 'vineyard': 4, 'plant_nursery': 4, 'farmyard': 4, 'allotments': 4,
           'flowerbed': 3, 'residential': 5, 'commercial': 5, 'industrial': 5, 'retail': 5, 'construction': 5, 'brownfield': 5, 'greenfield': 3, 'military': 5, 'religious': 5, 'cemetery': 5,
           'landfill': 6, 'quarry': 6, 'reservoir': 0, 'basin': 0}
NATURAL = {'wood': 1, 'scrub': 2, 'heath': 2, 'fell': 2, 'grassland': 3, 'bare_rock': 6, 'scree': 6, 'sand': 6, 'shingle': 6, 'beach': 6, 'rock': 6, 'wetland': 7}
LEISURE = {'park': 3, 'garden': 3, 'nature_reserve': 0, 'golf_course': 3, 'pitch': 3, 'stadium': 5}
PAINT_ORDER = [3, 2, 4, 1, 7, 6, 5]                  # first painted = lowest priority


def klass(t):
    for key, table in (('landuse', LANDUSE), ('natural', NATURAL), ('leisure', LEISURE)):
        v = t.get(key)
        if v in table and table[v]:
            return table[v]
    return 0


def fill(img, px, py, value):
    """Even-odd scanline fill of the polygon (pixel coordinates) into img (rows = y)."""
    n = len(px)
    if n < 3:
        return
    r0 = max(int(np.floor(py.min())), 0); r1 = min(int(np.ceil(py.max())), img.shape[0] - 1)
    if r1 < r0:
        return
    x1, y1 = px, py
    x2, y2 = np.roll(px, -1), np.roll(py, -1)
    for r in range(r0, r1 + 1):
        y = r + 0.5
        hit = (y1 > y) != (y2 > y)
        if not hit.any():
            continue
        xc = x1[hit] + (y - y1[hit]) * (x2[hit] - x1[hit]) / (y2[hit] - y1[hit])
        xc.sort()
        for a in range(0, len(xc) - 1, 2):
            c0 = max(int(np.ceil(xc[a] - 0.5)), 0); c1 = min(int(np.floor(xc[a + 1] - 0.5)), img.shape[1] - 1)
            if c1 >= c0:
                img[r, c0:c1 + 1] = value


def main():
    t0 = time.time()
    src = os.path.join(geo.RAWOSM, 'landcover.json')
    if not os.path.exists(src):
        raise SystemExit('no landcover.json in %s (run Tools/osm/pbf_extract.py first)' % geo.RAWOSM)
    d = json.load(open(src, encoding='utf-8'))
    extent = (ms.LS_SIZE - 1) * ms.LS_QUAD_M
    per_class = {c: [] for c in range(1, 8)}
    n = 0
    for e in d['elements']:
        c = klass(e.get('tags', {}))
        g = e.get('geometry')
        if c == 0 or not g or len(g) < 4:
            continue
        lat = np.array([p['lat'] for p in g]); lon = np.array([p['lon'] for p in g])
        x, y = geo.to_xy(lat, lon)
        gx, gy = ms.real_xy_to_game(x, y)
        px = (gx - ms.LS_CORNER) / extent * RES
        py = (gy - ms.LS_CORNER) / extent * RES
        if px.max() < 0 or py.max() < 0 or px.min() > RES or py.min() > RES:
            continue
        per_class[c].append((px, py))
        n += 1
    print('%d polygons inside the landscape (%.0f s): %s' % (n, time.time() - t0, {NAMES[c]: len(v) for c, v in per_class.items()}), flush=True)
    img = np.zeros((RES, RES), np.uint8)
    for c in PAINT_ORDER:
        # large polygons first inside a class, so that small ones inside them stay visible
        polys = sorted(per_class[c], key=lambda p: -((p[0].max() - p[0].min()) * (p[1].max() - p[1].min())))
        for px, py in polys:
            fill(img, px, py, c)
        print('  painted %-9s %6d polygons (%.0f s)' % (NAMES[c], len(polys), time.time() - t0), flush=True)
    np.save(os.path.join(OUT, 'kumaon_landcover.npy'), img)
    share = {NAMES[c]: round(float((img == c).mean()), 4) for c in range(8)}
    json.dump(share, open(os.path.join(OUT, 'kumaon_landcover.json'), 'w'), indent=1)
    print('land cover raster %d^2 (%.2f m/texel): %s (%.0f s)' % (RES, extent / RES, share, time.time() - t0))


if __name__ == '__main__':
    main()
