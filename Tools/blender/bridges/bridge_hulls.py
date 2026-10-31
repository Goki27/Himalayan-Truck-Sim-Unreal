"""Collision checks of the bridge kit (head 31 Oct: a truck must stand on every bridge): what a wheel meets, from the UCX boxes only.
piece_top_gaps(): on a walkable piece, the hull top against the render surface at the footprint centre and four inner points.
drive_gaps(): along an assembled bridge, rays down the wheel lines every metre: the first hull hit must be within TOL of the road profile."""
import math
from mathutils import Vector
from mathutils.bvhtree import BVHTree

TOL = 0.3          # head 31 Oct: the top hull face within 0.3 m of the road / render surface
WALKABLE = ('DeckSlab', 'DeckWear', 'SolidSlab', 'CauseSlab', 'BaileyChess', 'BaileyRamp', 'WalkDeck', 'MasonryBlock', 'BoxCell')


def is_walkable(name): return any(k in name for k in WALKABLE)


def _top_at(c, x):
    """Top of a hull at x: a box (6 values) or a wedge whose top runs from c[6] at x0 to z1 at x1 (hts_infra Part.col)."""
    x0, x1, z1 = c[0], c[1], c[5]
    return z1 if len(c) < 7 else c[6] + (z1 - c[6]) * (x - x0) / (x1 - x0)


def _hull_top(cols, x, y):
    zs = [_top_at(c, x) for c in cols if c[0] - 1e-6 <= x <= c[1] + 1e-6 and c[2] - 1e-6 <= y <= c[3] + 1e-6]
    return max(zs) if zs else None


def piece_top_gaps(me, cols):
    """[(x, y, render_top, hull_top)] where they differ by more than TOL or the hull is missing (render top found by a ray from above)."""
    bvh = BVHTree.FromPolygons([v.co.copy() for v in me.vertices], [tuple(p.vertices) for p in me.polygons])
    xs = [v.co.x for v in me.vertices]; ys = [v.co.y for v in me.vertices]; z_hi = max(v.co.z for v in me.vertices) + 1.0
    cx, cy, hx, hy = (min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2, (max(xs) - min(xs)) / 4, (max(ys) - min(ys)) / 4
    bad = []
    for x, y in ((cx, cy), (cx - hx, cy - hy), (cx + hx, cy - hy), (cx - hx, cy + hy), (cx + hx, cy + hy)):
        hit = bvh.ray_cast(Vector((x, y, z_hi)), Vector((0, 0, -1)))
        if hit[0] is None: continue
        ht = _hull_top(cols, x, y)
        if ht is None or abs(ht - hit[0].z) > TOL: bad.append((round(x, 2), round(y, 2), round(hit[0].z, 3), ht if ht is None else round(ht, 3)))
    return bad


def _ray_box(o, d, b):
    """Entry t of the ray o + t d into the hull b (box or wedge, see _top_at), or None: the hull as half-spaces n.p <= h."""
    x0, x1, y0, y1, z0, z1 = b[:6]
    planes = [((-1, 0, 0), -x0), ((1, 0, 0), x1), ((0, -1, 0), -y0), ((0, 1, 0), y1), ((0, 0, -1), -z0)]
    if len(b) < 7: planes.append(((0, 0, 1), z1))
    else:
        k = (z1 - b[6]) / (x1 - x0); planes.append(((-k, 0, 1), b[6] - k * x0))      # z - k x <= z(x0) - k x0
    t0, t1 = -1e18, 1e18
    for n, h in planes:
        nd = n[0] * d[0] + n[1] * d[1] + n[2] * d[2]; no = n[0] * o[0] + n[1] * o[1] + n[2] * o[2]
        if abs(nd) < 1e-12:
            if no > h + 1e-9: return None
            continue
        t = (h - no) / nd
        if nd < 0: t0 = max(t0, t)
        else: t1 = min(t1, t)
        if t0 > t1: return None
    return t0 if t1 >= 0 else None


def drive_gaps(insts, cols_of, length, gradient, lines, step=1.0, margin=0.5, above=1.0, depth=20.0, profile=None, tol=TOL):
    """insts = [(piece, world matrix)]; cols_of(piece) = its UCX boxes (local). The road profile in the bridge frame: z = s sin(th) at
    x = s cos(th), th = atan(gradient) (bridge_gn deck_frame), plus profile(s) when given (the jhula walkway camber). Returns [(s, y, road_z, first_hit_z or None)] where the first hull hit
    from above is missing or further than TOL from the road."""
    th = math.atan(gradient)
    boxes = []
    for nm, M in insts:
        cs = cols_of(nm)
        if not cs: continue
        Mi = M.inverted(); R = Mi.to_3x3()
        for b in cs:
            w = [M @ Vector((x, y, z)) for x in b[:2] for y in b[2:4] for z in b[4:]]
            boxes.append((min(p.x for p in w), max(p.x for p in w), min(p.y for p in w), max(p.y for p in w), Mi, R, b))
    bad = []
    n = max(int((length - 2 * margin) / step), 0)
    for i in range(n + 1):
        s = margin + i * step
        for y in lines:
            x, zr = s * math.cos(th), s * math.sin(th) + (profile(s) if profile else 0.0)
            o, d = Vector((x, y, zr + above)), Vector((0, 0, -1))
            best = None
            for bx0, bx1, by0, by1, Mi, R, b in boxes:
                if not (bx0 - 1e-6 <= x <= bx1 + 1e-6 and by0 - 1e-6 <= y <= by1 + 1e-6): continue
                t = _ray_box(Mi @ o, R @ d, b)
                if t is not None and t <= above + depth and (best is None or t < best): best = t
            hz = None if best is None else o.z - best
            if hz is None or abs(hz - zr) > tol: bad.append((round(s, 2), round(y, 2), round(zr, 3), hz if hz is None else round(hz, 3)))
    return bad


def coplanar_under_wear(insts, cols_of, mesh_of, eps=0.005):
    """Up-facing faces of other pieces lying in an asphalt tile's top plane (within eps) inside its footprint, and not buried in another
    piece's hull (e.g. under a parapet): those z-fight with the asphalt (31 Oct, Kosi in game: stone patches through it). [(piece, x, y)]"""
    wear = [M.inverted() for nm, M in insts if 'DeckWear' in nm]
    if not wear: return []
    solids = [(M.inverted(), c) for nm, M in insts if 'DeckWear' not in nm for c in cols_of(nm)]
    def buried(p):
        for Mi, c in solids:
            q = Mi @ p
            if c[0] < q.x < c[1] and c[2] < q.y < c[3] and c[4] < q.z + 0.01 < c[5]: return True
        return False
    out = []
    for nm, M in insts:
        if 'DeckWear' in nm: continue
        N3 = M.to_3x3().inverted().transposed()
        for f in mesh_of(nm).polygons:
            if (N3 @ f.normal).normalized().z < 0.99: continue
            p = M @ f.center
            for Wi in wear:
                q = Wi @ p
                if 0.0 <= q.x <= 2.0 and -1.0 <= q.y <= 1.0 and abs(q.z) < eps:
                    if not buried(p): out.append((nm, round(p.x, 2), round(p.y, 2)))
                    break
    return out
