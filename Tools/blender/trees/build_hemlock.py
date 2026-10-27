# Blender headless: hemlock game trees CO_Hemlock_01..03 from the XfrogPlants JA19 trees 5, 9 and 6 (work/hemlock_src_<k>.blend, made by extract_hemlock.py)
# usage: blender -b --factory-startup --python build_hemlock.py -- <outdir> [variant ...]
import bpy, bmesh, sys, os, math, json, time, random, mathutils
sys.path.insert(0, os.path.dirname(__file__))
import tree_lib as TL
import hts_common as H
from mathutils import Vector

argv = sys.argv[sys.argv.index('--') + 1:]
OUT = argv[0]
ONLY = [int(a) for a in argv[1:]]
SRC = 'D:/HimalayanTruckSim_UE/claude_temp/trees/work/'
ZIP = 'D:/HimalayanTruckSim_UE/assets/tree/ja19-tsuga-diversifolia-japanese-hemlock/source/primary upload/primary upload/'
os.makedirs(OUT, exist_ok=True)

# variant: source tree, source height (m), game height (m), width factor, droop, twist (rad over the height), mirror, seed
VARIANTS = {
    1: dict(src=5, h0=19.0, H=26.0, wxy=1.00, droop=0.35, twist=0.00, mirror=False, seed=11),
    2: dict(src=9, h0=16.0, H=23.0, wxy=1.05, droop=0.45, twist=0.25, mirror=True,  seed=12),
    3: dict(src=6, h0=13.0, H=20.0, wxy=0.95, droop=0.30, twist=-0.20, mirror=False, seed=13),
}
# per LOD: bark triangles, card fraction kept (of the card islands), card size growth, triangles per card (4 = folded, 2 = flat)
LODS = [dict(real=250, keep=1.0, grow=1.0, level=4), dict(trunk=1800, sides=5, segs=2, parts=220, keep=0.30, grow=1.55, level=2), dict(trunk=700, sides=4, segs=1, parts=90, keep=0.115, grow=2.5, level=2), dict(trunk=220, sides=3, segs=1, parts=30, keep=0.045, grow=4.0, level=2)]

# ------------------------------------------------------------------ textures: one RGBA needle map, bark at most 2048 high
def prepare_textures():
    import numpy as np
    td = OUT + '/textures'; os.makedirs(td, exist_ok=True)
    def load(p):
        i = bpy.data.images.load(p); w, h = i.size; a = np.array(i.pixels[:], dtype=np.float32).reshape(h, w, 4); bpy.data.images.remove(i); return a
    def save(a, p):
        h, w, _ = a.shape; i = bpy.data.images.new('o', w, h, alpha=True); i.pixels = a.ravel().tolist(); i.filepath_raw = p; i.file_format = 'PNG'; i.save(); bpy.data.images.remove(i)
    front = load(ZIP + 'JA19_Leaf01Front_dif_su.png'); alp = load(ZIP + 'JA19_Leaf01_alp_su.png')
    d = front.copy(); d[:, :, 3] = alp[:, :, 0]
    # needles at the card edge: the colour under a transparent texel is the colour of the nearest opaque one (no dark halos): a few passes of dilation
    for _ in range(6):
        m = d[:, :, 3] < 0.05
        for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            sh = np.roll(np.roll(d[:, :, :3], dy, 0), dx, 1); shm = np.roll(np.roll(~m, dy, 0), dx, 1)
            take = m & shm
            d[:, :, :3][take] = sh[take]
            m = m & ~take
    save(d, td + '/T_Hemlock_Needle_D.png')
    save(load(ZIP + 'JA19_Leaf01_nml_su.png'), td + '/T_Hemlock_Needle_N.png')
    for src, dst in (('JA19_Bark01_dif_su.png', 'T_Hemlock_Bark_D.png'), ('JA19_Bark01_nml_su.png', 'T_Hemlock_Bark_N.png')):
        a = load(ZIP + src)
        h, w, _ = a.shape
        a = a.reshape(h // 2, 2, w // 2, 2, 4).mean(axis=(1, 3))          # 1024 x 4096 -> 512 x 2048 (box filter)
        a[:, :, 3] = 1.0
        save(a, td + '/' + dst)
    return td

def preview_mats(td):
    needle = H.foliage_mat('HTS_Hemlock_Needle', td + '/T_Hemlock_Needle_D.png', td + '/T_Hemlock_Needle_N.png')
    bark = H.bark_mat('HTS_Hemlock_Bark', td + '/T_Hemlock_Bark_D.png', td + '/T_Hemlock_Bark_N.png')
    return bark, needle

# ------------------------------------------------------------------ cards rebuilt from the 18 triangle sprays of the source
def rebuild_cards(leaf, level):
    """each source spray (3 x 6 grid, UV 0..1) becomes a card of 4 triangles (folded along its middle rib) or 2 (flat); the UVs stay"""
    me = leaf.data
    bm = bmesh.new(); bm.from_mesh(me); bm.faces.ensure_lookup_table()
    uvl = bm.loops.layers.uv.active
    seen = set(); verts = []; faces = []; uvs = []
    def key(u, v): return (int(u * 2 + 0.5), int(v * 5 + 0.5))
    for f in bm.faces:
        if f.index in seen: continue
        st = [f]; seen.add(f.index); part = []
        while st:
            c = st.pop(); part.append(c)
            for e in c.edges:
                for g in e.link_faces:
                    if g.index not in seen: seen.add(g.index); st.append(g)
        pos = {}
        for c in part:
            for l in c.loops: pos[key(*l[uvl].uv)] = l.vert.co.copy()
        try:
            P = pos[(1, 0)]; L = pos[(0, 3)]; M = pos[(1, 3)]; R = pos[(2, 3)]; T = pos[(1, 5)]
        except KeyError:
            continue
        b = len(verts)
        if level == 4:
            verts += [P, L, M, R, T]; uvs += [(0.5, 0.0), (0.0, 0.6), (0.5, 0.6), (1.0, 0.6), (0.5, 1.0)]
            faces += [(b, b + 1, b + 2), (b, b + 2, b + 3), (b + 1, b + 4, b + 2), (b + 2, b + 4, b + 3)]
        else:
            verts += [P, L, R, T]; uvs += [(0.5, 0.0), (0.0, 0.6), (1.0, 0.6), (0.5, 1.0)]
            faces += [(b, b + 1, b + 2), (b + 1, b + 3, b + 2)]
    bm.free()
    nm = bpy.data.meshes.new('cards')
    nm.from_pydata([tuple(v) for v in verts], [], faces)
    uv = nm.uv_layers.new(name='uv0')
    for p in nm.polygons:
        for li in p.loop_indices: uv.data[li].uv = uvs[nm.loops[li].vertex_index]
    old = leaf.data; leaf.data = nm; bpy.data.meshes.remove(old)
    return len(faces)

def load_src(k):
    path = SRC + 'hemlock_src_%d.blend' % k
    with bpy.data.libraries.load(path) as (src, dst):
        dst.objects = list(src.objects)
    bark = leaf = None
    for o in dst.objects:
        bpy.context.scene.collection.objects.link(o)
        if o.name.startswith('Bark'): bark = o
        else: leaf = o
    return bark, leaf

def join(bark, leaf, name):
    """one mesh, slot 0 = bark, slot 1 = needles"""
    for o in (bark, leaf): o.data.materials.clear()
    for s in bpy.context.selected_objects: s.select_set(False)
    bark.data.materials.append(bpy.data.materials['HTS_Hemlock_Bark']); leaf.data.materials.append(bpy.data.materials['HTS_Hemlock_Needle'])
    bark.select_set(True); leaf.select_set(True)
    bpy.context.view_layer.objects.active = bark
    bpy.ops.object.join()
    bark.name = name; bark.data.name = name
    return bark

PARTS_CACHE = {}

def make_bark(bark0, lod, key):
    """trunk = the largest scanned part, decimated; branches = tapering tubes of the next largest parts (the little twigs go)"""
    if key not in PARTS_CACHE: PARTS_CACHE[key] = TL.split_parts(bark0)
    parts = PARTS_CACHE[key]
    if lod.get("real"):                                           # LOD0: the real scan, the trunk and the largest branches with every triangle (the twigs are cards)
        faces = [f for p in parts[:1 + lod["real"]] for f in p]
        o = TL.extract_part(bark0, faces, "bark")
        o.data.uv_layers[0].name = "uv0"
        return o
    trunk = TL.extract_part(bark0, parts[0], "trunk")
    TL.decimate(trunk, min(1.0, lod["trunk"] / max(1, TL.tri_count(trunk))))
    tubes = TL.branch_tubes(bark0, parts[1:1 + lod["parts"]], lod["sides"], lod["segs"])
    bm = bmesh.new(); trunk.data.uv_layers[0].name = "uv0"
    bm.from_mesh(trunk.data); bm.from_mesh(tubes)
    me = bpy.data.meshes.new("bark"); bm.to_mesh(me); bm.free()
    bpy.data.meshes.remove(tubes)
    bpy.data.objects.remove(trunk, do_unlink=True)
    o = bpy.data.objects.new("bark", me); bpy.context.scene.collection.objects.link(o)
    return o

def build_variant(n, td):
    cfg = VARIANTS[n]
    t0 = time.time()
    bark0, leaf0 = load_src(cfg['src'])
    TL.log('variant', n, 'loaded', bark0.name, leaf0.name, len(bark0.data.polygons), len(leaf0.data.polygons))
    TL.trim_below(bark0, -0.5)
    TL.merge_distance(bark0, 1e-4)
    sxy = cfg['H'] / cfg['h0']                                    # the whole tree is scaled up uniformly to the game height; the width factor and the droop vary the shape
    objs = []
    # bark at four sizes: collapse from the full mesh in steps (a 400,000 triangle mesh in one step is slow and ugly)
    ntri = len(bark0.data.polygons)
    barks = {}
    for li, lod in enumerate(LODS):
        barks[li] = make_bark(bark0, lod, n)
        TL.log('  bark LOD%d tris' % li, TL.tri_count(barks[li]), '%.0f s' % (time.time() - t0))
    for li, lod in enumerate(LODS):
        leaf = TL.copy_obj(leaf0, 'leaf_lod%d' % li)
        nf = rebuild_cards(leaf, lod['level'])
        if lod['keep'] < 1.0:
            TL.thin_islands(leaf, None, lod['keep'], lod['grow'], cfg['seed'], cfg['H'], anchor='base')
        name = 'CO_Hemlock_%02d_LOD%d' % (n, li)
        o = join(barks[li], leaf, name)
        objs.append(o)
        TL.log('  LOD%d joined tris' % li, TL.tri_count(o), '%.0f s' % (time.time() - t0))
    # one shape function for every LOD
    for o in objs:
        TL.deform(o, cfg['H'], scale_xy=sxy * cfg['wxy'], scale_z=sxy, mirror=cfg['mirror'], droop=cfg['droop'], twist=cfg['twist'], crown_r=6.0)
        TL.paint_wind(o, cfg['H'], card_mats=(1,), seed=cfg['seed'])
    # the trunk base 0.25 m under the ground, the same for every variant (the scans stand on different heights)
    lo = min(v.co.z for v in objs[0].data.vertices if math.hypot(v.co.x, v.co.y) < 1.2)
    for o in objs: o.data.transform(mathutils.Matrix.Translation((0, 0, -0.25 - lo)))
    TL.log('  variant', n, 'trunk base moved by', round(-0.25 - lo, 2), 'm')
    bpy.data.objects.remove(bark0, do_unlink=True); bpy.data.objects.remove(leaf0, do_unlink=True)
    # LOD3: two crossed cards that carry two renders of LOD0
    atlas = H.bake_view_atlas([objs[0]], cfg["H"], td + "/T_Hemlock_Bill_%02d_D.png" % n)
    bill = TL.billboard("CO_Hemlock_%02d_LOD%d" % (n, len(LODS)), cfg["H"], cfg["H"] / 2.0, H.foliage_mat("HTS_Hemlock_Bill_%02d" % n, atlas, None))
    TL.set_up_normals(bill); TL.flat_wind(bill)
    objs.append(bill)
    return objs

if __name__ == '__main__':
    td = prepare_textures()
    todo = ONLY or [1, 2, 3]
    allobjs = {}
    # the preview materials must exist before join()
    preview_mats(td)
    for n in todo:
        allobjs[n] = build_variant(n, td)
        # render the LODs of this variant side by side for a look
        for li, o in enumerate(allobjs[n]):
            o.location = ((li - 1.5) * 15.0, 0, 0)
        H.render_row(allobjs[n], OUT + "/preview_hemlock_%02d_lods.png" % n, VARIANTS[n]["H"], 14.0)
        for o in allobjs[n]: o.location = (0, 0, 0)
        bpy.ops.wm.save_as_mainfile(filepath=OUT + "/hemlock_%02d.blend" % n)
        READY = "D:/HimalayanTruckSim_UE/assets/tree/_ready/CO_Hemlock"
        os.makedirs(READY, exist_ok=True)
        TL.export_fbx(allobjs[n], READY + "/CO_Hemlock_%02d.fbx" % n)
    TL.log('done')
