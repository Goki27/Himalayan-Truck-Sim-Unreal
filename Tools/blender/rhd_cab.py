"""Right-hand-drive cabs from the left-hand-drive truck models (Blender): the pieces of the tool, tested by test_rhd_cab.py. India drives on the left and the driver sits on the RIGHT of the cab.

mirror_faces(obj, pred)   the interior faces chosen by pred(world centre, material index) are mirrored across the centre plane (world x = 0), nothing else moves. The faces get their own corners (the cab
                          shell that touches them is not dragged along), the winding is reversed so they still face outwards, custom normals are mirrored with them, and the UV of every island is flipped
                          inside its own bounds: the picture on the surface looks as it did (numerals and lettering read the right way round), only the place of the piece changed.
move_part(obj)            a part that carries its own picture or shape (a needle, the steering wheel) is moved to the mirrored place WITHOUT being mirrored: a needle that rests at 7 o'clock still rests there.
move_empty(obj)           an empty (the eye socket, a lamp) is moved to the mirrored place.
The exterior of the body is never touched: the caller's predicate says what is interior (Tools/blender/make_rhd_cabs.py holds the lists of every truck).
"""
import bmesh
import numpy as np
from mathutils import Matrix, Vector


def merge_uv_sets(o):
    """The Unity exports carry up to three UV sets and the real one differs per material (UV_0 of the accessories is all zeros, of the wheels the third set is the real one). The engine reads the LAST Blender layer as its
    set 0 (measured: the fractions of the engine-side log of the first merge are the Blender fractions in reverse order), so the Content meshes were merged once into set 0 (Docs/VEHICLE_CATALOGUE.md); a re-import of an
    export needs the same: per material the layer with the largest share of faces that have a UV area wins (the last layer within 2 % of the best), and its UV is copied into the last layer.
    Returns {material index: chosen layer}."""
    me = o.data; layers = list(me.uv_layers); n = len(layers)
    if n < 2 or len(me.polygons) == 0: return {}
    nl = len(me.loops); uv = [np.array([d.uv[:] for d in l.data], dtype=np.float64).reshape(nl, 2) for l in layers]
    ls = np.empty(len(me.polygons), dtype=np.int32); me.polygons.foreach_get('loop_start', ls)
    lt = np.empty(len(me.polygons), dtype=np.int32); me.polygons.foreach_get('loop_total', lt)
    mi = np.empty(len(me.polygons), dtype=np.int32); me.polygons.foreach_get('material_index', mi)
    real = []
    for u in uv:
        area = np.zeros(len(me.polygons))
        for k in range(int(lt.max())):                                   # shoelace over the corners of every face, one pass per corner index
            have = lt > k; a = ls[have] + k; b = ls[have] + (k + 1) % lt[have]
            area[have] += u[a, 0] * u[b, 1] - u[b, 0] * u[a, 1]
        real.append(np.abs(area) > 1e-10)
    chosen = {}; out = uv[n - 1].copy(); loop_mat = np.repeat(mi, lt)
    for m in np.unique(mi):
        sel = mi == m; share = [r[sel].mean() for r in real]; best = max(share)
        pick = next(i for i in range(n - 1, -1, -1) if share[i] >= best - 0.02)
        chosen[int(m)] = pick
        if pick != n - 1: out[loop_mat == m] = uv[pick][loop_mat == m]
    layers[n - 1].data.foreach_set('uv', out.ravel()); me.update()
    return chosen


def _reflection(o):
    """The mirror of the world (x -> -x) as a matrix of the object's local space (the importer turns the truck bodies by 90 degrees, a plain mirror in local x would be wrong in general)."""
    W = np.array(o.matrix_world); return np.linalg.inv(W) @ np.diag([-1.0, 1.0, 1.0, 1.0]) @ W


def _islands(faces, uv_layer, tol=1e-5):
    """Groups of faces joined along edges whose two ends have the same UV on both sides: a UV island (a piece of the texture atlas). Returns a list of lists of faces."""
    inset = set(faces); parent = {f: f for f in faces}

    def find(a):
        while parent[a] is not a:
            parent[a] = parent[parent[a]]; a = parent[a]
        return a
    for f in faces:
        for l in f.loops:
            for g in l.edge.link_faces:
                if g is f or g not in inset: continue
                a0, a1 = l.vert, l.link_loop_next.vert
                u0 = u1 = None
                for m in g.loops:
                    if m.vert is a0: u0 = m[uv_layer].uv
                    elif m.vert is a1: u1 = m[uv_layer].uv
                if u0 is None or u1 is None: continue
                if (l[uv_layer].uv - u0).length < tol and (l.link_loop_next[uv_layer].uv - u1).length < tol:
                    ra, rb = find(f), find(g)
                    if ra is not rb: parent[ra] = rb
    groups = {}
    for f in faces: groups.setdefault(find(f), []).append(f)
    return list(groups.values())


def mirror_faces(o, pred=None, indices=None):
    """Mirror the faces of the mesh object o for which pred(world_centre, material_index) is true, or the faces whose polygon index is in indices. Returns how many faces were turned."""
    me = o.data
    if len(me.polygons) == 0: return 0
    R = Matrix(_reflection(o)); Rl = R.to_3x3(); W = o.matrix_world
    had_custom = me.has_custom_normals
    nl = len(me.loops)
    cn = np.zeros(nl * 3); me.corner_normals.foreach_get('vector', cn); cn = cn.reshape(-1, 3)
    bm = bmesh.new(); bm.from_mesh(me)
    nlay = bm.loops.layers.float_vector.new('rhd_n')
    k = 0
    for f in bm.faces:
        for l in f.loops: l[nlay] = Vector(cn[k]); k += 1
    if indices is not None: sel = [f for f in bm.faces if f.index in indices]
    else: sel = [f for f in bm.faces if pred(np.array(W @ f.calc_center_median()), f.material_index)]
    if not sel:
        bm.free(); return 0
    ret = bmesh.ops.duplicate(bm, geom=sel)
    new_faces = [g for g in ret['geom'] if isinstance(g, bmesh.types.BMFace)]
    new_verts = [g for g in ret['geom'] if isinstance(g, bmesh.types.BMVert)]
    bmesh.ops.delete(bm, geom=sel, context='FACES')
    for v in new_verts: v.co = (R @ v.co.to_4d()).to_3d()
    bmesh.ops.reverse_faces(bm, faces=new_faces, flip_multires=False)
    for f in new_faces:
        for l in f.loops: l[nlay] = (Rl @ l[nlay]).normalized()
    for uvl in bm.loops.layers.uv.values():
        for isl in _islands(new_faces, uvl):
            us = [l[uvl].uv.x for f in isl for l in f.loops]; lo, hi = min(us), max(us)
            for f in isl:
                for l in f.loops: l[uvl].uv.x = lo + hi - l[uvl].uv.x
    normals = [tuple(l[nlay]) for f in bm.faces for l in f.loops]
    bm.to_mesh(me); bm.free()
    me.update()
    if had_custom and len(normals) == len(me.loops): me.normals_split_custom_set(normals)
    return len(new_faces)


def move_part(o, pivot_x=None):
    """Move a mesh object to the mirrored place, its shape unchanged: the centre of its bounds across world x = 0, or, for a needle, its pivot (world x given: the dial centre it turns about)."""
    me = o.data
    if len(me.vertices) == 0: return
    n = len(me.vertices); v = np.empty(n * 3); me.vertices.foreach_get('co', v); v = v.reshape(-1, 3)
    W = np.array(o.matrix_world); w = v @ W[:3, :3].T + W[:3, 3]
    cx = (w[:, 0].max() + w[:, 0].min()) / 2 if pivot_x is None else pivot_x
    if abs(cx) < 1e-6: return
    d = np.linalg.inv(W[:3, :3]) @ np.array([-2.0 * cx, 0.0, 0.0])
    me.vertices.foreach_set('co', (v + d).ravel()); me.update()


def move_empty(e):
    """An empty to the mirrored place (world x negated)."""
    m = e.matrix_world.copy(); m.translation.x = -m.translation.x; e.matrix_world = m
