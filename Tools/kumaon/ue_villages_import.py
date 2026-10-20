"""Imports the village buildings of the producer's Indian pack and spawns the houses and shops of a region (Kumaon map open):
    python Tools/kumaon/ue_run.py Tools/kumaon/ue_villages_import.py
  1. meshes   Data/Assets/Indian/Buildings/<Name>/SM_IN_<Name>.fbx for the names in villages_report.json (per_mesh) -> /Game/HimalayanTruckSim/Indian/Village (flat folder, one asset per mesh; Nanite
     above 50,000 triangles, no collision for now); skipped when the asset is already there ("import_meshes": false in the args also skips)
  2. houses   Data/Regions/<region>/villages_instances.json (Tools/kumaon/build_villages.py) -> HtsMapBuildLibrary.SpawnInstancedPerCell: ONE actor per cell (default 500 m) with ONE hierarchical
     instanced component per mesh, outliner folder Villages (emptied first)
Settings from Data/Generated/ue_villages_args.json: {"region": "uttarakhand", "cell_m": 500, "cull_start_m": 600, "cull_end_m": 1000, "import_meshes": true, "yaw_offset": 0}."""
import json, os, time, unreal

ROOT = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim'
SRC = ROOT + '/Data/Assets/Indian'
DST = '/Game/HimalayanTruckSim/Indian/Village'
FOLDER = 'Villages'
NANITE_TRIS = 50000
args = dict(region='uttarakhand', cell_m=500.0, cull_start_m=600.0, cull_end_m=1000.0, import_meshes=True)
p = ROOT + '/Data/Generated/ue_villages_args.json'
if os.path.exists(p): args.update(json.load(open(p)))

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
if world is None or not world.get_path_name().startswith('/Game/HimalayanTruckSim/Maps/Kumaon'):
    raise RuntimeError('the map is not open')
t0 = time.time()
eal = unreal.EditorAssetLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
rep = json.load(open(ROOT + '/Data/Regions/%s/villages_report.json' % args['region']))
names = sorted(rep['per_mesh'].keys())
manifest = json.load(open(SRC + '/manifest.json'))
by_mesh = {}
for key, rec in manifest.items():
    if rec.get('fbx'): by_mesh['SM_IN_' + rec['name']] = rec
eal.make_directory(DST)
if args['import_meshes']:
    tasks = []
    for nm in names:
        if eal.does_asset_exist(DST + '/' + nm):
            continue
        rec = by_mesh.get(nm)
        if rec is None:
            print('no manifest entry for', nm); continue
        t = unreal.AssetImportTask()
        t.filename = SRC + '/' + rec['fbx']; t.destination_path = DST; t.replace_existing = True; t.automated = True; t.save = True
        ui = unreal.FbxImportUI()
        ui.import_mesh = True; ui.import_as_skeletal = False; ui.import_materials = True; ui.import_textures = True
        ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
        sd = ui.static_mesh_import_data
        sd.combine_meshes = True; sd.auto_generate_collision = False; sd.generate_lightmap_u_vs = False
        sd.build_nanite = (rec.get('tris') or 0) > NANITE_TRIS
        t.options = ui
        tasks.append(t)
    if tasks:
        at.import_asset_tasks(tasks)
    for nm in names:
        m = unreal.load_asset(DST + '/' + nm)
        if isinstance(m, unreal.StaticMesh):
            b = m.get_bounding_box(); s = (b.max - b.min) / 100.0
            m.set_editor_property('support_ray_tracing', False)
            print('%-24s %5.1f x %4.1f x %4.1f m  nanite %s' % (nm, s.x, s.y, s.z, m.get_editor_property('nanite_settings').get_editor_property('enabled')))
    eal.save_directory(DST, only_if_is_dirty=True, recursive=True)
    print('meshes ready (%.0f s)' % (time.time() - t0))

inst = ROOT + '/Data/Regions/%s/villages_instances.json' % args['region']
total = unreal.HtsMapBuildLibrary.spawn_instanced_per_cell(inst, DST, FOLDER, float(args['cell_m']), float(args['cull_start_m']), float(args['cull_end_m']))
print('building instances spawned: %s (%.0f s)' % (total, time.time() - t0))
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
print('saved')
