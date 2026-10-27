"""Rig a producer-supplied car / van / bike / rickshaw for the traffic and drive systems (Body + separate wheels, hub origins, 3 LODs).

Run (headless, never in a window the producer has open):
  blender -b --factory-startup --python rig_vehicle.py -- <Name> [<Name> ...] [--src-root D:/..../assets/indian] [--out D:/..../assets/indian/_ready] [--tmp D:/..../scratch/rig] [--stage detect|rig|survey]

<Name> is the in-game generic name of Docs/Research/AssetOriginals/names.json (Car_Hatch_B, Car_SUV_B, ...); CARS below maps it to the source file, the real length and the
checked options. Blender's own scripting is the one place Python is accepted: nothing here runs in the game or in a pipeline step.

Steps per car (everything in metres, Blender axes, nose on +X, left = +Y, Z up):
  1. import (obj / fbx / glb / zip of them); every mesh object keeps the name chain of its parents (Kia GLBs: 'Front tire L/wheeldisc_L'); each face is tagged
     whl (a wheel part by name), int (interior by name); parts with logo / badge / plate names, ground planes and logo textures are removed
  2. one mesh, turned so the long axis is X and the nose +X (option nose), scaled to the real length (names.json)
  3. wheels: round islands of the tagged faces near the ground (or the tagged material faces of a one-mesh model) -> circle fit -> hub centre, radius, width;
     every face inside a wheel cylinder (radius * 1.02, width + 4 cm) is cut out of the body: Tyre_FL / FR / RL / RR (Tyre_F, Tyre_R for 3 / 2 wheelers),
     origin exactly at the hub, axle along Y
  4. ground at z 0 (lowest wheel point), origin at mid-wheelbase, centred on the axle midline
  5. LODs by decimation: Body 35k + interior 8k (kept in LOD0 only) / 10k / 3k, wheels 3000 / 900 / 250 each
  6. saves <out>/<Name>/<Name>.fbx (Body, Body__Lv1, Body__Lv2, Tyre_xx, Tyre_xx__Lv1, ...), textures/, <Name>_rig.json (hubs in vehicle space X forward, Y right, Z up,
     sizes, tris), <Name>.blend, QA renders (side, 3/4 with the front wheels steered and every wheel spun, body without wheels) and the numeric wheel-runout check
"""
import bpy, bmesh, json, math, os, re, shutil, sys, time, traceback, zipfile
import numpy as np
from mathutils import Matrix, Vector

ARGV = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []


def opt(flag, default):
    return ARGV[ARGV.index(flag) + 1] if flag in ARGV else default


SRC_ROOT = opt('--src-root', 'D:/HimalayanTruckSim_UE/assets/indian')
OUT_ROOT = opt('--out', 'D:/HimalayanTruckSim_UE/assets/indian/_ready')
TMP_ROOT = opt('--tmp', 'D:/HimalayanTruckSim_UE/scratch/rig')
STAGE = opt('--stage', 'rig')
NAMES = [a for i, a in enumerate(ARGV) if not a.startswith('--') and (i == 0 or not ARGV[i - 1].startswith('--'))]

# name -> source (relative to SRC_ROOT; 'a.zip|inner' picks the model inside a zip), real length in m, wheel count; extra options are filled in per car after the first look:
#   nose: '+X' / '-X' / '+Y' / '-Y' = where the nose points in the IMPORTED model (after the importer's own axis conversion); hint: 'path' | 'material' (which names tag the wheels)
#   lod0_ext / lod0_int: LOD0 budgets of the exterior / interior; drop: part-name words to delete; up: 'Y' when the import stands on its nose
CARS = {
    'Car_Hatch_B': dict(src='2017-suzuki-alto-works/source/2017 Suzuki Alto Works/01.fbx', length=3.40, wheels=4, hint='objects'),
    'Car_Hatch_A': dict(src='2016-maruti-suzuki-alto-k10/source/k10.zip|k10/k10.fbx', length=3.53, wheels=4, nose='+Y', cut=[('escape.0', 'rear', 0.6, 1.25, 0.25), ('escape.0', 'front', 0.35, 0.9, 0.2), ('', 'front', 0.58, 0.74, 0, 0.07)]),
    'Car_Hatch_C': dict(src='2020-maruti-suzuki-alto-800/source/alto.zip|alto/alto.fbx', length=3.43, wheels=4, nose='+Y', cut=[('steering.1', 'rear', 0.6, 1.25, 0.25), ('seat.0', 'front', 0.35, 0.9, 0.2), ('', 'front', 0.62, 0.78, 0, 0.07)]),
    'Car_SUV_B': dict(src='kia-seltos-2022/source/Mexico_Seltos_PE_pc13.glb', length=4.37, wheels=4, nose='-X', drop=('new_kai_front', 'extract')),
    'Car_SUV_C': dict(src='kia-sonet/source/India_Sonet_pc2.glb', length=3.99, wheels=4, nose='-X', drop=('86300j5000_1', 'gsmbidim.10', 'object009')),
    'Car_MPV_A': dict(src='kia-carens/source/India_Carens_pc3.glb', length=4.54, wheels=4, nose='-X', dropname=('carens',)),
    'Car_MPV_B': dict(src='kia-carnival/source/kia_carnival.glb', length=5.16, wheels=4, nose='-X', dropexact=('mi24',)),
    'Van_Mini_A': dict(src='suzuki_eeco__3d_model_pbr_real-time.glb', length=3.68, wheels=4, noweld=True),
    'Van_Cargo_A': dict(src='suzuki-carry-blind-van/source/sucock.glb', length=3.40, wheels=4),
    'AutoRickshaw_A': dict(src='autorikshaw-indian-tuk-tuk/source/Autorikshaw FBX.fbx', length=2.63, wheels=3, hint='objects', texdir='autorikshaw-indian-tuk-tuk/textures', subsurf=1, round_tyres=True),
    'Bike_Sport_A': dict(src='suzuki-hayabusa-gsx-1300r-k8/source/hayab.fbx', length=2.19, wheels=2, nose='-Y', drop=('motion', 'glow')),
    'Car_SUV_A': dict(src='2026-kia-sportage/source/2026kiasportage_obj/01.fbx', length=4.66, wheels=4, nose='-Y', outliers=True, hint='objects'),
    'Van_Panel_A': dict(src='ford_transit_l2h2.glb', length=5.53, wheels=4, nose='-Y', dropexact=('object_246',)),
    'Van_Panel_B': dict(src='gmc_savana_2003.glb', length=5.69, wheels=4, nose='-Y', dropexact=('object_123', 'object_173', 'object_164')),
    'Van_Panel_C': dict(src='volkswagen-crafter/source/crafter_custom.glb', length=5.99, wheels=4, nose='-Y', dropname=('signshape',)),
}
TEX_MAX = 2048
LOD0_EXT, LOD0_INT = 40000, 6000
# Unity-era traffic rigs (assets/unity_import/vehicles/traffic_unity): already split into Body / Body__Lv1/2 / Tyre_xx(__Lv1/2), but in the Unity export frame, with the
# hubs a few cm off the ground, unnamed by geometry and (the bus) with the body beside the axles. adopt() normalises them to the convention of rig() and writes the same outputs.
#   prerig: True; tex: folders (relative to SRC_ROOT) that hold the textures the FBX points at; wheels: expected count; nose: as in the import; length: real length m;
#   centre_body: shift the body sideways onto the axle midline; dropexact: object base names to delete; bodycut: faces of the body further than this (m) from the body's
#   own centre line are stray parts (armour plates lying beside the car)
UNITY = '../unity_import/vehicles/traffic_unity/'
SRC_UNITY = '../unity_import/vehicles/'
#   texmap: [(material-name part, image path relative to SRC_UNITY | (r, g, b)) ...]: the Unity rigs came out of the engine without any texture link (every material a grey default);
#   the longest matching part wins; a material whose name says glass gets a dark translucent glass instead
CARS.update({
    'Bus_Hill_A': dict(prerig=True, src=UNITY + 'HillBus/HillBus_rig.fbx', length=11.0, wheels=4, nose='-Y', centre_body=True,
                       texmap=[('bus_scanial94ub_interior', 'traffic_unity/HillBus/HillBus_Interior.png'), ('bus_scanial94ub', 'traffic_unity/HillBus/HillBus_Albedo.png')]),
    'Van_Ambulance_A': dict(prerig=True, src=UNITY + 'Ambulance/Ambulance_rig.fbx', length=5.0, wheels=4, nose='-Y', round_tyres=True, texmap=[('ambul01a_main', 'traffic_unity/Ambulance/Ambulance_Albedo.png')]),
    'Jeep_Army_A': dict(prerig=True, src=UNITY + 'ArmyJeep/ArmyJeep_rig.fbx', length=4.8, wheels=4, nose='-Y', texmap=[('FSeries_01_body_atlas', 'src_fseries_military/Sketchfab_FSeries_Military/Atlas_t.png')]),
    'Truck_Army_A': dict(prerig=True, src=UNITY + 'ArmyTruck/ArmyTruck_rig.fbx', length=6.7, wheels=4, nose='-Y',
                         texmap=[('_Truck', 'src_zil130/ZIL130_MilitaryTruck/Textures/Truck_ALB.png')]),
    'Truck_Medium_A': dict(prerig=True, src=UNITY + 'MediumTruck/MediumTruck_rig.fbx', length=6.9, wheels=6, nose='-Y',
                           texmap=[('PV3S_Lite_Primary', 'src_coolworks_pv3s/CoolWorks_PV3S/PV3S/Textures/PV3S_Lite/PV3S_Lite_Primary_albedo.png'),
                                   ('PV3S_Lite_Secondary', 'src_coolworks_pv3s/CoolWorks_PV3S/PV3S/Textures/PV3S_Lite/PV3S_Lite_Secondary_albedo.png'),
                                   ('PV3S_Lite_Tertiary', 'src_coolworks_pv3s/CoolWorks_PV3S/PV3S/Textures/PV3S_Lite/PV3S_Lite_Tertiary_albedo.png'),
                                   ('PV3S_Wheel_Clean', 'src_coolworks_pv3s/CoolWorks_PV3S/PV3S/Textures/Wheel_01/PV3S_Wheel_01_Clean_White_albedo.png'),
                                   ('CargoBody_Wood', (0.36, 0.24, 0.12))]),
    'Roller_Road_A': dict(prerig=True, src=UNITY + 'RoadRoller/RoadRoller_rig.fbx', length=4.5, wheels=2, nose='-Y', bbox_fit=True,
                          texmap=[('textures_1', 'src_roadroller/Sketchfab_RoadRoller/textures/Textures 1.png'), ('textures_2', 'src_roadroller/Sketchfab_RoadRoller/textures/Textures 2.png'),
                                  ('textures_4', 'src_roadroller/Sketchfab_RoadRoller/textures/Textures 4.png'), ('textures_engineer', 'src_roadroller/Sketchfab_RoadRoller/textures/Textures Engineer.png')]),
    'Truck_Goods_B': dict(prerig=True, src=UNITY + 'GoodsTruck_Detailed/GoodsTruck_Detailed_rig.fbx', length=8.0, wheels=6, nose='-Y',
                          texmap=[('truck_main_color', 'src_singledetailedtruck/SingleDetailedTruck/Textures/truck_color_01.bmp'), ('truck_wheel', 'src_singledetailedtruck/SingleDetailedTruck/Textures/wheels.bmp'),
                                  ('truck_wheel_metal', (0.6, 0.62, 0.65)), ('truck_alu', (0.62, 0.64, 0.66)), ('truck_exhaust', (0.25, 0.22, 0.2)), ('truck_metal_chromed', (0.55, 0.57, 0.6)), ('truck_metal_dark', (0.08, 0.08, 0.09)),
                                  ('truck_plastic', (0.1, 0.1, 0.11)), ('Ml_FreightContainer_01a', (0.55, 0.12, 0.1)), ('Ml_FreightContainer_01b', (0.12, 0.22, 0.4))]),
    'Truck_Lorry_Open_A': dict(model=True, length=9.0, wheels=4), 'Truck_Lorry_Box_A': dict(model=True, length=9.0, wheels=4), 'Bus_City_A': dict(model=True, length=10.5, wheels=4),
    'Van_Traveller_A': dict(model=True, length=5.7, wheels=4), 'Truck_Tempo_A': dict(model=True, length=3.8, wheels=4),
    'Bike_Commuter_A': dict(model=True, length=1.95, wheels=2), 'Scooter_A': dict(model=True, length=1.85, wheels=2),
    'Truck_Goods_A': dict(prerig=True, src=UNITY + 'GoodsTruck/GoodsTruck_rig.fbx', length=8.0, wheels=4, nose='-Y', texmap=[('trafficCars', (0.2, 0.36, 0.62))]),
})
LOD_SRC_MAX = 25000
WELD = True                                       # weld before the collapse (per car: some smooth, layered wheels collapse into shards when welded)
WHEEL_LOD = (int(opt('--wheel-tris', 3000)), 900, 250)
EXT_LOD = (LOD0_EXT, 10000, 3000)

HEAD_RE = re.compile(r'headl|head_l|front_?l|grill|bonnet|hood')
TAIL_RE = re.compile(r'tail|rear_?l|rearlam|brake_?l|trunk|boot')
WHEEL_RE = re.compile(r'(?<![a-z])(tire|tyre|wheel|rim|roda|alloy|hubcap|rueda)')
INT_RE = re.compile(r'(?<![a-z])(int|interior|dash|seat|pedal|steer|carpet|console|gauge|belt|cluster|speaker|airbag|handbrake|gearplate|floor|inside|cabin|bose)')
BRAND_RE = re.compile(r'(decal|sticker|logo|badge|emblem|numberplate|licenseplate|licence|license|frontplate|rearplate|nameplate|monogram|plate)')
GLASS_RE = re.compile(r'(glass|window|windscreen|windshield|vitre|vidro)')
GROUND = ('ground', 'shadow', 'floor_plane', 'backdrop')
MAKERS = ('suzuki', 'maruti', 'kia', 'ford', 'gmc', 'volkswagen', 'vw', 'hayabusa', 'tata', 'mahindra', 'toyota', 'honda', 'hyundai', 'bose')
SKIP_NOSE_WORDS = {'front': 1, 'bonnet': 1, 'hood': 1, 'grill': 1, 'grille': 1, 'headlight': 1, 'rear': -1, 'boot': -1, 'trunk': -1, 'tail': -1, 'tailgate': -1}


T0 = time.time()


def log(*a):
    print('[rig %5.1fs]' % (time.time() - T0), *a, flush=True)


def tokens(s):
    s = re.sub(r'([a-z])([A-Z])', r'\1 \2', s or '')
    return re.sub(r'[^a-z0-9]+', ' ', s.lower()).split()


def hit(rx, s):
    return any(rx.search(t) for t in tokens(s))


def is_wheel(s):
    tk = tokens(s)
    own = tokens(s.split(" / ")[-1])                                                                  # the part itself, not its parents: the front wheel hangs under a steering fork
    return any(WHEEL_RE.search(t) for t in tk) and not any(t.startswith("steer") for t in own)     # a steering wheel is not a wheel


# ------------------------------------------------------------------------------------------------ import
def find_model(entry):
    """-> (path of the model file, folder the textures live in); a zip is extracted to TMP_ROOT/src/<car>."""
    rel = entry['src']; inner = None
    if '|' in rel: rel, inner = rel.split('|', 1)
    p = os.path.join(SRC_ROOT, rel)
    if p.lower().endswith('.zip'):
        d = os.path.join(TMP_ROOT, 'src', re.sub(r'\W+', '_', os.path.splitext(os.path.basename(p))[0]))
        if not os.path.isdir(d):
            os.makedirs(d, exist_ok=True)
            with zipfile.ZipFile(p) as z:
                for n in z.namelist():
                    if n.endswith('/') or '..' in n or n.startswith('/'): continue
                    z.extract(n, d)
        if inner is None:
            cands = [os.path.join(r, f) for r, _, fs in os.walk(d) for f in fs if f.lower().endswith(('.fbx', '.obj', '.glb', '.gltf'))]
            cands.sort(key=lambda c: {'.fbx': 0, '.glb': 1, '.gltf': 1, '.obj': 2}[os.path.splitext(c)[1].lower()])
            p = cands[0]
        else:
            p = os.path.join(d, inner)
    return p, os.path.dirname(p)


def import_model(path, entry=None):
    ext = os.path.splitext(path)[1].lower()
    if ext in ('.glb', '.gltf'): bpy.ops.import_scene.gltf(filepath=path)
    elif ext == '.fbx':
        try: bpy.ops.wm.fbx_import(filepath=path)
        except Exception: bpy.ops.import_scene.fbx(filepath=path)
    elif ext == '.obj':
        if entry and entry.get('obj_zup'): bpy.ops.wm.obj_import(filepath=path, forward_axis='Y', up_axis='Z')     # a SketchUp export is Z up already
        else: bpy.ops.wm.obj_import(filepath=path)
    else: raise RuntimeError('unsupported model format ' + ext)


def tex_key(s):
    s = os.path.splitext(os.path.basename(s))[0].lower()
    return re.sub(r'_(sharpen|sharpened|1k|2k|4k|8k)$', '', re.sub(r'[\s\-.]+', '_', s))


def relink_textures(folder):
    """folder: one folder or a list of them (a pre-rigged FBX keeps its textures in the folder of its source pack)."""
    index = {}
    for fo in ([folder] if isinstance(folder, str) else folder):
        for root, _, files in os.walk(fo):
            for f in files:
                if f.lower().endswith(('.png', '.jpg', '.jpeg', '.tga', '.tif', '.tiff', '.bmp')): index.setdefault(tex_key(f), os.path.join(root, f))
    fixed, missing = 0, []
    for img in bpy.data.images:
        if img.packed_file or img.source != 'FILE': continue
        p = bpy.path.abspath(img.filepath) if img.filepath else ''
        if p and os.path.exists(p): continue
        k = tex_key(p or img.name)
        alt = index.get(k) or next((v for kk, v in index.items() if kk.startswith(k) or k.startswith(kk)), None)
        if alt: img.filepath = alt; img.reload(); fixed += 1
        else: missing.append(img.name)
    return fixed, missing


# ------------------------------------------------------------------------------------------------ cleaning
def mat_images(m):
    return [n.image.name for n in m.node_tree.nodes if n.type == 'TEX_IMAGE' and n.image] if m.use_nodes and m.node_tree else []


def tag_face_attr(me, name, mask):
    a = me.attributes.get(name) or me.attributes.new(name=name, type='INT', domain='FACE')
    a.data.foreach_set('value', np.asarray(mask, np.int32))


def collect(entry, rec):
    """All meshes -> unparented world-space objects carrying the face attributes whl / int; returns the list."""
    bpy.context.view_layer.update()
    objs = [o for o in bpy.context.scene.objects]
    chains = {}
    for o in objs:
        names, p = [], o
        while p is not None: names.append(p.name); p = p.parent
        chains[o.name] = ' / '.join(reversed(names))
    meshes = [o for o in objs if o.type == 'MESH']
    for o in meshes:
        m = o.matrix_world.copy(); o.parent = None; o.matrix_world = m
        o.animation_data_clear()                       # glTF configurators animate doors and wheels: any frame evaluation would move them again
    for o in objs:
        if o.type != 'MESH': bpy.data.objects.remove(o, do_unlink=True)
    meshes = [o for o in bpy.context.scene.objects if o.type == 'MESH']
    drop = [w.lower() for w in entry.get('drop', ())]
    removed, kept = [], []
    for o in meshes:
        ch = chains.get(o.name, o.name)
        if hit(BRAND_RE, ch) or any(w in ch.lower() for w in drop) or any(w in o.name.lower() for w in entry.get('dropname', ())) or o.name.lower() in entry.get('dropexact', ()) or o.hide_get() or o.hide_viewport:
            removed.append(o.name); bpy.data.objects.remove(o, do_unlink=True); continue
        o['hts_chain'] = ch; kept.append(o)
    # ground / shadow planes
    pts = [o.matrix_world @ Vector(c) for o in kept for c in o.bound_box]
    lo_z = min(p.z for p in pts); span = max(max(p.x for p in pts) - min(p.x for p in pts), max(p.y for p in pts) - min(p.y for p in pts))
    final = []
    for o in kept:
        d = o.dimensions
        flat = d.z < 0.02 * max(d.x, d.y, 1e-6)
        big = max(d.x, d.y) > 0.6 * span
        low = min((o.matrix_world @ Vector(c)).z for c in o.bound_box) <= lo_z + 0.02 * span
        named = any(g in o['hts_chain'].lower() for g in GROUND)
        if flat and low and (named or (big and len(o.data.polygons) <= 4)):
            removed.append('ground:' + o.name); bpy.data.objects.remove(o, do_unlink=True)
        else: final.append(o)
    rec['removed_parts'] = removed
    # faces of brand materials
    for o in final:
        bad = {i for i, m in enumerate(o.data.materials) if m and (hit(BRAND_RE, m.name) or any(hit(BRAND_RE, nm) for nm in mat_images(m)))}
        if not bad: continue
        bm = bmesh.new(); bm.from_mesh(o.data)
        geom = [f for f in bm.faces if f.material_index in bad]
        if geom: bmesh.ops.delete(bm, geom=geom, context='FACES'); removed.append('%d faces of brand materials in %s' % (len(geom), o.name))
        bm.to_mesh(o.data); bm.free()
    # tags
    mode = entry.get('hint')
    n_path = sum(1 for o in final if is_wheel(o['hts_chain']))
    if mode is None: mode = 'path' if n_path >= 2 else 'material'
    rec['hint'] = mode
    for oi, o in enumerate(final):
        me = o.data; n = len(me.polygons)
        tag_face_attr(me, 'hts_obj', np.full(n, oi, np.int32))                           # which source object a face came from (the 'objects' hint: wheels welded to the body)
        mi = np.zeros(n, np.int32); me.polygons.foreach_get('material_index', mi)
        mats = [m.name if m else '' for m in me.materials] or ['']
        mi = np.clip(mi, 0, len(mats) - 1)
        mat_w = np.array([is_wheel(s) for s in mats], bool)[mi]
        mat_i = np.array([hit(INT_RE, s) for s in mats], bool)[mi]
        path_w = is_wheel(o['hts_chain']); path_i = hit(INT_RE, o['hts_chain'])
        tag_face_attr(me, 'hts_whl', np.ones(n, bool) if mode in ('geometry', 'objects') else (np.full(n, path_w, bool) if mode == 'path' else mat_w))
        tag_face_attr(me, 'hts_int', np.full(n, path_i, bool) if path_i else (mat_i & ~(np.full(n, path_w, bool) if mode == 'path' else mat_w)))
    return final


def drop_outliers(objs, rec):
    """A stray vertex far from the car (a SketchUp scene leftover) would fool every bounding box: faces with a vertex outside the 0.2 - 99.8 % box (+ 15 %) go."""
    for o in objs:
        me = o.data; v = verts(me)
        lo, hi = np.percentile(v, 0.2, axis=0), np.percentile(v, 99.8, axis=0); pad = (hi - lo) * 0.15
        out = ((v < lo - pad) | (v > hi + pad)).any(1)
        if not out.any(): continue
        lv, start, tot = poly_verts(me)
        bad = np.maximum.reduceat(out[lv].astype(np.uint8), start).astype(bool)
        bm = bmesh.new(); bm.from_mesh(me); bm.faces.ensure_lookup_table()
        bmesh.ops.delete(bm, geom=[bm.faces[int(i)] for i in np.nonzero(bad)[0]], context='FACES'); bm.to_mesh(me); bm.free(); me.update()
        rec['notes'].append('%d faces with stray vertices far outside the car removed' % int(bad.sum()))


def join_all(objs):
    for o in bpy.context.scene.objects: o.select_set(False)
    for o in objs: o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    bpy.ops.object.make_single_user(type='SELECTED_OBJECTS', object=True, obdata=True)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    if len(objs) > 1: bpy.ops.object.join()
    car = bpy.context.view_layer.objects.active
    for md in list(car.modifiers): car.modifiers.remove(md)
    car.name = 'Car'; car.data.name = 'Car'
    bpy.context.view_layer.update()
    return car


# ------------------------------------------------------------------------------------------------ geometry helpers (numpy)
def verts(me):
    v = np.empty(len(me.vertices) * 3, np.float64); me.vertices.foreach_get('co', v); return v.reshape(-1, 3)


def centres(me):
    c = np.empty(len(me.polygons) * 3, np.float64); me.polygons.foreach_get('center', c); return c.reshape(-1, 3)


def face_attr(me, name):
    a = me.attributes.get(name)
    out = np.zeros(len(me.polygons), np.int32)
    if a is not None: a.data.foreach_get('value', out)
    return out.astype(bool)


def poly_verts(me):
    """list of index arrays per polygon (flat + offsets)."""
    n = len(me.polygons)
    start = np.empty(n, np.int32); tot = np.empty(n, np.int32)
    me.polygons.foreach_get('loop_start', start); me.polygons.foreach_get('loop_total', tot)
    lv = np.empty(len(me.loops), np.int32); me.loops.foreach_get('vertex_index', lv)
    return lv, start, tot


def orient(car, entry, rec):
    """Long axis -> X, nose -> +X, real length, then reports; rotation / scale applied to the mesh."""
    me = car.data
    v = verts(me)
    nose = entry.get('nose')
    ext = v.max(0) - v.min(0)
    if entry.get('up') == 'Y':
        me.transform(Matrix.Rotation(math.radians(90), 4, 'X')); v = verts(me); ext = v.max(0) - v.min(0); rec['notes'].append('stood up (Y-up import)')
        if nose: nose = {'+X': '+X', '-X': '-X', '+Y': '+Z', '-Y': '-Z'}.get(nose, nose)
    # rotate so the nose axis becomes +X
    if nose is None:                                    # nose side from the lights: the mean position of head-light material faces against tail-light ones along the long axis
        ax = 0 if ext[0] >= ext[1] else 1
        c = centres(me); mi = np.zeros(len(me.polygons), np.int32); me.polygons.foreach_get('material_index', mi)

        def mean_pos(rx):
            sel = np.isin(mi, [i for i, m in enumerate(me.materials) if m and rx.search(m.name.lower())])
            return float(c[sel, ax].mean()) if sel.sum() >= 20 else None
        head, tail, mid = mean_pos(HEAD_RE), mean_pos(TAIL_RE), float(c[:, ax].mean())
        sign = '+' if (head is not None and tail is not None and head > tail) or (head is None and tail is not None and tail < mid) or (tail is None and head is not None and head > mid) else '-'
        if head is None and tail is None: sign = '+'; rec['notes'].append('nose: no light materials to tell, guessed +; check the side render')
        nose = sign + 'XY'[ax]
        rec['notes'].append('nose found from the lights: ' + nose)
    rot = {'+X': 0, '-X': 180, '+Y': -90, '-Y': 90}[nose]
    if rot: me.transform(Matrix.Rotation(math.radians(rot), 4, 'Z'))
    rec['nose_import'] = nose
    v = verts(me); ext = v.max(0) - v.min(0)
    if ext[0] < ext[1] * 0.99: rec['notes'].append('WARNING long axis is not X after the turn: check the nose option')
    f = entry['length'] / ext[0]
    me.transform(Matrix.Scale(f, 4))
    rec['scale'] = round(f, 5)
    log('  orient: nose', nose, 'extent after the turn %.3f x %.3f x %.3f' % tuple(ext), 'scale', round(f, 5))
    me.update(); bpy.context.view_layer.update()
    return f


def glass_from_alpha(car, rec):
    """Atlas models (an OBJ whose texture alpha marks the windows): faces whose texture alpha at the face centre is < 0.85 get their own Glass material."""
    me = car.data
    if any(m and hit(GLASS_RE, m.name) for m in me.materials) or me.uv_layers.active is None: return
    n = len(me.polygons)
    mi = np.zeros(n, np.int32); me.polygons.foreach_get('material_index', mi)
    start = np.empty(n, np.int32); tot = np.empty(n, np.int32)
    me.polygons.foreach_get('loop_start', start); me.polygons.foreach_get('loop_total', tot)
    uv = np.empty(len(me.loops) * 2, np.float32); me.uv_layers.active.uv.foreach_get('vector', uv); uv = uv.reshape(-1, 2)
    fuv = np.add.reduceat(uv, start, axis=0) / tot[:, None]
    glass = np.zeros(n, bool)
    for slot, m in enumerate(me.materials):
        if not m or not m.use_nodes: continue
        img = next((nd.image for nd in m.node_tree.nodes if nd.type == 'TEX_IMAGE' and nd.image and nd.outputs['Alpha'].is_linked), None)
        if img is None or img.size[0] == 0 or img.size[0] * img.size[1] > 4096 * 4096: continue
        w, h = img.size
        px = np.empty(w * h * 4, np.float32); img.pixels.foreach_get(px)
        a = px.reshape(h, w, 4)[:, :, 3]
        if a.min() >= 0.99: continue
        sel = np.nonzero(mi == slot)[0]
        x = np.clip((fuv[sel, 0] % 1.0) * w, 0, w - 1).astype(int); y = np.clip((fuv[sel, 1] % 1.0) * h, 0, h - 1).astype(int)
        glass[sel[a[y, x] < 0.85]] = True
    if not glass.any(): return
    gm = bpy.data.materials.new('Glass'); gm.use_nodes = True
    me.materials.append(gm)
    mi[glass] = len(me.materials) - 1
    me.polygons.foreach_set('material_index', mi)
    rec['notes'].append('%d window faces (texture alpha) moved to a Glass material' % int(glass.sum()))


# ------------------------------------------------------------------------------------------------ wheels
def islands(me, v, mask):
    """Connected groups (shared vertices) of the faces in mask -> list of (face ids, vertex points)."""
    lv, start, tot = poly_verts(me)
    fol = np.repeat(np.arange(len(tot)), tot)
    lm = mask[fol]
    if not lm.any(): return []
    lverts, lfaces = lv[lm], fol[lm]
    uv_ids, inv = np.unique(lverts, return_inverse=True)
    key = np.round(v[uv_ids] / 0.001).astype(np.int64)                          # weld by position (1 mm): OBJ / GLB importers split vertices per normal and per piece
    _, weld = np.unique(key, axis=0, return_inverse=True)
    lverts = weld.reshape(-1)[inv.reshape(-1)]
    lverts_orig = lv[lm]
    parent = {}

    def find(a):
        while parent.setdefault(a, a) != a:
            parent[a] = parent[parent[a]]; a = parent[a]
        return a
    prev, r0 = -1, 0
    for vert, face in zip(lverts.tolist(), lfaces.tolist()):
        if face != prev: prev = face; r0 = find(vert)
        else:
            r1 = find(vert)
            if r1 != r0: parent[r1] = r0
    lab = np.array([find(x) for x in lverts.tolist()], np.int64)
    order = np.argsort(lab, kind='stable')
    cuts = np.nonzero(np.diff(lab[order]))[0] + 1
    return [(np.unique(lfaces[g]), v[np.unique(lverts_orig[g])]) for g in np.split(order, cuts)]


def islands_by_object(me, v):
    """The source objects as islands (a wheel that is welded to the axle of the body is not an island of its own by position)."""
    oid = np.zeros(len(me.polygons), np.int32)
    a = me.attributes.get('hts_obj')
    if a is not None: a.data.foreach_get('value', oid)
    lv, start, tot = poly_verts(me)
    fol = np.repeat(np.arange(len(tot)), tot)
    out = []
    for k in np.unique(oid):
        faces = np.nonzero(oid == k)[0]
        if not faces.size: continue
        out.append((faces, v[np.unique(lv[np.isin(fol, faces)])]))
    return out


def circle_fit(x, z):
    """Least-squares circle through the points: centre (a, b), radius."""
    A = np.c_[2 * x, 2 * z, np.ones(len(x))]
    sol, *_ = np.linalg.lstsq(A, x * x + z * z, rcond=None)
    a, b = sol[0], sol[1]
    return a, b, math.sqrt(max(sol[2] + a * a + b * b, 0.0))


def detect_wheels(me, entry, rec):
    v = verts(me)
    isl = islands_by_object(me, v) if rec['hint'] == 'objects' else islands(me, v, face_attr(me, 'hts_whl'))
    cand = []
    for g, pts in isl:
        lo, hi = pts.min(0), pts.max(0)
        dx, dy, dz = hi - lo
        log('  tagged island: %d faces, size %.3f x %.3f x %.3f, centre x %.3f y %.3f z %.3f' % (len(g), dx, dy, dz, (lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2)) if len(g) > 40 else None
        if dz < 0.25 or dz > 1.2 or abs(dx - dz) > 0.3 * dz or dy > 0.9 * dz or dy < 0.04: continue
        cand.append((g, pts, lo, hi))
    if not cand: raise RuntimeError('no round wheel island found (hint %s, %d tagged islands)' % (rec['hint'], len(isl)))
    zmin = min(c[2][2] for c in cand)
    cand = [c for c in cand if c[2][2] - zmin < 0.12]                           # touches the ground: spare wheels are out
    dmax = max(c[3][2] - c[2][2] for c in cand)
    tyres = [c for c in cand if (c[3][2] - c[2][2]) > 0.8 * dmax]
    # one wheel per place: merge islands with nearly the same centre (tread + sidewall parts)
    wheels = []
    for g, pts, lo, hi in tyres:
        c = (lo + hi) / 2
        for w in wheels:
            if math.hypot(w['c0'][0] - c[0], w['c0'][2] - c[2]) < 0.12 * dmax and abs(w['c0'][1] - c[1]) < 0.45 * dmax: w['pts'].append(pts); break     # also the twin tyres of a rear axle
        else: wheels.append(dict(c0=c, pts=[pts]))
    out = []
    for w in wheels:
        P = np.vstack(w['pts']); lo, hi = P.min(0), P.max(0)
        cx, cz = (lo[0] + hi[0]) / 2, (lo[2] + hi[2]) / 2
        r = np.hypot(P[:, 0] - cx, P[:, 2] - cz); ring = P[r > 0.93 * r.max()]
        a, b, R = circle_fit(ring[:, 0], ring[:, 2])
        out.append(dict(x=float(a), y=float((lo[1] + hi[1]) / 2), z=float(b), R=float(R), w=float(hi[1] - lo[1])))
    # centre caps: small tagged pieces on the hub axis carry the maker's mark (an S, a K): removed
    caps = []
    for g, pts in isl:
        lo, hi = pts.min(0), pts.max(0)
        if max(hi - lo) > 0.14: continue
        c = (lo + hi) / 2
        if any(math.hypot(c[0] - w['x'], c[2] - w['z']) < 0.04 and abs(c[1] - w['y']) < w['w'] for w in out): caps.append(g)
    return out, caps


def strip_wordmarks(car, rec):
    """Thin, small loose pieces on the centre line near the nose and the tail are maker marks and model names (letters, a badge, a grille emblem): removed."""
    me = car.data
    v = verts(me)
    lo, hi = v.min(0), v.max(0)
    kill = []
    for g, pts in islands(me, v, np.ones(len(me.polygons), bool)):
        a, b = pts.min(0), pts.max(0); d = b - a; c = (a + b) / 2
        if np.linalg.norm(d) > 0.30 or d[0] > 0.045: continue                     # a relief of at most 4.5 cm along the car, at most 30 cm across
        if abs(c[1] - (lo[1] + hi[1]) / 2) > 0.55 or c[2] - lo[2] < 0.25: continue
        if lo[0] + 0.5 < c[0] < hi[0] - 0.5: continue                              # only within 50 cm of the nose / the tail
        kill.append(g)
    if not kill: return
    kill = np.concatenate(kill)
    bm = bmesh.new(); bm.from_mesh(me); bm.faces.ensure_lookup_table()
    bmesh.ops.delete(bm, geom=[bm.faces[int(i)] for i in kill], context='FACES'); bm.to_mesh(me); bm.free(); me.update()
    rec['notes'].append('%d faces of thin loose pieces on the nose / tail centre line removed (badges, letters)' % len(kill))


def cut_marks(car, entry, rec):
    """Marks that are part of a bigger mesh (silver letters and a chrome S on a tailgate): per car, faces of one material near the nose or the tail; only connected
    pieces up to max_diag are removed (the grille bar or a handle of the same material stays when it is bigger). entry['cut'] = [(material, 'front' | 'rear', z_lo, z_hi, max_diag[, half_width])]."""
    me = car.data
    v = verts(me); c = centres(me)
    lo, hi = v.min(0), v.max(0)
    mi = np.zeros(len(me.polygons), np.int32); me.polygons.foreach_get('material_index', mi)
    kill = []
    for mat, end, z0, z1, max_diag, *rest in entry.get('cut', ()):
        slots = [i for i, m in enumerate(me.materials) if m and mat in m.name]
        sel = np.isin(mi, slots) & (c[:, 2] - lo[2] >= z0) & (c[:, 2] - lo[2] <= z1)
        sel &= (c[:, 0] > hi[0] - 0.6) if end == 'front' else (c[:, 0] < lo[0] + 0.6)
        if rest:                                                       # a centre box: the mark is welded to a bigger piece (a chrome bar) and goes with that piece's middle
            kill.append(np.nonzero(sel & (np.abs(c[:, 1] - (lo[1] + hi[1]) / 2) <= rest[0]))[0]); continue
        for g, pts in islands(me, v, sel):
            if float(np.linalg.norm(pts.max(0) - pts.min(0))) <= max_diag: kill.append(g)
    if not kill: return
    kill = np.unique(np.concatenate(kill))
    bm = bmesh.new(); bm.from_mesh(me); bm.faces.ensure_lookup_table()
    bmesh.ops.delete(bm, geom=[bm.faces[int(i)] for i in kill], context='FACES'); bm.to_mesh(me); bm.free(); me.update()
    rec['notes'].append('%d faces of marks cut by material and place' % len(kill))


def name_wheels(ws, nwheel):
    """Tyre_FL / FR / RL / RR (left = +Y); 3 wheels -> Tyre_F + Tyre_RL / RR; 2 -> Tyre_F + Tyre_R."""
    ws = sorted(ws, key=lambda w: -w['x'])
    if nwheel == 2:
        ws[0]['mesh'], ws[1]['mesh'] = 'Tyre_F', 'Tyre_R'
    elif nwheel == 3:
        f = ws[0]; rest = sorted(ws[1:], key=lambda w: -w['y'])
        f['mesh'] = 'Tyre_F'; rest[0]['mesh'], rest[1]['mesh'] = 'Tyre_RL', 'Tyre_RR'
    elif nwheel == 6:                                   # front pair, middle pair, rear pair (6x4 / 6x2 lorries): Tyre_FL / FR / ML / MR / RL / RR
        for pair, tag in zip((ws[:2], ws[2:4], ws[4:]), 'FMR'):
            pair = sorted(pair, key=lambda w: -w['y']); pair[0]['mesh'], pair[1]['mesh'] = 'Tyre_%sL' % tag, 'Tyre_%sR' % tag
    else:
        front = sorted(ws[:2], key=lambda w: -w['y']); rear = sorted(ws[2:], key=lambda w: -w['y'])
        front[0]['mesh'], front[1]['mesh'] = 'Tyre_FL', 'Tyre_FR'; rear[0]['mesh'], rear[1]['mesh'] = 'Tyre_RL', 'Tyre_RR'
    return ws


def snap_axles(ws):
    """Wheels of one axle share x, z and radius (they were fitted per tyre: average the pair when it differs by < 6 mm)."""
    fr = [w for w in ws if w['mesh'] in ('Tyre_FL', 'Tyre_FR')]; rr = [w for w in ws if w['mesh'] in ('Tyre_RL', 'Tyre_RR')]; mr = [w for w in ws if w['mesh'] in ('Tyre_ML', 'Tyre_MR')]
    for grp in (fr, mr, rr):
        if len(grp) == 2:
            for k in ('x', 'z', 'R'):
                if abs(grp[0][k] - grp[1][k]) < 0.006: grp[0][k] = grp[1][k] = (grp[0][k] + grp[1][k]) / 2


def split_faces(obj, attr, value, name):
    """Faces of obj whose int face attribute attr == value -> a new object (bpy.ops.mesh.separate); returns it. Reading the attribute again for every cut keeps
    the indices right after an earlier cut."""
    me = obj.data
    a = me.attributes[attr]; vals = np.zeros(len(me.polygons), np.int32); a.data.foreach_get('value', vals)
    mask = vals == value
    bpy.context.view_layer.objects.active = obj
    for o in bpy.context.scene.objects: o.select_set(False)
    obj.select_set(True)
    bpy.ops.object.mode_set(mode='EDIT')
    bm = bmesh.from_edit_mesh(me)
    bm.faces.ensure_lookup_table()
    for f in bm.faces: f.select_set(False)
    for fi in np.nonzero(mask)[0]: bm.faces[int(fi)].select_set(True)
    bm.select_flush_mode()
    bmesh.update_edit_mesh(me)
    before = set(bpy.context.scene.objects)
    bpy.ops.mesh.separate(type='SELECTED')
    bpy.ops.object.mode_set(mode='OBJECT')
    new = [o for o in bpy.context.scene.objects if o not in before]
    if len(new) != 1: raise RuntimeError('separate gave %d objects for %s' % (len(new), name))
    new[0].name = name; new[0].data.name = name
    return new[0]


def cut_wheels(car, ws, rec):
    me = car.data
    v = verts(me)
    lv, start, tot = poly_verts(me)
    wid = np.zeros(len(tot), np.int32)
    objs = []
    for k, w in enumerate(ws, 1):
        # a face goes with the wheel only when EVERY vertex is inside the cylinder (radius * 1.03, width + 4 cm): long faces of the arch or a ground shadow stay out
        vin = (np.hypot(v[:, 0] - w['x'], v[:, 2] - w['z']) <= w['R'] * 1.03) & (np.abs(v[:, 1] - w['y']) <= w['w'] / 2 + 0.02)
        m = np.minimum.reduceat(vin[lv].astype(np.uint8), start).astype(bool) & (wid == 0)
        wid[m] = k; w['faces'] = int(m.sum())
        if w['faces'] == 0: raise RuntimeError('wheel %s got no faces' % w['mesh'])
    if rec['hint'] == 'material':
        # wheel-material faces left outside every wheel volume (ground shadows, long slivers): not part of any wheel, removed from the body
        orphan = face_attr(me, 'hts_whl') & (wid == 0)
        if orphan.any():
            wid[orphan] = -1; rec['notes'].append('%d stray wheel-material faces removed' % int(orphan.sum()))
    tag_face_attr(me, 'hts_wid', wid)
    for k, w in enumerate(ws, 1):
        o = split_faces(car, 'hts_wid', k, w['mesh']); objs.append(o)
        o.data.transform(Matrix.Translation(-Vector((w['x'], w['y'], w['z']))))
        o.location = Vector((w['x'], w['y'], w['z'] + w['dz']))
    if (wid == -1).any():
        junk = split_faces(car, 'hts_wid', -1, 'junk'); bpy.data.objects.remove(junk, do_unlink=True)
    return objs


def runout(obj):
    """Wheel centre check: radial spread of the outer ring about the origin (hub) for a few spin angles; mm."""
    v = verts(obj.data)
    r = np.hypot(v[:, 0], v[:, 2]); ring = v[r > 0.93 * r.max()]
    a, b, _ = circle_fit(ring[:, 0], ring[:, 2])                              # fitted rim centre vs the origin: a wheel spun about the origin must not wobble
    rr = np.hypot(ring[:, 0], ring[:, 2])
    return round(math.hypot(a, b) * 1000, 2), round((rr.max() - rr.min()) * 1000, 1)


# ------------------------------------------------------------------------------------------------ LODs and materials
def tris(o):
    return sum(len(p.vertices) - 2 for p in o.data.polygons)


def collapse(o, target):
    """Collapse-decimate o in place to about target triangles."""
    n = tris(o)
    if n <= target: return
    if o.data.users > 1: o.data = o.data.copy()
    v0 = verts(o.data); lo, hi = v0.min(0), v0.max(0)
    if WELD:
        bm = bmesh.new(); bm.from_mesh(o.data); bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.0004); bm.to_mesh(o.data); bm.free()     # importers split vertices per normal / UV: welded, the collapse does not tear along those seams
    bpy.context.view_layer.objects.active = o
    md = o.modifiers.new('d', 'DECIMATE'); md.decimate_type = 'COLLAPSE'; md.ratio = max(target / n, 0.002); md.use_collapse_triangulate = True
    bpy.ops.object.modifier_apply(modifier=md.name)
    v = verts(o.data); c = np.clip(v, lo, hi)
    if (c != v).any():                                                           # the collapse can throw a vertex far out of a degenerate patch: back into the original box
        o.data.vertices.foreach_set('co', c.reshape(-1)); o.data.update()
        log('  collapse spikes clamped on', o.name, int((c != v).any(1).sum()))


def decimated(o, target, name):
    c = o.copy(); c.data = o.data.copy(); c.name = name; c.data.name = name
    bpy.context.scene.collection.objects.link(c)
    for o2 in bpy.context.scene.objects: o2.select_set(False)
    c.select_set(True)
    collapse(c, target)
    return c


def cull_hidden(objs, rec):
    """Parts nobody can see from outside (door mechanics, seals behind the skin, engine bay) are deleted before the reduction, so they do not eat its budget:
    object-ID renders (Workbench, flat, 3 bits per pass as pure 0 / 1 colours) from 14 directions; interior and wheel parts are kept whatever they show."""
    if len(objs) < 12: return objs
    scn = bpy.context.scene
    pts = np.array([(o.matrix_world @ Vector(c))[:] for o in objs for c in o.bound_box])
    centre = (pts.max(0) + pts.min(0)) / 2; diag = float(np.linalg.norm(pts.max(0) - pts.min(0)))
    scn.render.engine = 'BLENDER_WORKBENCH'
    scn.render.resolution_x = scn.render.resolution_y = 1024; scn.render.resolution_percentage = 100
    scn.render.image_settings.file_format = 'PNG'; scn.render.image_settings.color_mode = 'RGB'
    scn.view_settings.view_transform = 'Standard'; scn.view_settings.look = 'None'
    scn.display.render_aa = 'OFF'
    sh = scn.display.shading; sh.light = 'FLAT'; sh.color_type = 'OBJECT'; sh.show_object_outline = False; sh.background_type = 'WORLD'
    w = scn.world or bpy.data.worlds.new('W'); scn.world = w; w.color = (0, 0, 0)
    cam = bpy.data.objects.new('IdCam', bpy.data.cameras.new('IdCam')); scn.collection.objects.link(cam); scn.camera = cam
    cam.data.type = 'ORTHO'; cam.data.ortho_scale = diag * 1.02; cam.data.clip_end = diag * 4
    dirs = [Vector(d) for d in ((1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0), (0, 0, 1), (0, 0, -1))] + \
           [Vector((sx, sy, sz)).normalized() for sx in (1, -1) for sy in (1, -1) for sz in (1, -1)]
    npass = max(1, math.ceil(math.log2(len(objs) + 1) / 3))
    seen = np.zeros(len(objs) + 1, np.int64)
    tmp = os.path.join(TMP_ROOT, 'tmp', 'id_%d.png' % os.getpid())
    for d in dirs:
        cam.location = Vector(centre) + d * diag
        cam.rotation_euler = (-d).to_track_quat('-Z', 'Y').to_euler()
        ids = None
        for p in range(npass):
            for i, o in enumerate(objs):
                b = ((i + 1) >> (3 * p)) & 7
                o.color = (float(b & 1), float((b >> 1) & 1), float((b >> 2) & 1), 1.0)
            scn.render.filepath = tmp
            bpy.ops.render.render(write_still=True)
            img = bpy.data.images.load(tmp)
            px = np.empty(img.size[0] * img.size[1] * 4, np.float32); img.pixels.foreach_get(px)
            bpy.data.images.remove(img)
            px = px.reshape(-1, 4)[:, :3] > 0.5
            code = px[:, 0].astype(np.int64) | (px[:, 1].astype(np.int64) << 1) | (px[:, 2].astype(np.int64) << 2)
            ids = code if ids is None else ids | (code << (3 * p))
        cnt = np.bincount(ids[ids <= len(objs)], minlength=len(objs) + 1)
        seen += cnt
    bpy.data.objects.remove(cam, do_unlink=True)
    keep, gone, gone_tris = [], [], 0
    for i, o in enumerate(objs):
        if seen[i + 1] >= 3 or hit(INT_RE, o['hts_chain']) or is_wheel(o['hts_chain']): keep.append(o)
        else: gone.append(o.name); gone_tris += tris(o); bpy.data.objects.remove(o, do_unlink=True)
    rec['notes'].append('%d hidden parts removed (%d triangles)' % (len(gone), gone_tris))
    return keep


def drop_small_islands(o, min_diag):
    """Delete loose pieces smaller than min_diag (m): screws, badges, hinges: they can not be collapsed away and cost triangles at distance."""
    me = o.data
    v = verts(me)
    kill = []
    for g, pts in islands(me, v, np.ones(len(me.polygons), bool)):
        if float(np.linalg.norm(pts.max(0) - pts.min(0))) < min_diag: kill.append(g)
    if not kill: return 0
    kill = np.concatenate(kill)
    bm = bmesh.new(); bm.from_mesh(me); bm.faces.ensure_lookup_table()
    bmesh.ops.delete(bm, geom=[bm.faces[int(i)] for i in kill], context='FACES'); bm.to_mesh(me); bm.free(); me.update()
    return len(kill)


def limit_materials(o, keep):
    """Faces of the small materials take the biggest material (the paint); glass slots stay. Unused slots are removed."""
    me = o.data
    n = len(me.polygons)
    if len(me.materials) <= keep: return
    mi = np.zeros(n, np.int32); me.polygons.foreach_get('material_index', mi)
    area = np.zeros(n, np.float32); me.polygons.foreach_get('area', area)
    per = np.bincount(mi, weights=area, minlength=len(me.materials))
    glass = {i for i, m in enumerate(me.materials) if m and hit(GLASS_RE, m.name)}
    order = [i for i in np.argsort(-per) if per[i] > 0]
    keepset = set(order[:keep]) | glass
    paint = order[0]
    remap = np.array([i if i in keepset else paint for i in range(len(me.materials))], np.int32)
    me.polygons.foreach_set('material_index', remap[mi])
    for ob in bpy.context.scene.objects: ob.select_set(False)
    o.select_set(True); bpy.context.view_layer.objects.active = o
    bpy.ops.object.material_slot_remove_unused()


def lod_body(body, target, min_diag, keep_mats, name):
    c = body.copy(); c.data = body.data.copy(); c.name = name; c.data.name = name
    bpy.context.scene.collection.objects.link(c)
    drop_small_islands(c, min_diag)
    limit_materials(c, keep_mats)
    collapse(c, target)
    return c


def mat_fix(objs, rec):
    """Glass materials transparent; names M_<Car>_<k>."""
    done = {}
    for o in objs:
        for m in o.data.materials:
            if not m or m.name in done: continue
            if hit(GLASS_RE, m.name):
                if not m.use_nodes: m.use_nodes = True
                b = next((n for n in m.node_tree.nodes if n.type == 'BSDF_PRINCIPLED'), None)
                if b is None:                                   # a glass of some other shader (emission, transparent mix): replaced by a plain dark glass the exporter understands
                    nt = m.node_tree; nt.nodes.clear()
                    b = nt.nodes.new('ShaderNodeBsdfPrincipled'); out = nt.nodes.new('ShaderNodeOutputMaterial'); nt.links.new(b.outputs['BSDF'], out.inputs['Surface'])
                    b.inputs['Base Color'].default_value = (0.05, 0.07, 0.08, 1)
                b.inputs['Alpha'].default_value = 0.28
                for l in list(m.node_tree.links):
                    if l.to_socket == b.inputs['Alpha']: m.node_tree.links.remove(l)
                try: m.surface_render_method = 'BLENDED'
                except Exception: pass
                m['hts_glass'] = True
                done[m.name] = 'glass'
            else: done[m.name] = 'opaque'
    rec['glass_materials'] = [k for k, v in done.items() if v == 'glass']


def save_textures(objs, name, adir, rec_notes=None):
    rec_notes = [] if rec_notes is None else rec_notes
    tdir =os.path.join(adir, 'textures'); os.makedirs(tdir, exist_ok=True)
    seen, k, mats = {}, 0, []
    for o in objs:
        for m in o.data.materials:
            if m and m not in mats: mats.append(m)
    for mi, m in enumerate(mats):
        if m.name != 'Lamps': m.name = ('M_%s_Glass_%02d' if m.get('hts_glass') else 'M_%s_%02d') % (name, mi)             # the engine side finds the glass by its name; the lamp material ('Lamps') keeps its name: the traffic side lights it by that name
        if not m.node_tree: continue
        for n in m.node_tree.nodes:
            if n.type != 'TEX_IMAGE' or not n.image or n.image.name in seen: continue
            img = n.image
            ext = '.jpg' if (img.file_format or 'PNG').upper() == 'JPEG' else '.png'
            new = 'T_%s_%02d' % (name, k); k += 1
            dst = os.path.join(tdir, new + ext)
            try:
                src = bpy.path.abspath(img.filepath) if img.filepath else ''
                if img.source == 'FILE' and not img.packed_file and not os.path.exists(src): n.image = None; continue
                if img.packed_file or img.source == 'GENERATED' or not os.path.exists(src):
                    img.filepath_raw = dst; img.file_format = 'PNG' if ext == '.png' else 'JPEG'; img.save()
                    if img.packed_file: img.unpack(method='REMOVE')
                elif max(img.size) > TEX_MAX or src.lower().endswith(('.bmp', '.tga')):                       # the engine caps at 2048 anyway: halved here so the delivered file is the one the game uses
                    f = min(1.0, TEX_MAX / max(img.size))
                    img.scale(max(1, int(img.size[0] * f)), max(1, int(img.size[1] * f)))
                    img.filepath_raw = dst; img.file_format = 'PNG' if ext == '.png' else 'JPEG'; img.save()
                    rec_notes.append('texture %s scaled to %d x %d' % (new, img.size[0], img.size[1]))
                else:
                    ext = os.path.splitext(src)[1].lower() or ext; dst = os.path.join(tdir, new + ext); shutil.copyfile(src, dst)
                img.filepath = dst; img.name = new
            except Exception as e:
                log(name, 'texture', img.name, 'not saved:', e)
            seen[img.name] = dst
    return k, len(mats)


# ------------------------------------------------------------------------------------------------ QA renders
def render_set(scn, path, loc, look, ortho=None, lens=45):
    cam = scn.camera
    cam.location = loc
    d = Vector(look) - Vector(loc)
    cam.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()
    cam.data.type = 'ORTHO' if ortho else 'PERSP'
    if ortho: cam.data.ortho_scale = ortho
    else: cam.data.lens = lens
    scn.render.filepath = path
    bpy.ops.render.render(write_still=True)


def qa_renders(name, adir, body_objs, wheel_objs, dims, steer_deg=28):
    scn = bpy.context.scene
    scn.render.engine = 'BLENDER_WORKBENCH'
    scn.render.resolution_x, scn.render.resolution_y = 1280, 720
    scn.display.shading.light = 'STUDIO'; scn.display.shading.color_type = 'TEXTURE'
    scn.display.render_aa = '8'
    scn.render.film_transparent = False
    w = scn.world or bpy.data.worlds.new('W'); scn.world = w; w.color = (0.7, 0.74, 0.8)
    cam = bpy.data.objects.new('QACam', bpy.data.cameras.new('QACam')); scn.collection.objects.link(cam); scn.camera = cam
    L, W, H = dims
    qa = os.path.join(adir, 'qa'); os.makedirs(qa, exist_ok=True)
    for o in bpy.context.scene.objects:
        o.hide_render = ('__Lv' in o.name)
    mid = (0, 0, H * 0.45)
    render_set(scn, os.path.join(qa, 'side.png'), (0, -L * 2.2, H * 0.5), mid, ortho=L * 1.35)
    render_set(scn, os.path.join(qa, 'front34.png'), (L * 1.0, -L * 0.95, H * 1.1), mid)
    render_set(scn, os.path.join(qa, 'front.png'), (L * 2.2, 0, H * 0.5), (0, 0, H * 0.5), ortho=max(W, H) * 1.5)
    render_set(scn, os.path.join(qa, 'rear.png'), (-L * 2.2, 0, H * 0.5), (0, 0, H * 0.5), ortho=max(W, H) * 1.5)
    for o in wheel_objs:
        o.rotation_mode = 'XYZ'; o.rotation_euler = (0, math.radians(75 + 20 * wheel_objs.index(o)), 0)
        if o.name in ('Tyre_FL', 'Tyre_FR', 'Tyre_F'): o.rotation_euler = (0, math.radians(75), math.radians(steer_deg))
    # Euler XYZ: Y spin then Z steer would turn about the world Z last, which is what a steer is: use ZYX order for the fronts
    for o in wheel_objs:
        if o.name in ('Tyre_FL', 'Tyre_FR', 'Tyre_F'):
            o.rotation_mode = 'ZYX'; o.rotation_euler = (0, math.radians(75), math.radians(steer_deg))
    bpy.context.view_layer.update()
    render_set(scn, os.path.join(qa, 'steer_spin34.png'), (L * 1.0, -L * 0.95, H * 1.1), mid)
    render_set(scn, os.path.join(qa, 'steer_spin_top.png'), (0, 0, L * 2.2), (0, 0, 0), ortho=L * 1.3)
    for o in wheel_objs: o.rotation_euler = (0, 0, 0)
    for o in wheel_objs: o.hide_render = True
    render_set(scn, os.path.join(qa, 'body_only.png'), (0, -L * 2.2, H * 0.5), mid, ortho=L * 1.35)
    for o in wheel_objs: o.hide_render = False
    first = next((o for o in wheel_objs if o.name in ('Tyre_FL', 'Tyre_F')), wheel_objs[0])      # one wheel alone, close: the decimation shows here first
    for o in bpy.context.scene.objects: o.hide_render = o is not first
    hub = first.location
    render_set(scn, os.path.join(qa, 'wheel.png'), (hub.x, hub.y - 2.0, hub.z), tuple(hub), ortho=first.dimensions.z * 1.4)
    for o in bpy.context.scene.objects: o.hide_render = '__Lv' in o.name
    for lv in ('__Lv1', '__Lv2'):
        if not any(lv in o.name for o in bpy.context.scene.objects): continue
        for o in bpy.context.scene.objects: o.hide_render = lv not in o.name
        render_set(scn, os.path.join(qa, 'lod%s.png' % lv[-1]), (L * 1.0, -L * 0.95, H * 1.1), mid)


def survey(name):
    """What the ORIGINAL source holds (nothing prepared): mesh objects, wheel-named parts and materials, hub / pivot empties, armatures, animation clips and what they move.
    Printed as one SURVEY line (json) per car."""
    entry = CARS[name]
    path, folder = find_model(entry)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    import_model(path, entry)
    bpy.context.view_layer.update()
    objs = list(bpy.context.scene.objects)
    chain = {}
    for o in objs:
        names, p = [], o
        while p is not None: names.append(p.name); p = p.parent
        chain[o.name] = ' / '.join(reversed(names))
    meshes = [o for o in objs if o.type == 'MESH']
    wheel_meshes = [o.name for o in meshes if is_wheel(chain[o.name])]
    wheel_mats = sorted({m.name for o in meshes for m in o.data.materials if m and is_wheel(m.name)})
    hubs = [o.name for o in objs if o.type == 'EMPTY' and re.search(r'(pivot|hub|dummy)', o.name.lower()) and re.search(r'(wheel|tyre|tire|roda|rim)', o.name.lower())]
    acts = []
    for a in bpy.data.actions:                              # Blender 5: layered actions, curves live in the channel bags of the strips
        fcs = [fc for layer in a.layers for strip in layer.strips for cb in strip.channelbags for fc in cb.fcurves]
        acts.append(dict(name=a.name, frames=[int(a.frame_range[0]), int(a.frame_range[1])], curves=len(fcs), channels=sorted({fc.data_path.split('.')[-1] for fc in fcs}), objects=len(a.slots), object_names=[s.name_display for s in a.slots][:10]))
    tris_total = sum(sum(len(p.vertices) - 2 for p in o.data.polygons) for o in meshes)
    info = dict(name=name, source=entry['src'], objects=len(objs), meshes=len(meshes), tris=tris_total, wheel_named_meshes=len(wheel_meshes), wheel_mesh_examples=wheel_meshes[:12],
                wheel_materials=wheel_mats[:8], hub_empties=hubs[:8], armatures=sum(1 for o in objs if o.type == 'ARMATURE'), animation_clips=acts)
    print('SURVEY', json.dumps(info))


# ------------------------------------------------------------------------------------------------ main per car
def rig(name):
    entry = CARS[name]
    global WELD
    WELD = not entry.get('noweld')
    t0 = time.time()
    rec = dict(name=name, source=entry['src'], notes=[])
    path, folder = find_model(entry)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    import_model(path, entry)
    rec['textures_relinked'], miss = relink_textures([folder] + ([os.path.join(SRC_ROOT, entry['texdir'])] if entry.get('texdir') else []))   # texdir: a pack whose textures sit beside the model folder, not in it
    if miss: rec['notes'].append('missing textures: ' + ', '.join(miss[:6]))
    objs = collect(entry, rec)
    if entry.get('outliers'): drop_outliers(objs, rec)
    objs = cull_hidden(objs, rec)
    log(name, 'meshes', len(objs), 'hint', rec['hint'], 'removed', len(rec['removed_parts']))
    car = join_all(objs)
    scale = orient(car, entry, rec)
    glass_from_alpha(car, rec)
    me = car.data
    ws, caps = detect_wheels(me, entry, rec)
    log(name, 'wheels found', len(ws), [(round(w['x'], 3), round(w['y'], 3), round(w['z'], 3), round(w['R'], 3), round(w['w'], 3)) for w in ws], 'caps', len(caps))
    if STAGE == 'detect': return rec
    if caps:
        kill = np.concatenate(caps)
        bm = bmesh.new(); bm.from_mesh(me); bm.faces.ensure_lookup_table()
        bmesh.ops.delete(bm, geom=[bm.faces[int(i)] for i in kill], context='FACES'); bm.to_mesh(me); bm.free(); me.update()
        rec['notes'].append('%d hub-cap faces removed (maker marks)' % len(kill))
    strip_wordmarks(car, rec); cut_marks(car, entry, rec)
    if len(ws) != entry['wheels']: raise RuntimeError('expected %d wheels, found %d' % (entry['wheels'], len(ws)))
    ws = name_wheels(ws, entry['wheels']); snap_axles(ws)
    # ground at the lowest wheel point, origin at mid-wheelbase / axle midline
    ground = min(w['z'] - w['R'] for w in ws)
    xs = [w['x'] for w in ws]; mx = (max(xs) + min(xs)) / 2
    ys = [w['y'] for w in ws]; my = (max(ys) + min(ys)) / 2
    shift = Vector((-mx, -my, -ground))
    me.transform(Matrix.Translation(shift)); me.update()
    for w in ws: w['x'] += shift.x; w['y'] += shift.y; w['z'] += shift.z
    for w in ws:                                    # every wheel stands on the ground: hub height = its radius (a model can carry one axle a few cm high)
        dz = w['R'] - w['z']
        w['dz'] = dz if abs(dz) < 0.06 else 0.0
        if abs(dz) > 0.004: rec['notes'].append('%s hub moved %.1f mm to touch the ground' % (w['mesh'], dz * 1000))
    wheel_objs = cut_wheels(car, ws, rec)
    if entry.get('round_tyres'):                    # a squashed or octagonal scanned tyre: a circle of the fitted radius on the hub
        for w, o in zip(ws, wheel_objs): make_round(o, 0.0, 0.0, w['R'])        # the wheel parts are built around their own origin (emit puts it on the hub)
        rec['notes'].append('tyres made round (radius %s m)' % [round(w['R'], 4) for w in ws])
    for w in ws: w['z'] += w['dz']
    # interior split, body parts
    int_mask = face_attr(car.data, 'hts_int')
    body = car
    inter = split_faces(body, 'hts_int', 1, 'Body_int') if int_mask.any() and (~int_mask).any() else None
    body.name = 'Body_ext'; body.data.name = 'Body_ext'
    src_tris = tris(body)
    if entry.get('subsurf'):                    # a faceted scan: one Catmull-Clark level rounds it (the low-poly facets become surfaces); the LODs are decided on the source count
        for ob in bpy.context.scene.objects: ob.select_set(ob is body)
        bpy.context.view_layer.objects.active = body
        md = body.modifiers.new('subsurf', 'SUBSURF'); md.levels = entry['subsurf']; md.subdivision_type = 'CATMULL_CLARK'
        bpy.ops.object.modifier_apply(modifier=md.name)
        rec['notes'].append('Catmull-Clark level %d: %d -> %d triangles' % (entry['subsurf'], src_tris, tris(body)))
        for o in wheel_objs:                    # the scanned tyres are octagons: two levels
            for ob in bpy.context.scene.objects: ob.select_set(ob is o)
            bpy.context.view_layer.objects.active = o
            md = o.modifiers.new('subsurf', 'SUBSURF'); md.levels = entry['subsurf'] + 1; md.subdivision_type = 'CATMULL_CLARK'
            bpy.ops.object.modifier_apply(modifier=md.name)
    if inter:                                   # the interior only shows through the glass: one dark material instead of its dozens (draw calls)
        im = bpy.data.materials.new('Interior'); im.use_nodes = True
        im.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value = (0.05, 0.05, 0.055, 1)
        inter.data.materials.clear(); inter.data.materials.append(im)
        inter.data.polygons.foreach_set('material_index', np.zeros(len(inter.data.polygons), np.int32))
    # LODs (interior only in LOD0)
    for o in wheel_objs + [body] + ([inter] if inter else []):
        for att in ('hts_whl', 'hts_int'):
            if att in o.data.attributes: o.data.attributes.remove(o.data.attributes[att])
    lod = {}
    ext0 = decimated(body, LOD0_EXT, 'Body_ext_L0'); int0 = decimated(inter, LOD0_INT, 'Body_int_L0') if inter else None
    parts0 = [ext0] + ([int0] if int0 else [])
    for o in parts0: o.select_set(True)
    for o in bpy.context.scene.objects: o.select_set(o in parts0)
    bpy.context.view_layer.objects.active = ext0
    bpy.ops.object.join()
    b0 = bpy.context.view_layer.objects.active; b0.name = 'Body'; b0.data.name = 'Body'
    # LOD1 / LOD2 only from clean low-poly sources: the collapse shreds open, layered shells (Kia configurator models, scanned doors); those get the LOD0 pair only
    lods = src_tris <= LOD_SRC_MAX
    rec['lods'] = lods
    if not lods: rec['notes'].append('no LOD1 / LOD2: exterior source has %d triangles (collapse shreds layered shells); engine LODs or a remesh LOD later' % tris(body))
    allobjs = [b0]
    if lods:
        b1 = lod_body(body, EXT_LOD[1], 0.06, 14, 'Body__Lv1'); b2 = lod_body(body, EXT_LOD[2], 0.25, 6, 'Body__Lv2'); allobjs += [b1, b2]
    for o in [body] + ([inter] if inter else []): bpy.data.objects.remove(o, do_unlink=True)
    for w, o in zip(ws, wheel_objs):
        o.name = w['mesh']; o.data.name = w['mesh']
        d0 = decimated(o, WHEEL_LOD[0], w['mesh'] + '__tmp')
        w['tris'] = [tris(d0)]
        if lods:
            l1 = decimated(o, WHEEL_LOD[1], w['mesh'] + '__Lv1'); l2 = decimated(o, WHEEL_LOD[2], w['mesh'] + '__Lv2')
            w['tris'] += [tris(l1), tris(l2)]; allobjs += [l1, l2]
        o.data = d0.data; o.data.name = w['mesh']; bpy.data.objects.remove(d0, do_unlink=True)
        allobjs.append(o)
    return emit(name, rec, t0, allobjs, b0, ws, wheel_objs)


def lamps_and_sockets(allobjs, b0):
    """Sockets from the lamp materials of the LOD0 body (original names, before the M_ renaming), then every Body object gets its lamp faces in the shared 'Lamps' material and loses the Socket_ marker faces
    (a builder marks a point a socket cannot be found from, e.g. the exhaust, with a tiny box in a material named Socket_<Name>). -> (sockets in Blender metres, names that are estimates)."""
    import vsockets
    me = b0.data
    mats = [m.name if m else '' for m in me.materials]
    mi = np.array([p.material_index for p in me.polygons]); cen = centres(me)
    by_kind = {}
    for k in ('head', 'tail', 'amber', 'clear'):
        idx = [i for i, n in enumerate(mats) if vsockets.lamp_kind(n) == k]
        by_kind[k] = cen[np.isin(mi, idx)] if idx else None
    marker = {n[7:]: cen[mi == i].mean(0) for i, n in enumerate(mats) if n.startswith('Socket_') and (mi == i).any()}
    v = verts(me); lo, hi = v.min(0), v.max(0)
    half_w = float(np.percentile(np.abs(v[:, 1]), 90))
    sockets, estimated = vsockets.compute(by_kind, marker, lo, hi, half_w)
    for o in allobjs:
        if not o.name.startswith('Body'): continue
        vsockets.merge_lamps(o)
        bm = bmesh.new(); bm.from_mesh(o.data)
        drop = [i for i, m in enumerate(o.data.materials) if m and m.name.startswith('Socket_')]
        if drop:
            bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.material_index in drop], context='FACES')
            bm.to_mesh(o.data)
        bm.free(); o.data.update()
    return sockets, estimated


def emit(name, rec, t0, allobjs, b0, ws, wheel_objs):
    """Common end of rig() and adopt(): wheel pivots at the hubs, materials, textures, rig report, blend, FBX, QA renders. allobjs = Body, Body__Lv1/2, Tyre_xx (+ __Lv1/2);
    ws = per wheel dict(mesh, x, y, z, R, w, tris) (Blender axes); wheel_objs = the LOD0 tyre objects in the order of ws."""
    for o in allobjs:
        o.data.transform(Matrix.Identity(4)); o.rotation_mode = 'XYZ'
    for o in allobjs:
        if o.name.startswith('Tyre_') and '__Lv' not in o.name:
            hub = next(w for w in ws if w['mesh'] == o.name); o.location = Vector((hub['x'], hub['y'], hub['z']))
        elif o.name.startswith('Tyre_'):
            hub = next(w for w in ws if w['mesh'] == o.name.split('__')[0]); o.location = Vector((hub['x'], hub['y'], hub['z']))
    for o in allobjs: o.data.update()
    bpy.context.view_layer.update()
    sockets, estimated = lamps_and_sockets(allobjs, b0)
    for o in allobjs:                                   # the joined mesh carries every slot of the source: keep the used ones
        for ob in bpy.context.scene.objects: ob.select_set(False)
        o.select_set(True); bpy.context.view_layer.objects.active = o
        bpy.ops.object.material_slot_remove_unused()
    mat_fix(allobjs, rec)
    adir = os.path.join(OUT_ROOT, name)
    if os.path.isdir(adir): shutil.rmtree(adir)
    os.makedirs(adir)
    import vsockets
    json.dump(vsockets.to_engine_cm(sockets), open(os.path.join(adir, name + '_sockets.json'), 'w'), indent=1)
    rec['sockets'] = {k: [round(c, 3) for c in p] for k, p in sockets.items()}; rec['sockets_estimated'] = estimated
    rec['textures'], rec['materials'] = save_textures(allobjs, name, adir, rec['notes'])
    # size, rig report (vehicle space of the game: X forward, Y right, Z up -> Blender y is negated)
    v = np.vstack([verts(b0.data)] + [verts(o.data) + np.array(o.location) for o in wheel_objs])
    size = v.max(0) - v.min(0)
    rec['size_m'] = [round(float(size[0]), 3), round(float(size[1]), 3), round(float(size[2]), 3)]
    rec['tris'] = dict(Body=[tris(o) for o in allobjs if o.name.startswith('Body')], total_lod0=tris(b0) + sum(w['tris'][0] for w in ws))
    rec['art_yaw'] = 0.0
    rec['wheels'] = []
    for w, o in zip(ws, wheel_objs):
        ro, spread = runout(o)
        rec['wheels'].append(dict(mesh=w['mesh'], hub=[round(w['x'], 4), round(-w['y'], 4), round(w['z'], 4)], radius=round(w['R'], 4), width=round(w['w'], 3),
                                  runout_mm=ro, ring_spread_mm=spread, tris=w['tris']))
    rec['ground_check_mm'] = round(min(w['z'] - w['R'] for w in ws) * 1000, 1)
    bad = [w['mesh'] for w in ws if abs(w['z'] - w['R']) > 0.002]                  # self-check: every wheel stands on the ground (hub height = radius)
    if bad: raise RuntimeError('wheels not on the ground (hub != radius): %s' % bad)
    rec['seconds'] = round(time.time() - t0, 1)
    json.dump(rec, open(os.path.join(adir, name + '_rig.json'), 'w'), indent=1)
    if STAGE == 'rig':
        bpy.ops.wm.save_as_mainfile(filepath=os.path.join(adir, name + '.blend'))
        for o in bpy.context.scene.objects: o.select_set(o in allobjs)
        bpy.context.view_layer.objects.active = b0
        bpy.ops.export_scene.fbx(filepath=os.path.join(adir, name + '.fbx'), use_selection=True, object_types={'MESH'}, apply_scale_options='FBX_SCALE_ALL',
                                 axis_forward='-Y', axis_up='Z', mesh_smooth_type='FACE', path_mode='RELATIVE', embed_textures=False, bake_space_transform=False)
        qa_renders(name, adir, [b0], [o for o in allobjs if o.name.startswith('Tyre_') and '__Lv' not in o.name], (size[0], size[1], size[2]))
    log(name, 'done', rec['seconds'], 's', 'size', rec['size_m'], 'tris', rec['tris'], 'wheels', [(w['mesh'], w['hub'], w['radius'], w['runout_mm']) for w in rec['wheels']])
    return rec


LOD_RE = re.compile(r'__Lv(\d)$')


def apply_texmap(entry, rec):
    """Give every material of a pre-rigged FBX its texture (or flat colour) from entry['texmap']; glass-named materials get a dark glass colour."""
    tm = sorted(entry.get('texmap', ()), key=lambda t: -len(t[0]))
    base = os.path.normpath(os.path.join(SRC_ROOT, SRC_UNITY))
    for m in list(bpy.data.materials):
        if not m.users: continue
        hitm = next((t for t in tm if t[0].lower() in m.name.lower()), None)
        glass = hit(GLASS_RE, m.name)
        m.use_nodes = True
        nt = m.node_tree; nt.nodes.clear()
        b = nt.nodes.new('ShaderNodeBsdfPrincipled'); out = nt.nodes.new('ShaderNodeOutputMaterial'); nt.links.new(b.outputs['BSDF'], out.inputs['Surface'])
        b.inputs['Roughness'].default_value = 0.7
        if glass:
            b.inputs['Base Color'].default_value = (0.05, 0.07, 0.08, 1); b.inputs['Roughness'].default_value = 0.1; continue
        if hitm is None:
            rec['notes'].append('material %s has no texture mapping: flat grey' % m.name); b.inputs['Base Color'].default_value = (0.4, 0.4, 0.4, 1); continue
        if isinstance(hitm[1], tuple): b.inputs['Base Color'].default_value = (*hitm[1], 1); m.diffuse_color = (*hitm[1], 1); continue
        p = os.path.join(base, hitm[1])
        if not os.path.exists(p): rec['notes'].append('texture %s missing' % hitm[1]); continue
        t = nt.nodes.new('ShaderNodeTexImage'); t.image = bpy.data.images.load(p)
        nt.links.new(t.outputs['Color'], b.inputs['Base Color'])


def make_round(o, hub_x, hub_z, R):
    """The tyre mesh o (Blender axes, axle along Y) scaled in x and z about its own bounding box so that it is a circle of radius R centred on the hub (hub_x, hub_z)."""
    v = verts(o.data); lo, hi = v.min(0), v.max(0)
    cx, cz = (lo[0] + hi[0]) / 2, (lo[2] + hi[2]) / 2
    v[:, 0] = hub_x + (v[:, 0] - cx) * R / ((hi[0] - lo[0]) / 2)
    v[:, 2] = hub_z + (v[:, 2] - cz) * R / ((hi[2] - lo[2]) / 2)
    o.data.vertices.foreach_set('co', v.ravel()); o.data.update()


def adopt(name):
    """Normalise a pre-rigged FBX (Body / Body__Lv1/2 / Tyre_xx(__Lv1/2) objects, Unity export frame): world transforms baked, nose -> +X, real length, wheels re-found by the
    circle fit of their own tyre ring (hub = centre, radius, width) and renamed by where they are (left = +Y), ground z 0 with the hub at its radius, origin at mid-wheelbase on the
    axle midline, body onto the axle midline (centre_body), brand-named parts and thin marks removed, glass found by texture alpha, textures capped, LODs kept as delivered."""
    entry = CARS[name]
    t0 = time.time()
    rec = dict(name=name, source=entry['src'], notes=['adopted from a pre-rigged FBX (Unity export), re-measured here'])
    path = os.path.normpath(os.path.join(SRC_ROOT, entry['src']))
    bpy.ops.wm.read_factory_settings(use_empty=True)
    import_model(path, entry)
    apply_texmap(entry, rec)
    bpy.context.view_layer.update()
    for o in list(bpy.context.scene.objects):
        if o.type != 'MESH': bpy.data.objects.remove(o, do_unlink=True); continue
        m = o.matrix_world.copy(); o.animation_data_clear(); o.parent = None
        o.data.transform(m); o.matrix_world = Matrix.Identity(4)
        if m.determinant() < 0: o.data.flip_normals()
    parts = {}                                                      # (base name, lod) -> object
    for o in list(bpy.context.scene.objects):
        lm = LOD_RE.search(o.name); lod = int(lm.group(1)) if lm else 0
        base = LOD_RE.sub('', o.name)
        if base.lower() in entry.get('dropexact', ()) or hit(BRAND_RE, base):
            rec['notes'].append('part %s removed' % o.name); bpy.data.objects.remove(o, do_unlink=True); continue
        if not base.startswith('Tyre_'): base = 'Body'
        o['hts_base'] = base; o['hts_lod'] = lod
        if (base, lod) in parts:                                    # a second body piece of the same LOD: joined below
            parts[(base, lod)].append(o)
        else: parts[(base, lod)] = [o]
    for key, lst in parts.items():
        if len(lst) > 1:
            for ob in bpy.context.scene.objects: ob.select_set(False)
            for ob in lst: ob.select_set(True)
            bpy.context.view_layer.objects.active = lst[0]
            bpy.ops.object.join()
        parts[key] = bpy.context.view_layer.objects.active if len(lst) > 1 else lst[0]
        parts[key].name = '%s__Lv%d' % key if key[1] else key[0]
    bpy.context.view_layer.update()
    # orientation and length: all LODs get the same turn and scale (taken from the LOD0 set)
    lod0 = [o for (b, l), o in parts.items() if l == 0]
    v0 = np.vstack([verts(o.data) for o in lod0])
    rot = {'+X': 0, '-X': 180, '+Y': -90, '-Y': 90}[entry['nose']]
    R = Matrix.Rotation(math.radians(rot), 4, 'Z')
    ex = abs(v0.max(0) - v0.min(0))
    along = ex[1] if abs(rot) == 90 else ex[0]                      # the extent that ends up on X
    f = entry['length'] / along
    for o in parts.values(): o.data.transform(Matrix.Scale(f, 4) @ R)
    rec['nose_import'] = entry['nose']; rec['scale'] = round(f, 5)
    # wheels from LOD0 tyres
    ws = []
    for (b, l), o in parts.items():
        if l or not b.startswith('Tyre_'): continue
        v = verts(o.data); lo, hi = v.min(0), v.max(0)
        cx, cz = (lo[0] + hi[0]) / 2, (lo[2] + hi[2]) / 2
        rr = np.hypot(v[:, 0] - cx, v[:, 2] - cz); ring = v[rr > 0.93 * rr.max()]
        a, bz, Rr = circle_fit(ring[:, 0], ring[:, 2])
        if entry.get('bbox_fit'): a, bz, Rr = cx, cz, (hi[2] - lo[2]) / 2          # a roller drum fused with its yoke: no clean tyre ring; the drum fills the bounding box of the part (checked in the side render)
        if hi[1] - lo[1] > 1.2 * (hi[2] - lo[2]): rec['notes'].append('WARNING %s axle is not along Y: check the nose option' % b)
        ws.append(dict(old=b, x=float(a), y=float((lo[1] + hi[1]) / 2), z=float(bz), R=float(Rr), w=float(hi[1] - lo[1])))
    if len(ws) != entry['wheels']: raise RuntimeError('expected %d wheels, found %d' % (entry['wheels'], len(ws)))
    ws = name_wheels(ws, entry['wheels'])
    if entry.get('round_tyres'):                                    # a Unity tyre that is squashed (the ambulance: 83 x 77 cm): every LOD made round at the fitted radius, centred on the hub
        for w in ws:
            for lod in range(3):
                o = parts.get((w['old'], lod))
                if o is None: continue
                make_round(o, w['x'], w['z'], w['R'])
        rec['notes'].append('tyres made round (radius %s m)' % [round(w['R'], 4) for w in ws])
    # the Unity rigs sit up to a degree off the axes: the line through each left / right pair of hubs must run along Y
    phis = []
    for a, b in (('FL', 'FR'), ('ML', 'MR'), ('RL', 'RR')):
        l = next((w for w in ws if w['mesh'] == 'Tyre_' + a), None); r = next((w for w in ws if w['mesh'] == 'Tyre_' + b), None)
        if l and r: phis.append(math.atan2(l['x'] - r['x'], l['y'] - r['y']))
    phi = sum(phis) / len(phis) if phis else 0.0
    rec['yaw_found_deg'] = round(math.degrees(phi), 3)
    if abs(phi) > math.radians(0.15):
        Rz = Matrix.Rotation(phi, 4, 'Z')
        for o in parts.values(): o.data.transform(Rz)
        for w in ws:
            p = Rz @ Vector((w['x'], w['y'], 0)); w['x'], w['y'] = p.x, p.y
        rec['notes'].append('whole vehicle turned %.2f deg about Z so every axle runs along Y' % math.degrees(phi))
    snap_axles(ws)
    ext0 = np.vstack([verts(o.data) for (b, l), o in parts.items() if l == 0])           # the length was measured before the turn: once more, on the aligned vehicle
    f2 = entry['length'] / float(np.ptp(ext0[:, 0]))
    if abs(f2 - 1) > 0.0005:
        for o in parts.values(): o.data.transform(Matrix.Scale(f2, 4))
        for w in ws:
            for k in ('x', 'y', 'z', 'R', 'w'): w[k] *= f2
        rec['scale'] = round(rec['scale'] * f2, 5)
    body = parts[('Body', 0)]
    bxy = verts(body.data)[::5, :2]
    best = min(((float(np.ptp(bxy[:, 0] * math.cos(a) - bxy[:, 1] * math.sin(a)) * np.ptp(bxy[:, 0] * math.sin(a) + bxy[:, 1] * math.cos(a))), a)
                for a in np.radians(np.arange(-3, 3.001, 0.05))))
    rec['body_yaw_after_deg'] = round(math.degrees(best[1]), 2)
    bodies = [o for (b, l), o in parts.items() if b == 'Body']
    ground = min(w['z'] - w['R'] for w in ws)
    xs = [w['x'] for w in ws]; mx = (max(xs) + min(xs)) / 2
    ys = [w['y'] for w in ws]; my = (max(ys) + min(ys)) / 2
    shift = Vector((-mx, -my, -ground))
    for o in parts.values(): o.data.transform(Matrix.Translation(shift))
    for w in ws: w['x'] += shift.x; w['y'] += shift.y; w['z'] += shift.z
    bv = verts(body.data); off = float((np.percentile(bv[:, 1], 1) + np.percentile(bv[:, 1], 99)) / 2)
    rec['body_offset_y_m'] = round(off, 3)
    if entry.get('centre_body') and abs(off) > 0.03:
        for o in bodies: o.data.transform(Matrix.Translation((0, -off, 0)))
        rec['notes'].append('body moved %.0f mm sideways onto the axle midline (it sat beside the wheels in the Unity rig)' % (-off * 1000))
    for w in ws:
        dz = w['R'] - w['z']
        w['dz'] = dz if abs(dz) < 0.06 else 0.0
        if abs(dz) > 0.004: rec['notes'].append('%s hub moved %.1f mm to touch the ground' % (w['mesh'], dz * 1000))
    for o in bodies: strip_wordmarks(o, rec)
    allobjs, wheel_objs = [body], []
    for k, o in enumerate(parts.values()):                           # the old names are taken by other wheels (Unity's FL may be our RR): out of the way first
        if o.name.startswith('Tyre_'): o.name = '_old_%d' % k
    for lod in (1, 2):
        if ('Body', lod) in parts: allobjs.append(parts[('Body', lod)])
    rec['lods'] = len(allobjs) == 3
    for w in ws:
        w['tris'] = []
        for lod in range(3):
            o = parts.get((w['old'], lod))
            if o is None: continue
            o.data.transform(Matrix.Translation(-Vector((w['x'], w['y'], w['z']))))
            o.name = w['mesh'] + ('__Lv%d' % lod if lod else ''); o.data.name = o.name
            o.location = Vector((w['x'], w['y'], w['z'] + w['dz']))
            w['tris'].append(tris(o)); allobjs.append(o)
            if lod == 0: wheel_objs.append(o)
        w['z'] += w['dz']
    for o in bodies: o.data.name = o.name
    for o in bodies: glass_from_alpha(o, rec)
    for o in allobjs:
        for ob in bpy.context.scene.objects: ob.select_set(False)
        o.select_set(True); bpy.context.view_layer.objects.active = o
        bpy.ops.object.material_slot_remove_unused()
    bpy.context.view_layer.update()
    log(name, 'adopted: wheels', [(w['mesh'], round(w['x'], 3), round(w['y'], 3), round(w['z'], 3), round(w['R'], 3)) for w in ws], 'body offset', rec['body_offset_y_m'])
    if STAGE == 'detect': return rec
    return emit(name, rec, t0, allobjs, body, ws, wheel_objs)


def modelled(name):
    """A vehicle made in Blender by Tools/blender/model_indian_vehicles.py (no source model exists): body + wheels built in the rig convention, LODs by decimation, then the
    common end (emit)."""
    import importlib.util
    entry = CARS[name]; t0 = time.time()
    rec = dict(name=name, source='modelled in Blender (Tools/blender/model_indian_vehicles.py)', notes=['modelled from boxes and profiles to the real class size; no maker name, no plate text'])
    bpy.ops.wm.read_factory_settings(use_empty=True)
    spec = importlib.util.spec_from_file_location('model_indian_vehicles', os.path.join(os.path.dirname(os.path.abspath(__file__)), 'model_indian_vehicles.py'))
    mod = importlib.util.module_from_spec(spec); spec.loader.exec_module(mod)
    os.makedirs(os.path.join(TMP_ROOT, 'tmp'), exist_ok=True)
    built = mod.build(name, os.path.join(TMP_ROOT, 'tmp'))
    body, ws = built['body'], built['wheels']
    body.name = 'Body'; body.data.name = 'Body'
    allobjs = [body]
    n0 = tris(body)
    for k, tgt in ((1, min(EXT_LOD[1], int(n0 * 0.4))), (2, min(EXT_LOD[2], int(n0 * 0.12)))): allobjs.append(decimated(body, max(tgt, 200), 'Body__Lv%d' % k))
    rec['lods'] = True
    wheel_objs = []
    for w in ws:
        o = w['obj']; o.name = w['mesh']; o.data.name = w['mesh']
        w['tris'] = [tris(o)]
        for k, tgt in ((1, WHEEL_LOD[1]), (2, WHEEL_LOD[2])):
            l = decimated(o, min(tgt, int(w['tris'][0] * 0.5)), '%s__Lv%d' % (w['mesh'], k)); w['tris'].append(tris(l)); allobjs.append(l)
        allobjs.append(o); wheel_objs.append(o)
    v = np.vstack([verts(body.data)] + [verts(o.data) + np.array([w['x'], w['y'], w['z']]) for o, w in zip(wheel_objs, ws)])
    length = float(np.ptp(v[:, 0]))
    f = entry['length'] / length
    if abs(f - 1) > 0.06: raise RuntimeError('modelled length %.2f != real %.2f' % (length, entry['length']))
    if abs(f - 1) > 0.0005:                                            # bumpers and lamps stick out of the box layout: the whole model is scaled to the real length (at most 6 %)
        for o in [body] + wheel_objs + [x for x in allobjs if '__Lv' in x.name]: o.data.transform(Matrix.Scale(f, 4))
        for w in ws:
            for k in ('x', 'y', 'z', 'R', 'w'): w[k] *= f
        rec['notes'].append('scaled by %.4f to the real length' % f)
    bpy.context.view_layer.update()
    log(name, 'modelled: length %.2f x width %.2f x height %.2f' % tuple(np.ptp(v, axis=0)), 'body tris', n0)
    if STAGE == 'detect': return rec
    return emit(name, rec, t0, allobjs, body, ws, wheel_objs)


def main():
    for n in NAMES:
        try: (survey if STAGE == 'survey' else modelled if CARS[n].get('model') else adopt if CARS[n].get('prerig') else rig)(n)
        except Exception as e:
            log(n, 'FAILED', e); traceback.print_exc()


main()
