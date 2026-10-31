"""In-engine drive-surface test of the bridge kit (private copy, GUI editor; head 31 Oct: a truck must not fall through):
  UnrealEditor.exe <HtsDev.uproject> -ExecCmds="py <this file>" -unattended
Places every golden instance list (Data/Bridges/golden) as static mesh actors on a blank map, lets the editor tick until the
asynchronous physics cooking is done (8 s; a trace right after spawning misses every kit piece, 31 Oct), then traces down the
wheel lines (centre and 1 m inside each kerb) every metre: the first hit, simple and complex, must be a kit piece within 0.3 m of the
road profile (bridge_hulls.drive_gaps in Blender is the same rule on the UCX boxes). Writes $HTS_DECK_REPORT and quits."""
import unreal, json, math, os, sys, time

ROOT = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim'
sys.path.insert(0, ROOT + '/Tools/blender/bridges')
from ue_bridge_frames_core import ue_rotator, find_mesh
import bridge_params as BP
OUT = os.environ.get('HTS_DECK_REPORT', 'D:/HimalayanTruckSim_UE/claude_temp/bridges/ue/deck_trace.json')
TOL_CM = 30.0; GAP_Y_CM = 30000.0; WAIT_S = 8.0
report = dict(bridges={}, missing=[], notes=[])


def example(bid):
    for f in [ROOT + '/Data/Bridges/%s.json' % bid.replace('osm_', 'kosi_')] + [os.path.join(ROOT, 'Data/Bridges/examples', x) for x in os.listdir(ROOT + '/Data/Bridges/examples')]:
        if os.path.exists(f):
            p = json.load(open(f, encoding='utf-8'))
            if p['id'] == bid: return p
    return None


placed = []
try:
    unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
    gold = ROOT + '/Data/Bridges/golden'
    for k, f in enumerate(sorted(x for x in os.listdir(gold) if x.endswith('.instances.json'))):
        g = json.load(open(os.path.join(gold, f), encoding='utf-8')); p = example(g['id'])
        if p is None or p['type'] == 'pipe_culvert': continue          # a pipe culvert lies under the embankment: the ground carries the wheels
        oy = k * GAP_Y_CM; n = 0
        for r in g['instances']:
            m = find_mesh(r['piece'], report)
            if m is None: continue
            a = unreal.EditorLevelLibrary.spawn_actor_from_object(m, unreal.Vector(r['loc'][0] * 100.0, oy - r['loc'][1] * 100.0, r['loc'][2] * 100.0), ue_rotator(r['rot_xyz_deg']))
            a.set_actor_scale3d(unreal.Vector(*r['scale'])); a.set_folder_path('Bridge_%s' % g['id']); n += 1
        placed.append((g['id'], p, oy, n))
except Exception as ex:
    import traceback; report['notes'].append('place: %r %s' % (ex, traceback.format_exc()[-600:]))


def trace_all():
    world = unreal.EditorLevelLibrary.get_editor_world()
    for bid, p, oy, n in placed:
        d = BP.derive(p); L = d['length_m']; th = math.atan(p.get('gradient', 0.0))
        hw = 0.3 if p['type'] == 'jhula' else max(p['carriageway_m'] / 2 - 1.0, 0.0)
        cam = d.get('camber_m', 0.0) if p['type'] == 'jhula' else 0.0
        gaps = {'simple': [], 'complex': []}; samples = 0; folder = 'Bridge_%s' % bid
        for i in range(int(L - 1.0) + 1):
            s = 0.5 + i
            zr = (s * math.sin(th) + 4 * cam * s * (L - s) / (L * L)) * 100.0
            for y in (0.0, -hw, hw):
                samples += 1; x = s * math.cos(th) * 100.0; yy = oy - y * 100.0
                for mode, cplx in (('simple', False), ('complex', True)):
                    h = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, yy, zr + 100.0), unreal.Vector(x, yy, zr - 2000.0), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, cplx, [], unreal.DrawDebugTrace.NONE, True)
                    t = h.to_tuple() if h is not None else (False,)
                    ok = bool(t[0]); hz = t[4].z if ok else None
                    actor = t[9] if ok and len(t) > 9 else None
                    kit = actor is not None and str(actor.get_folder_path()) == folder
                    if not ok or not kit or abs(hz - zr) > TOL_CM: gaps[mode].append((round(s, 1), y, round(zr / 100.0, 3), None if hz is None else round(hz / 100.0, 3)))
        report['bridges'][bid] = dict(type=p['type'], actors=n, samples=samples, gaps_simple=len(gaps['simple']), gaps_complex=len(gaps['complex']),
                                      first_simple=gaps['simple'][:4], first_complex=gaps['complex'][:4])


t0 = time.time(); state = {}


def tick(dt):
    if time.time() - t0 < WAIT_S: return
    unreal.unregister_slate_post_tick_callback(state['h'])
    try: trace_all()
    except Exception as ex:
        import traceback; report['notes'].append('trace: %r %s' % (ex, traceback.format_exc()[-600:]))
    json.dump(report, open(OUT, 'w'), indent=1)
    unreal.log('HTSDECK %d bridges, %d missing, %d notes' % (len(report['bridges']), len(report['missing']), len(report['notes'])))
    unreal.SystemLibrary.quit_editor()


state['h'] = unreal.register_slate_post_tick_callback(tick)
