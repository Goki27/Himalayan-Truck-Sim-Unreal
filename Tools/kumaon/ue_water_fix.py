"""Gives every river and lake of the open map the Water plugin's materials and binds it to the map's WaterZone (run inside the editor, after ue_build_rivers.py created the bodies; ue_build_rivers.py calls it).
Two things were missing on the bodies the C++ spawner makes (found 2026-10-21, the lakes and rivers of the whole map were dry beds):
  1. the surface and static mesh materials (the engine's WorldGridMaterial drew grey slabs: Docs/HTS_WORLDGEN_PLUGIN.md I30);
  2. the zone: a body that is not registered with the WaterZone never reaches the water info texture, so the zone made no texture and nothing rendered. Setting `water_zone_override` registers it
     (the bodies of a freshly loaded World Partition cell did not find the zone by themselves), and the setting is saved with the actor.
Only the loaded bodies can be changed: ue_build_rivers.py loads the whole map first."""
import unreal
W = '/Water/Materials/WaterSurface/'
load = unreal.load_asset
river = load(W + 'Water_Material_River'); lake = load(W + 'Water_Material_Lake')
river_lod = load(W + 'LODs/Water_Material_River_LOD'); lake_lod = load(W + 'LODs/Water_Material_Lake_LOD')
pp = load('/Water/Materials/PostProcessing/M_UnderWater_PostProcess_Volume')
r2l = load(W + 'Transitions/Water_Material_River_To_Lake_Transition'); r2o = load(W + 'Transitions/Water_Material_River_To_Ocean_Transition')
print('WFIX assets', [bool(x) for x in (river, lake, river_lod, lake_lod, pp, r2l, r2o)])
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
zones = [a for a in eas.get_all_level_actors() if a.get_class().get_name() == 'WaterZone']
zone = zones[0] if zones else None
print('WFIX water zone', zone.get_actor_label() if zone else None)
n = {'WaterBodyRiver': 0, 'WaterBodyLake': 0}
err = 0
for a in eas.get_all_level_actors():
    cls = a.get_class().get_name()
    if cls not in n: continue
    comp = a.get_water_body_component()
    try:
        if cls == 'WaterBodyRiver':
            a.set_water_material(river)
            comp.set_water_static_mesh_material(river_lod)
            comp.set_editor_property('lake_transition_material', r2l)
            comp.set_editor_property('ocean_transition_material', r2o)
        else:
            a.set_water_material(lake)
            comp.set_water_static_mesh_material(lake_lod)
        comp.set_editor_property('underwater_post_process_material', pp)
        if zone is not None: comp.set_editor_property('water_zone_override', zone)
        n[cls] += 1
    except Exception as e:
        err += 1
        if err < 4: print('WFIX error', a.get_actor_label(), e)
print('WFIX set', n, 'errors', err)
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
print('WFIX saved')
