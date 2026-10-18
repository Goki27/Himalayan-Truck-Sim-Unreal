"""Whole-map RoadBuilder build: clears any RoadBuilder scene, builds every stroke (>= 20 m) with the Kumaon styles,
exports the final geometry for carving, and removes our old HtsRoad meshes / pads (regenerate them from the JSON if
ever needed)."""
import json, time, unreal
exec(open('D:/HimalayanTruckSim_UE/HimalayanTruckSim/Tools/kumaon/ue_load_all.py').read())
GEN = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim/Data/Generated'
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
t0 = time.time()
old_rb = [a for a in eas.get_all_level_actors() if a.get_class().get_name() in ('RoadScene', 'RoadActor', 'JunctionActor', 'GroundActor')]
eas.destroy_actors(old_rb)
print('cleared', len(old_rb), 'RoadBuilder actors')
S = '/Game/HimalayanTruckSim/Roads/Styles/'
nh, sh, odr = (unreal.load_asset(S + n) for n in ('RS_HTS_NH', 'RS_HTS_SH', 'RS_HTS_ODR'))
n = unreal.HtsMapBuildLibrary.build_road_builder_strokes(GEN + '/kumaon_strokes.json', nh, sh, odr, unreal.Vector2D(0, 0), 0.0, 1.0, 60.0, 20.0)
print('roadbuilder roads', n, '%.0f s' % (time.time() - t0))
m = unreal.HtsMapBuildLibrary.export_road_builder_scene(GEN + '/kumaon_rb_geometry.json')
json.dump(dict(x=0.0, y=0.0, r=1e9), open(GEN + '/ue_rb_area_args.json', 'w'))
old = [a for a in eas.get_all_level_actors() if a.get_class().get_name() == 'HtsRoad']
eas.destroy_actors(old)
print('exported', m, 'removed old HtsRoad actors', len(old), '%.0f s' % (time.time() - t0))
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
print('saved %.0f s' % (time.time() - t0))
