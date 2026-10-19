"""Whole-map picture of what the pipeline kept of the OpenStreetMap network and what it removed, plus the kilometres per class.
Red = in the cleaned OSM network (Data/Generated/kumaon_roads_raw.json: after the overlap removal) but NOT in the final game network,
class colours = kept. Usage: python -I Tools/roads/diff_map.py [OUT.png] [PX=2400]"""
import collections, json, math, os, sys
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(HERE, '..', 'kumaon'))
import geo, mapspec as ms
from pngio import write_png
from roadspec import CLASSES
GEN = os.path.join(geo.ROOT, 'Data', 'Generated')
COL = {0: (255, 130, 20), 1: (255, 220, 60), 2: (240, 240, 240), 3: (110, 210, 110), 4: (90, 150, 235)}
GONE = (255, 0, 200)


def length(p):
    return float(np.hypot(*np.diff(np.asarray(p)[:, :2], axis=0).T).sum())


def draw(img, p, col, px_per_m, thick=1):
    p = np.asarray(p)[:, :2]
    d = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(p, axis=0).T))])
    n = max(2, int(d[-1] * px_per_m * 1.2) + 1)
    t = np.linspace(0.0, d[-1], n)
    x = ((np.interp(t, d, p[:, 0]) - ms.LS_CORNER) * px_per_m).astype(int); y = ((np.interp(t, d, p[:, 1]) - ms.LS_CORNER) * px_per_m).astype(int)
    N = img.shape[0]
    for dy in range(thick):
        for dx in range(thick):
            xx = np.clip(x + dx, 0, N - 1); yy = np.clip(y + dy, 0, N - 1)
            img[yy, xx] = col


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(GEN, 'diff_map.png')
    N = int(sys.argv[2]) if len(sys.argv) > 2 else 2400
    extent = (ms.LS_SIZE - 1) * ms.LS_QUAD_M
    ppm = N / extent
    raw = json.load(open(os.path.join(GEN, 'kumaon_roads_raw.json')))['roads']
    fin = json.load(open(os.path.join(GEN, 'kumaon_roads.json')))['roads']
    img = np.full((N, N, 3), 18, np.uint8)
    km_raw = collections.Counter(); km_fin = collections.Counter(); km_gone = collections.Counter()
    # coverage: what the final network (road centre lines within 7 m, junction pads within their radius + 4 m) still paves
    jun = json.load(open(os.path.join(GEN, 'kumaon_roads.json')))['junctions']
    cov = np.zeros((N, N), bool)
    rr = max(1, int(math.ceil(7.0 * ppm)))
    for r in fin:
        p = np.asarray(r['pts'])[:, :2]
        d = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(p, axis=0).T))])
        t = np.linspace(0.0, d[-1], max(2, int(d[-1] * ppm * 1.5) + 1))
        x = ((np.interp(t, d, p[:, 0]) - ms.LS_CORNER) * ppm).astype(int); y = ((np.interp(t, d, p[:, 1]) - ms.LS_CORNER) * ppm).astype(int)
        for dy in range(-rr, rr + 1):
            for dx in range(-rr, rr + 1):
                if dx * dx + dy * dy <= rr * rr: cov[np.clip(y + dy, 0, N - 1), np.clip(x + dx, 0, N - 1)] = True
    for j in jun:
        r_ = int(math.ceil((j['r'] + 4.0) * ppm)); cx = int((j['x'] - ms.LS_CORNER) * ppm); cy = int((j['y'] - ms.LS_CORNER) * ppm)
        yy, xx = np.mgrid[max(cy - r_, 0):min(cy + r_ + 1, N), max(cx - r_, 0):min(cx + r_ + 1, N)]
        cov[yy, xx] |= ((xx - cx) ** 2 + (yy - cy) ** 2 <= r_ * r_)
    gone_parts = []
    for r in sorted(raw, key=lambda r: -r['cls']):
        km_raw[r['cls']] += length(r['pts']) / 1000.0
        p = np.asarray(r['pts'])[:, :2]
        d = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(p, axis=0).T))])
        t = np.arange(0.0, d[-1] + 1e-6, 5.0)
        x = ((np.interp(t, d, p[:, 0]) - ms.LS_CORNER) * ppm).astype(int); y = ((np.interp(t, d, p[:, 1]) - ms.LS_CORNER) * ppm).astype(int)
        gone = ~cov[np.clip(y, 0, N - 1), np.clip(x, 0, N - 1)]
        km_gone[r['cls']] += 5.0 * float(gone.sum()) / 1000.0
        gone_parts.append((x[gone], y[gone]))
    for r in sorted(fin, key=lambda r: -r['cls']):
        if r.get('structure') and r['cls'] > 4: continue
        km_fin[r['cls']] += length(r['pts']) / 1000.0
        draw(img, r['pts'], COL[min(r['cls'], 4)], ppm, thick=2 if r['cls'] <= 1 else 1)
    for gx, gy in gone_parts:
        for dy in range(2):
            for dx in range(2):
                img[np.clip(gy + dy, 0, N - 1), np.clip(gx + dx, 0, N - 1)] = GONE
    write_png(out, img)
    print('wrote', out)
    print('%-6s %9s %9s %12s %9s' % ('class', 'cleaned', 'final', 'really gone', 'of cleaned'))
    for c in range(5):
        print('%-6s %8.1f km %8.1f km %10.1f km %8.0f %%' % (CLASSES[c]['name'], km_raw[c], km_fin[c], km_gone[c], 100.0 * km_gone[c] / max(km_raw[c], 1e-9)))
    print('total  %8.1f km %8.1f km %10.1f km' % (sum(km_raw.values()), sum(km_fin.values()), sum(km_gone.values())))
    print('(the rest of the difference is road length inside junction pads, which the pad polygons pave)')


if __name__ == '__main__':
    main()
