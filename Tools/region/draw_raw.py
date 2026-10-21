"""draw_raw.py out.png cx cy half_m px_per_m [json=raw] : the pieces of a road json around a spot, drawn as lines (colour by class, dual = thicker), node points as dots (white: degree >= 3, yellow: loose end)."""
import json, math, sys, collections
import numpy as np
sys.path.insert(0, 'D:/HimalayanTruckSim_UE/HimalayanTruckSim/Tools/kumaon')
from pngio import write_png
out, cx, cy, half, ppm = sys.argv[1], float(sys.argv[2]), float(sys.argv[3]), float(sys.argv[4]), float(sys.argv[5])
src = sys.argv[6] if len(sys.argv) > 6 else 'kumaon_roads_raw.json'
d = json.load(open('D:/HimalayanTruckSim_UE/HimalayanTruckSim/Data/Generated/uttarakhand/' + src))
roads = [r for r in d['roads'] if any(abs(q[0] - cx) <= half + 5 and abs(q[1] - cy) <= half + 5 for q in r['pts'])]
N = int(2 * half * ppm)
img = np.zeros((N, N, 3), np.uint8) + 25
COL = {0: (240, 90, 90), 1: (240, 170, 60), 2: (120, 220, 120), 3: (90, 160, 240), 4: (170, 170, 170), 5: (120, 100, 80)}
def px(x, y): return int((x - (cx - half)) * ppm), int((y - (cy - half)) * ppm)
def line(a, b, col, th=1):
    x0, y0 = px(a[0], a[1]); x1, y1 = px(b[0], b[1])
    n = max(abs(x1 - x0), abs(y1 - y0), 1)
    for t in range(n + 1):
        x = x0 + (x1 - x0) * t // n; y = y0 + (y1 - y0) * t // n
        for dx in range(-th // 2, th // 2 + 1):
            for dy in range(-th // 2, th // 2 + 1):
                if 0 <= x + dx < N and 0 <= y + dy < N: img[y + dy, x + dx] = col
deg = collections.Counter()
pos = {}
for r in roads:
    deg[tuple(r['a'])] += 1; deg[tuple(r['b'])] += 1
    pos[tuple(r['a'])] = r['pts'][0]; pos[tuple(r['b'])] = r['pts'][-1]
for r in sorted(roads, key=lambda r: -r['cls']):
    th = 3 if r.get('dual') else 1
    for a, b in zip(r['pts'][:-1], r['pts'][1:]): line(a, b, COL.get(r['cls'], (200, 200, 200)), th)
for k, c in deg.items():
    p = pos[k]
    x, y = px(p[0], p[1])
    if not (3 <= x < N - 3 and 3 <= y < N - 3): continue
    col = (255, 255, 255) if c >= 3 else ((255, 255, 0) if c == 1 else None)
    if col:
        for dx in range(-2, 3):
            for dy in range(-2, 3): img[y + dy, x + dx] = col
write_png(out, img)
print('wrote', out, 'pieces', len(roads))
