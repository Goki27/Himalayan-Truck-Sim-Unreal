"""The pieces of the toll plaza kit (Blender, headless; imported by make_toll_kit.py): numbers and one function per mesh. Rule 12 of Docs/Rules/ENGINEERING_RULES.md: real modelled detail
(sections, panel joints, frames, bolts, hinges, ribbed sheets) on every piece that is seen; the detail pass of hts_infra.Part.build() adds bevels, cut long edges and dirt on top.
Conventions: travel +X, left of a driver +Y, Z up, origin on the ground (road level z = 0); the layout numbers are in make_toll_kit.LAYOUT (the C++ placer reads them)."""
import math
from mathutils import Vector
import hts_infra as H
import hts_detail as D
from hts_infra import C, Part

# ------------------------------------------------------------------------------------------------ the numbers
LANE = 4.0               # clear lane between two islands: 4.0 m so a 2.6 m wide, 12 m long truck passes with 0.7 m each side (SP:84 3.2 m is the minimum for cars; the producer asked for 4 m, 2026-10-27)
ISL = 1.9                # island width (SP:84)
PITCH = LANE + ISL       # 5.9 m module
ISL_H = 0.20             # kerb height
ISL_CORE = 12.0; ISL_NOSE = 3.0
CLEAR = 5.5              # under the canopy beam
CAN_D = 13.0             # canopy depth along x
PILLAR_X = 4.0           # pillar / beam position behind the booth centre (a double booth ends at 3.3)
BOOM_L = 4.4
GLASS = 'glass'
T = H.TILE_M


def island_core():
    p = Part('SM_HTS_Toll_Island_Core_L12')
    L = ISL_CORE / 2; w = ISL / 2
    # kerb profile (y, z): vertical faces to 0.14, a 45 degree chamfer, the top; precast kerb stones 1 m long are cut by joints
    prof = [(-w, 0.0), (w, 0.0), (w, 0.15), (w - 0.05, ISL_H), (-w + 0.05, ISL_H), (-w, 0.15)]
    p.sweep(prof, (-L, 0, 0), (L, 0, 0), up=(0, 0, 1), mat='conc', tint=C['conc'])
    for k in range(int(ISL_CORE)):                                          # kerb faces painted in 1 m yellow / black blocks (proud by 3 mm: a real paint edge)
        x0 = -L + k; x1 = x0 + 0.992; t = C['yellow'] if k % 2 == 0 else C['black']
        for sy in (1, -1):
            p.box(x0 + 0.004, x1, sy * w - 0.002 if sy > 0 else -w - 0.003, sy * w + 0.003 if sy > 0 else -w + 0.002, 0.02, 0.145, 'paint', t)
    for k in range(1, int(ISL_CORE / 3)):                                   # expansion joints every 3 m: dark filler, 8 mm wide, in the top
        p.box(-L + 3 * k - 0.004, -L + 3 * k + 0.004, -w + 0.06, w - 0.06, ISL_H - 0.004, ISL_H + 0.001, 'rubber', C['black'])
    for k in range(0, int(ISL_CORE) + 1, 2):                                # road studs (cat's eyes) on the kerb shoulder: a dome on a base
        for sy in (1, -1):
            x = -L + 0.5 + k * 0.999
            if x > L - 0.3: continue
            p.tube((x, sy * (w - 0.1), ISL_H - 0.026), (x, sy * (w - 0.1), ISL_H - 0.012), 0.035, 12, 'metal', C['dgrey'], cap_a=False)
            D.dome(p, (x, sy * (w - 0.1), ISL_H - 0.012), 0.012, 2, 12, 'white', None)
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
    # crash cushion: three sand drums, ribbed barrels with lids, strapped to a base frame, and a chevron plate behind them on two posts
    p.box(1.95, 2.95, -0.38, 0.38, ISL_H, ISL_H + 0.04, 'metal', C['dgrey'])                               # base frame
    for i in range(3):
        z0 = ISL_H + 0.04 + i * 0.30
        t = C['yellow'] if i % 2 == 0 else C['black']
        p.cyl(2.45, 0, z0, z0 + 0.30, 0.30, 24, 'paint', t, cap_top=(i == 2), cap_bot=False)
        for zr in (z0 + 0.06, z0 + 0.15, z0 + 0.24):                                                        # rolled ribs of the barrel
            D.ring(p, (2.45, 0, zr), (0, 0, 1), 0.30, 0.008, 24, 4, 'paint', t)
        p.cyl(2.45, 0, z0 + 0.296, z0 + 0.304, 0.31, 24, 'metal', C['dgrey'], cap_top=False, cap_bot=False) if i < 2 else None
    D.ring(p, (2.45, 0, ISL_H + 0.60), (0, 0, 1), 0.31, 0.012, 24, 4, 'metal', C['dgrey'])                  # strap
    for sy in (-1, 1):
        p.tube((1.64, sy * 0.36, ISL_H), (1.64, sy * 0.36, ISL_H + 1.28), 0.025, 10, 'metal', C['dgrey'], cap_a=False)
    p.box(1.60, 1.62, -0.44, 0.44, ISL_H + 0.28, ISL_H + 1.27, 'metal', C['dgrey'])                         # plate frame
    for k in range(6):                                                                                      # chevron stripes on the plate (alternating, 45 degrees)
        y0 = -0.40 + k * 0.1333
        p.face([(1.598, y0, ISL_H + 0.30), (1.598, y0 + 0.1333, ISL_H + 0.30), (1.598, y0 + 0.1333, ISL_H + 1.25), (1.598, y0, ISL_H + 1.25)][::-1],
               'paint', C['yellow'] if k % 2 == 0 else C['black'])
    D.anchor_bolts(p, 2.45, 0, ISL_H + 0.04, 0.36, height=0.05, r=0.012)
    p.col(0, 3.0, -0.95, 0.95, 0, ISL_H + 0.96)
    return p


def booth_into(p, cx, wall=C['white'], band=C['dblue']):
    """A prefabricated steel / FRP toll cabin 2.4 x 1.6 m: plinth, ribbed walls, sliding window in an aluminium frame, door with louvre and hinges, ribbed roof sheet with gutter, air conditioner, beacon, camera."""
    L, W, t = 2.4, 1.6, 0.08
    z0 = ISL_H; zp = z0 + 0.12; zw = zp
    ztop = z0 + 2.42                                              # booth height: roof underside; sill 0.9 above the road = 1.10 here
    ys = (W / 2, -W / 2)
    p.box(cx - L / 2 - 0.05, cx + L / 2 + 0.05, -W / 2 - 0.05, W / 2 + 0.05, z0, zp, 'conc', C['conc_d'], skip=('-z',))
    p.box(cx - L / 2 - 0.02, cx + L / 2 + 0.02, -W / 2 - 0.02, W / 2 + 0.02, zp, zp + 0.06, 'metal', C['dgrey'])      # base channel
    sill, head = 1.10, 2.10
    for sy in (1, -1):                                            # long walls with the window
        y0, y1 = (W / 2 - t, W / 2) if sy > 0 else (-W / 2, -W / 2 + t)
        p.box(cx - L / 2, cx + L / 2, y0, y1, zw + 0.06, sill, 'paint', wall, skip=('-z',))
        p.box(cx - L / 2, cx + L / 2, y0, y1, head, ztop, 'paint', band, skip=('-z',))
        for (xa, xb) in ((cx - L / 2, cx - 0.9), (cx + 0.9, cx + L / 2)):
            p.box(xa, xb, y0, y1, sill, head, 'paint', wall)
        ym = (y0 + y1) / 2
        p.face([(cx - 0.9, ym, sill), (cx + 0.9, ym, sill), (cx + 0.9, ym, head), (cx - 0.9, ym, head)], GLASS, C['glass'], uvs=[(0, 0)] * 4)
        p.face([(cx - 0.9, ym, sill), (cx - 0.9, ym, head), (cx + 0.9, ym, head), (cx + 0.9, ym, sill)], GLASS, C['glass'], uvs=[(0, 0)] * 4)
        yo = sy * (W / 2)
        # sliding window: outer frame, two overlapping sashes (one in front of the other), meeting rail, rollers, a latch
        D.rect_frame_y(p, cx, yo, (sill + head) / 2, 1.86, head - sill + 0.04, 0.045, 0.05, 'metal', C['steel'], sign=sy)
        D.rect_frame_y(p, cx - 0.45, yo + sy * 0.012, (sill + head) / 2, 0.95, head - sill - 0.04, 0.03, 0.025, 'metal', C['steel'], sign=sy)
        D.rect_frame_y(p, cx + 0.45, yo + sy * 0.03, (sill + head) / 2, 0.95, head - sill - 0.04, 0.03, 0.025, 'metal', C['steel'], sign=sy)
        p.box(cx - 0.03, cx + 0.03, yo + sy * 0.03, yo + sy * 0.065, sill + 0.20, sill + 0.34, 'metal', C['dgrey'])
        p.box(cx - 0.95, cx + 0.95, (W / 2 if sy > 0 else -W / 2 - 0.14), (W / 2 + 0.14 if sy > 0 else -W / 2), sill - 0.08, sill, 'metal', C['dgrey'])   # window ledge
        p.box(cx - 0.95, cx + 0.95, (W / 2 + 0.12 if sy > 0 else -W / 2 - 0.14), (W / 2 + 0.14 if sy > 0 else -W / 2 - 0.12), sill, sill + 0.025, 'metal', C['dgrey'])   # lip
        D.vertical_ribs_y(p, yo, cx - L / 2 + 0.2, cx - 0.95, zw + 0.1, sill - 0.05, 0.40, 0.014, 0.008, 'paint', wall, sy)
        D.vertical_ribs_y(p, yo, cx + 0.95, cx + L / 2 - 0.2, zw + 0.1, sill - 0.05, 0.40, 0.014, 0.008, 'paint', wall, sy)
        for xb in (cx - L / 2 + 0.06, cx + L / 2 - 0.06):                                             # corner posts
            p.box(xb - 0.03, xb + 0.03, yo - 0.014 if sy > 0 else yo - 0.02, yo + 0.02 if sy > 0 else yo + 0.014, zw + 0.06, ztop, 'metal', C['steel'])
    # front (-x) wall with a wide window, rear (+x) wall with the door
    p.box(cx - L / 2, cx - L / 2 + t, -W / 2 + t, W / 2 - t, zw + 0.06, sill, 'paint', wall, skip=('-z',))
    p.box(cx - L / 2, cx - L / 2 + t, -W / 2 + t, W / 2 - t, head, ztop, 'paint', band, skip=('-z',))
    for (ya, yb) in ((-W / 2 + t, -0.5), (0.5, W / 2 - t)):
        p.box(cx - L / 2, cx - L / 2 + t, ya, yb, sill, head, 'paint', wall)
    xm = cx - L / 2 + t / 2
    p.face([(xm, -0.5, sill), (xm, 0.5, sill), (xm, 0.5, head), (xm, -0.5, head)], GLASS, C['glass'], uvs=[(0, 0)] * 4)
    p.face([(xm, 0.5, sill), (xm, -0.5, sill), (xm, -0.5, head), (xm, 0.5, head)], GLASS, C['glass'], uvs=[(0, 0)] * 4)
    D.rect_frame_x(p, cx - L / 2, 0.0, (sill + head) / 2, 1.08, head - sill + 0.04, 0.04, 0.05, 'metal', C['steel'], sign=-1)
    D.vertical_ribs_x(p, cx - L / 2, -W / 2 + 0.1, -0.55, zw + 0.1, sill - 0.05, 0.35, 0.014, 0.008, 'paint', wall, -1)
    D.vertical_ribs_x(p, cx - L / 2, 0.55, W / 2 - 0.1, zw + 0.1, sill - 0.05, 0.35, 0.014, 0.008, 'paint', wall, -1)
    # rear: door with two raised panels, louvre, lever handle, three hinges, kick plate, lock; frame
    xr = cx + L / 2
    p.box(xr - t, xr, -W / 2 + t, W / 2 - t, head, ztop, 'paint', band, skip=('-z',))
    p.box(xr - t, xr, -W / 2 + t, -0.4, zw + 0.06, head, 'paint', wall)
    p.box(xr - t, xr, 0.4, W / 2 - t, zw + 0.06, head, 'paint', wall)
    p.box(xr - t, xr, -0.4, 0.4, zw + 0.06, head, 'paint', C['dgrey'])
    p.box(xr, xr + 0.04, -0.43, 0.43, zw + 0.06, head + 0.03, 'metal', C['steel'])                           # frame (jamb + head)
    p.box(xr, xr + 0.05, -0.37, 0.37, zw + 0.06, head - 0.02, 'paint', C['dgrey'])                            # leaf
    for zc, hh in ((zw + 0.55, 0.62), (zw + 1.55, 0.42)):                                                     # raised panels
        p.box(xr + 0.05, xr + 0.062, -0.28, 0.28, zc - hh / 2, zc + hh / 2, 'paint', C['dgrey'])
    D.louvre_x(p, xr + 0.05, -0.26, 0.26, zw + 1.18, zw + 1.42, 5, 0.03, 'metal', C['black'], 1)
    p.box(xr + 0.05, xr + 0.052, -0.37, 0.37, zw + 0.06, zw + 0.26, 'metal', C['steel'])                      # kick plate
    p.tube((xr + 0.05, 0.28, zw + 1.0), (xr + 0.11, 0.28, zw + 1.0), 0.013, 8, 'metal', C['steel'], cap_a=False)
    p.tube((xr + 0.11, 0.28, zw + 1.0), (xr + 0.11, 0.12, zw + 1.0), 0.011, 8, 'metal', C['steel'])
    for zh in (zw + 0.3, zw + 0.98, zw + 1.7):
        p.tube((xr + 0.03, -0.36, zh - 0.05), (xr + 0.03, -0.36, zh + 0.05), 0.013, 8, 'metal', C['dgrey'])
    p.box(xr + 0.05, xr + 0.07, 0.22, 0.30, zw + 0.88, zw + 1.0, 'metal', C['steel'])                         # lock plate
    p.box(xr, xr + 0.35, -0.45, 0.45, z0, zp, 'conc', C['conc'])                                              # step
    for k in range(4):
        p.box(xr + 0.03 + k * 0.08, xr + 0.05 + k * 0.08, -0.40, 0.40, zp, zp + 0.008, 'rubber', C['black'])  # anti-slip strips
    for sy in (-1, 1):                                                                                       # hand rail: post, rail, post
        p.tube((xr + 0.30, sy * 0.50, zp), (xr + 0.30, sy * 0.50, zp + 0.9), 0.016, 8, 'metal', C['steel'])
    p.tube((xr + 0.30, -0.50, zp + 0.9), (xr + 0.30, 0.50, zp + 0.9), 0.016, 8, 'metal', C['steel'])
    # inside: counter with edge trim, drawer and a cash tray (seen through the glass)
    p.box(cx - 1.0, cx + 1.0, -0.62, 0.62, zw, zw + 0.75, 'paint', C['dgrey'], skip=('-z',))
    p.box(cx - 1.02, cx + 1.02, -0.64, 0.64, zw + 0.75, zw + 0.78, 'metal', C['steel'])
    p.box(cx - 0.3, cx + 0.3, -0.64, -0.62, zw + 0.30, zw + 0.45, 'metal', C['black'])
    # roof: sheet with ribs, a gutter around, a drip edge, the downpipe at a corner
    p.box(cx - L / 2 - 0.18, cx + L / 2 + 0.18, -W / 2 - 0.18, W / 2 + 0.18, ztop, ztop + 0.10, 'paint', C['white'])
    D.trap_sheet(p, cx - L / 2 - 0.17, cx + L / 2 + 0.17, -W / 2 - 0.17, W / 2 + 0.17, ztop + 0.10, 0.20, 0.03, 0.0016, 'roof', C['white'])
    for sy in (1, -1):
        p.box(cx - L / 2 - 0.20, cx + L / 2 + 0.20, sy * (W / 2 + 0.13) - 0.03, sy * (W / 2 + 0.13) + 0.03, ztop - 0.02, ztop + 0.16, 'metal', C['dgrey'])   # gutter
    p.tube((cx - L / 2 - 0.10, W / 2 + 0.14, ztop), (cx - L / 2 - 0.10, W / 2 + 0.14, zp + 0.10), 0.030, 10, 'metal', C['dgrey'])      # downpipe
    for zb in (ztop - 0.4, ztop - 1.4, zp + 0.4):
        p.box(cx - L / 2 - 0.13, cx - L / 2 - 0.07, W / 2 + 0.06, W / 2 + 0.17, zb - 0.015, zb + 0.015, 'metal', C['dgrey'])
    # air conditioner on the roof: casing, fan grille with blades, side fins, base angles; beacon and camera
    ac = (cx - 0.35, cx + 0.35, -0.25, 0.25); zb = ztop + 0.34
    p.box(ac[0], ac[1], ac[2], ac[3], zb, zb + 0.30, 'metal', C['grey'])
    for k in range(10):
        p.box(ac[0] + 0.05 + k * 0.062, ac[0] + 0.05 + k * 0.062 + 0.02, ac[2] - 0.012, ac[2], zb + 0.04, zb + 0.26, 'metal', C['dgrey'])
    D.ring(p, (cx, 0, zb + 0.30), (0, 0, 1), 0.13, 0.007, 20, 4, 'metal', C['black'])
    for xe in (ac[0] + 0.05, ac[1] - 0.05):
        for ye in (-0.2, 0.2): p.box(xe - 0.03, xe + 0.03, ye - 0.03, ye + 0.03, ztop + 0.10, zb, 'metal', C['dgrey'])
    p.cyl(cx - L / 2 + 0.22, 0, ztop + 0.10, ztop + 0.16, 0.085, 12, 'metal', C['dgrey'])
    D.dome(p, (cx - L / 2 + 0.22, 0, ztop + 0.16), 0.07, 4, 14, 'amber', None)
    p.tube((cx + L / 2 - 0.2, -0.5, ztop + 0.10), (cx + L / 2 - 0.2, -0.5, ztop + 0.55), 0.008, 6, 'metal', C['steel'])
    p.tube((cx - L / 2 - 0.04, -W / 2 - 0.04, ztop - 0.12), (cx - L / 2 - 0.10, -W / 2 - 0.10, ztop - 0.12), 0.012, 8, 'metal', C['black'])      # camera bracket and dome
    D.dome(p, (cx - L / 2 - 0.10, -W / 2 - 0.10, ztop - 0.12), 0.05, 4, 12, 'inkb', None, up=(0, 0, -1))
    for sy in (1, -1):                                            # the light under the overhang
        p.box(cx - 0.35, cx + 0.35, sy * (W / 2 + 0.10) - 0.04, sy * (W / 2 + 0.10) + 0.04, ztop - 0.04, ztop, 'metal', C['dgrey'])
        p.face([(cx - 0.30, sy * (W / 2 + 0.10) - 0.03, ztop - 0.042), (cx + 0.30, sy * (W / 2 + 0.10) - 0.03, ztop - 0.042), (cx + 0.30, sy * (W / 2 + 0.10) + 0.03, ztop - 0.042), (cx - 0.30, sy * (W / 2 + 0.10) + 0.03, ztop - 0.042)][::-1 if sy > 0 else 1], 'white', None, uvs=[(0, 0)] * 4)
    # conduit up the wall and a number plate
    p.tube((cx + L / 2 - 0.06, W / 2 + 0.03, zp + 0.1), (cx + L / 2 - 0.06, W / 2 + 0.03, ztop - 0.1), 0.014, 8, 'metal', C['dgrey'])
    for zb2 in (zp + 0.4, zp + 1.2, zp + 2.0):
        p.box(cx + L / 2 - 0.085, cx + L / 2 - 0.035, W / 2 + 0.005, W / 2 + 0.03, zb2 - 0.015, zb2 + 0.015, 'metal', C['steel'])
    for xb in (cx - L / 2 + 0.2, cx + L / 2 - 0.2):                                                          # bolts on the base channel
        for sy in (1, -1): p.bolt((xb, sy * (W / 2 + 0.02), zp + 0.03), (0, sy, 0), 0.012, 0.01)


def booth_single():
    p = Part('SM_HTS_Toll_Booth_Single'); booth_into(p, 0.0)
    p.col(-1.25, 1.25, -0.85, 0.85, ISL_H, ISL_H + 2.7)
    return p


def booth_double():
    p = Part('SM_HTS_Toll_Booth_Double'); booth_into(p, -1.65); booth_into(p, 1.65)
    p.box(-0.5, 0.5, -0.9, 0.9, ISL_H + 2.42, ISL_H + 2.56, 'paint', C['white'])               # roof between the cabins
    p.box(-0.5, 0.5, -0.8, 0.8, ISL_H, ISL_H + 2.42, 'paint', C['white'], skip=('-x', '+x'))
    D.trap_sheet(p, -0.5, 0.5, -0.89, 0.89, ISL_H + 2.56, 0.20, 0.03, 0.0016, 'roof', C['white'])
    p.col(-2.95, 2.95, -0.85, 0.85, ISL_H, ISL_H + 2.7)
    return p


def boom_housing():
    """The barrier cabinet: base plate on four anchor bolts, folded sheet door with louvre slots, lock and hinges, a hub with a bearing ring, beacon, cable gland. Hinge at (0, 0, 1.0)."""
    p = Part('SM_HTS_Toll_Boom_Housing')
    p.box(-0.20, 0.20, -0.38, 0.02, 0.0, 0.025, 'metal', C['dgrey'])                                       # base plate
    D.anchor_bolts(p, 0.0, -0.18, 0.025, 0.155, height=0.04, r=0.011)
    p.box(-0.18, 0.18, -0.36, 0.0, 0.025, 1.15, 'paint', C['yellow'], mats={'+z': ('metal', C['dgrey'])})
    p.box(-0.2, 0.2, -0.38, 0.02, 1.15, 1.2, 'metal', C['dgrey'])                                          # cap with drip edge
    p.box(-0.185, 0.185, -0.375, 0.015, 1.20, 1.215, 'metal', C['black'])
    # door on the road side (-y... the arm hinge is on +y): panel with fold, louvres, lock, hinges
    p.box(-0.15, 0.15, -0.364, -0.36, 0.08, 0.98, 'paint', C['yellow'])
    p.box(-0.13, 0.13, -0.368, -0.364, 0.12, 0.94, 'paint', C['yellow'])
    for k in range(9):
        p.box(-0.10, 0.10, -0.372, -0.364, 0.60 + k * 0.032, 0.612 + k * 0.032, 'metal', C['black'])
    p.tube((0.11, -0.372, 0.50), (0.11, -0.385, 0.50), 0.012, 8, 'metal', C['steel'])                       # key lock
    for zh in (0.2, 0.55, 0.88):
        p.tube((-0.155, -0.37, zh - 0.04), (-0.155, -0.37, zh + 0.04), 0.009, 8, 'metal', C['dgrey'])
    for xb in (-0.14, 0.14):
        for zb in (0.10, 0.96): p.bolt((xb, -0.364, zb), (0, -1, 0), 0.007, 0.006)
    # hub: the arm turns on x = 0, z = 1.0: bearing housing with a ring and bolts on the +y side
    p.tube((0, 0.0, 1.0), (0, 0.10, 1.0), 0.085, 20, 'metal', C['dgrey'], cap_a=False)
    D.ring(p, (0, 0.10, 1.0), (0, 1, 0), 0.075, 0.009, 20, 4, 'metal', C['steel'])
    for k in range(6):
        a = 2 * math.pi * k / 6
        p.bolt((0.06 * math.cos(a), 0.10, 1.0 + 0.06 * math.sin(a)), (0, 1, 0), 0.008, 0.008)
    p.box(-0.07, 0.07, 0.0, 0.06, 0.93, 1.07, 'metal', C['dgrey'])
    D.dome(p, (0, -0.18, 1.215), 0.06, 4, 14, 'amber', None)                                                # beacon
    p.tube((0.12, 0.0, 0.2), (0.12, 0.06, 0.2), 0.012, 8, 'metal', C['black'])                              # cable gland
    p.col(-0.2, 0.2, -0.38, 0.06, 0.0, 1.3)
    return p


def boom_arm():
    """The boom: a 4.16 m aluminium tube (octagon section) in red and white retro-reflective bands, an LED strip, end cap, mounting flange and the counterweight stub behind the hinge."""
    p = Part('SM_HTS_Toll_Boom_Arm_L4p4')
    n = 8; seg = BOOM_L / n
    for k in range(n):                                          # red / white bands
        y0 = 0.06 + k * seg; y1 = y0 + seg - 0.004
        p.tube((0, y0, 0.0), (0, y1, 0.0), 0.046, 16, 'paint', C['red'] if k % 2 == 0 else C['white'], cap_a=False, cap_b=False)
        if k % 2 == 0: D.ring(p, (0, y0 + 0.002, 0), (0, 1, 0), 0.046, 0.004, 16, 4, 'metal', C['dgrey'])   # band joint
    p.tube((0, 0.06 + BOOM_L - 0.004, 0), (0, 0.06 + BOOM_L + 0.10, 0), 0.046, 16, 'rubber', C['black'], cap_a=True, cap_b=True, r1=0.035)   # rubber end cap
    for k in range(0, 4):                                       # LED strip: small lamp segments on the underside
        y = 0.4 + k * 0.9
        p.face([(-0.012, y, -0.0475), (-0.012, y + 0.5, -0.0475), (0.012, y + 0.5, -0.0475), (0.012, y, -0.0475)], 'red', None, uvs=[(0, 0)] * 4)
    p.box(-0.06, 0.06, 0.0, 0.14, -0.06, 0.06, 'metal', C['dgrey'])                         # mounting flange block
    p.tube((0, -0.30, 0.0), (0, 0.0, 0.0), 0.03, 12, 'metal', C['dgrey'])                   # counterweight stub
    p.box(-0.05, 0.05, -0.30, -0.20, -0.06, 0.06, 'metal', C['black'])
    for yb in (0.03, 0.10): p.bolt((0, yb, 0.06), (0, 0, 1), 0.009, 0.007)
    return p


def signal_post():
    p = Part('SM_HTS_Toll_Signal_Post')
    p.box(-0.1, 0.1, -0.1, 0.1, 0, 0.01, 'metal', C['dgrey'])
    D.anchor_bolts(p, 0, 0, 0.01, 0.075, height=0.03, r=0.007)
    p.cyl(0, 0, 0.01, 1.35, 0.045, 16, 'metal', C['dgrey'])
    D.ring(p, (0, 0, 0.03), (0, 0, 1), 0.047, 0.004, 16, 4, 'metal', C['steel'])
    p.box(-0.08, 0.08, -0.14, 0.14, 1.35, 1.80, 'metal', C['black'])
    for i, m in enumerate(('red', 'green')):                    # two aspects: lens, ring bezel, hood (visor)
        zc = 1.69 - i * 0.22
        p.face([(-0.082, 0.1, zc - 0.08), (-0.082, -0.1, zc - 0.08), (-0.082, -0.1, zc + 0.08), (-0.082, 0.1, zc + 0.08)], m, None, uvs=[(0, 0)] * 4)
        D.rect_frame_x(p, -0.08, 0.0, zc, 0.22, 0.20, 0.018, 0.012, 'metal', C['dgrey'], sign=-1)
        p.box(-0.20, -0.08, -0.115, -0.105, zc + 0.07, zc + 0.115, 'metal', C['black'])
        p.box(-0.20, -0.08, 0.105, 0.115, zc + 0.07, zc + 0.115, 'metal', C['black'])
        p.box(-0.20, -0.08, -0.115, 0.115, zc + 0.105, zc + 0.115, 'metal', C['black'])
    p.box(-0.04, 0.04, -0.07, 0.07, 1.30, 1.35, 'metal', C['dgrey'])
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
    # extruded aluminium frame with a return, rivet rows, a lamp housing behind each lens, two hanger rods with turnbuckles
    D.rect_frame_x(p, -0.04, 0.0, z0 + Hh / 2, W, Hh, 0.05, 0.03, 'metal', C['steel'], sign=-1)
    D.rect_frame_x(p, 0.04, 0.0, z0 + Hh / 2, W - 0.02, Hh - 0.02, 0.04, 0.04, 'metal', C['dgrey'], sign=1)
    for k in range(16):
        y = -W / 2 + 0.12 + k * (W - 0.24) / 15
        p.bolt((-0.07, y, z0 + 0.025), (-1, 0, 0), 0.006, 0.004, segs=8); p.bolt((-0.07, y, z0 + Hh - 0.025), (-1, 0, 0), 0.006, 0.004, segs=8)
    for sy in (1, -1):
        yc = sy * 1.25
        p.box(0.04, 0.16, yc - 0.30, yc + 0.30, z0 + 0.08, z0 + Hh - 0.08, 'metal', C['dgrey'])           # lamp housing at the back
        for yh in (yc - 0.2, yc + 0.2): p.tube((0.16, yh, z0 + 0.5), (0.16, yh, z0 + Hh - 0.05), 0.008, 6, 'metal', C['steel'])
    for sy in (1, -1):                                          # rods to the canopy with a turnbuckle
        yr = sy * 1.2
        p.tube((0.0, yr, z0 + Hh), (0.0, yr, CLEAR), 0.012, 8, 'metal', C['dgrey'], cap_a=False, cap_b=False)
        p.box(-0.03, 0.03, yr - 0.03, yr + 0.03, CLEAR - 0.02, CLEAR, 'metal', C['dgrey'])
        p.box(-0.03, 0.03, yr - 0.03, yr + 0.03, z0 + Hh, z0 + Hh + 0.02, 'metal', C['dgrey'])
    xf = -0.07
    for sy, m in ((1, 'red'), (-1, 'green')):                    # lamp lenses (red cross on the left, green arrow on the right, as the driver sees it): a ring bezel and a lens
        yc = sy * 1.25
        p.face([(xf - 0.003, yc + 0.28, z0 + 0.12), (xf - 0.003, yc - 0.28, z0 + 0.12), (xf - 0.003, yc - 0.28, z0 + Hh - 0.12), (xf - 0.003, yc + 0.28, z0 + Hh - 0.12)], m, None, uvs=[(0, 0)] * 4)
        D.rect_frame_x(p, xf, yc, z0 + Hh / 2, 0.64, Hh - 0.20, 0.03, 0.012, 'metal', C['black'], sign=-1)
    H.add_text(p, '', (xf - 0.004, 0.0, z0 + 0.50), (0, -1), 0.26, ink, 'center', hindi=hi)
    H.add_text(p, en, (xf - 0.004, 0.0, z0 + 0.15), (0, -1), 0.22, ink, 'center')
    p.col(-0.05, 0.05, -W / 2, W / 2, z0, z0 + Hh)
    return p


def reader_pole():
    """The ETC reader mast: base plate on anchor bolts, a tapered round pole with weld rings and a cable hatch, a cantilever arm with the antenna casing (ribbed) over the lane, a camera with hood and lens."""
    p = Part('SM_HTS_Toll_Reader_Pole')
    p.box(-0.3, 0.3, -0.3, 0.3, 0, 0.3, 'conc', C['conc'])
    p.box(-0.22, 0.22, -0.22, 0.22, 0.3, 0.32, 'metal', C['dgrey'])
    D.anchor_bolts(p, 0, 0, 0.32, 0.17, height=0.06, r=0.016)
    p.cyl(0, 0, 0.32, 5.4, 0.09, 20, 'metal', C['steel'], r1=0.065)
    for z in (1.4, 2.8, 4.2): D.ring(p, (0, 0, z), (0, 0, 1), 0.08 - (z - 0.32) * 0.0047, 0.006, 20, 4, 'metal', C['steel'])
    p.box(-0.06, 0.0, -0.07, 0.07, 0.6, 1.1, 'metal', C['dgrey'])                                            # hatch
    for zb in (0.65, 1.05):
        for yb in (-0.045, 0.045): p.bolt((-0.062, yb, zb), (-1, 0, 0), 0.007, 0.006)
    p.tube((0, 0, 5.30), (-0.45, 0, 5.30), 0.045, 12, 'metal', C['steel'])                                   # the arm
    p.tube((0, 0, 5.05), (-0.4, 0, 5.30), 0.025, 8, 'metal', C['steel'])                                     # its brace
    p.box(-0.5, 0.1, -0.7, 0.7, 5.05, 5.25, 'metal', C['dgrey'])                                             # antenna casing over the lane
    for k in range(13):
        p.box(-0.48 + 0.0, 0.08, -0.66 + k * 0.11, -0.644 + k * 0.11, 5.25, 5.275, 'metal', C['dgrey'])      # cooling ribs
    for yb in (-0.62, 0.62):
        for xb in (-0.44, 0.04): p.bolt((xb, yb, 5.05), (0, 0, -1), 0.012, 0.008)
    p.box(0.1, 0.4, 0.0, 0.2, 4.2, 4.6, 'metal', C['black'])                                                 # camera box, hood, lens
    p.box(0.08, 0.42, -0.03, 0.23, 4.58, 4.66, 'metal', C['dgrey'])
    p.tube((0.4, 0.1, 4.4), (0.48, 0.1, 4.4), 0.06, 16, 'metal', C['black'])
    p.tube((0.48, 0.1, 4.4), (0.485, 0.1, 4.4), 0.045, 16, 'inkb', None)
    p.tube((0.1, 0.1, 4.6), (0.1, 0.1, 5.3), 0.02, 8, 'metal', C['steel'])
    p.col(-0.3, 0.3, -0.3, 0.3, 0, 5.4)
    return p


def rate_board(words=True):
    p = Part('SM_HTS_Toll_RateBoard')
    W, Hh, z0 = 3.4, 2.3, 1.6
    p.box(-0.05, 0.05, -W / 2, W / 2, z0, z0 + Hh, 'paint', C['dblue'])
    D.rect_frame_x(p, -0.05, 0.0, z0 + Hh / 2, W, Hh, 0.06, 0.03, 'metal', C['steel'], sign=-1)             # angle frame around the face
    D.rect_frame_x(p, 0.05, 0.0, z0 + Hh / 2, W - 0.04, Hh - 0.04, 0.05, 0.05, 'metal', C['dgrey'], sign=1)
    for k in range(6):                                                                                      # back bracing: horizontal and diagonal stiffeners
        p.box(0.10, 0.13, -W / 2 + 0.1, W / 2 - 0.1, z0 + 0.25 + k * 0.36, z0 + 0.30 + k * 0.36, 'metal', C['dgrey'])
    for k in range(4):
        y0 = -W / 2 + 0.3 + k * 0.85
        p.tube((0.115, y0, z0 + 0.25), (0.115, y0 + 0.45, z0 + Hh - 0.25), 0.012, 6, 'metal', C['dgrey'])
    for sy in (1, -1):                                                                                      # two posts: round, base plates, anchor bolts, clamps to the board
        yp = sy * (W / 2 - 0.35)
        p.cyl(0, yp, 0.02, z0 + Hh + 0.2, 0.06, 16, 'metal', C['steel'])
        p.box(-0.14, 0.14, yp - 0.14, yp + 0.14, 0, 0.02, 'metal', C['dgrey'])
        D.anchor_bolts(p, 0, yp, 0.02, 0.10, height=0.04, r=0.011)
        for zc in (z0 + 0.3, z0 + Hh - 0.3): p.box(0.06, 0.12, yp - 0.08, yp + 0.08, zc - 0.03, zc + 0.03, 'metal', C['dgrey'])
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
        p.box(xf - 0.006, xf - 0.002, -W / 2 + 0.1, W / 2 - 0.1, zb - 0.04, zb - 0.036, 'paint', C['white'])         # row rule
    top = z0 + Hh - 0.75; bot = top - 6 * rh
    c0, c1 = -W / 2 + 0.12, -W / 2 + 1.25                                                   # the display column (UV 0..1, the game puts the numbers there)
    p.face([(xf - 0.004, c1, bot), (xf - 0.004, c0, bot), (xf - 0.004, c0, top), (xf - 0.004, c1, top)], 'display', None, uvs=[(0, 0), (1, 0), (1, 1), (0, 1)])
    for yb in (-W / 2 + 0.05, W / 2 - 0.05):
        for zb2 in (z0 + 0.05, z0 + Hh - 0.05): p.bolt((xf - 0.03, yb, zb2), (-1, 0, 0), 0.01, 0.007)
    p.col(-0.1, 0.1, -W / 2, W / 2, 0, z0 + Hh)
    return p


def rumble_strip():
    p = Part('SM_HTS_Toll_RumbleStrip_W4p0')
    for k in range(4):                                          # thermoplastic bands: a trapezoid section with a rounded crest, edge lines and glass-bead reflective dots
        x0 = k * 0.55 - 0.9
        p.sweep([(-LANE / 2, 0.0), (LANE / 2, 0.0), (LANE / 2, 0.012), (LANE / 2 - 0.02, 0.035), (-LANE / 2 + 0.02, 0.035), (-LANE / 2, 0.012)], (x0, 0, 0), (x0 + 0.30, 0, 0), up=(0, 0, 1), mat='paint', tint=C['white'])
        for j in range(8):
            D.dome(p, (x0 + 0.15, -LANE / 2 + 0.2 + j * 0.42, 0.035), 0.018, 2, 8, 'white', None)
    return p


def speed_hump():
    p = Part('SM_HTS_Toll_SpeedHump_W4p0')
    seg = LANE / 8
    for k in range(8):
        y0 = -LANE / 2 + k * seg; y1 = y0 + seg; t = C['yellow'] if k % 2 == 0 else C['black']
        p.loft([(-0.45, y0, 0), (-0.45, y1, 0), (0.45, y1, 0), (0.45, y0, 0)], [(-0.15, y0, 0.075), (-0.15, y1, 0.075), (0.15, y1, 0.075), (0.15, y0, 0.075)], 'paint', t, cap_bot=False)
    p.col(-0.45, 0.45, -LANE / 2, LANE / 2, 0, 0.075)
    return p


def cone():
    p = Part('SM_HTS_Toll_Cone')
    p.box(-0.2, 0.2, -0.2, 0.2, 0, 0.04, 'rubber', C['black'], skip=('-z',))
    p.cyl(0, 0, 0.04, 0.70, 0.135, 20, 'paint', C['orange'], cap_top=True, cap_bot=False, r1=0.03)
    p.cyl(0, 0, 0.30, 0.42, 0.108, 20, 'paint', C['white'], cap_top=False, cap_bot=False, r1=0.088)               # reflective collar
    p.cyl(0, 0, 0.50, 0.58, 0.072, 20, 'paint', C['white'], cap_top=False, cap_bot=False, r1=0.058)
    D.ring(p, (0, 0, 0.30), (0, 0, 1), 0.109, 0.004, 20, 4, 'paint', C['white']); D.ring(p, (0, 0, 0.42), (0, 0, 1), 0.089, 0.004, 20, 4, 'paint', C['white'])
    for sx in (-1, 1):
        for sy in (-1, 1): p.box(sx * 0.17 - 0.012, sx * 0.17 + 0.012, sy * 0.17 - 0.012, sy * 0.17 + 0.012, 0.04, 0.046, 'rubber', C['black'])
    return p


def jersey():
    p = Part('SM_HTS_Toll_JerseyBlock_L2')
    # the F-shape section: a vertical foot, a steep slope, a shallower slope, the top (profile in (y, z) across the block)
    prof = [(-0.30, 0.0), (0.30, 0.0), (0.30, 0.075), (0.19, 0.33), (0.10, 0.80), (-0.10, 0.80), (-0.19, 0.33), (-0.30, 0.075)]
    p.sweep(prof, (-1.0, 0, 0), (1.0, 0, 0), up=(0, 0, 1), mat='conc', tint=C['conc'])
    for sy in (1, -1):
        p.box(-0.985, 0.985, sy * 0.1005 - 0.002, sy * 0.1005 + 0.002, 0.64, 0.79, 'paint', C['red'])           # painted band on the top shoulder
    for xr in (-0.5, 0.5):                                                                                   # reflector pads
        p.face([(xr - 0.04, 0.1005, 0.70), (xr + 0.04, 0.1005, 0.70), (xr + 0.04, 0.1005, 0.76), (xr - 0.04, 0.1005, 0.76)][::-1], 'white', None, uvs=[(0, 0)] * 4)
    for sx in (-0.7, 0.7): p.box(sx - 0.1, sx + 0.1, -0.05, 0.05, 0.80, 0.83, 'metal', C['dgrey'])           # lifting loops
    p.col(-1.0, 1.0, -0.3, 0.3, 0, 0.8)
    return p


def bollard():
    p = Part('SM_HTS_Toll_Bollard')
    p.cyl(0, 0, 0, 0.9, 0.09, 20, 'paint', C['yellow']); p.cyl(0, 0, 0.55, 0.70, 0.092, 20, 'paint', C['black'], cap_top=False)
    p.cyl(0, 0, 0, 0.02, 0.092, 20, 'metal', C['dgrey'], cap_top=False)
    D.ring(p, (0, 0, 0.02), (0, 0, 1), 0.093, 0.006, 20, 4, 'metal', C['dgrey']); D.ring(p, (0, 0, 0.88), (0, 0, 1), 0.092, 0.005, 20, 4, 'paint', C['yellow'])
    for k in range(3):
        D.ring(p, (0, 0, 0.58 + k * 0.05), (0, 0, 1), 0.0922, 0.004, 20, 4, 'paint', C['white'])           # reflective rings
    for a in range(4):
        q = a * math.pi / 2 + math.pi / 4
        p.bolt((0.075 * math.cos(q), 0.075 * math.sin(q), 0.02), (0, 0, 1), 0.007, 0.005)
    p.col(-0.1, 0.1, -0.1, 0.1, 0, 0.9)
    return p


def drum():
    p = Part('SM_HTS_Toll_Drum')
    for i in range(4):
        z0 = i * 0.22
        p.cyl(0, 0, z0, z0 + 0.22, 0.28, 24, 'paint', C['red'] if i % 2 == 0 else C['white'], cap_top=(i == 3), cap_bot=False)
        D.ring(p, (0, 0, z0 + 0.02), (0, 0, 1), 0.28, 0.008, 24, 4, 'paint', C['red'] if i % 2 == 0 else C['white'])
    p.cyl(0, 0, 0, 0.012, 0.30, 24, 'rubber', C['black'], cap_top=False)
    D.ring(p, (0, 0, 0.87), (0, 0, 1), 0.285, 0.01, 24, 4, 'metal', C['dgrey'])                              # the top rim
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
    """Plaster block with a flat roof and parapet, plinth, window bands on the front (+y) and the back with frames, grilles and sunshades, a door in the front, an overhanging verandah slab
    on the front, rain pipes, air conditioners, a water tank on the roof."""
    p = Part(name)
    z0 = 0.45; Ht = floors * fh
    p.box(-Lx / 2 - 0.1, Lx / 2 + 0.1, -Wy / 2 - 0.1, Wy / 2 + 0.1, 0, z0, 'conc', C['conc_d'], skip=('-z',))
    p.box(-Lx / 2 - 0.12, Lx / 2 + 0.12, -Wy / 2 - 0.12, Wy / 2 + 0.12, z0 - 0.06, z0, 'conc', C['conc'])           # plinth cap
    p.box(-Lx / 2, Lx / 2, -Wy / 2, Wy / 2, z0, z0 + Ht, 'conc', wall, skip=('-z', '+z'))
    for f in range(floors):                                                                                  # a horizontal band at every floor level (moulding)
        zb = z0 + f * fh
        p.box(-Lx / 2 - 0.04, Lx / 2 + 0.04, -Wy / 2 - 0.04, Wy / 2 + 0.04, zb + fh - 0.12, zb + fh, 'conc', C['conc']) if f < floors - 1 else None
    p.box(-Lx / 2 - 0.15, Lx / 2 + 0.15, -Wy / 2 - 0.15, Wy / 2 + 0.15, z0 + Ht, z0 + Ht + 0.2, 'conc', C['conc'])
    for (a, b, c, d) in ((-Lx / 2 - 0.15, Lx / 2 + 0.15, Wy / 2 + 0.05, Wy / 2 + 0.15), (-Lx / 2 - 0.15, Lx / 2 + 0.15, -Wy / 2 - 0.15, -Wy / 2 - 0.05)):
        p.box(a, b, c, d, z0 + Ht + 0.2, z0 + Ht + 0.7, 'conc', wall)
        p.box(a - 0.03, b + 0.03, c - 0.03, d + 0.03, z0 + Ht + 0.7, z0 + Ht + 0.76, 'conc', C['conc'])           # coping
    for (a, b, c, d) in ((-Lx / 2 - 0.15, -Lx / 2 - 0.05, -Wy / 2 - 0.05, Wy / 2 + 0.05), (Lx / 2 + 0.05, Lx / 2 + 0.15, -Wy / 2 - 0.05, Wy / 2 + 0.05)):
        p.box(a, b, c, d, z0 + Ht + 0.2, z0 + Ht + 0.7, 'conc', wall)
        p.box(a - 0.03, b + 0.03, c - 0.03, d + 0.03, z0 + Ht + 0.7, z0 + Ht + 0.76, 'conc', C['conc'])
    nwin = max(2, int(Lx // 3.0))
    sx = Lx / nwin
    for f in range(floors):
        zb = z0 + f * fh + 0.95
        for k in range(nwin):
            xc = -Lx / 2 + sx * (k + 0.5)
            for sy in (1, -1):
                yy = sy * (Wy / 2 + 0.01)
                if sy > 0 and f == 0 and k == nwin // 2: continue
                D.rect_frame_y(p, xc, yy, zb + 0.55, 1.24, 1.36, 0.07, 0.07, 'metal', C['dgrey'], sign=sy)               # steel frame
                D.rect_frame_y(p, xc, yy + sy * 0.03, zb + 0.55, 1.1, 1.22, 0.035, 0.035, 'metal', C['steel'], sign=sy)  # sash
                p.box(xc - 0.015, xc + 0.015, min(yy, yy + sy * 0.06), max(yy, yy + sy * 0.06), zb, zb + 1.1, 'metal', C['steel'])     # mullion
                window(p, xc, yy + sy * 0.04, zb, 1.1, 1.1)
                for gx in range(1, 5):                                                                       # safety grille bars outside
                    p.tube((xc - 0.55 + gx * 0.22, yy + sy * 0.09, zb), (xc - 0.55 + gx * 0.22, yy + sy * 0.09, zb + 1.1), 0.007, 6, 'metal', C['dgrey'], cap_a=False, cap_b=False)
                for gz in (zb + 0.37, zb + 0.74):
                    p.tube((xc - 0.55, yy + sy * 0.09, gz), (xc + 0.55, yy + sy * 0.09, gz), 0.007, 6, 'metal', C['dgrey'], cap_a=False, cap_b=False)
                p.box(xc - 0.72, xc + 0.72, min(yy, yy + sy * 0.45), max(yy, yy + sy * 0.45), zb + 1.28, zb + 1.34, 'conc', C['conc'])     # sunshade slab (chajja)
                p.box(xc - 0.70, xc + 0.70, min(yy, yy + sy * 0.18), max(yy, yy + sy * 0.18), zb - 0.12, zb - 0.06, 'conc', C['conc'])       # sill
    k = nwin // 2; xc = -Lx / 2 + sx * (k + 0.5)
    p.box(xc - 0.6, xc + 0.6, Wy / 2, Wy / 2 + 0.05, z0, z0 + 2.28, 'metal', C['dgrey'])                    # door frame
    p.box(xc - 0.53, xc + 0.53, Wy / 2 + 0.05, Wy / 2 + 0.09, z0, z0 + 2.2, 'paint', C['brown'])            # door leaf
    for zc in (z0 + 0.55, z0 + 1.65):                                                                        # raised door panels
        p.box(xc - 0.43, xc + 0.43, Wy / 2 + 0.09, Wy / 2 + 0.10, zc - 0.40, zc + 0.40, 'paint', C['brown'])
    p.tube((xc + 0.40, Wy / 2 + 0.10, z0 + 1.0), (xc + 0.40, Wy / 2 + 0.17, z0 + 1.0), 0.015, 8, 'metal', C['steel'])
    p.box(-Lx / 2 - 0.3, Lx / 2 + 0.3, Wy / 2, Wy / 2 + 1.8, z0 + fh - 0.25, z0 + fh - 0.05, 'conc', C['conc'])  # verandah slab (over the ground floor)
    for k2 in range(int(Lx // 3) + 1):
        xp = -Lx / 2 + 0.2 + k2 * (Lx - 0.4) / max(1, int(Lx // 3))
        p.box(xp - 0.1, xp + 0.1, Wy / 2 + 1.6, Wy / 2 + 1.8, z0, z0 + fh - 0.25, 'conc', C['conc'])
        p.box(xp - 0.14, xp + 0.14, Wy / 2 + 1.56, Wy / 2 + 1.84, z0 + fh - 0.32, z0 + fh - 0.25, 'conc', C['conc'])   # capital
        p.box(xp - 0.14, xp + 0.14, Wy / 2 + 1.56, Wy / 2 + 1.84, z0, z0 + 0.08, 'conc', C['conc_d'])                    # base
    p.box(Lx / 2 - 1.6, Lx / 2 - 0.4, -0.8, 0.8, z0 + Ht + 0.2, z0 + Ht + 0.9, 'metal', C['grey'])        # roof: plant box with louvres
    for k3 in range(6): p.box(Lx / 2 - 1.62, Lx / 2 - 1.6, -0.7 + k3 * 0.26, -0.55 + k3 * 0.26, z0 + Ht + 0.3, z0 + Ht + 0.8, 'metal', C['dgrey'])
    p.cyl(-Lx / 2 + 1.2, 0, z0 + Ht + 0.2, z0 + Ht + 1.6, 0.6, 24, 'paint', C['black'])                      # water tank: ribbed, lid, ladder
    for zr in (0.5, 0.95, 1.35): D.ring(p, (-Lx / 2 + 1.2, 0, z0 + Ht + zr), (0, 0, 1), 0.6, 0.01, 24, 4, 'paint', C['black'])
    D.dome(p, (-Lx / 2 + 1.2, 0, z0 + Ht + 1.6), 0.45, 4, 20, 'paint', C['black'])
    for sy in (1, -1):                                                                                       # rain pipes down both ends of the front
        for xe in (-Lx / 2 + 0.3, Lx / 2 - 0.3):
            p.tube((xe, sy * (Wy / 2 + 0.08), z0 + Ht), (xe, sy * (Wy / 2 + 0.08), 0.15), 0.045, 10, 'metal', C['dgrey'])
            for zb3 in range(1, int(Ht)): p.box(xe - 0.06, xe + 0.06, sy * (Wy / 2 + 0.03) - 0.02, sy * (Wy / 2 + 0.03) + 0.02, z0 + zb3 * 1.5 - 0.02, z0 + zb3 * 1.5 + 0.02, 'metal', C['dgrey'])
    for k4 in range(min(3, nwin)):                                                                           # split air conditioners on the back wall
        xa = -Lx / 2 + sx * (k4 + 0.5) + 1.1
        p.box(xa - 0.35, xa + 0.35, -Wy / 2 - 0.30, -Wy / 2, z0 + 2.4, z0 + 2.9, 'metal', C['grey'])
        D.ring(p, (xa, -Wy / 2 - 0.30, z0 + 2.65), (0, -1, 0), 0.17, 0.008, 16, 4, 'metal', C['black'])
    if stair:
        p.box(Lx / 2 + 0.1, Lx / 2 + 1.5, -Wy / 2, -Wy / 2 + 1.2, 0, z0 + fh, 'conc', C['conc'])
    p.col(-Lx / 2 - 0.1, Lx / 2 + 0.1, -Wy / 2 - 0.1, Wy / 2 + 1.8, 0, z0 + Ht + 0.7)
    return p


def lamp_post(double):
    """A 10 m tapered octagonal pole on a plinth with base plate, anchor bolts and a cable door, a swept bracket arm and a luminaire (housing with cooling fins, glass bowl)."""
    p = Part('SM_HTS_Toll_LampPost_H10_Double' if double else 'SM_HTS_Toll_LampPost_H10')
    p.box(-0.3, 0.3, -0.3, 0.3, 0, 0.35, 'conc', C['conc'])
    p.box(-0.24, 0.24, -0.24, 0.24, 0.35, 0.37, 'metal', C['dgrey'])
    D.anchor_bolts(p, 0, 0, 0.37, 0.18, height=0.07, r=0.016)
    p.cyl(0, 0, 0.37, 10.0, 0.15, 16, 'metal', C['steel'], r1=0.07)
    for z in (3.0, 6.0, 8.5): D.ring(p, (0, 0, z), (0, 0, 1), 0.15 - (z - 0.37) * 0.0083, 0.006, 16, 4, 'metal', C['steel'])      # weld rings
    p.box(-0.152, -0.14, -0.07, 0.07, 0.6, 1.2, 'metal', C['dgrey'])                                         # cable door
    for yb in (-0.05, 0.05):
        for zb in (0.65, 1.15): p.bolt((-0.154, yb, zb), (-1, 0, 0), 0.007, 0.006)
    for sy in ((1, -1) if double else (1,)):
        p.tube((0, 0, 9.5), (0, sy * 0.5, 10.0), 0.03, 10, 'metal', C['steel'])                              # curved bracket: two segments
        p.tube((0, sy * 0.5, 10.0), (0, sy * 1.2, 10.05), 0.04, 10, 'metal', C['steel'])
        p.tube((0, sy * 1.2, 10.05), (0, sy * 2.0, 9.95), 0.045, 10, 'metal', C['steel'])
        p.tube((0, 0, 9.3), (0, sy * 1.0, 9.98), 0.02, 8, 'metal', C['steel'])                               # brace
        yc = sy * 2.0
        p.box(-0.18, 0.18, yc - 0.45, yc + 0.45, 9.78, 9.9, 'metal', C['dgrey'])                             # luminaire: housing, fins, glass
        for k in range(9): p.box(-0.16, 0.16, yc - 0.40 + k * 0.1, yc - 0.38 + k * 0.1, 9.90, 9.95, 'metal', C['dgrey'])
        p.box(-0.20, 0.20, yc - 0.47, yc + 0.47, 9.74, 9.78, 'metal', C['black'])
        p.face([(0.12, yc - 0.40, 9.735), (0.12, yc + 0.40, 9.735), (-0.12, yc + 0.40, 9.735), (-0.12, yc - 0.40, 9.735)], 'white', None, uvs=[(0, 0)] * 4)
        for yb in (yc - 0.42, yc + 0.42): p.bolt((0.18, yb, 9.84), (1, 0, 0), 0.009, 0.007)
    p.col(-0.3, 0.3, -0.3, 0.3, 0, 10.0)
    return p


def cctv_pole():
    p = Part('SM_HTS_Toll_CctvPole')
    p.box(-0.25, 0.25, -0.25, 0.25, 0, 0.3, 'conc', C['conc'])
    p.box(-0.2, 0.2, -0.2, 0.2, 0.3, 0.32, 'metal', C['dgrey'])
    D.anchor_bolts(p, 0, 0, 0.32, 0.15, height=0.06, r=0.013)
    p.cyl(0, 0, 0.32, 6.0, 0.08, 16, 'metal', C['steel'], r1=0.06)
    p.box(-0.01, 0.1, -0.1, 0.1, 5.7, 5.74, 'metal', C['dgrey'])
    p.box(0.0, 0.5, -0.1, 0.1, 5.74, 5.95, 'metal', C['black'])                                              # camera: body, hood, lens
    p.box(-0.02, 0.52, -0.12, 0.12, 5.93, 5.98, 'metal', C['dgrey'])
    p.tube((0.5, 0, 5.82), (0.58, 0, 5.82), 0.06, 16, 'metal', C['black'])
    p.tube((0.58, 0, 5.82), (0.585, 0, 5.82), 0.045, 16, 'inkb', None)
    p.tube((0, 0, 5.0), (0.3, 0, 5.72), 0.016, 8, 'metal', C['steel'])
    p.col(-0.25, 0.25, -0.25, 0.25, 0, 6.0)
    return p


def fence():
    """A 3 m fence panel: two posts with caps, three rails, a welded wire mesh of 0.1 m, a base plate each and clamps."""
    p = Part('SM_HTS_Toll_Fence_Seg3')
    for x in (0.0, 3.0):
        p.box(x - 0.04, x + 0.04, -0.04, 0.04, 0, 1.25, 'metal', C['dgreen'])
        p.box(x - 0.05, x + 0.05, -0.05, 0.05, 1.25, 1.28, 'metal', C['dgreen'])
        p.box(x - 0.07, x + 0.07, -0.07, 0.07, 0, 0.012, 'metal', C['dgrey'])
    for z in (0.30, 0.70, 1.15):
        p.box(0.04, 2.96, -0.02, 0.02, z - 0.025, z + 0.025, 'metal', C['dgreen'])
    D.mesh_grid_y(p, 0.0, 0.05, 2.95, 0.12, 1.15, 0.1, 0.0035, 'metal', C['dgreen'])
    for x in (0.045, 2.955):
        for z in (0.30, 0.70, 1.15): p.box(x - 0.01, x + 0.01, -0.03, 0.03, z - 0.04, z + 0.04, 'metal', C['dgrey'])
    p.col(0, 3.0, -0.08, 0.08, 0, 1.25)
    return p


def height_gate(span):
    """The 4.5 m height limit gate: two posts with yellow / black chevron wraps, base plates, a cross beam with a legend plate and a row of hanging chains with end weights."""
    p = Part('SM_HTS_Toll_HeightGate_S%d' % span)
    hs = span / 2
    for sy in (1, -1):
        for i in range(5):
            p.cyl(0, sy * hs, i * 1.0, (i + 1) * 1.0, 0.16, 16, 'paint', C['yellow'] if i % 2 == 0 else C['black'], cap_top=False, cap_bot=False)
        p.cyl(0, sy * hs, 5.0, 5.01, 0.16, 16, 'metal', C['dgrey'], cap_bot=False)
        p.box(-0.2, 0.2, sy * hs - 0.2, sy * hs + 0.2, 0, 0.02, 'metal', C['dgrey'])
        D.anchor_bolts(p, 0, sy * hs, 0.02, 0.15, height=0.05, r=0.013)
        p.box(-0.08, 0.08, sy * hs - 0.12 if sy > 0 else sy * hs - 0.12, sy * hs + 0.12, 4.40, 4.78, 'metal', C['dgrey'])      # bracket for the beam
    p.box(-0.1, 0.1, -hs, hs, 4.5, 4.7, 'paint', C['yellow'], mats={'-x': ('paint', C['yellow'])})
    for k in range(int(span)):                                                                               # black chevron bars on the beam
        y0 = -hs + k * span / int(span)
        p.face([(-0.101, y0, 4.5), (-0.101, y0 + span / int(span) / 2, 4.5), (-0.101, y0 + span / int(span) / 2 + 0.1, 4.7), (-0.101, y0 + 0.1, 4.7)][::-1], 'paint', C['black'])
    for k in range(7):                                                                                       # chains with an end weight
        yc = -hs + 0.6 + k * (span - 1.2) / 6
        p.tube((0, yc, 4.5), (0, yc, 4.47), 0.012, 6, 'metal', C['dgrey'])
        D.chain(p, (0, yc, 4.47), 0.42, 0.022, 0.0045, 'metal', C['dgrey'])
        p.cyl(0, yc, 4.02, 4.07, 0.03, 10, 'metal', C['dgrey'])
    p.box(-0.02, 0.02, -0.5, 0.5, 4.85, 5.35, 'paint', C['yellow'])
    D.rect_frame_x(p, -0.02, 0.0, 5.1, 1.0, 0.5, 0.03, 0.015, 'metal', C['black'], sign=-1)
    H.add_text(p, '4.5 m', (-0.03, 0.0, 4.98), (0, -1), 0.20, 'inkb', 'center')
    for sy in (1, -1): p.col(-0.2, 0.2, sy * hs - 0.2, sy * hs + 0.2, 0, 5.0)
    return p


def canopy_span():
    """One lane module of the canopy, 13 x 5.3 m: a box girder beam on the pillars (lowest edge 5.5 m), four I-section rafters, hat purlins, a ribbed roof sheet, gutters, the blue fascia with a white return,
    LED luminaires, X bracing and bolt rows."""
    p = Part('SM_HTS_Toll_Canopy_Span')
    hy = PITCH / 2; hx = CAN_D / 2
    zr = 6.0
    D.trap_sheet(p, -hx, hx, -hy, hy, zr + 0.04, 0.25, 0.04, 0.0018, 'roof', C['white'])                    # roof sheet, ribs along x
    for yp in (-hy + 0.05, -1.3, 0.0, 1.3, hy - 0.05):                                                       # purlins under the sheet (hat sections along x)
        D.channel(p, (-hx + 0.05, yp, zr - 0.10), (hx - 0.05, yp, zr - 0.10), 0.10, 0.05, 0.004, 0.005, 'metal', C['steel'])
    for xr in (-4.3, -0.9, 2.5, 5.9):                                                                        # rafters: I sections spanning y
        D.ibeam(p, (xr, -hy + 0.02, 5.80), (xr, hy - 0.02, 5.80), 0.30, 0.12, 0.007, 0.010, 'metal', C['steel'], up=(0, 0, 1))
        for yb in (-1.9, -0.65, 0.65, 1.9):
            p.box(xr - 0.07, xr + 0.07, yb - 0.04, yb + 0.04, 5.95, 5.96, 'metal', C['dgrey'])               # cleats
            p.bolt((xr - 0.05, yb, 5.96), (0, 0, 1), 0.009, 0.007); p.bolt((xr + 0.05, yb, 5.96), (0, 0, 1), 0.009, 0.007)
        for yb in (-1.4, 1.4): p.box(xr - 0.004, xr + 0.004, yb - 0.003 - 0.2, yb + 0.2, 5.66, 5.94, 'metal', C['steel'])     # web stiffeners
    # beam on the pillars: a box girder (plates), stiffeners, access hatch, bolt rows
    bx = PILLAR_X
    p.box(bx - 0.3, bx + 0.3, -hy, hy, 5.95, 6.0, 'metal', C['steel'])                                       # top flange plate
    p.box(bx - 0.3, bx + 0.3, -hy, hy, CLEAR + 0.01, CLEAR + 0.06, 'metal', C['steel'])                             # bottom flange plate (lowest edge 5.5 m)
    for sx in (-1, 1):
        p.box(bx + sx * 0.3 - (0.0 if sx > 0 else 0.012), bx + sx * 0.3 + (0.012 if sx > 0 else 0.0), -hy, hy, CLEAR + 0.06, 5.95, 'metal', C['steel'])     # webs
    for k in range(11):                                                                                      # internal and external stiffener plates every 0.5 m
        yk = -hy + 0.25 + k * 0.48
        for sx in (-1, 1): p.box(bx + sx * 0.3 - 0.012 + (0.012 if sx > 0 else 0.0), bx + sx * 0.3 + (0.012 if sx > 0 else 0.0) + 0.02 * sx, yk - 0.01, yk + 0.01, CLEAR + 0.06, 5.95, 'metal', C['dgrey'])
    for k in range(22):
        yk = -hy + 0.1 + k * (PITCH - 0.2) / 21
        for sx in (-1, 1):
            p.bolt((bx + sx * 0.18, yk, 6.0), (0, 0, 1), 0.011, 0.008); p.bolt((bx + sx * 0.18, yk, CLEAR + 0.01), (0, 0, -1), 0.011, 0.008)
    p.box(bx - 0.22, bx + 0.22, -0.4, 0.4, CLEAR + 0.01, CLEAR + 0.022, 'metal', C['dgrey'])                         # hatch plate
    for sy in (-1, 1):
        for sx in (-1, 1): p.bolt((bx + sx * 0.18, sy * 0.36, CLEAR + 0.01), (0, 0, -1), 0.008, 0.007)
    # fascia front and back: blue panel with a white return and a drip flange; gutters behind
    for x in (-hx + 0.1, hx - 0.1):
        sgn = -1 if x < 0 else 1
        p.box(x - 0.08, x + 0.08, -hy, hy, CLEAR + 0.2, 6.5, 'paint', C['dblue'])
        p.box(x - 0.09, x + 0.09, -hy, hy, 6.42, 6.5, 'paint', C['white'])
        p.box(x - 0.09, x + 0.09, -hy, hy, CLEAR + 0.2, CLEAR + 0.27, 'paint', C['white'])
        for k in range(12):                                                                                  # rivets on the fascia
            yk = -hy + 0.2 + k * (PITCH - 0.4) / 11
            p.bolt((x + sgn * 0.08, yk, 6.2), (sgn, 0, 0), 0.008, 0.005, segs=8); p.bolt((x + sgn * 0.08, yk, 5.9), (sgn, 0, 0), 0.008, 0.005, segs=8)
        p.sweep([(-0.06, 0.0), (0.06, 0.0), (0.06, 0.12), (0.045, 0.12), (0.045, 0.015), (-0.045, 0.015), (-0.045, 0.12), (-0.06, 0.12)],
                (x, -hy, zr - 0.18), (x, hy, zr - 0.18), up=(0, 0, 1), mat='metal', tint=C['dgrey'])
    for xl in (-4.5, 0.0, 4.5):                                                                              # LED luminaires: housing, lens, brackets
        for yl in (-1.3, 1.3):
            p.box(xl - 0.30, xl + 0.30, yl - 0.10, yl + 0.10, 5.56, 5.62, 'metal', C['dgrey'])
            p.box(xl - 0.31, xl + 0.31, yl - 0.11, yl - 0.09, 5.52, 5.62, 'metal', C['dgrey']); p.box(xl - 0.31, xl + 0.31, yl + 0.09, yl + 0.11, 5.52, 5.62, 'metal', C['dgrey'])
            p.box(xl - 0.31, xl - 0.29, yl - 0.11, yl + 0.11, 5.52, 5.62, 'metal', C['dgrey']); p.box(xl + 0.29, xl + 0.31, yl - 0.11, yl + 0.11, 5.52, 5.62, 'metal', C['dgrey'])
            p.face([(xl - 0.28, yl - 0.09, 5.53), (xl + 0.28, yl - 0.09, 5.53), (xl + 0.28, yl + 0.09, 5.53), (xl - 0.28, yl + 0.09, 5.53)][::-1], 'white', None, uvs=[(0, 0)] * 4)
            for xb in (xl - 0.2, xl + 0.2): p.tube((xb, yl, 5.62), (xb, yl, 5.8), 0.006, 6, 'metal', C['steel'])
    for xa, xb in ((-4.3, -0.9), (2.5, 5.9)):                                                                 # X bracing in the roof plane (round bars)
        p.tube((xa, -hy + 0.1, 5.86), (xb, hy - 0.1, 5.86), 0.011, 8, 'metal', C['steel'])
        p.tube((xa, hy - 0.1, 5.86), (xb, -hy + 0.1, 5.86), 0.011, 8, 'metal', C['steel'])
    return p


def canopy_endcap():
    p = Part('SM_HTS_Toll_Canopy_EndCap')
    hx = CAN_D / 2
    p.box(-hx, hx, -0.08, 0.08, CLEAR, 6.5, 'paint', C['dblue'])
    p.box(-hx, hx, -0.09, 0.09, 6.4, 6.5, 'paint', C['white'])
    p.box(-hx, hx, -0.09, 0.09, CLEAR, CLEAR + 0.06, 'paint', C['white'])
    for k in range(26):                                                                                      # rivets and panel joints
        x = -hx + 0.25 + k * (CAN_D - 0.5) / 25
        for sy in (-1, 1):
            p.bolt((x, sy * 0.08, 6.1), (0, sy, 0), 0.008, 0.005, segs=8); p.bolt((x, sy * 0.08, 5.8), (0, sy, 0), 0.008, 0.005, segs=8)
    for k in range(1, 6):
        x = -hx + k * CAN_D / 6
        for sy in (-1, 1): p.box(x - 0.012, x + 0.012, sy * 0.08 - 0.002 if sy > 0 else -0.083, sy * 0.08 + 0.003 if sy > 0 else -0.078, CLEAR + 0.06, 6.4, 'paint', C['dgrey'])
    return p


def canopy_pillar():
    """The round steel column (0.56 m) on a base plate with anchor bolts and a grout pad: crash wrap in yellow / black, weld rings, an inspection hatch, a cap plate with the beam bracket."""
    p = Part('SM_HTS_Toll_Canopy_Pillar')
    p.box(-0.55, 0.55, -0.55, 0.55, 0, 0.30, 'conc', C['conc'], skip=('-z',))                                  # plinth
    p.box(-0.45, 0.45, -0.45, 0.45, 0.30, 0.33, 'metal', C['dgrey'])                                          # base plate
    D.anchor_bolts(p, 0, 0, 0.33, 0.36, height=0.09, r=0.02)
    for i in range(4):
        p.cyl(0, 0, 0.33 + i * 0.34, 0.33 + (i + 1) * 0.34, 0.30, 32, 'paint', C['yellow'] if i % 2 == 0 else C['black'], cap_top=False, cap_bot=False)
    p.cyl(0, 0, 1.69, CLEAR, 0.28, 32, 'paint', C['offwhite'], cap_top=False)
    for z in (1.69, 3.2, 4.6): D.ring(p, (0, 0, z), (0, 0, 1), 0.285, 0.008, 32, 4, 'metal', C['steel'])      # weld rings
    p.box(0.27, 0.30, -0.14, 0.14, 1.9, 2.5, 'metal', C['dgrey'])                                             # hatch
    for yb in (-0.10, 0.10):
        for zb in (1.95, 2.45): p.bolt((0.30, yb, zb), (1, 0, 0), 0.008, 0.006)
    p.box(-0.45, 0.45, -0.45, 0.45, CLEAR - 0.25, CLEAR, 'metal', C['steel'], skip=('+z',))
    for sx in (-1, 1):
        for sy in (-1, 1): p.bolt((sx * 0.35, sy * 0.35, CLEAR - 0.25), (0, 0, -1), 0.014, 0.01)
    p.col(-0.3, 0.3, -0.3, 0.3, 0, CLEAR)
    return p


def apron():
    p = Part('SM_HTS_Toll_Apron_5p9x12')
    hy = PITCH / 2
    p.box(-6, 6, -hy, hy, -0.45, 0.02, 'conc', C['conc'], skip=('-z',))
    for x in (-4, -2, 0, 2, 4):                                                                              # contraction joints: a sawn groove with sealant
        p.box(x - 0.01, x + 0.01, -hy, hy, 0.018, 0.0215, 'rubber', C['black'], skip=('-z',))
    for k in range(-2, 3):                                                                                   # dowel bars across the joints show as small plates at the slab edge
        pass
    for y in (-hy + 0.02, hy - 0.02):
        p.box(-6, 6, y - 0.01, y + 0.01, 0.018, 0.0215, 'rubber', C['black'], skip=('-z',))
    return p


def apron_wedge():
    """Right-triangle slab of the funnel: x 0..10, the width grows from 0 (x = 0) to 1 m (x = 10) on the +y side; scale x and y per instance (mirror with sy = -1) to widen the road to the plaza."""
    p = Part('SM_HTS_Toll_Apron_Wedge_L10')
    xy = [(0, 0), (10, 0), (10, 1)]
    p.prism(xy, -0.45, 0.02, 'rubber', C['asphalt'], cap_bot=False)
    return p


def weighbridge():
    """The weighbridge deck: a steel deck flush with the road with chequer-plate ribs, edge angles, load cell covers and a cabin (frame, window, door, roof) at +y."""
    p = Part('SM_HTS_Toll_Weighbridge_L18')
    p.box(-9, 9, -1.75, 1.75, -0.50, 0.02, 'metal', C['dgrey'], skip=('-z',))
    for k in range(18):
        p.box(k - 9 + 0.46, k - 9 + 0.54, -1.7, 1.7, 0.02, 0.026, 'metal', C['black'], skip=('-z',))
    for k in range(18 * 6):                                                                                  # chequer plate: raised ribs in two directions on the deck
        x = -9 + 0.08 + k * (18 - 0.16) / (18 * 6 - 1)
        for yb in (-1.2, -0.4, 0.4, 1.2):
            p.box(x - 0.012, x + 0.012, yb - 0.05, yb + 0.05, 0.02, 0.026, 'metal', C['dgrey']) if (k % 2 == 0) else p.box(x - 0.05 * 0.0 - 0.012, x + 0.012, yb - 0.012, yb + 0.012 + 0.0, 0.02, 0.026, 'metal', C['dgrey'])
    for sy in (-1, 1): D.angle_bar(p, (-9, sy * 1.75, 0.0), (9, sy * 1.75, 0.0), 0.08, 0.008, 'metal', C['steel'], up=(0, 0, 1))
    for xc in (-7.0, -3.0, 3.0, 7.0):                                                                        # load cell covers (flush plates with bolts)
        for sy in (-1, 1):
            p.box(xc - 0.18, xc + 0.18, sy * 1.5 - 0.18, sy * 1.5 + 0.18, 0.02, 0.03, 'metal', C['steel'])
            for ax in (-1, 1):
                for ay in (-1, 1): p.bolt((xc + ax * 0.13, sy * 1.5 + ay * 0.13, 0.03), (0, 0, 1), 0.011, 0.007)
    p.box(-1.2, 1.2, 2.2, 4.6, 0, 2.6, 'paint', C['white'], mats={'+z': ('paint', C['dgrey'])})
    window(p, 0, 2.2 - 0.0, 1.2, 1.4, 0.9)
    D.rect_frame_y(p, 0.0, 2.2, 1.65, 1.5, 1.0, 0.05, 0.05, 'metal', C['steel'], sign=-1)
    D.trap_sheet(p, -1.3, 1.3, 2.1, 4.7, 2.6, 0.2, 0.03, 0.0016, 'roof', C['white'])
    p.box(-0.4, 0.4, 4.6, 4.66, 0.0, 2.1, 'metal', C['dgrey'])
    p.col(-1.2, 1.2, 2.2, 4.6, 0, 2.6)
    return p
