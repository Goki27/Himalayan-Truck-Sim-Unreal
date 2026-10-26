# Blender headless: deodar game trees CO_Deodar_01..04 from the CC BY "Cedar tree" of Georgeous (Pinus sibirica; LOD0 + LOD1 FBX of the download)
# usage: blender -b --factory-startup --python build_deodar.py -- <outdir> [variant ...]
import bpy, bmesh, sys, os, math, time, mathutils
sys.path.insert(0, os.path.dirname(__file__))
import tree_lib as TL
import hts_common as H

argv = sys.argv[sys.argv.index('--') + 1:]
OUT = argv[0]
ONLY = [int(a) for a in argv[1:]]
SRC = 'D:/HimalayanTruckSim_UE/assets/tree/cedar-tree/source/Cedar/Cedar/'
READY = 'D:/HimalayanTruckSim_UE/assets/tree/_ready/CO_Deodar'
os.makedirs(OUT, exist_ok=True); os.makedirs(READY, exist_ok=True)
H0 = 15.4         # height of the source tree above its base

# variant: game height, width factor, crown profile (radius factor at the base, change towards the top), droop, twist, mirror, bend (x, y share of H), seed
VARIANTS = {
    1: dict(H=26.0, wxy=1.00, prof=(1.05, -0.45), droop=0.40, twist=0.15, mirror=False, bend=(0.0, 0.0), seed=21),
    2: dict(H=29.0, wxy=1.05, prof=(1.10, -0.50), droop=0.55, twist=-0.20, mirror=True, bend=(0.010, 0.0), seed=22),
    3: dict(H=32.0, wxy=1.10, prof=(1.00, -0.45), droop=0.70, twist=0.10, mirror=False, bend=(-0.008, 0.006), seed=23),
    4: dict(H=35.0, wxy=1.00, prof=(1.10, -0.55), droop=0.50, twist=-0.12, mirror=True, bend=(-0.012, 0.008), seed=24),
}

def prepare_textures():
    import numpy as np
    td = OUT + '/textures'; os.makedirs(td, exist_ok=True)
    def load(p):
        i = bpy.data.images.load(p); w, h = i.size; a = np.array(i.pixels[:], dtype=np.float32).reshape(h, w, 4); bpy.data.images.remove(i); return a
    def save(a, p):
        h, w, _ = a.shape; i = bpy.data.images.new('o', w, h, alpha=True); i.pixels = a.ravel().tolist(); i.filepath_raw = p; i.file_format = 'PNG'; i.save(); bpy.data.images.remove(i)
    d = load(SRC + 'Textures/Branch_Cedar_D.png')
    # the colour under a transparent texel is smeared grey in the download: spread the colour of the opaque needles outwards
    have = d[:, :, 3] >= 0.5
    rgb = d[:, :, :3].copy()
    for _ in range(10):
        for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            sh = np.roll(np.roll(rgb, dy, 0), dx, 1); shm = np.roll(np.roll(have, dy, 0), dx, 1)
            take = (~have) & shm
            rgb[take] = sh[take]; have = have | take
    d[:, :, :3] = rgb
    save(d, td + '/T_Deodar_Needle_D.png')
    n = load(SRC + 'Textures/Branch_Cedar_N.png'); n[:, :, 3] = 1.0; save(n, td + '/T_Deodar_Needle_N.png')
    b = load(SRC + 'Textures/Bark_Cedar_Col.png'); b[:, :, 3] = 1.0; save(b, td + '/T_Deodar_Bark_D.png')
    b = load(SRC + 'Textures/Bark_Cedar_N.png'); b[:, :, 3] = 1.0; save(b, td + '/T_Deodar_Bark_N.png')
    return td

def import_src(fn, name):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=SRC + fn)
    new = [x for x in bpy.data.objects if x not in before]
    o = [x for x in new if x.type == 'MESH'][0]
    for x in new:
        if x is not o: bpy.data.objects.remove(x, do_unlink=True)
    TL.apply_world(o)
    o.name = name
    return o

def assign_mats(o, bark, needle):
    idx = [p.material_index for p in o.data.polygons]            # clear() resets every face to slot 0: put the indices back
    o.data.materials.clear(); o.data.materials.append(bark); o.data.materials.append(needle)
    for p, k in zip(o.data.polygons, idx): p.material_index = k

def uvname(o):
    o.data.uv_layers[0].name = 'uv0'
    for u in list(o.data.uv_layers)[1:]: o.data.uv_layers.remove(u)

def only_material(src, mat_index, name):
    """a copy of src with only the faces of one material"""
    c = TL.copy_obj(src, name)
    bm = bmesh.new(); bm.from_mesh(c.data)
    kill = [f for f in bm.faces if f.material_index != mat_index]
    bmesh.ops.delete(bm, geom=kill, context='FACES')
    loose = [v for v in bm.verts if not v.link_faces]
    if loose: bmesh.ops.delete(bm, geom=loose, context='VERTS')
    bm.to_mesh(c.data); bm.free()
    return c

def join_two(a, b, name):
    for s in bpy.context.selected_objects: s.select_set(False)
    a.select_set(True); b.select_set(True)
    bpy.context.view_layer.objects.active = a
    bpy.ops.object.join()
    a.name = name; a.data.name = name
    return a

def lod_sources(bark_m, needle_m):
    """LOD0 and LOD1 of the download, and LOD2 = the bark of LOD1 collapsed to a fifth + 42 % of its card quads, grown by 55 %"""
    s0 = import_src('SM_Cedar.fbx', 'src0'); s1 = import_src('SM_Cedar_.fbx', 'src1')
    for s in (s0, s1):
        assign_mats(s, bark_m, needle_m); uvname(s)
        TL.trim_below(s, -0.5)
        TL.trim_roots(s, 1.2, 1.1)
    bark2 = only_material(s1, 0, 'bark2'); TL.decimate(bark2, 0.22); TL.drop_small_parts(bark2, 20)
    cards2 = only_material(s1, 1, 'cards2'); TL.thin_islands(cards2, 1, 0.42, 1.55, 7, H0)
    s2 = join_two(bark2, cards2, 'src2')
    assign_mats(s2, bark_m, needle_m)
    # join_two keeps the material slots of both parts: a bark slot and a needle slot each, indices 0 and 1 are right as the parts were taken from slots 0 and 1 (checked below)
    return s0, s1, s2

def build_variant(n, td, srcs):
    cfg = VARIANTS[n]
    sz = cfg['H'] / H0
    objs = []
    for li, s in enumerate(srcs):
        o = TL.copy_obj(s, 'CO_Deodar_%02d_LOD%d' % (n, li))
        objs.append(o)
    for o in objs:
        TL.deform(o, cfg['H'], scale_xy=cfg['wxy'] * sz * 0.5, scale_z=sz, mirror=cfg['mirror'], droop=cfg['droop'], twist=cfg['twist'], bend=cfg['bend'], crown_r=6.0, profile=cfg['prof'])
        TL.trim_below(o, -0.5)
        TL.paint_wind(o, cfg['H'], card_mats=(1,), seed=cfg['seed'])
        TL.log('variant', n, o.name, 'tris', TL.tri_count(o), 'materials', [m.name for m in o.data.materials])
    atlas = H.bake_view_atlas([objs[0]], cfg['H'], td + '/T_Deodar_Bill_%02d_D.png' % n)
    bill = TL.billboard('CO_Deodar_%02d_LOD3' % n, cfg['H'], cfg['H'] / 2.0, H.foliage_mat('HTS_Deodar_Bill_%02d' % n, atlas, None))
    TL.set_up_normals(bill); TL.flat_wind(bill)
    objs.append(bill)
    return objs

if __name__ == '__main__':
    H.clear()
    td = prepare_textures()
    bark_m = H.bark_mat('HTS_Deodar_Bark', td + '/T_Deodar_Bark_D.png', td + '/T_Deodar_Bark_N.png')
    needle_m = H.foliage_mat('HTS_Deodar_Needle', td + '/T_Deodar_Needle_D.png', td + '/T_Deodar_Needle_N.png')
    srcs = lod_sources(bark_m, needle_m)
    for s in srcs: s.hide_viewport = True; s.hide_render = True
    for n in (ONLY or [1, 2, 3, 4]):
        objs = build_variant(n, td, srcs)
        for li, o in enumerate(objs): o.location = ((li - 1.5) * 18.0, 0, 0)
        H.render_row(objs, OUT + '/preview_deodar_%02d_lods.png' % n, VARIANTS[n]['H'], 18.0)
        for o in objs: o.location = (0, 0, 0)
        bpy.ops.wm.save_as_mainfile(filepath=OUT + '/deodar_%02d.blend' % n)
        TL.export_fbx(objs, READY + '/CO_Deodar_%02d.fbx' % n)
        for o in objs: bpy.data.objects.remove(o, do_unlink=True)
    TL.log('done')
