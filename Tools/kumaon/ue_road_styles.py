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


A = '/Game/AsphaltMat/Materials/MI_AsphaltMat_Inst'
gravel_mat = None
for d in unreal.AssetRegistryHelpers.get_asset_registry().get_assets_by_path('/Game/TileableForestRoad', recursive=True):
    if str(d.asset_class_path.asset_name) in ('Material', 'MaterialInstanceConstant'):
        gravel_mat = unreal.load_asset(str(d.package_name)); break
shapes = {}
for key, inst in (('NH', 9), ('SH', 10), ('ODR', 6)):       # NH: smooth dark, SH: medium grey, ODR: cracked
    shp = copy('/RoadBuilder/LaneShapes/Driving', DST + '/Shapes/LS_HTS_Asphalt_' + key)
    print(key, 'asphalt', lib.set_lane_shape_material(shp, unreal.load_asset(A + str(inst)), unreal.Vector2D(0.25, 0.25)))
    shapes[key] = shp
ls_gravel = copy('/RoadBuilder/LaneShapes/Driving', DST + '/Shapes/LS_HTS_Gravel')
print('gravel', gravel_mat, lib.set_lane_shape_material(ls_gravel, gravel_mat, unreal.Vector2D(0.3, 0.3)) if gravel_mat else 'no material')
template = '/RoadBuilder/RoadStyles/Street-Ramp-2-Lanes'
for name, key, lanes, w, sh in (('RS_HTS_NH', 'NH', 1, 350.0, 150.0), ('RS_HTS_SH', 'SH', 1, 275.0, 100.0), ('RS_HTS_ODR', 'ODR', 1, 187.5, 75.0)):
    st = copy(template, DST + '/Styles/' + name)
    lib.configure_road_style(st, lanes, w, sh, shapes[key], ls_gravel)
    print(name, '->', lib.describe_road_style(st))
for p in [DST + '/Shapes/LS_HTS_Asphalt_' + k for k in ('NH', 'SH', 'ODR')] + [DST + '/Shapes/LS_HTS_Gravel'] + [DST + '/Styles/' + n for n in ('RS_HTS_NH', 'RS_HTS_SH', 'RS_HTS_ODR')]:
    eal.save_asset(p, only_if_is_dirty=False)
print('saved styles')
