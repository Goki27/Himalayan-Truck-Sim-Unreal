"""Indian lane markings (IRC:35) on the Kumaon roads:
  NH / SH   white dashed centre line, solid white edge lines (carriageway >= 5.5 m)
  ODR       single lane, no markings at all
Sets the three RS_HTS_* styles (for roads built later) and re-marks every RoadBuilder road already in the map in place
(ApplyRoadMarkings: by driving-lane width, 275 cm and up gets lines; ODR lanes are 187.5 cm)."""
import time, unreal
exec(open('D:/HimalayanTruckSim_UE/HimalayanTruckSim/Tools/kumaon/ue_load_all.py').read())
lib = unreal.HtsMapBuildLibrary
eal = unreal.EditorAssetLibrary
t0 = time.time()
M = '/RoadBuilder/MarkStyles/LaneMark/'
dash, solid = unreal.load_asset(M + 'WhiteDash'), unreal.load_asset(M + 'WhiteSolid')
S = '/Game/HimalayanTruckSim/Roads/Styles/'
for n in ('RS_HTS_NH', 'RS_HTS_SH'):
    print(n, lib.set_road_style_markings(unreal.load_asset(S + n), dash, solid, False, False))
print('RS_HTS_ODR', lib.set_road_style_markings(unreal.load_asset(S + 'RS_HTS_ODR'), None, None, True, True))
for n in ('RS_HTS_NH', 'RS_HTS_SH', 'RS_HTS_ODR'):
    eal.save_asset(S + n, only_if_is_dirty=False)
    print(n, lib.describe_road_style(unreal.load_asset(S + n)))
n = lib.apply_road_markings(dash, solid, 250.0)
print('re-marked roads', n, '%.0f s' % (time.time() - t0))
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
print('saved %.0f s' % (time.time() - t0))
