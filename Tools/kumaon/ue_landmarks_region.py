"""Puts the landmark models of a region on their terraces (the plugin carve flattened the ground there): Data/Generated/<region>/landmark_placements.json (place_landmarks.py) ->
one StaticMeshActor per landmark in the outliner folder Landmarks (emptied first, so the script can be run again). Models are the meshes already in the project:
/Game/HimalayanTruckSim/Landmarks/<model>/<model> (LM_KainchiDham, KIT_HinduTemple). The mesh sits on the ground (the terrace is the road height minus 0.45 m), faces the road (yaw), is
Nanite and has no ray tracing geometry change. Run inside the editor (Kumaon map open):
    python Tools/kumaon/ue_run.py Tools/kumaon/ue_landmarks_region.py"""
import json, os, unreal

ROOT = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim'
GEN = ROOT + '/Data/Generated'
_reg = GEN + '/ue_region.json'                         # {"region": "uttarakhand"}
if os.path.exists(_reg): GEN = GEN + '/' + json.load(open(_reg))['region']
FOLDER = 'Landmarks'
SINK_M = 0.45

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
if world is None or not world.get_path_name().startswith('/Game/HimalayanTruckSim/Maps/Kumaon'):
    raise RuntimeError('the map is not open')
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
# World Partition: the landmarks of an earlier run that lie outside the loaded region are not in the level until they are loaded; loading them first keeps the run repeatable (no duplicates)
wp = unreal.WorldPartitionBlueprintLibrary
wp.load_actors([d.guid for d in wp.get_actor_descs() if str(d.label).startswith('LM ')])
old = [a for a in eas.get_all_level_actors() if str(a.get_folder_path()).startswith(FOLDER)]
for a in old: eas.destroy_actor(a)
print('old landmark actors removed:', len(old))
places = json.load(open(GEN + '/landmark_placements.json'))
n = 0
for p in places:
    path = '/Game/HimalayanTruckSim/Landmarks/%s/%s' % (p['model'], p['model'])
    mesh = unreal.load_asset(path)
    if mesh is None:
        print('no mesh', path); continue
    loc = unreal.Vector(p['x'] * 100.0, p['y'] * 100.0, (p['z'] - SINK_M) * 100.0)
    a = unreal.EditorLevelLibrary.spawn_actor_from_object(mesh, loc, unreal.Rotator(roll=0.0, pitch=0.0, yaw=float(p['yaw'])))        # KEYWORDS: the positional order of unreal.Rotator is (roll, pitch, yaw): (0, yaw, 0) tipped all 15 temples over by their heading (found 2026-10-21)
    if a is None: continue
    a.set_actor_label('LM %s' % p['name'])
    a.set_folder_path(FOLDER)
    n += 1
print('landmarks placed: %d of %d' % (n, len(places)))
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
print('saved')
