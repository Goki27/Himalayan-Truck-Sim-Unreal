"""Loads every World Partition actor of the open map in the editor (the map tools edit the whole map)."""
import collections, unreal
wp = unreal.WorldPartitionBlueprintLibrary
descs = wp.get_actor_descs()
guids = [d.guid for d in descs]
wp.load_actors(guids)
acts = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
c = collections.Counter(a.get_class().get_name() for a in acts)
print('descs', len(descs), 'loaded', dict(c.most_common(6)))
