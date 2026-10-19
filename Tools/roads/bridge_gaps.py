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
FACE_COS = 0.5                    # each end must point within 60 degrees of the other end
GRADE_SLACK = 1.4                 # the connector may be this much steeper than the class's design grade
DZ_BASE_M = 1.2


def _heading(p, atstart, reach=6.0):
    """Unit direction pointing OUT of the road at the given end, measured over the last ~reach metres."""
    q = np.asarray(p, np.float64)[:, :2]
    if not atstart: q = q[::-1]
    s = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(q, axis=0).T))])
    k = int(min(max(np.searchsorted(s, min(reach, 0.5 * s[-1])), 1), len(q) - 1))
    v = q[0] - q[k]
    return v / max(float(np.hypot(*v)), 1e-9)


def bridge(roads, grade, max_cls=3):
    """Returns (roads + connectors, number of connectors). `grade` maps class -> design grade. Connector end keys are the keys of the ends they join,
    so the connector and the two roads share a node at each end."""
    deg = collections.Counter()
    for r in roads:
        deg[tuple(r['a'])] += 1; deg[tuple(r['b'])] += 1
    ends = []                                                  # (ri, side, xyz, heading)
    for ri, r in enumerate(roads):
        if len(r['pts']) < 2 or r['cls'] > max_cls: continue
        for side in (0, 1):
            key = tuple(r['a'] if side == 0 else r['b'])
            if deg[key] != 1: continue
            p = np.asarray(r['pts'], np.float64)
            ends.append((ri, side, p[0 if side == 0 else -1].copy(), _heading(p, side == 0)))
    G = 100.0
    grid = collections.defaultdict(list)
    for k, (ri, side, e, h) in enumerate(ends): grid[(int(e[0] // G), int(e[1] // G))].append(k)
    cand = []
    for k, (ri, side, e, h) in enumerate(ends):
        cls_a = roads[ri]['cls']
        reach = MAX_GAP_M.get(cls_a, 20.0)
        for di in range(-int(reach // G) - 1, int(reach // G) + 2):
            for dj in range(-int(reach // G) - 1, int(reach // G) + 2):
                for m in grid.get((int(e[0] // G) + di, int(e[1] // G) + dj), ()):
                    if m <= k: continue
                    rj, sj, f, hf = ends[m]
                    if rj == ri: continue
                    cls_b = roads[rj]['cls']
                    v = f[:2] - e[:2]; d = float(np.hypot(*v))
                    if d < 0.5 or d > min(reach, MAX_GAP_M.get(cls_b, 20.0)): continue
                    u = v / d
                    ca = float(h @ u); cb = float(hf @ (-u))
                    if ca < FACE_COS or cb < FACE_COS: continue
                    cl = min(cls_a, cls_b)
                    if abs(float(f[2]) - float(e[2])) > DZ_BASE_M + grade[cl] * GRADE_SLACK * d: continue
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
        P0, P1 = ea[:2], eb[:2]
        T0 = -ha * 0.0 + ha * d                                 # leave A in its own direction (ha points out of A, i.e. towards the gap)
        T1 = -hb * d                                            # arrive at B travelling opposite to B's outward heading
        h00 = 2 * t ** 3 - 3 * t ** 2 + 1; h10 = t ** 3 - 2 * t ** 2 + t; h01 = -2 * t ** 3 + 3 * t ** 2; h11 = t ** 3 - t ** 2
        xy = h00 * P0 + h10 * T0 + h01 * P1 + h11 * T1
        z = ea[2] + (eb[2] - ea[2]) * (t[:, 0] * t[:, 0] * (3.0 - 2.0 * t[:, 0]))
        r2 = dict(base)
        r2['pts'] = [[round(float(x), 2), round(float(y), 2), round(float(zz), 2)] for (x, y), zz in zip(xy, z)]
        r2['a'] = list(A['a'] if sa == 0 else A['b']); r2['b'] = list(B['a'] if sb == 0 else B['b'])
        r2['max_cut'] = 0.0; r2['max_fill'] = 0.0; r2['real_m'] = round(d, 1)
        r2['tunnel'] = False; r2['bridge'] = False; r2['bridged_gap'] = True
        r2.pop('routed', None); r2.pop('pts0', None); r2.pop('tight', None)
        r2['needs_switchbacks'] = False
        new.append(r2)
    return roads + new, len(new)
