"""Deletes the previous road systems from the Kumaon map (RoadBuilder roads / junctions / scene, the first-version HtsRoad meshes and
the old road furniture in the outliner folder Roads/): everything the new generated cells (Roads_Generated) replace. Works through
the World Partition in chunks (load a chunk, destroy it, save, unload) so the editor never holds all of them at once.
Usage: python Tools/kumaon/ue_run.py Tools/roads/ue_delete_old_roads.py
Everything it removes was generated from data (Data/Generated, Tools/kumaon) and is in git history."""
import collections, time, unreal

OLD_CLASSES = ('RoadActor', 'JunctionActor', 'HtsRoad', 'RoadScene')
OLD_FOLDERS = ('Roads', 'RoadScene')
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
if world is None or not world.get_path_name().startswith('/Game/HimalayanTruckSim/Maps/Kumaon'):
    raise RuntimeError('Kumaon map is not open')
wp = unreal.WorldPartitionBlueprintLibrary
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
t0 = time.time()


def is_old(a):
    cn = a.get_class().get_name()
    fp = str(a.get_folder_path())
    if fp.startswith('Roads_Generated'): return False
    return cn in OLD_CLASSES or fp == 'Roads' or fp.startswith('Roads/') or fp.startswith('RoadScene')


total = 0
# 1. whatever is loaded right now
now = [a for a in eas.get_all_level_actors() if is_old(a)]
if now:
    eas.destroy_actors(now); total += len(now)
    print('deleted %d loaded old road actors' % len(now))
# 2. the ones still on disk: descriptors of the old classes (and unnamed 'Actor's in the Roads folder cannot be told apart by class: loaded above)
descs = [d for d in wp.get_actor_descs() if d.native_class and d.native_class.get_name() in OLD_CLASSES]
print('%d old road actor descriptors left on disk' % len(descs))
CH = 60
for i in range(0, len(descs), CH):
    guids = [d.guid for d in descs[i:i + CH]]
    wp.load_actors(guids)
    olds = [a for a in eas.get_all_level_actors() if is_old(a)]
    if olds:
        eas.destroy_actors(olds); total += len(olds)
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    print('  chunk %d-%d done, %d deleted so far (%.0f s)' % (i, i + len(guids), total, time.time() - t0), flush=True)
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
left = collections.Counter(d.native_class.get_name() for d in wp.get_actor_descs() if d.native_class and d.native_class.get_name() in OLD_CLASSES)
print('old road actors deleted: %d; still described: %s (%.0f s)' % (total, dict(left), time.time() - t0))
