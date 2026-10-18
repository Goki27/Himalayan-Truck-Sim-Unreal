"""Kumaon road styles for RoadBuilder (run inside the editor). Real widths (IRC SP:48 / IRC:52 hill roads):
  RS_HTS_NH   national highway, 2 lanes of 3.5 m + 1.5 m shoulders, centre line
  RS_HTS_SH   state highway / intermediate lane, 2 x 2.75 m (5.5 m) + 1.0 m shoulders, centre line
  RS_HTS_ODR  other district road, single lane 3.75 m (2 x 1.875 m) + 0.75 m shoulders, NO centre line (< 5.5 m)
Lane shapes: LS_HTS_Asphalt (producer's AsphaltMat pack) and LS_HTS_Gravel (TileableForestRoad material).
Everything is copied into /Game/HimalayanTruckSim/Roads; RoadBuilder's own assets stay untouched."""
import unreal
eal = unreal.EditorAssetLibrary
lib = unreal.HtsMapBuildLibrary
DST = '/Game/HimalayanTruckSim/Roads'


def copy(src, dst):
    if not eal.does_asset_exist(dst):
        eal.duplicate_asset(src, dst)
    return unreal.load_asset(dst)


asphalt_mat = unreal.load_asset('/Game/AsphaltMat/Materials/MI_AsphaltMat_Inst3')
gravel_mat = unreal.load_asset('/Game/TileableForestRoad/SM_Forest_Path_Base_Mat')
ls_asphalt = copy('/RoadBuilder/LaneShapes/Driving', DST + '/Shapes/LS_HTS_Asphalt')
ls_gravel = copy('/RoadBuilder/LaneShapes/Driving', DST + '/Shapes/LS_HTS_Gravel')
print('asphalt shape', lib.set_lane_shape_material(ls_asphalt, asphalt_mat, unreal.Vector2D(0.25, 0.25)))
print('gravel shape', lib.set_lane_shape_material(ls_gravel, gravel_mat, unreal.Vector2D(0.3, 0.3)))
template = '/RoadBuilder/RoadStyles/Street-Ramp-2-Lanes'
print('template:', lib.describe_road_style(unreal.load_asset(template)))
for name, lanes, w, sh, centre in (('RS_HTS_NH', 1, 350.0, 150.0, True), ('RS_HTS_SH', 1, 275.0, 100.0, True), ('RS_HTS_ODR', 1, 187.5, 75.0, False)):
    st = copy(template, DST + '/Styles/' + name)
    lib.configure_road_style(st, lanes, w, sh, ls_asphalt, ls_gravel)
    if not centre:
        try: st.set_editor_property('base_curve_mark', None)
        except Exception as e: print('  centre mark', e)
    print(name, '->', lib.describe_road_style(st))
for p in (DST + '/Shapes/LS_HTS_Asphalt', DST + '/Shapes/LS_HTS_Gravel', DST + '/Styles/RS_HTS_NH', DST + '/Styles/RS_HTS_SH', DST + '/Styles/RS_HTS_ODR'):
    eal.save_asset(p, only_if_is_dirty=False)
print('saved styles')
