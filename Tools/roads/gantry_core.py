"""Gantry placement core (offline, numpy only), shared by Tools/roads/place_gantries.py (Kumaon, one FBX per gantry) and Tools/roads/gen_gantries.py (any region, kit based).
Nothing here knows a map: the callers pass the network (Net of place_signs.py or signlib.py: same names), the carved ground, the water and the existing signs.

A gantry = two legs, one on each verge, and a truss over the carriageway with one or two boards. Frame of the placement: pivot on the ROAD CENTRE LINE, yaw_deg = direction the board face points to =
atan2(dy, dx) in game axes (x east, y south, = Unreal yaw), the face points back at the approaching traffic, t = -f is the travel direction, left = (t_y, -t_x) the driver's left, the driver's right
rt = (f_y, -f_x) = the +Y of a mesh whose face is +X. Legs at pivot -+ rt * span / 2.
Rules (producer task 2026-10-21): the legs stand >= 3.0 m clear of the road edge (edge = width / 2 + shoulder), the truss is >= 5.5 m above the carriageway, the gantry stands 150-260 m before the junction,
BOTH legs pass the roadside-board checks (no road / pad within 3 m, on the carved ground and not in a cut face, no river / lake, span not on or within 12 m of a bridge or tunnel), the road is nearly straight
(< 15 deg of turn over 40 m) and no other road, junction pad or sign stands under or within 15 m of the span.
Extra rules: the two legs within FOOT_DIFF_MAX of each other, the approach road goes on >= UPSTREAM_MIN behind the gantry, the road 40-120 m before it is within SIGHT_DEG of the gantry axis, the terrain does not
hide the lower boards from a driver LOS_BACK m before, gantries >= GANTRY_SPACING apart; optional: legs keep clear of building centres (set_obstacles)."""
import collections, math
import numpy as np

# ---------------------------------------------------------------- gantry rules
CLEAR_EDGE = 3.0              # every point of a leg footprint stays this far from the edge of ANY road (carriageway + paved shoulder, junction pads as discs)
LEG_HALF = 0.30               # leg footprint = a square of 2 * LEG_HALF (the leg tube itself is thinner)
LEG_OFFSET = 3.5              # leg axis = road half width (incl. shoulder) + this: 3.0 clear + footprint + margin
SPAN_STEP = 0.5
AHEAD = (150.0, 260.0)        # station before the junction (m)
AHEAD_PREF = 200.0
STRAIGHT_DEG = 15.0           # the rule: the road turns less than this over STRAIGHT_LEN (the verifiers use this value)
STRAIGHT_PLACE = 13.0         # the placer keeps a margin below the rule
STRAIGHT_LEN = 40.0
OTHER_CLEAR = 15.0            # no other road edge, junction pad or sign within this of the span
STRUCT_CLEAR = 12.0           # no bridge / tunnel within this of the gantry (span, legs, pivot)
GANTRY_SPACING = 250.0        # two gantries keep this distance
UPSTREAM_MIN = 150.0          # the approach road continues at least this far behind the gantry (a stub that ends in the open is no approach)
SIGHT_DEG = 40.0              # the road 40-120 m before the gantry runs within this angle of the gantry axis (the board is seen from afar)
LOS_BACK = 80.0               # a driver in the left lane this far before the gantry (eye 2.3 m above the road) sees the lower part of the boards over the terrain
TOUCH_M = 2.5                 # chain only: a road end this close to the end of the chain continues it (the prepared network has ends that touch without a junction)
LEG_SINK = 2.0                # the legs reach this far below the pivot (the mesh)
LEG_BURY = 0.4                # a leg must stand at least this deep in the ground
VERGE_ABOVE = 1.0             # ground at a leg may be this much above the ground at the road edge on its side (cut face)         (= signlib / place_signs)
VERGE_BELOW = 1.6             # ... and this much below it (fill slope / drop)
LEG_RING = 0.8                # ground inside one leg footprint varies at most this much
FOOT_DIFF_MAX = 1.3           # the two legs stand within this height difference (the same rule as the two posts of a roadside board)
WATER_CLEAR = 1.5             # leg footprint keeps this far from the edge of a river
ROAD_SINK = 0.45              # the carved ground lies this far under the road surface (carve.py SINK_M): the pivot z is the GROUND at the road centre line
BOARD_BOTTOM = 6.1            # lowest board edge above the pivot = BOARD_BOTTOM - ROAD_SINK = 5.65 m above the road surface (the rule asks for >= 5.5 m)
TRUSS_H = 0.85                # top chord axis above the bottom chord axis
HANG = 0.14                   # bottom chord axis above the top edge of the boards
H_CAR_EYE = 2.3               # driver's eye above the road surface (truck cab)
BETWEEN_R = None              # None = rule off (Kumaon). Else: a junction with >= 3 arms and a pad radius >= this (a "big" junction) may not lie on the road between the gantry and ITS junction
BETWEEN_SKIP = 45.0           # ... except those within this of the end of the chain (they belong to the same junction complex)


def span_for(half):
    """Leg axis to leg axis distance (m) for a road whose edge is `half` m from the centre line (half = width / 2 + shoulder)."""
    return math.ceil(2.0 * (half + LEG_OFFSET) / SPAN_STEP - 1e-9) * SPAN_STEP


# ================================================================================ geometry helpers
def _pt_seg(pt, S0, S1):
    s = S1 - S0
    L2 = np.maximum((s * s).sum(-1), 1e-12)
    t = np.clip(((pt - S0) * s).sum(-1) / L2, 0.0, 1.0)
    q = S0 + t[..., None] * s
    return np.hypot(*np.moveaxis(pt - q, -1, 0))


def seg_seg_dist(P, Q, A, B):
    """Distance from the segment P-Q to each segment A[k]-B[k] (2D). A, B: (n, 2). Crossing segments give 0."""
    P = np.asarray(P, np.float64); Q = np.asarray(Q, np.float64)
    d1 = Q - P
    d2 = B - A
    def cross2(u, v): return u[..., 0] * v[..., 1] - u[..., 1] * v[..., 0]
    o1 = cross2(d1[None], A - P[None]); o2 = cross2(d1[None], B - P[None])
    o3 = cross2(d2, P[None] - A); o4 = cross2(d2, Q[None] - A)
    inter = (o1 * o2 < 0) & (o3 * o4 < 0)
    Pb = np.broadcast_to(P, A.shape); Qb = np.broadcast_to(Q, A.shape)
    d = np.minimum(np.minimum(_pt_seg(A, Pb, Qb), _pt_seg(B, Pb, Qb)), np.minimum(_pt_seg(Pb, A, B), _pt_seg(Qb, A, B)))
    d[inter] = 0.0
    return d


def local_idx(net, c, rad):
    """Indices of the network segments (and junction discs) that can lie within rad of point c (64 m cell index)."""
    gx, gy = int(c[0] // net.CELL), int(c[1] // net.CELL)
    r = int(rad // net.CELL) + 1
    out = []
    for a in range(-r, r + 1):
        for b in range(-r, r + 1):
            v = net.cells.get((gx + a, gy + b))
            if v is not None: out.append(v)
    return np.unique(np.concatenate(out)) if out else np.zeros(0, np.int64)


def chain_pt(ch, u):
    """Position (x, y) on the chain at station u (linear interpolation)."""
    return np.array([np.interp(u, ch.u, ch.P[:, 0]), np.interp(u, ch.u, ch.P[:, 1])])


def turn_deg(ch, u0, length=STRAIGHT_LEN, parts=4):
    """Largest heading difference (deg) between any two chords of length/parts m inside [u0 - length/2, u0 + length/2]."""
    us = np.linspace(u0 - length / 2, u0 + length / 2, parts + 1)
    pts = np.array([chain_pt(ch, u) for u in us])
    v = np.diff(pts, axis=0)
    h = np.degrees(np.arctan2(v[:, 1], v[:, 0]))
    dh = np.abs((h[:, None] - h[None, :] + 180.0) % 360.0 - 180.0)
    return float(dh.max())


def dist_pts_seg(pts, P, Q):
    d = Q - P; L2 = max(float(d @ d), 1e-12)
    t = np.clip(((pts - P) @ d) / L2, 0.0, 1.0)
    q = P[None] + t[:, None] * d[None]
    return np.hypot(*(pts - q).T)


# ================================================================================ the road chain (the road a gantry stands on, in travel order)
_ENDS = {}


def road_ends(net):
    """(x, y, uid, side) of both ends of every NH / SH road: the touching-ends index for the chain."""
    if id(net) not in _ENDS:
        E = [(r['P'][0, 0], r['P'][0, 1], u, 0) for u, r in net.roads.items() if r['cls'] <= 1] + [(r['P'][-1, 0], r['P'][-1, 1], u, 1) for u, r in net.roads.items() if r['cls'] <= 1]
        _ENDS[id(net)] = (np.array([[e[0], e[1]] for e in E]), [(e[2], e[3]) for e in E])
    return _ENDS[id(net)]


def extended_walk(lib, net, J, A, max_len):
    """lib.walk from the junction arm A, continued through NH / SH road ends that touch the end of the chain (< TOUCH_M) without being a junction of the prepared network
    and that carry on within 40 deg of the way we came. Returns the list of pieces."""
    pieces = lib.walk(net, J, A[0], A[1], max_len)
    if not pieces: return pieces
    xy, ids = road_ends(net)
    total = sum(float(np.hypot(*np.diff(p[1][:, :2], axis=0).T).sum()) for p in pieces)
    used = {p[0] for p in pieces}
    while total < max_len:
        P = pieces[-1][1]
        if len(P) < 2: break
        e = P[-1, :2]; v0 = e - P[max(0, len(P) - 8), :2]; n0 = math.hypot(*v0)
        if n0 < 1e-6: break
        v0 = v0 / n0
        best = None
        for k in np.where(np.hypot(*(xy - e[None]).T) < TOUCH_M)[0]:
            u2, s2 = ids[k]
            if u2 in used: continue
            dw = net.arm_dir(u2, s2)
            dev = abs(math.degrees(math.atan2(v0[0] * dw[1] - v0[1] * dw[0], v0[0] * dw[0] + v0[1] * dw[1])))
            if dev <= 40.0 and (best is None or dev < best[0]): best = (dev, u2, s2)
        if best is None: break
        more = lib.walk(net, None, best[1], best[2], max_len - total)
        if not more: break
        pieces += more; used |= {p[0] for p in more}
        total += sum(float(np.hypot(*np.diff(p[1][:, :2], axis=0).T).sum()) for p in more)
    return pieces


def build_chain(lib, net, J, A, max_len=420.0):
    """The approach road of junction J (arm A = (uid, side)) as one polyline in travel order, ending at the junction centre."""
    jn = net.J[J]
    pieces = extended_walk(lib, net, J, A, max_len)
    if not pieces: return None
    return lib.reverse_chain(lib.make_chain(pieces, extra_first=(jn['x'], jn['y'], jn['z'])))


def junction_size(net, J):
    w = {0: 3.0, 1: 2.0, 2: 1.0}
    return sum(w.get(net.roads[u]['cls'], 0.5) for u, s in net.J[J]['arms'])


# ================================================================================ the placer
class GantryPlacer:
    def __init__(self, net, ground, signs, water):
        self.net = net; self.g = ground; self.water = water
        self.signs = signs
        self.SX = np.array([[s['x'], s['y']] for s in signs]) if signs else np.zeros((0, 2))
        self.SW = np.array([s['w'] * 0.5 if s['type'] != 'route' else 0.4 for s in signs]) if signs else np.zeros(0)
        self.struct_seg = np.array([u >= 0 and net.roads[int(u)]['struct'] for u in net.SU])
        self.fail = collections.Counter()
        self.placed = []
        self.obst = None; self.obst_r = 0.0
        self._big = None; self._big_r = None

    def big_junctions(self):
        """(centres (n, 2), pad radii (n,)) of the junctions with >= 3 arms and a pad radius >= BETWEEN_R."""
        if self._big is None or self._big_r != BETWEEN_R:
            J = self.net.J
            idx = [k for k, jn in enumerate(J) if len(jn['arms']) >= 3 and jn.get('r', 0.0) >= BETWEEN_R]
            self._big = (np.array([[J[k]['x'], J[k]['y']] for k in idx], np.float64).reshape(-1, 2), np.array([J[k]['r'] for k in idx], np.float64)); self._big_r = BETWEEN_R
        return self._big

    def big_junction_between(self, ch, ui):
        """True if a big junction (BETWEEN_R) lies on the road between the chain station ui and the end of the chain (the junction the gantry announces)."""
        bxy, br = self.big_junctions()
        if not len(br): return False
        w = ch.u >= ui
        wp = ch.P[w, :2]
        if len(wp) < 2: return False
        lo = wp.min(axis=0) - 30.0; hi = wp.max(axis=0) + 30.0
        sel = (bxy[:, 0] >= lo[0]) & (bxy[:, 0] <= hi[0]) & (bxy[:, 1] >= lo[1]) & (bxy[:, 1] <= hi[1])
        if not sel.any(): return False
        c = bxy[sel]; r = br[sel]
        end = ch.P[-1, :2]
        keep = np.hypot(*(c - end[None]).T) > BETWEEN_SKIP
        if not keep.any(): return False
        c = c[keep]; r = r[keep]
        d = _pt_seg(c[:, None, :], wp[None, :-1, :], wp[None, 1:, :]).min(axis=1)
        return bool((d <= r + 4.0).any())

    def set_obstacles(self, xy, radius):
        """Building centres (n, 2): a leg footprint keeps `radius` m from each of them."""
        self.obst_r = float(radius)
        cells = collections.defaultdict(list)
        xy = np.asarray(xy, np.float64)
        for k in range(len(xy)): cells[(int(xy[k, 0] // 64), int(xy[k, 1] // 64))].append(k)
        self.obst = (xy, {c: np.asarray(v) for c, v in cells.items()})

    def near_obstacle(self, pts):
        xy, cells = self.obst
        c = pts.mean(axis=0); gx, gy = int(c[0] // 64), int(c[1] // 64)
        idx = [cells[(gx + a, gy + b)] for a in (-1, 0, 1) for b in (-1, 0, 1) if (gx + a, gy + b) in cells]
        if not idx: return False
        q = xy[np.concatenate(idx)]
        return bool((np.hypot(q[:, None, 0] - pts[None, :, 0], q[:, None, 1] - pts[None, :, 1]) < self.obst_r).any())

    # ---------------------------------------------------------------- one candidate
    def eval(self, ch, i, replaces_idx=None):
        """Test a gantry at chain sample i (pivot on the centre line). Returns None (the first failing rule is counted) or a dict."""
        net = self.net
        Q = ch.P[i, :2]
        ui = float(ch.u[i])
        if ch.struct[i]: self.fail['bridge / tunnel'] += 1; return None
        if ch.cls[i] > 1: self.fail['road class below SH'] += 1; return None
        a = chain_pt(ch, ui - 10.0); b = chain_pt(ch, ui + 10.0)
        v = b - a; n = math.hypot(*v)
        t = v / n if n > 1e-6 else ch.T[i]
        left = np.array([t[1], -t[0]])
        half = float(ch.half[i])
        S = span_for(half)
        trn = turn_deg(ch, ui)
        if trn >= STRAIGHT_PLACE: self.fail['road bends (>= %.0f deg over 40 m)' % STRAIGHT_PLACE] += 1; return None
        if ui < UPSTREAM_MIN: self.fail['road ends < 150 m behind the gantry'] += 1; return None
        if BETWEEN_R is not None and self.big_junction_between(ch, ui): self.fail['another big junction between the gantry and its junction'] += 1; return None
        a0 = chain_pt(ch, ui - 120.0); b0 = chain_pt(ch, ui - 40.0); vv = b0 - a0; nn_ = math.hypot(*vv)
        if nn_ < 1e-6 or math.degrees(math.acos(float(np.clip((vv / nn_) @ t, -1, 1)))) > SIGHT_DEG: self.fail['bend within 120 m before the gantry (hidden)'] += 1; return None
        if not self.los_clear(ch, ui, Q, left, half): self.fail['terrain hides the boards from %.0f m before' % LOS_BACK] += 1; return None
        PL = Q + left * (S / 2); PR = Q - left * (S / 2)
        k = LEG_HALF
        off = np.array([(sx * k, sy * k) for sx in (-1, 0, 1) for sy in (-1, 0, 1)])
        def foot(Pc): return Pc[None] + off[:, 0:1] * t[None] + off[:, 1:2] * left[None]
        FL = foot(PL); FR = foot(PR)
        if min(net.clearance(FL).min(), net.clearance(FR).min()) < CLEAR_EDGE: self.fail['leg within 3 m of a road edge'] += 1; return None
        # ---- structures: span (pivot + both legs lie on it) keeps STRUCT_CLEAR from every bridge / tunnel (centre line distance)
        c = 0.5 * (PL + PR)
        idx = local_idx(net, c, S / 2 + STRUCT_CLEAR + 30.0)
        if len(idx):
            ms = self.struct_seg[idx]
            if ms.any():
                si = idx[ms]
                if seg_seg_dist(PL, PR, net.SA[si], net.SB[si]).min() < STRUCT_CLEAR: self.fail['within 12 m of a bridge / tunnel'] += 1; return None
        # ---- other roads, junction pads and signs: >= OTHER_CLEAR from the span
        window = (ch.u >= ui - 90.0) & (ch.u <= ui + 90.0)
        own_uids = set(int(x) for x in ch.uid[window] if x >= 0)
        wp = ch.P[window, :2]
        if len(idx):
            mi = 0.5 * (net.SA[idx] + net.SB[idx])
            own = np.zeros(len(idx), bool)
            for kk in np.where(net.SU[idx] >= 0)[0]:
                if int(net.SU[idx[kk]]) in own_uids and np.hypot(*(wp - mi[kk][None]).T).min() <= 2.5: own[kk] = True      # the carriageway under the span itself
            oth = idx[~own]
            if len(oth):
                d = seg_seg_dist(PL, PR, net.SA[oth], net.SB[oth]) - net.SH[oth]
                m = int(np.argmin(d))
                if d[m] < OTHER_CLEAR:
                    self.fail['other junction pad within 15 m' if net.SU[oth[m]] < 0 else 'other road within 15 m'] += 1
                    return None
        if len(self.SX):
            dsx = dist_pts_seg(self.SX, PL, PR) - self.SW
            if replaces_idx is not None: dsx[replaces_idx] = 1e9
            if dsx.min() < OTHER_CLEAR: self.fail['other sign within 15 m'] += 1; return None
        # ---- water
        rr = self.water.river_clearance(Q[None])
        rv = min(self.water.river_clearance(FL), self.water.river_clearance(FR))
        if rv < min(WATER_CLEAR, rr + 0.5): self.fail['leg in a river'] += 1; return None
        if self.water.in_lake(FL) or self.water.in_lake(FR): self.fail['leg in a lake'] += 1; return None
        # ---- buildings
        if self.obst is not None and (self.near_obstacle(FL) or self.near_obstacle(FR)): self.fail['leg near a building'] += 1; return None
        # ---- ground: legs on the carved ground, not in a cut face, not on a drop
        zc = float(self.g.at(Q[0], Q[1]))
        zl = []
        for Pc, Fc, sgn in ((PL, FL, +1.0), (PR, FR, -1.0)):
            zf = self.g.at(Fc[:, 0], Fc[:, 1])
            ze = float(self.g.at(Q[0] + left[0] * sgn * (half + 0.3), Q[1] + left[1] * sgn * (half + 0.3)))      # ground at the road edge on this side
            if zf.max() - zf.min() > LEG_RING: self.fail['ground uneven under a leg'] += 1; return None
            if zf.max() - ze > VERGE_ABOVE: self.fail['leg in a cut face (ground above road)'] += 1; return None
            if ze - zf.min() > VERGE_BELOW: self.fail['leg on a drop (ground below road)'] += 1; return None
            if zc - zf.min() > LEG_SINK - LEG_BURY: self.fail['leg too far below the pivot'] += 1; return None
            zl.append(float(zf.mean()))
        if abs(zl[0] - zl[1]) > FOOT_DIFF_MAX: self.fail['legs differ in height'] += 1; return None
        yaw = math.degrees(math.atan2(-t[1], -t[0]))
        return dict(x=float(Q[0]), y=float(Q[1]), z=zc, zroad=float(ch.P[i, 2]), yaw=yaw, S=S, half=half, t=t, left=left, PL=PL, PR=PR, zl=zl[0], zr=zl[1], i=i, u=ui, turn=trn, uid=int(ch.uid[i]))

    def los_clear(self, ch, ui, Q, left, half):
        """Line of sight (terrain only) from the driver's eye LOS_BACK m before the gantry to the lower part of the boards."""
        width = 2.0 * (half - 1.5)
        lane = (0.375 if width >= 10.0 else 0.25) * width
        c0 = -width / 4.0 if width >= 10.0 else 0.0
        tgt = Q + (-left) * c0
        zc = float(self.g.at(Q[0], Q[1]))
        ztgt = zc + BOARD_BOTTOM + 0.5
        ue = ui - LOS_BACK
        a = chain_pt(ch, ue - 5.0); b = chain_pt(ch, ue + 5.0); v = b - a; n = math.hypot(*v)
        if n < 1e-6: return False
        t = v / n
        pe = chain_pt(ch, ue) + np.array([t[1], -t[0]]) * lane
        ze = float(np.interp(ue, ch.u, ch.P[:, 2])) + H_CAR_EYE
        d = float(np.hypot(*(tgt - pe)))
        m = max(int(d / 2.0), 2)
        f = np.linspace(0.0, 1.0, m + 1)[1:-1]
        xs = pe[0] + (tgt[0] - pe[0]) * f; ys = pe[1] + (tgt[1] - pe[1]) * f
        zl = ze + (ztgt - ze) * f
        return bool(np.all(self.g.at(xs, ys) + 0.5 <= zl))

    def search(self, ch, rng=AHEAD, pref=AHEAD_PREF, step=2.0, replaces_idx=None):
        """The chain ends at the junction (ch.u[-1]). Tries every station 150-260 m before it and returns the best valid spot: nearest to `pref`, straightest road
        (cost = |s - pref| / 30 + turn / 3). None if there is none."""
        best = None
        for s in np.arange(rng[0], rng[1] + 1e-6, step):
            u = ch.u[-1] - s
            if u < 22.0: self.fail['chain too short'] += 1; continue
            i = int(np.argmin(np.abs(ch.u - u)))
            sp = self.eval(ch, i, replaces_idx)
            if sp is None: continue
            if any(math.hypot(sp['x'] - px, sp['y'] - py) < GANTRY_SPACING for (px, py) in self.placed): self.fail['too close to another gantry'] += 1; continue
            sp['s'] = float(ch.u[-1] - ch.u[i])
            sp['cost'] = abs(sp['s'] - pref) / 30.0 + sp['turn'] / 3.0
            if best is None or sp['cost'] < best['cost']: best = sp
        return best
