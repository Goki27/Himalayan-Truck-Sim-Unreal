"""Tries decimation recipes on one wheel of a rigged .blend and renders each. blender -b <rigged .blend> --python rig_wheel_test.py -- <out dir> [wheel name]"""
import bpy, bmesh, sys, os, math
from mathutils import Vector
a = sys.argv[sys.argv.index('--') + 1:]
out = a[0]; wname = a[1] if len(a) > 1 else 'Tyre_FL'
os.makedirs(out, exist_ok=True)
src = bpy.data.objects[wname]
tris = lambda o: sum(len(p.vertices) - 2 for p in o.data.polygons)
print('SOURCE', wname, tris(src), 'verts', len(src.data.vertices))
scn = bpy.context.scene
scn.render.engine = 'BLENDER_WORKBENCH'; scn.render.resolution_x = scn.render.resolution_y = 600
scn.display.shading.light = 'STUDIO'; scn.display.shading.color_type = 'MATERIAL'
cam = bpy.data.objects.new('C', bpy.data.cameras.new('C')); scn.collection.objects.link(cam); scn.camera = cam
cam.data.type = 'ORTHO'; cam.data.ortho_scale = src.dimensions.z * 1.3


def variant(name, steps, weld):
    c = src.copy(); c.data = src.data.copy(); c.name = name; scn.collection.objects.link(c)
    c.location = src.location
    if weld:
        bm = bmesh.new(); bm.from_mesh(c.data); bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=weld); bm.to_mesh(c.data); bm.free()
    bpy.context.view_layer.objects.active = c
    for kind, val in steps:
        if kind == 'planar':
            md = c.modifiers.new('p', 'DECIMATE'); md.decimate_type = 'DISSOLVE'; md.angle_limit = math.radians(val)
        elif kind == 'to':
            md = c.modifiers.new('c', 'DECIMATE'); md.decimate_type = 'COLLAPSE'; md.ratio = min(1.0, val / tris(c)); md.use_collapse_triangulate = True
        else:
            md = c.modifiers.new('c', 'DECIMATE'); md.decimate_type = 'COLLAPSE'; md.ratio = val; md.use_collapse_triangulate = True
        bpy.ops.object.modifier_apply(modifier=md.name)
    for o in scn.objects: o.hide_render = o is not c
    h = src.location
    cam.location = (h.x, h.y - 2.0, h.z); cam.rotation_euler = (math.radians(90), 0, 0)
    scn.render.filepath = os.path.join(out, name + '.png'); bpy.ops.render.render(write_still=True)
    print('VARIANT', name, tris(c))
    bpy.data.objects.remove(c, do_unlink=True)


target = 3000.0 / tris(src)
variant('f_planar3_to3000_weld', [('planar', 3.0), ('to', 3000)], 0.0004)
variant('g_planar3_to3000_noweld', [('planar', 3.0), ('to', 3000)], 0)
variant('h_planar6_to3000_weld', [('planar', 6.0), ('to', 3000)], 0.0004)
variant('i_planar10_to3000_weld', [('planar', 10.0), ('to', 3000)], 0.0004)
