"""Independent check of a region's gantries (Data/Regions/<region>/gantry_instances.json) against the road network, the carved ground, the water, the roadside signs, the village buildings and the kit meshes (offline).
It reads the INSTANCE FILE, the thing Unreal gets, and rebuilds each gantry from it (truss pivot, legs, plates, letters); it does not use the search code of gen_gantries.py.
    python -I verify_gantry_instances.py --region uttarakhand --tag uk16 [--out DIR]            exit code 1 if anything fails
Per gantry (frame: the truss instance = pivot on the road centre line at the bottom chord height, face f = (cos yaw, sin yaw), travel t = -f, driver's left = (t_y, -t_x), the driver's right rt = (f_y, -f_x)):
  parts      exactly 2 legs at pivot -+ rt * span / 2 and one truss of that span; every referenced mesh exists as an FBX (SignKit / GantryKit); scale sane
  frame      the pivot is on an NH / SH centre line (< 0.5 m) and the road runs along the face axis (< 8 deg)
  edge3      EVERY point of both leg footprints (0.6 m squares aligned with the road: corners, edge middles, centre) keeps >= 3.0 m from the edge (centre line distance - width / 2 - shoulder) of EVERY road, pads as discs
  structure  the span keeps >= 12 m from every bridge / tunnel centre line
  ground     leg instance z = carved ground at the leg axis (< 1 cm); legs not in a cut face (ground <= road-edge ground + 1.0), not on a drop (>= -1.6), buried >= 0.4 m (leg mesh reaches 2 m below the instance
             pivot, scaled), the two legs within 1.3 m of each other, ground inside a footprint varies <= 0.8 m; leg top = truss bottom chord + 0.78 (under the top chord)
  water      no river (edge clearance >= 1.5 m unless the road itself is in the river band) and no lake under either leg
  straight   the road turns < 15 deg over 40 m (largest heading difference of four 10 m chords of the approach road)
  others     no other road edge, junction pad or roadside sign (board edge) within 15 m of the span; gantries >= 250 m apart; legs >= 7 m from every village building centre; no other big junction (>= 3 arms,
             pad radius >= 8 m) on the road between the gantry and the junction it announces (the junction complex within 45 m of that junction excepted)
  approach   the gantry stands 150-260 m before its junction along the approach road, the face is back along the road (< 3 deg); the road goes on >= 150 m behind it and the road 40-120 m before it is within 40 deg of
             the axis; a driver 80 m before (eye 2.3 m) sees the lower boards over the terrain
  clearance  lowest board edge and truss over the carriageway >= 5.5 m above the ROAD SURFACE (net road z at the pivot); boards hang from one top line under the bottom chord; boards inside the legs, the two boards apart
  boards     the plate stands with its back 0.59 m in front of the pivot plane (the clamps reach it); every letter / arrow / Hindi word lies inside exactly one plate (ink extents), 0.129 x K in front of its pivot;
             the text read back from the letter instances equals the manifest lines (name, km), arrows equal, one Hindi word per bilingual line
Prints the violations per rule; the last line says how many in total."""
import argparse, collections, json, math, os, re, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import signlib as sl
import gantry_core as gc
import signlayout as lay

ROOT = os.path.abspath(os.path.join(HERE, '..', '..')); WORK = os.path.abspath(os.path.join(ROOT, '..'))
EDGE_RULE = 3.0; STRUCT_RULE = 12.0; OTHER_RULE = 15.0; TURN_RULE = 15.0; SPACING_RULE = 250.0; CLEAR_RULE = 5.5
AHEAD_RULE = (150.0, 260.0); LEG_HALF = 0.30; BUILDING_RULE = 7.0; BIG_R_RULE = 8.0
KINDS = ('parts', 'frame', 'edge3', 'structure', 'ground', 'water', 'straight', 'others', 'approach', 'clearance', 'boards')


def pt_seg_dist(p, a, b):
    """distance of the points p (n, 2) to the segments a[k]-b[k] -> (n, m)."""
    ab = b - a; L2 = np.maximum((ab ** 2).sum(1), 1e-12)
    t = np.clip(((p[:, None, :] - a[None]) * ab[None]).sum(2) / L2[None], 0, 1)
    q = a[None] + t[..., None] * ab[None]
    return np.sqrt(((p[:, None, :] - q) ** 2).sum(2))


def seg_seg_dist(p0, p1, a, b):
    d = np.minimum(np.minimum(pt_seg_dist(p0[None], a, b)[0], pt_seg_dist(p1[None], a, b)[0]), np.minimum(pt_seg_dist(a, p0[None], p1[None])[:, 0], pt_seg_dist(b, p0[None], p1[None])[:, 0]))
    r = p1 - p0
    def cr(u, v): return u[..., 0] * v[..., 1] - u[..., 1] * v[..., 0]
    s1 = cr(r[None], a - p0[None]); s2 = cr(r[None], b - p0[None]); e = b - a
    s3 = cr(e, p0[None] - a); s4 = cr(e, p1[None] - a)
    d[(s1 * s2 < 0) & (s3 * s4 < 0)] = 0.0
    return d


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument('--region', default='uttarakhand'); ap.add_argument('--tag', default=None); ap.add_argument('--net', default=None); ap.add_argument('--ground', default=None)
    ap.add_argument('--out', default=None, help='folder of gantry_instances.json / gantry_manifest.json (default Data/Regions/<region>)')
    ap.add_argument('--kit', default=os.path.join(ROOT, 'Data', 'Furniture', 'SignKit')); ap.add_argument('--gantry-kit', default=os.path.join(ROOT, 'Data', 'Furniture', 'GantryKit'))
    ap.add_argument('--verbose', action='store_true', help='print every violation (default: the first 5 of each rule)')
    a = ap.parse_args(argv)
    if a.tag:
        a.net = a.net or os.path.join(WORK, 'scratch', 'uk_out', a.tag, 'net_prepared.json'); a.ground = a.ground or os.path.join(WORK, 'scratch', 'uk_out', a.tag, 'carved.r16')
    out = a.out or os.path.join(ROOT, 'Data', 'Regions', a.region)
    man = json.load(open(os.path.join(out, 'gantry_manifest.json'), encoding='utf-8'))
    inst = json.load(open(os.path.join(out, 'gantry_instances.json'), encoding='utf-8'))
    signs = json.load(open(os.path.join(ROOT, 'Data', 'Regions', a.region, 'signs_manifest.json'), encoding='utf-8'))['signs']
    kit = lay.Kit(a.kit)
    gk = json.load(open(os.path.join(a.gantry_kit, 'gantry_kit_manifest.json'), encoding='utf-8'))
    gwords = json.load(open(os.path.join(a.gantry_kit, 'words_manifest.json'), encoding='utf-8')) if os.path.exists(os.path.join(a.gantry_kit, 'words_manifest.json')) else {}
    net = sl.Net(a.net, None, defer_refs=True); net.inherit_refs(); net.bridge_gaps()
    ground = sl.Ground(a.ground)
    rivers = None; lakes = None
    for d in (os.path.join(ROOT, 'Data', 'Generated', a.region),):
        import glob
        rv = sorted(glob.glob(os.path.join(d, '*_rivers.json'))); lk = sorted(glob.glob(os.path.join(d, '*_lakes.json')))
        rivers = rv[0] if rv else None; lakes = lk[0] if lk else None
    water = sl.Water(rivers, lakes)
    bpath = os.path.join(ROOT, 'Data', 'Regions', a.region, 'villages_instances.json')
    bxy = np.array([[r[0], r[1]] for rows in json.load(open(bpath, encoding='utf-8')).values() for r in rows]) if os.path.exists(bpath) else np.zeros((0, 2))
    SA, SB, SH, SU = net.SA, net.SB, net.SH, net.SU
    struct_seg = np.array([u >= 0 and net.roads[int(u)]['struct'] for u in SU])
    JXY = np.array([[j['x'], j['y']] for j in net.J]); JR = np.array([j.get('r', 0.0) for j in net.J]); BIG_J = np.array([len(j['arms']) >= 3 and j.get('r', 0.0) >= BIG_R_RULE for j in net.J])
    leg_info = gk['meshes']['SM_HTS_GantryLeg']; LEG_H0 = float(leg_info['bbox'][5]); LEG_DOWN = -float(leg_info['bbox'][4])
    bad = {k: [] for k in KINDS}; info = collections.defaultdict(list)
    # ---- every mesh exists
    files = set(os.path.splitext(f)[0] for d in (a.kit, a.gantry_kit) for f in os.listdir(d) if f.endswith('.fbx'))
    for m, rows in inst.items():
        if m not in files: bad['parts'].append((m, 'no FBX in SignKit / GantryKit'))
        for r in rows:
            if len(r) != 7 or not all(math.isfinite(v) for v in r) or min(r[4:7]) <= 0 or max(r[4:7]) > 5.0: bad['parts'].append((m, 'bad row', r))
    # ---- glyph tables (mesh -> char, ink extents), words, arrows, plates
    glyph = {g['mesh']: (ch, g['ink']) for ch, g in kit.glyphs.items()}
    glyph.update({g['mesh_black']: (ch, g['ink']) for ch, g in kit.glyphs.items() if 'mesh_black' in g})
    words = {w['mesh']: w for w in list(kit.words.values()) + list(gwords.values())}
    arrows = {v['mesh']: k for k, v in kit.arrows.items()}
    plates = {p['mesh']: p for p in kit.plates}
    trusses = [(m, rows) for m, rows in inst.items() if m.startswith('SM_HTS_GantryTruss_S')]
    legs_rows = inst.get('SM_HTS_GantryLeg', [])
    n_truss = sum(len(rows) for m, rows in trusses)
    if n_truss != len(man['gantries']): bad['parts'].append(('truss instances %d but %d gantries in the manifest' % (n_truss, len(man['gantries'])),))
    if len(legs_rows) != 2 * len(man['gantries']): bad['parts'].append(('leg instances %d, expected %d' % (len(legs_rows), 2 * len(man['gantries'])),))
    all_rows = [(m, r) for m, rows in inst.items() for r in rows]
    others_xy = []
    gid = {(g['junction'], g['approach_road']): g for g in man['gantries']}
    sign_xy = np.array([[s['x'], s['y']] for s in signs]); sign_w = np.array([s['w'] / 2 if s['type'] != 'route' else 0.4 for s in signs])
    used_rows = 0
    for g in man['gantries']:
        tag = (g['id'], g['city'], g['ref'])
        # ---- the truss instance of this gantry: nearest truss row to the manifest position
        trow = None
        for m, rows in trusses:
            for r in rows:
                if math.hypot(r[0] - g['x'], r[1] - g['y']) < 0.02: trow = (m, r)
        if trow is None: bad['parts'].append(tag + ('no truss instance at the gantry position',)); continue
        tm, tr = trow
        span = float(re.match(r'^SM_HTS_GantryTruss_S(.*)$', tm).group(1).replace('p', '.'))
        if abs(span - g['span']) > 1e-6: bad['parts'].append(tag + ('truss span differs from the manifest', span, g['span']))
        c = np.array([tr[0], tr[1]]); yaw = tr[3]; th = math.radians(yaw); f = np.array([math.cos(th), math.sin(th)]); t = -f; left = np.array([t[1], -t[0]]); rt = -left
        z_bc = tr[2]
        mine = [(m, r) for (m, r) in all_rows if math.hypot(r[0] - c[0], r[1] - c[1]) <= span / 2 + 3.0 and m != tm and not m.startswith('SM_HTS_GantryTruss')]
        used_rows += len(mine) + 1
        # ---- legs
        PL = c + left * span / 2; PR = c - left * span / 2
        legs = []
        for nm, P in (('L', PL), ('R', PR)):
            c_ = [r for (m, r) in mine if m == 'SM_HTS_GantryLeg' and math.hypot(r[0] - P[0], r[1] - P[1]) < 0.02]
            if len(c_) != 1: bad['parts'].append(tag + ('leg %s: %d instances at the leg position' % (nm, len(c_)),)); legs.append(None)
            else: legs.append(c_[0])
        if any(l is None for l in legs): continue
        # ---- frame: road under the pivot
        near = np.where((np.abs(0.5 * (SA[:, 0] + SB[:, 0]) - c[0]) < 70) & (np.abs(0.5 * (SA[:, 1] + SB[:, 1]) - c[1]) < 70) & (SU >= 0))[0]
        d = pt_seg_dist(c[None], SA[near], SB[near])[0]
        own_k = None
        for kk in np.argsort(d):
            u = int(SU[near[kk]])
            if net.roads[u]['cls'] <= 1 and d[kk] < 0.5: own_k = int(near[kk]); break
        if own_k is None: bad['frame'].append(tag + ('pivot is not on a NH / SH centre line (nearest %.2f m)' % float(d.min()),)); continue
        uid = int(SU[own_k]); road = net.roads[uid]
        first = net.first_seg[uid]; k0 = own_k - first
        tt = float(np.clip(((c - SA[own_k]) @ (SB[own_k] - SA[own_k])) / max(float((SB[own_k] - SA[own_k]) @ (SB[own_k] - SA[own_k])), 1e-12), 0, 1))
        # heading of the road at the pivot = chord over +-5 m of the road polyline (a single 5-20 m segment can be 10 deg off the chord)
        Pxy = road['P'][:, :2]; sarc = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(Pxy, axis=0).T))]); s0 = sarc[k0] + tt * (sarc[k0 + 1] - sarc[k0])
        ca = np.array([np.interp(s0 - 5.0, sarc, Pxy[:, 0]), np.interp(s0 - 5.0, sarc, Pxy[:, 1])]); cb = np.array([np.interp(s0 + 5.0, sarc, Pxy[:, 0]), np.interp(s0 + 5.0, sarc, Pxy[:, 1])])
        tan = (cb - ca) / max(float(np.hypot(*(cb - ca))), 1e-9)
        ang = math.degrees(math.acos(min(1.0, abs(float(tan @ f)))))
        info['frame_ang'].append(ang)
        if ang > 8.0: bad['frame'].append(tag + ('road is not along the face axis: %.1f deg' % ang,))
        half = road['width'] * 0.5 + sl.SHOULDER[road['cls']]
        if abs(span - 2 * (half + gc.LEG_OFFSET)) > 0.5 + 1e-6 and span < 2 * (half + gc.LEG_OFFSET): bad['frame'].append(tag + ('span too short for the road', span, half))
        zroad = float(road['P'][k0, 2] + tt * (road['P'][k0 + 1, 2] - road['P'][k0, 2]))
        # ---- edge3 + buildings
        off = [(sx * LEG_HALF, sy * LEG_HALF) for sx in (-1, -0.5, 0, 0.5, 1) for sy in (-1, -0.5, 0, 0.5, 1)]
        foot = {nm: np.array([P + t * a_ + left * b_ for (a_, b_) in off]) for nm, P in (('L', PL), ('R', PR))}
        big = np.where((np.maximum(SA[:, 0], SB[:, 0]) + SH >= c[0] - 70) & (np.minimum(SA[:, 0], SB[:, 0]) - SH <= c[0] + 70) & (np.maximum(SA[:, 1], SB[:, 1]) + SH >= c[1] - 70) & (np.minimum(SA[:, 1], SB[:, 1]) - SH <= c[1] + 70))[0]
        mn = 1e9
        for nm in ('L', 'R'):
            mn = min(mn, float((pt_seg_dist(foot[nm], SA[big], SB[big]) - SH[big][None]).min()))
        info['edge'].append(mn)
        if mn < EDGE_RULE - 1e-6: bad['edge3'].append(tag + (round(mn, 2),))
        if len(bxy):
            db = min(float(np.hypot(*(bxy - P[None]).T).min()) for P in (PL, PR))
            info['bld'].append(db)
            if db < BUILDING_RULE - 1e-6: bad['others'].append(tag + ('building centre %.1f m from a leg' % db,))
        # ---- structure
        sidx = big[struct_seg[big]]
        ms = float(seg_seg_dist(PL, PR, SA[sidx], SB[sidx]).min()) if len(sidx) else 1e9
        info['struct'].append(min(ms, 999.0))
        if ms < STRUCT_RULE - 1e-6: bad['structure'].append(tag + (round(ms, 1),))
        # ---- ground
        zc = float(ground.at(c[0], c[1]))
        lz = {}
        for nm, P, sgn, lr in (('L', PL, +1.0, legs[0]), ('R', PR, -1.0, legs[1])):
            zf = ground.at(foot[nm][:, 0], foot[nm][:, 1]); zax = float(ground.at(P[0], P[1]))
            ze = float(ground.at(c[0] + left[0] * sgn * (half + 0.3), c[1] + left[1] * sgn * (half + 0.3)))
            lz[nm] = zax
            if abs(lr[2] - zax) > 0.01: bad['ground'].append(tag + (nm, 'leg z is not the carved ground at the leg', lr[2], round(zax, 3)))
            if zf.max() - zf.min() > 0.8: bad['ground'].append(tag + (nm, 'ground uneven under the leg', round(float(zf.max() - zf.min()), 2)))
            if zf.max() - ze > gc.VERGE_ABOVE + 1e-6: bad['ground'].append(tag + (nm, 'cut face', round(float(zf.max() - ze), 2)))
            if ze - zf.min() > gc.VERGE_BELOW + 1e-6: bad['ground'].append(tag + (nm, 'drop', round(float(ze - zf.min()), 2)))
            bury = LEG_DOWN * lr[6]
            if bury < gc.LEG_BURY - 1e-6: bad['ground'].append(tag + (nm, 'leg buried only', round(bury, 2)))
            top = lr[2] + LEG_H0 * lr[6]
            if abs(top - (z_bc + 0.78)) > 0.01: bad['ground'].append(tag + (nm, 'leg top is not under the top chord', round(top, 3), round(z_bc + 0.78, 3)))
            info['leg_z'].append(zax - zc); info['sz'].append(lr[6])
        if abs(lz['L'] - lz['R']) > gc.FOOT_DIFF_MAX + 1e-6: bad['ground'].append(tag + ('the two legs differ in height', round(abs(lz['L'] - lz['R']), 2)))
        # ---- water
        rr = water.river_clearance(c[None])
        for nm in ('L', 'R'):
            rv = water.river_clearance(foot[nm])
            if rv < min(sl.WATER_CLEAR, rr + 0.5) - 1e-6 or water.in_lake([tuple(p) for p in foot[nm]]): bad['water'].append(tag + (nm, round(rv, 1), round(rr, 1)))
        # ---- the approach road: walk from the junction, find the pivot on the chain
        J = g['junction']; jn = net.J[J]
        best = None
        for A in [tuple(x) for x in jn['arms'] if x[0] == g['approach_road']]:
            ch = gc.build_chain(sl, net, J, A, 420.0)
            dd = np.hypot(*(ch.P[:, :2] - c[None]).T); i = int(dd.argmin())
            if best is None or dd[i] < best[0]: best = (float(dd[i]), i, ch)
        chain_ok = best is not None and best[0] <= 0.3
        if not chain_ok: bad['approach'].append(tag + ('pivot is not on the approach road chain', None if best is None else round(best[0], 2)))
        else:
            _, i, ch = best; ui = float(ch.u[i]); s_ahead = float(ch.u[-1] - ch.u[i])
            info['ahead'].append(s_ahead)
            if not (AHEAD_RULE[0] - 1.0 <= s_ahead <= AHEAD_RULE[1] + 1.0): bad['approach'].append(tag + ('station before the junction', round(s_ahead, 1)))
            if abs(s_ahead - g['before_m']) > 2.5: bad['approach'].append(tag + ('before_m in the manifest', g['before_m'], round(s_ahead, 1)))
            a_ = ch.P[max(i - 5, 0), :2]; b_ = ch.P[min(i + 5, len(ch.P) - 1), :2]
            trav = (b_ - a_) / max(np.hypot(*(b_ - a_)), 1e-9)
            toe = math.degrees(math.acos(float(np.clip(trav @ t, -1, 1)))); info['toe'].append(toe)
            if toe > 3.0: bad['approach'].append(tag + ('face is not back along the road', round(toe, 1)))
            if float((np.array([jn['x'], jn['y']]) - c) @ t) <= 0: bad['approach'].append(tag + ('the junction is behind the gantry',))
            if ui < 150.0 - 1.0: bad['approach'].append(tag + ('the road ends %.0f m behind the gantry' % ui,))
            elif ui - 20.0 < ch.u[0] or ui + 20.0 > ch.u[-1]: bad['straight'].append(tag + ('the chain is shorter than the 40 m window',))
            else:
                uu = np.arange(ui - 20.0, ui + 20.0 + 1e-9, 1.0)
                pts = np.stack([np.interp(uu, ch.u, ch.P[:, 0]), np.interp(uu, ch.u, ch.P[:, 1])], 1)
                idx5 = np.linspace(0, len(pts) - 1, 5).round().astype(int); chd = pts[idx5[1:]] - pts[idx5[:-1]]
                hh = np.degrees(np.arctan2(chd[:, 1], chd[:, 0])); sp = float(np.abs((hh[:, None] - hh[None] + 180.0) % 360.0 - 180.0).max())
                info['turn'].append(sp)
                if sp >= TURN_RULE: bad['straight'].append(tag + (round(sp, 1),))
                pa = np.array([np.interp(ui - 120.0, ch.u, ch.P[:, 0]), np.interp(ui - 120.0, ch.u, ch.P[:, 1])]); pb = np.array([np.interp(ui - 40.0, ch.u, ch.P[:, 0]), np.interp(ui - 40.0, ch.u, ch.P[:, 1])])
                sight = math.degrees(math.acos(float(np.clip(((pb - pa) / max(np.hypot(*(pb - pa)), 1e-9)) @ t, -1, 1)))); info['sight'].append(sight)
                if sight > 40.0 + 1e-6: bad['approach'].append(tag + ('bend before the gantry: %.0f deg' % sight,))
                # line of sight from the driver 80 m before to the lower boards
                width = road['width']; lane = (0.375 if width >= 10 else 0.25) * width
                ue = ui - 80.0; q = np.array([np.interp(ue, ch.u, ch.P[:, 0]), np.interp(ue, ch.u, ch.P[:, 1])]); q2 = np.array([np.interp(ue + 5, ch.u, ch.P[:, 0]), np.interp(ue + 5, ch.u, ch.P[:, 1])])
                tq = (q2 - q) / max(np.hypot(*(q2 - q)), 1e-9); eye = q + np.array([tq[1], -tq[0]]) * lane; ze = float(np.interp(ue, ch.u, ch.P[:, 2])) + 2.3
                c0 = -width / 4 if width >= 10 else 0.0; tgt = c + rt * c0; ztgt = zc + gc.BOARD_BOTTOM + 0.5
                nn_ = max(int(np.hypot(*(tgt - eye)) / 2), 2); ff = np.linspace(0, 1, nn_ + 1)[1:-1]
                xs_ = eye[0] + (tgt[0] - eye[0]) * ff; ys_ = eye[1] + (tgt[1] - eye[1]) * ff
                if not np.all(ground.at(xs_, ys_) + 0.5 <= ze + (ztgt - ze) * ff): bad['approach'].append(tag + ('terrain hides the boards from 80 m before',))
            # others: segments that do not lie along the chain
            w = (ch.u >= ui - 100.0) & (ch.u <= ui + 100.0); wi = np.where(w)[0]; CA = ch.P[wi[:-1], :2]; CB = ch.P[wi[1:], :2]
            dsp = seg_seg_dist(PL, PR, SA[big], SB[big]) - SH[big]
            worst = 1e9
            for j, kk in enumerate(big):
                u = int(SU[kk])
                if u >= 0:
                    e = pt_seg_dist(np.array([SA[kk], SB[kk]]), CA, CB).min(axis=1)
                    if e.max() <= 1.5 and float(np.hypot(*(0.5 * (SA[kk] + SB[kk]) - c))) <= 120.0: continue
                worst = min(worst, float(dsp[j]))
                if dsp[j] < OTHER_RULE - 1e-6: bad['others'].append(tag + (('pad' if u < 0 else 'road %d' % u), round(float(dsp[j]), 1)))
            ds = pt_seg_dist(sign_xy, PL[None], PR[None])[:, 0] - sign_w
            worst = min(worst, float(ds.min())); info['other'].append(worst)
            if ds.min() < OTHER_RULE - 1e-6: bad['others'].append(tag + ('sign %s' % signs[int(ds.argmin())]['id'], round(float(ds.min()), 1)))
            # no other big junction (>= 3 arms, pad radius >= 8 m) on the road between the gantry and the junction it announces (the junction complex around the end of the chain, 45 m, excepted)
            wp_ = ch.P[ch.u >= ui, :2]; endp = ch.P[-1, :2]
            sel = BIG_J & (np.hypot(*(JXY - c[None]).T) < 320.0) & (np.hypot(*(JXY - endp[None]).T) > 45.0)
            if sel.any() and len(wp_) > 1:
                dj = pt_seg_dist(JXY[sel], wp_[:-1], wp_[1:]).min(axis=1); rj = JR[sel]; kj = np.where(sel)[0]
                for q_ in np.where(dj <= rj + 4.0)[0]: bad['others'].append(tag + ('big junction J%d (pad radius %.0f m) between the gantry and its junction' % (kj[q_], rj[q_]), round(float(dj[q_]), 1)))
                info['between'].append(float(dj.min()) - 0.0)
        for (ox, oy, oid) in others_xy:
            if math.hypot(ox - c[0], oy - c[1]) < SPACING_RULE: bad['others'].append(tag + ('gantry %s only %.0f m away' % (oid, math.hypot(ox - c[0], oy - c[1])),))
        others_xy.append((c[0], c[1], g['id']))
        # ---- boards: the plates of this gantry
        pl = [(m, r) for (m, r) in mine if m in plates]
        if not (1 <= len(pl) <= 2): bad['boards'].append(tag + ('%d plates' % len(pl),)); continue
        K = pl[0][1][4]
        tops = []; ivals = []
        for m, r in pl:
            p = plates[m]; Kb = r[4]
            if abs(r[4] - r[5]) > 1e-6 or abs(r[4] - r[6]) > 1e-6 or abs(Kb - K) > 1e-6: bad['boards'].append(tag + (m, 'plate scale is not uniform / equal on both plates', r[4:7]))
            P0 = np.array([r[0], r[1]]); dx = float((P0 - c) @ f); u0 = float((P0 - c) @ rt)
            if abs(dx - (0.59 - 0.085 * Kb)) > 0.01: bad['boards'].append(tag + (m, 'plate back plane is not at the clamps', round(dx, 3)))
            wK = p['w'] * Kb; hK = p['h'] * Kb
            ivals.append((u0 - wK / 2, u0 + wK / 2)); tops.append(r[2] + hK)
            if abs(u0) + wK / 2 > span / 2 - 0.5 + 1e-6: bad['clearance'].append(tag + (m, 'board reaches the leg', round(abs(u0) + wK / 2, 2)))
            cl = r[2] - zroad; info['clear'].append(cl)
            if cl < CLEAR_RULE - 1e-6: bad['clearance'].append(tag + (m, 'board edge only %.2f m over the road' % cl,))
        if max(tops) - min(tops) > 0.01: bad['clearance'].append(tag + ('boards do not hang from one top line', [round(v, 3) for v in tops]))
        if abs(max(tops) + gc.HANG - z_bc) > 0.01: bad['clearance'].append(tag + ('truss is not just above the boards', round(max(tops) + gc.HANG, 3), round(z_bc, 3)))
        clo = z_bc - 0.07 - zroad; info['truss_clear'].append(clo)
        if clo < CLEAR_RULE - 1e-6: bad['clearance'].append(tag + ('truss only %.2f m over the road' % clo,))
        if len(ivals) == 2 and min(ivals[1][0], ivals[0][0]) < 0 <= 1 and abs(ivals[0][1] - ivals[1][0]) < 0.4 and abs(ivals[1][1] - ivals[0][0]) < 0.4: pass
        if len(ivals) == 2:
            lo, hi = sorted(ivals)
            if hi[0] - lo[1] < 0.5 - 1e-6: bad['clearance'].append(tag + ('the two boards are %.2f m apart' % (hi[0] - lo[1]),))
        # ---- the parts of every plate: inside, and the text read back
        assigned = collections.defaultdict(list)
        for m, r in mine:
            if m in plates or m == 'SM_HTS_GantryLeg' or m == 'SM_HTS_GantryClamp': continue
            if m in glyph or m in arrows or m in words:
                p3 = np.array([r[0], r[1]])
                hit = None
                for k_, (pm, pr) in enumerate(pl):
                    pp = plates[pm]; Kb = pr[4]; P0 = np.array([pr[0], pr[1]])
                    u = float((p3 - P0) @ rt); v = r[2] - pr[2]; dxp = float((p3 - P0) @ f)
                    if abs(u) <= pp['w'] * Kb / 2 + 0.3 and -0.5 <= v <= pp['h'] * Kb + 0.5:
                        hit = (k_, u, v, dxp); break
                if hit is None: bad['boards'].append(tag + (m, 'part outside every plate')); continue
                k_, u, v, dxp = hit; pm, pr = pl[k_]; pp = plates[pm]; Kb = pr[4]; s = r[4]
                if abs(dxp - kit.off * Kb) > 0.002: bad['boards'].append(tag + (m, 'part is not 0.129 x K in front of the plate pivot', round(dxp, 4)))
                if m in glyph: ul, ur, vl, vh = u + glyph[m][1][0] * s, u + glyph[m][1][1] * s, v - 0.28 * s, v + 1.03 * s
                elif m in arrows: ul, ur, vl, vh = u - 0.36 * s, u + 0.36 * s, v - 0.5 * s, v + 0.5 * s
                else:
                    wk = words[m]['ink']; ul, ur, vl, vh = u + wk[0] * s, u + wk[1] * s, v + (wk[2] if len(wk) > 2 else -0.2) * s, v + (wk[3] if len(wk) > 3 else 1.0) * s
                inset = 0.05 * Kb
                if ul < -pp['w'] * Kb / 2 + inset or ur > pp['w'] * Kb / 2 - inset or vl < inset or vh > pp['h'] * Kb - inset:
                    bad['boards'].append(tag + (m, 'ink leaves the plate', [round(x, 2) for x in (ul, ur, vl, vh)], [round(pp['w'] * Kb, 2), round(pp['h'] * Kb, 2)]))
                assigned[k_].append((m, u, v, s))
        # text read back per plate
        exp_boards = g['boards']
        got_lines = []; got_arrows = []; got_words = 0
        for k_, parts in assigned.items():
            rowsv = collections.defaultdict(list)
            for (m, u, v, s) in parts:
                if m in glyph: rowsv[round(v, 2)].append((u, glyph[m][0]))
                elif m in arrows: got_arrows.append((round(v, 2), arrows[m]))
                else: got_words += 1
            for v, items in rowsv.items(): got_lines.append(''.join(ch for u, ch in sorted(items)))
        exp_lines = []; exp_arrows = []; exp_words = 0
        for b in exp_boards:
            for d in [dd for dd in g['dests'] if '%s %d km' % (dd['name'], dd['km']) in b['lines']]:
                exp_lines.append(lay.Kit.clean(d['name']).replace(' ', '') + str(d['km']) + 'km'); exp_arrows.append(d['arrow'])
                if g['bilingual'] and d.get('hi') and (d['hi'] in kit.words): exp_words += 1
        if sorted(got_lines) != sorted(exp_lines): bad['boards'].append(tag + ('text read back differs', sorted(got_lines), sorted(exp_lines)))
        if sorted(x[1] for x in got_arrows) != sorted(exp_arrows): bad['boards'].append(tag + ('arrows differ', sorted(x[1] for x in got_arrows), sorted(exp_arrows)))
        if got_words != exp_words: bad['boards'].append(tag + ('Hindi words: %d on the boards, %d expected' % (got_words, exp_words),))
    if used_rows != sum(len(v) for v in inst.values()): bad['parts'].append(('%d instance rows belong to a gantry, the file has %d' % (used_rows, sum(len(v) for v in inst.values())),))
    print('gantries checked: %d, instance rows: %d in %d meshes' % (len(man['gantries']), sum(len(v) for v in inst.values()), len(inst)))
    total = 0
    for k in KINDS:
        v = bad[k]; total += len(v)
        print('  %-10s violations: %d  %s' % (k, len(v), v if a.verbose else v[:5]))
    def rng(k, fmt='%.2f'):
        x = np.array(info[k]); return (fmt + ' .. ' + fmt) % (x.min(), x.max()) if len(x) else '-'
    print('  smallest leg footprint to a road edge %s m (>= 3.0); structure %s m (>= 12); other road / pad / sign to the span %s m (>= 15); legs to a building %s m (>= 7)' % (rng('edge'), rng('struct', '%.0f'), rng('other', '%.1f'), rng('bld', '%.1f')))
    print('  turn over 40 m %s deg (< 15); station before the junction %s m (150-260); toe-in %s deg; road heading vs face axis %s deg (<= 8); sight angle %s deg (<= 40); lowest board edge over the road surface %s m, truss %s m (>= 5.5); leg ground vs road centre %s m; leg scale %s'
          % (rng('turn', '%.1f'), rng('ahead', '%.0f'), rng('toe', '%.1f'), rng('frame_ang', '%.1f'), rng('sight', '%.0f'), rng('clear'), rng('truss_clear'), rng('leg_z'), rng('sz', '%.2f')))
    print('TOTAL: %d violations' % total)
    return 1 if total else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
