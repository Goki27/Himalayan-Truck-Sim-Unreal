"""RoadBuilder trial around Bhowali: builds the raw (untrimmed) network within 500 m as a RoadBuilder scene and hides our
own HtsRoad actors there so the two can be compared."""
import unreal
exec(open('D:/HimalayanTruckSim_UE/HimalayanTruckSim/Tools/kumaon/ue_load_all.py').read())
GEN = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim/Data/Generated'
S = '/RoadBuilder/RoadStyles/'
nh = unreal.load_asset(S + 'Street-Ramp-2-Lanes'); sh = nh; odr = unreal.load_asset(S + 'Street-Ramp-1-Lanes')
print('styles', nh, odr)
c = unreal.Vector2D(-1840.0, 1260.0); r = 500.0
n = unreal.HtsMapBuildLibrary.build_road_builder_scene(GEN + '/kumaon_roads_raw.json', nh, sh, odr, c, r, 1.5, 120.0, True)
print('roadbuilder roads', n)
hidden = 0
for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
    if a.get_class().get_name() == 'HtsRoad':
        l = a.get_actor_location()
        if ((l.x / 100 - c.x) ** 2 + (l.y / 100 - c.y) ** 2) ** 0.5 < r + 300:
            a.set_is_temporarily_hidden_in_editor(True); hidden += 1
print('hid our roads near Bhowali:', hidden)
