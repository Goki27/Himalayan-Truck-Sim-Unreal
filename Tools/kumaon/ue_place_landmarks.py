"""Imports the landmark FBX files (Data/Landmarks/<Folder>/<Folder>.fbx) as Nanite static meshes into
/Game/HimalayanTruckSim/Landmarks/<Folder>/ and places them at their real sites (Data/Generated/landmark_sites.json),
set back from the nearest road and facing it. Run inside the editor. Re-running replaces the placed actors."""
import json, math, unreal
exec(open('D:/HimalayanTruckSim_UE/HimalayanTruckSim/Tools/kumaon/ue_load_all.py').read())

ROOT = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim'
DEST = '/Game/HimalayanTruckSim/Landmarks'
sites = json.load(open(ROOT + '/Data/Generated/landmark_sites.json'))
MODEL_FOR = {'LM_KainchiDham': 'LM_KainchiDham'}            # other sites use the generic temple until their own model exists
GENERIC = 'KIT_HinduTemple'
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def import_fbx(folder):
    dest = DEST + '/' + folder
    existing = unreal.EditorAssetLibrary.list_assets(dest, recursive=False) if unreal.EditorAssetLibrary.does_directory_exist(dest) else []
    meshes = [a for a in existing if unreal.EditorAssetLibrary.find_asset_data(a).asset_class_path.asset_name == 'StaticMesh']
    if meshes: return unreal.load_asset(meshes[0])
    task = unreal.AssetImportTask()
    task.set_editor_property('filename', ROOT + '/Data/Landmarks/%s/%s.fbx' % (folder, folder))
    task.set_editor_property('destination_path', dest)
    task.set_editor_property('automated', True)
    task.set_editor_property('save', True)
    opts = unreal.FbxImportUI()
    opts.set_editor_property('import_mesh', True)
    opts.set_editor_property('import_as_skeletal', False)
    opts.set_editor_property('import_materials', True)
    opts.set_editor_property('import_textures', True)
    sm = opts.get_editor_property('static_mesh_import_data')
    sm.set_editor_property('combine_meshes', True)
    sm.set_editor_property('build_nanite', True)
    sm.set_editor_property('generate_lightmap_u_vs', False)
    sm.set_editor_property('auto_generate_collision', True)
    task.set_editor_property('options', opts)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    paths = [p for p in task.get_editor_property('imported_object_paths')]
    for p in paths:
        a = unreal.load_asset(p)
        if isinstance(a, unreal.StaticMesh):
            print('imported', folder, a.get_path_name())
            return a
    print('import failed', folder, paths)
    return None


def ground(x, y):
    hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, 120000), unreal.Vector(x, y, -1000),
        unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [], unreal.DrawDebugTrace.NONE, True).to_tuple()
    return (hit[4].z, hit[9]) if hit[0] else (None, None)


roads = [a for a in eas.get_all_level_actors() if a.get_class().get_name() == 'HtsRoad']
def nearest_road_point(x, y):
    best = (1e18, None, None)
    for r in roads:
        o = r.get_actor_location()
        if abs(o.x - x) > 300000 or abs(o.y - y) > 300000: continue
        for p in r.get_editor_property('points'):
            px, py = o.x + p.x, o.y + p.y
            d = (px - x) ** 2 + (py - y) ** 2
            if d < best[0]: best = (d, px, py)
    return best

# remove earlier placements
for a in eas.get_all_level_actors():
    if a.get_folder_path() and str(a.get_folder_path()).startswith('Landmarks'):
        eas.destroy_actor(a)

meshes = {}
placements = json.load(open(ROOT + '/Data/Generated/landmark_placements.json'))
for m in placements:
    folder = m['model']
    if folder not in meshes: meshes[folder] = import_fbx(folder)
    mesh = meshes[folder]
    if not mesh: continue
    act = eas.spawn_actor_from_object(mesh, unreal.Vector(m['x'] * 100.0, m['y'] * 100.0, m['z'] * 100.0 - 20.0), unreal.Rotator(roll=0.0, pitch=0.0, yaw=float(m['yaw'])))
    act.set_actor_label(m['name'])
    act.set_folder_path('Landmarks')
    print('placed', m['name'], 'with', folder, 'beside', m['road'], 'at z', m['z'], 'm')
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
print('saved')
