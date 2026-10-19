"""Imports the baked road furniture cells (Tools/roads/barriers.py -> Data/Generated/furn_cells) into the open editor (Kumaon map open):
    python Tools/kumaon/ue_run.py Tools/roads/ue_furn_import.py
Cells -> /Game/HimalayanTruckSim/Roads/FurnCells/SM_RoadCell_<cx>_<cy>; actors in the outliner folder Roads_Furniture (replaced on every run).
Slots: PARAPET -> M_HTS_Furn_Stone, STEEL -> M_HTS_Furn_Steel, CONCRETE -> M_HTS_Furn_Stone, ROCK -> M_HTS_Furn_Rock (Tools/roads/ue_furn_material.py).
Same importer as the road cells (HtsRoads plugin): complex collision used as simple, no Nanite; the cells are taken out of ray tracing."""
import json, os, unreal

ROOT = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim'
CELLS = ROOT + '/Data/Generated/furn_cells'
ASSETS = '/Game/HimalayanTruckSim/Roads/FurnCells'
F = '/Game/HimalayanTruckSim/Roads/Furniture/'
slots = {'PARAPET': F + 'M_HTS_Furn_Stone', 'CONCRETE': F + 'M_HTS_Furn_Stone', 'STEEL': F + 'M_HTS_Furn_Steel', 'ROCK': F + 'M_HTS_Furn_Rock'}
for k, v in slots.items():
    if not unreal.EditorAssetLibrary.does_asset_exist(v): raise RuntimeError('missing material ' + v + ' (run ue_furn_material.py)')
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
if world is None or not world.get_path_name().startswith('/Game/HimalayanTruckSim/Maps/Kumaon'):
    raise RuntimeError('Kumaon map is not open')
unreal.EditorAssetLibrary.make_directory(ASSETS)
keep = {'SM_RoadCell_%d_%d' % (c['cx'], c['cy']) for c in json.load(open(CELLS + '/manifest.json'))['cells']}
stale = [a for a in unreal.EditorAssetLibrary.list_assets(ASSETS, recursive=False, include_folder=False) if a.split('/')[-1].split('.')[0] not in keep]
for a in stale: unreal.EditorAssetLibrary.delete_asset(a)
print('stale furniture cell assets removed:', len(stale))
n = max(0, unreal.HtsRoadImportLibrary.import_road_cells(CELLS, ASSETS, slots, True, ''))
m = max(0, unreal.HtsRoadImportLibrary.spawn_road_cell_actors(CELLS, ASSETS, 'Roads_Furniture', ''))
print('imported furniture cells:', n, ' actors:', m)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
rt_off = 0
for a in eas.get_all_level_actors():
    if str(a.get_folder_path()).startswith('Roads_Furniture') and a.get_class().get_name() == 'StaticMeshActor':
        c = a.get_component_by_class(unreal.StaticMeshComponent)
        if c is not None:
            c.set_visible_in_ray_tracing(False); rt_off += 1
            c.set_editor_property('cast_shadow', False)
print('furniture cells taken out of ray tracing:', rt_off)
rt_assets = 0
for pth_ in unreal.EditorAssetLibrary.list_assets(ASSETS, recursive=False, include_folder=False):          # the meshes themselves carry no ray tracing geometry either
    m_ = unreal.EditorAssetLibrary.load_asset(pth_)
    if m_ is not None and m_.get_editor_property('support_ray_tracing'):
        m_.set_editor_property('support_ray_tracing', False); rt_assets += 1
print('furniture meshes set to no ray tracing support:', rt_assets)
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
print('saved')
