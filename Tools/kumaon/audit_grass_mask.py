"""Independent check of the landscape-grass mask (what the landscape material computes from kumaon_ground.png): on every point of the road SURFACE (carriageway + shoulders, from the plugin's prepared
network) the grass weight must be zero. Mirrors ue_landscape_material.py: road_d = R x 32 - 4 m, verge = 1 - smoothstep(0.5, 2.5, road_d), bare = max(verge, A, 0.85 x B), grass = 1 - bare.
Usage: HTS_REGION=uttarakhand python -I audit_grass_mask.py [ground png] [net json]      Prints the share of surface points with grass weight > 0.05 and the worst places."""
import json, math, os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'roads'))
import geo, mapspec as ms
from pngio import read_png
from roadspec import CLASSES
png = sys.argv[1] if len(sys.argv) > 1 else os.path.join(geo.GEN, 'kumaon_ground.png')
net = sys.argv[2] if len(sys.argv) > 2 else os.path.join(geo.GEN, 'kumaon_roads_prepared.json')
img = np.asarray(read_png(png), dtype=np.float32) / 255.0
RES = img.shape[0]; cell = (ms.LS_SIZE - 1) * ms.LS_QUAD_M / RES
def smooth(x, a, b):
    t = np.clip((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t)
def grass_weight(x, y):
    cf = (x - ms.LS_CORNER) / cell - 0.5; rf = (y - ms.LS_CORNER) / cell - 0.5
    c0 = np.clip(np.floor(cf).astype(int), 0, RES - 2); r0 = np.clip(np.floor(rf).astype(int), 0, RES - 2)
    fc = np.clip(cf - c0, 0, 1)[:, None]; fr = np.clip(rf - r0, 0, 1)[:, None]
    v = (img[r0, c0] * (1 - fc) * (1 - fr) + img[r0, c0 + 1] * fc * (1 - fr) + img[r0 + 1, c0] * (1 - fc) * fr + img[r0 + 1, c0 + 1] * fc * fr)
    road_d = v[:, 0] * 32.0 - 4.0
    bare = np.maximum(np.maximum(1 - smooth(road_d, 0.5, 2.5), v[:, 3]), 0.85 * v[:, 2])
    return 1.0 - bare
data = json.load(open(net))
X = []; Y = []; U = []
for r in data['roads']:
    if r.get('tunnel') or r.get('bridge'): continue
    p = np.asarray(r['pts'])
    half = r['half'] if 'half' in r else r['width'] * 0.5 + CLASSES[r['cls']]['shoulder']
    seg = np.hypot(*np.diff(p[:, :2], axis=0).T)
    s = np.concatenate([[0], np.cumsum(seg)])
    if s[-1] < 4: continue
    ss = np.arange(2.0, s[-1] - 2.0, 3.0)
    if len(ss) == 0: continue
    cx = np.interp(ss, s, p[:, 0]); cy = np.interp(ss, s, p[:, 1])
    tx = np.interp(ss + 0.5, s, p[:, 0]) - np.interp(ss - 0.5, s, p[:, 0]); ty = np.interp(ss + 0.5, s, p[:, 1]) - np.interp(ss - 0.5, s, p[:, 1])
    n = np.hypot(tx, ty); n[n < 1e-9] = 1
    nx, ny = -ty / n, tx / n
    for off in (-0.97, -0.5, 0.0, 0.5, 0.97):
        X.append(cx + nx * off * half); Y.append(cy + ny * off * half); U.append(np.full(len(ss), r['uid']))
X = np.concatenate(X); Y = np.concatenate(Y); U = np.concatenate(U)
w = grass_weight(X, Y)
print('road surface points %d: grass weight > 0.05 at %d (%.3f %%), > 0.5 at %d, mean %.4f, max %.2f' % (len(w), (w > 0.05).sum(), 100.0 * (w > 0.05).mean(), (w > 0.5).sum(), w.mean(), w.max()))
o = np.argsort(-w)[:8]
for i in o: print('  worst (%.0f, %.0f) road %d weight %.2f' % (X[i], Y[i], U[i], w[i]))
