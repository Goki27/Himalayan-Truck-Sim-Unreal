"""Plots the road network of one region to a PNG (no editor needed): footprints in class colours, overlaps in magenta, junction pads
as white discs, dead ends as cyan dots, roads over their grade limit tinted. Used to look at the network before any mesh exists.
Usage: python -I Tools/roads/plot_region.py CX CY [HALF_M=300] [PX_PER_M=3] [OUT.png] [--roads path]
(CX, CY in game metres, x east, y south)."""
import collections, json, math, os, sys
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', 'kumaon'))
import geo, mapspec as ms
from roadspec import CLASSES
from pngio import write_png

GEN = os.path.join(geo.ROOT, 'Data', 'Generated')
COL = {0: (225, 70, 55), 1: (240, 160, 40), 2: (235, 220, 70), 3: (110, 200, 110), 4: (120, 160, 220), 5: (170, 130, 90)}


def main():
    a = [x for x in sys.argv[1:] if not x.startswith('--')]
    cx, cy = float(a[0]), float(a[1])
    half = float(a[2]) if len(a) > 2 else 300.0
    ppm = float(a[3]) if len(a) > 3 else 3.0
    out = a[4] if len(a) > 4 else os.path.join(GEN, 'plot_%d_%d.png' % (cx, cy))
    path = sys.argv[sys.argv.index('--roads') + 1] if '--roads' in sys.argv else os.path.join(GEN, 'kumaon_roads.json')
    data = json.load(open(path))
    maxcls = int(sys.argv[sys.argv.index('--maxcls') + 1]) if '--maxcls' in sys.argv else 9
    data['roads'] = [r for r in data['roads'] if r['cls'] <= maxcls]
    N = int(2 * half * ppm)
    img = np.full((N, N, 3), 28, np.uint8)
    owner = np.full((N, N), -1, np.int32)
    over = np.zeros((N, N), bool)
    x0, y0 = cx - half, cy - half
    def to_px(x, y): return (np.asarray(x) - x0) * ppm, (np.asarray(y) - y0) * ppm
    order = sorted(range(len(data['roads'])), key=lambda i: -data['roads'][i]['cls'])      # minor first, trunk on top
    ends = []
    for ri in order:
        r = data['roads'][ri]
        p = np.asarray(r['pts'])
        if p[:, 0].max() < x0 - 20 or p[:, 0].min() > x0 + 2 * half + 20 or p[:, 1].max() < y0 - 20 or p[:, 1].min() > y0 + 2 * half + 20:
            continue
        d = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(p[:, :2], axis=0).T))])
        t = np.arange(0.0, d[-1] + 0.2, 0.25)
        q = np.stack([np.interp(t, d, p[:, 0]), np.interp(t, d, p[:, 1])], 1)
        rad = (r['width'] * 0.5 + CLASSES[r['cls']]['shoulder']) * ppm
        px, py = to_px(q[:, 0], q[:, 1])
        R = int(math.ceil(rad))
        sl = np.abs(np.diff(p[:, 2])) / 5.0
        steep = sl.max() > CLASSES[r['cls']]['grade'] * 1.10 if len(sl) else False
        col = np.array(COL[r['cls']], np.float64) * (0.55 if steep else 1.0)
        for dj in range(-R, R + 1):
            for di in range(-R, R + 1):
                if math.hypot(dj, di) > rad: continue
                jj = (py + dj).astype(int); ii = (px + di).astype(int)
                ok = (ii >= 0) & (ii < N) & (jj >= 0) & (jj < N)
                jj, ii = jj[ok], ii[ok]
                prev = owner[jj, ii]
                over[jj, ii] |= (prev >= 0) & (prev != ri)
                owner[jj, ii] = ri
                img[jj, ii] = col.astype(np.uint8)
        ends.append((p[0, :2], len(p) * 5.0)); ends.append((p[-1, :2], len(p) * 5.0))
    img[over] = (255, 0, 255)
    for j in data.get('junctions', []):
        px, py = to_px(j['x'], j['y'])
        rr = j['r'] * ppm
        if px < -rr or py < -rr or px > N + rr or py > N + rr: continue
        ang = np.linspace(0, 2 * math.pi, max(24, int(rr * 6)))
        ii = (px + rr * np.cos(ang)).astype(int); jj = (py + rr * np.sin(ang)).astype(int)
        ok = (ii >= 0) & (ii < N) & (jj >= 0) & (jj < N)
        img[jj[ok], ii[ok]] = (255, 255, 255)
    # free ends (no other road end within 2 m, no pad within its radius + 6 m): cyan
    E = [(r['pts'][0], r) for r in data['roads']] + [(r['pts'][-1], r) for r in data['roads']]
    grid = {}
    for e, r in E: grid.setdefault((int(e[0] // 8), int(e[1] // 8)), []).append(e)
    jg = {}
    for j in data.get('junctions', []): jg.setdefault((int(j['x'] // 40), int(j['y'] // 40)), []).append(j)
    nfree = 0
    for e, r in E:
        if not (x0 - 5 < e[0] < x0 + 2 * half + 5 and y0 - 5 < e[1] < y0 + 2 * half + 5): continue
        gi, gj = int(e[0] // 8), int(e[1] // 8)
        touching = sum(1 for di in (-1, 0, 1) for dj in (-1, 0, 1) for f in grid.get((gi + di, gj + dj), ()) if math.hypot(f[0] - e[0], f[1] - e[1]) < 2.0)
        in_pad = any(math.hypot(j['x'] - e[0], j['y'] - e[1]) < j['r'] + 6.0 for di in (-1, 0, 1) for dj in (-1, 0, 1) for j in jg.get((int(e[0] // 40) + di, int(e[1] // 40) + dj), ()))
        if touching <= 1 and not in_pad:
            px, py = to_px(e[0], e[1]); R = 4
            nfree += 1
            for dj in range(-R, R + 1):
                for di in range(-R, R + 1):
                    if di * di + dj * dj <= R * R and 0 <= int(py) + dj < N and 0 <= int(px) + di < N: img[int(py) + dj, int(px) + di] = (0, 255, 255)
    write_png(out, img)
    print('wrote', out, 'overlap px', int(over.sum()), 'free ends', nfree)


if __name__ == '__main__':
    main()
