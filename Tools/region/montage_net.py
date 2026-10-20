"""Top-down mesh rasters of several sites in ONE picture (cells cached). Usage:
python -I montage_cells.py OUT.png HALF_M PX_PER_M COLS CELLS_DIR x1,y1 x2,y2 ...
Every tile is (2*HALF*PX) pixels square; tiles are laid out row by row; a thin white line separates them."""
import json, math, os, sys
import numpy as np
ROOT = r'D:\HimalayanTruckSim_UE\HimalayanTruckSim'
sys.path.insert(0, os.path.join(ROOT, 'Tools', 'roads')); sys.path.insert(0, os.path.join(ROOT, 'Tools', 'kumaon'))
from pngio import write_png
from audit_mesh import read_hrc
COL = {'NH': (150, 150, 160), 'SH': (150, 140, 120), 'MDR': (130, 150, 130), 'ODR': (120, 140, 160), 'VIL': (160, 130, 130), 'TRK': (140, 110, 80),
       'JUNCTION': (235, 235, 235), 'SKIRT': (50, 50, 50), 'STRUCT': (150, 100, 60)}
out = sys.argv[1]; half = float(sys.argv[2]); ppm = float(sys.argv[3]); cols = int(sys.argv[4]); cells_dir = sys.argv[5]
sites = [tuple(float(v) for v in s.split(',')) for s in sys.argv[6:]]
man = json.load(open(os.path.join(cells_dir, 'manifest.json')))
slots = man['slots']
cache = {}


def cell(rec):
    f = rec['file']
    if f not in cache:
        P, idx = read_hrc(os.path.join(cells_dir, f))
        ox, oy = rec['origin_m']
        W = np.stack([ox + P[:, 0] / 100.0, oy + P[:, 1] / 100.0, P[:, 2] / 100.0], 1)
        cache[f] = (W, idx)
    return cache[f]


def render(cx, cy):
    N = int(2 * half * ppm)
    img = np.full((N, N, 3), 30, np.uint8)
    zbuf = np.full((N, N), -1e9)
    x0, y0 = cx - half, cy - half
    for rec in man['cells']:
        ox, oy = rec['origin_m']
        if ox > cx + half + 5 or ox + 256 < cx - half - 5 or oy > cy + half + 5 or oy + 256 < cy - half - 5: continue
        if not os.path.exists(os.path.join(cells_dir, rec['file'])): continue
        W, idx = cell(rec)
        for slot, tris in sorted(idx, key=lambda t: 0 if slots[t[0]] == 'SKIRT' else 1):
            name = slots[slot]; col = np.array(COL.get(name, COL['JUNCTION'] if name.startswith('JUNCTION') else (200, 0, 200)), np.float64)
            for t in tris:
                tri = W[t]
                if tri[:, 0].max() < x0 or tri[:, 0].min() > x0 + 2 * half or tri[:, 1].max() < y0 or tri[:, 1].min() > y0 + 2 * half: continue
                px = (tri[:, 0] - x0) * ppm; py = (tri[:, 1] - y0) * ppm
                i0 = max(int(px.min()), 0); i1 = min(int(px.max()) + 1, N - 1); j0 = max(int(py.min()), 0); j1 = min(int(py.max()) + 1, N - 1)
                if i1 < i0 or j1 < j0: continue
                gx, gy = np.meshgrid(np.arange(i0, i1 + 1) + 0.5, np.arange(j0, j1 + 1) + 0.5)
                den = (py[1] - py[2]) * (px[0] - px[2]) + (px[2] - px[1]) * (py[0] - py[2])
                if abs(den) < 1e-9: continue
                w0 = ((py[1] - py[2]) * (gx - px[2]) + (px[2] - px[1]) * (gy - py[2])) / den
                w1 = ((py[2] - py[0]) * (gx - px[2]) + (px[0] - px[2]) * (gy - py[2])) / den
                w2 = 1.0 - w0 - w1
                ins = (w0 >= -0.02) & (w1 >= -0.02) & (w2 >= -0.02)
                if not ins.any(): continue
                z = w0 * tri[0, 2] + w1 * tri[1, 2] + w2 * tri[2, 2]
                sub = zbuf[j0:j1 + 1, i0:i1 + 1]
                take = ins & (z >= sub - 1e-6)
                sub[take] = z[take]
                shade = 0.75 + 0.25 * np.clip((z - tri[:, 2].min()) / 2.0, 0, 1)
                region = img[j0:j1 + 1, i0:i1 + 1]
                edge = ins & ((w0 < 0.03) | (w1 < 0.03) | (w2 < 0.03))
                for c in range(3):
                    ch = region[..., c]
                    ch[take] = (col[c] * shade[take]).astype(np.uint8)
                    ch[take & edge] = (ch[take & edge] * 0.55).astype(np.uint8)
    return img


NET = os.environ.get('NET')
net = json.load(open(NET)) if NET else None


def overlay(img, cx, cy):
    if not net: return img
    N = img.shape[0]; x0, y0 = cx - half, cy - half
    def put(px, py, col):
        i, j = int(px), int(py)
        if 0 <= i < N and 0 <= j < N: img[j, i] = col
    def line(a, b, col):
        n = int(max(abs(b[0] - a[0]), abs(b[1] - a[1])) * ppm) + 1
        for k in range(n + 1):
            t = k / n; put(((a[0] + (b[0] - a[0]) * t) - x0) * ppm, ((a[1] + (b[1] - a[1]) * t) - y0) * ppm, col)
    def ring(c, r, col):
        for k in range(48):
            a = 6.2831853 * k / 48; put((c[0] + r * math.cos(a) - x0) * ppm, (c[1] + r * math.sin(a) - y0) * ppm, col)
    roads = {r['uid']: r for r in net['roads']}
    for r in net['roads']:
        p = r['pts']
        if max(q[0] for q in p) < x0 or min(q[0] for q in p) > x0 + 2 * half or max(q[1] for q in p) < y0 or min(q[1] for q in p) > y0 + 2 * half: continue
        for a, b in zip(p[:-1], p[1:]): line(a, b, (0, 255, 255))
        for e in (p[0], p[-1]): ring(e, 0.35, (255, 255, 0))
    for j in net['junctions']:
        if abs(j['x'] - cx) > half or abs(j['y'] - cy) > half: continue
        ring((j['x'], j['y']), 0.8, (255, 0, 255)); ring((j['x'], j['y']), j['r'], (255, 0, 255))
        for uid, side in j['arms']:
            r = roads.get(uid)
            if r: line((j['x'], j['y']), r['pts'][0 if side == 0 else -1], (255, 120, 255))
    return img


RINGS = os.environ.get('RINGS')
rings = json.load(open(RINGS)) if RINGS else []


def ring_overlay(img, cx, cy):
    N = img.shape[0]; x0, y0 = cx - half, cy - half
    for rg in rings:
        pts = rg['pts']; col = tuple(rg.get('col', (255, 0, 0)))
        closed = rg.get('closed', True)
        m = len(pts) if closed else len(pts) - 1
        for k in range(m):
            a, b = pts[k], pts[(k + 1) % len(pts)]
            n = int(max(abs(b[0] - a[0]), abs(b[1] - a[1])) * ppm) + 1
            for q in range(n + 1):
                t = q / n
                i = int(((a[0] + (b[0] - a[0]) * t) - x0) * ppm); j = int(((a[1] + (b[1] - a[1]) * t) - y0) * ppm)
                if 0 <= i < N and 0 <= j < N: img[j, i] = col
                if 0 <= i + 1 < N and 0 <= j < N: img[j, i + 1] = col
        if rg.get('dots'):
            for a in pts:
                i = int((a[0] - x0) * ppm); j = int((a[1] - y0) * ppm)
                for di in (-2, -1, 0, 1, 2):
                    for dj in (-2, -1, 0, 1, 2):
                        if 0 <= i + di < N and 0 <= j + dj < N: img[j + dj, i + di] = (255, 255, 0)
    return img


tiles = [ring_overlay(overlay(render(x, y), x, y), x, y) for x, y in sites]
N = tiles[0].shape[0]
rows = (len(tiles) + cols - 1) // cols
big = np.full((rows * N, cols * N, 3), 255, np.uint8)
for i, t in enumerate(tiles):
    r, c = divmod(i, cols)
    big[r * N:(r + 1) * N, c * N:(c + 1) * N] = t
    big[r * N, c * N:(c + 1) * N] = 255; big[r * N:(r + 1) * N, c * N] = 255          # separators
write_png(out, big)
print('wrote', out, big.shape)
