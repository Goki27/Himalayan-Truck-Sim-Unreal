"""Step 4 of the Kumaon map build: the vegetation (biome) texture the PCG forest graph reads.

One RGBA texture over the whole landscape (4096 px, ~4 m per texel), row 0 = north, written as
Data/Generated/kumaon_biome.png:
  R  conifer density 0..1   spruce / deodar / blue pine belt by REAL altitude (game z x 10): ramps in 1,600-2,000 m,
                            full to 3,200 m, out by 3,700 m (tree line); 0.35 in the 1,000-1,600 m chir pine belt until a
                            chir pine asset arrives
  G  broadleaf density      sal / oak / mixed: 300-1,800 m, strongest in the Bhabar foot-hills, thin on the Terai plains
  B  undergrowth density    ferns and shrubs under the forests on gentle-to-moderate slopes
  A  allowed (1) / never (0) roads + shoulders + 4 m, junction pads, cut and fill faces, slopes over ~55 deg, district
                            HQ centres (towns come later), above 4,000 m. Nothing solid ever lands in a lane (rule R8).
Forests get large clearings from low-frequency noise (villages, terraces and meadows on the gentler ground).
Usage: python -I build_biome.py
"""
import json, os, sys, time
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import geo, mapspec as ms
from pngio import write_png

OUT = geo.GEN
RES = 4096

# Vegetation limits in slope (dz / dx, game metres). The game's slopes are ~1.9x the real ones (1:19 horizontal, 1:10 vertical): a hillside that is a 35 degree forest in reality is a 53 degree face here.
# HTS_SLOPE_MODE=real (default): the limits follow the REAL slope, forest holds to about 45 degrees real (the hills of the Nainital corridor stood half bare with the first version);
# HTS_SLOPE_MODE=game: the first version (forest thins from 42 to 52 degrees game and stops at 54 = 36 real).
MODE = os.environ.get('HTS_SLOPE_MODE', 'real')
if MODE == 'game': S_THIN, S_ALLOW, S_UNDER = (0.9, 1.3), 1.4, (0.5, 0.9)
else: S_THIN, S_ALLOW, S_UNDER = (1.3, 2.0), 2.1, (0.8, 1.4)


def ramp(x, a, b):
    return np.clip((x - a) / (b - a), 0.0, 1.0)


def value_noise(n, cells, seed):
    rng = np.random.default_rng(seed)
    g = rng.random((cells + 2, cells + 2)).astype(np.float32)
    idx = np.arange(n, dtype=np.float32) * cells / n
    i0 = idx.astype(np.int32); f = idx - i0; f = f * f * (3 - 2 * f)
    rows = g[i0] * (1 - f)[:, None] + g[i0 + 1] * f[:, None]
    return rows[:, i0] * (1 - f)[None, :] + rows[:, i0 + 1] * f[None, :]


def main():
    t0 = time.time()
    z_full = np.load(os.path.join(OUT, 'kumaon_carved_z.npy'), mmap_mode='r')
    base_full = np.load(os.path.join(OUT, 'kumaon_base_z.npy'), mmap_mode='r')
    step = (ms.LS_SIZE - 1) / RES
    ii = np.minimum((np.arange(RES) * step + step / 2).astype(int), ms.LS_SIZE - 1)
    z = np.asarray(z_full)[np.ix_(ii, ii)].astype(np.float32)
    zb = np.asarray(base_full)[np.ix_(ii, ii)].astype(np.float32)
    cell = (ms.LS_SIZE - 1) * ms.LS_QUAD_M / RES               # metres per texel
    alt = z * ms.V_SCALE
    gy, gx = np.gradient(z, cell)
    slope = np.sqrt(gx * gx + gy * gy)

    # clearings and patchiness
    patch = 0.55 * value_noise(RES, 64, 7) + 0.45 * value_noise(RES, 256, 11)
    clear = ramp(patch, 0.30, 0.45)

    conifer = np.maximum(ramp(alt, 1600, 2000) * (1 - ramp(alt, 3200, 3700)), 0.35 * ramp(alt, 1000, 1150) * (1 - ramp(alt, 1600, 2000)))
    broad = ramp(alt, 250, 350) * (1 - ramp(alt, 1500, 1800)) * (0.35 + 0.65 * ramp(alt, 350, 700))
    conifer *= clear * (1 - 0.5 * ramp(slope, *S_THIN))
    broad *= clear * (1 - 0.5 * ramp(slope, *S_THIN))
    # OpenStreetMap land cover (build_landcover.py), where the region has it: mapped forest carries trees at full strength (the altitude says which kind), fields, meadows, towns, bare rock and
    # wetland carry none, scrub a third; unmapped land keeps the altitude-based forest with its clearings (the data is patchy in the hills)
    lc_path = os.path.join(OUT, 'kumaon_landcover.npy')
    if os.path.exists(lc_path):
        lc = np.load(lc_path)
        if lc.shape != (RES, RES): raise SystemExit('landcover raster is %s, the biome %d' % (lc.shape, RES))
        alt_c = np.maximum(ramp(alt, 1600, 2000) * (1 - ramp(alt, 3200, 3700)), 0.35 * ramp(alt, 1000, 1150) * (1 - ramp(alt, 1600, 2000)))
        alt_b = ramp(alt, 250, 350) * (1 - ramp(alt, 1500, 1800)) * (0.35 + 0.65 * ramp(alt, 350, 700))
        steep = 1 - 0.5 * ramp(slope, *S_THIN)
        forest = lc == 1
        # mapped forest: no clearing noise; where the altitude belt would be empty (mapped forest at 1,200 m is chir pine, at 3,600 m birch) a floor keeps it a forest
        fc = np.maximum(alt_c, np.where(alt > 1000, 0.45, 0.0)) * (1 - ramp(alt, 3700, 4000)) * steep
        fb = np.maximum(alt_b, np.where(alt <= 1600, 0.55, 0.0)) * steep
        conifer = np.where(forest, fc, conifer); broad = np.where(forest, fb, broad)
        scrub = lc == 2
        conifer = np.where(scrub, 0.3 * conifer, conifer); broad = np.where(scrub, 0.3 * broad, broad)
        none = np.isin(lc, [3, 4, 5, 6, 7])
        conifer = np.where(none, 0.0, conifer); broad = np.where(none, 0.0, broad)
        print('land cover applied: forest %.3f scrub %.3f none %.3f of the landscape' % (forest.mean(), scrub.mean(), none.mean()))
    under = np.clip(conifer + broad, 0, 1) * (1 - ramp(slope, *S_UNDER))

    # exclusion: roads, pads, earthworks, cliffs, high ground, district HQ centres
    allow = np.ones((RES, RES), np.float32)
    # carved ground: the road bed and its earthworks stay clear. HTS_CARVE_TREES=1 (default) lets the forest grow back on the outer parts: a cut deeper than 2.5 m (where the ground paint turns bare, build_ground.py)
    # and a fill higher than 6 m stay bare, everything between 0.4 and those limits is vegetated (a quarter of the Nainital hills is carved by more than 0.4 m, 17 % by more than 2 m).
    dz = z - zb
    if os.environ.get('HTS_CARVE_TREES', '1') == '1':
        allow[(dz < -2.5) | (dz > 6.0)] = 0.0
    else:
        allow[np.abs(dz) > 0.4] = 0.0                           # the first version: every carved texel clear
    allow[slope > S_ALLOW] = 0.0
    allow[alt > 4000] = 0.0
    rp = os.path.join(OUT, 'kumaon_roads_prepared.json')                    # the plugin's prepared network (what is really built), when the region has one
    data = json.load(open(rp if os.path.exists(rp) else os.path.join(OUT, 'kumaon_roads.json')))
    def stamp(x, y, rad):
        c = int((x - ms.LS_CORNER) / cell); r = int((y - ms.LS_CORNER) / cell); k = int(rad / cell) + 1
        r0, r1, c0, c1 = max(0, r - k), min(RES, r + k + 1), max(0, c - k), min(RES, c + k + 1)
        if r1 <= r0 or c1 <= c0: return
        yy, xx = np.mgrid[r0:r1, c0:c1]
        m = (xx - c) ** 2 + (yy - r) ** 2 <= (rad / cell) ** 2
        allow[r0:r1, c0:c1][m] = 0.0
    roads = list(data['roads'])
    # where RoadBuilder has built the roads its exported geometry is the truth (same rule as carve.py)
    rb_path = os.path.join(OUT, 'kumaon_rb_geometry.json'); area_path = os.path.join(OUT, 'ue_rb_area_args.json')
    if os.path.exists(rb_path) and os.path.exists(area_path):
        area = json.load(open(area_path))
        def outside(p, pad=300.0): return np.hypot(p[0] - area['x'], p[1] - area['y']) > area['r'] + pad
        roads = [r for r in roads if outside(r['pts'][len(r['pts']) // 2])]
        data['junctions'] = [j for j in data.get('junctions', []) if outside((j['x'], j['y']))]
        for rb in json.load(open(rb_path))['roads']:
            c = np.asarray(rb['c']); l = np.asarray(rb['l']); r_ = np.asarray(rb['r'])
            if len(c) < 2 or len(l) < 1 or len(r_) < 1: continue
            m = c[len(c) // 2]
            width = float(np.min(np.hypot(l[:, 0] - m[0], l[:, 1] - m[1])) + np.min(np.hypot(r_[:, 0] - m[0], r_[:, 1] - m[1])))
            roads.append(dict(width=width, pts=c.tolist()))
    for road in roads:
        if road.get('tunnel'): continue                                      # under the hill: the forest keeps the ground above it
        p = np.asarray(road['pts'])
        rad = road['width'] * 0.5 + 1.5 + 4.0
        for a, b in zip(p[:-1], p[1:]):
            n = max(1, int(np.hypot(b[0] - a[0], b[1] - a[1]) / (cell * 0.75)))
            for t in np.linspace(0, 1, n + 1):
                stamp(a[0] + t * (b[0] - a[0]), a[1] + t * (b[1] - a[1]), rad)
    for j in data.get('junctions', []):
        stamp(j['x'], j['y'], j['r'] + 1.5 + 4.0)
    places = json.load(open(os.path.join(OUT, 'kumaon_places.json')))['places']
    # town centres: the first version cleared 220 m (district HQ) and 90 m (towns) of every tree round a place for "the town that comes later": a 440 m disc is 8 km of real ground, the
    # hills round Nainital, Almora and Dehradun stood bare. The houses (build_villages.py) and roads clear their own ground in build_forest.py now, a town square keeps a small disc.
    for p in places:
        if p['hq']: stamp(p['x'], p['y'], 45.0)
        elif p['importance'] <= 2: stamp(p['x'], p['y'], 25.0)

    rgba = np.stack([conifer, broad, under, allow], -1)
    write_png(os.path.join(OUT, 'kumaon_biome.png'), (rgba * 255).round().astype(np.uint8))
    print(f'biome {RES}^2 ({cell:.2f} m/texel): conifer {conifer.mean():.3f}, broadleaf {broad.mean():.3f}, '
          f'allowed {allow.mean():.3f}; {time.time() - t0:.0f} s')


if __name__ == '__main__':
    main()
