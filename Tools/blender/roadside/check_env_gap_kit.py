"""Tests of the roadside kit (env gap batch 1), Blender headless:
  "C:/Program Files/Blender Foundation/Blender 5.2/blender.exe" -b --factory-startup --python check_env_gap_kit.py -- [--export <dir>]
Builds the kit in memory (make_env_gap_kit.build_all) and checks every piece against the real sizes of the Indian codes
(claude_temp/env_gap/research/standards.md, tags S1..S27 there). Exit code 1 on any failure.
Size convention of the kit (hts_infra): travel +X, left of the driver +Y, Z up, origin on the ground; a sign / stone face looks along -X (at the oncoming driver)."""
import bpy, os, sys, math
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import make_env_gap_kit as K
H = K.H

ARGV = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
RESULTS = []


def check(name, ok, detail=''):
    RESULTS.append((name, bool(ok), detail))
    print(('PASS  ' if ok else 'FAIL  ') + name + (('   ' + str(detail)) if detail != '' else ''))


def near(a, b, tol=0.006): return abs(a - b) <= tol


# piece: (size x, size y, z top above ground, tolerance, source). None = not checked. Sizes include plinths / plates as drawn in the code.
SPEC = {
    # IRC:8-1980 plates 1-3 [S4]: plinth 370 x 270 (ordinary), 520 x 270 (5th km), 370 x 200 (ODR / VR); total height above the road 660 / 1075 / 485
    'SM_HTS_Rd_KmStone_NH':      (0.27, 0.37, 0.660, 0.006, 'IRC:8 plate 1'),
    'SM_HTS_Rd_KmStone_SH':      (0.27, 0.37, 0.660, 0.006, 'IRC:8 plate 1'),
    'SM_HTS_Rd_KmStone_MDR':     (0.27, 0.37, 0.660, 0.006, 'IRC:8 plate 1'),
    'SM_HTS_Rd_KmStone_NH_5th':  (0.27, 0.52, 1.075, 0.006, 'IRC:8 plate 2'),
    'SM_HTS_Rd_KmStone_ODR':     (0.20, 0.37, 0.485, 0.006, 'IRC:8 plate 3'),
    # IRC:26-1967 [S5]: slab 100 mm thick; outline not readable: DESIGN width 0.30, 0.55 above ground
    'SM_HTS_Rd_HmStone':         (0.10, 0.30, 0.55, 0.006, 'IRC:26 (thickness) + design value'),
    # IRC:25-1967 [S6]: 150 mm square, 300 mm above ground
    'SM_HTS_Rd_BoundaryStone':   (0.15, 0.15, 0.30, 0.006, 'IRC:25 plate'),
    # IRC:SP:73 cl.9.4.1 [S8]: circular post 1.0 m high; IRC:79 [S7]: 800-900 concrete on hill roads (design 0.9, 0.15 square)
    'SM_HTS_Rd_Delineator_Steel': (0.10, 0.10, 1.00, 0.012, 'IRC:SP:73 9.4.1'),
    'SM_HTS_Rd_Delineator_Conc':  (0.15, 0.15, 0.90, 0.012, 'IRC:79 3.1'),
    # IRC:79 cl.3.6/3.8: indicator on top of the parapet: design 0.30 m stub on a 0.45 wide parapet
    'SM_HTS_Rd_Delineator_Parapet': (0.08, 0.08, 0.30, 0.012, 'IRC:79 3.8 + design value'),
    # IRC:67 cl.4.3: lowest sign edge 2.0 m above the road; one 600 plate: post to 2.0 + 0.52 + 0.05
    'SM_HTS_Rd_SignPost_H2p6':   (None, None, 2.60, 0.012, 'IRC:67 4.3'),
    # IRC:67 Table 15.1: triangle 600 side (height 520) for <= 50 km/h; Table 14.4: circle 600
    'SM_HTS_Rd_SignW_Blank':      (None, 0.600, None, 0.006, 'IRC:67 T15.1'),
    'SM_HTS_Rd_SignM_Blank':      (None, 0.600, None, 0.006, 'IRC:67 T14.4'),
    # IRC:67-2012 Fig 14.37 / cl.14.9.8: maximum speed limit, 600 mm circle, the values OSM maxspeed carries on the corridor (30, 40, 50)
    'SM_HTS_Rd_SignM_Speed30':    (None, 0.600, None, 0.006, 'IRC:67-2012 Fig 14.37'),
    'SM_HTS_Rd_SignM_Speed40':    (None, 0.600, None, 0.006, 'IRC:67-2012 Fig 14.37'),
    'SM_HTS_Rd_SignM_Speed50':    (None, 0.600, None, 0.006, 'IRC:67-2012 Fig 14.37'),
    # IRC:67-2012 Fig 15.72 / 15.74 / 15.75 (plate drawings, archive.org govlawircy2012sp67_0 images 141, 143, 144): single 500 x 600, double 1550 x 600, triple 2300 x 600
    'SM_HTS_Rd_Chevron':         (None, 0.50, None, 0.012, 'IRC:67-2012 Fig 15.72'),
    'SM_HTS_Rd_Chevron_R':       (None, 0.50, None, 0.012, 'IRC:67-2012 Fig 15.72'),
    'SM_HTS_Rd_Chevron2':        (None, 1.55, None, 0.012, 'IRC:67-2012 Fig 15.74'),
    'SM_HTS_Rd_Chevron2_R':      (None, 1.55, None, 0.012, 'IRC:67-2012 Fig 15.74'),
    'SM_HTS_Rd_Chevron3':        (None, 2.30, None, 0.012, 'IRC:67-2012 Fig 15.75'),
    'SM_HTS_Rd_Chevron3_R':      (None, 2.30, None, 0.012, 'IRC:67-2012 Fig 15.75'),
    # object hazard marker: DESIGN 300 x 900 [mem]
    'SM_HTS_Rd_HazardMarker_L':  (None, 0.30, None, 0.012, 'design value 300 x 900'),
    # IRC:SP:48 cl.9.4.1 [S10]: 0.45 thick, 0.60 high, blocks 2-6 m
    'SM_HTS_Rd_Parapet_L2':      (2.0, 0.45, 0.60, 0.012, 'IRC:SP:48 9.4.1'),
    'SM_HTS_Rd_Parapet_L3':      (3.0, 0.45, 0.60, 0.012, 'IRC:SP:48 9.4.1'),
    'SM_HTS_Rd_Parapet_L4':      (4.0, 0.45, 0.60, 0.012, 'IRC:SP:48 9.4.1'),
    'SM_HTS_Rd_Parapet_L3_BW':   (3.0, 0.45, 0.60, 0.012, 'IRC:SP:48 9.4.1 + IRC:35 14.3.5'),
    'SM_HTS_Rd_Parapet_L3_YB':   (3.0, 0.45, 0.60, 0.012, 'IRC:SP:48 9.4.1 + BRO practice'),
    'SM_HTS_Rd_Parapet_L3_WW':   (3.0, 0.45, 0.60, 0.012, 'IRC:SP:48 9.4.1 + photo Sarna Garden road, Ranikhet (CC BY-SA 3.0): plastered, whitewashed'),
    'SM_HTS_Rd_Parapet_L2_WW':   (2.0, 0.45, 0.60, 0.012, 'same'),
    # IRC:119 cl.4.6 [S9]: post 700 above ground, posts 2 m c/c; W-beam 310 deep
    'SM_HTS_Rd_WBeam_L4':        (None, None, 0.70, 0.02, 'IRC:119 4.6'),
    'SM_HTS_Rd_WBeam_End':       (None, None, 0.70, 0.02, 'IRC:119 4.10 (ramped end as design)'),
    # IRC:SP:48 8.4.2.2: side drain 60 x 60 cm (top width 0.6, depth 0.6 below the edge)
    'SM_HTS_Rd_Drain_L4':        (4.0, None, None, 0.02, 'IRC:SP:48 8.4.2.2'),
    # IRC:SP:73 7.7 [S8]: NH pipe culvert NP4 >= 1200 mm
    'SM_HTS_Rd_Culvert_Head_D1200': (None, None, None, 0.02, 'IRC:SP:73 7.7'),
    # ---- batch 2. Poles: PSC 8 / 9 m (rate lists S25, snippet); planting depth 1/6 of the length + 0.2 [design, REC drawing not read]
    'SM_HTS_Rd_Pole_PSC8_LT':     (None, None, 6.50, 0.03, 'PSC 8 m (S25) - 1.5 m planted [design]'),
    'SM_HTS_Rd_Pole_PSC9_11kV':   (None, None, 7.75, 0.12, 'PSC 9 m (S25) - 1.5 m planted + pin insulators [design]'),
    'SM_HTS_Rd_Pole_Rail9':       (None, None, 7.50, 0.03, 'rail pole 9 m [mem] - 1.5 m planted [design]'),
    'SM_HTS_Rd_Transformer_DP':   (None, None, None, 0.05, 'double pole 9 m, 3 m apart, platform 4 m [mem/design]'),
    'SM_HTS_Rd_Pole_Stay':        (None, None, None, 0.05, 'stay set [design]'),
    'SM_HTS_Rd_Wire_LT_Span40':   (40.0, None, None, 0.05, 'span 40 m [design; 11 kV spans ~60 m S25]'),
    # shrines, flags: photo-based design values (photos.md pending)
    'SM_HTS_Rd_Shrine_Small':     (None, None, None, 0.05, 'design (photos)'),
    'SM_HTS_Rd_Shrine_Stone':     (None, None, None, 0.05, 'design (photos)'),
    'SM_HTS_Rd_Shrine_Flag':      (None, None, 4.0, 0.15, 'design (photos)'),
    'SM_HTS_Rd_Shrine_BellFrame': (None, None, None, 0.05, 'design (photos)'),
    # IRC:99-2018 Table 3.1 (read): 20 km/h circular hump chord 3.0 m, rise 100 mm; IRC:99-1988 (snippet): 3.7 m, 100 mm
    'SM_HTS_Rd_Hump_C3p0':        (3.0, None, 0.10, 0.01, 'IRC:99-2018 T3.1'),
    'SM_HTS_Rd_Hump_C3p7':        (3.7, None, 0.10, 0.01, 'IRC:99-1988 (snippet)'),
    'SM_HTS_Rd_RoadStud':         (0.10, 0.10, 0.02, 0.005, 'design 100 x 100 x 20'),
    # SP:48 8.10.5.12 (read): scupper gap 0.5-0.6 m, ~1 m abutments
    'SM_HTS_Rd_Scupper_Outlet':   (2.6, None, None, 0.03, 'IRC:SP:48 8.10.5.12'),
    'SM_HTS_Rd_CatchPit':         (None, None, None, 0.03, 'design'),
    'SM_HTS_Rd_CausewayPost':     (0.30, 0.30, None, 0.012, 'IRC:SP:48 Fig 8.15 (0.30 dia)'),
    # shops, shelters, boards: design values (photos pending)
    'SM_HTS_Rd_ChaiStall':        (None, None, None, 0.05, 'design'),
    'SM_HTS_Rd_Dhaba_Shed':       (None, None, None, 0.05, 'design'),
    'SM_HTS_Rd_PlasticChair':     (None, None, None, 0.03, 'design'),
    'SM_HTS_Rd_Charpai':          (1.90, 0.90, None, 0.03, 'design (traditional cot)'),
    'SM_HTS_Rd_Bench_Wood':       (None, None, None, 0.03, 'design'),
    'SM_HTS_Rd_BusShelter':       (None, None, None, 0.05, 'design (IRC:80 gives the bay, not the shelter)'),
    'SM_HTS_Rd_SafetyBoard':      (None, None, None, 0.03, 'design'),
    'SM_HTS_Rd_TyreSign':         (None, None, None, 0.03, 'design'),
    'SM_HTS_Rd_Heap_Gravel':      (None, None, None, 0.05, 'design'),
    # ---- batch 3
    'SM_HTS_Rd_ConcBarrier_L3':   (3.0, 0.45, 0.90, 0.012, 'precast <= 6 m (SP:73 9.7.3 read); NJ 900 / 450 [mem IRC:5 Fig 2]'),
    'SM_HTS_Rd_ConcBarrier_L6':   (6.0, 0.45, 0.90, 0.012, 'same'),
    'SM_HTS_Rd_ConcBarrier_End':  (None, 0.45, None, 0.012, 'end ramp 8-9 m (SP:73 9.7.3 read)'),
    'SM_HTS_Rd_PipeRailing_L3':   (3.0, None, None, 0.03, 'SP:48 9.4.2 (type), sizes design'),
    'SM_HTS_Rd_Kerb_L0p5':        (0.5, None, 0.15, 0.006, '150 barrier kerb [mem IS 5758], 0.5 block'),
    'SM_HTS_Rd_Fence_Barbed_L3':  (3.0, None, None, 0.03, 'design'),
    'SM_HTS_Rd_Fence_Bamboo_L3':  (3.0, None, None, 0.03, 'design'),
    'SM_HTS_Rd_Gabion_2x1x1':     (2.0, 1.0, 1.0, 0.02, 'box 2 x 1 x 1 (MoRTH 2500 / IS 16014 snippet S21)'),
    'SM_HTS_Rd_RetainingWall_L3_H2': (3.0, 1.10, 2.0, 0.02, 'SP:48 9.2.10.8: base 0.4H + 0.3, top 0.6, batter 1:3'),
    'SM_HTS_Rd_BreastWall_L3_H1p5':  (3.0, None, 1.5, 0.02, 'SP:48 9.3.4: 1.5 m, batter 1:3'),
    'SM_HTS_Rd_SaucerDrain_L4':   (4.0, 0.60, None, 0.02, 'SP:48 8.4.2.1 saucer; 0.6 wide (SP:48 8.4.2.2)'),
    'SM_HTS_Rd_MobileTower_30':   (None, None, 30.0, 0.3, 'design 30 m lattice [mem]'),
    'SM_HTS_Rd_WaterTank_1000L':  (None, None, None, 0.03, 'design'),
    'SM_HTS_Rd_WaterPipe_L6':     (6.0, None, None, 0.03, 'design 63 mm HDPE'),
    'SM_HTS_Rd_CheckPost_Hut':    (None, None, None, 0.05, 'design'),
    'SM_HTS_Rd_FruitStall':       (None, None, None, 0.05, 'design'),
    'SM_HTS_Rd_BrakeWaterPoint':  (None, None, None, 0.05, 'design'),
    'SM_HTS_Rd_WaitingShed_Tin':  (None, None, None, 0.05, 'design'),
    'SM_HTS_Rd_Chabutra':         (None, None, None, 0.05, 'design'),
    'SM_HTS_Rd_RccFrame_2F':      (None, None, None, 0.05, 'design'),
    'SM_HTS_Rd_Cowshed':          (None, None, None, 0.05, 'design'),
    'SM_HTS_Rd_KumaoniHouse_A':   (None, None, None, 0.05, 'design (photos)'),
    'SM_HTS_Rd_PrayerFlags_L10':  (10.0, None, None, 0.05, 'design'),
    'SM_HTS_Rd_MemorialStone':    (None, None, None, 0.03, 'design'),
    'SM_HTS_Rd_Naula':            (None, None, None, 0.05, 'design (photos)'),
    'SM_HTS_Rd_Standpost':        (None, None, None, 0.03, 'design'),
    'SM_HTS_Rd_Debris_Landslide': (None, None, None, 0.1, 'design'),
    'SM_HTS_Rd_Log_Pine':         (None, None, None, 0.05, 'design'),
    'SM_HTS_Rd_TarBoiler':        (None, None, None, 0.05, 'design'),
    'SM_HTS_Rd_LabourTent':       (None, None, None, 0.05, 'design'),
    'SM_HTS_Rd_BaileyPanel':      (3.15, None, 1.55, 0.05, 'pin centres 3.048 x 1.448, overall ~1.45-1.55 high (S27 Titagarh, read); lugs +-0.05'),
    'SM_HTS_Rd_Lamp_TubeLight':   (None, None, None, 0.02, 'design'),
    # ---- batch 4: Kumaoni houses (photos K3: stone / limewash with ochre band, slate roofs, likhai frames) [design]
    'SM_HTS_Rd_KumaoniHouse_B':   (7.0, None, None, 0.05, 'design: 6 x 4.5 m single storey + attic, roof overhang 0.5'),
    'SM_HTS_Rd_KumaoniHouse_C':   (8.0, None, None, 0.05, 'design: 7 x 6 m bazaar house, shop below'),
    'SM_HTS_Rd_KumaoniHouse_Ruin': (5.4, None, None, 0.05, 'design: 5 x 4 m, plinth 0.2 each side, roof half gone'),
}
WARN_SYMBOLS = ['HairpinL', 'HairpinR', 'CurveL', 'CurveR', 'Bends', 'NarrowRoad', 'SteepDown', 'FallingRocks',
                'MenAtWork', 'Gravel', 'Slippery', 'SpeedBreaker', 'School', 'Cattle', 'NarrowBridge', 'SteepUp']
MAND_SYMBOLS = ['Horn', 'NoOvertake', 'Speed20', 'Speed30', 'Speed40', 'NoEntry', 'NoParking', 'NoTrucks', 'Height4p5']
NEEDS_COLLISION = [n for n in SPEC if not n.startswith(('SM_HTS_Rd_SignW', 'SM_HTS_Rd_SignM', 'SM_HTS_Rd_Drain', 'SM_HTS_Rd_Delineator_Parapet', 'SM_HTS_Rd_Wire', 'SM_HTS_Rd_RoadStud', 'SM_HTS_Rd_Pole_Stay', 'SM_HTS_Rd_SaucerDrain', 'SM_HTS_Rd_WaterPipe', 'SM_HTS_Rd_PrayerFlags', 'SM_HTS_Rd_Lamp_'))]


def loop_colours_at(me, zlo, zhi, slot=None):
    """Mean vertex colour of every face whose centre lies at zlo <= z <= zhi (optionally of one material slot)."""
    col = me.color_attributes.get('Col'); out = []
    for poly in me.polygons:
        if slot is not None and me.materials[poly.material_index].name != slot: continue
        if not (zlo <= poly.center.z <= zhi): continue
        cs = [col.data[li].color for li in poly.loop_indices]
        out.append(tuple(sum(c[k] for c in cs) / len(cs) for k in range(3)))
    return out


def visible_size(me, zmin=0.005):
    """Size x, y of the part above the ground (buried footings and anchors do not count)."""
    vs = [v.co for v in me.vertices if v.co.z >= zmin]
    return (max(v.x for v in vs) - min(v.x for v in vs), max(v.y for v in vs) - min(v.y for v in vs)) if vs else (0.0, 0.0)


def loop_colours_at_poly(me, poly):
    col = me.color_attributes.get('Col')
    return [col.data[li].color for li in poly.loop_indices] if col else []


def is_dark(c): return max(c) < 0.12
def is_light(c): return min(c) > 0.45
def is_yellow(c): return c[0] > 0.45 and c[1] > 0.30 and c[2] < 0.15


def run():
    man = K.build_all(None, export=False)
    P = man['pieces']
    check('kit has pieces', len(P) >= len(SPEC), len(P))
    for name, (sx, sy, ztop, tol, src) in SPEC.items():
        if name not in P:
            check('piece exists ' + name, False, src); continue
        b = P[name]['bbox']; me = bpy.data.meshes.get(name)
        size = visible_size(me) if (me and b[4] < -0.01 and b[5] > 0.05) else P[name]['size']      # wholly sunk pieces (drains): full size
        if sx is not None: check('size x ' + name, near(size[0], sx, tol), '%.3f want %.3f (%s)' % (size[0], sx, src))
        if sy is not None: check('size y ' + name, near(size[1], sy, tol), '%.3f want %.3f (%s)' % (size[1], sy, src))
        if ztop is not None: check('top z ' + name, near(b[5], ztop, tol), '%.3f want %.3f (%s)' % (b[5], ztop, src))
    for s in WARN_SYMBOLS: check('warning sign ' + s, 'SM_HTS_Rd_SignW_' + s in P)
    for s in MAND_SYMBOLS: check('mandatory sign ' + s, 'SM_HTS_Rd_SignM_' + s in P)
    for n, p in P.items():
        check('name prefix ' + n, n.startswith('SM_HTS_Rd_'))
        check('slots known ' + n, set(p['slots']) <= set(H.MATS), p['slots'])
        check('tri budget ' + n, 0 < p['tris'] <= 60000, p['tris'])
        b = p['bbox']
        check('not floating ' + n, b[4] <= 0.001 or n.endswith('_Glass') or n.startswith(('SM_HTS_Rd_SignW', 'SM_HTS_Rd_SignM', 'SM_HTS_Rd_Chevron_Plate', 'SM_HTS_Rd_Wire', 'SM_HTS_Rd_PrayerFlags', 'SM_HTS_Rd_Lamp_')), b[4])
        check('foundation depth ' + n, b[4] >= -1.6, b[4])          # poles are planted 1.5 m
    for n in NEEDS_COLLISION:
        if n in P: check('collision ' + n, P[n]['collision_boxes'] >= 1)
    # paint rules
    me = bpy.data.meshes.get('SM_HTS_Rd_SignPost_H2p6')
    if me:
        low = loop_colours_at(me, 0.02, 0.20, 'M_HTS_Infra_Paint'); mid = loop_colours_at(me, 0.30, 0.45, 'M_HTS_Infra_Paint')
        check('sign post lowest band black (IRC:67 8.2)', low and all(is_dark(c) for c in low), len(low))
        check('sign post second band white (IRC:67 8.2)', mid and all(is_light(c) for c in mid), len(mid))
    me = bpy.data.meshes.get('SM_HTS_Rd_KmStone_NH')
    if me:
        dome = loop_colours_at(me, 0.50, 0.66, 'M_HTS_Infra_Paint')
        check('NH km stone dome yellow (IRC:8 cl.5)', dome and sum(is_yellow(c) for c in dome) > 0.8 * len(dome), len(dome))
    # IRC:67-2012 Fig 15.72: single = yellow plate, black arrow; Fig 15.74 / 15.75: black plate, yellow chevrons (front faces of the plate, normal -X)
    for n, want_black in (('SM_HTS_Rd_Chevron', False), ('SM_HTS_Rd_Chevron2', True), ('SM_HTS_Rd_Chevron3_R', True)):
        me = bpy.data.meshes.get(n)
        if not me: continue
        black = yellow = 0.0
        for poly in me.polygons:
            if poly.normal.x > -0.9 or poly.center.z < 1.2: continue
            if me.materials[poly.material_index].name == 'M_HTS_Sign_Black': black += poly.area
            elif all(is_yellow(c) for c in loop_colours_at_poly(me, poly)): yellow += poly.area
        check('chevron colours ' + n, black > 0 and yellow > 0 and (black > yellow) == want_black, 'black %.3f yellow %.3f m2' % (black, yellow))
    # IRC:67-2012 Fig 14.37: the numerals 225 mm high, "50" 335 mm wide, black on white inside the red ring
    for v in (30, 40, 50):
        me = bpy.data.meshes.get('SM_HTS_Rd_SignM_Speed%d' % v)
        if not me: continue
        ink = [me.vertices[i].co for poly in me.polygons if me.materials[poly.material_index].name == 'M_HTS_Sign_Black' for i in poly.vertices]
        if not ink: check('speed numerals ' + str(v), False, 'no black ink'); continue
        hz = max(c.z for c in ink) - min(c.z for c in ink); wy = max(c.y for c in ink) - min(c.y for c in ink)
        check('speed numerals height %d (Fig 14.37: 225 mm)' % v, abs(hz - 0.225) <= 0.012, '%.3f' % hz)
        check('speed numerals width %d (Fig 14.37: "50" 335 mm)' % v, wy <= 0.335 + 0.005 and wy >= 0.25, '%.3f' % wy)
    # circular plates: the ring and the field do not overlap in one plane (they z-fought in UE, frame of 31 Oct): the faces of the plate layer add up to one disc
    for n in ('SM_HTS_Rd_SignM_Horn', 'SM_HTS_Rd_SignM_NoOvertake', 'SM_HTS_Rd_SignM_Speed50', 'SM_HTS_Rd_SignM_Blank'):
        me = bpy.data.meshes.get(n)
        if not me: continue
        layer = [p for p in me.polygons if p.normal.x < -0.9 and K.PLATE_X - 0.002 < p.center.x < K.PLATE_X + 0.0005]
        area = sum(p.area for p in layer); disc = math.pi * (K.CIR_D / 2) ** 2
        check('one plate layer, no overlap ' + n, abs(area - disc) < 0.03 * disc, 'faces %.4f m2, disc %.4f m2' % (area, disc))
    for n in ('SM_HTS_Rd_SignW_Blank', 'SM_HTS_Rd_SignW_HairpinL', 'SM_HTS_Rd_SignW_CurveR'):
        me = bpy.data.meshes.get(n)
        if not me: continue
        layer = [p for p in me.polygons if p.normal.x < -0.9 and K.PLATE_X - 0.002 < p.center.x < K.PLATE_X + 0.0005]
        area = sum(p.area for p in layer); tri = K.TRI_SIDE ** 2 * math.sqrt(3) / 4
        check('one plate layer, no overlap ' + n, abs(area - tri) < 0.03 * tri, 'faces %.4f m2, triangle %.4f m2' % (area, tri))
    # IRC:67-2012 cl.14.11.1 / Fig 14.57: a compulsory sign is a blue disc with a 2 mm white border and a white symbol; the horn's bell points left (-u, the viewer's left = +Y)
    me = bpy.data.meshes.get('SM_HTS_Rd_SignM_Horn')
    if me:
        col = me.color_attributes.get('Col')
        def mean_col(poly): return [sum(col.data[li].color[k] for li in poly.loop_indices) / len(poly.loop_indices) for k in range(3)]
        front = [poly for poly in me.polygons if poly.normal.x < -0.9 and poly.center.z > 2.0]
        blue = sum(p.area for p in front if (lambda c: c[2] > 0.15 and c[2] > 2 * c[0] and c[2] > 1.5 * c[1])(mean_col(p)))   # blue dominant (the colours are stored linear: 0.60 sRGB reads ~0.32)
        red = sum(p.area for p in front if (lambda c: c[0] > 0.45 and c[1] < 0.2)(mean_col(p)))
        white = [p for p in front if me.materials[p.material_index].name == 'M_HTS_Infra_Paint' and min(mean_col(p)) > 0.6 and p.center.x < K.PLATE_X - 0.002]   # white paint on the symbol layer, in front of the disc
        check('horn sign blue disc, no red (IRC:67-2012 cl.14.11.1)', blue > 0.2 and red < 1e-6, 'blue %.3f red %.3f m2' % (blue, red))
        bell_y = max((v for p in white for v in (me.vertices[i].co.y for i in p.vertices)), default=0.0)
        bulb_y = min((v for p in white for v in (me.vertices[i].co.y for i in p.vertices)), default=0.0)
        check('horn symbol white, bell to the left (Fig 14.57)', white and bell_y > 0.08 and bulb_y < -0.08, '%d white faces, y %.3f .. %.3f' % (len(white), bulb_y, bell_y))
    me = bpy.data.meshes.get('SM_HTS_Rd_KmStone_MDR')
    if me:
        dome = loop_colours_at(me, 0.50, 0.66, 'M_HTS_Infra_Paint')
        check('MDR km stone dome white (IRC:8 cl.5)', dome and sum(is_light(c) for c in dome) > 0.8 * len(dome), len(dome))
    # a sign plate faces the oncoming driver: its front (red border / symbol) lies at the smallest x of the plate
    me = bpy.data.meshes.get('SM_HTS_Rd_SignW_HairpinL')
    if me:
        ink = [v for poly in me.polygons if me.materials[poly.material_index].name == 'M_HTS_Sign_Black' for v in poly.vertices]
        xs = [me.vertices[i].co.x for i in ink]
        check('warning symbol on the -X face', xs and max(xs) < -0.001, (min(xs), max(xs)) if xs else None)
    # every pictogram lies inside the white field of its plate (u = -y, v = z; triangle base at 2.0 + border, circle centre 2.3)
    s3 = math.sqrt(3); ins = K.TRI_BORDER * s3; s_in = K.TRI_SIDE - 2 * ins
    def in_tri(u, v):
        v0 = K.SIGN_Z0 + K.TRI_BORDER; h_in = s_in * s3 / 2
        return v0 - 1e-4 <= v <= v0 + h_in and abs(u) <= (s_in / 2) * (1 - (v - v0) / h_in) + 1e-4
    def in_cir(u, v): return math.hypot(u, v - (K.SIGN_Z0 + K.CIR_D / 2)) <= K.CIR_D / 2 - K.CIR_BORDER + 1e-4
    for n in P:
        if not n.startswith(('SM_HTS_Rd_SignW_', 'SM_HTS_Rd_SignM_')): continue
        me = bpy.data.meshes.get(n); inside = in_tri if 'SignW' in n else in_cir
        ink = {v for poly in me.polygons if poly.center.x < K.PLATE_X - 0.002 for v in poly.vertices}
        out = [i for i in ink if not inside(-me.vertices[i].co.y, me.vertices[i].co.z)]
        check('pictogram inside the field ' + n, not out, '%d of %d vertices out' % (len(out), len(ink)))
    # a second build in the same session gives the same meshes (no .001 copies)
    man2 = K.build_all(None, export=False)
    check('rebuild is idempotent', sorted(man2['pieces']) == sorted(P) and not [m.name for m in bpy.data.meshes if m.name.startswith('SM_HTS_Rd_') and '.0' in m.name])
    # no degenerate faces or sub-millimetre edges: the detail pass (merge + edge cuts + bevel) folded the house assemblies into spikes on Nanite (frames 30 Oct, DX12)
    import bmesh
    for n in P:
        me = bpy.data.meshes.get(n)
        if not me: continue
        bm = bmesh.new(); bm.from_mesh(me)
        tiny = sum(1 for e in bm.edges if e.calc_length() < 0.001); degen = sum(1 for f in bm.faces if f.calc_area() < 1e-7); bm.free()
        check('clean mesh ' + n, tiny == 0 and degen == 0, (tiny, degen))
    # Kumaoni houses, checked by rays like a viewer (head review 30 Oct: posts read as slivers, doors flat orange without frames, ruin ridge floating)
    import parts_batch4 as B4
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
    for hn, info in B4.HOUSE_INFO.items():
        me = bpy.data.meshes.get(hn)
        if not me: check('house built ' + hn, False); continue
        bm = bmesh.new(); bm.from_mesh(me); bm.faces.ensure_lookup_table(); bvh = BVHTree.FromBMesh(bm); col = me.color_attributes.get('Col')
        def hits_along(o, d, maxn=60):
            out = []; p = Vector(o)
            for _ in range(maxn):
                loc, nrm, idx, dist = bvh.ray_cast(p, Vector(d), 100)
                if loc is None: break
                out.append((loc, bm.faces[idx])); p = loc + Vector(d) * 1e-4
            return out
        def lum(face):
            cs = [col.data[l.index].color for l in face.loops]; return sum(0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2] for c in cs) / len(cs)
        for (px, py, z0, z1) in info['posts']:                                       # a post is a solid timber: a ray across it enters and leaves, >= 0.12 apart
            hs = [h for h in hits_along((px - 3.0, py, (z0 + z1) / 2), (1, 0, 0)) if abs(h[0].x - px) < 0.2]
            w = (max(h[0].x for h in hs) - min(h[0].x for h in hs)) if len(hs) >= 2 else 0.0
            check('post solid %s x %.2f' % (hn, px), w >= 0.12, round(w, 3))
        for (oa, ob, za, zb, kind, yf) in info['openings']:
            if kind != 'door': continue
            hs = hits_along(((oa + ob) / 2, yf - 5.0, (za + zb) / 2), (0, 1, 0), 3)
            check('door leaf dark wood %s x %.2f' % (hn, oa), hs and lum(hs[0][1]) < 0.25, round(lum(hs[0][1]), 3) if hs else None)
            ys = set()
            for dx in (0.03, 0.10, 0.17):
                h = hits_along((oa - dx, yf - 5.0, (za + zb) / 2), (0, 1, 0), 1)
                if h: ys.add(round(h[0][0].y, 3))
            check('door frame stepped (3 layers) %s x %.2f' % (hn, oa), len(ys) >= 3, sorted(ys))
            h = hits_along(((oa + ob) / 2, yf - 5.0, zb + 0.15), (0, 1, 0), 1)
            check('door lintel proud %s x %.2f' % (hn, oa), h and h[0][0].y < yf - 0.04, round(h[0][0].y, 3) if h else None)
        if info.get('ruin'):
            rz = [v.co.z for f in bm.faces if me.materials[f.material_index].name == 'M_HTS_Infra_Roof' for v in f.verts]
            sz = [v.co.z for f in bm.faces if me.materials[f.material_index].name == 'M_HTS_Infra_Stone' for v in f.verts]
            check('ruin roof carried by stone %s' % hn, rz and max(rz) <= max(sz) + 0.15, (round(max(rz), 2), round(max(sz), 2)) if rz else None)
        bm.free()
    # no polygon with more than 4 corners: concave n-gons (glyphs, pictograms) were triangulated into shards on the way to UE (frames 30 Oct)
    for n in P:
        me = bpy.data.meshes.get(n)
        if me: check('no n-gons ' + n, max((len(pg.vertices) for pg in me.polygons), default=3) <= 4, max((len(pg.vertices) for pg in me.polygons), default=0))
    # house C: the gerua band must not cover the shop openings (it ran across the shutters)
    me = bpy.data.meshes.get('SM_HTS_Rd_KumaoniHouse_C')
    if me:
        col = me.color_attributes.get('Col'); bad = 0
        for pg in me.polygons:
            c = pg.center
            if c.y < -2.9 and abs(c.x) > 0.3 and abs(c.x) < 3.0 and 0.25 < c.z < 1.05:
                cs = [col.data[li].color for li in pg.loop_indices]; r, g, b = (sum(x[k] for x in cs) / len(cs) for k in range(3))
                if r > 0.4 and 0.15 < g < 0.35 and b < 0.2: bad += 1
        check('gerua band clear of the shop openings', bad == 0, bad)
    # ruin: what is left of the roof rests on the walls (it floated 2 m above them)
    me = bpy.data.meshes.get('SM_HTS_Rd_KumaoniHouse_Ruin')
    if me:
        rz = [me.vertices[i].co.z for pg in me.polygons if me.materials[pg.material_index].name == 'M_HTS_Infra_Roof' for i in pg.vertices]
        check('ruin roof rests on the walls', rz and min(rz) <= 0.2 + 2.4 + 1.2 + 0.05, round(min(rz), 2) if rz else None)
    # W-beam: posts 2 m apart (IRC:119 4.6) -> two posts in a 4 m piece
    if 'SM_HTS_Rd_WBeam_L4' in P:
        check('W-beam piece length 4 m + rail lap', 4.0 <= P['SM_HTS_Rd_WBeam_L4']['size'][0] <= 4.4, P['SM_HTS_Rd_WBeam_L4']['size'][0])
        check('W-beam layout posts 2 m', man.get('layout', {}).get('wbeam_post_pitch') == 2.0)
    # ---- batch 5: the real gantry at Kakrighat (File:NH_109_at_Kakrighat.jpg, CC BY-SA 4.0): sizes, colours, text in front, read from -X
    import parts_batch5 as B5
    gb, gp = 'SM_HTS_Rd_Gantry_NH109_Kakrighat', 'SM_HTS_Rd_GantryPost_R300'
    check('gantry board built', gb in P); check('gantry post built', gp in P)
    if gb in P and gp in P:
        b = P[gb]['bbox']
        check('gantry board 12.2 m wide', near(b[3] - b[2], B5.GT['w'], 0.01), b[3] - b[2])
        check('gantry board 1.85 m high, origin = its lowest edge', near(b[4], 0.0, 0.005) and near(b[5], B5.GT['h'], 0.01), (b[4], b[5]))
        check('gantry board in front of the post line (-X)', b[0] < -0.15 and b[1] <= 0.001, (b[0], b[1]))
        check('gantry board marked overhead (no ground footprint for the placer)', P[gb].get('overhead') is True)
        check('gantry board has collision', P[gb]['collision_boxes'] >= 1)
        me = bpy.data.meshes.get(gb)
        # colour by area (the vertex colours are linear): the header is yellow, the panel green with a white border (photo)
        colv = me.color_attributes.get('Col')
        def share(zlo, zhi, pred):
            tot = hit = 0.0
            for pg in me.polygons:
                if me.materials[pg.material_index].name != 'M_HTS_Infra_Paint' or not (zlo <= pg.center.z <= zhi): continue
                cs = [colv.data[li].color for li in pg.loop_indices]; c = tuple(sum(x[k] for x in cs) / len(cs) for k in range(3))
                tot += pg.area; hit += pg.area if pred(c) else 0.0
            return hit / tot if tot else 0.0
        vp = B5.GT['h'] - B5.GT['header']
        green = lambda c: c[1] > 3 * c[0] and c[1] > 1.5 * c[2] and c[1] > 0.05
        y_share, g_share, w_share = share(vp + 0.01, B5.GT['h'], is_yellow), share(0.0, vp - 0.01, green), share(0.0, vp - 0.01, is_light)
        check('gantry header yellow (photo)', y_share > 0.85, round(y_share, 3))
        check('gantry panel green (photo)', g_share > 0.85, round(g_share, 3))
        check('gantry panel white border (photo)', 0.01 < w_share < 0.10, round(w_share, 3))
        X = B5.GT['x_face']
        white = [pg for pg in me.polygons if me.materials[pg.material_index].name == 'M_HTS_Sign_White']
        black = [pg for pg in me.polygons if me.materials[pg.material_index].name == 'M_HTS_Sign_Black']
        check('gantry white lettering on the panel', len(white) > 200 and all(pg.center.z < B5.GT['h'] - B5.GT['header'] for pg in white), len(white))
        check('gantry black lettering in the header', len(black) > 100 and all(pg.center.z > B5.GT['h'] - B5.GT['header'] for pg in black), len(black))
        check('gantry lettering in front of its face', all(pg.center.x < X - 0.001 for pg in white + black), min(pg.center.x for pg in white + black))
        check('gantry text inside the board', all(abs(me.vertices[i].co.y) < B5.GT['w'] / 2 - 0.03 and 0.0 < me.vertices[i].co.z < B5.GT['h'] for pg in white + black for i in pg.vertices))
        check('gantry Hindi words of the photo loaded', all(k in H._words for k in ('gt_kakrighat_almora', 'gt_kakrighat_kausani', 'gt_kakrighat_bageshwar', 'gt_kakrighat_header')))
        # read like a driver: rays from 40 m before the board (-X) hit the green / yellow face, a ray from behind hits bare metal
        from mathutils import Vector
        from mathutils.bvhtree import BVHTree
        import bmesh as _bm
        bmg = _bm.new(); bmg.from_mesh(me); bmg.faces.ensure_lookup_table(); bvh = BVHTree.FromBMesh(bmg)
        loc, nrm, idx, dist = bvh.ray_cast(Vector((-40, 3.0, 0.45)), Vector((1, 0, 0)), 100)
        check('gantry face looks at the oncoming driver (-X)', loc is not None and nrm.x < -0.9 and me.materials[me.polygons[idx].material_index].name in ('M_HTS_Infra_Paint', 'M_HTS_Sign_White'), (loc, nrm))
        loc, nrm, idx, dist = bvh.ray_cast(Vector((40, 3.0, 0.45)), Vector((-1, 0, 0)), 100)
        check('gantry back is bare metal', loc is not None and me.materials[me.polygons[idx].material_index].name == 'M_HTS_Infra_Metal', (loc,))
        bmg.free()
        pb = P[gp]['bbox']
        mid = [v.co for v in bpy.data.meshes.get(gp).vertices if 1.0 < v.co.z < 7.0]
        check('gantry post 0.30 m, 7.5 m over the ground, 1.0 m planted, base plate 0.36 m (the placer footprint)', near(pb[5], 7.52, 0.01) and near(pb[4], -1.0, 0.005) and near(pb[3], 0.18, 0.005) and near(max(v.x for v in mid) - min(v.x for v in mid), 0.30, 0.005), (pb, max(v.x for v in mid) - min(v.x for v in mid)))
        check('gantry post has collision', P[gp]['collision_boxes'] >= 1)
        check('gantry post reaches over the board with the placer\'s scale (5.5 m + board under 7.5 m)', 5.5 + B5.GT['h'] < 7.5)
    if '--export' in ARGV:
        out = ARGV[ARGV.index('--export') + 1]
        K.build_all(out, export=True)
        for n in P:
            g = P[n[:-6]]['group'] if P[n]['group'] == 'glass' else P[n]['group']
            f = os.path.join(out, K.FOLDERS.get(g, 'misc'), n + '.fbx')
            check('fbx written ' + n, os.path.exists(f) and os.path.getsize(f) > 1000)


if __name__ == '__main__':
    try:
        run()
    except Exception as ex:
        import traceback; traceback.print_exc(); check('kit builds without error', False, repr(ex))
    bad = [r for r in RESULTS if not r[1]]
    print('RESULT %d passed, %d failed' % (len(RESULTS) - len(bad), len(bad)))
    sys.exit(1 if bad else 0)
