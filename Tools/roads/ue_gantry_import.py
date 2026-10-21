"""Imports the gantry kit into the open editor and spawns the overhead gantries of a region (Kumaon map open):
    python Tools/kumaon/ue_run.py Tools/roads/ue_gantry_import.py
  1. materials  /Game/HimalayanTruckSim/Roads/Signs/Materials: M_HTS_Sign_Green / White / Yellow / Black / Metal (the same plain colours as Tools/roads/ue_sign_kit_import.py; created only if missing)
  2. meshes     Data/Furniture/GantryKit/*.fbx (leg, clamp, trusses S17 / S17p5 / S24 and, if gen_gantries.py made any, Hindi words that are not in the sign kit)
                -> /Game/HimalayanTruckSim/Roads/Signs/GantryKit (combined, collision OFF, no Nanite). The boards are made of sign kit meshes (plates, letters, arrows, Hindi words): the ones the gantries use
                must be in /Game/HimalayanTruckSim/Roads/Signs/Kit (Tools/roads/ue_sign_kit_import.py puts all 298 there); the missing ones are imported from Data/Furniture/SignKit here.
  3. gantries   Data/Regions/<region>/gantry_instances.json ({mesh: [[x, y, z, yaw, sx, sy, sz], ...]}, game metres, yaw = direction the board face points to) is split by mesh into groups
                (HtsMapBuildLibrary.SpawnInstancedPerCell takes ONE mesh folder per call and empties every earlier actor whose outliner folder STARTS WITH the folder it is given):
                    Roads/Gantries/Structure         legs, clamps, trusses        (GantryKit)    cull 1500 / 2000 m
                    Roads/Gantries/Plates            the green board plates       (sign Kit)     cull 1500 / 2000 m
                    Roads/Gantries/Lettering_Kit     letters, arrows, Hindi words (sign Kit)     cull  600 /  900 m  (a 0.4 m letter is not readable further away)
                    Roads/Gantries/Lettering_Gantry  Hindi words made for the gantries (GantryKit) cull 600 / 900 m  (empty unless gantry_hindi_words.json has words)
                ONE actor per cell (1 km) with one hierarchical instanced component per mesh in each folder. None of the folders is a prefix of another and none is under Roads/Signs, so neither the
                roadside sign import (which empties Roads/Signs) nor a second run of this script (which empties only its own four folders) touches the other.
Settings from the optional Data/Generated/ue_gantry_args.json: {"region": "uttarakhand", "cell_m": 1000, "structure_cull_start_m": 1500, "structure_cull_end_m": 2000, "plates_cull_start_m": 1500,
"plates_cull_end_m": 2000, "lettering_cull_start_m": 600, "lettering_cull_end_m": 900, "import_meshes": true}.
Tools/roads/gen_gantries.py makes the instances, Tools/roads/verify_gantry_instances.py checks them (Docs/ROAD_SIGNS_GANTRY.md, "Region gantries").
Instance z convention: a leg instance stands on the carved GROUND at the leg (the leg mesh reaches 2 m below its pivot, sz stretches it up to the truss); the truss, clamps, plates and lettering carry their own
world z (the truss pivot is on the road centre line at the height of the bottom chord). Nothing is solid in a lane: the legs stand on the verges, the lowest board edge is >= 5.5 m over the road surface.
Collision is OFF (like the sign kit); a simple box (0.6 x 0.6 m) at each leg could be added later. NOT RUN by its author (written offline while the editor was in use by another session)."""
import glob, json, os, time, unreal

ROOT = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim'
KIT_SRC = ROOT + '/Data/Furniture/SignKit'
GK_SRC = ROOT + '/Data/Furniture/GantryKit'
KIT_DST = '/Game/HimalayanTruckSim/Roads/Signs/Kit'
GK_DST = '/Game/HimalayanTruckSim/Roads/Signs/GantryKit'
MATDIR = '/Game/HimalayanTruckSim/Roads/Signs/Materials'
FOLDERS = {'structure': 'Roads/Gantries/Structure', 'plates': 'Roads/Gantries/Plates',
           'lettering_kit': 'Roads/Gantries/Lettering_Kit', 'lettering_gantry': 'Roads/Gantries/Lettering_Gantry'}
MESH_DST = {'structure': GK_DST, 'plates': KIT_DST, 'lettering_kit': KIT_DST, 'lettering_gantry': GK_DST}
args = dict(region='uttarakhand', cell_m=1000.0, structure_cull_start_m=1500.0, structure_cull_end_m=2000.0, plates_cull_start_m=1500.0, plates_cull_end_m=2000.0,
            lettering_cull_start_m=600.0, lettering_cull_end_m=900.0, import_meshes=True)
p = ROOT + '/Data/Generated/ue_gantry_args.json'
if os.path.exists(p): args.update(json.load(open(p)))
CULL = {'structure': (args['structure_cull_start_m'], args['structure_cull_end_m']), 'plates': (args['plates_cull_start_m'], args['plates_cull_end_m']),
        'lettering_kit': (args['lettering_cull_start_m'], args['lettering_cull_end_m']), 'lettering_gantry': (args['lettering_cull_start_m'], args['lettering_cull_end_m'])}

# linear base colours, metallic, roughness (the numbers of the Blender kit)
MATS = {
    'M_HTS_Sign_Green':  ((0.00, 0.145, 0.055), 0.0, 0.55),
    'M_HTS_Sign_White':  ((0.82, 0.82, 0.78), 0.0, 0.45),
    'M_HTS_Sign_Yellow': ((0.85, 0.60, 0.02), 0.0, 0.50),
    'M_HTS_Sign_Black':  ((0.02, 0.02, 0.02), 0.0, 0.60),
    'M_HTS_Sign_Metal':  ((0.42, 0.43, 0.45), 0.85, 0.42),
}

if not hasattr(unreal, 'HtsMapBuildLibrary'): raise RuntimeError('the editor module HimalayanTruckSimEditor is not loaded (build / Live Coding first)')
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
if world is None or not world.get_path_name().startswith('/Game/HimalayanTruckSim/Maps/Kumaon'):
    raise RuntimeError('the map is not open')
t0 = time.time()
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()

# ---------------------------------------------------------------------------------------------------- 1. materials
eal.make_directory(MATDIR)
mats = {}
for name, (rgb, metal, rough) in MATS.items():
    path = MATDIR + '/' + name
    if eal.does_asset_exist(path):
        mats[name] = unreal.load_asset(path)
        continue
    m = at.create_asset(name, MATDIR, unreal.Material, unreal.MaterialFactoryNew())
    mel.delete_all_material_expressions(m)
    c = mel.create_material_expression(m, unreal.MaterialExpressionConstant3Vector, -400, 0)
    c.set_editor_property('constant', unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
    mel.connect_material_property(c, '', unreal.MaterialProperty.MP_BASE_COLOR)
    mm = mel.create_material_expression(m, unreal.MaterialExpressionConstant, -400, 150); mm.set_editor_property('r', metal)
    mel.connect_material_property(mm, '', unreal.MaterialProperty.MP_METALLIC)
    rr = mel.create_material_expression(m, unreal.MaterialExpressionConstant, -400, 300); rr.set_editor_property('r', rough)
    mel.connect_material_property(rr, '', unreal.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    mats[name] = m
print('sign materials ready:', len(mats))


def import_fbx(files, dst, ray_tracing):
    """Imports the FBX files into dst (static meshes, combined, collision off, no Nanite, slots matched to the sign materials by name). Returns the number of meshes."""
    eal.make_directory(dst)
    tasks = []
    for fn in files:
        t = unreal.AssetImportTask()
        t.filename = fn; t.destination_path = dst; t.replace_existing = True; t.automated = True; t.save = False
        ui = unreal.FbxImportUI()
        ui.import_mesh = True; ui.import_as_skeletal = False; ui.import_materials = False; ui.import_textures = False
        ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
        sd = ui.static_mesh_import_data
        sd.combine_meshes = True; sd.auto_generate_collision = False; sd.build_nanite = False
        sd.import_uniform_scale = 1.0
        t.options = ui
        tasks.append(t)
    at.import_asset_tasks(tasks)
    n = 0
    for t in tasks:
        for pth in t.imported_object_paths:
            m = unreal.load_asset(pth)
            if isinstance(m, unreal.StaticMesh):
                for i, sm in enumerate(m.get_editor_property('static_materials')):
                    nm = str(sm.get_editor_property('material_slot_name'))
                    if nm in mats: m.set_material(i, mats[nm])
                m.set_editor_property('support_ray_tracing', ray_tracing)
                n += 1
    return n


# ---------------------------------------------------------------------------------------------------- 2. meshes
gk_files = sorted(glob.glob(GK_SRC + '/*.fbx'))
gk_names = set(os.path.splitext(os.path.basename(f))[0] for f in gk_files)
kit_names = set(os.path.splitext(os.path.basename(f))[0] for f in glob.glob(KIT_SRC + '/*.fbx'))
inst_path = ROOT + '/Data/Regions/%s/gantry_instances.json' % args['region']
if not os.path.exists(inst_path):
    raise RuntimeError('no gantry_instances.json for region ' + args['region'] + ' (Tools/roads/gen_gantries.py)')
inst = json.load(open(inst_path, encoding='utf-8'))
groups = {k: {} for k in FOLDERS}
for name, rows in inst.items():
    in_gk = name in gk_names
    if not in_gk and name not in kit_names: raise RuntimeError('no FBX for mesh ' + name)
    if name.startswith('SM_HTS_Gantry'):
        if not in_gk: raise RuntimeError('no gantry FBX for mesh ' + name)
        key = 'structure'
    elif name.startswith('SM_HTS_SignKit_Plate_'): key = 'plates'
    else: key = 'lettering_gantry' if in_gk else 'lettering_kit'
    groups[key][name] = rows
n_rows = sum(len(r) for r in inst.values())
print('gantry instances: %d rows in %d meshes (%s)' % (n_rows, len(inst), ', '.join('%s %d' % (k, sum(len(r) for r in g.values())) for k, g in groups.items())))

if args['import_meshes']:
    n = import_fbx(gk_files, GK_DST, True)
    print('gantry kit meshes imported: %d of %d (%.0f s)' % (n, len(gk_files), time.time() - t0))
    keep = set(os.path.splitext(os.path.basename(f))[0] for f in gk_files)
    stale = [a for a in eal.list_assets(GK_DST, recursive=False, include_folder=False) if a.split('.')[0].split('/')[-1] not in keep]
    for a in stale: eal.delete_asset(a.split('.')[0])
    print('stale gantry kit meshes removed:', len(stale))
    eal.save_directory(GK_DST, only_if_is_dirty=True, recursive=True)
    need = sorted(set(m for k in ('plates', 'lettering_kit') for m in groups[k]))
    missing = [m for m in need if not eal.does_asset_exist(KIT_DST + '/' + m)]
    if missing:
        n = import_fbx([KIT_SRC + '/' + m + '.fbx' for m in missing], KIT_DST, False)
        print('sign kit meshes that were missing and are imported now: %d of %d' % (n, len(missing)))
        eal.save_directory(KIT_DST, only_if_is_dirty=True, recursive=True)

# ---------------------------------------------------------------------------------------------------- 3. gantries
tmp = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), 'HtsGantry')
os.makedirs(tmp, exist_ok=True)
total = 0
for key, folder in FOLDERS.items():
    jp = os.path.join(tmp, '%s_gantry_%s.json' % (args['region'], key)).replace('\\', '/')
    json.dump(groups[key], open(jp, 'w'))
    cs, ce = CULL[key]
    got = unreal.HtsMapBuildLibrary.spawn_instanced_per_cell(jp, MESH_DST[key], folder, float(args['cell_m']), float(cs), float(ce))
    want = sum(len(r) for r in groups[key].values())
    print('%-17s %-34s %6s instances spawned (%d in the file)%s' % (key, folder, got, want, '' if got == want else '   <-- DIFFERENT: see the log (SpawnInstancedPerCell: no mesh ...)'))
    total += max(got, 0)
print('gantry instances spawned: %d of %d (%.0f s)' % (total, n_rows, time.time() - t0))
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
print('saved')
