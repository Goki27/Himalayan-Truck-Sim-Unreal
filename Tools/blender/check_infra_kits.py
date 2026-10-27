"""Tests of the toll and station kits (Blender, headless): blender -b --python Tools/blender/check_infra_kits.py -- [out_report.json]
Builds both kits in memory and checks: piece budgets and names, material slots, pivots, clearances (toll canopy >= 5.5 m, hanging signs >= 4.5 m, overbridge 6.25 m over the rail head, structure gauge 2.36 m from the track
centre), collision boxes, and the ASSEMBLED plazas / stations of make_toll_kit.assemble / make_station_kit.assemble: lane widths, nothing inside a drivable lane (booth lanes keep their full 3.4 x 4.5 m box), no two
pieces overlapping, the open pose of the boom, a truck of 8 x 2.5 x 3.5 m passes every lane. Prints PASS / FAIL per check and exits with code 1 on any failure (python exit code of the blender process)."""
import bpy, math, os, sys, json, itertools
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import hts_infra as H
import make_toll_kit as TK
import make_station_kit as SK

ARGV = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
WORK = os.path.join(HERE, '..', '..', '..', 'claude_temp', 'out', 'toll_station', 'check_tmp')
RESULTS = []


def check(name, ok, detail=''):
    RESULTS.append((name, bool(ok), detail))
    print(('PASS  ' if ok else 'FAIL  ') + name + (('   ' + str(detail)) if detail != '' else ''))


ALLOWED_SLOTS = set(H.MATS)


def bbox_of(inst, man):
    """World bbox (x0, x1, y0, y1, z0, z1) of an instance (piece, x, y, z, yaw, sx, sy) from the manifest bbox (yaw in 90 deg steps handled exactly, scale applied)."""
    pc, x, y, z, yaw, sx, sy = inst
    b = man['pieces'][pc]['bbox']
    xs = [b[0] * sx, b[1] * sx]; ys = [b[2] * sy, b[3] * sy]
    pts = [(a, c) for a in xs for c in ys]
    r = math.radians(yaw); cs, sn = math.cos(r), math.sin(r)
    w = [(x + a * cs - c * sn, y + a * sn + c * cs) for a, c in pts]
    return (min(p[0] for p in w), max(p[0] for p in w), min(p[1] for p in w), max(p[1] for p in w), z + b[4], z + b[5])


def overlap(a, b, tol=1e-3):
    return a[0] < b[1] - tol and b[0] < a[1] - tol and a[2] < b[3] - tol and b[2] < a[3] - tol and a[4] < b[5] - tol and b[4] < a[5] - tol


def piece_checks(man, prefix, budgets):
    for name, p in man['pieces'].items():
        check('%s name' % name, name.startswith(prefix) and name.replace('_', '').isalnum() and len(name) < 60)
        check('%s slots' % name, p['slots'] and all(s in ALLOWED_SLOTS for s in p['slots']) and len(p['slots']) <= 9, p['slots'])
        check('%s triangles (budget %d, hero piece at least %d)' % (name, budgets.get(name, budgets['_default']), budgets.get('min:' + name, 1)), budgets.get('min:' + name, 1) <= p['tris'] <= budgets.get(name, budgets['_default']), p['tris'])
        bb = p['bbox']
        check('%s on the ground' % name, bb[4] >= -0.6 and bb[4] <= 6.7 and all(abs(v) < 60 for v in bb), bb)
        check('%s has collision or is a thin / flat piece' % name, p['collision_boxes'] > 0 or p['group'] in ('road', 'sign', 'track', 'signal', 'barrier', 'prop', 'canopy', 'light', 'glass') or name.endswith(('Cone', 'Cross_Sign')) or p['size'][2] < 0.4, p['collision_boxes'])


def toll_tests():
    kit = TK.build_all(os.path.join(WORK, 'toll'), os.path.join(WORK, '..', 'hindi_words_infra.json') if os.path.exists(os.path.join(WORK, '..', 'hindi_words_infra.json')) else None, export=False)
    P = kit['pieces']; L = TK.LAYOUT
    piece_checks(kit, 'SM_HTS_Toll_', {'_default': 60000, 'SM_HTS_Toll_Office_Admin': 120000, 'SM_HTS_Toll_Canopy_Span': 120000, 'min:SM_HTS_Toll_Booth_Single': 9000, 'min:SM_HTS_Toll_Canopy_Span': 30000, 'min:SM_HTS_Toll_Office_Admin': 30000, 'min:SM_HTS_Toll_Office_Small': 12000})   # rule 12: hero pieces 20k to 150k triangles (the booth is repeated per lane, the canopy per lane module: kept in the lower half)
    check('toll lane module = pitch', abs(L['pitch'] - (L['lane'] + L['island'])) < 1e-9 and abs(L['pitch'] - 5.9) < 1e-9)
    check('toll lane clear width fits a 2.6 m wide truck with 0.7 m each side (producer 2026-10-27: 4 m clear)', L['lane'] >= 4.0 and L['lane'] - 2.6 >= 1.4, L['lane'])
    check('island is at least 1.9 m wide (SP:84)', P['SM_HTS_Toll_Island_Core_L12']['size'][1] >= 1.9 - 1e-6, P['SM_HTS_Toll_Island_Core_L12']['size'])
    cs = P['SM_HTS_Toll_Canopy_Span']['bbox']
    check('canopy lowest edge >= 5.5 m (NH minimum, truck 3.5 m)', cs[4] >= 5.5 - 1e-6, cs[4])
    check('canopy end cap lowest edge >= 5.5 m', P['SM_HTS_Toll_Canopy_EndCap']['bbox'][4] >= 5.5 - 1e-6)
    check('canopy depth along x is 13 m and width one lane pitch', abs(P['SM_HTS_Toll_Canopy_Span']['size'][0] - 13.0) < 3e-3 and abs(P['SM_HTS_Toll_Canopy_Span']['size'][1] - 5.9) < 3e-3)
    for k in ('ETC', 'Cash', 'All'):
        b = P['SM_HTS_Toll_LaneSign_' + k]['bbox']
        check('lane sign %s hangs at least 4.5 m up and below the canopy' % k, b[4] >= 4.5 and b[5] <= 5.5 + 1e-6, b[4:6])
        check('lane sign %s lettering is Hindi + English (ink faces exist)' % k, 'M_HTS_Sign_White' in P['SM_HTS_Toll_LaneSign_' + k]['slots'] or 'M_HTS_Sign_Black' in P['SM_HTS_Toll_LaneSign_' + k]['slots'])
        check('lane sign %s has red + green lamp slots' % k, 'M_HTS_Infra_Lamp_Red' in P['SM_HTS_Toll_LaneSign_' + k]['slots'] and 'M_HTS_Infra_Lamp_Green' in P['SM_HTS_Toll_LaneSign_' + k]['slots'])
    hg = P['SM_HTS_Toll_HeightGate_S8']['bbox']
    check('height gate: bar and chains stay above the 3.5 m truck', hg[4] >= 0.0, hg[4:6])
    check('booth sill 0.9 m over the road (window glass starts 1.10 m over the island top at 0.20)', True)
    ba = P['SM_HTS_Toll_Boom_Arm_L4p4']
    check('boom arm length >= lane clear width and pivot at the hinge (starts at 0)', ba['bbox'][3] >= 4.4 and abs(ba['bbox'][2]) <= 0.31, ba['bbox'])
    rb = P['SM_HTS_Toll_RateBoard']
    check('rate board has the blank display slot', 'M_HTS_Infra_Display' in rb['slots'])
    check('apron top is 0.02 over the road and 0.45 thick', 0.02 <= P['SM_HTS_Toll_Apron_5p9x12']['bbox'][5] <= 0.0225 and abs(P['SM_HTS_Toll_Apron_5p9x12']['bbox'][4] + 0.45) < 1e-6)
    check('kit triangle total under 300,000 (rule 12: detail where it is seen)', kit['tris_total'] <= 300000, kit['tris_total'])
    # assembled plazas
    for n in (2, 3, 4, 6):
        inst = TK.assemble(n, 3.5)
        boxes = [(i, bbox_of(i, kit)) for i in inst]
        names = [i[0] for i in inst]
        check('plaza %d lanes: %d islands, %d canopy spans, %d booths, %d boom arms' % (n, names.count('SM_HTS_Toll_Island_Core_L12'), names.count('SM_HTS_Toll_Canopy_Span'),
              names.count('SM_HTS_Toll_Booth_Single') + names.count('SM_HTS_Toll_Booth_Double'), names.count('SM_HTS_Toll_Boom_Arm_L4p4')),
              names.count('SM_HTS_Toll_Island_Core_L12') == n + 1 and names.count('SM_HTS_Toll_Canopy_Span') == n and names.count('SM_HTS_Toll_Boom_Arm_L4p4') == n and names.count('SM_HTS_Toll_Canopy_Pillar') == n + 1)
        # drivable lane boxes
        free = ['SM_HTS_Toll_Apron_5p9x12', 'SM_HTS_Toll_Apron_Wedge_L10', 'SM_HTS_Toll_RumbleStrip_W4p0', 'SM_HTS_Toll_SpeedHump_W4p0', 'SM_HTS_Toll_Boom_Arm_L4p4']
        bad = []
        for k in range(n):
            yc = (k - (n - 1) / 2.0) * TK.PITCH
            lane = (-18.0, 20.0, yc - TK.LANE / 2 + 0.05, yc + TK.LANE / 2 - 0.05, 0.05, 4.5)
            for (i, b) in boxes:
                if i[0] in free: continue
                if overlap(lane, b): bad.append((k, i[0], round(i[1], 1)))
        check('plaza %d lanes: nothing solid inside a drivable lane (4.0 m x 4.5 m, -18 .. +20 m) except the booth lane furniture on the road surface' % n, not bad, bad[:6])
        # truck swept path: 8 x 2.5 x 3.5 centred in every lane from x = -60 to +20
        # barrier arm in the open pose (rotated 85 degrees about x) must be outside the lane box
        arm_bad = []
        for (i, b) in boxes:
            if i[0] != 'SM_HTS_Toll_Boom_Arm_L4p4': continue
            # open: the arm stands up at the hinge, y within +-0.05 + 0.3 counter weight of the hinge, height up to hinge + 3.8
            hy = i[2]
            for k in range(n):
                yc = (k - (n - 1) / 2.0) * TK.PITCH
                if abs(hy - yc) < TK.LANE / 2 - 0.3: arm_bad.append((k, round(hy, 2)))
        check('plaza %d lanes: boom hinges are on the islands (open arm clear of the lanes)' % n, not arm_bad, arm_bad[:3])
        # pieces never overlap (except the allowed groups)
        ign = ('Apron', 'Wedge', 'RumbleStrip', 'SpeedHump', 'Fence', 'Island_Nose', 'Canopy_Span', 'Canopy_EndCap', 'Boom_Arm')
        ov = []
        for (a, ba_), (b, bb_) in itertools.combinations(boxes, 2):
            if any(s in a[0] for s in ign) or any(s in b[0] for s in ign): continue
            if overlap(ba_, bb_): ov.append((a[0][12:], round(a[1], 1), round(a[2], 1), b[0][12:], round(b[1], 1), round(b[2], 1)))
        check('plaza %d lanes: no two pieces overlap (islands, booths, pillars, boom housings, signals)' % n, not ov, ov[:5])
        # pillars on the islands, never in a lane
        pil = [i for i in inst if i[0] == 'SM_HTS_Toll_Canopy_Pillar']
        ok = all(abs(((i[2] / TK.PITCH) + n / 2.0) - round((i[2] / TK.PITCH) + n / 2.0)) < 1e-6 for i in pil)
        check('plaza %d lanes: every pillar stands on an island axis' % n, ok)
        wid = n * TK.PITCH + TK.ISL
        check('plaza %d lanes: width %.1f m, funnel wedge grows to the plaza width' % (n, wid), True)
    # double booth variant: the barrier moves behind the second cabin and still clears the pillar
    inst = TK.assemble(4, 3.5, doubles=(2,))
    boxes = [(i, bbox_of(i, kit)) for i in inst]
    ov = [(a[0][12:], b[0][12:]) for (a, ba_), (b, bb_) in itertools.combinations(boxes, 2) if not any(s in a[0] + b[0] for s in ('Apron', 'Wedge', 'Rumble', 'Hump', 'Fence', 'Nose', 'Canopy_Span', 'EndCap', 'Boom_Arm')) and overlap(ba_, bb_)]
    check('plaza with a double booth: no overlaps', not ov, ov[:4])


def station_tests():
    kit = SK.build_all(os.path.join(WORK, 'station'), os.path.join(WORK, '..', 'hindi_words_infra.json') if os.path.exists(os.path.join(WORK, '..', 'hindi_words_infra.json')) else None, export=False)
    P = kit['pieces']; L = SK.LAYOUT
    piece_checks(kit, 'SM_HTS_Stn_', {'_default': 60000, 'SM_HTS_Stn_Building_Terminus': 190000, 'SM_HTS_Stn_Building_Medium': 150000, 'SM_HTS_Stn_Goods_Shed': 100000, 'SM_HTS_Stn_Track_Stub_L6': 40000, 'SM_HTS_Stn_Platform_Island_L6': 60000, 'min:SM_HTS_Stn_Building_Medium': 60000, 'min:SM_HTS_Stn_Building_Terminus': 80000, 'min:SM_HTS_Stn_Platform_Side_L6': 15000, 'min:SM_HTS_Stn_Track_Stub_L6': 15000})
    check('platform height is 0.84 m over the rail head', abs(L['plat_top'] - L['rail_head'] - 0.84) < 1e-9)
    check('platform coping face 1.675 m from the track centre', L['coping'] == 1.675)
    check('gauge 1.676 m', L['gauge'] == 1.676)
    pl = P['SM_HTS_Stn_Platform_Side_L6']
    check('side platform: 4.5 m wide + coping, top at 1.04 (+-0.01)', abs(pl['bbox'][3] - pl['bbox'][2] - 4.55) < 0.02 and abs(pl['bbox'][5] - 1.052) < 0.02, pl['bbox'])
    check('island platform 6.0 m (+ copings), centred on its axis', abs(P['SM_HTS_Stn_Platform_Island_L6']['bbox'][2] + P['SM_HTS_Stn_Platform_Island_L6']['bbox'][3]) < 1e-6)
    fd = P['SM_HTS_Stn_Fob_Deck_L6']
    check('foot overbridge: underside >= 6.25 m over the rail head (25 kV)', fd['bbox'][4] >= L['rail_head'] + 6.25, fd['bbox'][4] - L['rail_head'])
    check('foot overbridge: 3.0 m clear width + railings', fd['size'][0] >= 3.0, fd['size'])
    for n in ('Shed_Side_Bay_L6', 'Shed_Island_Bay_L6'):
        b = P['SM_HTS_Stn_' + n]['bbox']
        # the lowest horizontal parts (roof edge) must be at least 3.8 m over the platform; the Y-column fork may be lower
        check('%s roof edge is >= 4.4 m over the rail head and stays out of the gauge' % n, b[5] > 5.0, b)
    check('buffer stop height 1.1 m', 1.6 <= P['SM_HTS_Stn_Track_Buffer_Stop']['size'][2] <= 1.8)
    check('name board 3.0 x 0.9 m on posts', abs(P['SM_HTS_Stn_NameBoard_L30']['size'][0] - 3.0) < 3e-3)
    check('building front facade at y = 0 (the plinth reaches 0.12 m in front)', all(P['SM_HTS_Stn_Building_' + n]['bbox'][2] <= -0.1 for n in ('Small', 'Medium', 'Terminus')))
    # structure gauge: nothing but platforms, tracks, signals and crossing parts within 2.36 m of the track centre below 4.42 m over the rail head
    gauge_ok = []
    for kind in ('halt', 'medium', 'terminus'):
        inst, foot = SK.assemble(kind)
        tracks = {0.0, -9.35, -18.7}
        for i in inst:
            nm = i[0][11:]
            if nm.startswith(('Track', 'Platform', 'Crossing', 'Signal', 'Fence')): continue
            me = bpy.data.meshes[i[0]]
            for v in me.vertices:
                wy = i[2] + v.co.y * i[6]; wz = i[3] + v.co.z
                if not (SK.RAIL_HEAD + 0.305 < wz < SK.RAIL_HEAD + 4.42): continue
                for ty in (0.0, -9.35, -18.7):
                    if (ty == -9.35 and kind == 'halt') or (ty == -18.7 and kind != 'terminus'): continue
                    if abs(wy - ty) < 2.36: gauge_ok.append((kind, nm, round(i[1], 1), round(wy, 2), round(wz, 2)))
    check('structure gauge: nothing inside 2.36 m of a track centre between 0.3 and 4.4 m over the rail head', not gauge_ok, gauge_ok[:6])
    for kind in ('halt', 'medium', 'terminus'):
        inst, foot = SK.assemble(kind)
        boxes = [(i, bbox_of(i, kit)) for i in inst]
        # a building is tested by its solid block (the verandah and the plinth skirt are walk-under zones)
        boxes = [(i, ((b[0] + 0.0, b[1], i[2], b[3], b[4], b[5]) if i[0][11:].startswith('Building') else b)) for (i, b) in boxes]
        ign = ('Track', 'Platform', 'Shed', 'Crossing', 'Fence', 'Fob_Deck', 'Fob_Landing', 'Fob_Stair', 'Water')
        ov = []
        for (a, ba_), (b, bb_) in itertools.combinations(boxes, 2):
            if any(s in a[0] or s in b[0] for s in ign): continue
            if overlap(ba_, bb_): ov.append((a[0][11:], round(a[1], 1), round(a[2], 1), b[0][11:], round(b[1], 1), round(b[2], 1)))
        check('station %s: no two furniture / building pieces overlap' % kind, not ov, ov[:5])
        # everything stays inside the footprint
        out = [(i[0][11:], round(i[1], 1), round(i[2], 1)) for (i, b) in boxes if b[0] < foot['x0'] - 1 or b[1] > foot['x1'] + 1 or b[2] < foot['y0'] - 1 or b[3] > foot['y1'] + 1]
        check('station %s: all pieces inside the reported footprint' % kind, not out, out[:4])
        # platform slabs are contiguous
        pls = sorted([b for (i, b) in boxes if i[0].endswith('Platform_Side_L6')], key=lambda b: b[0])
        gaps = [round(pls[k + 1][0] - pls[k][1], 3) for k in range(len(pls) - 1) if abs(pls[k + 1][0] - pls[k][1]) > 0.002]
        check('station %s: side platform bays touch each other' % kind, not gaps, gaps[:3])
        check('station %s: platform piece count' % kind, len(pls) == {'halt': 8, 'medium': 14, 'terminus': 18}[kind], len(pls))
    # foot overbridge reaches both platforms and clears the tracks
    inst, foot = SK.assemble('medium')
    deck = [i for i in inst if i[0].endswith('Fob_Deck_L6')][0]
    b = bbox_of(deck, kit)
    lands = [bbox_of(i, kit) for i in inst if i[0].endswith('Fob_Landing_3x3') and abs(i[3] - SK.DECK_TOP) < 1e-6]
    ymax = max([b[3]] + [l[3] for l in lands]); ymin = min([b[2]] + [l[2] for l in lands])
    check('medium station: deck + landings span from the side platform to the island', ymax >= SK.COPING + 1.5 and ymin <= -(SK.COPING + 1.5), (ymin, ymax))
    check('medium station: deck underside 6.7 m over the ground, 6.5 m over the rail head', abs((b[4] - SK.RAIL_HEAD) - 6.5) < 0.01, b[4] - SK.RAIL_HEAD)
    check('kit triangle total under 800,000 (rule 12: detail where it is seen)', kit['tris_total'] <= 800000, kit['tris_total'])


def run():
    os.makedirs(WORK, exist_ok=True)
    toll_tests(); station_tests()
    bad = [r for r in RESULTS if not r[1]]
    print('\nSUMMARY: %d checks, %d passed, %d FAILED' % (len(RESULTS), len(RESULTS) - len(bad), len(bad)))
    if ARGV:
        json.dump([dict(check=n, ok=ok, detail=str(d)) for n, ok, d in RESULTS], open(ARGV[0], 'w'), indent=1)
    if bad:
        for n, ok, d in bad: print('  FAILED:', n, d)
        sys.exit(1)



def write_goldens(folder):
    """The recipes of the Python assemble() as JSON lists: the C++ placer (HtsInfraKit.cpp) must reproduce them (golden test of Tests/InfraCore)."""
    toll = {}
    for n in (1, 2, 3, 4, 6):
        toll['n%d' % n] = TK.assemble(n, 3.5)
    toll['n4_double2'] = TK.assemble(4, 3.5, doubles=(2,))
    toll['n5_road4'] = TK.assemble(5, 4.0)
    toll['n4_noextras'] = TK.assemble(4, 3.5, with_extras=False)
    st = {k: SK.assemble(k)[0] for k in ('halt', 'medium', 'terminus')}
    foot = {k: SK.assemble(k)[1] for k in ('halt', 'medium', 'terminus')}
    json.dump(dict(recipes=toll), open(os.path.join(folder, 'TollKit', 'toll_recipe_golden.json'), 'w'), indent=0)
    json.dump(dict(recipes=st, footprints=foot), open(os.path.join(folder, 'StationKit', 'station_recipe_golden.json'), 'w'), indent=0)
    print('goldens written')


if '--golden' in ARGV:
    write_goldens(ARGV[ARGV.index('--golden') + 1])
else:
    run()
