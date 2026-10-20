"""Closes the gaps in the road network: two road ends that face each other across a short gap (a highway cut by the overlap removal, a link between
two nodes that was dropped) are joined by a connector road, so a truck can drive on instead of finding the road stopping in a field.

Works on the road list of finalize_roads.py (dicts with 'pts' [x, y, z], 'a' / 'b' end node keys, 'cls', 'width', ...). A free end is an end whose node
key is used by no other road end. Candidate pairs: ends of two different roads, distance 0.5 .. MAX_GAP_M[class], each end pointing within FACE_COS of the
other (the roads head for one another), heights compatible with the class's grade over the gap. Greedy by score (distance, misalignment), every end
used at most once. The connector is a cubic Hermite curve that leaves both ends in their own direction, so the joint is smooth; its attributes are
those of the better road (lower class number, then the longer one).
Usage inside the pipeline:  roads, n = bridge_gaps.bridge(roads, grade)"""
import collections, math
import numpy as np

MAX_GAP_M = {0: 90.0, 1: 90.0, 2: 70.0, 3: 40.0, 4: 28.0, 5: 20.0}
FACE_COS = -0.15                  # each end must point within ~100 degrees of the other end: a gap at a corner (two roads meeting at 90 degrees) is bridged by a bend
STRAIGHT_COS = 0.5                # ... and a gap between two ends that nearly face each other by a gentle curve
RMIN_BRIDGE = {0: 11.0, 1: 10.0, 2: 9.0, 3: 8.0, 4: 7.0, 5: 7.0}     # tightest bend a connector may have (m): a corner needs room
GRADE_SLACK = 1.4                 # the connector may be this much steeper than the class's design grade
DZ_BASE_M = 1.2
REGRADE_M = {0: 120.0, 1: 120.0, 2: 100.0}   # a highway gap between two stretches at different heights is closed by regrading both stretches over this length each
REGRADE_COS = 0.7                            # ... when the two ends nearly face each other (the same road, cut by a gap) ...
REGRADE_MAX_GAP_M = 40.0                     # ... across a short gap
REGRADE_SHARE = 0.6                          # ... using this share of the class grade for the climb


def _heading(p, atstart, reach=6.0):
    """Unit direction pointing OUT of the road at the given end, measured over the last ~reach metres."""
    q = np.asarray(p, np.float64)[:, :2]
    if not atstart: q = q[::-1]
    s = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(q, axis=0).T))])
    k = int(min(max(np.searchsorted(s, min(reach, 0.5 * s[-1])), 1), len(q) - 1))
    v = q[0] - q[k]
    return v / max(float(np.hypot(*v)), 1e-9)


def _hermite(ea, eb, ha, hb, d, n):
    """Cubic Hermite curve (n, 2) from end A leaving along ha (outward) to end B arriving against hb (its outward heading)."""
    t = np.linspace(0.0, 1.0, n)[:, None]
    P0, P1 = np.asarray(ea[:2], np.float64), np.asarray(eb[:2], np.float64)
    T0 = ha * d; T1 = -hb * d
    h00 = 2 * t ** 3 - 3 * t ** 2 + 1; h10 = t ** 3 - 2 * t ** 2 + t; h01 = -2 * t ** 3 + 3 * t ** 2; h11 = t ** 3 - t ** 2
    return h00 * P0 + h10 * T0 + h01 * P1 + h11 * T1


def _min_radius(xy):
    """Smallest circumradius (m) over consecutive point triples."""
    a, b, c = xy[:-2], xy[1:-1], xy[2:]
    ab = np.hypot(*(b - a).T); bc = np.hypot(*(c - b).T); ca = np.hypot(*(a - c).T)
    cross = np.abs((b[:, 0] - a[:, 0]) * (c[:, 1] - a[:, 1]) - (b[:, 1] - a[:, 1]) * (c[:, 0] - a[:, 0]))
    r = ab * bc * ca / np.maximum(2.0 * cross, 1e-9)
    return float(r.min()) if len(r) else 1e9


def _fixed(r):
    return bool(r.get('bridge') or r.get('tunnel'))                      # a bridge or tunnel piece keeps its heights


def bridge(roads, grade, max_cls=3, skip=None, uid_base=None, main_any=False, regrade=False, main_only=False):
    """Returns (roads + connectors, number of connectors). `grade` maps class -> design grade. Connector end keys are the keys of the ends they join,
    so the connector and the two roads share a node at each end."""
    deg = collections.Counter()
    for r in roads:
        deg[tuple(r['a'])] += 1; deg[tuple(r['b'])] += 1
    ends = []                                                  # (ri, side, xyz, heading)
    for ri, r in enumerate(roads):
        if len(r['pts']) < 2 or r['cls'] > (max(max_cls, 4) if main_any else max_cls): continue
        for side in (0, 1):
            key = tuple(r['a'] if side == 0 else r['b'])
            if deg[key] != 1: continue
            if skip and (r.get('uid'), side) in skip: continue                # an arm of a junction pad is not a loose end
            p = np.asarray(r['pts'], np.float64)
            ends.append((ri, side, p[0 if side == 0 else -1].copy(), _heading(p, side == 0)))
    G = 100.0
    grid = collections.defaultdict(list)
    for k, (ri, side, e, h) in enumerate(ends): grid[(int(e[0] // G), int(e[1] // G))].append(k)
    cand = []
    for k, (ri, side, e, h) in enumerate(ends):
        cls_a = roads[ri]['cls']
        reach = MAX_GAP_M[0] if main_any else MAX_GAP_M.get(cls_a, 20.0)
        for di in range(-int(reach // G) - 1, int(reach // G) + 2):
            for dj in range(-int(reach // G) - 1, int(reach // G) + 2):
                for m in grid.get((int(e[0] // G) + di, int(e[1] // G) + dj), ()):
                    if m <= k: continue
                    rj, sj, f, hf = ends[m]
                    if rj == ri: continue
                    cls_b = roads[rj]['cls']
                    v = f[:2] - e[:2]; d = float(np.hypot(*v))
                    if main_any:
                        if min(cls_a, cls_b) > 2 and max(cls_a, cls_b) > max_cls: continue                         # a village-lane end pairs only with a main-road end
                        reach_pair = MAX_GAP_M[min(cls_a, cls_b)] if min(cls_a, cls_b) <= 2 else min(MAX_GAP_M.get(cls_a, 20.0), MAX_GAP_M.get(cls_b, 20.0))
                    else:
                        reach_pair = min(reach, MAX_GAP_M.get(cls_b, 20.0))
                    if d < 0.5 or d > reach_pair: continue
                    u = v / d
                    ca = float(h @ u); cb = float(hf @ (-u))
                    if ca < FACE_COS or cb < FACE_COS: continue
                    cl = min(cls_a, cls_b)
                    if main_only and cl > 2: continue                                  # after the quality gate only highway ends are bridged again
                    allow = DZ_BASE_M + grade[cl] * GRADE_SLACK * d
                    if abs(float(f[2]) - float(e[2])) > allow:
                        if not (regrade and cl <= 2 and not _fixed(roads[ri]) and not _fixed(roads[rj]) and d <= REGRADE_MAX_GAP_M and min(ca, cb) >= REGRADE_COS
                                and abs(float(f[2]) - float(e[2])) <= allow + 2.0 * REGRADE_SHARE * grade[cl] * REGRADE_M[cl]): continue
                    if min(ca, cb) < STRAIGHT_COS:                                   # a bend: the connector must be drivable (no loop, no pinch)
                        xy_ = _hermite(e, f, h, hf, d, max(5, int(d / 2.0)))
                        if _min_radius(xy_) < RMIN_BRIDGE.get(cl, 8.0): continue
                    score = d * (1.0 + 0.6 * (1.0 - ca) + 0.6 * (1.0 - cb)) + 4.0 * abs(cls_a - cls_b)
                    cand.append((score, k, m))
    cand.sort()
    # samples of every road (3 m apart) in a hash: a connector that would lie on top of another road is no gap at all (the other road is the way on)
    SG = 32.0
    sg = collections.defaultdict(list)
    for ri, r in enumerate(roads):
        p = np.asarray(r['pts'], np.float64)
        dd = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(p[:, :2], axis=0).T))])
        t = np.arange(0.0, dd[-1] + 1e-6, 3.0)
        rad = float(r['width']) * 0.5 + 1.8
        for x, y in zip(np.interp(t, dd, p[:, 0]), np.interp(t, dd, p[:, 1])): sg[(int(x // SG), int(y // SG))].append((ri, x, y, rad))
    def covered(xy, skip):
        n = 0; tot = 0
        for x, y in xy[2:-2]:
            tot += 1
            gi, gj = int(x // SG), int(y // SG)
            hit = False
            for di in (-1, 0, 1):
                for dj in (-1, 0, 1):
                    for rj, sx, sy, rad in sg.get((gi + di, gj + dj), ()):
                        if rj in skip: continue
                        if math.hypot(sx - x, sy - y) <= rad + 2.0: hit = True; break
                    if hit: break
                if hit: break
            n += hit
        return n / max(tot, 1)
    used = set(); pairs = []
    for score, k, m in cand:
        if k in used or m in used: continue
        ra, sa, ea, ha = ends[k]; rb, sb, eb, hb = ends[m]
        d = float(np.hypot(*(eb[:2] - ea[:2])))
        if d > 12.0:
            tt = np.linspace(0.0, 1.0, max(3, int(d / 3.0) + 1))
            line = np.stack([ea[0] + (eb[0] - ea[0]) * tt, ea[1] + (eb[1] - ea[1]) * tt], 1)
            if covered(line, {ra, rb}) > 0.3: continue
        used.add(k); used.add(m); pairs.append((k, m))
    new = []
    for k, m in pairs:
        ra, sa, ea, ha = ends[k]; rb, sb, eb, hb = ends[m]
        A, B = roads[ra], roads[rb]
        base = A if (A['cls'], -len(A['pts'])) <= (B['cls'], -len(B['pts'])) else B
        d = float(np.hypot(*(eb[:2] - ea[:2])))
        n = max(3, int(math.ceil(d / 4.0)) + 1)
        t = np.linspace(0.0, 1.0, n)[:, None]
        xy = _hermite(ea, eb, ha, hb, d, n)                     # leaves A along its own heading, arrives at B against B's outward heading
        za, zb = float(ea[2]), float(eb[2])
        plain = DZ_BASE_M + grade[min(A['cls'], B['cls'])] * GRADE_SLACK * d
        if regrade and abs(zb - za) > plain:                    # the two stretches meet half way: each is regraded to the mean height over its last stretch
            zm = 0.5 * (za + zb)
            for ri_, sd_, z_end in ((ra, sa, za), (rb, sb, zb)):
                p_ = np.asarray(roads[ri_]['pts'], np.float64)
                s_ = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(p_[:, :2], axis=0).T))]); L_ = float(s_[-1])
                bl = min(REGRADE_M.get(roads[ri_]['cls'], 100.0), 0.7 * L_)
                dist = s_ if sd_ == 0 else (L_ - s_)
                w_ = np.clip(1.0 - dist / max(bl, 1e-6), 0.0, 1.0); w_ = w_ * w_ * (3.0 - 2.0 * w_)
                p_[:, 2] = p_[:, 2] + (zm - z_end) * w_
                roads[ri_]['pts'] = [[round(float(v), 2) for v in q] for q in p_]
            za = zb = zm
        z = za + (zb - za) * (t[:, 0] * t[:, 0] * (3.0 - 2.0 * t[:, 0]))
        r2 = dict(base)
        r2['pts'] = [[round(float(x), 2), round(float(y), 2), round(float(zz), 2)] for (x, y), zz in zip(xy, z)]
        r2['a'] = list(A['a'] if sa == 0 else A['b']); r2['b'] = list(B['a'] if sb == 0 else B['b'])
        r2['max_cut'] = 0.0; r2['max_fill'] = 0.0; r2['real_m'] = round(d, 1)
        r2['tunnel'] = False; r2['bridge'] = False; r2['bridged_gap'] = True
        r2.pop('routed', None); r2.pop('pts0', None); r2.pop('tight', None); r2.pop('structure', None)
        r2['needs_switchbacks'] = False
        if uid_base is not None: r2['uid'] = uid_base + len(new)
        new.append(r2)
    return roads + new, len(new)


# ------------------------------------------------------------------------------------------------ short links and pad joins
SHORT_LINK_M = 14.0              # two free ends this close are joined by a straight link whatever way they point (a missing bit of a T or a corner)
SHORT_LINK_COS = -0.6
PAD_JOIN_M = 22.0                # a free end this close to a junction pad becomes one of its arms
MAX_PAD_ARMS = 6


def _covered_fraction(xy, roads, skip_idx, sg):
    n = 0; tot = 0
    for x, y in xy[1:-1]:
        tot += 1
        gi, gj = int(x // 32.0), int(y // 32.0)
        hit = False
        for di in (-1, 0, 1):
            for dj in (-1, 0, 1):
                for rj, sx, sy, rad in sg.get((gi + di, gj + dj), ()):
                    if rj in skip_idx: continue
                    if math.hypot(sx - x, sy - y) <= rad + 2.0: hit = True; break
                if hit: break
            if hit: break
        n += hit
    return n / max(tot, 1)


def _road_hash(roads):
    sg = collections.defaultdict(list)
    for ri, r in enumerate(roads):
        p = np.asarray(r['pts'], np.float64)
        dd = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(p[:, :2], axis=0).T))])
        t = np.arange(0.0, dd[-1] + 1e-6, 3.0)
        rad = float(r['width']) * 0.5 + 1.8
        for x, y in zip(np.interp(t, dd, p[:, 0]), np.interp(t, dd, p[:, 1])): sg[(int(x // 32.0), int(y // 32.0))].append((ri, x, y, rad))
    return sg


def _link(base, ea, eb, key_a, key_b, uid):
    d = float(np.hypot(*(eb[:2] - ea[:2])))
    n = max(3, int(math.ceil(d / 3.0)) + 1)
    t = np.linspace(0.0, 1.0, n)
    r2 = dict(base)
    r2['pts'] = [[round(float(ea[0] + (eb[0] - ea[0]) * s), 2), round(float(ea[1] + (eb[1] - ea[1]) * s), 2), round(float(ea[2] + (eb[2] - ea[2]) * s), 2)] for s in t]
    r2['a'] = list(key_a); r2['b'] = list(key_b)
    r2['max_cut'] = 0.0; r2['max_fill'] = 0.0; r2['real_m'] = round(d, 1)
    r2['tunnel'] = False; r2['bridge'] = False; r2['bridged_gap'] = True; r2['needs_switchbacks'] = False
    for k in ('routed', 'pts0', 'tight', 'structure'): r2.pop(k, None)
    if uid is not None: r2['uid'] = uid
    return r2


def _regrade_pair(roads, ra, sa, rb, sb, za, zb):
    """Two highway ends that meet at different heights: both stretches are regraded to the mean height over their last REGRADE_M metres. Returns the mean height."""
    zm = 0.5 * (za + zb)
    for ri_, sd_, z_end in ((ra, sa, za), (rb, sb, zb)):
        p_ = np.asarray(roads[ri_]['pts'], np.float64)
        s_ = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(p_[:, :2], axis=0).T))]); L_ = float(s_[-1])
        bl = min(REGRADE_M.get(roads[ri_]['cls'], 100.0), 0.7 * L_)
        dist = s_ if sd_ == 0 else (L_ - s_)
        w_ = np.clip(1.0 - dist / max(bl, 1e-6), 0.0, 1.0); w_ = w_ * w_ * (3.0 - 2.0 * w_)
        p_[:, 2] = p_[:, 2] + (zm - z_end) * w_
        roads[ri_]['pts'] = [[round(float(v), 2) for v in q] for q in p_]
    return zm


def short_links(roads, grade, max_cls=3, skip=None, uid_base=None, regrade=False):
    """Two free ends of different roads within SHORT_LINK_M of each other (and at a compatible height) are joined by a straight link, whatever way
    they point: the missing bit of a T or a corner. Returns (roads + links, count)."""
    deg = collections.Counter()
    for r in roads:
        deg[tuple(r['a'])] += 1; deg[tuple(r['b'])] += 1
    ends = []
    for ri, r in enumerate(roads):
        if len(r['pts']) < 2 or r['cls'] > max_cls: continue
        for side in (0, 1):
            key = tuple(r['a'] if side == 0 else r['b'])
            if deg[key] != 1: continue
            if skip and (r.get('uid'), side) in skip: continue
            p = np.asarray(r['pts'], np.float64)
            ends.append((ri, side, p[0 if side == 0 else -1].copy(), _heading(p, side == 0)))
    G = 32.0
    grid = collections.defaultdict(list)
    for k, (ri, side, e, h) in enumerate(ends): grid[(int(e[0] // G), int(e[1] // G))].append(k)
    cand = []
    for k, (ri, side, e, h) in enumerate(ends):
        for di in (-1, 0, 1):
            for dj in (-1, 0, 1):
                for m in grid.get((int(e[0] // G) + di, int(e[1] // G) + dj), ()):
                    if m <= k: continue
                    rj, sj, f, hf = ends[m]
                    if rj == ri: continue
                    v = f[:2] - e[:2]; d = float(np.hypot(*v))
                    if d < 0.5 or d > SHORT_LINK_M: continue
                    u = v / d
                    if float(h @ u) < SHORT_LINK_COS or float(hf @ (-u)) < SHORT_LINK_COS: continue
                    cl = min(roads[ri]['cls'], roads[rj]['cls'])
                    allow = DZ_BASE_M + grade[cl] * GRADE_SLACK * d
                    if abs(float(f[2]) - float(e[2])) > allow:
                        if not (regrade and cl <= 2 and abs(float(f[2]) - float(e[2])) <= allow + 2.0 * REGRADE_SHARE * grade[cl] * REGRADE_M[cl]): continue      # a highway corner whose two ends meet at different heights
                    cand.append((d + 3.0 * abs(roads[ri]['cls'] - roads[rj]['cls']), k, m))
    cand.sort()
    sg = _road_hash(roads)
    used = set(); new = []
    for score, k, m in cand:
        if k in used or m in used: continue
        ra, sa, ea, ha = ends[k]; rb, sb, eb, hb = ends[m]
        if _covered_fraction(np.array([ea[:2] + (eb[:2] - ea[:2]) * s for s in np.linspace(0, 1, 6)]), roads, {ra, rb}, sg) > 0.3: continue
        A, B = roads[ra], roads[rb]
        base = A if (A['cls'], -len(A['pts'])) <= (B['cls'], -len(B['pts'])) else B
        clk = min(A['cls'], B['cls'])
        if regrade and clk <= 2 and abs(float(eb[2]) - float(ea[2])) > DZ_BASE_M + grade[clk] * GRADE_SLACK * float(np.hypot(*(eb[:2] - ea[:2]))) and not (A.get('bridge') or B.get('bridge') or A.get('tunnel') or B.get('tunnel')):
            zm_ = _regrade_pair(roads, ra, sa, rb, sb, float(ea[2]), float(eb[2]))
            ea = np.array([ea[0], ea[1], zm_]); eb = np.array([eb[0], eb[1], zm_])
        new.append(_link(base, ea, eb, A['a'] if sa == 0 else A['b'], B['a'] if sb == 0 else B['b'], (uid_base + len(new)) if uid_base is not None else None))
        used.add(k); used.add(m)
    return roads + new, len(new)


PAD_REGRADE_M = 40.0             # a highway end this close to a pad at another height is regraded over its last stretch to meet it (join_to_pads regrade=True)


def join_to_pads(roads, junctions, grade, max_cls=3, skip=None, uid_base=None, regrade=False):
    """A free end within PAD_JOIN_M of a junction pad (at a compatible height, heading roughly at it, room for another arm) becomes one more arm of that pad:
    a connector from the end to the pad's edge, appended to the pad's arms ([uid, 1]: its last point is the pad end). Returns (roads + connectors, count)."""
    deg = collections.Counter()
    for r in roads:
        deg[tuple(r['a'])] += 1; deg[tuple(r['b'])] += 1
    pg = collections.defaultdict(list)
    for ji, j in enumerate(junctions): pg[(int(j['x'] // 32.0), int(j['y'] // 32.0))].append(ji)
    sg = _road_hash(roads)
    new = []
    for ri, r in enumerate(roads):
        if len(r['pts']) < 2 or r['cls'] > max_cls: continue
        for side in (0, 1):
            key = tuple(r['a'] if side == 0 else r['b'])
            if deg[key] != 1: continue
            if skip and (r.get('uid'), side) in skip: continue
            p = np.asarray(r['pts'], np.float64)
            e = p[0 if side == 0 else -1]; h = _heading(p, side == 0)
            best = None
            for di in (-1, 0, 1):
                for dj in (-1, 0, 1):
                    for ji in pg.get((int(e[0] // 32.0) + di, int(e[1] // 32.0) + dj), ()):
                        j = junctions[ji]
                        if len(j['arms']) >= MAX_PAD_ARMS: continue
                        v = np.array([j['x'] - e[0], j['y'] - e[1]]); d = float(np.hypot(*v))
                        if d > j['r'] + PAD_JOIN_M or d < j['r'] + 0.8: continue
                        u = v / d
                        if float(h @ u) < 0.2: continue
                        allow = DZ_BASE_M + grade[r['cls']] * GRADE_SLACK * d
                        if abs(float(j['z']) - float(e[2])) > allow:
                            if not (regrade and r['cls'] <= 2 and d <= j['r'] + PAD_REGRADE_M and float(h @ u) >= 0.5
                                    and abs(float(j['z']) - float(e[2])) <= allow + REGRADE_SHARE * grade[r['cls']] * REGRADE_M[r['cls']]): continue
                        if best is None or d < best[0]: best = (d, ji, u)
            if best is None: continue
            d, ji, u = best
            j = junctions[ji]
            q = np.array([j['x'], j['y']]) - u * (j['r'] * 0.9)
            eb = np.array([q[0], q[1], float(j['z'])])
            line = np.array([e[:2] + (eb[:2] - e[:2]) * s for s in np.linspace(0, 1, 6)])
            if _covered_fraction(line, roads, {ri}, sg) > 0.3: continue
            uid = (uid_base + len(new)) if uid_base is not None else None
            if regrade and r['cls'] <= 2 and abs(float(j['z']) - float(e[2])) > DZ_BASE_M + grade[r['cls']] * GRADE_SLACK * d and not (r.get('bridge') or r.get('tunnel')):
                s_ = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(p[:, :2], axis=0).T))]); L_ = float(s_[-1])      # the end stretch is regraded to the pad's height
                bl = min(REGRADE_M[r['cls']], 0.7 * L_)
                dist = s_ if side == 0 else (L_ - s_)
                w_ = np.clip(1.0 - dist / max(bl, 1e-6), 0.0, 1.0); w_ = w_ * w_ * (3.0 - 2.0 * w_)
                p2_ = p.copy(); p2_[:, 2] = p[:, 2] + (float(j['z']) - float(e[2])) * w_
                r['pts'] = [[round(float(v), 2) for v in q] for q in p2_]
                e = p2_[0 if side == 0 else -1]
                eb = np.array([eb[0], eb[1], float(j['z'])])
            link = _link(r, e, eb, key, (-8.0e6 - len(new), 0.0), uid)
            new.append(link)
            j['arms'].append([uid, 1]); j['n'] = len(j['arms'])
            deg[key] += 1
    return roads + new, len(new)
