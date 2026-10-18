"""Spawns (or reuses) a 3 x 3 km PCG test volume over Nainital with PCG_HTS_Forest and generates it."""
import time, unreal
exec(open('D:/HimalayanTruckSim_UE/HimalayanTruckSim/Tools/kumaon/ue_load_all.py').read())
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
graph = unreal.load_asset('/Game/HimalayanTruckSim/PCG/PCG_HTS_Forest')
vol = None
for a in eas.get_all_level_actors():
    if a.get_class().get_name() == 'PCGVolume' and a.get_actor_label() == 'PCG_Forest_Test_Nainital':
        vol = a
if vol is None:
    vol = eas.spawn_actor_from_class(unreal.PCGVolume, unreal.Vector(-200000, 125000, 30000), unreal.Rotator(0, 0, 0))
    vol.set_actor_label('PCG_Forest_Test_Nainital')
    vol.set_folder_path('PCG')
vol.set_actor_scale3d(unreal.Vector(1500, 1500, 300))       # brush is +-100 cm: +-1.5 km, +-300 m
comp = vol.get_component_by_class(unreal.PCGComponent)
comp.set_graph(graph)
t0 = time.time()
comp.generate_local(True)
print('generate called', round(time.time() - t0, 1), 's')
