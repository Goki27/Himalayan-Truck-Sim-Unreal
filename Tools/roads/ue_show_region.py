"""Leaves the open editor in a light, useful state after a road update: unloads every World Partition actor farther than R from the
chosen spot (the whole map loaded is 30 GB and makes the editor crawl) except the terrain, which stays loaded everywhere (the far mountains and their snow), keeps the region around the spot loaded, and saves nothing.
Settings from Data/Generated/ue_show_args.json: {"cx": game m, "cy": game m, "r": game m (default 1500)}.
Usage: python Tools/kumaon/ue_run.py Tools/roads/ue_show_region.py"""
import collections, json, os, unreal

ROOT = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim'
args = dict(cx=-1700.0, cy=1100.0, r=1500.0)
p = ROOT + '/Data/Generated/ue_show_args.json'
if os.path.exists(p):
    args.update(json.load(open(p)))
CX, CY, R = args['cx'] * 100.0, args['cy'] * 100.0, args['r'] * 100.0
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
if world is None or not world.get_path_name().startswith('/Game/HimalayanTruckSim/Maps/Kumaon'):
    raise RuntimeError('Kumaon map is not open')
wp = unreal.WorldPartitionBlueprintLibrary
keep, drop = [], []
for d in wp.get_actor_descs():
    b = d.bounds
    nx = min(max(CX, b.min.x), b.max.x); ny = min(max(CY, b.min.y), b.max.y)
    terrain = d.native_class.get_name() in ('Landscape', 'LandscapeStreamingProxy')            # the whole terrain stays loaded (257 actors): the far mountains and their snow are part of the view
    (keep if terrain or (nx - CX) ** 2 + (ny - CY) ** 2 <= R * R else drop).append(d.guid)
print('actors: %d near (%.0f, %.0f) within %.1f km, %d farther away' % (len(keep), args['cx'], args['cy'], R / 100000.0, len(drop)))
if hasattr(wp, 'unload_actors'):
    wp.unload_actors(drop)
    print('unloaded', len(drop))
else:
    print('no unload_actors in this build; methods:', [m for m in dir(wp) if 'load' in m.lower()])
wp.load_actors(keep)
acts = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
c = collections.Counter(a.get_class().get_name() for a in acts)
print('now loaded: %d actors:' % len(acts), dict(c.most_common(6)))
