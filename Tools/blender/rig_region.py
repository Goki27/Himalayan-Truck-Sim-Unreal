"""Which parts and materials sit in a box of the imported model (logo hunting). blender -b --python rig_region.py -- <model> x0 x1 y0 y1 z0 z1   (Blender axes after the importer, model units)"""
import bpy, sys, os
a = sys.argv[sys.argv.index('--') + 1:]
path = a[0]; x0, x1, y0, y1, z0, z1 = [float(v) for v in a[1:7]]
ext = os.path.splitext(path)[1].lower()
bpy.ops.wm.read_factory_settings(use_empty=True)
if ext in ('.glb', '.gltf'): bpy.ops.import_scene.gltf(filepath=path)
elif ext == '.fbx': bpy.ops.wm.fbx_import(filepath=path)
elif ext == '.obj': bpy.ops.wm.obj_import(filepath=path)
bpy.context.view_layer.update()
cnt = {}
for o in bpy.context.scene.objects:
    if o.type != 'MESH': continue
    mw = o.matrix_world
    for p in o.data.polygons:
        c = mw @ p.center
        if x0 <= c.x <= x1 and y0 <= c.y <= y1 and z0 <= c.z <= z1:
            m = o.data.materials[p.material_index].name if p.material_index < len(o.data.materials) and o.data.materials[p.material_index] else '-'
            k = (o.name, m); s = cnt.setdefault(k, [0, 0.0]); s[0] += 1; s[1] += c.z
for k, s in sorted(cnt.items(), key=lambda kv: -kv[1][0]): print('REG', k, s[0], 'mean z %.3f' % (s[1] / s[0]))
