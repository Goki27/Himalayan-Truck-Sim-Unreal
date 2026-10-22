"""Imports the village buildings of the buildings stage with the plugin's own importer (HtsBuildingLibrary): one actor per 500 m cell and quality tier, one UHtsVillageTierHISM per kind of building,
the wall colour of every instance in its custom data (r, g, b, hue shift, brightness, age) for M_HTS_Village; outliner folders Villages/Core, Villages/Fill, Villages/Detail (emptied first):
    python Tools/kumaon/ue_run.py Tools/kumaon/ue_villages_import_hts.py
Before the first import: ue_village_material.py (master material, material instances, Nanite on the meshes). Replaces ue_villages_import.py (which ignores colours and tiers).
Settings from Data/Generated/ue_villages_args.json: {"region": "uttarakhand", "cell_m": 500}."""
import json, os, time, unreal

ROOT = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim'
args = dict(region='uttarakhand', cell_m=500.0)
p = ROOT + '/Data/Generated/ue_villages_args.json'
if os.path.exists(p): args.update(json.load(open(p)))
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
if world is None or not world.get_path_name().startswith('/Game/HimalayanTruckSim/Maps/Kumaon'):
    raise RuntimeError('the map is not open')
if not unreal.EditorAssetLibrary.does_asset_exist('/Game/HimalayanTruckSim/Indian/Village/M_HTS_Village'):
    raise RuntimeError('M_HTS_Village is missing: run Tools/kumaon/ue_village_material.py first')
t0 = time.time()
reg = ROOT + '/Data/Regions/%s' % args['region']
total = unreal.HtsBuildingLibrary.import_buildings(reg + '/villages_instances.json', reg + '/building_kits.json', 'Villages', float(args['cell_m']))
print('building instances spawned: %s (%.0f s)' % (total, time.time() - t0))
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
print('saved')
