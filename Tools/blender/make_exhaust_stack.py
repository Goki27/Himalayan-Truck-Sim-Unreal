"""Exhaust stack of the player truck (Blender, headless, never ships): blender -b --factory-startup --python Tools/blender/make_exhaust_stack.py -- <out_dir>
Writes SM_HTS_ExhaustStack.fbx + import_manifest.tsv (kind fbxkit, ImportAssets task) and asserts the numbers below.
It replaces the engine cylinder that UHtsExhaustSmoke drew (Vehicle/HtsExhaustSmoke.cpp): SAME PIVOT AND AXIS, the pipe's centre is the origin, Z up, 270 cm long and 12.5 cm across (the Tahr's drawn stack:
base 0.9 m, outlet 3.6 m, pipe 0.10 m x 1.25), so the C++ scale is (Dia / 0.125, Dia / 0.125, Len / 2.7) = 1 for the Tahr. Open at the top (the smoke leaves from inside the flared lip), a perforated-looking heat
shield sleeve on the lower third (plain sleeve, one material slot, the C++ tints it), three clamp bands, a base flange and two straps that reach forward (+X, to the cab's back wall).
Generic part, no brand. The geometry is built in centimetres and scaled by 0.01 before the export, as the kits are: 1 Blender unit = 1 m, FBX_SCALE_NONE writes the cm numbers the legacy importer wants (the first version exported 270 units and came into the editor 100 times too big: the script now re-imports its own FBX and asserts 37.35 x 18 x 270 cm).""" 
import bpy, bmesh, math, os, sys, json
from mathutils import Vector

SEG = 32
HALF = 135.0                          # half length (cm)
R_OUT, R_IN = 6.25, 5.85              # pipe wall
R_LIP = 7.9                           # flared lip
STRAP_X = 28.0                        # straps reach this far forward (+X)

# the profile, one closed loop (r, z), going up the outside and down the inside: (radius cm, z cm)
PROFILE = []
def add(r, z): PROFILE.append((r, z))
# base flange, then the pipe up the outside with bands, shield and the flared lip, then back down the inside
add(R_IN, -HALF); add(9.0, -HALF); add(9.0, -HALF + 1.4); add(R_OUT, -HALF + 1.4)
add(R_OUT, -HALF + 6.0)
# heat shield sleeve: lower third, 80 cm, ends with rims
add(7.6, -HALF + 6.0); add(7.6, -HALF + 7.0); add(7.4, -HALF + 7.0)
add(7.4, -HALF + 84.0); add(7.6, -HALF + 84.0); add(7.6, -HALF + 85.0); add(R_OUT, -HALF + 85.0)
# clamp bands at z = -15, +55
for zc in (-15.0, 55.0):
    add(R_OUT, zc - 2.0); add(7.2, zc - 2.0); add(7.2, zc + 2.0); add(R_OUT, zc + 2.0)
# flared bell and rolled lip at the outlet
add(R_OUT, HALF - 14.0); add(6.9, HALF - 7.0); add(R_LIP, HALF - 1.2); add(R_LIP, HALF); add(R_LIP - 0.5, HALF); add(R_LIP - 0.6, HALF - 1.0)
add(6.5, HALF - 7.0); add(R_IN, HALF - 14.0)


def build():
    bm = bmesh.new()
    rings = []
    for (r, z) in PROFILE:
        rings.append([bm.verts.new((r * math.cos(2 * math.pi * k / SEG), r * math.sin(2 * math.pi * k / SEG), z)) for k in range(SEG)])
    n = len(rings)
    for i in range(n):
        a, b = rings[i], rings[(i + 1) % n]
        for k in range(SEG):
            k2 = (k + 1) % SEG
            try: bm.faces.new((a[k], a[k2], b[k2], b[k]))
            except ValueError: pass
    # two straps (box from the pipe surface forward) and their wall plates
    for zc in (-60.0, 40.0):
        for (cx, sx, sy, sz) in ((0.5 * (R_OUT + STRAP_X) - 0.0, STRAP_X - R_OUT, 4.0, 0.7), (STRAP_X, 0.7, 9.0, 9.0)):
            r = bmesh.ops.create_cube(bm, size=1.0)
            for v in r['verts']:
                v.co = Vector((v.co.x * sx + cx, v.co.y * sy, v.co.z * sz + zc))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    me = bpy.data.meshes.new('SM_HTS_ExhaustStack')
    bm.to_mesh(me); bm.free()
    for p in me.polygons: p.use_smooth = True
    ob = bpy.data.objects.new('SM_HTS_ExhaustStack', me)
    bpy.context.scene.collection.objects.link(ob)
    mat = bpy.data.materials.new('M_HTS_ExhaustStack'); mat.diffuse_color = (0.05, 0.05, 0.055, 1.0)
    me.materials.append(mat)
    return ob


def sharpen(ob):
    # sharp where the angle between the faces is large: the rings of the profile and the strap boxes; the smooth parts of the pipe stay round
    bm = bmesh.new(); bm.from_mesh(ob.data)
    for e in bm.edges:
        if len(e.link_faces) == 2 and e.calc_face_angle(0.0) > math.radians(35.0): e.smooth = False
    bm.to_mesh(ob.data); bm.free()


def check(ob):
    me = ob.data
    zs = [v.co.z for v in me.vertices]; xs = [v.co.x for v in me.vertices]; ys = [v.co.y for v in me.vertices]
    rep = dict(z=[round(min(zs), 2), round(max(zs), 2)], x=[round(min(xs), 2), round(max(xs), 2)], y=[round(min(ys), 2), round(max(ys), 2)], tris=sum(len(p.vertices) - 2 for p in me.polygons))
    assert abs(min(zs) + HALF) < 0.01 and abs(max(zs) - HALF) < 0.01, 'pivot must be the pipe centre, 270 cm long: %s' % rep
    assert abs(min(xs) + 9.0) < 0.01 and abs(max(xs) - (STRAP_X + 0.35)) < 0.01, 'x extent: %s' % rep          # the base flange (9 cm radius) backwards, strap plate forwards
    assert abs(max(abs(y) for y in ys) - 9.0) < 0.01, 'y extent: %s' % rep
    assert rep['tris'] < 2500, 'too many triangles: %s' % rep
    # the opening at the top must stay open: no face closes the inner radius at z = +HALF (the lip is a ring, not a disc)
    top = [p for p in me.polygons if all(abs(me.vertices[i].co.z - HALF) < 1e-4 for i in p.vertices)]
    assert top and all(math.hypot(*p.center[:2]) > R_IN for p in top), 'the outlet is closed'
    loose = [v.index for v in me.vertices if not any(v.index in p.vertices for p in me.polygons)]
    assert not loose, 'loose vertices %s' % loose[:5]
    return rep


def main():
    out = sys.argv[sys.argv.index('--') + 1] if '--' in sys.argv else '.'
    os.makedirs(out, exist_ok=True)
    ob = build(); sharpen(ob)
    rep = check(ob)
    ob.scale = (0.01, 0.01, 0.01)                      # 1 Blender unit = 1 m (the kits' convention); FBX_SCALE_NONE then writes the cm numbers
    bpy.context.view_layer.objects.active = ob; ob.select_set(True); bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    for o in bpy.context.scene.objects: o.select_set(o is ob)
    bpy.context.view_layer.objects.active = ob
    path = os.path.join(out, 'SM_HTS_ExhaustStack.fbx')
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={'MESH'}, apply_scale_options='FBX_SCALE_NONE', axis_forward='-Y', axis_up='Z', mesh_smooth_type='EDGE', path_mode='STRIP')
    root = out.replace('\\', '/')
    with open(os.path.join(out, 'import_manifest.tsv'), 'w', newline='\n') as f:
        f.write('source\tdestination\tname\tkind\n%s/SM_HTS_ExhaustStack.fbx\t/Game/HimalayanTruckSim/Vehicles/Parts\tSM_HTS_ExhaustStack\tfbxkit\n' % root)
    # integration check: the file as the editor will read it (Blender's importer reads the same FBX unit as the legacy importer: metres out = cm in the file)
    for o in list(bpy.context.scene.objects): bpy.data.objects.remove(o)
    bpy.ops.import_scene.fbx(filepath=path)
    back = [o for o in bpy.context.scene.objects if o.type == 'MESH'][0]
    d = [round(v * 100.0, 2) for v in back.dimensions]
    assert abs(d[0] - 37.35) < 0.05 and abs(d[1] - 18.0) < 0.05 and abs(d[2] - 270.0) < 0.05, 'the FBX re-imports as %s cm, not 37.35 x 18 x 270' % d
    rep['reimported_cm'] = d
    print('EXHAUST_STACK_OK', json.dumps(rep))


main()
