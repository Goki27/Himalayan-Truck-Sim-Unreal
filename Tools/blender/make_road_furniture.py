"""Indian hill-road furniture, modelled in Blender (run: blender -b --python make_road_furniture.py -- <out_dir>).
Real sizes (IRC / BRO practice), metres, Z up, origin at the base centre, front facing -Y (Blender), one FBX each:
  SM_HTS_BRO_Parapet    BRO parapet block 1.0 x 0.45 x 0.60 m, painted in yellow and black bands
  SM_HTS_KmStone_NH     km stone, 0.55 x 0.18 wide/thick, 1.0 m tall with a half-round top, yellow top / white body
  SM_HTS_KmStone_SH     same, green top
  SM_HTS_KmStone_ODR    same, blue-black top (district road)
  SM_HTS_KmStone_Village same, orange top
  SM_HTS_200mStone      0.30 x 0.12 x 0.45 m, white with a black band
  SM_HTS_GuardStone     0.30 x 0.30 x 0.50 m, white-washed
Materials are simple coloured PBR slots (paint + concrete) so Unreal artists can swap textures later.
"""
import bpy, bmesh, math, os, sys

out_dir = sys.argv[sys.argv.index('--') + 1] if '--' in sys.argv else os.getcwd()
os.makedirs(out_dir, exist_ok=True)


def clear():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def mat(name, rgb, rough=0.85):
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    m.use_nodes = True
    b = m.node_tree.nodes.get('Principled BSDF')
    b.inputs['Base Color'].default_value = (*rgb, 1.0)
    b.inputs['Roughness'].default_value = rough
    return m


def box(name, sx, sy, sz, z0=0.0, bevel=0.015):
    bpy.ops.mesh.primitive_cube_add(size=1)
    o = bpy.context.active_object; o.name = name
    o.scale = (sx, sy, sz); o.location = (0, 0, z0 + sz / 2)
    bpy.ops.object.transform_apply(scale=True, location=False)
    if bevel > 0:
        md = o.modifiers.new('bevel', 'BEVEL'); md.width = bevel; md.segments = 2
        bpy.ops.object.modifier_apply(modifier='bevel')
    return o


def export(name):
    for o in bpy.context.scene.objects: o.select_set(True)
    bpy.context.view_layer.objects.active = bpy.context.scene.objects[0]
    bpy.ops.object.join()
    bpy.context.active_object.name = name
    path = os.path.join(out_dir, name + '.fbx')
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, apply_scale_options='FBX_SCALE_ALL', axis_forward='-Y', axis_up='Z',
                             mesh_smooth_type='FACE')
    print('EXPORTED', path)


def parapet():
    clear()
    yellow, black, concrete = mat('M_HTS_Paint_Yellow', (0.85, 0.65, 0.05), 0.6), mat('M_HTS_Paint_Black', (0.02, 0.02, 0.02), 0.6), mat('M_HTS_Concrete', (0.55, 0.53, 0.5))
    # five vertical bands across the 1.0 m length: black, yellow, black, yellow, black (BRO pattern)
    w = 1.0 / 5
    for i in range(5):
        o = box('band%d' % i, w, 0.45, 0.60, bevel=0.0)
        o.location.x = -0.5 + w * (i + 0.5)
        o.data.materials.append(black if i % 2 == 0 else yellow)
    base = box('base', 1.04, 0.5, 0.08, z0=-0.06, bevel=0.01); base.data.materials.append(concrete)
    export('SM_HTS_BRO_Parapet')


def km_stone(name, top_rgb):
    clear()
    white, top_m, concrete = mat('M_HTS_Paint_White', (0.9, 0.9, 0.88), 0.7), mat('M_HTS_Paint_' + name, top_rgb, 0.6), mat('M_HTS_Concrete', (0.55, 0.53, 0.5))
    body = box('body', 0.55, 0.18, 0.70, bevel=0.01); body.data.materials.append(white)
    # half-round top (cylinder along Y, cut by the body)
    bpy.ops.mesh.primitive_cylinder_add(vertices=24, radius=0.275, depth=0.18, location=(0, 0, 0.70), rotation=(math.radians(90), 0, 0))
    top = bpy.context.active_object; top.name = 'top'
    bm = bmesh.new(); bm.from_mesh(top.data)
    bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=(0, 0, 0), plane_no=(0, 0, -1), clear_outer=True)
    bm.to_mesh(top.data); bm.free()
    top.data.materials.append(top_m)
    band = box('band', 0.56, 0.185, 0.25, z0=0.45, bevel=0.0); band.data.materials.append(top_m)
    base = box('base', 0.65, 0.28, 0.10, z0=-0.08, bevel=0.01); base.data.materials.append(concrete)
    export(name)


def small_stone():
    clear()
    white, black = mat('M_HTS_Paint_White', (0.9, 0.9, 0.88), 0.7), mat('M_HTS_Paint_Black', (0.02, 0.02, 0.02), 0.6)
    b = box('body', 0.30, 0.12, 0.45, bevel=0.008); b.data.materials.append(white)
    s = box('band', 0.305, 0.125, 0.06, z0=0.30, bevel=0.0); s.data.materials.append(black)
    export('SM_HTS_200mStone')


def guard_stone():
    clear()
    white = mat('M_HTS_Paint_White', (0.9, 0.9, 0.88), 0.75)
    b = box('body', 0.30, 0.30, 0.50, bevel=0.03); b.data.materials.append(white)
    export('SM_HTS_GuardStone')


def bridge_deck():
    """RCC box-girder deck unit: 10 m long (X), 1 m wide (Y), 1.0 m deep; origin at the top centre. Unreal scales it to
    span / 10 in X and the road width in Y (place_furniture.py)."""
    clear()
    concrete = mat('M_HTS_Concrete', (0.55, 0.53, 0.5))
    b = box('slab', 10.0, 1.0, 1.0, z0=-1.0, bevel=0.0); b.data.materials.append(concrete)
    export('SM_HTS_BridgeDeck')


def bridge_rail():
    """Bridge parapet wall, 10 m long, 0.25 m thick, 1.0 m high with a 0.35 m coping; white-washed with a black base band
    (BRO bridges). Origin at the base centre, placed on the deck top along each edge, scaled in X only."""
    clear()
    white, black = mat('M_HTS_Paint_White', (0.9, 0.9, 0.88), 0.7), mat('M_HTS_Paint_Black', (0.02, 0.02, 0.02), 0.6)
    w = box('wall', 10.0, 0.25, 1.0, bevel=0.0); w.data.materials.append(white)
    c = box('coping', 10.0, 0.35, 0.10, z0=1.0, bevel=0.01); c.data.materials.append(white)
    b = box('band', 10.0, 0.26, 0.25, z0=0.0, bevel=0.0); b.data.materials.append(black)
    export('SM_HTS_BridgeRail')


def bridge_pier():
    """Pier unit: 1.2 m (X) by 1.0 m (Y, scaled to the deck width) by 10 m tall; origin at the TOP centre so Unreal
    scales Z down to the bed."""
    clear()
    concrete = mat('M_HTS_Concrete', (0.5, 0.49, 0.47))
    p = box('pier', 1.2, 1.0, 10.0, z0=-10.0, bevel=0.0); p.data.materials.append(concrete)
    export('SM_HTS_BridgePier')


parapet()
bridge_deck()
bridge_rail()
bridge_pier()
km_stone('SM_HTS_KmStone_NH', (0.85, 0.65, 0.05))
km_stone('SM_HTS_KmStone_SH', (0.05, 0.45, 0.12))
km_stone('SM_HTS_KmStone_ODR', (0.03, 0.08, 0.25))
km_stone('SM_HTS_KmStone_Village', (0.9, 0.42, 0.05))
small_stone()
guard_stone()
print('DONE')
