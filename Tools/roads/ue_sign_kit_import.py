"""Imports the region sign kit into the open editor and spawns the signs of a region (Kumaon map open):
    python Tools/kumaon/ue_run.py Tools/roads/ue_sign_kit_import.py
  1. materials  /Game/HimalayanTruckSim/Roads/Signs/Materials: M_HTS_Sign_Green / White / Yellow / Black / Metal (plain colours; the mesh slots are matched by NAME, an artist can replace a material
     and every sign follows)
  2. meshes     Data/Furniture/SignKit/*.fbx (298: frames, plates, shields, letters, arrows, Hindi words) -> /Game/HimalayanTruckSim/Roads/Signs/Kit (combined, collision off, no Nanite, no ray tracing)
  3. signs      Data/Regions/<region>/signs_instances.json ({mesh: [[x, y, z, yaw, sx, sy, sz], ...]}, game metres) -> HtsMapBuildLibrary.SpawnInstancedPerCell: ONE actor per cell
     (default 1 km) with ONE hierarchical instanced component per mesh, in the outliner folder Roads/Signs (emptied first, so the script can be run again)
Settings from Data/Generated/ue_signs_args.json: {"region": "uttarakhand", "cell_m": 1000, "cull_start_m": 500, "cull_end_m": 900, "import_meshes": true}.
Tools/roads/gen_sign_manifest.py makes the instances (docs/ROAD_SIGNS.md)."""
import glob, json, os, time, unreal

ROOT = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim'
KIT = ROOT + '/Data/Furniture/SignKit'
DST = '/Game/HimalayanTruckSim/Roads/Signs/Kit'
MATDIR = '/Game/HimalayanTruckSim/Roads/Signs/Materials'
FOLDER = 'Roads/Signs'
args = dict(region='uttarakhand', cell_m=1000.0, cull_start_m=500.0, cull_end_m=900.0, import_meshes=True)
p = ROOT + '/Data/Generated/ue_signs_args.json'
if os.path.exists(p): args.update(json.load(open(p)))

# linear base colours, metallic, roughness (the numbers of the Blender kit)
MATS = {
    'M_HTS_Sign_Green':  ((0.00, 0.145, 0.055), 0.0, 0.55),
    'M_HTS_Sign_White':  ((0.82, 0.82, 0.78), 0.0, 0.45),
    'M_HTS_Sign_Yellow': ((0.85, 0.60, 0.02), 0.0, 0.50),
    'M_HTS_Sign_Black':  ((0.02, 0.02, 0.02), 0.0, 0.60),
    'M_HTS_Sign_Metal':  ((0.42, 0.43, 0.45), 0.85, 0.42),
}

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

# ---------------------------------------------------------------------------------------------------- 2. meshes
eal.make_directory(DST)
files = sorted(glob.glob(KIT + '/*.fbx'))
if args['import_meshes']:
    tasks = []
    for fn in files:
        t = unreal.AssetImportTask()
        t.filename = fn; t.destination_path = DST; t.replace_existing = True; t.automated = True; t.save = False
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
                m.set_editor_property('support_ray_tracing', False)
                n += 1
    print('kit meshes imported: %d of %d (%.0f s)' % (n, len(files), time.time() - t0))
    # the kit folder is generated: an asset whose FBX is gone (a size that was replaced, e.g. the H165 / H230 / H325 frames and plates) is removed, so no stale mesh stays in the project
    keep = set(os.path.splitext(os.path.basename(f))[0] for f in files)
    stale = [a for a in unreal.EditorAssetLibrary.list_assets(DST, recursive=False, include_folder=False) if a.split('.')[0].split('/')[-1] not in keep]
    for a in stale: unreal.EditorAssetLibrary.delete_asset(a.split('.')[0])
    print('stale kit meshes removed:', len(stale))
    unreal.EditorAssetLibrary.save_directory(DST, only_if_is_dirty=True, recursive=True)

# ---------------------------------------------------------------------------------------------------- 3. signs
inst = ROOT + '/Data/Regions/%s/signs_instances.json' % args['region']
if not os.path.exists(inst):
    raise RuntimeError('no signs_instances.json for region ' + args['region'])
total = unreal.HtsMapBuildLibrary.spawn_instanced_per_cell(inst, DST, FOLDER, float(args['cell_m']), float(args['cull_start_m']), float(args['cull_end_m']))
print('sign instances spawned: %s (%.0f s)' % (total, time.time() - t0))
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
print('saved')
