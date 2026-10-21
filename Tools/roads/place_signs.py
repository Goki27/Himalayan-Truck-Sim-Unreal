"""HtsRoads road signs: where the Indian direction boards, town entry boards and route shields stand (offline, numpy only).

Reads   the prepared road network (junctions + roads, scratch/dev_out/net_prepared_r18.json), the road refs (Data/Generated/kumaon_roads.json, by uid),
        the places (Data/Generated/kumaon_places.json) and the carved ground (scratch/dev_out/carved_r18.r16, 16 bit, 8129 x 8129, 2 m).
Writes  Data/Generated/kumaon_signs.json            list of {mesh, x, y, z, yaw_deg, lines, ...}
        Data/Generated/kumaon_signs_instances.json  {mesh: [[x, y, z, yaw], ...]}  (the format HtsMapBuildLibrary.SpawnInstancedFromJson reads)
        <scratch>/signs_spec.json                   one record per distinct mesh (text, board size) for the Blender generator Tools/blender/make_road_signs.py
All distances are game metres (x east, y south, z up). Boards show REAL km = game metres * 19 / 1000 * K (K = --km-scale, default 1: the odometer rule).

Rules (producer, 2026-10-20): India drives on the LEFT, so every board stands on the LEFT verge in the direction of travel, faces the approaching traffic,
80-150 m before a junction (direction board), at the town limits (entry board) or 45-100 m after a junction (route shield); never on a bridge or in a
tunnel, never closer than 3 m to any road edge (carriageway + paved shoulder of ANY road, junction pads included), never in a cut face (carved ground).
yaw_deg = direction the board FACE points to, atan2(dy, dx) in game axes = the Unreal yaw of a mesh whose face is +X (the FBX convention of the kit).
Usage: python -I place_signs.py [--net F] [--ground F] [--out DIR] [--km-scale K] [--spec F] [--plan]"""
import collections, heapq, json, math, os, re, sys, time
import numpy as np

ROOT = 'D:/HimalayanTruckSim_UE'
GEN = ROOT + '/HimalayanTruckSim/Data/Generated'
H_SCALE = 19.0
SHOULDER = {0: 1.5, 1: 1.5, 2: 1.5, 3: 1.0, 4: 0.6, 5: 0.0}          # tools/roads/roadspec.py
LS_N = 8129; LS_CORNER = -8128.0; LS_QUAD = 2.0

# ---- the board look (shared with the Blender generator through signs_spec.json)
FONT_CAP = 0.50871            # Inter: cap height at Blender text size 1 (measured)
ADV = None                    # per-character advance at size 1 (measured in Blender, inter_metrics.json)
XSCALE = 0.90                 # lettering is set a little narrow, like the IRC alphabets
POST_SINK = 1.6               # the posts reach this far below the pivot (buried), so one post may stand a little lower than the other
POST_INSET = 0.55             # post axis this far in from the board end (the generator uses the same value)

# ---- placement rules
CLEAR_EDGE = 3.0              # nearest part of a sign to any road edge (m)
DIR_RANGE = (80.0, 150.0); DIR_PREF = 100.0; DIR_RANGE2 = (55.0, 230.0)
ROUTE_RANGE = (45.0, 100.0); ROUTE_PREF = 60.0; ROUTE_RANGE2 = (35.0, 160.0)
ENTRY_PREF = {1: 170.0, 2: 130.0, 3: 100.0}
MIN_SIGN_SPACING = 28.0
WATER_CLEAR = 1.5            # the board footprint keeps this far from the edge of a river (river width = kumaon_rivers.json) and out of every lake
MIN_LINE_KM = 1.5             # real km: shorter lines are dropped
DIR_SPACING = 140.0          # two direction boards facing the same way keep this distance (m)
DIR_CELL_MAX = 4             # at most this many direction boards in one 500 m cell
DETOUR_CAP = 2.6             # a line is never longer than this times the straight-line distance (the prepared network still has holes that make a few routes absurd)
FOOT_DIFF_MAX = 1.3           # height difference between the two posts' feet (the posts are buried POST_SINK m deep)
VERGE_ABOVE = 1.0             # a foot may stand at most this far above the ground at the road edge (cut face)
VERGE_BELOW = 1.6             # ... and at most this far below it (fill slope / drop)
BOARD_BOTTOM = 2.2            # board bottom edge above the pivot
FOOT_CLEAR = 1.3              # the ground inside the board footprint may rise this far above the lowest foot (board bottom is 2.2 m up)
MAX_TOE_DEG = 14.0


def log(*a):
    print(*a, flush=True)


# ================================================================================ text metrics
def load_metrics(path):
    global ADV, FONT_CAP
    m = json.load(open(path))
    ADV = m['advance']; FONT_CAP = m['cap_h']


def text_w(s, cap_h, scale=1.0):
    """Width (m) of s set at cap height cap_h (Inter, XSCALE narrowed). scale = relative size (km unit is smaller)."""
    size = cap_h / FONT_CAP
    return sum(ADV.get(c, 0.45) for c in s) * size * XSCALE * scale


def dir_board_layout(lines):
    """lines: [(name, km, arrow)] -> dict(w, h, cap) for the board."""
    n = len(lines)
    cap = 0.27
    h = 0.40 + 0.62 * n if n > 1 else 1.05
    while True:
        nm = max(text_w(l[0], cap) for l in lines)
        nu = max(text_w(str(l[1]), cap) for l in lines)
        km = text_w('km', cap, 0.62)
        w = 0.22 + 0.58 + nm + 0.38 + nu + 0.07 + km + 0.22
        w = max(3.0, math.ceil(w * 10 - 1e-9) / 10.0)
        if w <= 4.6 or cap <= 0.20: break
        cap -= 0.01
    return dict(w=round(w, 2), h=round(h, 2), cap=round(cap, 3))


def entry_board_layout(name, alt):
    cap = 0.30
    nm = text_w(name, cap)
    w = max(2.4, math.ceil((nm + 0.9) * 10 - 1e-9) / 10.0)
    while w > 4.4 and cap > 0.2:
        cap -= 0.01; nm = text_w(name, cap); w = max(2.4, math.ceil((nm + 0.9) * 10 - 1e-9) / 10.0)
    return dict(w=round(w, 2), h=1.05 if alt else 0.78, cap=round(cap, 3))


def route_shield_layout(ref):
    fam, num = ref.split(' ', 1)
    cap = 0.19
    nw = text_w(num, cap)
    w = max(0.66, math.ceil((nw + 0.18) * 20 - 1e-9) / 20.0)
    return dict(w=round(w, 2), h=round(w * 1.18, 2), cap=round(cap, 3))


# ================================================================================ network
def norm_ref(s):
    s = (s or '').strip().upper().split(';')[0].strip()
    m = re.match(r'^(NH|SH)[\s\-]*0*(\d+)\s*([A-Z]?)$', s)
    return '%s %s%s' % (m.group(1), m.group(2), m.group(3)) if m else None


class Net:
    def __init__(self, net_path, roads_path):
        t0 = time.time()
        d = json.load(open(net_path))
        self.roads = {}
        for r in d['roads']:
            P = np.asarray(r['pts'], np.float64)
            cum = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(P[:, :2], axis=0).T))]) if len(P) > 1 else np.zeros(1)
            self.roads[r['uid']] = dict(uid=r['uid'], cls=r['cls'], width=r['width'], struct=bool(r['bridge'] or r['tunnel']), P=P, cum=cum, len=float(cum[-1]), ref=None)
        self.J = d['junctions']
        nj = len(self.J)
        self.node_of = {}
        for i, j in enumerate(self.J):
            for u, s in j['arms']: self.node_of[(u, s)] = i
        self.nn = nj
        self.free = []
        for u, r in self.roads.items():
            for s in (0, 1):
                if (u, s) not in self.node_of:
                    self.node_of[(u, s)] = self.nn; self.free.append((u, s)); self.nn += 1
        self.adj = [[] for _ in range(self.nn)]
        for (u, s), n in self.node_of.items():
            if s == 0:
                m = self.node_of[(u, 1)]; L = self.roads[u]['len']
                self.adj[n].append((m, L, u)); self.adj[m].append((n, L, u))
        # refs by uid from the roads file, the rest inherited from the neighbours
        kr = json.load(open(roads_path))['roads']
        byuid = {r['uid']: norm_ref(r.get('ref')) for r in kr}
        for u, r in self.roads.items(): r['ref'] = byuid.get(u)
        self.inherit_refs()
        self.nvirt = 0
        self.build_index()
        log('network: %d roads, %d junctions, %d free ends (%.1f s)' % (len(self.roads), nj, len(self.free), time.time() - t0))

    # ---------------------------------------------------------------- refs
    def arm_dir(self, u, side, dist=30.0):
        """Unit vector (x, y) leaving the road end `side` of road u, measured `dist` m along it."""
        r = self.roads[u]; P = r['P']
        if side == 0:
            s = min(dist, r['len']); k = int(np.searchsorted(r['cum'], s)); k = min(max(k, 1), len(P) - 1)
            v = P[k, :2] - P[0, :2]
        else:
            s = max(r['len'] - dist, 0.0); k = int(np.searchsorted(r['cum'], s)); k = min(max(k, 0), len(P) - 2)
            v = P[k, :2] - P[-1, :2]
        n = math.hypot(v[0], v[1])
        return (v[0] / n, v[1] / n) if n > 1e-6 else (1.0, 0.0)

    def inherit_refs(self):
        miss0 = sum(1 for r in self.roads.values() if r['cls'] <= 1 and not r['ref'])
        for _ in range(6):
            changed = 0
            for u, r in self.roads.items():
                if r['cls'] > 1 or r['ref']: continue
                best = None
                for side in (0, 1):
                    n = self.node_of[(u, side)]
                    if n >= len(self.J): continue
                    dv = self.arm_dir(u, side)
                    for (v, s2) in self.J[n]['arms']:
                        if v == u: continue
                        o = self.roads[v]
                        if not o['ref'] or o['cls'] > 1: continue
                        dw = self.arm_dir(v, s2)
                        dev = abs(math.degrees(math.atan2(dv[0] * dw[1] - dv[1] * dw[0], -(dv[0] * dw[0] + dv[1] * dw[1]))))   # 0 = straight on
                        if best is None or dev < best[0]: best = (dev, o['ref'])
                if best is not None and best[0] <= 70.0:
                    r['ref'] = best[1]; changed += 1
            if not changed: break
        miss1 = sum(1 for r in self.roads.values() if r['cls'] <= 1 and not r['ref'])
        log('NH/SH pieces without a ref: %d -> %d after inheriting from neighbours' % (miss0, miss1))

    # ---------------------------------------------------------------- spatial index of road segments (+ junction pads as discs)
    def build_index(self):
        A = []; B = []; uid = []; half = []
        for u, r in self.roads.items():
            hw = r['width'] * 0.5 + SHOULDER.get(r['cls'], 0.6)
            P = r['P']
            for k in range(len(P) - 1):
                A.append(P[k, :2]); B.append(P[k + 1, :2]); uid.append(u); half.append(hw)
        for i, j in enumerate(self.J):
            A.append((j['x'], j['y'])); B.append((j['x'], j['y'])); uid.append(-1 - i); half.append(max(j['r'], j.get('core_r', 0.0)) + 1.0)
        self.SA = np.asarray(A); self.SB = np.asarray(B); self.SU = np.asarray(uid); self.SH = np.asarray(half)
        self.first_seg = {}
        for k, u in enumerate(uid):
            if u >= 0 and u not in self.first_seg: self.first_seg[u] = k
        CELL = 64.0; self.CELL = CELL
        cells = collections.defaultdict(list)
        for k in range(len(self.SA)):
            x0, x1 = sorted((self.SA[k, 0], self.SB[k, 0])); y0, y1 = sorted((self.SA[k, 1], self.SB[k, 1]))
            m = self.SH[k] + 1.0
            for gx in range(int((x0 - m) // CELL), int((x1 + m) // CELL) + 1):
                for gy in range(int((y0 - m) // CELL), int((y1 + m) // CELL) + 1):
                    cells[(gx, gy)].append(k)
        self.cells = {k: np.asarray(v) for k, v in cells.items()}

    def clearance(self, pts, margin=0.0):
        """For each point (m, 2): distance to the nearest road EDGE (centre-line distance minus half width incl. shoulder, pads as discs). Negative = on a road."""
        pts = np.asarray(pts, np.float64)
        c = 0.5 * (pts.min(axis=0) + pts.max(axis=0))
        gx, gy = int(c[0] // self.CELL), int(c[1] // self.CELL)
        idx = [self.cells[(gx + a, gy + b)] for a in (-1, 0, 1) for b in (-1, 0, 1) if (gx + a, gy + b) in self.cells]
        if not idx: return np.full(len(pts), 1e9)
        idx = np.unique(np.concatenate(idx))
        a = self.SA[idx]; b = self.SB[idx]; h = self.SH[idx]
        ab = b - a; L2 = np.maximum((ab ** 2).sum(axis=1), 1e-9)
        ap = pts[:, None, :] - a[None, :, :]
        t = np.clip((ap * ab[None]).sum(axis=2) / L2[None], 0.0, 1.0)
        q = a[None] + t[..., None] * ab[None]
        dd = np.hypot(*(pts[:, None, :] - q).transpose(2, 0, 1))
        return (dd - h[None]).min(axis=1)

    # ---------------------------------------------------------------- routing
    def components(self):
        comp = np.full(self.nn, -1, np.int64); cid = 0
        for s in range(self.nn):
            if comp[s] >= 0: continue
            comp[s] = cid; st = [s]
            while st:
                a = st.pop()
                for (m, L, e) in self.adj[a]:
                    if comp[m] < 0: comp[m] = cid; st.append(m)
            cid += 1
        return comp

    def bridge_gaps(self, max_gap=90.0, max_cls=2):
        """Routing only. The prepared network still has holes (a road ends in the open or touches another road without a junction). A free end of an
        NH / SH / MDR road that lies within max_gap of another road is joined to the two ends of that road with virtual edges (gap + arc), but only
        where this really shortens the way (the existing route to that road is more than twice as long, or there is none)."""
        nb = 0
        for (u, s) in list(self.free):
            r = self.roads[u]
            if r['cls'] > max_cls: continue
            n = self.node_of[(u, s)]
            p = r['P'][0, :2] if s == 0 else r['P'][-1, :2]
            best = None
            gx, gy = int(p[0] // self.CELL), int(p[1] // self.CELL)
            rad = int(max_gap // self.CELL) + 1
            seen = set()
            for a_ in range(-rad, rad + 1):
                for b_ in range(-rad, rad + 1):
                    for k in self.cells.get((gx + a_, gy + b_), ()):
                        if k in seen: continue
                        seen.add(k)
                        tu = int(self.SU[k])
                        if tu < 0 or tu == u: continue
                        o = self.roads[tu]
                        if o['cls'] > 3: continue
                        A = self.SA[k]; B = self.SB[k]; ab = B - A; L2 = max(float(ab @ ab), 1e-9)
                        t = min(1.0, max(0.0, float((p - A) @ ab) / L2)); q = A + t * ab
                        dd = float(np.hypot(*(p - q)))
                        if dd <= max_gap and (best is None or dd < best[0]): best = (dd, tu, k, t)
            if best is None: continue
            dd, tu, k, t = best
            o = self.roads[tu]
            first = self.first_seg[tu]                      # arc position of the touch point on the road tu
            arc = float(o['cum'][k - first] + t * (o['cum'][k - first + 1] - o['cum'][k - first]))
            na, nb_ = self.node_of[(tu, 0)], self.node_of[(tu, 1)]
            D = self.dijkstra([(n, 0.0)])
            va, vb = dd + arc, dd + o['len'] - arc
            if not (va < 0.5 * D[na] - 20.0 or vb < 0.5 * D[nb_] - 20.0): continue
            self.adj[n].append((na, va, -1)); self.adj[na].append((n, va, -1))
            self.adj[n].append((nb_, vb, -1)); self.adj[nb_].append((n, vb, -1))
            nb += 1
        self.nvirt = nb
        log('routing: %d free road ends bridged (virtual edges, <= %.0f m)' % (nb, max_gap))

    def dijkstra(self, seeds):
        D = np.full(self.nn, np.inf)
        h = [(d, n) for n, d in seeds]
        heapq.heapify(h)
        while h:
            d, n = heapq.heappop(h)
            if d >= D[n]: continue
            D[n] = d
            for (m, L, e) in self.adj[n]:
                if d + L < D[m]: heapq.heappush(h, (d + L, m))
        return D


# ================================================================================ places
CLS_PEN = {0: 0.0, 1: 3.0, 2: 8.0, 3: 25.0}


def attach_places(net, places, rad=160.0):
    out = []
    for p in places:
        best = None
        x, y = p['x'], p['y']
        gx, gy = int(x // net.CELL), int(y // net.CELL)
        rr = int(rad // net.CELL) + 1
        seen = set()
        for a in range(-rr, rr + 1):
            for b in range(-rr, rr + 1):
                for k in net.cells.get((gx + a, gy + b), ()):
                    if k in seen: continue
                    seen.add(k)
                    u = int(net.SU[k])
                    if u < 0: continue
                    r = net.roads[u]
                    if r['cls'] > 3: continue
                    A = net.SA[k]; B = net.SB[k]; ab = B - A; L2 = max(float(ab @ ab), 1e-9)
                    t = min(1.0, max(0.0, float((np.array([x, y]) - A) @ ab) / L2)); q = A + t * ab
                    dd = float(math.hypot(x - q[0], y - q[1]))
                    sc = dd + CLS_PEN[r['cls']]
                    if dd <= rad and (best is None or sc < best[0]): best = (sc, dd, u, k, t)
        if best is None: continue
        sc, dd, u, k, t = best
        r = net.roads[u]
        first = net.first_seg[u]
        arc = float(r['cum'][k - first] + t * (r['cum'][k - first + 1] - r['cum'][k - first]))
        dacc = min(dd, 60.0)
        seeds = [(net.node_of[(u, 0)], arc + dacc), (net.node_of[(u, 1)], r['len'] - arc + dacc)]
        out.append(dict(p=p, name=p['name'], imp=p['importance'], type=p['type'], uid=u, arc=arc, delta=dacc, D=net.dijkstra(seeds)))
    log('places attached to the network: %d of %d' % (len(out), len(places)))
    return out


def nearest_on_roads(net, x, y, rad, clsmax):
    """(distance, uid, arc position) of the closest point on a road of class <= clsmax within rad m, or None."""
    best = None
    gx, gy = int(x // net.CELL), int(y // net.CELL)
    rr = int(rad // net.CELL) + 1
    seen = set()
    P = np.array([x, y])
    for a in range(-rr, rr + 1):
        for b in range(-rr, rr + 1):
            for k in net.cells.get((gx + a, gy + b), ()):
                if k in seen: continue
                seen.add(k)
                u = int(net.SU[k])
                if u < 0 or net.roads[u]['cls'] > clsmax: continue
                A = net.SA[k]; B = net.SB[k]; ab = B - A; L2 = max(float(ab @ ab), 1e-9)
                t = min(1.0, max(0.0, float((P - A) @ ab) / L2)); q = A + t * ab
                dd = float(math.hypot(x - q[0], y - q[1]))
                if dd <= rad and (best is None or dd < best[0]):
                    r = net.roads[u]; first = net.first_seg[u]
                    best = (dd, u, float(r['cum'][k - first] + t * (r['cum'][k - first + 1] - r['cum'][k - first])))
    return best


def dist_to_place(net, pl, node, uid, side):
    """Shortest distance (game m) from the end `side` of road uid (at junction `node`) to the place, going OUT along that road."""
    r = net.roads[uid]
    if pl['uid'] == uid:
        direct = (pl['arc'] if side == 0 else r['len'] - pl['arc']) + pl['delta']
        return direct
    other = net.node_of[(uid, 1 - side)]
    return r['len'] + pl['D'][other]


# ================================================================================ ground
class Ground:
    def __init__(self, path):
        self.Z = np.memmap(path, dtype='<u2', mode='r', shape=(LS_N, LS_N))

    def at(self, x, y):
        x = np.asarray(x, np.float64); y = np.asarray(y, np.float64)
        fx = (x - LS_CORNER) / LS_QUAD; fy = (y - LS_CORNER) / LS_QUAD
        i0 = np.clip(np.floor(fx).astype(np.int64), 0, LS_N - 2); j0 = np.clip(np.floor(fy).astype(np.int64), 0, LS_N - 2)
        tx = np.clip(fx - i0, 0, 1); ty = np.clip(fy - j0, 0, 1)
        g = lambda j, i: 400.0 + (self.Z[j, i].astype(np.float64) - 32768.0) * 160.0 / 12800.0
        return g(j0, i0) * (1 - tx) * (1 - ty) + g(j0, i0 + 1) * tx * (1 - ty) + g(j0 + 1, i0) * (1 - tx) * ty + g(j0 + 1, i0 + 1) * tx * ty


# ================================================================================ chains (the road a sign stands beside, in travel order)
class Water:
    """Rivers (kumaon_rivers.json: centre line + width) and lakes (polygons): nothing stands in the water."""
    def __init__(self):
        rivers = json.load(open(GEN + '/kumaon_rivers.json'))['rivers']
        A = []; B = []; H = []
        for r in rivers:
            P = np.asarray(r['pts'], np.float64)
            for k in range(len(P) - 1):
                A.append(P[k, :2]); B.append(P[k + 1, :2]); H.append(0.25 * (P[k, 3] + P[k + 1, 3]))        # half the mean width
        self.A = np.asarray(A); self.B = np.asarray(B); self.H = np.asarray(H)
        CELL = 128.0; self.CELL = CELL
        cells = collections.defaultdict(list)
        for k in range(len(self.A)):
            x0, x1 = sorted((self.A[k, 0], self.B[k, 0])); y0, y1 = sorted((self.A[k, 1], self.B[k, 1]))
            m = self.H[k] + 4.0
            for gx in range(int((x0 - m) // CELL), int((x1 + m) // CELL) + 1):
                for gy in range(int((y0 - m) // CELL), int((y1 + m) // CELL) + 1):
                    cells[(gx, gy)].append(k)
        self.cells = {k: np.asarray(v) for k, v in cells.items()}
        self.lakes = []
        for lk in json.load(open(GEN + '/kumaon_lakes.json'))['lakes']:
            P = np.asarray(lk['pts'], np.float64)
            self.lakes.append((P[:, 0].min() - 3.0, P[:, 0].max() + 3.0, P[:, 1].min() - 3.0, P[:, 1].max() + 3.0, [tuple(q) for q in P]))

    def river_clearance(self, pts):
        """Smallest distance from the points to a river EDGE (centre line distance minus half width); negative = in the river."""
        pts = np.asarray(pts, np.float64)
        c = 0.5 * (pts.min(axis=0) + pts.max(axis=0))
        idx = self.cells.get((int(c[0] // self.CELL), int(c[1] // self.CELL)))
        if idx is None: return 1e9
        a = self.A[idx]; b = self.B[idx]; h = self.H[idx]
        ab = b - a; L2 = np.maximum((ab ** 2).sum(axis=1), 1e-9)
        ap = pts[:, None, :] - a[None]
        t = np.clip((ap * ab[None]).sum(axis=2) / L2[None], 0.0, 1.0)
        q = a[None] + t[..., None] * ab[None]
        dd = np.hypot(*(pts[:, None, :] - q).transpose(2, 0, 1))
        return float((dd - h[None]).min())

    def in_lake(self, pts):
        for (x0, x1, y0, y1, poly) in self.lakes:
            for (px, py) in pts:
                if x0 <= px <= x1 and y0 <= py <= y1:
                    c = False; n = len(poly); j = n - 1
                    for i in range(n):
                        xi, yi = poly[i]; xj, yj = poly[j]
                        if (yi > py) != (yj > py) and px < (xj - xi) * (py - yi) / (yj - yi) + xi: c = not c
                        j = i
                    if c: return True
        return False


class Chain:
    pass


def resample(P, step=2.0):
    P = np.asarray(P, np.float64)
    d = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(P[:, :2], axis=0).T))])
    if d[-1] < 1e-6: return P[:1], d[:1]
    s = np.arange(0.0, d[-1] + 1e-9, step)
    if s[-1] < d[-1] - 0.3: s = np.append(s, d[-1])
    return np.stack([np.interp(s, d, P[:, k]) for k in range(P.shape[1])], 1), s


def walk(net, node, uid, side, max_len, start_arc=None):
    """Walk away from `node` along road uid (leaving its end `side`), through the road ends that continue straight on, for max_len m.
    Returns list of pieces [(uid, pts oriented along the walk, struct flag, cls, half)]. start_arc: begin mid-road at that arc position (node ignored)."""
    pieces = []; total = 0.0; seen = set()
    cur_u, cur_side = uid, side
    first = True
    while True:
        r = net.roads[cur_u]
        P = r['P'] if cur_side == 0 else r['P'][::-1]
        if first and start_arc is not None:
            cum = r['cum'] if cur_side == 0 else (r['len'] - r['cum'][::-1])
            k = int(np.searchsorted(cum, start_arc))
            x0 = np.array([np.interp(start_arc, cum, P[:, c]) for c in range(3)])
            P = np.vstack([x0[None], P[k:]]) if k < len(P) else x0[None]
        first = False
        if len(P) >= 2:
            pieces.append((cur_u, P.copy(), r['struct'], r['cls'], r['width'] * 0.5 + SHOULDER.get(r['cls'], 0.6)))
            total += float(np.hypot(*np.diff(P[:, :2], axis=0).T).sum())
        if total >= max_len or (cur_u, cur_side) in seen: break
        seen.add((cur_u, cur_side))
        end = net.node_of[(cur_u, 1 - cur_side)]
        if end >= len(net.J): break
        v0 = P[-1, :2] - P[max(0, len(P) - 8), :2]
        nv = math.hypot(*v0)
        if nv < 1e-6: break
        v0 = v0 / nv
        best = None
        for (u2, s2) in net.J[end]['arms']:
            if u2 == cur_u and s2 == 1 - cur_side: continue
            o = net.roads[u2]
            if o['cls'] > max(r['cls'], 2): continue
            dw = net.arm_dir(u2, s2)
            dev = abs(math.degrees(math.atan2(v0[0] * dw[1] - v0[1] * dw[0], v0[0] * dw[0] + v0[1] * dw[1])))
            same = bool(r['ref']) and o['ref'] == r['ref']                    # the numbered route may turn at a T: follow it
            key = (0 if (same and dev <= 140.0) else 1, dev)
            if best is None or key < best[0]: best = (key, dev, u2, s2)
        if best is None or (best[0][0] == 1 and best[1] > 50.0): break
        best = (best[1], best[2], best[3])
        cur_u, cur_side = best[1], best[2]
    return pieces


def make_chain(pieces, extra_first=None):
    """Concatenate pieces into one resampled polyline in travel order. extra_first: an (x, y, z) point put in front."""
    xs = []; meta = []
    if extra_first is not None:
        xs.append(np.asarray(extra_first, np.float64)[None]); meta.append((-1, False, 0, 0.0, 1))
    for (u, P, st, cls, half) in pieces:
        xs.append(P); meta.append((u, st, cls, half, len(P)))
    P = np.vstack(xs)
    uidv = np.concatenate([[m[0]] * m[4] for m in meta]); stv = np.concatenate([[m[1]] * m[4] for m in meta])
    clsv = np.concatenate([[m[2]] * m[4] for m in meta]); halfv = np.concatenate([[m[3]] * m[4] for m in meta])
    keep = np.concatenate([[True], np.hypot(*np.diff(P[:, :2], axis=0).T) > 1e-6])
    P, uidv, stv, clsv, halfv = P[keep], uidv[keep], stv[keep], clsv[keep], halfv[keep]
    Q, s = resample(P, 2.0)
    ch = Chain()
    idx = np.clip(np.searchsorted(np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(P[:, :2], axis=0).T))]), s, side='right') - 1, 0, len(P) - 1)
    ch.P = Q; ch.u = s; ch.uid = uidv[idx]; ch.struct = stv[idx]; ch.cls = clsv[idx]; ch.half = halfv[idx]
    # structure flag spreads 12 m both sides
    st = ch.struct.astype(float)
    k = 6
    ch.struct = np.convolve(np.pad(st, k, mode='edge'), np.ones(2 * k + 1), 'valid') > 0
    T = np.zeros((len(Q), 2))
    for i in range(len(Q)):
        a = max(0, i - 3); b = min(len(Q) - 1, i + 3)
        v = Q[b, :2] - Q[a, :2]; n = math.hypot(*v)
        T[i] = v / n if n > 1e-6 else (1.0, 0.0)
    ch.T = T
    return ch


def reverse_chain(ch):
    r = Chain()
    r.P = ch.P[::-1].copy(); r.u = (ch.u[-1] - ch.u[::-1]).copy(); r.uid = ch.uid[::-1].copy(); r.struct = ch.struct[::-1].copy()
    r.cls = ch.cls[::-1].copy(); r.half = ch.half[::-1].copy(); r.T = -ch.T[::-1].copy()
    return r


# ================================================================================ the verge search
class Placer:
    def __init__(self, net, ground):
        self.net = net; self.g = ground; self.water = Water()
        self.placed = []                  # (x, y)
        self.cellp = collections.defaultdict(list)
        self.fail = collections.Counter()

    def too_close(self, x, y, d=MIN_SIGN_SPACING):
        gx, gy = int(x // 64), int(y // 64)
        for a in (-1, 0, 1):
            for b in (-1, 0, 1):
                for (px, py) in self.cellp.get((gx + a, gy + b), ()):
                    if math.hypot(px - x, py - y) < d: return True
        return False

    def add(self, x, y):
        self.placed.append((x, y)); self.cellp[(int(x // 64), int(y // 64))].append((x, y))

    def eval_spot(self, ch, i, w, L, posts=2, why=None):
        """Test a sign at chain sample i, L m to the left of the centre line. Returns None (fails; reason counted) or a dict."""
        Q = ch.P[i, :2]; t = ch.T[i]; left = np.array([t[1], -t[0]])
        piv = Q + left * L
        # face: toward the traffic 60 m earlier along the road, at most MAX_TOE_DEG away from straight back along the road
        b = -t
        j = int(np.clip(np.searchsorted(ch.u, ch.u[i] - 60.0), 0, i))
        f = ch.P[j, :2] - piv; nf = math.hypot(*f)
        f = f / nf if nf > 1e-6 else b
        ang = math.degrees(math.atan2(b[0] * f[1] - b[1] * f[0], b[0] * f[0] + b[1] * f[1]))
        if abs(ang) > MAX_TOE_DEG:
            a = math.radians(math.copysign(MAX_TOE_DEG, ang))
            f = np.array([b[0] * math.cos(a) - b[1] * math.sin(a), b[0] * math.sin(a) + b[1] * math.cos(a)])
        rt = np.array([f[1], -f[0]])                       # board left-to-right axis as the driver sees it
        us = np.linspace(-w / 2, w / 2, 9)
        foot = np.array([piv + rt * u for u in us])                           # the board line
        foot2 = np.vstack([foot, foot + f * 0.4, foot - f * 0.4])
        clr = self.net.clearance(foot2)
        if clr.min() < CLEAR_EDGE:
            self.fail['road edge < 3 m'] += 1; return None
        if posts == 2:
            pp = np.array([piv + rt * (w / 2 - POST_INSET), piv - rt * (w / 2 - POST_INSET)])
        else:
            pp = np.array([piv])
        zp = self.g.at(pp[:, 0], pp[:, 1])
        zf = self.g.at(foot2[:, 0], foot2[:, 1])
        zr = float(self.g.at(Q[0] + left[0] * (ch.half[i] + 0.3), Q[1] + left[1] * (ch.half[i] + 0.3)))
        rv = self.water.river_clearance(foot2); rr = self.water.river_clearance(Q[None])
        if rv < min(WATER_CLEAR, rr + 0.5):                    # not in a river (unless the road itself runs in the river band: then no deeper than the road)
            self.fail['in a river'] += 1; return None
        if self.water.in_lake(foot2):
            self.fail['in a lake'] += 1; return None
        if posts == 2 and abs(zp[0] - zp[1]) > FOOT_DIFF_MAX:
            self.fail['posts differ in height'] += 1; return None
        if zp.max() - zr > VERGE_ABOVE:
            self.fail['cut face (ground above road)'] += 1; return None
        if zr - zp.min() > VERGE_BELOW:
            self.fail['drop (ground below road)'] += 1; return None
        z0 = float(zp.min())
        if zf.max() - z0 > FOOT_CLEAR:
            self.fail['ground rises into the board'] += 1; return None
        return dict(x=float(piv[0]), y=float(piv[1]), z=z0, f=f, yaw=math.degrees(math.atan2(f[1], f[0])), L=float(L), ang=float(ang), zr=zr)

    def search(self, ch, u_ref, direction, rng_main, rng_alt, pref, w, posts=2, step=3.0, accept=None):
        """direction -1: station before u_ref (approach), +1: after it. Returns (spot, s) or None."""
        net = self.net
        for (lo, hi) in (rng_main, rng_alt):
            ss = np.arange(lo, hi + 1e-6, step)
            ss = ss[np.argsort(np.abs(ss - pref), kind='stable')]
            for s in ss:
                u = u_ref + direction * s
                if u < 1.0 or u > ch.u[-1] - 1.0: self.fail['chain too short'] += 1; continue
                i = int(np.argmin(np.abs(ch.u - u)))
                if ch.struct[i]: self.fail['bridge / tunnel'] += 1; continue
                Lbase = ch.half[i] + CLEAR_EDGE + w * 0.5 * 0.97 + 0.2
                for dl in np.arange(0.0, 3.51, 0.5):
                    sp = self.eval_spot(ch, i, w, Lbase + dl, posts)
                    if sp is None: continue
                    if self.too_close(sp['x'], sp['y']):
                        self.fail['too close to another sign'] += 1; break
                    if accept is not None and not accept(sp):
                        self.fail['too many direction boards nearby'] += 1; break
                    sp['s'] = float(s); sp['i'] = i
                    return sp
        return None


# ================================================================================ planning the boards
def arrow_of(theta):
    """theta: signed turn angle in degrees, + right (game axes), 0 straight on -> arrow code."""
    a = abs(theta)
    if a < 22: return 'U'
    if a < 62: return 'UR' if theta > 0 else 'UL'
    return 'R' if theta > 0 else 'L'


def slug(s):
    return re.sub(r'[^A-Za-z0-9]', '', s)


def plan_direction(net, J, A, places, K):
    """For approach arm A=(uid, side) of junction index J: choose the lines. Returns list of dict(name, imp, dist, exit, theta, arrow) or None."""
    jn = net.J[J]
    arms = [tuple(a) for a in jn['arms']]
    node = J
    ta = net.arm_dir(*A)                       # pointing away from the junction along the approach road
    ta = (-ta[0], -ta[1])                      # travel direction into the junction
    per_exit = collections.defaultdict(list)
    for pl in places:
        best = None
        for (u, s) in arms:
            d = dist_to_place(net, pl, node, u, s)
            if best is None or d < best[0]: best = (d, (u, s))
        if best is None or not math.isfinite(best[0]): continue
        if best[1] == A: continue
        per_exit[best[1]].append((best[0], pl))
    lines = []
    prim = []; far = []
    for ex, lst in per_exit.items():
        lst.sort(key=lambda t: t[0])
        te = net.arm_dir(*ex)
        theta = math.degrees(math.atan2(ta[0] * te[1] - ta[1] * te[0], ta[0] * te[0] + ta[1] * te[1]))   # + = right turn
        p1 = next((t for t in lst if t[1]['imp'] <= 2), None) or next((t for t in lst if t[1]['imp'] == 3), None)
        if p1 is None: continue
        prim.append(dict(name=p1[1]['name'], imp=p1[1]['imp'], dist=p1[0], exit=ex, theta=theta, place=p1[1]))
        p2 = next((t for t in lst if t[1]['imp'] == 1 and t[0] >= 1.35 * p1[0] and t[1]['name'] != p1[1]['name']), None)
        if p2 is not None:
            far.append(dict(name=p2[1]['name'], imp=1, dist=p2[0], exit=ex, theta=theta, place=p2[1]))
    prim = [d for d in prim if net.roads[d['exit'][0]]['cls'] <= 2 or d['imp'] <= 2]       # a village lane only gets a line when it leads to a real town
    if sum(1 for d in prim if net.roads[d['exit'][0]]['cls'] <= 2) < 2: return None        # at least two exits of class NH / SH / MDR
    prim.sort(key=lambda d: (d['imp'], d['dist']))
    chosen = prim[:3]
    # the straight-on exit always stays if it has a line
    ahead = [d for d in prim if abs(d['theta']) < 22]
    if ahead and ahead[0] not in chosen: chosen = [ahead[0]] + chosen[:2]
    if len(chosen) < 3:
        far.sort(key=lambda d: (d['dist'] if d['exit'] in [c['exit'] for c in chosen] else 1e9))
        for d in far:
            if len(chosen) >= 3: break
            if d['name'] not in [c['name'] for c in chosen] and d['exit'] in [c['exit'] for c in chosen]: chosen.append(d)
    for d in chosen: d['arrow'] = arrow_of(d['theta'])
    chosen.sort(key=lambda d: (d['theta'], d['dist']))           # left to right, near before far
    return chosen


# ================================================================================ main
def run(argv):
    t0 = time.time()
    args = dict(net=ROOT + '/scratch/dev_out/net_prepared_r18.json', ground=ROOT + '/scratch/dev_out/carved_r18.r16',
                out=GEN, spec=ROOT + '/scratch/signs/signs_spec.json', km=1.0, metrics=os.path.join(os.path.dirname(os.path.abspath(__file__)), 'sign_font_metrics.json'), plan=None, spec_copy=False)
    it = iter(argv)
    for a in it:
        if a == '--net': args['net'] = next(it)
        elif a == '--ground': args['ground'] = next(it)
        elif a == '--out': args['out'] = next(it)
        elif a == '--spec': args['spec'] = next(it)
        elif a == '--km-scale': args['km'] = float(next(it))
        elif a == '--metrics': args['metrics'] = next(it)
        elif a == '--spec-copy': args['spec_copy'] = True
        elif a == '--foot-diff': globals()['FOOT_DIFF_MAX'] = float(next(it))
        elif a == '--foot-clear': globals()['FOOT_CLEAR'] = float(next(it))
    load_metrics(args['metrics'])
    K = args['km']
    net = Net(args['net'], GEN + '/kumaon_roads.json')
    net.bridge_gaps()
    places_raw = json.load(open(GEN + '/kumaon_places.json'))['places']
    places = attach_places(net, places_raw)
    ground = Ground(args['ground'])
    pl = Placer(net, ground)
    signs = []; stats = collections.Counter(); unplaced = []
    nj = len(net.J)

    # ---------------------------------------------------------------- direction boards
    log('--- direction boards')
    dir_jobs = []
    for J in range(nj):
        jn = net.J[J]
        arms = [tuple(a) for a in jn['arms']]
        if len(arms) < 3: continue
        if not any(net.roads[u]['cls'] <= 1 for u, s in arms): continue
        for A in arms:
            if net.roads[A[0]]['cls'] > 1: continue
            lines = plan_direction(net, J, A, places, K)
            if lines: dir_jobs.append((J, A, lines))
    log('junction approaches with a usable board: %d' % len(dir_jobs))
    # most useful first: more important destinations, more lines
    dir_jobs.sort(key=lambda t: (sum(d['imp'] for d in t[2]), -len(t[2])))
    dir_placed = []                                   # (x, y, yaw)
    cellcount = collections.Counter()
    def dir_ok(sp):
        if cellcount[(int(sp['x'] // 500), int(sp['y'] // 500))] >= DIR_CELL_MAX: return False
        for (x, y, yaw) in dir_placed:
            if math.hypot(x - sp['x'], y - sp['y']) < DIR_SPACING:
                dy = abs((sp['yaw'] - yaw + 180.0) % 360.0 - 180.0)
                if dy < 110.0: return False                # the same way: one board is enough
        return True
    for (J, A, lines) in dir_jobs:
        jn = net.J[J]
        pieces = walk(net, J, A[0], A[1], 320.0)
        if not pieces: stats['dir: no road'] += 1; continue
        ch = reverse_chain(make_chain(pieces, extra_first=(jn['x'], jn['y'], jn['z'])))
        lay = dir_board_layout([(d['name'], 999, d['arrow']) for d in lines])
        sp = pl.search(ch, ch.u[-1], -1, DIR_RANGE, DIR_RANGE2, DIR_PREF, lay['w'], accept=dir_ok)
        if sp is None:
            stats['dir: no valid verge spot'] += 1
            unplaced.append(dict(type='dir', junction=J, road=A[0], x=round(jn['x'], 1), y=round(jn['y'], 1), lines=[d['name'] for d in lines], chain_m=round(float(ch.u[-1]), 1)))
            continue
        pl.add(sp['x'], sp['y'])
        dir_placed.append((sp['x'], sp['y'], sp['yaw'])); cellcount[(int(sp['x'] // 500), int(sp['y'] // 500))] += 1
        sdist = sp['s']
        ls = []
        keep = [d for d in lines if (sdist + d['dist']) * H_SCALE / 1000.0 * K >= MIN_LINE_KM]          # a place we are practically in is not a destination
        if len({tuple(d['exit']) for d in keep}) < 2:
            stats['dir: fewer than two lines after dropping tiny distances'] += 1
            continue
        lines = keep
        for d in lines:
            gm = sdist + d['dist']                                                       # game metres along the route, from the sign
            straight = math.hypot(d['place']['p']['x'] - sp['x'], d['place']['p']['y'] - sp['y'])
            capped = gm > DETOUR_CAP * straight and straight > 20.0
            if capped: gm = DETOUR_CAP * straight
            km = max(1, int(round(gm * H_SCALE / 1000.0 * K)))
            ls.append(dict(name=d['name'], km=km, arrow=d['arrow'], imp=d['imp'], km_route=round((sdist + d['dist']) * H_SCALE / 1000.0 * K, 1), capped=bool(capped)))
            stats['dir lines capped to %.1f x straight' % DETOUR_CAP] += int(capped)
            stats['dir lines'] += 1
        lay = dir_board_layout([(l['name'], 999, l['arrow']) for l in ls])         # the same width the search used, so the posts stand where they were checked
        mesh = 'SM_HTS_Sign_Dir_' + '_'.join('%s%d%s' % (slug(l['name']), l['km'], l['arrow']) for l in ls)
        road = net.roads[A[0]]
        signs.append(dict(mesh=mesh, type='dir', x=round(sp['x'], 2), y=round(sp['y'], 2), z=round(sp['z'], 2), yaw_deg=round(sp['yaw'], 1),
                          lines=['%s %d km' % (l['name'], l['km']) for l in ls], dests=ls, w=lay['w'], h=lay['h'], cap=lay['cap'], junction=J,
                          road=A[0], ref=road['ref'], before_m=round(sdist, 1), lateral_m=round(sp['L'], 2)))
        stats['dir placed'] += 1
    # ---------------------------------------------------------------- town entry boards
    log('--- entry boards')
    for pl_ in sorted(places, key=lambda p: (p['imp'], p['name'])):
        t = pl_['type'].lower()
        if not ('town' in t or 'city' in t) or pl_['imp'] > 3: continue
        hit = nearest_on_roads(net, pl_['p']['x'], pl_['p']['y'], 120.0 if pl_['imp'] == 1 else 70.0, 1)     # the NH / SH through the town
        if hit is None: stats['entry: no NH/SH through the town'] += 1; continue
        dd, uid, arc = hit
        r = net.roads[uid]
        for side in (0, 1):                                   # traffic coming from road end `side` drives toward the town: walk away from the town toward that end
            cur_side = 1 - side
            pieces = walk(net, None, uid, cur_side, 520.0, start_arc=(arc if cur_side == 0 else r['len'] - arc))
            if not pieces: continue
            ch = reverse_chain(make_chain(pieces))
            lay = entry_board_layout(pl_['name'].upper(), True)
            pref = ENTRY_PREF[pl_['imp']]
            sp = pl.search(ch, ch.u[-1], -1, (pref - 35, pref + 35), (45.0, 330.0), pref, lay['w'])
            if sp is None:
                stats['entry: no valid verge spot'] += 1
                unplaced.append(dict(type='town', place=pl_['name'], road=uid, side=side)); continue
            pl.add(sp['x'], sp['y'])
            alt = int(round(pl_['p']['alt_m']))
            mesh = 'SM_HTS_Sign_Town_' + slug(pl_['name'])
            signs.append(dict(mesh=mesh, type='town', x=round(sp['x'], 2), y=round(sp['y'], 2), z=round(sp['z'], 2), yaw_deg=round(sp['yaw'], 1),
                              lines=[pl_['name'].upper(), 'ALT. %d m' % alt], w=lay['w'], h=lay['h'], cap=lay['cap'], place=pl_['name'], road=uid,
                              ref=r['ref'], before_m=round(sp['s'], 1), lateral_m=round(sp['L'], 2)))
            stats['entry placed'] += 1
    # ---------------------------------------------------------------- route shields: after a junction where two numbered routes meet, one per route
    log('--- route shields')
    for J in sorted({s['junction'] for s in signs if s['type'] == 'dir'}):
        jn = net.J[J]
        byref = collections.defaultdict(list)
        for (u, side) in [tuple(a) for a in jn['arms']]:
            r = net.roads[u]
            if r['cls'] <= 1 and r['ref']: byref[r['ref']].append((u, side))
        if len(byref) < 2: continue
        for ref, arms in sorted(byref.items()):
            arms.sort(key=lambda a: -net.roads[a[0]]['len'])
            for (u, side) in arms[:2]:
                if net.roads[u]['len'] < 90.0: continue
                pieces = walk(net, J, u, side, 260.0)
                if not pieces: continue
                ch = make_chain(pieces, extra_first=(jn['x'], jn['y'], jn['z']))
                lay = route_shield_layout(ref)
                sp = pl.search(ch, 0.0, +1, ROUTE_RANGE, ROUTE_RANGE2, ROUTE_PREF, lay['w'], posts=1)
                if sp is None:
                    stats['route: no valid verge spot'] += 1
                    unplaced.append(dict(type='route', junction=J, ref=ref, road=u)); continue
                pl.add(sp['x'], sp['y'])
                signs.append(dict(mesh='SM_HTS_Sign_Route_' + slug(ref), type='route', x=round(sp['x'], 2), y=round(sp['y'], 2), z=round(sp['z'], 2), yaw_deg=round(sp['yaw'], 1),
                                  lines=[ref], w=lay['w'], h=lay['h'], cap=lay['cap'], junction=J, road=u, ref=ref, after_m=round(sp['s'], 1), lateral_m=round(sp['L'], 2)))
                stats['route placed'] += 1
                break
    # ---------------------------------------------------------------- write
    os.makedirs(args['out'], exist_ok=True)
    signs.sort(key=lambda s: (s['type'], s['mesh'], s['x'], s['y']))
    json.dump(signs, open(os.path.join(args['out'], 'kumaon_signs.json'), 'w'), indent=0)
    inst = collections.defaultdict(list)
    for s in signs: inst[s['mesh']].append([s['x'], s['y'], s['z'], s['yaw_deg']])
    json.dump(inst, open(os.path.join(args['out'], 'kumaon_signs_instances.json'), 'w'))
    spec = {}
    for s in signs:
        if s['mesh'] in spec: continue
        spec[s['mesh']] = dict(name=s['mesh'], type=s['type'], w=s['w'], h=s['h'], cap=s['cap'], lines=s['lines'],
                               dests=s.get('dests'), ref=s.get('ref'), place=s.get('place'))
    os.makedirs(os.path.dirname(args['spec']), exist_ok=True)
    json.dump(list(spec.values()), open(args['spec'], 'w'), indent=0)
    if args['spec_copy']:
        json.dump(list(spec.values()), open(os.path.join(args['out'], 'kumaon_signs_spec.json'), 'w'), indent=0)
    json.dump(unplaced, open(os.path.join(os.path.dirname(args['spec']), 'signs_unplaced.json'), 'w'), indent=0)
    names = collections.Counter(d['name'] for s in signs if s['type'] == 'dir' for d in s['dests'])
    bytype = collections.Counter(s['type'] for s in signs)
    summary = dict(signs=len(signs), by_type=dict(bytype), distinct_meshes=len(spec), destinations=dict(names.most_common()), stats=dict(stats), failures=dict(pl.fail),
                   net=args['net'], ground=args['ground'], km_scale=K, free_ends_bridged=net.nvirt)
    json.dump(summary, open(os.path.join(os.path.dirname(args['spec']), 'signs_summary.json'), 'w'), indent=1)
    log('signs: %d placed, %d distinct meshes' % (len(signs), len(spec)))
    log(dict(stats)); log('placement failures (counted per tried candidate):', dict(pl.fail))
    log('time %.1f s' % (time.time() - t0))
    return signs, net, places


if __name__ == '__main__':
    run(sys.argv[1:])
