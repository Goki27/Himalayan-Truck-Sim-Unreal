"""Late T-joins: a loose road end that stops a few metres short of the SIDE of another road (a lane that ends in the field beside the road it was meant to
join, a highway end 20 m from a lane at its own level) becomes a junction: the other road is cut in two at the nearest point, a pad is put there with three
arms (the two halves and the loose road), and the loose road is carried to the pad's edge (its last stretch is regraded to the height of the pad).

finalize_roads.py runs it after the gap bridging and the pad joins, before the isolated islands are judged: a lane that now reaches a road is no island.
Works on the finished road list (dicts with 'pts' [x, y, z], 'uid', 'a' / 'b' end keys, 'cls', 'width') and the pad list (dicts with 'arms' [[uid, side]]).
Usage inside the pipeline:  roads, junctions, n = tjoin.t_joins(roads, junctions, grade, skip=arm_set, uid_base=...)"""
import collections, math
import numpy as np
import bridge_gaps as bg

REACH_M = {0: 45.0, 1: 45.0, 2: 36.0, 3: 28.0, 4: 24.0, 5: 20.0}      # how far a loose end of each class reaches for the side of a road
MIN_COS = 0.40                    # the road must head for the target (within ~66 degrees)
MIN_ANGLE_DEG = 30.0              # ... and meet it at no shallower angle than this (a shallower one is a fork, not a T)
PAD_R_MIN, PAD_R_MAX = 3.5, 9.0
BLEND_M = 30.0                    # the loose road is regraded over its last stretch of this length
MAX_SHIFT_M = 3.0                 # ... by at most this much
SPACING_M = 2.5


def _ease(t):
    t = np.clip(t, 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def _cum(p):
    return np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(np.asarray(p)[:, :2], axis=0).T))])


def _at(p, s, q):
    """Point (x, y, z) of polyline p (cumulative length s) at arc length q."""
    return np.array([float(np.interp(q, s, p[:, k])) for k in range(3)])


def t_joins(roads, junctions, grade, skip=None, uid_base=None, max_cls=4):
    roads = list(roads)
    deg = collections.Counter()
    for r in roads:
        deg[tuple(r['a'])] += 1; deg[tuple(r['b'])] += 1
    alive_uid = {r['uid'] for r in roads}
    arms_of = {}                       # (road uid, side) -> pad index, for pads that still have two surviving arms (the arms of the others are loose ends)
    for ji, j in enumerate(junctions):
        if sum(1 for a in j['arms'] if a[0] in alive_uid) < 2: continue
        for a in j['arms']: arms_of[(a[0], a[1])] = ji
    # samples of every road that can take a T (not a bridge or tunnel), 2.5 m apart
    SG = 32.0
    grid = collections.defaultdict(list)
    for ri, r in enumerate(roads):
        if len(r['pts']) < 2 or r.get('bridge') or r.get('tunnel'): continue
        p = np.asarray(r['pts'], np.float64); s = _cum(p)
        t = np.arange(0.0, s[-1] + 1e-6, SPACING_M)
        xs = np.interp(t, s, p[:, 0]); ys = np.interp(t, s, p[:, 1]); zs = np.interp(t, s, p[:, 2])
        for k in range(len(t)):
            a = max(k - 1, 0); b = min(k + 1, len(t) - 1)
            tx, ty = xs[b] - xs[a], ys[b] - ys[a]; n = math.hypot(tx, ty) or 1.0
            grid[(int(xs[k] // SG), int(ys[k] // SG))].append((ri, float(t[k]), float(xs[k]), float(ys[k]), float(zs[k]), tx / n, ty / n))
    pg = collections.defaultdict(list)
    for ji, j in enumerate(junctions): pg[(int(j['x'] // SG), int(j['y'] // SG))].append(ji)
    rh = bg._road_hash(roads)
    ends = []
    for ri, r in enumerate(roads):
        if len(r['pts']) < 2 or r['cls'] > max_cls or r.get('bridge') or r.get('tunnel'): continue
        p = np.asarray(r['pts'], np.float64); L = float(_cum(p)[-1])
        if L < 8.0: continue
        for side in (0, 1):
            key = tuple(r['a'] if side == 0 else r['b'])
            if deg[key] != 1: continue
            if skip and (r.get('uid'), side) in skip: continue
            if (r.get('uid'), side) in arms_of: continue
            ends.append((r['cls'], ri, side))
    ends.sort()
    used_roads = set(); new_pads = []; made = 0
    next_uid = (uid_base if uid_base is not None else max(r['uid'] for r in roads) + 1)
    next_key = 0
    for cls_f, fi, side in ends:
        F = roads[fi]
        if fi in used_roads: continue
        p = np.asarray(F['pts'], np.float64)
        E = p[0 if side == 0 else -1]; h = bg._heading(p, side == 0)
        reach = REACH_M.get(cls_f, 20.0)
        best = None
        for di in range(-int(reach // SG) - 1, int(reach // SG) + 2):
            for dj in range(-int(reach // SG) - 1, int(reach // SG) + 2):
                for rj, sq, x, y, z, tx, ty in grid.get((int(E[0] // SG) + di, int(E[1] // SG) + dj), ()):
                    if rj == fi or rj in used_roads: continue
                    v = np.array([x - E[0], y - E[1]]); d = float(np.hypot(*v))
                    if d < 0.8 or d > reach: continue
                    u = v / d
                    if float(h @ u) < MIN_COS: continue
                    if abs(float(h[0] * tx + h[1] * ty)) > math.cos(math.radians(MIN_ANGLE_DEG)): continue      # meets the road almost along it: a fork
                    cl_r = roads[rj]['cls']
                    sc = d * (1.0 + 2.0 * max(0, cl_r - cls_f)) + 6.0 * (1.0 - float(h @ u))
                    if best is None or sc < best[0]: best = (sc, rj, sq, x, y, z, d, u)
        if best is None: continue
        _, rj, sq, qx, qy, qz, d, u = best
        R = roads[rj]
        dz = float(qz - E[2])
        if abs(dz) > min(MAX_SHIFT_M, bg.DZ_BASE_M + grade[min(cls_f, R['cls'])] * 1.4 * d): continue
        # a loose road that was never part of the network (it was an island, dropped, until this join rescued it) can carry a profile that is a cliff: not near its end
        sF0 = _cum(p); dend = (sF0[-1] - sF0) if side == 1 else sF0
        near = np.where(dend <= 24.0)[0]
        if len(near) >= 2:
            ds_ = np.maximum(np.abs(np.diff(sF0[near])), 0.5)
            if float(np.max(np.abs(np.diff(p[near, 2])) / ds_)) > 1.6 * grade[cls_f] + 0.05: continue
        wmax = max(float(F['width']), float(R['width']))
        r_pad = float(np.clip(0.5 * wmax + 1.5, PAD_R_MIN, PAD_R_MAX))
        pr = np.asarray(R['pts'], np.float64); sr = _cum(pr); LR = float(sr[-1])
        if sq - r_pad < 4.0 or LR - sq - r_pad < 4.0: continue                                     # the halves of the other road would be stubs
        Q = np.array([qx, qy, qz])
        # room for the pad: no other pad, no third road
        clash = False
        for di in (-1, 0, 1):
            for dj in (-1, 0, 1):
                for ji in pg.get((int(qx // SG) + di, int(qy // SG) + dj), ()):
                    j = junctions[ji]
                    if math.hypot(j['x'] - qx, j['y'] - qy) < j['r'] + r_pad + 2.5: clash = True
                for rk, sk_, x, y, z, tx, ty in grid.get((int(qx // SG) + di, int(qy // SG) + dj), ()):
                    if rk == rj or rk == fi: continue
                    if math.hypot(x - qx, y - qy) < r_pad + 0.5 * float(roads[rk]['width']) + 1.5 and abs(z - qz) < 4.0: clash = True
        for (x, y, rr) in new_pads:
            if math.hypot(x - qx, y - qy) < rr + r_pad + 2.5: clash = True
        if clash: continue
        # the loose road's way to the pad edge must not run over a third road
        P_F = Q[:2] - u * r_pad
        line = np.array([E[:2] + (P_F - E[:2]) * s_ for s_ in np.linspace(0.0, 1.0, 6)])
        if d > r_pad + 3.0 and bg._covered_fraction(line, roads, {fi, rj}, rh) > 0.3: continue
        # ---- build: the loose road, carried to the pad edge and regraded
        sF = _cum(p); LF = float(sF[-1])
        blend = min(BLEND_M, 0.8 * LF)
        pn = p.copy()
        dist_end = (LF - sF) if side == 1 else sF                                                   # distance of every point from the loose end
        pn[:, 2] = p[:, 2] + dz * _ease(1.0 - dist_end / blend) * (dist_end < blend)
        if d <= r_pad + 0.8:                                                                        # already at the pad: trim back to its edge
            keep = np.hypot(pn[:, 0] - qx, pn[:, 1] - qy) >= r_pad
            if side == 1:
                idx = np.where(keep)[0]
                if len(idx) < 2: continue
                pn = pn[:idx[-1] + 1]
            else:
                idx = np.where(keep)[0]
                if len(idx) < 2: continue
                pn = pn[idx[0]:]
            if float(_cum(pn)[-1]) < 3.0: continue
            ext = np.zeros((0, 3))
        else:
            Pf3 = np.array([P_F[0], P_F[1], qz])
            dd = float(np.hypot(*(Pf3[:2] - E[:2])))
            n = max(3, int(math.ceil(dd / 3.0)) + 1)
            xy = bg._hermite(E, Pf3, h, -u, dd, n)
            ext = np.column_stack([xy, np.full(n, qz)])[1:]
        if side == 1: pn = np.vstack([pn, ext]) if len(ext) else pn
        else: pn = np.vstack([ext[::-1], pn]) if len(ext) else pn
        # ---- the other road, cut at the pad
        s1, s2 = sq - r_pad, sq + r_pad
        inside1 = sr < s1 - 1e-6; inside2 = sr > s2 + 1e-6
        p1 = np.vstack([pr[inside1], _at(pr, sr, s1)[None, :]])
        p2 = np.vstack([_at(pr, sr, s2)[None, :], pr[inside2]])
        key_new = [-9.0e6 - next_key, 0.0]; next_key += 1
        R2 = dict(R); R1 = R
        for pp, at_end in ((p1, True), (p2, False)):                                              # both halves are pinned to the pad height over their last stretch
            sp = _cum(pp); Lp = float(sp[-1]); bl = min(25.0, 0.7 * Lp)
            dist = (Lp - sp) if at_end else sp
            pp[:, 2] = pp[:, 2] + (qz - pp[-1 if at_end else 0, 2]) * _ease(1.0 - dist / max(bl, 1e-6)) * (dist < bl)
        R1['pts'] = [[round(float(v), 2) for v in q] for q in p1]; R1['b'] = list(key_new)
        R2['pts'] = [[round(float(v), 2) for v in q] for q in p2]; R2['a'] = list(key_new)
        R2['uid'] = next_uid; next_uid += 1
        # the pad that held the other road's far end now holds the second half
        ji_end = arms_of.get((R['uid'], 1))
        if ji_end is not None:
            for a in junctions[ji_end]['arms']:
                if a[0] == R['uid'] and a[1] == 1: a[0] = R2['uid']
            arms_of[(R2['uid'], 1)] = ji_end; arms_of.pop((R['uid'], 1), None)
        old_ji = None
        for jj, j in enumerate(junctions):                                                          # a loose arm of a pad that lost its other arms moves to the new pad
            if any(a[0] == F['uid'] and a[1] == side for a in j['arms']):
                j['arms'] = [a for a in j['arms'] if not (a[0] == F['uid'] and a[1] == side)]; j['n'] = len(j['arms'])
        F['pts'] = [[round(float(v), 2) for v in q] for q in pn]
        F['a' if side == 0 else 'b'] = list(key_new)
        roads.append(R2)
        junctions.append(dict(x=round(qx, 2), y=round(qy, 2), z=round(qz, 2), r=round(r_pad, 2), n=3, w=round(wmax, 2),
                              cls=int(min(cls_f, R['cls'])), arms=[[R1['uid'], 1], [R2['uid'], 0], [F['uid'], side]]))
        arms_of[(R1['uid'], 1)] = len(junctions) - 1; arms_of[(R2['uid'], 0)] = len(junctions) - 1; arms_of[(F['uid'], side)] = len(junctions) - 1
        pg[(int(qx // SG), int(qy // SG))].append(len(junctions) - 1)
        new_pads.append((qx, qy, r_pad))
        used_roads.add(rj); used_roads.add(fi); made += 1
    return roads, junctions, made


def extend_arms(roads, junctions, max_beyond=40.0, min_beyond=8.0):
    """Pad arms whose road ends well short of the pad (the end was trimmed, moved or merged after the pad was made: 289 arms ended 8 to 40 m from their pad, and
    the pad polygon stretched across the gap as a needle or a slab) are carried on to the pad's edge by a short smooth connector, regraded from the end's height
    to the pad's. Returns (roads, number extended)."""
    uid_idx = {r['uid']: i for i, r in enumerate(roads)}
    n_ext = 0
    for j in junctions:
        if len(j['arms']) < 2: continue
        c = np.array([j['x'], j['y']])
        for u, sd in j['arms']:
            ri = uid_idx.get(u)
            if ri is None: continue
            r = roads[ri]
            if r.get('bridge') or r.get('tunnel') or len(r['pts']) < 2: continue
            p = np.asarray(r['pts'], np.float64)
            E = p[0 if sd == 0 else -1]
            dist = float(np.hypot(E[0] - c[0], E[1] - c[1]))
            if dist <= j['r'] + min_beyond or dist > j['r'] + max_beyond: continue
            uvec = (c - E[:2]) / dist
            h = bg._heading(p, sd == 0)
            if float(h @ uvec) < 0.25: continue                                  # the road does not even head for the pad
            z_t = float(j['z'])
            if abs(z_t - E[2]) > 6.0: continue
            target_d = dist - 0.9 * j['r']
            P = E[:2] + uvec * target_d
            n = max(3, int(math.ceil(target_d / 3.0)) + 1)
            xy = bg._hermite(E, np.array([P[0], P[1], z_t]), h, -uvec, target_d, n)
            tt = np.linspace(0.0, 1.0, n)
            zz = E[2] + (z_t - E[2]) * (tt * tt * (3.0 - 2.0 * tt))
            ext = np.column_stack([xy, zz])[1:]
            newp = np.vstack([p, ext]) if sd == 1 else np.vstack([ext[::-1], p])
            r['pts'] = [[round(float(v), 2) for v in q] for q in newp]
            n_ext += 1
    return roads, n_ext


def pin_joints(roads, junctions=(), min_step=0.05, max_step=4.0, blend_m=10.0):
    """Two road ends that meet at a joint (no pad) must be at the same height: the network audit found 411 joints with a step over 6 cm, three of them over 2 m
    (a lip across the road, a notch in its edge). Both ends go to the mean height and each road is regraded to it over its last `blend_m` metres (never more than
    60 % of its length). Bridges and tunnels keep their own deck heights. Returns (roads, number of joints brought together)."""
    G = 8.0
    uid_idx = {r['uid']: i for i, r in enumerate(roads)}
    arms = {(uid_idx[a[0]], a[1]) for j in junctions for a in j['arms'] if a[0] in uid_idx}            # an arm of a pad takes the pad's height, not the node's
    grid = collections.defaultdict(list)
    for ri, r in enumerate(roads):
        if len(r['pts']) < 2 or r.get('bridge') or r.get('tunnel'): continue
        for side in (0, 1):
            e = r['pts'][0] if side == 0 else r['pts'][-1]
            grid[(int(e[0] // G), int(e[1] // G))].append((ri, side, e))
    n = 0; done = set()
    for cell, items in list(grid.items()):
        for ri, side, e in items:
            if (ri, side) in done: continue
            mates = [(rj, sj, f) for di in (-1, 0, 1) for dj in (-1, 0, 1) for rj, sj, f in grid.get((cell[0] + di, cell[1] + dj), ())
                     if rj != ri and math.hypot(f[0] - e[0], f[1] - e[1]) <= 1.5 and (rj, sj) not in done]
            if not mates: continue                                                                 # a node of two or more road ends that no pad covers
            if (ri, side) in arms: continue
            mates = [m for m in mates if (m[0], m[1]) not in arms]
            if not mates: continue
            zs = [float(e[2])] + [float(f[2]) for _, _, f in mates]
            if not (min_step < max(zs) - min(zs) < max_step): continue
            zj = float(np.mean(zs))
            for rk, sk in [(ri, side)] + [(rj, sj) for rj, sj, _ in mates]:
                p = np.asarray(roads[rk]['pts'], np.float64); s = _cum(p); L = float(s[-1])
                bl = min(blend_m, 0.6 * L)
                dist = s if sk == 0 else (L - s)
                p[:, 2] = p[:, 2] + (zj - p[0 if sk == 0 else -1, 2]) * _ease(1.0 - dist / max(bl, 1e-6)) * (dist < bl)
                roads[rk]['pts'] = [[round(float(v), 2) for v in q] for q in p]
                done.add((rk, sk))
            n += 1
    return roads, n
