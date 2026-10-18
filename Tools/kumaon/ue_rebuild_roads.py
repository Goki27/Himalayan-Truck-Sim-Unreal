"""Replaces every HtsRoad actor from Data/Generated/kumaon_roads.json (run inside the editor), keeping the road
materials the current roads use."""
import unreal
exec(open('D:/HimalayanTruckSim_UE/HimalayanTruckSim/Tools/kumaon/ue_load_all.py').read())
GEN = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim/Data/Generated'
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
roads = [a for a in eas.get_all_level_actors() if a.get_class().get_name() == 'HtsRoad']
rm = roads[0].get_editor_property('road_material') if roads else None
sm = roads[0].get_editor_property('shoulder_material') if roads else None
n = unreal.HtsMapBuildLibrary.build_roads_from_json(GEN + '/kumaon_roads.json', rm, sm)
print('roads', n)
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
print('saved')
