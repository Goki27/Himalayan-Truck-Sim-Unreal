"""Opens the Kumaon map if another map is open, then loads every World Partition actor of it (the map tools edit the
whole map). Every Tools/kumaon/ue_*.py map script execs this first, so no script can ever run in the wrong map."""
import collections, unreal
KUMAON = '/Game/HimalayanTruckSim/Maps/Kumaon'
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
if world is None or world.get_path_name().split('.')[0] != KUMAON:
    print('open map is', world.get_path_name() if world else None, '-> loading', KUMAON)
    unreal.EditorLoadingAndSavingUtils.load_map(KUMAON)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
if world is None or world.get_path_name().split('.')[0] != KUMAON:
    raise RuntimeError('Kumaon map is not open (got %s); refusing to edit another map' % (world.get_path_name() if world else None))
wp = unreal.WorldPartitionBlueprintLibrary
descs = wp.get_actor_descs()
guids = [d.guid for d in descs]
wp.load_actors(guids)
acts = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
c = collections.Counter(a.get_class().get_name() for a in acts)
print('map', world.get_path_name(), 'descs', len(descs), 'loaded', dict(c.most_common(6)))
