"""Step 4 of the Kumaon map build, run INSIDE the Unreal editor (editor Python):
creates /Game/Maps/Kumaon (World Partition), the landscape from Data/Generated/kumaon_carved.r16, sky + sun + fog,
and one HtsRoad actor per road in kumaon_roads.json, then saves.

Run from outside with: python Tools/kumaon/ue_run.py Tools/kumaon/ue_build_level.py
"""
import json, os, time
import unreal

ROOT = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim'
GEN = ROOT + '/Data/Generated'
MAP = '/Game/HimalayanTruckSim/Maps/Kumaon'
LANDSCAPE_MAT = '/Game/Iceland_Environment/Materials/MI_Landscape_Mountain'
ROAD_MAT = '/Game/StylizedBridge/Materials/Roads/MI_Road_A1'
SHOULDER_MAT = '/Game/TileableForestRoad/SM_Forest_Path_Base_Mat'

log = []
def say(msg):
    log.append(msg); unreal.log('[KumaonBuild] ' + msg)


def find_asset(path_hint):
    """Loads an asset by path, or finds it by name anywhere under /Game if the folder differs."""
    a = unreal.load_asset(path_hint)
    if a: return a
    name = path_hint.rsplit('/', 1)[-1]
    reg = unreal.AssetRegistryHelpers.get_asset_registry()
    for d in reg.get_assets_by_path('/Game', recursive=True):
        if str(d.asset_name) == name:
            return unreal.load_asset(str(d.package_name))
    say('asset not found: ' + path_hint)
    return None


def spawn(cls, loc=(0, 0, 0), rot=(0, 0, 0), label=None):
    sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    a = sub.spawn_actor_from_class(cls, unreal.Vector(*loc), unreal.Rotator(*rot))
    if label: a.set_actor_label(label)
    a.set_folder_path('Lighting')
    return a


def main():
    t0 = time.time()
    meta = json.load(open(GEN + '/kumaon_base.json'))
    lib = unreal.HtsMapBuildLibrary
    if not lib.new_partitioned_map(MAP):
        say('new_partitioned_map failed'); return
    say('map created %.0f s' % (time.time() - t0))

    size = meta['size']; quad_cm = meta['quad_m'] * 100.0
    corner_cm = meta['corner_m'] * 100.0
    res = lib.create_landscape_from_raw(GEN + '/kumaon_carved.r16', size, 127, 2,
                                        unreal.Vector(quad_cm, quad_cm, meta['zscale']),
                                        unreal.Vector(corner_cm, corner_cm, meta['actor_z_m'] * 100.0),
                                        2, find_asset(LANDSCAPE_MAT))
    say('landscape: %s (%.0f s)' % (res, time.time() - t0))

    # sky, sun, fog: a hazy Kumaon afternoon (sun from the south-west)
    sun = spawn(unreal.DirectionalLight, (0, 0, 100000), (-35, 40, 0), 'Sun')
    sun.set_actor_rotation(unreal.Rotator(roll=0, pitch=-35, yaw=40), False)
    lc = sun.get_component_by_class(unreal.DirectionalLightComponent)
    lc.set_editor_property('mobility', unreal.ComponentMobility.MOVABLE)
    lc.set_editor_property('atmosphere_sun_light', True)
    # physical units (the project extends the luminance range): clear afternoon sun ~75,000 lux. Use the setter:
    # set_editor_property alone does not reach the renderer (first build rendered black, 2026-10-18)
    lc.set_intensity(75000.0)
    lc.set_light_color(unreal.LinearColor(1.0, 0.96, 0.9, 1.0))
    spawn(unreal.SkyAtmosphere, (0, 0, 0), label='SkyAtmosphere')
    sky = spawn(unreal.SkyLight, (0, 0, 100000), label='SkyLight')
    skc = sky.get_component_by_class(unreal.SkyLightComponent)
    skc.set_editor_property('real_time_capture', True)
    skc.set_editor_property('mobility', unreal.ComponentMobility.MOVABLE)
    fog = spawn(unreal.ExponentialHeightFog, (0, 0, 2000), label='HeightFog')
    fc = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
    fc.set_fog_density(0.0005)
    fc.set_fog_height_falloff(0.05)
    spawn(unreal.VolumetricCloud, (0, 0, 0), label='Clouds')
    pp = spawn(unreal.PostProcessVolume, (0, 0, 0), label='PostProcess')
    pp.set_editor_property('unbound', True)
    st = pp.get_editor_property('settings')
    for k, v in (('auto_exposure_method', unreal.AutoExposureMethod.AEM_HISTOGRAM), ('auto_exposure_min_brightness', 10.0),
                 ('auto_exposure_max_brightness', 16.0)):
        st.set_editor_property('override_' + k, True); st.set_editor_property(k, v)
    pp.set_editor_property('settings', st)
    say('lighting placed')

    n = lib.build_roads_from_json(GEN + '/kumaon_roads.json', find_asset(ROAD_MAT), find_asset(SHOULDER_MAT))
    say('roads: %d (%.0f s)' % (n, time.time() - t0))

    # editor camera over Nainital's lake district looking north-east to the high peaks
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    say('saved, total %.0f s' % (time.time() - t0))


main()
print('\n'.join(log))
