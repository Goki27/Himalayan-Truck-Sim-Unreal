"""One viewable .blend with every rigged vehicle standing in a grid (a collection per vehicle, LOD0 only, textures packed): the file the producer opens to look at the vehicles.

  blender -b --factory-startup --python Tools/blender/make_vehicle_lineup.py -- [--ready D:/HimalayanTruckSim_UE/assets/indian/_ready] [--out D:/HimalayanTruckSim_UE/claude_temp/out/vehicles/vehicles_lineup.blend]

The vehicles are appended from <ready>/<Name>/<Name>.blend (written by rig_vehicle.py): Body + Tyre_xx, nose +X. A label with the triangle count stands in front of each.
"""
import bpy, os, sys, math
from mathutils import Vector

ARGV = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []


def opt(flag, default):
    return ARGV[ARGV.index(flag) + 1] if flag in ARGV else default


READY = opt('--ready', 'D:/HimalayanTruckSim_UE/assets/indian/_ready')
OUT = opt('--out', 'D:/HimalayanTruckSim_UE/claude_temp/out/vehicles/vehicles_lineup.blend')
COLS, DX, DY = 6, 13.0, 9.0

bpy.ops.wm.read_factory_settings(use_empty=True)
scn = bpy.context.scene
names = sorted(n for n in os.listdir(READY) if os.path.exists(os.path.join(READY, n, n + '.blend')))
for k, n in enumerate(names):
    with bpy.data.libraries.load(os.path.join(READY, n, n + '.blend'), link=False) as (src, dst):
        dst.objects = [o for o in src.objects if '__Lv' not in o]
    coll = bpy.data.collections.new(n); scn.collection.children.link(coll)
    root = bpy.data.objects.new('root_' + n, None); coll.objects.link(root)
    root.location = ((k % COLS) * DX, -(k // COLS) * DY, 0)
    tris = 0
    for o in dst.objects:
        if o is None: continue
        coll.objects.link(o); o.parent = root
        if o.name.startswith('Body') or o.type == 'MESH': tris += sum(len(p.vertices) - 2 for p in o.data.polygons)
    t = bpy.data.objects.new('label_' + n, bpy.data.curves.new('label_' + n, 'FONT')); t.data.body = '%s  %s tris' % (n, '{:,}'.format(tris)); t.data.size = 0.4
    t.location = root.location + Vector((-2.0, -3.2, 0.01)); coll.objects.link(t)
bpy.ops.file.pack_all()
for scr in bpy.data.screens:
    for area in scr.areas:
        if area.type == 'VIEW_3D':
            sp = area.spaces[0]; sp.shading.type = 'SOLID'; sp.shading.light = 'STUDIO'; sp.shading.color_type = 'TEXTURE'; sp.clip_end = 500.0
os.makedirs(os.path.dirname(OUT), exist_ok=True)
bpy.ops.wm.save_as_mainfile(filepath=OUT, compress=True)
print('LINEUP', len(names), 'vehicles ->', OUT)
