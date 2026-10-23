import bpy, sys, os, json, math
from mathutils import Vector
argv = sys.argv[sys.argv.index('--') + 1:]
path = argv[0]
ext = os.path.splitext(path)[1].lower()
bpy.ops.wm.read_factory_settings(use_empty=True)
if ext in ('.glb', '.gltf'): bpy.ops.import_scene.gltf(filepath=path)
elif ext == '.fbx':
    try: bpy.ops.wm.fbx_import(filepath=path)
    except Exception: bpy.ops.import_scene.fbx(filepath=path)
elif ext == '.obj': bpy.ops.wm.obj_import(filepath=path)
bpy.context.view_layer.update()
rows = []
lo = Vector((1e9,) * 3); hi = Vector((-1e9,) * 3)
for o in bpy.context.scene.objects:
    r = dict(name=o.name, type=o.type, parent=o.parent.name if o.parent else None)
    if o.type == 'MESH':
        pts = [o.matrix_world @ Vector(c) for c in o.bound_box]
        l = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts))); h = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
        lo = Vector((min(lo.x, l.x), min(lo.y, l.y), min(lo.z, l.z))); hi = Vector((max(hi.x, h.x), max(hi.y, h.y), max(hi.z, h.z)))
        r.update(tris=sum(len(p.vertices) - 2 for p in o.data.polygons), lo=[round(v, 3) for v in l], hi=[round(v, 3) for v in h],
                 mats=[m.name if m else None for m in o.data.materials])
    rows.append(r)
print('INSPECT', os.path.basename(path), 'objects', len(rows), 'bbox lo', [round(v, 3) for v in lo], 'hi', [round(v, 3) for v in hi])
for r in rows:
    print('INSPECT', json.dumps(r))
