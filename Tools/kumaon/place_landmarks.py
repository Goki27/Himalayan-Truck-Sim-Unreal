"""Step 3b of the Kumaon map build: where each landmark stands.

For every site in landmark_sites.json: find the nearest road (kumaon_roads.json), set the landmark back from it by the
road's half width + shoulder + the model's half size + 4 m on the side of the real site (or the gentler side when the
site is on the road), at the road's height, facing the road. carve.py flattens a terrace there (radius = footprint),
ue_place_landmarks.py puts the model on it. Writes Data/Generated/landmark_placements.json.
"""
import json, math, os, sys
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import geo, mapspec as ms

OUT = os.path.join(geo.ROOT, 'Data', 'Generated')
# model per site and its footprint half size (m); sites without their own model use the generic temple
MODELS = {'LM_KainchiDham': ('LM_KainchiDham', 11.0)}
GENERIC = ('KIT_HinduTemple', 14.5)


def main():
    sites = json.load(open(os.path.join(OUT, 'landmark_sites.json')))
    roads = json.load(open(os.path.join(OUT, 'kumaon_roads.json')))['roads']
    z = np.load(os.path.join(OUT, 'kumaon_base_z.npy'), mmap_mode='r')
    pts = []; meta = []
    for ri, r in enumerate(roads):
        for k, p in enumerate(r['pts']):
            pts.append(p); meta.append((ri, k))
    P = np.asarray(pts)
    out = []
    for name, (sx, sy) in sites.items():
        model, half = MODELS.get(name, GENERIC)
        d = np.hypot(P[:, 0] - sx, P[:, 1] - sy); i = int(np.argmin(d))
        rx, ry, rz = P[i]; ri, k = meta[i]; road = roads[ri]
        a = np.asarray(road['pts'][max(0, k - 2)]); b = np.asarray(road['pts'][min(len(road['pts']) - 1, k + 2)])
        t = (b - a)[:2]; t /= max(1e-6, np.hypot(*t)); n = np.array([-t[1], t[0]])          # normal to the road
        back = road['width'] * 0.5 + 1.5 + half + 4.0
        side = np.sign(np.dot([sx - rx, sy - ry], n)) if d[i] > 3.0 else 0.0
        if side == 0.0:
            # on the road: pick the side whose ground is closer to the road height (less earthwork)
            def ground(px, py):
                ii = int(round((px - ms.LS_CORNER) / ms.LS_QUAD_M)); jj = int(round((py - ms.LS_CORNER) / ms.LS_QUAD_M))
                return float(z[jj, ii])
            g1 = ground(rx + n[0] * back, ry + n[1] * back); g2 = ground(rx - n[0] * back, ry - n[1] * back)
            side = 1.0 if abs(g1 - rz) <= abs(g2 - rz) else -1.0
        x, y = rx + n[0] * back * side, ry + n[1] * back * side
        yaw = math.degrees(math.atan2(ry - y, rx - x))           # facing the road (Unreal yaw: +X = 0, +Y = 90)
        out.append(dict(name=name, model=model, x=round(float(x), 2), y=round(float(y), 2), z=round(float(rz), 2),
                        yaw=round(yaw, 1), r=round(half + 2.0, 1), road=road['ref'], road_dist=round(float(d[i]), 1)))
        print(f"{name:22s} {model:16s} at {x:8.1f} {y:8.1f} z {rz:6.1f} m, beside {road['ref'] or 'road'} (site was {d[i]:.0f} m from it)")
    json.dump(out, open(os.path.join(OUT, 'landmark_placements.json'), 'w'), indent=1)


if __name__ == '__main__':
    main()
