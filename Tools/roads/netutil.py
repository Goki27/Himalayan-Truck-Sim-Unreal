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
