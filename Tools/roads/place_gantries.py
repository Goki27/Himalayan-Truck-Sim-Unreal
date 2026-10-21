"""HtsRoads overhead gantries: where the big green Indian highway gantry boards stand (offline, numpy only; extends Tools/roads/place_signs.py).

Reads   the same inputs as place_signs.py (prepared network scratch/dev_out/net_prepared_r18.json, carved ground scratch/dev_out/carved_r18.r16, kumaon_roads.json, kumaon_places.json,
        rivers, lakes) and the finished roadside boards Data/Generated/kumaon_signs.json (type 'dir' entries = the junction approaches that have a board).
Writes  Data/Generated/kumaon_signs_gantry.json            list of {mesh, x, y, z, yaw_deg, lines, type 'gantry', dests, boards, w (span), h (overall height), junction, road, ref, before_m,
                                                           lateral_m (leg axis from the centre line), legs, replaces, ...}
        Data/Generated/kumaon_signs_gantry_instances.json  {mesh: [[x, y, z, yaw], ...]}   (format of HtsMapBuildLibrary.SpawnInstancedFromJson)
        Data/Generated/kumaon_signs_gantry_spec.json       one record per distinct mesh (span, boards, lines): input of Tools/blender/make_road_gantry.py
It never edits kumaon_signs.json: the roadside board that a gantry replaces is named in the 'replaces' field of its record.

A gantry = two legs, one on each verge, and a truss over the carriageway with one or two big boards. Mesh frame (same as the sign kit): pivot on the ROAD CENTRE LINE on the ground, the board face is +X,
+Y is the right hand of the driver who looks at the face, the legs reach LEG_SINK m below the pivot. yaw_deg = direction the face points to = atan2(dy, dx) in game axes (x east, y south), the face points
back at the approaching traffic, z = carved ground height at the road centre. World position of a mesh point (mx, my, mz) = (x, y) + f * mx + rt * my, rt = (fy, -fx), z + mz.
Rules (producer task 2026-10-21): the legs stand >= 3.0 m clear of the road edge (edge = width / 2 + shoulder, roadspec.py), the truss is >= 5.5 m above the carriageway, the gantry stands 150-260 m before
the junction, BOTH legs pass the roadside-board checks of Placer.eval_spot (no road / pad within 3 m, posts on the carved ground and not in a cut face, no river / lake, not on or within 12 m of a bridge
or tunnel), the road is nearly straight (< 15 deg of turn over 40 m) and no other road, junction pad or sign stands under or within 15 m of the span.
Extra rules (mine): the two legs within FOOT_DIFF_MAX of each other, the approach road goes on >= UPSTREAM_MIN behind the gantry, the road 40-120 m before it is within SIGHT_DEG of the gantry axis, the terrain does not
hide the lower boards from a driver LOS_BACK m before, gantries >= GANTRY_SPACING apart, at most 2 per junction. The selection ranks the roadside 'dir' boards by importance-1 destinations, then total importance, then junction size.
Usage: python -I place_gantries.py [--max N] [--per-junction K] [--spacing M] [--out DIR] [--dry] [--candidates]"""
import collections, json, math, os, sys, time
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import place_signs as ps

ROOT = ps.ROOT
GEN = ps.GEN
H_SCALE = ps.H_SCALE

# ---------------------------------------------------------------- gantry rules (Tools/roads/gantry_core.py holds them, shared with the region generator)
import gantry_core as gc
from gantry_core import (CLEAR_EDGE, LEG_HALF, LEG_OFFSET, SPAN_STEP, AHEAD, AHEAD_PREF, STRAIGHT_DEG, STRAIGHT_PLACE, STRAIGHT_LEN, OTHER_CLEAR, STRUCT_CLEAR, GANTRY_SPACING,
                         UPSTREAM_MIN, SIGHT_DEG, LOS_BACK, TOUCH_M, LEG_SINK, LEG_BURY, VERGE_ABOVE, VERGE_BELOW, LEG_RING, FOOT_DIFF_MAX, WATER_CLEAR, ROAD_SINK, BOARD_BOTTOM,
                         TRUSS_H, HANG, span_for, seg_seg_dist, local_idx, chain_pt, turn_deg, dist_pts_seg, junction_size)
GK = 1.5                      # gantry board = roadside board layout x GK (cap 0.405 m instead of 0.27 m)
BOARD_GAP = 0.8               # between the two boards
EDGE_ROOM = 0.6               # a board ends at least this far inside the leg axis


def log(*a):
    print(*a, flush=True)


# ================================================================================ boards
def side_of(arrow):
    return 'left' if arrow in ('L', 'UL') else 'right'


def gantry_board_layout(dests, K=GK):
    """Layout of one board (the lines in left-to-right order of the roadside board): dict(w, h, cap). Same rules as place_signs.dir_board_layout, every length x K."""
    n = len(dests)
    cap = 0.27 * K
    h = (0.40 + 0.62 * n) * K if n > 1 else 1.05 * K
    names = [d['name'] for d in dests]; kms = [str(d['km']) for d in dests]
    while True:
        nm = max(ps.text_w(s, cap) for s in names)
        nu = max(ps.text_w(s, cap) for s in kms)
        km = ps.text_w('km', cap, 0.62)
        w = (0.22 + 0.58 + 0.38 + 0.07 + 0.22) * K + nm + nu + km
        w = max(3.0 * K, math.ceil(w * 10 - 1e-9) / 10.0)
        if w <= 4.6 * K or cap <= 0.20 * K: break
        cap -= 0.01 * K
    return dict(w=round(w, 2), h=round(h, 2), cap=round(cap, 3))


def plan_boards(dests, span, c0=0.0):
    """Splits the lines into the left board (L, UL) and the right board (U, UR, R); one board only if every line is on the same side.
    The boards are centred on y = c0 (0 = the road centre line, -width/4 = the approaching carriageway of a dual road); they shrink (K 1.5 -> 1.2) until they fit between the legs.
    Returns (boards, K): boards = list of dict(side, cu, w, h, cap, dests)."""
    left = [d for d in dests if side_of(d['arrow']) == 'left']
    right = [d for d in dests if side_of(d['arrow']) == 'right']
    groups = [('left', left), ('right', right)] if (left and right) else [('single', left or right)]
    K = GK
    while True:
        lay = [(side, g, gantry_board_layout(g, K)) for side, g in groups]
        if len(lay) == 2:
            W = lay[0][2]['w'] + BOARD_GAP + lay[1][2]['w']
            cus = [c0 - W / 2 + lay[0][2]['w'] / 2, c0 + W / 2 - lay[1][2]['w'] / 2]
        else:
            W = lay[0][2]['w']; cus = [c0]
        if abs(c0) + W / 2 <= span / 2 - EDGE_ROOM or K <= 1.2 + 1e-9: break
        K = round(K - 0.05, 3)
    boards = []
    for (side, g, l), cu in zip(lay, cus):
        boards.append(dict(side=side, cu=round(cu, 3), w=l['w'], h=l['h'], cap=l['cap'], dests=[dict(name=d['name'], km=d['km'], arrow=d['arrow']) for d in g]))
    return boards, K


def gantry_name(boards, span):
    parts = []
    for b in boards:
        for d in b['dests']: parts.append('%s%d%s' % (ps.slug(d['name']), d['km'], d['arrow']))
    sp = ('%g' % span).replace('.', 'p')
    return 'SM_HTS_Sign_Gantry_' + '_'.join(parts) + '_S' + sp


def overall_height(boards):
    """Top of the top chord above the pivot (the mesh builder uses the same numbers)."""
    hmax = max(b['h'] for b in boards)
    return BOARD_BOTTOM + hmax + HANG + TRUSS_H + 0.07


class GantryPlacer(gc.GantryPlacer):
    """The core placer with the Kumaon water (rivers / lakes of place_signs)."""
    def __init__(self, net, ground, signs):
        super().__init__(net, ground, signs, ps.Water())


# ================================================================================ candidates
def arm_for_record(net, rec):
    """The approach arm (uid, side) of junction rec['junction'] that the roadside board rec belongs to."""
    arms = [tuple(a) for a in net.J[rec['junction']]['arms'] if a[0] == rec['road']]
    return arms


def extended_walk(net, J, A, max_len):
    return gc.extended_walk(ps, net, J, A, max_len)


def build_chain(net, J, A, max_len=420.0):
    return gc.build_chain(ps, net, J, A, max_len)


def chain_for_record(net, rec):
    arms = arm_for_record(net, rec)
    best = None
    for A in arms:
        ch = build_chain(net, rec['junction'], A)
        if ch is None: continue
        d = float(np.hypot(*(ch.P[:, :2] - np.array([rec['x'], rec['y']])[None]).T).min())
        if best is None or d < best[0]: best = (d, A, ch)
    return (best[1], best[2]) if best else (None, None)


def load_world():
    t0 = time.time()
    net = ps.Net(ROOT + '/scratch/dev_out/net_prepared_r18.json', GEN + '/kumaon_roads.json')
    net.bridge_gaps()
    places_raw = json.load(open(GEN + '/kumaon_places.json'))['places']
    places = ps.attach_places(net, places_raw)
    ground = ps.Ground(ROOT + '/scratch/dev_out/carved_r18.r16')
    ps.load_metrics(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'sign_font_metrics.json'))
    log('world loaded (%.1f s)' % (time.time() - t0))
    return net, places, ground


def lines_at(net, places, rec, A, sdist, K=1.0):
    """The destination lines of the approach, the km counted from the gantry (sdist m before the junction), same rules as place_signs.run for the roadside board."""
    chosen = ps.plan_direction(net, rec['junction'], A, places, K)
    if not chosen: return None
    keep = [d for d in chosen if (sdist + d['dist']) * H_SCALE / 1000.0 * K >= ps.MIN_LINE_KM]
    if len({tuple(d['exit']) for d in keep}) < 2: return None
    return keep


def make_dests(keep, sdist, spot, K=1.0):
    ls = []
    for d in keep:
        gm = sdist + d['dist']
        straight = math.hypot(d['place']['p']['x'] - spot['x'], d['place']['p']['y'] - spot['y'])
        capped = gm > ps.DETOUR_CAP * straight and straight > 20.0
        if capped: gm = ps.DETOUR_CAP * straight
        km = max(1, int(round(gm * H_SCALE / 1000.0 * K)))
        ls.append(dict(name=d['name'], km=km, arrow=d['arrow'], imp=d['imp'], km_route=round((sdist + d['dist']) * H_SCALE / 1000.0 * K, 1), capped=bool(capped)))
    return ls


def rank_key(net, rec):
    """Most important destinations first (more importance-1 cities), then the bigger junction (arm classes, pad radius)."""
    n1 = sum(1 for d in rec['dests'] if d['imp'] == 1)
    imp_sum = sum(d['imp'] for d in rec['dests'])
    return (-n1, imp_sum, -junction_size(net, rec['junction']), -net.J[rec['junction']]['r'], rec['junction'], rec['road'])


def select(net, places, ground, signs, max_n=10, per_junction=2, spacing=GANTRY_SPACING, verbose=True):
    gp = GantryPlacer(net, ground, signs)
    recs = [(i, s) for i, s in enumerate(signs) if s['type'] == 'dir']
    recs.sort(key=lambda t: rank_key(net, t[1]))
    out = []; perj = collections.Counter(); tried = []
    for ri, rec in recs:
        if len(out) >= max_n: break
        if perj[rec['junction']] >= per_junction: continue
        A, ch = chain_for_record(net, rec)
        if ch is None: continue
        gp.fail.clear()
        sp = gp.search(ch, replaces_idx=ri)
        if sp is None:
            tried.append((rec, dict(gp.fail))); continue
        keep = lines_at(net, places, rec, A, sp['s'])
        if keep is None:
            tried.append((rec, {'lines': 1})); continue
        dests = make_dests(keep, sp['s'], sp)
        gp.placed.append((sp['x'], sp['y'])); perj[rec['junction']] += 1
        out.append(dict(ri=ri, rec=rec, A=A, spot=sp, dests=dests, chain=ch))
        if verbose: log('  + J%-5d road %-6d %-8s S=%.1f s=%5.1f turn=%4.1f at (%.0f, %.0f)  %s' % (rec['junction'], rec['road'], rec['ref'], sp['S'], sp['s'], sp['turn'], sp['x'], sp['y'], ' | '.join('%s %d' % (d['name'], d['km']) for d in dests)))
    return out, tried, gp


def list_candidates(net, places, ground, signs):
    """Every approach that has a valid gantry spot under all rules (independent of the 250 m spacing and of the per-junction limit): the pool the selection takes from."""
    gp = GantryPlacer(net, ground, signs)
    rows = []
    for ri, rec in enumerate(signs):
        if rec['type'] != 'dir': continue
        A, ch = chain_for_record(net, rec)
        if ch is None: continue
        gp.fail.clear()
        sp = gp.search(ch, replaces_idx=ri)
        if sp is None or lines_at(net, places, rec, A, sp['s']) is None: continue
        rows.append(dict(junction=rec['junction'], approach_road=rec['road'], ref=rec['ref'], span=sp['S'], before_m=round(sp['s'], 1), x=round(sp['x'], 1), y=round(sp['y'], 1),
                         yaw_deg=round(sp['yaw'], 1), turn_deg=round(sp['turn'], 1), roadside_board=rec['mesh'], rank=list(rank_key(net, rec))[:2]))
    rows.sort(key=lambda r: tuple(r['rank']) + (r['junction'],))
    return rows


def make_record(net, item, signs):
    rec = item['rec']; sp = item['spot']; dests = item['dests']
    road = net.roads[sp['uid']] if sp['uid'] in net.roads else net.roads[rec['road']]
    width = road['width']
    dual = width >= 10.0
    c0 = -width / 4.0 if dual else 0.0
    boards, K = plan_boards(dests, sp['S'], c0)
    mesh = gantry_name(boards, sp['S'])
    zl = round(sp['zl'], 2); zr = round(sp['zr'], 2)
    lines = ['%s %d km' % (d['name'], d['km']) for b in boards for d in b['dests']]
    rpl = signs[item['ri']]
    return dict(mesh=mesh, type='gantry', x=round(sp['x'], 2), y=round(sp['y'], 2), z=round(sp['z'], 2), yaw_deg=round(sp['yaw'], 1), lines=lines,
                dests=[dict(d) for d in dests],
                boards=[dict(side=b['side'], cu=b['cu'], w=b['w'], h=b['h'], cap=b['cap'], lines=['%s %d km' % (d['name'], d['km']) for d in b['dests']], dests=b['dests']) for b in boards],
                w=sp['S'], h=round(overall_height(boards), 2), junction=rec['junction'], road=sp['uid'], approach_road=rec['road'], ref=rec['ref'] or road['ref'],
                before_m=round(sp['s'], 1), lateral_m=round(sp['S'] / 2, 2), road_width=width, dual=bool(dual), board_centre=round(c0, 2), board_scale=K,
                clear_m=BOARD_BOTTOM, clear_road_m=round(BOARD_BOTTOM - ROAD_SINK, 2), legs=[[round(float(sp['PL'][0]), 2), round(float(sp['PL'][1]), 2), zl], [round(float(sp['PR'][0]), 2), round(float(sp['PR'][1]), 2), zr]],
                replaces=dict(mesh=rpl['mesh'], x=rpl['x'], y=rpl['y'], yaw_deg=rpl['yaw_deg'], index=item['ri'], before_m=rpl['before_m']),
                turn_deg=round(sp['turn'], 1), z_road=round(sp['zroad'], 2))


def write_outputs(recs, out_dir):
    os.makedirs(out_dir, exist_ok=True)
    recs = sorted(recs, key=lambda r: (r['mesh'], r['x'], r['y']))
    json.dump(recs, open(os.path.join(out_dir, 'kumaon_signs_gantry.json'), 'w'), indent=0)
    inst = collections.defaultdict(list)
    for r in recs: inst[r['mesh']].append([r['x'], r['y'], r['z'], r['yaw_deg']])
    json.dump(inst, open(os.path.join(out_dir, 'kumaon_signs_gantry_instances.json'), 'w'))
    spec = {}
    for r in recs:
        if r['mesh'] in spec: continue
        spec[r['mesh']] = dict(name=r['mesh'], type='gantry', span=r['w'], c0=r['board_centre'], K=r['board_scale'], clear=r['clear_m'], hang=HANG, truss_h=TRUSS_H, leg_sink=LEG_SINK,
                               height=r['h'], boards=r['boards'], lines=r['lines'], ref=r['ref'])
    json.dump(list(spec.values()), open(os.path.join(out_dir, 'kumaon_signs_gantry_spec.json'), 'w'), indent=0)
    return recs, inst, spec


if __name__ == '__main__':
    argv = sys.argv[1:]
    max_n = int(argv[argv.index('--max') + 1]) if '--max' in argv else 10
    per_j = int(argv[argv.index('--per-junction') + 1]) if '--per-junction' in argv else 2
    spacing = float(argv[argv.index('--spacing') + 1]) if '--spacing' in argv else GANTRY_SPACING
    out_dir = argv[argv.index('--out') + 1] if '--out' in argv else GEN
    scratch = ROOT + '/scratch/gantry'
    GANTRY_SPACING = spacing; gc.GANTRY_SPACING = spacing
    net, places, ground = load_world()
    signs = json.load(open(GEN + '/kumaon_signs.json'))
    items, tried, gp = select(net, places, ground, signs, max_n=max_n, per_junction=per_j)
    log('selected %d gantries' % len(items))
    recs = [make_record(net, it, signs) for it in items]
    if '--candidates' in argv:
        rows = list_candidates(net, places, ground, signs)
        os.makedirs(scratch, exist_ok=True)
        json.dump(rows, open(scratch + '/gantry_candidates.json', 'w'), indent=0)
        log('%d approaches (%d junctions) have a valid gantry spot: %s/gantry_candidates.json' % (len(rows), len({r['junction'] for r in rows}), scratch))
    if '--dry' not in argv:
        recs, inst, spec = write_outputs(recs, out_dir)
        os.makedirs(scratch, exist_ok=True)
        json.dump([dict(junction=r['junction'], road=r['road'], lines=[d['name'] for d in r['dests']], failures=f) for r, f in tried], open(scratch + '/gantry_rejected.json', 'w'), indent=0)
        log('wrote %s: %d gantries, %d distinct meshes' % (out_dir, len(recs), len(spec)))
        for r in recs: log('  %-80s span %.1f  replaces %s' % (r['mesh'], r['w'], r['replaces']['mesh']))
