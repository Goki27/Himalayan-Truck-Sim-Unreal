"""Builds a RoadBuilder area (centre / radius in game metres, from ue_rb_area_args.json) with the Kumaon road styles,
hides our old HtsRoad actors there and exports the RoadBuilder geometry for carving."""
import json, unreal
exec(open('D:/HimalayanTruckSim_UE/HimalayanTruckSim/Tools/kumaon/ue_load_all.py').read())
GEN = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim/Data/Generated'
args = json.load(open(GEN + '/ue_rb_area_args.json'))
S = '/Game/HimalayanTruckSim/Roads/Styles/'
nh, sh, odr = (unreal.load_asset(S + n) for n in ('RS_HTS_NH', 'RS_HTS_SH', 'RS_HTS_ODR'))
c = unreal.Vector2D(args['x'], args['y']); r = args['r']
n = unreal.HtsMapBuildLibrary.build_road_builder_strokes(GEN + '/kumaon_strokes.json', nh, sh, odr, c, r, args.get('tol', 1.0), args.get('max_radius', 60.0), 20.0)
hidden = 0
for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
    if a.get_class().get_name() == 'HtsRoad':
        l = a.get_actor_location()
        if ((l.x / 100 - c.x) ** 2 + (l.y / 100 - c.y) ** 2) ** 0.5 < r + 400:
            a.set_is_temporarily_hidden_in_editor(True); hidden += 1
m = unreal.HtsMapBuildLibrary.export_road_builder_scene(GEN + '/kumaon_rb_geometry.json')
print('roadbuilder roads', n, 'exported', m, 'hid', hidden)
