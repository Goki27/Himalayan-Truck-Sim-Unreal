"""Imports the road furniture FBX (Tools/blender/make_road_furniture.py -> Data/Furniture) into
/Game/HimalayanTruckSim/Roads/Furniture and spawns the instances from place_furniture.py:
  kumaon_furniture.json          parapets + km stones, 1 km cells, culled 250-600 m
  kumaon_bridges_furniture.json  decks, rails, piers, never culled
Rerunnable: meshes are replaced, earlier instance actors in the folders are removed by the command."""
import os, time, unreal
exec(open('D:/HimalayanTruckSim_UE/HimalayanTruckSim/Tools/kumaon/ue_load_all.py').read())
GEN = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim/Data/Generated'
SRC = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim/Data/Furniture'
DST = '/Game/HimalayanTruckSim/Roads/Furniture'
t0 = time.time()
tasks = []
for f in sorted(os.listdir(SRC)):
    if not f.lower().endswith('.fbx'): continue
    t = unreal.AssetImportTask()
    t.filename = SRC + '/' + f; t.destination_path = DST; t.replace_existing = True; t.automated = True; t.save = True
    ui = unreal.FbxImportUI()
    ui.import_mesh = True; ui.import_as_skeletal = False; ui.import_materials = True; ui.import_textures = False
    ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    sd = ui.static_mesh_import_data
    sd.combine_meshes = True; sd.auto_generate_collision = True; sd.build_nanite = False
    sd.import_uniform_scale = 1.0
    t.options = ui
    tasks.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
for t in tasks:
    for p in t.imported_object_paths:
        m = unreal.load_asset(p)
        if isinstance(m, unreal.StaticMesh):
            b = m.get_bounding_box(); s = b.max - b.min
            print('%-28s %.0f x %.0f x %.0f cm' % (m.get_name(), s.x, s.y, s.z))
print('imported %d files in %.0f s' % (len(tasks), time.time() - t0))
lib = unreal.HtsMapBuildLibrary
n1 = lib.spawn_instanced_from_json(GEN + '/kumaon_furniture.json', DST, 'Roads/Furniture', 1000.0, 250.0, 600.0)
n2 = lib.spawn_instanced_from_json(GEN + '/kumaon_bridges_furniture.json', DST, 'Roads/Bridges', 2000.0, 0.0, 0.0)
print('instances: furniture', n1, 'bridges', n2, '%.0f s' % (time.time() - t0))
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
print('saved %.0f s' % (time.time() - t0))
