"""The surface of a junction pad from an outline that Unreal's Geometry Script made (Tools/roads/ue_pad_polys.py): heights, colours, seams to the road strips and the boundary edges
that need an apron. Pure functions (numpy), used by gen_roads.add_pad_gs."""
import math
import numpy as np

EDGE_SHARE = 0.45        # the most the edge colour of the arms is mixed into a pad vertex (1 = the full edge colour at the rim)
SEAM_TOL = 0.03          # m: a vertex this close to a point of an end row IS that point of the row (exact height and colour of the strip)


def _smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def _poly_nearest(prof, X):
    """for points X (n, 2): distance to the polyline prof (k, 3) and the height of the nearest point on it"""
    P = np.asarray(prof, np.float64)
    n = len(X)
    best = np.full(n, 1e18); zb = np.zeros(n)
    for i in range(len(P) - 1):
        a = P[i, :2]; b = P[i + 1, :2]
        e = b - a
        L2 = float(e @ e)
        t = np.zeros(n) if L2 < 1e-12 else np.clip(((X - a) @ e) / L2, 0.0, 1.0)
        q = a[None, :] + t[:, None] * e[None, :]
        d = np.hypot(X[:, 0] - q[:, 0], X[:, 1] - q[:, 1])
        m = d < best
        best[m] = d[m]
        zb[m] = P[i, 2] + t[m] * (P[i + 1, 2] - P[i, 2])
    return best, zb


def prepare(res, job):
    """res: {'verts': [[x, y]], 'tris': [[a, b, c]], 'rings': [[[x, y]]]}; job: the pad job (x, y, z, arms: rowp (5, 3), rowc (5, 4), prof [[x, y, z]], half).
    Returns dict(P (n, 3), C (n, 4) uint8, tris (m, 3), edges [(i, j, k)] boundary edges that are not seams with k = the third vertex of their triangle) or None."""
    V = np.asarray(res['verts'], np.float64).reshape(-1, 2)
    T = np.asarray(res['tris'], np.int64).reshape(-1, 3)
    if len(V) < 3 or len(T) < 1:
        return None
    a, b, c = V[T[:, 0]], V[T[:, 1]], V[T[:, 2]]
    area = 0.5 * np.abs((b[:, 0] - a[:, 0]) * (c[:, 1] - a[:, 1]) - (b[:, 1] - a[:, 1]) * (c[:, 0] - a[:, 0]))
    T = T[area > 1e-6]
    if len(T) < 1:
        return None
    arms = job['arms']
    n = len(V)
    z = np.zeros(n); col = np.zeros((n, 4)); wsum = np.zeros(n)
    cen_c = np.mean([np.asarray(a_['rowc'][2], np.float64) for a_ in arms], axis=0)
    for a_ in arms:
        prof = a_['prof']
        rowp = np.asarray(a_['rowp'], np.float64); rowc = np.asarray(a_['rowc'], np.float64)
        if len(prof) >= 2:
            d, zz = _poly_nearest(prof, V)
            d0, z0 = _poly_nearest(prof, rowp[2:3, :2])             # the profile's own height at the row centre: the offset to the strip's real row height
            zz = zz + (rowp[2, 2] - z0[0])
        else:
            d = np.hypot(V[:, 0] - rowp[2, 0], V[:, 1] - rowp[2, 1]); zz = np.full(n, rowp[2, 2])
        w = 1.0 / (d + 0.5) ** 2
        t = EDGE_SHARE * _smooth(0.45, 1.0, d / max(a_['half'], 0.5))            # a pad looks like the road's centre; only a mild edge tint towards the rim (the strips' own edge dirt is at the seams)
        edge_c = 0.5 * (rowc[0] + rowc[4])
        ci = rowc[2][None, :] * (1.0 - t[:, None]) + edge_c[None, :] * t[:, None]
        z += w * zz; col += w[:, None] * ci; wsum += w
    z /= wsum; col /= wsum[:, None]
    seam = np.full(n, -1, np.int64)                                 # arm index whose row the vertex lies on
    for i, a_ in enumerate(arms):
        rowp = np.asarray(a_['rowp'], np.float64); rowc = np.asarray(a_['rowc'], np.float64)
        for k in range(len(rowp)):
            m = np.hypot(V[:, 0] - rowp[k, 0], V[:, 1] - rowp[k, 1]) < SEAM_TOL
            z[m] = rowp[k, 2]; col[m] = rowc[k]; seam[m] = i
    col[:, 3] = 255.0
    P = np.column_stack([V, z])
    # boundary edges (used by exactly one triangle) that are not a seam to a road strip
    cnt = {}
    for t in T:
        for e in ((t[0], t[1], t[2]), (t[1], t[2], t[0]), (t[2], t[0], t[1])):
            key = (min(e[0], e[1]), max(e[0], e[1]))
            cnt.setdefault(key, []).append((e[0], e[1], e[2]))
    edges = []
    for key, lst in cnt.items():
        if len(lst) != 1:
            continue
        i, j, k = lst[0]
        if seam[i] >= 0 and seam[i] == seam[j]:
            continue                                                 # both ends on the same end row: the seam to the strip
        edges.append((int(i), int(j), int(k)))
    return dict(P=P, C=np.clip(np.round(col), 0, 255).astype(np.uint8), tris=T, edges=edges, seam=seam)
