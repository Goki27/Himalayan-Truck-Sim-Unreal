"""Top-down review image of an exported RoadBuilder build (kumaon_rb_geometry_<tag>.json) over the terrain hillshade:
carriageway between the two edges filled grey (through roads) or orange (junction links), centre lines white, so junction
shapes, gaps, overlaps and kinks can be judged without opening the editor.
Usage: python -I preview_rb.py <tag> [cx cy half_m] [m_per_px]   -> Data/Generated/preview_rb_<tag>[_x_y].png"""
import json, os, sys
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import geo, mapspec as ms
from pngio import write_png

OUT = os.path.join(geo.ROOT, 'Data', 'Generated')


def main():
    tag = sys.argv[1]
    g = json.load(open(os.path.join(OUT, 'kumaon_rb_geometry_%s.json' % tag)))['roads']
    if len(sys.argv) >= 5: cx, cy, half = map(float, sys.argv[2:5])
    else:
        allp = np.vstack([np.asarray(r['c'])[:, :2] for r in g if len(r['c']) > 1])
        lo, hi = allp.min(0), allp.max(0); cx, cy = (lo + hi) / 2; half = float(max(hi - lo)) / 2 + 50
    mpp = float(sys.argv[5]) if len(sys.argv) >= 6 else max(0.5, half * 2 / 4000)
    N = int(half * 2 / mpp)
    x0, y0 = cx - half, cy - half
    z = np.load(os.path.join(OUT, 'kumaon_carved_z.npy'), mmap_mode='r')
    xs = x0 + (np.arange(N) + 0.5) * mpp; ys = y0 + (np.arange(N) + 0.5) * mpp
    ii = np.clip(((xs - ms.LS_CORNER) / ms.LS_QUAD_M).astype(int), 0, ms.LS_SIZE - 1)
    jj = np.clip(((ys - ms.LS_CORNER) / ms.LS_QUAD_M).astype(int), 0, ms.LS_SIZE - 1)
    zz = np.asarray(z[np.ix_(jj, ii)], np.float32)
    gy, gx = np.gradient(zz, mpp)
    hs = np.clip((gx * 0.5 - gy * 0.5 + 0.707) / np.sqrt(gx * gx + gy * gy + 1), 0, 1)
    img = (np.stack([0.42 + 0.3 * hs, 0.5 + 0.3 * hs, 0.36 + 0.25 * hs], -1) * 255).astype(np.uint8)

    def px(p): return ((p[:, 0] - x0) / mpp), ((p[:, 1] - y0) / mpp)

    def fill_strip(l, r, col):
        # quads between matching samples of the two edges (resampled to the same count)
        n = max(len(l), len(r), 2)
        def rs(e):
            e = np.asarray(e)[:, :2]; s = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(e, axis=0).T))])
            t = np.linspace(0, s[-1], n); return np.stack([np.interp(t, s, e[:, 0]), np.interp(t, s, e[:, 1])], 1)
        L, R = rs(l), rs(r)
        if np.hypot(*(L[0] - R[0])) > np.hypot(*(L[0] - R[-1])): R = R[::-1]
        for k in range(n - 1):
            quad = np.array([L[k], L[k + 1], R[k + 1], R[k]])
            qx, qy = px(quad)
            a0, a1 = int(max(0, np.floor(qx.min()))), int(min(N - 1, np.ceil(qx.max())))
            b0, b1 = int(max(0, np.floor(qy.min()))), int(min(N - 1, np.ceil(qy.max())))
            if a1 < a0 or b1 < b0: continue
            X, Y = np.meshgrid(np.arange(a0, a1 + 1) + 0.5, np.arange(b0, b1 + 1) + 0.5)
            ins = np.zeros(X.shape, bool)
            for (ax, ay), (bx, by) in zip(zip(qx, qy), zip(np.roll(qx, -1), np.roll(qy, -1))):
                if ay == by: continue
                c = (ay > Y) != (by > Y)
                ins ^= c & (X < ax + (Y - ay) * (bx - ax) / (by - ay))
            img[b0:b1 + 1, a0:a1 + 1][ins] = col

    for r in sorted(g, key=lambda r: bool(r.get('junction_link'))):
        if len(r['l']) < 2 or len(r['r']) < 2: continue
        fill_strip(r['l'], r['r'], (235, 140, 40) if r.get('junction_link') else (70, 70, 74))
    for r in g:
        if r.get('junction_link') or len(r['c']) < 2: continue
        c = np.asarray(r['c'])[:, :2]
        s = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(c, axis=0).T))])
        t = np.arange(0, s[-1], mpp * 0.7)
        qx, qy = px(np.stack([np.interp(t, s, c[:, 0]), np.interp(t, s, c[:, 1])], 1))
        ok = (qx >= 0) & (qx < N) & (qy >= 0) & (qy < N)
        img[qy[ok].astype(int), qx[ok].astype(int)] = (250, 250, 250)
    name = 'preview_rb_%s%s.png' % (tag, '' if len(sys.argv) < 5 else '_%d_%d' % (cx, cy))
    write_png(os.path.join(OUT, name), img)
    print(name, '%d px, %.2f m/px, %d roads (%d junction links)' % (N, mpp, len(g), sum(1 for r in g if r.get('junction_link'))))


if __name__ == '__main__':
    main()
