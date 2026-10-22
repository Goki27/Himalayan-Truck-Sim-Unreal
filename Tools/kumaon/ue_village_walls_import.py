"""Imports the retaining walls of the hill-town terraces (buildings stage, -WallsOut=<folder>) into the open editor (Kumaon map open):
    python Tools/kumaon/ue_run.py Tools/kumaon/ue_village_walls_import.py
Settings from Data/Generated/ue_village_walls_args.json: {"cells": "<folder of the .hrc cells>"} (default Data/Generated/village_walls_cells).
Cells -> /Game/HimalayanTruckSim/Roads/WallCells/SM_RoadCell_<cx>_<cy>; actors in the outliner folder VillageWalls (not under Villages: the buildings import empties every folder that starts with Villages) (replaced on every run). The walls are stone (slot ROCK -> M_HTS_Furn_Rock, the
material of the breast walls beside the roads); same importer as the road furniture: complex collision as simple, no Nanite, out of ray tracing."""
import json, os, unreal

ROOT = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim'
args = {'cells': ROOT + '/Data/Generated/village_walls_cells'}
p = ROOT + '/Data/Generated/ue_village_walls_args.json'
if os.path.exists(p): args.update(json.load(open(p)))
CELLS = args['cells']
ASSETS = '/Game/HimalayanTruckSim/Roads/WallCells'
FOLDER = 'VillageWalls'
F = '/Game/HimalayanTruckSim/Roads/Furniture/'
slots = {'PARAPET': F + 'M_HTS_Furn_Stone', 'CONCRETE': F + 'M_HTS_Furn_Stone', 'STEEL': F + 'M_HTS_Furn_Steel', 'ROCK': F + 'M_HTS_Furn_Rock'}
for k, v in slots.items():
    if not unreal.EditorAssetLibrary.does_asset_exist(v): raise RuntimeError('missing material ' + v + ' (run ue_furn_material.py)')
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
if world is None or not world.get_path_name().startswith('/Game/HimalayanTruckSim/Maps/Kumaon'):
    raise RuntimeError('Kumaon map is not open')
unreal.EditorAssetLibrary.make_directory(ASSETS)
if not os.path.exists(CELLS + '/manifest.json'):
    raise RuntimeError('no wall cells in ' + CELLS)
keep = {'SM_RoadCell_%d_%d' % (c['cx'], c['cy']) for c in json.load(open(CELLS + '/manifest.json'))['cells']}
stale = [a for a in unreal.EditorAssetLibrary.list_assets(ASSETS, recursive=False, include_folder=False) if a.split('/')[-1].split('.')[0] not in keep]
for a in stale: unreal.EditorAssetLibrary.delete_asset(a)
print('stale wall cell assets removed:', len(stale))
n = max(0, unreal.HtsRoadImportLibrary.import_road_cells(CELLS, ASSETS, slots, True, ''))
m = max(0, unreal.HtsRoadImportLibrary.spawn_road_cell_actors(CELLS, ASSETS, FOLDER, ''))
print('imported wall cells:', n, ' actors:', m)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
rt_off = 0
for a in eas.get_all_level_actors():
    if str(a.get_folder_path()).startswith(FOLDER) and a.get_class().get_name() == 'StaticMeshActor':
        c = a.get_component_by_class(unreal.StaticMeshComponent)
        if c is not None:
            c.set_visible_in_ray_tracing(False); rt_off += 1
            c.set_editor_property('cast_shadow', True)
print('wall cells taken out of ray tracing:', rt_off)
for pth_ in unreal.EditorAssetLibrary.list_assets(ASSETS, recursive=False, include_folder=False):
    m_ = unreal.EditorAssetLibrary.load_asset(pth_)
    if m_ is not None and m_.get_editor_property('support_ray_tracing'):
        m_.set_editor_property('support_ray_tracing', False)
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
print('saved')
