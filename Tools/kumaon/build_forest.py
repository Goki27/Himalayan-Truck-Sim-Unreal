"""Step 6 of the map build: the forest as baked tree positions (deterministic, editable, streams with World Partition).

Reads the biome texture (R conifer, G broadleaf, A allowed: no roads / pads / cuts), the carved landscape heights of the plugin run and the vector layers that must stay
clear of trees (rivers, lakes, village houses, landmark terraces) and writes Data/Generated/<region>/forest/forest_<i>_<j>.json, one file per 2 km block:
    {meshName: [[x, y, z, yawDeg, sx, sy, sz], ...]}          game metres, upright trees (yaw only)
which ue_forest_bake.py spawns as one actor per 500 m cell with one hierarchical instanced component per mesh (the same path as the villages and the signs).

How: a jittered grid (6 m cells, jitter +-0.34 cell) over the whole landscape square. Per cell: biome density (conifer R, broadleaf G, times allowed A, times slope fall-off and
low-frequency clustering noise: glades and dense stands) decides if a tree grows there and which kind; the species comes from the altitude (real = game z x 10: chir / blue pine
below ~2,200 m, spruce / fir above, broadleaf mix of the Desktop_Trees_60 pack and the Landscape Pro green trees); crown radii then thin the overlaps (greedy, bigger crown wins,
vectorised on the grid). Cells hash their own coordinates, so a re-run gives the same forest and the bands of the run join without seams.

Usage: HTS_REGION=uttarakhand python -X utf8 -I Tools/kumaon/build_forest.py [--r16 <carved.r16>] [--cell 6.0] [--block 2000] [--conifer 150] [--broadleaf 95]
(--r16 default: Data/Generated/<region>/kumaon_carved.r16; the last plugin run folder has carved.r16.)  Needs ~1.5 GB of memory, a few minutes.
"""
import argparse, json, math, os, sys, time
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import geo, mapspec as ms
from pngio import read_png, write_png

OUT = geo.GEN
HALF = ms.LS_EXTENT_M / 2.0                  # 8128 m
TEX = 4096
TEXEL = 2.0 * HALF / TEX                     # 3.97 m
SINK_M = 0.20                                # the trunk base goes a little into the ground (landscape triangles vs the exact height)
EDGE_M = 24.0                                # nothing grows this close to the landscape border

# species: (mesh name in /Game/HimalayanTruckSim/Vegetation/Trees, weight, scale min, scale max) - altitude weights are applied in pick_mesh()
SPRUCE = [('CO_Spruce_Full_01', 3.0, 1.3, 2.3), ('CO_Spruce_Full_02', 3.0, 1.3, 2.3), ('CO_Spruce_Full_03', 3.0, 1.3, 2.3), ('CO_Spruce_Half_01', 0.5, 1.3, 2.0), ('CO_Spruce_Half_02', 0.5, 1.3, 2.0)]
PINE = [('CO_Pine_%02d' % i, 1.0, 1.5, 2.3) for i in range(1, 6)]
BROAD = [('BL_%02d' % i, 1.0, 0.8, 1.15) for i in range(1, 11)]
# BL_G1 / BL_G2 (Landscape Pro 'green trees': the pack's DEAD trees with a green leaf texture) were in the mix at 15 % of the broadleaf stems until 2026-10-21: their last LOD still uses the dead tree's
# impostor texture (lod03_diffuse2), so from ~100 m they turned into flat black / brown silhouettes among the green maples. HTS_DEAD_TREES=1 brings them back (a few per cent would be right).
if os.environ.get('HTS_DEAD_TREES') == '1': BROAD += [('BL_G1', 0.9, 1.5, 2.3), ('BL_G2', 0.9, 1.5, 2.3)]
CROWN_CON_M, CROWN_BRO_M = 2.6, 3.4          # radius a tree keeps free (overlap of the real crowns is wanted: the forest is closed)
# slope fall-off of the stand density (dz / dx, game metres; see build_biome.py): HTS_SLOPE_MODE=real (default) holds the forest to about 45 degrees real, =game is the first version
S_FALL = (0.9, 1.5) if os.environ.get('HTS_SLOPE_MODE', 'real') == 'game' else (1.3, 2.2)
FLOOR = 0.22                                 # biome density (x clustering noise) below this: no tree; full stem density from FULL up
FULL = 0.50


def smoothstep(x, a, b):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def hrand(i, j, salt):
    """Uniform [0, 1) from integer cell coordinates (counter based: the same cell always gets the same numbers, whatever band it is computed in)."""
    with np.errstate(over='ignore'):
        x = i.astype(np.uint64) * np.uint64(0x9E3779B97F4A7C15) ^ j.astype(np.uint64) * np.uint64(0xC2B2AE3D27D4EB4F) ^ np.uint64((salt * 0x165667B19E3779F9) & 0xFFFFFFFFFFFFFFFF)
        x ^= x >> np.uint64(33); x *= np.uint64(0xFF51AFD7ED558CCD)
        x ^= x >> np.uint64(33); x *= np.uint64(0xC4CEB9FE1A85EC53)
        x ^= x >> np.uint64(33)
    return (x >> np.uint64(11)).astype(np.float64) * (1.0 / float(1 << 53))


def vnoise(x, y, scale_m, salt):
    """Smooth value noise 0..1 at a feature size of scale_m (lattice hashed from its integer coordinates)."""
    u = x / scale_m; v = y / scale_m
    i0 = np.floor(u).astype(np.int64); j0 = np.floor(v).astype(np.int64)
    fu = u - i0; fv = v - j0
    fu = fu * fu * (3 - 2 * fu); fv = fv * fv * (3 - 2 * fv)
    a = hrand(i0, j0, salt); b = hrand(i0 + 1, j0, salt); c = hrand(i0, j0 + 1, salt); d = hrand(i0 + 1, j0 + 1, salt)
    return (a * (1 - fu) + b * fu) * (1 - fv) + (c * (1 - fu) + d * fu) * fv


def bilinear(img, u, v):
    """img (h, w) sampled at pixel coordinates u (x), v (y); pixel centres at integers."""
    h, w = img.shape
    u = np.clip(u, 0.0, w - 1.001); v = np.clip(v, 0.0, h - 1.001)
    i0 = u.astype(np.int32); j0 = v.astype(np.int32); fu = (u - i0).astype(np.float32); fv = (v - j0).astype(np.float32)
    a = img[j0, i0].astype(np.float32); b = img[j0, i0 + 1].astype(np.float32); c = img[j0 + 1, i0].astype(np.float32); d = img[j0 + 1, i0 + 1].astype(np.float32)
    return (a * (1 - fu) + b * fu) * (1 - fv) + (c * (1 - fu) + d * fu) * fv


def stamp_discs(mask, xs, ys, rs):
    """Marks the texels within r metres of every (x, y) in the texel mask."""
    tx = (np.asarray(xs) + HALF) / TEXEL; ty = (np.asarray(ys) + HALF) / TEXEL; rt = np.asarray(rs) / TEXEL
    h, w = mask.shape
    for x, y, r in zip(tx, ty, rt):
        x0 = max(0, int(x - r - 1)); x1 = min(w, int(x + r + 2)); y0 = max(0, int(y - r - 1)); y1 = min(h, int(y + r + 2))
        if x1 <= x0 or y1 <= y0: continue
        yy, xx = np.ogrid[y0:y1, x0:x1]
        mask[y0:y1, x0:x1] |= ((xx + 0.5 - x) ** 2 + (yy + 0.5 - y) ** 2) <= r * r


def fill_polygon(mask, xs, ys):
    """Scanline fill of a polygon (game metres) into the texel mask."""
    tx = (np.asarray(xs) + HALF) / TEXEL; ty = (np.asarray(ys) + HALF) / TEXEL
    x1 = tx; y1 = ty; x2 = np.roll(tx, -1); y2 = np.roll(ty, -1)
    h, w = mask.shape
    for row in range(max(0, int(ty.min())), min(h, int(ty.max()) + 1)):
        yc = row + 0.5
        cond = ((y1 <= yc) & (y2 > yc)) | ((y2 <= yc) & (y1 > yc))
        if not cond.any(): continue
        xi = np.sort(x1[cond] + (yc - y1[cond]) * (x2[cond] - x1[cond]) / (y2[cond] - y1[cond]))
        for a, b in zip(xi[0::2], xi[1::2]):
            mask[row, max(0, int(a)):min(w, int(b) + 1)] = True


def blocked_mask():
    """Texel mask (4096^2) of ground that stays free of trees: rivers (+ banks), lakes (+ shore), village houses, landmark terraces."""
    t0 = time.time()
    mask = np.zeros((TEX, TEX), dtype=bool)
    n_riv = n_lake = n_house = n_lm = 0
    p = os.path.join(OUT, 'kumaon_rivers.json')
    if os.path.exists(p):
        for r in json.load(open(p))['rivers']:
            pts = np.asarray(r['pts'], dtype=np.float64)
            if len(pts) < 2: continue
            xs = []; ys = []; rs = []
            for a, b in zip(pts[:-1], pts[1:]):
                n = max(1, int(math.hypot(b[0] - a[0], b[1] - a[1]) / (TEXEL * 0.8)))
                t = np.linspace(0.0, 1.0, n, endpoint=False)
                xs.append(a[0] + t * (b[0] - a[0])); ys.append(a[1] + t * (b[1] - a[1])); rs.append(0.5 * (a[3] + t * (b[3] - a[3])) + 3.5)
            stamp_discs(mask, np.concatenate(xs), np.concatenate(ys), np.concatenate(rs)); n_riv += 1
    p = os.path.join(OUT, 'kumaon_lakes.json')
    if os.path.exists(p):
        for lk in json.load(open(p))['lakes']:
            pts = np.asarray(lk['pts'], dtype=np.float64)
            if len(pts) >= 3: fill_polygon(mask, pts[:, 0], pts[:, 1]); n_lake += 1
        grown = mask.copy()                                   # shore: one texel wider
        for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            grown |= np.roll(mask, (dy, dx), axis=(0, 1))
        mask = grown
    p = os.path.join(ms_root(), 'villages_instances.json')
    if os.path.exists(p):
        d = json.load(open(p))
        pts = np.asarray([q[:2] for v in d.values() for q in v], dtype=np.float64)
        if len(pts):
            stamp_discs(mask, pts[:, 0], pts[:, 1], np.full(len(pts), 7.0)); n_house = len(pts)
    p = os.path.join(OUT, 'landmark_placements.json')
    if os.path.exists(p):
        for lm in json.load(open(p)):
            stamp_discs(mask, [lm['x']], [lm['y']], [lm['r'] + 8.0]); n_lm += 1
    print('blocked ground: %d river splines, %d lakes, %d houses, %d landmarks -> %.2f %% of the texels (%.0f s)' % (n_riv, n_lake, n_house, n_lm, 100.0 * mask.mean(), time.time() - t0))
    return mask


def ms_root():
    return os.path.join(geo.ROOT, 'Data', 'Regions', geo.REGION)


def pick(table, k, u, alt_w=None):
    """Index into a (name, weight, smin, smax) table by weights (times alt_w per entry, array) and a uniform number u."""
    w = np.tile(np.asarray([t[1] for t in table], dtype=np.float64), (len(u), 1))
    if alt_w is not None: w = w * alt_w
    c = np.cumsum(w, axis=1); c /= np.maximum(c[:, -1:], 1e-9)
    return (u[:, None] > c).sum(axis=1).clip(0, len(table) - 1)


def neighbour(arr, dy, dx, fill):
    """out[y, x] = arr[y + dy, x + dx], `fill` outside."""
    out = np.full_like(arr, fill)
    h, w = arr.shape
    ys = slice(max(0, -dy), h - max(0, dy)); xs = slice(max(0, -dx), w - max(0, dx))
    yd = slice(max(0, dy), h - max(0, -dy)); xd = slice(max(0, dx), w - max(0, -dx))
    out[ys, xs] = arr[yd, xd]
    return out


OFFS = [(dy, dx) for dy in (-1, 0, 1) for dx in (-1, 0, 1) if (dy, dx) != (0, 0)]


def thin(acc, X, Y, rad, pri):
    """Greedy independent set: of two accepted trees whose crown circles overlap the one with the higher priority stays (rounds until nothing changes)."""
    alive = acc.copy(); kept = np.zeros_like(acc)
    for _ in range(40):
        if not alive.any(): break
        beaten = np.zeros_like(alive)
        pairs = []
        for dy, dx in OFFS:
            nx = neighbour(X, dy, dx, 1e9); ny = neighbour(Y, dy, dx, 1e9); nr = neighbour(rad, dy, dx, 0.0)
            conf = (((X - nx) ** 2 + (Y - ny) ** 2) < (rad + nr) ** 2)
            pairs.append(conf)
            beaten |= alive & conf & neighbour(alive, dy, dx, False) & (neighbour(pri, dy, dx, -1.0) > pri)
        win = alive & ~beaten
        kept |= win
        killed = np.zeros_like(alive)
        for (dy, dx), conf in zip(OFFS, pairs):
            killed |= alive & conf & neighbour(win, dy, dx, False)
        alive = alive & ~win & ~killed
    return kept


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--r16', default=os.path.join(OUT, 'kumaon_carved.r16'))
    ap.add_argument('--cell', type=float, default=6.0)
    ap.add_argument('--block', type=float, default=2000.0)
    ap.add_argument('--conifer', type=float, default=190.0, help='stems per hectare in full conifer forest (before overlap thinning)')
    ap.add_argument('--broadleaf', type=float, default=150.0, help='stems per hectare in full broadleaf forest')
    ap.add_argument('--bands', type=int, default=300, help='grid rows per band')
    a = ap.parse_args()
    t0 = time.time()
    S = a.cell; JIT = 0.34
    bio = read_png(os.path.join(OUT, 'kumaon_biome.png'))
    Rimg, Gimg, Aimg = bio[..., 0], bio[..., 1], bio[..., 3]
    raw = np.fromfile(a.r16, dtype='<u2').reshape(ms.LS_SIZE, ms.LS_SIZE)
    print('biome %s, heights %s (%.0f s)' % (bio.shape, raw.shape, time.time() - t0))
    blocked = blocked_mask()
    N = int(math.ceil(2.0 * HALF / S))
    p_con = a.conifer * S * S / 10000.0 * 1.15; p_bro = a.broadleaf * S * S / 10000.0 * 1.15       # +15 %: the overlap thinning takes about that much back
    out = {}                                                                                              # (block i, j) -> {mesh: [[x, y, z, yaw, s, s, s], ...]}
    counts = {}
    hist = np.zeros((TEX // 4, TEX // 4, 2), dtype=np.uint16)                                           # trees per 16 m texel (preview)
    cols = np.arange(N)
    for r0 in range(0, N, a.bands):
        r1 = min(N, r0 + a.bands); rr0 = max(0, r0 - 2); rr1 = min(N, r1 + 2)
        I, J = np.meshgrid(cols, np.arange(rr0, rr1))
        X = -HALF + (I + 0.5 + (hrand(I, J, 1) - 0.5) * 2 * JIT) * S
        Y = -HALF + (J + 0.5 + (hrand(I, J, 2) - 0.5) * 2 * JIT) * S
        inside = (np.abs(X) < HALF - EDGE_M) & (np.abs(Y) < HALF - EDGE_M)
        tu = (X + HALF) / TEXEL - 0.5; tv = (Y + HALF) / TEXEL - 0.5
        R = bilinear(Rimg, tu, tv) / 255.0; G = bilinear(Gimg, tu, tv) / 255.0; A = bilinear(Aimg, tu, tv) / 255.0
        gx = (X - ms.LS_CORNER) / ms.LS_QUAD_M; gy = (Y - ms.LS_CORNER) / ms.LS_QUAD_M
        Z = ms.u16_to_z(bilinear(raw, gx, gy))
        dzx = (ms.u16_to_z(bilinear(raw, gx + 1.25, gy)) - ms.u16_to_z(bilinear(raw, gx - 1.25, gy))) / 5.0
        dzy = (ms.u16_to_z(bilinear(raw, gx, gy + 1.25)) - ms.u16_to_z(bilinear(raw, gx, gy - 1.25))) / 5.0
        slope = np.hypot(dzx, dzy)                                                                        # dz / dx
        ok = inside & (A > 0.85) & ~blocked[np.clip(tv.round().astype(np.int32), 0, TEX - 1), np.clip(tu.round().astype(np.int32), 0, TEX - 1)]
        n = 0.6 * vnoise(X, Y, 90.0, 11) + 0.4 * vnoise(X, Y, 420.0, 12)                                  # glades and dense stands
        mult = 0.55 + 0.7 * n
        fall = 1.0 - smoothstep(slope, *S_FALL)
        vc = R * mult * fall; vb = G * mult * fall
        is_con = vc * (0.6 + 0.8 * hrand(I, J, 3)) > vb * (0.6 + 0.8 * hrand(I, J, 4))
        val = np.where(is_con, vc, vb)
        pacc = np.where(is_con, p_con, p_bro) * smoothstep(val, FLOOR, FULL)
        acc = ok & (hrand(I, J, 5) < pacc)
        rad = np.where(is_con, CROWN_CON_M, CROWN_BRO_M)
        pri = rad * 10.0 + hrand(I, J, 6)                                                                 # the bigger crown wins, then luck
        kept = thin(acc, X, Y, rad, pri)
        kept[:r0 - rr0] = False; kept[r1 - rr0:] = False                                                  # margin rows belong to the neighbouring band
        sel = np.nonzero(kept)
        x = X[sel]; y = Y[sel]; z = Z[sel] - SINK_M; con = is_con[sel]; ii = I[sel]; jj = J[sel]
        alt = (z + SINK_M) * ms.V_SCALE
        yaw = hrand(ii, jj, 7) * 360.0
        for kind, table in (('con', None), ('bro', BROAD)):
            m = (con if kind == 'con' else ~con)
            if not m.any(): continue
            if kind == 'con':
                # pines below ~2,200 m real, spruce above (mixed 1,900-2,500 m)
                pine_w = 1.0 - smoothstep(alt[m], 1900.0, 2500.0)
                is_pine = hrand(ii[m], jj[m], 8) < pine_w
                for sub_table, sub in ((PINE, is_pine), (SPRUCE, ~is_pine)):
                    if not sub.any(): continue
                    idx = pick(sub_table, None, hrand(ii[m][sub], jj[m][sub], 9))
                    for k, (name, w, smin, smax) in enumerate(sub_table):
                        q = idx == k
                        if not q.any(): continue
                        u = hrand(ii[m][sub][q], jj[m][sub][q], 10)
                        s = smin + (smax - smin) * u
                        pts = np.stack([x[m][sub][q], y[m][sub][q], z[m][sub][q], yaw[m][sub][q], s, s, s], axis=1)
                        _add(out, counts, name, pts, a.block)
            else:
                idx = pick(BROAD, None, hrand(ii[m], jj[m], 9))
                for k, (name, w, smin, smax) in enumerate(BROAD):
                    q = idx == k
                    if not q.any(): continue
                    u = hrand(ii[m][q], jj[m][q], 10)
                    s = smin + (smax - smin) * u
                    pts = np.stack([x[m][q], y[m][q], z[m][q], yaw[m][q], s, s, s], axis=1)
                    _add(out, counts, name, pts, a.block)
        for xx, yy, cc in zip(x, y, con):
            hx = int((xx + HALF) / (4 * TEXEL)); hy = int((yy + HALF) / (4 * TEXEL))
            hist[min(hy, TEX // 4 - 1), min(hx, TEX // 4 - 1), 0 if cc else 1] += 1
        print('band rows %d-%d: %d trees so far (%.0f s)' % (r0, r1, sum(counts.values()), time.time() - t0))
    d = os.path.join(OUT, 'forest'); os.makedirs(d, exist_ok=True)
    for f in os.listdir(d):
        if f.startswith('forest_') and f.endswith('.json'): os.remove(os.path.join(d, f))
    files = 0
    for (bi, bj), meshes in out.items():
        blk = {name: np.concatenate(parts).round(2).tolist() for name, parts in meshes.items()}
        json.dump(blk, open(os.path.join(d, 'forest_%d_%d.json' % (bi, bj)), 'w'), separators=(',', ':'))
        files += 1
    total = sum(counts.values())
    forest_ha = float((hist.sum(-1) > 0).sum()) * (4 * TEXEL) ** 2 / 10000.0
    rep = dict(trees=total, files=files, per_mesh=dict(sorted(counts.items())), cell_m=S, block_m=a.block, stems_per_ha_conifer_target=a.conifer, stems_per_ha_broadleaf_target=a.broadleaf,
               r16=a.r16, treed_16m_texels_ha=round(forest_ha), seconds=round(time.time() - t0))
    json.dump(rep, open(os.path.join(OUT, 'forest_report.json'), 'w'), indent=1)
    prev = np.zeros((TEX // 4, TEX // 4, 3), dtype=np.uint8)
    prev[..., 0] = np.clip(hist[..., 0].astype(np.int32) * 40, 0, 255); prev[..., 1] = np.clip(hist[..., 1].astype(np.int32) * 40, 0, 255); prev[..., 2] = 12
    write_png(os.path.join(OUT, 'forest_preview.png'), prev)
    print('%d trees in %d files (%d conifer, %d broadleaf), %.0f s' % (total, files, sum(v for k, v in counts.items() if k.startswith('CO_')), sum(v for k, v in counts.items() if k.startswith('BL_')), time.time() - t0))


def _add(out, counts, name, pts, block):
    bi = np.floor((pts[:, 0] + HALF) / block).astype(int); bj = np.floor((pts[:, 1] + HALF) / block).astype(int)
    for key in set(zip(bi.tolist(), bj.tolist())):
        q = (bi == key[0]) & (bj == key[1])
        out.setdefault(key, {}).setdefault(name, []).append(pts[q])
    counts[name] = counts.get(name, 0) + len(pts)


if __name__ == '__main__':
    main()
