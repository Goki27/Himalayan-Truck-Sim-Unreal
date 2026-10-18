"""RoadBuilder trial with through roads around Kainchi Dham: builds strokes within 600 m and hides our HtsRoad
actors / junction pads there."""
import unreal
GEN = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim/Data/Generated'
S = '/RoadBuilder/RoadStyles/'
two = unreal.load_asset(S + 'Street-Ramp-2-Lanes'); one = unreal.load_asset(S + 'Street-Ramp-1-Lanes')
c = unreal.Vector2D(-1900.0, 970.0); r = 600.0
n = unreal.HtsMapBuildLibrary.build_road_builder_strokes(GEN + '/kumaon_strokes.json', two, two, one, c, r, 1.5, 120.0, 20.0)
print('roadbuilder roads', n)
hidden = 0
for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
    if a.get_class().get_name() == 'HtsRoad':
        l = a.get_actor_location()
        if ((l.x / 100 - c.x) ** 2 + (l.y / 100 - c.y) ** 2) ** 0.5 < r + 400:
            a.set_is_temporarily_hidden_in_editor(True); hidden += 1
print('hid', hidden)
