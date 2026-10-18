"""Step 7 of the Kumaon map build: bridges where a RoadBuilder road crosses a river.

Every crossing of a road centre line (kumaon_rb_geometry.json) with a river spline (kumaon_rivers.json) where the road
runs more than CLEAR_M above the water is a bridge: span = river width + 2 x BANK_M along the road. carve.py leaves the
valley alone under the span; the deck and piers are instanced by place_furniture.py. Crossings lower than CLEAR_M are
fords / causeways and get no bridge. Writes kumaon_bridges.json: [{road, x, y, z, yaw, span, width, river, drop}].
"""
import json, math, os, sys
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import geo

OUT = os.path.join(geo.ROOT, 'Data', 'Generated')
BANK_M = 4.0
CLEAR_M = 1.0


def seg_cross(a0, a1, b0, b1):
    """All (i, j, t, u) where segment i of polyline A crosses segment j of polyline B (vectorised, 2D)."""
    d1 = a1 - a0; d2 = b1 - b0
    den = d1[:, None, 0] * d2[None, :, 1] - d1[:, None, 1] * d2[None, :, 0]
    ok = np.abs(den) > 1e-9
    w = b0[None, :, :] - a0[:, None, :]
    with np.errstate(divide='ignore', invalid='ignore'):
        t = (w[..., 0] * d2[None, :, 1] - w[..., 1] * d2[None, :, 0]) / den
        u = (w[..., 0] * d1[:, None, 1] - w[..., 1] * d1[:, None, 0]) / den
    hit = ok & (t >= 0) & (t <= 1) & (u >= 0) & (u <= 1)
    i, j = np.nonzero(hit)
    return i, j, t[i, j], u[i, j]


def main():
    roads = json.load(open(os.path.join(OUT, 'kumaon_rb_geometry.json')))['roads']
    rivers = json.load(open(os.path.join(OUT, 'kumaon_rivers.json')))['rivers']
    rb = [(np.asarray(r['c'], np.float64), np.asarray(r['l'], np.float64), np.asarray(r['r'], np.float64)) for r in roads]
    bridges = []
    for rv in rivers:
        p = np.asarray(rv['pts'], np.float64); P = p[:, :2]
        lo, hi = P.min(0) - 5, P.max(0) + 5
        for ri, (c, l, r_) in enumerate(rb):
            if len(c) < 2 or roads[ri].get('junction_link'): continue
            C = c[:, :2]
            if (C.max(0) < lo).any() or (C.min(0) > hi).any(): continue
            i, j, t, u = seg_cross(C[:-1], C[1:], P[:-1], P[1:])
            for ii, jj, tt, uu in zip(i, j, t, u):
                x, y = C[ii] + tt * (C[ii + 1] - C[ii])
                zr = c[ii, 2] + tt * (c[ii + 1, 2] - c[ii, 2])
                zw = p[jj, 2] + uu * (p[jj + 1, 2] - p[jj, 2])
                if zr - zw < CLEAR_M: continue
                d = C[ii + 1] - C[ii]; yaw = math.degrees(math.atan2(d[1], d[0]))
                width = 0.0
                if len(l) and len(r_):
                    width = float(np.min(np.hypot(l[:, 0] - x, l[:, 1] - y)) + np.min(np.hypot(r_[:, 0] - x, r_[:, 1] - y)))
                span = rv['width'] + 2 * BANK_M
                # merge with a crossing of the same road closer than one span (meanders)
                for b in bridges:
                    if b['road'] == ri and math.hypot(b['x'] - x, b['y'] - y) < max(b['span'], span):
                        b['span'] = max(b['span'], span + math.hypot(b['x'] - x, b['y'] - y)); b['drop'] = max(b['drop'], zr - zw); break
                else:
                    bridges.append(dict(road=ri, x=round(float(x), 2), y=round(float(y), 2), z=round(float(zr), 2), yaw=round(yaw, 1),
                                        span=round(float(span), 1), width=round(width, 2), river=rv['name'], drop=round(float(zr - zw), 2)))
    json.dump(bridges, open(os.path.join(OUT, 'kumaon_bridges.json'), 'w'), indent=0)
    spans = [b['span'] for b in bridges]
    print(f'{len(bridges)} bridges; span {min(spans) if spans else 0:.0f}-{max(spans) if spans else 0:.0f} m, '
          f'drop over water {np.median([b["drop"] for b in bridges]) if bridges else 0:.1f} m median')


if __name__ == '__main__':
    main()
