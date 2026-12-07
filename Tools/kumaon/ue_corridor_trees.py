"""Places the corridor's trees (plan A3) into the 1:1 corridor map from the instance files of -run=HtsWorldGen -Task=CorridorTrees, one actor per 500 m cell with one instanced
component per tree mesh (outliner folder Forest/...). Running it again replaces the forest; with no instance files it removes it. The trees have no collision yet.
Headless: UnrealEditor-Cmd <project> -run=pythonscript -script=<this file> -nullrhi
Settings: Data/Generated/ue_corridor_trees_args.json {"verify_only": false}."""
import glob, json, os, re, unreal

ROOT = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim'
MAP = '/Game/HimalayanTruckSim/Maps/Corridor/AlmoraRanikhet'
MESHES = '/Game/HimalayanTruckSim/Vegetation/Trees'
FILES = ROOT + '/Data/Generated/almora_ranikhet/forest/forest_*_*.json'
p = ROOT + '/Data/Generated/ue_corridor_trees_args.json'
args = json.load(open(p)) if os.path.exists(p) else {}

if not unreal.EditorLoadingAndSavingUtils.load_map(MAP):
    raise RuntimeError('the corridor map does not open')
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
wp = unreal.WorldPartitionBlueprintLibrary


def forest_actors():
    """The forest actors of the map, loaded (a World Partition map leaves them unloaded in a headless run)."""
    descs = wp.get_actor_descs()
    descs = descs[1] if isinstance(descs, tuple) else descs
    guids = [d.guid for d in (descs or []) if str(d.label).startswith('Cell_')]
    if guids:
        wp.load_actors(guids)
    return [a for a in eas.get_all_level_actors() if str(a.get_folder_path()).startswith('Forest')]


def count(actors):
    return sum(c.get_instance_count() for a in actors for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent))


if not args.get('verify_only'):
    # destroying a World Partition actor in a headless run leaves its file, so the old forest would stand beside the new one: note the files, let go of the map, delete them
    stale = [a.get_outermost().get_name() for a in forest_actors()]
    for name in stale:
        if not (name.startswith('/Game/__ExternalActors__/') and '/AlmoraRanikhet/' in name):
            raise RuntimeError('a forest actor outside the map external actor folder: ' + name)
    unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
    unreal.SystemLibrary.collect_garbage()
    for name in stale:
        os.remove(ROOT + '/Content' + name[len('/Game'):] + '.uasset')
    unreal.log('HTS_TREES removed %d old forest actors' % len(stale))
    if not unreal.EditorLoadingAndSavingUtils.load_map(MAP):
        raise RuntimeError('the corridor map does not open again')
    total = 0
    for f in sorted(glob.glob(FILES)):
        i, j = re.findall(r'forest_(\d+)_(\d+)\.json', f)[0]
        k = unreal.HtsMapBuildLibrary.spawn_instanced_per_cell(f, MESHES, 'Forest/b_%02d_%02d' % (int(i), int(j)), 500.0, 2200.0, 2800.0)
        if k < 0:
            raise RuntimeError('failed: ' + f)
        total += k
    actors = [a for a in eas.get_all_level_actors() if str(a.get_folder_path()).startswith('Forest')]
    for a in actors:
        for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
            c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    unreal.log('HTS_TREES placed %d trees in %d actors' % (total, len(actors)))
else:
    actors = forest_actors()
    unreal.log('HTS_TREES saved map holds %d trees in %d actors' % (count(actors), len(actors)))
    for name in ('CO_Pine_01', 'BL_08', 'CO_Deodar_01'):
        m = unreal.load_asset('%s/%s' % (MESHES, name))
        b = m.get_bounding_box()
        g = m.get_editor_property('body_setup').get_editor_property('agg_geom')
        shapes = sum(len(g.get_editor_property(k)) for k in ('sphyl_elems', 'box_elems', 'sphere_elems', 'convex_elems'))
        unreal.log('HTS_TREES %s height %.1f m, collision shapes %d, LODs %d, triangles %d' % (name, (b.max.z - b.min.z) / 100.0, shapes, m.get_num_lods(), m.get_num_triangles(0)))
