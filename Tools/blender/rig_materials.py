"""Lists the materials of a source model with their textures and face counts (logo / decal hunting). blender -b --python rig_materials.py -- <model file>"""
import bpy, sys, os
argv = sys.argv[sys.argv.index('--') + 1:]
path = argv[0]; ext = os.path.splitext(path)[1].lower()
bpy.ops.wm.read_factory_settings(use_empty=True)
if ext in ('.glb', '.gltf'): bpy.ops.import_scene.gltf(filepath=path)
elif ext == '.fbx': bpy.ops.wm.fbx_import(filepath=path)
elif ext == '.obj': bpy.ops.wm.obj_import(filepath=path)
count = {}
for o in bpy.context.scene.objects:
    if o.type != 'MESH': continue
    for p in o.data.polygons:
        if p.material_index < len(o.data.materials) and o.data.materials[p.material_index]:
            n = o.data.materials[p.material_index].name; count[n] = count.get(n, 0) + 1
for m in bpy.data.materials:
    imgs = sorted({n.image.name for n in m.node_tree.nodes if n.type == 'TEX_IMAGE' and n.image}) if m.use_nodes and m.node_tree else []
    print('MAT', m.name, count.get(m.name, 0), imgs)
