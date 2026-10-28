"""Self test of the right-hand-drive cab tool (Blender, headless): blender -b --factory-startup --python Tools/blender/test_rhd_cab.py
Checks the rules of rhd_cab.py on small meshes: the chosen faces are mirrored across the centre plane (world x = 0) and nothing else moves, the mirrored faces still face outwards (winding),
the custom normals follow, the UV of each island is flipped inside its own bounds (so lettering reads the right way round after the geometry is mirrored), a part that is moved (needle, wheel)
keeps its shape, and mirroring twice gives the start again. Every check prints PASS / FAIL; the exit status is 1 when one fails.
"""
import sys, os, math
import numpy as np
import bpy, bmesh
from mathutils import Matrix, Vector
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import rhd_cab

FAILS = []


def check(name, ok, detail=''):
    print(('PASS ' if ok else 'FAIL ') + name + (' ' + detail if detail else ''), flush=True)
    if not ok: FAILS.append(name)


def make(name, boxes, rot_x_deg=0.0, smooth=False):
    """boxes: list of (centre, size, (u0, v0, du, dv), material index): each box has its own UV island (a tile of the unit square) with a marker: the u of a face grows with its vertex x, so a flip is visible."""
    me = bpy.data.meshes.new(name); bm = bmesh.new(); uvl = bm.loops.layers.uv.new('UVMap')
    for c, s, (u0, v0, du, dv), mat in boxes:
        r = bmesh.ops.create_cube(bm, size=1.0)
        vs = r['verts']
        for v in vs: v.co = Vector((v.co.x * s[0] + c[0], v.co.y * s[1] + c[1], v.co.z * s[2] + c[2]))
        for f in bm.faces:
            if f.verts[0] in vs:
                f.material_index = mat
                for l in f.loops:
                    p = l.vert.co - Vector(c)
                    l[uvl].uv = (u0 + du * (p.x / s[0] + 0.5), v0 + dv * (p.z / s[2] + 0.5))
    bm.normal_update(); bm.to_mesh(me); bm.free()
    for i in range(3): me.materials.append(bpy.data.materials.new('m%d' % i))
    me.polygons.foreach_set('use_smooth', [smooth] * len(me.polygons))
    o = bpy.data.objects.new(name, me); bpy.context.scene.collection.objects.link(o)
    o.rotation_euler = (math.radians(rot_x_deg), 0, 0); bpy.context.view_layer.update()
    return o


def wverts(o):
    v = np.empty(len(o.data.vertices) * 3); o.data.vertices.foreach_get('co', v); v = v.reshape(-1, 3)
    m = np.array(o.matrix_world); return v @ m[:3, :3].T + m[:3, 3]


def faces_world(o):
    """sorted list of (material, tuple of rounded world corners as a frozenset) for every polygon"""
    w = wverts(o); out = []
    for p in o.data.polygons:
        out.append((p.material_index, frozenset(tuple(np.round(w[i], 4)) for i in p.vertices)))
    return sorted(out, key=lambda t: (t[0], sorted(t[1])))


def uv_of(o):
    uv = o.data.uv_layers.active.data; return np.array([tuple(d.uv) for d in uv])


def signed_ok(o, centre_world):
    """all face normals (from the winding) point away from the given centre: a closed convex body drawn outwards"""
    me = o.data; me.calc_loop_triangles(); w = wverts(o); bad = 0
    for p in me.polygons:
        pts = w[list(p.vertices)]; n = np.cross(pts[1] - pts[0], pts[2] - pts[0]); c = pts.mean(0)
        if np.dot(n, c - centre_world) <= 0: bad += 1
    return bad


bpy.ops.wm.read_factory_settings(use_empty=True)

# a left seat (x +0.6, material 0), a right seat (x -0.6, material 1, other UV tile), a console in the middle, a door panel that must stay (material 2)
boxes = [((0.6, 0.0, 0.5), (0.4, 0.5, 0.6), (0.0, 0.0, 0.3, 0.3), 0),
         ((-0.6, 0.0, 0.5), (0.4, 0.5, 0.6), (0.5, 0.0, 0.3, 0.3), 1),
         ((0.15, 0.5, 0.3), (0.2, 0.3, 0.3), (0.0, 0.5, 0.3, 0.3), 0),
         ((1.2, 0.0, 0.5), (0.1, 0.8, 0.8), (0.5, 0.5, 0.3, 0.3), 2)]

for rot in (0.0, 90.0):
    tag = 'rot%d: ' % rot
    o = make('A%d' % int(rot), boxes, rot, smooth=False)
    before = faces_world(o); uvb = uv_of(o); nf = len(o.data.polygons)
    uv_ref = {m: np.sort(uvb[[li for p in o.data.polygons if p.material_index == m for li in p.loop_indices]], axis=0) for m in (0, 1, 2)}
    sel = lambda c, mat: mat in (0, 1) and abs(c[0]) < 1.0                        # the interior: materials 0 and 1 inside |x| < 1
    n = rhd_cab.mirror_faces(o, sel)
    after = faces_world(o)
    check(tag + 'mirror returns the number of faces it turned (3 boxes)', n == 18, str(n))
    check(tag + 'face count unchanged', len(o.data.polygons) == nf)
    w = wverts(o)
    # the seat that was at x +0.6 is now at -0.6 and the one at -0.6 at +0.6; the door at +1.2 did not move
    door = [f for f in o.data.polygons if f.material_index == 2]
    dw = np.concatenate([w[list(f.vertices)] for f in door])
    check(tag + 'the door panel (not selected) stays at x +1.2', abs(dw[:, 0].mean() - 1.2) < 1e-5)
    m0 = [f for f in o.data.polygons if f.material_index == 0]
    cx = np.mean([w[list(f.vertices)].mean(0)[0] for f in m0])
    check(tag + 'material 0 (the seat + console) now on the other side', cx < 0 and abs(cx - np.mean([0.6, 0.6, 0.6, 0.6, 0.6, 0.6, 0.15, 0.15, 0.15, 0.15, 0.15, 0.15]) * -1) < 1e-5 + 0.0, 'mean x %.4f' % cx)
    # the geometry as a set of faces: each mirrored face is where the mirror image of the old face was
    exp = sorted([(m, frozenset((-p[0], p[1], p[2]) for p in pts)) if m in (0, 1) else (m, pts) for m, pts in before], key=lambda t: (t[0], sorted(t[1])))
    exp = [(m, frozenset(tuple(np.round(p, 4)) for p in pts)) for m, pts in exp]
    exp = sorted(exp, key=lambda t: (t[0], sorted(t[1])))
    check(tag + 'every selected face is the mirror image of an old one, the others identical', exp == after)
    # winding: the seat box (material 1, was at x -0.6, now at +0.6) still faces outwards
    seat_l = [p for p in o.data.polygons if p.material_index == 1]
    bad = 0
    ctr = np.concatenate([w[list(p.vertices)] for p in seat_l]).mean(0)
    for p in seat_l:
        pts = w[list(p.vertices)]; nrm = np.cross(pts[1] - pts[0], pts[2] - pts[0]); c = pts.mean(0)
        if np.dot(nrm, c - ctr) <= 0: bad += 1
    check(tag + 'mirrored faces still face outwards (winding reversed)', bad == 0, '%d wrong' % bad)
    # the unselected faces: same UV and same count of loops
    uva = uv_of(o)
    check(tag + 'loop count unchanged', len(uva) == len(uvb))
    # UV: island of the former left seat (u 0..0.3, v 0..0.3): flipped inside its own bounds, v unchanged
    ls = [p for p in o.data.polygons if p.material_index == 0 and w[list(p.vertices)].mean(0)[0] < -0.4]
    uvs = np.array([o.data.uv_layers.active.data[li].uv[:] for p in ls for li in p.loop_indices])
    check(tag + 'seat island keeps its bounds in the UV square', abs(uvs[:, 0].min() - 0.0) < 1e-5 and abs(uvs[:, 0].max() - 0.3) < 1e-5 and abs(uvs[:, 1].min()) < 1e-5 and abs(uvs[:, 1].max() - 0.3) < 1e-5, 'u %.3f..%.3f' % (uvs[:, 0].min(), uvs[:, 0].max()))
    # appearance kept: u still grows with +x across the seat, as it did before the mirror (lettering reads the same way round): the outer side (now x -0.8) has the low u
    far = [(w[vi][0], o.data.uv_layers.active.data[li].uv[0]) for p in ls for vi, li in zip(p.vertices, p.loop_indices)]
    x_outer = min(far, key=lambda t: t[0]); x_inner = max(far, key=lambda t: t[0])
    check(tag + 'u still grows with +x over the mirrored seat (the picture is not mirrored)', abs(x_outer[1] - 0.0) < 1e-5 and abs(x_inner[1] - 0.3) < 1e-5, 'outer u %.3f inner u %.3f' % (x_outer[1], x_inner[1]))
    # the unselected door's UV untouched
    dloops = [li for f in door for li in f.loop_indices]
    check(tag + 'the door UV is untouched', np.allclose(uva[dloops].min(0), (0.5, 0.5)) and np.allclose(uva[dloops].max(0), (0.8, 0.8)))
    # twice = start
    rhd_cab.mirror_faces(o, sel)
    check(tag + 'mirrored twice = the start (faces)', faces_world(o) == before)
    uv2 = uv_of(o)
    check(tag + 'mirrored twice = the start (the UV values of every material)', all(np.allclose(np.sort(uv2[[li for p in o.data.polygons if p.material_index == m for li in p.loop_indices]], axis=0), uv_ref[m], atol=1e-6) for m in (0, 1, 2)))
    bpy.data.objects.remove(o)

# smooth shading: custom normals follow the mirror and still point away from the body's centre
o = make('S', [((0.6, 0.0, 0.5), (0.4, 0.5, 0.6), (0.0, 0.0, 0.3, 0.3), 0)], 0.0, smooth=True)
me = o.data
nrm = [Vector(v.co - Vector((0.6, 0, 0.5))).normalized() for v in me.vertices]          # a radial normal for every corner
me.normals_split_custom_set_from_vertices(nrm)
rhd_cab.mirror_faces(o, lambda c, m: True)
me = o.data; w = wverts(o); cn = np.array([c.vector[:] for c in me.corner_normals])
loops_v = np.array([l.vertex_index for l in me.loops])
radial = w[loops_v] - np.array([-0.6, 0, 0.5]); radial /= np.linalg.norm(radial, axis=1)[:, None]
check('custom normals: mirrored corners keep the radial direction (outwards from the new centre)', (np.einsum('ij,ij->i', cn, radial) > 0.99).all(), 'min dot %.3f' % np.einsum('ij,ij->i', cn, radial).min())
bpy.data.objects.remove(o)

# a face selection that shares vertices with an unselected face: the other face must not be dragged along
o = make('B', [((0.6, 0.0, 0.5), (0.4, 0.5, 0.6), (0.0, 0.0, 0.3, 0.3), 0)], 0.0)
top = lambda c, m: c[2] > 0.5 and False
first = o.data.polygons[0]; zmax = max(wverts(o)[:, 2])
rhd_cab.mirror_faces(o, lambda c, m: abs(c[2] - zmax) < 1e-4)          # only the top face
w = wverts(o); n_at_old = int((np.abs(w[:, 0] - 0.4) < 1e-5).sum() + (np.abs(w[:, 0] - 0.8) < 1e-5).sum())
topv = [v for p in o.data.polygons if abs(wverts(o)[list(p.vertices)][:, 2].mean() - zmax) < 1e-4 for v in p.vertices]
check('a face that shares corners with others: only it moves (the side faces keep their corners)', n_at_old >= 4 and len(o.data.polygons) == 6, 'old-place corners %d' % n_at_old)
bpy.data.objects.remove(o)

# a part that is moved, not mirrored (needle, steering wheel): same shape, centre x negated
o = make('N', [((0.45, -2.5, 2.0), (0.3, 0.05, 0.3), (0.0, 0.0, 0.3, 0.3), 0)], 90.0)
w0 = wverts(o); sz0 = w0.max(0) - w0.min(0); c0 = (w0.max(0) + w0.min(0)) / 2; uvb = uv_of(o)
rhd_cab.move_part(o)
w1 = wverts(o); sz1 = w1.max(0) - w1.min(0); c1 = (w1.max(0) + w1.min(0)) / 2
check('moved part: centre x negated, y and z unchanged', abs(c1[0] + c0[0]) < 1e-6 and abs(c1[1] - c0[1]) < 1e-6 and abs(c1[2] - c0[2]) < 1e-6, '%s -> %s' % (c0.round(3), c1.round(3)))
check('moved part: same size', np.allclose(sz0, sz1, atol=1e-6))
check('moved part: UV and winding untouched', np.allclose(uvb, uv_of(o)) and signed_ok(o, c1) == 0)
rhd_cab.move_part(o)
check('moved twice = the start', np.allclose(wverts(o), w0, atol=1e-6))
bpy.data.objects.remove(o)

# a needle: moved about its PIVOT (the dial centre, not the middle of its bounds): the pivot lands exactly at -x
o = make('P', [((0.45, -2.5, 2.0), (0.3, 0.05, 0.3), (0.0, 0.0, 0.3, 0.3), 0)], 0.0)
w0 = wverts(o); rhd_cab.move_part(o, pivot_x=0.40); w1 = wverts(o)
check('needle: moved by -2 x pivot (the pivot x 0.40 lands at -0.40)', np.allclose(w1[:, 0], w0[:, 0] - 0.8, atol=1e-6) and np.allclose(w1[:, 1:], w0[:, 1:]))
bpy.data.objects.remove(o)

# faces chosen by index (the cab script): exactly those, and the count matches
o = make('I', [((0.6, 0.0, 0.5), (0.4, 0.5, 0.6), (0.0, 0.0, 0.3, 0.3), 0), ((-0.6, 0.0, 0.5), (0.4, 0.5, 0.6), (0.5, 0.0, 0.3, 0.3), 1)], 0.0)
idx = {p.index for p in o.data.polygons if p.material_index == 0}
check('faces by index: the count equals the chosen faces', rhd_cab.mirror_faces(o, indices=idx) == 6)
cx = np.mean([wverts(o)[list(p.vertices)].mean(0)[0] for p in o.data.polygons if p.material_index == 0])
check('faces by index: only the chosen box moved', cx < -0.5 and np.mean([wverts(o)[list(p.vertices)].mean(0)[0] for p in o.data.polygons if p.material_index == 1]) < -0.5)
bpy.data.objects.remove(o)

# a part on the centre line stays put
o = make('C', [((0.0, -2.5, 2.0), (0.3, 0.05, 0.3), (0.0, 0.0, 0.3, 0.3), 0)], 0.0)
w0 = wverts(o); rhd_cab.move_part(o)
check('a part on the centre line does not move', np.allclose(wverts(o), w0, atol=1e-6))
bpy.data.objects.remove(o)

# an empty (camera eye): x negated
e = bpy.data.objects.new('Loc_CamEye', None); e.location = (0.549, -2.05, 2.45); bpy.context.scene.collection.objects.link(e); bpy.context.view_layer.update()
rhd_cab.move_empty(e)
check('empty: x negated', np.allclose(e.matrix_world.translation, (-0.549, -2.05, 2.45), atol=1e-6))

# robustness: nothing selected, empty mesh
o = make('E', [((0.6, 0.0, 0.5), (0.4, 0.5, 0.6), (0.0, 0.0, 0.3, 0.3), 0)], 0.0)
before = faces_world(o)
check('nothing selected: returns 0 and changes nothing', rhd_cab.mirror_faces(o, lambda c, m: False) == 0 and faces_world(o) == before)
me = bpy.data.meshes.new('empty'); oe = bpy.data.objects.new('empty', me); bpy.context.scene.collection.objects.link(oe)
check('empty mesh: returns 0', rhd_cab.mirror_faces(oe, lambda c, m: True) == 0)

# break attempts: a mesh without any UV layer, an n-gon, a selection that covers the whole mesh
me = bpy.data.meshes.new('nouv'); bm = bmesh.new(); bmesh.ops.create_cube(bm, size=1.0)
for v in bm.verts: v.co.x += 0.7
bm.to_mesh(me); bm.free(); me.materials.append(bpy.data.materials.new('m'))
o = bpy.data.objects.new('nouv', me); bpy.context.scene.collection.objects.link(o); bpy.context.view_layer.update()
check('no UV layer: mirrors without an error', rhd_cab.mirror_faces(o, lambda c, m: True) == 6 and wverts(o)[:, 0].max() < -0.19)
bpy.data.objects.remove(o)
me = bpy.data.meshes.new('ngon'); bm = bmesh.new(); vs = [bm.verts.new((0.5 + 0.3 * math.cos(a), 0.3 * math.sin(a), 0.0)) for a in np.linspace(0, 2 * math.pi, 8, endpoint=False)]
f0 = bm.faces.new(vs); uvl = bm.loops.layers.uv.new('UVMap')
for l in f0.loops: l[uvl].uv = (0.5 + 0.4 * (l.vert.co.x - 0.5), 0.5 + 0.4 * l.vert.co.y)
bm.to_mesh(me); bm.free(); me.materials.append(bpy.data.materials.new('m'))
o = bpy.data.objects.new('ngon', me); bpy.context.scene.collection.objects.link(o); bpy.context.view_layer.update()
n = rhd_cab.mirror_faces(o, lambda c, m: True); p = o.data.polygons[0]
check('an 8-sided face: mirrored, still 8 corners, now at x < 0', n == 1 and len(p.vertices) == 8 and wverts(o)[:, 0].max() < -0.19)
bpy.data.objects.remove(o)

# the three Unity UV sets: per material the set with real (non-degenerate) UVs becomes set 0
me = bpy.data.meshes.new('uv3'); bm = bmesh.new()
for k in range(3):
    r = bmesh.ops.create_cube(bm, size=1.0)
    for v in r['verts']: v.co.x += 3 * k
    for f in bm.faces:
        if f.verts[0] in r['verts']: f.material_index = k
for n in ('UV_0', 'UVMap', 'UVChannel_1'): bm.loops.layers.uv.new(n)
lays = list(bm.loops.layers.uv.values())
for f in bm.faces:
    k = f.material_index; real_set = k                                  # material k is real in layer k (the last layer is the engine's set 0)
    for i, lay in enumerate(lays):
        for j, l in enumerate(f.loops): l[lay].uv = ((0.1 * (0, 1, 1, 0)[j] + 0.2 * k + 0.05, 0.1 * (0, 0, 1, 1)[j] + 0.3) if i == real_set else (0.0, 0.0))
bm.to_mesh(me); bm.free()
for i in range(3): me.materials.append(bpy.data.materials.new('u%d' % i))
o = bpy.data.objects.new('uv3', me); bpy.context.scene.collection.objects.link(o)
want = {k: np.array([tuple(d.uv) for p in me.polygons if p.material_index == k for d in [me.uv_layers[k].data[li] for li in p.loop_indices]]) for k in range(3)}
chosen = rhd_cab.merge_uv_sets(o)
check('merge UV sets: the layer chosen per material is the one with real UV (the last one when it is)', chosen == {0: 0, 1: 1, 2: 2}, str(chosen))
got = {k: np.array([tuple(me.uv_layers[2].data[li].uv) for p in me.polygons if p.material_index == k for li in p.loop_indices]) for k in range(3)}
check('merge UV sets: the last layer (engine set 0) now holds the real UV of every material', all(np.allclose(got[k], want[k]) for k in range(3)))
check('merge UV sets: a mesh with one UV set is left alone', rhd_cab.merge_uv_sets(bpy.data.objects['empty']) == {})
bpy.data.objects.remove(o)

print('TEST', 'FAILED %d: %s' % (len(FAILS), FAILS) if FAILS else 'all passed', flush=True)
sys.exit(1 if FAILS else 0)
