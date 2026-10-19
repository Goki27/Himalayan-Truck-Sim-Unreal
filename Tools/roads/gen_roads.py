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
        cond = Condition(L, cls, hw, seed)
        self.cond = cond
        poor = use_condition and float(np.max(cond.at(np.linspace(0.0, L, 64)))) > 0.30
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
        t = tangents(P)
        self.t = t
        n2 = np.stack([-t[:, 1], t[:, 0]], 1)
        self.hw, self.half = hw, half
        if poor:
            lat = np.array([-half, -hw, -0.8 * hw, -0.6 * hw, -0.4 * hw, -0.2 * hw, 0.0, 0.2 * hw, 0.4 * hw, 0.6 * hw, 0.8 * hw, hw, half])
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
        V = np.zeros((len(s), nc, 3))
        V[..., 0] = P[:, None, 0] + n2[:, None, 0] * lat[None, :]
        V[..., 1] = P[:, None, 1] + n2[:, None, 1] * lat[None, :]
        V[..., 2] = P[:, None, 2] + dz
        self.V = V
        ds = np.zeros_like(V); dl = np.zeros_like(V)
        ds[1:-1] = V[2:] - V[:-2]; ds[0] = V[1] - V[0]; ds[-1] = V[-1] - V[-2]
        dl[:, 1:-1] = V[:, 2:] - V[:, :-2]; dl[:, 0] = V[:, 1] - V[:, 0]; dl[:, -1] = V[:, -1] - V[:, -2]
        N = np.cross(ds, dl)
        flip = N[..., 2] < 0
        N[flip] *= -1
        self.N = N / np.maximum(np.linalg.norm(N, axis=-1, keepdims=True), 1e-9)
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
            bot = top - np.array([0.0, 0.0, SKIRT_M])
            n2 = np.stack([-st.t[i0:i1 + 1, 1], st.t[i0:i1 + 1, 0]], 1) * side
            Nn = np.zeros((m, 3)); Nn[:, :2] = n2
            SP = np.concatenate([top, bot]); SN = np.concatenate([Nn, Nn])
            SUV = np.zeros((2 * m, 2)); SUV[:m, 1] = st.s[i0:i1 + 1]; SUV[m:, 1] = st.s[i0:i1 + 1]; SUV[m:, 0] = SKIRT_M
            SC = np.zeros((2 * m, 4), np.uint8); SC[:, 3] = 255; SC[:, 1] = 255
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
    if n <= 6:
        build_ring(True)
        pts3 = np.array(ring)
        a_poly = abs(poly_area(pts3[:, :2]))
        if a_poly > 1.0 and is_simple(pts3[:, :2]):
            tris = ear_clip(pts3[:, :2])
            if tris:
                a_tri = sum(abs(poly_area(pts3[list(t), :2])) for t in tris)
                if abs(a_tri - a_poly) > 0.02 * a_poly:
                    tris = None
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
        st = Strip(r, i, use_condition)
        strips.append(st)
        nm = CLASSES[r['cls']]['name']
        tri[nm] += add_strip(cells, st)
        km[nm] += float(st.s[-1]) / 1000.0
        poor[nm] += st.poor_m / 1000.0
        poor_cols[st.V.shape[1]] += 1
    print('strips %d (%s columns): ' % (len(strips), dict(poor_cols)) + ', '.join('%s %.1f km (%.1f km poor) %d tris' % (k, km[k], poor[k], tri[k]) for k in km), '(%.0f s)' % (time.time() - t0))
    ends = []
    for st in strips:
        ends.append((st, True, st.p[0])); ends.append((st, False, st.p[-1]))
    padtri = 0; pads = 0
    for jn in data.get('junctions', []):
        near = [(st, atstart) for st, atstart, p in ends if math.hypot(p[0] - jn['x'], p[1] - jn['y']) <= jn['r'] + 7.0]
        if len(near) < 2:
            continue
        t = add_pad(cells, jn, near)
        if t:
            pads += 1; padtri += t
    print('junction pads %d of %d, %d tris (%.0f s)' % (pads, len(data.get('junctions', [])), padtri, time.time() - t0))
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
