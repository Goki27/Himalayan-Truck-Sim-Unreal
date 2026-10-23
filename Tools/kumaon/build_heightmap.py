"""Step 1 of the Kumaon map build: real elevation -> game landscape heightmap.

Reads the SRTM-based 1-arcsecond tiles of the region (geo.DEM_BOX: the tiles of its download box in Data/Raw/dem), compresses 1:19 horizontally and 1:10
vertically (mapspec.py), and writes:
  Data/Generated/kumaon_base.r16        raw little-endian uint16, 8129 x 8129, row 0 = north (Unreal landscape import)
  Data/Generated/kumaon_base_z.npy      float32 game heights (m) for the road and dressing steps
  Data/Generated/kumaon_preview.png     2032 px hillshade with the six district borders (for review)
Usage: HTS_REGION=<region> python -I build_heightmap.py      (without HTS_REGION: Kumaon; HTS_GEN=<folder> writes somewhere else)
"""
import gzip, json, os, sys, time
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import geo, mapspec as ms
from pngio import write_png

OUT = geo.GEN
TILE = 3601
LAT_MIN, LAT_MAX, LON_MIN, LON_MAX = geo.DEM_BOX


def load_mosaic():
    """One int16 grid over lat 28..31, lon 78..81 at 1 arcsecond; row 0 = 31 N."""
    n = (LAT_MAX - LAT_MIN) * 3600 + 1
    m = (LON_MAX - LON_MIN) * 3600 + 1
    grid = np.zeros((n, m), np.int16)
    for lat in range(LAT_MIN, LAT_MAX):
        for lon in range(LON_MIN, LON_MAX):
            path = os.path.join(geo.RAW, 'dem', f'N{lat:02d}E{lon:03d}.hgt.gz')
            t = np.frombuffer(gzip.decompress(open(path, 'rb').read()), '>i2').reshape(TILE, TILE)
            r0 = (LAT_MAX - 1 - lat) * 3600
            c0 = (lon - LON_MIN) * 3600
            grid[r0:r0 + TILE, c0:c0 + TILE] = t
    voids = int((grid < -1000).sum())
    if voids:
        # nearest valid fill along rows (the tiles are already void-filled; this is a guard)
        bad = grid < -1000
        idx = np.where(~bad, np.arange(grid.shape[1])[None, :], 0)
        np.maximum.accumulate(idx, axis=1, out=idx)
        grid = grid[np.arange(grid.shape[0])[:, None], idx]
    return grid, voids


def sample(grid, lat, lon):
    """Bilinear sample of the mosaic at lat/lon arrays (clamped at the mosaic edge)."""
    r = (LAT_MAX - lat) * 3600.0
    c = (lon - LON_MIN) * 3600.0
    r = np.clip(r, 0, grid.shape[0] - 1.001)
    c = np.clip(c, 0, grid.shape[1] - 1.001)
    r0 = np.floor(r).astype(np.int32); c0 = np.floor(c).astype(np.int32)
    fr = (r - r0).astype(np.float32); fc = (c - c0).astype(np.float32)
    g00 = grid[r0, c0].astype(np.float32); g01 = grid[r0, c0 + 1].astype(np.float32)
    g10 = grid[r0 + 1, c0].astype(np.float32); g11 = grid[r0 + 1, c0 + 1].astype(np.float32)
    return (g00 * (1 - fc) + g01 * fc) * (1 - fr) + (g10 * (1 - fc) + g11 * fc) * fr


def terrain_detail(z, seed=1919):
    """Ridged fractal detail at 8-256 m (game) wavelengths that 30 m elevation data cannot carry at 1:19: rock ribs,
    gullies and spurs. Amplitude follows the local slope (flat Terai and valley floors stay flat, steep sides get up
    to ~6 m), so towns and plains are untouched. Deterministic (seed) so a rebuild gives the same world."""
    rng = np.random.default_rng(seed)
    N = z.shape[0]
    gy, gx = np.gradient(z.astype(np.float32), ms.LS_QUAD_M)
    slope = np.sqrt(gx * gx + gy * gy)                       # rise over run
    weight = np.clip((slope - 0.08) / 0.6, 0.0, 1.0)         # 0 below ~5 deg, 1 above ~35 deg
    detail = np.zeros_like(z, dtype=np.float32)
    for cell_m, amp in ((256.0, 3.0), (128.0, 1.8), (64.0, 1.0), (32.0, 0.55), (16.0, 0.3), (8.0, 0.15)):
        step = int(cell_m / ms.LS_QUAD_M)
        n = N // step + 3
        g = rng.standard_normal((n, n)).astype(np.float32)
        # bilinear upsample of the coarse random grid
        idx = np.arange(N, dtype=np.float32) / step
        i0 = idx.astype(np.int32); f = idx - i0
        rows = g[i0] * (1 - f)[:, None] + g[i0 + 1] * f[:, None]
        layer = rows[:, i0] * (1 - f)[None, :] + rows[:, i0 + 1] * f[None, :]
        ridged = 1.0 - np.abs(layer)                          # sharp crests, rounded troughs
        detail += (ridged - 0.5) * 2.0 * amp
    return detail * weight


def hillshade(z, cell):
    gy, gx = np.gradient(z, cell)
    # light from the north-west, 45 degrees up
    nx, ny, nz = -gx, gy, np.ones_like(z)
    n = np.sqrt(nx * nx + ny * ny + nz * nz)
    lx, ly, lz = -0.5, 0.5, 0.707
    return np.clip((nx * lx + ny * ly + nz * lz) / n, 0, 1)


def main():
    t0 = time.time()
    os.makedirs(OUT, exist_ok=True)
    grid, voids = load_mosaic()
    print(f'mosaic {grid.shape} min {grid.min()} max {grid.max()} voids {voids} ({time.time() - t0:.0f} s)')

    N = ms.LS_SIZE
    z = np.empty((N, N), np.float32)
    i = np.arange(N)
    for j0 in range(0, N, 512):
        j = np.arange(j0, min(N, j0 + 512))
        gx, gy = ms.vertex_xy(i[None, :], j[:, None])
        lat, lon = ms.game_to_latlon(gx, gy)
        z[j0:j0 + len(j)] = ms.alt_to_game_z(sample(grid, lat, lon))
    print(f'game heights: {z.min():.1f} .. {z.max():.1f} m (real {z.min() * ms.V_SCALE:.0f} .. {z.max() * ms.V_SCALE:.0f} m), {time.time() - t0:.0f} s')

    z += terrain_detail(z)
    print(f'detail added; heights now {z.min():.1f} .. {z.max():.1f} m ({time.time() - t0:.0f} s)')

    u = ms.z_to_u16(z)
    clipped = int(((u == 0) | (u == 65535)).sum())
    u.astype('<u2').tofile(os.path.join(OUT, 'kumaon_base.r16'))
    np.save(os.path.join(OUT, 'kumaon_base_z.npy'), z)

    # preview: every 4th vertex (8 m), hillshade x height tint, district borders in white
    step = 4
    zp = z[::step, ::step]
    hs = hillshade(zp * 1.0, ms.LS_QUAD_M * step)
    t = np.clip(zp / 500.0, 0, 1)
    rgb = np.stack([0.35 + 0.5 * t, 0.45 + 0.35 * t, 0.25 + 0.6 * t], -1) * (0.35 + 0.65 * hs[..., None]) * 255
    d = geo.districts() if geo.DISTRICTS else {}
    P = zp.shape[0]
    for name in geo.DISTRICTS:
        for ring in d[name]:
            lat = np.array([p[0] for p in ring]); lon = np.array([p[1] for p in ring])
            gx, gy = ms.latlon_to_game(lat, lon)
            # densify so the border draws as a line
            px = (gx - ms.LS_CORNER) / (ms.LS_QUAD_M * step); py = (gy - ms.LS_CORNER) / (ms.LS_QUAD_M * step)
            for a in range(len(px) - 1):
                n = int(max(abs(px[a + 1] - px[a]), abs(py[a + 1] - py[a]))) + 1
                xs = np.linspace(px[a], px[a + 1], n + 1).astype(int); ys = np.linspace(py[a], py[a + 1], n + 1).astype(int)
                ok = (xs >= 0) & (xs < P) & (ys >= 0) & (ys < P)
                rgb[ys[ok], xs[ok]] = (255, 255, 255)
    write_png(os.path.join(OUT, 'kumaon_preview.png'), rgb)

    meta = dict(size=N, quad_m=ms.LS_QUAD_M, corner_m=ms.LS_CORNER, actor_z_m=ms.LS_ACTOR_Z_M, zscale=ms.LS_ZSCALE,
                h_scale=ms.H_SCALE, v_scale=ms.V_SCALE, lat0=geo.LAT0, lon0=geo.LON0,
                z_min=float(z.min()), z_max=float(z.max()), clipped_vertices=clipped, voids_filled=voids,
                source='SRTM-based 1 arcsec skadi tiles (AWS Open Data elevation-tiles-prod), N%02d-N%02d E%03d-E%03d' % (LAT_MIN, LAT_MAX - 1, LON_MIN, LON_MAX - 1))
    json.dump(meta, open(os.path.join(OUT, 'kumaon_base.json'), 'w'), indent=1)
    print(json.dumps(meta, indent=1))
    print(f'done in {time.time() - t0:.0f} s')


if __name__ == '__main__':
    main()
