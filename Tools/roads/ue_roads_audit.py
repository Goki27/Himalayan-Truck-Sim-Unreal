"""Audit of the generated roads, as a truck would meet them (run in the open editor with the road cells imported):
    python Tools/kumaon/ue_run.py Tools/roads/ue_roads_audit.py
For every road of Data/Generated/kumaon_roads.json it traces straight down at the centre line (every 4th sample) and at the
outer edges, ignoring the old road systems, and reports
  - how many samples hit a road cell mesh (should be ~100 %), the terrain, or nothing
  - height of the road mesh against the design height, and the terrain below the road (sink = how far under the road
    surface the ground lies; negative = terrain ABOVE the road, i.e. a bump or buried road)
  - steps between neighbouring samples
and at every junction pad: whether the pad centre and a ring around it are paved.
Writes Data/Generated/roads_audit.json. Changes nothing."""
import collections, json, math, time
import unreal

ROOT = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim'
STEP = 4
WINDOW = 4.0
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
CH = unreal.TraceTypeQuery.TRACE_TYPE_QUERY1
acts = eas.get_all_level_actors()
old_cls = ('RoadActor', 'JunctionActor', 'HtsRoad', 'RoadScene')
ignore_old = [a for a in acts if a.get_class().get_name() in old_cls]
ignore_roads = [a for a in acts if a.get_class().get_name() == 'StaticMeshActor' and a.get_actor_label().startswith('RoadCell_')]
ignore_land = [a for a in acts if 'Landscape' in a.get_class().get_name()]
print('actors: old roads %d, new cells %d, landscape %d' % (len(ignore_old), len(ignore_roads), len(ignore_land)))
data = json.load(open(ROOT + '/Data/Generated/kumaon_roads.json'))


def trace(x, y, z, ignore):
    r = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x * 100.0, y * 100.0, (z + WINDOW) * 100.0),
        unreal.Vector(x * 100.0, y * 100.0, (z - WINDOW) * 100.0), CH, True, ignore, unreal.DrawDebugTrace.NONE, True)
    if r is None:
        return None
    h = r.to_tuple()
    return h[4].z / 100.0 if h[0] else None


t0 = time.time()
ign_for_road = ignore_old + ignore_land            # sees only the new cells
ign_for_land = ignore_old + ignore_roads           # sees only the terrain
tot = collections.Counter()
sink, dz_road, steps = [], [], []
per = []
for ri, r in enumerate(data['roads']):
    pts = r['pts']
    hit = miss = bury = 0
    prev = None
    worst = 0.0
    for i in range(0, len(pts), STEP):
        x, y, z = pts[i]
        zr = trace(x, y, z, ign_for_road)
        if zr is None:
            miss += 1
            prev = None
            continue
        hit += 1
        zl = trace(x, y, z, ign_for_land)
        dz_road.append(zr - z)
        if zl is not None:
            sink.append(zr - zl)
            if zl > zr - 0.02: bury += 1
        if prev is not None:
            dev = abs((zr - prev[0]) - (z - prev[1]))
            steps.append(dev)
        prev = (zr, z)
    n = hit + miss
    per.append(dict(i=ri, cls=r['cls'], n=n, hit=hit, miss=miss, bury=bury))
    tot['n'] += n; tot['hit'] += hit; tot['miss'] += miss; tot['bury'] += bury
    if ri % 100 == 0:
        print('audited %d / %d roads (%.0f s)' % (ri + 1, len(data['roads']), time.time() - t0), flush=True)

# junction pads
pad_ok = pad_bad = 0
bad_pads = []
for j in data['junctions']:
    pts = [(j['x'], j['y'])] + [(j['x'] + math.cos(a) * j['r'] * 0.6, j['y'] + math.sin(a) * j['r'] * 0.6) for a in [k * math.pi / 3 for k in range(6)]]
    ok = 0
    for x, y in pts:
        zr = trace(x, y, j['z'], ign_for_road)
        if zr is not None and abs(zr - j['z']) < 0.8: ok += 1
    if ok >= 6: pad_ok += 1
    else:
        pad_bad += 1; bad_pads.append((round(j['x']), round(j['y']), j['n'], ok))

json.dump(dict(per=per, totals=dict(tot), bad_pads=bad_pads), open(ROOT + '/Data/Generated/roads_audit.json', 'w'))
import statistics
def pct(v, q): return sorted(v)[int(q * (len(v) - 1))] if v else float('nan')
print('=== %d roads, %d samples, %.0f s' % (len(data['roads']), tot['n'], time.time() - t0))
print('centre line on a road mesh: %.1f %% (nothing there: %.1f %%)' % (100.0 * tot['hit'] / tot['n'], 100.0 * tot['miss'] / tot['n']))
print('terrain at or above the road surface (buried / bump): %.2f %% of hits' % (100.0 * tot['bury'] / max(1, tot['hit'])))
print('road mesh vs design height (m): p5 %.3f median %.3f p95 %.3f' % (pct(dz_road, 0.05), pct(dz_road, 0.5), pct(dz_road, 0.95)))
print('ground under the road (m below the surface): p5 %.2f median %.2f p95 %.2f' % (pct(sink, 0.05), pct(sink, 0.5), pct(sink, 0.95)))
print('height steps vs design between samples: > 10 cm %.2f %%, > 30 cm %.2f %%' % (100.0 * sum(1 for s in steps if s > 0.10) / max(1, len(steps)), 100.0 * sum(1 for s in steps if s > 0.30) / max(1, len(steps))))
print('junction pads fully paved: %d of %d; incomplete: %d %s' % (pad_ok, pad_ok + pad_bad, pad_bad, bad_pads[:8]))
worst = sorted(per, key=lambda p: -(p['miss'] / max(1, p['n'])))[:6]
print('roads with the most gaps:', [(w['i'], w['cls'], w['miss'], w['n']) for w in worst])
