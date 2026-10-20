"""Step 2 of the Kumaon map build: OpenStreetMap main roads -> game road network.

Takes trunk / primary / secondary roads (and their links) inside the six districts plus a short run beyond the
border, joins them into segments between junctions, compresses them to game space (mapspec.py), smooths away the real
hairpins that shrink below a metre at 1:19, drapes them on the base heightmap and fits a drivable vertical profile.
Writes Data/Generated/kumaon_roads.json and a report. Switchbacks for stretches the profile cannot hold are step 3.
Usage: python -I build_roads.py
"""
import json, math, os, sys, time, collections
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import geo, mapspec as ms

OUT = geo.GEN
CLASSES = {'trunk': 0, 'primary': 1, 'secondary': 2}
# carriageway width in GAME metres (roads keep their real width; only distances compress), by OSM class
WIDTH = {0: 7.0, 1: 5.5, 2: 3.75}
BORDER_BUFFER_M = 15000.0      # real metres of road kept outside Kumaon (exits to the plains, Garhwal, Nepal bridges)
SIMPLIFY_M = 4.0               # game metres: Douglas-Peucker tolerance (real wiggles under ~76 m vanish)
STEP_M = 5.0                   # game metres between road samples
MAX_GRADE = {0: 0.10, 1: 0.11, 2: 0.12}


def kumaon_mask():
    if geo.REGION != 'kumaon':
        # a region map is the whole landscape square: everything inside it (other states, the plains, Nepal) belongs to the world. The district outlines are not used here:
        # five of the 13 district relations of the Uttarakhand extract come out with open rings, which cut a rectangular hole into the middle of Garhwal (no NH7 between
        # Joshimath and Badrinath, no Alaknanda) when they were used as the area of interest
        half = (ms.LS_SIZE - 1) * ms.LS_QUAD_M * 0.5 * ms.H_SCALE
        def test_region(x, y, grown=True):
            return (np.abs(np.asarray(x)) < half) & (np.abs(np.asarray(y)) < half)
        return test_region
    d = geo.districts()
    rings = []
    for n in geo.DISTRICTS:
        for r in d[n]:
            x, y = geo.to_xy(np.array([p[0] for p in r]), np.array([p[1] for p in r]))
            rings.append((x, y))
    cell, x0, y0, nx, ny = 1000.0, -170000.0, 170000.0, 360, 340
    m = geo.ring_mask(rings, x0, y0, cell, nx, ny)
    # grow by the border buffer (square dilation, 1 km cells)
    k = int(BORDER_BUFFER_M / cell)
    g = m.copy()
    for dy in range(-k, k + 1):
        for dx in range(-k, k + 1):
            g |= np.roll(np.roll(m, dy, 0), dx, 1)
    def test(x, y, grown=True):
        i = ((np.asarray(x) - x0) / cell).astype(int); j = ((y0 - np.asarray(y)) / cell).astype(int)
        ok = (i >= 0) & (i < nx) & (j >= 0) & (j < ny)
        out = np.zeros(np.shape(i), bool); src = g if grown else m
        out[ok] = src[j[ok], i[ok]]
        return out
    return test


def douglas_peucker(p, tol):
    if len(p) < 3: return p
    keep = np.zeros(len(p), bool); keep[0] = keep[-1] = True
    stack = [(0, len(p) - 1)]
    while stack:
        a, b = stack.pop()
        if b <= a + 1: continue
        ab = p[b] - p[a]; L = np.hypot(*ab)
        seg = p[a + 1:b] - p[a]
        dist = np.abs(seg[:, 0] * ab[1] - seg[:, 1] * ab[0]) / L if L > 1e-9 else np.hypot(seg[:, 0], seg[:, 1])
        i = int(np.argmax(dist))
        if dist[i] > tol:
            keep[a + 1 + i] = True; stack += [(a, a + 1 + i), (a + 1 + i, b)]
    return p[keep]


def chaikin(p, n=2):
    for _ in range(n):
        if len(p) < 3: break
        q = [p[0]]
        for a, b in zip(p[:-1], p[1:]):
            q += [0.75 * a + 0.25 * b, 0.25 * a + 0.75 * b]
        q.append(p[-1]); p = np.array(q)
    return p


SMOOTH_SIGMA_M = {0: 6.0, 1: 5.0, 2: 4.0}    # game metres: wiggles much shorter than ~3 sigma are real hairpins
                                              # squeezed by 1:19; they go, designed hairpins come back in step 3


def smooth_line(p, sigma, step=2.0):
    """Gaussian smoothing along the line (ends fixed), on a 2 m resample; keeps the corridor, drops sub-scale wiggles."""
    q, s = resample(p, step)
    if len(q) < 5: return q
    k = int(3 * sigma / step)
    w = np.exp(-0.5 * (np.arange(-k, k + 1) * step / sigma) ** 2); w /= w.sum()
    pad = np.pad(q, ((k, k), (0, 0)), mode='reflect', reflect_type='odd')
    out = np.stack([np.convolve(pad[:, 0], w, 'valid'), np.convolve(pad[:, 1], w, 'valid')], 1)
    out[0], out[-1] = q[0], q[-1]
    return out


def resample(p, step):
    s = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(p, axis=0).T))])
    n = max(2, int(s[-1] / step) + 1)
    t = np.linspace(0, s[-1], n)
    return np.stack([np.interp(t, s, p[:, 0]), np.interp(t, s, p[:, 1])], 1), t


class Terrain:
    def __init__(self):
        self.z = np.load(os.path.join(OUT, 'kumaon_base_z.npy'), mmap_mode='r')

    def sample(self, x, y):
        fi = (np.asarray(x) - ms.LS_CORNER) / ms.LS_QUAD_M; fj = (np.asarray(y) - ms.LS_CORNER) / ms.LS_QUAD_M
        fi = np.clip(fi, 0, ms.LS_SIZE - 1.001); fj = np.clip(fj, 0, ms.LS_SIZE - 1.001)
        i = fi.astype(int); j = fj.astype(int); a = fi - i; b = fj - j
        z = self.z
        return (z[j, i] * (1 - a) + z[j, i + 1] * a) * (1 - b) + (z[j + 1, i] * (1 - a) + z[j + 1, i + 1] * a) * b


def fit_profile(zt, step, gmax, za=None, zb=None, iters=3):
    """Road heights that stay close to the terrain but never exceed gmax: smooth, pin the junction ends (so every road
    meeting there has the same height), then clamp the slope both ways. If the ends are too far apart in height for the
    length, the clamp cannot hold and the segment is flagged for switchbacks (step 3)."""
    z = zt.astype(np.float64).copy()
    k = max(1, int(30.0 / step))                       # 30 m running mean first
    if len(z) > 2 * k + 1:
        z = np.convolve(np.pad(z, k, mode='edge'), np.ones(2 * k + 1) / (2 * k + 1), 'valid')
    if za is not None: z[0] = za
    if zb is not None: z[-1] = zb
    dz = gmax * step
    for _ in range(iters):
        for i in range(1, len(z) - 1): z[i] = min(max(z[i], z[i - 1] - dz), z[i - 1] + dz)
        for i in range(len(z) - 2, 0, -1): z[i] = min(max(z[i], z[i + 1] - dz), z[i + 1] + dz)
    return z


_JZ = {}
def junction_z(k, terrain):
    """One height per junction: the terrain there, smoothed over 20 m (shared by every road that meets)."""
    if k not in _JZ:
        x, y = geo.to_xy(k[0], k[1]); gx, gy = ms.real_xy_to_game(x, y)
        ox = np.array([0, 10, -10, 0, 0, 7, -7, 7, -7]); oy = np.array([0, 0, 0, 10, -10, 7, 7, -7, -7])
        _JZ[k] = float(np.mean(terrain.sample(gx + ox, gy + oy)))
    return _JZ[k]


def merge_chains(segs):
    """Joins segments end to end through points where exactly two segments of the same class meet."""
    ends = collections.defaultdict(list)
    for i, s in enumerate(segs):
        ends[s['a']].append(i); ends[s['b']].append(i)
    used = [False] * len(segs)
    out = []
    def other(s, k): return s['b'] if s['a'] == k else s['a']
    def oriented(s, start):
        if s['a'] == start: return s['lat'], s['lon']
        return s['lat'][::-1], s['lon'][::-1]
    for i, s in enumerate(segs):
        if used[i]: continue
        used[i] = True
        lat, lon = s['lat'], s['lon']; a, b = s['a'], s['b']
        for direction in (0, 1):
            while True:
                tip = b if direction == 0 else a
                nxt = [j for j in ends[tip] if not used[j]]
                if len(ends[tip]) != 2 or len(nxt) != 1 or segs[nxt[0]]['cls'] != s['cls'] or segs[nxt[0]]['dual'] != s['dual']: break
                j = nxt[0]; used[j] = True
                la, lo = oriented(segs[j], tip)
                if direction == 0:
                    lat = np.concatenate([lat, la[1:]]); lon = np.concatenate([lon, lo[1:]]); b = other(segs[j], tip)
                else:
                    lat = np.concatenate([la[::-1][:-1], lat]); lon = np.concatenate([lo[::-1][:-1], lon]); a = other(segs[j], tip)
        out.append(dict(cls=s['cls'], ref=s['ref'], name=s['name'], dual=s['dual'], a=a, b=b, lat=lat, lon=lon))
    return out


def main():
    t0 = time.time()
    inside = kumaon_mask()
    r = json.load(open(os.path.join(geo.RAW, 'osm', 'roads.json'), encoding='utf-8'))

    # ---- graph over shared coordinates
    key = lambda p: (round(p['lat'], 7), round(p['lon'], 7))
    ways = []
    for e in r['elements']:
        t = e.get('tags', {})
        if e['type'] != 'way' or 'highway' not in t: continue
        hw = t['highway'].replace('_link', '')
        if hw not in CLASSES: continue
        g = e['geometry']
        lat = np.array([p['lat'] for p in g]); lon = np.array([p['lon'] for p in g])
        x, y = geo.to_xy(lat, lon)
        if not inside(x, y).any(): continue
        dual = False
        if t.get('oneway') in ('yes', '1', 'true') and not t['highway'].endswith('_link') and t.get('junction') != 'roundabout':
            # a dual carriageway compresses to < 1 m between its halves: keep one half (the one heading east-north-east
            # overall) as a 4-lane road and drop the other
            if (x[-1] - x[0]) + 0.3 * (y[-1] - y[0]) < 0: continue
            dual = True
        ways.append(dict(cls=CLASSES[hw], ref=t.get('ref', ''), name=t.get('name:en') or t.get('name', ''), dual=dual,
                         keys=[key(p) for p in g], lat=lat, lon=lon))
    deg = collections.Counter()
    for w in ways:
        for k in w['keys']: deg[k] += 1
        deg[w['keys'][0]] += 1; deg[w['keys'][-1]] += 1          # way ends always split
    # split every way at junction points into segments
    segs = []
    for w in ways:
        start = 0
        for i in range(1, len(w['keys'])):
            if deg[w['keys'][i]] >= 3 or i == len(w['keys']) - 1:
                segs.append(dict(cls=w['cls'], ref=w['ref'], name=w['name'], dual=w['dual'], a=w['keys'][start], b=w['keys'][i],
                                 lat=w['lat'][start:i + 1], lon=w['lon'][start:i + 1]))
                start = i
    print(f'{len(ways)} ways -> {len(segs)} raw segments ({time.time() - t0:.0f} s)')
    segs = merge_chains(segs)
    print(f'merged into {len(segs)} roads between junctions')

    terrain = Terrain()
    roads = []
    stats = collections.defaultdict(lambda: dict(real_km=0, game_km=0, n=0, over=0, cut=[], fill=[]))
    for s in segs:
        x, y = geo.to_xy(s['lat'], s['lon'])
        keep = inside(x, y)
        if not keep.any(): continue
        real_len = float(np.hypot(np.diff(x), np.diff(y)).sum())
        gx, gy = ms.real_xy_to_game(x, y)
        p = np.stack([gx, gy], 1)
        p = douglas_peucker(p, SIMPLIFY_M)
        p = chaikin(p, 2)
        p = smooth_line(p, SMOOTH_SIGMA_M[s['cls']])
        p, sdist = resample(p, STEP_M)
        if len(p) < 2: continue
        zt = terrain.sample(p[:, 0], p[:, 1])
        za = junction_z(s['a'], terrain); zb = junction_z(s['b'], terrain)
        zr = fit_profile(zt, STEP_M, MAX_GRADE[s['cls']], za, zb)
        diff = zr - zt
        steep = np.abs(np.diff(zr)) / STEP_M > MAX_GRADE[s['cls']] * 1.02 if len(zr) > 1 else np.zeros(1, bool)
        st = stats[s['cls']]
        st['infeasible_n'] = st.get('infeasible_n', 0) + int(steep.any())
        st['infeasible_m'] = st.get('infeasible_m', 0) + float(steep.sum() * STEP_M)
        st['real_km'] += real_len / 1000; st['game_km'] += sdist[-1] / 1000; st['n'] += 1
        st['cut'].append(float(-diff.min())); st['fill'].append(float(diff.max()))
        grade_t = np.abs(np.diff(zt)) / STEP_M if len(zt) > 1 else np.zeros(1)
        st['over'] += float((grade_t > MAX_GRADE[s['cls']]).sum() * STEP_M / 1000)
        roads.append(dict(cls=s['cls'], ref=s['ref'], name=s['name'], dual=s['dual'],
                          width=WIDTH[s['cls']] * (2.0 if s['dual'] else 1.0), real_m=round(real_len, 1),
                          needs_switchbacks=bool(steep.any()),
                          a=list(s['a']), b=list(s['b']),
                          pts=[[round(float(a), 2), round(float(b), 2), round(float(c), 2)] for a, b, c in zip(p[:, 0], p[:, 1], zr)],
                          max_cut=round(float(-diff.min()), 2), max_fill=round(float(diff.max()), 2)))
    # junctions: every point where two or more roads end; one flat paved pad at the shared height
    ends = collections.defaultdict(list)
    for r in roads:
        ends[tuple(r['a'])].append((r['pts'][0], r['width'])); ends[tuple(r['b'])].append((r['pts'][-1], r['width']))
    junctions = []
    for k, lst in ends.items():
        if len(lst) < 2: continue
        x = float(np.mean([p[0] for p, _ in lst])); y = float(np.mean([p[1] for p, _ in lst])); z = float(np.mean([p[2] for p, _ in lst]))
        junctions.append(dict(x=round(x, 2), y=round(y, 2), z=round(z, 2), n=len(lst),
                              r=round(max(w for _, w in lst) * 0.5 + 1.5 + 1.0, 2)))
    print(f'{len(junctions)} junctions')
    json.dump(dict(roads=roads, junctions=junctions, step_m=STEP_M, note='game metres; x east, y south, z road surface'),
              open(os.path.join(OUT, 'kumaon_roads_raw.json'), 'w'))
    for c in sorted(stats):
        st = stats[c]; cut = np.array(st['cut']); fill = np.array(st['fill'])
        print(f"class {c}: {st['n']} segs, real {st['real_km']:.0f} km -> game {st['game_km']:.1f} km "
              f"(1:{st['real_km'] / max(st['game_km'], 1e-6):.0f}), terrain over max grade {st['over']:.1f} km game, "
              f"cut p50 {np.median(cut):.1f} p95 {np.percentile(cut, 95):.1f} max {cut.max():.1f} m, "
              f"fill p50 {np.median(fill):.1f} p95 {np.percentile(fill, 95):.1f} max {fill.max():.1f} m; "
              f"too steep for the grade limit: {st.get('infeasible_n', 0)} segs, {st.get('infeasible_m', 0):.0f} m")
    print(f'{len(roads)} road segments written ({time.time() - t0:.0f} s)')


if __name__ == '__main__':
    main()
