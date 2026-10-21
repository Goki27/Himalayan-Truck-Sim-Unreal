"""Rivers in the Kumaon map: one Water-plugin WaterZone over the whole landscape and one AWaterBodyRiver per spline
from Data/Generated/kumaon_rivers.json (build_rivers.py). The zone uses local tessellation: the water info texture
covers a 4 km window around the camera instead of the whole 16 km map, so 5-24 m rivers keep their shape (16 km on a
2048 texture would be 8 m per pixel). Run after carve.py + ue_replace_landscape.py (the river beds are in the heightmap).
Water bodies never touch the landscape here (bAffectsLandscape off in SpawnRiversFromJson)."""
import json, os, time, unreal
exec(open('D:/HimalayanTruckSim_UE/HimalayanTruckSim/Tools/kumaon/ue_load_all.py').read())
GEN = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim/Data/Generated'
_reg = GEN + '/ue_region.json'                     # {"region": "uttarakhand"}: the rivers and lakes of that region folder (none: the Kumaon files)
if os.path.exists(_reg): GEN = GEN + '/' + json.load(open(_reg))['region']
LS_EXTENT_CM = 16256 * 100               # landscape 16.256 km, centred on the origin (mapspec.LS_CORNER = -8128 m)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
t0 = time.time()
zones = [a for a in eas.get_all_level_actors() if isinstance(a, unreal.WaterZone)]
zone = zones[0] if zones else eas.spawn_actor_from_class(unreal.WaterZone, unreal.Vector(0, 0, 0))
for k, v in (('zone_extent', unreal.Vector2D(LS_EXTENT_CM + 20000, LS_EXTENT_CM + 20000)),
             ('enable_local_only_tessellation', True), ('local_tessellation_extent', unreal.Vector(400000, 400000, 200000))):
    try: zone.set_editor_property(k, v)
    except Exception as e: print('WaterZone', k, '->', e)
zone.set_actor_label('WaterZone_Map'); zone.set_folder_path('Water')
try: zone.set_is_spatially_loaded(False)          # the zone must be loaded everywhere; the rivers stream with their cells
except Exception as e: print('zone spatial', e)
old = [a for a in eas.get_all_level_actors() if a.get_class().get_name() in ('WaterBodyRiver', 'WaterBodyLake')]   # the bodies of an earlier map or run go first
eas.destroy_actors(old)
print('old water bodies removed:', len(old))
n = unreal.HtsMapBuildLibrary.spawn_rivers_from_json(GEN + '/kumaon_rivers.json', 1.2, 1.5, 'Water/Rivers')
print('rivers', n, '%.0f s' % (time.time() - t0))
m = unreal.HtsMapBuildLibrary.spawn_lakes_from_json(GEN + '/kumaon_lakes.json', 'Water/Lakes')
print('lakes', m, '%.0f s' % (time.time() - t0))
exec(open('D:/HimalayanTruckSim_UE/HimalayanTruckSim/Tools/kumaon/ue_water_fix.py').read())      # materials + the zone binding (without it no water renders)
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
print('saved %.0f s' % (time.time() - t0))
