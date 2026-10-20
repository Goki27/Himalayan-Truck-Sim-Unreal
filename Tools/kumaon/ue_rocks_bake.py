"""Spawns the baked rocks of a region (Data/Generated/<region>/rocks/rocks_<big|small>_<i>_<j>.json from build_rocks.py) as instanced meshes (run inside the editor, Kumaon map open):
one actor per 500 m cell with one hierarchical instanced component per rock mesh, outliner folder Rocks/<big|small>/b_<i>_<j> (a folder is emptied before it is filled again). Big rocks (cliff faces,
large boulders) are seen from far away (cull 2.2-2.8 km), small ones (boulders, stone groups) from 700-1,000 m. No collision.
Settings from Data/Generated/ue_rocks_bake_args.json: {"cell_m": 500, "big": [2200, 2800], "small": [700, 1000], "kinds": ["big", "small"], "files": "all" | ["rocks_big_3_4.json", ...]}.
Usage: python Tools/kumaon/ue_run.py Tools/kumaon/ue_rocks_bake.py      (rock meshes first: ue_rock_meshes.py)"""
import glob, json, os, re, time, unreal

ROOT = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim'
MESHES = '/Game/HimalayanTruckSim/Vegetation/Rocks'
args = dict(cell_m=500.0, big=[2200.0, 2800.0], small=[700.0, 1000.0], kinds=['big', 'small'], files='all', region=None)
p = ROOT + '/Data/Generated/ue_rocks_bake_args.json'
if os.path.exists(p): args.update(json.load(open(p)))
if args['region'] is None:
    args['region'] = json.load(open(ROOT + '/Data/Generated/ue_region.json'))['region']
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
if world is None or not world.get_path_name().startswith('/Game/HimalayanTruckSim/Maps/Kumaon'):
    raise RuntimeError('the map is not open')
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
t0 = time.time(); total = 0; nfiles = 0
for kind in args['kinds']:
    files = sorted(glob.glob('%s/Data/Generated/%s/rocks/rocks_%s_*_*.json' % (ROOT, args['region'], kind)))
    if args['files'] != 'all':
        files = [f for f in files if os.path.basename(f) in args['files']]
    cs, ce = args[kind]
    for f in files:
        i, j = [int(v) for v in re.findall(r'rocks_[a-z]+_(\d+)_(\d+)\.json', f)[0]]
        folder = 'Rocks/%s/b_%02d_%02d' % (kind, i, j)
        k = unreal.HtsMapBuildLibrary.spawn_instanced_per_cell(f, MESHES, folder, float(args['cell_m']), float(cs), float(ce))
        if k < 0: print('! failed', f)
        else: total += k; nfiles += 1
    print('%s: %d files done (%.0f s)' % (kind, len(files), time.time() - t0))
nc = 0
for a in eas.get_all_level_actors():
    if str(a.get_folder_path()).startswith('Rocks'):
        for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
            c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION); nc += 1
print('rocks: %d instances from %d files; components with collision off: %d (%.0f s)' % (total, nfiles, nc, time.time() - t0))
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
print('saved (%.0f s)' % (time.time() - t0))
