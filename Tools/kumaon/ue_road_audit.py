"""Road surface audit, as a truck sees it (run inside the open editor with the roads loaded):
    python Tools/kumaon/ue_run.py Tools/kumaon/ue_road_audit.py [timeout]
For every RoadBuilder road in Data/Generated/kumaon_rb_geometry.json (through roads and junction links) the script traces
straight down at the centre line and both edges and compares what the world says with the design height:
  simple trace  = collision a wheel ray / sphere sees (trace_complex False)
  complex trace = the render mesh (trace_complex True)
Reported per road and overall: share of samples that hit a road mesh / the landscape / nothing, height error vs design,
steps between neighbouring samples, design grade. Writes Data/Generated/road_audit.json (working data, not in git) and prints
the summary plus the worst roads (with coordinates for follow-up shots). Changes nothing in the map."""
import collections, json, math, os, time
import unreal

ROOT = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim'
STEP = 3            # every STEP-th centre-line point (the export has a point about every 1.5 m)
EDGE_STEP = 6
WINDOW_M = 3.0      # trace from design z + WINDOW to design z - WINDOW

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
CH = unreal.TraceTypeQuery.TRACE_TYPE_QUERY1
roads = json.load(open(ROOT + '/Data/Generated/kumaon_rb_geometry.json'))['roads']
ROAD_CLASSES = ('RoadActor', 'JunctionActor')


def trace(x, y, z, cplx):
    r = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x * 100.0, y * 100.0, (z + WINDOW_M) * 100.0),
        unreal.Vector(x * 100.0, y * 100.0, (z - WINDOW_M) * 100.0), CH, cplx, [], unreal.DrawDebugTrace.NONE, True)
    if r is None:                      # the binding returns None when nothing was hit
        return None, 'none'
    h = r.to_tuple()
    if not h[0]:
        return None, 'none'
    a = h[9]
    return h[4].z / 100.0, (a.get_class().get_name() if a else 'unknown')


def kind(cls):
    if cls in ROAD_CLASSES: return 'road'
    if cls == 'none': return 'none'
    if 'Landscape' in cls: return 'landscape'
    return 'other'


t0 = time.time()
per_road, tot = [], collections.Counter()
for ri, r in enumerate(roads):
    c = r['c']
    n = len(c)
    sim = collections.Counter(); cmp_ = collections.Counter()
    dzs, dzc, steps01, steps03, grades = [], [], 0, 0, []
    prev = None
    for i in range(0, n, STEP):
        x, y, z = c[i]
        zs, cs = trace(x, y, z, False)
        zc, cc = trace(x, y, z, True)
        sim[kind(cs)] += 1; cmp_[kind(cc)] += 1
        if zs is not None and kind(cs) == 'road': dzs.append(zs - z)
        if zc is not None and kind(cc) == 'road': dzc.append(zc - z)
        if prev is not None and zc is not None and prev[1] is not None:
            # deviation from the design slope between the two samples
            exp = z - prev[2]
            dev = abs((zc - prev[1]) - exp)
            if dev > 0.10: steps01 += 1
            if dev > 0.30: steps03 += 1
        prev = (i, zc, z)
        if i + 10 < n:
            ds = math.hypot(c[i + 10][0] - x, c[i + 10][1] - y)
            if ds > 5.0: grades.append(abs(c[i + 10][2] - z) / ds * 100.0)
    # edges, complex only
    edge = collections.Counter()
    for key in ('l', 'r'):
        e = r[key]
        for i in range(0, len(e), EDGE_STEP):
            x, y, z = e[i]
            edge[kind(trace(x, y, z, True)[1])] += 1
    L = sum(math.hypot(c[i + 1][0] - c[i][0], c[i + 1][1] - c[i][1]) for i in range(n - 1))
    ns = sum(sim.values()); ne = sum(edge.values())
    rec = dict(i=ri, link=bool(r.get('junction_link')), len_m=round(L, 1), start=[round(c[0][0]), round(c[0][1])],
               simple_road=round(sim['road'] / ns, 3), simple_none=round(sim['none'] / ns, 3), simple_land=round(sim['landscape'] / ns, 3),
               simple_other=round(sim['other'] / ns, 3), complex_road=round(cmp_['road'] / ns, 3),
               edge_road=round(edge['road'] / max(1, ne), 3),
               dz_simple_p95=round(float(sorted(map(abs, dzs))[int(0.95 * (len(dzs) - 1))]), 3) if dzs else None,
               dz_complex_p95=round(float(sorted(map(abs, dzc))[int(0.95 * (len(dzc) - 1))]), 3) if dzc else None,
               steps_gt10cm=steps01, steps_gt30cm=steps03, samples=ns,
               grade_max=round(max(grades), 1) if grades else None,
               grade_p95=round(sorted(grades)[int(0.95 * (len(grades) - 1))], 1) if grades else None)
    per_road.append(rec)
    for k, v in sim.items(): tot['simple_' + k] += v
    for k, v in cmp_.items(): tot['complex_' + k] += v
    tot['samples'] += ns; tot['steps10'] += steps01; tot['steps30'] += steps03
    if ri % 40 == 0:
        print('audited %d / %d roads, %.0f s' % (ri + 1, len(roads), time.time() - t0), flush=True)

json.dump(dict(roads=per_road, totals=dict(tot), seconds=round(time.time() - t0, 1)), open(ROOT + '/Data/Generated/road_audit.json', 'w'), indent=0)
ns = tot['samples']
print('=== %d roads, %d centre-line samples, %.0f s' % (len(roads), ns, time.time() - t0))
print('simple collision under the centre line : road %.1f %%, landscape %.1f %%, other %.1f %%, nothing %.1f %%' % (
    100.0 * tot['simple_road'] / ns, 100.0 * tot['simple_landscape'] / ns, 100.0 * tot['simple_other'] / ns, 100.0 * tot['simple_none'] / ns))
print('render mesh under the centre line      : road %.1f %%, landscape %.1f %%, other %.1f %%, nothing %.1f %%' % (
    100.0 * tot['complex_road'] / ns, 100.0 * tot['complex_landscape'] / ns, 100.0 * tot['complex_other'] / ns, 100.0 * tot['complex_none'] / ns))
print('height steps between samples vs design : > 10 cm %d, > 30 cm %d (of %d)' % (tot['steps10'], tot['steps30'], ns - len(roads)))
thr = [r for r in per_road if not r['link']]
print('THROUGH ROADS (%d): worst by simple-collision gaps' % len(thr))
for r in sorted(thr, key=lambda r: r['simple_road'])[:8]:
    print('  road %3d len %5.0f m at %s: simple road %.0f %% (none %.0f %%, landscape %.0f %%), complex road %.0f %%, edge %.0f %%, dz p95 %s, steps>10cm %d, grade max %s %%' % (
        r['i'], r['len_m'], r['start'], 100 * r['simple_road'], 100 * r['simple_none'], 100 * r['simple_land'], 100 * r['complex_road'],
        100 * r['edge_road'], r['dz_complex_p95'], r['steps_gt10cm'], r['grade_max']))
lk = [r for r in per_road if r['link']]
print('JUNCTION LINKS (%d): mean simple-collision road share %.0f %%, worst %.0f %%' % (
    len(lk), 100 * sum(r['simple_road'] for r in lk) / max(1, len(lk)), 100 * min(r['simple_road'] for r in lk) if lk else 0))
gr = sorted((r['grade_max'] for r in thr if r['grade_max'] is not None), reverse=True)
print('design grade max per through road, top 5 (%%): %s' % gr[:5])
