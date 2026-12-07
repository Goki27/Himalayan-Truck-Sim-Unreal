"""The pieces of the train station kit (Blender, headless; imported by make_station_kit.py): numbers and one function per mesh. Rule 12 of Docs/Rules/ENGINEERING_RULES.md: real modelled detail (masonry,
tactile paving with domes, steel sections, tile courses, framed windows with shutters, rails with fishplates and clips, ballast stones); the detail pass of hts_infra.Part.build() adds bevels, cut long edges and dirt.
Conventions: the TRACK runs along +X, the track centre line is y = 0, z = 0 is the ground (top of the ballast); rail head z = RAIL_HEAD, platform top z = PLAT_TOP; a SIDE platform stands on +Y (coping face at y = COPING),
an ISLAND platform piece is centred on its own axis; buildings: front facade at y = 0 facing -y, floor at platform level; grid 3 m cell, 6 m bay along x."""
import math
import random
from mathutils import Vector
import hts_infra as H
import hts_detail as D
from hts_infra import C, Part
from toll_kit_parts import window

GAUGE = 1.676
RAIL_HEAD = 0.20
PLAT_TOP = 1.04
COPING = 1.675
SIDE_W = 4.5
ISL_W = 6.0
BAY = 6.0
DECK_TOP = RAIL_HEAD + 6.5 + 0.45         # foot overbridge: 6.5 m clear over the rail head, 0.45 m deck
STEP_RISE = (DECK_TOP - PLAT_TOP) / 2 / 19.0
GLASS = 'glass'
ROOF_LOW = PLAT_TOP + 4.6                 # underside of the roof at the low edge
FOB_W = 3.0


def bar(p, a, b, w, mat, tint, h=None):
    """A box of section w x h along the segment a -> b (inclined beams, rafters)."""
    a = Vector(a); b = Vector(b); d = (b - a); d.normalize()
    up = Vector((0, 0, 1)) if abs(d.z) < 0.95 else Vector((1, 0, 0))
    s = d.cross(up); s.normalize(); u = s.cross(d); u.normalize()
    h = w if h is None else h
    _bar_faces(p, a, b, s, u, w, h, mat, tint)


def _bar_faces(p, a, b, s, u, w, h, mat, tint):
    def c(t, i, j): return tuple((a if t == 0 else b) + s * (i * w / 2) + u * (j * h / 2))
    r0 = [c(0, -1, -1), c(0, 1, -1), c(0, 1, 1), c(0, -1, 1)]
    r1 = [c(1, -1, -1), c(1, 1, -1), c(1, 1, 1), c(1, -1, 1)]
    quads = [(r0[0], r1[0], r1[1], r0[1]), (r0[1], r1[1], r1[2], r0[2]), (r0[2], r1[2], r1[3], r0[3]), (r0[3], r1[3], r1[0], r0[0]), (r0[3], r0[2], r0[1], r0[0]), (r1[0], r1[1], r1[2], r1[3])]
    mid = (a + b) / 2
    for q in quads:
        n = (Vector(q[1]) - Vector(q[0])).cross(Vector(q[2]) - Vector(q[0]))
        cen = sum((Vector(v) for v in q), Vector()) / 4
        p.face(list(q) if n.dot(cen - mid) >= 0 else list(reversed(q)), mat, tint)


def hip_roof(p, x0, x1, y0, y1, z0, zr, inset, mat, tint):
    """Hip roof over the rectangle (eaves at z0), ridge along x at height zr, inset m from the short ends: tile courses on the two long slopes, flat hips at the ends, a ridge cap, a soffit."""
    ym = (y0 + y1) / 2
    xa, xb = x0 + inset, x1 - inset
    D.tiled_roof_x(p, xa, xb, y0, ym, z0, zr, 0.20, 0.03, 0.012, mat, tint)
    _tile_back(p, xa, xb, y1, ym, z0, zr, mat, tint)
    A = (x0, y0, z0); B = (x1, y0, z0); Cc = (x1, y1, z0); Dd = (x0, y1, z0)
    R0 = (xa, ym, zr); R1 = (xb, ym, zr)
    p.face([B, Cc, R1], mat, tint); p.face([Dd, A, R0], mat, tint)
    p.box(xa - 0.05, xb + 0.05, ym - 0.12, ym + 0.12, zr, zr + 0.12, 'roof', C['roof_red'])                 # ridge cap
    p.face([Dd, Cc, B, A], 'paint', C['offwhite'], uvs=[(0, 0), (1, 0), (1, 1), (0, 1)])


def _tile_back(p, xa, xb, y1, ym, z0, zr, mat, tint):
    """The back slope: the same sawtooth with the section mirrored about y = ym."""
    n = max(1, int(round((y1 - ym) / 0.20))); py = (y1 - ym) / n; pz = (zr - z0) / n
    top = []
    for k in range(n):
        ya = y1 - k * py; za = z0 + k * pz
        top += [(ya, za), (ya - py * 0.92, za + pz * 0.92 + 0.03)]
    top.append((ym, zr))
    top = list(reversed(top))                                                  # now left (small y) to right
    bot = [(u, v - 0.012) for u, v in top]
    p.sweep(list(bot) + list(reversed(top)), (xa, 0, 0), (xb, 0, 0), up=(0, 0, 1), mat=mat, tint=tint)


def gable_roof(p, x0, x1, y0, y1, z0, zr, mat, tint, ridge_axis='x'):
    ym = (y0 + y1) / 2
    D.tiled_roof_x(p, x0, x1, y0, ym, z0, zr, 0.20, 0.03, 0.012, mat, tint)
    _tile_back(p, x0, x1, y1, ym, z0, zr, mat, tint)
    p.box(x0 - 0.04, x1 + 0.04, ym - 0.12, ym + 0.12, zr, zr + 0.12, 'roof', tint)                              # ridge cap
    for xg in (x0, x1):                                                                                        # gable ends: a plastered triangle with a bargeboard
        A = (xg, y0, z0); Cc = (xg, y1, z0); R = (xg, ym, zr)
        p.face([A, R, Cc] if xg == x0 else [A, Cc, R], 'paint', C['cream'])
    p.face([(x0, y1, z0), (x1, y1, z0), (x1, y0, z0), (x0, y0, z0)], 'paint', C['offwhite'], uvs=[(0, 0), (1, 0), (1, 1), (0, 1)])


# ------------------------------------------------------------------------------------------------ platforms
def _platform_edge(p, y_face, sign, x0=-3.0, x1=3.0):
    """The coping of a platform edge facing the track: precast coping slabs 0.6 m long with joints, the yellow line and a tactile band with 1,000 truncated domes, set into the top."""
    ya, yb = (y_face - 0.05, y_face + 0.35) if sign > 0 else (y_face - 0.35, y_face + 0.05)
    for k in range(10):
        xa = x0 + k * 0.6 + 0.004; xb = xa + 0.592
        p.box(xa, xb, ya, yb, PLAT_TOP - 0.05, PLAT_TOP, 'conc', C['offwhite'])
    ln = (y_face + 0.62, y_face + 0.72) if sign > 0 else (y_face - 0.72, y_face - 0.62)
    p.box(x0, x1, ln[0], ln[1], PLAT_TOP, PLAT_TOP + 0.004, 'paint', C['yellow'], skip=('-z',))                  # yellow safety line
    tb = (y_face + 0.78, y_face + 1.38) if sign > 0 else (y_face - 1.38, y_face - 0.78)
    p.box(x0, x1, tb[0], tb[1], PLAT_TOP, PLAT_TOP + 0.003, 'paint', C['yellow'], skip=('-z',))                   # tactile band (base plate)
    D.dome_grid(p, x0 + 0.03, x1 - 0.03, tb[0] + 0.03, tb[1] - 0.03, PLAT_TOP + 0.003, 0.060, 0.012, 0.005, 'paint', C['yellow'])


def _platform_body(p, ya, yb, x0=-3.0, x1=3.0, faces=('-y',)):
    """The platform body: concrete core, masonry faces towards the track in coursed stone, joints every 3 m."""
    p.box(x0, x1, ya, yb, 0, PLAT_TOP - 0.05, 'conc', C['conc'], skip=('-z',))
    for sy, yf in (('-y', ya), ('+y', yb)):
        if sy not in faces: continue
        sign = -1 if sy == '-y' else 1
        D.stone_courses_y(p, yf, x0, x1, 0.0, PLAT_TOP - 0.05, 4, 7 if sy == '-y' else 9, 0.025, sign, 'stone', C['stone'])


def platform_side(ramp=False):
    p = Part('SM_HTS_Stn_Platform_Side_Ramp_L6' if ramp else 'SM_HTS_Stn_Platform_Side_L6')
    y0, y1 = COPING, COPING + SIDE_W
    if not ramp:
        _platform_body(p, y0, y1, faces=('-y',))
        p.box(-3, 3, y0 + 0.35, y1, PLAT_TOP - 0.05, PLAT_TOP, 'conc', C['conc'], skip=('-z', '-y'))
        _platform_edge(p, y0, +1)
        for k in range(1, 3):                                                                                   # contraction joints in the surface, drain gullies at the back
            p.box(-3 + k * 2.0 - 0.005, -3 + k * 2.0 + 0.005, y0 + 1.4, y1, PLAT_TOP - 0.002, PLAT_TOP + 0.001, 'rubber', C['black'])
        for xg in (-1.5, 1.5): p.box(xg - 0.15, xg + 0.15, y1 - 0.4, y1 - 0.25, PLAT_TOP - 0.004, PLAT_TOP + 0.001, 'metal', C['black'])
        p.col(-3, 3, y0, y1, 0, PLAT_TOP)
    else:
        lo = [(-3, y0, 0), (3, y0, 0), (3, y1, 0), (-3, y1, 0)]; hi = [(-3, y0, PLAT_TOP), (3, y0, 0.04), (3, y1, 0.04), (-3, y1, PLAT_TOP)]
        p.loft(lo, hi, 'conc', C['conc'], cap_bot=False)
        for k in range(1, 11):                                                                                   # anti-slip grooves across the ramp
            f = k / 11.0; x = -3 + 6 * f
            z = PLAT_TOP + (0.04 - PLAT_TOP) * f
            p.box(x - 0.01, x + 0.01, y0, y1, z, z + 0.004, 'rubber', C['black'])
        p.col(-3, 3, y0, y1, 0, PLAT_TOP)
    return p


def platform_island(ramp=False):
    p = Part('SM_HTS_Stn_Platform_Island_Ramp_L6' if ramp else 'SM_HTS_Stn_Platform_Island_L6')
    w = ISL_W / 2
    if not ramp:
        _platform_body(p, -w, w, faces=('-y', '+y'))
        for s in (1, -1):
            _platform_edge(p, s * w, -s)
        p.box(-3, 3, -w + 0.35, w - 0.35, PLAT_TOP - 0.05, PLAT_TOP, 'conc', C['conc'], skip=('-z', '-y', '+y'))
        for k in range(1, 3): p.box(-3 + k * 2.0 - 0.005, -3 + k * 2.0 + 0.005, -w + 1.4, w - 1.4, PLAT_TOP - 0.002, PLAT_TOP + 0.001, 'rubber', C['black'])
        p.col(-3, 3, -w, w, 0, PLAT_TOP)
    else:
        lo = [(-3, -w, 0), (3, -w, 0), (3, w, 0), (-3, w, 0)]; hi = [(-3, -w, PLAT_TOP), (3, -w, 0.04), (3, w, 0.04), (-3, w, PLAT_TOP)]
        p.loft(lo, hi, 'conc', C['conc'], cap_bot=False)
        p.col(-3, 3, -w, w, 0, PLAT_TOP)
    return p


# ------------------------------------------------------------------------------------------------ sheds and shelters
def _gutter_x(p, x0, x1, y, z, depth=0.12, w=0.14, tint=None):
    """A half-round-like box gutter along x with end caps."""
    t = C['dgrey'] if tint is None else tint
    p.sweep([(-w / 2, 0.0), (w / 2, 0.0), (w / 2, depth), (w / 2 - 0.012, depth), (w / 2 - 0.012, 0.012), (-w / 2 + 0.012, 0.012), (-w / 2 + 0.012, depth), (-w / 2, depth)], (x0, y, z), (x1, y, z), up=(0, 0, 1), mat='metal', tint=t)


def shed_side():
    """One 6 m bay of the platform shed: a round column with base plate and cap, an inclined I rafter, hat purlins, a trapezoid sheet roof with a gutter, a fascia, Y braces and a downpipe."""
    p = Part('SM_HTS_Stn_Shed_Side_Bay_L6')
    yc = COPING + 1.9
    ya, yb = COPING + 0.75, COPING + SIDE_W + 0.2          # roof from 2.4 m to 6.4 m
    zh, zl = PLAT_TOP + 5.6, PLAT_TOP + 4.8                 # high edge (track side) and low edge
    slope = (zl - zh) / (yb - ya)
    zr = lambda yy: zh + slope * (yy - ya)
    D.trap_sheet(p, -3, 3, ya, yb, zh - 0.02, 0.25, 0.035, 0.0018, 'roof', C['roof_grey'], slope=slope)
    # rafter: an I section under the sheet at x = 0 and two more at the bay joints; purlins along x
    for xr in (0.0, -2.95, 2.95):
        D.ibeam(p, (xr, ya, zr(ya) - 0.30), (xr, yb, zr(yb) - 0.30), 0.26, 0.11, 0.007, 0.010, 'metal', C['dblue'], up=(0, 0, 1))
    for yy in (ya + 0.7, ya + 1.5, ya + 2.3, ya + 3.1, ya + 3.9):
        D.channel(p, (-3, yy, zr(yy) - 0.13), (3, yy, zr(yy) - 0.13), 0.09, 0.04, 0.004, 0.005, 'metal', C['steel'])
    # fascia blue, with return, rivet row; gutter at the low edge
    p.box(-3, 3, yb - 0.02, yb + 0.02, zl - 0.34, zl + 0.04, 'paint', C['dblue'])
    for k in range(12): p.bolt((-2.75 + k * 0.5, yb + 0.02, zl - 0.15), (0, 1, 0), 0.008, 0.005, segs=8)
    _gutter_x(p, -3, 3, yb + 0.06, zl - 0.34, tint=C['dgrey'])
    p.box(-3, 3, ya - 0.02, ya + 0.02, zh - 0.30, zh + 0.04, 'paint', C['dblue'])
    # column: round steel tube, weld ring, base plate on four bolts, cap plate, Y braces to the rafter
    p.cyl(0, yc, PLAT_TOP + 0.02, zr(yc) - 0.32, 0.12, 20, 'metal', C['dblue'])
    D.ring(p, (0, yc, PLAT_TOP + 1.2), (0, 0, 1), 0.122, 0.006, 20, 4, 'metal', C['dblue']); D.ring(p, (0, yc, PLAT_TOP + 3.0), (0, 0, 1), 0.122, 0.006, 20, 4, 'metal', C['dblue'])
    p.box(-0.22, 0.22, yc - 0.22, yc + 0.22, PLAT_TOP, PLAT_TOP + 0.02, 'metal', C['dgrey'])
    D.anchor_bolts(p, 0, yc, PLAT_TOP + 0.02, 0.16, height=0.05, r=0.014)
    p.box(-0.16, 0.16, yc - 0.16, yc + 0.16, zr(yc) - 0.34, zr(yc) - 0.30, 'metal', C['dgrey'])
    for sy in (1, -1):
        yt = yc + sy * 1.15
        p.tube((0, yc, zr(yc) - 0.55), (0, yt, zr(yt) - 0.34), 0.045, 12, 'metal', C['dblue'])
    p.box(-0.25, 0.25, yc - 0.25, yc + 0.25, PLAT_TOP, PLAT_TOP + 0.25, 'conc', C['conc'])                  # plinth
    p.tube((0.14, yc + 0.13, zr(yc) - 0.4), (0.14, yc + 0.13, PLAT_TOP + 0.1), 0.03, 10, 'metal', C['dgrey'])  # downpipe
    for k in range(4): p.box(0.10, 0.18, yc + 0.09, yc + 0.17, PLAT_TOP + 0.5 + k * 1.0, PLAT_TOP + 0.53 + k * 1.0, 'metal', C['dgrey'])
    for xl in (-1.5, 1.5):                                                                                    # tube lights under the roof
        yl = ya + 2.0
        p.box(xl - 0.6, xl + 0.6, yl - 0.05, yl + 0.05, zr(yl) - 0.20, zr(yl) - 0.14, 'metal', C['dgrey'])
        p.face([(xl - 0.55, yl - 0.04, zr(yl) - 0.202), (xl + 0.55, yl - 0.04, zr(yl) - 0.202), (xl + 0.55, yl + 0.04, zr(yl) - 0.202), (xl - 0.55, yl + 0.04, zr(yl) - 0.202)][::-1], 'white', None, uvs=[(0, 0)] * 4)
    p.col(-0.2, 0.2, yc - 0.2, yc + 0.2, PLAT_TOP, zh)
    return p


def shed_island():
    p = Part('SM_HTS_Stn_Shed_Island_Bay_L6')
    w = 3.1; zr_, ze = PLAT_TOP + 5.8, PLAT_TOP + 5.0
    sl = (zr_ - ze) / w
    D.trap_sheet(p, -3, 3, -w, 0.0, ze - 0.02, 0.25, 0.035, 0.0018, 'roof', C['roof_grey'], slope=sl)
    D.trap_sheet(p, -3, 3, 0.0, w, zr_ - 0.02, 0.25, 0.035, 0.0018, 'roof', C['roof_grey'], slope=-sl)
    for xr in (0.0, -2.95, 2.95):
        D.ibeam(p, (xr, -w, ze - 0.30), (xr, 0.0, zr_ - 0.30), 0.24, 0.10, 0.007, 0.010, 'metal', C['dblue'])
        D.ibeam(p, (xr, 0.0, zr_ - 0.30), (xr, w, ze - 0.30), 0.24, 0.10, 0.007, 0.010, 'metal', C['dblue'])
    for yy in (-2.4, -1.5, -0.7, 0.7, 1.5, 2.4):
        zz = zr_ - sl * abs(yy)
        D.channel(p, (-3, yy, zz - 0.13), (3, yy, zz - 0.13), 0.09, 0.04, 0.004, 0.005, 'metal', C['steel'])
    for sy in (1, -1):
        p.box(-3, 3, sy * w - 0.02, sy * w + 0.02, ze - 0.34, ze + 0.04, 'paint', C['dblue'])
        for k in range(12): p.bolt((-2.75 + k * 0.5, sy * (w + 0.02), ze - 0.15), (0, sy, 0), 0.008, 0.005, segs=8)
        _gutter_x(p, -3, 3, sy * (w + 0.06), ze - 0.34, tint=C['dgrey'])
    p.cyl(0, 0, PLAT_TOP + 0.02, zr_ - 0.5, 0.13, 20, 'metal', C['dblue'])
    D.ring(p, (0, 0, PLAT_TOP + 1.4), (0, 0, 1), 0.132, 0.006, 20, 4, 'metal', C['dblue']); D.ring(p, (0, 0, PLAT_TOP + 3.2), (0, 0, 1), 0.132, 0.006, 20, 4, 'metal', C['dblue'])
    p.box(-0.24, 0.24, -0.24, 0.24, PLAT_TOP, PLAT_TOP + 0.02, 'metal', C['dgrey'])
    D.anchor_bolts(p, 0, 0, PLAT_TOP + 0.02, 0.17, height=0.05, r=0.014)
    p.box(-0.3, 0.3, -0.3, 0.3, PLAT_TOP + 0.02, PLAT_TOP + 0.27, 'conc', C['conc'])
    for sy in (1, -1):
        p.tube((0, 0, zr_ - 0.6), (0, sy * 1.5, ze + 0.15 - 0.30), 0.05, 12, 'metal', C['dblue'])
    p.box(-0.18, 0.18, -0.18, 0.18, zr_ - 0.52, zr_ - 0.30, 'metal', C['dgrey'])
    p.col(-0.2, 0.2, -0.2, 0.2, PLAT_TOP, zr_)
    return p


def shelter_gable():
    p = Part('SM_HTS_Stn_Shelter_Gable_6x3')
    zt = PLAT_TOP + 2.9
    for x in (-2.7, 2.7):
        for y in (-1.3, 1.3):
            p.box(x - 0.1, x + 0.1, y - 0.1, y + 0.1, PLAT_TOP, zt, 'metal', C['dblue'])                    # RHS posts
            p.box(x - 0.16, x + 0.16, y - 0.16, y + 0.16, PLAT_TOP, PLAT_TOP + 0.015, 'metal', C['dgrey'])
            D.anchor_bolts(p, x, y, PLAT_TOP + 0.015, 0.11, height=0.04, r=0.01)
            p.box(x - 0.14, x + 0.14, y - 0.14, y + 0.14, zt - 0.02, zt, 'metal', C['dgrey'])
    for x in (-2.7, 0.0, 2.7):                                                                              # trusses: rafters and a tie beam
        for sy in (1, -1):
            p.tube((x, sy * 1.55, zt), (x, 0.0, zt + 0.82), 0.04, 8, 'metal', C['dblue'])
        p.tube((x, -1.5, zt), (x, 1.5, zt), 0.04, 8, 'metal', C['dblue'])
        p.tube((x, 0.0, zt), (x, 0.0, zt + 0.8), 0.025, 8, 'metal', C['dblue'])
    gable_roof(p, -3.2, 3.2, -1.8, 1.8, zt, zt + 0.9, 'roof', C['roof_green'])
    # bench along the back: steel frame with individual timber slats and a backrest
    for xk in (-2.6, -1.3, 0.0, 1.3, 2.6):
        p.box(xk - 0.03, xk + 0.03, 1.1, 1.38, PLAT_TOP, PLAT_TOP + 0.42, 'metal', C['dgrey'])
        p.box(xk - 0.03, xk + 0.03, 1.33, 1.38, PLAT_TOP + 0.42, PLAT_TOP + 1.15, 'metal', C['dgrey'])
    for k in range(4): p.box(-2.8, 2.8, 1.12 + k * 0.07, 1.17 + k * 0.07, PLAT_TOP + 0.43, PLAT_TOP + 0.46, 'paint', C['wood'])
    for k in range(4): p.box(-2.8, 2.8, 1.34, 1.37, PLAT_TOP + 0.62 + k * 0.12, PLAT_TOP + 0.70 + k * 0.12, 'paint', C['wood'])
    p.col(-3.2, 3.2, -1.8, 1.8, PLAT_TOP, zt)
    return p


# ------------------------------------------------------------------------------------------------ buildings (front facade at y = 0, floor at platform level)
def facade_windows(p, x0, x1, ys, zb, n, w=1.1, h=1.5, wall_h=None, arch=True, face=-1, trim=C['maroon']):
    """n windows on the plane y = ys (face = -1 looks to -y, +1 to +y): an architrave with a lintel and a projecting sill, a sash with a meeting rail and glazing bars, open shutters either side."""
    sx = (x1 - x0) / n
    for k in range(n):
        xc = x0 + sx * (k + 0.5)
        yo = ys + face * 0.06
        D.rect_frame_y(p, xc, ys, zb + h / 2, w + 0.28, h + 0.28, 0.14, 0.06, 'paint', trim, sign=face)                  # architrave
        p.box(xc - w / 2 - 0.2, xc + w / 2 + 0.2, min(ys, ys + face * 0.09), max(ys, ys + face * 0.09), zb + h + 0.14, zb + h + 0.22, 'conc', C['offwhite'])      # lintel
        p.box(xc - w / 2 - 0.18, xc + w / 2 + 0.18, min(ys, ys + face * 0.16), max(ys, ys + face * 0.16), zb - 0.14, zb - 0.06, 'conc', C['offwhite'])           # sill
        D.rect_frame_y(p, xc, yo, zb + h / 2, w, h, 0.05, 0.04, 'paint', C['white'], sign=face)                           # sash
        p.box(xc - w / 2, xc + w / 2, min(yo, yo + face * 0.04), max(yo, yo + face * 0.04), zb + h / 2 - 0.02, zb + h / 2 + 0.02, 'paint', C['white'])            # meeting rail
        for gx in (-1, 0, 1):
            p.box(xc + gx * w / 4 - 0.01, xc + gx * w / 4 + 0.01, min(yo, yo + face * 0.03), max(yo, yo + face * 0.03), zb, zb + h, 'paint', C['white'])           # glazing bars
        window(p, xc, ys + face * 0.062, zb, w, h)
        for sxx in (-1, 1):                                                                                                  # shutters folded back against the wall: a frame with louvre slats
            xs = xc + sxx * (w / 2 + 0.28 + 0.27)
            p.box(xs - 0.27, xs + 0.27, min(ys, ys + face * 0.04), max(ys, ys + face * 0.04), zb - 0.05, zb + h + 0.05, 'paint', C['dgreen'])
            for s2 in range(int((h + 0.1) / 0.07)):
                zz = zb - 0.03 + s2 * 0.07
                p.box(xs - 0.22, xs + 0.22, min(ys + face * 0.04, ys + face * 0.052), max(ys + face * 0.04, ys + face * 0.052), zz, zz + 0.03, 'paint', C['dgreen'])
            for zb2 in (zb + 0.1, zb + h - 0.1): p.tube((xc + sxx * (w / 2 + 0.12), ys + face * 0.03, zb2 - 0.04), (xc + sxx * (w / 2 + 0.12), ys + face * 0.03, zb2 + 0.04), 0.01, 6, 'metal', C['dgrey'])


def block(p, x0, x1, y0, y1, h, wall, trim, plinth_z=PLAT_TOP, roof='hip', roof_tint=None, ridge=2.2, inset=None, front_windows=True, back_windows=True, door=True, nwin=None):
    """A plastered block on a stone plinth: skirting, a cornice with dentils, framed windows, a tile roof with gutters and downpipes."""
    roof_tint = roof_tint or C['roof_red']
    p.box(x0 - 0.12, x1 + 0.12, y0 - 0.12, y1 + 0.12, 0, plinth_z, 'stone', C['stone'], skip=('-z',))
    p.box(x0 - 0.14, x1 + 0.14, y0 - 0.14, y1 + 0.14, plinth_z - 0.1, plinth_z, 'conc', C['offwhite'])                  # plinth cap
    p.box(x0, x1, y0, y1, plinth_z, plinth_z + h, 'conc', wall, skip=('-z', '+z'))
    p.box(x0 - 0.1, x1 + 0.1, y0 - 0.1, y1 + 0.1, plinth_z + h - 0.35, plinth_z + h, 'paint', trim)                      # cornice band
    n_d = int((x1 - x0 + 0.2) / 0.22)
    for k in range(n_d):                                                                                                 # dentils under the cornice on the front and the back
        xd = x0 - 0.1 + 0.11 + k * (x1 - x0 + 0.2) / n_d
        for yy, sg in ((y0 - 0.10, -1), (y1 + 0.10, 1)):
            p.box(xd - 0.05, xd + 0.05, min(yy, yy + sg * 0.06), max(yy, yy + sg * 0.06), plinth_z + h - 0.5, plinth_z + h - 0.35, 'paint', C['offwhite'])
    p.box(x0 - 0.05, x1 + 0.05, y0 - 0.05, y1 + 0.05, plinth_z, plinth_z + 0.3, 'paint', trim, skip=('-z', '+z'))         # skirting band
    z_eave = plinth_z + h
    if roof == 'hip':
        hip_roof(p, x0 - 0.7, x1 + 0.7, y0 - 0.7, y1 + 0.7, z_eave - 0.0, z_eave + ridge, inset if inset is not None else min((y1 - y0) / 2 + 0.5, 3.5), 'roof', roof_tint)
    elif roof == 'gable':
        gable_roof(p, x0 - 0.5, x1 + 0.5, y0 - 0.7, y1 + 0.7, z_eave, z_eave + ridge, 'roof', roof_tint)
    for yy, sg in ((y0 - 0.70, -1), (y1 + 0.70, 1)):                                                                     # gutters at the eaves
        ov = 0.7 if roof == 'hip' else 0.5
        _gutter_x(p, x0 - ov, x1 + ov, yy + sg * 0.04, z_eave - 0.14, 0.12, 0.14, C['dgrey'])
    for xe in (x0 + 0.4, x1 - 0.4):
        for yy, sg in ((y0 - 0.74, -1), (y1 + 0.74, 1)):
            p.tube((xe, yy, z_eave - 0.14), (xe, yy, plinth_z + 0.4), 0.04, 10, 'metal', C['dgrey'])
    n = nwin or max(2, int((x1 - x0) // 3.0))
    if front_windows: facade_windows(p, x0 + 0.5, x1 - 0.5, y0, plinth_z + 0.9, n, trim=trim, face=-1)
    if back_windows: facade_windows(p, x0 + 0.5, x1 - 0.5, y1, plinth_z + 0.9, n, trim=trim, face=1)


def verandah(p, x0, x1, depth, h, pillars_every=3.0):
    """Roof slab on square pillars in front of the facade (y from -depth to 0), floor at platform level: a slab with a fascia and a drip edge, pillars with moulded bases and capitals, brackets under the slab."""
    p.box(x0 - 0.3, x1 + 0.3, -depth - 0.2, 0.05, PLAT_TOP + h, PLAT_TOP + h + 0.22, 'conc', C['offwhite'])
    p.box(x0 - 0.3, x1 + 0.3, -depth - 0.25, -depth - 0.15, PLAT_TOP + h - 0.3, PLAT_TOP + h + 0.22, 'paint', C['maroon'])
    p.box(x0 - 0.32, x1 + 0.32, -depth - 0.27, -depth - 0.13, PLAT_TOP + h + 0.22, PLAT_TOP + h + 0.27, 'conc', C['conc'])
    n = max(1, int(round((x1 - x0) / pillars_every)))
    for k in range(n + 1):
        xp = x0 + 0.2 + k * (x1 - x0 - 0.4) / n
        p.box(xp - 0.2, xp + 0.2, -depth - 0.05, -depth + 0.35, PLAT_TOP + 0.25, PLAT_TOP + h, 'conc', C['offwhite'])
        p.box(xp - 0.27, xp + 0.27, -depth - 0.12, -depth + 0.42, PLAT_TOP + h - 0.18, PLAT_TOP + h, 'conc', C['conc'])
        p.box(xp - 0.30, xp + 0.30, -depth - 0.15, -depth + 0.45, PLAT_TOP, PLAT_TOP + 0.12, 'conc', C['conc'])           # base: two mouldings
        p.box(xp - 0.24, xp + 0.24, -depth - 0.09, -depth + 0.39, PLAT_TOP + 0.12, PLAT_TOP + 0.25, 'conc', C['offwhite'])
        p.box(xp - 0.22, xp + 0.22, -depth - 0.07, -depth + 0.37, PLAT_TOP + h - 0.26, PLAT_TOP + h - 0.18, 'conc', C['conc'])
    p.col(x0 - 0.3, x1 + 0.3, -depth + 0.35, 0, PLAT_TOP, PLAT_TOP + h)


def _door(p, xc, w, h, y=-0.07, tint=None):
    """A double panelled door in a frame with a transom light, handles and hinges, on the front facade."""
    t = tint if tint is not None else C['brown']
    D.rect_frame_y(p, xc, 0.0, PLAT_TOP + h / 2, w + 0.3, h + 0.15, 0.14, 0.09, 'paint', C['maroon'], sign=-1)
    p.box(xc - w / 2, xc + w / 2, -0.07, 0.0, PLAT_TOP, PLAT_TOP + h, 'paint', t)
    p.box(xc - 0.015, xc + 0.015, -0.085, -0.06, PLAT_TOP, PLAT_TOP + h, 'paint', C['dgrey'])
    for sx in (-1, 1):
        xl = xc + sx * w / 4
        for (za, zb) in ((PLAT_TOP + 0.15, PLAT_TOP + 0.95), (PLAT_TOP + 1.1, PLAT_TOP + h - 0.15)):
            p.box(xl - w / 4 + 0.08, xl + w / 4 - 0.08, -0.085, -0.07, za, zb, 'paint', t)
        p.tube((xc + sx * 0.08, -0.09, PLAT_TOP + 1.0), (xc + sx * 0.08, -0.14, PLAT_TOP + 1.0), 0.012, 8, 'metal', C['steel'])
        for zh in (PLAT_TOP + 0.3, PLAT_TOP + h - 0.3): p.tube((xc + sx * (w / 2 - 0.01), -0.075, zh - 0.06), (xc + sx * (w / 2 - 0.01), -0.075, zh + 0.06), 0.012, 8, 'metal', C['dgrey'])


def building_small():
    p = Part('SM_HTS_Stn_Building_Small')
    L = 12.0; Dp = 6.0
    block(p, -L / 2, L / 2, 0, Dp, 3.9, C['cream'], C['maroon'], ridge=2.0)
    verandah(p, -L / 2, L / 2, 2.0, 3.3)
    _door(p, 0.0, 1.4, 2.3)
    p.box(-1.2, 1.2, -0.03, 0.05, PLAT_TOP + 2.55, PLAT_TOP + 3.25, 'paint', C['yellow'])                  # name panel above the door (the kit name board is separate)
    D.rect_frame_y(p, 0.0, -0.03, PLAT_TOP + 2.9, 2.4, 0.7, 0.04, 0.03, 'paint', C['black'], sign=-1)
    for xc in (-2.5, 2.5):                                                                                  # chimney stacks on the roof
        p.box(xc - 0.3, xc + 0.3, 2.6, 3.2, PLAT_TOP + 5.2, PLAT_TOP + 6.9, 'stone', C['stone'])
        p.box(xc - 0.38, xc + 0.38, 2.52, 3.28, PLAT_TOP + 6.9, PLAT_TOP + 7.05, 'conc', C['conc'])
    p.col(-L / 2 - 0.1, L / 2 + 0.1, -0.1, Dp + 0.1, 0, PLAT_TOP + 3.9 + 1.2)
    return p


def building_medium():
    p = Part('SM_HTS_Stn_Building_Medium')
    L = 24.0; Dp = 7.0
    block(p, -L / 2, L / 2, 0, Dp, 4.3, C['cream'], C['maroon'], ridge=2.4, nwin=6)
    verandah(p, -L / 2, L / 2, 3.0, 3.6)
    p.box(-3.0, 3.0, -0.1, 0.0, PLAT_TOP, PLAT_TOP + 4.3, 'conc', C['cream'])
    gable_roof(p, -3.4, 3.4, -3.2, 3.2, PLAT_TOP + 4.3, PLAT_TOP + 6.4, 'roof', C['roof_red'])
    p.box(-0.7, 0.7, -3.3, -3.2, PLAT_TOP + 4.5, PLAT_TOP + 5.7, 'paint', C['white'])                       # clock face board
    D.ring(p, (0, -3.31, PLAT_TOP + 5.1), (0, 1, 0), 0.40, 0.025, 20, 4, 'metal', C['black'])
    for k in range(12):
        a = 2 * math.pi * k / 12
        p.box(0.34 * math.sin(a) - 0.015, 0.34 * math.sin(a) + 0.015, -3.325, -3.30, PLAT_TOP + 5.1 + 0.34 * math.cos(a) - 0.03, PLAT_TOP + 5.1 + 0.34 * math.cos(a) + 0.03, 'paint', C['black'])
    p.box(-0.015, 0.015, -3.34, -3.325, PLAT_TOP + 5.1, PLAT_TOP + 5.42, 'paint', C['black']); p.box(-0.22, 0.015, -3.34, -3.325, PLAT_TOP + 5.1, PLAT_TOP + 5.13, 'paint', C['black'])
    _door(p, 0.0, 1.8, 2.4)
    for xc in (-7.5, 7.5):
        p.box(xc - 0.3, xc + 0.3, 3.0, 3.6, PLAT_TOP + 5.6, PLAT_TOP + 7.5, 'stone', C['stone']); p.box(xc - 0.38, xc + 0.38, 2.92, 3.68, PLAT_TOP + 7.5, PLAT_TOP + 7.65, 'conc', C['conc'])
    p.col(-L / 2 - 0.1, L / 2 + 0.1, -0.1, Dp + 0.1, 0, PLAT_TOP + 4.3 + 1.3)
    return p


def building_terminus():
    p = Part('SM_HTS_Stn_Building_Terminus')
    L = 40.0; Dp = 12.0; hw = 8.0                 # wings 12 m each side of the central tower block
    block(p, -L / 2, -hw / 2 - 0.0, 0, Dp - 3, 4.8, C['cream'], C['maroon'], ridge=2.6, nwin=3)
    block(p, hw / 2, L / 2, 0, Dp - 3, 4.8, C['cream'], C['maroon'], ridge=2.6, nwin=3)
    block(p, -hw / 2, hw / 2, 0, Dp, 8.4, C['cream'], C['maroon'], ridge=2.2, nwin=2, inset=2.0)
    verandah(p, -L / 2, -hw / 2, 3.2, 3.9); verandah(p, hw / 2, L / 2, 3.2, 3.9)
    zb = PLAT_TOP + 8.4 + 2.2                                                                  # the clock tower over the middle block
    p.box(-1.9, 1.9, 2.5, 5.9, zb - 2.2, zb + 5.0, 'conc', C['cream'], skip=('-z',))
    p.box(-2.0, 2.0, 2.4, 6.0, zb + 4.6, zb + 5.0, 'paint', C['maroon'])
    hip_roof(p, -2.3, 2.3, 2.1, 6.3, zb + 5.0, zb + 7.4, 2.0, 'roof', C['roof_red'])
    for yy, ff in ((2.43, -1), (5.97, 1)):                                                     # clock faces on both sides of the tower
        p.box(-0.95, 0.95, min(yy, yy + ff * 0.05), max(yy, yy + ff * 0.05), zb + 1.8, zb + 3.7, 'paint', C['white'])
        D.ring(p, (0, yy + ff * 0.05, zb + 2.75), (0, 1, 0), 0.88, 0.03, 28, 4, 'metal', C['black'])
        for k in range(12):
            a = 2 * math.pi * k / 12
            p.box(0.78 * math.sin(a) - 0.02, 0.78 * math.sin(a) + 0.02, min(yy + ff * 0.05, yy + ff * 0.07), max(yy + ff * 0.05, yy + ff * 0.07), zb + 2.75 + 0.78 * math.cos(a) - 0.06, zb + 2.75 + 0.78 * math.cos(a) + 0.06, 'paint', C['black'])
        p.box(-0.03, 0.03, min(yy + ff * 0.05, yy + ff * 0.08), max(yy + ff * 0.05, yy + ff * 0.08), zb + 2.75, zb + 3.45, 'paint', C['black']); p.box(-0.5, 0.03, min(yy + ff * 0.05, yy + ff * 0.08), max(yy + ff * 0.05, yy + ff * 0.08), zb + 2.72, zb + 2.78, 'paint', C['black'])
    for xc in (-3.2, 3.2):                                                                      # porch: two columns with bases and capitals, an architrave
        p.box(xc - 0.3, xc + 0.3, -3.6, -3.0, PLAT_TOP + 0.25, PLAT_TOP + 5.0, 'conc', C['offwhite'])
        p.box(xc - 0.45, xc + 0.45, -3.75, -2.85, PLAT_TOP, PLAT_TOP + 0.25, 'conc', C['conc']); p.box(xc - 0.4, xc + 0.4, -3.7, -2.9, PLAT_TOP + 4.8, PLAT_TOP + 5.0, 'conc', C['conc'])
    p.box(-3.9, 3.9, -3.7, -2.9, PLAT_TOP + 5.0, PLAT_TOP + 5.4, 'conc', C['maroon'])
    _door(p, 0.0, 2.6, 2.8)
    p.col(-L / 2 - 0.1, L / 2 + 0.1, -0.1, Dp + 0.1, 0, PLAT_TOP + 9.6)
    return p


def ticket_hut():
    p = Part('SM_HTS_Stn_Ticket_Hut_4p5x3')
    block(p, -2.25, 2.25, 0, 3.0, 3.0, C['cream'], C['maroon'], roof='gable', ridge=1.0, nwin=1, front_windows=True, back_windows=False)
    _door(p, 1.35, 0.9, 2.1)
    p.box(-1.1, 0.5, -0.2, 0.0, PLAT_TOP + 1.15, PLAT_TOP + 1.2, 'paint', C['dgrey'])                         # ticket counter shelf under the window
    for k in range(5): p.tube((-1.0 + k * 0.12, -0.05, PLAT_TOP + 0.9), (-1.0 + k * 0.12, -0.05, PLAT_TOP + 1.7), 0.008, 6, 'metal', C['dgrey'])   # ticket window grille bars
    p.col(-2.4, 2.4, -0.2, 3.2, 0, PLAT_TOP + 3.0 + 1.0)
    return p


def kiosk():
    p = Part('SM_HTS_Stn_Kiosk_3x3')
    p.box(-1.5, 1.5, -1.5, 1.5, 0, 0.2, 'conc', C['conc_d'], skip=('-z',))
    p.box(-1.3, 1.3, -1.2, 1.2, 0.2, 2.5, 'paint', C['red'], skip=('-z', '+z'))
    for sx in (1, -1):
        window(p, 0, sx * 1.205, 1.0, 1.9, 1.0)
        D.rect_frame_y(p, 0, sx * 1.2, 1.5, 2.0, 1.1, 0.06, 0.05, 'metal', C['dgrey'], sign=sx)
        for k in range(1, 4): p.box(-0.95 + k * 0.475 - 0.012, -0.95 + k * 0.475 + 0.012, sx * 1.2 - (0 if sx > 0 else 0.03), sx * 1.2 + (0.03 if sx > 0 else 0), 1.0, 2.0, 'metal', C['dgrey'])
    p.box(-1.3, 1.3, -1.2, -0.3, 0.2, 1.0, 'paint', C['maroon'])
    p.box(-1.8, 1.8, -1.9, 1.2, 2.5, 2.62, 'roof', C['roof_green'])
    D.trap_sheet(p, -1.8, 1.8, -1.9, 1.2, 2.62, 0.2, 0.03, 0.0016, 'roof', C['roof_green'])
    for yy in (-1.8,): p.box(-1.7, 1.7, yy - 0.05, yy + 0.05, 1.9, 2.5, 'paint', C['dblue'])
    for xx in (-1.7, 1.7): p.tube((xx, -1.8, 0.2), (xx, -1.8, 2.5), 0.045, 10, 'metal', C['dgrey'])
    p.box(-1.7, 1.7, -1.9, -1.7, 2.45, 2.52, 'paint', C['dblue'])
    for k in range(7): p.box(-1.6 + k * 0.5, -1.55 + k * 0.5, -1.85, -1.7, 2.0, 2.45, 'paint', C['yellow'] if k % 2 else C['white'])   # striped awning valance
    for k in range(8): p.box(-1.0 + k * 0.28, -0.8 + k * 0.28, -1.15, -0.98, 1.0, 1.25, 'paint', C['yellow'] if k % 2 else C['white'])   # goods on the counter
    p.col(-1.8, 1.8, -1.9, 1.5, 0, 2.62)
    return p


def goods_shed():
    p = Part('SM_HTS_Stn_Goods_Shed')
    L, Dp = 24.0, 8.0
    p.box(-L / 2, L / 2, 0, Dp, 0, 1.2, 'stone', C['stone'], skip=('-z', '+z'))
    D.stone_courses_y(p, 0, -L / 2, L / 2, 0, 1.2, 5, 21, 0.03, -1, 'stone', C['stone_d'])
    D.stone_courses_y(p, Dp, -L / 2, L / 2, 0, 1.2, 5, 23, 0.03, 1, 'stone', C['stone_d'])
    p.box(-L / 2, L / 2, 0, Dp, 1.2, 5.0, 'conc', C['offwhite'], skip=('-z', '+z'))
    for k in range(4):                                                                                        # sliding doors: leaf, frame, rail, wheels, handles, a bolt
        xc = -L / 2 + 3 + k * 6.0
        D.rect_frame_y(p, xc, 0, 2.7, 3.2, 3.2, 0.1, 0.08, 'metal', C['dgrey'], sign=-1)
        p.box(xc - 1.5, xc + 1.5, -0.06, 0.0, 1.2, 4.2, 'metal', C['dgreen'])
        for kk in range(1, 6): p.box(xc - 1.5 + kk * 0.5, xc - 1.5 + kk * 0.5 + 0.02, -0.075, -0.06, 1.2, 4.2, 'metal', C['dgreen'])
        p.box(xc - 1.7, xc + 1.7, -0.15, -0.06, 4.32, 4.4, 'metal', C['dgrey'])
        p.tube((xc + 1.2, -0.07, 2.4), (xc + 1.2, -0.17, 2.4), 0.02, 8, 'metal', C['steel'])
        p.box(xc - 1.5, xc + 1.5, Dp, Dp + 0.06, 1.2, 4.2, 'metal', C['dgreen'])
    for k in range(7): p.box(-L / 2 + 1.5 + k * 3.5 - 0.15, -L / 2 + 1.5 + k * 3.5 + 0.15, -0.05, 0.05, 1.2, 5.0, 'conc', C['conc'])              # pilasters
    gable_roof(p, -L / 2 - 0.6, L / 2 + 0.6, -1.0, Dp + 1.0, 5.0, 7.0, 'roof', C['roof_grey'])
    p.col(-L / 2, L / 2, 0, Dp, 0, 7.0)
    return p


def wall_stone():
    """A 3 m stretch of Kumaon rubble wall: coursed irregular stones on both faces, a cement-washed coping."""
    p = Part('SM_HTS_Stn_Wall_Stone_L3')
    p.box(-1.5, 1.5, -0.22, 0.22, 0, 2.2, 'stone', C['stone_d'], skip=('-z',))
    D.stone_courses_y(p, -0.22, -1.5, 1.5, 0.0, 2.2, 11, 31, 0.03, -1, 'stone', C['stone'])
    D.stone_courses_y(p, 0.22, -1.5, 1.5, 0.0, 2.2, 11, 32, 0.03, 1, 'stone', C['stone'])
    p.box(-1.55, 1.55, -0.32, 0.32, 2.2, 2.4, 'conc', C['offwhite'], skip=('-z',))
    p.box(-1.55, 1.55, -0.34, 0.34, 2.38, 2.42, 'conc', C['conc'])
    p.col(-1.5, 1.5, -0.3, 0.3, 0, 2.4)
    return p


def pillar_verandah():
    p = Part('SM_HTS_Stn_Pillar_Verandah')
    p.box(-0.3, 0.3, -0.3, 0.3, 0, 0.3, 'conc', C['conc'], skip=('-z',)); p.box(-0.24, 0.24, -0.24, 0.24, 0.3, 0.45, 'conc', C['offwhite'])
    p.box(-0.2, 0.2, -0.2, 0.2, 0.45, 2.85, 'conc', C['offwhite'])
    for yy in (-1, 1): p.box(-0.17, 0.17, yy * 0.2, yy * 0.2 + yy * 0.012, 0.6, 2.7, 'conc', C['conc'])
    p.box(-0.24, 0.24, -0.24, 0.24, 2.85, 3.0, 'conc', C['conc']); p.box(-0.28, 0.28, -0.28, 0.28, 3.0, 3.2, 'conc', C['conc'])
    p.col(-0.25, 0.25, -0.25, 0.25, 0, 3.2)
    return p


def water_column():
    """A steam-age water column: a round cast base, a fluted column, a tank with riveted bands and a lid, a swinging crane arm stowed along the track with its leather bag and chain, a valve wheel."""
    p = Part('SM_HTS_Stn_Water_Column')
    p.box(-0.4, 0.4, -0.4, 0.4, 0, 0.3, 'conc', C['conc'], skip=('-z',))
    p.cyl(0, 0, 0.3, 0.5, 0.28, 20, 'metal', C['dgrey'])
    p.cyl(0, 0, 0.5, 4.2, 0.18, 20, 'metal', C['dgrey'])
    for k in range(10):                                                                                      # flutes
        a = 2 * math.pi * k / 10
        p.tube((0.18 * math.cos(a), 0.18 * math.sin(a), 0.6), (0.18 * math.cos(a), 0.18 * math.sin(a), 4.1), 0.012, 6, 'metal', C['dgrey'], cap_a=False, cap_b=False)
    p.cyl(0, 0, 4.2, 4.6, 0.5, 24, 'metal', C['dgrey'])
    for zr in (4.3, 4.5):
        D.ring(p, (0, 0, zr), (0, 0, 1), 0.5, 0.012, 24, 4, 'metal', C['black'])
        for k in range(24):
            a = 2 * math.pi * k / 24
            p.bolt((0.51 * math.cos(a), 0.51 * math.sin(a), zr), (math.cos(a), math.sin(a), 0), 0.008, 0.006, segs=6)
    D.dome(p, (0, 0, 4.6), 0.42, 4, 20, 'metal', C['dgrey'])
    bar(p, (0, 0, 3.8), (1.4, 0, 4.4), 0.12, 'metal', C['dgrey'], 0.12)
    p.tube((1.4, 0, 4.4), (1.4, 0, 3.9), 0.1, 12, 'paint', C['black'], r1=0.14)
    p.tube((0.9, 0.0, 4.15), (0.9, 0.0, 3.6), 0.012, 6, 'metal', C['dgrey'])
    D.ring(p, (0.2, -0.25, 1.6), (0, 1, 0), 0.12, 0.014, 16, 4, 'metal', C['dgrey'])
    p.tube((0.2, -0.17, 1.6), (0.2, -0.05, 1.6), 0.02, 8, 'metal', C['dgrey'])
    p.col(-0.4, 0.4, -0.4, 0.4, 0, 4.6)
    return p


# ------------------------------------------------------------------------------------------------ foot overbridge
def fob_deck():
    """A 6 m run of the bridge: steel plate girders with stiffeners, a chequer deck, railings with posts and a mesh infill, a roof on trusses with a trapezoid sheet."""
    p = Part('SM_HTS_Stn_Fob_Deck_L6')                     # runs along y, 6 m, width 3 m along x, the deck top at DECK_TOP (the underside is 6.5 m over the rail head)
    zt = DECK_TOP; zu = DECK_TOP - 0.45; hw = FOB_W / 2
    p.box(-hw, hw, -3, 3, zt - 0.06, zt, 'conc', C['conc'])
    p.box(-hw, hw, -3, 3, zu + 0.03, zt - 0.06, 'metal', C['dgrey'])
    for sx in (-1, 1):                                                                                       # plate girders: web, flanges, stiffeners every 0.5 m
        xg = sx * (hw - 0.08)
        p.box(xg - 0.005, xg + 0.005, -3, 3, zu, zt - 0.06, 'metal', C['dblue'])
        p.box(xg - 0.09, xg + 0.09, -3, 3, zu, zu + 0.03, 'metal', C['dblue']); p.box(xg - 0.09, xg + 0.09, -3, 3, zt - 0.09, zt - 0.06, 'metal', C['dblue'])
        for k in range(13):
            yk = -3 + 0.1 + k * 0.4
            p.box(xg - 0.045, xg + 0.045, yk - 0.01, yk + 0.01, zu + 0.03, zt - 0.09, 'metal', C['dblue'])
        for k in range(12): p.bolt((xg + sx * 0.0, -2.75 + k * 0.5, zu + 0.03), (0, 0, -1), 0.012, 0.008)
    for k in range(7):                                                                                       # cross girders under the deck
        yk = -3 + 0.5 + k * 0.84
        D.ibeam(p, (-hw + 0.1, yk, zu + 0.12), (hw - 0.1, yk, zu + 0.12), 0.2, 0.09, 0.006, 0.008, 'metal', C['dgrey'], up=(0, 0, 1))
    for sx in (1, -1):                                                                                       # railings
        x0, x1 = (hw - 0.1, hw) if sx > 0 else (-hw, -hw + 0.1)
        xr = (x0 + x1) / 2
        for k in range(7):
            yy = -3 + 0.0 + k * 1.0
            p.tube((xr, yy, zt), (xr, yy, zt + 2.7), 0.04, 10, 'metal', C['dblue'])                          # posts up to the roof
        for zr_ in (zt + 0.45, zt + 0.95, zt + 1.15): p.tube((xr, -3, zr_), (xr, 3, zr_), 0.025, 8, 'metal', C['dblue'])
        for k in range(30):
            yy = -2.9 + k * 0.2
            p.tube((xr, yy, zt + 0.05), (xr, yy, zt + 1.15), 0.007, 5, 'metal', C['dblue'], cap_a=False, cap_b=False)
        p.box(x0, x1, -3, 3, zt, zt + 0.15, 'paint', C['dblue'])                                              # kick board
    for k in range(7):                                                                                       # roof trusses: rafter pair and a tie
        yy = -3 + k * 1.0
        p.tube((-hw, yy, zt + 2.7), (0, yy, zt + 3.05), 0.04, 8, 'metal', C['dblue']); p.tube((hw, yy, zt + 2.7), (0, yy, zt + 3.05), 0.04, 8, 'metal', C['dblue'])
        p.tube((-hw, yy, zt + 2.7), (hw, yy, zt + 2.7), 0.03, 8, 'metal', C['dblue'])
    p.sweep([(-hw - 0.2, 2.66), (0.0, 3.0), (hw + 0.2, 2.66), (hw + 0.2, 2.72), (0.0, 3.06), (-hw - 0.2, 2.72)], (0, -3, zt), (0, 3, zt), up=(0, 0, 1), mat='roof', tint=C['roof_green'])      # the roof over the bridge: a ridge section pushed along y
    p.col(-hw, hw, -3, 3, zu, zt + 1.15)
    return p


def fob_landing():
    p = Part('SM_HTS_Stn_Fob_Landing_3x3')               # top z = 0 at the piece origin level: place at the deck height or half way (z offset by the placer)
    p.box(-1.5, 1.5, -1.5, 1.5, -0.06, 0.0, 'conc', C['conc'])
    p.box(-1.5, 1.5, -1.5, 1.5, -0.45, -0.06, 'metal', C['dgrey'])
    for (x0, x1, y0, y1) in ((-1.5, 1.5, 1.4, 1.5), (-1.5, -1.4, -1.5, 1.5)):
        p.box(x0, x1, y0, y1, 0.0, 0.15, 'paint', C['dblue'])
    for xx in (-1.45, -0.5, 0.5, 1.45):                                                                      # railing posts and rails on the two closed sides
        p.tube((xx, 1.45, 0.0), (xx, 1.45, 1.15), 0.025, 8, 'metal', C['dblue'])
    for yy in (-1.45, -0.5, 0.5, 1.45):
        p.tube((-1.45, yy, 0.0), (-1.45, yy, 1.15), 0.025, 8, 'metal', C['dblue'])
    for zr_ in (0.45, 0.95, 1.15):
        p.tube((-1.45, 1.45, zr_), (1.45, 1.45, zr_), 0.02, 8, 'metal', C['dblue']); p.tube((-1.45, -1.45, zr_), (-1.45, 1.45, zr_), 0.02, 8, 'metal', C['dblue'])
    for k in range(14):
        p.tube((-1.4 + k * 0.2, 1.45, 0.05), (-1.4 + k * 0.2, 1.45, 1.15), 0.006, 5, 'metal', C['dblue'], cap_a=False, cap_b=False)
    p.col(-1.5, 1.5, -1.5, 1.5, -0.45, 0.0)
    return p


def fob_flight():
    """A 19 riser flight: concrete treads with a nosing and an anti-slip strip, string channels, balusters and a round handrail on posts."""
    p = Part('SM_HTS_Stn_Fob_Stair_Flight_H3')           # origin: bottom of the flight (x = 0, y = 0, z = 0); it climbs toward -x; 19 risers of STEP_RISE, going 0.30 m
    n = 19; going = 0.30; hw = FOB_W / 2
    for k in range(n):
        xa = -k * going; xb = xa - going; z1 = (k + 1) * STEP_RISE
        p.box(xb, xa, -hw + 0.12, hw - 0.12, z1 - STEP_RISE, z1, 'conc', C['conc'], skip=('-z',))
        p.box(xb - 0.015, xb + 0.03, -hw + 0.12, hw - 0.12, z1 - 0.03, z1 + 0.008, 'conc', C['conc_d'])    # nosing
        p.box(xb + 0.01, xb + 0.05, -hw + 0.2, hw - 0.2, z1, z1 + 0.006, 'rubber', C['black'])             # anti-slip strip
    xtop = -n * going
    for sy in (1, -1):
        y0, y1 = (hw - 0.12, hw) if sy > 0 else (-hw, -hw + 0.12)
        bar(p, (0, (y0 + y1) / 2, 0.15), (xtop, (y0 + y1) / 2, n * STEP_RISE + 0.15), 0.12, 'metal', C['dblue'], 0.26)
        for k in range(0, n + 1, 3):                                                                       # posts and balusters
            xk = -k * going; zk = k * STEP_RISE
            p.tube((xk, (y0 + y1) / 2, zk + 0.05), (xk, (y0 + y1) / 2, zk + 1.0), 0.022, 8, 'metal', C['dblue'])
        for k in range(0, n):
            xk = -k * going - 0.15; zk = k * STEP_RISE
            p.tube((xk, (y0 + y1) / 2, zk + 0.1), (xk, (y0 + y1) / 2, zk + 0.95), 0.007, 5, 'metal', C['dblue'], cap_a=False, cap_b=False)
        p.tube((0, (y0 + y1) / 2, STEP_RISE + 0.95), (xtop, (y0 + y1) / 2, n * STEP_RISE + 0.95), 0.025, 10, 'metal', C['steel'])
    p.col(xtop, 0, -hw, hw, 0, n * STEP_RISE + 0.1)
    return p


def fob_column():
    p = Part('SM_HTS_Stn_Fob_Column')                     # from the platform top to the underside of the deck
    h = DECK_TOP - 0.45 - PLAT_TOP
    p.box(-0.45, 0.45, -0.45, 0.45, 0, 0.3, 'conc', C['conc'], skip=('-z',))
    p.box(-0.25, 0.25, -0.25, 0.25, 0.3, h, 'conc', C['offwhite'])
    for sx in (-1, 1):
        for sy in (-1, 1): p.box(sx * 0.25 - 0.015, sx * 0.25 + 0.015, sy * 0.25 - 0.015, sy * 0.25 + 0.015, 0.3, h, 'conc', C['conc'])
    p.box(-0.32, 0.32, -0.32, 0.32, h - 0.12, h, 'conc', C['conc'])
    p.box(-0.3, 0.3, -0.3, 0.3, 0.3, 0.42, 'conc', C['conc'])
    p.col(-0.3, 0.3, -0.3, 0.3, 0, h)
    return p


# ------------------------------------------------------------------------------------------------ furniture, signs
def bench():
    """A platform bench: a tubular frame, ten timber slats with gaps for the seat and the back, armrests, bolts."""
    p = Part('SM_HTS_Stn_Bench_Steel_L2')
    for x in (-0.8, 0.8):
        p.box(x - 0.04, x + 0.04, -0.25, 0.25, 0, 0.05, 'metal', C['maroon'])
        p.box(x - 0.025, x + 0.025, -0.22, -0.17, 0.05, 0.45, 'metal', C['maroon']); p.box(x - 0.025, x + 0.025, 0.17, 0.22, 0.05, 0.45, 'metal', C['maroon'])
        p.tube((x, 0.22, 0.45), (x, 0.27, 0.95), 0.022, 8, 'metal', C['maroon'])
        p.tube((x, -0.25, 0.62), (x, 0.24, 0.62), 0.02, 8, 'metal', C['maroon'])
    for k in range(5): p.box(-1.0, 1.0, -0.25 + k * 0.1, -0.18 + k * 0.1, 0.45, 0.48, 'paint', C['wood'])
    for k in range(3): p.box(-1.0, 1.0, 0.25, 0.28, 0.62 + k * 0.12, 0.70 + k * 0.12, 'paint', C['wood'])
    for x in (-0.8, 0.8):
        for k in range(5): p.bolt((x, -0.21 + k * 0.1 + 0.03, 0.48), (0, 0, 1), 0.007, 0.005, segs=6)
    p.col(-1.0, 1.0, -0.25, 0.28, 0, 0.95)
    return p


def lamp_post():
    p = Part('SM_HTS_Stn_Lamp_Post_H4p5')
    p.box(-0.2, 0.2, -0.2, 0.2, 0, 0.25, 'conc', C['conc'])
    p.box(-0.16, 0.16, -0.16, 0.16, 0.25, 0.27, 'metal', C['dgrey'])
    D.anchor_bolts(p, 0, 0, 0.27, 0.11, height=0.04, r=0.01)
    p.cyl(0, 0, 0.27, 4.5, 0.07, 16, 'metal', C['dgrey'], r1=0.04)
    D.ring(p, (0, 0, 0.9), (0, 0, 1), 0.066, 0.005, 16, 4, 'metal', C['dgrey']); D.ring(p, (0, 0, 3.0), (0, 0, 1), 0.05, 0.005, 16, 4, 'metal', C['dgrey'])
    p.box(-0.3, 0.3, -0.12, 0.12, 4.45, 4.55, 'metal', C['dgrey'])
    for k in range(7): p.box(-0.26, 0.26, -0.10 + k * 0.034, -0.085 + k * 0.034, 4.55, 4.60, 'metal', C['dgrey'])
    p.box(-0.32, 0.32, -0.14, 0.14, 4.40, 4.45, 'metal', C['black'])
    p.face([(0.2, -0.1, 4.395), (0.2, 0.1, 4.395), (-0.2, 0.1, 4.395), (-0.2, -0.1, 4.395)], 'white', None, uvs=[(0, 0)] * 4)
    p.col(-0.2, 0.2, -0.2, 0.2, 0, 4.5)
    return p


def bin_():
    p = Part('SM_HTS_Stn_Bin')
    p.cyl(0, 0, 0, 0.8, 0.28, 24, 'paint', C['blue'], cap_top=False)
    p.cyl(0, 0, 0.0, 0.03, 0.30, 24, 'metal', C['dgrey'], cap_top=False)
    p.cyl(0, 0, 0.55, 0.62, 0.285, 24, 'paint', C['white'], cap_top=False)
    for r_ in (0.15, 0.75): D.ring(p, (0, 0, r_), (0, 0, 1), 0.28, 0.01, 24, 4, 'paint', C['blue'])
    for k in range(12):                                                                                       # perforations in the upper half
        a = 2 * math.pi * k / 12
    p.cyl(0, 0, 0.8, 0.83, 0.30, 24, 'paint', C['blue'], cap_top=True, cap_bot=True)                           # lid with a hood opening
    p.box(-0.1, 0.1, 0.22, 0.34, 0.83, 0.93, 'paint', C['blue'])
    p.col(-0.3, 0.3, -0.3, 0.3, 0, 0.8)
    return p


def clock_post():
    """A double-faced platform clock on a post: a drum with two dials (rim, twelve ticks, two hands each), a bracket and a base plate."""
    p = Part('SM_HTS_Stn_Clock_Post')
    p.box(-0.15, 0.15, -0.15, 0.15, 0, 0.02, 'metal', C['dgrey']); D.anchor_bolts(p, 0, 0, 0.02, 0.1, height=0.04, r=0.01)
    p.cyl(0, 0, 0.02, 3.0, 0.08, 16, 'metal', C['dgrey'])
    p.box(-0.5, 0.5, -0.1, 0.1, 2.7, 3.7, 'paint', C['dgrey'])
    for sy in (1, -1):
        yf = sy * 0.1
        p.box(-0.46, 0.46, min(yf, yf + sy * 0.015), max(yf, yf + sy * 0.015), 2.74, 3.66, 'paint', C['white'])
        D.ring(p, (0, yf + sy * 0.015, 3.2), (0, 1, 0), 0.40, 0.022, 28, 4, 'metal', C['black'])
        for k in range(12):
            a = 2 * math.pi * k / 12
            p.box(0.33 * math.sin(a) - 0.012, 0.33 * math.sin(a) + 0.012, min(yf + sy * 0.015, yf + sy * 0.025), max(yf + sy * 0.015, yf + sy * 0.025), 3.2 + 0.33 * math.cos(a) - 0.03, 3.2 + 0.33 * math.cos(a) + 0.03, 'paint', C['black'])
        p.box(-0.012, 0.012, min(yf + sy * 0.015, yf + sy * 0.03), max(yf + sy * 0.015, yf + sy * 0.03), 3.2, 3.55, 'paint', C['black']); p.box(-0.3, 0.012, min(yf + sy * 0.015, yf + sy * 0.03), max(yf + sy * 0.015, yf + sy * 0.03), 3.19, 3.22, 'paint', C['black'])
    p.col(-0.5, 0.5, -0.1, 0.1, 0, 3.7)
    return p


def name_board():
    """Classic yellow station name board 3.0 x 0.9 m on two posts, face -y (toward the track). The lettering is added by the placer from the sign kit (Hindi word, English letters, 'height above sea level' line)."""
    p = Part('SM_HTS_Stn_NameBoard_L30')
    W, Hh, z0 = 3.0, 0.9, PLAT_TOP + 2.2
    p.box(-W / 2, W / 2, -0.03, 0.03, z0, z0 + Hh, 'paint', C['yellow'])
    p.box(-W / 2 + 0.04, W / 2 - 0.04, -0.034, -0.03, z0 + 0.03, z0 + Hh - 0.03, 'paint', C['black'])        # black border line under the lettering plane (inset ring)
    p.box(-W / 2 + 0.07, W / 2 - 0.07, -0.036, -0.033, z0 + 0.06, z0 + Hh - 0.06, 'paint', C['yellow'])
    D.rect_frame_y(p, 0.0, -0.03, z0 + Hh / 2, W, Hh, 0.035, 0.03, 'metal', C['dgrey'], sign=-1)
    for sx in (1, -1):
        xp = sx * (W / 2 - 0.3)
        p.tube((xp, 0.0, PLAT_TOP + 0.02), (xp, 0.0, z0 + Hh + 0.05), 0.045, 12, 'metal', C['dgrey'])
        p.box(xp - 0.12, xp + 0.12, -0.12, 0.12, PLAT_TOP, PLAT_TOP + 0.02, 'metal', C['dgrey']); D.anchor_bolts(p, xp, 0, PLAT_TOP + 0.02, 0.08, height=0.03, r=0.008)
        for zc in (z0 + 0.15, z0 + Hh - 0.15): p.box(xp - 0.05, xp + 0.05, 0.03, 0.08, zc - 0.04, zc + 0.04, 'metal', C['dgrey'])
    p.col(-W / 2, W / 2, -0.08, 0.08, PLAT_TOP, z0 + Hh)
    return p


def platform_no(n):
    p = Part('SM_HTS_Stn_PlatformNo_%d' % n)
    W, Hh, z0 = 1.0, 0.65, PLAT_TOP + 3.6
    p.box(-W / 2, W / 2, -0.03, 0.03, z0, z0 + Hh, 'paint', C['dblue'])
    D.rect_frame_y(p, 0.0, -0.03, z0 + Hh / 2, W + 0.03, Hh + 0.03, 0.025, 0.02, 'metal', C['dgrey'], sign=-1)
    p.box(-0.02, 0.02, -0.03, 0.03, z0 + Hh, z0 + Hh + 0.9, 'metal', C['dgrey'])
    for sx in (-1, 1): p.tube((sx * 0.3, 0.0, z0 + Hh), (sx * 0.3, 0.0, z0 + Hh + 0.85), 0.006, 6, 'metal', C['dgrey'])
    H.add_text(p, str(n), (0.18, -0.036, z0 + 0.1), (1, 0), 0.38, 'ink', 'center')
    H.add_text(p, 'PLATFORM', (-0.1, -0.036, z0 + 0.50), (1, 0), 0.07, 'ink', 'center')
    return p


def signal_post():
    """A three-aspect colour-light signal: a round mast on a base plate with anchor bolts, a ladder, a maintenance platform, a head with hooded lens rings, a route indicator."""
    p = Part('SM_HTS_Stn_Signal_Post')
    p.box(-0.3, 0.3, -0.3, 0.3, 0, 0.2, 'conc', C['conc'])
    p.box(-0.22, 0.22, -0.22, 0.22, 0.2, 0.22, 'metal', C['dgrey']); D.anchor_bolts(p, 0, 0, 0.22, 0.16, height=0.05, r=0.014)
    p.cyl(0, 0, 0.22, 5.5, 0.08, 16, 'metal', C['dgrey'], r1=0.06)
    D.ring(p, (0, 0, 2.0), (0, 0, 1), 0.075, 0.005, 16, 4, 'metal', C['dgrey']); D.ring(p, (0, 0, 4.0), (0, 0, 1), 0.065, 0.005, 16, 4, 'metal', C['dgrey'])
    for sy in (-1, 1): p.tube((0.12, sy * 0.15, 0.3), (0.12, sy * 0.15, 4.4), 0.015, 8, 'metal', C['dgrey'])           # ladder
    for k in range(14): p.tube((0.12, -0.15, 0.5 + k * 0.28), (0.12, 0.15, 0.5 + k * 0.28), 0.01, 6, 'metal', C['dgrey'])
    p.box(-0.18, 0.18, -0.25, 0.25, 4.5, 5.7, 'metal', C['black'])
    for i, m in enumerate(('red', 'amber', 'green')):
        zc = 5.45 - i * 0.38
        p.face([(0.182, 0.12, zc - 0.12), (0.182, -0.12, zc - 0.12), (0.182, -0.12, zc + 0.12), (0.182, 0.12, zc + 0.12)], m, None, uvs=[(0, 0)] * 4)
        D.rect_frame_x(p, 0.18, 0.0, zc, 0.30, 0.30, 0.03, 0.02, 'metal', C['dgrey'], sign=1)
        p.box(0.18, 0.34, -0.17, -0.15, zc + 0.10, zc + 0.17, 'metal', C['black']); p.box(0.18, 0.34, 0.15, 0.17, zc + 0.10, zc + 0.17, 'metal', C['black']); p.box(0.18, 0.34, -0.17, 0.17, zc + 0.15, zc + 0.17, 'metal', C['black'])
    p.box(0.12, 0.38, -0.22, 0.22, 5.3 + 0.38, 5.34 + 0.38, 'metal', C['black'])
    p.box(-0.04, 0.04, -0.12, 0.12, 4.35, 4.5, 'metal', C['dgrey'])
    p.col(-0.3, 0.3, -0.3, 0.3, 0, 5.7)
    return p


def fence():
    p = Part('SM_HTS_Stn_Fence_Seg3')
    for x in (0.0, 3.0):
        p.box(x - 0.04, x + 0.04, -0.04, 0.04, 0, 1.4, 'metal', C['dgrey']); p.box(x - 0.055, x + 0.055, -0.055, 0.055, 1.4, 1.43, 'metal', C['dgrey'])
        p.box(x - 0.07, x + 0.07, -0.07, 0.07, 0, 0.012, 'metal', C['dgrey'])
    for z in (0.3, 0.7, 1.35): p.box(0.04, 2.96, -0.02, 0.02, z - 0.025, z + 0.025, 'metal', C['dgrey'])
    for k in range(1, 15): p.tube((k * 0.2, 0.0, 0.1), (k * 0.2, 0.0, 1.35), 0.007, 6, 'metal', C['dgrey'], cap_a=False, cap_b=False)
    p.col(0, 3, -0.08, 0.08, 0, 1.4)
    return p


# ------------------------------------------------------------------------------------------------ track
def rail_profile(yc):
    """UIC60-like section (172 mm): returns the polygon [(y, z)] around the rail centre yc, foot at z = RAIL_HEAD - 0.172."""
    zb = RAIL_HEAD - 0.172
    return [(yc - 0.075, zb), (yc + 0.075, zb), (yc + 0.075, zb + 0.02), (yc + 0.009, zb + 0.05), (yc + 0.009, zb + 0.12), (yc + 0.036, zb + 0.135), (yc + 0.036, zb + 0.172), (yc - 0.036, zb + 0.172),
            (yc - 0.036, zb + 0.135), (yc - 0.009, zb + 0.12), (yc - 0.009, zb + 0.05), (yc - 0.075, zb + 0.02)]


def track_stub():
    """Six metres of broad gauge track: ballast with 700 individual stones on a trapezoid bed, concrete sleepers with rail pads and elastic clips, two UIC60 rails with a fishplated joint in the middle (bolted bars)."""
    p = Part('SM_HTS_Stn_Track_Stub_L6')
    rng = random.Random(11)
    sec = [(-2.45, -0.35), (2.45, -0.35), (1.8, -0.02), (-1.8, -0.02)]                                      # bed: trapezoid section, 3.6 m on top
    p.sweep([(y, z) for y, z in sec], (-3, 0, 0), (3, 0, 0), up=(0, 0, 1), mat='rubber', tint=C['conc_d'])
    for k in range(650):                                                                                     # ballast stones (irregular boxes, 3 to 6 cm) in the crib and on the shoulders
        x = -3 + rng.random() * 6; y = (rng.random() * 2 - 1) * 2.2
        if abs(y) < 1.3 and abs(((x + 2.7) % 0.6) - 0.3) > 0.26: continue                                    # not under a sleeper
        edge = 2.2 - max(0.0, abs(y) - 1.8) * 0.9
        if abs(y) > edge: continue
        s = 0.025 + rng.random() * 0.025; z0 = -0.02 - rng.random() * 0.01
        ang = rng.random() * 3.14
        p.obox((x, y, z0 + s * 0.4), (s, s * 0.8, s * 0.6), ax=(math.cos(ang), math.sin(ang), 0), ay=(-math.sin(ang), math.cos(ang), 0), az=(0, 0, 1), mat='rubber', tint=C['conc_d'] if rng.random() < 0.5 else C['dgrey'])
    for k in range(10):
        x = -2.7 + k * 0.6
        p.box(x - 0.125, x + 0.125, -1.3, 1.3, -0.08, 0.03, 'conc', C['conc_d'], skip=('-z',))              # concrete sleeper
        p.box(x - 0.1, x + 0.1, -1.2, 1.2, 0.03, 0.04, 'conc', C['conc'])                                    # its shoulder step (no: a flat top)
        for yc in (-(GAUGE / 2 + 0.036), GAUGE / 2 + 0.036):
            p.box(x - 0.08, x + 0.08, yc - 0.09, yc + 0.09, 0.03, 0.045, 'rubber', C['black'])               # rail pad
            for sy in (-1, 1):                                                                               # an elastic clip each side of the rail foot
                p.box(x - 0.025, x + 0.025, yc + sy * 0.082 - 0.012, yc + sy * 0.082 + 0.012, 0.045, 0.075, 'metal', C['dgrey'])
                p.tube((x, yc + sy * 0.07, 0.07), (x, yc + sy * 0.045, 0.075), 0.008, 6, 'metal', C['steel'])
    for yc in (-(GAUGE / 2 + 0.036), GAUGE / 2 + 0.036):
        prof = rail_profile(yc)
        p.sweep([(y, z) for y, z in prof], (-3, 0, 0), (3, 0, 0), up=(0, 0, 1), mat='metal', tint=C['steel'])
        for sy in (-1, 1):                                                                                   # fishplates: two bars along the web at the joint, six bolts
            p.box(-0.4, 0.4, yc + sy * 0.015 + (0.0 if sy > 0 else -0.012), yc + sy * 0.015 + (0.012 if sy > 0 else 0.0), RAIL_HEAD - 0.140, RAIL_HEAD - 0.045, 'metal', C['dgrey'])
            for k in range(6): p.bolt((-0.25 + k * 0.1, yc + sy * 0.03, RAIL_HEAD - 0.09), (0, sy, 0), 0.011, 0.008)
        p.box(-0.002, 0.002, yc - 0.036, yc + 0.036, RAIL_HEAD - 0.172 + 0.135, RAIL_HEAD + 0.0005, 'metal', C['black'])   # the joint gap
    return p


def buffer_stop():
    """A hydraulic buffer stop: a concrete base, a steel frame with a bumper beam, two buffer heads with spring rings, a red-and-white striped beam and a hazard board."""
    p = Part('SM_HTS_Stn_Track_Buffer_Stop')               # the stop face at x = 0, the track runs toward -x
    p.loft([(0.0, -1.8, 0.0), (0.0, 1.8, 0.0), (1.4, 1.8, 0.0), (1.4, -1.8, 0.0)], [(0.0, -1.5, 0.9), (0.0, 1.5, 0.9), (1.2, 1.5, 0.9), (1.2, -1.5, 0.9)], 'conc', C['conc_d'], cap_bot=False)
    p.box(-0.05, 0.3, -1.4, 1.4, 0.8, 1.55, 'metal', C['red'])
    for sy in (-0.85, 0.85):
        p.tube((0.0, sy, 1.1), (-0.30, sy, 1.1), 0.12, 20, 'metal', C['dgrey'], cap_a=False, cap_b=True, r1=0.17)       # buffer barrel and head
        D.ring(p, (-0.30, sy, 1.1), (1, 0, 0), 0.17, 0.02, 20, 4, 'metal', C['black'])
        p.tube((-0.30, sy, 1.1), (-0.36, sy, 1.1), 0.20, 20, 'metal', C['steel'], cap_a=False, cap_b=True)
        for k in range(4): D.ring(p, (-0.05 - k * 0.06, sy, 1.1), (1, 0, 0), 0.13, 0.012, 16, 4, 'metal', C['black'])
    for k in range(7): p.box(-0.06, 0.0, -1.4 + k * 0.4, -1.0 + k * 0.4, 0.82, 1.52, 'paint', C['white']) if k % 2 == 0 else None
    p.box(-0.1, 0.1, -1.6, 1.6, 1.55, 1.7, 'paint', C['yellow'])
    for sy in (-1.2, 1.2):
        p.tube((0.3, sy, 0.8), (0.3, sy, 0.9), 0.03, 8, 'metal', C['dgrey'])
        for k in range(4): p.bolt((0.31, sy + (k - 1.5) * 0.08, 1.2), (1, 0, 0), 0.012, 0.01)
    p.col(-0.35, 1.4, -1.6, 1.6, 0.0, 1.7)
    return p


# ------------------------------------------------------------------------------------------------ level crossing (road across the track along y)
def crossing_panel():
    p = Part('SM_HTS_Stn_Crossing_Panel_L6')               # road slab across the rails: runs along y (6 m = the road width), 5 m along x, flush with the rail head
    p.box(-3, 3, -2.5, 2.5, -0.3, RAIL_HEAD - 0.03, 'conc', C['conc_d'], mats={'+z': ('conc', C['conc'])}, skip=('-z',))
    for yc in (-(GAUGE / 2 + 0.036), GAUGE / 2 + 0.036):
        p.box(-3, 3, yc - 0.036, yc + 0.036, RAIL_HEAD - 0.03, RAIL_HEAD, 'metal', C['steel'])
        for sy in (-1, 1): p.box(-3, 3, yc + sy * 0.05 - 0.01, yc + sy * 0.05 + 0.01, RAIL_HEAD - 0.045, RAIL_HEAD - 0.03, 'rubber', C['black'])       # flangeway filler
    for k in range(1, 6): p.box(-3 + k - 0.006, -3 + k + 0.006, -2.5, 2.5, RAIL_HEAD - 0.034, RAIL_HEAD - 0.03, 'rubber', C['black'])
    for yy in (-2.3, 2.3):
        for xb in (-2.5, -1.0, 0.5, 2.0): p.bolt((xb, yy, RAIL_HEAD - 0.03), (0, 0, 1), 0.012, 0.004)
    p.col(-3, 3, -2.5, 2.5, -0.3, RAIL_HEAD - 0.03)
    return p


def crossing_housing():
    """The level crossing gate cabinet and its flasher mast: a cabinet with door, lock and louvres, a hub with bearing, a mast with two flashing lamps behind hoods, a bell."""
    p = Part('SM_HTS_Stn_Crossing_Housing')
    p.box(-0.2, 0.2, -0.2, 0.2, 0.0, 1.2, 'paint', C['white'], mats={'+z': ('metal', C['dgrey'])})       # the arm hinges at (0, 0, 1.0)
    p.box(-0.22, 0.22, -0.22, 0.22, 0.0, 0.03, 'metal', C['dgrey']); D.anchor_bolts(p, 0, 0, 0.03, 0.17, height=0.04, r=0.012)
    p.box(-0.21, 0.21, -0.21, 0.21, 1.2, 1.26, 'metal', C['dgrey'])
    p.box(-0.17, 0.17, -0.212, -0.2, 0.1, 1.1, 'paint', C['white'])                                       # door panel
    for k in range(6): p.box(-0.12, 0.12, -0.216, -0.212, 0.6 + k * 0.03, 0.62 + k * 0.03, 'metal', C['black'])
    p.tube((0.1, -0.216, 0.5), (0.1, -0.23, 0.5), 0.011, 8, 'metal', C['steel'])
    p.tube((0, 0.0, 1.0), (0.0, 0.2, 1.0), 0.07, 16, 'metal', C['dgrey'], cap_a=False)
    D.ring(p, (0, 0.2, 1.0), (0, 1, 0), 0.065, 0.008, 16, 4, 'metal', C['steel'])
    p.cyl(0, 0, 1.26, 4.0, 0.05, 16, 'metal', C['dgrey'])
    D.ring(p, (0, 0, 2.2), (0, 0, 1), 0.052, 0.005, 16, 4, 'metal', C['dgrey'])
    p.box(-0.05, 0.05, -0.3, 0.3, 3.4, 3.9, 'metal', C['black'])
    for sy, m in ((0.15, 'red'), (-0.15, 'red')):
        p.face([(0.052, sy + 0.08, 3.5), (0.052, sy - 0.08, 3.5), (0.052, sy - 0.08, 3.7), (0.052, sy + 0.08, 3.7)], m, None, uvs=[(0, 0)] * 4)
        D.rect_frame_x(p, 0.05, sy, 3.6, 0.22, 0.26, 0.02, 0.012, 'metal', C['dgrey'], sign=1)
        p.box(0.05, 0.20, sy - 0.12, sy - 0.10, 3.7, 3.78, 'metal', C['black']); p.box(0.05, 0.20, sy + 0.10, sy + 0.12, 3.7, 3.78, 'metal', C['black']); p.box(0.05, 0.20, sy - 0.12, sy + 0.12, 3.76, 3.78, 'metal', C['black'])
    p.col(-0.2, 0.2, -0.2, 0.2, 0, 4.0)
    return p


def crossing_arm():
    p = Part('SM_HTS_Stn_Crossing_Arm_L4p5')               # pivot = hinge; closed along +y; open = rotate about x
    n = 9; seg = 4.5 / n
    for k in range(n):
        y0 = 0.05 + k * seg
        p.tube((0, y0, 0.0), (0, y0 + seg - 0.004, 0.0), 0.05, 16, 'paint', C['red'] if k % 2 == 0 else C['white'], cap_a=False, cap_b=False)
        if k % 2 == 0: D.ring(p, (0, y0, 0.0), (0, 1, 0), 0.05, 0.004, 16, 4, 'metal', C['dgrey'])
    p.tube((0, 4.55, 0.0), (0, 4.65, 0.0), 0.05, 16, 'rubber', C['black'], r1=0.04)
    for k in range(0, 3): p.face([(-0.012, 0.8 + k * 1.4, -0.053), (-0.012, 1.4 + k * 1.4, -0.053), (0.012, 1.4 + k * 1.4, -0.053), (0.012, 0.8 + k * 1.4, -0.053)], 'red', None, uvs=[(0, 0)] * 4)
    p.box(-0.05, 0.05, -0.3, 0.05, -0.06, 0.06, 'metal', C['dgrey'])
    p.tube((0, -0.3, 0.0), (0, -0.08, 0.0), 0.04, 12, 'metal', C['dgrey'])
    return p


def crossing_sign():
    """St Andrew's cross on a round post: two painted bars with a reflective border and a lamp bar behind, bolted to the post."""
    p = Part('SM_HTS_Stn_Crossing_Cross_Sign')             # St Andrew's cross on a post, face -x
    p.cyl(0, 0, 0, 2.6, 0.04, 16, 'metal', C['dgrey'])
    p.box(-0.1, 0.1, -0.1, 0.1, 0.0, 0.02, 'metal', C['dgrey']); D.anchor_bolts(p, 0, 0, 0.02, 0.07, height=0.03, r=0.007)
    for ang in (35, -35):
        r = math.radians(ang)
        bar(p, (-0.03, -0.7 * math.cos(r), 2.35 - 0.7 * math.sin(r)), (-0.03, 0.7 * math.cos(r), 2.35 + 0.7 * math.sin(r)), 0.1, 'paint', C['red'], h=0.04)
        bar(p, (-0.052, -0.7 * math.cos(r), 2.35 - 0.7 * math.sin(r)), (-0.052, 0.7 * math.cos(r), 2.35 + 0.7 * math.sin(r)), 0.07, 'paint', C['white'], h=0.006)
    p.box(-0.02, 0.04, -0.06, 0.06, 2.29, 2.41, 'metal', C['dgrey'])
    p.col(-0.05, 0.05, -0.05, 0.05, 0, 2.6)
    return p
