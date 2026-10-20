"""Step 6b of the map build: rock outcrops, cliff faces and boulders as baked instances (same path as the forest: Data/Generated/<region>/rocks/).

Reads the same layers as build_forest.py (carved heights, biome texture, ground texture with the road distance field and the cut faces, rivers, lakes, houses, terraces) and writes
    rocks_big_<i>_<j>.json      cliff faces (SM_cliff01-03, 8-20 m) and large boulders (SM_cliffrock01-04, 4-9 m)   -> seen from far away (cull 2.2 km)
    rocks_small_<i>_<j>.json    medium rocks (SM_rock01-04, 1.2-1.6 m, scaled 0.8-2.6) and small rock groups         -> along the roads and rivers, cull 700 m
per 2 km block, {meshName: [[x, y, z, yawDeg, sx, sy, sz], ...]} in game metres (upright, yaw only: partly buried in the slope).
Where: steep natural slopes and the cut faces of the roads (outcrops come in clusters, low frequency noise), boulders along the verges and river banks. Never on the road, its shoulders and a
margin (the crown / footprint radius of the rock + 2.5 m from the road edge: nothing solid in a drivable lane), never in water, houses, terraces.
Usage: HTS_REGION=uttarakhand python -X utf8 -I Tools/kumaon/build_rocks.py [--r16 <carved.r16>] [--big 5] [--small 40]      (stems per hectare of full rock terrain: --big; --small per 100 m of verge)
"""
import argparse, json, math, os, sys, time
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import geo, mapspec as ms
from pngio import read_png
import build_forest as bf
from build_forest import hrand, vnoise, bilinear, smoothstep, HALF, TEX, TEXEL, EDGE_M

OUT = geo.GEN
SINK_FRAC = 0.22                                    # share of the rock's height that goes into the ground
BIG = [('RK_Cliff_01', 1.0, 0.9, 1.5, 3.2, 6.4), ('RK_Cliff_02', 1.0, 0.8, 1.3, 5.0, 5.8), ('RK_Cliff_03', 1.0, 0.9, 1.5, 3.5, 6.9),           # name, weight, scale min, max, radius m, height m (unscaled)
       ('RK_Large_01', 1.4, 0.9, 1.7, 3.5, 2.9), ('RK_Large_02', 1.4, 0.9, 1.6, 4.5, 4.7), ('RK_Large_03', 1.4, 1.0, 2.0, 2.0, 1.7), ('RK_Large_04', 1.4, 1.0, 1.8, 3.5, 2.5)]
SMALL = [('RK_Med_01', 1.0, 0.8, 2.6, 0.7, 0.7), ('RK_Med_02', 1.0, 0.8, 2.6, 0.7, 0.6), ('RK_Med_03', 1.0, 0.8, 2.4, 0.8, 0.9), ('RK_Med_04', 1.0, 0.8, 2.6, 0.7, 0.7),
         ('RK_Group_01', 0.8, 1.0, 2.4, 0.4, 0.2), ('RK_Group_02', 0.8, 1.0, 2.4, 0.3, 0.1)]
ROAD_MARGIN_M = 2.5


def pick(table, u):
    w = np.asarray([t[1] for t in table], dtype=np.float64)
    c = np.cumsum(w); c /= c[-1]
    return np.minimum((u[:, None] > c[None, :]).sum(axis=1), len(table) - 1)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--r16', default=os.path.join(OUT, 'kumaon_carved.r16'))
    ap.add_argument('--block', type=float, default=2000.0)
    ap.add_argument('--big', type=float, default=6.0, help='cliff faces and large boulders per hectare of full rock terrain (before thinning)')
    ap.add_argument('--small', type=float, default=34.0, help='boulders per kilometre of verge side (rocky ground)')
    ap.add_argument('--bands', type=int, default=300)
    a = ap.parse_args()
    t0 = time.time()
    bio = read_png(os.path.join(OUT, 'kumaon_biome.png')); Aimg = bio[..., 3]
    gnd = read_png(os.path.join(OUT, 'kumaon_ground.png')); Dimg = gnd[..., 0]; Cut = gnd[..., 3]
    raw = np.fromfile(a.r16, dtype='<u2').reshape(ms.LS_SIZE, ms.LS_SIZE)
    blocked = bf.blocked_mask()
    print('layers loaded (%.0f s)' % (time.time() - t0))
    out = {'big': {}, 'small': {}}
    counts = {}
    for kind, S, table, per_ha in (('big', 11.0, BIG, a.big), ('small', 6.0, SMALL, a.small)):
        N = int(math.ceil(2.0 * HALF / S))
        p_cell = per_ha * S * S / 10000.0 if kind == 'big' else a.small / 1000.0 * S * 2.0       # small: per cell along the verge (2 sides)
        cols = np.arange(N)
        total = 0
        for r0 in range(0, N, a.bands):
            r1 = min(N, r0 + a.bands); rr0 = max(0, r0 - 2); rr1 = min(N, r1 + 2)
            I, J = np.meshgrid(cols, np.arange(rr0, rr1))
            salt = 21 if kind == 'big' else 41
            X = -HALF + (I + 0.5 + (hrand(I, J, salt) - 0.5) * 0.8) * S
            Y = -HALF + (J + 0.5 + (hrand(I, J, salt + 1) - 0.5) * 0.8) * S
            inside = (np.abs(X) < HALF - EDGE_M) & (np.abs(Y) < HALF - EDGE_M)
            tu = (X + HALF) / TEXEL - 0.5; tv = (Y + HALF) / TEXEL - 0.5
            road_d = bilinear(Dimg, tu, tv) / 255.0 * 32.0 - 4.0                     # metres from the road edge
            cut = bilinear(Cut, tu, tv) / 255.0
            gx = (X - ms.LS_CORNER) / ms.LS_QUAD_M; gy = (Y - ms.LS_CORNER) / ms.LS_QUAD_M
            Z = ms.u16_to_z(bilinear(raw, gx, gy))
            dzx = (ms.u16_to_z(bilinear(raw, gx + 1.25, gy)) - ms.u16_to_z(bilinear(raw, gx - 1.25, gy))) / 5.0
            dzy = (ms.u16_to_z(bilinear(raw, gx, gy + 1.25)) - ms.u16_to_z(bilinear(raw, gx, gy - 1.25))) / 5.0
            slope = np.hypot(dzx, dzy)
            iu = np.clip(tv.round().astype(np.int32), 0, TEX - 1); ju = np.clip(tu.round().astype(np.int32), 0, TEX - 1)
            free = inside & ~blocked[iu, ju]
            alt = Z * ms.V_SCALE
            cluster = smoothstep(vnoise(X, Y, 45.0, 51 if kind == 'big' else 52) * 0.6 + vnoise(X, Y, 180.0, 53) * 0.4, 0.42, 0.70)
            if kind == 'big':
                rocky = np.maximum(smoothstep(slope, 0.8, 1.5), 0.9 * cut) * (0.35 + 0.65 * smoothstep(alt, 300.0, 1800.0) + 0.0)
                prob = p_cell * rocky * (0.25 + 0.75 * cluster) * 6.0
                rad = np.zeros_like(X); pri = hrand(I, J, salt + 2)
                idx = pick(table, hrand(I, J, salt + 3).ravel()).reshape(X.shape)
                sc = np.zeros_like(X)
                for k, (nm, w, smin, smax, rr, hh) in enumerate(table):
                    q = idx == k
                    sc[q] = smin + (smax - smin) * hrand(I, J, salt + 4)[q]
                    rad[q] = rr * sc[q]
                ok = free & (road_d >= rad + ROAD_MARGIN_M) & (slope < 3.2)
            else:
                nearroad = smoothstep(20.0 - road_d, 0.0, 12.0) * (road_d > 0.0)         # 1 at the verge, 0 at 20 m
                rocky = np.maximum(0.35 + 0.65 * smoothstep(slope, 0.3, 1.2), cut)
                prob = p_cell * rocky * (0.2 + 0.8 * cluster) * (nearroad * 3.0 + 0.15)
                idx = pick(table, hrand(I, J, salt + 3).ravel()).reshape(X.shape)
                sc = np.zeros_like(X); rad = np.zeros_like(X)
                for k, (nm, w, smin, smax, rr, hh) in enumerate(table):
                    q = idx == k
                    sc[q] = smin + (smax - smin) * hrand(I, J, salt + 4)[q]
                    rad[q] = rr * sc[q]
                ok = free & (road_d >= rad + ROAD_MARGIN_M) & (slope < 2.4)
            acc = ok & (hrand(I, J, salt + 5) < np.clip(prob, 0.0, 1.0))
            acc[:r0 - rr0] = False; acc[r1 - rr0:] = False
            sel = np.nonzero(acc)
            x = X[sel]; y = Y[sel]; z = Z[sel]; ii = I[sel]; jj = J[sel]
            kk = idx[sel]; s_ = sc[sel]
            yaw = hrand(ii, jj, salt + 6) * 360.0
            for k, (nm, w, smin, smax, rr, hh) in enumerate(table):
                q = kk == k
                if not q.any(): continue
                zz = z[q] - SINK_FRAC * hh * s_[q]
                pts = np.stack([x[q], y[q], zz, yaw[q], s_[q], s_[q], s_[q]], axis=1)
                bf._add(out[kind], counts, nm, pts, a.block)
                total += int(q.sum())
        print('%s: %d rocks (%.0f s)' % (kind, total, time.time() - t0))
    d = os.path.join(OUT, 'rocks'); os.makedirs(d, exist_ok=True)
    for f in os.listdir(d):
        if f.startswith('rocks_') and f.endswith('.json'): os.remove(os.path.join(d, f))
    files = 0
    for kind in ('big', 'small'):
        for (bi, bj), meshes in out[kind].items():
            blk = {nm: np.concatenate(parts).round(2).tolist() for nm, parts in meshes.items()}
            json.dump(blk, open(os.path.join(d, 'rocks_%s_%d_%d.json' % (kind, bi, bj)), 'w'), separators=(',', ':'))
            files += 1
    rep = dict(rocks=sum(counts.values()), files=files, per_mesh=dict(sorted(counts.items())), seconds=round(time.time() - t0))
    json.dump(rep, open(os.path.join(OUT, 'rocks_report.json'), 'w'), indent=1)
    print('%d rocks in %d files (%.0f s)' % (rep['rocks'], files, time.time() - t0))


if __name__ == '__main__':
    main()
