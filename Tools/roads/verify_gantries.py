"""Independent check of kumaon_signs_gantry.json against the network, the carved ground and the exported meshes (offline). Does NOT use the search code of place_gantries.py.
    python -I verify_gantries.py [gantry.json] [signs.json] [meshes_report.json]
For every gantry (frame: face f = (cos yaw, sin yaw), travel t = -f, driver's left = (ty, -tx), legs at +-span/2 across the road from the pivot):
  frame      the pivot lies on a road centre line (class NH / SH) and the road runs along the face axis; the legs in the file are where the frame puts them; the FBX exists; the instances file agrees
  edge3      EVERY point of both leg footprints (0.6 m squares: corners, edge middles, centre, ring) keeps >= 3.0 m from the edge (centre line distance - width / 2 - shoulder) of EVERY road, pads as discs
  structure  the span (and so pivot and both legs) keeps >= 12 m from every bridge / tunnel centre line
  ground     z = carved ground at the road centre; both legs on the carved ground (z in the file, ring variation), not in a cut face (ground at the leg <= road-edge ground + 1.0), not on a drop (>= -1.6),
             buried at least 0.4 m (the legs reach 2 m below the pivot), the two legs within 1.3 m of each other in height (the rule of the two posts of a roadside board)
  water      no river (edge clearance >= 1.5 m unless the road itself is in the river band) and no lake under either leg
  straight   the road turns < 15 deg over 40 m (largest heading difference of four 10 m chords of the road's own centre line)
  others     no other road edge, junction pad (any, also 2-arm) or sign (board edge) within 15 m of the span; no two gantries closer than 250 m
  approach   the gantry stands 150-260 m before its junction along the road (walked from the junction), the face points back at the approaching traffic (within 3 deg of the road axis);
             extra rules of this kit: the road goes on >= 150 m behind the gantry (no stub), and the road 40-120 m before it runs within 40 deg of the gantry axis (seen from afar)
  clearance  (needs the meshes report written by Tools/blender/make_road_gantry.py) lowest board edge and lowest metal between the legs >= 5.5 m over the ROAD SURFACE (ground z + 0.45 sink -> road z of the
             network at the pivot), legs reach 2 m below the pivot, leg axes at +-span/2, <= 1500 triangles, 3 material slots, board face +X, board UV in 0..1
  replaces   the roadside board named in 'replaces' exists in kumaon_signs.json (dir board of the same junction), no board is replaced twice
Prints the violations per rule; the last line says how many in total."""
import json, math, os, sys
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import place_signs as ps
import place_gantries as pg                 # only the road chain helper (walk from the junction, touching road ends joined): the checks below are written here

GEN = ps.GEN
gpath = sys.argv[1] if len(sys.argv) > 1 else GEN + '/kumaon_signs_gantry.json'
spath = sys.argv[2] if len(sys.argv) > 2 else GEN + '/kumaon_signs.json'
mpath = sys.argv[3] if len(sys.argv) > 3 else GEN + '/kumaon_signs_gantry_meshes.json'
FURN = ps.ROOT + '/HimalayanTruckSim/Data/Furniture'

EDGE_RULE = 3.0; STRUCT_RULE = 12.0; OTHER_RULE = 15.0; TURN_RULE = 15.0; SPACING_RULE = 250.0
AHEAD_RULE = (150.0, 260.0); CLEAR_RULE = 5.5; SINK = 0.45; TRI_RULE = 1500
LEG_HALF = 0.30

net = ps.Net(ps.ROOT + '/scratch/dev_out/net_prepared_r18.json', ps.GEN + '/kumaon_roads.json')
ground = ps.Ground(ps.ROOT + '/scratch/dev_out/carved_r18.r16')
water = ps.Water()
G = json.load(open(gpath))
signs = json.load(open(spath))
inst = json.load(open(gpath.replace('kumaon_signs_gantry.json', 'kumaon_signs_gantry_instances.json')))
meshes = {m['name']: m for m in json.load(open(mpath))} if os.path.exists(mpath) else {}
SA, SB, SH, SU = net.SA, net.SB, net.SH, net.SU
struct_seg = np.array([u >= 0 and net.roads[int(u)]['struct'] for u in SU])
bad = {k: [] for k in ('frame', 'edge3', 'structure', 'ground', 'water', 'straight', 'others', 'approach', 'clearance', 'replaces')}
info = {k: [] for k in ('edge', 'turn', 'struct', 'other', 'ahead', 'toe', 'clear', 'dz')}


# ---------------------------------------------------------------- geometry (own implementation)
def pt_seg_dist(p, a, b):
    """distance of the points p (n, 2) to the segments a[k]-b[k] -> (n, m)."""
    ab = b - a; L2 = np.maximum((ab ** 2).sum(1), 1e-12)
    t = np.clip(((p[:, None, :] - a[None]) * ab[None]).sum(2) / L2[None], 0, 1)
    q = a[None] + t[..., None] * ab[None]
    return np.sqrt(((p[:, None, :] - q) ** 2).sum(2))


def seg_seg_dist(p0, p1, a, b):
    """distance of the segment p0-p1 to the segments a[k]-b[k]: 0 if they cross, else the smallest endpoint distance."""
    d = np.minimum(np.minimum(pt_seg_dist(p0[None], a, b)[0], pt_seg_dist(p1[None], a, b)[0]),
                   np.minimum(pt_seg_dist(a, p0[None], p1[None])[:, 0], pt_seg_dist(b, p0[None], p1[None])[:, 0]))
    r = p1 - p0
    def cr(u, v): return u[..., 0] * v[..., 1] - u[..., 1] * v[..., 0]
    s1 = cr(r[None], a - p0[None]); s2 = cr(r[None], b - p0[None])
    e = b - a
    s3 = cr(e, p0[None] - a); s4 = cr(e, p1[None] - a)
    d[(s1 * s2 < 0) & (s3 * s4 < 0)] = 0.0
    return d


def near_segments(c, R):
    """indices of the network segments whose bounding box (plus their half width) comes within R of the point c"""
    x0 = np.minimum(SA[:, 0], SB[:, 0]) - SH; x1 = np.maximum(SA[:, 0], SB[:, 0]) + SH
    y0 = np.minimum(SA[:, 1], SB[:, 1]) - SH; y1 = np.maximum(SA[:, 1], SB[:, 1]) + SH
    return np.where((x1 >= c[0] - R) & (x0 <= c[0] + R) & (y1 >= c[1] - R) & (y0 <= c[1] + R))[0]


def road_polyline_window(uid, arc, half_len):
    """points of road uid between arc - half_len and arc + half_len (clipped to the road): (n, 2) and how much of the window exists."""
    r = net.roads[uid]; P = r['P']; cum = r['cum']
    a0 = max(0.0, arc - half_len); a1 = min(r['len'], arc + half_len)
    s = np.arange(a0, a1 + 1e-9, 1.0)
    pts = np.stack([np.interp(s, cum, P[:, 0]), np.interp(s, cum, P[:, 1])], 1)
    return pts, (a1 - a0)


def heading_spread(pts):
    """largest heading difference (deg) between four consecutive chords that together span the polyline"""
    n = len(pts)
    idx = np.linspace(0, n - 1, 5).round().astype(int)
    ch = pts[idx[1:]] - pts[idx[:-1]]
    h = np.degrees(np.arctan2(ch[:, 1], ch[:, 0]))
    dh = np.abs((h[:, None] - h[None] + 180.0) % 360.0 - 180.0)
    return float(dh.max())


# ---------------------------------------------------------------- the checks
others_xy = []
for gi, g in enumerate(G):
    tag = (gi, g['mesh'][19:60])
    th = math.radians(g['yaw_deg']); f = np.array([math.cos(th), math.sin(th)]); t = -f; left = np.array([t[1], -t[0]])
    S = g['w']; c = np.array([g['x'], g['y']])
    PL = c + left * S / 2; PR = c - left * S / 2
    # ---- frame
    ok = True
    if g['type'] != 'gantry': ok = False
    if not os.path.exists(FURN + '/' + g['mesh'] + '.fbx'): bad['frame'].append(tag + ('FBX missing',)); ok = False
    if [round(g['x'], 2), round(g['y'], 2), round(g['z'], 2), round(g['yaw_deg'], 1)] not in [[round(v, 2) if k < 3 else round(v, 1) for k, v in enumerate(r)] for r in inst.get(g['mesh'], [])]:
        bad['frame'].append(tag + ('not in the instances file',)); ok = False
    for leg, P in zip(g['legs'], (PL, PR)):
        if math.hypot(leg[0] - P[0], leg[1] - P[1]) > 0.06: bad['frame'].append(tag + ('leg position differs from the frame', leg[:2], P.round(2).tolist())); ok = False
    near = near_segments(c, 60.0)
    roadseg = near[(SU[near] >= 0)]
    d = pt_seg_dist(c[None], SA[roadseg], SB[roadseg])[0]
    order = np.argsort(d)
    own_k = None
    for kk in order:
        u = int(SU[roadseg[kk]])
        if net.roads[u]['cls'] <= 1 and d[kk] < 0.4: own_k = int(roadseg[kk]); break
    if own_k is None:
        bad['frame'].append(tag + ('pivot is not on a NH / SH centre line (nearest %.2f m)' % float(d.min()),)); continue
    uid = int(SU[own_k]); road = net.roads[uid]
    tan = SB[own_k] - SA[own_k]; tan = tan / max(np.hypot(*tan), 1e-9)
    ang = math.degrees(math.acos(min(1.0, abs(float(tan @ f)))))
    if ang > 8.0: bad['frame'].append(tag + ('road is not along the face axis: %.1f deg' % ang,))
    half = road['width'] * 0.5 + ps.SHOULDER[road['cls']]
    first = net.first_seg[uid]; k0 = own_k - first
    tt = float(np.clip(((c - SA[own_k]) @ (SB[own_k] - SA[own_k])) / max(float((SB[own_k] - SA[own_k]) @ (SB[own_k] - SA[own_k])), 1e-12), 0, 1))
    arc = float(road['cum'][k0] + tt * (road['cum'][k0 + 1] - road['cum'][k0]))
    zroad = float(road['P'][k0, 2] + tt * (road['P'][k0 + 1, 2] - road['P'][k0, 2]))
    # ---- edge3: footprint points (0.6 m square around each leg axis, aligned with the road)
    off = [(sx * LEG_HALF, sy * LEG_HALF) for sx in (-1, -0.5, 0, 0.5, 1) for sy in (-1, -0.5, 0, 0.5, 1)]
    foot = {}
    for nm, P in (('L', PL), ('R', PR)):
        foot[nm] = np.array([P + t * a + left * b for (a, b) in off])
    big = near_segments(c, 70.0)
    mn = 1e9
    for nm in ('L', 'R'):
        dd = pt_seg_dist(foot[nm], SA[big], SB[big]) - SH[big][None]
        mn = min(mn, float(dd.min()))
    info['edge'].append(mn)
    if mn < EDGE_RULE - 1e-6: bad['edge3'].append(tag + (round(mn, 2),))
    # ---- structure
    sidx = big[struct_seg[big]]
    ms = float(seg_seg_dist(PL, PR, SA[sidx], SB[sidx]).min()) if len(sidx) else 1e9
    info['struct'].append(min(ms, 999.0))
    if ms < STRUCT_RULE - 1e-6: bad['structure'].append(tag + (round(ms, 1),))
    # ---- ground
    zc = float(ground.at(c[0], c[1]))
    if abs(zc - g['z']) > 0.06: bad['ground'].append(tag + ('z differs from the carved ground at the centre', round(zc, 2), g['z']))
    legz = {}
    for nm, P, sgn, leg in (('L', PL, +1.0, g['legs'][0]), ('R', PR, -1.0, g['legs'][1])):
        zf = ground.at(foot[nm][:, 0], foot[nm][:, 1])
        ze = float(ground.at(c[0] + left[0] * sgn * (half + 0.3), c[1] + left[1] * sgn * (half + 0.3)))
        if zf.max() - zf.min() > 0.8: bad['ground'].append(tag + (nm, 'ground uneven under the leg', round(float(zf.max() - zf.min()), 2)))
        if zf.max() - ze > ps.VERGE_ABOVE + 1e-6: bad['ground'].append(tag + (nm, 'cut face', round(float(zf.max() - ze), 2)))
        if ze - zf.min() > ps.VERGE_BELOW + 1e-6: bad['ground'].append(tag + (nm, 'drop', round(float(ze - zf.min()), 2)))
        if zc - zf.min() > 2.0 - 0.4 + 1e-6: bad['ground'].append(tag + (nm, 'leg not buried 0.4 m', round(float(zc - zf.min()), 2)))
        if abs(float(zf.mean()) - leg[2]) > 0.12: bad['ground'].append(tag + (nm, 'leg z in the file', leg[2], round(float(zf.mean()), 2)))
        info['dz'].append(float(zf.mean() - zc))
        legz[nm] = float(zf.mean())
    if abs(legz['L'] - legz['R']) > ps.FOOT_DIFF_MAX + 1e-6: bad['ground'].append(tag + ('the two legs differ in height', round(abs(legz['L'] - legz['R']), 2)))
    # ---- water
    rr = water.river_clearance(c[None])
    for nm in ('L', 'R'):
        rv = water.river_clearance(foot[nm])
        if rv < min(ps.WATER_CLEAR, rr + 0.5) - 1e-6 or water.in_lake([tuple(p) for p in foot[nm]]): bad['water'].append(tag + (nm, round(rv, 1), round(rr, 1)))
    # ---- the approach road: walk from the junction along the approach road (through the road ends that continue straight), find the pivot on that chain
    J = g['junction']; jn = net.J[J]
    arms = [tuple(a) for a in jn['arms'] if a[0] == g['approach_road']]
    best = None
    for A in arms:
        ch = pg.build_chain(net, J, A, 420.0)
        dd = np.hypot(*(ch.P[:, :2] - c[None]).T); i = int(dd.argmin())
        if best is None or dd[i] < best[0]: best = (float(dd[i]), i, ch)
    chain_ok = best is not None and best[0] <= 0.3
    if not chain_ok:
        bad['approach'].append(tag + ('pivot is not on the approach road chain', None if best is None else round(best[0], 2)))
    else:
        dd, i, ch = best
        s_ahead = float(ch.u[-1] - ch.u[i])
        info['ahead'].append(s_ahead)
        if not (AHEAD_RULE[0] - 1.0 <= s_ahead <= AHEAD_RULE[1] + 1.0): bad['approach'].append(tag + ('station before the junction', round(s_ahead, 1)))
        if abs(s_ahead - g['before_m']) > 2.5: bad['approach'].append(tag + ('before_m in the file', g['before_m'], round(s_ahead, 1)))
        a_ = ch.P[max(i - 5, 0), :2]; b_ = ch.P[min(i + 5, len(ch.P) - 1), :2]
        trav = (b_ - a_) / max(np.hypot(*(b_ - a_)), 1e-9)                 # travel direction toward the junction
        toe = math.degrees(math.acos(float(np.clip(trav @ t, -1, 1))))
        info['toe'].append(toe)
        if toe > 3.0: bad['approach'].append(tag + ('face is not back along the road', round(toe, 1)))
        if float((np.array([jn['x'], jn['y']]) - c) @ t) <= 0: bad['approach'].append(tag + ('the junction is behind the gantry',))
        # extra rules of this kit: the road goes on >= 150 m behind the gantry, and the road 40-120 m before it is within 40 deg of the gantry axis (seen from afar)
        if float(ch.u[i]) < 150.0 - 1.0: bad['approach'].append(tag + ('the road ends %.0f m behind the gantry' % float(ch.u[i]),))
        else:
            ua = float(ch.u[i])
            a_ = np.array([np.interp(ua - 120.0, ch.u, ch.P[:, 0]), np.interp(ua - 120.0, ch.u, ch.P[:, 1])]); b_ = np.array([np.interp(ua - 40.0, ch.u, ch.P[:, 0]), np.interp(ua - 40.0, ch.u, ch.P[:, 1])])
            sight = math.degrees(math.acos(float(np.clip(((b_ - a_) / max(np.hypot(*(b_ - a_)), 1e-9)) @ t, -1, 1))))
            info.setdefault('sight', []).append(sight)
            if sight > 40.0 + 1e-6: bad['approach'].append(tag + ('bend before the gantry: road 40-120 m before it is %.0f deg off the axis' % sight,))
    # ---- straight: the road's own centre line (the chain), 20 m each way, four 10 m chords
    if chain_ok:
        u_p = float(ch.u[i])
        if u_p - 20.0 < ch.u[0] or u_p + 20.0 > ch.u[-1]: bad['straight'].append(tag + ('the chain is shorter than the 40 m window',))
        else:
            uu = np.arange(u_p - 20.0, u_p + 20.0 + 1e-9, 1.0)
            pts = np.stack([np.interp(uu, ch.u, ch.P[:, 0]), np.interp(uu, ch.u, ch.P[:, 1])], 1)
            sp = heading_spread(pts)
            info['turn'].append(sp)
            if sp >= TURN_RULE: bad['straight'].append(tag + (round(sp, 1),))
    # ---- others: every road segment that is not the carriageway under the span (lies along the chain within +-80 m), every pad (also 2-arm), every sign
    dsp = seg_seg_dist(PL, PR, SA[big], SB[big]) - SH[big]
    worst = 1e9
    if chain_ok:
        w = (ch.u >= u_p - 100.0) & (ch.u <= u_p + 100.0)
        wi = np.where(w)[0]
        CA = ch.P[wi[:-1], :2]; CB = ch.P[wi[1:], :2]
    for j, kk in enumerate(big):
        u = int(SU[kk])
        if u >= 0 and chain_ok:
            e = pt_seg_dist(np.array([SA[kk], SB[kk]]), CA, CB).min(axis=1)             # both end points of the segment lie on the chain (<= 1.5 m): it is the carriageway itself
            if e.max() <= 1.5 and float(np.hypot(*(0.5 * (SA[kk] + SB[kk]) - c))) <= 120.0: continue
        worst = min(worst, float(dsp[j]))
        if dsp[j] < OTHER_RULE - 1e-6: bad['others'].append(tag + (('pad' if u < 0 else 'road %d' % u), round(float(dsp[j]), 1)))
    for si, s in enumerate(signs):
        if si == g['replaces']['index']: continue
        dd = float(pt_seg_dist(np.array([[s['x'], s['y']]]), PL[None], PR[None])[0, 0]) - (s['w'] / 2 if s['type'] != 'route' else 0.4)
        worst = min(worst, dd)
        if dd < OTHER_RULE - 1e-6: bad['others'].append(tag + ('sign %d %s' % (si, s['mesh'][12:40]), round(dd, 1)))
    info['other'].append(worst)
    for (ox, oy, om) in others_xy:
        if math.hypot(ox - c[0], oy - c[1]) < SPACING_RULE: bad['others'].append(tag + ('gantry %s only %.0f m away' % (om, math.hypot(ox - c[0], oy - c[1])),))
    others_xy.append((c[0], c[1], g['mesh'][19:40]))
    # ---- replaced board
    rp = g['replaces']
    if not (0 <= rp['index'] < len(signs)) or signs[rp['index']]['mesh'] != rp['mesh'] or signs[rp['index']]['type'] != 'dir' or abs(signs[rp['index']]['x'] - rp['x']) > 0.01 or signs[rp['index']]['junction'] != g['junction']:
        bad['replaces'].append(tag + ('replaced board not found',))
    # ---- mesh facts
    m = meshes.get(g['mesh'])
    if m is None: bad['clearance'].append(tag + ('no mesh report',))
    else:
        fb = m['fbx'] or {}
        bb = fb.get('board_bottom_z'); sm = fb.get('span_min_z')
        if bb is None or sm is None: bad['clearance'].append(tag + ('no FBX measurements',))
        else:
            cl = min(bb, sm) + zc - zroad                                  # lowest point over the carriageway above the road surface at the pivot
            info['clear'].append(cl)
            if cl < CLEAR_RULE - 1e-6: bad['clearance'].append(tag + ('clearance over the road surface', round(cl, 2)))
        if abs(fb.get('bbox', [0] * 6)[4] + 2.0) > 0.05: bad['clearance'].append(tag + ('legs do not reach 2 m below the pivot', fb.get('bbox')))
        if fb.get('leg_axes_y') is None or abs(fb['leg_axes_y'][0] + S / 2) > 0.03 or abs(fb['leg_axes_y'][1] - S / 2) > 0.03: bad['clearance'].append(tag + ('leg axes', fb.get('leg_axes_y'), S / 2))
        if m['tris'] > TRI_RULE or fb.get('tris') != m['tris']: bad['clearance'].append(tag + ('triangles', m['tris'], fb.get('tris')))
        if fb.get('materials') != ['M_HTS_Sign_Green', 'M_HTS_Sign_White', 'M_HTS_Sign_Metal']: bad['clearance'].append(tag + ('materials', fb.get('materials')))
        n = fb.get('board_face_normal')
        if n is None or n[0] < 0.99: bad['clearance'].append(tag + ('board face is not +X', n))
        uv = fb.get('board_uv')
        if uv is None or min(uv[0], uv[2]) < -1e-3 or max(uv[1], uv[3]) > 1 + 1e-3: bad['clearance'].append(tag + ('board UV outside 0..1', uv))
        if abs(m['span'] - S) > 1e-6: bad['clearance'].append(tag + ('mesh span differs', m['span'], S))
# the same board replaced twice?
rep = [g['replaces']['index'] for g in G]
if len(set(rep)) != len(rep): bad['replaces'].append(('a roadside board is replaced twice',))

print('gantries checked: %d' % len(G))
total = 0
for k, v in bad.items():
    total += len(v)
    print('  %-10s violations: %d  %s' % (k, len(v), v[:6]))
def rng(k, fmt='%.2f'):
    a = np.array(info[k]); return (fmt + ' .. ' + fmt) % (a.min(), a.max()) if len(a) else '-'
print('  smallest clearance of a leg to a road edge: %s m (rule >= 3.0); structure distance %s m (>= 12); other road / pad / sign distance to the span %s m (>= 15)' % (rng('edge'), rng('struct', '%.0f'), rng('other', '%.1f')))
info.setdefault('sight', [])
print('  turn over 40 m %s deg (< 15); station before the junction %s m (150-260); toe-in %s deg; lowest point over the road surface %s m (>= 5.5); leg ground vs pivot %s m; sight-line angle %s deg (<= 40)' % (rng('turn', '%.1f'), rng('ahead', '%.0f'), rng('toe', '%.1f'), rng('clear'), rng('dz'), rng('sight', '%.0f')))
print('TOTAL: %d violations' % total)
sys.exit(1 if total else 0)
