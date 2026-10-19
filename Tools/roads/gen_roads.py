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
import collections, json, math, os, struct, sys, time
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', 'kumaon'))
import geo, mapspec as ms
from roadspec import CLASSES, CELL_M, SKIRT_M
from condition import Condition, smoothstep

GEN = os.path.join(geo.ROOT, 'Data', 'Generated')
MAT_SLOTS = ['NH', 'SH', 'MDR', 'ODR', 'VIL', 'TRK', 'JUNCTION', 'SKIRT']
SLOT_ID = {n: i for i, n in enumerate(MAT_SLOTS)}
TAPER_M = 6.0           # surface damage fades out over this distance at the road ends, so the ends meet the junction pads exactly
PAD_KIND = collections.Counter()
BRIDGE_FASCIA_M = 0.9   # a bridge deck's visible girder / slab edge under the carriageway (a road's apron is SKIRT_M)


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
    t = np.zeros((len(p), 2))
    t[1:-1] = p[2:, :2] - p[:-2, :2]
    t[0] = p[1, :2] - p[0, :2]
    t[-1] = p[-1, :2] - p[-2, :2]
    L = np.maximum(np.hypot(t[:, 0], t[:, 1]), 1e-9)
    return t / L[:, None]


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
        seed = (idx * 7919 + int(base[0, 0] * 13) + int(base[0, 1] * 17)) & 0xFFFFFFFF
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
            dz = dz + cond.displace(s, lat, half, hw) * taper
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
            bot = top - np.array([0.0, 0.0, st.skirt])
            n2 = np.stack([-st.t[i0:i1 + 1, 1], st.t[i0:i1 + 1, 0]], 1) * side
            Nn = np.zeros((m, 3)); Nn[:, :2] = n2
            SP = np.concatenate([top, bot]); SN = np.concatenate([Nn, Nn])
            SUV = np.zeros((2 * m, 2)); SUV[:m, 1] = st.s[i0:i1 + 1]; SUV[m:, 1] = st.s[i0:i1 + 1]; SUV[m:, 0] = st.skirt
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
        cells.add(key, P, N, UV, C, remap[sel], 'JUNCTION')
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
    SP = np.array([p0, p1, p0 - [0, 0, SKIRT_M], p1 - [0, 0, SKIRT_M]])
    SN = np.zeros((4, 3)); SN[:, :2] = o
    SUV = np.array([[0, 0], [0, Ln], [SKIRT_M, 0], [SKIRT_M, Ln]])
    SC = np.zeros((4, 4), np.uint8); SC[:, 3] = 255; SC[:, 1] = 255; SC[:, 2] = 255; SC[:, 0] = 100
    tt = np.array([[0, 1, 3], [0, 3, 2]])
    if np.dot(np.cross(SP[1] - SP[0], SP[3] - SP[0])[:2], o) < 0:
        tt = tt[:, [0, 2, 1]]
    cells.add(Cells.key(mid[0], mid[1]), SP, SN, SUV, SC, tt, 'SKIRT')
    return 2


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
        cells.add(Cells.key(ctr[0], ctr[1]), P, np.tile([0.0, 0.0, 1.0], (m, 1)), UV, Cc, np.array(_tri_up(P, tris)), 'JUNCTION')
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
        cells.add(Cells.key(X[0], X[1]), P, np.tile([0.0, 0.0, 1.0], (m, 1)), UV, Cc, np.array(_tri_up(P, tris)), 'JUNCTION')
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


def main():
    t0 = time.time()
    out_dir = os.path.join(GEN, 'roads_cells')
    if '--out' in sys.argv:
        out_dir = os.path.abspath(sys.argv[sys.argv.index('--out') + 1])
    limit = int(sys.argv[sys.argv.index('--roads') + 1]) if '--roads' in sys.argv else None
    use_condition = '--no-condition' not in sys.argv
    data = json.load(open(os.path.join(GEN, 'kumaon_roads.json')))
    roads = data['roads'][:limit] if limit else data['roads']
    os.makedirs(out_dir, exist_ok=True)
    for f in os.listdir(out_dir):
        if f.endswith('.hrc'):
            os.remove(os.path.join(out_dir, f))
    cells = Cells()
    strips = []
    tri = collections.Counter(); km = collections.Counter(); poor = collections.Counter(); poor_cols = collections.Counter()
    for i, r in enumerate(roads):
        if len(r['pts']) < 2:
            continue
        strips.append(Strip(r, i, use_condition))
    G = 32.0                                                          # hash grid over the road ends (a pad finds its ends in 9 cells)
    egrid = collections.defaultdict(list)
    for st in strips:
        for atstart, p in ((True, st.p[0]), (False, st.p[-1])):
            egrid[(int(p[0] // G), int(p[1] // G))].append((st, atstart, p))
    # joints: exactly two road ends meet (no pad): both take the same cross-section direction
    joints = 0; corners = []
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
                joints += 1
            else:
                corners.append((st, atstart, o, a2, p))
    print('joints squared up: %d, corner joints for a pad: %d' % (joints, len(corners)))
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
        t = add_pad_v2(cells, jn, near) if len(near) >= 3 else 0
        if t:
            PAD_KIND['v2'] += 1
        else:
            t = add_pad(cells, jn, near)
        if t:
            pads += 1; padtri += t
    print('junction pads %d of %d, %d tris, %s (%.0f s)' % (pads, len(data.get('junctions', [])), padtri, dict(PAD_KIND), time.time() - t0))
    for st, atstart, o, a2, p in corners:                                 # a joint with a real corner in it: a small pad instead of a dog-ear
        jn = dict(x=float(p[0]), y=float(p[1]), z=float(p[2]), r=2.0)
        t = add_pad(cells, jn, [(st, atstart), (o, a2)])
        if t:
            pads += 1; padtri += t; PAD_KIND['corner'] += 1
    # free road ends (not at a pad, not touching another road) get a rounded turning bulb instead of stopping dead
    pgrid = collections.defaultdict(list)
    for jn in data.get('junctions', []):
        pgrid[(int(jn['x'] // G), int(jn['y'] // G))].append(jn)
    caps = captri = 0
    for st in strips:
        if st.s[-1] < 25.0 or st.bridge:
            continue
        for atstart in (True, False):
            p = st.p[0] if atstart else st.p[-1]
            gi, gj = int(p[0] // G), int(p[1] // G)
            if any(math.hypot(p[0] - jn['x'], p[1] - jn['y']) <= jn['r'] + 7.0 for di in (-1, 0, 1) for dj in (-1, 0, 1) for jn in pgrid.get((gi + di, gj + dj), ())):
                continue
            if any(o is not st and math.hypot(p[0] - q[0], p[1] - q[1]) <= 1.5 for di in (-1, 0, 1) for dj in (-1, 0, 1) for o, a2, q in egrid.get((gi + di, gj + dj), ())):
                continue
            captri += add_cap(cells, st, atstart); caps += 1
    print('free road ends rounded off: %d, %d tris (%.0f s)' % (caps, captri, time.time() - t0))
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
