"""Removes leftovers that a background (commandlet) build destroyed in memory but could not delete on disk: older
landscapes and their streaming proxies (keeps the newest), RoadBuilder scenes other than the newest with their roads /
junctions, and first-version HtsRoad meshes covered by RoadBuilder roads. Run in the open editor (ue_run.py): the
editor deletes the external actor files properly on save."""
import json, unreal
exec(open('D:/HimalayanTruckSim_UE/HimalayanTruckSim/Tools/kumaon/ue_load_all.py').read())
GEN = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim/Data/Generated'
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
acts = eas.get_all_level_actors()
by = lambda n: [a for a in acts if unreal.SystemLibrary.is_valid(a) and a.get_class().get_name() == n]
gone = []
# landscapes: keep the one named in Data/Generated/ue_keep_landscape.txt (written from the build log), else the only one
import os
kp = GEN + '/ue_keep_landscape.txt'
lands = by('Landscape')
if len(lands) > 1 and os.path.exists(kp):
    want = open(kp).read().strip()
    keep = next((a for a in lands if a.get_name() == want), None)
    if keep:
        old = [a for a in lands if a is not keep]
        proxies = [p for p in by('LandscapeStreamingProxy') if p.get_editor_property('landscape_actor_ref') != keep]
        gone += old + proxies
        print('landscape: keep', want, '; remove', len(old), 'landscapes +', len(proxies), 'proxies')
# RoadBuilder: keep the scene with the most attached roads
scenes = by('RoadScene')
if len(scenes) > 1:
    count = {s: 0 for s in scenes}
    for a in by('RoadActor') + by('JunctionActor'):
        p = a.get_attach_parent_actor()
        while p and p.get_class().get_name() != 'RoadScene': p = p.get_attach_parent_actor()
        if p in count: count[p] += 1
    keep = max(scenes, key=lambda s: count[s])
    for a in by('RoadActor') + by('JunctionActor'):
        p = a.get_attach_parent_actor()
        while p and p.get_class().get_name() != 'RoadScene': p = p.get_attach_parent_actor()
        if p is not keep: gone.append(a)
    gone += [s for s in scenes if s is not keep]
    print('roadbuilder: keep scene with', count[keep], 'children; remove', len(scenes) - 1, 'scenes')
# first-version roads covered by RoadBuilder
cell = 10.0; grid = set()
for r in json.load(open(GEN + '/kumaon_rb_geometry.json'))['roads']:
    c = r['c']
    for (x0, y0, _), (x1, y1, _) in zip(c, c[1:]):
        n = max(1, int(((x1 - x0) ** 2 + (y1 - y0) ** 2) ** 0.5 / 4.0))
        for k in range(n + 1): grid.add((int((x0 + (x1 - x0) * k / n) // cell), int((y0 + (y1 - y0) * k / n) // cell)))
near = lambda x, y, r=1: any((int(x // cell) + i, int(y // cell) + j) in grid for i in range(-r, r + 1) for j in range(-r, r + 1))
cov = 0
for a in by('HtsRoad'):
    l = a.get_actor_location()
    if a.get_editor_property('junction_pad'):
        if near(l.x / 100, l.y / 100, 3): gone.append(a); cov += 1
        continue
    pts = a.get_editor_property('points')
    if pts and sum(1 for p in pts if near((l.x + p.x) / 100, (l.y + p.y) / 100)) >= 0.6 * len(pts): gone.append(a); cov += 1
print('first-version roads covered:', cov)
n = 0
for a in list(set(gone)):
    try:
        if unreal.SystemLibrary.is_valid(a) and eas.destroy_actor(a): n += 1
    except Exception:
        pass
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
left = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
import collections
print('removed', n, 'of', len(set(gone)), 'now', dict(collections.Counter(a.get_class().get_name() for a in left).most_common(8)))
