"""Region gantry generator (offline, numpy only): overhead gantry boards at the biggest junction approaches near the big cities of a region, assembled from the sign kit by instancing.
    python -I Tools/roads/gen_gantries.py --region uttarakhand --tag uk16 [--max 30] [--per-city 3] [--radius 900] [--spacing 400] [--k 1.5] [--out DIR] [--dry] [--explore]

INPUT   Data/Regions/<region>/signs_manifest.json   the roadside direction boards ('dir' records: junction, road, ref, dests with Hindi keys): every gantry REPEATS the board of one approach, 150-260 m before the junction
        scratch/uk_out/<tag>/net_prepared.json + carved.r16 (or --net / --ground), OSM places (importance, Hindi), rivers / lakes of Data/Generated/<region>, village buildings Data/Regions/<region>/villages_instances.json
        Data/Furniture/SignKit (plates, letters, arrows, Hindi words: Tools/blender/make_sign_kit.py), Data/Furniture/GantryKit (legs, trusses, clamps: Tools/blender/make_gantry_kit.py)
OUTPUT  <out>/gantry_manifest.json   one record per gantry (id, position, yaw, span, lines with km counted from the gantry, boards, legs, the roadside sign it repeats, the city it belongs to)
        <out>/gantry_instances.json  {mesh: [[x, y, z, yaw, sx, sy, sz], ...]} game metres / degrees (the format of signs_instances.json, HtsMapBuildLibrary.SpawnInstancedPerCell): legs (z = ground at the leg, sz = leg height),
                                     trusses, clamps, kit plates (scale K) and the kit letters / arrows / Hindi words of the boards (scale K x their kit scale)
        <out>/gantry_kit_spec.json   the truss spans (and the numbers the meshes must follow) = input of Tools/blender/make_gantry_kit.py;  <out>/gantry_report.json  counts and failure reasons
A gantry is placed with the rules of gantry_core.py (legs >= 3 m clear of the road edge on the verge, boards >= 5.5 m over the road, straight road, nothing else within 15 m of the span ...).
Which junctions: candidates are the approaches of the roadside direction boards on NH / SH whose junction lies within --radius game metres of an importance-1 city; each is scored by the importance of its destinations,
the size of the junction (arms, pad), a dual carriageway and its distance to the city; per city the best --per-city (core cities: Dehradun, Haridwar, Rishikesh, Haldwani, Rudrapur, Kashipur, Roorkee, Kotdwar) or 1 (other
importance-1 cities of Uttarakhand) are taken, one per junction, gantries at least --spacing m apart, at most --max in all.
Layout of a gantry (mesh frame as the signs: face +X, +Y = the driver's right): see Docs/ROAD_SIGNS_GANTRY.md, part "Region gantries"."""
import argparse, collections, json, math, os, sys, time
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import signlib as sl
import signlayout as lay
import gen_sign_manifest as gsm
import gantry_core as gc

ROOT = gsm.ROOT; WORK = gsm.WORK
log = sl.log

CORE_CITIES = ('dehradun', 'haridwar', 'rishikesh', 'haldwani', 'rudrapur', 'kashipur', 'roorkee', 'kotdwar')
OTHER_CITIES = ('almora', 'bageshwar', 'champawat', 'gopeshwar', 'nainital', 'new tehri', 'pauri', 'pithoragarh', 'rudraprayag', 'srinagar', 'uttarkashi')     # importance-1 places of Uttarakhand; the cities of Uttar Pradesh / Nepal on the map are left out
GK = 1.5                      # gantry board = kit board x GK (English letters 0.25 m -> 0.375 m, Hindi em 0.26 -> 0.39 m)
BOARD_GAP = 0.8               # between the two boards
EDGE_ROOM = 0.6               # a board ends at least this far inside the leg axis
BACK_X = 0.59                 # the back of every board stands this far in front of the pivot plane (the clamps reach it)
CLAMP_INSET = 0.7             # clamps this far in from the board ends
LEG_H0 = 14.0                 # height of the leg mesh above the ground line (it also reaches LEG_SINK below); the instance is scaled in z to the height it needs
LEG_TOP = gc.TRUSS_H - 0.07   # leg top above the bottom chord axis (just under the top chord)
BUILDING_CLEAR = 7.0          # a leg keeps this far from the centre of a village building (houses / shops are scattered along the roads)
MESH_LEG = 'SM_HTS_GantryLeg'; MESH_CLAMP = 'SM_HTS_GantryClamp'


def truss_mesh(span):
    return 'SM_HTS_GantryTruss_S' + ('%g' % span).replace('.', 'p')


def side_of(arrow):
    return 'left' if arrow in ('L', 'UL') else 'right'


def parse_args(argv):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--region', required=True)
    ap.add_argument('--regions', default=os.path.join(ROOT, 'Data', 'Regions', 'regions.json'))
    ap.add_argument('--tag', default=None, help='road run: scratch/uk_out/<tag>/{net_prepared.json, carved.r16}')
    ap.add_argument('--net', default=None); ap.add_argument('--ground', default=None)
    ap.add_argument('--osm', default=None); ap.add_argument('--overrides', default=None)
    ap.add_argument('--rivers', default=None); ap.add_argument('--lakes', default=None)
    ap.add_argument('--kit', default=os.path.join(ROOT, 'Data', 'Furniture', 'SignKit'))
    ap.add_argument('--gantry-kit', default=os.path.join(ROOT, 'Data', 'Furniture', 'GantryKit'))
    ap.add_argument('--manifest', default=None, help='signs_manifest.json (default <out>/signs_manifest.json)')
    ap.add_argument('--out', default=None)
    ap.add_argument('--max', type=int, default=30); ap.add_argument('--per-city', type=int, default=3)
    ap.add_argument('--radius', type=float, default=2000.0, help='core cities: junction to city centre, game metres (2000 = 38 real km: the cities are agglomerations, and the road network around some is in pieces)')
    ap.add_argument('--radius-other', type=float, default=1200.0, help='the other importance-1 cities of Uttarakhand')
    ap.add_argument('--per-junction', type=int, default=1, help='gantries on approaches of the same junction')
    ap.add_argument('--spacing', type=float, default=400.0)
    ap.add_argument('--between-r', type=float, default=8.0, help='a junction with >= 3 arms and a pad radius >= this (m) may not lie on the road between the gantry and the junction it announces (0 = off)')
    ap.add_argument('--k', type=float, default=GK)
    ap.add_argument('--no-buildings', action='store_true')
    ap.add_argument('--dry', action='store_true', help='plan and report, write nothing')
    ap.add_argument('--explore', action='store_true', help='print every candidate with its score and exit')
    ap.add_argument('--top', type=int, default=80, help='--explore: how many candidates to print')
    ap.add_argument('--diag', default=None, help='--explore: also list the failed candidates of this city (name part) with the failure reasons')
    return ap.parse_args(argv)


# ================================================================================ boards from the kit
def plan_boards(kit, dests, span, c0, bilingual, K):
    """Splits the lines into the left board (L, UL) and the right board (U, UR, R); one board only if every line is on the same side. Each board = the kit layout of its lines (layout_dir), scaled by K;
    the boards are centred on y = c0 (0 = the road centre line, -width / 4 = the approaching carriageway of a dual road) and shrink (K 1.5 -> 1.2) until they fit between the legs.
    Returns (boards, K) or None. board = dict(side, cu, w, h, rec (kit layout), plate, dests)."""
    left = [d for d in dests if side_of(d['arrow']) == 'left']
    right = [d for d in dests if side_of(d['arrow']) == 'right']
    groups = [('left', left), ('right', right)] if (left and right) else [('single', left or right)]
    recs = []
    for side, g in groups:
        r = lay.layout_dir(kit, [dict(name=d['name'], km=d['km'], arrow=d['arrow'], hi=d.get('hi')) for d in g], bilingual)
        if r is None: return None
        plate = r['frame'].replace('_Frame_', '_Plate_')
        if not any(p['mesh'] == plate for p in kit.plates): return None
        recs.append((side, g, r, plate))
    while True:
        if len(recs) == 2:
            W = (recs[0][2]['w'] + recs[1][2]['w']) * K + BOARD_GAP
            cus = [c0 - W / 2 + recs[0][2]['w'] * K / 2, c0 + W / 2 - recs[1][2]['w'] * K / 2]
        else:
            W = recs[0][2]['w'] * K; cus = [c0]
        if abs(c0) + W / 2 <= span / 2 - EDGE_ROOM or K <= 1.2 + 1e-9: break
        K = round(K - 0.05, 3)
    if abs(c0) + W / 2 > span / 2 - EDGE_ROOM: return None
    boards = [dict(side=side, cu=round(cu, 3), w=round(r['w'] * K, 3), h=round(r['h'] * K, 3), rec=r, plate=plate, dests=g) for (side, g, r, plate), cu in zip(recs, cus)]
    return boards, K


def gantry_instances(g, kit, gk):
    """All instance rows of one gantry: [(mesh, [x, y, z, yaw, sx, sy, sz])]. g: dict with x, y, z (ground at the road centre), yaw, span, c0, K, boards, legs [(x, y, ground z)]."""
    th = math.radians(g['yaw']); c, s = math.cos(th), math.sin(th)          # f = (c, s), rt = (s, -c)
    x0, y0, zc = g['x'], g['y'], g['z']; K = g['K']
    hmax = max(b['h'] for b in g['boards'])
    z_bt = zc + gc.BOARD_BOTTOM + hmax                                       # the common top edge of the boards
    z_bc = z_bt + gc.HANG                                                    # bottom chord axis = pivot of the truss
    out = []
    def row(x, y, z, sx=1.0, sy=1.0, sz=1.0): return [round(x, 3), round(y, 3), round(z, 3), round(g['yaw'], 2), round(sx, 4), round(sy, 4), round(sz, 4)]
    # legs: pivot at the ground line of each leg, scaled in z to reach the truss
    for (lx, ly, lz) in g['legs']:
        top = z_bc + LEG_TOP
        out.append((MESH_LEG, row(lx, ly, lz, 1.0, 1.0, (top - lz) / gk['leg_h0'])))
    out.append((truss_mesh(g['span']), row(x0, y0, z_bc)))
    xp = BACK_X - 0.085 * K                                                  # plate pivot (centre of its bottom edge): back plane 0.085 K behind the face
    for b in g['boards']:
        zp = z_bt - b['h']
        px = x0 + xp * c + b['cu'] * s; py = y0 + xp * s - b['cu'] * c
        out.append((b['plate'], row(px, py, zp, K, K, K)))
        r = b['rec']
        for p in r['parts']:                                                 # kit parts: u along the board, v above the board bottom, uniform scale
            u = p['u'] * K; v = (p['v'] - r['bottom']) * K
            out.append((p['mesh'], row(px + kit.off * K * c + u * s, py + kit.off * K * s - u * c, zp + v, p['s'] * K, p['s'] * K, p['s'] * K)))
        ys = [b['cu'] - b['w'] / 2 + CLAMP_INSET, b['cu'] + b['w'] / 2 - CLAMP_INSET] if b['w'] <= 5.2 else [b['cu'] - b['w'] / 2 + CLAMP_INSET, b['cu'], b['cu'] + b['w'] / 2 - CLAMP_INSET]
        for yc in ys:
            out.append((MESH_CLAMP, row(x0 + yc * s, y0 - yc * c, z_bc)))
    return out


# ================================================================================ main
def run(argv):
    t0 = time.time()
    try: sys.stdout.reconfigure(encoding='utf-8', errors='replace')
    except Exception: pass
    a = parse_args(argv)
    if a.tag:
        n_ = os.path.join(WORK, 'scratch', 'uk_out', a.tag, 'net_prepared.json'); g_ = os.path.join(WORK, 'scratch', 'uk_out', a.tag, 'carved.r16')
        if os.path.exists(n_) and os.path.exists(g_): a.net = a.net or n_; a.ground = a.ground or g_
    if not (a.net and a.ground): raise SystemExit('--net and --ground (or --tag) are required')
    a.osm = a.osm or os.path.join(ROOT, 'Data', 'Raw', 'osm', a.region)
    out = a.out or os.path.join(ROOT, 'Data', 'Regions', a.region)
    man_path = a.manifest or os.path.join(out, 'signs_manifest.json')
    for f in (a.net, a.ground, a.osm, man_path):
        if not os.path.exists(f): raise SystemExit('not found: ' + f)
    region = gsm.load_region(a.regions, a.region)
    kit = lay.Kit(a.kit)
    man = json.load(open(man_path, encoding='utf-8'))
    signs = man['signs']
    a.signs_info = dict(path=man_path, generated=man.get('generated'), n=len(signs))          # goes into gantry_report.json: which roadside signs the gantries were placed against
    ovp =os.path.join(os.path.dirname(a.regions), a.region, 'signs_overrides.json')
    overrides = json.load(open(ovp, encoding='utf-8')) if os.path.exists(ovp) else {}
    places = gsm.Places(region, a.osm, a.osm if gsm.osm_files(a.osm, ('admin',)) else None, overrides)
    net = sl.Net(a.net, None, defer_refs=True)
    net.inherit_refs()
    net.bridge_gaps()
    cand = [dict(p, importance=p['importance'], type=p['type']) for p in places.all if p['importance'] <= 3]
    att = sl.attach_places(net, cand)
    cache_path = os.path.join(out, 'hindi_cache.json')
    cache = json.load(open(cache_path, encoding='utf-8')) if os.path.exists(cache_path) else {}
    kit_words = set(kit.words)
    new_words = {}                                    # key -> shaped outline (px at em 100) of a Hindi word that is not in the kit yet: Tools/blender/make_gantry_kit.py builds them into GantryKit
    for x in att:
        hi = x['p'].get('hi')
        k = gsm.hindi_key(x['name'], hi) if hi else None
        x['hi_key'] = None
        if k and k in kit_words: x['hi_key'] = k
        elif k and k in cache:
            kit.words[k] = gsm.word_entry(k, cache[k]); x['hi_key'] = k; x['new_word'] = True
    planner = gsm.Planner(net, att, region)
    planner.min_main_exits = 1
    ground = sl.Ground(a.ground)
    rivers = a.rivers or gsm.find_generated(a.region, '_rivers.json'); lakes = a.lakes or gsm.find_generated(a.region, '_lakes.json')
    water = sl.Water(rivers, lakes)
    gp = gc.GantryPlacer(net, ground, signs, water)
    gc.GANTRY_SPACING = a.spacing
    gc.BETWEEN_R = a.between_r if a.between_r > 0 else None
    bpath =os.path.join(os.path.dirname(a.regions), a.region, 'villages_instances.json')
    if not a.no_buildings and os.path.exists(bpath):
        vi = json.load(open(bpath, encoding='utf-8'))
        bxy = np.array([[r[0], r[1]] for rows in vi.values() for r in rows])
        gp.set_obstacles(bxy, BUILDING_CLEAR)
        log('buildings: %d (legs keep %.0f m from their centres)' % (len(bxy), BUILDING_CLEAR))
    km_f = region.h / 1000.0 * region.km_scale
    cities = [dict(name=p['name'], x=p['x'], y=p['y'], core=gsm.fold(p['name']) in CORE_CITIES) for p in places.all
              if p['importance'] == 1 and region.inside(p['x'], p['y'], 200.0) and (gsm.fold(p['name']) in CORE_CITIES or gsm.fold(p['name']) in OTHER_CITIES)]
    log('gantry cities: %d (%d core: %s)' % (len(cities), sum(1 for c in cities if c['core']), ', '.join(c['name'] for c in cities if c['core'])))
    side_of_road = {(s_['junction'], s_['road']): s_ for s_ in signs if s_['type'] == 'dir'}              # the roadside board of an approach, if it got one
    # ---------------------------------------------------------------- candidates: the planned approaches on NH / SH of every junction near a city (the plan of gen_sign_manifest.py: nearest town of every exit + the big city beyond)
    cands = []; stats = collections.Counter()
    jx = np.array([[j['x'], j['y']] for j in net.J]); cxy = np.array([[c['x'], c['y']] for c in cities])
    dmat = np.hypot(jx[:, None, 0] - cxy[None, :, 0], jx[:, None, 1] - cxy[None, :, 1])
    rad = np.array([a.radius if c['core'] else a.radius_other for c in cities])
    ratio = dmat / rad[None, :]                                  # the city a junction belongs to: the one it is nearest to relative to that city's radius
    near_i = ratio.argmin(axis=1); near_d = dmat[np.arange(len(jx)), near_i]
    for J in np.where(ratio.min(axis=1) <= 1.0)[0]:
        J = int(J); jn = net.J[J]
        arms_all = [tuple(x) for x in jn['arms']]
        if len(arms_all) < 3 or not any(net.roads[u]['cls'] <= 2 for u, s_ in arms_all): continue
        if not any(net.roads[u]['cls'] <= 1 for u, s_ in arms_all) and sum(1 for u, s_ in arms_all if net.roads[u]['cls'] <= 2) < 3: continue
        arms, via = planner.junction_matrix(J)
        for ia, A in enumerate(arms):
            if net.roads[A[0]]['cls'] > 1: continue
            if not gsm.arm_ok(net, J, A[0], A[1]): stats['junction arm far from its road end'] += 1; continue
            lines = planner.plan_direction(J, ia, arms, via)
            stats['approaches considered'] += 1
            if not lines: stats['no plan'] += 1; continue
            cands.append(dict(J=J, A=A, city=cities[int(near_i[J])], dc=float(near_d[J]), lines0=lines, sign=side_of_road.get((J, A[0]))))
    log('junction approaches near a city with a plan: %d (%d have a roadside board)' % (len(cands), sum(1 for c in cands if c['sign'])))
    found = []; fails = []
    for k, c in enumerate(cands):
        J = c['J']; jn = net.J[J]
        ch = gc.build_chain(sl, net, J, c['A'], 420.0)
        if ch is None: stats['no chain'] += 1; continue
        gp.fail.clear(); gp.placed = []
        sp = gp.search(ch)
        if sp is None:
            top = gp.fail.most_common(3)
            stats['no spot: ' + (top[0][0] if top else 'none')] += 1
            fails.append((c['city']['name'], c['dc'], J, net.roads[c['A'][0]]['ref'], [t[0] for t in top], c['lines0'][0]['name'], (jn['x'], jn['y'])))
            continue
        ls = []
        for d_ in c['lines0']:
            gm = sp['s'] + d_['dist']
            straight = math.hypot(att[d_['pi']]['p']['x'] - sp['x'], att[d_['pi']]['p']['y'] - sp['y'])
            capped = gm > sl.DETOUR_CAP * straight and straight > 20.0
            if capped: gm = sl.DETOUR_CAP * straight
            km = gm * km_f
            if km < sl.MIN_LINE_KM: continue
            ls.append(dict(name=d_['name'], name_hi=att[d_['pi']]['p'].get('hi'), hi=att[d_['pi']].get('hi_key'), km=max(1, int(round(km))), arrow=d_['arrow'], imp=d_['imp'],
                           km_route=round((sp['s'] + d_['dist']) * km_f, 1), capped=bool(capped), place=att[d_['pi']]['p']['id'], exit=list(d_['exit'])))
        if len({tuple(l['exit']) for l in ls}) < 2: stats['fewer than two exits at the gantry'] += 1; continue
        if c['sign'] is not None:
            same = [l['name'] for l in ls] == [d_['name'] for d_ in c['sign']['dests']] and [l['arrow'] for l in ls] == [d_['arrow'] for d_ in c['sign']['dests']]
            stats['lines equal to the roadside board' if same else 'lines differ from the roadside board'] += 1
        r_ = net.roads[sp['uid']]
        width = r_['width']; dual = width >= 10.0
        jsz = gc.junction_size(net, J)
        score = 2.0 * sum(1 for l in ls if l['imp'] == 1) + 0.5 * len(ls) + jsz + 0.12 * min(jn.get('r', 0.0), 25.0) + (1.5 if dual else 0.0) + (3.0 if c['city']['core'] else 0.0) - 0.004 * c['dc']
        found.append(dict(c, spot=sp, lines=ls, score=score, width=width, dual=dual, ref=net.roads[c['A'][0]]['ref'], jsz=jsz))
        if (k + 1) % 100 == 0: log('  %d / %d candidates searched, %d with a spot (%.0f s)' % (k + 1, len(cands), len(found), time.time() - t0))
    log('candidates with a valid gantry spot: %d of %d' % (len(found), len(cands)))
    found.sort(key=lambda f: -f['score'])
    if a.explore:
        for f in found[:a.top]:
            print('%6.2f  %-10s %5.0f m  J%-6d %-8s S=%.1f s=%5.1f %s %s %s' % (f['score'], f['city']['name'], f['dc'], f['J'], f['ref'], f['spot']['S'], f['spot']['s'], 'dual' if f['dual'] else '    ',
                                                                              'board' if f['sign'] else '     ', ' | '.join('%s %d %s' % (l['name'], l['km'], l['arrow']) for l in f['lines'])))
        print(dict(stats))
        if a.diag:
            dc_ = next((c for c in cities if a.diag.lower() in c['name'].lower()), None)
            for f_ in sorted(fails, key=lambda t: (t[0], t[1])):
                dd_ = math.hypot(f_[6][0] - dc_['x'], f_[6][1] - dc_['y']) if dc_ else 0.0
                if dc_ and dd_ < a.radius: print('FAIL near %-10s %5.0f m (assigned %-10s) J%-6d %-8s %s  [%s]' % (dc_['name'], dd_, f_[0], f_[2], f_[3], f_[5], '; '.join(f_[4])))
        return found
    # ---------------------------------------------------------------- selection
    chosen = []; per_city = collections.Counter()
    for f in found:
        if len(chosen) >= a.max: break
        cn = f['city']['name']
        cap = a.per_city if f['city']['core'] else 1
        if per_city[cn] >= cap: continue
        if any(math.hypot(f['spot']['x'] - g['spot']['x'], f['spot']['y'] - g['spot']['y']) < a.spacing for g in chosen): continue
        if sum(1 for g in chosen if g['J'] == f['J']) >= a.per_junction: continue
        chosen.append(f); per_city[cn] += 1
    log('chosen: %d gantries in %d cities' % (len(chosen), len(per_city)))
    return run_output(a, region, kit, net, ground, signs, chosen, stats, found, t0, out, kit_words, cache)


def run_output(a, region, kit, net, ground, signs, chosen, stats, found, t0, out, kit_words, cache):
    gk_path = os.path.join(a.gantry_kit, 'gantry_kit_manifest.json')
    gk = json.load(open(gk_path, encoding='utf-8')) if os.path.exists(gk_path) else dict(leg_h0=LEG_H0)
    gantries = []; inst = collections.defaultdict(list)
    for n, f in enumerate(chosen):
        sp = f['spot']; ls = f['lines']
        n_hi = sum(1 for l in ls if l.get('hi'))
        bil = n_hi >= max(1, math.ceil(0.5 * len(ls)))                  # Hindi above English when at least half of the lines have a Hindi word (the roadside rule asks for 2 / 3 = all of 3); a line without one shows English only
        c0 = -f['width'] / 4.0 if f['dual'] else 0.0
        pb = plan_boards(kit, ls, sp['S'], c0, bil, a.k)
        if pb is None and bil: pb = plan_boards(kit, ls, sp['S'], c0, False, a.k); bil = False
        if pb is None: stats['boards do not fit'] += 1; continue
        boards, K = pb
        legs = []
        for P in (sp['PL'], sp['PR']):
            legs.append((float(P[0]), float(P[1]), float(ground.at(P[0], P[1]))))
        rec_ = dict(x=sp['x'], y=sp['y'], z=sp['z'], yaw=sp['yaw'], span=sp['S'], K=K, boards=boards, legs=legs)
        rows = gantry_instances(rec_, kit, gk)
        for m, r in rows: inst[m].append(r)
        hmax = max(b['h'] for b in boards)
        gid = 'G%04d' % (len(gantries) + 1)
        gantries.append(dict(id=gid, type='gantry', x=round(sp['x'], 2), y=round(sp['y'], 2), z=round(sp['z'], 2), yaw_deg=round(sp['yaw'], 2), span=sp['S'], road=sp['uid'], approach_road=f['A'][0], ref=f['ref'],
                             junction=f['J'], before_m=round(sp['s'], 1), road_width=f['width'], dual=bool(f['dual']), board_centre=round(c0, 2), board_scale=K, bilingual=bil,
                             clear_m=gc.BOARD_BOTTOM, clear_road_m=round(gc.BOARD_BOTTOM - gc.ROAD_SINK, 2), height_m=round(gc.BOARD_BOTTOM + hmax + gc.HANG + gc.TRUSS_H + 0.07, 2),
                             truss=truss_mesh(sp['S']), truss_z=round(sp['z'] + gc.BOARD_BOTTOM + hmax + gc.HANG, 3),
                             legs=[[round(l[0], 3), round(l[1], 3), round(l[2], 3)] for l in legs], z_road=round(sp['zroad'], 2), turn_deg=round(sp['turn'], 1),
                             city=f['city']['name'], city_dist_m=round(f['dc']), score=round(f['score'], 2), repeats=(f['sign']['id'] if f['sign'] else None), repeats_lines=(f['sign']['lines'] if f['sign'] else None),
                             lines=['%s %d km' % (l['name'], l['km']) for b in boards for l in b['dests']], dests=ls,
                             boards=[dict(side=b['side'], cu=b['cu'], w=b['w'], h=b['h'], plate=b['plate'], lines=['%s %d km' % (l['name'], l['km']) for l in b['dests']]) for b in boards],
                             instances=len(rows)))
    for g in gantries:
        log('  %s %-10s %4.0f m  J%-6d %-8s S=%.1f s=%5.1f K=%.2f %s %s  %s%s' % (g['id'], g['city'], g['city_dist_m'], g['junction'], g['ref'], g['span'], g['before_m'], g['board_scale'], 'dual' if g['dual'] else '    ',
                                                                           'bilingual' if g['bilingual'] else 'english  ', ' | '.join(g['lines']), '   (repeats %s)' % g['repeats'] if g['repeats'] else ''))
    spans = sorted({g['span'] for g in gantries})
    used_new = sorted({d['hi'] for g in gantries for d in g['dests'] if d.get('hi') and d['hi'] not in kit_words})
    report = dict(region=a.region, gantries=len(gantries), hindi_words_new=len(used_new), cities=dict(collections.Counter(g['city'] for g in gantries)), spans=spans, instances=sum(len(v) for v in inst.values()), meshes=len(inst),
                  candidates_with_spot=len(found), stats=dict(stats), seconds=round(time.time() - t0),
                  params=dict(max=a.max, per_city=a.per_city, radius=a.radius, spacing=a.spacing, K=a.k, between_r=a.between_r),
                  inputs=dict(net=a.net, ground=a.ground, signs=getattr(a, 'signs_info', None)))
    log(json.dumps(report, ensure_ascii=False))
    if a.dry: return gantries
    os.makedirs(out, exist_ok=True)
    json.dump(dict(region=a.region, generated=time.strftime('%Y-%m-%d %H:%M'), net=a.net, ground=a.ground, kit='SignKit', gantry_kit='GantryKit', count=len(gantries), gantries=gantries),
              open(os.path.join(out, 'gantry_manifest.json'), 'w', encoding='utf-8'), ensure_ascii=False, indent=0)
    json.dump(inst, open(os.path.join(out, 'gantry_instances.json'), 'w', encoding='utf-8'))
    json.dump({k: cache[k] for k in used_new}, open(os.path.join(out, 'gantry_hindi_words.json'), 'w', encoding='utf-8'), ensure_ascii=False)
    json.dump(dict(spans=spans, truss_h=gc.TRUSS_H, hang=gc.HANG, leg_sink=gc.LEG_SINK, leg_h0=LEG_H0, leg_top=round(LEG_TOP, 3), back_x=BACK_X, clamp_inset=CLAMP_INSET),
              open(os.path.join(out, 'gantry_kit_spec.json'), 'w', encoding='utf-8'), indent=0)
    json.dump(report, open(os.path.join(out, 'gantry_report.json'), 'w', encoding='utf-8'), ensure_ascii=False, indent=1)
    return gantries


if __name__ == '__main__':
    run(sys.argv[1:])
