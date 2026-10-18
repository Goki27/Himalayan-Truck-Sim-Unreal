"""Step 5 of the Kumaon map build: road furniture along the RoadBuilder roads.

  BRO parapets   1.0 m blocks with 1.6 m gaps on a road edge wherever the ground 3 m outside the edge lies more than
                 1.5 m below the road (valley side, embankments). Never on the carriageway (they stand on the shoulder's
                 outer edge, rule R8). Not on bridge spans (the bridge rails are there).
  km stones      along NH / SH / other roads every KM_GAME_M (one real km compressed 1:19 is ~53 m; that would look
                 like a fence, so stones stand every 5 real km = ~263 m and show the real km in the label later)
  bridges        from kumaon_bridges.json (build_bridges.py): a 10 m deck unit scaled to the span and road width, a rail
                 along each deck edge, a pier every ~12 m down to the river bed (scaled in Z)
Reads kumaon_rb_geometry.json (RoadBuilder export) and kumaon_carved_z.npy, writes kumaon_furniture.json:
  {mesh: [[x, y, z, yaw] or [x, y, z, yaw, sx, sy, sz], ...]} in game metres / degrees.
"""
import json, math, os, sys
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import geo, mapspec as ms

OUT = os.path.join(geo.ROOT, 'Data', 'Generated')
PARAPET_PITCH = 2.6           # 1.0 m block + 1.6 m gap
DROP_M = 1.5
KM_GAME_M = 5000.0 / ms.H_SCALE
DECK_UNIT_M = 10.0            # SM_HTS_BridgeDeck / SM_HTS_BridgeRail / SM_HTS_BridgePier unit sizes
DECK_DEPTH_M = 1.0
PIER_UNIT_M = 10.0
PIER_PITCH_M = 12.0


def resample(p, step):
    p = np.asarray(p, np.float64)
    d = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(p[:, :2], axis=0).T))])
    if d[-1] < step: return p[:1], d[:1]
    t = np.arange(0, d[-1], step)
    return np.stack([np.interp(t, d, p[:, k]) for k in range(3)], 1), t


def main():
    z = np.load(os.path.join(OUT, 'kumaon_carved_z.npy'), mmap_mode='r')
    def ground(x, y):
        i = np.clip(((np.asarray(x) - ms.LS_CORNER) / ms.LS_QUAD_M).round().astype(int), 0, ms.LS_SIZE - 1)
        j = np.clip(((np.asarray(y) - ms.LS_CORNER) / ms.LS_QUAD_M).round().astype(int), 0, ms.LS_SIZE - 1)
        return np.asarray(z[j, i])
    roads = json.load(open(os.path.join(OUT, 'kumaon_rb_geometry.json')))['roads']
    br_path = os.path.join(OUT, 'kumaon_bridges.json')
    bridges = json.load(open(br_path)) if os.path.exists(br_path) else []
    spans = {}
    for b in bridges: spans.setdefault(b['road'], []).append(b)
    parapets, stones = [], []
    for ri, r in enumerate(roads):
        if r.get('junction_link') or len(r['c']) < 4: continue
        c = np.asarray(r['c'])
        def on_bridge(x, y):
            return any(math.hypot(b['x'] - x, b['y'] - y) <= b['span'] * 0.5 + 1.0 for b in spans.get(ri, ()))
        for edge_key in ('l', 'r'):
            e = r[edge_key]
            if len(e) < 4: continue
            pts, _ = resample(e, PARAPET_PITCH)
            if len(pts) < 3: continue
            tang = np.gradient(pts[:, :2], axis=0); tang /= np.maximum(1e-6, np.hypot(tang[:, 0], tang[:, 1]))[:, None]
            # outward = away from the centre line
            near = np.array([c[np.argmin(np.hypot(c[:, 0] - p[0], c[:, 1] - p[1]))] for p in pts])
            nrm = np.stack([-tang[:, 1], tang[:, 0]], 1)
            sgn = np.sign(np.sum((pts[:, :2] - near[:, :2]) * nrm, axis=1)); sgn[sgn == 0] = 1
            out = nrm * sgn[:, None]
            g_out = ground(pts[:, 0] + out[:, 0] * 3.0, pts[:, 1] + out[:, 1] * 3.0)
            drop = pts[:, 2] - g_out
            for k in np.where(drop > DROP_M)[0]:
                if spans.get(ri) and on_bridge(pts[k, 0], pts[k, 1]): continue
                x, y = pts[k, 0] + out[k, 0] * 0.35, pts[k, 1] + out[k, 1] * 0.35
                yaw = math.degrees(math.atan2(tang[k, 1], tang[k, 0]))
                parapets.append([round(float(x), 2), round(float(y), 2), round(float(pts[k, 2]) - 0.05, 2), round(yaw, 1)])
        # km stones on the left edge
        e = r['l'] if len(r['l']) > 3 else None
        if e is not None:
            pts, d = resample(e, KM_GAME_M)
            for k in range(1, len(pts)):
                a = pts[k - 1]; b = pts[k]; t = b[:2] - a[:2]; L = max(1e-6, float(np.hypot(*t))); t /= L
                n = np.array([-t[1], t[0]])
                near = c[np.argmin(np.hypot(c[:, 0] - b[0], c[:, 1] - b[1]))]
                if np.dot(b[:2] - near[:2], n) < 0: n = -n
                x, y = b[0] + n[0] * 0.9, b[1] + n[1] * 0.9
                if spans.get(ri) and on_bridge(x, y): continue
                stones.append([round(float(x), 2), round(float(y), 2), round(float(ground(np.array([x]), np.array([y]))[0]), 2),
                               round(math.degrees(math.atan2(n[1], n[0])) + 90.0, 1)])
    # bridges: deck, two rails, piers
    decks, rails, piers = [], [], []
    for b in bridges:
        width = max(4.0, b['width'] if b['width'] > 0 else 6.0)
        yaw = b['yaw']; a = math.radians(yaw); t = np.array([math.cos(a), math.sin(a)]); n = np.array([-t[1], t[0]])
        ztop = b['z'] - 0.05
        decks.append([round(b['x'], 2), round(b['y'], 2), round(ztop, 2), yaw, round(b['span'] / DECK_UNIT_M, 3), round(width + 0.6, 3), 1.0])
        for s in (-1, 1):
            rx, ry = b['x'] + n[0] * s * (width / 2 + 0.2), b['y'] + n[1] * s * (width / 2 + 0.2)
            rails.append([round(rx, 2), round(ry, 2), round(ztop, 2), yaw, round(b['span'] / DECK_UNIT_M, 3), 1.0, 1.0])
        npier = int(b['span'] // PIER_PITCH_M)
        for k in range(npier):
            u = (k + 1) / (npier + 1) - 0.5
            px, py = b['x'] + t[0] * u * b['span'], b['y'] + t[1] * u * b['span']
            g = float(ground(np.array([px]), np.array([py]))[0])
            h = ztop - DECK_DEPTH_M - g + 1.0                      # one metre into the bed
            if h < 0.5: continue
            piers.append([round(px, 2), round(py, 2), round(ztop - DECK_DEPTH_M, 2), yaw, 1.0, round(width - 1.0, 3), round(h / PIER_UNIT_M, 3)])
    # two files: small furniture is distance-culled in the editor command, bridges never
    json.dump({'SM_HTS_BRO_Parapet': parapets, 'SM_HTS_KmStone_NH': stones}, open(os.path.join(OUT, 'kumaon_furniture.json'), 'w'))
    json.dump({'SM_HTS_BridgeDeck': decks, 'SM_HTS_BridgeRail': rails, 'SM_HTS_BridgePier': piers},
              open(os.path.join(OUT, 'kumaon_bridges_furniture.json'), 'w'))
    print(f'parapets {len(parapets)} ({len(parapets) * PARAPET_PITCH / 1000:.1f} km of protected edge), km stones {len(stones)}, '
          f'bridges {len(decks)} with {len(piers)} piers')


if __name__ == '__main__':
    main()
