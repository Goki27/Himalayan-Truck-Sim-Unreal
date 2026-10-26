"""Toll plaza KIT (Blender, headless): blender -b --python Tools/blender/make_toll_kit.py -- <out_dir> [--words <hindi_words_infra.json>] [--no-export]
Writes SM_HTS_Toll_*.fbx (+ UCX_ collision boxes), the six tileable PBR texture sets and toll_kit_manifest.json (sizes, triangles, the LAYOUT numbers the C++ placer reads).
Numbers: Docs/Research/TOLL_AND_STATION_REFERENCE.md (IRC SP:84: lane 3.2 m, island 1.9 x 25 m, canopy 5.5 m; game values below). Blender's scripting is the one allowed Python.

CONVENTIONS: travel direction +X, left of a driver +Y, Z up, origin on the ground (road level = z 0). One LANE MODULE = LANE_PITCH 5.3 m wide in y, centred on the lane centre; islands stand on the boundaries between modules
(island centre y = lane centre +- 2.65). Along x the plaza reference (x = 0) is the booth centre.
Pieces (all prefixed SM_HTS_Toll_): Island_Core_L12 Island_Nose_L3 (nose points +X, joint at x = 0: use yaw 180 at the approach end) Booth_Single Booth_Double Boom_Housing Boom_Arm_L3p8 (pivot = hinge, closed pose along +y,
open pose = rotate about x) Signal_Post LaneSign_ETC / _Cash / _All (hang from the canopy, face -X, lamp lenses red / green) Reader_Pole RateBoard (display slot) RumbleStrip_W3p4 SpeedHump_W3p4 Cone JerseyBlock_L2 Bollard Drum
Office_Small Office_Admin LampPost_H10 / _Double CctvPole Fence_Seg3 HeightGate_S8 Canopy_Span Canopy_EndCap Canopy_Pillar Apron_5p3x12 Weighbridge_L18"""
import bpy, math, os, sys, json
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import hts_infra as H
from hts_infra import C, Part, Kit

# ------------------------------------------------------------------------------------------------ the numbers
LANE = 3.4               # clear lane between two islands (SP:84 3.2 m; +0.2 m margin for a keyboard driver)
ISL = 1.9                # island width (SP:84)
PITCH = LANE + ISL       # 5.3 m module
ISL_H = 0.20             # kerb height
ISL_CORE = 12.0; ISL_NOSE = 3.0
CLEAR = 5.5              # under the canopy beam
CAN_D = 13.0             # canopy depth along x
PILLAR_X = 4.0           # pillar / beam position behind the booth centre (a double booth ends at 3.3)
BOOM_L = 3.8
GLASS = 'glass'
T = H.TILE_M


def island_core():
    p = Part('SM_HTS_Toll_Island_Core_L12')
    L = ISL_CORE / 2; w = ISL / 2
    p.box(-L, L, -w, w, 0, ISL_H, 'conc', C['conc'], skip=('+y', '-y', '-z'))
    n = int(ISL_CORE)
    for k in range(n):                                         # kerb faces painted in 1 m yellow / black blocks
        x0 = -L + k; x1 = x0 + 1; t = C['yellow'] if k % 2 == 0 else C['black']
        p.face([(x0, w, 0), (x1, w, 0), (x1, w, ISL_H), (x0, w, ISL_H)], 'paint', t, uvscale=0.5) if False else None
        p.face([(x1, w, 0), (x0, w, 0), (x0, w, ISL_H), (x1, w, ISL_H)], 'paint', t)
        p.face([(x0, -w, 0), (x1, -w, 0), (x1, -w, ISL_H), (x0, -w, ISL_H)], 'paint', t)
    p.col(-L, L, -w, w, 0, ISL_H)
    return p


def island_nose():
    p = Part('SM_HTS_Toll_Island_Nose_L3')
    pts = [(0, -0.95), (2.5, -0.40), (3.0, -0.22), (3.0, 0.22), (2.5, 0.40), (0, 0.95)]
    n = len(pts)
    lo = [(x, y, 0) for x, y in pts]; hi = [(x, y, ISL_H) for x, y in pts]
    for k in range(n):
        k2 = (k + 1) % n
        t = C['yellow'] if k % 2 == 0 else C['black']
        p.face([lo[k], lo[k2], hi[k2], hi[k]], 'paint', t)
    p.face(hi, 'conc', C['conc'])
    p.face([lo[0], lo[-1], lo[-2], lo[-3], lo[-4], lo[-5]][::1], 'conc', C['conc_d']) if False else None
    # crash cushion: three stacked drums, yellow / black, and a chevron plate behind it
    for i in range(3):
        p.cyl(2.45, 0, ISL_H + i * 0.32, ISL_H + (i + 1) * 0.32, 0.30, 10, 'paint', C['yellow'] if i % 2 == 0 else C['black'], cap_top=(i == 2), cap_bot=False)
    p.box(1.60, 1.68, -0.42, 0.42, ISL_H, ISL_H + 1.25, 'paint', C['yellow'], mats={'-x': ('paint', C['black'])})
    p.col(0, 3.0, -0.95, 0.95, 0, ISL_H + 0.96)
    return p


def booth_into(p, cx, wall=C['white'], band=C['dblue']):
    L, W, t = 2.4, 1.6, 0.08
    z0 = ISL_H; zp = z0 + 0.12; zw = zp
    ztop = z0 + 2.42                                              # booth height: roof underside; sill 0.9 above the road = 1.10 here
    p.box(cx - L / 2 - 0.05, cx + L / 2 + 0.05, -W / 2 - 0.05, W / 2 + 0.05, z0, zp, 'conc', C['conc_d'], skip=('-z',))
    sill, head = 1.10, 2.10
    for sy in (1, -1):                                            # long walls with the window
        y0, y1 = (W / 2 - t, W / 2) if sy > 0 else (-W / 2, -W / 2 + t)
        p.box(cx - L / 2, cx + L / 2, y0, y1, zw, sill, 'paint', wall, skip=('-z',))
        p.box(cx - L / 2, cx + L / 2, y0, y1, head, ztop, 'paint', band, skip=('-z',))
        for (xa, xb) in ((cx - L / 2, cx - 0.9), (cx + 0.9, cx + L / 2)):
            p.box(xa, xb, y0, y1, sill, head, 'paint', wall)
        ym = (y0 + y1) / 2
        p.face([(cx - 0.9, ym, sill), (cx + 0.9, ym, sill), (cx + 0.9, ym, head), (cx - 0.9, ym, head)], GLASS, C['glass'], uvs=[(0, 0)] * 4)
        p.face([(cx - 0.9, ym, sill), (cx - 0.9, ym, head), (cx + 0.9, ym, head), (cx + 0.9, ym, sill)], GLASS, C['glass'], uvs=[(0, 0)] * 4)
        p.box(cx - 0.95, cx + 0.95, (W / 2 if sy > 0 else -W / 2 - 0.14) , (W / 2 + 0.14 if sy > 0 else -W / 2), sill - 0.08, sill, 'metal', C['dgrey'])   # window ledge
    # front (-x) wall with a wide window, rear (+x) wall with the door
    p.box(cx - L / 2, cx - L / 2 + t, -W / 2 + t, W / 2 - t, zw, sill, 'paint', wall, skip=('-z',))
    p.box(cx - L / 2, cx - L / 2 + t, -W / 2 + t, W / 2 - t, head, ztop, 'paint', band, skip=('-z',))
    for (ya, yb) in ((-W / 2 + t, -0.5), (0.5, W / 2 - t)):
        p.box(cx - L / 2, cx - L / 2 + t, ya, yb, sill, head, 'paint', wall)
    xm = cx - L / 2 + t / 2
    p.face([(xm, -0.5, sill), (xm, 0.5, sill), (xm, 0.5, head), (xm, -0.5, head)], GLASS, C['glass'], uvs=[(0, 0)] * 4)
    p.face([(xm, 0.5, sill), (xm, -0.5, sill), (xm, -0.5, head), (xm, 0.5, head)], GLASS, C['glass'], uvs=[(0, 0)] * 4)
    p.box(cx + L / 2 - t, cx + L / 2, -W / 2 + t, W / 2 - t, head, ztop, 'paint', band, skip=('-z',))
    p.box(cx + L / 2 - t, cx + L / 2, -W / 2 + t, -0.4, zw, head, 'paint', wall)
    p.box(cx + L / 2 - t, cx + L / 2, 0.4, W / 2 - t, zw, head, 'paint', wall)
    p.box(cx + L / 2 - t, cx + L / 2, -0.4, 0.4, zw, head, 'paint', C['dgrey'])                     # door
    p.box(cx + L / 2, cx + L / 2 + 0.35, -0.45, 0.45, z0, zp, 'conc', C['conc'])                  # step
    p.box(cx - 1.0, cx + 1.0, -0.62, 0.62, zw, zw + 0.75, 'paint', C['dgrey'], skip=('-z',))        # counter inside
    p.box(cx - L / 2 - 0.18, cx + L / 2 + 0.18, -W / 2 - 0.18, W / 2 + 0.18, ztop, ztop + 0.14, 'paint', C['white'])   # roof
    p.box(cx - 0.35, cx + 0.35, -0.25, 0.25, ztop + 0.14, ztop + 0.45, 'metal', C['grey'])         # air conditioner
    p.cyl(cx - L / 2 + 0.2, 0, ztop + 0.14, ztop + 0.26, 0.07, 8, 'amber', None)                    # beacon


def booth_single():
    p = Part('SM_HTS_Toll_Booth_Single'); booth_into(p, 0.0)
    p.col(-1.25, 1.25, -0.85, 0.85, ISL_H, ISL_H + 2.7)
    return p


def booth_double():
    p = Part('SM_HTS_Toll_Booth_Double'); booth_into(p, -1.65); booth_into(p, 1.65)
    p.box(-0.5, 0.5, -0.9, 0.9, ISL_H + 2.42, ISL_H + 2.56, 'paint', C['white'])               # roof between the cabins
    p.box(-0.5, 0.5, -0.8, 0.8, ISL_H, ISL_H + 2.42, 'paint', C['white'], skip=('-x', '+x'))
    p.col(-2.95, 2.95, -0.85, 0.85, ISL_H, ISL_H + 2.7)
    return p


def boom_housing():
    p = Part('SM_HTS_Toll_Boom_Housing')
    p.box(-0.18, 0.18, -0.36, 0.0, 0.0, 1.15, 'paint', C['yellow'], mats={'+z': ('metal', C['dgrey'])})
    p.box(-0.2, 0.2, -0.38, 0.02, 1.15, 1.2, 'metal', C['dgrey'])
    p.cyl(0.0, -0.18, 1.2, 1.3, 0.06, 8, 'amber', None)
    p.box(-0.07, 0.07, 0.0, 0.06, 0.93, 1.07, 'metal', C['dgrey'])                              # hub (the arm turns on x = 0, z = 1.0)
    p.col(-0.2, 0.2, -0.38, 0.06, 0.0, 1.3)
    return p


def boom_arm():
    p = Part('SM_HTS_Toll_Boom_Arm_L3p8')
    n = 8; seg = BOOM_L / n
    for k in range(n):                                          # red / white stripes
        y0 = 0.06 + k * seg; y1 = y0 + seg
        p.box(-0.045, 0.045, y0, y1, -0.05, 0.05, 'paint', C['red'] if k % 2 == 0 else C['white'])
    p.box(-0.05, 0.05, -0.30, 0.06, -0.06, 0.06, 'metal', C['dgrey'])                          # counter weight stub
    return p


def signal_post():
    p = Part('SM_HTS_Toll_Signal_Post')
    p.cyl(0, 0, 0, 1.35, 0.045, 8, 'metal', C['dgrey'])
    p.box(-0.08, 0.08, -0.14, 0.14, 1.35, 1.80, 'metal', C['black'])
    for i, m in enumerate(('red', 'green')):
        zc = 1.69 - i * 0.22
        p.face([(-0.082, 0.1, zc - 0.08), (-0.082, -0.1, zc - 0.08), (-0.082, -0.1, zc + 0.08), (-0.082, 0.1, zc + 0.08)], m, None, uvs=[(0, 0)] * 4)
    p.col(-0.1, 0.1, -0.15, 0.15, 0, 1.8)
    return p


def lane_sign(kind):
    names = {'ETC': ('SM_HTS_Toll_LaneSign_ETC', 'E-TOLL', 'etoll', C['green']), 'Cash': ('SM_HTS_Toll_LaneSign_Cash', 'CASH', 'nakad', C['yellow']),
             'All': ('SM_HTS_Toll_LaneSign_All', 'ALL VEHICLES', 'sabhi', C['blue'])}
    name, en, hi, col = names[kind]
    p = Part(name)
    W, Hh, z0 = 3.2, 0.9, 4.55
    ink = 'inkb' if kind == 'Cash' else 'ink'
    p.box(-0.04, 0.04, -W / 2, W / 2, z0, z0 + Hh, 'paint', col, mats={'-x': ('paint', col)})
    for sy in (1, -1):                                          # rods to the canopy
        p.box(-0.02, 0.02, sy * 1.2 - 0.02, sy * 1.2 + 0.02, z0 + Hh, CLEAR, 'metal', C['dgrey'])
    xf = -0.04
    for sy, m in ((1, 'red'), (-1, 'green')):                    # lamp lenses (red cross on the left, green arrow on the right, as the driver sees it)
        yc = sy * 1.25
        p.face([(xf - 0.003, yc + 0.28, z0 + 0.12), (xf - 0.003, yc - 0.28, z0 + 0.12), (xf - 0.003, yc - 0.28, z0 + Hh - 0.12), (xf - 0.003, yc + 0.28, z0 + Hh - 0.12)], m, None, uvs=[(0, 0)] * 4)
    if kind == 'ETC':
        pass
    H.add_text(p, '', (xf - 0.004, 0.0, z0 + 0.50), (0, -1), 0.26, ink, 'center', hindi=hi)
    H.add_text(p, en, (xf - 0.004, 0.0, z0 + 0.15), (0, -1), 0.22, ink, 'center')
    p.col(-0.05, 0.05, -W / 2, W / 2, z0, z0 + Hh)
    return p


def reader_pole():
    p = Part('SM_HTS_Toll_Reader_Pole')
    p.cyl(0, 0, 0, 5.4, 0.07, 8, 'metal', C['steel'])
    p.box(-0.3, 0.3, -0.05, 0.05, 5.3, 5.38, 'metal', C['dgrey'])
    p.box(-0.5, 0.1, -0.7, 0.7, 5.05, 5.25, 'metal', C['dgrey'])                  # antenna box over the lane
    p.box(0.1, 0.4, 0.0, 0.2, 4.2, 4.6, 'metal', C['black'])                      # camera
    p.box(-0.3, 0.3, -0.3, 0.3, 0, 0.3, 'conc', C['conc'])
    p.col(-0.3, 0.3, -0.3, 0.3, 0, 5.4)
    return p


def rate_board(words=True):
    p = Part('SM_HTS_Toll_RateBoard')
    W, Hh, z0 = 3.4, 2.3, 1.6
    p.box(-0.05, 0.05, -W / 2, W / 2, z0, z0 + Hh, 'paint', C['dblue'])
    for sy in (1, -1): p.cyl(0, sy * (W / 2 - 0.35), 0, z0 + Hh + 0.2, 0.06, 8, 'metal', C['steel'])
    xf = -0.05
    p.box(-0.053, -0.05, -W / 2 + 0.08, W / 2 - 0.08, z0 + Hh - 0.62, z0 + Hh - 0.08, 'paint', C['white'])                 # header strip
    H.add_text(p, '', (xf - 0.012, W / 2 - 0.25, z0 + Hh - 0.40), (0, -1), 0.26, 'inkb', 'left', hindi='toldar')
    H.add_text(p, 'TOLL RATES', (xf - 0.012, -W / 2 + 0.25, z0 + Hh - 0.37), (0, -1), 0.17, 'inkb', 'right')
    rows = [('car', 'CAR / JEEP'), ('lcv', 'LCV'), ('bus', 'BUS / TRUCK'), ('axle3', '3 AXLE'), ('axle46', '4-6 AXLE'), ('oversize', 'OVERSIZE')]
    y_left = W / 2 - 0.15
    rh = 0.245
    for i, (hk, en) in enumerate(rows):
        zb = z0 + Hh - 0.75 - (i + 1) * rh + 0.06
        H.add_text(p, '', (xf - 0.004, y_left, zb + 0.09), (0, -1), 0.11, 'ink', 'left', hindi=hk)
        H.add_text(p, en, (xf - 0.004, y_left - 1.05, zb + 0.01), (0, -1), 0.10, 'ink', 'left')
    top = z0 + Hh - 0.75; bot = top - 6 * rh
    c0, c1 = -W / 2 + 0.12, -W / 2 + 1.25                                                   # the display column (UV 0..1, the game puts the numbers there)
    p.face([(xf - 0.004, c1, bot), (xf - 0.004, c0, bot), (xf - 0.004, c0, top), (xf - 0.004, c1, top)], 'display', None, uvs=[(0, 0), (1, 0), (1, 1), (0, 1)])
    p.col(-0.1, 0.1, -W / 2, W / 2, 0, z0 + Hh)
    return p


def rumble_strip():
    p = Part('SM_HTS_Toll_RumbleStrip_W3p4')
    for k in range(4):
        x0 = k * 0.55 - 0.9
        p.box(x0, x0 + 0.30, -LANE / 2, LANE / 2, 0.0, 0.035, 'paint', C['white'], skip=('-z',))
    return p


def speed_hump():
    p = Part('SM_HTS_Toll_SpeedHump_W3p4')
    seg = LANE / 8
    for k in range(8):
        y0 = -LANE / 2 + k * seg; y1 = y0 + seg; t = C['yellow'] if k % 2 == 0 else C['black']
        p.loft([(-0.45, y0, 0), (-0.45, y1, 0), (0.45, y1, 0), (0.45, y0, 0)], [(-0.15, y0, 0.075), (-0.15, y1, 0.075), (0.15, y1, 0.075), (0.15, y0, 0.075)], 'paint', t, cap_bot=False)
    p.col(-0.45, 0.45, -LANE / 2, LANE / 2, 0, 0.075)
    return p


def cone():
    p = Part('SM_HTS_Toll_Cone')
    p.box(-0.2, 0.2, -0.2, 0.2, 0, 0.04, 'rubber', C['black'], skip=('-z',))
    p.cyl(0, 0, 0.04, 0.70, 0.135, 8, 'paint', C['orange'], cap_top=True, cap_bot=False, r1=0.03)
    p.cyl(0, 0, 0.30, 0.42, 0.108, 8, 'paint', C['white'], cap_top=False, cap_bot=False, r1=0.088)
    return p


def jersey():
    p = Part('SM_HTS_Toll_JerseyBlock_L2')
    lo = [(-0.3, -1.0, 0), (0.3, -1.0, 0), (0.3, 1.0, 0), (-0.3, 1.0, 0)]
    mid = [(-0.14, -1.0, 0.8 * 0.4), (0.14, -1.0, 0.8 * 0.4), (0.14, 1.0, 0.8 * 0.4), (-0.14, 1.0, 0.8 * 0.4)]
    p.loft([(-0.3, -1.0, 0), (-0.3, 1.0, 0), (0.3, 1.0, 0), (0.3, -1.0, 0)], [(-0.1, -1.0, 0.8), (-0.1, 1.0, 0.8), (0.1, 1.0, 0.8), (0.1, -1.0, 0.8)], 'conc', C['conc'], cap_bot=False)
    p.box(-0.105, 0.105, -1.0, 1.0, 0.64, 0.8, 'paint', C['red'], skip=('-z', '+z'), mats={})
    p.col(-0.3, 0.3, -1.0, 1.0, 0, 0.8)
    return p


def bollard():
    p = Part('SM_HTS_Toll_Bollard')
    p.cyl(0, 0, 0, 0.9, 0.09, 8, 'paint', C['yellow']); p.cyl(0, 0, 0.55, 0.70, 0.092, 8, 'paint', C['black'], cap_top=False)
    p.col(-0.1, 0.1, -0.1, 0.1, 0, 0.9)
    return p


def drum():
    p = Part('SM_HTS_Toll_Drum')
    for i in range(4):
        p.cyl(0, 0, i * 0.22, (i + 1) * 0.22, 0.28, 10, 'paint', C['red'] if i % 2 == 0 else C['white'], cap_top=(i == 3), cap_bot=False)
    p.col(-0.28, 0.28, -0.28, 0.28, 0, 0.88)
    return p


def window(p, x, y, z, w, h, axis_y=1, mat=GLASS):
    """Glass pane in the plane x = x (axis_y = 0, faces +/-x) or y = y; two sides."""
    if axis_y:
        a = [(x - w / 2, y, z), (x + w / 2, y, z), (x + w / 2, y, z + h), (x - w / 2, y, z + h)]
    else:
        a = [(x, y + w / 2, z), (x, y - w / 2, z), (x, y - w / 2, z + h), (x, y + w / 2, z + h)]
    p.face(a, mat, C['glass'], uvs=[(0, 0)] * 4); p.face(a[::-1], mat, C['glass'], uvs=[(0, 0)] * 4)


def building(name, Lx, Wy, floors, fh, wall, roofc, front=+1, stair=False):
    """Plaster block with a flat roof and parapet, plinth, window bands on the front (+y) and the back, a door in the front, an overhanging verandah slab on the front."""
    p = Part(name)
    z0 = 0.45; Ht = floors * fh
    p.box(-Lx / 2 - 0.1, Lx / 2 + 0.1, -Wy / 2 - 0.1, Wy / 2 + 0.1, 0, z0, 'conc', C['conc_d'], skip=('-z',))
    p.box(-Lx / 2, Lx / 2, -Wy / 2, Wy / 2, z0, z0 + Ht, 'conc', wall, skip=('-z', '+z'))
    p.box(-Lx / 2 - 0.15, Lx / 2 + 0.15, -Wy / 2 - 0.15, Wy / 2 + 0.15, z0 + Ht, z0 + Ht + 0.2, 'conc', C['conc'])
    for (a, b, c, d) in ((-Lx / 2 - 0.15, Lx / 2 + 0.15, Wy / 2 + 0.05, Wy / 2 + 0.15), (-Lx / 2 - 0.15, Lx / 2 + 0.15, -Wy / 2 - 0.15, -Wy / 2 - 0.05)):
        p.box(a, b, c, d, z0 + Ht + 0.2, z0 + Ht + 0.7, 'conc', wall)
    for (a, b, c, d) in ((-Lx / 2 - 0.15, -Lx / 2 - 0.05, -Wy / 2 - 0.05, Wy / 2 + 0.05), (Lx / 2 + 0.05, Lx / 2 + 0.15, -Wy / 2 - 0.05, Wy / 2 + 0.05)):
        p.box(a, b, c, d, z0 + Ht + 0.2, z0 + Ht + 0.7, 'conc', wall)
    nwin = max(2, int(Lx // 3.0))
    sx = Lx / nwin
    for f in range(floors):
        zb = z0 + f * fh + 0.95
        for k in range(nwin):
            xc = -Lx / 2 + sx * (k + 0.5)
            for sy in (1, -1):
                yy = sy * (Wy / 2 + 0.01)
                if sy > 0 and f == 0 and k == nwin // 2: continue
                p.box(xc - 0.62, xc + 0.62, min(yy, yy + sy * 0.05), max(yy, yy + sy * 0.05), zb - 0.08, zb + 1.28, 'metal', C['dgrey'], skip=('-z',))
                window(p, xc, yy + sy * 0.052, zb, 1.1, 1.1)
    k = nwin // 2; xc = -Lx / 2 + sx * (k + 0.5)
    p.box(xc - 0.55, xc + 0.55, Wy / 2, Wy / 2 + 0.06, z0, z0 + 2.2, 'paint', C['brown'])                   # door
    p.box(-Lx / 2 - 0.3, Lx / 2 + 0.3, Wy / 2, Wy / 2 + 1.8, z0 + fh - 0.25, z0 + fh - 0.05, 'conc', C['conc'])  # verandah slab (over the ground floor)
    for k2 in range(int(Lx // 3) + 1):
        xp = -Lx / 2 + 0.2 + k2 * (Lx - 0.4) / max(1, int(Lx // 3))
        p.box(xp - 0.1, xp + 0.1, Wy / 2 + 1.6, Wy / 2 + 1.8, z0, z0 + fh - 0.25, 'conc', C['conc'])
    p.box(Lx / 2 - 1.6, Lx / 2 - 0.4, -0.8, 0.8, z0 + Ht + 0.2, z0 + Ht + 0.9, 'metal', C['grey'])        # roof: water tank
    p.cyl(-Lx / 2 + 1.2, 0, z0 + Ht + 0.2, z0 + Ht + 1.6, 0.6, 10, 'paint', C['black'])
    if stair:
        p.box(Lx / 2 + 0.1, Lx / 2 + 1.5, -Wy / 2, -Wy / 2 + 1.2, 0, z0 + fh, 'conc', C['conc'])
        for i in range(8):
            p.box(Lx / 2 + 0.1, Lx / 2 + 1.5, -Wy / 2 - 1.5 + i * 0.2, -Wy / 2 - 1.3 + i * 0.2, 0, (i + 1) * 0.45, 'conc', C['conc_d']) if False else None
    p.col(-Lx / 2 - 0.1, Lx / 2 + 0.1, -Wy / 2 - 0.1, Wy / 2 + 1.8, 0, z0 + Ht + 0.7)
    return p


def lamp_post(double):
    p = Part('SM_HTS_Toll_LampPost_H10_Double' if double else 'SM_HTS_Toll_LampPost_H10')
    p.box(-0.3, 0.3, -0.3, 0.3, 0, 0.35, 'conc', C['conc'])
    p.cyl(0, 0, 0.35, 10.0, 0.15, 8, 'metal', C['steel'], r1=0.07)
    for sy in ((1, -1) if double else (1,)):
        p.box(-0.04, 0.04, 0 if sy > 0 else -2.05, 2.05 if sy > 0 else 0, 9.85, 9.95, 'metal', C['steel'])
        yc = sy * 2.0
        p.box(-0.18, 0.18, yc - 0.45, yc + 0.45, 9.78, 9.9, 'metal', C['dgrey'])
        p.face([(0.12, yc - 0.40, 9.775), (0.12, yc + 0.40, 9.775), (-0.12, yc + 0.40, 9.775), (-0.12, yc - 0.40, 9.775)], 'white', None, uvs=[(0, 0)] * 4)
    p.col(-0.3, 0.3, -0.3, 0.3, 0, 10.0)
    return p


def cctv_pole():
    p = Part('SM_HTS_Toll_CctvPole')
    p.box(-0.25, 0.25, -0.25, 0.25, 0, 0.3, 'conc', C['conc'])
    p.cyl(0, 0, 0.3, 6.0, 0.08, 8, 'metal', C['steel'])
    p.box(0.0, 0.5, -0.1, 0.1, 5.7, 5.95, 'metal', C['black'])
    p.col(-0.25, 0.25, -0.25, 0.25, 0, 6.0)
    return p


def fence():
    p = Part('SM_HTS_Toll_Fence_Seg3')
    for x in (0.0, 3.0):
        p.box(x - 0.04, x + 0.04, -0.04, 0.04, 0, 1.25, 'metal', C['dgreen'])
    for z in (0.30, 0.70, 1.15):
        p.box(0.0, 3.0, -0.02, 0.02, z - 0.025, z + 0.025, 'metal', C['dgreen'])
    for k in range(1, 8):
        p.box(k * 0.375 - 0.012, k * 0.375 + 0.012, -0.015, 0.015, 0.1, 1.15, 'metal', C['dgreen'])
    p.col(0, 3.0, -0.08, 0.08, 0, 1.25)
    return p


def height_gate(span):
    p = Part('SM_HTS_Toll_HeightGate_S%d' % span)
    hs = span / 2
    for sy in (1, -1):
        for i in range(5):
            p.box(-0.18, 0.18, sy * hs - 0.18, sy * hs + 0.18, i * 1.0, (i + 1) * 1.0, 'paint', C['yellow'] if i % 2 == 0 else C['black'])
    p.box(-0.1, 0.1, -hs, hs, 4.5, 4.7, 'paint', C['yellow'], mats={'-x': ('paint', C['yellow'])})
    for k in range(7):
        yc = -hs + 0.6 + k * (span - 1.2) / 6
        p.box(-0.01, 0.01, yc - 0.01, yc + 0.01, 4.05, 4.5, 'metal', C['dgrey'])
    p.box(-0.02, 0.02, -0.5, 0.5, 4.85, 5.35, 'paint', C['yellow'])
    H.add_text(p, '4.5 m', (-0.03, 0.0, 4.98), (0, -1), 0.20, 'inkb', 'center')
    for sy in (1, -1): p.col(-0.2, 0.2, sy * hs - 0.2, sy * hs + 0.2, 0, 5.0)
    return p


def canopy_span():
    p = Part('SM_HTS_Toll_Canopy_Span')
    hy = PITCH / 2; hx = CAN_D / 2
    p.box(-hx, hx, -hy, hy, 6.0, 6.14, 'roof', C['white'], skip=('-z',))
    p.box(-hx, hx, -hy, hy, 5.6, 5.66, 'paint', C['offwhite'], skip=('+z',))
    for x in (-hx + 0.1, hx - 0.1):                                                      # fascia, blue with a white edge
        p.box(x - 0.08, x + 0.08, -hy, hy, CLEAR, 6.5, 'paint', C['dblue'])
    for xr in (-4.3, -0.9, 2.5, 5.9):                                                    # ribs
        p.box(xr - 0.07, xr + 0.07, -hy, hy, 5.66, 6.0, 'metal', C['steel'])
    p.box(PILLAR_X - 0.3, PILLAR_X + 0.3, -hy, hy, CLEAR, 6.0, 'metal', C['steel'])      # beam on the pillars (lowest edge 5.5 m)
    for xl in (-4.5, 0.0, 4.5):
        for yl in (-1.3, 1.3):
            p.box(xl - 0.25, xl + 0.25, yl - 0.08, yl + 0.08, 5.55, 5.6, 'white', None)
    return p


def canopy_endcap():
    p = Part('SM_HTS_Toll_Canopy_EndCap')
    hx = CAN_D / 2
    p.box(-hx, hx, -0.08, 0.08, CLEAR, 6.5, 'paint', C['dblue'])
    p.box(-hx, hx, -0.09, 0.09, 6.4, 6.5, 'paint', C['white'])
    return p


def canopy_pillar():
    p = Part('SM_HTS_Toll_Canopy_Pillar')
    p.box(-0.55, 0.55, -0.55, 0.55, 0, 0.30, 'conc', C['conc'], skip=('-z',))
    for i in range(4):
        p.cyl(0, 0, 0.30 + i * 0.35, 0.30 + (i + 1) * 0.35, 0.30, 12, 'paint', C['yellow'] if i % 2 == 0 else C['black'], cap_top=False, cap_bot=False)
    p.cyl(0, 0, 1.7, CLEAR, 0.28, 12, 'paint', C['offwhite'], cap_top=False)
    p.box(-0.45, 0.45, -0.45, 0.45, CLEAR - 0.25, CLEAR, 'metal', C['steel'], skip=('+z',))
    p.col(-0.3, 0.3, -0.3, 0.3, 0, CLEAR)
    return p


def apron():
    p = Part('SM_HTS_Toll_Apron_5p3x12')
    hy = PITCH / 2
    p.box(-6, 6, -hy, hy, -0.45, 0.02, 'conc', C['conc'], skip=('-z',))
    for x in (-4, -2, 0, 2, 4):
        p.box(x - 0.015, x + 0.015, -hy, hy, 0.02, 0.0215, 'paint', C['dgrey'], skip=('-z',))
    p.box(-hy + 0.0, -hy + 0.02, -6, 6, 0.02, 0.0215, 'paint', C['dgrey'], skip=('-z',)) if False else None
    return p


def apron_wedge():
    """Right-triangle slab of the funnel: x 0..10, the width grows from 0 (x = 0) to 1 m (x = 10) on the +y side; scale x and y per instance (mirror with sy = -1) to widen the road to the plaza."""
    p = Part('SM_HTS_Toll_Apron_Wedge_L10')
    xy = [(0, 0), (10, 0), (10, 1)]
    p.prism(xy, -0.45, 0.02, 'rubber', C['asphalt'], cap_bot=False)
    return p


def weighbridge():
    p = Part('SM_HTS_Toll_Weighbridge_L18')
    p.box(-9, 9, -1.75, 1.75, -0.50, 0.02, 'metal', C['dgrey'], skip=('-z',))
    for k in range(18):
        p.box(k - 9 + 0.46, k - 9 + 0.54, -1.7, 1.7, 0.02, 0.025, 'metal', C['black'], skip=('-z',))
    p.box(-1.2, 1.2, 2.2, 4.6, 0, 2.6, 'paint', C['white'], mats={'+z': ('paint', C['dgrey'])})
    window(p, 0, 2.2 - 0.0, 1.2, 1.4, 0.9)
    p.col(-1.2, 1.2, 2.2, 4.6, 0, 2.6)
    return p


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
    A(canopy_span(), 'canopy', 'one lane module 5.3 x 13 m, lowest edge 5.5 m, beam at x = 4.0'); A(canopy_endcap(), 'canopy'); A(canopy_pillar(), 'canopy', 'stands on the island at x = 4.0')
    A(apron(), 'road', 'concrete lane slab 5.3 x 12 m, top +0.02'); A(apron_wedge(), 'road', 'funnel wedge, scale x / y per instance'); A(weighbridge(), 'road', 'steel deck flush with the road, cabin at +y')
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
        for xa in (-12.0, 0.0, 12.0): A('Apron_5p3x12', xa, yc)
        for xr in LAYOUT['rumble_x']: R('RumbleStrip_W3p4', xr, yc)
        R('SpeedHump_W3p4', LAYOUT['hump_x'], yc)
        bx = LAYOUT['boom_x_double'] if (k in doubles or k + 1 in doubles) else LAYOUT['boom_x_single']
        R('Boom_Housing', bx, yi + ISL / 2 - 0.4 + 0.0, ISL_H)
        R('Boom_Arm_L3p8', bx, yi + ISL / 2 - 0.4, ISL_H + LAYOUT['boom_hinge_z'])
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
