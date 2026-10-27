"""Modular TRAIN STATION kit (Blender, headless): blender -b --python Tools/blender/make_station_kit.py -- <out_dir> [--words <hindi_words_infra.json>] [--no-export]
Writes SM_HTS_Stn_*.fbx (+ UCX_ collision boxes) and station_kit_manifest.json (sizes, triangles and the LAYOUT numbers the C++ placer reads). Numbers: Docs/Research/TOLL_AND_STATION_REFERENCE.md part 2.
Blender's scripting is the one allowed Python.

CONVENTIONS: the TRACK runs along +X, the track centre line is y = 0 and z = 0 is the ground (top of the ballast). Rail head z = RAIL_HEAD, platform top z = PLAT_TOP (0.84 m above the rail head, broad gauge 1.676 m).
A SIDE platform stands on the +Y side: its track-side face is y = COPING (1.675 m from the track centre), it is 4.5 m wide. An ISLAND platform piece is centred on its own axis y = 0 (6.0 m wide): the tracks lie at
y = +-(3.0 + 1.675) from that axis. Buildings: front facade (platform side) at y = 0 facing -y, the building grows toward +y, floor at platform level, origin on the ground at the centre of the front facade.
Grid: 3 m cell, 6 m bay along x.
Pieces (all prefixed SM_HTS_Stn_): Platform_Side_L6 Platform_Island_L6 Platform_Side_Ramp_L6 Platform_Island_Ramp_L6 Shed_Side_Bay_L6 Shed_Island_Bay_L6 Shelter_Gable_6x3 Ticket_Hut_4p5x3 Building_Small Building_Medium
Building_Terminus Fob_Deck_L6 Fob_Landing_3x3 Fob_Stair_Flight_H3 Fob_Column Bench_Steel_L2 Lamp_Post_H4p5 Bin Clock_Post NameBoard_L30 PlatformNo_1 / _2 / _3 Signal_Post Fence_Seg3 Kiosk_3x3 Track_Stub_L6 Track_Buffer_Stop
Crossing_Panel_L6 Crossing_Arm_L4p5 Crossing_Housing Crossing_Cross_Sign Wall_Stone_L3 Pillar_Verandah Goods_Shed Water_Column"""
import bpy, math, os, sys, json
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import hts_infra as H
from hts_infra import C, Part, Kit
from station_kit_parts import *          # the numbers (GAUGE, PLAT_TOP, COPING ...) and one function per piece
from toll_kit_parts import window

def build_all(out_dir, words_json=None, export=True):
    H.build_textures(os.path.join(os.path.dirname(os.path.abspath(out_dir)), 'InfraTextures'))      # one shared folder for both kits
    if words_json: H.load_words(words_json)
    kit = Kit('station_kit', out_dir)
    A = kit.add
    A(platform_side(), 'platform', 'side platform 4.5 m, coping face 1.675 m from the track centre, top 1.04 m (0.84 over the rail head)')
    A(platform_island(), 'platform', 'island platform 6.0 m, origin on its own axis'); A(platform_side(True), 'platform', 'end ramp 1:6, falls toward +x'); A(platform_island(True), 'platform')
    A(shed_side(), 'canopy', 'steel Y-column bay 6 m, roof underside 4.8 .. 5.6 m over the platform'); A(shed_island(), 'canopy'); A(shelter_gable(), 'canopy', 'open gable shelter for halts')
    A(building_small(), 'building', '12 x 6 m, front facade y = 0 faces -y (the platform), floor at platform level'); A(building_medium(), 'building', '24 x 7 m + porch with clock'); A(building_terminus(), 'building', '40 x 12 m with a clock tower')
    A(ticket_hut(), 'building'); A(kiosk(), 'prop'); A(goods_shed(), 'building'); A(wall_stone(), 'wall'); A(pillar_verandah(), 'wall'); A(water_column(), 'prop')
    A(fob_deck(), 'fob', 'deck over the tracks: runs along y, top at %.2f m (6.5 m clear over the rail head)' % DECK_TOP); A(fob_landing(), 'fob'); A(fob_flight(), 'fob', 'climbs toward -x, 19 risers'); A(fob_column(), 'fob')
    A(bench(), 'prop'); A(lamp_post(), 'prop'); A(bin_(), 'prop'); A(clock_post(), 'prop'); A(name_board(), 'sign', 'lettering by the placer: sign kit glyphs + Hindi word'); A(platform_no(1), 'sign'); A(platform_no(2), 'sign'); A(platform_no(3), 'sign')
    A(signal_post(), 'signal'); A(fence(), 'fence')
    A(track_stub(), 'track', 'broad gauge 1.676 m, 60 kg rails, sleepers 2.6 m every 0.6 m, ballast; no collision'); A(buffer_stop(), 'track')
    A(crossing_panel(), 'crossing'); A(crossing_housing(), 'crossing'); A(crossing_arm(), 'crossing', 'ANIMATED: origin = hinge'); A(crossing_sign(), 'crossing')
    if export: kit.export()
    return kit.manifest(dict(layout=LAYOUT))


LAYOUT = dict(gauge=GAUGE, rail_head=RAIL_HEAD, plat_top=PLAT_TOP, coping=COPING, side_w=SIDE_W, island_w=ISL_W, bay=BAY, deck_top=DECK_TOP, fob_w=FOB_W, flight_run=19 * 0.30, flight_rise=19 * STEP_RISE,
              track_pitch=5.3, building_clear_y=0.0, shed_clear_underside=ROOF_LOW)


def assemble(kind, bays=None):
    """Instances [(piece, x, y, z, yaw_deg, sx, sy)] of a station in the kit frame + its footprint {x0, x1, y0, y1}. Track 0 runs along x on y = 0, trains arrive from -x. Every piece stands at z = 0 (the pieces carry
    their platform height). halt: 1 side platform (y > 0), 8 bays, gable shelter + ticket hut. medium: side platform with the medium building + an island platform (track 1 at y = -9.35) + a foot overbridge,
    14 bays. terminus: 3 tracks that END at x = +L/2 (buffer stops), side platform with the terminus building + 2 island platforms, 18 bays. A level crossing follows the platforms of halt and medium."""
    out = []
    A = lambda piece, x, y, z=0.0, yaw=0.0, sx=1.0, sy=1.0: out.append(('SM_HTS_Stn_' + piece, x, y, z, yaw, sx, sy))
    nb = bays or {'halt': 8, 'medium': 14, 'terminus': 18}[kind]
    L = nb * BAY; x0 = -L / 2; x1 = L / 2
    yb = COPING + SIDE_W                                                   # back edge of the side platform
    pitch = 2 * COPING + ISL_W                                              # track pitch with an island between = 9.35 m
    tracks = {'halt': [0.0], 'medium': [0.0, -pitch], 'terminus': [0.0, -pitch, -2 * pitch]}[kind]
    islands = {'halt': [], 'medium': [-(COPING + ISL_W / 2)], 'terminus': [-(COPING + ISL_W / 2), -(COPING + ISL_W / 2) - pitch]}[kind]
    rx0 = x0 - 24.0; rx1 = x1 + (0.0 if kind == 'terminus' else 24.0)
    n_trk = int(math.ceil((rx1 - rx0) / 6.0))
    for ty in tracks:
        for i in range(n_trk): A('Track_Stub_L6', rx0 + 3.0 + i * 6.0, ty)
        if kind == 'terminus': A('Track_Buffer_Stop', rx0 + n_trk * 6.0, ty)
    for i in range(nb):                                                    # platforms and sheds
        x = x0 + BAY / 2 + i * BAY
        A('Platform_Side_L6', x, 0.0)
        if kind != 'halt': A('Shed_Side_Bay_L6', x, 0.0)
        for yi in islands:
            A('Platform_Island_L6', x, yi); A('Shed_Island_Bay_L6', x, yi)
    A('Platform_Side_Ramp_L6', x0 - BAY / 2, 0.0, 0.0, 0.0, -1.0, 1.0)     # arrival end: falls toward -x (mirrored in x)
    for yi in islands: A('Platform_Island_Ramp_L6', x0 - BAY / 2, yi, 0.0, 180.0)
    if kind != 'terminus':
        A('Platform_Side_Ramp_L6', x1 + BAY / 2, 0.0)
        for yi in islands: A('Platform_Island_Ramp_L6', x1 + BAY / 2, yi)
    if kind == 'halt':                                                     # buildings
        A('Shelter_Gable_6x3', x0 + L * 0.30, yb - 1.9); A('Ticket_Hut_4p5x3', x0 + L * 0.72, yb)
        for xf in range(int(x0) - 3, int(x1) + 6, 3): A('Fence_Seg3', float(xf), yb + 0.4)
    elif kind == 'medium':
        A('Building_Medium', x0 + L * 0.34, yb); A('Kiosk_3x3', x0 + L * 0.80, yb - 1.9)
    else:
        A('Building_Terminus', x0 + L * 0.5, yb); A('Goods_Shed', x0 + L * 0.5, yb + 20.0); A('Water_Column', x1 - 16.0, 3.0)
    bld = {'halt': (x0 + L * 0.72 - 2.9, x0 + L * 0.72 + 2.9), 'medium': (x0 + L * 0.34 - 13.0, x0 + L * 0.34 + 13.0), 'terminus': (x0 + L * 0.5 - 21.0, x0 + L * 0.5 + 21.0)}[kind]
    kio = (x0 + L * 0.80) if kind == 'medium' else None
    under = lambda x, w=1.0: bld[0] - w < x < bld[1] + w or (kio is not None and abs(x - kio) < 2.8 + w)                      # a building (with its verandah) stands there: no lamps, bins, clocks, hanging signs
    rows = [('side', 0.0)] + [('island', yi) for yi in islands]                  # furniture of every platform
    for k, (typ, ya) in enumerate(rows):
        yfurn = (yb - 0.35) if typ == 'side' else ya + 1.7
        ylamp = (COPING + 1.5) if typ == 'side' else ya - 1.6
        for xn in (x0 + 9.0, x1 - 9.0):
            if typ == 'side': A('NameBoard_L30', xn, yb - 0.6)
            else: A('NameBoard_L30', xn, ya + 0.4); A('NameBoard_L30', xn, ya - 0.4, 0.0, 180.0)      # one face to each track
        for j in range(1, nb, 2):
            xx = x0 + j * BAY
            if typ != 'side' or not under(xx - 1.5, 0.3): A('Bench_Steel_L2', xx - 1.5, yfurn)
            if not under(xx + 1.5): A('Lamp_Post_H4p5', xx + 1.5, ylamp)
            if j % 4 == 1 and not under(xx + 2.8): A('Bin', xx + 2.8, yfurn)
        xclk = x0 + L * 0.45 if not under(x0 + L * 0.45) else x0 + L * 0.9
        A('Clock_Post', xclk, (COPING + 1.2) if typ == 'side' else ya)
        if kind != 'halt':
            for xp in (x0 + L * 0.2, x0 + L * 0.8):
                if not under(xp): A('PlatformNo_%d' % min(k + 1, 3), xp, (COPING + 2.7) if typ == 'side' else ya)
    for ty in tracks: A('Signal_Post', x0 - 20.0, ty + 2.6, 0.0, 180.0)      # colour-light signals left of every track, lamps toward the arriving train
    if kind != 'terminus':
        for ty in tracks: A('Signal_Post', x1 + 20.0, ty - 2.6, 0.0, 0.0)  # the same for the opposite direction (left of a train that runs toward -x)
    if kind == 'medium':                                                   # foot overbridge: landings (xf, ys) and (xf, yi), the deck between, 2 flights + a landing toward +x on each side
        xf = x0 + L * 0.55; ys = COPING + 2.4; yi = islands[0]
        span = (ys - 1.5) - (yi + 1.5)
        A('Fob_Deck_L6', xf, (ys - 1.5 + yi + 1.5) / 2.0, 0.0, 0.0, 1.0, span / 6.0)
        zmid = PLAT_TOP + (DECK_TOP - PLAT_TOP) / 2
        for yy in (ys, yi):
            A('Fob_Landing_3x3', xf, yy, DECK_TOP)
            for dx in (-1.1, 1.1): A('Fob_Column', xf + dx, yy, PLAT_TOP)
            xb1 = xf + 1.5 + 19 * 0.30
            A('Fob_Stair_Flight_H3', xb1, yy, zmid)
            xm = xb1 + 1.5
            A('Fob_Landing_3x3', xm, yy, zmid)
            for dx in (-1.1, 1.1): A('Fob_Column', xm + dx, yy, PLAT_TOP, 0.0, 1.0, 1.0)
            A('Fob_Stair_Flight_H3', xm + 1.5 + 19 * 0.30, yy, PLAT_TOP)
    if kind != 'terminus':                                                 # level crossing after the platforms: the road runs along y across every track (6 m wide along x)
        xc = x1 + 14.0
        for ty in tracks: A('Crossing_Panel_L6', xc, ty)
        for sy_, yy in ((1, 3.0), (-1, min(tracks) - 3.0)):
            for sx_ in (1, -1):
                A('Crossing_Housing', xc + sx_ * 3.4, yy + sy_ * 0.3)
                A('Crossing_Arm_L4p5', xc + sx_ * 3.4, yy + sy_ * 0.3, 1.0, 90.0 if sx_ > 0 else -90.0)
            A('Crossing_Cross_Sign', xc + 3.4, yy + sy_ * 1.5, 0.0, 0.0 if sy_ > 0 else 180.0)
    foot = dict(x0=x0 - 24.0, x1=(x1 + 8.0 if kind == 'terminus' else x1 + 40.0), y0=min(tracks) - ((ISL_W + COPING + 3.0) if kind != 'halt' else 6.0), y1=yb + (32.0 if kind == 'terminus' else 8.0 if kind == 'halt' else 10.0))
    return out, foot


def main():
    argv = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
    out = argv[0] if argv else os.path.join(HERE, '..', '..', 'Data', 'Furniture', 'StationKit')
    words = argv[argv.index('--words') + 1] if '--words' in argv else None
    man = build_all(out, words, export='--no-export' not in argv)
    print('station kit: %d pieces, %d triangles' % (man['piece_count'], man['tris_total']))
    for n, pc in man['pieces'].items(): print('  %-36s %5d tris  %s' % (n, pc['tris'], pc['size']))


if __name__ == '__main__':
    main()
