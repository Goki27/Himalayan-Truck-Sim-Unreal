# Pre-fracture a single Meshy mesh into N pieces by a jittered box grid (bisect + cap), keeping UVs/material.
# usage: blender -b -P fracture.py -- in.glb out_prefix size_m nx ny nz seed
import bpy, bmesh, sys, random, json
from mathutils import Vector
a = sys.argv[sys.argv.index("--")+1:]
src, outp, size, nx, ny, nz, seed = a[0], a[1], float(a[2]), int(a[3]), int(a[4]), int(a[5]), int(a[6])
random.seed(seed)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)
objs = [o for o in bpy.context.scene.objects if o.type == 'MESH']
bpy.ops.object.select_all(action='DESELECT')
for o in objs: o.select_set(True)
bpy.context.view_layer.objects.active = objs[0]
if len(objs) > 1: bpy.ops.object.join()
ob = bpy.context.view_layer.objects.active
ob.parent = None
bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
d = max(ob.dimensions)
ob.scale = (size/d,)*3
bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
# origin: bottom centre
bb = [ob.matrix_world @ Vector(c) for c in ob.bound_box]
mn = Vector((min(v.x for v in bb), min(v.y for v in bb), min(v.z for v in bb)))
mx = Vector((max(v.x for v in bb), max(v.y for v in bb), max(v.z for v in bb)))
off = Vector(((mn.x+mx.x)/2, (mn.y+mx.y)/2, mn.z))
ob.data.transform(__import__('mathutils').Matrix.Translation(-off))
ob.location = (0,0,0)
mn -= off; mx -= off
def cuts(lo, hi, n):
    if n <= 1: return [lo, hi]
    step = (hi-lo)/n
    return [lo] + [lo + step*k + random.uniform(-0.25, 0.25)*step for k in range(1, n)] + [hi]
xs, ys, zs = cuts(mn.x, mx.x, nx), cuts(mn.y, mx.y, ny), cuts(mn.z, mx.z, nz)
base = ob.data
intact = ob.copy(); intact.data = base.copy(); intact.name = outp.split('/')[-1] + "_intact"
bpy.context.collection.objects.link(intact)
pieces = []
k = 0
for ix in range(len(xs)-1):
  for iy in range(len(ys)-1):
    for iz in range(len(zs)-1):
        bm = bmesh.new(); bm.from_mesh(base)
        planes = [((xs[ix],0,0),(1,0,0)), ((xs[ix+1],0,0),(-1,0,0)), ((0,ys[iy],0),(0,1,0)), ((0,ys[iy+1],0),(0,-1,0)), ((0,0,zs[iz]),(0,0,1)), ((0,0,zs[iz+1]),(0,0,-1))]
        for p, n in planes:
            if iz == 0 and n == (0,0,1): pass
            g = bm.verts[:] + bm.edges[:] + bm.faces[:]
            r = bmesh.ops.bisect_plane(bm, geom=g, plane_co=p, plane_no=n, clear_inner=True)
        be = [e for e in bm.edges if e.is_boundary]
        if be:
            try: bmesh.ops.triangle_fill(bm, use_beauty=True, edges=be)
            except Exception: pass
        if len(bm.faces) < 8: bm.free(); continue
        k += 1
        me = bpy.data.meshes.new(f"p{k:02d}"); bm.to_mesh(me); bm.free()
        o = bpy.data.objects.new(f"{outp.split('/')[-1]}_p{k:02d}", me)
        bpy.context.collection.objects.link(o)
        c = sum((Vector(v) for v in o.bound_box), Vector())/8
        me.transform(__import__('mathutils').Matrix.Translation(-c)); o.location = c   # pivot at the piece centre
        pieces.append(o)
bpy.data.objects.remove(ob)
tris = sum(len(p.data.polygons) for p in pieces)
print("RESULT", json.dumps({"pieces": len(pieces), "faces": tris, "dims": [round(x,3) for x in (mx-mn)]}))
bpy.ops.object.select_all(action='DESELECT')
for o in pieces + [intact]: o.select_set(True)
import os
td = os.path.abspath(outp + "_tex"); os.makedirs(td, exist_ok=True)
print("IMGS", [(i.name, i.users) for i in bpy.data.images])
for im in bpy.data.images:
    if im.users:
        im.filepath_raw = os.path.join(td, im.name.replace(" ", "_").replace(".", "_") + ".png"); im.file_format = "PNG"; im.save(); print("SAVEDTO", im.filepath_raw, os.path.exists(im.filepath_raw))
bpy.ops.export_scene.fbx(filepath=outp + ".fbx", use_selection=True, apply_scale_options='FBX_SCALE_ALL', global_scale=1.0, axis_forward='-Y', axis_up='Z', path_mode="ABSOLUTE", embed_textures=False)
bpy.ops.wm.save_as_mainfile(filepath=outp + ".blend")
# piece centres in the actor frame, in UE centimetres (FBX axis_forward=-Y, axis_up=Z gives UE = (x, -y, z)), in piece order p01..pNN
offs = [[round(o.location.x*100, 2), round(-o.location.y*100, 2), round(o.location.z*100, 2)] for o in pieces]
json.dump({"prop": outp.split('/')[-1], "pieces": [o.name for o in pieces], "offsets_cm": offs}, open(outp + ".pieces.json", "w"))
