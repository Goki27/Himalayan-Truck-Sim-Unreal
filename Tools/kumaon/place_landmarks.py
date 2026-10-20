"""Step 3b of the Kumaon map build: where each landmark stands.

For every site in landmark_sites.json: find the roads near it (kumaon_roads_prepared.json of the plugin when the region has one, else kumaon_roads.json) and set the landmark back from one of
them on the side and at the distance that suits it best: at the road's height, facing the road, the terrace the carve flattens (flat disc of the landmark radius + 3.2 m) clear of every road
(shoulders and verge included, so the terrace never covers a lane: it used to turn 37 roads into buried / floating spots on the Uttarakhand map), the least earthwork (natural ground under the
disc against the road height), and as close to the real site as that allows. carve.py / the plugin carve flatten the terrace, ue_landmarks_region.py puts the model on it.
Writes Data/Generated/<region>/landmark_placements.json.
"""
import json, math, os, sys
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import geo, mapspec as ms

OUT = geo.GEN
# model per site and its footprint half size (m); sites without their own model use the generic temple
MODELS = {'LM_KainchiDham': ('LM_KainchiDham', 11.0)}
GENERIC = ('KIT_HinduTemple', 14.5)
FLAT_EXTRA_M = 1.0 + 2.2                 # the plugin carve: flat disc = radius + JunctionExtraM + DrainM
CLEAR_M = 4.0                            # kept clear between the flat disc and the verge of any road


def main():
    sites = json.load(open(os.path.join(OUT, 'landmark_sites.json')))
    rp = os.path.join(OUT, 'kumaon_roads_prepared.json')                       # the plugin's prepared network (what is really built), when the region has one
    roads = json.load(open(rp if os.path.exists(rp) else os.path.join(OUT, 'kumaon_roads.json')))['roads']
    mp = os.path.join(OUT, 'landmark_models.json')                              # per site model of a region (landmarks.json 'model'); the others use the generic temple
    if os.path.exists(mp):
        for nm, md in json.load(open(mp)).items(): MODELS.setdefault(nm, (md, MODELS.get(md, GENERIC)[1]))
    z = np.load(os.path.join(OUT, 'kumaon_base_z.npy'), mmap_mode='r')
    pts = []; meta = []
    for ri, r in enumerate(roads):
        half = r['width'] * 0.5 + 1.5 + 2.2                                    # carriageway + shoulder + verge: what the terrace must not touch
        for k, p in enumerate(r['pts']):
            pts.append(p); meta.append((ri, k, half))
    P = np.asarray(pts); H = np.array([m[2] for m in meta])
    grid = {}
    for i, p in enumerate(P[:, :2]):
        grid.setdefault((int(p[0] // 40), int(p[1] // 40)), []).append(i)

    def road_clearance(x, y, flat):
        """Smallest gap between the flat disc at (x, y) and the verge of any road (negative: the disc covers a road)."""
        best = 1e9
        k = int((flat + 40) // 40) + 1
        for dx in range(-k, k + 1):
            for dy in range(-k, k + 1):
                for i in grid.get((int(x // 40) + dx, int(y // 40) + dy), ()):
                    d = math.hypot(P[i, 0] - x, P[i, 1] - y) - H[i] - flat
                    if d < best: best = d
        return best

    def ground(px, py):
        ii = int(round((px - ms.LS_CORNER) / ms.LS_QUAD_M)); jj = int(round((py - ms.LS_CORNER) / ms.LS_QUAD_M))
        return float(z[min(max(jj, 0), ms.LS_SIZE - 1), min(max(ii, 0), ms.LS_SIZE - 1)])

    def earthwork(x, y, rad, level):
        a = np.linspace(0, 2 * math.pi, 16, endpoint=False)
        zs = [ground(x, y)] + [ground(x + rad * math.cos(t), y + rad * math.sin(t)) for t in a] + [ground(x + 0.5 * rad * math.cos(t), y + 0.5 * rad * math.sin(t)) for t in a]
        zs = np.asarray(zs)
        return float(np.mean(np.abs(zs - level)))

    out = []
    for name, (sx, sy) in sites.items():
        model, half = MODELS.get(name, GENERIC)
        r = half + 2.0
        flat = r + FLAT_EXTRA_M
        d = np.hypot(P[:, 0] - sx, P[:, 1] - sy)
        near = np.nonzero(d < d.min() + 120.0)[0]                              # road points within 120 m of the nearest one
        near = near[np.argsort(d[near])][:60]
        best = None
        for i in near:
            ri, k, hh = meta[i]; road = roads[ri]
            rx, ry, rz = P[i]
            a = np.asarray(road['pts'][max(0, k - 2)]); b = np.asarray(road['pts'][min(len(road['pts']) - 1, k + 2)])
            t = (b - a)[:2]; t /= max(1e-6, np.hypot(*t)); n = np.array([-t[1], t[0]])
            base = hh + flat + CLEAR_M
            for back in (base, base + 6.0, base + 14.0, base + 26.0):
                for side in (1.0, -1.0):
                    x, y = rx + n[0] * back * side, ry + n[1] * back * side
                    clr = road_clearance(x, y, flat)
                    if clr < CLEAR_M - 1.0: continue                          # the terrace would touch a road
                    score = earthwork(x, y, flat, rz) * 1.0 + 0.04 * math.hypot(x - sx, y - sy) + 0.02 * back
                    if best is None or score < best[0]:
                        best = (score, x, y, rz, rx, ry, road, side, back, clr)
        if best is None:
            print(f"{name:22s} no place for the terrace beside a road within 120 m: left out")
            continue
        score, x, y, rz, rx, ry, road, side, back, clr = best
        yaw = math.degrees(math.atan2(ry - y, rx - x))                         # facing the road (Unreal yaw: +X = 0, +Y = 90)
        out.append(dict(name=name, model=model, x=round(float(x), 2), y=round(float(y), 2), z=round(float(rz), 2),
                        yaw=round(yaw, 1), r=round(r, 1), road=road.get('ref', ''), road_dist=round(float(math.hypot(x - sx, y - sy)), 1)))
        print(f"{name:22s} {model:16s} at {x:8.1f} {y:8.1f} z {rz:6.1f} m, beside {road.get('ref', '') or 'road'} (back {back:.0f} m, {math.hypot(x - sx, y - sy):.0f} m from the real site, clear {clr:.1f} m)")
    json.dump(out, open(os.path.join(OUT, 'landmark_placements.json'), 'w'), indent=1)


if __name__ == '__main__':
    main()
