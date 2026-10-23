"""HtsRoads network helpers shared by finalize_roads.py and validate_network.py: footprint overlap detection and crossing finder.

All distances are game metres. A road's footprint is its carriageway plus both shoulders. Overlaps inside junction pads and within
`end_exempt` of a road's own ends are legitimate (that is where roads join) and are ignored.
"""
import collections, math, os, sys
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', 'kumaon'))
import mapspec as ms
from roadspec import CLASSES


def footprint_radius(r):
    return r['width'] * 0.5 + CLASSES[r['cls']]['shoulder']


STACK_DZ_M = 5.0               # a road that lies this much above another road where their footprints overlap stands on a deck over it (structures.find_stacks)
STACK_MIN_M = 1.0              # even a short overlap is a deck: build 30 left 6-10 m overlaps at 4-12 m height difference alone ("a crossing the carve can live with") and they came out as
                               # buried or floating road edges up to 9 m deep (27 of the 57 highway defects)
STACK_MAX_M = 140.0            # longer ones are two roads side by side, not a stack: left to the gate
STACK_NEAR_PAD_M = 16.0        # the approach to a junction pad is not a stack
STACK_MAX_CLS = 3              # village lanes (class 4) that stack are dropped by the quality gate


def stack_overlap(ra, rb, pad_arr, bad_share=0.15):
    """True when the overlap of two roads is a STACK that structures.find_stacks will turn into a bridge deck (two legs of one hairpin squeezed 1 : 19 lie on top of each
    other in plan at different heights): the part of the one road that lies within the footprints of both (+ 1 m) is STACK_MIN_M .. STACK_MAX_M long, and all but bad_share
    of it stands STACK_DZ_M or more above (or below) the other road and away from the approach to a pad. pad_arr: (n, 3) array of pad x, y, r."""
    def samples(r):
        p = np.asarray(r['pts'], np.float64)
        s = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(p[:, :2], axis=0).T))])
        t = np.arange(0.0, s[-1] + 1e-6, 2.0)
        return np.interp(t, s, p[:, 0]), np.interp(t, s, p[:, 1]), np.interp(t, s, p[:, 2])
    ax, ay, az = samples(ra); bx, by, bz = samples(rb)
    reach = footprint_radius(ra) + footprint_radius(rb) + 1.0
    if len(pad_arr):
        near = (pad_arr[:, 0] > ax.min() - 60.0) & (pad_arr[:, 0] < ax.max() + 60.0) & (pad_arr[:, 1] > ay.min() - 60.0) & (pad_arr[:, 1] < ay.max() + 60.0)
        pads = pad_arr[near]
    else:
        pads = pad_arr
    n = 0; bad = 0
    for k in range(len(ax)):
        d2 = (bx - ax[k]) ** 2 + (by - ay[k]) ** 2
        j = int(np.argmin(d2))
        if d2[j] >= reach * reach: continue
        n += 1
        near_pad = len(pads) and bool((np.hypot(pads[:, 0] - ax[k], pads[:, 1] - ay[k]) < pads[:, 2] + STACK_NEAR_PAD_M).any())
        if near_pad or abs(az[k] - bz[j]) < STACK_DZ_M: bad += 1
    return STACK_MIN_M <= 2.0 * n <= STACK_MAX_M and bad <= bad_share * n


def conflicts(roads, juncs, res=2.0, end_exempt=8.0):
    """-> (pairs: Counter[(a, b)] of conflict cells with a < b, cells: total conflict cell count)."""
    N = int(math.ceil((ms.LS_SIZE - 1) * ms.LS_QUAD_M / res)) + 2
    lo = np.full((N, N), np.iinfo(np.int32).max, np.int32); hi = np.full((N, N), -1, np.int32)
    xs, ys, ids, rad = [], [], [], []
    for ri, r in enumerate(roads):
        p = np.asarray(r['pts'], np.float64)
        d = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(p[:, :2], axis=0).T))])
        L = float(d[-1])
        t = np.arange(0.0, L + 1e-6, 1.0)
        t = t[(t > end_exempt) & (t < L - end_exempt)]
        if len(t) == 0: continue
        xs.append(np.interp(t, d, p[:, 0])); ys.append(np.interp(t, d, p[:, 1]))
        ids.append(np.full(len(t), ri, np.int32)); rad.append(np.full(len(t), footprint_radius(r), np.float32))
    if not xs:
        return collections.Counter(), 0
    xs = np.concatenate(xs); ys = np.concatenate(ys); ids = np.concatenate(ids); rad = np.concatenate(rad)
    rmax = int(math.ceil(float(rad.max()) / res))
    for dj in range(-rmax, rmax + 1):
        for di in range(-rmax, rmax + 1):
            sel = (np.hypot(dj, di) * res <= rad)
            if not sel.any(): continue
            j = ((ys[sel] - ms.LS_CORNER) / res).astype(int) + dj
            i = ((xs[sel] - ms.LS_CORNER) / res).astype(int) + di
            ok = (i >= 0) & (i < N) & (j >= 0) & (j < N)
            np.minimum.at(lo, (j[ok], i[ok]), ids[sel][ok]); np.maximum.at(hi, (j[ok], i[ok]), ids[sel][ok])
    conflict = (hi >= 0) & (lo != hi)
    for jn in juncs:
        rr = jn['r'] + 3.0
        i0 = max(0, int((jn['x'] - rr - ms.LS_CORNER) / res)); i1 = min(N, int((jn['x'] + rr - ms.LS_CORNER) / res) + 2)
        j0 = max(0, int((jn['y'] - rr - ms.LS_CORNER) / res)); j1 = min(N, int((jn['y'] + rr - ms.LS_CORNER) / res) + 2)
        if i1 <= i0 or j1 <= j0: continue                     # the pad lies outside the landscape
        X = ms.LS_CORNER + (np.arange(i0, i1) + 0.5) * res; Y = ms.LS_CORNER + (np.arange(j0, j1) + 0.5) * res
        conflict[j0:j1, i0:i1] &= ~(np.hypot(X[None, :] - jn['x'], Y[:, None] - jn['y']) <= rr)
    jj, ii = np.nonzero(conflict)
    return collections.Counter(zip(lo[jj, ii].tolist(), hi[jj, ii].tolist())), int(len(jj))


def find_crossings(roads, min_end_m=8.0, snap_m=0.0):
    """Interior crossings between different roads: list of (ri, si, rj, sj, x, y) with si / sj the path distance (m) along each road.
    Crossings within `min_end_m` of either road's end are skipped (an end that reaches another road is a junction in the making,
    handled by the node clustering)."""
    G = 16.0
    seg = collections.defaultdict(list)          # grid cell -> [(ri, k)]
    P = []; S = []
    for ri, r in enumerate(roads):
        p = np.asarray(r['pts'], np.float64)[:, :2]
        P.append(p)
        d = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(p, axis=0).T))])
        S.append(d)
        for k in range(len(p) - 1):
            x0, y0, x1, y1 = p[k, 0], p[k, 1], p[k + 1, 0], p[k + 1, 1]
            for gi in range(int(min(x0, x1) // G), int(max(x0, x1) // G) + 1):
                for gj in range(int(min(y0, y1) // G), int(max(y0, y1) // G) + 1):
                    seg[(gi, gj)].append((ri, k))
    found = {}
    for cell, items in seg.items():
        if len(items) < 2: continue
        for a in range(len(items)):
            ri, k = items[a]
            for b in range(a + 1, len(items)):
                rj, m = items[b]
                if rj == ri: continue
                p1, p2 = P[ri][k], P[ri][k + 1]; p3, p4 = P[rj][m], P[rj][m + 1]
                d1 = p2 - p1; d2 = p4 - p3
                den = d1[0] * d2[1] - d1[1] * d2[0]
                if abs(den) < 1e-9: continue
                t = ((p3[0] - p1[0]) * d2[1] - (p3[1] - p1[1]) * d2[0]) / den
                u = ((p3[0] - p1[0]) * d1[1] - (p3[1] - p1[1]) * d1[0]) / den
                if not (0.0 <= t <= 1.0 and 0.0 <= u <= 1.0): continue
                si = S[ri][k] + t * (S[ri][k + 1] - S[ri][k]); sj = S[rj][m] + u * (S[rj][m + 1] - S[rj][m])
                if si < min_end_m or sj < min_end_m or S[ri][-1] - si < min_end_m or S[rj][-1] - sj < min_end_m: continue
                x, y = p1[0] + t * d1[0], p1[1] + t * d1[1]
                a, sa, b, sb = (ri, si, rj, sj) if ri < rj else (rj, sj, ri, si)
                found[(a, b, int(sa // 6), int(sb // 6))] = (a, float(sa), b, float(sb), float(x), float(y))
    return list(found.values())
