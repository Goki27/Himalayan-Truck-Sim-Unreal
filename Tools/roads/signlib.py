"""Sign library (offline, numpy only): the network, the carved ground, rivers / lakes, road chains and the verge search that put a sign on the LEFT verge of a road.
Region independent: nothing here knows Kumaon. Used by Tools/roads/gen_sign_manifest.py (the generator) and verify_signs.py.
Coordinates: game metres, x east, y south, z up (= Unreal axes / 100); one game metre = H_SCALE real metres."""
import collections, heapq, json, math, os, re, sys, time
import numpy as np

H_SCALE = 19.0
SHOULDER = {0: 1.5, 1: 1.5, 2: 1.5, 3: 1.0, 4: 0.6, 5: 0.0}          # Tools/roads/roadspec.py: paved shoulder per road class (0 NH, 1 SH, 2 MDR, 3 ODR, 4 VIL, 5 TRK)
LS_N = 8129; LS_CORNER = -8128.0; LS_QUAD = 2.0                       # one region = 8129 x 8129 landscape vertices of 2 m centred on the region centre

# ---- placement rules (the generator may override any of them: signlib.CLEAR_EDGE = ...)
POST_SINK = 1.6               # the posts reach this far below the pivot (buried), so one post may stand a little lower than the other
POST_INSET = 0.55             # post axis this far in from the board end (the kit uses the same value)
CLEAR_EDGE = 3.0              # nearest part of a sign to any road edge (m)
CLEAR_MARGIN = 0.03           # the placer asks for this much more: positions are stored to the centimetre
DIR_RANGE = (80.0, 150.0); DIR_PREF = 100.0; DIR_RANGE2 = (55.0, 230.0)
ROUTE_RANGE = (45.0, 100.0); ROUTE_PREF = 60.0; ROUTE_RANGE2 = (35.0, 160.0)
ENTRY_PREF = {1: 170.0, 2: 130.0, 3: 100.0}
MIN_SIGN_SPACING = 28.0
WATER_CLEAR = 1.5             # the board footprint keeps this far from the edge of a river and out of every lake
MIN_LINE_KM = 1.5             # real km: shorter lines are dropped
DIR_SPACING = 140.0           # two direction boards facing the same way keep this distance (m)
DIR_CELL_MAX = 4              # at most this many direction boards in one 500 m cell
DETOUR_CAP = 2.6              # a line is never longer than this times the straight-line distance (a network with holes makes absurd routes)
FOOT_DIFF_MAX = 1.3           # height difference between the two posts' feet (the posts are buried POST_SINK m deep)
VERGE_ABOVE = 1.0             # a foot may stand at most this far above the ground at the road edge (cut face)
VERGE_BELOW = 1.6             # ... and at most this far below it (fill slope / drop)
BOARD_BOTTOM = 2.2            # board bottom edge above the pivot
FOOT_CLEAR = 1.3              # the ground inside the board footprint may rise this far above the lowest foot (board bottom is 2.2 m up)
MAX_TOE_DEG = 14.0
CLS_PEN = {0: 0.0, 1: 3.0, 2: 8.0, 3: 25.0}   # attaching a place to a road: distance + this penalty per class (the better road wins within a few metres)


def log(*a):
    print(*a, flush=True)

def norm_ref(s):
    s = (s or '').strip().upper().split(';')[0].strip()
    m = re.match(r'^(NH|SH)[\s\-]*0*(\d+)\s*([A-Z]?)$', s)
    return '%s %s%s' % (m.group(1), m.group(2), m.group(3)) if m else None


class Net:
    def __init__(self, net_path, roads_meta=None, defer_refs=False):
        t0 = time.time()
        d = json.load(open(net_path, encoding='utf-8'))
        self.roads = {}
        for r in d['roads']:
            P = np.asarray(r['pts'], np.float64)
            cum = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(P[:, :2], axis=0).T))]) if len(P) > 1 else np.zeros(1)
            self.roads[r['uid']] = dict(uid=r['uid'], cls=r['cls'], width=r['width'], struct=bool(r.get('bridge') or r.get('tunnel')), P=P, cum=cum, len=float(cum[-1]),
                                        ref=norm_ref(r.get('ref')), name=r.get('name') or '', real_m=r.get('real_m'))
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
        # refs: the prepared roads carry them ('ref'), or a meta file by uid (roads list with uid / ref / name, e.g. kumaon_roads.json); the rest: caller (OSM matcher), then inherit_refs()
        if roads_meta:
            for m in json.load(open(roads_meta, encoding='utf-8'))['roads']:
                r = self.roads.get(m['uid'])
                if r is not None and not r['ref']:
                    r['ref'] = norm_ref(m.get('ref'))
                    if not r['name']: r['name'] = m.get('name') or ''
        if not defer_refs: self.inherit_refs()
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
            va, vb = dd + arc, dd + o['len'] - arc
            D = self.dijkstra([(n, 0.0)], limit=2.0 * max(va, vb) + 80.0)       # anything beyond the limit is 'much farther' than the virtual edge anyway
            if not (va < 0.5 * D[na] - 20.0 or vb < 0.5 * D[nb_] - 20.0): continue
            self.adj[n].append((na, va, -1)); self.adj[na].append((n, va, -1))
            self.adj[n].append((nb_, vb, -1)); self.adj[nb_].append((n, vb, -1))
            nb += 1
        self.nvirt = nb
        log('routing: %d free road ends bridged (virtual edges, <= %.0f m)' % (nb, max_gap))

    def dijkstra(self, seeds, limit=None):
        """Shortest distances (game m) from the seed nodes [(node, start distance)] over the real roads and the virtual bridges; nodes farther than `limit` stay inf."""
        D = np.full(self.nn, np.inf)
        h = [(d, n) for n, d in seeds]
        heapq.heapify(h)
        while h:
            d, n = heapq.heappop(h)
            if d >= D[n]: continue
            if limit is not None and d > limit: break
            D[n] = d
            for (m, L, e) in self.adj[n]:
                if d + L < D[m]: heapq.heappush(h, (d + L, m))
        return D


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


class Water:
    """Rivers (a list of {pts: [[x, y, z, width], ...]}) and lakes (a list of {pts: [[x, y], ...]}) in game metres: nothing stands in the water. Both optional."""
    def __init__(self, rivers_path=None, lakes_path=None):
        if isinstance(rivers_path, list): rivers = rivers_path
        else: rivers = json.load(open(rivers_path, encoding='utf-8'))['rivers'] if rivers_path and os.path.exists(rivers_path) else []
        A = []; B = []; H = []
        for r in rivers:
            P = np.asarray(r['pts'], np.float64)
            for k in range(len(P) - 1):
                A.append(P[k, :2]); B.append(P[k + 1, :2]); H.append(0.25 * (P[k, 3] + P[k + 1, 3]))        # half the mean width
        self.A = np.asarray(A).reshape(-1, 2); self.B = np.asarray(B).reshape(-1, 2); self.H = np.asarray(H)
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
        for lk in (lakes_path if isinstance(lakes_path, list) else (json.load(open(lakes_path, encoding='utf-8'))['lakes'] if lakes_path and os.path.exists(lakes_path) else [])):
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


class Placer:
    def __init__(self, net, ground, water=None):
        self.net = net; self.g = ground; self.water = water if water is not None else Water()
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
        if clr.min() < CLEAR_EDGE + CLEAR_MARGIN:
            self.fail['road edge < 3 m'] += 1; return None
        if posts == 2:
            pp = np.array([piv + rt * (w / 2 - POST_INSET), piv - rt * (w / 2 - POST_INSET)])
        else:
            pp = np.array([piv])
        zp = self.g.at(pp[:, 0], pp[:, 1])
        zf = self.g.at(foot2[:, 0], foot2[:, 1])
        zr = float(self.g.at(Q[0] + left[0] * (ch.half[i] + 0.3), Q[1] + left[1] * (ch.half[i] + 0.3)))
        if self.water.river_clearance(foot2) < WATER_CLEAR:    # never in a river, and not closer than WATER_CLEAR to its edge (also where the river band overlaps the road)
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


def arrow_of(theta):
    """theta: signed turn angle in degrees, + right (game axes), 0 straight on -> arrow code."""
    a = abs(theta)
    if a < 22: return 'U'
    if a < 62: return 'UR' if theta > 0 else 'UL'
    return 'R' if theta > 0 else 'L'


def slug(s):
    return re.sub(r'[^A-Za-z0-9]', '', s)
