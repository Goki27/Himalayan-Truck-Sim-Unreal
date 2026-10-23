"""Geo helpers for the Kumaon map build: OSM district polygons, local metric projection, raster masks.
Pure numpy (no GDAL). Raw data lives in Data/Raw (see Docs/KUMAON_MAP.md)."""
import json, math, os
import numpy as np

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
RAW = os.path.join(ROOT, 'Data', 'Raw')
KUMAON = ['Almora', 'Bageshwar', 'Champawat', 'Nainital', 'Pithoragarh', 'Udham Singh Nagar']

# The world is a set of 309 km maps (Data/Regions/regions.json). HTS_REGION picks the one the tools work on; without it the tools build the first map, Kumaon, exactly as before.
REGION = os.environ.get('HTS_REGION', 'kumaon')
if REGION == 'kumaon':
    # local tangent plane centred on Kumaon (equirectangular around the centre). Measured in Docs/MAP_ACCURACY.md: north-south is 0.25 % short (110574 m is the length of a degree at the equator,
    # 110852 m at 30 N) and east-west drifts with the cosine of the latitude: -0.8 / +1.2 % over Kumaon's 28.7-30.8 N, +-1.4 % over the 309 km Uttarakhand square
    LAT0, LON0 = 29.60, 79.88   # Kumaon (28.72-30.81 N, 78.72-81.05 E) inside the 28-31 N tiles with margins
    DISTRICTS = KUMAON
    RAWOSM = os.path.join(RAW, 'osm')
    GEN = os.path.join(ROOT, 'Data', 'Generated')
    DEM_BOX = (28, 31, 78, 82)                       # lat min, lat max, lon min, lon max of the height tiles the map needs
else:
    _reg = json.load(open(os.path.join(ROOT, 'Data', 'Regions', 'regions.json'), encoding='utf-8'))['regions'][REGION]
    LAT0, LON0 = _reg['center']
    DISTRICTS = _reg.get('districts', [])             # a region may have none (no district borders in the preview)
    RAWOSM = os.path.join(RAW, 'osm', REGION)
    GEN = os.path.join(ROOT, 'Data', 'Generated', REGION)
    os.makedirs(GEN, exist_ok=True)
    _s, _w, _n, _e = _reg['download_bbox']
    DEM_BOX = (int(math.floor(_s)), int(math.ceil(_n)), int(math.floor(_w)), int(math.ceil(_e)))
GEN = os.environ.get('HTS_GEN') or GEN               # scratch output folder for a check that must not touch the real data
M_PER_DEG_LAT = 110574.0          # equator value; 110852 m at 30 N. Kept as it is: every generated file of the maps built so far depends on it (Docs/MAP_ACCURACY.md: what a switch would cost)
M_PER_DEG_LON = 111320.0 * math.cos(math.radians(LAT0))


def water_json():
    """The OSM file with the rivers and lakes of the region: water.json of a region folder, the old combined roads.json for Kumaon."""
    p = os.path.join(RAWOSM, 'water.json')
    return p if os.path.exists(p) else os.path.join(RAWOSM, 'roads.json')


def to_xy(lat, lon):
    """Real metres east (x) and north (y) of the centre."""
    return (np.asarray(lon) - LON0) * M_PER_DEG_LON, (np.asarray(lat) - LAT0) * M_PER_DEG_LAT


def to_latlon(x, y):
    return LAT0 + np.asarray(y) / M_PER_DEG_LAT, LON0 + np.asarray(x) / M_PER_DEG_LON


def _stitch(ways):
    """Joins way coordinate lists (end to end, either direction) into closed rings."""
    ways = [list(w) for w in ways if len(w) >= 2]
    rings = []
    while ways:
        ring = ways.pop(0)
        changed = True
        while changed and ring[0] != ring[-1]:
            changed = False
            for i, w in enumerate(ways):
                if w[0] == ring[-1]: ring += w[1:]
                elif w[-1] == ring[-1]: ring += w[::-1][1:]
                elif w[-1] == ring[0]: ring = w[:-1] + ring
                elif w[0] == ring[0]: ring = w[::-1][:-1] + ring
                else: continue
                ways.pop(i); changed = True; break
        rings.append(ring)
    return rings


def districts():
    """{name: [ring, ...]} with rings as lists of (lat, lon); outer rings only."""
    a = json.load(open(os.path.join(RAWOSM, 'admin.json'), encoding='utf-8'))
    out = {}
    for e in a['elements']:
        t = e.get('tags', {})
        if e['type'] != 'relation' or t.get('admin_level') != '5':
            continue
        name = (t.get('name:en') or t.get('name') or '').replace(' district', '')
        ways = [[(p['lat'], p['lon']) for p in m['geometry']] for m in e.get('members', [])
                if m.get('type') == 'way' and m.get('role') in ('outer', '') and m.get('geometry')]
        out[name] = _stitch(ways)
    return out


def ring_mask(rings_xy, x0, y0, cell, nx, ny):
    """Boolean raster (ny, nx) of points inside any ring (even-odd), rings in local metres.
    Row 0 is the NORTH edge (y0 is the north edge y, rows go south)."""
    xs = x0 + (np.arange(nx) + 0.5) * cell
    mask = np.zeros((ny, nx), bool)
    for ring in rings_xy:
        rx, ry = np.asarray(ring[0]), np.asarray(ring[1])
        for j in range(ny):
            y = y0 - (j + 0.5) * cell
            x1, y1, x2, y2 = rx[:-1], ry[:-1], rx[1:], ry[1:]
            hit = (y1 > y) != (y2 > y)
            if not hit.any():
                continue
            xc = x1[hit] + (y - y1[hit]) * (x2[hit] - x1[hit]) / (y2[hit] - y1[hit])
            xc.sort()
            inside = np.searchsorted(xc, xs) % 2 == 1
            mask[j] ^= inside
    return mask
