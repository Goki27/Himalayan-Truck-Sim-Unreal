# renders LOD0 of a game tree from the saved blend in 4 views (the 'after' of the turntable pair)
import bpy, sys, os
sys.path.insert(0, os.path.dirname(__file__)); import hts_common as H
a = sys.argv[sys.argv.index('--') + 1:]
blend, name, out, hh = a[0], a[1], a[2], float(a[3])
bpy.ops.wm.open_mainfile(filepath=blend)
for o in list(bpy.data.objects):
    if o.type == 'MESH' and o.name != name: bpy.data.objects.remove(o, do_unlink=True)
o = bpy.data.objects[name]
H.render_views([o], out, views=4, res=(420, 640), samples=24, height_hint=hh)
