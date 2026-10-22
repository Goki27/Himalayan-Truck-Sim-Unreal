"""Gantry kit (HtsRoads), modelled in Blender: the parts of an overhead gantry that the sign kit does not have. The boards of a gantry are KIT parts (plate + letter / arrow / Hindi-word instances, Tools/roads/gen_gantries.py),
this file makes what carries them. One FBX each, same FBX export call and conventions as the sign kit (1 unit = 1 m, Z up, `axis_forward='-Y'`, `FBX_SCALE_ALL`, one mesh named like the file, slot M_HTS_Sign_Metal):
    SM_HTS_GantryLeg            octagonal tube 0.42 m across, pivot on the GROUND LINE of the leg (x = y = z = 0), reaches 2 m below it (buried) and LEG_H0 m above it: the instance is scaled in z to the height it needs
    SM_HTS_GantryTruss_S<span>  triangular truss over the road: pivot on the ROAD CENTRE LINE (x = y = 0) at the axis height of the two bottom chords (z = 0), top chord at z = +truss_h, runs along Y, the board face side is +X,
                                with the saddles that tie the chords to the legs (at y = +-span / 2) and a knee brace each side; span = leg axis to leg axis (17 / 17.5 / 24 m ...)
    SM_HTS_GantryClamp          the bracket that hangs a board on the front bottom chord: x 0.40 .. back_x (the back of the board), z -(hang + 0.6) .. +0.09 around the bottom chord axis, pivot at its y centre on the chord axis
    SM_HTS_SignWord_hi_<key>    Hindi words that the gantry boards need and the sign kit does not have (outlines from Data/Regions/<region>/gantry_hindi_words.json), built with Tools/blender/make_sign_kit.build_words
The face of every board is +X, +Y is the right hand of the driver who looks at the face (as the sign kit). Numbers (spans, heights) come from <region>/gantry_kit_spec.json written by gen_gantries.py.
Run inside Blender (MCP or the text editor):  g = {'__name__': 'gantry_kit'}; exec(open(PATH).read(), g); g['build_gantry_kit'](spec_json, out_dir, words_json=None)
Writes <out_dir>/*.fbx and gantry_kit_manifest.json (measured: triangles, bounding boxes, leg height)."""
import bpy, bmesh, contextlib, io, json, math, os, re, sys, time
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__)) if '__file__' in globals() else 'D:/HimalayanTruckSim_UE/HimalayanTruckSim/Tools/blender'
SCENE = 'HTS_GantryKit'
METAL = 'M_HTS_Sign_Metal'
LEG_R = 0.21               # leg: octagonal tube, 0.42 m across
LEG_SEGS = 8
CHORD_R = 0.07             # truss chords: 140 mm tubes
TRUSS_HALF_W = 0.45        # the two bottom chords stand at x = +-0.45, the top chord at x = 0
OVERHANG = 0.45            # the truss reaches this far past the leg axes
WEB_R = 0.035
BRACE_R = 0.05
PANEL = 3.4                # web panel length (m), rounded up to whole panels


def get_scene():
    scn = bpy.data.scenes.get(SCENE) or bpy.data.scenes.new(SCENE)
    scn.unit_settings.system = 'METRIC'; scn.unit_settings.scale_length = 1.0
    return scn


def get_mat():
    m = bpy.data.materials.get(METAL)
    if m is None:
        m = bpy.data.materials.new(METAL); m.use_nodes = True
        b = m.node_tree.nodes.get('Principled BSDF')
        b.inputs['Base Color'].default_value = (0.42, 0.43, 0.45, 1.0); b.inputs['Metallic'].default_value = 0.85; b.inputs['Roughness'].default_value = 0.42
        m.diffuse_color = (0.42, 0.43, 0.45, 1.0)
    return m


class GMB:
    """One mesh, built with bmesh; everything in the single slot M_HTS_Sign_Metal."""
    def __init__(self, name):
        self.name = name; self.bm = bmesh.new(); self.uv = self.bm.loops.layers.uv.new('UVMap')

    def v(self, x, y, z): return self.bm.verts.new((x, y, z))

    def face(self, vs, uvs):
        try:
            f = self.bm.faces.new(vs)
        except ValueError:
            return None
        f.material_index = 0
        for l, uv in zip(f.loops, uvs): l[self.uv].uv = uv
        return f

    def box(self, x0, x1, y0, y1, z0, z1, uvscale=0.5):
        V = [[[self.v(x, y, z) for z in (z0, z1)] for y in (y0, y1)] for x in (x0, x1)]
        s = uvscale
        def q(a, b, c, d, uvs): self.face([a, b, c, d], uvs)
        q(V[1][0][0], V[1][1][0], V[1][1][1], V[1][0][1], [(y0 * s, z0 * s), (y1 * s, z0 * s), (y1 * s, z1 * s), (y0 * s, z1 * s)])     # +X
        q(V[0][1][0], V[0][0][0], V[0][0][1], V[0][1][1], [(y1 * s, z0 * s), (y0 * s, z0 * s), (y0 * s, z1 * s), (y1 * s, z1 * s)])     # -X
        q(V[0][1][0], V[0][1][1], V[1][1][1], V[1][1][0], [(x0 * s, z0 * s), (x0 * s, z1 * s), (x1 * s, z1 * s), (x1 * s, z0 * s)])     # +Y
        q(V[0][0][0], V[1][0][0], V[1][0][1], V[0][0][1], [(x0 * s, z0 * s), (x1 * s, z0 * s), (x1 * s, z1 * s), (x0 * s, z1 * s)])     # -Y
        q(V[0][0][1], V[1][0][1], V[1][1][1], V[0][1][1], [(x0 * s, y0 * s), (x1 * s, y0 * s), (x1 * s, y1 * s), (x0 * s, y1 * s)])     # +Z
        q(V[0][0][0], V[0][1][0], V[1][1][0], V[1][0][0], [(x0 * s, y0 * s), (x0 * s, y1 * s), (x1 * s, y1 * s), (x1 * s, y0 * s)])     # -Z

    def tube(self, p0, p1, r, segs, cap0=False, cap1=False, uvlen=0.3):
        """Prism along p0 -> p1 (any direction), `segs` sides, optional end caps."""
        a = Vector(p0); b = Vector(p1)
        d = b - a; L = d.length
        d.normalize()
        ref = Vector((0.0, 0.0, 1.0)) if abs(d.z) < 0.9 else Vector((1.0, 0.0, 0.0))
        u = d.cross(ref); u.normalize()
        v = d.cross(u); v.normalize()
        r0 = []; r1 = []
        for k in range(segs):
            ang = 2.0 * math.pi * k / segs
            off = u * (r * math.cos(ang)) + v * (r * math.sin(ang))
            r0.append(self.bm.verts.new(a + off)); r1.append(self.bm.verts.new(b + off))
        for k in range(segs):
            k2 = (k + 1) % segs
            self.face([r0[k], r0[k2], r1[k2], r1[k]], [(k / segs, 0.0), ((k + 1) / segs, 0.0), ((k + 1) / segs, L * uvlen), (k / segs, L * uvlen)])
        if cap1: self.face(list(r1), [(0.5, 0.5)] * segs)
        if cap0: self.face(list(reversed(r0)), [(0.5, 0.5)] * segs)

    def finish(self):
        me = bpy.data.meshes.new(self.name)
        self.bm.to_mesh(me); self.bm.free()
        me.materials.append(get_mat())
        me.update()
        return me


def tri_count(me):
    me.calc_loop_triangles()
    return len(me.loop_triangles)


def export_mesh(me, path):
    scn = get_scene(); vl = scn.view_layers[0]
    ob = bpy.data.objects.new(me.name, me); scn.collection.objects.link(ob)
    for o in scn.objects: o.select_set(False, view_layer=vl)
    ob.select_set(True, view_layer=vl); vl.objects.active = ob
    with contextlib.redirect_stdout(io.StringIO()), bpy.context.temp_override(scene=scn, view_layer=vl, active_object=ob, selected_objects=[ob], selected_editable_objects=[ob]):
        bpy.ops.export_scene.fbx(filepath=path, use_selection=True, apply_scale_options='FBX_SCALE_ALL', axis_forward='-Y', axis_up='Z', mesh_smooth_type='FACE', path_mode='STRIP')
    bpy.data.objects.remove(ob, do_unlink=True)


# ================================================================================ the meshes
def mesh_leg(spec):
    mb = GMB('SM_HTS_GantryLeg')
    mb.tube((0.0, 0.0, -spec.get('leg_sink', 2.0)), (0.0, 0.0, spec.get('leg_h0', 14.0)), LEG_R, LEG_SEGS, cap1=True, uvlen=0.25)
    return mb.finish()


def mesh_clamp(spec):
    mb = GMB('SM_HTS_GantryClamp')
    mb.box(TRUSS_HALF_W - 0.05, spec.get('back_x', 0.59), -0.07, 0.07, -(spec.get('hang', 0.14) + 0.6), 0.09)
    return mb.finish()


def truss_name(span): return 'SM_HTS_GantryTruss_S' + ('%g' % span).replace('.', 'p')


def mesh_truss(span, spec):
    mb = GMB(truss_name(span))
    th = spec.get('truss_h', 0.85)
    L = span + 2 * OVERHANG
    mb.tube((0.0, -L / 2, th), (0.0, L / 2, th), CHORD_R, 6, cap0=True, cap1=True)                            # top chord
    for sx in (-TRUSS_HALF_W, TRUSS_HALF_W):                                                                    # bottom chords
        mb.tube((sx, -L / 2, 0.0), (sx, L / 2, 0.0), CHORD_R, 6, cap0=True, cap1=True)
    npn = max(4, int(math.ceil(L / PANEL)))
    p = L / npn
    for sx in (-TRUSS_HALF_W, TRUSS_HALF_W):                                                                    # Warren web between the top chord and each bottom chord
        for j in range(npn):
            yb0 = -L / 2 + j * p; yt = yb0 + p / 2; yb1 = yb0 + p
            mb.tube((sx, yb0, 0.0), (0.0, yt, th), WEB_R, 3)
            mb.tube((0.0, yt, th), (sx, yb1, 0.0), WEB_R, 3)
    for sg in (-1.0, 1.0):                                                                                      # saddle that ties the bottom chords to the leg, knee brace into the leg
        mb.box(-TRUSS_HALF_W - 0.10, TRUSS_HALF_W + 0.10, sg * span / 2 - 0.10, sg * span / 2 + 0.10, -0.10, 0.10)
        mb.tube((0.0, sg * (span / 2 - 0.12), -1.7), (0.0, sg * (span / 2 - 2.0), -0.12), BRACE_R, 4)
    return mb.finish()


def bbox(me):
    co = [v.co for v in me.vertices]
    return [round(min(c.x for c in co), 3), round(max(c.x for c in co), 3), round(min(c.y for c in co), 3), round(max(c.y for c in co), 3), round(min(c.z for c in co), 3), round(max(c.z for c in co), 3)]


def build_gantry_kit(spec_json, out_dir, words_json=None):
    """Builds + exports the leg, the clamp and one truss per span of the spec, the Hindi words of words_json (if any, into out_dir too) and writes gantry_kit_manifest.json."""
    t0 = time.time()
    spec = json.load(open(spec_json, encoding='utf-8'))
    os.makedirs(out_dir, exist_ok=True)
    man = dict(version=1, units='m', note='Tools/blender/make_gantry_kit.py', spec=spec, meshes={})
    for me in [mesh_leg(spec), mesh_clamp(spec)] + [mesh_truss(s, spec) for s in spec['spans']]:
        export_mesh(me, os.path.join(out_dir, me.name + '.fbx'))
        man['meshes'][me.name] = dict(tris=tri_count(me), bbox=bbox(me))
        bpy.data.meshes.remove(me)
    leg = man['meshes']['SM_HTS_GantryLeg']
    man['leg_h0'] = leg['bbox'][5]; man['leg_sink'] = -leg['bbox'][4]
    man['trusses'] = [dict(span=s, mesh=truss_name(s)) for s in spec['spans']]
    if words_json and os.path.exists(words_json) and json.load(open(words_json, encoding='utf-8')):
        g = {'__name__': 'make_sign_kit'}
        exec(compile(open(os.path.join(HERE, 'make_sign_kit.py'), encoding='utf-8').read(), 'make_sign_kit.py', 'exec'), g)
        man['words'] = g['build_words'](words_json, out_dir)
    json.dump(man, open(os.path.join(out_dir, 'gantry_kit_manifest.json'), 'w', encoding='utf-8'), indent=1)
    print('gantry kit: %d meshes, %d triangles (%.1f s)' % (len(man['meshes']), sum(m['tris'] for m in man['meshes'].values()), time.time() - t0))
    return man


def check_gantry_kit(out_dir):
    """Re-imports every FBX of the kit (same axis settings as the export) and measures it: one mesh named like the file, one slot, triangles, bounding box."""
    scn = get_scene(); vl = scn.view_layers[0]
    rows = []
    for fn in sorted(os.listdir(out_dir)):
        if not fn.endswith('.fbx') or not fn.startswith('SM_HTS_Gantry'): continue
        before = set(bpy.data.objects.keys()); before_mats = set(bpy.data.materials.keys())
        with contextlib.redirect_stdout(io.StringIO()), bpy.context.temp_override(scene=scn, view_layer=vl):
            bpy.ops.import_scene.fbx(filepath=os.path.join(out_dir, fn), axis_forward='-Y', axis_up='Z', use_manual_orientation=True)
        new = [bpy.data.objects[n] for n in bpy.data.objects.keys() if n not in before]
        ms = [o for o in new if o.type == 'MESH']
        row = dict(file=fn, objects=len(new), meshes=len(ms))
        if len(ms) == 1:
            o = ms[0]; me = o.data
            co = [o.matrix_world @ v.co for v in me.vertices]
            row.update(mesh_name=o.name, materials=[re.sub(r'\.\d{3}$', '', m.name) if m else None for m in me.materials], tris=tri_count(me), scale=[round(c, 4) for c in o.matrix_world.to_scale()],
                       bbox=[round(min(c.x for c in co), 3), round(max(c.x for c in co), 3), round(min(c.y for c in co), 3), round(max(c.y for c in co), 3), round(min(c.z for c in co), 3), round(max(c.z for c in co), 3)])
        for o in new:
            me = o.data if o.type == 'MESH' else None
            bpy.data.objects.remove(o, do_unlink=True)
            if me is not None and me.users == 0: bpy.data.meshes.remove(me)
        for n in list(bpy.data.materials.keys()):
            if n not in before_mats and bpy.data.materials[n].users == 0: bpy.data.materials.remove(bpy.data.materials[n])
        rows.append(row)
    return rows


def cleanup():
    """Removes the work scene (nothing else of the open Blender file is touched)."""
    scn = bpy.data.scenes.get(SCENE)
    if scn is not None:
        for o in list(scn.objects): bpy.data.objects.remove(o, do_unlink=True)
        bpy.data.scenes.remove(scn)
    for me in list(bpy.data.meshes):
        if me.users == 0 and (me.name.startswith('SM_HTS_Gantry') or me.name.startswith('SM_HTS_SignWord_hi_')): bpy.data.meshes.remove(me)
    for m in list(bpy.data.materials):
        if m.users == 0 and re.match(r'^M_HTS_Sign_(Green|White|Metal|Yellow|Black)\.\d{3}$', m.name): bpy.data.materials.remove(m)


if __name__ == '__main__' and '--' in sys.argv:
    a = sys.argv[sys.argv.index('--') + 1:]
    build_gantry_kit(a[0], a[1], a[2] if len(a) > 2 else None)
