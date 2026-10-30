"""Roadside kit batch 4 (env gap): Kumaoni stone-and-slate houses, variants B / C / Ruin.
Photo notes (claude_temp/env_gap/research/photos.md K3, K19): dry-stone or mud-mortar walls, often limewashed with an ochre / red-earth (gerua) lower band,
grey slate (pathal) roofs, carved wooden door and window frames (likhai), first-floor balconies; many old houses stand half-ruined beside new concrete ones.
All sizes are [design] (photos, no measured drawing): listed as risks in GAP_LIST.md. Front (doors, balcony) faces -Y = the road side, as every roadside piece."""
import math, random
import hts_infra as H
import hts_detail as D
from hts_infra import Part

LAYOUT = dict(house_front='-Y (road side)', house_storey_m=2.4, house_wall_m=0.45)
GERUA, OCHRE, RED_TRIM, LIME = (0.55, 0.26, 0.12), (0.70, 0.45, 0.16), (0.55, 0.12, 0.08), (0.90, 0.89, 0.84)


def wall_x(p, M, y0, y1, xa, xb, za, zb, openings, mat, tint, frame=True, band=None):
    """A wall along X between y0 and y1 (thickness) from xa to xb, za to zb, with openings [(oa, ob, oza, ozb, kind)] (kind: 'door', 'window', 'shop', 'hole')."""
    C = M.C; x = xa
    def seg(a, b):                                                                       # a solid piece of wall, with the gerua band on its outer face
        p.box(a, b, y0, y1, za, zb, mat, tint)
        if band and b - a > 1e-3: p.box(a, b, y0 - 0.004, y0, za, za + band[1], 'paint', band[0])
    for (oa, ob, oza, ozb, kind) in sorted(openings):
        seg(x, oa)
        if oza > za: p.box(oa, ob, y0, y1, za, oza, mat, tint)
        p.box(oa, ob, y0, y1, ozb, zb, mat, tint)
        if kind == 'shop':                                                              # rolling shutter, half open
            for k in range(int((ozb - oza) * 0.5 / 0.08)):
                z = ozb - 0.02 - k * 0.08; p.box(oa, ob, y1 - 0.06, y1 - 0.04, z - 0.07, z, 'metal', C['grey'])
            p.box(oa, ob, y1 - 0.08, y1 - 0.02, ozb - 0.02, ozb + 0.12, 'metal', C['dgrey'])   # shutter box
            p.box(oa, ob, y1 - 0.30, y1 - 0.05, oza, oza + 0.02, 'conc', C['conc'])
        elif kind in ('door', 'window'):
            p.box(oa, ob, y1 - 0.08, y1 - 0.05, oza, ozb, 'paint', C['wood'])           # leaf / shutter, set back
            if frame:
                for (fa, fb) in ((oa - 0.12, oa), (ob, ob + 0.12)): p.box(fa, fb, y0 - 0.03, y0 + 0.05, oza, ozb + 0.12, 'paint', OCHRE)   # carved likhai frame
                p.box(oa - 0.12, ob + 0.12, y0 - 0.03, y0 + 0.05, ozb, ozb + 0.14, 'paint', RED_TRIM)
                if kind == 'door': p.box(oa - 0.05, ob + 0.05, y0 - 0.05, y0 + 0.05, ozb + 0.14, ozb + 0.30, 'paint', C['wood'])   # carved lintel panel
        x = ob
    seg(x, xb)


def gable_roof(p, M, xa, xb, y_front, y_back, z_eave, ridge, tint):
    for (ye, sgn) in ((y_front, -1), (y_back, 1)):
        lo = [(xa, ye, z_eave - 0.06), (xb, ye, z_eave - 0.06), (xb, ye, z_eave), (xa, ye, z_eave)]
        hi = [(xa, 0.0, ridge), (xb, 0.0, ridge), (xb, 0.0, ridge + 0.06), (xa, 0.0, ridge + 0.06)]
        p.loft(lo if sgn > 0 else lo[::-1], hi if sgn > 0 else hi[::-1], 'roof', tint)
    p.box(xa, xb, -0.08, 0.08, ridge, ridge + 0.10, 'stone', M.C['stone_d'])            # ridge stones


def house(M, name, hx, hy, floors, wash=False, shop=False, balcony=False, ruin=False, seed=1):
    C = M.C; p = Part(name); p.finish = dict(bevel=0.0, seg=1, subdiv=0.0, dirt=1.0)   # no bevel / edge cuts on these box assemblies: they folded into spikes on Nanite
    F, t, z0 = 2.4, 0.45, 0.2
    rng = random.Random(seed)
    p.box(-hx - 0.2, hx + 0.2, -hy - 0.2, hy + 0.2, -0.3, z0, 'stone', C['stone_d'])    # plinth / terrace
    wall_mat, wall_tint = ('paint', LIME) if wash else ('stone', C['stone'])
    top = z0 + floors * F
    for f in range(floors):
        za, zb = z0 + f * F, z0 + (f + 1) * F
        if ruin and f == floors - 1: zb = za + 1.2                                       # upper walls half fallen (see broken tops below)
        if f == 0:
            if shop: ops = [(-hx + 0.4, -0.25, za, za + 2.1, 'shop'), (0.25, hx - 0.4, za, za + 2.1, 'shop')]
            elif ruin: ops = [(-0.45, 0.45, za, za + 1.7, 'hole'), (1.2, 1.8, za + 0.9, za + 1.6, 'hole')]
            else: ops = [(-0.45, 0.45, za, za + 1.75, 'door'), (-hx + 0.8, -hx + 1.5, za + 0.9, za + 1.6, 'window'), (hx - 1.5, hx - 0.8, za + 0.9, za + 1.6, 'window')]
        else:
            ops = [(-0.45, 0.45, za, za + 1.9, 'door' if balcony else 'window')] + [(s * (hx - 1.6), s * (hx - 1.6) + 0.7, za + 0.8, za + 1.6, 'window') for s in (-1, 1)]
            ops = [(min(a, b), max(a, b), c, d, k) for a, b, c, d, k in ops]
            if ruin: ops = [(o[0], o[1], o[2], min(o[3], zb - 0.1), 'hole') for o in ops]
        wall_x(p, M, -hy, -hy + t, -hx, hx, za, zb, ops, wall_mat, wall_tint, frame=not ruin, band=(GERUA, 0.9) if (wash and f == 0) else None)
        p.box(-hx, hx, hy - t, hy, za, zb, wall_mat, wall_tint)                           # back
        for s in (-1, 1): p.box(min(s * hx, s * (hx - t)), max(s * hx, s * (hx - t)), -hy + t, hy - t, za, zb, wall_mat, wall_tint)
        if f < floors - 1: p.box(-hx - 0.02, hx + 0.02, -hy - 0.02, hy + 0.02, zb - 0.1, zb, 'conc', LIME if not wash else C['wood'], skip=('+z', '-z'))   # floor band / beam ends
    if wash:                                                                              # gerua lower band, 0.9 m, on the back and sides (the front gets it per wall piece, clear of the openings)
        p.box(-hx - 0.004, hx + 0.004, hy, hy + 0.004, z0, z0 + 0.9, 'paint', GERUA)
        for s in (-1, 1): p.box(min(s * hx, s * (hx + 0.004)), max(s * hx, s * (hx + 0.004)), -hy, hy, z0, z0 + 0.9, 'paint', GERUA)
    if ruin:
        for k in range(6):                                                                # broken wall tops and rubble
            x = -hx + 0.5 + k * (2 * hx - 1.0) / 5; h = 0.2 + 0.6 * rng.random()
            p.box(x - 0.35, x + 0.35, hy - t, hy, top - F + 1.2, top - F + 1.2 + h, 'stone', C['stone'])
        for k in range(14):
            x = -hx + 0.6 + (2 * hx - 1.2) * rng.random(); y = -hy + 0.6 + (2 * hy - 1.2) * rng.random(); s = 0.15 + 0.2 * rng.random()
            p.obox((x, y, z0 + s * 0.6), (s, s * 0.8, s * 0.6), ax=(math.cos(k), math.sin(k), 0), ay=(-math.sin(k), math.cos(k), 0), mat='stone', tint=C['stone_d'])
    if balcony and floors > 1:
        zf = z0 + F
        p.box(-hx + 0.3, hx - 0.3, -hy - 0.9, -hy, zf - 0.05, zf + 0.05, 'paint', C['wood'])
        for k in range(5): x = -hx + 0.5 + k * (2 * hx - 1.0) / 4; p.box(x - 0.08, x + 0.08, -hy - 0.9, -hy, zf - 0.35, zf - 0.05, 'paint', C['wood'])
        p.box(-hx + 0.3, hx - 0.3, -hy - 0.92, -hy - 0.86, zf + 0.85, zf + 0.92, 'paint', OCHRE)
        nb = int((2 * hx - 0.6) / 0.15)
        for k in range(nb + 1): x = -hx + 0.3 + k * (2 * hx - 0.6) / nb; p.box(x - 0.022, x + 0.022, -hy - 0.90, -hy - 0.87, zf + 0.05, zf + 0.85, 'paint', C['wood'])
        for k in range(5): x = -hx + 0.35 + k * (2 * hx - 0.7) / 4; p.box(x - 0.06, x + 0.06, -hy - 0.90, -hy - 0.78, zf + 0.05, top, 'paint', C['wood'])
    ridge = top + (hy + 0.6) * math.tan(math.radians(30))
    if ruin:                                                                              # one roof plane left on the left half, sagging onto the broken walls (it floated 2 m above them)
        tr = top - F + 1.2; rr = tr + (hy + 0.6) * math.tan(math.radians(30))
        lo = [(-hx - 0.2, hy + 0.6, tr - 0.06), (-0.2, hy + 0.6, tr - 0.06), (-0.2, hy + 0.6, tr), (-hx - 0.2, hy + 0.6, tr)]
        hi = [(-hx - 0.2, 0.0, rr - 0.3), (-0.2, 0.0, rr - 0.6), (-0.2, 0.0, rr - 0.54), (-hx - 0.2, 0.0, rr - 0.24)]
        p.loft(lo, hi, 'roof', C['roof_grey'])
        p.col(-hx, hx, -hy, hy, 0, top - F + 1.2)
    else:
        gable_roof(p, M, -hx - 0.5, hx + 0.5, -hy - (1.2 if balcony else 0.6), hy + 0.6, top, ridge, C['roof_grey'])
        for s in (-1, 1): p.face([(s * hx, -hy, top), (s * hx, hy, top), (s * hx, 0.0, ridge - 0.1)][::(-1 if s < 0 else 1)], wall_mat, wall_tint)
        p.box(-hx, hx, -hy + t, hy - t, top - 0.01, top, 'stone', C['stone_d'], skip=('-z',))
        p.col(-hx, hx, -hy, hy, 0, top)
    p.col(-hx - 0.2, hx + 0.2, -hy - 0.2, hy + 0.2, -0.3, z0)
    return p


def add_all(A, M):
    A(house(M, 'SM_HTS_Rd_KumaoniHouse_B', 3.0, 2.25, 1, wash=True, seed=2), 'building', 'limewashed single storey with gerua band, slate roof')
    A(house(M, 'SM_HTS_Rd_KumaoniHouse_C', 3.5, 3.0, 2, wash=True, shop=True, balcony=True, seed=3), 'building', 'bazaar house: two shutter shops below, balcony above')
    A(house(M, 'SM_HTS_Rd_KumaoniHouse_Ruin', 2.5, 2.0, 2, ruin=True, seed=4), 'building', 'abandoned stone house, upper walls and half the roof gone')
