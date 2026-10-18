"""Step 3 of the Kumaon map build: cut and fill the terrain along every road.

Inside the carriageway + shoulders the ground is set just under the road surface; beyond that it meets the natural
slope through a cut face (steep, 1 : 0.6 - rock cuttings like the real hill roads) or a fill embankment (1 : 1.5).
Minor roads are carved first and major roads last, so a highway wins at a junction. Writes:
  Data/Generated/kumaon_carved.r16 / kumaon_carved_z.npy   heightmap for the Unreal landscape
  Data/Generated/kumaon_roads_preview.png                  hillshade + roads, 4096 px, for review
Usage: python -I carve.py
"""
import json, os, sys, time
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import geo, mapspec as ms
from pngio import write_png

OUT = os.path.join(geo.ROOT, 'Data', 'Generated')
SHOULDER_M = 1.5          # gravel shoulder beyond the carriageway each side (game metres)
DRAIN_M = 1.0             # flat drain strip before the cut face
CUT_SLOPE = 1.0 / 0.6     # metres up per metre out (59 deg)
FILL_SLOPE = 1.0 / 1.5    # metres down per metre out (34 deg)
SINK_M = 0.30             # ground sits this far under the road surface (the road mesh has skirts down to it)
MAX_BAND_M = 40.0         # the cut/fill face never reaches further than this from the road edge


def carve(z, roads):
    q = ms.LS_QUAD_M
    for r in sorted(roads, key=lambda r: -r['cls']):              # secondary first, trunk last
        p = np.asarray(r['pts'], np.float64)
        half = r['width'] * 0.5 + SHOULDER_M
        flat = half + DRAIN_M
        # process the road in chunks of samples; each chunk touches a window of the heightmap
        for c0 in range(0, len(p), 24):
            c = p[c0:c0 + 25]
            band = flat + MAX_BAND_M
            x0, y0 = c[:, 0].min() - band, c[:, 1].min() - band
            x1, y1 = c[:, 0].max() + band, c[:, 1].max() + band
            i0 = max(0, int((x0 - ms.LS_CORNER) / q)); i1 = min(ms.LS_SIZE - 1, int((x1 - ms.LS_CORNER) / q) + 1)
            j0 = max(0, int((y0 - ms.LS_CORNER) / q)); j1 = min(ms.LS_SIZE - 1, int((y1 - ms.LS_CORNER) / q) + 1)
            if i1 <= i0 or j1 <= j0: continue
            vx = ms.LS_CORNER + np.arange(i0, i1 + 1) * q
            vy = ms.LS_CORNER + np.arange(j0, j1 + 1) * q
            X, Y = np.meshgrid(vx, vy)
            # distance to the chunk's centre polyline and the road height at the closest point
            best_d = np.full(X.shape, np.inf); best_z = np.zeros(X.shape)
            for a, b in zip(c[:-1], c[1:]):
                abx, aby = b[0] - a[0], b[1] - a[1]
                L2 = abx * abx + aby * aby
                if L2 < 1e-9: continue
                t = np.clip(((X - a[0]) * abx + (Y - a[1]) * aby) / L2, 0, 1)
                px, py = a[0] + t * abx, a[1] + t * aby
                d = np.hypot(X - px, Y - py)
                closer = d < best_d
                best_d = np.where(closer, d, best_d)
                best_z = np.where(closer, a[2] + t * (b[2] - a[2]), best_z)
            win = z[j0:j1 + 1, i0:i1 + 1]
            road = best_z - SINK_M
            out = np.maximum(best_d - flat, 0.0)
            upper = np.where(best_d <= flat, road, road + out * CUT_SLOPE)
            lower = np.where(best_d <= flat, road, road - out * FILL_SLOPE)
            near = best_d <= band
            new = np.clip(win, lower, upper)
            win[near] = new[near]
    return z


def carve_junctions(z, junctions):
    """A flat disc at each junction (the shared height), meeting the slope like the roads do. Runs after the roads."""
    q = ms.LS_QUAD_M
    for jn in junctions:
        flat = jn['r'] + DRAIN_M
        band = flat + MAX_BAND_M
        i0 = max(0, int((jn['x'] - band - ms.LS_CORNER) / q)); i1 = min(ms.LS_SIZE - 1, int((jn['x'] + band - ms.LS_CORNER) / q) + 1)
        j0 = max(0, int((jn['y'] - band - ms.LS_CORNER) / q)); j1 = min(ms.LS_SIZE - 1, int((jn['y'] + band - ms.LS_CORNER) / q) + 1)
        if i1 <= i0 or j1 <= j0: continue
        X, Y = np.meshgrid(ms.LS_CORNER + np.arange(i0, i1 + 1) * q, ms.LS_CORNER + np.arange(j0, j1 + 1) * q)
        d = np.hypot(X - jn['x'], Y - jn['y'])
        win = z[j0:j1 + 1, i0:i1 + 1]
        road = jn['z'] - SINK_M
        out = np.maximum(d - flat, 0.0)
        upper = np.where(d <= flat, road, road + out * CUT_SLOPE)
        lower = np.where(d <= flat, road, road - out * FILL_SLOPE)
        near = d <= band
        win[near] = np.clip(win, lower, upper)[near]
    return z


def main():
    t0 = time.time()
    z = np.load(os.path.join(OUT, 'kumaon_base_z.npy')).astype(np.float32)
    data = json.load(open(os.path.join(OUT, 'kumaon_roads.json')))
    roads = data['roads']
    z0 = z.copy()
    carve(z, roads)
    carve_junctions(z, data.get('junctions', []))
    lp = os.path.join(OUT, 'landmark_placements.json')
    if os.path.exists(lp):
        # landmark terraces: same flat-disc carving as junctions, at the landmark's road-level height
        carve_junctions(z, [dict(x=m['x'], y=m['y'], z=m['z'], r=m['r']) for m in json.load(open(lp))])
    moved = np.abs(z - z0)
    print(f'carved {len(roads)} roads in {time.time() - t0:.0f} s; vertices moved > 0.5 m: {(moved > 0.5).sum()}, max {moved.max():.1f} m')
    np.save(os.path.join(OUT, 'kumaon_carved_z.npy'), z)
    ms.z_to_u16(z).astype('<u2').tofile(os.path.join(OUT, 'kumaon_carved.r16'))

    # preview: 2 px per 8 m (4064 px), roads drawn by class
    step = 4
    zp = z[::step, ::step]
    gy, gx = np.gradient(zp, ms.LS_QUAD_M * step)
    n = np.sqrt(gx * gx + gy * gy + 1)
    hs = np.clip((gx * 0.5 - gy * 0.5 + 0.707) / n, 0, 1)
    t = np.clip(zp / 500.0, 0, 1)
    rgb = (np.stack([0.35 + 0.5 * t, 0.45 + 0.35 * t, 0.25 + 0.6 * t], -1) * (0.35 + 0.65 * hs[..., None]) * 255).astype(np.uint8)
    col = {0: (230, 60, 40), 1: (250, 200, 40), 2: (250, 250, 250)}
    P = zp.shape[0]
    for r in sorted(roads, key=lambda r: -r['cls']):
        p = np.asarray(r['pts'])
        px = ((p[:, 0] - ms.LS_CORNER) / (ms.LS_QUAD_M * step)).astype(int)
        py = ((p[:, 1] - ms.LS_CORNER) / (ms.LS_QUAD_M * step)).astype(int)
        ok = (px >= 0) & (px < P) & (py >= 0) & (py < P)
        rgb[py[ok], px[ok]] = col[r['cls']]
    write_png(os.path.join(OUT, 'kumaon_roads_preview.png'), rgb)
    print(f'done in {time.time() - t0:.0f} s')


if __name__ == '__main__':
    main()
