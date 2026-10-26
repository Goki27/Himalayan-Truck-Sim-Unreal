import bpy, sys, os
sys.path.insert(0, os.path.dirname(__file__)); import hts_common as H
H.clear()
OUT = sys.argv[sys.argv.index('--') + 1]
ZIP = 'D:/HimalayanTruckSim_UE/assets/tree/ja19-tsuga-diversifolia-japanese-hemlock/source/primary upload/primary upload/'
td = 'D:/HimalayanTruckSim_UE/claude_temp/trees/out/hemlock/textures/'
with bpy.data.libraries.load('D:/HimalayanTruckSim_UE/claude_temp/trees/work/hemlock_src_5.blend') as (s, d): d.objects = list(s.objects)
for o in d.objects: bpy.context.scene.collection.objects.link(o)
bark = H.bark_mat('bark', td + 'T_Hemlock_Bark_D.png', td + 'T_Hemlock_Bark_N.png')
leaf = H.foliage_mat('leaf', td + 'T_Hemlock_Needle_D.png', td + 'T_Hemlock_Needle_N.png')
for o in d.objects:
    o.data.materials.clear(); o.data.materials.append(leaf if o.name.startswith('Leaf') else bark)
H.render_views(list(d.objects), OUT, views=4, res=(420, 640), samples=24, height_hint=19.0)
