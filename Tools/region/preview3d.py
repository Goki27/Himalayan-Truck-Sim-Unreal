"""Offline 3D preview of the generated road cells on the carved ground (no editor, no GPU).
usage: python -I preview3d.py OUT.png CELLS_DIR CARVED.r16 ex,ey,ez tx,ty,tz [fov_deg] [width] [radius_m] [natural=0|1]
Camera at e looking at t (game metres: x east, y south, z up). Terrain = the carved height field (green), road slots coloured, structures cream."""
import json, math, os, sys
import numpy as np

ROOT = r'D:\HimalayanTruckSim_UE\HimalayanTruckSim'
sys.path.insert(0, os.path.join(ROOT, 'Tools', 'roads')); sys.path.insert(0, os.path.join(ROOT, 'Tools', 'kumaon'))
from pngio import write_png
from audit_mesh import read_hrc

N = int(os.environ.get('HTS_PV_N', 8129)); QUAD = float(os.environ.get('HTS_PV_QUAD', 2.0)); CORNER = -(N - 1) * QUAD * 0.5; ACTOR_Z = 400.0; ZSCALE = 160.0
BASE = os.path.join(ROOT, 'Data', 'Generated', 'kumaon_base.r16')
COL = {'NH': (150, 150, 160), 'SH': (170, 150, 110), 'MDR': (130, 150, 130), 'ODR': (120, 140, 160), 'VIL': (170, 125, 120), 'TRK': (140, 110, 80),
       'JUNCTION': (205, 205, 205), 'SKIRT': (70, 70, 70), 'STRUCT': (235, 228, 205)}


def hgrid(path, x0, x1, y0, y1, step):
    a = np.memmap(path, dtype='<u2', mode='r', shape=(N, N))
    xs = np.arange(x0, x1 + step, step); ys = np.arange(y0, y1 + step, step)
    fx = (xs - CORNER) / QUAD; fy = (ys - CORNER) / QUAD
    i = np.clip(np.floor(fx).astype(int), 0, N - 2); j = np.clip(np.floor(fy).astype(int), 0, N - 2)
    tx = (fx - i)[None, :]; ty = (fy - j)[:, None]
    A = a[np.ix_(j, i)].astype(np.float64); B = a[np.ix_(j, i + 1)].astype(np.float64); C = a[np.ix_(j + 1, i)].astype(np.float64); D = a[np.ix_(j + 1, i + 1)].astype(np.float64)
    v = (A * (1 - tx) + B * tx) * (1 - ty) + (C * (1 - tx) + D * tx) * ty
    return xs, ys, ACTOR_Z + (v - 32768.0) * ZSCALE / (100.0 * 128.0)


def main():
    out, cells_dir, car = sys.argv[1], sys.argv[2], sys.argv[3]
    eye = np.array([float(v) for v in sys.argv[4].split(',')]); tgt = np.array([float(v) for v in sys.argv[5].split(',')])
    fov = float(sys.argv[6]) if len(sys.argv) > 6 else 60.0
    W = int(sys.argv[7]) if len(sys.argv) > 7 else 1400
    rad = float(sys.argv[8]) if len(sys.argv) > 8 else 90.0
    use_nat = len(sys.argv) > 9 and sys.argv[9] == '1'
    H = int(W * 0.56)
    look = tgt - eye; look /= np.linalg.norm(look)
    r = np.cross([0, 0, 1.0], look); r /= np.linalg.norm(r)
    u = np.cross(look, r)
    f = (W / 2.0) / math.tan(math.radians(fov) / 2.0)
    img = np.full((H, W, 3), (170, 200, 235), np.uint8)
    zbuf = np.full((H, W), 1e18)
    Ldir = np.array([-0.45, -0.55, 0.70]); Ldir /= np.linalg.norm(Ldir)

    tris = []                                                              # (3x3 world, colour)
    # terrain
    cx, cy = (eye[0] + tgt[0]) / 2.0, (eye[1] + tgt[1]) / 2.0
    x0, x1, y0, y1 = tgt[0] - rad, tgt[0] + rad, tgt[1] - rad, tgt[1] + rad
    step = 1.0
    xs, ys, Z = hgrid(BASE if use_nat else car, x0, x1, y0, y1, step)
    gx, gy = np.meshgrid(xs, ys)
    P = np.stack([gx, gy, Z], -1)
    a = P[:-1, :-1].reshape(-1, 3); b = P[:-1, 1:].reshape(-1, 3); c = P[1:, :-1].reshape(-1, 3); d = P[1:, 1:].reshape(-1, 3)
    T1 = np.stack([a, b, c], 1); T2 = np.stack([b, d, c], 1)
    terr = np.concatenate([T1, T2], 0)
    terr_col = np.tile(np.array([[104, 150, 62]], np.float64), (len(terr), 1))
    # road cells
    man = json.load(open(os.path.join(cells_dir, 'manifest.json'))); slots = man['slots']
    allT = [terr]; allC = [terr_col]
    for rec in man['cells']:
        ox, oy = rec['origin_m']
        if ox > x1 + 5 or ox + 256 < x0 - 5 or oy > y1 + 5 or oy + 256 < y0 - 5: continue
        fpath = os.path.join(cells_dir, rec['file'])
        if not os.path.exists(fpath): continue
        Pc, idx = read_hrc(fpath)
        Wc = np.stack([ox + Pc[:, 0] / 100.0, oy + Pc[:, 1] / 100.0, Pc[:, 2] / 100.0], 1)
        for slot, tt in idx:
            name = slots[slot]
            col = np.array(COL.get(name, COL['JUNCTION'] if name.startswith('JUNCTION') else (200, 0, 200)), np.float64)
            tt = np.asarray(tt)
            if len(tt) == 0: continue
            tri = Wc[tt]
            m = (tri[:, :, 0].max(1) >= x0) & (tri[:, :, 0].min(1) <= x1) & (tri[:, :, 1].max(1) >= y0) & (tri[:, :, 1].min(1) <= y1)
            tri = tri[m]
            if len(tri) == 0: continue
            allT.append(tri); allC.append(np.tile(col[None, :], (len(tri), 1)))
    tri = np.concatenate(allT, 0); col = np.concatenate(allC, 0)
    # shading: two-sided lambert
    n = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0]); nl = np.linalg.norm(n, axis=1); nl[nl < 1e-12] = 1.0
    n = n / nl[:, None]
    shade = 0.42 + 0.58 * np.abs(n @ Ldir)
    col = np.clip(col * shade[:, None], 0, 255)
    # camera space
    d = tri - eye[None, None, :]
    zc = d @ look; xc = d @ r; yc = d @ u
    ok = (zc > 0.3).all(1)
    tri, col, zc, xc, yc = tri[ok], col[ok], zc[ok], xc[ok], yc[ok]
    px = W / 2.0 + f * xc / zc; py = H / 2.0 - f * yc / zc
    order = np.argsort(-zc.mean(1))                                       # far first (painter) AND z-buffer below
    print('triangles', len(tri), flush=True)
    for t in order:
        X = px[t]; Y = py[t]
        i0 = max(int(X.min()), 0); i1 = min(int(X.max()) + 1, W - 1); j0 = max(int(Y.min()), 0); j1 = min(int(Y.max()) + 1, H - 1)
        if i1 < i0 or j1 < j0: continue
        den = (Y[1] - Y[2]) * (X[0] - X[2]) + (X[2] - X[1]) * (Y[0] - Y[2])
        if abs(den) < 1e-9: continue
        gxp, gyp = np.meshgrid(np.arange(i0, i1 + 1) + 0.5, np.arange(j0, j1 + 1) + 0.5)
        w0 = ((Y[1] - Y[2]) * (gxp - X[2]) + (X[2] - X[1]) * (gyp - Y[2])) / den
        w1 = ((Y[2] - Y[0]) * (gxp - X[2]) + (X[0] - X[2]) * (gyp - Y[2])) / den
        w2 = 1.0 - w0 - w1
        inside = (w0 >= -1e-6) & (w1 >= -1e-6) & (w2 >= -1e-6)
        if not inside.any(): continue
        zz = w0 * zc[t, 0] + w1 * zc[t, 1] + w2 * zc[t, 2]
        sub = zbuf[j0:j1 + 1, i0:i1 + 1]
        upd = inside & (zz < sub)
        if not upd.any(): continue
        sub[upd] = zz[upd]
        img[j0:j1 + 1, i0:i1 + 1][upd] = col[t].astype(np.uint8)
    write_png(out, img)
    print('wrote', out, img.shape)


main()
