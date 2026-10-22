"""Step 5b of the map build: the ground-use texture the landscape material reads next to the biome texture.

One RGBA texture over the whole landscape (4096 px, ~4 m per texel), row 0 = north, written as Data/Generated/<region>/kumaon_ground.png:
  R  road distance   signed distance from the EDGE of the nearest road surface (road width / 2 + shoulder, or a junction pad radius), metres, encoded v = (d + 4) / 32 x 255 (d from -4 to +28 m,
                     0.125 m per step; bilinear filtering of a distance field keeps the edge sharp although the texel is 4 m): the material keeps grass off the road, its shoulders
                     and a verge strip (the road surface is a separate mesh above the landscape: grass there would poke through it) and paints the verge as gravel
  G  farmland        OpenStreetMap farmland / orchard / vineyard (build_landcover.py class 4)
  B  built-up        OpenStreetMap residential / commercial / industrial / military / religious (class 5): dusty ground, no grass
  A  bare ground     OpenStreetMap bare rock / scree / sand / quarry (class 6) and the CUT faces of the roads (carved more than 1 m below the natural ground; fill faces grow over)
Natural steep slopes carry none of these: they stay vegetated (grass, scrub, forest floor) and turn to rock only by the slope rule of the material.
Usage: HTS_REGION=uttarakhand python -X utf8 -I Tools/kumaon/build_ground.py     (after the plugin run: kumaon_carved_z.npy, kumaon_roads_prepared.json; build_landcover.py)
"""
import json, os, sys, time
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'roads'))
import geo, mapspec as ms
from pngio import write_png
from roadspec import CLASSES

OUT = geo.GEN
RES = 4096
SDF_MIN, SDF_MAX = -4.0, 28.0   # encoded range of the road distance (m)
SPACING_M = 2.0                 # distance between the points a road is sampled at


def main():
    t0 = time.time()
    z_full = np.load(os.path.join(OUT, 'kumaon_carved_z.npy'), mmap_mode='r')
    base_full = np.load(os.path.join(OUT, 'kumaon_base_z.npy'), mmap_mode='r')
    step = (ms.LS_SIZE - 1) / RES
    ii = np.minimum((np.arange(RES) * step + step / 2).astype(int), ms.LS_SIZE - 1)
    z = np.asarray(z_full)[np.ix_(ii, ii)].astype(np.float32)
    zb = np.asarray(base_full)[np.ix_(ii, ii)].astype(np.float32)
    cell = (ms.LS_SIZE - 1) * ms.LS_QUAD_M / RES
    cut = np.clip((zb - z - 0.5) / 2.0, 0.0, 1.0)                           # 0 at 0.5 m of cut, 1 from 2.5 m
    rp = os.path.join(OUT, 'kumaon_roads_prepared.json')
    data = json.load(open(rp if os.path.exists(rp) else os.path.join(OUT, 'kumaon_roads.json')))
    dist = np.full((RES, RES), SDF_MAX, np.float32)

    def stamp(x, y, hw):
        """dist = min(dist, distance to (x, y) - hw) over the texels within reach of the point."""
        cf = (x - ms.LS_CORNER) / cell - 0.5; rf = (y - ms.LS_CORNER) / cell - 0.5
        k = int((hw + SDF_MAX) / cell) + 1
        c0, c1, r0, r1 = max(0, int(cf) - k), min(RES, int(cf) + k + 2), max(0, int(rf) - k), min(RES, int(rf) + k + 2)
        if c1 <= c0 or r1 <= r0: return
        yy, xx = np.mgrid[r0:r1, c0:c1]
        d = np.hypot((xx - cf) * cell, (yy - rf) * cell) - hw
        w = dist[r0:r1, c0:c1]
        np.minimum(w, d, out=w)

    n_pts = 0
    for road in data['roads']:
        if road.get('tunnel'): continue                                      # under the hill: nothing on the surface changes
        p = np.asarray(road['pts'])
        hw = road['half'] if 'half' in road else road['width'] * 0.5 + CLASSES[road['cls']]['shoulder']     # the edge of the road SURFACE (carriageway + shoulder), as the mesh has it
        for a, b in zip(p[:-1], p[1:]):
            n = max(1, int(np.hypot(b[0] - a[0], b[1] - a[1]) / SPACING_M))
            for t in np.linspace(0, 1, n, endpoint=False):
                stamp(a[0] + t * (b[0] - a[0]), a[1] + t * (b[1] - a[1]), hw); n_pts += 1
        stamp(p[-1][0], p[-1][1], hw)
    for j in data.get('junctions', []):
        stamp(j['x'], j['y'], j['r'])
    print('road distance field from %d points (%.0f s)' % (n_pts, time.time() - t0))
    road_v = np.clip((np.clip(dist, SDF_MIN, SDF_MAX) - SDF_MIN) / (SDF_MAX - SDF_MIN), 0.0, 1.0)
    lc_path = os.path.join(OUT, 'kumaon_landcover.npy')
    if os.path.exists(lc_path):
        lc = np.load(lc_path)
        if lc.shape != (RES, RES): raise SystemExit('landcover raster is %s, the ground texture %d' % (lc.shape, RES))
    else:
        lc = np.zeros((RES, RES), np.uint8)
    farm = (lc == 4).astype(np.float32); built = (lc == 5).astype(np.float32); bare = np.maximum((lc == 6).astype(np.float32), cut)
    for name, a in (('farm', farm), ('built', built), ('bare', bare)):         # one softening pass: the polygons are hard edged
        a[:] = (a + np.roll(a, 1, 0) + np.roll(a, -1, 0) + np.roll(a, 1, 1) + np.roll(a, -1, 1)) / 5.0
    rgba = np.stack([road_v, farm, built, bare], -1)
    write_png(os.path.join(OUT, 'kumaon_ground.png'), (np.clip(rgba, 0, 1) * 255).round().astype(np.uint8))
    print('ground %d^2 (%.2f m/texel): within 3 m of a road edge %.3f, farmland %.3f, built-up %.3f, bare (incl. cuts) %.3f of the landscape; %.0f s' % (
        RES, cell, (dist < 3.0).mean(), farm.mean(), built.mean(), bare.mean(), time.time() - t0))

if __name__ == '__main__':
    main()
