"""Spawns (or reuses) a PCG volume over a spot of the region map with PCG_HTS_Forest and generates it (the biome texture of the region decides where trees grow).
Settings from Data/Generated/ue_forest_args.json: {"cx": game m, "cy": game m, "half": km (default 1.5), "label": "PCG_Forest_Test"}.
Usage: python Tools/kumaon/ue_run.py Tools/kumaon/ue_forest_region.py"""
import json, os, time, unreal
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
if world is None or not world.get_path_name().startswith('/Game/HimalayanTruckSim/Maps/Kumaon'):
    raise RuntimeError('the map is not open')                     # (no full load: the volume works on the region that is loaded)
args = dict(cx=900.0, cy=3600.0, half=1.5, label='PCG_Forest_Test')
p = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim/Data/Generated/ue_forest_args.json'
if os.path.exists(p): args.update(json.load(open(p)))
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
graph = unreal.load_asset('/Game/HimalayanTruckSim/PCG/PCG_HTS_Forest')
vol = None
for a in eas.get_all_level_actors():
    if a.get_class().get_name() == 'PCGVolume' and a.get_actor_label() == args['label']:
        vol = a
if vol is None:
    vol = eas.spawn_actor_from_class(unreal.PCGVolume, unreal.Vector(args['cx'] * 100.0, args['cy'] * 100.0, 30000), unreal.Rotator(0, 0, 0))
    vol.set_actor_label(args['label'])
    vol.set_folder_path('PCG')
vol.set_actor_location(unreal.Vector(args['cx'] * 100.0, args['cy'] * 100.0, 30000), False, True)
vol.set_actor_scale3d(unreal.Vector(args['half'] * 1000.0, args['half'] * 1000.0, 300))       # the brush is +-100 cm: half km -> metres
comp = vol.get_component_by_class(unreal.PCGComponent)
comp.set_graph(graph)
t0 = time.time()
comp.generate_local(True)
print('generate called', round(time.time() - t0, 1), 's')
