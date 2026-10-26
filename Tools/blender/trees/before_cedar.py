import bpy, sys, os
sys.path.insert(0, os.path.dirname(__file__)); import hts_common as H
H.clear()
D = 'D:/HimalayanTruckSim_UE/assets/tree/cedar-tree/source/Cedar/Cedar/'
bpy.ops.import_scene.fbx(filepath=D + 'SM_Cedar.fbx')
objs = [o for o in bpy.data.objects if o.type == 'MESH']
for o in objs:
    for s in o.material_slots:
        nm = s.material.name
        if nm.startswith('M_Bark'): s.material = H.bark_mat('bark', D + 'Textures/Bark_Cedar_Col.png', D + 'Textures/Bark_Cedar_N.png')
        else: s.material = H.foliage_mat('branch', D + 'Textures/Branch_Cedar_D.png', D + 'Textures/Branch_Cedar_N.png')
H.render_views(objs, sys.argv[sys.argv.index('--') + 1])
