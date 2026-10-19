"""Imports the baked road cells into the open editor (Kumaon map open):
    python Tools/kumaon/ue_run.py Tools/roads/ue_roads_import.py
Settings come from Data/Generated/ue_roads_args.json (optional): {"only": "" | "25_36" | "24_40,25_40", "flip": true,
"spawn": true, "hide_old": true, "delete_old": false, "dir": "<cells folder>", "clean": true}. Cells ->
/Game/HimalayanTruckSim/Roads/Cells/SM_RoadCell_<cx>_<cy>; actors in the outliner folder Roads_Generated (replaced on every run).
Materials: MI_HTS_Road_<slot> from Tools/roads/ue_road_material.py when they exist, otherwise the placeholder asphalt instances.
hide_old only hides the previous road systems in the viewport; delete_old destroys those actors (they are regenerated data: RoadBuilder
scene, first-version HtsRoad meshes, old furniture). clean removes cell assets that the new manifest no longer contains.
flip is true because the engine's front face is the opposite of the generator's geometric normal."""
import json, os, unreal

ROOT = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim'
args = dict(only='', flip=True, spawn=True, hide_old=True, delete_old=False, clean=True, dir=ROOT + '/Data/Generated/roads_cells')
p = ROOT + '/Data/Generated/ue_roads_args.json'
if os.path.exists(p):
    args.update(json.load(open(p)))
CELLS = args['dir']
ASSETS = '/Game/HimalayanTruckSim/Roads/Cells'

A = '/Game/AsphaltMat/Materials/'
M = '/Game/HimalayanTruckSim/Roads/Materials/MI_HTS_Road_'
fallback = {
    'NH': A + 'MI_AsphaltMat_Inst1', 'SH': A + 'MI_AsphaltMat_Inst1', 'MDR': A + 'MI_AsphaltMat_Inst3',
    'ODR': A + 'MI_AsphaltMat_Inst3', 'VIL': A + 'MI_AsphaltMat_Inst4',
    'TRK': '/Game/TileableForestRoad/Materials/SM_Forest_Path_Base_Mat',
    'JUNCTION': A + 'MI_AsphaltMat_Inst2', 'SKIRT': '/Game/HimalayanTruckSim/Roads/Furniture/M_HTS_Concrete',
    'STRUCT': '/Game/HimalayanTruckSim/Roads/Furniture/M_HTS_Concrete',
}
for _b in ('NH', 'SH', 'MDR', 'ODR', 'VIL', 'TRK'):               # pads take the material of their best road (the MI_HTS_Road_JUNCTION_<class> instances)
    fallback['JUNCTION_' + _b] = fallback[_b]
slots = {}
for k, fb in fallback.items():
    mine = M + k
    slots[k] = mine if unreal.EditorAssetLibrary.does_asset_exist(mine) else fb
slots.update(args.get('slots', {}))
print('materials:', {k: v.split('/')[-1] for k, v in slots.items()})

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
if world is None or not world.get_path_name().startswith('/Game/HimalayanTruckSim/Maps/Kumaon'):
    raise RuntimeError('Kumaon map is not open')

if args['clean'] and not args['only']:
    keep = {'SM_RoadCell_%d_%d' % (c['cx'], c['cy']) for c in json.load(open(CELLS + '/manifest.json'))['cells']}
    stale = [a for a in unreal.EditorAssetLibrary.list_assets(ASSETS, recursive=False, include_folder=False)
             if a.split('/')[-1].split('.')[0] not in keep]
    for a in stale:
        unreal.EditorAssetLibrary.delete_asset(a)
    print('stale cell assets removed:', len(stale))

ids = [s for s in args['only'].split(',') if s] or ['']
n = m = 0
for cid in ids:
    n += max(0, unreal.HtsRoadImportLibrary.import_road_cells(CELLS, ASSETS, slots, bool(args['flip']), cid))
    if args['spawn']:
        m += max(0, unreal.HtsRoadImportLibrary.spawn_road_cell_actors(CELLS, ASSETS, 'Roads_Generated', cid))
print('imported cells:', n, ' cell actors:', m)

OLD_CLASSES = ('RoadActor', 'JunctionActor', 'HtsRoad', 'RoadScene')
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
# the road cells are 10 M triangles of plain static mesh: out of the ray tracing scene (its always-resident geometry budget was 79 % used by roads
# alone: the red "RAY TRACING GEOMETRY ... EXCEEDS 20 % OF THE BUDGET" warning on screen), no far shadows (the road is flat on the ground)
rt_off = 0
for a in eas.get_all_level_actors():
    if str(a.get_folder_path()).startswith('Roads_Generated') and a.get_class().get_name() == 'StaticMeshActor':
        c = a.get_component_by_class(unreal.StaticMeshComponent)
        if c is not None:
            c.set_visible_in_ray_tracing(False); rt_off += 1
            c.set_editor_property('cast_shadow', False)                 # a flat road casts no shadow: 1000+ non-Nanite cells in the virtual shadow maps overflowed their marking queue
print('road cells taken out of ray tracing:', rt_off)
# hiding the instances is not enough: the meshes still build and keep a ray tracing geometry (about 280 MB for 9 M triangles, the red 'ALWAYS RESIDENT MEMORY
# EXCEEDS 20 % OF THE BUDGET' warning on screen). The meshes themselves do not support ray tracing.
rt_assets = 0
for pth_ in unreal.EditorAssetLibrary.list_assets(ASSETS, recursive=False, include_folder=False):
    m_ = unreal.EditorAssetLibrary.load_asset(pth_)
    if m_ is not None and m_.get_editor_property('support_ray_tracing'):
        m_.set_editor_property('support_ray_tracing', False); rt_assets += 1
print('road cell meshes set to no ray tracing support:', rt_assets)
old = []
for a in eas.get_all_level_actors():
    cn = a.get_class().get_name()
    fp = str(a.get_folder_path())
    if cn in OLD_CLASSES or fp.startswith('Roads/') or fp.startswith('RoadScene') or fp == 'Roads':
        if not fp.startswith('Roads_Generated'):
            old.append(a)
if args['delete_old']:
    eas.destroy_actors(old)
    print('old road actors deleted:', len(old))
elif args['hide_old']:
    for a in old: a.set_is_temporarily_hidden_in_editor(True)
    print('old road actors hidden in the viewport:', len(old))
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
print('saved')
