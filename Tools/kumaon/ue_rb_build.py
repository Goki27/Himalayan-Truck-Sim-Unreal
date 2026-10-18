"""RoadBuilder build of an area or the whole map (args: Data/Generated/ue_rb_build_args.json):
  {"x": game m, "y": game m, "r": radius m (0 = whole map), "save": bool, "remove_htsroads": bool, "tag": "corridor"}
Clears every RoadBuilder actor, builds the strokes (Tools/kumaon/build_strokes.py) with the Kumaon styles, exports the
final geometry to kumaon_rb_geometry_<tag>.json (and kumaon_rb_geometry.json + ue_rb_area_args.json when saving, which
is what carve.py reads), optionally removes the old HtsRoad meshes and saves. Prints timings for every stage.
Run in a background process: python Tools/kumaon/ue_batch.py Tools/kumaon/ue_rb_build.py"""
import json, time, unreal
exec(open('D:/HimalayanTruckSim_UE/HimalayanTruckSim/Tools/kumaon/ue_load_all.py').read())
GEN = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim/Data/Generated'
A = json.load(open(GEN + '/ue_rb_build_args.json'))
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
t0 = time.time()
old_rb = [a for a in eas.get_all_level_actors() if a.get_class().get_name() in ('RoadScene', 'RoadActor', 'JunctionActor', 'GroundActor')]
eas.destroy_actors(old_rb)
print('cleared %d RoadBuilder actors' % len(old_rb))
S = '/Game/HimalayanTruckSim/Roads/Styles/'
nh, sh, odr = (unreal.load_asset(S + n) for n in ('RS_HTS_NH', 'RS_HTS_SH', 'RS_HTS_ODR'))
n = unreal.HtsMapBuildLibrary.build_road_builder_strokes(GEN + '/kumaon_strokes.json', nh, sh, odr,
        unreal.Vector2D(A.get('x', 0.0), A.get('y', 0.0)), float(A.get('r', 0.0)), 1.0, 60.0, 20.0)
print('roadbuilder roads %d, %.0f s' % (n, time.time() - t0))
tag = A.get('tag', 'build')
m = unreal.HtsMapBuildLibrary.export_road_builder_scene(GEN + '/kumaon_rb_geometry_%s.json' % tag)
junctions = len([a for a in eas.get_all_level_actors() if a.get_class().get_name() == 'JunctionActor'])
print('exported %d roads, %d junction actors, %.0f s' % (m, junctions, time.time() - t0))
if A.get('save'):
    import shutil
    shutil.copyfile(GEN + '/kumaon_rb_geometry_%s.json' % tag, GEN + '/kumaon_rb_geometry.json')
    json.dump(dict(x=A.get('x', 0.0), y=A.get('y', 0.0), r=A.get('r') or 1e9), open(GEN + '/ue_rb_area_args.json', 'w'))
    if A.get('remove_htsroads'):
        old = [a for a in eas.get_all_level_actors() if a.get_class().get_name() == 'HtsRoad']
        eas.destroy_actors(old)
        print('removed %d old HtsRoad actors' % len(old))
    elif A.get('remove_covered_htsroads'):
        # first-version roads (and their junction pads) that RoadBuilder now covers would show twice: remove those only
        cell = 10.0; grid = set()
        for r in json.load(open(GEN + '/kumaon_rb_geometry_%s.json' % tag))['roads']:
            c = r['c']
            for (x0, y0, _), (x1, y1, _) in zip(c, c[1:]):
                n = max(1, int(((x1 - x0) ** 2 + (y1 - y0) ** 2) ** 0.5 / 4.0))
                for k in range(n + 1):
                    grid.add((int((x0 + (x1 - x0) * k / n) // cell), int((y0 + (y1 - y0) * k / n) // cell)))
        def near(x, y, rad=1):
            cx, cy = int(x // cell), int(y // cell)
            return any((cx + i, cy + j) in grid for i in range(-rad, rad + 1) for j in range(-rad, rad + 1))
        covered = []
        for a in eas.get_all_level_actors():
            if a.get_class().get_name() != 'HtsRoad': continue
            l = a.get_actor_location()
            if a.get_editor_property('junction_pad'):
                if near(l.x / 100, l.y / 100, 3): covered.append(a)
                continue
            pts = a.get_editor_property('points')
            if not pts: continue
            hits = sum(1 for p in pts if near((l.x + p.x) / 100, (l.y + p.y) / 100))
            if hits >= 0.6 * len(pts): covered.append(a)
        eas.destroy_actors(covered)
        print('removed %d first-version roads / pads now covered by RoadBuilder' % len(covered))
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    print('saved %.0f s' % (time.time() - t0))
else:
    print('test build: not saved')
