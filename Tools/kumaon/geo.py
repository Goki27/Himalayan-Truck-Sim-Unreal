"""Geo helpers for the Kumaon map build: OSM district polygons, local metric projection, raster masks.
Pure numpy (no GDAL). Raw data lives in Data/Raw (see Docs/KUMAON_MAP.md)."""
import json, math, os
import numpy as np

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
RAW = os.path.join(ROOT, 'Data', 'Raw')
KUMAON = ['Almora', 'Bageshwar', 'Champawat', 'Nainital', 'Pithoragarh', 'Udham Singh Nagar']

# local tangent plane centred on Kumaon (equirectangular around the centre: < 0.3 % scale error over the region)
LAT0, LON0 = 29.60, 79.88   # Kumaon (28.72-30.81 N, 78.72-81.05 E) inside the 28-31 N tiles with margins
M_PER_DEG_LAT = 110574.0
M_PER_DEG_LON = 111320.0 * math.cos(math.radians(LAT0))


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
    a = json.load(open(os.path.join(RAW, 'osm', 'admin.json'), encoding='utf-8'))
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
