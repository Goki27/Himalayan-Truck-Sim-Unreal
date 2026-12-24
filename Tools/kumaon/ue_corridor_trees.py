"""Places the corridor's trees (plan A3) into the 1:1 corridor map from the instance files of -run=HtsWorldGen -Task=CorridorTrees, one actor per 500 m cell with one instanced
component per tree mesh (outliner folder Forest/...).
Running it again replaces the forest; with no instance files it removes it. Trees within NEAR_M of a road edge use the solid-trunk copies (Trees/Solid, outliner folder
Forest/near_...) and block the truck; the rest have no collision. Far from roads only 1 tree in 4 (beyond FULL_M) or 1 in 8 (beyond
MID_M) is placed, and none inside the toll plaza. Run ue_corridor_tree_meshes.py first.
Headless: UnrealEditor-Cmd <project> -run=pythonscript -script=<this file> -nullrhi
Settings: Data/Generated/ue_corridor_trees_args.json {"verify_only": false}."""
import glob, json, os, re, sys, unreal

ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()).rstrip('/')      # the project that runs this, never a fixed path: a copy must not delete the real one's trees
MAP = '/Game/HimalayanTruckSim/Maps/Corridor/AlmoraRanikhet'
MESHES = '/Game/HimalayanTruckSim/Vegetation/Trees'
FILES = ROOT + '/Data/Generated/almora_ranikhet/forest/forest_*_*.json'
sys.path.insert(0, ROOT + '/Tools/kumaon')
import corridor_tree_split
NEAR_M = 12.0                                    # design value: how far off the tarmac the truck can still reach a trunk
GRAPH = ROOT + '/Data/Map/AlmoraRanikhet/graph_v2.json'
TOLL = ROOT + '/Data/Map/AlmoraRanikhet/toll_instances.json'
FULL_M, MID_M = 150.0, 600.0                     # design values (8.6 million trees stand on the square; these keep about 3.5 million)
PLAZA_M = 12.0                                   # design value: room round each piece of the toll plaza
TMP = ROOT + '/Data/Generated/almora_ranikhet/forest/split.tmp'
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
    graph = json.load(open(GRAPH, encoding='utf-8'))
    roads = corridor_tree_split.Roads(graph)
    bands = corridor_tree_split.Bands(graph, FULL_M, MID_M)
    plaza = corridor_tree_split.plaza_keep_out(json.load(open(TOLL, encoding='utf-8')), PLAZA_M)
    total = solid = 0
    for done, f in enumerate(sorted(glob.glob(FILES))):
        if done % 20 == 0:
            unreal.log('HTS_TREES file %d, %d trees so far' % (done, total))
        i, j = re.findall(r'forest_(\d+)_(\d+)\.json', f)[0]
        near, far = corridor_tree_split.split(corridor_tree_split.thin(json.load(open(f)), bands, plaza), roads, NEAR_M)
        for rows, meshes, tag in ((near, MESHES + '/Solid', 'near_'), (far, MESHES, '')):
            if not rows:
                continue
            json.dump(rows, open(TMP, 'w'))
            k = unreal.HtsMapBuildLibrary.spawn_instanced_per_cell(TMP, meshes, 'Forest/%sb_%02d_%02d' % (tag, int(i), int(j)), 500.0, 2200.0, 2800.0)
            if k != sum(len(v) for v in rows.values()):
                raise RuntimeError('only %d placed from %s' % (k, f))
            total += k
            solid += k if tag else 0
    if os.path.exists(TMP):
        os.remove(TMP)
    actors = [a for a in eas.get_all_level_actors() if str(a.get_folder_path()).startswith('Forest')]
    for a in actors:
        near = str(a.get_folder_path()).startswith('Forest/near_')
        for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
            if near:
                c.set_collision_profile_name('BlockAll')
            c.set_collision_enabled(unreal.CollisionEnabled.QUERY_AND_PHYSICS if near else unreal.CollisionEnabled.NO_COLLISION)
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    unreal.log('HTS_TREES placed %d trees (%d solid) in %d actors' % (total, solid, len(actors)))
else:
    actors = forest_actors()
    solid = [a for a in actors if str(a.get_folder_path()).startswith('Forest/near_')]
    unreal.log('HTS_TREES saved map holds %d trees (%d solid) in %d actors' % (count(actors), count(solid), len(actors)))
    for name in ('CHIR_01', 'Solid/CHIR_01', 'Solid/BL_08'):
        m = unreal.load_asset('%s/%s' % (MESHES, name))
        b = m.get_bounding_box()
        g = m.get_editor_property('body_setup').get_editor_property('agg_geom')
        shapes = sum(len(g.get_editor_property(k)) for k in ('sphyl_elems', 'box_elems', 'sphere_elems', 'convex_elems'))
        unreal.log('HTS_TREES %s height %.1f m, collision shapes %d, LODs %d, triangles %d' % (name, (b.max.z - b.min.z) / 100.0, shapes, m.get_num_lods(), m.get_num_triangles(0)))
