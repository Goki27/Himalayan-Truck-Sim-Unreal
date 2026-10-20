"""Junction outlines with Unreal's own geometry toolset (Geometry Script, the scripting side of the Modeling tools), run inside the open editor.
For every pad job (Tools/roads/gen_roads.py with HTS_PADJOBS=file): the road bands that run into the pad (centre line from the arm's end row to the pad centre, swept by the road's half width,
square ends) and a core disc are united (PolygonsUnion), rounded off with a morphological close (PolygonsMorphologyClose: the kerb returns, the wedge between two roads that leave side
by side is filled up to twice the radius), cut back where it would spill over a road strip beyond its end row (PolygonsDifference) and triangulated (AppendPolygonListTriangulation).
Result (JSON, game metres): per pad the outline polygons (outer ring + holes), vertices and triangles.
Arguments: Data/Generated/ue_padgs_args.json {"jobs": file, "out": file, "only": [pad indices] or null, "fillet": {cls: metres}, "core": factor}
Usage: python Tools/kumaon/ue_run.py Tools/roads/ue_pad_polys.py 3000"""
import json, math, os, time
import unreal

ARGS = dict(jobs='D:/HimalayanTruckSim_UE/scratch/dev_out/pad_jobs_b33.json', out='D:/HimalayanTruckSim_UE/scratch/dev_out/pad_polys.json', only=None,
            fillet={'0': 5.0, '1': 5.0, '2': 4.5, '3': 3.5, '4': 2.6}, core=1.0, spill_m=14.0, grid=3.2, margin=1.0, center_step=2.5)
_p = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim/Data/Generated/ue_padgs_args.json'
if os.path.exists(_p):
    ARGS.update(json.load(open(_p)))
PL = unreal.GeometryScript_PolygonList
PR = unreal.GeometryScript_Primitives
MQ = unreal.GeometryScript_MeshQueries
LS = unreal.GeometryScript_List
CM = 100.0                                   # polygons are built in centimetres around the pad centre (the numbers stay small and Clipper's integer grid is fine)


def v2(x, y):
    return unreal.Vector2D(x * CM, y * CM)


def open_opts(end, join='ROUND'):
    o = unreal.GeometryScriptOpenPathOffsetOptions()
    o.join_type = getattr(unreal.GeometryScriptPolyOffsetJoinType, join)
    o.end_type = getattr(unreal.GeometryScriptPathOffsetEndType, end)
    o.miter_limit = 2.0
    return o


def closed_opts(join='ROUND'):
    o = unreal.GeometryScriptPolygonOffsetOptions()
    o.join_type = getattr(unreal.GeometryScriptPolyOffsetJoinType, join)
    return o


def first(res):
    return res[0] if isinstance(res, tuple) else res


def band(path, half, end='BUTT', join='ROUND'):
    """polygon list of a path (list of (x, y) in metres) swept by half (m)"""
    return first(PL.create_polygons_from_path_offset([v2(*p) for p in path], open_opts(end, join), half * CM, True))


def merge(lists):
    """one polygon list holding all of them"""
    out = lists[0]
    for l in lists[1:]:
        r = PL.append_polygon_list(out, l)
        out = r[0] if isinstance(r, tuple) else r if r is not None else out
    return out


def polys_to_json(plist, cx, cy):
    rings = []
    n = PL.get_polygon_count(plist)
    for i in range(n):
        res = PL.get_polygon_vertices(plist, i, -1)
        vs = res[0] if isinstance(res, tuple) else res
        outer = [[cx + v.x / CM, cy + v.y / CM] for v in vs]
        holes = []
        hn = first(PL.get_polygon_hole_count(plist, i))
        for h in range(hn):
            res = PL.get_polygon_vertices(plist, i, h)
            hs = res[0] if isinstance(res, tuple) else res
            holes.append([[cx + v.x / CM, cy + v.y / CM] for v in hs])
        rings.append(dict(outer=outer, holes=holes))
    return rings


def split_arm(job_arm, c0):
    """(path from the row to the pad centre, path from the row outwards) from the arm's row and centre line profile (metres)"""
    rc = job_arm['rowp'][2][:2]
    prof = [p[:2] for p in job_arm['prof']]
    if len(prof) < 2:
        return [rc, c0], [rc, [rc[0] - job_arm['d'][0] * 12.0, rc[1] - job_arm['d'][1] * 12.0]]
    best, bi = 1e18, 0
    for i in range(len(prof) - 1):                       # nearest segment of the centre line to the row centre
        ax, ay = prof[i]; bx, by = prof[i + 1]
        dx, dy = bx - ax, by - ay
        L2 = dx * dx + dy * dy
        t = 0.0 if L2 < 1e-9 else max(0.0, min(1.0, ((rc[0] - ax) * dx + (rc[1] - ay) * dy) / L2))
        d = math.hypot(ax + t * dx - rc[0], ay + t * dy - rc[1])
        if d < best: best, bi = d, i
    inward = [rc] + [prof[i] for i in range(bi, -1, -1)] + [c0]
    outward = [rc] + [prof[i] for i in range(bi + 1, len(prof))]
    if len(outward) < 2:
        outward = [rc, [rc[0] - job_arm['d'][0] * 12.0, rc[1] - job_arm['d'][1] * 12.0]]
    # trim the outward path to spill_m
    acc = 0.0; o2 = [outward[0]]
    for a, b in zip(outward[:-1], outward[1:]):
        acc += math.hypot(b[0] - a[0], b[1] - a[1]); o2.append(b)
        if acc >= ARGS['spill_m']: break
    # the inward path must start exactly with the row centre and not double back: drop points that lie behind the row (farther from the centre than the row)
    return inward, o2


ROW_TOL = 0.03                               # m: a ring edge this close to an end row's line is the seam to the road strip


def seam_points(ring, arms):
    """the ring with the inner points of every end row inserted on the ring edges that lie along that row (the strip's row has 5 or 13 vertices, the polygon edge only 2)"""
    out = []
    n = len(ring)
    for i in range(n):
        a = ring[i]; b = ring[(i + 1) % n]
        out.append(a)
        ex, ey = b[0] - a[0], b[1] - a[1]
        L2 = ex * ex + ey * ey
        if L2 < 1e-8:
            continue
        ins = []
        for arm in arms:
            r = arm['rowp']
            rx, ry = r[4][0] - r[0][0], r[4][1] - r[0][1]
            RL = math.hypot(rx, ry)
            if RL < 1e-6:
                continue
            ux, uy = rx / RL, ry / RL

            def off(p):
                return abs((p[0] - r[0][0]) * (-uy) + (p[1] - r[0][1]) * ux)
            if off(a) > ROW_TOL or off(b) > ROW_TOL:
                continue
            for k in range(1, len(r) - 1):
                t = ((r[k][0] - a[0]) * ex + (r[k][1] - a[1]) * ey) / L2
                if 0.0 < t < 1.0:
                    ins.append((t, [r[k][0], r[k][1]]))
        ins.sort(key=lambda q: q[0])
        out += [q[1] for q in ins]
    return out


def inside(rings, x, y):
    c = False
    for ring in rings:
        n = len(ring)
        for i in range(n):
            x0, y0 = ring[i]; x1, y1 = ring[(i + 1) % n]
            if (y0 > y) != (y1 > y) and x < (x1 - x0) * (y - y0) / (y1 - y0) + x0:
                c = not c
    return c


def edge_dist(rings, x, y):
    best = 1e18
    for ring in rings:
        n = len(ring)
        for i in range(n):
            x0, y0 = ring[i]; x1, y1 = ring[(i + 1) % n]
            dx, dy = x1 - x0, y1 - y0
            L2 = dx * dx + dy * dy
            t = 0.0 if L2 < 1e-12 else max(0.0, min(1.0, ((x - x0) * dx + (y - y0) * dy) / L2))
            d = math.hypot(x0 + t * dx - x, y0 + t * dy - y)
            if d < best: best = d
    return best


def build(job, mesh):
    cx, cy = job['x'], job['y']
    c0 = [cx, cy]
    arms = job['arms']
    best_cls = min(a['cls'] for a in arms)
    fil = ARGS['fillet'][str(min(best_cls, 4))]
    stubs = []; outs = []
    halves = sorted((a['half'] for a in arms), reverse=True)
    for a in arms:
        inward, outward = split_arm(a, c0)
        stubs.append(band([[p[0] - cx, p[1] - cy] for p in inward], a['half'], 'BUTT', 'ROUND'))
        outs.append(band([[p[0] - cx, p[1] - cy] for p in outward], a['half'], 'BUTT', 'MITER'))
    core_r = ARGS['core'] * (halves[1] if len(halves) > 1 else halves[0])
    stubs.append(band([[0.0, 0.0], [0.02, 0.0]], core_r, 'ROUND', 'ROUND'))
    uni = first(PL.polygons_union(merge(stubs), True))
    closed = first(PL.polygons_morphology_close(uni, closed_opts('ROUND'), fil * CM, True))
    spill = first(PL.polygons_union(merge(outs), True))
    final = first(PL.polygons_difference(closed, spill))
    rings_j = polys_to_json(final, cx, cy)
    rings = []                                                        # every ring (outer and holes) with the seam points inserted
    for pj in rings_j:
        for ring in [pj['outer']] + pj['holes']:
            if len(ring) >= 3:
                rings.append(seam_points(ring, [dict(rowp=[[p[0], p[1]] for p in a['rowp']]) for a in arms]))
    verts = []; edges = []
    for ring in rings:
        base = len(verts)
        for p in ring: verts.append(p)
        n = len(ring)
        for i in range(n): edges.append((base + i, base + (i + 1) % n))
    nring = len(verts)
    center_pts = []
    for a in arms:                                                    # points along every arm's centre line (inside the pad): the middle of a narrow road gets its own vertices
        inward, _ = split_arm(a, c0)
        acc = 0.0; nxt = 1.5
        for p0, p1 in zip(inward[:-1], inward[1:]):
            L = math.hypot(p1[0] - p0[0], p1[1] - p0[1])
            while nxt <= acc + L and L > 1e-6:
                t = (nxt - acc) / L
                center_pts.append([p0[0] + t * (p1[0] - p0[0]), p0[1] + t * (p1[1] - p0[1])])
                nxt += ARGS['center_step']
            acc += L
    center_pts.append([cx, cy])
    keep = []
    for q in center_pts:
        if rings and inside(rings, q[0], q[1]) and edge_dist(rings, q[0], q[1]) >= 0.4 and all(math.hypot(q[0] - k[0], q[1] - k[1]) >= 1.0 for k in keep):
            keep.append(q)
    verts += keep
    if rings:                                                         # interior points on a grid: the surface colour and heights are made at the vertices
        xs = [p[0] for r in rings for p in r]; ys = [p[1] for r in rings for p in r]
        g = ARGS['grid']
        gx0 = math.floor(min(xs) / g) * g; gy0 = math.floor(min(ys) / g) * g
        x = gx0
        while x <= max(xs):
            y = gy0
            while y <= max(ys):
                if inside(rings, x, y) and edge_dist(rings, x, y) >= ARGS['margin'] and all(math.hypot(x - k[0], y - k[1]) >= 1.8 for k in keep):
                    verts.append([x, y])
                y += g
            x += g
    mesh.reset()
    vp = [unreal.Vector2D((p[0] - cx) * CM, (p[1] - cy) * CM) for p in verts]
    ed = [unreal.IntPoint(a, b) for a, b in edges]
    o = unreal.GeometryScriptConstrainedDelaunayTriangulationOptions()
    o.constrained_edges_fill_mode = unreal.GeometryScriptPolygonFillMode.ODD_WINDING
    o.validate_edges_in_result = False
    o.remove_duplicate_vertices = True
    PR.append_delaunay_triangulation2d(mesh, unreal.GeometryScriptPrimitiveOptions(), unreal.Transform(), vp, ed, o)
    pos = MQ.get_all_vertex_positions(mesh, False)[1]                     # (mesh, list, has gaps): the mesh is the chained return value; indexed by vertex id (triangles use ids)
    tri = MQ.get_all_triangle_indices(mesh, True)[1]
    P = LS.convert_vector_list_to_array(pos)
    T = LS.convert_triangle_list_to_array(tri)
    used = sorted({v for t in T for v in (t.x, t.y, t.z)})                # vertex ids that triangles use (duplicates removed by the triangulation leave gaps)
    remap = {v: i for i, v in enumerate(used)}
    mv = [[round(cx + P[v].x / CM, 3), round(cy + P[v].y / CM, 3)] for v in used]
    mt = [[remap[t.x], remap[t.y], remap[t.z]] for t in T]
    return dict(x=cx, y=cy, sig=job.get('sig'), rings=rings, verts=mv, tris=mt, nring=nring, fillet=fil, core=core_r, input_verts=len(verts))


def main():
    jobs = json.load(open(ARGS['jobs']))
    idx = ARGS['only'] if ARGS['only'] is not None else range(len(jobs))
    mesh = unreal.new_object(unreal.DynamicMesh)
    out = {}
    t0 = time.time(); fails = 0
    for n, i in enumerate(idx):
        try:
            out[str(i)] = build(jobs[i], mesh)
        except Exception as e:
            fails += 1
            out[str(i)] = dict(error=str(e)[:200])
            if fails <= 3:
                unreal.log_warning('pad %d: %s' % (i, e))
        if n and n % 500 == 0:
            unreal.log('pads %d / %d, %.0f s' % (n, len(idx), time.time() - t0))
    json.dump(out, open(ARGS['out'], 'w'))
    print('pad polygons: %d (%d failed) in %.1f s -> %s' % (len(out), fails, time.time() - t0, ARGS['out']))


main()
