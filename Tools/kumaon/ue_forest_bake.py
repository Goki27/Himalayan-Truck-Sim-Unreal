"""Spawns the baked forest of a region (Data/Generated/<region>/forest/forest_<i>_<j>.json from build_forest.py) as instanced trees (run inside the editor, Kumaon map open):
one actor per 500 m cell with one hierarchical instanced component per tree mesh, outliner folder Forest/b_<i>_<j> (one folder per 2 km file; a folder is emptied before it is
filled again, so the script can be run again for one file or for all). The PCG test volumes (PCG_Forest_*) are removed: the baked forest replaces them.
Settings from Data/Generated/ue_forest_bake_args.json: {"cell_m": 500, "cull_start_m": 2200, "cull_end_m": 2800, "files": "all" | ["forest_3_4.json", ...]}.
Usage: python Tools/kumaon/ue_run.py Tools/kumaon/ue_forest_bake.py      (tree meshes first: ue_forest_meshes.py)"""
import glob, json, os, re, time, unreal

ROOT = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim'
MESHES = '/Game/HimalayanTruckSim/Vegetation/Trees'
args = dict(cell_m=500.0, cull_start_m=2200.0, cull_end_m=2800.0, files='all', region=None)
p = ROOT + '/Data/Generated/ue_forest_bake_args.json'
if os.path.exists(p): args.update(json.load(open(p)))
if args['region'] is None:
    args['region'] = json.load(open(ROOT + '/Data/Generated/ue_region.json'))['region']
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
if world is None or not world.get_path_name().startswith('/Game/HimalayanTruckSim/Maps/Kumaon'):
    raise RuntimeError('the map is not open')
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
n = 0
for a in eas.get_all_level_actors():
    if a.get_class().get_name() == 'PCGVolume' and str(a.get_actor_label()).startswith('PCG_Forest'):
        eas.destroy_actor(a); n += 1
print('PCG test volumes removed:', n)
files = sorted(glob.glob('%s/Data/Generated/%s/forest/forest_*_*.json' % (ROOT, args['region'])))
if args['files'] != 'all':
    files = [f for f in files if os.path.basename(f) in args['files']]
t0 = time.time(); total = 0
for f in files:
    i, j = [int(v) for v in re.findall(r'forest_(\d+)_(\d+)\.json', f)[0]]
    folder = 'Forest/b_%02d_%02d' % (i, j)
    k = unreal.HtsMapBuildLibrary.spawn_instanced_per_cell(f, MESHES, folder, float(args['cell_m']), float(args['cull_start_m']), float(args['cull_end_m']))
    if k < 0: print('! failed', f)
    else: total += k
print('forest: %d trees from %d files (%.0f s)' % (total, len(files), time.time() - t0))
nc = 0                                      # no physics for the trees (hundreds of thousands of instances): the roads keep their own clearance
for a in eas.get_all_level_actors():
    if str(a.get_folder_path()).startswith('Forest'):
        for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
            c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION); nc += 1
print('components with collision off:', nc)
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
print('saved (%.0f s)' % (time.time() - t0))
