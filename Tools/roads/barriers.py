"""HtsRoads roadside furniture: crash barriers, parapets, guard stones and breast walls, built from the final network and the carved ground.

Rules (producer feedback 2026-10-19: the same yellow-black block on both sides everywhere looked wrong; barriers must be one-sided, varied and
human, at their real size):
  * only the VALLEY side gets a barrier (the ground falls away at least VALLEY_DROP_M within a few metres of the road edge), which includes
    the outer edge of every hairpin; the hill side gets a rubble breast wall where a cut face rises close to the road
  * the type follows the class and the drop: masonry parapet wall (BRO style, also whitewashed or plain), white guard stones, W-beam crash
    barrier and concrete crash barrier on the trunk roads; some valley stretches get nothing at all (a broken, unprotected edge)
  * nothing is regular: segment lengths, gaps, heights, lean, a missing piece with its rubble, bent W-beam, paint that is faded or alternates
  * real sizes: parapet 0.75-1.0 m high and 0.42-0.5 m thick, guard stone 0.55 m, W-beam rail 0.75 m, concrete barrier 0.8 m
  * none inside junction pads, none on bridges (their rails are built with the bridge) or in tunnels
Writes Data/Generated/furn_cells/ (the same .hrc cell format as the road cells; slots PARAPET, STEEL, CONCRETE, ROCK) for
Tools/roads/ue_furn_import.py. Vertex colour: R = paint style (0 plain, 64 whitewash + black base, 128 BRO yellow-black blocks, 192 white-black
blocks), G = weathering, B = random per piece, A = alternating-block flag. UV = (metres along, metres up the face).
Usage: python -I Tools/roads/barriers.py [--out DIR] [--limit N]"""
import collections, json, math, os, sys, time
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(HERE, '..', 'kumaon'))
import geo, mapspec as ms
import gen_roads as g
from roadspec import CLASSES

GEN = g.GEN
FURN_SLOTS = ['PARAPET', 'STEEL', 'CONCRETE', 'ROCK']
g.MAT_SLOTS = FURN_SLOTS
g.SLOT_ID = {n: i for i, n in enumerate(FURN_SLOTS)}

VALLEY_DROP_M = 1.8          # the ground this far (or more) below the road edge, measured BEYOND the flat verge (carve.DRAIN_M 2.2 m): a valley side
HILL_RISE_M = 4.5            # the ground this far above the road beyond the verge: a high cut face worth a breast wall (every cut road has a 2-3 m one)
OUT1_M = 4.5; OUT2_M = 7.0   # where the ground is measured, metres outside the barrier line (the verge ends about 2.5 m out)
STEP = 1.0                   # sampling along the road (m)
MIN_RUN_M = 12.0
OUTSIDE_M = 0.36             # centre line of the valley furniture beyond the edge of the road surface (width / 2 + shoulder)
PAD_CLEAR_M = 6.0            # no furniture this close to a junction pad
STYLES = {0: 'plain', 64: 'whitewash', 128: 'bro', 192: 'blocks'}
END_BARRIER_BACK_M = 1.5     # a road-closed barrier stands this far before the end of a free highway end
END_BLOCK_M = 3.0            # ... made of concrete blocks this long, painted yellow-black in turns


# ------------------------------------------------------------------------------------------------ geometry
def extrude(cells, key, P, T, N, prof, slot, colour, hs=None, lean=None, closed=True, caps=True, u0=0.0):
    """Sweeps the cross-section `prof` (list of (lateral, up) points of a convex outline) along the footing line P (m, 3) with unit tangent T and
    outward lateral axis N (both (m, 2)). hs scales the height per station, lean shifts the top sideways per metre of height.
    One quad strip per profile edge (own vertices, flat normals across the face); end caps are fans. colour = (R, G, B, A) uint8."""
    m = len(P)
    if m < 2: return 0
    prof = np.asarray(prof, np.float64)
    if closed and not np.allclose(prof[0], prof[-1]): prof = np.vstack([prof, prof[:1]])
    hs = np.ones(m) if hs is None else hs
    lean = np.zeros(m) if lean is None else lean
    s = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(P[:, :2], axis=0).T))])
    cen = prof[:-1].mean(axis=0) if closed else prof.mean(axis=0)
    ntri = 0
    def at(i, lat, up):
        z = P[i, 2] + up * hs[i]
        l = lat + lean[i] * up
        return np.array([P[i, 0] + N[i, 0] * l, P[i, 1] + N[i, 1] * l, z])
    for e in range(len(prof) - 1):
        a, b = prof[e], prof[e + 1]
        edge = b - a
        out = np.array([edge[1], -edge[0]])                    # a normal of the edge in (lateral, up); pick the one pointing away from the section centre
        if float(np.dot(out, 0.5 * (a + b) - cen)) < 0: out = -out
        L = max(float(np.hypot(*edge)), 1e-9)
        rowsA = np.array([at(i, a[0], a[1]) for i in range(m)]); rowsB = np.array([at(i, b[0], b[1]) for i in range(m)])
        Pv = np.empty((2 * m, 3)); Pv[0::2] = rowsA; Pv[1::2] = rowsB
        Nv = np.zeros((2 * m, 3))
        for i in range(m):
            nn = N[i] * out[0]; Nv[2 * i, :2] = nn; Nv[2 * i + 1, :2] = nn; Nv[2 * i, 2] = out[1]; Nv[2 * i + 1, 2] = out[1]
        Nv /= np.maximum(np.linalg.norm(Nv, axis=1, keepdims=True), 1e-9)
        UV = np.zeros((2 * m, 2)); UV[0::2, 0] = u0 + s; UV[1::2, 0] = u0 + s; UV[0::2, 1] = a[1]; UV[1::2, 1] = b[1]
        C = np.tile(np.array(colour, np.uint8), (2 * m, 1))
        tris = []
        for i in range(m - 1):
            q = [2 * i, 2 * i + 1, 2 * i + 2, 2 * i + 3]
            for t in ((q[0], q[1], q[3]), (q[0], q[3], q[2])):
                nn = np.cross(Pv[t[1]] - Pv[t[0]], Pv[t[2]] - Pv[t[0]])
                if float(np.dot(nn, nn)) < 1e-14: continue
                w = Nv[t[0]]
                tris.append(t if float(np.dot(nn, w)) >= 0 else (t[0], t[2], t[1]))
        if tris:
            cells.add(key, Pv, Nv, UV, C, np.array(tris), slot); ntri += len(tris)
    if caps and closed and m >= 2:
        for i, sgn in ((0, -1.0), (m - 1, 1.0)):
            poly = prof[:-1]
            pts = np.array([at(i, l, u) for l, u in poly]); ctr = pts.mean(axis=0)
            Pv = np.vstack([pts, ctr[None, :]])
            nrm = np.array([T[i, 0] * sgn, T[i, 1] * sgn, 0.0])
            Nv = np.tile(nrm, (len(Pv), 1))
            UV = np.zeros((len(Pv), 2)); UV[:, 0] = poly[:, 0].tolist() + [0.0]; UV[:, 1] = poly[:, 1].tolist() + [0.0]
            tris = []
            for k in range(len(poly)):
                t = (k, (k + 1) % len(poly), len(poly))
                nn = np.cross(Pv[t[1]] - Pv[t[0]], Pv[t[2]] - Pv[t[0]])
                tris.append(t if float(np.dot(nn, nrm)) >= 0 else (t[0], t[2], t[1]))
            cells.add(key, Pv, Nv, UV, np.tile(np.array(colour, np.uint8), (len(Pv), 1)), np.array(tris), slot); ntri += len(tris)
    return ntri


def box(cells, key, c, t, n, half_t, half_n, h, slot, colour, lean=0.0, top_shrink=0.85, sink=0.25):
    """A stone block / post: centre c (xyz at the foot), tangent t and outward axis n, tapering a little to the top, leaning by `lean` (m per m)."""
    prof = [(-half_n, -sink), (-half_n, h), (half_n * top_shrink, h), (half_n, -sink)]
    P = np.array([c, c + np.array([t[0], t[1], 0.0]) * 2 * half_t])
    P[0, :2] -= t * half_t; P[1, :2] -= t * half_t
    T = np.array([t, t]); N = np.array([n, n])
    return extrude(cells, key, P, T, N, [(-half_n, -sink), (-half_n * top_shrink, h), (half_n * top_shrink, h), (half_n, -sink)], slot, colour,
                   lean=np.array([lean, lean]), closed=True, caps=True)


# ------------------------------------------------------------------------------------------------ sampling a road
def sample_road(r):
    """Uniform samples (STEP m) of a road's smoothed centre line: positions (xyz), unit tangents, lateral axes (left = +)."""
    base = g.resample_spline(r['pts'])
    d = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(base[:, :2], axis=0).T))])
    L = float(d[-1])
    if L < 6.0: return None
    s = np.arange(0.0, L + 1e-6, STEP)
    P = np.stack([np.interp(s, d, base[:, k]) for k in range(3)], 1)
    T = g.tangents(P)
    N = np.stack([-T[:, 1], T[:, 0]], 1)
    return s, P, T, N


def smooth(x, k):
    if len(x) < 3: return x
    w = np.ones(2 * k + 1) / (2 * k + 1)
    return np.convolve(np.pad(x, k, mode='edge'), w, 'valid')


def runs(mask, on, off, s, min_len, gap):
    """Hysteresis runs of x >= on that continue while x >= off, bridging gaps shorter than `gap` m; returns [(i0, i1)]."""
    out = []
    n = len(mask); i = 0
    while i < n:
        if mask[i] < on: i += 1; continue
        j = i
        while j + 1 < n and mask[j + 1] >= off: j += 1
        out.append([i, j]); i = j + 1
    merged = []
    for a, b in out:
        if merged and s[a] - s[merged[-1][1]] <= gap: merged[-1][1] = b
        else: merged.append([a, b])
    return [(a, b) for a, b in merged if s[b] - s[a] >= min_len]


def pick_style(rng, cls, drop):
    """Valley-side barrier type for a stretch: (kind, paint style)."""
    w = {
        0: [('wbeam', 0.45), ('concrete', 0.22), ('parapet', 0.25), ('none', 0.08)],
        1: [('parapet', 0.38), ('wbeam', 0.27), ('guard', 0.18), ('concrete', 0.07), ('none', 0.10)],
        2: [('guard', 0.38), ('parapet', 0.34), ('none', 0.28)],
        3: [('guard', 0.42), ('parapet', 0.26), ('none', 0.32)],
        4: [('guard', 0.30), ('parapet', 0.08), ('none', 0.62)],
    }[min(cls, 4)]
    if drop > 8.0: w = [(k, v) for k, v in w if k != 'none'] or w
    ks, ps = zip(*w)
    kind = ks[int(rng.choice(len(ks), p=np.array(ps) / sum(ps)))]
    if kind in ('parapet', 'guard'):
        style = int(rng.choice([0, 64, 128, 192], p=[0.28, 0.34, 0.22, 0.16]))
    else:
        style = 0
    return kind, style


def surf_z(P, lat, hw, crown):
    al = abs(lat)
    return P[2] - crown * min(al, hw) - 0.04 * max(al - hw, 0.0)


def is_structure(r):
    """A bridge or tunnel piece: the raw network marks it 'structure', the plugin's prepared network 'bridge' / 'tunnel'. Their rails and walls are built with the structure."""
    return bool(r.get('structure') or r.get('bridge') or r.get('tunnel'))


def free_main_ends(roads, pads):
    """(uid, side) of the ends of class 0-2 roads that touch nothing: not an arm of a pad that still has two arms, no other road end within 1.5 m. These are the
    highway ends in the open (the district edge of the data, or a gap the pipeline could not close): they get a road-closed barrier instead of just stopping."""
    G = 40.0
    arm = {(u, sd) for j in pads if len(j.get('arms', ())) >= 2 for u, sd in j['arms']}
    eg = collections.defaultdict(list)
    for r in roads:
        for sd in (0, 1):
            e = r['pts'][0] if sd == 0 else r['pts'][-1]
            eg[(int(e[0] // G), int(e[1] // G))].append((r['uid'], sd, e))
    out = set()
    for r in roads:
        if r['cls'] > 2 or is_structure(r) or len(r['pts']) < 2: continue
        for sd in (0, 1):
            if (r['uid'], sd) in arm: continue
            e = r['pts'][0] if sd == 0 else r['pts'][-1]
            if any(u != r['uid'] and math.hypot(f[0] - e[0], f[1] - e[1]) <= 1.5 for di in (-1, 0, 1) for dj in (-1, 0, 1) for u, s2, f in eg.get((int(e[0] // G) + di, int(e[1] // G) + dj), ())): continue
            out.add((r['uid'], sd))
    return out


def build_end(cells, P, T, N, s, side_end, hw, half, crown, rng):
    """A road-closed barrier across a free highway end: a row of concrete blocks (New Jersey profile, 0.8 m) across the whole carriageway and shoulders, END_BARRIER_BACK_M before
    the end of the road, painted yellow-black in turns. Returns the number of triangles."""
    n = len(s)
    k = max(1, int(round(END_BARRIER_BACK_M / STEP)))
    i = n - 1 - k if side_end == 1 else k
    if i < 1 or i > n - 2: return 0
    fwd = T[i] if side_end == 1 else -T[i]                                              # out of the road, past its end
    lat = N[i]
    span = half - 0.30
    ls = np.arange(-span, span + 1e-6, 0.5)
    Q = np.array([[P[i, 0] + lat[0] * l, P[i, 1] + lat[1] * l, surf_z(P[i], l, hw, crown)] for l in ls])
    key = g.Cells.key(P[i, 0], P[i, 1])
    weather = int(rng.integers(40, 200)); ntri = 0
    prof = [(-0.30, -0.2), (-0.30, 0.06), (-0.17, 0.35), (-0.10, 1.0), (0.10, 1.0), (0.17, 0.35), (0.30, 0.06), (0.30, -0.2)]
    per = max(2, int(round(END_BLOCK_M / 0.5)))
    for bi, a in enumerate(range(0, len(Q) - 1, per)):
        b = min(len(Q), a + per + 1)
        Qb = Q[a:b]
        if len(Qb) < 2: continue
        Tb = np.tile(lat, (len(Qb), 1)); Nb = np.tile(fwd, (len(Qb), 1))
        colour = (128, weather + int(rng.integers(-25, 25)), int(rng.integers(0, 255)), 255 if (bi % 2) else 0)
        ntri += extrude(cells, key, Qb, Tb, Nb, prof, 'CONCRETE', colour, hs=np.full(len(Qb), 0.8), u0=float(ls[a] + span))
    return ntri


def build_road(cells, r, ground, pads, rng, stats, free_ends=()):
    smp = sample_road(r)
    if smp is None: return
    s, P, T, N = smp
    cls = r['cls']; spec = CLASSES[cls]
    hw = r['width'] * 0.5; half = hw + spec['shoulder']; crown = spec['crown']
    n = len(s)
    lat_b = half + OUTSIDE_M                    # the furniture stands beside the surface, never on it (the widest piece, a concrete barrier, is 0.60 m thick)
    # --- ground beside both edges (the carved heightmap the landscape is built from)
    drops = {}; rises = {}
    for side in (+1.0, -1.0):
        zs_out = ground.at_many(P[:, 0] + N[:, 0] * side * (lat_b + OUT1_M), P[:, 1] + N[:, 1] * side * (lat_b + OUT1_M))
        zs_far = ground.at_many(P[:, 0] + N[:, 0] * side * (lat_b + OUT2_M), P[:, 1] + N[:, 1] * side * (lat_b + OUT2_M))
        zr = np.array([surf_z(P[i], side * lat_b, hw, crown) for i in range(n)])
        drops[side] = smooth(zr - np.minimum(zs_out, zs_far + 0.3), 4)
        rises[side] = smooth(np.maximum(zs_out, zs_far) - zr, 4)
    # --- keep out of junction pads and off the very ends
    clear = np.ones(n, bool)
    clear[s < 5.0] = False; clear[s > s[-1] - 5.0] = False
    for j in pads:
        if abs(j['x'] - P[0, 0]) > 400 and abs(j['x'] - P[-1, 0]) > 400: continue
        d = np.hypot(P[:, 0] - j['x'], P[:, 1] - j['y'])
        clear &= d > j['r'] + PAD_CLEAR_M
    for side_end in (0, 1):
        if (r['uid'], side_end) in free_ends and s[-1] >= 10.0:
            stats['end barriers'] += build_end(cells, P, T, N, s, side_end, hw, half, crown, rng) > 0
    for side in (+1.0, -1.0):
        mask = np.where(clear, drops[side], 0.0)
        for i0, i1 in runs(mask, VALLEY_DROP_M, VALLEY_DROP_M * 0.65, s, MIN_RUN_M, 14.0):
            maxdrop = float(drops[side][i0:i1 + 1].max())
            kind, style = pick_style(rng, cls, maxdrop)
            stats[kind] += s[i1] - s[i0]
            if kind == 'none': continue
            build_valley(cells, P, T, N, s, i0, i1, side, lat_b, hw, crown, kind, style, rng, r)
        hill = np.where(clear, rises[side], 0.0)
        for i0, i1 in runs(hill, HILL_RISE_M, HILL_RISE_M * 0.7, s, 20.0, 10.0):
            if rng.random() < (0.35 if cls <= 1 else 0.7 if cls <= 3 else 0.9): continue          # breast walls only on some of the high cuts
            stats['breast'] += s[i1] - s[i0]
            build_breast(cells, P, T, N, s, i0, i1, -side if False else side, half, hw, crown, hill, rng)


def slice_path(P, T, N, s, i0, i1, lat, hw, crown, side, z_extra=0.0):
    idx = np.arange(i0, i1 + 1)
    Q = P[idx].copy()
    for k, i in enumerate(idx):
        Q[k, 0] += N[i, 0] * side * lat; Q[k, 1] += N[i, 1] * side * lat; Q[k, 2] = surf_z(P[i], side * lat, hw, crown) + z_extra
    return Q, T[idx], N[idx] * side, s[idx]


def build_valley(cells, P, T, N, s, i0, i1, side, lat_b, hw, crown, kind, style, rng, r):
    key_of = lambda i: g.Cells.key(P[i, 0], P[i, 1])
    i = i0
    weather = int(rng.integers(40, 200))
    if kind in ('parapet', 'concrete'):
        thick = float(rng.uniform(0.42, 0.50)) if kind == 'parapet' else 0.60
        hbase = float(rng.uniform(0.78, 0.98)) if kind == 'parapet' else 0.80
        seg_i = 0
        while i < i1:
            ln = float(rng.uniform(1.8, 5.5)) if kind == 'parapet' else 3.0
            j = int(min(i1, i + max(2, round(ln / STEP))))
            gap = float(rng.choice([0.0, 0.0, 0.06, 0.18, 0.35], p=[0.4, 0.2, 0.2, 0.15, 0.05])) if kind == 'parapet' else 0.02
            missing = kind == 'parapet' and rng.random() < 0.045
            Q, T2, N2, s2 = slice_path(P, T, N, s, i, j, lat_b, hw, crown, side)
            if not missing and len(Q) >= 2:
                h = hbase + float(rng.normal(0, 0.05))
                lean = float(rng.normal(0, 0.02))
                colour = (style if kind == 'parapet' else 0, weather + int(rng.integers(-25, 25)), int(rng.integers(0, 255)), 255 if (seg_i % 2) else 0)
                hs = np.full(len(Q), h) * (1.0 + 0.01 * np.sin(np.arange(len(Q)) * 2.3))
                if kind == 'parapet':
                    prof = [(-thick / 2, -0.25), (-thick / 2, 1.0 - 0.08), (-thick / 2 + 0.04, 1.0), (thick / 2 - 0.04, 1.0), (thick / 2, 1.0 - 0.08), (thick / 2, -0.25)]
                    slot = 'PARAPET'
                else:                                                                       # a New Jersey profile
                    prof = [(-0.30, -0.2), (-0.30, 0.06), (-0.17, 0.35), (-0.10, 1.0), (0.10, 1.0), (0.17, 0.35), (0.30, 0.06), (0.30, -0.2)]
                    slot = 'CONCRETE'
                prof = [(a, b * (1.0 if b < 0 else 1.0)) for a, b in prof]
                # heights are scaled per station by hs, the footing sink (negative up) stays: scale only the positive part
                extrude(cells, key_of(i), Q, T2, N2, prof, slot, colour, hs=hs, lean=np.full(len(Q), lean), u0=float(s2[0]))
            elif missing:                                                                    # the wall fell: a few stones lie in the verge
                Q, T2, N2, s2 = slice_path(P, T, N, s, i, j, lat_b, hw, crown, side)
                for _ in range(int(rng.integers(2, 6))):
                    k = int(rng.integers(0, len(Q))); off = float(rng.uniform(0.2, 1.0))
                    c = Q[k].copy(); c[:2] += N2[k] * off
                    box(cells, key_of(i), c, T2[k], N2[k], float(rng.uniform(0.15, 0.3)), float(rng.uniform(0.12, 0.22)), float(rng.uniform(0.12, 0.3)), 'ROCK',
                        (0, 120, int(rng.integers(0, 255)), 0), lean=float(rng.normal(0, 0.15)), top_shrink=0.8, sink=0.1)
            i = int(min(i1, j + max(0, round(gap / STEP)))) if gap >= STEP else j
            if gap >= STEP: i = j + 1
            seg_i += 1
            if j >= i1: break
    elif kind == 'guard':
        spacing = float(rng.uniform(2.2, 3.2))
        sacc = s[i0]
        while sacc <= s[i1]:
            k = int(np.clip(np.searchsorted(s, sacc), i0, i1))
            if rng.random() > 0.06:
                c = np.array([P[k, 0] + N[k, 0] * side * lat_b, P[k, 1] + N[k, 1] * side * lat_b, surf_z(P[k], side * lat_b, hw, crown)])
                colour = (style if style in (64, 192) else 64, weather + int(rng.integers(-25, 25)), int(rng.integers(0, 255)), 0)
                box(cells, key_of(k), c, T[k], N[k] * side, 0.14 + float(rng.normal(0, 0.01)), 0.14, 0.55 + float(rng.normal(0, 0.05)), 'PARAPET', colour,
                    lean=float(rng.normal(0, 0.05)), top_shrink=0.78)
            sacc += spacing + float(rng.normal(0, 0.45))
    elif kind == 'wbeam':
        Q, T2, N2, s2 = slice_path(P, T, N, s, i0, i1, lat_b, hw, crown, side)
        # rail: a flat strip 0.30 m high at 0.55-0.85 m with a little noise (bent sections)
        bend = np.zeros(len(Q))
        for _ in range(max(0, int((s[i1] - s[i0]) / 90.0))):
            if rng.random() < 0.6:
                c = int(rng.integers(0, len(Q))); w = int(rng.integers(2, 5)); bend[max(0, c - w):c + w + 1] = rng.uniform(0.08, 0.30)
        N3 = N2.copy()
        Qb = Q.copy(); Qb[:, :2] += N2 * bend[:, None]
        prof = [(-0.025, 0.55), (-0.025, 0.85), (0.025, 0.85), (0.025, 0.55)]
        colour = (0, weather, int(rng.integers(0, 255)), 0)
        step = 12
        for a in range(0, len(Qb) - 1, step):
            b = min(len(Qb), a + step + 1)
            extrude(cells, key_of(i0 + a), Qb[a:b], T2[a:b], N3[a:b], prof, 'STEEL', colour, u0=float(s2[a]))
        sacc = s[i0]
        while sacc <= s[i1]:
            k = int(np.clip(np.searchsorted(s, sacc), i0, i1))
            if rng.random() > 0.05:
                kk = k - i0
                c = Qb[min(kk, len(Qb) - 1)].copy(); c[:2] += N2[min(kk, len(Qb) - 1)] * 0.07
                box(cells, key_of(k), c, T[k], N[k] * side, 0.05, 0.09, 0.92, 'STEEL', (0, weather, 0, 0), top_shrink=1.0, sink=0.35)
            sacc += 4.0


def build_breast(cells, P, T, N, s, i0, i1, side, half, hw, crown, hill, rng):
    """Rubble breast wall on the hill side: pieces 3-8 m long, 1.0-2.4 m high, batter (leaning back), coping on top."""
    i = i0
    key_of = lambda k: g.Cells.key(P[k, 0], P[k, 1])
    lat = half + 0.25
    while i < i1:
        ln = float(rng.uniform(3.0, 8.0)); j = int(min(i1, i + max(2, round(ln / STEP))))
        if rng.random() < 0.06:
            i = j; continue
        h = float(np.clip(hill[i:j + 1].mean() - 0.3, 1.0, 2.4)) + float(rng.normal(0, 0.1))
        Q, T2, N2, s2 = slice_path(P, T, N, s, i, j, lat, hw, crown, side)
        thick = 0.55
        # the wall stands on the hill side: its face toward the road leans back into the slope (outward axis = away from the road)
        prof = [(-0.12, -0.3), (0.0, 1.0), (thick - 0.05, 1.0), (thick + 0.15, -0.3)]
        colour = (32, int(rng.integers(60, 190)), int(rng.integers(0, 255)), 0)
        extrude(cells, key_of(i), Q, T2, N2, prof, 'ROCK', colour, hs=np.full(len(Q), h), u0=float(s2[0]))
        i = j


def main():
    t0 = time.time()
    out_dir = os.path.join(GEN, 'furn_cells')
    if '--out' in sys.argv: out_dir = os.path.abspath(sys.argv[sys.argv.index('--out') + 1])
    limit = int(sys.argv[sys.argv.index('--limit') + 1]) if '--limit' in sys.argv else None
    data = json.load(open(os.path.join(GEN, 'kumaon_roads.json')))
    pads = data.get('junctions', [])
    trims = g.mouth_trims(data['roads'], pads)                          # the road meshes are cut back at crowded junctions (gen_roads.mouth_trims): so are the barriers
    roads = [g.trim_road(r, trims.get((r['uid'], 0), 0.0), trims.get((r['uid'], 1), 0.0)) if ((r['uid'], 0) in trims or (r['uid'], 1) in trims) else r
             for r in data['roads'] if not is_structure(r)]
    if limit: roads = roads[:limit]
    os.makedirs(out_dir, exist_ok=True)
    for f in os.listdir(out_dir):
        if f.endswith('.hrc'): os.remove(os.path.join(out_dir, f))
    ground = g.Ground()
    cells = g.Cells()
    stats = collections.Counter()
    free_ends = free_main_ends(data['roads'], pads)
    print('free highway ends that get a road-closed barrier: %d' % len(free_ends), flush=True)
    for n, r in enumerate(roads):
        rng = np.random.default_rng((r['uid'] * 2654435761) & 0xFFFFFFFF)
        build_road(cells, r, ground, pads, rng, stats, free_ends)
        if n % 2000 == 0: print('  road %d / %d (%.0f s)' % (n, len(roads), time.time() - t0), flush=True)
    manifest = dict(version=1, cell_m=g.CELL_M, corner_m=ms.LS_CORNER, slots=FURN_SLOTS, winding='geometric normal outward (importer flips)', cells=[])
    total = 0
    for k, c in cells.d.items():
        rec = g.write_cell(out_dir, k, c)
        manifest['cells'].append(rec); total += rec['tris']
    manifest['cells'].sort(key=lambda r: (r['cx'], r['cy']))
    json.dump(manifest, open(os.path.join(out_dir, 'manifest.json'), 'w'), indent=0)
    n_end = stats.pop('end barriers', 0)
    km = {k: round(v / 1000.0, 1) for k, v in stats.items()}
    print('furniture: %s km, %d road-closed barriers; %d cells, %d tris (%.0f s)' % (km, n_end, len(manifest['cells']), total, time.time() - t0))


if __name__ == '__main__':
    main()
