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
from make_toll_kit import window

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


def bar(p, a, b, w, mat, tint, h=None):
    """A box of section w x h along the segment a -> b (inclined beams, rafters)."""
    from mathutils import Vector
    a = Vector(a); b = Vector(b); d = (b - a); L = d.length; d.normalize()
    up = Vector((0, 0, 1)) if abs(d.z) < 0.95 else Vector((1, 0, 0))
    s = d.cross(up); s.normalize(); u = s.cross(d); u.normalize()
    h = w if h is None else h
    def c(t, i, j): return tuple((a if t == 0 else b) + s * (i * w / 2) + u * (j * h / 2))
    r0 = [c(0, -1, -1), c(0, 1, -1), c(0, 1, 1), c(0, -1, 1)]
    r1 = [c(1, -1, -1), c(1, 1, -1), c(1, 1, 1), c(1, -1, 1)]
    # outward winding is decided by the face normal test: build, then flip if the normal points to the segment axis
    quads = [(r0[0], r1[0], r1[1], r0[1]), (r0[1], r1[1], r1[2], r0[2]), (r0[2], r1[2], r1[3], r0[3]), (r0[3], r1[3], r1[0], r0[0]), (r0[3], r0[2], r0[1], r0[0]), (r1[0], r1[1], r1[2], r1[3])]
    mid = (a + b) / 2
    for q in quads:
        n = (Vector(q[1]) - Vector(q[0])).cross(Vector(q[2]) - Vector(q[0]))
        cen = sum((Vector(v) for v in q), Vector()) / 4
        p.face(list(q) if n.dot(cen - mid) >= 0 else list(reversed(q)), mat, tint)


def hip_roof(p, x0, x1, y0, y1, z0, zr, inset, mat, tint):
    """Hip roof over the rectangle (eaves at z0), ridge along x at height zr, inset m from the short ends."""
    ym = (y0 + y1) / 2
    A = (x0, y0, z0); B = (x1, y0, z0); Cc = (x1, y1, z0); D = (x0, y1, z0)
    R0 = (x0 + inset, ym, zr); R1 = (x1 - inset, ym, zr)
    p.face([A, B, R1, R0], mat, tint); p.face([Cc, D, R0, R1], mat, tint)
    p.face([B, Cc, R1], mat, tint); p.face([D, A, R0], mat, tint)
    p.face([D, Cc, B, A], 'paint', C['offwhite'], uvs=[(0, 0), (1, 0), (1, 1), (0, 1)])


def gable_roof(p, x0, x1, y0, y1, z0, zr, mat, tint, ridge_axis='x'):
    ym = (y0 + y1) / 2
    A = (x0, y0, z0); B = (x1, y0, z0); Cc = (x1, y1, z0); D = (x0, y1, z0)
    R0 = (x0, ym, zr); R1 = (x1, ym, zr)
    p.face([A, B, R1, R0], mat, tint); p.face([Cc, D, R0, R1], mat, tint)
    p.face([B, Cc, R1], 'paint', C['cream']); p.face([D, A, R0], 'paint', C['cream'])
    p.face([D, Cc, B, A], 'paint', C['offwhite'], uvs=[(0, 0), (1, 0), (1, 1), (0, 1)])


# ------------------------------------------------------------------------------------------------ platforms
def platform_side(ramp=False):
    p = Part('SM_HTS_Stn_Platform_Side_Ramp_L6' if ramp else 'SM_HTS_Stn_Platform_Side_L6')
    y0, y1 = COPING, COPING + SIDE_W
    if not ramp:
        p.box(-3, 3, y0, y1, 0, PLAT_TOP - 0.05, 'conc', C['conc'], mats={'-y': ('stone', C['stone']), '+y': ('conc', C['conc_d'])}, skip=('-z',))
        p.box(-3, 3, y0 - 0.05, y0 + 0.35, PLAT_TOP - 0.05, PLAT_TOP, 'conc', C['offwhite'], skip=('-z',))                 # coping
        p.box(-3, 3, y0 + 0.35, y1, PLAT_TOP - 0.05, PLAT_TOP, 'conc', C['conc'], skip=('-z', '-y'))
        p.box(-3, 3, y0 + 0.62, y0 + 0.72, PLAT_TOP, PLAT_TOP + 0.004, 'paint', C['yellow'], skip=('-z',))              # yellow safety line
        p.box(-3, 3, y0 + 0.78, y0 + 1.38, PLAT_TOP, PLAT_TOP + 0.006, 'paint', C['yellow'], skip=('-z',))              # tactile band
        for k in range(1, 6): p.box(-3, 3, y0 + 0.78 + k * 0.1 - 0.008, y0 + 0.78 + k * 0.1 + 0.008, PLAT_TOP + 0.006, PLAT_TOP + 0.012, 'paint', C['dgrey'], skip=('-z',))
        p.col(-3, 3, y0, y1, 0, PLAT_TOP)
    else:
        lo = [(-3, y0, 0), (3, y0, 0), (3, y1, 0), (-3, y1, 0)]; hi = [(-3, y0, PLAT_TOP), (3, y0, 0.04), (3, y1, 0.04), (-3, y1, PLAT_TOP)]
        p.loft(lo, hi, 'conc', C['conc'], cap_bot=False)
        p.col(-3, 3, y0, y1, 0, PLAT_TOP)
    return p


def platform_island(ramp=False):
    p = Part('SM_HTS_Stn_Platform_Island_Ramp_L6' if ramp else 'SM_HTS_Stn_Platform_Island_L6')
    w = ISL_W / 2
    if not ramp:
        p.box(-3, 3, -w, w, 0, PLAT_TOP - 0.05, 'conc', C['conc'], mats={'-y': ('stone', C['stone']), '+y': ('stone', C['stone'])}, skip=('-z',))
        for s in (1, -1):
            ya, yb = (w - 0.35, w + 0.05) if s > 0 else (-w - 0.05, -w + 0.35)
            p.box(-3, 3, ya, yb, PLAT_TOP - 0.05, PLAT_TOP, 'conc', C['offwhite'], skip=('-z',))
            p0, p1 = (w - 0.72, w - 0.62) if s > 0 else (-w + 0.62, -w + 0.72)
            p.box(-3, 3, p0, p1, PLAT_TOP, PLAT_TOP + 0.004, 'paint', C['yellow'], skip=('-z',))
            t0, t1 = (w - 1.38, w - 0.78) if s > 0 else (-w + 0.78, -w + 1.38)
            p.box(-3, 3, t0, t1, PLAT_TOP, PLAT_TOP + 0.006, 'paint', C['yellow'], skip=('-z',))
        p.box(-3, 3, -w + 0.35, w - 0.35, PLAT_TOP - 0.05, PLAT_TOP, 'conc', C['conc'], skip=('-z', '-y', '+y'))
        p.col(-3, 3, -w, w, 0, PLAT_TOP)
    else:
        lo = [(-3, -w, 0), (3, -w, 0), (3, w, 0), (-3, w, 0)]; hi = [(-3, -w, PLAT_TOP), (3, -w, 0.04), (3, w, 0.04), (-3, w, PLAT_TOP)]
        p.loft(lo, hi, 'conc', C['conc'], cap_bot=False)
        p.col(-3, 3, -w, w, 0, PLAT_TOP)
    return p


# ------------------------------------------------------------------------------------------------ sheds and shelters
ROOF_LOW = PLAT_TOP + 4.6       # underside of the roof at the low edge
def shed_side():
    p = Part('SM_HTS_Stn_Shed_Side_Bay_L6')
    yc = COPING + 1.9
    ya, yb = COPING + 0.75, COPING + SIDE_W + 0.2          # roof from 2.4 m to 6.4 m
    zh, zl = PLAT_TOP + 5.6, PLAT_TOP + 4.8                 # high edge (track side) and low edge
    # deck: two faces of a thin inclined sheet
    for (za, zb, face) in ((zh, zl, 'top'), (zh - 0.12, zl - 0.12, 'bot')):
        pass
    A, B, Cc, D = (-3, ya, zh), (3, ya, zh), (3, yb, zl), (-3, yb, zl)
    p.face([A, D, Cc, B], 'roof', C['roof_grey'])
    A2, B2, C2, D2 = (-3, ya, zh - 0.12), (3, ya, zh - 0.12), (3, yb, zl - 0.12), (-3, yb, zl - 0.12)
    p.face([A2, B2, C2, D2], 'paint', C['offwhite'])
    p.face([A2, A, B, B2], 'paint', C['dblue']); p.face([D, D2, C2, Cc], 'paint', C['offwhite']); p.face([A2, D2, D, A], 'paint', C['offwhite']); p.face([B2, B, Cc, C2], 'paint', C['offwhite'])
    p.box(-0.09, 0.09, ya, yb, zl - 0.45 + (zh - zl) * 0.0, zh - 0.12, 'metal', C['steel'], skip=('+z',))             # main beam (I-section as a box)
    for yy in (ya + 0.7, ya + 1.9, ya + 3.1):
        zz = zh - (zh - zl) * (yy - ya) / (yb - ya)
        p.box(-3, 3, yy - 0.04, yy + 0.04, zz - 0.2, zz - 0.12, 'metal', C['steel'])
    p.box(-0.13, 0.13, yc - 0.13, yc + 0.13, PLAT_TOP, zh - 0.45, 'metal', C['dblue'])                              # column
    for sy in (1, -1):
        bar(p, (0, yc, zh - 0.55), (0, yc + sy * 1.15, zh - 0.12 - (zh - zl) * (yc + sy * 1.15 - ya) / (yb - ya)), 0.1, 'metal', C['dblue'])
    p.box(-0.25, 0.25, yc - 0.25, yc + 0.25, PLAT_TOP, PLAT_TOP + 0.25, 'conc', C['conc'])
    p.col(-0.2, 0.2, yc - 0.2, yc + 0.2, PLAT_TOP, zh)
    return p


def shed_island():
    p = Part('SM_HTS_Stn_Shed_Island_Bay_L6')
    w = 3.1; zr, ze = PLAT_TOP + 5.8, PLAT_TOP + 5.0
    A, B, Cc, D, E, F = (-3, -w, ze), (3, -w, ze), (3, 0, zr), (-3, 0, zr), (-3, w, ze), (3, w, ze)
    p.face([A, B, Cc, D], 'roof', C['roof_grey']); p.face([D, Cc, F, E], 'roof', C['roof_grey'])
    p.face([D, Cc, B, A][::-1], 'paint', C['offwhite'], uvs=[(0, 0)] * 4) if False else None
    for (xs, ys, zs) in ((-3, -w, ze), (3, -w, ze)):
        pass
    t = 0.12
    A2, B2, C2, D2, E2, F2 = (-3, -w, ze - t), (3, -w, ze - t), (3, 0, zr - t), (-3, 0, zr - t), (-3, w, ze - t), (3, w, ze - t)
    p.face([A2, D2, C2, B2][::-1], 'paint', C['offwhite']); p.face([D2, E2, F2, C2][::-1], 'paint', C['offwhite'])
    p.face([A2, A, B, B2], 'paint', C['dblue']); p.face([E2, F2, F, E], 'paint', C['dblue'])
    p.box(-0.1, 0.1, -0.15, 0.15, PLAT_TOP, zr - 0.5, 'metal', C['dblue'])
    for sy in (1, -1): bar(p, (0, 0, zr - 0.6), (0, sy * 1.5, ze - t - 0.02), 0.1, 'metal', C['dblue'])
    p.box(-0.3, 0.3, -0.3, 0.3, PLAT_TOP, PLAT_TOP + 0.25, 'conc', C['conc'])
    p.col(-0.2, 0.2, -0.2, 0.2, PLAT_TOP, zr)
    return p


def shelter_gable():
    p = Part('SM_HTS_Stn_Shelter_Gable_6x3')
    zt = PLAT_TOP + 2.9
    for x in (-2.7, 2.7):
        for y in (-1.3, 1.3): p.box(x - 0.1, x + 0.1, y - 0.1, y + 0.1, PLAT_TOP, zt, 'metal', C['dblue'])
    gable_roof(p, -3.2, 3.2, -1.8, 1.8, zt, zt + 0.9, 'roof', C['roof_green'])
    p.box(-2.8, 2.8, 1.15, 1.35, PLAT_TOP + 0.35, PLAT_TOP + 0.45, 'paint', C['wood']); p.box(-2.8, 2.8, 1.15, 1.2, PLAT_TOP + 0.45, PLAT_TOP + 1.1, 'paint', C['wood'])    # bench along the back
    p.col(-3.2, 3.2, -1.8, 1.8, PLAT_TOP, zt)
    return p


# ------------------------------------------------------------------------------------------------ buildings (front facade at y = 0, floor at platform level)
def facade_windows(p, x0, x1, ys, zb, n, w=1.1, h=1.5, wall_h=None, arch=True, face=-1, trim=C['maroon']):
    """n windows spread over x0..x1 on the plane y = ys (face = -1: looks to -y, +1: to +y), trim frame and glass."""
    sx = (x1 - x0) / n
    for k in range(n):
        xc = x0 + sx * (k + 0.5)
        y2 = ys + face * 0.04
        p.box(xc - w / 2 - 0.1, xc + w / 2 + 0.1, min(ys, ys + face * 0.06), max(ys, ys + face * 0.06), zb - 0.1, zb + h + 0.14, 'paint', trim, skip=('-z',))
        window(p, xc, ys + face * 0.062, zb, w, h)


def block(p, x0, x1, y0, y1, h, wall, trim, plinth_z=PLAT_TOP, roof='hip', roof_tint=None, ridge=2.2, inset=None, front_windows=True, back_windows=True, door=True, nwin=None):
    roof_tint = roof_tint or C['roof_red']
    p.box(x0 - 0.12, x1 + 0.12, y0 - 0.12, y1 + 0.12, 0, plinth_z, 'stone', C['stone'], skip=('-z',))
    p.box(x0, x1, y0, y1, plinth_z, plinth_z + h, 'conc', wall, skip=('-z', '+z'))
    p.box(x0 - 0.1, x1 + 0.1, y0 - 0.1, y1 + 0.1, plinth_z + h - 0.35, plinth_z + h, 'paint', trim)                  # cornice band
    p.box(x0 - 0.05, x1 + 0.05, y0 - 0.05, y1 + 0.05, plinth_z, plinth_z + 0.3, 'paint', trim, skip=('-z', '+z'))       # skirting band
    z_eave = plinth_z + h
    if roof == 'hip':
        hip_roof(p, x0 - 0.7, x1 + 0.7, y0 - 0.7, y1 + 0.7, z_eave - 0.0, z_eave + ridge, inset if inset is not None else min((y1 - y0) / 2 + 0.5, 3.5), 'roof', roof_tint)
    elif roof == 'gable':
        gable_roof(p, x0 - 0.5, x1 + 0.5, y0 - 0.7, y1 + 0.7, z_eave, z_eave + ridge, 'roof', roof_tint)
    n = nwin or max(2, int((x1 - x0) // 3.0))
    if front_windows: facade_windows(p, x0 + 0.5, x1 - 0.5, y0, plinth_z + 0.9, n, trim=trim, face=-1)
    if back_windows: facade_windows(p, x0 + 0.5, x1 - 0.5, y1, plinth_z + 0.9, n, trim=trim, face=1)


def verandah(p, x0, x1, depth, h, pillars_every=3.0):
    """Roof slab on square pillars in front of the facade (y from -depth to 0), floor at platform level."""
    p.box(x0 - 0.3, x1 + 0.3, -depth - 0.2, 0.05, PLAT_TOP + h, PLAT_TOP + h + 0.22, 'conc', C['offwhite'])
    p.box(x0 - 0.3, x1 + 0.3, -depth - 0.25, -depth - 0.15, PLAT_TOP + h - 0.3, PLAT_TOP + h + 0.22, 'paint', C['maroon'])
    n = max(1, int(round((x1 - x0) / pillars_every)))
    for k in range(n + 1):
        xp = x0 + 0.2 + k * (x1 - x0 - 0.4) / n
        p.box(xp - 0.2, xp + 0.2, -depth - 0.05, -depth + 0.35, PLAT_TOP, PLAT_TOP + h, 'conc', C['offwhite'])
        p.box(xp - 0.27, xp + 0.27, -depth - 0.12, -depth + 0.42, PLAT_TOP + h - 0.18, PLAT_TOP + h, 'conc', C['conc'])
    p.col(x0 - 0.3, x1 + 0.3, -depth + 0.35, 0, PLAT_TOP, PLAT_TOP + h)


def building_small():
    p = Part('SM_HTS_Stn_Building_Small')
    L = 12.0; D = 6.0
    block(p, -L / 2, L / 2, 0, D, 3.9, C['cream'], C['maroon'], ridge=2.0)
    verandah(p, -L / 2, L / 2, 2.0, 3.3)
    xc = 0.0
    p.box(xc - 0.7, xc + 0.7, -0.07, 0.0, PLAT_TOP, PLAT_TOP + 2.3, 'paint', C['brown'])
    p.box(-1.2, 1.2, -0.03, 0.05, PLAT_TOP + 2.55, PLAT_TOP + 3.25, 'paint', C['yellow'])                  # name panel above the door (the kit name board is separate)
    p.col(-L / 2 - 0.1, L / 2 + 0.1, -0.1, D + 0.1, 0, PLAT_TOP + 3.9 + 1.2)
    return p


def building_medium():
    p = Part('SM_HTS_Stn_Building_Medium')
    L = 24.0; D = 7.0
    block(p, -L / 2, L / 2, 0, D, 4.3, C['cream'], C['maroon'], ridge=2.4, nwin=6)
    verandah(p, -L / 2, L / 2, 3.0, 3.6)
    # central porch with a gable + clock
    p.box(-3.0, 3.0, -0.1, 0.0, PLAT_TOP, PLAT_TOP + 4.3, 'conc', C['cream'])
    gable_roof(p, -3.4, 3.4, -3.2, 3.2, PLAT_TOP + 4.3, PLAT_TOP + 6.4, 'roof', C['roof_red'])
    p.cyl(0, -3.25, PLAT_TOP + 4.6, PLAT_TOP + 4.64, 0.7, 14, 'white', None, cap_bot=False) if False else None
    p.box(-0.7, 0.7, -3.3, -3.2, PLAT_TOP + 4.5, PLAT_TOP + 5.7, 'paint', C['white'])
    p.box(-0.04, 0.04, -3.32, -3.3, PLAT_TOP + 5.1, PLAT_TOP + 5.55, 'paint', C['black']); p.box(-0.3, 0.04, -3.32, -3.3, PLAT_TOP + 5.1, PLAT_TOP + 5.16, 'paint', C['black'])
    p.box(-1.0, 1.0, -0.07, 0.0, PLAT_TOP, PLAT_TOP + 2.4, 'paint', C['brown'])
    p.col(-L / 2 - 0.1, L / 2 + 0.1, -0.1, D + 0.1, 0, PLAT_TOP + 4.3 + 1.3)
    return p


def building_terminus():
    p = Part('SM_HTS_Stn_Building_Terminus')
    L = 40.0; D = 12.0; hw = 8.0                 # wings 12 m each side of the central tower block
    block(p, -L / 2, -hw / 2 - 0.0, 0, D - 3, 4.8, C['cream'], C['maroon'], ridge=2.6, nwin=3)
    block(p, hw / 2, L / 2, 0, D - 3, 4.8, C['cream'], C['maroon'], ridge=2.6, nwin=3)
    block(p, -hw / 2, hw / 2, 0, D, 8.4, C['cream'], C['maroon'], ridge=2.2, nwin=2, inset=2.0)
    verandah(p, -L / 2, -hw / 2, 3.2, 3.9); verandah(p, hw / 2, L / 2, 3.2, 3.9)
    # clock tower over the middle block
    zb = PLAT_TOP + 8.4 + 2.2
    p.box(-1.9, 1.9, 2.5, 5.9, zb - 2.2, zb + 5.0, 'conc', C['cream'], skip=('-z',))
    hip_roof(p, -2.3, 2.3, 2.1, 6.3, zb + 5.0, zb + 7.4, 2.0, 'roof', C['roof_red'])
    p.box(-0.95, 0.95, 2.45, 2.5, zb + 1.8, zb + 3.7, 'paint', C['white']); p.box(-0.95, 0.95, 5.9, 5.95, zb + 1.8, zb + 3.7, 'paint', C['white'])
    for yy, ff in ((2.43, -1), (5.97, 1)):
        p.box(-0.04, 0.04, yy - 0.02 * (ff > 0), yy + 0.02 * (ff < 0) if False else yy + 0.0, zb + 2.7, zb + 3.5, 'paint', C['black'])
        p.box(-0.5, 0.04, yy, yy + 0.02 * ff, zb + 2.7, zb + 2.78, 'paint', C['black'])
    # central arch: porch with two columns
    for xc in (-3.2, 3.2): p.box(xc - 0.3, xc + 0.3, -3.6, -3.0, PLAT_TOP, PLAT_TOP + 5.0, 'conc', C['offwhite'])
    p.box(-3.9, 3.9, -3.7, -2.9, PLAT_TOP + 5.0, PLAT_TOP + 5.4, 'conc', C['maroon'])
    p.box(-1.3, 1.3, -0.07, 0.0, PLAT_TOP, PLAT_TOP + 2.8, 'paint', C['brown'])
    p.col(-L / 2 - 0.1, L / 2 + 0.1, -0.1, D + 0.1, 0, PLAT_TOP + 9.6)
    return p


def ticket_hut():
    p = Part('SM_HTS_Stn_Ticket_Hut_4p5x3')
    block(p, -2.25, 2.25, 0, 3.0, 3.0, C['cream'], C['maroon'], roof='gable', ridge=1.0, nwin=1, front_windows=True, back_windows=False)
    p.box(1.1, 2.0, -0.07, 0.0, PLAT_TOP, PLAT_TOP + 2.1, 'paint', C['brown'])
    p.col(-2.4, 2.4, -0.2, 3.2, 0, PLAT_TOP + 3.0 + 1.0)
    return p


def kiosk():
    p = Part('SM_HTS_Stn_Kiosk_3x3')
    p.box(-1.5, 1.5, -1.5, 1.5, 0, 0.2, 'conc', C['conc_d'], skip=('-z',))
    p.box(-1.3, 1.3, -1.2, 1.2, 0.2, 2.5, 'paint', C['red'], skip=('-z', '+z'))
    for sx in (1, -1):
        window(p, 0, sx * 1.205, 1.0, 1.9, 1.0)
    p.box(-1.3, 1.3, -1.2, -0.3, 0.2, 1.0, 'paint', C['maroon'])
    p.box(-1.8, 1.8, -1.9, 1.2, 2.5, 2.62, 'roof', C['roof_green'])
    for yy in (-1.8,): p.box(-1.7, 1.7, yy - 0.05, yy + 0.05, 1.9, 2.5, 'paint', C['dblue'])
    for xx in (-1.7, 1.7): p.box(xx - 0.05, xx + 0.05, -1.85, -1.75, 0.2, 2.5, 'metal', C['dgrey'])
    p.col(-1.8, 1.8, -1.9, 1.5, 0, 2.62)
    return p


def goods_shed():
    p = Part('SM_HTS_Stn_Goods_Shed')
    L, D = 24.0, 8.0
    p.box(-L / 2, L / 2, 0, D, 0, 1.2, 'stone', C['stone'], skip=('-z', '+z'))
    p.box(-L / 2, L / 2, 0, D, 1.2, 5.0, 'conc', C['offwhite'], skip=('-z', '+z'))
    for k in range(4):
        xc = -L / 2 + 3 + k * 6.0
        p.box(xc - 1.5, xc + 1.5, -0.06, 0.0, 1.2, 4.2, 'metal', C['dgreen'])
        p.box(xc - 1.5, xc + 1.5, D, D + 0.06, 1.2, 4.2, 'metal', C['dgreen'])
    gable_roof(p, -L / 2 - 0.6, L / 2 + 0.6, -1.0, D + 1.0, 5.0, 7.0, 'roof', C['roof_grey'])
    p.col(-L / 2, L / 2, 0, D, 0, 7.0)
    return p


def wall_stone():
    p = Part('SM_HTS_Stn_Wall_Stone_L3')
    p.box(-1.5, 1.5, -0.25, 0.25, 0, 2.2, 'stone', C['stone'], skip=('-z',))
    p.box(-1.55, 1.55, -0.32, 0.32, 2.2, 2.4, 'conc', C['offwhite'], skip=('-z',))
    p.col(-1.5, 1.5, -0.3, 0.3, 0, 2.4)
    return p


def pillar_verandah():
    p = Part('SM_HTS_Stn_Pillar_Verandah')
    p.box(-0.3, 0.3, -0.3, 0.3, 0, 0.3, 'conc', C['conc'], skip=('-z',)); p.box(-0.2, 0.2, -0.2, 0.2, 0.3, 3.0, 'conc', C['offwhite']); p.box(-0.28, 0.28, -0.28, 0.28, 3.0, 3.2, 'conc', C['conc'])
    p.col(-0.25, 0.25, -0.25, 0.25, 0, 3.2)
    return p


def water_column():
    p = Part('SM_HTS_Stn_Water_Column')
    p.box(-0.4, 0.4, -0.4, 0.4, 0, 0.3, 'conc', C['conc'], skip=('-z',)); p.cyl(0, 0, 0.3, 4.2, 0.18, 8, 'metal', C['dgrey']); p.cyl(0, 0, 4.2, 4.6, 0.5, 10, 'metal', C['dgrey'])
    bar(p, (0, 0, 3.8), (1.4, 0, 4.4), 0.12, 'metal', C['dgrey'])      # the spout is stowed along the track direction (inside the structure gauge limit)
    p.col(-0.4, 0.4, -0.4, 0.4, 0, 4.6)
    return p


# ------------------------------------------------------------------------------------------------ foot overbridge
FOB_W = 3.0
def fob_deck():
    p = Part('SM_HTS_Stn_Fob_Deck_L6')                     # runs along y, 6 m, width 3 m along x, the deck top at DECK_TOP (the underside is 6.5 m over the rail head)
    zt = DECK_TOP; zu = DECK_TOP - 0.45; hw = FOB_W / 2
    p.box(-hw, hw, -3, 3, zu, zt, 'metal', C['dgrey'], mats={'+z': ('conc', C['conc'])})
    for sx in (1, -1):
        x0, x1 = (hw - 0.1, hw) if sx > 0 else (-hw, -hw + 0.1)
        p.box(x0, x1, -3, 3, zt, zt + 1.15, 'paint', C['dblue'])
        for k in range(3):
            yy = -2.0 + k * 2.0
            p.box(x0 - 0.04, x1 + 0.04, yy - 0.06, yy + 0.06, zt, zt + 2.7, 'metal', C['dblue'])
    for z in (zt + 2.7,):
        p.box(-hw - 0.2, hw + 0.2, -3, 3, zt + 2.7, zt + 2.82, 'roof', C['roof_green'])
    p.col(-hw, hw, -3, 3, zu, zt + 1.15)
    return p


def fob_landing():
    p = Part('SM_HTS_Stn_Fob_Landing_3x3')               # top z = 0 at the piece origin level: place at the deck height or half way (z offset by the placer)
    p.box(-1.5, 1.5, -1.5, 1.5, -0.45, 0.0, 'metal', C['dgrey'], mats={'+z': ('conc', C['conc'])})
    for (x0, x1, y0, y1) in ((-1.5, 1.5, 1.4, 1.5), (-1.5, -1.4, -1.5, 1.5)):
        p.box(x0, x1, y0, y1, 0.0, 1.15, 'paint', C['dblue'])
    p.col(-1.5, 1.5, -1.5, 1.5, -0.45, 0.0)
    return p


def fob_flight():
    p = Part('SM_HTS_Stn_Fob_Stair_Flight_H3')           # origin: bottom of the flight (x = 0, y = 0, z = 0); it climbs toward -x; 19 risers of STEP_RISE, going 0.30 m
    n = 19; going = 0.30; hw = FOB_W / 2
    for k in range(n):
        xa = -k * going; xb = xa - going; z1 = (k + 1) * STEP_RISE
        p.box(xb, xa, -hw, hw, 0.0 if False else z1 - STEP_RISE, z1, 'conc', C['conc'], skip=('-z',))
    xtop = -n * going
    for sy in (1, -1):
        y0, y1 = (hw - 0.12, hw) if sy > 0 else (-hw, -hw + 0.12)
        p.face([(0, y1, 0), (xtop, y1, 0), (xtop, y1, n * STEP_RISE), (0, y1, STEP_RISE)] if sy > 0 else [(xtop, y0, 0), (0, y0, 0), (0, y0, STEP_RISE), (xtop, y0, n * STEP_RISE)], 'paint', C['dblue'])
        p.face([(xtop, y0, 0), (0, y0, 0), (0, y0, STEP_RISE), (xtop, y0, n * STEP_RISE)][::-1] if sy > 0 else [(0, y1, 0), (xtop, y1, 0), (xtop, y1, n * STEP_RISE), (0, y1, STEP_RISE)][::-1], 'paint', C['dblue'])
        bar(p, (0, (y0 + y1) / 2, STEP_RISE + 1.0), (xtop, (y0 + y1) / 2, n * STEP_RISE + 1.0), 0.05, 'metal', C['steel'])
    p.col(xtop, 0, -hw, hw, 0, n * STEP_RISE + 0.1)
    return p


def fob_column():
    p = Part('SM_HTS_Stn_Fob_Column')                     # from the platform top to the underside of the deck
    h = DECK_TOP - 0.45 - PLAT_TOP
    p.box(-0.45, 0.45, -0.45, 0.45, 0, 0.3, 'conc', C['conc'], skip=('-z',)); p.box(-0.25, 0.25, -0.25, 0.25, 0.3, h, 'conc', C['offwhite'])
    p.col(-0.3, 0.3, -0.3, 0.3, 0, h)
    return p


# ------------------------------------------------------------------------------------------------ furniture, signs
def bench():
    p = Part('SM_HTS_Stn_Bench_Steel_L2')
    for x in (-0.8, 0.8):
        p.box(x - 0.04, x + 0.04, -0.25, 0.25, 0, 0.45, 'metal', C['maroon']); p.box(x - 0.04, x + 0.04, 0.22, 0.27, 0.45, 0.95, 'metal', C['maroon'])
    for k in range(4): p.box(-1.0, 1.0, -0.26 + k * 0.1, -0.20 + k * 0.1, 0.45, 0.48, 'paint', C['white'])
    for k in range(3): p.box(-1.0, 1.0, 0.25, 0.28, 0.62 + k * 0.12, 0.70 + k * 0.12, 'paint', C['white'])
    p.col(-1.0, 1.0, -0.3, 0.3, 0, 0.95)
    return p


def lamp_post():
    p = Part('SM_HTS_Stn_Lamp_Post_H4p5')
    p.box(-0.2, 0.2, -0.2, 0.2, 0, 0.25, 'conc', C['conc']); p.cyl(0, 0, 0.25, 4.5, 0.07, 8, 'metal', C['dgrey'], r1=0.04)
    p.box(-0.3, 0.3, -0.12, 0.12, 4.45, 4.55, 'metal', C['dgrey'])
    p.face([(0.2, -0.1, 4.445), (0.2, 0.1, 4.445), (-0.2, 0.1, 4.445), (-0.2, -0.1, 4.445)], 'white', None, uvs=[(0, 0)] * 4)
    p.col(-0.2, 0.2, -0.2, 0.2, 0, 4.5)
    return p


def bin_():
    p = Part('SM_HTS_Stn_Bin')
    p.cyl(0, 0, 0, 0.8, 0.28, 10, 'paint', C['blue'], cap_top=True); p.cyl(0, 0, 0.55, 0.62, 0.285, 10, 'paint', C['white'], cap_top=False)
    p.col(-0.3, 0.3, -0.3, 0.3, 0, 0.8)
    return p


def clock_post():
    p = Part('SM_HTS_Stn_Clock_Post')
    p.cyl(0, 0, 0, 3.0, 0.08, 8, 'metal', C['dgrey'])
    for sy in (1, -1): p.box(-0.5, 0.5, sy * 0.1 - (0.0 if sy > 0 else 0.0), sy * 0.1 + 0.02 * sy, 2.7, 3.7, 'paint', C['white'])
    p.box(-0.5, 0.5, -0.1, 0.1, 2.7, 3.7, 'paint', C['dgrey'])
    p.box(-0.03, 0.03, -0.12, -0.1, 3.2, 3.6, 'paint', C['black']); p.box(-0.03, 0.03, 0.1, 0.12, 3.2, 3.6, 'paint', C['black'])
    p.col(-0.5, 0.5, -0.1, 0.1, 0, 3.7)
    return p


def name_board():
    """Classic yellow station name board 3.0 x 0.9 m on two posts, face -y (toward the track). The lettering is added by the placer from the sign kit (Hindi word, English letters, 'height above sea level' line)."""
    p = Part('SM_HTS_Stn_NameBoard_L30')
    W, Hh, z0 = 3.0, 0.9, PLAT_TOP + 2.2
    p.box(-W / 2, W / 2, -0.03, 0.03, z0, z0 + Hh, 'paint', C['yellow'])
    p.box(-W / 2 + 0.04, W / 2 - 0.04, -0.034, -0.03, z0 + 0.03, z0 + Hh - 0.03, 'paint', C['black'])        # black border line under the lettering plane (inset ring)
    p.box(-W / 2 + 0.07, W / 2 - 0.07, -0.036, -0.033, z0 + 0.06, z0 + Hh - 0.06, 'paint', C['yellow'])
    for sx in (1, -1): p.box(sx * (W / 2 - 0.3) - 0.04, sx * (W / 2 - 0.3) + 0.04, -0.04, 0.04, PLAT_TOP, z0 + Hh + 0.05, 'metal', C['dgrey'])
    p.col(-W / 2, W / 2, -0.08, 0.08, PLAT_TOP, z0 + Hh)
    return p


def platform_no(n):
    p = Part('SM_HTS_Stn_PlatformNo_%d' % n)
    W, Hh, z0 = 1.0, 0.65, PLAT_TOP + 3.6
    p.box(-W / 2, W / 2, -0.03, 0.03, z0, z0 + Hh, 'paint', C['dblue'])
    p.box(-0.02, 0.02, -0.03, 0.03, z0 + Hh, z0 + Hh + 0.9, 'metal', C['dgrey'])
    H.add_text(p, str(n), (0.18, -0.036, z0 + 0.1), (1, 0), 0.38, 'ink', 'center')
    H.add_text(p, '', (-0.22, -0.036, z0 + 0.32), (1, 0), 0.10, 'ink', 'center', hindi='platform') if False else None
    H.add_text(p, 'PLATFORM', (-0.1, -0.036, z0 + 0.50), (1, 0), 0.07, 'ink', 'center')
    return p


def signal_post():
    p = Part('SM_HTS_Stn_Signal_Post')
    p.box(-0.3, 0.3, -0.3, 0.3, 0, 0.2, 'conc', C['conc']); p.cyl(0, 0, 0.2, 5.5, 0.08, 8, 'metal', C['dgrey'])
    p.box(-0.18, 0.18, -0.25, 0.25, 4.5, 5.7, 'metal', C['black'])
    for i, m in enumerate(('red', 'amber', 'green')):
        zc = 5.45 - i * 0.38
        p.face([(0.182, 0.12, zc - 0.12), (0.182, -0.12, zc - 0.12), (0.182, -0.12, zc + 0.12), (0.182, 0.12, zc + 0.12)], m, None, uvs=[(0, 0)] * 4)
    p.box(0.12, 0.38, -0.22, 0.22, 5.3 + 0.38, 5.34 + 0.38, 'metal', C['black'])
    p.col(-0.3, 0.3, -0.3, 0.3, 0, 5.7)
    return p


def fence():
    p = Part('SM_HTS_Stn_Fence_Seg3')
    for x in (0.0, 3.0): p.box(x - 0.04, x + 0.04, -0.04, 0.04, 0, 1.4, 'metal', C['dgrey'])
    for z in (0.3, 0.7, 1.35): p.box(0.0, 3.0, -0.02, 0.02, z - 0.025, z + 0.025, 'metal', C['dgrey'])
    for k in range(1, 8): p.box(k * 0.375 - 0.012, k * 0.375 + 0.012, -0.015, 0.015, 0.1, 1.35, 'metal', C['dgrey'])
    p.col(0, 3, -0.08, 0.08, 0, 1.4)
    return p


# ------------------------------------------------------------------------------------------------ track
def rail_profile(yc):
    """UIC60-like section (172 mm): returns the polygon [(y, z)] around the rail centre yc, foot at z = RAIL_HEAD - 0.172."""
    zb = RAIL_HEAD - 0.172
    return [(yc - 0.075, zb), (yc + 0.075, zb), (yc + 0.075, zb + 0.02), (yc + 0.009, zb + 0.05), (yc + 0.009, zb + 0.12), (yc + 0.036, zb + 0.135), (yc + 0.036, zb + 0.172), (yc - 0.036, zb + 0.172),
            (yc - 0.036, zb + 0.135), (yc - 0.009, zb + 0.12), (yc - 0.009, zb + 0.05), (yc - 0.075, zb + 0.02)]


def track_stub():
    p = Part('SM_HTS_Stn_Track_Stub_L6')
    L = 6.0
    p.loft([(-3, -2.45, -0.12), (-3, 2.45, -0.12), (3, 2.45, -0.12), (3, -2.45, -0.12)][::-1], [(-3, -1.8, 0.0), (-3, 1.8, 0.0), (3, 1.8, 0.0), (3, -1.8, 0.0)][::-1], 'rubber', C['conc_d'], cap_bot=False) if False else None
    # ballast bed: trapezoid section, 3.6 m on top, 0.35 m deep
    sec = [(-2.45, -0.35), (2.45, -0.35), (1.8, 0.0), (-1.8, 0.0)]
    n = len(sec)
    ring_a = [(-3, y, z) for y, z in sec]; ring_b = [(3, y, z) for y, z in sec]
    for k in range(n):
        k2 = (k + 1) % n
        p.face([ring_a[k], ring_b[k], ring_b[k2], ring_a[k2]][::-1] if False else [ring_b[k], ring_a[k], ring_a[k2], ring_b[k2]], 'rubber', C['conc_d'])
    p.face(list(reversed(ring_a)) if False else ring_a[::-1], 'rubber', C['conc_d']); p.face(ring_b, 'rubber', C['conc_d'])
    for k in range(10):
        x = -2.7 + k * 0.6
        p.box(x - 0.125, x + 0.125, -1.3, 1.3, -0.08, 0.03, 'conc', C['conc_d'], skip=('-z',))
    for yc in (-(GAUGE / 2 + 0.036), GAUGE / 2 + 0.036):
        prof = rail_profile(yc)
        ring0 = [(-3, y, z) for y, z in prof]; ring1 = [(3, y, z) for y, z in prof]
        m = len(prof)
        for k in range(m):
            k2 = (k + 1) % m
            p.face([ring0[k], ring1[k], ring1[k2], ring0[k2]] if False else [ring1[k], ring0[k], ring0[k2], ring1[k2]], 'metal', C['steel'])
        p.face(ring1, 'metal', C['steel']); p.face(ring0[::-1], 'metal', C['steel'])
    return p


def buffer_stop():
    p = Part('SM_HTS_Stn_Track_Buffer_Stop')               # the stop face at x = 0, the track runs toward -x
    p.loft([(0.0, -1.8, 0.0), (0.0, 1.8, 0.0), (1.4, 1.8, 0.0), (1.4, -1.8, 0.0)], [(0.0, -1.5, 0.9), (0.0, 1.5, 0.9), (1.2, 1.5, 0.9), (1.2, -1.5, 0.9)], 'conc', C['conc_d'], cap_bot=False)
    p.box(-0.05, 0.3, -1.4, 1.4, 0.8, 1.55, 'metal', C['red'])
    for sy in (-0.85, 0.85):
        p.cyl(0, sy, 1.1, 1.1, 0.0, 6, 'metal', C['dgrey']) if False else None
        # buffer head: horizontal cylinder along x (axis x) made as a loft of two rings
        ring0 = [(-0.35, sy + 0.2 * math.cos(2 * math.pi * k / 10), 1.1 + 0.2 * math.sin(2 * math.pi * k / 10)) for k in range(10)]
        ring1 = [(0.0, sy + 0.12 * math.cos(2 * math.pi * k / 10), 1.1 + 0.12 * math.sin(2 * math.pi * k / 10)) for k in range(10)]
        p.loft(ring0[::-1], ring1[::-1], 'metal', C['dgrey'], cap_top=True, cap_bot=True)
    p.box(-0.1, 0.1, -1.6, 1.6, 1.55, 1.7, 'paint', C['yellow'])
    p.col(-0.35, 1.4, -1.6, 1.6, 0.0, 1.7)
    return p


# ------------------------------------------------------------------------------------------------ level crossing (road across the track along y)
def crossing_panel():
    p = Part('SM_HTS_Stn_Crossing_Panel_L6')               # road slab across the rails: runs along y (6 m = the road width), 5 m along x, flush with the rail head
    p.box(-3, 3, -2.5, 2.5, -0.3, RAIL_HEAD - 0.03, 'conc', C['conc_d'], mats={'+z': ('conc', C['conc'])}, skip=('-z',))
    for yc in (-(GAUGE / 2 + 0.036), GAUGE / 2 + 0.036):
        p.box(-3.0, 3.0, yc - 0.036, yc + 0.036, RAIL_HEAD - 0.172, RAIL_HEAD, 'metal', C['steel']) if False else None
    for yc in (-(GAUGE / 2 + 0.036), GAUGE / 2 + 0.036):
        p.box(-3, 3, yc - 0.036, yc + 0.036, RAIL_HEAD - 0.03, RAIL_HEAD, 'metal', C['steel'])
    p.col(-3, 3, -2.5, 2.5, -0.3, RAIL_HEAD - 0.03)
    return p


def crossing_housing():
    p = Part('SM_HTS_Stn_Crossing_Housing')
    p.box(-0.2, 0.2, -0.2, 0.2, 0.0, 1.2, 'paint', C['white'], mats={'+z': ('metal', C['dgrey'])})       # the arm hinges at (0, 0, 1.0)
    p.cyl(0, 0, 1.2, 4.0, 0.05, 8, 'metal', C['dgrey'])
    p.box(-0.05, 0.05, -0.3, 0.3, 3.4, 3.9, 'metal', C['black'])
    for sy, m in ((0.15, 'red'), (-0.15, 'red')):
        p.face([(0.052, sy + 0.08, 3.5), (0.052, sy - 0.08, 3.5), (0.052, sy - 0.08, 3.7), (0.052, sy + 0.08, 3.7)], m, None, uvs=[(0, 0)] * 4)
    p.col(-0.2, 0.2, -0.2, 0.2, 0, 4.0)
    return p


def crossing_arm():
    p = Part('SM_HTS_Stn_Crossing_Arm_L4p5')               # pivot = hinge; closed along +y; open = rotate about x
    n = 9; seg = 4.5 / n
    for k in range(n): p.box(-0.04, 0.04, 0.05 + k * seg, 0.05 + (k + 1) * seg, -0.05, 0.05, 'paint', C['red'] if k % 2 == 0 else C['white'])
    p.box(-0.05, 0.05, -0.3, 0.05, -0.06, 0.06, 'metal', C['dgrey'])
    return p


def crossing_sign():
    p = Part('SM_HTS_Stn_Crossing_Cross_Sign')             # St Andrew's cross on a post, face -x
    p.cyl(0, 0, 0, 2.6, 0.04, 8, 'metal', C['dgrey'])
    for ang in (35, -35):
        r = math.radians(ang)
        bar(p, (-0.03, -0.6 * math.cos(r) * 0 - 0.55 * math.sin(r) * -1 * 0 - 0.7 * math.cos(r), 2.35 - 0.55 * math.sin(r) * (-1) * 0 - 0.7 * math.sin(r)), (-0.03, 0.7 * math.cos(r), 2.35 + 0.7 * math.sin(r)), 0.1, 'paint', C['red'], h=0.04)
    p.col(-0.05, 0.05, -0.05, 0.05, 0, 2.6)
    return p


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
