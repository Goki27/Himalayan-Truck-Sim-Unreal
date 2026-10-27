"""Toll plaza KIT (Blender, headless): blender -b --python Tools/blender/make_toll_kit.py -- <out_dir> [--words <hindi_words_infra.json>] [--no-export]
Writes SM_HTS_Toll_*.fbx (+ UCX_ collision boxes), the six tileable PBR texture sets and toll_kit_manifest.json (sizes, triangles, the LAYOUT numbers the C++ placer reads).
Numbers: Docs/Research/TOLL_AND_STATION_REFERENCE.md (IRC SP:84: lane 3.2 m, island 1.9 x 25 m, canopy 5.5 m; game values below). Blender's scripting is the one allowed Python.

CONVENTIONS: travel direction +X, left of a driver +Y, Z up, origin on the ground (road level = z 0). One LANE MODULE = LANE_PITCH 5.9 m wide in y, centred on the lane centre; islands stand on the boundaries between modules
(island centre y = lane centre +- 2.65). Along x the plaza reference (x = 0) is the booth centre.
Pieces (all prefixed SM_HTS_Toll_): Island_Core_L12 Island_Nose_L3 (nose points +X, joint at x = 0: use yaw 180 at the approach end) Booth_Single Booth_Double Boom_Housing Boom_Arm_L4p4 (pivot = hinge, closed pose along +y,
open pose = rotate about x) Signal_Post LaneSign_ETC / _Cash / _All (hang from the canopy, face -X, lamp lenses red / green) Reader_Pole RateBoard (display slot) RumbleStrip_W4p0 SpeedHump_W4p0 Cone JerseyBlock_L2 Bollard Drum
Office_Small Office_Admin LampPost_H10 / _Double CctvPole Fence_Seg3 HeightGate_S8 Canopy_Span Canopy_EndCap Canopy_Pillar Apron_5p9x12 Weighbridge_L18"""
import bpy, math, os, sys, json
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import hts_infra as H
from hts_infra import C, Part, Kit

from toll_kit_parts import *            # the numbers (LANE, PITCH, ISL_H, CLEAR ...) and one function per piece


def build_all(out_dir, words_json=None, export=True):
    H.build_textures(os.path.join(os.path.dirname(os.path.abspath(out_dir)), 'InfraTextures'))      # one shared folder for both kits
    if words_json: H.load_words(words_json)
    kit = Kit('toll_kit', out_dir)
    A = kit.add
    A(island_core(), 'island', '12 m core; yellow / black kerb blocks'); A(island_nose(), 'island', 'nose points +X, joint at x = 0; crash cushion drums')
    A(booth_single(), 'booth', '2.4 x 1.6 x 2.8 m, sill 0.9 m above the road, centre x = 0, stands on the island (z = 0.20 is the island top)'); A(booth_double(), 'booth', 'two cabins 3.3 m apart')
    A(boom_housing(), 'barrier', 'origin = ground at the housing; hinge at (0, 0, 1.0)'); A(boom_arm(), 'barrier', 'ANIMATED: origin = hinge, closed along +y, open = rotate 85 deg about x')
    A(signal_post(), 'signal'); A(lane_sign('ETC'), 'sign', 'hangs from the canopy beam, face -X, lens slots red / green'); A(lane_sign('Cash'), 'sign'); A(lane_sign('All'), 'sign')
    A(reader_pole(), 'electronics', 'ETC reader pole, 5.4 m'); A(rate_board(), 'sign', 'slot M_HTS_Infra_Display = numbers column UV 0..1')
    A(rumble_strip(), 'road'); A(speed_hump(), 'road'); A(cone(), 'prop'); A(jersey(), 'prop'); A(bollard(), 'prop'); A(drum(), 'prop')
    A(building('SM_HTS_Toll_Office_Small', 10.0, 5.0, 1, 3.3, C['cream'], C['white']), 'building', 'front = +y'); A(building('SM_HTS_Toll_Office_Admin', 18.0, 8.0, 2, 3.3, C['offwhite'], C['white'], stair=True), 'building', 'front = +y')
    A(lamp_post(False), 'light'); A(lamp_post(True), 'light'); A(cctv_pole(), 'light'); A(fence(), 'fence', 'origin = start post, runs +x 3 m'); A(height_gate(8), 'gate', 'limit bar 4.5 m'); A(height_gate(12), 'gate')
    A(canopy_span(), 'canopy', 'one lane module 5.9 x 13 m, lowest edge 5.5 m, beam at x = 4.0'); A(canopy_endcap(), 'canopy'); A(canopy_pillar(), 'canopy', 'stands on the island at x = 4.0')
    A(apron(), 'road', 'concrete lane slab 5.9 x 12 m, top +0.02'); A(apron_wedge(), 'road', 'funnel wedge, scale x / y per instance'); A(weighbridge(), 'road', 'steel deck flush with the road, cabin at +y')
    if export: kit.export()
    return kit.manifest(dict(layout=LAYOUT))


# ------------------------------------------------------------------------------------------------ the plaza recipe (the C++ placer does the same arithmetic: golden test Hts.WorldGen.Toll)
LAYOUT = dict(lane=LANE, island=ISL, pitch=PITCH, island_h=ISL_H, island_core=ISL_CORE, island_nose=ISL_NOSE, island_total=ISL_CORE + 2 * ISL_NOSE, canopy_depth=CAN_D, pillar_x=PILLAR_X,
              canopy_clear=CLEAR, boom_length=BOOM_L, boom_hinge_z=1.0, boom_hinge_y_from_island_centre=ISL / 2 - 0.4, boom_x_single=2.2, boom_x_double=4.8, apron_length=12.0, rumble_x=[-46.0, -40.0, -34.0],
              hump_x=-26.0, lane_sign_x=-6.2, rate_board_x=-60.0, reader_pole_x=-50.0, height_gate_x=-70.0, stop_line_x=-1.5, truck_len=8.0, funnel_len=40.0, fence_every=3.0, lamp_x=[-12.0, 12.0])


def lane_types(n):
    t = ['All'] * n
    t[0] = 'ETC'; t[-1] = 'ETC'
    if n >= 3: t[n // 2] = 'Cash'
    return t


def assemble(n, road_half=3.5, doubles=(), with_extras=True):
    """Instances [(piece, x, y, z, yaw_deg, sx, sy)] of a plaza of n booth lanes in the kit frame (travel +x, centre line y = 0, road level z 0; lane k has its centre at (k - (n - 1) / 2) * PITCH)."""
    P = PITCH; out = []
    A = lambda piece, x, y, z=0.0, yaw=0.0, sx=1.0, sy=1.0: out.append(('SM_HTS_Toll_' + piece, x, y, z, yaw, sx, sy))
    types = lane_types(n)
    for k in range(n + 1):
        yi = (k - n / 2.0) * P
        A('Island_Core_L12', 0, yi); A('Island_Nose_L3', -ISL_CORE / 2, yi, yaw=180.0); A('Island_Nose_L3', ISL_CORE / 2, yi)
        A('Canopy_Pillar', PILLAR_X, yi, ISL_H); A('Canopy_EndCap', 0, yi) if k in (0, n) else None
        if 1 <= k <= n - 1 or (n == 1 and k == 0):
            A('Booth_Double' if k in doubles else 'Booth_Single', 0, yi, 0.0)
    for k in range(n):
        yc = (k - (n - 1) / 2.0) * P; yi = (k - n / 2.0) * P
        rev = yc < -1e-9                                          # lanes right of the centre line serve the opposite direction (left-hand traffic): their furniture is turned 180 deg about the lane centre
        R = (lambda piece, x, y, z=0.0, yaw=0.0, sx=1.0, sy=1.0: A(piece, -x, 2 * yc - y, z, yaw + 180.0, sx, sy)) if rev else A
        A('Canopy_Span', 0, yc)
        R('LaneSign_' + types[k], LAYOUT['lane_sign_x'], yc)
        for xa in (-12.0, 0.0, 12.0): A('Apron_5p9x12', xa, yc)
        for xr in LAYOUT['rumble_x']: R('RumbleStrip_W4p0', xr, yc)
        R('SpeedHump_W4p0', LAYOUT['hump_x'], yc)
        bx = LAYOUT['boom_x_double'] if (k in doubles or k + 1 in doubles) else LAYOUT['boom_x_single']
        R('Boom_Housing', bx, yi + ISL / 2 - 0.4 + 0.0, ISL_H)
        R('Boom_Arm_L4p4', bx, yi + ISL / 2 - 0.4, ISL_H + LAYOUT['boom_hinge_z'])
        R('Signal_Post', bx + 0.6, yi - 0.45 + ISL / 2, ISL_H, 180.0)
    half = n * P / 2.0
    if with_extras:
        fl = LAYOUT['funnel_len']; xe = 18.0                      # the aprons end at x = +-18
        grow = half - road_half
        for sgn in (1, -1):
            A('Apron_Wedge_L10', -xe - fl, sgn * road_half, 0.0, 0.0, fl / 10.0, sgn * grow)
            A('Apron_Wedge_L10', xe + fl, sgn * road_half, 0.0, 180.0, fl / 10.0, -sgn * grow)
        for sgn in (1, -1):
            for i in range(-6, 7):
                A('Fence_Seg3', i * 3.0 - 1.5, sgn * (half + 1.5))
            for xl in LAYOUT['lamp_x']: A('LampPost_H10', xl, sgn * (half + 2.5), 0.0, 0.0 if sgn > 0 else 180.0)
        A('Office_Small', 24.0, half + 9.0, 0.0, 180.0)
        edge = lambda x: road_half + (half - road_half) * min(1.0, max(0.0, (x + 18.0 + fl) / fl))     # half width of the paved funnel at x
        for sgn in (1, -1):                                       # approach furniture of both directions: +x travel keeps its left (+y), -x travel is the same turned 180 deg about the plaza centre
            xr, xp, xh = LAYOUT['rate_board_x'], LAYOUT['reader_pole_x'], LAYOUT['height_gate_x']
            A('RateBoard', sgn * xr, sgn * (edge(xr) + 2.0), 0.0, 0.0 if sgn > 0 else 180.0)
            A('Reader_Pole', sgn * xp, sgn * (edge(xp) + 1.2), 0.0, 0.0 if sgn > 0 else 180.0)
            A('HeightGate_S8', sgn * xh, 0.0, 0.0, 0.0 if sgn > 0 else 180.0)
    return out


if __name__ == '__main__':
    argv = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
    out = argv[0] if argv else os.path.join(HERE, '..', '..', 'Data', 'Furniture', 'TollKit')
    words = argv[argv.index('--words') + 1] if '--words' in argv else None
    man = build_all(out, words, export='--no-export' not in argv)
    print('toll kit: %d pieces, %d triangles' % (man['piece_count'], man['tris_total']))
    for n, pc in man['pieces'].items(): print('  %-36s %5d tris  %s' % (n, pc['tris'], pc['size']))
