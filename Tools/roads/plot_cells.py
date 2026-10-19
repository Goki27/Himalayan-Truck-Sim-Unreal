"""Top-down raster of the generated road MESH (not the network) around a point, no editor needed: every triangle of the cells drawn by slot
(strips in grey tones by class, junction polygons in white, skirts dark, structures brown), edges in black so notches, overlaps and holes show.
Usage: python -I Tools/roads/plot_cells.py X Y [HALF_M=30] [PX_PER_M=14] [OUT.png] [--cells DIR]"""
import json, math, os, sys
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(HERE, '..', 'kumaon'))
import geo, mapspec as ms
from pngio import write_png
from audit_mesh import read_hrc
GEN = os.path.join(geo.ROOT, 'Data', 'Generated')
COL = {'NH': (150, 150, 160), 'SH': (150, 140, 120), 'MDR': (130, 150, 130), 'ODR': (120, 140, 160), 'VIL': (160, 130, 130), 'TRK': (140, 110, 80),
       'JUNCTION': (235, 235, 235), 'SKIRT': (50, 50, 50), 'STRUCT': (150, 100, 60)}


def main():
    a = [x for x in sys.argv[1:] if not x.startswith('--')]
    cx, cy = float(a[0]), float(a[1]); half = float(a[2]) if len(a) > 2 else 30.0
    ppm = float(a[3]) if len(a) > 3 else 14.0
    out = a[4] if len(a) > 4 else os.path.join(GEN, 'cells_%d_%d.png' % (cx, cy))
    cells_dir = sys.argv[sys.argv.index('--cells') + 1] if '--cells' in sys.argv else os.path.join(GEN, 'roads_cells')
    man = json.load(open(os.path.join(cells_dir, 'manifest.json')))
    slots = man['slots']
    N = int(2 * half * ppm)
    img = np.full((N, N, 3), 30, np.uint8)
    zbuf = np.full((N, N), -1e9)
    x0, y0 = cx - half, cy - half
    for rec in man['cells']:
        ox, oy = rec['origin_m']
        if ox > cx + half + 300 or ox + 256 < cx - half - 300 or oy > cy + half + 300 or oy + 256 < cy - half - 300: continue
        if not os.path.exists(os.path.join(cells_dir, rec['file'])): continue
        P, idx = read_hrc(os.path.join(cells_dir, rec['file']))
        W = np.stack([ox + P[:, 0] / 100.0, oy + P[:, 1] / 100.0, P[:, 2] / 100.0], 1)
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
    write_png(out, img)
    print('wrote', out)


if __name__ == '__main__':
    main()
