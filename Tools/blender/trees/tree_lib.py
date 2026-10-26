# Blender (its own Python): the shared steps of the deodar and hemlock tree builders.
# Z up, metres, trunk base at the origin. Everything works on meshes in world space (transforms applied).
import bpy, bmesh, math, random, mathutils, os, sys
from mathutils import Vector

def log(*a):
    print('TREE', *a, flush=True)

# ------------------------------------------------------------------ basics
def apply_world(o):
    o.data.transform(o.matrix_world)
    o.parent = None
    o.matrix_world = mathutils.Matrix.Identity(4)

def new_obj(name, me, mats=()):
    me.name = name
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    for m in mats: me.materials.append(m)
    return o

def copy_obj(o, name):
    me = o.data.copy()
    n = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(n)
    return n

def tri_count(o):
    me = o.data
    me.calc_loop_triangles()
    return len(me.loop_triangles)

def bounds(o):
    zs = [v.co for v in o.data.vertices]
    mn = Vector((min(p[i] for p in zs) for i in range(3)))
    mx = Vector((max(p[i] for p in zs) for i in range(3)))
    return mn, mx

def trim_below(o, zmin):
    """removes the faces whose centre is below zmin (roots under the ground) and the loose vertices"""
    bm = bmesh.new(); bm.from_mesh(o.data)
    bad = [f for f in bm.faces if f.calc_center_median().z < zmin]
    bmesh.ops.delete(bm, geom=bad, context='FACES')
    loose = [v for v in bm.verts if not v.link_faces]
    bmesh.ops.delete(bm, geom=loose, context='VERTS')
    bm.to_mesh(o.data); bm.free()

def merge_distance(o, d=1e-4):
    bm = bmesh.new(); bm.from_mesh(o.data)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=d)
    bm.to_mesh(o.data); bm.free()

def drop_small_parts(o, min_faces):
    """deletes loose parts (connected by edges) with fewer faces than min_faces: floating twig crumbs left by the decimation"""
    bm = bmesh.new(); bm.from_mesh(o.data); bm.faces.ensure_lookup_table()
    seen = set(); kill = []
    for f in bm.faces:
        if f.index in seen: continue
        st = [f]; seen.add(f.index); part = []
        while st:
            c = st.pop(); part.append(c)
            for e in c.edges:
                for g in e.link_faces:
                    if g.index not in seen: seen.add(g.index); st.append(g)
        if len(part) < min_faces: kill += part
    if kill: bmesh.ops.delete(bm, geom=kill, context='FACES')
    loose = [v for v in bm.verts if not v.link_faces]
    if loose: bmesh.ops.delete(bm, geom=loose, context='VERTS')
    bm.to_mesh(o.data); bm.free()

def decimate(o, ratio):
    md = o.modifiers.new('dec', 'DECIMATE'); md.decimate_type = 'COLLAPSE'; md.ratio = ratio; md.use_collapse_triangulate = True
    bpy.context.view_layer.objects.active = o
    for s in bpy.context.selected_objects: s.select_set(False)
    o.select_set(True)
    bpy.ops.object.modifier_apply(modifier=md.name)

# ------------------------------------------------------------------ the shape of a variant
def deform(o, H, scale_xy=1.0, scale_z=1.0, mirror=False, droop=0.0, twist=0.0, bend=(0.0, 0.0), crown_r=5.0, profile=(1.0, 0.0)):
    """one position function for every LOD of a variant (so the LODs stay on top of each other):
    scale, mirror in x, drooping branch tips (z falls with the square of the distance from the trunk), twist about z with height, bend of the whole stem.
    H = height of the tree AFTER the scaling, crown_r = widest crown radius AFTER the scaling"""
    for v in o.data.vertices:
        x, y, z = v.co
        x *= scale_xy; y *= scale_xy; z *= scale_z
        if mirror: x = -x
        t = max(0.0, min(1.0, z / H))
        f = profile[0] + profile[1] * t                        # radial profile: a pyramid crown needs less width high up
        x *= f; y *= f
        r = math.hypot(x, y)
        if droop and z > 1.0:
            z -= droop * (r / crown_r) ** 2 * H * 0.05 * min(1.0, z / (0.25 * H))
        if twist:
            a = twist * t
            x, y = x * math.cos(a) - y * math.sin(a), x * math.sin(a) + y * math.cos(a)
        if bend[0] or bend[1]:
            x += bend[0] * t * t * H; y += bend[1] * t * t * H
        v.co = Vector((x, y, z))
    if mirror:
        bm = bmesh.new(); bm.from_mesh(o.data)
        bmesh.ops.reverse_faces(bm, faces=bm.faces)
        bm.to_mesh(o.data); bm.free()
    o.data.update()

# ------------------------------------------------------------------ cards (islands of connected faces)
def islands(o, mat_index=None):
    bm = bmesh.new(); bm.from_mesh(o.data); bm.faces.ensure_lookup_table()
    fs = set(f.index for f in bm.faces if mat_index is None or f.material_index == mat_index)
    seen = set(); out = []
    for f in bm.faces:
        if f.index not in fs or f.index in seen: continue
        st = [f]; seen.add(f.index); part = []
        while st:
            c = st.pop(); part.append(c.index)
            for e in c.edges:
                for g in e.link_faces:
                    if g.index in fs and g.index not in seen: seen.add(g.index); st.append(g)
        out.append(part)
    bm.free()
    return out

def thin_islands(o, mat_index, keep, grow, seed, H, radial_bias=0.8, anchor='centroid'):
    """keeps the fraction `keep` of the card islands of one material (outer ones more often: the silhouette stays), scales each kept island about its centroid
    (or its lowest point for 'base') by `grow` so that the foliage keeps its coverage."""
    rnd = random.Random(seed)
    isl = islands(o, mat_index)
    bm = bmesh.new(); bm.from_mesh(o.data); bm.faces.ensure_lookup_table()
    info = []
    maxr = 1e-6
    for part in isl:
        vs = set(v for fi in part for v in bm.faces[fi].verts)
        c = sum((v.co for v in vs), Vector()) / len(vs)
        info.append((part, vs, c)); maxr = max(maxr, math.hypot(c.x, c.y))
    kept = []
    for part, vs, c in info:
        w = (1.0 - radial_bias) + radial_bias * (math.hypot(c.x, c.y) / maxr)       # 0.2 .. 1.0 : the outer ring is kept more often
        kept.append(rnd.random() < keep * (0.6 + 0.8 * w) * (1.0 + 0.0))
    drop = []
    for (part, vs, c), k in zip(info, kept):
        if not k: drop += [bm.faces[fi] for fi in part]; continue
        if anchor == 'base':
            a = min(vs, key=lambda v: v.co.z).co.copy()
        else: a = c
        for v in vs: v.co = a + (v.co - a) * grow
    bmesh.ops.delete(bm, geom=drop, context='FACES')
    loose = [v for v in bm.verts if not v.link_faces]
    if loose: bmesh.ops.delete(bm, geom=loose, context='VERTS')
    bm.to_mesh(o.data); bm.free()

# ------------------------------------------------------------------ wind mask in the vertex colours
def paint_wind(o, H, card_mats=(), seed=1):
    """vertex colour 'Col' (the contract of the foliage master material, Docs/HTS_WORLDGEN_PLUGIN.md I126):
    R = whole stem sway weight, rises with the square of the height (0 at the trunk base .. 1 at the top)
    G = a random number per card (phase of the flutter), 0.5 on bark
    B = twig flutter weight: 0 where a card is fixed, 1 at its far end; 0 on bark
    A = 1"""
    me = o.data
    isl = islands(o, None)
    # which island each face belongs to
    face_isl = {}
    for k, part in enumerate(isl):
        for fi in part: face_isl[fi] = k
    me.calc_loop_triangles()
    vcol = {}
    rnd = random.Random(seed)
    phase = {}; ext = {}
    for k, part in enumerate(isl):
        mi = me.polygons[part[0]].material_index
        if mi in card_mats:
            vs = set(v for fi in part for v in me.polygons[fi].vertices)
            cs = [me.vertices[v].co for v in vs]
            c = sum(cs, Vector()) / len(cs)
            # the fixed end of a card is its vertex nearest the trunk axis ... or the lowest one: use the vertex nearest to the centre axis
            a = min(cs, key=lambda p: math.hypot(p.x, p.y) + 0.3 * abs(p.z - c.z))
            L = max((p - a).length for p in cs) + 1e-6
            phase[k] = rnd.random(); ext[k] = (a, L)
    if 'Col' in me.color_attributes: me.color_attributes.remove(me.color_attributes['Col'])
    ca = me.color_attributes.new('Col', 'BYTE_COLOR', 'CORNER')
    for p in me.polygons:
        k = face_isl.get(p.index)
        for li in p.loop_indices:
            v = me.vertices[me.loops[li].vertex_index].co
            r = max(0.0, min(1.0, v.z / H)) ** 2
            if k in phase:
                a, L = ext[k]
                g = phase[k]; b = max(0.0, min(1.0, (v - a).length / L))
            else: g = 0.5; b = 0.0
            ca.data[li].color = (r, g, b, 1.0)
    me.color_attributes.active_color = ca
    me.color_attributes.render_color_index = list(me.color_attributes.keys()).index('Col')

# ------------------------------------------------------------------ billboard cross
def billboard(name, H, width, mat, atlas_cols=2):
    """two crossed quads of the height H and the width `width`; the left half of the atlas is the view along +y (quad in the x-z plane), the right half the view along -x"""
    me = bpy.data.meshes.new(name)
    w = width / 2.0
    verts = [(-w, 0, 0), (w, 0, 0), (w, 0, H), (-w, 0, H), (0, -w, 0), (0, w, 0), (0, w, H), (0, -w, H)]
    faces = [(0, 1, 2, 3), (4, 5, 6, 7)]
    me.from_pydata(verts, [], faces)
    uv = me.uv_layers.new(name='uv0')
    uvs = [[(0, 0), (0.5, 0), (0.5, 1), (0, 1)], [(0.5, 0), (1, 0), (1, 1), (0.5, 1)]]
    for p, q in zip(me.polygons, uvs):
        for li, t in zip(p.loop_indices, q): uv.data[li].uv = t
    me.materials.append(mat)
    o = new_obj(name, me)
    for p in me.polygons: p.use_smooth = True
    return o

def set_up_normals(o):
    """the billboard's normals all point up: the same light on the whole card, no hard side"""
    me = o.data
    try:
        me.normals_split_custom_set([(0, 0, 1)] * len(me.loops))
    except Exception as e:
        log('custom normals failed', e)

# ------------------------------------------------------------------ export
def export_fbx(objs, path):
    for s in bpy.context.selected_objects: s.select_set(False)
    for o in objs: o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={'MESH'}, apply_scale_options='FBX_SCALE_ALL', axis_forward='-Y', axis_up='Z',
                             mesh_smooth_type='FACE', path_mode='STRIP', colors_type='LINEAR', bake_space_transform=False, use_mesh_modifiers=False)

def keep_largest_parts(o, n):
    """keeps the n largest loose parts (the trunk and the thickest branches), deletes the rest (the thousands of little twigs of a scanned tree)"""
    bm = bmesh.new(); bm.from_mesh(o.data); bm.faces.ensure_lookup_table()
    seen = set(); parts = []
    for f in bm.faces:
        if f.index in seen: continue
        st = [f]; seen.add(f.index); part = []
        while st:
            c = st.pop(); part.append(c)
            for e in c.edges:
                for g in e.link_faces:
                    if g.index not in seen: seen.add(g.index); st.append(g)
        parts.append(part)
    parts.sort(key=len, reverse=True)
    kill = [f for p in parts[n:] for f in p]
    if kill: bmesh.ops.delete(bm, geom=kill, context='FACES')
    loose = [v for v in bm.verts if not v.link_faces]
    if loose: bmesh.ops.delete(bm, geom=loose, context='VERTS')
    bm.to_mesh(o.data); bm.free()
    return len(parts)

def split_parts(o):
    """loose parts of a mesh as lists of face indices, largest first"""
    bm = bmesh.new(); bm.from_mesh(o.data); bm.faces.ensure_lookup_table()
    seen = set(); parts = []
    for f in bm.faces:
        if f.index in seen: continue
        st = [f]; seen.add(f.index); part = []
        while st:
            c = st.pop(); part.append(c.index)
            for e in c.edges:
                for g in e.link_faces:
                    if g.index not in seen: seen.add(g.index); st.append(g)
        parts.append(part)
    bm.free()
    parts.sort(key=len, reverse=True)
    return parts

def extract_part(o, part, name):
    """a new object with only the given faces of o"""
    bm = bmesh.new(); bm.from_mesh(o.data); bm.faces.ensure_lookup_table()
    keep = set(part)
    kill = [f for f in bm.faces if f.index not in keep]
    bmesh.ops.delete(bm, geom=kill, context='FACES')
    loose = [v for v in bm.verts if not v.link_faces]
    if loose: bmesh.ops.delete(bm, geom=loose, context='VERTS')
    me = bpy.data.meshes.new(name); bm.to_mesh(me); bm.free()
    n = bpy.data.objects.new(name, me); bpy.context.scene.collection.objects.link(n)
    return n

def branch_tubes(src, parts, sides, segs, tile_m=1.2, min_len=0.4):
    """a new mesh: each part (a scanned branch of thousands of triangles) becomes a tapering tube of sides x segs quads along its principal axis, base end = the end nearest the trunk axis.
    UV: u round the tube, v along it (one bark tile per tile_m metres)."""
    import numpy as np
    me = src.data
    P = np.array([v.co[:] for v in me.vertices], dtype=np.float64)
    verts = []; faces = []; uvs = []
    for part in parts:
        vi = sorted(set(me.loops[li].vertex_index for fi in part for li in me.polygons[fi].loop_indices))
        pts = P[vi]
        c = pts.mean(axis=0)
        w, V = np.linalg.eigh(np.cov((pts - c).T))
        a = V[:, 2]
        t = (pts - c) @ a
        t0, t1 = t.min(), t.max()
        if t1 - t0 < min_len: continue
        full = t1 - t0
        if np.hypot(*(c + a * t0)[:2]) > np.hypot(*(c + a * t1)[:2]):      # make t0 the end nearest the trunk axis
            a = -a; t = -t; t0, t1 = t.min(), t.max()
        t1 = t0 + 0.78 * (t1 - t0)
        u = np.cross(a, [0, 0, 1.0])
        if np.linalg.norm(u) < 1e-6: u = np.cross(a, [1.0, 0, 0])
        u /= np.linalg.norm(u); v = np.cross(a, u)
        base = len(verts)
        for i in range(segs + 1):
            ti = t0 + (t1 - t0) * i / segs
            win = max((t1 - t0) / (2 * segs), 0.05)
            sel = np.abs(t - ti) <= win
            if sel.sum() < 3: sel = np.abs(t - ti) <= win * 3
            q = pts[sel] - c
            ctr = c + a * ti + ((q - np.outer(q @ a, a)).mean(axis=0) if sel.sum() else 0)
            rr = np.linalg.norm((pts[sel] - ctr) - np.outer((pts[sel] - ctr) @ a, a), axis=1).mean() if sel.sum() else 0.02
            rr = max(rr, 0.008) * (1.0 - 0.55 * i / segs)
            for j in range(sides + 1):                 # the first ring vertex is repeated with u = 1: no stripe of texture across the seam
                ang = 2 * math.pi * j / sides
                verts.append(tuple(ctr + (math.cos(ang) * u + math.sin(ang) * v) * rr))
                uvs.append((j / sides, (t1 - t0) * i / segs / tile_m))
        for i in range(segs):
            for j in range(sides):
                a0 = base + i * (sides + 1) + j; a1 = a0 + 1
                b0 = a0 + sides + 1; b1 = a1 + sides + 1
                faces.append((a0, a1, b1)); faces.append((a0, b1, b0))
    nm = bpy.data.meshes.new('tubes')
    nm.from_pydata(verts, [], faces)
    uv = nm.uv_layers.new(name='uv0')
    for p in nm.polygons:
        for li in p.loop_indices: uv.data[li].uv = uvs[nm.loops[li].vertex_index]
    # the seam: the last quad of every ring wraps u from (S-1)/S to 0: give it u = 1
    return nm

def flat_wind(o, g=0.5):
    """a wind colour that does not move (billboards): R 0, G g, B 0"""
    me = o.data
    if 'Col' in me.color_attributes: me.color_attributes.remove(me.color_attributes['Col'])
    ca = me.color_attributes.new('Col', 'BYTE_COLOR', 'CORNER')
    for li in range(len(me.loops)): ca.data[li].color = (0.0, g, 0.0, 1.0)

def trim_roots(o, zmax, rmin):
    """removes the faces whose centre is lower than zmax and farther than rmin from the trunk axis: the surface roots of a scan (a tree in the forest stands in a verge, the roots make it look as if it floated)"""
    bm = bmesh.new(); bm.from_mesh(o.data)
    bad = [f for f in bm.faces if f.calc_center_median().z < zmax and math.hypot(*f.calc_center_median()[:2]) > rmin]
    bmesh.ops.delete(bm, geom=bad, context='FACES')
    loose = [v for v in bm.verts if not v.link_faces]
    if loose: bmesh.ops.delete(bm, geom=loose, context='VERTS')
    bm.to_mesh(o.data); bm.free()
