"""Roadside kit batch 2 (env gap): utilities, shrines, traffic calming, drainage extras, roadside shops, shelters, boards.
Called by make_env_gap_kit.build_all (add_all(A, M) with M = that module: its helpers and colours). Same conventions:
travel +X, left of the driver +Y, Z up, origin on the ground; the road lies on the -Y side of roadside pieces (their front faces -Y), signs / boards face -X.
Every size is tagged: [read Sx] = standards.md source read, [snippet] = search snippet, [mem] = memory, [design] = our value (listed as a risk in GAP_LIST.md)."""
import math, random
import hts_infra as H
import hts_detail as D
from hts_infra import Part

LAYOUT = dict(
    lt_pole_span_m=[35.0, 45.0],              # [design] LT spans in villages; 11 kV ~60 m (S25 snippet)
    pole_band_top_m=1.25,                      # IRC:35 cl.14.3.2 [read S3]
    hump_marking='alternate 0.5 m black / white bands across the hump (IRC:35 11.1.2 checks simplified) [design]',
    hump_before_village_m=None,                # placement: villages / schools only (IRC:99), positions from road-real-scale
)
SOCKETS = {}                                    # pole name -> wire attach points (x, y, z) in the pole frame; read by a wire placer


def _w(z, z0, z1, a, b): return a + (b - a) * (z - z0) / (z1 - z0)


def tapered_post(p, z0, z1, bx, by, tx, ty, segs, x=0.0):
    """Tapered rectangular PSC pole from z0 (size bx x by) to z1 (tx x ty), drawn in vertical pieces [(za, zb, mat, tint)]."""
    for za, zb, mat, tint in segs:
        ra = (_w(za, z0, z1, bx, tx) / 2, _w(za, z0, z1, by, ty) / 2); rb = (_w(zb, z0, z1, bx, tx) / 2, _w(zb, z0, z1, by, ty) / 2)
        lo = [(x - ra[0], -ra[1], za), (x + ra[0], -ra[1], za), (x + ra[0], ra[1], za), (x - ra[0], ra[1], za)]
        hi = [(x - rb[0], -rb[1], zb), (x + rb[0], -rb[1], zb), (x + rb[0], rb[1], zb), (x - rb[0], rb[1], zb)]
        p.loft(lo, hi, mat, tint, cap_top=(zb >= z1 - 1e-6), cap_bot=(za <= z0 + 1e-6))


def pole_segments(M, z0, z1, band_top=1.25, band=0.25):
    """Buried part plain concrete, black / white bands from the ground to 1.25 m (IRC:35 14.3.2), concrete above."""
    C = M.C; s = [(z0, 0.0, 'conc', C['conc_d'])]; z = 0.0; k = 0
    while z < band_top - 1e-6:
        s.append((z, min(band_top, z + band), 'paint', C['black'] if k % 2 == 0 else C['white'])); z += band; k += 1
    s.append((band_top, z1, 'conc', C['conc']))
    return s


def shackle(p, M, y, z):
    """LT shackle insulator on a D-iron clamp (porcelain ~75 x 90 mm [mem])."""
    C = M.C
    p.box(-0.04, 0.04, y - 0.005, y + 0.10, z - 0.06, z - 0.05, 'metal', C['galv']); p.box(-0.04, 0.04, y - 0.005, y + 0.10, z + 0.05, z + 0.06, 'metal', C['galv'])
    p.box(-0.04, 0.04, y + 0.09, y + 0.10, z - 0.06, z + 0.06, 'metal', C['galv'])
    p.cyl(0, y + 0.05, z - 0.045, z + 0.045, 0.037, 12, 'paint', C['white'])


def pin_insulator(p, M, x, y, z):
    """11 kV pin insulator ~150 mm tall on a steel pin (sheds as stacked discs) [mem]."""
    C = M.C
    p.cyl(x, y, z, z + 0.10, 0.012, 8, 'metal', C['galv'])
    for k, (r, zz) in enumerate(((0.065, 0.10), (0.055, 0.16), (0.045, 0.21))):
        p.cyl(x, y, z + zz, z + zz + 0.035, r, 14, 'paint', C['whitewash'], r1=r * 0.75)
    p.cyl(x, y, z + 0.245, z + 0.27, 0.025, 10, 'paint', C['whitewash'])


def pole_psc8_lt(M):
    C = M.C; p = Part('SM_HTS_Rd_Pole_PSC8_LT'); p.finish = dict(bevel=0.006, seg=1, subdiv=0.8, dirt=0.7)
    tapered_post(p, -1.5, 6.5, 0.15, 0.25, 0.10, 0.13, pole_segments(M, -1.5, 6.5))       # PSC 8 m [snippet S25]; section [design]
    zs = [6.30, 5.95, 5.60, 5.25]                                                            # LT 3-phase + neutral, vertical [design]
    for z in zs: shackle(p, M, 0.07, z)
    p.tube((0.06, 0, 0.0), (0.06, 0, 6.4), 0.004, 6, 'metal', C['galv'], cap_a=False)       # earth wire down the pole
    SOCKETS[p.name] = [(0.0, 0.12, z) for z in zs]
    p.col(-0.075, 0.075, -0.125, 0.125, 0, 6.5)
    return p


def vcrossarm(p, M, z, half=0.6):
    C = M.C
    D.channel(p, (0, -half, z), (0, half, z), depth=0.10, fw=0.05, tw=0.005, tf=0.007, mat='metal', tint=C['galv'], up=(0, 0, 1))
    for sy in (-1, 1): p.tube((0.0, sy * 0.45, z - 0.03), (0.0, 0.0, z - 0.55), 0.012, 6, 'metal', C['galv'])          # arm braces


def pole_psc9_11kv(M):
    C = M.C; p = Part('SM_HTS_Rd_Pole_PSC9_11kV'); p.finish = dict(bevel=0.006, seg=1, subdiv=0.8, dirt=0.7)
    tapered_post(p, -1.5, 7.5, 0.16, 0.28, 0.12, 0.14, pole_segments(M, -1.5, 7.5))       # PSC 9 m [snippet S25]; section [design]
    vcrossarm(p, M, 7.1)
    for y in (-0.55, 0.55): pin_insulator(p, M, 0, y, 7.15)
    pin_insulator(p, M, 0, 0, 7.5 - 0.02)                                                    # top pin on the pole head
    SOCKETS[p.name] = [(0, -0.55, 7.38), (0, 0.55, 7.38), (0, 0, 7.73)]
    p.col(-0.08, 0.08, -0.6, 0.6, 0, 7.5)
    return p


def rail_profile():
    """Flat-bottom rail ~90 lb: 143 high, foot 137, head 70 [mem]; (u across, v along the web)."""
    pts = [(-0.0685, 0.0), (0.0685, 0.0), (0.0685, 0.012), (0.009, 0.03), (0.009, 0.10), (0.035, 0.105), (0.035, 0.143), (-0.035, 0.143), (-0.035, 0.105), (-0.009, 0.10), (-0.009, 0.03), (-0.0685, 0.012)]
    return [(u, v - 0.0715) for u, v in pts]


def pole_rail9(M):
    C = M.C; p = Part('SM_HTS_Rd_Pole_Rail9'); p.finish = dict(bevel=0.0, seg=1, subdiv=0.8, dirt=0.9)
    prof = rail_profile()
    p.sweep(prof, (0, 0, -1.5), (0, 0, 0.0), up=(1, 0, 0), mat='metal', tint=C['dgrey'])
    z = 0.0; k = 0
    while z < 1.25 - 1e-6:
        p.sweep(prof, (0, 0, z), (0, 0, z + 0.25), up=(1, 0, 0), mat='paint', tint=C['black'] if k % 2 == 0 else C['white']); z += 0.25; k += 1
    p.sweep(prof, (0, 0, 1.25), (0, 0, 7.5), up=(1, 0, 0), mat='metal', tint=C['dgrey'])
    p.box(-0.12, 0.12, -0.12, 0.12, -0.3, 0.0, 'conc', C['conc'], skip=('+z',))             # muffed in concrete
    zs = [7.30, 6.95, 6.60, 6.25]
    for z in zs: shackle(p, M, 0.08, z)
    SOCKETS[p.name] = [(0.0, 0.13, z) for z in zs]
    p.col(-0.07, 0.07, -0.07, 0.07, 0, 7.5)
    return p


def transformer_dp(M):
    """Double-pole substation [mem / design]: two 9 m PSC poles 3.0 m apart along X, channel platform at 4.0 m, 63-100 kVA tank, HT bushings,
    conservator, radiator fins, AB switch and drop-out fuses on the top arm, LT box on a pole at 1.5 m."""
    C = M.C; p = Part('SM_HTS_Rd_Transformer_DP'); p.finish = dict(bevel=0.006, seg=1, subdiv=0.8, dirt=0.8)
    for x in (-1.5, 1.5): tapered_post(p, -1.5, 7.5, 0.16, 0.28, 0.12, 0.14, pole_segments(M, -1.5, 7.5), x)
    for sy in (-1, 1):                                                                       # platform channels
        D.channel(p, (-1.65, sy * 0.40, 4.0), (1.65, sy * 0.40, 4.0), depth=0.10, fw=0.05, tw=0.005, tf=0.007, mat='metal', tint=C['galv'])
    for x in (-0.45, 0.45): D.channel(p, (x, -0.45, 4.06), (x, 0.45, 4.06), depth=0.075, fw=0.04, tw=0.005, tf=0.006, mat='metal', tint=C['galv'])
    p.box(-0.55, 0.55, -0.35, 0.35, 4.11, 5.15, 'paint', C['dgreen'])                       # tank
    for k in range(7):
        x = -0.45 + k * 0.15
        p.box(x - 0.02, x + 0.02, 0.35, 0.47, 4.25, 4.95, 'paint', C['dgreen']); p.box(x - 0.02, x + 0.02, -0.47, -0.35, 4.25, 4.95, 'paint', C['dgreen'])   # radiator fins
    p.box(-0.58, 0.58, -0.38, 0.38, 5.15, 5.20, 'paint', C['dgreen'])                       # lid
    p.tube((-0.45, 0.0, 5.42), (0.45, 0.0, 5.42), 0.11, 14, 'paint', C['dgreen'])           # conservator
    p.box(-0.04, 0.04, -0.04, 0.04, 5.20, 5.32, 'paint', C['dgreen'])
    for x in (-0.3, 0.0, 0.3):
        pin_insulator(p, M, x, -0.2, 5.20)                                                   # HT bushings (insulator stack)
    for x in (-0.3, -0.1, 0.1, 0.3): p.tube((x, 0.35, 4.8), (x, 0.47, 4.8), 0.02, 10, 'paint', C['whitewash'])          # LT bushings
    D.channel(p, (-1.9, 0.0, 7.0), (1.9, 0.0, 7.0), depth=0.10, fw=0.05, tw=0.005, tf=0.007, mat='metal', tint=C['galv'])      # top arm: AB switch
    for x in (-0.6, 0.0, 0.6):
        pin_insulator(p, M, x - 0.15, 0, 7.05); pin_insulator(p, M, x + 0.15, 0, 7.05)
        p.box(x - 0.17, x + 0.17, -0.01, 0.01, 7.31, 7.33, 'metal', C['steel'])            # switch blade
    D.channel(p, (-1.9, 0.0, 6.2), (1.9, 0.0, 6.2), depth=0.10, fw=0.05, tw=0.005, tf=0.007, mat='metal', tint=C['galv'])      # fuse arm
    for x in (-0.6, 0.0, 0.6):
        p.tube((x, 0.05, 6.25), (x, 0.05, 6.65), 0.02, 8, 'paint', C['whitewash']); p.tube((x, 0.05, 6.65), (x, 0.0, 5.42), 0.004, 5, 'metal', C['dgrey'])
    p.box(1.5 - 0.30, 1.5 + 0.30, 0.15, 0.45, 1.2, 2.0, 'paint', C['grey'])                 # LT distribution box
    p.tube((1.5, 0.3, 2.0), (1.5, 0.25, 4.6), 0.02, 8, 'rubber', C['black'])                 # LT cable up to the tank
    SOCKETS[p.name] = [(x, 0.0, 7.38) for x in (-0.75, 0.0, 0.75)]
    p.col(-1.65, 1.65, -0.48, 0.48, 3.95, 5.6); p.col(-1.58, -1.42, -0.14, 0.14, 0, 7.5); p.col(1.42, 1.58, -0.14, 0.14, 0, 7.5)
    return p


def pole_stay(M):
    """Stay (guy) set at an angle or end pole [design]: wire from 6.0 m on the pole to an anchor 2.5 m out, stay insulator, turnbuckle, buried anchor rod."""
    C = M.C; p = Part('SM_HTS_Rd_Pole_Stay'); p.finish = None
    a = (0.0, 0.10, 6.0); g = (0.0, 2.5, 0.0)
    mid = tuple(a[i] + (g[i] - a[i]) * 0.55 for i in range(3)); mid2 = tuple(a[i] + (g[i] - a[i]) * 0.60 for i in range(3))
    p.tube(a, mid, 0.004, 6, 'metal', C['galv']); p.tube(mid2, (0.0, 2.35, 0.25), 0.004, 6, 'metal', C['galv'])
    p.tube(mid, mid2, 0.03, 10, 'paint', C['whitewash'])                                     # stay insulator
    p.tube((0.0, 2.35, 0.25), (0.0, 2.6, -0.6), 0.012, 8, 'metal', C['dgrey'])               # anchor rod
    p.box(-0.25, 0.25, 2.45, 2.85, -1.2, -0.6, 'conc', C['conc'])
    return p


def wire_span(M, span=40.0, sag=0.8):
    """Four LT conductors (ACSR ~9 mm [mem]) between two PSC8_LT poles: parabolic sag [design 0.8 m at 40 m]. A placer scales x by span / 40."""
    C = M.C; p = Part('SM_HTS_Rd_Wire_LT_Span40'); p.finish = None
    for (x0, y, z) in SOCKETS.get('SM_HTS_Rd_Pole_PSC8_LT', [(0, 0.12, 6.3), (0, 0.12, 5.95), (0, 0.12, 5.6), (0, 0.12, 5.25)]):
        n = 24
        pts = [(span * k / n, y, z - 4 * sag * (k / n) * (1 - k / n)) for k in range(n + 1)]
        for a, b in zip(pts, pts[1:]): p.tube(a, b, 0.0045, 5, 'metal', C['dgrey'], cap_a=False, cap_b=False)
    return p


# ------------------------------------------------------------------------------------------------ shrines [design: photos]
def shrine_small(M):
    """Whitewashed masonry roadside shrine: plinth, cella with an open niche toward the road (-Y), pyramidal shikhara with a kalash, red band, idol with vermilion, bell."""
    C = M.C; p = Part('SM_HTS_Rd_Shrine_Small'); p.finish = dict(bevel=0.01, seg=1, subdiv=0.4, dirt=0.8)
    p.box(-0.65, 0.65, -0.60, 0.60, -0.2, 0.35, 'stone', C['stone'])
    p.box(-0.35, 0.35, -0.80, -0.60, -0.2, 0.18, 'stone', C['stone'])                         # step
    w, z0, z1 = 0.45, 0.35, 1.35
    p.box(-w, w, w - 0.12, w, z0, z1, 'paint', C['whitewash'])                                # back wall
    for sx in (-1, 1): p.box(sx * w - (0.12 if sx > 0 else 0), sx * w + (0 if sx > 0 else 0.12), -w, w - 0.12, z0, z1, 'paint', C['whitewash'])
    p.box(-w + 0.12, w - 0.12, -w, -w + 0.12, z0 + 0.72, z1, 'paint', C['whitewash'])          # lintel over the niche (opening 0.66 wide, 0.72 high)
    p.box(-w + 0.12, w - 0.12, -w + 0.12, w - 0.12, z0, z0 + 0.02, 'paint', C['red'])          # floor cloth
    p.box(-w - 0.01, w + 0.01, -w - 0.01, w + 0.01, z1 - 0.10, z1, 'paint', C['red'], skip=('-z', '+z'))      # red band
    p.cyl(0, 0.1, z0 + 0.02, z0 + 0.32, 0.08, 12, 'paint', C['dgrey'], r1=0.06)               # stone idol
    p.cyl(0, 0.1 - 0.001, z0 + 0.12, z0 + 0.30, 0.0805, 12, 'paint', C['orange'], cap_top=False, r1=0.0605)   # vermilion
    hw = w + 0.06
    p.box(-hw, hw, -hw, hw, z1, z1 + 0.06, 'paint', C['whitewash'])
    p.loft([(-hw + 0.04, -hw + 0.04, z1 + 0.06), (hw - 0.04, -hw + 0.04, z1 + 0.06), (hw - 0.04, hw - 0.04, z1 + 0.06), (-hw + 0.04, hw - 0.04, z1 + 0.06)],
           [(-0.10, -0.10, z1 + 0.95), (0.10, -0.10, z1 + 0.95), (0.10, 0.10, z1 + 0.95), (-0.10, 0.10, z1 + 0.95)], 'paint', C['orange'], cap_bot=False)
    p.cyl(0, 0, z1 + 0.95, z1 + 1.05, 0.10, 12, 'paint', C['yellow'], r1=0.06)                # kalash
    p.cyl(0, 0, z1 + 1.05, z1 + 1.15, 0.04, 8, 'paint', C['yellow'], r1=0.0)
    p.tube((0, -w - 0.02, z1 - 0.12), (0, -w - 0.02, z1 - 0.22), 0.003, 5, 'metal', C['dgrey'])   # bell
    p.cyl(0, -w - 0.02, z1 - 0.32, z1 - 0.22, 0.06, 12, 'metal', (0.62, 0.48, 0.20), r1=0.025)
    p.col(-0.65, 0.65, -0.60, 0.60, 0, z1 + 1.15)
    return p


def shrine_stone(M):
    """Kumaoni dry-stone shrine with a slate gable roof, small niche, vermilion smear [design]."""
    C = M.C; p = Part('SM_HTS_Rd_Shrine_Stone'); p.finish = dict(bevel=0.012, seg=1, subdiv=0.4, dirt=1.0)
    w, d, h = 0.50, 0.45, 0.90
    p.box(-w, w, -d, d, -0.15, 0.0, 'stone', C['stone_d'], skip=('+z',))
    p.box(-w + 0.03, w - 0.03, -d + 0.03, d - 0.03, 0.0, h, 'stone', C['mortar'], skip=('-y',))
    D.stone_courses_y(p, -d + 0.03, -w + 0.03, -0.17, 0.0, h, 4, seed=5, depth=0.025, sign=-1)
    D.stone_courses_y(p, -d + 0.03, 0.17, w - 0.03, 0.0, h, 4, seed=6, depth=0.025, sign=-1)
    D.stone_courses_y(p, -d + 0.03, -0.17, 0.17, 0.62, h, 1, seed=7, depth=0.025, sign=-1)
    p.box(-0.17, 0.17, -d + 0.03, 0.15, 0.12, 0.62, 'paint', C['dgrey'], skip=('-y',))        # dark niche
    p.box(-0.05, 0.05, 0.05, 0.12, 0.12, 0.30, 'paint', C['orange'])                          # idol stone with vermilion
    for sy in (-1, 1):                                                                        # slate roof planes
        p.loft([(-w - 0.12, sy * (d + 0.15), h - 0.05), (w + 0.12, sy * (d + 0.15), h - 0.05), (w + 0.12, sy * (d + 0.15), h - 0.01), (-w - 0.12, sy * (d + 0.15), h - 0.01)],
               [(-w - 0.12, 0.0, h + 0.36), (w + 0.12, 0.0, h + 0.36), (w + 0.12, 0.0, h + 0.40), (-w - 0.12, 0.0, h + 0.40)], 'roof', C['roof_grey'])
    p.col(-w, w, -d, d, 0, h + 0.4)
    return p


def shrine_flag(M):
    """Bamboo pole with a red triangular temple flag, a small trident on top, stone pile at the foot [design]."""
    C = M.C; p = Part('SM_HTS_Rd_Shrine_Flag'); p.finish = dict(bevel=0.0, seg=1, subdiv=0.5, dirt=0.5)
    p.cyl(0, 0, -0.3, 3.85, 0.025, 8, 'paint', (0.62, 0.52, 0.30), r1=0.018)
    for k in range(5): D.ring(p, (0, 0, 0.6 + k * 0.7), (0, 0, 1), 0.026, 0.004, 8, 4, 'paint', (0.55, 0.45, 0.25))     # bamboo nodes
    pts = [(0.0, 0.02, 3.80), (0.0, 0.62, 3.62), (0.0, 0.02, 3.40)]
    p.face([(x + 0.002, y, z) for x, y, z in pts], 'paint', C['red']); p.face([(x - 0.002, y, z) for x, y, z in reversed(pts)], 'paint', C['red'])
    p.tube((0, 0, 3.85), (0, 0, 4.0), 0.006, 6, 'metal', C['steel'])                          # trident
    for sy in (-1, 1): p.tube((0, 0, 3.88), (0, sy * 0.04, 3.97), 0.005, 6, 'metal', C['steel'])
    rng = random.Random(3)
    for k in range(9):
        a = k * 0.7; r = 0.12 + 0.05 * (k % 3); s = 0.06 + 0.04 * rng.random()
        p.box(r * math.cos(a) - s, r * math.cos(a) + s, r * math.sin(a) - s, r * math.sin(a) + s, -0.02, 0.06 + 0.08 * rng.random(), 'stone', C['stone'])
    p.col(-0.03, 0.03, -0.03, 0.03, 0, 4.0)
    return p


def shrine_bellframe(M):
    """Golu-Devta-style bell frame: two posts and three rails hung with bells of several sizes [design]."""
    C = M.C; p = Part('SM_HTS_Rd_Shrine_BellFrame'); p.finish = dict(bevel=0.003, seg=1, subdiv=0.5, dirt=0.6)
    brass = (0.62, 0.48, 0.20)
    for x in (-1.0, 1.0): p.box(x - 0.05, x + 0.05, -0.05, 0.05, -0.3, 2.3, 'paint', C['red'])
    rng = random.Random(9)
    for zr in (2.2, 1.85, 1.5):
        p.tube((-1.0, 0, zr), (1.0, 0, zr), 0.02, 8, 'metal', C['dgrey'])
        x = -0.9
        while x < 0.9:
            r = 0.03 + 0.04 * rng.random(); L = 0.05 + 0.1 * rng.random()
            p.tube((x, 0, zr), (x, 0, zr - L), 0.002, 4, 'metal', C['dgrey'], cap_a=False, cap_b=False)
            p.cyl(x, 0, zr - L - r * 2.2, zr - L, r, 10, 'metal', brass, r1=r * 0.45)
            x += r * 2 + 0.03
    p.col(-1.05, 1.05, -0.05, 0.05, 0, 2.3)
    return p


# ------------------------------------------------------------------------------------------------ traffic calming
def hump(M, chord, name):
    """Circular hump (IRC:99): rise 100 mm, chord along X; 7.0 m across (Y, the placer scales y to the road width); 0.5 m black / white bands."""
    C = M.C; p = Part(name); p.finish = dict(bevel=0.0, seg=1, subdiv=0.0, dirt=0.5)
    h = 0.10; R = (chord * chord / 4 + h * h) / (2 * h); n = 16
    prof = []
    for k in range(n + 1):
        x = -chord / 2 + chord * k / n
        prof.append((x, max(0.0, math.sqrt(R * R - x * x) - (R - h))))
    poly_xz = prof + [(chord / 2, -0.005), (-chord / 2, -0.005)]
    width = 7.0; m = int(width / 0.5)
    for i in range(m):
        y0, y1 = -width / 2 + i * 0.5, -width / 2 + (i + 1) * 0.5
        tint = C['white'] if i % 2 == 0 else C['black']
        lo = [(x, y0, z) for x, z in poly_xz]; hi = [(x, y1, z) for x, z in poly_xz]
        for k in range(len(poly_xz)):
            k2 = (k + 1) % len(poly_xz)
            p.face([lo[k], hi[k], hi[k2], lo[k2]], 'paint', tint)
        if i == 0: p.face(lo, 'paint', tint)
        if i == m - 1: p.face(list(reversed(hi)), 'paint', tint)
    p.col(-chord / 2, chord / 2, -width / 2, width / 2, 0, h)
    return p


def road_stud(M, colour='W'):
    C = M.C; tint = {'W': C['white'], 'R': C['red'], 'Y': C['yellow']}[colour]
    p = Part('SM_HTS_Rd_RoadStud' + ('' if colour == 'W' else '_' + colour)); p.finish = dict(bevel=0.002, seg=1, subdiv=0.0, dirt=0.4)
    p.loft([(-0.05, -0.05, 0.0), (0.05, -0.05, 0.0), (0.05, 0.05, 0.0), (-0.05, 0.05, 0.0)], [(-0.02, -0.04, 0.02), (0.02, -0.04, 0.02), (0.02, 0.04, 0.02), (-0.02, 0.04, 0.02)], 'metal', C['galv'], cap_bot=False)
    for sx in (-1, 1):            # reflector lenses on the sloping faces toward both directions (bi-directional, IRC:35 Table 5.1)
        p.face([(sx * 0.044, -0.03, 0.004), (sx * 0.024, -0.03, 0.017), (sx * 0.024, 0.03, 0.017), (sx * 0.044, 0.03, 0.004)][::(1 if sx < 0 else -1)], 'paint', tint, uvs=[(0, 0)] * 4)
    return p


# ------------------------------------------------------------------------------------------------ drainage extras
def scupper_outlet(M):
    """Scupper outlet face on the valley side (SP:48 8.10.5.12 [read]): two ~1 m rubble abutments, 0.6 m gap, stone slab, packing up to the road; apron.
    Origin = outlet invert; the face looks +Y (valley). Opening 0.6 high [design]."""
    C = M.C; p = Part('SM_HTS_Rd_Scupper_Outlet'); p.finish = dict(bevel=0.01, seg=1, subdiv=0.5, dirt=1.0)
    gap, abut, hgt, slab, top = 0.6, 1.0, 0.6, 0.15, 1.2
    hx = gap / 2 + abut
    for sx in (-1, 1): p.box(min(sx * gap / 2, sx * hx), max(sx * gap / 2, sx * hx), -0.8, 0.0, -0.2, top, 'stone', C['mortar'])
    for sx in (-1, 1): D.stone_courses_y(p, 0.0, min(sx * (gap / 2 + 0.02), sx * hx), max(sx * (gap / 2 + 0.02), sx * hx), -0.1, top - 0.05, 4, seed=20 + sx, depth=0.02, sign=1)
    p.box(-gap / 2 - 0.2, gap / 2 + 0.2, -0.8, 0.02, hgt, hgt + slab, 'stone', C['stone_d'])   # cover slab
    p.box(-gap / 2, gap / 2, -0.8, 0.0, hgt + slab, top, 'stone', C['mortar'])
    p.box(-gap / 2, gap / 2, -0.8, 0.0, -0.2, 0.0, 'stone', C['stone_d'], skip=('-z',))       # bed
    p.box(-hx, hx, 0.0, 1.0, -0.2, 0.0, 'stone', C['stone_d'], skip=('-z',))                  # apron
    p.col(-hx, -gap / 2, -0.8, 0.0, -0.2, top); p.col(gap / 2, hx, -0.8, 0.0, -0.2, top)
    return p


def catch_pit(M):
    """Inlet pit on the hill side drain line [design]: 1.0 x 1.0 masonry rim, 0.6 x 0.6 x 0.8 deep pit; origin = rim top at road-edge level."""
    C = M.C; p = Part('SM_HTS_Rd_CatchPit'); p.finish = dict(bevel=0.01, seg=1, subdiv=0.4, dirt=1.0)
    for (x0, x1, y0, y1) in ((-0.5, 0.5, -0.5, -0.3), (-0.5, 0.5, 0.3, 0.5), (-0.5, -0.3, -0.3, 0.3), (0.3, 0.5, -0.3, 0.3)):
        p.box(x0, x1, y0, y1, -0.8, 0.0, 'stone', C['mortar'])
    p.box(-0.3, 0.3, -0.3, 0.3, -0.82, -0.8, 'stone', C['stone_d'])
    p.col(-0.5, 0.5, -0.5, 0.5, -0.05, 0.0)
    return p


def causeway_post(M):
    """Guide post on a vented causeway, 0.30 m dia (SP:48 Fig 8.15 [read]), 0.9 m high [design], black / white bands."""
    C = M.C; p = Part('SM_HTS_Rd_CausewayPost'); p.finish = dict(bevel=0.01, seg=1, subdiv=0.3, dirt=0.8)
    p.cyl(0, 0, -0.5, 0.0, 0.15, 16, 'conc', C['conc_d'], cap_top=False)
    M.banded_cyl(p, 0.15, 0.0, 0.9, 0.15, C['black'], C['white'], segs=16)
    p.col(-0.15, 0.15, -0.15, 0.15, 0, 0.9)
    return p


# ------------------------------------------------------------------------------------------------ roadside shops, furniture, shelters, boards [design: photos pending]
def pipe_frame(p, M, xs, ys, z_front, z_back):
    for x in xs:
        for y in ys:
            z = z_front if y < 0 else z_back
            p.cyl(x, y, 0.0, z, 0.025, 8, 'metal', M.C['dgrey'])


def tin_roof(p, M, x0, x1, y0, y1, z_front, z_back, tint):
    lo = [(x0, y0, z_front), (x1, y0, z_front), (x1, y1, z_back), (x0, y1, z_back)]
    hi = [(x, y, z + 0.01) for x, y, z in lo]
    p.loft(lo, hi, 'roof', tint)


def chai_stall(M):
    """Tin-roof tea stall, 2.4 x 2.0 m: pipe frame, roof falling to the back, wooden counter toward the road (-Y), bhatti stove + kettle, shelf, side tarp, bench."""
    C = M.C; p = Part('SM_HTS_Rd_ChaiStall'); p.finish = dict(bevel=0.006, seg=1, subdiv=0.5, dirt=1.0)
    pipe_frame(p, M, (-1.2, 1.2), (-1.0, 1.0), 2.35, 2.05)
    tin_roof(p, M, -1.35, 1.35, -1.25, 1.15, 2.37, 2.03, C['roof_red'])
    p.box(-1.2, 1.2, 1.0, 1.03, 0.0, 2.05, 'roof', C['roof_grey'])                             # back sheet
    p.box(-1.0, 1.0, -0.95, -0.50, 0.0, 0.90, 'paint', C['wood'])                              # counter
    p.box(-1.05, 1.05, -1.0, -0.45, 0.90, 0.94, 'paint', C['wood'])
    p.cyl(0.6, -0.2, 0.0, 0.62, 0.22, 14, 'conc', C['brown'])                                  # bhatti (clay stove)
    p.cyl(0.6, -0.2, 0.62, 0.80, 0.10, 12, 'metal', C['steel'], r1=0.07)                       # kettle
    p.tube((0.68, -0.2, 0.74), (0.78, -0.2, 0.80), 0.012, 6, 'metal', C['steel'])
    p.box(-1.1, 0.2, 0.75, 0.98, 1.2, 1.24, 'paint', C['wood']); p.box(-1.1, 0.2, 0.75, 0.98, 1.6, 1.64, 'paint', C['wood'])
    for k in range(6): p.cyl(-1.0 + k * 0.2, 0.86, 1.24, 1.42, 0.06, 10, 'glass', C['glass'])  # jars (glass companion)
    p.box(-1.21, -1.19, -1.0, 1.0, 1.0, 2.2, 'paint', C['blue'])                               # blue tarp on the side
    p.box(-0.8, 0.8, -1.65, -1.35, 0.42, 0.46, 'paint', C['wood'])                             # bench in front
    for x in (-0.7, 0.7): p.box(x - 0.03, x + 0.03, -1.62, -1.38, 0.0, 0.42, 'paint', C['wood'])
    p.col(-1.25, 1.25, -1.0, 1.03, 0, 2.35); p.col(-0.8, 0.8, -1.65, -1.35, 0, 0.46)
    return p


def dhaba_shed(M):
    """Dhaba eating shed, 6 x 4 m tin roof on pipes, back half wall, kitchen counter with tandoor, two tables, blank name board (display slot) [design]."""
    C = M.C; p = Part('SM_HTS_Rd_Dhaba_Shed'); p.finish = dict(bevel=0.006, seg=1, subdiv=0.6, dirt=1.0)
    pipe_frame(p, M, (-3.0, 0.0, 3.0), (-2.0, 2.0), 2.75, 2.45)
    tin_roof(p, M, -3.2, 3.2, -2.3, 2.2, 2.78, 2.42, C['roof_grey'])
    p.box(-3.0, 3.0, 1.88, 2.0, 0.0, 1.0, 'paint', C['cream'])                                 # back half wall
    p.box(-3.0, 3.0, 1.86, 2.02, 0.0, 0.2, 'paint', C['maroon'])
    p.box(1.2, 3.0, 1.2, 1.88, 0.0, 0.85, 'conc', C['conc'])                                   # kitchen counter
    p.cyl(2.4, 1.55, 0.85, 1.15, 0.28, 14, 'conc', C['brown'], r1=0.22)                        # tandoor on the counter
    p.cyl(1.6, 1.55, 0.85, 1.05, 0.2, 14, 'metal', C['steel'])                                 # cooking pot
    for x in (-1.8, -0.2):
        p.box(x - 0.6, x + 0.6, -0.6, 0.0, 0.72, 0.75, 'paint', C['steel'])                    # steel table top
        for dx in (-0.55, 0.55):
            for y in (-0.55, -0.05): p.cyl(x + dx, y, 0.0, 0.72, 0.015, 6, 'metal', C['steel'])
    p.box(-1.5, 1.5, -2.32, -2.28, 2.20, 2.70, 'display')                                       # name board: text by the placer / material
    p.col(-3.0, 3.0, 1.86, 2.02, 0, 1.0); p.col(1.2, 3.0, 1.2, 1.88, 0, 0.85)
    for x in (-3.0, 0.0, 3.0):
        for y in (-2.0, 2.0): p.col(x - 0.03, x + 0.03, y - 0.03, y + 0.03, 0, 2.6)
    return p


def plastic_chair(M):
    """Monobloc chair, seat 0.44 m [design]."""
    C = M.C; p = Part('SM_HTS_Rd_PlasticChair'); p.finish = dict(bevel=0.008, seg=1, subdiv=0.0, dirt=0.4)
    t = C['white']
    for sx in (-1, 1):
        for sy in (-1, 1): p.tube((sx * 0.25, sy * 0.24, 0.0), (sx * 0.20, sy * 0.19, 0.42), 0.02, 8, 'paint', t)
    p.box(-0.23, 0.23, -0.22, 0.22, 0.42, 0.45, 'paint', t)
    p.obox((0, 0.24, 0.68), (0.22, 0.015, 0.22), ax=(1, 0, 0), ay=(0, 0.966, -0.259), az=(0, 0.259, 0.966), mat='paint', tint=t)
    for sx in (-1, 1): p.box(sx * 0.23 - 0.02, sx * 0.23 + 0.02, -0.18, 0.2, 0.62, 0.65, 'paint', t)
    p.col(-0.25, 0.25, -0.24, 0.3, 0, 0.9)
    return p


def charpai(M):
    """Rope cot, 1.90 x 0.90 m, 0.45 m high [design, traditional size]."""
    C = M.C; p = Part('SM_HTS_Rd_Charpai'); p.finish = dict(bevel=0.006, seg=1, subdiv=0.0, dirt=0.7)
    for sx in (-1, 1):
        for sy in (-1, 1): p.cyl(sx * 0.91, sy * 0.41, 0.0, 0.45, 0.035, 10, 'paint', C['wood'], r1=0.03)
    for sy in (-1, 1): p.box(-0.95, 0.95, sy * 0.43 - 0.02, sy * 0.43 + 0.02, 0.36, 0.42, 'paint', C['wood'])
    for sx in (-1, 1): p.box(sx * 0.93 - 0.02, sx * 0.93 + 0.02, -0.43, 0.43, 0.36, 0.42, 'paint', C['wood'])
    jute = (0.72, 0.62, 0.42)
    for k in range(16): p.box(-0.93 + k * 0.12, -0.91 + k * 0.12, -0.43, 0.43, 0.39, 0.405, 'paint', jute)
    for k in range(8): p.box(-0.93, 0.93, -0.42 + k * 0.12, -0.40 + k * 0.12, 0.395, 0.41, 'paint', jute)
    p.col(-0.95, 0.95, -0.45, 0.45, 0, 0.42)
    return p


def bench_wood(M):
    C = M.C; p = Part('SM_HTS_Rd_Bench_Wood'); p.finish = dict(bevel=0.005, seg=1, subdiv=0.0, dirt=0.8)
    for k in range(3): p.box(-0.75, 0.75, -0.17 + k * 0.12, -0.07 + k * 0.12, 0.42, 0.45, 'paint', C['wood'])
    for x in (-0.65, 0.65): p.box(x - 0.03, x + 0.03, -0.15, 0.15, 0.0, 0.42, 'paint', C['wood'])
    p.col(-0.75, 0.75, -0.17, 0.2, 0, 0.45)
    return p


def bus_shelter(M):
    """Village bus shelter (yatri pratikshalaya), RCC: 4.0 m back wall, 1.5 m side walls, slab roof at 2.6 m, bench, cream with a maroon band and a name panel (display) [design]."""
    C = M.C; p = Part('SM_HTS_Rd_BusShelter'); p.finish = dict(bevel=0.01, seg=1, subdiv=0.6, dirt=1.0)
    p.box(-2.2, 2.2, -1.1, 1.1, -0.1, 0.15, 'conc', C['conc'])
    p.box(-2.0, 2.0, 0.65, 0.88, 0.15, 2.6, 'paint', C['cream'])
    for sx in (-1, 1): p.box(sx * 2.0 - (0.23 if sx > 0 else 0), sx * 2.0 + (0 if sx > 0 else 0.23), -0.6, 0.65, 0.15, 2.6, 'paint', C['cream'])
    p.box(-2.2, 2.2, -1.0, 1.0, 2.6, 2.72, 'conc', C['offwhite'])
    p.box(-2.21, 2.21, -1.01, 1.01, 2.6, 2.72, 'paint', C['maroon'], skip=('+z', '-z'))
    p.box(-1.9, 1.9, 0.62, 0.65, 0.15, 0.45, 'paint', C['maroon'])                               # dado band
    p.box(-1.5, 1.5, 0.2, 0.62, 0.43, 0.48, 'conc', C['conc'])                                   # bench slab
    for x in (-1.2, 0.0, 1.2): p.box(x - 0.08, x + 0.08, 0.3, 0.6, 0.15, 0.43, 'conc', C['conc'])
    p.box(-1.0, 1.0, 0.648, 0.652, 1.6, 2.2, 'display')                                          # name / MLA panel slot
    p.col(-2.2, 2.2, -1.1, 1.1, -0.1, 0.15); p.col(-2.0, 2.0, 0.65, 0.88, 0, 2.6); p.col(-2.2, 2.2, -1.0, 1.0, 2.6, 2.72)
    for sx in (-1, 1): p.col(sx * 2.0 - 0.23 * (sx > 0), sx * 2.0 + 0.23 * (sx < 0), -0.6, 0.65, 0, 2.6)
    return p


SLOGANS = [('DRIVE SLOW', 'HILLS AHEAD'), ('SAFETY FIRST', 'SPEED LATER'), ('HORN PLEASE', 'ON BLIND CURVES')]   # our own wording, no organisation name or logo


def safety_board(M, k):
    """Hill-road slogan board in the yellow PWD / BRO style: 1.2 x 0.6 m plate on two posts, lower edge 1.2 m, facing -X [design]."""
    C = M.C; p = Part('SM_HTS_Rd_SafetyBoard' + ('' if k == 0 else '_%d' % (k + 1))); p.finish = dict(bevel=0.002, seg=1, subdiv=0.3, dirt=0.5)
    for y in (-0.45, 0.45):
        p.box(-0.15, 0.15, y - 0.15, y + 0.15, -0.5, 0.02, 'conc', C['conc'])
        z = 0.02; i = 0
        while z < 1.2 - 1e-6:
            zb = min(1.2, z + 0.25); p.cyl(0, y, z, zb, 0.025, 10, 'paint', C['black'] if i % 2 == 0 else C['white'], cap_top=False); z = zb; i += 1
        p.cyl(0, y, 1.2, 1.85, 0.025, 10, 'metal', C['galv'])
    rect = [(-0.6, 1.2), (0.6, 1.2), (0.6, 1.8), (-0.6, 1.8)]
    xf = -0.03
    M.uvface(p, rect, xf - 0.001, 'paint', C['yellow']); M.plate_back(p, rect, xf - 0.001)
    M.uvface(p, [(-0.6, 1.2), (0.6, 1.2), (0.6, 1.23), (-0.6, 1.23)], xf - 0.0015, 'inkb')     # black rim lines
    M.uvface(p, [(-0.6, 1.77), (0.6, 1.77), (0.6, 1.8), (-0.6, 1.8)], xf - 0.0015, 'inkb')
    l1, l2 = SLOGANS[k]
    for s, z in ((l1, 1.56), (l2, 1.33)):
        cap, _ = M._fit_latin(s, 0.11, 1.0)
        H.add_text(p, s, (xf - 0.0015, 0.0, z), (0.0, -1.0), cap, mat='inkb', align='center', raise_m=0.001)
    p.col(-0.03, 0.03, -0.48, 0.48, 0, 1.85)
    return p


def tyre_sign(M):
    """Puncture-shop marker: a truck tyre half sunk in the verge, painted white, with a small board 'PUNCTURE' [design]."""
    C = M.C; p = Part('SM_HTS_Rd_TyreSign'); p.finish = dict(bevel=0.004, seg=1, subdiv=0.0, dirt=0.9)
    D.ring(p, (0, 0, 0.30), (1, 0, 0), 0.42, 0.13, 28, 10, 'rubber', C['black'])
    p.box(-0.02, 0.02, -0.45, 0.45, 0.62, 0.92, 'paint', C['white'])
    cap, _ = M._fit_latin('PUNCTURE', 0.09, 0.8)
    H.add_text(p, 'PUNCTURE', (-0.021, 0.0, 0.73), (0.0, -1.0), cap, mat='inkb', align='center', raise_m=0.001)
    for y in (-0.35, 0.35): p.box(-0.02, 0.02, y - 0.02, y + 0.02, 0.4, 0.62, 'paint', C['wood'])
    p.col(-0.13, 0.13, -0.55, 0.55, 0, 0.92)
    return p


def heap_gravel(M):
    """Stone / gravel heap left on the shoulder for road works, ~2.4 x 1.6 x 0.6 m [design]."""
    C = M.C; p = Part('SM_HTS_Rd_Heap_Gravel'); p.finish = dict(bevel=0.0, seg=1, subdiv=0.0, dirt=0.3)
    rng = random.Random(4); n = 20
    rings = [(1.2, 0.8, 0.0), (1.0, 0.68, 0.22), (0.7, 0.48, 0.42), (0.35, 0.25, 0.56)]
    prev = None
    for a, b, z in rings:
        ring = [(a * math.cos(2 * math.pi * k / n) * (0.9 + 0.2 * rng.random()), b * math.sin(2 * math.pi * k / n) * (0.9 + 0.2 * rng.random()), z) for k in range(n)]
        if prev: p.loft(prev, ring, 'stone', C['grey'], cap_top=False, cap_bot=False)
        prev = ring
    p.face(prev, 'stone', C['grey'])
    p.col(-1.0, 1.0, -0.65, 0.65, 0, 0.45)
    return p


# ------------------------------------------------------------------------------------------------
def add_all(A, M):
    A(pole_psc8_lt(M), 'utility', 'PSC 8 m LT pole, 4 shackles; sockets in the manifest layout')
    A(pole_psc9_11kv(M), 'utility', 'PSC 9 m 11 kV pole, V arm + 3 pin insulators')
    A(pole_rail9(M), 'utility', 'old rail-section pole (hill towns)')
    A(transformer_dp(M), 'utility', 'double-pole transformer structure')
    A(pole_stay(M), 'utility', 'stay set, origin = pole axis')
    A(wire_span(M), 'utility', 'LT span 40 m, scale x to the span')
    A(shrine_small(M), 'shrine'); A(shrine_stone(M), 'shrine'); A(shrine_flag(M), 'shrine'); A(shrine_bellframe(M), 'shrine')
    A(hump(M, 3.0, 'SM_HTS_Rd_Hump_C3p0'), 'calming', 'IRC:99-2018, 20 km/h, R 11 m'); A(hump(M, 3.7, 'SM_HTS_Rd_Hump_C3p7'), 'calming', 'IRC:99-1988, R 17 m')
    for c in ('W', 'R', 'Y'): A(road_stud(M, c), 'calming', 'IRC:35 5.4 colour rules')
    A(scupper_outlet(M), 'drain'); A(catch_pit(M), 'drain'); A(causeway_post(M), 'drain')
    A(chai_stall(M), 'shop'); A(dhaba_shed(M), 'shop'); A(plastic_chair(M), 'prop'); A(charpai(M), 'prop'); A(bench_wood(M), 'prop')
    A(bus_shelter(M), 'shelter')
    for k in range(len(SLOGANS)): A(safety_board(M, k), 'board')
    A(tyre_sign(M), 'shop'); A(heap_gravel(M), 'prop')
    LAYOUT['sockets'] = {k: [list(map(lambda v: round(v, 3), s)) for s in v] for k, v in SOCKETS.items()}
