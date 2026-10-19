"""Loads the World Partition actors of a circular region into the OPEN editor (terrain cells, roads, water, props), so the
viewport shows the land instead of roads floating in the sky. Nothing is unloaded and nothing is edited; the editor
remembers the loaded cells for its next start.
Usage: python Tools/kumaon/ue_run.py Tools/kumaon/ue_load_region.py
Region: game metres, default = the Haldwani - Nainital - Kainchi - Almora corridor (centre -1700, 1100) with a 2.5 km
radius; override with Data/Generated/ue_region_args.json {"cx": m, "cy": m, "r": m}."""
import collections, json, os, unreal

ROOT = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim'
args = dict(cx=-1700.0, cy=1100.0, r=2500.0)
p = ROOT + '/Data/Generated/ue_region_args.json'
if os.path.exists(p):
    args.update(json.load(open(p)))
CX, CY, R = args['cx'] * 100.0, args['cy'] * 100.0, args['r'] * 100.0       # cm

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
if world is None or not world.get_path_name().startswith('/Game/HimalayanTruckSim/Maps/Kumaon'):
    raise RuntimeError('Kumaon map is not open (got %s)' % (world.get_path_name() if world else None))

wp = unreal.WorldPartitionBlueprintLibrary
guids, per_class = [], collections.Counter()
for d in wp.get_actor_descs():
    b = d.bounds
    nx = min(max(CX, b.min.x), b.max.x)
    ny = min(max(CY, b.min.y), b.max.y)
    if (nx - CX) ** 2 + (ny - CY) ** 2 <= R * R:
        guids.append(d.guid)
        per_class[d.native_class.get_name() if d.native_class else 'unknown'] += 1
wp.load_actors(guids)
print('requested %d actors within %.1f km of (%.0f, %.0f) m:' % (len(guids), R / 100000.0, args['cx'], args['cy']))
for k, v in per_class.most_common(8):
    print('  %-26s %d' % (k, v))
acts = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
c = collections.Counter(a.get_class().get_name() for a in acts)
print('now loaded: %d actors; landscape proxies %d, rivers %d, lakes %d' % (
    len(acts), c.get('LandscapeStreamingProxy', 0), c.get('WaterBodyRiver', 0), c.get('WaterBodyLake', 0)))
