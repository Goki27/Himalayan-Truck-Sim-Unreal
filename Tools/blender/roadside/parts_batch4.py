"""Roadside kit batch 4 (env gap): Kumaoni stone-and-slate houses A / B / C / Ruin, one builder.
References (claude_temp/env_gap/refs, CC BY-SA 4.0, never in the project):
- wm_walls_that_remember.jpg (Aghar, Almora): coursed thin stones, slate roof on stone gables, small windows with dark timber lintels and frames.
- wm_traditional_kumaoni_house.jpg (Bageshwar): two storeys, limewash, slate roof, upper gallery.
- photos.md K3: carved likhai door frames, ochre / gerua lower bands, chhaj balconies.
Sizes are [design] (no measured drawing): risks in GAP_LIST.md. Front (doors, gallery) faces -Y = the road side.
HOUSE_INFO records openings and posts for the viewer-ray tests in check_env_gap_kit.py."""
import math, random
import hts_infra as H
import hts_detail as D
from hts_infra import Part

LAYOUT = dict(house_front='-Y (road side)', house_storey_m=2.4, house_wall_m=0.45)
GERUA, LIME = (0.55, 0.26, 0.12), (0.90, 0.89, 0.84)
DW, DW2 = (0.20, 0.12, 0.07), (0.27, 0.17, 0.09)              # weathered deodar / tun wood, dark (photos: frames and lintels read near black-brown)
HOUSE_INFO = {}


def wall_x(p, M, y0, y1, xa, xb, za, zb, openings, mat, tint, band=None):
    """A wall along X (thickness y0..y1) from xa to xb, za to zb, with openings [(oa, ob, oza, ozb, kind)]; kind 'shop' gets a half-open rolling shutter."""
    C = M.C; x = xa
    def seg(a, b):
        p.box(a, b, y0, y1, za, zb, mat, tint)
        if band and b - a > 1e-3: p.box(a, b, y0 - 0.004, y0, za, za + band[1], 'paint', band[0])
    for (oa, ob, oza, ozb, kind) in sorted(openings):
        seg(x, oa)
        if oza > za: p.box(oa, ob, y0, y1, za, oza, mat, tint)
        p.box(oa, ob, y0, y1, ozb, zb, mat, tint)
        if kind == 'shop':
            for k in range(int((ozb - oza) * 0.5 / 0.08)):
                z = ozb - 0.02 - k * 0.08; p.box(oa, ob, y1 - 0.06, y1 - 0.04, z - 0.07, z, 'metal', C['grey'])
            p.box(oa, ob, y1 - 0.08, y1 - 0.02, ozb - 0.02, ozb + 0.12, 'metal', C['dgrey'])
        x = ob
    seg(x, xb)


def door(p, oa, ob, za, zb, yf):
    """Plank door with battens set back in the opening; likhai frame of three stepped layers (each 0.07 wide, 0.02 more proud), carved lintel panel with rosettes."""
    p.box(oa, ob, yf + 0.10, yf + 0.14, za, zb, 'paint', DW)                              # planks
    for k in range(int((ob - oa) / 0.16)): x = oa + 0.16 * (k + 1); p.box(x - 0.006, x + 0.006, yf + 0.095, yf + 0.10, za, zb, 'paint', (0.12, 0.07, 0.04))   # plank joints
    for z in (za + 0.25, (za + zb) / 2, zb - 0.25): p.box(oa + 0.04, ob - 0.04, yf + 0.07, yf + 0.10, z - 0.05, z + 0.05, 'paint', DW2)   # battens
    for k in range(3):
        w0, w1, d = 0.07 * k, 0.07 * (k + 1), 0.02 * (k + 1)
        tint = DW if k % 2 == 0 else DW2
        p.box(oa - w1, oa - w0, yf - d, yf + 0.05, za, zb + w1, 'paint', tint); p.box(ob + w0, ob + w1, yf - d, yf + 0.05, za, zb + w1, 'paint', tint)
        p.box(oa - w0, ob + w0, yf - d, yf + 0.05, zb + w0, zb + w1, 'paint', tint)
    p.box(oa - 0.30, ob + 0.30, yf - 0.08, yf + 0.05, zb + 0.21, zb + 0.42, 'paint', DW)                   # carved lintel panel (toran board)
    n = max(3, int((ob - oa + 0.5) / 0.14))
    for k in range(n):
        x = oa - 0.22 + k * (ob - oa + 0.44) / (n - 1)
        p.box(x - 0.035, x + 0.035, yf - 0.10, yf - 0.08, zb + 0.28, zb + 0.35, 'paint', DW2)                 # rosettes
    p.box(oa - 0.36, ob + 0.36, yf - 0.12, yf + 0.05, zb + 0.42, zb + 0.47, 'paint', DW2)                  # cornice


def window(p, oa, ob, za, zb, yf, t):
    """Small window: dark two-layer frame, wooden bars, projecting timber lintel (photo: Aghar)."""
    for k in range(2):
        w0, w1, d = 0.05 * k, 0.05 * (k + 1), 0.02 * (k + 1)
        p.box(oa - w1, oa - w0, yf - d, yf + 0.05, za - w1, zb + w1, 'paint', DW); p.box(ob + w0, ob + w1, yf - d, yf + 0.05, za - w1, zb + w1, 'paint', DW)
        p.box(oa - w0, ob + w0, yf - d, yf + 0.05, za - w1, za - w0, 'paint', DW)
    x = oa + 0.08
    while x < ob - 0.04: p.box(x - 0.015, x + 0.015, yf + 0.12, yf + 0.15, za, zb, 'paint', DW); x += 0.10
    p.box(oa + 0.01, ob - 0.01, yf + 0.30, yf + 0.32, za, zb, 'paint', (0.05, 0.05, 0.05))                 # dark room behind
    p.box(oa - 0.25, ob + 0.25, yf - 0.06, yf + t, zb, zb + 0.13, 'paint', DW2)                            # timber lintel, proud


def house(M, name, hx, hy, floors, wash=False, shop=False, balcony=False, ruin=False, seed=1):
    C = M.C; p = Part(name); p.finish = dict(bevel=0.0, seg=1, subdiv=0.0, dirt=1.0)   # no bevel / edge cuts: the box assemblies folded into spikes on Nanite
    F, t, z0 = 2.4, 0.45, 0.2
    rng = random.Random(seed); info = dict(openings=[], posts=[], ruin=ruin); HOUSE_INFO[name] = info
    p.box(-hx - 0.2, hx + 0.2, -hy - 0.2, hy + 0.2, -0.3, z0, 'stone', C['stone_d'])       # plinth / aangan edge
    wall_mat, wall_tint = ('paint', LIME) if wash else ('stone', C['stone'])
    top = z0 + floors * F; yf = -hy
    for f in range(floors):
        za, zb = z0 + f * F, z0 + (f + 1) * F
        if ruin and f == floors - 1: zb = za + 1.2
        if f == 0:
            if shop: ops = [(-hx + 0.4, -0.25, za, za + 2.1, 'shop'), (0.25, hx - 0.4, za, za + 2.1, 'shop')]
            elif ruin: ops = [(-0.45, 0.45, za, za + 1.7, 'hole'), (1.2, 1.8, za + 0.9, za + 1.6, 'hole')]
            else: ops = [(-0.45, 0.45, za, za + 1.70, 'door'), (-hx + 0.8, -hx + 1.4, za + 0.9, za + 1.6, 'window'), (hx - 1.4, hx - 0.8, za + 0.9, za + 1.6, 'window')]
        else:
            ops = [(-0.45, 0.45, za, za + 1.85, 'door' if balcony else 'window'), (-hx + 1.0, -hx + 1.6, za + 0.8, za + 1.55, 'window'), (hx - 1.6, hx - 1.0, za + 0.8, za + 1.55, 'window')]
            if ruin: ops = [(o[0], o[1], o[2], min(o[3], zb - 0.15), 'hole') for o in ops]
        wall_x(p, M, yf, yf + t, -hx, hx, za, zb, ops, wall_mat, wall_tint, band=(GERUA, 0.9) if (wash and f == 0) else None)
        for (oa, ob, oza, ozb, kind) in ops:
            info['openings'].append((oa, ob, oza, ozb, kind, yf))
            if kind == 'door': door(p, oa, ob, oza, ozb, yf)
            elif kind == 'window': window(p, oa, ob, oza, ozb, yf, t)
            elif kind == 'hole': p.box(oa - 0.2, ob + 0.2, yf - 0.05, yf + t, ozb, ozb + 0.12, 'paint', DW2)   # surviving lintel
        p.box(-hx, hx, hy - t, hy, za, zb, wall_mat, wall_tint)
        for s in (-1, 1): p.box(min(s * hx, s * (hx - t)), max(s * hx, s * (hx - t)), -hy + t, hy - t, za, zb, wall_mat, wall_tint)
        if f < floors - 1:                                                                # floor beam ends showing in the wall
            for k in range(int(2 * hx / 0.6)): x = -hx + 0.3 + k * 0.6; p.box(x - 0.07, x + 0.07, yf - 0.06, yf, zb - 0.16, zb - 0.02, 'paint', DW2)
    if wash:
        p.box(-hx - 0.004, hx + 0.004, hy, hy + 0.004, z0, z0 + 0.9, 'paint', GERUA)
        for s in (-1, 1): p.box(min(s * hx, s * (hx + 0.004)), max(s * hx, s * (hx + 0.004)), -hy, hy, z0, z0 + 0.9, 'paint', GERUA)
    if balcony and floors > 1:                                                            # chhaj: cantilevered gallery on carved brackets, timber posts, carved board balustrade
        zf = z0 + F
        p.box(-hx + 0.25, hx - 0.25, yf - 0.95, yf - 0.001, zf - 0.07, zf + 0.03, 'paint', DW2)
        xs = [-hx + 0.4 + k * (2 * hx - 0.8) / 4 for k in range(5)]; py = yf - 0.80
        for x in xs:
            p.box(x - 0.075, x + 0.075, py - 0.075, py + 0.075, zf + 0.03, top - 0.27, 'paint', DW)                     # post 0.15 x 0.15
            p.box(x - 0.12, x + 0.12, py - 0.12, py + 0.12, top - 0.40, top - 0.27, 'paint', DW2)                      # capital
            p.loft([(x - 0.06, yf - 0.002, zf - 0.55), (x + 0.06, yf - 0.002, zf - 0.55), (x + 0.06, yf - 0.002, zf - 0.07), (x - 0.06, yf - 0.002, zf - 0.07)],
                   [(x - 0.06, yf - 0.85, zf - 0.08), (x + 0.06, yf - 0.85, zf - 0.08), (x + 0.06, yf - 0.85, zf - 0.071), (x - 0.06, yf - 0.85, zf - 0.071)], 'paint', DW)   # bracket
            info['posts'].append((x, py, zf + 0.03, top - 0.40))
        p.box(-hx + 0.25, hx - 0.25, yf - 0.92, yf - 0.68, top - 0.27, top - 0.05, 'paint', DW)                       # eave beam
        for a, b in zip(xs, xs[1:]):
            p.box(a + 0.075, b - 0.075, yf - 0.86, yf - 0.81, zf + 0.03, zf + 0.78, 'paint', DW2)                      # board panel
            for z in (zf + 0.22, zf + 0.56): p.box(a + 0.15, b - 0.15, yf - 0.875, yf - 0.86, z - 0.04, z + 0.04, 'paint', DW)   # carved relief strips
            p.box(a + 0.075, b - 0.075, yf - 0.89, yf - 0.78, zf + 0.78, zf + 0.86, 'paint', DW)                       # top rail
    pitch = math.radians(28)
    if ruin:                                                                              # half the roof left on the back, carried by the surviving left gable (photo: Aghar)
        tr = top - F + 1.2; rr = tr + hy * math.tan(math.radians(22))
        lo = [(-hx - 0.2, hy + 0.4, tr - 0.06), (0.3, hy + 0.4, tr - 0.36), (0.3, hy + 0.4, tr - 0.30), (-hx - 0.2, hy + 0.4, tr)]
        hi = [(-hx - 0.2, 0.0, rr - 0.06), (0.3, 0.0, rr - 0.66), (0.3, 0.0, rr - 0.60), (-hx - 0.2, 0.0, rr)]
        p.loft(lo, hi, 'roof', C['roof_grey'])
        p.face([(-hx, -hy, tr), (-hx, hy, tr), (-hx, 0.0, rr + 0.1)][::-1], 'stone', C['stone'])                     # surviving gable (outer face)
        p.face([(-hx + t, hy, tr), (-hx + t, -hy, tr), (-hx + t, 0.0, rr + 0.1)][::-1], 'stone', C['stone'])
        for k in range(6):
            x = -hx + 0.5 + k * (2 * hx - 1.0) / 5; h = 0.2 + 0.6 * rng.random()
            p.box(x - 0.35, x + 0.35, hy - t, hy, tr, tr + h * (0.4 if x > 0 else 1.0), 'stone', C['stone'])
        for k in range(14):
            x = -hx + 0.6 + (2 * hx - 1.2) * rng.random(); y = -hy + 0.6 + (2 * hy - 1.2) * rng.random(); s = 0.15 + 0.2 * rng.random()
            p.obox((x, y, z0 + s * 0.6), (s, s * 0.8, s * 0.6), ax=(math.cos(k), math.sin(k), 0), ay=(-math.sin(k), math.cos(k), 0), mat='stone', tint=C['stone_d'])
        p.col(-hx, hx, -hy, hy, 0, tr)
    else:
        yfront = -hy - (1.15 if balcony else 0.45); ridge = top + (hy + 0.45) * math.tan(pitch)
        for (ye, sgn) in ((yfront, -1), (hy + 0.45, 1)):
            lo = [(-hx - 0.5, ye, top - 0.06), (hx + 0.5, ye, top - 0.06), (hx + 0.5, ye, top), (-hx - 0.5, ye, top)]
            hi = [(-hx - 0.5, 0.0, ridge), (hx + 0.5, 0.0, ridge), (hx + 0.5, 0.0, ridge + 0.06), (-hx - 0.5, 0.0, ridge + 0.06)]
            p.loft(lo if sgn > 0 else lo[::-1], hi if sgn > 0 else hi[::-1], 'roof', C['roof_grey'])
        p.box(-hx - 0.5, hx + 0.5, -0.08, 0.08, ridge, ridge + 0.10, 'stone', C['stone_d'])
        for s in (-1, 1): p.face([(s * hx, -hy, top), (s * hx, hy, top), (s * hx, 0.0, ridge - 0.1)][::(-1 if s < 0 else 1)], wall_mat, wall_tint)
        p.box(-hx, hx, -hy + t, hy - t, top - 0.01, top, 'stone', C['stone_d'], skip=('-z',))
        p.col(-hx, hx, -hy, hy, 0, top)
    p.col(-hx - 0.2, hx + 0.2, -hy - 0.2, hy + 0.2, -0.3, z0)
    return p


def add_all(A, M):
    A(house(M, 'SM_HTS_Rd_KumaoniHouse_A', 4.0, 2.5, 2, balcony=True, seed=1), 'building', 'stone house, two storeys, chhaj gallery, likhai doors')
    A(house(M, 'SM_HTS_Rd_KumaoniHouse_B', 3.0, 2.25, 1, wash=True, seed=2), 'building', 'limewashed single storey with gerua band, slate roof')
    A(house(M, 'SM_HTS_Rd_KumaoniHouse_C', 3.5, 3.0, 2, wash=True, shop=True, balcony=True, seed=3), 'building', 'bazaar house: two shutter shops below, gallery above')
    A(house(M, 'SM_HTS_Rd_KumaoniHouse_Ruin', 2.5, 2.0, 2, ruin=True, seed=4), 'building', 'abandoned stone house, upper walls and half the roof gone, left gable stands')
