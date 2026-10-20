"""Houses and shops along the roads of the villages, towns and cities of a region map (environment phase): the buildings of the producer's Indian pack (Data/Assets/Indian) placed beside the roads of
every place of OpenStreetMap (places = build_places.py), inside a radius that follows the size of the place, with the clear-lane rule (nothing within the verge of a road, a bridge or a pad), flat
enough ground, not in water, not on a landmark terrace, not on top of each other.

OpenStreetMap has few buildings in the hills (Almora: 35 within a kilometre, most villages: none), so the number of buildings per place follows its TYPE and population; where OpenStreetMap does
have buildings (Dehradun: 4,000 per km2) the count grows with them. Buildings keep their real size (only the distances are compressed 1:19), so a village is a few rows of houses along its road.

Output: Data/Regions/<region>/villages_instances.json {mesh name: [[x, y, z, yaw_deg, sx, sy, sz], ...]} in game metres (the format of HtsMapBuildLibrary.SpawnInstancedPerCell) and
villages_report.json. Needs the plugin's prepared network (kumaon_roads_prepared.json), the carved ground (kumaon_carved_z.npy), kumaon_places.json, rivers / lakes.
Usage: HTS_REGION=uttarakhand python -X utf8 -I Tools/kumaon/build_villages.py [--seed 7] [--max-per-place 400]"""
import argparse, collections, json, math, os, sys, time
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import geo, mapspec as ms

GEN = geo.GEN
OUT_DIR = os.path.join(geo.ROOT, 'Data', 'Regions', geo.REGION)
# mesh, width (along the road), depth (to the road), height (m), kind, weight in a village / a town; mesh axes: X = width, Y = depth, the front faces +Y at yaw 0 (tested in the editor), so yaw_offset = -90 turns it to the road; Shop_A (a flat panel with a picture) is left out
CATALOG = [
    dict(mesh='SM_IN_House_Village_B', w=8.4, d=11.4, h=6.5, kind='house', hill=1.0, plain=0.3, yaw=-90),
    dict(mesh='SM_IN_House_Village_C', w=8.2, d=8.2, h=5.0, kind='house', hill=0.9, plain=0.5, yaw=-90),
    dict(mesh='SM_IN_House_Plains_A', w=10.0, d=12.1, h=6.5, kind='house', hill=0.0, plain=1.0, yaw=-90),
    dict(mesh='SM_IN_Shop_TinShed_A', w=5.8, d=6.0, h=3.6, kind='shop', hill=0.8, plain=0.6, yaw=-90),
    dict(mesh='SM_IN_Shop_Kirana_A', w=7.7, d=5.4, h=4.0, kind='shop', hill=0.7, plain=0.9, yaw=-90),
    dict(mesh='SM_IN_Shop_TeaStall_A', w=2.5, d=1.2, h=3.2, kind='stall', hill=0.5, plain=0.4, yaw=-90),
]
# place type -> (radius m, buildings at least, at most, share of shops on main roads)
SETTLEMENT = {'city': (320.0, 120, 520, 0.55), 'town': (210.0, 50, 200, 0.5), 'suburb': (120.0, 20, 70, 0.3), 'village': (110.0, 8, 40, 0.2), 'hamlet': (48.0, 2, 9, 0.1),
              'isolated_dwelling': (30.0, 1, 2, 0.0), 'locality': (60.0, 2, 8, 0.1)}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--seed', type=int, default=7)
    ap.add_argument('--max-per-place', type=int, default=520)
    ap.add_argument('--types', default='city,town,suburb,village,hamlet,isolated_dwelling,locality')
    a = ap.parse_args()
    rng = np.random.default_rng(a.seed)
    t0 = time.time()
    places = [p for p in json.load(open(os.path.join(GEN, 'kumaon_places.json')))['places'] if p['type'] in a.types.split(',')]
    net = json.load(open(os.path.join(GEN, 'kumaon_roads_prepared.json')))
    z = np.load(os.path.join(GEN, 'kumaon_carved_z.npy'), mmap_mode='r')
    N = ms.LS_SIZE
    def ground(x, y):
        i = np.clip(np.round((np.asarray(x) - ms.LS_CORNER) / ms.LS_QUAD_M).astype(int), 0, N - 1); j = np.clip(np.round((np.asarray(y) - ms.LS_CORNER) / ms.LS_QUAD_M).astype(int), 0, N - 1)
        return np.asarray(z[j, i], np.float64)
    # ------------------------------------------------------------------------------------------ the road samples (every 6 m), the pads, the water, the landmarks
    CELL = 30.0
    rx, ry, rz, rtx, rty, rhw, rcls, rid, rs = [], [], [], [], [], [], [], [], []
    for ri, r in enumerate(net['roads']):
        if r['bridge'] or r['tunnel'] or r.get('structure'):
            hw = r['width'] * 0.5 + 6.0                                          # nothing within 6 m of a bridge or tunnel
        else:
            hw = r['width'] * 0.5 + 1.5
        p = np.asarray(r['pts'], np.float64)
        d = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(p[:, :2], axis=0).T))])
        if d[-1] < 3.0: continue
        t = np.linspace(0.0, d[-1], max(2, int(math.ceil(d[-1] / 6.0)) + 1))
        x = np.interp(t, d, p[:, 0]); y = np.interp(t, d, p[:, 1]); zz = np.interp(t, d, p[:, 2])
        dx = np.gradient(x); dy = np.gradient(y); L = np.maximum(np.hypot(dx, dy), 1e-9)
        rx += list(x); ry += list(y); rz += list(zz); rtx += list(dx / L); rty += list(dy / L); rhw += [hw] * len(t); rcls += [r['cls']] * len(t); rid += [ri] * len(t); rs += list(t)
    rx = np.array(rx); ry = np.array(ry); rz = np.array(rz); rtx = np.array(rtx); rty = np.array(rty); rhw = np.array(rhw); rcls = np.array(rcls); rid = np.array(rid); rs = np.array(rs)
    grid = collections.defaultdict(list)
    gi = (rx // CELL).astype(int); gj = (ry // CELL).astype(int)
    for k in range(len(rx)): grid[(gi[k], gj[k])].append(k)
    pads = [(j['x'], j['y'], j['r'] + 2.0) for j in net.get('junctions', []) if len(j.get('arms', [])) >= 2]
    pad_grid = collections.defaultdict(list)
    for k, (x, y, r) in enumerate(pads): pad_grid[(int(x // CELL), int(y // CELL))].append(k)
    rivers = []
    rp = os.path.join(GEN, 'kumaon_rivers.json')
    if os.path.exists(rp):
        for rv in json.load(open(rp))['rivers']:
            for q in rv['pts']: rivers.append((q[0], q[1], (q[3] if len(q) > 3 else 10.0) * 0.5 + 3.0))
    riv_grid = collections.defaultdict(list)
    for k, (x, y, w) in enumerate(rivers): riv_grid[(int(x // CELL), int(y // CELL))].append(k)
    lakes = []
    lp = os.path.join(GEN, 'kumaon_lakes.json')
    if os.path.exists(lp):
        for lk in json.load(open(lp))['lakes']:
            q = np.asarray(lk['pts']); lakes.append((q[:, 0].min() - 6, q[:, 1].min() - 6, q[:, 0].max() + 6, q[:, 1].max() + 6, q))
    marks = [(m['x'], m['y']) for m in json.load(open(os.path.join(GEN, 'landmark_placements.json')))] if os.path.exists(os.path.join(GEN, 'landmark_placements.json')) else []
    print('%d road samples, %d pads, %d river points, %d lakes, %d landmarks (%.0f s)' % (len(rx), len(pads), len(rivers), len(lakes), len(marks), time.time() - t0), flush=True)

    def road_near(x, y, rad):
        out = []
        k = int(rad // CELL) + 1
        for dx in range(-k, k + 1):
            for dy in range(-k, k + 1):
                out += grid.get((int(x // CELL) + dx, int(y // CELL) + dy), ())
        return out

    def in_lake(x, y):
        for (x0, y0, x1, y1, q) in lakes:
            if x0 <= x <= x1 and y0 <= y <= y1:
                inside = False
                px, py = q[:, 0], q[:, 1]
                j = len(q) - 1
                for i in range(len(q)):
                    if (py[i] > y) != (py[j] > y) and x < (px[j] - px[i]) * (y - py[i]) / (py[j] - py[i] + 1e-12) + px[i]: inside = not inside
                    j = i
                if inside: return True
        return False

    placed = collections.defaultdict(list)                                       # occupancy: grid cell -> (x, y, radius)
    out = collections.defaultdict(list)
    report = dict(places=0, with_buildings=0, buildings=0, rejected=collections.Counter())
    # ------------------------------------------------------------------------------------------ the places, biggest first
    order = sorted(places, key=lambda p: (p['importance'], -p.get('population', 0)))
    for pl in order:
        spec = SETTLEMENT.get(pl['type'])
        if spec is None: continue
        R, nmin, nmax, shop_share = spec
        cx, cy = pl['x'], pl['y']
        report['places'] += 1
        cand = [k for k in road_near(cx, cy, R) if math.hypot(rx[k] - cx, ry[k] - cy) <= R and rcls[k] <= 5]
        if not cand: continue
        pop = pl.get('population', 0)
        want = nmin + (nmax - nmin) * min(1.0, math.log10(max(pop, 100)) / 5.5 - 0.35) if pop else nmin
        want = int(min(max(want, nmin), min(nmax, a.max_per_place)))
        plain = 1.0 if (pl['z'] * 10.0) < 600.0 else 0.0                       # real altitude under 600 m: the plains houses belong here
        # candidate slots: both sides of every road sample; main roads (class <= 2) first for the shops
        slots = []
        for k in cand:
            for side in (1.0, -1.0):
                slots.append((k, side))
        rng.shuffle(slots)
        last_s = {}
        n = 0
        for (k, side) in slots:
            if n >= want: break
            main_road = rcls[k] <= 2
            kinds = ['shop', 'shop', 'stall'] if (main_road and rng.random() < shop_share) else ['house', 'house', 'shop']
            kind = kinds[int(rng.integers(len(kinds)))]
            pool = [c for c in CATALOG if c['kind'] == kind and (c['plain'] if plain else c['hill']) > 0.0]
            if not pool: continue
            wts = np.array([(c['plain'] if plain else c['hill']) for c in pool]); c = pool[int(rng.choice(len(pool), p=wts / wts.sum()))]
            tx, ty = rtx[k], rty[k]; nx, ny = -ty * side, tx * side              # the normal on the chosen side
            off = rhw[k] + 2.5 + c['d'] * 0.5 + float(rng.uniform(0.0, 5.0))
            x = rx[k] + nx * off; y = ry[k] + ny * off
            key = (int(rid[k]), side)
            if key in last_s and abs(rs[k] - last_s[key]) < c['w'] + 3.0: report['rejected']['spacing'] += 1; continue
            rad = max(c['w'], c['d']) * 0.5 + 0.8
            ok = True
            # clearance to every road (the host road at its verge too), bridges and pads
            for q in road_near(x, y, rad + 12.0):
                if math.hypot(rx[q] - x, ry[q] - y) < rhw[q] + rad + 1.2: ok = False; break
            if not ok: report['rejected']['road'] += 1; continue
            for q in pad_grid.get((int(x // CELL), int(y // CELL)), ()):
                if math.hypot(pads[q][0] - x, pads[q][1] - y) < pads[q][2] + rad: ok = False; break
            if not ok:
                report['rejected']['pad'] += 1; continue
            for dx in (-1, 0, 1):
                for dy in (-1, 0, 1):
                    for q in riv_grid.get((int(x // CELL) + dx, int(y // CELL) + dy), ()):
                        if math.hypot(rivers[q][0] - x, rivers[q][1] - y) < rivers[q][2] + rad: ok = False; break
                    if not ok: break
                if not ok: break
            if not ok or in_lake(x, y): report['rejected']['water'] += 1; continue
            if any(math.hypot(mx - x, my - y) < 45.0 for mx, my in marks): report['rejected']['landmark'] += 1; continue
            for dx in (-1, 0, 1):
                for dy in (-1, 0, 1):
                    for (ox, oy, orad) in placed.get((int(x // CELL) + dx, int(y // CELL) + dy), ()):
                        if math.hypot(ox - x, oy - y) < orad + rad: ok = False; break
                    if not ok: break
                if not ok: break
            if not ok: report['rejected']['overlap'] += 1; continue
            # the ground under the footprint: flat enough (the building has no foundation walls)
            yaw = math.degrees(math.atan2(-ny, -nx)) + c['yaw'] + float(rng.normal(0.0, 3.0))   # the front faces the road
            ca, sa = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
            hx, hy = c['w'] * 0.5, c['d'] * 0.5
            cx4 = [x + ca * u - sa * v for u, v in ((-hx, -hy), (hx, -hy), (hx, hy), (-hx, hy), (0, 0))]
            cy4 = [y + sa * u + ca * v for u, v in ((-hx, -hy), (hx, -hy), (hx, hy), (-hx, hy), (0, 0))]
            gz = ground(np.array(cx4), np.array(cy4))
            if gz.max() - gz.min() > 1.6 + 0.12 * max(c['w'], c['d']): report['rejected']['slope'] += 1; continue
            zf = float(gz.min()) - 0.25
            sc = float(rng.uniform(0.92, 1.12))
            out[c['mesh']].append([round(x, 3), round(y, 3), round(zf, 3), round(yaw, 2), round(sc, 3), round(sc, 3), round(sc, 3)])
            placed[(int(x // CELL), int(y // CELL))].append((x, y, rad * sc))
            last_s[key] = rs[k]
            n += 1
        if n:
            report['with_buildings'] += 1; report['buildings'] += n
    json.dump(out, open(os.path.join(OUT_DIR, 'villages_instances.json'), 'w'), separators=(',', ':'))
    rep = dict(report); rep['rejected'] = dict(report['rejected']); rep['per_mesh'] = {k: len(v) for k, v in out.items()}
    json.dump(rep, open(os.path.join(OUT_DIR, 'villages_report.json'), 'w'), indent=1)
    print('%d places, %d with buildings, %d buildings (%s) in %.0f s' % (report['places'], report['with_buildings'], report['buildings'], rep['per_mesh'], time.time() - t0))
    print('rejected:', dict(report['rejected']))


if __name__ == '__main__':
    main()
