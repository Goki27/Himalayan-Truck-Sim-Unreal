# blender -b --factory-startup -P Tools/blender/make_world_props.py : the producer's four roadside models (111, 112, 113, 115) at real size, standing on their base centre, one FBX and its textures each.
import bpy, glob, json, math, os
from mathutils import Vector, Matrix

DROP = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim 5.9/AssetDrop/'
OUT = 'D:/HimalayanTruckSim_UE/claude_temp/world_props/out/'
os.makedirs(OUT, exist_ok=True)
# id: (folder number, long side m, short side m, height m): the sizes asked in the prompts (estimates, not measured buildings)
SIZES = {'house_flat_roof': (111, 8.0, 6.0, 6.5), 'bazaar_shops': (112, 12.0, 5.0, 7.0), 'puncture_shop': (113, 4.0, 3.0, 3.0), 'backhoe': (115, 5.6, 2.3, 3.5)}


def fit(dims, want):
    """One scale for all three axes (no stretching): the geometric mean of long side, short side and height ratios."""
    have = (max(dims[0], dims[1]), min(dims[0], dims[1]), dims[2])
    return math.prod(w / h for w, h in zip(want, have)) ** (1 / 3)


assert abs(fit((1, 2, 1), (4, 2, 2)) - 2.0) < 1e-6
result = {}
for pid, (num, *want) in SIZES.items():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=glob.glob(DROP + '%d_*/*.glb' % num)[0])
    meshes = [o for o in bpy.context.scene.objects if o.type == 'MESH']
    bpy.ops.object.select_all(action='DESELECT')
    for o in meshes:
        o.select_set(True)
    bpy.context.view_layer.objects.active = meshes[0]
    if len(meshes) > 1:
        bpy.ops.object.join()
    o = bpy.context.view_layer.objects.active
    me = o.data
    me.transform(o.matrix_world); o.parent = None; o.matrix_world = Matrix()
    lo = Vector([min(v.co[i] for v in me.vertices) for i in range(3)])
    hi = Vector([max(v.co[i] for v in me.vertices) for i in range(3)])
    s = fit(hi - lo, want)
    me.transform(Matrix.Scale(s, 4) @ Matrix.Translation(-Vector(((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, lo.z))))
    o.name = me.name = pid + '_intact'
    for other in list(bpy.context.scene.objects):
        if other != o:
            bpy.data.objects.remove(other)
    me.calc_loop_triangles()
    d = (hi - lo) * s
    result[pid] = {'x': round(d.x, 2), 'y': round(d.y, 2), 'z': round(d.z, 2), 'tris': len(me.loop_triangles), 'asked': want}
    td = OUT + pid + '_tex/'; os.makedirs(td, exist_ok=True)
    for im in bpy.data.images:
        if im.users:
            im.filepath_raw = td + im.name.replace(' ', '_').replace('.', '_') + '.png'; im.file_format = 'PNG'; im.save()
    o.select_set(True)
    bpy.ops.export_scene.fbx(filepath=OUT + pid + '.fbx', use_selection=True, apply_scale_options='FBX_SCALE_ALL', axis_forward='-Y', axis_up='Z', path_mode='ABSOLUTE', embed_textures=False)
json.dump(result, open(OUT + 'sizes.json', 'w'), indent=1)
print('PROPS', json.dumps(result))
