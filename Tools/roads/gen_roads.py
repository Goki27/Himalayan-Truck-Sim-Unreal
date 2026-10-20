"""HtsRoads generator v1: our own road meshes from our own network (replaces RoadBuilder and the first-version HtsRoad).

Reads  Data/Generated/kumaon_roads.json   roads (x, y, z every 5 m, width, class), junction pads (clusters)
Writes Data/Generated/roads_cells/        one .hrc mesh file per 256 m cell + manifest.json (read by the editor importer)

What it builds, per road class from roadspec.py:
  - the carriageway + shoulders swept along a Catmull-Rom smoothed centre line, crowned (camber). Stations are 2.5 m apart on
    good straights, 0.9 m in hairpins and 1.0 m on broken road. UV u = across in metres, v = along in metres; vertex colour
    R = wear, G = edge dirt, B = gravel / dirt blend (the road material draws markings, cracks, patches and mud from these)
  - condition.py gives every road a condition that varies along its length: poor stretches carry REAL geometry (potholes,
    crumbled edges, sunken patches, debris on the verge) on a 13-column cross-section; good roads use 5 columns
  - vertical skirts under the outer edges
  - junction pads: a polygon through the incident roads' end cross-sections with rounded corner returns, ear-clipped,
    skirts on the free edges
Triangles are emitted with the geometric normal (cross(B-A, C-A) in editor coordinates) pointing UP; the importer flips the
winding (the engine's front face is the other one). Positions are cell-local (cm), the cell actor sits at the cell origin.
Usage: python -I Tools/roads/gen_roads.py [--out DIR] [--roads N] [--no-condition]
"""
import collections, hashlib, json, math, os, struct, sys, time
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', 'kumaon'))
import geo, mapspec as ms
from roadspec import CLASSES, CELL_M, SKIRT_M
from condition import Condition, smoothstep
import padgeom
import padgs

GEN = geo.GEN
MAT_SLOTS = ['NH', 'SH', 'MDR', 'ODR', 'VIL', 'TRK', 'JUNCTION', 'SKIRT', 'STRUCT',
             'JUNCTION_NH', 'JUNCTION_SH', 'JUNCTION_MDR', 'JUNCTION_ODR', 'JUNCTION_VIL', 'JUNCTION_TRK']      # the last six: a pad has the surface of the best road that meets there, no markings
SLOT_ID = {n: i for i, n in enumerate(MAT_SLOTS)}
PAD_SLOT = ['JUNCTION']          # slot of the pad being built (set by main before every pad)
USE_THROUGH = '--no-through' not in sys.argv     # pads with a through road are built as a ribbon plus side mouths (add_pad_v4)
RIBBON_OUT = []                  # centre lines of the ribbon pads (for the terrain carve: the ground must follow them, they leave the hull of their rows)
PAD_JOBS = None                  # a list to receive a job for every pad (HTS_PADJOBS=file): the editor builds the pad outlines with Geometry Script
ROADS_FULL = {}                  # uid -> road, untrimmed (the pad jobs carry the centre line of every arm)


def _pad_job(jn, c0, arms):
    out = []
    for a in arms:
        road = ROADS_FULL.get(a['uid'])
        prof = []
        if road is not None:
            pts = road['pts'] if a['atstart'] else road['pts'][::-1]
            acc = 0.0
            for i, q in enumerate(pts):
                if i:
                    acc += math.hypot(q[0] - pts[i - 1][0], q[1] - pts[i - 1][1])
                if acc > 60.0:
                    break
                prof.append([round(float(q[0]), 2), round(float(q[1]), 2), round(float(q[2]), 2)])
        out.append(dict(uid=a['uid'], cls=int(a['cls']), half=float(a['half']), atstart=bool(a['atstart']), d=[float(a['d'][0]), float(a['d'][1])],
                        rowp=np.round(a['rowp'], 3).tolist(), rowc=np.round(a['rowc']).astype(int).tolist(), prof=prof, slot=int(a['slot']) if isinstance(a['slot'], (int, np.integer)) else str(a['slot'])))
    job = dict(x=float(jn['x']), y=float(jn['y']), z=float(jn['z']), r=float(jn['r']), arms=out)
    job['sig'] = _job_sig(job)
    return job


PAD_DEBUG = None                 # a dict to receive the arms and outline of the next pad (diagnostics: Tools/roads/dbg_pad.py)


def pad_slot(ends):
    """Material slot of a junction pad: the surface of the best (lowest class number) road that meets there. Same four textures as that road in the
    world-space layout, so the pad does not show as a pale or tan patch between dirt roads; the instance draws no markings."""
    best = min((e[0] for e in ends), key=lambda s: s.cls)
    name = 'JUNCTION_' + best.slot
    return name if name in SLOT_ID else 'JUNCTION'
TAPER_M = 6.0           # surface damage fades out over this distance at the road ends, so the ends meet the junction pads exactly
PAD_KIND = collections.Counter()
PAD_LOG = []                     # (kind, x, y, r, arms, tris) of every pad (dev only: HTS_PADLOG=file writes it)
MAX_DAMAGE_DEPTH_M = 0.20  # the ground sits 0.45 m under the design surface (carve.py SINK_M): potholes and crumbled edges (plus the 0.13 m crown / shoulder fall) stay above it
BRIDGE_FASCIA_M = 0.9   # a bridge deck's visible girder / slab edge under the carriageway (a road's apron is SKIRT_M)
SKIRT_MAX_M = 8.0       # a road edge standing on a drop gets a wall down to the ground this deep at most (hairpin legs squeezed 1:19, cut faces)
GROUND = None           # the carved ground (set by main): the aprons follow it


def skirt_depths(top):
    """Depth (m) of the apron under edge points `top` (n, 3): down to the carved ground (+5 cm), at least SKIRT_M, at most SKIRT_MAX_M."""
    top = np.asarray(top, np.float64).reshape(-1, 3)
    if GROUND is None:
        return np.full(len(top), SKIRT_M)
    return np.clip(top[:, 2] - GROUND.at_many(top[:, 0], top[:, 1]) + 0.05, SKIRT_M, SKIRT_MAX_M)


# ------------------------------------------------------------------------------------------------ centre line
def resample_spline(p):
    """Catmull-Rom through the 5 m samples; finer stations where the line turns (hairpins), coarser on straights."""
    p = np.asarray(p, np.float64)
    n = len(p)
    if n < 3:
        L = float(np.hypot(*(p[-1, :2] - p[0, :2])))
        k = max(1, int(math.ceil(L / 2.5)))
        t = np.linspace(0.0, 1.0, k + 1)[:, None]
        return p[0] + (p[-1] - p[0]) * t
    d = np.diff(p[:, :2], axis=0)
    cr = d[1:, 0] * d[:-1, 1] - d[1:, 1] * d[:-1, 0]
    dt = (d[1:] * d[:-1]).sum(1)
    turn = np.abs(np.arctan2(cr, dt))
    P = np.vstack([p[0], p, p[-1]])
    out = []
    for i in range(n - 1):
        seg = float(np.hypot(*d[i]))
        a0 = turn[i - 1] if i > 0 else 0.0
        a1 = turn[i] if i < n - 2 else 0.0
        a = max(a0, a1)
        step = 2.5 if a < 0.08 else (1.6 if a < 0.2 else 0.9)
        k = int(np.clip(math.ceil(seg / step), 1, 12))
        tt = (np.arange(k) / k)[:, None]
        p0, p1, p2, p3 = P[i], P[i + 1], P[i + 2], P[i + 3]
        out.append(0.5 * ((2 * p1) + (-p0 + p2) * tt + (2 * p0 - 5 * p1 + 4 * p2 - p3) * tt ** 2 + (-p0 + 3 * p1 - 3 * p2 + p3) * tt ** 3))
    out.append(p[-1:])
    return np.vstack(out)


def curvature_radius(p):
    """Menger radius at every point of a polyline (xy), large where straight."""
    n = len(p)
    R = np.full(n, 1e4)
    if n < 3:
        return R
    a, b, c = p[:-2, :2], p[1:-1, :2], p[2:, :2]
    ab, bc, ac = b - a, c - b, c - a
    cross = np.abs(ab[:, 0] * bc[:, 1] - ab[:, 1] * bc[:, 0])
    den = np.hypot(*ab.T) * np.hypot(*bc.T) * np.hypot(*ac.T)
    k = 2.0 * cross / np.maximum(den, 1e-9)
    R[1:-1] = np.minimum(1.0 / np.maximum(k, 1e-4), 1e4)
    R[0], R[-1] = R[1], R[-2]
    return R


def tangents(p):
    """Unit tangents of a polyline (xy). At the two ends the heading is taken over the first / last ~4 m, not the first / last segment:
    healing and corner smoothing leave short bent end segments, and a cross-section square to one of those is skewed to the road."""
    n = len(p)
    t = np.zeros((n, 2))
    t[1:-1] = p[2:, :2] - p[:-2, :2]
    s = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(p[:, :2], axis=0).T))])
    L = float(s[-1])
    reach = min(4.0, 0.5 * L)
    k0 = int(min(max(np.searchsorted(s, reach), 1), n - 1))
    k1 = int(max(min(np.searchsorted(s, L - reach, side='right') - 1, n - 2), 0))
    t[0] = p[k0, :2] - p[0, :2]
    t[-1] = p[-1, :2] - p[k1, :2]
    nrm = np.maximum(np.hypot(t[:, 0], t[:, 1]), 1e-9)
    return t / nrm[:, None]


# ------------------------------------------------------------------------------------------------ road strip
class Strip:
    """One road swept along its centre line. V = (n stations, ncol columns, 3) positions."""

    def __init__(self, road, idx, use_condition=True):
        cls = road['cls']
        spec = CLASSES[cls]
        self.road, self.idx, self.cls = road, idx, cls
        self.slot = spec['mat']
        base = resample_spline(road['pts'])
        bs = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(base[:, :2], axis=0).T))])
        L = float(bs[-1])
        hw = road['width'] * 0.5
        half = hw + spec['shoulder']
        crown = spec['crown']
        seed = ((road.get('uid') if road.get('uid') is not None else idx) * 7919 + 104729) & 0xFFFFFFFF
        self.bridge = bool(road.get('bridge'))
        self.skirt = BRIDGE_FASCIA_M if self.bridge else SKIRT_M          # a bridge deck shows a girder fascia, a road a short apron
        ncol = spec.get('cols', 13)
        cond = Condition(L, cls, hw, seed, surface=road.get('surface', ''), smoothness=road.get('smoothness', ''),
                         grid=(spec.get('min_step', 1.0), 2.0 * hw / max(ncol - 3, 1)), min_step=spec.get('min_step', 1.0))
        self.cond = cond
        poor = use_condition and not self.bridge and float(np.max(cond.at(np.linspace(0.0, L, 64)))) > 0.30
        # stations: spacing from the curvature and, on poor road, from the condition
        Rb = curvature_radius(base)
        s = [0.0]
        while s[-1] < L - 1e-6:
            cur = s[-1]
            step = float(np.clip(np.interp(cur, bs, Rb) * 0.12, 0.9, 2.5))
            if poor:
                step = min(step, float(cond.station_step(cur)))
            s.append(min(L, cur + max(step, 0.5)))
        s = np.array(s)
        if len(s) < 2:
            s = np.array([0.0, L])
        P = np.stack([np.interp(s, bs, base[:, k]) for k in range(3)], 1)
        self.p, self.s = P, s
        self.t = tangents(P)
        self.hw, self.half, self.crown, self.poor, self.ncol, self.L = hw, half, crown, poor, ncol, L
        self.use_condition = use_condition

    def pin_z(self, atstart, z_target, blend_m=8.0):
        """Takes the height of the road's end to z_target, fading out over blend_m: two roads that meet at a joint must agree on its height (a step of a few
        centimetres up to a metre showed as a lip or a notch across the road)."""
        dist = self.s if atstart else (self.L - self.s)
        w = 1.0 - smoothstep(0.0, min(blend_m, 0.6 * self.L), dist)
        z_end = float(self.p[0 if atstart else -1, 2])
        self.p[:, 2] = self.p[:, 2] + (z_target - z_end) * w

    def set_end_tangent(self, atstart, T):
        """Two roads that join end to end must share the cross-section at the joint, or a wedge-shaped notch opens between them
        (each road was smoothed on its own and leaves the joint at a slightly different angle). T = unit direction of increasing s
        at that end; the sweep turns from T to the natural tangent over a few metres."""
        t = self.t
        if float(np.dot(T, t[0 if atstart else -1])) < 0.3:
            return                                              # a real corner, not a joint
        blend = max(1.0, min(5.0, self.L / 3.0))
        w = smoothstep(0.0, blend, self.s if atstart else self.L - self.s)[:, None]
        tn = T[None, :] * (1.0 - w) + t * w
        self.t = tn / np.maximum(np.linalg.norm(tn, axis=1, keepdims=True), 1e-9)

    def build(self):
        s, P, t, hw, half, crown, poor, ncol, L = self.s, self.p, self.t, self.hw, self.half, self.crown, self.poor, self.ncol, self.L
        cond, use_condition = self.cond, self.use_condition
        n2 = np.stack([-t[:, 1], t[:, 0]], 1)
        if poor:
            lat = np.concatenate([[-half], np.linspace(-1.0, 1.0, ncol - 2) * hw, [half]])
        else:
            lat = np.array([-half, -hw, 0.0, hw, half])
        self.lat = lat
        al = np.abs(lat)
        dz_cam = np.where(al <= hw, -crown * al, -crown * hw - 0.04 * (al - hw))
        dz = np.tile(dz_cam, (len(s), 1))
        if poor:
            taper = (smoothstep(0.0, TAPER_M, s) * smoothstep(0.0, TAPER_M, L - s))[:, None]
            dz = dz + np.maximum(cond.displace(s, lat, half, hw) * taper, -MAX_DAMAGE_DEPTH_M)      # damage never digs below the ground the road was cut for
        nc = len(lat)
        # fold guard: on the inner side of a bend the offset must stay short of the centre of curvature, or the ribbon turns inside out
        # (a road with a curve tighter than its half width, e.g. a hairpin squeezed 1:19). The road narrows there instead.
        n_st = len(s)
        lat_eff = np.tile(lat, (n_st, 1))
        if n_st >= 3:
            cr = t[:-1, 0] * t[1:, 1] - t[:-1, 1] * t[1:, 0]
            dt_ = (t[:-1] * t[1:]).sum(1)
            segl = np.maximum(np.hypot(*np.diff(P[:, :2], axis=0).T), 0.05)
            kap = np.arctan2(cr, dt_) / segl
            kst = np.zeros(n_st); kst[1:-1] = 0.5 * (kap[:-1] + kap[1:]); kst[0] = kap[0]; kst[-1] = kap[-1]
            lim = 0.85 / np.maximum(np.abs(kst), 1e-6)
            inner = (lat[None, :] * kst[:, None]) > 0
            over = inner & (np.abs(lat)[None, :] > lim[:, None])
            lat_eff = np.where(over, np.sign(lat)[None, :] * lim[:, None], lat_eff)
        V = np.zeros((len(s), nc, 3))
        V[..., 0] = P[:, None, 0] + n2[:, None, 0] * lat_eff
        V[..., 1] = P[:, None, 1] + n2[:, None, 1] * lat_eff
        V[..., 2] = P[:, None, 2] + dz
        self.V = V
        ds = np.zeros_like(V); dl = np.zeros_like(V)
        ds[1:-1] = V[2:] - V[:-2]; ds[0] = V[1] - V[0]; ds[-1] = V[-1] - V[-2]
        dl[:, 1:-1] = V[:, 2:] - V[:, :-2]; dl[:, 0] = V[:, 1] - V[:, 0]; dl[:, -1] = V[:, -1] - V[:, -2]
        N = np.cross(ds, dl)
        flip = N[..., 2] < 0
        N[flip] *= -1
        nn = np.linalg.norm(N, axis=-1, keepdims=True)
        self.N = np.where(nn > 1e-6, N / np.maximum(nn, 1e-9), np.array([0.0, 0.0, 1.0]))
        self.C = cond.vertex_data(s, lat, half, hw) if use_condition else self._plain_colour(s, lat, half)
        self.UV = np.zeros((len(s), nc, 2))
        self.UV[..., 0] = (lat + half)[None, :]
        self.UV[..., 1] = s[:, None]
        self.poor_m = float(np.sum(np.diff(s) * (cond.at(0.5 * (s[1:] + s[:-1])) > 0.5)))

    @staticmethod
    def _plain_colour(s, lat, half):
        C = np.zeros((len(s), len(lat), 4), np.uint8)
        C[..., 0] = 60
        C[..., 1] = (np.clip((np.abs(lat) / half) ** 1.6, 0, 1) * 255).astype(np.uint8)[None, :]
        C[..., 3] = 255
        return C


# ------------------------------------------------------------------------------------------------ cells
class Cells:
    def __init__(self):
        self.d = collections.defaultdict(lambda: dict(P=[], N=[], UV=[], C=[], T=collections.defaultdict(list), nv=0))

    @staticmethod
    def key(x, y):
        return int(math.floor((x - ms.LS_CORNER) / CELL_M)), int(math.floor((y - ms.LS_CORNER) / CELL_M))

    def add(self, k, P, N, UV, C, tris, slot):
        c = self.d[k]
        base = c['nv']
        c['P'].append(P); c['N'].append(N); c['UV'].append(UV); c['C'].append(C)
        c['T'][SLOT_ID[slot]].append(np.asarray(tris, np.int64).reshape(-1, 3) + base)
        c['nv'] += len(P)


def add_strip(cells, st):
    n = len(st.p)
    if n < 2:
        return 0
    nc = st.V.shape[1]
    qc = (st.p[:-1, :2] + st.p[1:, :2]) * 0.5
    cx = np.floor((qc[:, 0] - ms.LS_CORNER) / CELL_M).astype(int)
    cy = np.floor((qc[:, 1] - ms.LS_CORNER) / CELL_M).astype(int)
    cid = cx * 100000 + cy
    cuts = np.flatnonzero(np.diff(cid) != 0) + 1
    runs = np.split(np.arange(n - 1), cuts)
    ntri = 0
    for run in runs:
        i0, i1 = int(run[0]), int(run[-1]) + 1
        k = (int(cx[run[0]]), int(cy[run[0]]))
        m = i1 - i0 + 1
        P = st.V[i0:i1 + 1].reshape(-1, 3)
        N = st.N[i0:i1 + 1].reshape(-1, 3)
        UV = st.UV[i0:i1 + 1].reshape(-1, 2)
        C = st.C[i0:i1 + 1].reshape(-1, 4)
        q = np.arange(m - 1)[:, None]
        j = np.arange(nc - 1)[None, :]
        a = (q * nc + j).ravel(); b = ((q + 1) * nc + j).ravel(); c = ((q + 1) * nc + j + 1).ravel(); d = (q * nc + j + 1).ravel()
        tris = np.concatenate([np.stack([a, b, c], 1), np.stack([a, c, d], 1)])
        cells.add(k, P, N, UV, C, tris, st.slot)
        ntri += len(tris)
        for side, col in ((-1, 0), (1, nc - 1)):                  # skirts under the outer edges
            top = st.V[i0:i1 + 1, col]
            depth = np.full(m, st.skirt) if st.bridge else skirt_depths(top)          # a bridge deck keeps its fascia; a road edge gets a wall down to the ground
            bot = top.copy(); bot[:, 2] -= depth
            n2 = np.stack([-st.t[i0:i1 + 1, 1], st.t[i0:i1 + 1, 0]], 1) * side
            Nn = np.zeros((m, 3)); Nn[:, :2] = n2
            SP = np.concatenate([top, bot]); SN = np.concatenate([Nn, Nn])
            SUV = np.zeros((2 * m, 2)); SUV[:m, 1] = st.s[i0:i1 + 1]; SUV[m:, 1] = st.s[i0:i1 + 1]; SUV[m:, 0] = depth
            SC = np.zeros((2 * m, 4), np.uint8); SC[:, 3] = 255; SC[:, 1] = 255; SC[:, 2] = 255
            SC[:m, 0] = st.C[i0:i1 + 1, col, 0]; SC[m:, 0] = st.C[i0:i1 + 1, col, 0]
            qi = np.arange(m - 1)
            t1 = np.stack([qi, qi + 1, m + qi + 1], 1)
            t2 = np.stack([qi, m + qi + 1, m + qi], 1)
            tr = np.concatenate([t1, t2])
            if side < 0:
                tr = tr[:, [0, 2, 1]]
            cells.add(k, SP, SN, SUV, SC, tr, 'SKIRT')
            ntri += len(tr)
    return ntri


# ------------------------------------------------------------------------------------------------ junction pads
def ear_clip(poly):
    """Triangulates a simple polygon (n x 2); returns index triples (counter-clockwise in x/y)."""
    n = len(poly)
    idx = list(range(n))
    area = 0.5 * sum(poly[i, 0] * poly[(i + 1) % n, 1] - poly[(i + 1) % n, 0] * poly[i, 1] for i in range(n))
    if abs(area) < 1e-6:
        return []
    if area < 0:
        idx.reverse()
    tris = []
    guard = 0
    while len(idx) > 3 and guard < 20000:
        guard += 1
        ear = False
        m = len(idx)
        for k in range(m):
            i0, i1, i2 = idx[k - 1], idx[k], idx[(k + 1) % m]
            a, b, c = poly[i0], poly[i1], poly[i2]
            cross = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
            if cross <= 1e-9:
                continue
            ok = True
            for j in idx:
                if j in (i0, i1, i2):
                    continue
                p = poly[j]
                d1 = (b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0])
                d2 = (c[0] - b[0]) * (p[1] - b[1]) - (c[1] - b[1]) * (p[0] - b[0])
                d3 = (a[0] - c[0]) * (p[1] - c[1]) - (a[1] - c[1]) * (p[0] - c[0])
                if d1 >= -1e-9 and d2 >= -1e-9 and d3 >= -1e-9:
                    ok = False
                    break
            if ok:
                tris.append((i0, i1, i2)); idx.pop(k); ear = True
                break
        if not ear:
            idx.pop(1 % len(idx))                                   # degenerate (collinear) leftovers: drop one vertex and go on
    if len(idx) == 3:
        tris.append((idx[0], idx[1], idx[2]))
    return tris


def poly_area(xy):
    x, y = xy[:, 0], xy[:, 1]
    return 0.5 * float(np.sum(x * np.roll(y, -1) - np.roll(x, -1) * y))


def segments_cross(p1, p2, p3, p4):
    d1 = p2 - p1; d2 = p4 - p3
    den = d1[0] * d2[1] - d1[1] * d2[0]
    if abs(den) < 1e-12:
        return False
    t = ((p3[0] - p1[0]) * d2[1] - (p3[1] - p1[1]) * d2[0]) / den
    u = ((p3[0] - p1[0]) * d1[1] - (p3[1] - p1[1]) * d1[0]) / den
    return 1e-6 < t < 1 - 1e-6 and 1e-6 < u < 1 - 1e-6


def is_simple(xy):
    n = len(xy)
    for i in range(n):
        a, b = xy[i], xy[(i + 1) % n]
        for j in range(i + 2, n):
            if j == i or (j + 1) % n == i:
                continue
            if segments_cross(a, b, xy[j], xy[(j + 1) % n]):
                return False
    return True


def convex_hull(xy):
    """Indices of the convex hull (counter-clockwise) of points (n x 2), monotone chain."""
    order = sorted(range(len(xy)), key=lambda i: (xy[i, 0], xy[i, 1]))
    def cross(o, a, b):
        return (xy[a, 0] - xy[o, 0]) * (xy[b, 1] - xy[o, 1]) - (xy[a, 1] - xy[o, 1]) * (xy[b, 0] - xy[o, 0])
    lower = []
    for i in order:
        while len(lower) >= 2 and cross(lower[-2], lower[-1], i) <= 0:
            lower.pop()
        lower.append(i)
    upper = []
    for i in reversed(order):
        while len(upper) >= 2 and cross(upper[-2], upper[-1], i) <= 0:
            upper.pop()
        upper.append(i)
    return lower[:-1] + upper[:-1]


def add_pad(cells, jn, ends):
    c = np.array([jn['x'], jn['y']])
    inc = []
    for st, atstart in ends:
        V = st.V[0] if atstart else st.V[-1]
        p = st.p
        d = (p[min(3, len(p) - 1), :2] - p[0, :2]) if atstart else (p[max(len(p) - 4, 0), :2] - p[-1, :2])
        L = float(np.hypot(*d))
        if L < 1e-6:
            continue
        inc.append(dict(d=d / L, cols=(V if atstart else V[::-1]).copy()))
    if len(inc) < 2:
        return 0
    inc.sort(key=lambda i: math.atan2(i['d'][1], i['d'][0]))
    n = len(inc)
    ring, free, owner = [], [], []                                  # owner: (road end index, column) of cross-section points, (-1, -1) for fillet points

    def build_ring(with_fillets):
        ring.clear(); free.clear(); owner.clear()
        for k in range(n):
            a, b = inc[k], inc[(k + 1) % n]
            nc = len(a['cols'])
            for q in range(nc):
                ring.append(a['cols'][q]); free.append(q == nc - 1); owner.append((k, q))
            if not with_fillets:
                continue
            A, B = a['cols'][-1], b['cols'][0]
            dk, dn = a['d'], b['d']
            det = -(dk[0] * dn[1] - dk[1] * dn[0])
            if abs(det) > 1e-3:
                M = np.array([[dk[0], -dn[0]], [dk[1], -dn[1]]])
                sol = np.linalg.solve(M, (A - B)[:2])
                if 0.2 < sol[0] < 30.0 and 0.2 < sol[1] < 30.0:      # rounded corner return between the two edges
                    Pc = A[:2] - sol[0] * dk
                    for tt in np.linspace(0.0, 1.0, 8)[1:-1]:
                        xy_ = (1 - tt) ** 2 * A[:2] + 2 * tt * (1 - tt) * Pc + tt ** 2 * B[:2]
                        ring.append(np.array([xy_[0], xy_[1], A[2] * (1 - tt) + B[2] * tt])); free.append(True); owner.append((-1, -1))

    tris = None
    for with_fillets in ((True, False) if n <= 8 else (False,)):         # rounded corner returns first, then straight chords between the arms
        build_ring(with_fillets)
        pts3 = np.array(ring)
        a_poly = abs(poly_area(pts3[:, :2]))
        if a_poly <= 1.0:
            PAD_KIND['why_area%d' % with_fillets] += 1
        elif not is_simple(pts3[:, :2]):
            PAD_KIND['why_simple%d' % with_fillets] += 1
        else:
            tris = ear_clip(pts3[:, :2])
            if not tris:
                PAD_KIND['why_noear%d' % with_fillets] += 1
            else:
                a_tri = sum(abs(poly_area(pts3[list(t), :2])) for t in tris)
                if abs(a_tri - a_poly) > 0.02 * a_poly:
                    tris = None; PAD_KIND['why_triarea%d' % with_fillets] += 1
        if tris:
            break
    PAD_KIND['hull' if not tris else 'ring'] += 1
    if not tris: PAD_KIND['hull_n%d' % min(n, 12)] += 1
    if not tris:
        # robust fallback: the convex hull of every incident end cross-section (never self-intersects), fan from the centre
        build_ring(False)
        allp = np.array(ring)
        own = list(owner)
        hull = convex_hull(allp[:, :2])
        pts3 = allp[hull]
        free = [not (own[hull[i]][0] == own[hull[(i + 1) % len(hull)]][0] and abs(own[hull[i]][1] - own[hull[(i + 1) % len(hull)]][1]) == 1) for i in range(len(hull))]
        ctr = np.array([pts3[:, 0].mean(), pts3[:, 1].mean(), pts3[:, 2].mean()])
        pts3 = np.vstack([pts3, ctr])
        ci = len(pts3) - 1
        tris = [(i, (i + 1) % (len(pts3) - 1), ci) for i in range(len(pts3) - 1)]
        free = free + [False]
    nv = len(pts3)
    xy = pts3[:, :2]
    tri_arr = np.array(tris)
    cent = xy[tri_arr].mean(axis=1)
    cxs = np.floor((cent[:, 0] - ms.LS_CORNER) / CELL_M).astype(int)
    cys = np.floor((cent[:, 1] - ms.LS_CORNER) / CELL_M).astype(int)
    ntri = 0
    for key in set(zip(cxs.tolist(), cys.tolist())):
        sel = tri_arr[(cxs == key[0]) & (cys == key[1])]
        used = np.unique(sel)
        remap = np.full(nv, -1, np.int64)
        remap[used] = np.arange(len(used))
        P = pts3[used]
        N = np.tile(np.array([0.0, 0.0, 1.0]), (len(P), 1))
        UV = P[:, :2] - c[None, :]
        C = np.zeros((len(P), 4), np.uint8); C[:, 0] = 90; C[:, 1] = 40; C[:, 3] = 255
        cells.add(key, P, N, UV, C, remap[sel], PAD_SLOT[0])
        ntri += len(sel)
    for i in range(nv):                                              # skirts on the free edges
        if not free[i]:
            continue
        a, b = pts3[i], pts3[(i + 1) % nv]
        e = (b - a)[:2]
        Ln = math.hypot(*e)
        if Ln < 0.05:
            continue
        out = np.array([e[1], -e[0]]) / Ln
        mid = 0.5 * (a[:2] + b[:2])
        if np.dot(out, mid - c) < 0:
            out = -out
        P = np.array([a, b, a - [0, 0, SKIRT_M], b - [0, 0, SKIRT_M]])
        N = np.zeros((4, 3)); N[:, :2] = out
        UV = np.array([[0, 0], [0, Ln], [SKIRT_M, 0], [SKIRT_M, Ln]])
        C = np.zeros((4, 4), np.uint8); C[:, 3] = 255; C[:, 1] = 255; C[:, 0] = 100
        t = np.array([[0, 1, 3], [0, 3, 2]])
        if np.dot(np.cross(P[1] - P[0], P[3] - P[0])[:2], out) < 0:
            t = t[:, [0, 2, 1]]
        cells.add(Cells.key(mid[0], mid[1]), P, N, UV, C, t, 'SKIRT')
        ntri += 2
    return ntri


FILLET_M = 5.0           # corner return radius at junction mouths (m)


def _tri_up(P, tris):
    """Flip triangles whose geometric normal points down (the importer flips the whole winding again)."""
    out = []
    for a, b, c in tris:
        n = (P[b][0] - P[a][0]) * (P[c][1] - P[a][1]) - (P[b][1] - P[a][1]) * (P[c][0] - P[a][0])
        out.append((a, b, c) if n > 0 else (a, c, b))
    return out


def _skirt_quad(cells, p0, p1, outward_from):
    """Vertical apron under the edge p0-p1 (3D points); the outward side is the one facing away from `outward_from` (xy)."""
    e = (p1 - p0)[:2]
    Ln = math.hypot(*e)
    if Ln < 0.02:
        return 0
    mid = 0.5 * (p0[:2] + p1[:2])
    o = np.array([e[1], -e[0]]) / Ln
    if np.dot(o, mid - outward_from) < 0:
        o = -o
    d01 = skirt_depths(np.array([p0, p1]))
    SP = np.array([p0, p1, p0 - [0, 0, d01[0]], p1 - [0, 0, d01[1]]])
    SN = np.zeros((4, 3)); SN[:, :2] = o
    SUV = np.array([[0, 0], [0, Ln], [d01[0], 0], [d01[1], Ln]])
    SC = np.zeros((4, 4), np.uint8); SC[:, 3] = 255; SC[:, 1] = 255; SC[:, 2] = 255; SC[:, 0] = 100
    tt = np.array([[0, 1, 3], [0, 3, 2]])
    if np.dot(np.cross(SP[1] - SP[0], SP[3] - SP[0])[:2], o) < 0:
        tt = tt[:, [0, 2, 1]]
    cells.add(Cells.key(mid[0], mid[1]), SP, SN, SUV, SC, tt, 'SKIRT')
    return 2


def _skirt_edges(cells, P0, P1, ref):
    """Aprons under many edges at once (P0, P1: (m, 3) end points; ref: (m, 2) a point on the inner side of every edge): the quads of _skirt_quad in one cells.add."""
    P0 = np.asarray(P0, np.float64).reshape(-1, 3); P1 = np.asarray(P1, np.float64).reshape(-1, 3); ref = np.asarray(ref, np.float64).reshape(-1, 2)
    e = (P1 - P0)[:, :2]
    L = np.hypot(e[:, 0], e[:, 1])
    ok = L >= 0.02
    if not ok.any():
        return 0
    P0 = P0[ok]; P1 = P1[ok]; ref = ref[ok]; e = e[ok]; L = L[ok]
    m = len(P0)
    mid = 0.5 * (P0[:, :2] + P1[:, :2])
    o = np.stack([e[:, 1], -e[:, 0]], 1) / L[:, None]
    flip = ((o * (mid - ref)).sum(1) < 0.0)
    o[flip] = -o[flip]
    d0 = skirt_depths(P0); d1 = skirt_depths(P1)
    z0 = np.zeros(m)
    SP = np.zeros((4 * m, 3))
    SP[0::4] = P0; SP[1::4] = P1
    SP[2::4] = P0 - np.column_stack([z0, z0, d0]); SP[3::4] = P1 - np.column_stack([z0, z0, d1])
    SN = np.zeros((4 * m, 3)); SN[:, :2] = np.repeat(o, 4, axis=0)
    SUV = np.zeros((4 * m, 2)); SUV[1::4, 1] = L; SUV[2::4, 0] = d0; SUV[3::4, 0] = d1; SUV[3::4, 1] = L
    SC = np.zeros((4 * m, 4), np.uint8); SC[:, 3] = 255; SC[:, 1] = 255; SC[:, 2] = 255; SC[:, 0] = 100
    cr = np.cross(SP[1::4] - SP[0::4], SP[3::4] - SP[0::4])[:, :2]
    bad = ((cr * o).sum(1) < 0.0)
    base = (4 * np.arange(m))[:, None]
    t1 = np.where(bad[:, None], np.array([[0, 3, 1]]), np.array([[0, 1, 3]])) + base
    t2 = np.where(bad[:, None], np.array([[0, 2, 3]]), np.array([[0, 3, 2]])) + base
    tris = np.concatenate([t1, t2], axis=0)
    cells.add(Cells.key(mid[0, 0], mid[0, 1]), SP, SN, SUV, SC, tris, 'SKIRT')
    return 2 * m


def add_pad_v2(cells, jn, ends):
    """Junction made the way a road builder lays it: every arm's ribbon is carried on to the closest point to the junction centre
    (the crown fades to flat there), a small core polygon joins the inner ends, and each corner between two neighbouring arms gets a
    rounded kerb return of at most FILLET_M (the sweeping curves of the old ring pad turned into big slabs). Needs 3+ arms."""
    c0 = np.array([jn['x'], jn['y']]); zc = float(jn['z'])
    arms = []
    for st, atstart in ends:
        i = 0 if atstart else -1
        V = st.V[i]
        t2 = st.t[i]
        d = (-t2 if atstart else t2).astype(np.float64)                  # direction of travel into the pad
        E = st.p[i, :2]
        sk = float(np.clip(np.dot(c0 - E, d), 0.0, jn['r'] + 7.0))
        arms.append(dict(st=st, atstart=atstart, V=V, C=st.C[i], d=d, E=E, sk=sk, half=st.half, u=-d, send=float(st.s[i]), nc=len(V)))
    if len(arms) < 3:
        return 0
    ntri = 0
    inner_pts = []
    for A in arms:
        V, nc, d, sk = A['V'], A['nc'], A['d'], A['sk']
        if sk < 0.3:
            inner_pts.extend(V.tolist()); A['W'] = V; continue
        W = V.copy(); W[:, :2] += d[None, :] * sk; W[:, 2] = zc
        A['W'] = W
        inner_pts.extend(W.tolist())
        P = np.vstack([V, W]); N = np.tile([0.0, 0.0, 1.0], (2 * nc, 1))
        sgn = -1.0 if A['atstart'] else 1.0
        UV = np.zeros((2 * nc, 2)); UV[:nc, 0] = (A['st'].lat + A['st'].half); UV[nc:, 0] = UV[:nc, 0]
        UV[:nc, 1] = A['send']; UV[nc:, 1] = A['send'] + sgn * sk
        C = np.vstack([A['C'], A['C']])
        tris = []
        for j in range(nc - 1):
            tris += [(j, j + 1, nc + j + 1), (j, nc + j + 1, nc + j)]
        mid = A['E'] + d * sk * 0.5
        cells.add(Cells.key(mid[0], mid[1]), P, N, UV, C, np.array(_tri_up(P, tris)), A['st'].slot)
        ntri += len(tris)
        A['edge'] = {-1: (V[0], W[0]), 1: (V[nc - 1], W[nc - 1])}
    # core: convex hull of the inner ends, fanned from its centroid
    pts = np.array(inner_pts)
    hull = convex_hull(pts[:, :2])
    if len(hull) >= 3:
        H = pts[hull].copy()
        ctr = np.array([H[:, 0].mean(), H[:, 1].mean(), zc])
        H[:, 2] = zc
        P = np.vstack([H, ctr[None, :]]); m = len(P)
        tris = [(i, (i + 1) % (m - 1), m - 1) for i in range(m - 1)]
        UV = P[:, :2] - c0[None, :]
        Cc = np.zeros((m, 4), np.uint8); Cc[:, 0] = 90; Cc[:, 1] = 40; Cc[:, 3] = 255
        cells.add(Cells.key(ctr[0], ctr[1]), P, np.tile([0.0, 0.0, 1.0], (m, 1)), UV, Cc, np.array(_tri_up(P, tris)), PAD_SLOT[0])
        ntri += len(tris)
    # corner returns between neighbouring arms
    order = sorted(range(len(arms)), key=lambda k: math.atan2(arms[k]['u'][1], arms[k]['u'][0]))
    n = len(order)
    cut = {}
    for oi in range(n):
        ia, ib = order[oi], order[(oi + 1) % n]
        A, B = arms[ia], arms[ib]
        phi = (math.atan2(B['u'][1], B['u'][0]) - math.atan2(A['u'][1], A['u'][0])) % (2 * math.pi)
        if not (math.radians(25) < phi < math.radians(160)):
            continue
        lA = np.array([-A['u'][1], A['u'][0]]); lB = np.array([-B['u'][1], B['u'][0]])
        PA = A['E'] + lA * A['half']; PB = B['E'] - lB * B['half']
        dA, dB = A['d'], B['d']
        det = -dA[0] * dB[1] + dB[0] * dA[1]
        if abs(det) < 0.2:
            continue
        rhs = PB - PA
        a = (rhs[0] * (-dB[1]) - (-dB[0]) * rhs[1]) / det
        b = (dA[0] * rhs[1] - dA[1] * rhs[0]) / det
        if not (0.3 < a < A['sk'] + 1.0 and 0.3 < b < B['sk'] + 1.0):
            continue
        rho = min(FILLET_M, 0.75 * a, 0.75 * b)
        if rho < 0.8:
            continue
        X = PA + a * dA
        A1 = X - rho * dA; B1 = X - rho * dB

        def ze(arm, col, dist):
            v0 = arm['V'][col]
            return float(v0[2] + (zc - v0[2]) * np.clip(dist / max(arm['sk'], 0.3), 0.0, 1.0))
        zA = ze(A, A['nc'] - 1, a - rho); zB = ze(B, 0, b - rho); zX = 0.5 * (ze(A, A['nc'] - 1, a) + ze(B, 0, b))
        tt = np.linspace(0.0, 1.0, 7)
        curve = np.array([(1 - t) ** 2 * A1 + 2 * t * (1 - t) * X + t * t * B1 for t in tt])
        P = np.vstack([[X[0], X[1], zX], np.column_stack([curve, zA * (1 - tt) + zB * tt])])
        m = len(P)
        tris = [(0, i, i + 1) for i in range(1, m - 1)]
        UV = P[:, :2] - c0[None, :]
        Cc = np.zeros((m, 4), np.uint8); Cc[:, 0] = 90; Cc[:, 1] = 80; Cc[:, 3] = 255
        cells.add(Cells.key(X[0], X[1]), P, np.tile([0.0, 0.0, 1.0], (m, 1)), UV, Cc, np.array(_tri_up(P, tris)), PAD_SLOT[0])
        ntri += len(tris)
        for i in range(1, m - 1):
            ntri += _skirt_quad(cells, P[i], P[i + 1], X)
        cut[(ia, 1)] = a - rho                                           # arm A's +side edge is replaced beyond this distance from its end
        cut[(ib, -1)] = b - rho
    # skirts along the arms' outer edges
    for k, A in enumerate(arms):
        for side, (e0, e1) in A.get('edge', {}).items():
            length = min(cut.get((k, side), A['sk']), A['sk'])
            if length < 0.2:
                continue
            p1 = e0.copy(); p1[:2] += A['d'] * length
            p1[2] = e0[2] + (zc - e0[2]) * min(1.0, length / max(A['sk'], 0.3))
            ntri += _skirt_quad(cells, e0, p1, c0)
    return ntri


def _convex_hull_keep(xy):
    """Convex hull (counter-clockwise indices) that keeps points lying on an edge: the pad core must contain every vertex of the
    spoke rows that end on it, or hairline cracks open between them."""
    order = sorted(range(len(xy)), key=lambda i: (xy[i, 0], xy[i, 1]))
    def cross(o, a, b):
        return (xy[a, 0] - xy[o, 0]) * (xy[b, 1] - xy[o, 1]) - (xy[a, 1] - xy[o, 1]) * (xy[b, 0] - xy[o, 0])
    lower = []
    for i in order:
        while len(lower) >= 2 and cross(lower[-2], lower[-1], i) < -1e-9:
            lower.pop()
        lower.append(i)
    upper = []
    for i in reversed(order):
        while len(upper) >= 2 and cross(upper[-2], upper[-1], i) < -1e-9:
            upper.pop()
        upper.append(i)
    return lower[:-1] + upper[:-1]


def add_pad_v3(cells, jn, ends):
    """Junction pad: every arm gets a curved connector (a ribbon of the arm's own width along a quadratic curve that leaves the road
    end in the road's own direction and runs to a small core around the junction centre), and the core is the hull of the connector
    ends. Roads that share a node but do not head for the same point (about a quarter of the junctions) used to be pushed straight
    along their end direction, which made stretched wedges and left the roads short of the pad. Needs 3+ arms."""
    c0 = np.array([jn['x'], jn['y']]); zc = float(jn['z'])
    arms = []
    halfmax = 0.0
    for st, atstart in ends:
        i = 0 if atstart else -1
        lat = st.lat
        idx = [int(np.argmin(np.abs(lat - v))) for v in (-st.half, -st.hw, 0.0, st.hw, st.half)]
        V = st.V[i][idx].copy()                                       # the 5 columns of the end row (crown and shoulders lie on these lines)
        t2 = st.t[i]
        d = (-t2 if atstart else t2).astype(np.float64)               # direction of travel into the pad
        E = V[2, :2].copy()
        arms.append(dict(st=st, atstart=atstart, V=V, C=st.C[i][idx].copy(), d=d, E=E, half=st.half, hw=st.hw, send=float(st.s[i]),
                         latv=lat[idx].copy(), flip=(-1.0 if atstart else 1.0)))
        halfmax = max(halfmax, st.half)
    if len(arms) < 2:                                              # two arms are fine (width transition, bend): the old ring pad left holes and needles there
        return 0
    core_r = padgeom.core_radius(halfmax)
    ntri = 0
    hull_pts = []; hull_arm = []
    for k, A in enumerate(arms):
        E, d = A['E'], A['d']
        cv = padgeom.connector(E, d, c0, core_r)
        if cv is None:
            A['T'] = A['V'].copy()                                    # the road already ends at the core
            hull_pts.extend(A['V'].tolist()); hull_arm.extend([k] * 5)
            continue
        C, tau, tt1 = cv
        n = len(C)
        tt = tt1[:, None]
        ell = A['flip'] * np.stack([-tau[:, 1], tau[:, 0]], 1)         # lateral axis, same sense as the road's own rows
        # fold guard (same as the road sweep): the offsets stay short of the centre of curvature
        cr = tau[:-1, 0] * tau[1:, 1] - tau[:-1, 1] * tau[1:, 0]
        segl = np.maximum(np.hypot(*np.diff(C, axis=0).T), 0.05)
        kap = np.arctan2(cr, (tau[:-1] * tau[1:]).sum(1)) / segl
        kst = np.zeros(n); kst[1:-1] = 0.5 * (kap[:-1] + kap[1:]); kst[0] = kap[0]; kst[-1] = kap[-1]
        lim = 0.85 / np.maximum(np.abs(kst), 1e-6)
        latv = A['latv']
        lat_eff = np.tile(latv, (n, 1))
        # ell is the road's lateral axis rotated with the curve; kst is the curvature of the path (sign: left turn positive in (x, y))
        inner = (latv[None, :] * A['flip'] * kst[:, None]) > 0
        over = inner & (np.abs(latv)[None, :] > lim[:, None])
        lat_eff = np.where(over, np.sign(latv)[None, :] * lim[:, None], lat_eff)
        Pt = np.zeros((n, 5, 3))
        Pt[..., 0] = C[:, None, 0] + ell[:, None, 0] * lat_eff
        Pt[..., 1] = C[:, None, 1] + ell[:, None, 1] * lat_eff
        zE = A['V'][:, 2]
        ease = (tt[:, 0] * tt[:, 0] * (3 - 2 * tt[:, 0]))[:, None]
        crown = (zE - zE[2])[None, :] * (1.0 - ease)
        Pt[..., 2] = (zE[2] + (zc - zE[2]) * ease) + crown
        s_along = np.concatenate([[0.0], np.cumsum(segl)])
        sgn = -1.0 if A['atstart'] else 1.0
        P = Pt.reshape(-1, 3)
        N = np.tile([0.0, 0.0, 1.0], (len(P), 1))
        UV = np.zeros((len(P), 2))
        UV[:, 0] = np.tile(latv + A['half'], n)
        UV[:, 1] = A['send'] + sgn * np.repeat(s_along, 5)
        Cc = np.tile(A['C'], (n, 1))
        tris = []
        for r_ in range(n - 1):
            for j in range(4):
                a = r_ * 5 + j; b = (r_ + 1) * 5 + j
                tris += [(a, b, b + 1), (a, b + 1, a + 1)]
        mid = C[len(C) // 2]
        cells.add(Cells.key(mid[0], mid[1]), P, N, UV, Cc, np.array(_tri_up(P, tris)), A['st'].slot)
        ntri += len(tris)
        A['T'] = Pt[-1]
        hull_pts.extend(Pt[-1].tolist()); hull_arm.extend([k] * 5)
        for side_col in (0, 4):                                        # skirts along both outer edges of the connector
            for r_ in range(n - 1):
                ntri += _skirt_quad(cells, Pt[r_, side_col], Pt[r_ + 1, side_col], C[r_])
    # core: hull of the connector ends (collinear row points kept), fanned from the centroid at the junction height
    pts = np.array(hull_pts)
    arm_of_pt = np.array(hull_arm)
    hull = _convex_hull_keep(pts[:, :2])
    if len(hull) >= 3:
        H = pts[hull].copy()
        H[:, 2] = zc
        ctr = np.array([H[:, 0].mean(), H[:, 1].mean(), zc])
        P = np.vstack([H, ctr[None, :]]); m = len(P)
        tris = [(i, (i + 1) % (m - 1), m - 1) for i in range(m - 1)]
        UV = P[:, :2] - c0[None, :]
        Cc = np.zeros((m, 4), np.uint8); Cc[:, 0] = 90; Cc[:, 1] = 40; Cc[:, 3] = 255
        cells.add(Cells.key(ctr[0], ctr[1]), P, np.tile([0.0, 0.0, 1.0], (m, 1)), UV, Cc, np.array(_tri_up(P, tris)), PAD_SLOT[0])
        ntri += len(tris)
        hm = len(hull)
        for i in range(hm):                                            # skirts on the chords between two arms (not on a connector's own end row)
            ia, ib = hull[i], hull[(i + 1) % hm]
            if arm_of_pt[ia] == arm_of_pt[ib]:
                continue
            ntri += _skirt_quad(cells, H[i], H[(i + 1) % hm], ctr[:2])
    return ntri



FILLET_MAX_M = 5.0          # largest kerb-return radius at a junction mouth (m)
PAD_MAX_ARM_M = 30.0        # arms whose end row lies farther than this from the pad centre are left out of the pad polygon


def _round_corner(p_prev, x, p_next, rho_max, n_arc=7):
    """Corner of a polygon at x between the edges x->p_prev and x->p_next, rounded with a tangent arc of at most rho_max.
    Returns the 2D points from the tangent point on the first edge to the tangent point on the second ([x] when the corner is
    too flat, too sharp or too short to round)."""
    v1 = p_prev - x; v2 = p_next - x
    l1 = float(np.hypot(*v1)); l2 = float(np.hypot(*v2))
    if l1 < 1e-6 or l2 < 1e-6:
        return [x]
    v1 = v1 / l1; v2 = v2 / l2
    th = math.acos(float(np.clip(v1 @ v2, -1.0, 1.0)))
    if th < math.radians(10.0) or th > math.radians(170.0):
        return [x]
    tan_h = math.tan(th / 2.0)
    rho = min(rho_max, 0.9 * min(l1, l2) * tan_h)
    if rho < 0.4:
        return [x]
    t = rho / tan_h
    t1 = x + v1 * t; t2 = x + v2 * t
    bis = v1 + v2
    bis = bis / max(float(np.hypot(*bis)), 1e-9)
    c = x + bis * (rho / math.sin(th / 2.0))
    a1 = math.atan2(t1[1] - c[1], t1[0] - c[0]); a2 = math.atan2(t2[1] - c[1], t2[0] - c[0])
    da = (a2 - a1 + math.pi) % (2.0 * math.pi) - math.pi                    # the short way round
    return [c + rho * np.array([math.cos(a1 + da * s), math.sin(a1 + da * s)]) for s in np.linspace(0.0, 1.0, n_arc)]


def _hull_ring(arms):
    """Fallback outline when the pavement-edge outline crosses itself (arms so wide and so close that their mouths overlap): the convex hull of the arms'
    outer row points, a row that lies on the hull keeping its three middle points (the seam with the road strip stays exact). Always a simple polygon."""
    pts = []; meta = []
    for k, A in enumerate(arms):
        for q in (0, 4):
            pts.append(A['rowp'][q][:2]); meta.append((k, q))
    hull = convex_hull(np.array(pts))
    ring_p = []; ring_c = []; ring_row = []
    m = len(hull)
    for ii, h in enumerate(hull):
        k, q = meta[h]; A = arms[k]
        ring_p.append(A['rowp'][q].copy()); ring_c.append(A['rowc'][q].copy()); ring_row.append(k)
        nk, nq = meta[hull[(ii + 1) % m]]
        if nk == k and nq != q:
            for qq in ((1, 2, 3) if q == 0 else (3, 2, 1)):
                ring_p.append(A['rowp'][qq].copy()); ring_c.append(A['rowc'][qq].copy()); ring_row.append(k)
    return ring_p, ring_c, ring_row


SLIVER_W_M = 2.4             # a wedge between two neighbouring arms, or a pointed tip, narrower than this is paved over (no grass sliver, no needle)
CLIP_DEG = 40.0              # corners sharper than this are cut flat where the wedge is SLIVER_W_M wide instead of being rounded
CHORD_OK_M = 12.0             # a gap between two rows this short is closed by a straight chord when the pavement edges do not cross ahead of the rows
MITER_MAX = 1.8              # a corner never lies farther than this many half widths from the centre of the pad (the carve flattens the hull of the rows + core + a verge)


def _pad_corner(A, B, pa, pb, c0, loose):
    """Boundary between row A's last point pa and row B's first point pb (neighbouring arms in angular order): a list of xy points, or None for the straight
    chord. The corner point is where the two pavement edges cross (or the same point worked out from the angle between the arms when the arms do not point
    at the centre, or `loose`), never farther from the centre than MITER_MAX half widths; a sharp corner is cut flat where the wedge is SLIVER_W_M wide,
    the others are rounded with a kerb return. (The first version took the crossing wherever it was: a long chord across a wedge made a wedge slab, a crossing
    far behind the centre a spike, nearly parallel edges a needle.)"""
    chord = float(np.hypot(*(pb[:2] - pa[:2])))
    gap = (B['ang'] - A['ang']) % (2.0 * math.pi)                          # angle of the wedge between the two arms, seen from the centre
    hwm = 0.5 * (A['half'] + B['half'])
    sliver = max(SLIVER_W_M, 0.75 * hwm)
    if chord < sliver and gap < math.radians(100.0):
        return None                                                          # two roads that merge: the sliver between them is paved across
    bis = A['ang'] + 0.5 * gap
    rho = min(hwm / max(math.sin(0.5 * gap), 0.05), MITER_MAX * hwm)
    Xf = c0 + rho * np.array([math.cos(bis), math.sin(bis)])          # the corner worked out from the angle between the arms (they point at the centre)
    X = Xf
    if not loose:
        dA, dB = A['d'], B['d']
        den = dA[0] * (-dB[1]) - dA[1] * (-dB[0])
        Xe = None
        if abs(den) > 0.05:
            rhs = pb[:2] - pa[:2]
            a = (rhs[0] * (-dB[1]) - rhs[1] * (-dB[0])) / den
            b = (dA[0] * rhs[1] - dA[1] * rhs[0]) / den
            reach_a = 2.0 * float(np.hypot(*(pa[:2] - c0))) + 3.0; reach_b = 2.0 * float(np.hypot(*(pb[:2] - c0))) + 3.0
            if 0.15 < a < reach_a and 0.15 < b < reach_b:
                Xe = pa[:2] + a * dA
        if Xe is not None:
            if float(np.hypot(*(Xe - c0))) <= MITER_MAX * hwm + 1.0:
                X = Xe
        elif chord <= CHORD_OK_M or gap >= math.radians(175.0):
            return None                                                      # the edges do not meet ahead of the rows (oblique or diverging arms): a straight chord
    v1 = pa[:2] - X; v2 = pb[:2] - X
    l1 = float(np.hypot(*v1)); l2 = float(np.hypot(*v2))
    if l1 < 0.3 or l2 < 0.3:
        return [X]
    th = math.acos(float(np.clip(v1 @ v2 / (l1 * l2), -1.0, 1.0)))
    if th < math.radians(CLIP_DEG):
        dl = sliver / (2.0 * max(math.sin(0.5 * th), 1e-3))
        if dl >= min(l1, l2):
            return None
        return [X + v1 / l1 * dl, X + v2 / l2 * dl]
    return _round_corner(pa[:2], X, pb[:2], FILLET_MAX_M)


def _pad_ribbon_try(cells, arms, c0, geom=None, dry=False, export=True, tsc=1.1):
    """A pad with exactly two arms is a bend or a missing stretch of one road: it is built as a ribbon along a smooth curve from one end row to the other
    (leaving each in its road's own direction), five columns like the road strips, the width, height and colour blended from row to row. No polygon corners,
    so no spikes, notches or slabs, and a sharp turn gets a real curve. Returns the triangle count, 0 when the ribbon would fold over itself (the curve is
    tighter than the road is wide) or the rows are too close for a ribbon."""
    A, B = arms
    EA = A['rowp'][2]; EB = B['rowp'][2]
    D = float(np.hypot(*(EB[:2] - EA[:2])))
    if D < 1.5:
        return 0
    dA = A['d'] / max(float(np.hypot(*A['d'])), 1e-9); dB = B['d'] / max(float(np.hypot(*B['d'])), 1e-9)
    nA = np.array([-dA[1], dA[0]]); nB = np.array([dB[1], -dB[0]])                   # left of the travel direction A -> B, at both rows
    kA = np.arange(5); kB = 4 - kA                                                   # lateral column k (left to right) of row A and of row B
    offA = np.array([float((A['rowp'][k][:2] - EA[:2]) @ nA) for k in kA])
    offB = np.array([float((B['rowp'][k][:2] - EB[:2]) @ nB) for k in kB])
    P0 = EA[:2]; P1 = EB[:2]
    T0 = dA * D * tsc; T1 = -dB * D * tsc
    n = max(5, int(math.ceil(D / 1.5)) + 1)
    t = np.linspace(0.0, 1.0, n)
    h00 = 2 * t ** 3 - 3 * t ** 2 + 1; h10 = t ** 3 - 2 * t ** 2 + t; h01 = -2 * t ** 3 + 3 * t ** 2; h11 = t ** 3 - t ** 2
    C = h00[:, None] * P0 + h10[:, None] * T0 + h01[:, None] * P1 + h11[:, None] * T1
    d1 = (6 * t ** 2 - 6 * t)[:, None] * P0 + (3 * t ** 2 - 4 * t + 1)[:, None] * T0 + (-6 * t ** 2 + 6 * t)[:, None] * P1 + (3 * t ** 2 - 2 * t)[:, None] * T1
    d2 = (12 * t - 6)[:, None] * P0 + (6 * t - 4)[:, None] * T0 + (-12 * t + 6)[:, None] * P1 + (6 * t - 2)[:, None] * T1
    sp = np.maximum(np.hypot(d1[:, 0], d1[:, 1]), 1e-9)
    tau = d1 / sp[:, None]
    nl = np.stack([-tau[:, 1], tau[:, 0]], 1)
    kap = np.abs(d1[:, 0] * d2[:, 1] - d1[:, 1] * d2[:, 0]) / sp ** 3                # curvature of the centre line (1 / m)
    e = (t * t * (3.0 - 2.0 * t))[:, None]
    off = offA[None, :] * (1.0 - e) + offB[None, :] * e                              # (n, 5) signed offsets, left positive
    # the inner side of a bend must stay short of the centre of curvature, or the ribbon turns inside out: the road narrows there (as the road strips do, Strip.build),
    # except at the two rows, which must stay exactly what the road strips end in
    if float(np.max(np.abs(off[0]) * kap[0])) > 0.92 or float(np.max(np.abs(off[-1]) * kap[-1])) > 0.92:
        return 0
    lim = 0.92 / np.maximum(kap, 1e-6)
    off_c = np.sign(off) * np.minimum(np.abs(off), lim[:, None])
    off_c[0] = off[0]; off_c[-1] = off[-1]
    if float(np.min(np.abs(off_c[:, 4] - off_c[:, 0]))) < 0.35 * min(float(abs(offA[4] - offA[0])), float(abs(offB[4] - offB[0]))):
        return 0                                                          # a bend so tight that the road would pinch to nothing
    off = off_c
    zA = np.array([A['rowp'][k][2] for k in kA]); zB = np.array([B['rowp'][k][2] for k in kB])
    Z = zA[None, :] * (1.0 - e) + zB[None, :] * e
    cA = np.array([A['rowc'][k] for k in kA], np.float64); cB = np.array([B['rowc'][k] for k in kB], np.float64)
    CC = (cA[None, :, :] * (1.0 - e[:, :, None]) + cB[None, :, :] * e[:, :, None])
    V = np.zeros((n, 5, 3))
    V[..., 0] = C[:, 0:1] + nl[:, 0:1] * off
    V[..., 1] = C[:, 1:2] + nl[:, 1:2] * off
    V[..., 2] = Z
    PP = V.reshape(-1, 3)
    colour = CC.reshape(-1, 4).astype(np.uint8)
    tris = []
    for i in range(n - 1):
        for k in range(4):
            a, b, c, d = i * 5 + k, i * 5 + k + 1, (i + 1) * 5 + k, (i + 1) * 5 + k + 1
            tris.append((a, b, d)); tris.append((a, d, c))
    half_i = A['half'] * (1.0 - e[:, 0]) + B['half'] * e[:, 0]
    seg = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(C, axis=0).T))])
    v_i = A['s_row'] - seg if A['atstart'] else A['s_row'] + seg                      # the road's own along-distance goes on through the bend
    UV = np.zeros((n, 5, 2))
    UV[..., 0] = half_i[:, None] + off
    UV[..., 1] = v_i[:, None]
    UV = UV.reshape(-1, 2)
    if geom is not None:
        geom.update(V=V, C=C, nl=nl, off=off, CC=CC, n=n)
    if dry:
        return 1
    best = A if A['cls'] <= B['cls'] else B
    zc_ = Z[:, 2]
    keep_ = np.unique(np.concatenate([np.arange(0, n, 2), [n - 1]]))
    if export:                                                                        # the terrain carve flattens it as a road of its own (build 32: 3,143 ribbons made the carve 5 times slower)
        RIBBON_OUT.append(dict(cls=int(best['cls']), width=float(max(1.0, 2.0 * float(np.mean(half_i)) - 2.0 * CLASSES[int(best['cls'])]['shoulder'])),
                               pts=[[round(float(C[i, 0]), 2), round(float(C[i, 1]), 2), round(float(zc_[i]), 2)] for i in keep_], uids=[int(A['uid']), int(B['uid'])]))
    Nn = np.tile([0.0, 0.0, 1.0], (len(PP), 1))
    key = Cells.key(0.5 * (EA[0] + EB[0]), 0.5 * (EA[1] + EB[1]))
    cells.add(key, PP, Nn, UV, colour, np.array(_tri_up(PP, tris)), best['slot'])
    ntri = len(tris)
    for k in (0, 4):                                                                  # aprons along both long sides (the rows are the seams with the road strips)
        ntri += _skirt_edges(cells, V[:-1, k], V[1:, k], C[:-1])
    return ntri


RIBBON_TSC = (1.1, 1.7, 2.4)         # tangent lengths (share of the distance between the rows) tried for a ribbon: a longer one makes a wider loop (a hairpin apex, 96 slabs of build 33's test)


def _pad_ribbon(cells, arms, c0, geom=None, dry=False, export=True):
    """The ribbon of a pad (see _pad_ribbon_try): when the curve between the two rows would turn tighter than the road is wide (a hairpin apex: the two legs leave the pad side by side)
    it is tried again with a longer tangent, i.e. a wider loop that stays a drivable curve instead of falling back to a wedge slab."""
    for tsc in RIBBON_TSC:
        r = _pad_ribbon_try(cells, arms, c0, geom, dry, export, tsc)
        if r:
            return r
    return 0


PATCH_DEBUG = None                    # a list to receive the outline of every mouth (diagnostics: scratch/dbg_through.py)
THROUGH_WHY = collections.Counter()   # why a through pad was not built (statistics for the log)


def _why(msg):
    THROUGH_WHY[msg] += 1
    return None


THROUGH_MIN_SEP_DEG = 110.0     # two arms of a pad that leave its centre at least this far apart (110 degrees = a bend of up to 70) are ONE road passing through it
THROUGH_EXPORT_SEP_DEG = 135.0  # a through ribbon whose arms leave the centre less than this far apart (a bend of more than 45 degrees) is also carved as a road of its own
THROUGH_BEND_MIN_DEG = 55.0     # the best-class pair of a pad is the through road when its arms leave the centre at least this far apart (a bend of up to 125 degrees)
PATCH_FLARE_M = 3.2             # the mouth of a side road flares out along the through road's edge by this much on each side (the kerb returns)
PATCH_MAX_SIDE = 3


THROUGH_MIN_SIN = float(os.environ.get('HTS_THROUGH_MIN_SIN', '0.45'))          # a side road leaves the through road at least this steeply (sin of the angle, 27 degrees): shallower ones are forks and keep the polygon pad
MERGE_ROW_GAP_M = 6.0           # two side roads on one side become one mouth only when their end rows are this close


def _through_line(angs, pair):
    """Unit direction of the through road at the pad (from the outward directions of the two arms of the pair), None when the arms leave in nearly the same direction."""
    oa = np.array([math.cos(angs[pair[0]]), math.sin(angs[pair[0]])]); ob = np.array([math.cos(angs[pair[1]]), math.sin(angs[pair[1]])])
    tl = oa - ob; nt = float(np.hypot(*tl))
    return None if nt < 0.3 else tl / nt


def _side_angles(angs, pair, tl):
    """{arm index: (sin, |cos|)} of the angle between every side arm and the through line."""
    out = {}
    for k, a in enumerate(angs):
        if k in pair: continue
        c, s = math.cos(a), math.sin(a)
        out[k] = (abs(c * tl[1] - s * tl[0]), abs(c * tl[0] + s * tl[1]))
    return out


def _pair_index(angs, clss):
    """Indices (i, j) of the two arms that are one road passing through the pad: exactly two arms of the best class (the road, however sharply it bends: at least
    THROUGH_BEND_MIN_DEG apart), else the straightest pair that leaves the centre THROUGH_MIN_SEP_DEG or more apart, best class first. None for a fork."""
    top = min(clss)
    ids = [k for k, c in enumerate(clss) if c == top]
    if len(ids) == 2:
        sep = abs((angs[ids[0]] - angs[ids[1]] + math.pi) % (2.0 * math.pi) - math.pi)
        if sep >= math.radians(THROUGH_BEND_MIN_DEG): return (ids[0], ids[1])
    best = None
    for i in range(len(angs)):
        for j in range(i + 1, len(angs)):
            sep = abs((angs[i] - angs[j] + math.pi) % (2.0 * math.pi) - math.pi)
            if sep < math.radians(THROUGH_MIN_SEP_DEG): continue
            key = (max(clss[i], clss[j]), -sep)
            if best is None or key < best[0]: best = (key, i, j)
    return None if best is None else (best[1], best[2])


def _through_pair(arms):
    """The two arms of a pad that are one road passing through it (the highway of a T, the main road of a crossing): of the pairs that leave the centre at
    THROUGH_MIN_SEP_DEG or more apart the one whose worse class is best, then the straightest. None when there is no such pair (a fork)."""
    return _pair_index([a['ang'] for a in arms], [a['cls'] for a in arms])


def _arm_on_ribbon(S, geom):
    """Where a side arm meets the through ribbon: dict(side, kedge, rowp (oriented along the ribbon), rowc, iA, iB, S) or a reason string. The two corners of its end
    row are carried along the road's own edge lines (the direction the road travels) to the ribbon's edge: that is where the pavement of the side road meets it."""
    V = geom['V']; Cc = geom['C']; nl = geom['nl']; off = geom['off']; n = geom['n']
    rowp = np.array(S['rowp'], np.float64); rowc = np.array(S['rowc'], np.float64)
    P2 = rowp[2][:2]
    m = int(np.argmin(np.hypot(Cc[:, 0] - P2[0], Cc[:, 1] - P2[1])))
    if m < 1 or m > n - 2:
        return 'side road meets the ribbon at its end'
    lat = float((P2 - Cc[m]) @ nl[m])
    side = 1.0 if lat > 0.0 else -1.0
    kedge = int(np.argmax(off[m])) if side > 0 else int(np.argmin(off[m]))
    hedge = abs(float(off[m][kedge]))
    if abs(lat) < hedge + 0.3:
        return 'side row lies on the ribbon'
    Q = V[:, kedge, :]
    dS = np.array(S['d'], np.float64); dS = dS / max(float(np.hypot(*dS)), 1e-9)

    def hit(P):
        rel = Q[:, :2] - P[:2]
        ahead = rel @ dS
        perp = np.abs(rel[:, 0] * dS[1] - rel[:, 1] * dS[0])
        ok = (ahead > -0.3) & (ahead < 30.0)
        if not ok.any():
            return int(np.argmin(np.hypot(rel[:, 0], rel[:, 1])))
        return int(np.argmin(np.where(ok, perp + 0.02 * ahead, 1e9)))
    iA = hit(rowp[0]); iB = hit(rowp[4])
    if iA > iB:
        rowp = rowp[::-1].copy(); rowc = rowc[::-1].copy(); iA, iB = iB, iA
    if iA < 1 or iB > n - 2 or iB - iA < 1:
        return 'mouth does not fit between the rows'
    return dict(side=side, kedge=kedge, rowp=rowp, rowc=rowc, iA=iA, iB=iB, S=S)


def _pad_patch(Ss, geom, c0, flare=None):
    """The mouth of one side road (or of two neighbouring side roads on the same side, merged: the pavement between them is paved) on the through ribbon: the polygon
    between the end row(s) and the ribbon's edge, flared out along the edge by `flare` metres on each side with a kerb return. Three tries per mouth: curved kerb
    returns, straight ones, no flare. Returns dict(P (m, 3), C (m, 4), free (m,) edge flags, tris, slot, ctr) or None (the reason is counted in THROUGH_WHY)."""
    flare = PATCH_FLARE_M if flare is None else flare
    V = geom['V']; Cc = geom['C']; nl = geom['nl']; off = geom['off']; CC = geom['CC']; n = geom['n']
    infos = []
    for S in Ss:
        r = _arm_on_ribbon(S, geom)
        if isinstance(r, str):
            return _why(r)
        infos.append(r)
    infos.sort(key=lambda d: d['iA'])
    if len(infos) == 2 and (infos[0]['side'] != infos[1]['side'] or infos[0]['kedge'] != infos[1]['kedge'] or infos[1]['iA'] <= infos[0]['iB']):
        return _why('two side roads cannot be merged')
    side = infos[0]['side']; kedge = infos[0]['kedge']
    Q = V[:, kedge, :]
    iA = infos[0]['iA']; iB = infos[-1]['iB']
    sp = float(np.mean(np.hypot(*np.diff(Q[:, :2], axis=0).T)))
    nf0 = max(0, int(round(flare / max(sp, 0.5))))
    ccen = lambda j: CC[j, 2].astype(np.float64)
    first, last = infos[0], infos[-1]
    dS_a = np.array(first['S']['d'], np.float64); dS_a = dS_a / max(float(np.hypot(*dS_a)), 1e-9)
    dS_b = np.array(last['S']['d'], np.float64); dS_b = dS_b / max(float(np.hypot(*dS_b)), 1e-9)

    def kerb(Pc, jq, iq, dS, curved):
        if not curved or jq == iq:
            return np.zeros((0, 3))
        t = Q[min(iq + 1, n - 1), :2] - Q[max(iq - 1, 0), :2]; t = t / max(float(np.hypot(*t)), 1e-9)
        den = dS[0] * (-t[1]) - dS[1] * (-t[0])
        mid = 0.5 * (Pc[:2] + Q[jq, :2])
        if abs(den) < 0.08:
            X = mid
        else:
            rhs = Q[iq, :2] - Pc[:2]
            a = (rhs[0] * (-t[1]) - rhs[1] * (-t[0])) / den
            X = mid if (a < 0.05 or a > 12.0) else Pc[:2] + a * dS
        u = np.linspace(0.0, 1.0, 7)[1:-1][:, None]
        xy = (1 - u) ** 2 * Pc[:2] + 2 * u * (1 - u) * X + u ** 2 * Q[jq, :2]
        z = Pc[2] * (1 - u[:, 0]) + Q[jq, 2] * u[:, 0]
        return np.column_stack([xy, z])

    last_why = 'mouth outline crosses itself'
    for mode in (0, 1, 2):                                         # curved kerb returns, straight ones, no flare at all
        nf = 0 if mode == 2 else nf0
        jA = max(iA - nf, 1); jB = min(iB + nf, n - 2)
        kb = kerb(last['rowp'][4], jB, iB, dS_b, mode == 0)
        ka = kerb(first['rowp'][0], jA, iA, dS_a, mode == 0)[::-1]
        chain = [Q[j] for j in range(jB, jA - 1, -1)]
        ring = []; col = []
        for k, d in enumerate(infos):
            ring += [d['rowp'][q] for q in range(5)]; col += [d['rowc'][q] for q in range(5)]
        ring += list(kb) + chain + list(ka)
        sc_ = np.mean([d['rowc'][2] for d in infos], axis=0)                                   # centre colour of the side road(s): the whole mouth looks like the side road
        col += [sc_] * len(kb) + [sc_] * len(chain) + [sc_] * len(ka)
        P = np.array(ring, np.float64); C = np.array(col, np.float64)
        nr = 5 * len(infos); nk = len(kb); nc_ = len(chain)
        free = np.zeros(len(P), bool)                              # free[i]: the edge i -> i + 1 needs an apron
        if len(infos) == 2:
            free[4] = True                                         # the paved wedge between the two side roads
        free[nr - 1:nr + nk] = True                                # last row end -> kerb -> ribbon edge
        free[nr + nk + nc_ - 1:] = True                            # ribbon edge -> kerb -> first row end (the closing edge included)
        if PATCH_DEBUG is not None:
            PATCH_DEBUG.append(dict(ring=P.copy(), Q=Q.copy(), rowp=first['rowp'].copy(), V=V.copy(), kedge=kedge, ok=is_simple(P[:, :2]), mode=mode))
        if not is_simple(P[:, :2]):
            last_why = 'mouth outline crosses itself'
            continue
        bad = False
        for i in list(range(nr + nk)) + list(range(nr + nk + nc_, len(P))):
            mm = int(np.argmin(np.hypot(Cc[:, 0] - P[i, 0], Cc[:, 1] - P[i, 1])))
            lt = float((P[i, :2] - Cc[mm]) @ nl[mm])
            if lt * side < abs(float(off[mm][kedge])) - 0.15:
                bad = True; break
        if bad:
            last_why = 'mouth reaches into the ribbon'
            continue
        tris = ear_clip(P[:, :2])
        if not tris:
            last_why = 'mouth ear clip failed'
            continue
        best = min(infos, key=lambda d: d['S']['cls'])['S']
        name = 'JUNCTION_' + best['slot']
        return dict(P=P, C=C, free=free, tris=tris, slot=name if name in SLOT_ID else 'JUNCTION', ctr=P[:, :2].mean(axis=0), infos=infos)
    return _why(last_why)


def _rings_overlap(P1, P2):
    n1, n2 = len(P1), len(P2)
    for i in range(n1):
        for j in range(n2):
            if segments_cross(P1[i, :2], P1[(i + 1) % n1, :2], P2[j, :2], P2[(j + 1) % n2, :2]):
                return True
    return False


def _pad_through(cells, arms, c0, pair):
    """A pad where one road passes through (a highway with a side lane, a crossing): the through road is ONE ribbon from the end row of one arm to the end row of the other
    (the 2-arm ribbon: its own surface, lane lines and edge lines run on), every other arm is a flared mouth on the ribbon's edge (`_pad_patch`). Mouths that overlap get
    shorter kerb returns, then none; two on one side whose end rows are close become one. Nothing is built unless the ribbon and every mouth work out; returns the
    triangle count, 0 to fall back to the polygon pad."""
    A, B = arms[pair[0]], arms[pair[1]]
    side = [a for k, a in enumerate(arms) if k not in pair]
    if len(side) > PATCH_MAX_SIDE:
        _why('too many side arms'); return 0
    angs = [a['ang'] for a in arms]
    tl = _through_line(angs, pair)
    if tl is None:
        _why('through arms leave in the same direction'); return 0
    if any(v[0] < THROUGH_MIN_SIN for v in _side_angles(angs, pair, tl).values()):
        _why('side road too shallow (a fork)'); return 0
    geom = {}
    if not _pad_ribbon(None, [A, B], c0, geom, dry=True):
        _why('through ribbon does not work out'); return 0
    patches = []
    for fl in (PATCH_FLARE_M, 0.5 * PATCH_FLARE_M, 0.0):
        patches = []
        for S in side:
            pt = _pad_patch([S], geom, c0, fl)
            if pt is None:
                return 0
            patches.append((S, pt))
        over = [(i, j) for i in range(len(patches)) for j in range(i + 1, len(patches)) if _rings_overlap(patches[i][1]['P'], patches[j][1]['P'])]
        if not over:
            break
    if over:
        if len(over) > 1:
            _why('two mouths overlap'); return 0
        i, j = over[0]
        ra = patches[i][1]['infos'][0]['rowp']; rb = patches[j][1]['infos'][0]['rowp']
        gap = min(float(np.hypot(*(ra[q][:2] - rb[r][:2]))) for q in (0, 4) for r in (0, 4))
        if gap > MERGE_ROW_GAP_M:
            _why('two mouths overlap'); return 0
        merged = _pad_patch([patches[i][0], patches[j][0]], geom, c0)
        if merged is None:
            return 0
        patches = [p for k, p in enumerate(patches) if k not in (i, j)] + [(None, merged)]
        for a in range(len(patches)):
            for b in range(a + 1, len(patches)):
                if _rings_overlap(patches[a][1]['P'], patches[b][1]['P']):
                    _why('two mouths overlap'); return 0
    sep_ab = abs((A['ang'] - B['ang'] + math.pi) % (2.0 * math.pi) - math.pi)
    ntri = _pad_ribbon(cells, [A, B], c0, export=sep_ab < math.radians(THROUGH_EXPORT_SEP_DEG))      # only a sharp bend can leave the pad's hull: a straight through ribbon is carved with the pad
    if not ntri:
        return 0
    for _, pt in patches:
        P = pt['P']
        N = np.tile([0.0, 0.0, 1.0], (len(P), 1))
        UV = P[:, :2] - c0[None, :]
        key = Cells.key(pt['ctr'][0], pt['ctr'][1])
        cells.add(key, P, N, UV, pt['C'].astype(np.uint8), np.array(_tri_up(P, pt['tris'])), pt['slot'])
        ntri += len(pt['tris'])
        idx = np.flatnonzero(pt['free'])
        if len(idx):
            ntri += _skirt_edges(cells, P[idx], P[(idx + 1) % len(P)], np.tile(pt['ctr'], (len(idx), 1)))
    return ntri


PAD_GS = {}                      # (x, y) of a pad -> its outline made by Geometry Script (HTS_PADGS=file)


def _job_sig(job):
    h = hashlib.md5()
    h.update(('%.2f,%.2f,%.1f' % (job['x'], job['y'], job['r'])).encode())
    for a in job['arms']:
        h.update(('%s|%d|%.2f' % (a['uid'], a['cls'], a['half'])).encode())
        for p in a['rowp']:
            h.update(('%.2f,%.2f,%.2f;' % tuple(p)).encode())
        for p in a['prof'][:14]:
            h.update(('%.1f,%.1f,%.1f;' % tuple(p)).encode())
    return h.hexdigest()[:16]


def add_pad_gs(cells, jn, job):
    """A pad from its Geometry Script outline: the union of the roads that run into it, rounded off (kerb returns), cut where it would spill over a strip; vertices carry the heights and colours of
    the arms (padgs.prepare), the seams to the strips are exact. Returns the triangle count, 0 when there is no outline for this pad (or it no longer matches the roads)."""
    res = PAD_GS.get((round(jn['x'], 1), round(jn['y'], 1)))
    if res is None or res.get('sig') != job['sig'] or 'verts' not in res:
        return 0
    d = padgs.prepare(res, job)
    if d is None:
        return 0
    P, C, T = d['P'], d['C'], d['tris']
    c0 = np.array([jn['x'], jn['y']], np.float64)
    UV = P[:, :2] - c0[None, :]
    N = np.tile([0.0, 0.0, 1.0], (len(P), 1))
    cells.add(Cells.key(c0[0], c0[1]), P, N, UV, C, np.array(_tri_up(P, [tuple(int(v) for v in t) for t in T])), PAD_SLOT[0])
    ntri = len(T)
    if d['edges']:
        ed = d['edges']
        ntri += _skirt_edges(cells, [P[i] for i, j, k in ed], [P[j] for i, j, k in ed], [P[k][:2] for i, j, k in ed])
    return ntri


def add_pad_v4(cells, jn, ends):
    """Junction surface as ONE polygon: the end rows of the roads that meet (exactly the rows the road strips stop at, so nothing overlaps and
    nothing cracks), joined in angular order by the pavement edge: where two neighbouring roads' edges cross the corner is the crossing point (see
    _pad_corner: blunt, never far from the centre), rounded with a kerb return of at most FILLET_MAX_M, otherwise a straight chord. Fanned from the centre
    when the outline is seen whole from there, ear-clipped when it is not. No ribbons, no hull, no overlapping layers (v3's ribbons overlapped and left
    patchwork, notches and lane lines that stopped at the pad edge; the old ring pad's convex-hull fallback made wedge slabs). Material: the pad slot
    (the best road's surface, no markings). Needs 2+ arms; an outline that crosses itself even with the plain corners is left to the older builders."""
    c0 = np.array([jn['x'], jn['y']], np.float64)
    arms = []
    for st, atstart in ends:
        i = 0 if atstart else -1
        lat = st.lat
        idx = [int(np.argmin(np.abs(lat - v))) for v in (-st.half, -st.hw, 0.0, st.hw, st.half)]
        V = st.V[i][idx].astype(np.float64).copy()
        Cc = st.C[i][idx].astype(np.float64).copy()
        t2 = st.t[i]
        d = (-t2 if atstart else t2).astype(np.float64)                  # direction of travel into the pad
        E = V[2, :2]
        ang = math.atan2(E[1] - c0[1], E[0] - c0[0])
        a_pts = np.arctan2(V[:, 1] - c0[1], V[:, 0] - c0[0])
        rel = (a_pts - ang + math.pi) % (2.0 * math.pi) - math.pi
        order = np.argsort(rel)
        extra = (st.road.get('_trim') or (0.0, 0.0))[0 if atstart else 1]
        if float(np.hypot(*(E - c0))) > min(PAD_MAX_ARM_M + EXTRA_MAX_M, float(jn['r']) + 8.0 + extra):      # a road that stops far from the centre is not paved over: it gets its own end
            continue
        arms.append(dict(d=d, ang=ang, half=float(st.half), rowp=V[order], rowc=Cc[order], slot=st.slot, cls=st.cls, atstart=bool(atstart), uid=st.road.get('uid'),
                         s_row=float(st.s[0] if atstart else st.s[-1])))
    job = _pad_job(jn, c0, arms) if (PAD_JOBS is not None or PAD_GS) else None
    if PAD_JOBS is not None:
        PAD_JOBS.append(job)
    if len(arms) < 2:
        return -1                                                        # fewer than two arms within reach: no pad (the arms get rounded ends)
    if len(arms) == 2:                                                   # a bend, or the missing stretch of one road: a ribbon along a smooth curve
        t_r = _pad_ribbon(cells, arms, c0)
        if t_r:
            PAD_KIND['v4 ribbon'] += 1
            return t_r
    if 3 <= len(arms) <= 5 and USE_THROUGH:                              # a through road with side roads: the road runs on as one ribbon, the side roads open into it
        pair = _through_pair(arms)
        if pair is None:
            _why('no through pair (a fork)')
        else:
            t_t = _pad_through(cells, arms, c0, pair)
            if t_t:
                PAD_KIND['v4 through'] += 1
                return t_t
    if PAD_GS and job is not None:
        t_g = add_pad_gs(cells, jn, job)
        if t_g:
            PAD_KIND['v4 gs'] += 1
            return t_g
    arms.sort(key=lambda a: a['ang'])
    n = len(arms)
    for loose in (False, True):
        ring_p = []; ring_c = []; ring_row = []                          # row id (arm index) for points of a row, -1 for edge points
        for k in range(n):
            A = arms[k]; B = arms[(k + 1) % n]
            for q in range(5):
                ring_p.append(A['rowp'][q].copy()); ring_c.append(A['rowc'][q].copy()); ring_row.append(k)
            pa = A['rowp'][-1]; pb = B['rowp'][0]
            mid_z = 0.5 * (pa[2] + pb[2]); mid_c = 0.5 * (A['rowc'][-1] + B['rowc'][0])
            corner = _pad_corner(A, B, pa, pb, c0, loose)
            if corner:
                for xy in corner:
                    ring_p.append(np.array([xy[0], xy[1], mid_z])); ring_c.append(mid_c.copy()); ring_row.append(-1)
        ok_ = len(ring_p) >= 3 and is_simple(np.array(ring_p)[:, :2])
        if PAD_DEBUG is not None:
            PAD_DEBUG.update(arms=arms, ring=np.array(ring_p), loose=loose, ok=ok_, c0=c0)
        if ok_:
            break
    else:
        PAD_KIND['v4 hull'] += 1
        ring_p, ring_c, ring_row = _hull_ring(arms)
        if len(ring_p) < 3:
            return 0
    m = len(ring_p)
    P = np.array(ring_p)
    zc = float(np.mean([a['rowp'][2, 2] for a in arms]))
    ctr = np.array([c0[0], c0[1], zc])
    sgn = 1.0 if poly_area(P[:, :2]) >= 0.0 else -1.0
    fan = True                                                           # the fan from the centre is only right when every triangle of it points the same way
    for i in range(m):
        a_, b_ = P[i], P[(i + 1) % m]
        if sgn * ((a_[0] - ctr[0]) * (b_[1] - ctr[1]) - (a_[1] - ctr[1]) * (b_[0] - ctr[0])) < -1e-6:
            fan = False; break
    if fan:
        PP = np.vstack([ctr[None, :], P])
        cen_c = np.mean(np.array([a['rowc'][2] for a in arms], np.float64), axis=0)         # the middle of the pad has the colour of the roads' centre lines (edge dirt only at the rim)
        CC = np.vstack([cen_c[None, :], np.array(ring_c)]).astype(np.uint8)
        tris = [(0, 1 + i, 1 + (i + 1) % m) for i in range(m)]
    else:
        PAD_KIND['v4 ear clipped'] += 1
        tris = [tuple(int(v) for v in t) for t in ear_clip(P[:, :2])]
        if not tris:
            return 0
        PP = P
        CC = np.array(ring_c).astype(np.uint8)
    UV = PP[:, :2] - c0[None, :]
    N = np.tile([0.0, 0.0, 1.0], (len(PP), 1))
    key = Cells.key(c0[0], c0[1])
    cells.add(key, PP, N, UV, CC, np.array(_tri_up(PP, tris)), PAD_SLOT[0])
    ntri = len(tris)
    for i in range(m):                                                   # skirts on every edge that is not a seam with a road strip
        j = (i + 1) % m
        if ring_row[i] >= 0 and ring_row[i] == ring_row[j] and j == i + 1:
            continue
        ntri += _skirt_quad(cells, P[i], P[j], c0)
    return ntri


TIP_LEN_M = 12.0                 # a lane or track that ends in the open narrows and fades into the ground over this length (a clean half disc looked like a mistake)
TIP_ROWS = np.array([0.0, 0.18, 0.40, 0.66, 1.0])      # row distances (share of the length) ...
TIP_WIDTH = np.array([1.0, 0.86, 0.64, 0.38, 0.0])     # ... and the share of the road's width left there (0 = the point)


def add_tip(cells, st, atstart):
    """The end of a lane or track in the open (class 3 and below): the surface narrows to a point over TIP_LEN_M and settles on the ground (its edges turn to dirt, the wear and
    the gravel blend fade), like a worn track that peters out in a field. Rows follow the ground, starting from the height of the road's own end row."""
    V = st.V[0] if atstart else st.V[-1]
    t = st.t[0] if atstart else st.t[-1]
    out = -t if atstart else t
    n2 = np.array([-t[1], t[0]])
    nc = len(V)
    cols = np.unique(np.round(np.linspace(0, nc - 1, 5)).astype(int))
    if len(cols) < 5:
        return 0
    ctr = V[nc // 2].copy()
    half = st.half
    lat = np.array([float(np.dot(V[c][:2] - ctr[:2], n2)) for c in cols])             # lateral offsets of the end row's columns
    s_rows = TIP_ROWS * TIP_LEN_M
    rows = np.zeros((len(s_rows), len(cols), 3))
    for k, sr in enumerate(s_rows):
        for j in range(len(cols)):
            q = ctr[:2] + out * sr + n2 * (lat[j] * TIP_WIDTH[k])
            rows[k, j, 0], rows[k, j, 1] = q[0], q[1]
    gz = GROUND.at_many(rows[..., 0].reshape(-1), rows[..., 1].reshape(-1)).reshape(rows.shape[:2]) if GROUND is not None else np.tile(ctr[2], rows.shape[:2])
    g0 = np.array([float(GROUND.at(V[c][0], V[c][1])) if GROUND is not None else ctr[2] for c in cols])
    delta = np.array([V[c][2] for c in cols]) - g0                                        # how far the end row stands above the ground
    for k, sr in enumerate(s_rows):
        fade = float(smoothstep(0.0, 6.0, sr))
        rows[k, :, 2] = gz[k] + 0.03 + delta * (1.0 - fade)
    rows[0, :, 2] = np.array([V[c][2] for c in cols])                                    # the first row IS the road's end row
    nr = len(s_rows); ncl = len(cols)
    P = rows.reshape(-1, 3)
    N = np.tile([0.0, 0.0, 1.0], (len(P), 1))
    UV = np.zeros((nr, ncl, 2))
    UV[..., 0] = (lat[None, :] * TIP_WIDTH[:, None] + half)
    s_end = float(st.s[0] if atstart else st.s[-1]); sgn = -1.0 if atstart else 1.0
    UV[..., 1] = (s_end + sgn * s_rows)[:, None]
    UV = UV.reshape(-1, 2)
    base = np.array([st.C[0 if atstart else -1, c] for c in cols], np.float64)            # colours of the end row
    C = np.zeros((nr, ncl, 4))
    for k in range(nr):
        f = TIP_ROWS[k]
        C[k] = base
        C[k, :, 0] = base[:, 0] * (1.0 - f)                                              # wear fades
        C[k, :, 1] = np.minimum(255.0, base[:, 1] + (255.0 - base[:, 1]) * min(1.0, 1.4 * f))   # edge dirt grows
        C[k, :, 2] = np.minimum(255.0, base[:, 2] + (255.0 - base[:, 2]) * f)            # gravel / dirt blend grows
        C[k, :, 3] = 255.0
    C = C.reshape(-1, 4).astype(np.uint8)
    tris = []
    for k in range(nr - 1):
        for j in range(ncl - 1):
            a, b, c, d = k * ncl + j, k * ncl + j + 1, (k + 1) * ncl + j, (k + 1) * ncl + j + 1
            tris.append((a, b, d)); tris.append((a, d, c))
    key = Cells.key(ctr[0] + out[0] * 0.5 * TIP_LEN_M, ctr[1] + out[1] * 0.5 * TIP_LEN_M)
    cells.add(key, P, N, UV, C, np.array(_tri_up(P, tris)), st.slot)
    return len(tris)


def add_cap(cells, st, atstart):
    """A road that simply stops looks unfinished: round the free end off with a half disc (a turning bulb) in the road's own
    material, edge dirt growing towards the rim, skirts around the rim."""
    V = st.V[0] if atstart else st.V[-1]
    t = st.t[0] if atstart else st.t[-1]
    out = -t if atstart else t
    n2 = np.array([-t[1], t[0]])
    nc = len(V)
    ctr = V[nc // 2].copy()
    half = st.half
    rim = []
    arc = np.linspace(0.0, math.pi, 13)
    ze = 0.5 * (V[0, 2] + V[-1, 2])
    for phi in arc:
        d = math.cos(phi) * n2 + math.sin(phi) * out
        rim.append([ctr[0] + half * d[0], ctr[1] + half * d[1], ze])
    rim = np.array(rim)
    P = np.vstack([ctr[None, :], rim])
    m = len(P)
    tris = []
    for i in range(1, m - 1):
        a, b, c = P[0], P[i], P[i + 1]
        if (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]) > 0: tris.append((0, i, i + 1))
        else: tris.append((0, i + 1, i))
    N = np.tile([0.0, 0.0, 1.0], (m, 1))
    s_end = float(st.s[0] if atstart else st.s[-1])
    sgn = -1.0 if atstart else 1.0
    UV = np.zeros((m, 2))
    UV[:, 0] = (P[:, 0] - ctr[0]) * n2[0] + (P[:, 1] - ctr[1]) * n2[1] + half
    UV[:, 1] = s_end + sgn * ((P[:, 0] - ctr[0]) * out[0] + (P[:, 1] - ctr[1]) * out[1]) * (1.0 if not atstart else 1.0)
    C = np.zeros((m, 4), np.uint8)
    cend = st.C[0 if atstart else -1, nc // 2]
    C[:] = cend; C[1:, 1] = 255; C[0, 1] = cend[1]
    key = Cells.key(ctr[0], ctr[1])
    cells.add(key, P, N, UV, C, np.array(tris), st.slot)
    ntri = len(tris)
    for i in range(len(rim) - 1):                                    # skirt around the rim
        a, b = rim[i], rim[i + 1]
        e = (b - a)[:2]
        Ln = math.hypot(*e)
        if Ln < 0.02: continue
        mid = 0.5 * (a[:2] + b[:2])
        o = mid - ctr[:2]; o = o / max(math.hypot(*o), 1e-9)
        SP = np.array([a, b, a - [0, 0, SKIRT_M], b - [0, 0, SKIRT_M]])
        SN = np.zeros((4, 3)); SN[:, :2] = o
        SUV = np.array([[0, 0], [0, Ln], [SKIRT_M, 0], [SKIRT_M, Ln]])
        SC = np.zeros((4, 4), np.uint8); SC[:, 3] = 255; SC[:, 1] = 255; SC[:, 2] = 255; SC[:, 0] = 100
        tt = np.array([[0, 1, 3], [0, 3, 2]])
        if np.dot(np.cross(SP[1] - SP[0], SP[3] - SP[0])[:2], o) < 0: tt = tt[:, [0, 2, 1]]
        cells.add(Cells.key(mid[0], mid[1]), SP, SN, SUV, SC, tt, 'SKIRT')
        ntri += 2
    return ntri


# ------------------------------------------------------------------------------------------------ bridges and tunnels
PIER_SPACING_M = 14.0
RAIL_H = 0.95
RAIL_T = 0.28
TUNNEL_WALL_H = 2.0          # straight wall height before the arch starts (m)
TUNNEL_ARCH_H = 3.4          # rise of the arch (m): clear height 5.4 m
TUNNEL_LINING_M = 0.7
PORTAL_SIDE_M = 3.2          # the headwall reaches this far beside the arch
PORTAL_TOP_M = 3.0           # ... and this far above its crown
STRUCT_COLOUR = (110, 40, 0, 255)


class Ground:
    """Carved terrain height (what the landscape in the editor is built from)."""
    def __init__(self):
        self.z = np.load(os.path.join(GEN, 'kumaon_carved_z.npy'), mmap_mode='r')

    def at(self, x, y):
        q = ms.LS_QUAD_M
        fi = np.clip((x - ms.LS_CORNER) / q, 0, ms.LS_SIZE - 1.001); fj = np.clip((y - ms.LS_CORNER) / q, 0, ms.LS_SIZE - 1.001)
        i = int(fi); j = int(fj); a = fi - i; b = fj - j
        z = self.z
        return float((z[j, i] * (1 - a) + z[j, i + 1] * a) * (1 - b) + (z[j + 1, i] * (1 - a) + z[j + 1, i + 1] * a) * b)

    def at_many(self, x, y):
        q = ms.LS_QUAD_M
        fi = np.clip((np.asarray(x) - ms.LS_CORNER) / q, 0, ms.LS_SIZE - 1.001); fj = np.clip((np.asarray(y) - ms.LS_CORNER) / q, 0, ms.LS_SIZE - 1.001)
        i = fi.astype(np.int64); j = fj.astype(np.int64); a = fi - i; b = fj - j
        z = self.z
        return (z[j, i] * (1 - a) + z[j, i + 1] * a) * (1 - b) + (z[j + 1, i] * (1 - a) + z[j + 1, i + 1] * a) * b


def _oriented(cells, key, rows, slot, colour, toward):
    """Mesh of quads between neighbouring `rows` ((n, 3) arrays, same n) and neighbouring points; every triangle is wound so its geometric
    normal points where toward(centroid) points (the importer flips all windings once more). Normals follow the faces."""
    R = len(rows); n = len(rows[0])
    P = np.vstack(rows)
    UV = np.zeros((len(P), 2)); UV[:, 0] = np.tile(np.arange(n) * 1.0, R); UV[:, 1] = np.repeat(np.arange(R) * 2.0, n)
    C = np.tile(np.array(colour, np.uint8), (len(P), 1))
    tris = []
    for r_ in range(R - 1):
        for j in range(n - 1):
            a = r_ * n + j; b = (r_ + 1) * n + j
            for t in ((a, b, b + 1), (a, b + 1, a + 1)):
                nn = np.cross(P[t[1]] - P[t[0]], P[t[2]] - P[t[0]])
                if float(np.dot(nn, nn)) < 1e-12: continue
                want = toward((P[t[0]] + P[t[1]] + P[t[2]]) / 3.0)
                tris.append(t if float(np.dot(nn, want)) >= 0 else (t[0], t[2], t[1]))
    if not tris: return 0
    Nn = np.zeros((len(P), 3))
    for t in tris:
        nn = np.cross(P[t[1]] - P[t[0]], P[t[2]] - P[t[0]])
        for v in t: Nn[v] += nn
    L = np.linalg.norm(Nn, axis=1, keepdims=True)
    Nn = np.where(L > 1e-9, Nn / np.maximum(L, 1e-9), np.array([0.0, 0.0, 1.0]))
    cells.add(key, P, Nn, UV, C, np.array(tris), slot)
    return len(tris)


PIER_BLOCK = [None]            # hash of the road centre lines: a bridge pier is never built on another road (a deck over a hairpin leg)


def _build_pier_block(strips):
    h = collections.defaultdict(list)
    for st in strips:
        if st.road.get('tunnel'):
            continue
        t = np.arange(0.0, float(st.s[-1]) + 1e-6, 3.0)
        xs = np.interp(t, st.s, st.p[:, 0]); ys = np.interp(t, st.s, st.p[:, 1])
        for x, y in zip(xs, ys):
            h[(int(x // 24.0), int(y // 24.0))].append((id(st), float(x), float(y), float(st.half)))
    return h


def _pier_blocked(st, x, y, margin=2.4):
    h = PIER_BLOCK[0]
    if h is None:
        return False
    gi, gj = int(x // 24.0), int(y // 24.0)
    for di in (-1, 0, 1):
        for dj in (-1, 0, 1):
            for sid, sx, sy, hf in h.get((gi + di, gj + dj), ()):
                if sid != id(st) and math.hypot(sx - x, sy - y) < hf + margin:
                    return True
    return False


def add_bridge(cells, st, ground):
    """Bridge deck structure: an underside (the slab seen from below), parapet rails along both edges, piers where the deck stands more
    than 2.5 m above the ground, abutment walls under both ends."""
    V = st.V; n = len(V)
    if n < 2: return 0
    nc = V.shape[1]
    ntri = 0
    key = Cells.key(*st.p[n // 2, :2])
    fas = st.skirt
    cl = st.p
    def nearest_c(pt):
        k = int(np.argmin(np.hypot(cl[:, 0] - pt[0], cl[:, 1] - pt[1])))
        return cl[k]
    up = np.array([0.0, 0.0, 1.0]); down = np.array([0.0, 0.0, -1.0])
    def outward(pt):
        c = nearest_c(pt); return np.array([pt[0] - c[0], pt[1] - c[1], 0.0])
    def inward(pt):
        c = nearest_c(pt); return np.array([c[0] - pt[0], c[1] - pt[1], 0.0])
    # --- underside: left edge bottom -> centre -> right edge bottom, facing down
    rows = [np.array([V[i, 0] - [0, 0, fas], V[i, nc // 2] - [0, 0, fas], V[i, nc - 1] - [0, 0, fas]]) for i in range(n)]
    ntri += _oriented(cells, key, rows, 'STRUCT', STRUCT_COLOUR, lambda pt: down)
    # --- parapet rails on both sides: inner face, top, outer face
    for col in (0, nc - 1):
        inner_rows, top_rows, outer_rows = [], [], []
        for i in range(n):
            e = V[i, col]; c = V[i, nc // 2]
            lat = e[:2] - c[:2]; u = lat / max(float(np.hypot(*lat)), 1e-9)
            inset = 0.10
            a = np.array([e[0] - u[0] * (RAIL_T + inset), e[1] - u[1] * (RAIL_T + inset), e[2]])
            b = np.array([a[0], a[1], e[2] + RAIL_H])
            c2 = np.array([e[0] - u[0] * inset, e[1] - u[1] * inset, e[2] + RAIL_H])
            d = np.array([c2[0], c2[1], e[2]])
            inner_rows.append(np.array([a, b])); top_rows.append(np.array([b, c2])); outer_rows.append(np.array([c2, d]))
        ntri += _oriented(cells, key, inner_rows, 'STRUCT', (60, 30, 0, 255), inward)
        ntri += _oriented(cells, key, top_rows, 'STRUCT', (60, 20, 0, 255), lambda pt: up)
        ntri += _oriented(cells, key, outer_rows, 'STRUCT', (60, 30, 0, 255), outward)
    # --- piers and abutments
    s = st.s; L = float(s[-1])
    def box(cx, cy, z_top, z_bot, half_a, half_l, tdir, ldir, colour_=STRUCT_COLOUR):
        pts = []
        for sa, sl in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
            pts.append((cx + tdir[0] * sa * half_a + ldir[0] * sl * half_l, cy + tdir[1] * sa * half_a + ldir[1] * sl * half_l))
        pts.append(pts[0])
        rows_ = [np.array([[x, y, z_bot] for x, y in pts]), np.array([[x, y, z_top] for x, y in pts])]
        return _oriented(cells, key, rows_, 'STRUCT', colour_, lambda pt: np.array([pt[0] - cx, pt[1] - cy, 0.0]))
    def at_s(sv):
        i = int(np.clip(np.searchsorted(s, sv), 1, n - 1))
        t = (sv - s[i - 1]) / max(s[i] - s[i - 1], 1e-9)
        P = st.p[i - 1] + (st.p[i] - st.p[i - 1]) * t
        tt = st.t[i - 1] * (1 - t) + st.t[i] * t; tt = tt / max(float(np.hypot(*tt)), 1e-9)
        return P, tt
    width = float(np.hypot(*(V[0, nc - 1, :2] - V[0, 0, :2])))
    for sv in np.arange(PIER_SPACING_M, L - 4.0, PIER_SPACING_M):
        P, tt = at_s(float(sv))
        zg = ground.at(P[0], P[1])
        zb = P[2] - fas
        if zb - zg < 2.5: continue
        if _pier_blocked(st, P[0], P[1]): continue                                               # a road runs under the deck here
        ln = np.array([-tt[1], tt[0]])
        ntri += box(P[0], P[1], zb - 0.6, zg - 0.4, 0.7, min(width * 0.35, 2.2), tt, ln)                   # the column
        ntri += box(P[0], P[1], zb, zb - 0.6, 0.9, width * 0.5 + 0.2, tt, ln, (130, 40, 0, 255))           # the cap beam under the deck
    for sv, sign in ((0.0, 1.0), (L, -1.0)):
        P, tt = at_s(sv)
        zg = ground.at(P[0], P[1])
        zb = P[2] - fas
        ln = np.array([-tt[1], tt[0]])
        ntri += box(P[0] + tt[0] * sign * 0.7, P[1] + tt[1] * sign * 0.7, zb, min(zg, zb - 0.8) - 0.5, 0.7, width * 0.5 + 0.3, tt, ln, (120, 40, 0, 255))
    return ntri


def add_tunnel(cells, st):
    """Tunnel tube: a lined arch around the carriageway (walls + arch, inside faces), and a portal ring at each end."""
    V = st.V; n = len(V)
    if n < 2: return 0
    nc = V.shape[1]
    W = st.half + 0.5                                        # half width of the tube
    ntri = 0
    arch = np.linspace(math.pi, 0.0, 13)
    def ring(i, grow=0.0):
        c = V[i, nc // 2]; l = V[i, nc - 1, :2] - V[i, 0, :2]
        l = l / max(float(np.hypot(*l)), 1e-9)
        pts = [(-(W + grow), 0.0), (-(W + grow), TUNNEL_WALL_H)]
        for a in arch[1:-1]: pts.append((math.cos(a) * (W + grow), TUNNEL_WALL_H + math.sin(a) * (TUNNEL_ARCH_H + grow)))
        pts += [((W + grow), TUNNEL_WALL_H), ((W + grow), 0.0)]
        return np.array([[c[0] + l[0] * u, c[1] + l[1] * u, c[2] - 0.05 + h] for u, h in pts])
    rows = [ring(i) for i in range(n)]
    key = Cells.key(*st.p[n // 2, :2])
    cl = st.p
    def toward_axis(pt):
        k = int(np.argmin(np.hypot(cl[:, 0] - pt[0], cl[:, 1] - pt[1])))
        c = cl[k]
        return np.array([c[0] - pt[0], c[1] - pt[1], c[2] + 2.2 - pt[2]])
    ntri += _oriented(cells, key, rows, 'STRUCT', (70, 60, 0, 255), toward_axis)
    def headwall(i):
        """Outline of the portal headwall: every point of the arch ring pushed out along its ray from the arch centre to a rectangle around the portal
        (PORTAL_SIDE_M beside the arch, PORTAL_TOP_M above it), same number of points as the ring so the two can be joined as a quad strip."""
        c = V[i, nc // 2]; l = V[i, nc - 1, :2] - V[i, 0, :2]
        l = l / max(float(np.hypot(*l)), 1e-9)
        Wo = W + PORTAL_SIDE_M; Ho = TUNNEL_WALL_H + TUNNEL_ARCH_H + PORTAL_TOP_M; Hb = -0.9
        pts = [(-(W), 0.0), (-(W), TUNNEL_WALL_H)]
        for a in arch[1:-1]: pts.append((math.cos(a) * W, TUNNEL_WALL_H + math.sin(a) * TUNNEL_ARCH_H))
        pts += [(W, TUNNEL_WALL_H), (W, 0.0)]
        out_pts = []
        for u, h in pts:
            du, dh = u, h - TUNNEL_WALL_H
            if abs(du) < 1e-6 and abs(dh) < 1e-6: out_pts.append((u, h)); continue
            ts = []
            if du > 1e-9: ts.append(Wo / du)
            if du < -1e-9: ts.append(-Wo / du)
            if dh > 1e-9: ts.append((Ho - TUNNEL_WALL_H) / dh)
            if dh < -1e-9: ts.append((Hb - TUNNEL_WALL_H) / dh)
            t_ = min(ts)
            out_pts.append((du * t_, TUNNEL_WALL_H + dh * t_))
        return np.array([[c[0] + l[0] * u, c[1] + l[1] * u, c[2] - 0.05 + h] for u, h in out_pts])
    for idx, sign in ((0, -1.0), (n - 1, 1.0)):                 # the portal: a headwall around the arch (the lining's end face and the cut face behind it), looking out of the tunnel
        t = st.t[idx]
        want = np.array([t[0] * sign, t[1] * sign, 0.0])
        ntri += _oriented(cells, key, [ring(idx), headwall(idx)], 'STRUCT', (140, 40, 0, 255), lambda pt, w=want: w)
    return ntri


# ------------------------------------------------------------------------------------------------ output
def write_cell(out_dir, k, c):
    P = np.concatenate(c['P']); N = np.concatenate(c['N']); UV = np.concatenate(c['UV']); C = np.concatenate(c['C'])
    ox = ms.LS_CORNER + k[0] * CELL_M
    oy = ms.LS_CORNER + k[1] * CELL_M
    Pl = np.empty((len(P), 3), np.float32)
    Pl[:, 0] = (P[:, 0] - ox) * 100.0; Pl[:, 1] = (P[:, 1] - oy) * 100.0; Pl[:, 2] = P[:, 2] * 100.0
    sections = sorted(c['T'].keys())
    idx = [np.concatenate(c['T'][s]).reshape(-1).astype(np.uint32) for s in sections]
    path = os.path.join(out_dir, 'RoadCell_%d_%d.hrc' % k)
    with open(path, 'wb') as f:
        f.write(struct.pack('<4sIII', b'HRC1', len(P), len(sections), 0))
        for s, ii in zip(sections, idx):
            f.write(struct.pack('<II', s, len(ii) // 3))
        f.write(Pl.tobytes()); f.write(N.astype(np.float32).tobytes()); f.write(UV.astype(np.float32).tobytes()); f.write(C.tobytes())
        for ii in idx:
            f.write(ii.tobytes())
    ntri = sum(len(i) // 3 for i in idx)
    lo = Pl.min(axis=0); hi = Pl.max(axis=0)
    return dict(id='%d_%d' % k, cx=k[0], cy=k[1], origin_m=[ox, oy], file=os.path.basename(path), verts=int(len(P)), tris=int(ntri),
                sections=[MAT_SLOTS[s] for s in sections], bounds_cm=[lo.tolist(), hi.tolist()])


EXTRA_MAX_M = 24.0          # the most a road is cut back from its pad so that the mouths of neighbouring arms do not overlap


def mouth_trims(roads, junctions):
    """How far (m) every pad arm must be cut back from the pad so that its mouth does not overlap the mouth of the neighbouring arm. Two arms that leave the
    centre phi apart, with half widths hA and hB, have mouths (the end rows, square to the roads) that cross unless the rows lie at least
    (hA + hB) / 2 / tan(phi / 2) from the centre. Where they cross the outline of the pad folds over itself (the spikes, notches and wedge slabs of the first
    pads); cut back, the same junction is a clean star. A pad that is built as a through ribbon with side mouths (add_pad_v4) needs something else: the side rows
    must clear the through road's edge and the ribbon must be long enough for the mouths; between a through arm and a side arm the neighbour rule is dropped (it cut
    the oblique side roads back 12 m and left a slab).
    Returns {(road uid, 0 start / 1 end): metres}."""
    by_uid = {r.get('uid'): r for r in roads if r.get('uid') is not None}
    out = {}
    for j in junctions:
        c0 = np.array([j['x'], j['y']])
        arms = []
        for u, sd in j.get('arms', []):
            r = by_uid.get(u)
            if r is None or len(r['pts']) < 2:
                continue
            p = r['pts']; E = np.array(p[0][:2] if sd == 0 else p[-1][:2])
            v = E - c0; dist = float(np.hypot(*v))
            if dist > PAD_MAX_ARM_M:
                continue
            arms.append((math.atan2(v[1], v[0]), CLASSES[r['cls']]['shoulder'] + r['width'] * 0.5, dist, u, sd, r['cls']))
        if len(arms) < 2:
            continue
        arms.sort()
        n = len(arms); need = [0.0] * n
        angs = [a[0] for a in arms]
        pair = _pair_index(angs, [a[5] for a in arms]) if (USE_THROUGH and 3 <= n <= 5) else None
        tl = _through_line(angs, pair) if pair is not None else None
        sc = _side_angles(angs, pair, tl) if tl is not None else {}
        thru = bool(sc) and all(v[0] >= THROUGH_MIN_SIN for v in sc.values())
        for k in range(n):
            if thru and (k in pair or (k + 1) % n in pair):
                continue
            A = arms[k]; B = arms[(k + 1) % n]
            phi = (B[0] - A[0]) % (2.0 * math.pi)
            if phi < math.radians(175.0):
                dn = 0.5 * (A[1] + B[1]) / max(math.tan(0.5 * phi), 0.05)
                need[k] = max(need[k], dn); need[(k + 1) % n] = max(need[(k + 1) % n], dn)
        if thru:
            h_thr = max(arms[pair[0]][1], arms[pair[1]][1])
            need_thr = 0.0
            for k, S in enumerate(arms):
                if k in pair: continue
                sin_phi, cos_phi = sc[k]
                need[k] = max(need[k], (h_thr + 0.4 + S[1] * cos_phi) / sin_phi)                       # the nearest corner of its row clears the through road's edge
                need_thr = max(need_thr, (h_thr + 0.4) * cos_phi / sin_phi + S[1] / sin_phi + PATCH_FLARE_M + 0.6)   # the ribbon is long enough for the mouth (offset along the line included) and the kerb returns
            need[pair[0]] = max(need[pair[0]], need_thr); need[pair[1]] = max(need[pair[1]], need_thr)
        for k, A in enumerate(arms):
            extra = need[k] - A[2]
            if extra > 0.3:
                out[(A[3], A[4])] = min(extra, EXTRA_MAX_M)
    return out


def trim_road(r, cut_start, cut_end):
    """Copy of road r with cut_start / cut_end metres taken off its ends (never more than 40 % of its length from one end)."""
    p = np.asarray(r['pts'], np.float64)
    s = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(p[:, :2], axis=0).T))]); L = float(s[-1])
    cs = min(cut_start, 0.4 * L); ce = min(cut_end, 0.4 * L)
    if cs + ce < 0.3 or L - cs - ce < 3.0:
        return r
    a, b = cs, L - ce
    keep = [i for i in range(len(p)) if a + 1e-6 < s[i] < b - 1e-6]
    new = [[float(np.interp(a, s, p[:, k])) for k in range(p.shape[1])]] + [list(map(float, p[i])) for i in keep] + [[float(np.interp(b, s, p[:, k])) for k in range(p.shape[1])]]
    r2 = dict(r); r2['pts'] = [[round(v, 2) for v in q] for q in new]
    r2['_trim'] = (cs, ce)                                  # what was cut at the start / end: the arm's reach grows by it
    return r2


def main():
    t0 = time.time()
    out_dir = os.path.join(GEN, 'roads_cells')
    if '--out' in sys.argv:
        out_dir = os.path.abspath(sys.argv[sys.argv.index('--out') + 1])
    limit = int(sys.argv[sys.argv.index('--roads') + 1]) if '--roads' in sys.argv else None
    use_condition = '--no-condition' not in sys.argv
    data = json.load(open(os.environ.get('HTS_ROADS') or os.path.join(GEN, 'kumaon_roads.json')))
    if '--window' in sys.argv:                                          # test run: only the roads and pads that touch a square (X Y HALF_M), a few seconds instead of minutes
        wk = sys.argv.index('--window'); wx, wy, wh = [float(v) for v in sys.argv[wk + 1:wk + 4]]
        def _touch(r):
            pp = np.asarray(r['pts'])[:, :2]
            return bool(((np.abs(pp[:, 0] - wx) <= wh) & (np.abs(pp[:, 1] - wy) <= wh)).any())
        data['roads'] = [r for r in data['roads'] if _touch(r)]
        data['junctions'] = [j for j in data.get('junctions', []) if abs(j['x'] - wx) <= wh + 40.0 and abs(j['y'] - wy) <= wh + 40.0]
        print('window %.0f %.0f +- %.0f m: %d roads, %d pads' % (wx, wy, wh, len(data['roads']), len(data['junctions'])))
    roads = data['roads'][:limit] if limit else data['roads']
    global PAD_JOBS
    ROADS_FULL.update({r['uid']: r for r in roads if r.get('uid') is not None})
    if os.environ.get('HTS_PADJOBS'):
        PAD_JOBS = []
    if os.environ.get('HTS_PADGS'):
        for k_, v_ in json.load(open(os.environ['HTS_PADGS'])).items():
            if 'x' in v_:
                PAD_GS[(round(v_['x'], 1), round(v_['y'], 1))] = v_
        print('pad outlines from Geometry Script: %d' % len(PAD_GS))
    global GROUND
    GROUND = Ground()
    os.makedirs(out_dir, exist_ok=True)
    for f in os.listdir(out_dir):
        if f.endswith('.hrc'):
            os.remove(os.path.join(out_dir, f))
    cells = Cells()
    strips = []
    tri = collections.Counter(); km = collections.Counter(); poor = collections.Counter(); poor_cols = collections.Counter()
    trims = mouth_trims(roads, data.get('junctions', []))
    print('arms cut back so that the mouths at a junction do not overlap: %d (%.0f m together)' % (len(trims), sum(trims.values())))
    for i, r in enumerate(roads):
        if len(r['pts']) < 2:
            continue
        if trims and r.get('uid') is not None and ((r['uid'], 0) in trims or (r['uid'], 1) in trims):
            r = trim_road(r, trims.get((r['uid'], 0), 0.0), trims.get((r['uid'], 1), 0.0))
        strips.append(Strip(r, i, use_condition))
    G = 32.0                                                          # hash grid over the road ends (a pad finds its ends in 9 cells)
    egrid = collections.defaultdict(list)
    for st in strips:
        for atstart, p in ((True, st.p[0]), (False, st.p[-1])):
            egrid[(int(p[0] // G), int(p[1] // G))].append((st, atstart, p))
    # joints: exactly two road ends meet (no pad): both take the same cross-section direction
    joints = 0; corners = []; zpins = 0
    for st in strips:
        for atstart, p in ((True, st.p[0]), (False, st.p[-1])):
            gi, gj = int(p[0] // G), int(p[1] // G)
            other = [(o, a2) for di in (-1, 0, 1) for dj in (-1, 0, 1) for o, a2, q in egrid.get((gi + di, gj + dj), ())
                     if o is not st and math.hypot(p[0] - q[0], p[1] - q[1]) <= 1.5]
            if len(other) != 1 or id(st) > id(other[0][0]):
                continue
            o, a2 = other[0]
            into_a = -st.t[0] if atstart else st.t[-1]               # direction pointing from the road to the joint
            into_b = -o.t[0] if a2 else o.t[-1]
            T = into_a - into_b
            nT = float(np.hypot(*T))
            if nT < 0.5:                                              # a hairpin: the two roads turn back on each other
                corners.append((st, atstart, o, a2, p)); continue
            T = T / nT                                                # direction of travel from road A through the joint into road B
            if float(np.dot(T, into_a)) > 0.5:                        # a gentle bend: share the cross-section
                st.set_end_tangent(atstart, T if not atstart else -T)
                o.set_end_tangent(a2, -T if not a2 else T)
                za = float(st.p[0 if atstart else -1, 2]); zb = float(o.p[0 if a2 else -1, 2])
                if 0.02 < abs(za - zb) < 4.0 and not (st.bridge or o.bridge or st.road.get('tunnel') or o.road.get('tunnel')):      # ... and the height
                    zj = 0.5 * (za + zb); st.pin_z(atstart, zj); o.pin_z(a2, zj); zpins += 1
                joints += 1
            else:
                corners.append((st, atstart, o, a2, p))
    print('joints squared up: %d (%d with their heights brought together), corner joints for a pad: %d' % (joints, zpins, len(corners)))
    for st in strips:
        st.build()
        r = st.road
        nm = CLASSES[r['cls']]['name']
        tri[nm] += add_strip(cells, st)
        km[nm] += float(st.s[-1]) / 1000.0
        poor[nm] += st.poor_m / 1000.0
        poor_cols[st.V.shape[1]] += 1
    print('strips %d (%s columns): ' % (len(strips), dict(poor_cols)) + ', '.join('%s %.1f km (%.1f km poor) %d tris' % (k, km[k], poor[k], tri[k]) for k in km), '(%.0f s)' % (time.time() - t0))
    padtri = 0; pads = 0
    unbuilt = set()                                                   # (road uid, 0 start / 1 end) of the arms of pads that were not built: the road must close its own end
    by_uid = {st.road.get('uid'): st for st in strips if st.road.get('uid') is not None}
    for jn in data.get('junctions', []):
        gi, gj = int(jn['x'] // G), int(jn['y'] // G)
        rr = jn['r'] + 7.0
        if jn.get('arms'):
            near = [(by_uid[u], side == 0) for u, side in jn['arms'] if u in by_uid]      # the pad's own arms, however far from its centre they start
            have = {(id(st), a) for st, a in near}
            near += [(st, atstart) for di in (-1, 0, 1) for dj in (-1, 0, 1) for st, atstart, p in egrid.get((gi + di, gj + dj), ())
                     if math.hypot(p[0] - jn['x'], p[1] - jn['y']) <= jn['r'] + 1.0 and (id(st), atstart) not in have]   # plus any end that lies in the pad
        else:
            near = [(st, atstart) for di in (-1, 0, 1) for dj in (-1, 0, 1) for st, atstart, p in egrid.get((gi + di, gj + dj), ())
                    if math.hypot(p[0] - jn['x'], p[1] - jn['y']) <= rr]
        if len(near) < 2:
            continue
        t = 0
        PAD_SLOT[0] = pad_slot(near)
        if len(near) >= 2:
            try:
                _k0 = dict(PAD_KIND); _w0 = dict(THROUGH_WHY)
                t = add_pad_v4(cells, jn, near)
                _kd = [k for k in ('v4 ribbon', 'v4 through', 'v4 hull', 'v4 ear clipped') if PAD_KIND.get(k, 0) != _k0.get(k, 0)]
                PAD_LOG.append((_kd[0] if _kd else 'v4 fan', float(jn['x']), float(jn['y']), float(jn['r']), len(near), int(t), [k for k, v in THROUGH_WHY.items() if v != _w0.get(k, 0)]))
            except Exception as e:                                        # a pad that the polygon builder cannot make falls back to the older builders
                PAD_KIND['v4 error ' + type(e).__name__] += 1; t = 0
            if t > 0:
                PAD_KIND['v4'] += 1
            elif t == 0:
                t = add_pad_v3(cells, jn, near)
                if t: PAD_KIND['v3'] += 1
        if t == 0:
            t = add_pad(cells, jn, near)
        if t > 0:
            pads += 1; padtri += t
        else:
            for st_, at_ in near:
                unbuilt.add((st_.road.get('uid'), 0 if at_ else 1))
            if t < 0:
                PAD_KIND['no pad (arms out of reach)'] += 1
    print('junction pads %d of %d, %d tris, %s (%.0f s)' % (pads, len(data.get('junctions', [])), padtri, dict(PAD_KIND), time.time() - t0))
    print('through pads not built: %s' % dict(THROUGH_WHY))
    if PAD_JOBS is not None:
        json.dump(PAD_JOBS, open(os.environ['HTS_PADJOBS'], 'w'))
        print('pad jobs written: %d' % len(PAD_JOBS))
    if os.environ.get('HTS_PADLOG'): json.dump(PAD_LOG, open(os.environ['HTS_PADLOG'], 'w'))
    for st, atstart, o, a2, p in corners:                                 # a joint with a real corner in it: a small pad instead of a dog-ear
        jn = dict(x=float(p[0]), y=float(p[1]), z=float(p[2]), r=2.0)
        PAD_SLOT[0] = pad_slot([(st, atstart), (o, a2)])
        try:
            t = add_pad_v4(cells, jn, [(st, atstart), (o, a2)])
        except Exception:
            t = 0
        if t == 0:
            t = add_pad(cells, jn, [(st, atstart), (o, a2)])
        if t > 0:
            pads += 1; padtri += t; PAD_KIND['corner'] += 1
    ground = Ground()
    PIER_BLOCK[0] = _build_pier_block(strips)
    nb = nt = 0
    for st in strips:
        if st.road.get('tunnel'):
            if add_tunnel(cells, st): nt += 1
        elif st.road.get('bridge') and st.s[-1] > 1.0:
            if add_bridge(cells, st, ground): nb += 1
    print('structures built: %d bridges, %d tunnels' % (nb, nt))
    # free road ends (not at a pad, not touching another road) get a rounded turning bulb instead of stopping dead
    pgrid = collections.defaultdict(list)
    for jn in data.get('junctions', []):
        pgrid[(int(jn['x'] // G), int(jn['y'] // G))].append(jn)
    caps = captri = 0
    arm_ends = {(u, side): (jn['x'], jn['y'], float(jn['r'])) for jn in data.get('junctions', []) if len(jn.get('arms', [])) >= 2 for u, side in jn['arms']}      # (road uid, 0 start / 1 end) of every pad arm -> its pad centre and radius
    for st in strips:
        if st.s[-1] < 6.0 or st.bridge or st.road.get('tunnel'):
            continue
        for atstart in (True, False):
            p = st.p[0] if atstart else st.p[-1]
            gi, gj = int(p[0] // G), int(p[1] // G)
            ac = arm_ends.get((st.road.get('uid'), 0 if atstart else 1))
            if ac is not None and (st.road.get('uid'), 0 if atstart else 1) not in unbuilt and math.hypot(p[0] - ac[0], p[1] - ac[1]) <= min(PAD_MAX_ARM_M + EXTRA_MAX_M, ac[2] + 8.0 + (st.road.get('_trim') or (0.0, 0.0))[0 if atstart else 1]):    # an arm of a pad within its reach: the pad closes it
                continue
            if any(math.hypot(p[0] - jn['x'], p[1] - jn['y']) <= jn['r'] + 1.0 for di in (-1, 0, 1) for dj in (-1, 0, 1) for jn in pgrid.get((gi + di, gj + dj), ())):
                continue                                                                              # inside a pad
            if any(o is not st and math.hypot(p[0] - q[0], p[1] - q[1]) <= 1.5 for di in (-1, 0, 1) for dj in (-1, 0, 1) for o, a2, q in egrid.get((gi + di, gj + dj), ())):
                continue
            captri += (add_tip(cells, st, atstart) if st.cls >= 3 else add_cap(cells, st, atstart)); caps += 1
    print('free road ends rounded off: %d, %d tris (%.0f s)' % (caps, captri, time.time() - t0))
    if os.path.abspath(out_dir) == os.path.abspath(os.path.join(GEN, 'roads_cells')):          # a test run into another folder must not feed the next carve
        json.dump(RIBBON_OUT, open(os.path.join(GEN, 'pad_ribbons.json'), 'w'))
        print('ribbon pad centre lines written for the carve: %d' % len(RIBBON_OUT))
    manifest = dict(version=1, cell_m=CELL_M, corner_m=ms.LS_CORNER, slots=MAT_SLOTS, winding='geometric normal up (importer flips)', cells=[])
    total = 0
    for k, c in cells.d.items():
        rec = write_cell(out_dir, k, c)
        manifest['cells'].append(rec); total += rec['tris']
    manifest['cells'].sort(key=lambda r: (r['cx'], r['cy']))
    json.dump(manifest, open(os.path.join(out_dir, 'manifest.json'), 'w'), indent=0)
    size = sum(os.path.getsize(os.path.join(out_dir, f)) for f in os.listdir(out_dir) if f.endswith('.hrc'))
    tcs = [r['tris'] for r in manifest['cells']]
    print('%d cells, %d tris total (median %d, p95 %d, max %d per cell), %.1f MB of cell data, %.0f s' % (
        len(manifest['cells']), total, sorted(tcs)[len(tcs) // 2] if tcs else 0, sorted(tcs)[int(0.95 * (len(tcs) - 1))] if tcs else 0, max(tcs) if tcs else 0, size / 1e6, time.time() - t0))


if __name__ == '__main__':
    main()
