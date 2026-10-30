"""Roadside kit batch 3 (env gap): more IRC signs, barriers / kerbs / fences, walls, utilities, services, shelters, buildings, religious, water, hazards, works, bridge, lights.
Called by make_env_gap_kit.build_all (add_all(A, M)). Conventions and size tags as in parts_batch2.py: [read Sx] [snippet] [mem] [design]; [design] values are risks in GAP_LIST.md."""
import math, random
import hts_infra as H
import hts_detail as D
from hts_infra import Part

LAYOUT = dict(conc_barrier_flare={100: 17, 80: 14, 60: 11, 40: 8}, conc_barrier_end_ramp_m=[8.0, 9.0],          # SP:73 9.7.3 [read S8]
              gabion_box_m=[2.0, 1.0, 1.0], weep_hole_grid_m=1.0)                                                    # S21 snippet; SP:48 9.2.9 [read]


# ------------------------------------------------------------------------------------------------ sign pictograms (u = viewer right, v = up from the plate's lower edge)
def _car_side(M, p, cu, v0, x, scale=1.0, mat='inkb', tint=None):
    s = scale
    M.uvface(p, [(cu - 0.07 * s, v0 + 0.012 * s), (cu + 0.07 * s, v0 + 0.012 * s), (cu + 0.07 * s, v0 + 0.040 * s), (cu - 0.07 * s, v0 + 0.040 * s)], x, mat, tint)
    M.uvface(p, [(cu - 0.035 * s, v0 + 0.040 * s), (cu + 0.040 * s, v0 + 0.040 * s), (cu + 0.020 * s, v0 + 0.065 * s), (cu - 0.025 * s, v0 + 0.065 * s)], x, mat, tint)
    for du in (-0.042, 0.042): M.uvface(p, [(cu + du * s + 0.016 * s * math.cos(k * 0.785), v0 + 0.014 * s + 0.016 * s * math.sin(k * 0.785)) for k in range(8)], x, mat, tint)


def _figure(M, p, cu, v0, x, h=0.15, lean=0.0):
    """Stick figure (head, body, legs, arms) of height h standing at (cu, v0)."""
    w = h * 0.16
    M.uvface(p, [(cu + lean * h + 0.11 * h * math.cos(k * 0.785), v0 + 0.89 * h + 0.11 * h * math.sin(k * 0.785)) for k in range(8)], x, 'inkb')
    M.stroke(p, [(cu + lean * h, v0 + 0.76 * h), (cu, v0 + 0.42 * h)], w, x)
    M.stroke(p, [(cu - 0.18 * h, v0), (cu, v0 + 0.42 * h), (cu + 0.18 * h, v0)], w * 0.9, x)
    M.stroke(p, [(cu - 0.2 * h, v0 + 0.45 * h), (cu + lean * h * 0.5, v0 + 0.70 * h), (cu + 0.22 * h, v0 + 0.48 * h)], w * 0.8, x)


def s_men_at_work(M):
    def f(p, z0, x):
        _figure(M, p, -0.03, z0 + 0.075, x, 0.17, lean=0.15)
        M.stroke(p, [(-0.07, z0 + 0.19), (0.06, z0 + 0.10)], 0.012, x)                     # shovel handle
        M.uvface(p, [(0.05, z0 + 0.09), (0.085, z0 + 0.105), (0.07, z0 + 0.075)], x, 'inkb')
        M.uvface(p, [(0.05, z0 + 0.06), (0.14, z0 + 0.06), (0.095, z0 + 0.10)], x, 'inkb')  # heap
    return f


def s_gravel(M):
    def f(p, z0, x):
        _car_side(M, p, -0.01, z0 + 0.13, x)
        rng = random.Random(2)
        for k in range(9):
            cu = -0.10 + 0.025 * k; cv = z0 + 0.075 + 0.03 * rng.random(); r = 0.008 + 0.006 * rng.random()
            M.uvface(p, [(cu + r * math.cos(a * 1.047), cv + r * math.sin(a * 1.047)) for a in range(6)], x, 'inkb')
    return f


def s_slippery(M):
    def f(p, z0, x):
        _car_side(M, p, 0.0, z0 + 0.17, x)
        for du in (-0.035, 0.035):
            M.stroke(p, [(du + 0.025 * math.sin(k * 0.9), z0 + 0.075 + 0.012 * k) for k in range(8)], 0.012, x)
    return f


def s_speed_breaker(M):
    def f(p, z0, x):
        M.uvface(p, [(-0.13, z0 + 0.075), (0.13, z0 + 0.075), (0.13, z0 + 0.09)] + [(0.09 * math.cos(math.pi * k / 10), z0 + 0.09 + 0.07 * math.sin(math.pi * k / 10)) for k in range(11)] + [(-0.13, z0 + 0.09)], x, 'inkb')
    return f


def s_school(M):
    def f(p, z0, x):
        _figure(M, p, -0.04, z0 + 0.075, x, 0.17); _figure(M, p, 0.05, z0 + 0.075, x, 0.13)
        M.uvface(p, [(0.075, z0 + 0.15), (0.10, z0 + 0.15), (0.10, z0 + 0.18), (0.075, z0 + 0.18)], x, 'inkb')       # bag
    return f


def s_cattle(M):
    def f(p, z0, x):
        v = z0 + 0.12
        M.uvface(p, [(-0.09, v), (0.06, v), (0.07, v + 0.06), (-0.09, v + 0.065)], x, 'inkb')                      # body
        M.uvface(p, [(0.06, v + 0.03), (0.11, v + 0.035), (0.115, v + 0.07), (0.07, v + 0.075)], x, 'inkb')      # head
        M.stroke(p, [(0.08, v + 0.075), (0.075, v + 0.10)], 0.008, x); M.stroke(p, [(0.10, v + 0.075), (0.11, v + 0.10)], 0.008, x)   # horns
        for du in (-0.08, -0.06, 0.03, 0.05): M.stroke(p, [(du, v + 0.005), (du, v - 0.045)], 0.014, x)          # legs
        M.stroke(p, [(-0.09, v + 0.055), (-0.115, v + 0.01)], 0.007, x)                                          # tail
    return f


def s_narrow_bridge(M):
    def f(p, z0, x):
        left = [(-0.09, z0 + 0.075), (-0.09, z0 + 0.14), (-0.04, z0 + 0.19), (-0.04, z0 + 0.27)]
        for pts in (left, M.mirror_u(left)):
            M.stroke(p, pts, 0.026, x)
        for v in (0.21, 0.24): M.stroke(p, [(-0.065, z0 + v), (-0.03, z0 + v)], 0.01, x); M.stroke(p, [(0.03, z0 + v), (0.065, z0 + v)], 0.01, x)
    return f


def s_steep_up(M):
    def f(p, z0, x): M.uvface(p, [(-0.13, z0 + 0.08), (0.13, z0 + 0.08), (0.13, z0 + 0.20)], x, 'inkb')
    return f


def c_speed(M, n):
    def f(p, zc, x):
        cap, _ = M._fit_latin(str(n), 0.20, 0.36)
        H.add_text(p, str(n), (x, 0.0, zc - cap / 2), (0.0, -1.0), cap, mat='inkb', align='center', raise_m=0.001)
    return f


def c_no_entry(M):
    """Red disk, white horizontal bar (IRC:67 no entry) [mem: layout]."""
    def f(p, zc, x):
        R = M.CIR_D / 2 - M.CIR_BORDER
        M.uvface(p, [(R * math.cos(2 * math.pi * k / 40), zc + R * math.sin(2 * math.pi * k / 40)) for k in range(40)], M.PLATE_X - 0.0019, 'paint', M.C['red'])
        M.uvface(p, [(-0.17, zc - 0.035), (0.17, zc - 0.035), (0.17, zc + 0.035), (-0.17, zc + 0.035)], x, 'paint', M.C['white'])
    return f


def c_no_parking(M):
    """Blue field, red diagonal, 'P' [mem: IRC:67 Fig 14.x layout]."""
    def f(p, zc, x):
        R = M.CIR_D / 2 - M.CIR_BORDER
        M.uvface(p, [(R * math.cos(2 * math.pi * k / 40), zc + R * math.sin(2 * math.pi * k / 40)) for k in range(40)], M.PLATE_X - 0.0019, 'paint', M.C['blue'])
        cap, _ = M._fit_latin('P', 0.16, 0.3)
        H.add_text(p, 'P', (M.PLATE_X - 0.0021, 0.0, zc - cap / 2), (0.0, -1.0), cap, mat='ink', align='center', raise_m=0.0)
        a = 0.17
        M.stroke(p, [(-a, zc + a), (a, zc - a)], 0.05, x, mat='paint', tint=M.C['red'])
    return f


def c_no_trucks(M):
    def f(p, zc, x):
        v0 = zc - 0.06
        M.uvface(p, [(-0.15, v0 + 0.02), (0.06, v0 + 0.02), (0.06, v0 + 0.11), (-0.15, v0 + 0.11)], x, 'inkb')       # cargo body
        M.uvface(p, [(0.07, v0 + 0.02), (0.15, v0 + 0.02), (0.15, v0 + 0.07), (0.12, v0 + 0.10), (0.07, v0 + 0.10)], x, 'inkb')   # cab
        for du in (-0.11, -0.07, 0.11): M.uvface(p, [(du + 0.02 * math.cos(k * 0.785), v0 + 0.015 + 0.02 * math.sin(k * 0.785)) for k in range(8)], x, 'inkb')
    return f


def c_height(M, label):
    def f(p, zc, x):
        cap, _ = M._fit_latin(label, 0.10, 0.30)
        H.add_text(p, label, (x, 0.0, zc - cap / 2), (0.0, -1.0), cap, mat='inkb', align='center', raise_m=0.001)
        for s in (1, -1):
            M.uvface(p, [(-0.04, zc + s * 0.17), (0.04, zc + s * 0.17), (0.0, zc + s * 0.10)], x, 'inkb')
    return f


# ------------------------------------------------------------------------------------------------ barriers, kerbs, fences
NJ = [(-0.225, 0.0), (0.225, 0.0), (0.225, 0.075), (0.13, 0.33), (0.0875, 0.90), (-0.0875, 0.90), (-0.13, 0.33), (-0.225, 0.075)]


def conc_barrier(M, L):
    """Precast New Jersey barrier (0.90 x 0.45 base x 0.175 top [mem IRC:5 Fig 2]); <= 6 m units (SP:73 9.7.3 [read]); 0.5 m black / white stripes (IRC:35 14.3.5 [read])."""
    C = M.C; p = Part('SM_HTS_Rd_ConcBarrier_L%d' % L); p.finish = dict(bevel=0.01, seg=1, subdiv=0.0, dirt=0.9)
    n = int(round(L / 0.5))
    for i in range(n):
        x0, x1 = -L / 2 + i * 0.5, -L / 2 + (i + 1) * 0.5
        p.loft([(x0, y, z) for y, z in NJ], [(x1, y, z) for y, z in NJ], 'paint', C['black'] if i % 2 == 0 else C['white'], cap_top=(i == n - 1), cap_bot=(i == 0))
    p.col(-L / 2, L / 2, -0.225, 0.225, 0, 0.9)
    return p


def conc_barrier_end(M, L=8.5):
    """End ramp from full height at x = 0 down to 0.1 m at x = -L (SP:73: ramp over 8-9 m [read])."""
    C = M.C; p = Part('SM_HTS_Rd_ConcBarrier_End'); p.finish = dict(bevel=0.01, seg=1, subdiv=0.0, dirt=0.9)
    n = int(L / 0.5)
    for i in range(n):
        x0, x1 = -i * 0.5, -(i + 1) * 0.5
        s0, s1 = 1.0 - 0.889 * i / n, 1.0 - 0.889 * (i + 1) / n
        p.loft([(x0, y, z * s0) for y, z in NJ], [(x1, y, z * s1) for y, z in NJ], 'paint', C['black'] if i % 2 == 0 else C['white'], cap_top=(i == n - 1), cap_bot=(i == 0))
    p.col(-L, 0, -0.225, 0.225, 0, 0.9)
    return p


def pipe_railing(M):
    """RCC posts 0.2 m square at 3 m with two 48 mm GI pipes (SP:48 9.4.2 [read: type]; sizes [design]). Origin = foot of the first post."""
    C = M.C; p = Part('SM_HTS_Rd_PipeRailing_L3'); p.finish = dict(bevel=0.006, seg=1, subdiv=0.5, dirt=0.8)
    p.box(-0.1, 0.1, -0.1, 0.1, -0.4, 0.0, 'conc', C['conc'], skip=('+z',))
    z = 0.0; k = 0
    while z < 1.0 - 1e-6:
        p.box(-0.1, 0.1, -0.1, 0.1, z, z + 0.25, 'paint', C['black'] if k % 2 == 0 else C['whitewash'], skip=('-z',) + (('+z',) if z + 0.25 < 1.0 - 1e-6 else ())); z += 0.25; k += 1
    for zz in (0.5, 0.9): p.tube((0.1, 0.0, zz), (2.9, 0.0, zz), 0.024, 10, 'metal', C['galv'])
    p.col(-0.1, 2.9, -0.1, 0.1, 0, 1.0)
    return p


def kerb(M, black=False):
    """Precast barrier kerb, 0.5 m block, 0.15 m above the road [mem IS 5758], 0.30 deep, 0.15 top with a 25 mm chamfer on the road side (-Y)."""
    C = M.C; p = Part('SM_HTS_Rd_Kerb_L0p5' + ('_Black' if black else '')); p.finish = dict(bevel=0.005, seg=1, subdiv=0.0, dirt=0.9)
    prof = [(-0.075, -0.15), (0.075, -0.15), (0.075, 0.15), (-0.05, 0.15), (-0.075, 0.125)]
    p.sweep([(y, z) for y, z in prof][::-1], (-0.25, 0, 0), (0.25, 0, 0), up=(0, 0, 1), mat='paint' if black else 'conc', tint=C['black'] if black else C['conc'])
    p.col(-0.25, 0.25, -0.075, 0.075, 0, 0.15)
    return p


def fence_barbed(M):
    """Angle-iron posts, 4 barbed strands to the next post at 3 m [design]. Origin = first post."""
    C = M.C; p = Part('SM_HTS_Rd_Fence_Barbed_L3'); p.finish = dict(bevel=0.0, seg=1, subdiv=0.0, dirt=0.8)
    D.angle_bar(p, (0, 0, -0.4), (0, 0, 1.35), leg=0.04, t=0.005, mat='metal', tint=C['dgrey'], up=(1, 0, 0))
    for z in (0.3, 0.65, 1.0, 1.3):
        p.tube((0.02, 0.02, z), (3.0, 0.02, z - 0.03), 0.002, 4, 'metal', C['dgrey'], cap_a=False, cap_b=False)
        for k in range(1, 20):
            x = k * 0.15
            p.box(x - 0.012, x + 0.012, 0.016, 0.024, z - 0.03 * x / 3 - 0.002, z - 0.03 * x / 3 + 0.002, 'metal', C['dgrey'])
    p.col(-0.02, 3.0, -0.02, 0.04, 0, 1.35)
    return p


def fence_bamboo(M):
    C = M.C; p = Part('SM_HTS_Rd_Fence_Bamboo_L3'); p.finish = dict(bevel=0.0, seg=1, subdiv=0.0, dirt=0.6)
    bam = (0.62, 0.52, 0.30)
    for x in (0.0, 1.5): p.cyl(x, 0, -0.3, 1.2, 0.03, 8, 'paint', bam)
    for z in (0.35, 0.95): p.tube((0, 0.04, z), (3.0, 0.04, z), 0.022, 8, 'paint', bam)
    for k in range(20): x = 0.08 + k * 0.15; p.cyl(x, 0.08, 0.0, 1.05 + 0.08 * ((k * 7) % 3), 0.012, 6, 'paint', bam)
    p.col(-0.03, 3.0, -0.03, 0.1, 0, 1.2)
    return p


def gabion(M):
    """Wire crate 2 x 1 x 1 m (MoRTH 2500 / IS 16014 [snippet S21]), mesh 100 x 120 (drawn as a square 0.10 x 0.12 grid of 2.7 mm wire), stone fill."""
    C = M.C; p = Part('SM_HTS_Rd_Gabion_2x1x1'); p.finish = dict(bevel=0.0, seg=1, subdiv=0.0, dirt=0.6)
    p.box(-0.99, 0.99, -0.49, 0.49, 0.0, 0.99, 'stone', C['stone'])
    rng = random.Random(8)
    for sy in (-1, 1):                                                                      # proud stones on the long faces
        for k in range(60):
            s = 0.04 + 0.05 * rng.random(); x = (-0.98 + s) + (1.96 - 2 * s) * rng.random(); z = s * 0.8 + 0.01 + (0.97 - 1.6 * s) * rng.random()      # stones stay inside the crate (test)
            p.box(x - s, x + s, sy * 0.49 - (0.015 if sy > 0 else 0.0), sy * 0.49 + (0.0 if sy > 0 else 0.015) + (0.0 if sy < 0 else 0.0), z - s * 0.8, z + s * 0.8, 'stone', C['stone_d'])
    w = 0.0014
    for sy in (-1, 1):
        y = sy * 0.505
        for k in range(8): z = 0.06 + k * 0.12; p.box(-1.0, 1.0, y - w, y + w, z - w, z + w, 'metal', C['galv'])
        for k in range(21): x = -1.0 + k * 0.10; p.box(x - w, x + w, y - w, y + w, 0.0, 1.0, 'metal', C['galv'])
    for k in range(11): y = -0.5 + k * 0.10; p.box(-1.0, 1.0, y - w, y + w, 1.0 - w, 1.0 + w, 'metal', C['galv'])
    for k in range(21): x = -1.0 + k * 0.10; p.box(x - w, x + w, -0.5, 0.5, 1.0 - w, 1.0 + w, 'metal', C['galv'])
    for sx in (-1, 1):
        for k in range(8): z = 0.06 + k * 0.12; p.box(sx * 1.0 - w, sx * 1.0 + w, -0.5, 0.5, z - w, z + w, 'metal', C['galv'])
    p.col(-1.0, 1.0, -0.5, 0.5, 0, 1.0)
    return p


# ------------------------------------------------------------------------------------------------ walls (IRC:SP:48 [read S10])
def _weep_holes(p, M, face_pts_fn, L, H_, x0=-1.5):
    """Weep holes >= 150 x 100 mm, staggered 1 m both ways (SP:48 9.2.9): dark recesses with a short pipe stub; face_pts_fn(x, z) -> point on the face and outward normal."""
    C = M.C
    for row, z in enumerate([0.3 + k * 1.0 for k in range(int(H_))]):
        x = x0 + (0.5 if row % 2 else 1.0)
        while x < x0 + L - 0.2:
            c, n = face_pts_fn(x, z)
            p.tube((c[0], c[1] - n[1] * 0.05, c[2]), (c[0] + n[0] * 0.03, c[1] + n[1] * 0.03, c[2]), 0.05, 8, 'rubber', C['black'], cap_a=True, cap_b=False)
            x += 1.0


def retaining_wall(M, L=3.0, Hh=2.0):
    """Valley-side retaining wall (SP:48 9.2.10.8 [read]): top 0.6, base 0.4H + 0.3, back vertical (road side, y = 0), front battered (valley, +Y), coping, weep holes."""
    C = M.C; p = Part('SM_HTS_Rd_RetainingWall_L%d_H%s' % (L, str(Hh).replace('.', 'p').rstrip('0').rstrip('p'))); p.finish = dict(bevel=0.012, seg=1, subdiv=0.6, dirt=1.0)
    top, base = 0.6, 0.4 * Hh + 0.3
    prof = [(0.0, 0.0), (base, 0.0), (top, Hh - 0.075), (0.0, Hh - 0.075)]
    p.loft([(-L / 2, y, z) for y, z in prof], [(L / 2, y, z) for y, z in prof], 'stone', C['stone'])
    p.box(-L / 2, L / 2, -0.02, top + 0.03, Hh - 0.075, Hh, 'conc', C['conc'])                      # coping
    t = (top - base) / (Hh - 0.075)
    def face(x, z): return (x, base + t * z, z), (0.0, 0.99, -t * 0.99)
    _weep_holes(p, M, face, L, Hh, -L / 2)
    p.col(-L / 2, L / 2, 0.0, base, 0, Hh)
    return p


def breast_wall(M, L=3.0, Hh=1.5):
    """Hill-side breast wall (SP:48 9.3.4 [read]): 1.5 m, front batter 1:3 leaning into the hill (+Y), top 0.5 [design], weep holes, face toward the road (-Y)."""
    C = M.C; p = Part('SM_HTS_Rd_BreastWall_L3_H1p5'); p.finish = dict(bevel=0.012, seg=1, subdiv=0.6, dirt=1.0)
    top = 0.5; base = top + Hh / 3.0
    prof = [(0.0, 0.0), (base, 0.0), (base, Hh), (Hh / 3.0, Hh)]
    p.loft([(-L / 2, y, z) for y, z in prof][::-1], [(L / 2, y, z) for y, z in prof][::-1], 'stone', C['stone'])
    def face(x, z): return (x, z / 3.0, z), (0.0, -0.95, 0.32)
    _weep_holes(p, M, face, L, Hh, -L / 2)
    p.col(-L / 2, L / 2, 0.0, base, 0, Hh)
    return p


def saucer_drain(M, L=4.0):
    """Cement saucer drain, 0.6 wide (SP:48 8.4.2.1-2 [read]), 0.15 deep [design]; below road level."""
    C = M.C; p = Part('SM_HTS_Rd_SaucerDrain_L4'); p.finish = dict(bevel=0.0, seg=1, subdiv=0.0, dirt=1.0)
    n = 8
    ys = [-0.3 + 0.6 * k / n for k in range(n + 1)]; zs = [-0.15 * (1 - (y / 0.3) ** 2) for y in ys]
    for k in range(n):
        p.face([(0, ys[k], zs[k]), (L, ys[k], zs[k]), (L, ys[k + 1], zs[k + 1]), (0, ys[k + 1], zs[k + 1])][::-1], 'conc', C['conc'])
    return p


# ------------------------------------------------------------------------------------------------ utilities
def mobile_tower(M):
    """Ground-based 4-leg lattice tower, 30 m, base 6 m -> top 1.5 m square, red / white aviation bands, 3 sector panels, 2 dishes, platform [design / mem]."""
    C = M.C; p = Part('SM_HTS_Rd_MobileTower_30'); p.finish = dict(bevel=0.0, seg=1, subdiv=0.0, dirt=0.5)
    Ht, b0, b1, nP = 30.0, 3.0, 0.75, 10
    def hw(z): return b0 + (b1 - b0) * z / Ht
    corners = [(1, 1), (-1, 1), (-1, -1), (1, -1)]
    for i in range(nP):
        za, zb = Ht * i / nP, Ht * (i + 1) / nP
        tint = C['red'] if (i // 1) % 2 == 0 else C['white']
        for sx, sy in corners: p.tube((sx * hw(za), sy * hw(za), za), (sx * hw(zb), sy * hw(zb), zb), 0.06 - 0.03 * i / nP, 6, 'paint', tint)
        for (ax, ay), (bx, by) in zip(corners, corners[1:] + corners[:1]):
            p.tube((ax * hw(za), ay * hw(za), za), (bx * hw(zb), by * hw(zb), zb), 0.025, 5, 'paint', tint)
            p.tube((bx * hw(za), by * hw(za), za), (ax * hw(zb), ay * hw(zb), zb), 0.025, 5, 'paint', tint)
            p.tube((ax * hw(zb), ay * hw(zb), zb), (bx * hw(zb), by * hw(zb), zb), 0.025, 5, 'paint', tint)
    for sx, sy in corners: p.box(sx * b0 - 0.4, sx * b0 + 0.4, sy * b0 - 0.4, sy * b0 + 0.4, -0.5, 0.3, 'conc', C['conc'])
    p.box(-1.2, 1.2, -1.2, 1.2, 27.0, 27.08, 'metal', C['galv'])                                      # platform
    for k in range(3):
        a = k * 2 * math.pi / 3; c = (1.25 * math.cos(a), 1.25 * math.sin(a))
        p.obox((c[0], c[1], 28.2), (0.15, 0.05, 0.65), ax=(math.cos(a + math.pi / 2), math.sin(a + math.pi / 2), 0), ay=(math.cos(a), math.sin(a), 0), mat='paint', tint=C['offwhite'])
    for a, z in ((0.6, 24.0), (2.4, 22.0)):
        c = (1.0 * math.cos(a), 1.0 * math.sin(a))
        p.tube((c[0], c[1], z), (c[0] + 0.25 * math.cos(a), c[1] + 0.25 * math.sin(a), z), 0.3, 16, 'paint', C['offwhite'])          # microwave dish
    p.tube((0, 0, 27.08), (0, 0, 30.0), 0.03, 6, 'metal', C['galv'])                                 # lightning rod
    p.col(-3.0, 3.0, -3.0, 3.0, 0, 3.0); p.col(-1.5, 1.5, -1.5, 1.5, 3.0, 30.0)
    return p


def water_tank(M):
    """Black rotomoulded roof tank 1000 L, ~1.08 dia x 1.25 tall [design], ribs, lid; no brand."""
    C = M.C; p = Part('SM_HTS_Rd_WaterTank_1000L'); p.finish = dict(bevel=0.0, seg=1, subdiv=0.0, dirt=0.6)
    p.cyl(0, 0, 0.0, 1.10, 0.54, 24, 'rubber', C['black'], cap_bot=True, r1=0.52)
    p.cyl(0, 0, 1.10, 1.22, 0.52, 24, 'rubber', C['black'], r1=0.22)
    p.cyl(0, 0, 1.22, 1.25, 0.20, 16, 'rubber', C['black'])
    for z in (0.3, 0.6, 0.9): D.ring(p, (0, 0, z), (0, 0, 1), 0.545, 0.015, 24, 4, 'rubber', C['black'])
    p.col(-0.54, 0.54, -0.54, 0.54, 0, 1.25)
    return p


def water_pipe(M):
    """Black HDPE pipe (63 mm [design]) lying along the road edge, slightly wavy, weighed with stones; 6 m, origin at the start."""
    C = M.C; p = Part('SM_HTS_Rd_WaterPipe_L6'); p.finish = None
    pts = [(6.0 * k / 12, 0.04 * math.sin(k * 1.3), 0.032 + 0.02 * abs(math.sin(k * 0.7))) for k in range(13)]
    for a, b in zip(pts, pts[1:]): p.tube(a, b, 0.0315, 10, 'rubber', C['black'], cap_a=False, cap_b=False)
    for x in (1.5, 4.2): p.box(x - 0.1, x + 0.1, -0.08, 0.1, 0.0, 0.12, 'stone', C['stone'])
    return p


# ------------------------------------------------------------------------------------------------ services, shelters, buildings [design]
def checkpost_hut(M):
    """Police / forest check-post hut 2.4 x 2.4 x 2.6 m, tin roof, window toward the road (-Y), board slot, two drums. The boom: re-use SM_HTS_Toll_Boom_* or the owned PoleBarrier."""
    C = M.C; p = Part('SM_HTS_Rd_CheckPost_Hut'); p.finish = dict(bevel=0.008, seg=1, subdiv=0.6, dirt=1.0)
    p.box(-1.3, 1.3, -1.3, 1.3, -0.1, 0.15, 'conc', C['conc'])
    p.box(-1.2, 1.2, -1.2, 1.2, 0.15, 2.6, 'paint', C['whitewash'], skip=('-y',))
    p.box(-1.2, 1.2, -1.2, -1.08, 0.15, 1.0, 'paint', C['whitewash']); p.box(-1.2, 1.2, -1.2, -1.08, 2.0, 2.6, 'paint', C['whitewash'])
    p.box(-1.2, -0.6, -1.2, -1.08, 1.0, 2.0, 'paint', C['whitewash']); p.box(0.6, 1.2, -1.2, -1.08, 1.0, 2.0, 'paint', C['whitewash'])
    p.box(-0.6, 0.6, -1.15, -1.13, 1.0, 2.0, 'glass', C['glass'])
    p.box(-1.21, 1.21, -1.21, 1.21, 0.15, 0.6, 'paint', C['blue'], skip=('+z', '-z'))
    p.loft([(-1.5, -1.5, 2.7), (1.5, -1.5, 2.7), (1.5, 1.5, 2.5), (-1.5, 1.5, 2.5)], [(-1.5, -1.5, 2.71), (1.5, -1.5, 2.71), (1.5, 1.5, 2.51), (-1.5, 1.5, 2.51)], 'roof', C['roof_grey'])
    p.box(-0.9, 0.9, -1.22, -1.20, 2.15, 2.45, 'display')
    for x in (1.8, 2.6):
        p.cyl(x, -1.6, 0.0, 0.88, 0.29, 16, 'paint', C['white']); p.cyl(x, -1.6, 0.25, 0.55, 0.292, 16, 'paint', C['red'], cap_top=False)
    p.col(-1.3, 1.3, -1.3, 1.3, 0, 2.7); p.col(1.5, 2.9, -1.9, -1.3, 0, 0.88)
    return p


def fruit_stall(M):
    """Seasonal fruit stall: table 1.8 x 0.9, crates of apples / oranges, a tarp canopy on poles [design]."""
    C = M.C; p = Part('SM_HTS_Rd_FruitStall'); p.finish = dict(bevel=0.005, seg=1, subdiv=0.0, dirt=0.8)
    p.box(-0.9, 0.9, -0.45, 0.45, 0.76, 0.80, 'paint', C['wood'])
    for sx in (-1, 1):
        for sy in (-1, 1): p.box(sx * 0.85 - 0.03, sx * 0.85 + 0.03, sy * 0.4 - 0.03, sy * 0.4 + 0.03, 0.0, 0.76, 'paint', C['wood'])
    for i, (x, fruit) in enumerate(((-0.55, C['red']), (0.0, C['orange']), (0.55, C['red']))):
        p.box(x - 0.25, x + 0.25, -0.18, 0.18, 0.80, 1.02, 'paint', C['wood'])
        for k in range(12):
            fx = x - 0.18 + (k % 4) * 0.12; fy = -0.1 + (k // 4) * 0.1
            p.cyl(fx, fy, 1.0, 1.06, 0.04, 8, 'paint', fruit, r1=0.025)
    for sx in (-1, 1): p.cyl(sx * 0.95, -0.5, 0.0, 2.2, 0.02, 6, 'paint', (0.62, 0.52, 0.30))
    p.loft([(-1.1, -0.7, 2.2), (1.1, -0.7, 2.2), (1.1, 0.7, 2.0), (-1.1, 0.7, 2.0)], [(-1.1, -0.7, 2.205), (1.1, -0.7, 2.205), (1.1, 0.7, 2.005), (-1.1, 0.7, 2.005)], 'paint', C['blue'])
    p.col(-0.9, 0.9, -0.45, 0.45, 0, 1.06)
    return p


def brake_water_point(M):
    """Brake-cooling water point on a long descent: pipe from a spring up the hill, standpipe with hose, cement trough, hand-painted 'WATER' board [design]."""
    C = M.C; p = Part('SM_HTS_Rd_BrakeWaterPoint'); p.finish = dict(bevel=0.006, seg=1, subdiv=0.0, dirt=1.0)
    p.box(-0.5, 0.5, 0.0, 0.6, 0.0, 0.5, 'conc', C['conc'])
    p.box(-0.42, 0.42, 0.08, 0.52, 0.38, 0.501, 'paint', (0.16, 0.22, 0.24))                      # water surface (dark)
    p.tube((0.0, 3.0, 0.4), (0.0, 0.7, 0.3), 0.02, 8, 'rubber', C['black']); p.tube((0.0, 0.7, 0.3), (0.0, 0.7, 1.2), 0.02, 8, 'metal', C['galv'])
    p.tube((0.0, 0.7, 1.2), (0.0, 0.5, 1.15), 0.02, 8, 'metal', C['galv'])
    for k in range(6):
        a = k * 1.05
        p.tube((0.25 + 0.12 * math.cos(a), 0.75, 0.5 + 0.12 * math.sin(a)), (0.25 + 0.12 * math.cos(a + 1.05), 0.75, 0.5 + 0.12 * math.sin(a + 1.05)), 0.012, 6, 'rubber', C['green'])
    p.box(-0.02, 0.02, -0.7, 0.1, 1.2, 1.6, 'paint', C['white'])
    cap, _ = M._fit_latin('WATER', 0.16, 0.7)
    H.add_text(p, 'WATER', (-0.021, -0.3, 1.32), (0.0, -1.0), cap, mat='inkb', align='center', raise_m=0.001)
    for y in (-0.6, 0.0): p.box(-0.02, 0.02, y - 0.02, y + 0.02, 0.0, 1.2, 'paint', C['wood'])
    p.col(-0.5, 0.5, 0.0, 0.6, 0, 0.5)
    return p


def waiting_shed(M):
    C = M.C; p = Part('SM_HTS_Rd_WaitingShed_Tin'); p.finish = dict(bevel=0.006, seg=1, subdiv=0.5, dirt=1.0)
    p.box(-1.6, 1.6, -1.1, 1.1, -0.1, 0.1, 'conc', C['conc'])
    for x in (-1.5, 1.5):
        for y in (-1.0, 1.0): p.cyl(x, y, 0.1, 2.4 if y < 0 else 2.2, 0.03, 8, 'metal', C['dgrey'])
    p.box(-1.5, 1.5, 0.98, 1.0, 0.1, 2.2, 'roof', C['roof_grey'])
    p.loft([(-1.7, -1.3, 2.42), (1.7, -1.3, 2.42), (1.7, 1.2, 2.18), (-1.7, 1.2, 2.18)], [(-1.7, -1.3, 2.43), (1.7, -1.3, 2.43), (1.7, 1.2, 2.19), (-1.7, 1.2, 2.19)], 'roof', C['roof_red'])
    p.box(-1.3, 1.3, 0.55, 0.9, 0.5, 0.54, 'paint', C['wood'])
    for x in (-1.1, 1.1): p.box(x - 0.03, x + 0.03, 0.6, 0.85, 0.1, 0.5, 'paint', C['wood'])
    p.col(-1.6, 1.6, -1.1, 1.1, -0.1, 0.1); p.col(-1.5, 1.5, 0.9, 1.0, 0, 2.2)
    return p


def chabutra(M):
    """Round stone platform round a village tree, 3.0 m dia, 0.5 m high, 0.8 m opening for the trunk [design]."""
    C = M.C; p = Part('SM_HTS_Rd_Chabutra'); p.finish = dict(bevel=0.012, seg=1, subdiv=0.0, dirt=1.0)
    n = 24; Ro, Ri, h = 1.5, 0.4, 0.5
    for k in range(n):
        a0, a1 = 2 * math.pi * k / n, 2 * math.pi * (k + 1) / n
        o0, o1 = (Ro * math.cos(a0), Ro * math.sin(a0)), (Ro * math.cos(a1), Ro * math.sin(a1)); i0, i1 = (Ri * math.cos(a0), Ri * math.sin(a0)), (Ri * math.cos(a1), Ri * math.sin(a1))
        p.face([(o0[0], o0[1], -0.1), (o1[0], o1[1], -0.1), (o1[0], o1[1], h), (o0[0], o0[1], h)], 'stone', C['stone'])
        p.face([(o0[0], o0[1], h), (o1[0], o1[1], h), (i1[0], i1[1], h), (i0[0], i0[1], h)], 'conc', C['conc'])
        p.face([(i1[0], i1[1], 0.0), (i0[0], i0[1], 0.0), (i0[0], i0[1], h), (i1[0], i1[1], h)], 'stone', C['stone'])
    p.col(-Ro, Ro, -Ro, Ro, 0, h)
    return p


def rcc_frame(M):
    """Half-built RCC house frame: 6 x 5 m, columns 0.23 x 0.30 on a 3 x 2.5 grid, first-floor slab at 3.0, column stubs with rebar above, part brick infill [design]."""
    C = M.C; p = Part('SM_HTS_Rd_RccFrame_2F'); p.finish = dict(bevel=0.008, seg=1, subdiv=0.6, dirt=1.0)
    xs, ys = (-3.0, 0.0, 3.0), (-2.5, 0.0, 2.5)
    p.box(-3.2, 3.2, -2.7, 2.7, -0.2, 0.3, 'conc', C['conc_d'])
    for x in xs:
        for y in ys:
            p.box(x - 0.115, x + 0.115, y - 0.15, y + 0.15, 0.3, 3.0, 'conc', C['conc'])
            p.box(x - 0.115, x + 0.115, y - 0.15, y + 0.15, 3.12, 3.9, 'conc', C['conc'])
            for dx in (-0.07, 0.07):
                for dy in (-0.1, 0.1): p.tube((x + dx, y + dy, 3.9), (x + dx * 1.3, y + dy * 1.2, 4.7), 0.006, 4, 'metal', (0.42, 0.25, 0.15))
    p.box(-3.2, 3.2, -2.7, 2.7, 3.0, 3.12, 'conc', C['conc'])
    p.box(-2.9, -0.1, 2.38, 2.6, 0.3, 2.9, 'paint', (0.62, 0.32, 0.22))                                  # brick infill (one bay)
    p.col(-3.2, 3.2, -2.7, 2.7, -0.2, 0.3); p.col(-3.2, 3.2, -2.7, 2.7, 3.0, 3.12)
    for x in xs:
        for y in ys: p.col(x - 0.115, x + 0.115, y - 0.15, y + 0.15, 0.3, 3.9)
    return p


def cowshed(M):
    """Kumaoni goth (cowshed): dry-stone walls 4 x 3 x 1.8 m, slate roof, plank door, hay stack [design]."""
    C = M.C; p = Part('SM_HTS_Rd_Cowshed'); p.finish = dict(bevel=0.012, seg=1, subdiv=0.6, dirt=1.0)
    p.box(-2.0, 2.0, -1.5, 1.5, 0.0, 1.8, 'stone', C['stone'], skip=('-y',))
    p.box(-2.0, -0.5, -1.5, -1.3, 0.0, 1.8, 'stone', C['stone']); p.box(0.5, 2.0, -1.5, -1.3, 0.0, 1.8, 'stone', C['stone']); p.box(-0.5, 0.5, -1.5, -1.3, 1.5, 1.8, 'stone', C['stone'])
    p.box(-0.5, 0.5, -1.42, -1.38, 0.0, 1.5, 'paint', C['wood'])
    for sy in (-1, 1):
        p.loft([(-2.3, sy * 1.8, 1.75), (2.3, sy * 1.8, 1.75), (2.3, sy * 1.8, 1.80), (-2.3, sy * 1.8, 1.80)][::sy], [(-2.3, 0, 2.55), (2.3, 0, 2.55), (2.3, 0, 2.60), (-2.3, 0, 2.60)][::sy], 'roof', C['roof_grey'])
    for sx in (-1, 1): p.face([(sx * 2.0, -1.5, 1.8), (sx * 2.0, 1.5, 1.8), (sx * 2.0, 0.0, 2.55)][::(-1 if sx < 0 else 1)], 'stone', C['stone'])
    p.cyl(2.8, 0.5, 0.0, 1.6, 0.6, 12, 'paint', (0.62, 0.55, 0.30), r1=0.15)                          # hay stack
    p.col(-2.0, 2.0, -1.5, 1.5, 0, 2.6)
    return p


def kumaoni_house(M):
    """Two-storey Kumaoni stone house facing the road (-Y): 8 x 5 m, 0.45 m stone walls, storeys 2.4 m, carved and ochre-painted wooden door / window frames (likhai),
    wooden balcony on the upper floor, slate gable roof at ~30 deg [design: photos]."""
    C = M.C; p = Part('SM_HTS_Rd_KumaoniHouse_A'); p.finish = dict(bevel=0.0, seg=1, subdiv=0.0, dirt=1.0)   # see parts_batch4.house
    W, Dp, F = 4.0, 2.5, 2.4
    ochre, red_trim = (0.70, 0.45, 0.16), (0.55, 0.12, 0.08)
    p.box(-W - 0.2, W + 0.2, -Dp - 0.4, Dp + 0.2, -0.3, 0.2, 'stone', C['stone_d'])                       # plinth + front terrace
    p.box(-W, W, -Dp + 0.45, Dp, 0.2, 0.2 + 2 * F, 'stone', C['stone'], skip=('-y',))
    # front wall with openings: ground door x 3 (cattle / store), upper: door to the balcony + 2 windows
    z0 = 0.2
    def wall_with(openings, za, zb):
        xs = sorted(openings)
        x = -W
        for (oa, ob, oza, ozb) in xs:
            p.box(x, oa, -Dp, -Dp + 0.45, za, zb, 'stone', C['stone'])
            p.box(oa, ob, -Dp, -Dp + 0.45, za, oza, 'stone', C['stone']) if oza > za else None
            p.box(oa, ob, -Dp, -Dp + 0.45, ozb, zb, 'stone', C['stone'])
            p.box(oa, ob, -Dp + 0.38, -Dp + 0.42, oza, ozb, 'paint', C['wood'])                          # leaf / shutter
            for (fa, fb) in ((oa - 0.12, oa), (ob, ob + 0.12)): p.box(fa, fb, -Dp - 0.03, -Dp + 0.05, oza, ozb + 0.12, 'paint', ochre)   # carved frame
            p.box(oa - 0.12, ob + 0.12, -Dp - 0.03, -Dp + 0.05, ozb, ozb + 0.12, 'paint', red_trim)
            x = ob
        p.box(x, W, -Dp, -Dp + 0.45, za, zb, 'stone', C['stone'])
    wall_with([(-3.0, -2.1, z0, z0 + 1.7), (-0.45, 0.45, z0, z0 + 1.7), (2.1, 3.0, z0, z0 + 1.7)], z0, z0 + F)
    wall_with([(-2.6, -1.9, z0 + F + 0.8, z0 + F + 1.6), (-0.45, 0.45, z0 + F, z0 + F + 1.9), (1.9, 2.6, z0 + F + 0.8, z0 + F + 1.6)], z0 + F, z0 + 2 * F)
    p.box(-W - 0.02, W + 0.02, -Dp - 0.02, Dp + 0.02, z0 + F - 0.1, z0 + F, 'conc', C['whitewash'], skip=('+z', '-z'))   # floor band
    p.box(-W + 0.3, W - 0.3, -Dp - 0.9, -Dp, z0 + F - 0.05, z0 + F + 0.05, 'paint', C['wood'])           # balcony floor (chhaj), cantilevered on the upper floor
    for k in range(5): x = -W + 0.5 + k * (2 * W - 1.0) / 4; p.box(x - 0.08, x + 0.08, -Dp - 0.9, -Dp, z0 + F - 0.35, z0 + F - 0.05, 'paint', C['wood'])   # carved brackets under it
    p.box(-W + 0.3, W - 0.3, -Dp - 0.92, -Dp - 0.86, z0 + F + 0.85, z0 + F + 0.92, 'paint', ochre)          # hand rail
    nb = int((2 * W - 0.6) / 0.15)
    for k in range(nb + 1): x = -W + 0.3 + k * (2 * W - 0.6) / nb; p.box(x - 0.022, x + 0.022, -Dp - 0.90, -Dp - 0.87, z0 + F + 0.05, z0 + F + 0.85, 'paint', C['wood'])   # balusters
    for k in range(5): x = -W + 0.35 + k * (2 * W - 0.7) / 4; p.box(x - 0.06, x + 0.06, -Dp - 0.90, -Dp - 0.78, z0 + F + 0.05, z0 + 2 * F, 'paint', C['wood'])   # upper-floor posts to the eaves
    rz = z0 + 2 * F; ridge = rz + (Dp + 0.6) * math.tan(math.radians(30))
    for sy in (-1, 1):
        p.loft([(-W - 0.5, sy * (Dp + 1.2 if sy < 0 else Dp + 0.6), rz - 0.1), (W + 0.5, sy * (Dp + 1.2 if sy < 0 else Dp + 0.6), rz - 0.1), (W + 0.5, sy * (Dp + 1.2 if sy < 0 else Dp + 0.6), rz - 0.04), (-W - 0.5, sy * (Dp + 1.2 if sy < 0 else Dp + 0.6), rz - 0.04)][::sy],
               [(-W - 0.5, 0.0, ridge), (W + 0.5, 0.0, ridge), (W + 0.5, 0.0, ridge + 0.06), (-W - 0.5, 0.0, ridge + 0.06)][::sy], 'roof', C['roof_grey'])
    for sx in (-1, 1): p.face([(sx * W, -Dp, rz), (sx * W, Dp, rz), (sx * W, 0.0, ridge - 0.1)][::(-1 if sx < 0 else 1)], 'stone', C['stone'])
    p.box(-W, W, -Dp + 0.45, Dp, rz - 0.01, rz, 'stone', C['stone_d'], skip=('-z',))
    p.col(-W, W, -Dp, Dp, 0, rz); p.col(-W - 0.2, W + 0.2, -Dp - 0.4, Dp + 0.2, -0.3, 0.2)
    return p


def prayer_flags(M):
    """String of 25 prayer flags (blue, white, red, green, yellow) between two 3.5 m poles 10 m apart, sag 0.6 m [design]. Origin = first pole."""
    C = M.C; p = Part('SM_HTS_Rd_PrayerFlags_L10'); p.finish = None
    cols = [C['blue'], C['white'], C['red'], C['green'], C['yellow']]
    for x in (0.0, 10.0): p.cyl(x, 0, -0.3, 3.5, 0.025, 8, 'paint', (0.62, 0.52, 0.30))
    pts = [(10.0 * k / 25, 0.0, 3.4 - 4 * 0.6 * (k / 25) * (1 - k / 25)) for k in range(26)]
    for a, b in zip(pts, pts[1:]): p.tube(a, b, 0.003, 4, 'metal', C['dgrey'], cap_a=False, cap_b=False)
    for k in range(1, 25):
        x, _, z = pts[k]
        q = [(x - 0.11, 0.002, z), (x + 0.11, 0.002, z), (x + 0.11, 0.002, z - 0.24), (x - 0.11, 0.002, z - 0.24)]
        p.face(q, 'paint', cols[k % 5]); p.face([(a, -0.002, c) for a, _, c in reversed(q)], 'paint', cols[k % 5])
    return p


def memorial_stone(M):
    C = M.C; p = Part('SM_HTS_Rd_MemorialStone'); p.finish = dict(bevel=0.01, seg=1, subdiv=0.0, dirt=1.0)
    p.box(-0.3, 0.3, -0.2, 0.2, -0.1, 0.12, 'conc', C['conc'])
    p.box(-0.2, 0.2, -0.08, 0.08, 0.12, 0.70, 'paint', C['whitewash'])
    p.box(-0.2, 0.2, -0.08, 0.08, 0.70, 0.76, 'paint', C['whitewash'])
    p.box(-0.10, 0.10, -0.082, -0.08, 0.40, 0.58, 'paint', C['dgrey'])                              # small engraved plaque
    for k in range(5): p.cyl(-0.16 + 0.08 * k, -0.14, 0.12, 0.16, 0.03, 8, 'paint', C['orange'])    # marigolds
    p.col(-0.3, 0.3, -0.2, 0.2, 0, 0.76)
    return p


def naula(M):
    """Kumaoni naula (stepped spring tank): stone chamber 1.8 x 1.6 m, pyramidal slate roof, low opening toward the path (-Y), steps down to the water [design: photos]."""
    C = M.C; p = Part('SM_HTS_Rd_Naula'); p.finish = dict(bevel=0.012, seg=1, subdiv=0.6, dirt=1.0)
    w, d, h = 0.9, 0.8, 1.5
    p.box(-w, w, -d, d, -0.6, 0.0, 'stone', C['stone_d'], skip=('+z',))
    p.box(-w, w, d - 0.3, d, 0.0, h, 'stone', C['stone'])
    for sx in (-1, 1): p.box(min(sx * w, sx * (w - 0.3)), max(sx * w, sx * (w - 0.3)), -d, d - 0.3, 0.0, h, 'stone', C['stone'])
    p.box(-w + 0.3, w - 0.3, -d, -d + 0.3, 1.1, h, 'stone', C['stone'])                              # lintel wall
    for k in range(3): p.box(-w + 0.3, w - 0.3, -d + 0.3 * k, -d + 0.3 * (k + 1), -0.15 * (k + 1), -0.15 * k, 'stone', C['stone_d'], skip=('-z',))   # steps down
    p.box(-w + 0.3, w - 0.3, 0.1, d - 0.3, -0.45, -0.44, 'paint', (0.14, 0.20, 0.22))              # water
    p.loft([(-w - 0.15, -d - 0.15, h), (w + 0.15, -d - 0.15, h), (w + 0.15, d + 0.15, h), (-w - 0.15, d + 0.15, h)], [(-0.12, -0.12, h + 0.8), (0.12, -0.12, h + 0.8), (0.12, 0.12, h + 0.8), (-0.12, 0.12, h + 0.8)], 'roof', C['roof_grey'])
    p.cyl(0, 0, h + 0.8, h + 0.95, 0.08, 8, 'stone', C['stone'], r1=0.0)
    p.col(-w, w, -d, d, 0, h + 0.8)
    return p


def standpost(M):
    C = M.C; p = Part('SM_HTS_Rd_Standpost'); p.finish = dict(bevel=0.006, seg=1, subdiv=0.0, dirt=1.0)
    p.box(-0.5, 0.5, -0.5, 0.5, -0.05, 0.10, 'conc', C['conc']); p.box(-0.5, 0.5, -0.5, -0.45, 0.10, 0.16, 'conc', C['conc'])
    p.cyl(0, 0.3, 0.10, 0.95, 0.024, 10, 'metal', C['galv']); p.tube((0, 0.3, 0.9), (0, 0.15, 0.9), 0.016, 8, 'metal', C['galv'])
    p.box(-0.03, 0.03, 0.12, 0.17, 0.86, 0.93, 'metal', C['steel'])
    p.col(-0.5, 0.5, -0.5, 0.5, 0, 0.16); p.col(-0.03, 0.03, 0.27, 0.33, 0, 0.95)
    return p


def debris_landslide(M):
    """Fresh slide debris across the verge and half a lane: mud mound 6 x 4 x 1.2 m with boulders [design]. Origin on the road surface at the toe."""
    C = M.C; p = Part('SM_HTS_Rd_Debris_Landslide'); p.finish = dict(bevel=0.0, seg=1, subdiv=0.0, dirt=0.4)
    rng = random.Random(11); n = 24; mud = (0.36, 0.27, 0.18)
    rings = [(3.0, 2.0, 0.0), (2.6, 1.7, 0.4), (1.9, 1.2, 0.85), (0.9, 0.6, 1.2)]
    prev = None
    for a, b, z in rings:
        ring = [(a * math.cos(2 * math.pi * k / n) * (0.85 + 0.3 * rng.random()), b * math.sin(2 * math.pi * k / n) * (0.85 + 0.3 * rng.random()) + 0.8, z) for k in range(n)]
        if prev: p.loft(prev, ring, 'stone', mud, cap_top=False, cap_bot=False)
        prev = ring
    p.face(prev, 'stone', mud)
    for k in range(10):
        x = -2.4 + 4.8 * rng.random(); y = -0.6 + 2.6 * rng.random(); s = 0.2 + 0.35 * rng.random()
        p.obox((x, y, s * 0.6), (s, s * 0.8, s * 0.7), ax=(math.cos(k), math.sin(k), 0), ay=(-math.sin(k), math.cos(k), 0), mat='stone', tint=C['stone_d'])
    p.col(-2.5, 2.5, -1.0, 2.6, 0, 1.0)
    return p


def log_pine(M):
    C = M.C; p = Part('SM_HTS_Rd_Log_Pine'); p.finish = dict(bevel=0.0, seg=1, subdiv=0.0, dirt=0.6)
    bark = (0.30, 0.20, 0.13)
    p.tube((-4.0, 0, 0.2), (4.0, 0.3, 0.1), 0.2, 12, 'paint', bark, r1=0.1)
    for k in range(5): x = -2.5 + k * 1.4; p.tube((x, 0.02 * k, 0.2), (x + 0.3, 0.45 * (1 if k % 2 else -1), 0.35), 0.03, 6, 'paint', bark)
    p.col(-4.0, 4.0, -0.2, 0.5, 0, 0.4)
    return p


def tar_boiler(M):
    """Road-works tar boiler: a 200 L drum (0.58 dia x 0.88 [mem]) on a two-wheel frame over a firebox, chimney, soot [design]."""
    C = M.C; p = Part('SM_HTS_Rd_TarBoiler'); p.finish = dict(bevel=0.0, seg=1, subdiv=0.0, dirt=1.0)
    p.box(-0.6, 0.6, -0.45, 0.45, 0.25, 0.75, 'metal', C['black'])
    p.tube((-0.44, 0, 1.05), (0.44, 0, 1.05), 0.29, 18, 'metal', C['black'])
    for sy in (-1, 1): D.ring(p, (0.0, sy * 0.52, 0.30), (0, 1, 0), 0.26, 0.05, 18, 6, 'rubber', C['black'])
    p.cyl(0.45, 0.3, 0.75, 1.9, 0.06, 10, 'metal', C['dgrey'])
    p.tube((-0.6, 0, 0.6), (-1.4, 0, 0.5), 0.025, 8, 'metal', C['dgrey'])
    p.col(-0.6, 0.6, -0.55, 0.55, 0, 1.35)
    return p


def labour_tent(M):
    """Road gang tent: blue tarp ridge tent 3 x 2 x 1.8 m on bamboo [design]."""
    C = M.C; p = Part('SM_HTS_Rd_LabourTent'); p.finish = dict(bevel=0.0, seg=1, subdiv=0.0, dirt=0.8)
    for sy in (-1, 1): p.loft([(-1.5, sy * 1.0, 0.0), (1.5, sy * 1.0, 0.0), (1.5, sy * 1.0, 0.01), (-1.5, sy * 1.0, 0.01)][::sy], [(-1.5, 0, 1.8), (1.5, 0, 1.8), (1.5, 0, 1.81), (-1.5, 0, 1.81)][::sy], 'paint', C['blue'])
    p.face([(1.5, -1.0, 0.0), (1.5, 1.0, 0.0), (1.5, 0.0, 1.8)], 'paint', C['blue'])
    for x in (-1.55, 1.55): p.cyl(x, 0, 0.0, 1.9, 0.025, 6, 'paint', (0.62, 0.52, 0.30))
    p.col(-1.5, 1.5, -1.0, 1.0, 0, 1.8)
    return p


def bailey_panel(M):
    """Bailey panel: pin centres 3.048 m long x 1.448 m high (S27 [read]); chords of two channels, verticals, diagonals, male / female lugs [shape from memory]."""
    C = M.C; p = Part('SM_HTS_Rd_BaileyPanel'); p.finish = dict(bevel=0.0, seg=1, subdiv=0.0, dirt=0.7)
    L, Hc = 3.048, 1.448; z0 = 0.05; z1 = z0 + Hc
    for z in (z0, z1):
        for sy in (-1, 1): D.channel(p, (0.0, sy * 0.05, z), (L, sy * 0.05, z), depth=0.10, fw=0.05, tw=0.006, tf=0.008, mat='paint', tint=C['dgreen'], up=(0, 0, 1))
    for x in (0.0, L / 4, L / 2, 3 * L / 4, L):
        p.box(x - 0.04, x + 0.04, -0.03, 0.03, z0, z1, 'paint', C['dgreen'])
    for a, b in ((0.0, L / 2), (L, L / 2)):
        p.tube((a, 0, z1 - 0.05), (b, 0, z0 + 0.05), 0.03, 6, 'paint', C['dgreen']); p.tube((a, 0, z0 + 0.05), (b, 0, z1 - 0.05), 0.03, 6, 'paint', C['dgreen'])
    for z in (z0, z1):
        p.box(-0.05, 0.0, -0.02, 0.02, z - 0.04, z + 0.04, 'paint', C['dgreen']); p.box(L, L + 0.05, -0.04, 0.04, z - 0.04, z + 0.04, 'paint', C['dgreen'])
    p.col(-0.05, L + 0.05, -0.1, 0.1, 0, z1 + 0.05)
    return p


def lamp_tube(M):
    """1.2 m tube-light batten (T8 1200 mm [mem]) for shop / dhaba fronts; lens slot M_HTS_Infra_Lamp_White (the game switches it)."""
    C = M.C; p = Part('SM_HTS_Rd_Lamp_TubeLight'); p.finish = None
    p.box(-0.62, 0.62, -0.03, 0.03, -0.04, 0.0, 'metal', C['white'])
    p.tube((-0.6, 0, -0.06), (0.6, 0, -0.06), 0.013, 10, 'white', None)
    return p


def lamp_bulb(M):
    C = M.C; p = Part('SM_HTS_Rd_Lamp_Bulb'); p.finish = None
    p.tube((0, 0, 0.3), (0, 0, 0.08), 0.004, 5, 'rubber', C['black']); p.cyl(0, 0, 0.05, 0.09, 0.018, 10, 'rubber', C['black'])
    p.cyl(0, 0, -0.02, 0.05, 0.03, 12, 'white', None, cap_bot=True, r1=0.02)
    return p


# ------------------------------------------------------------------------------------------------
def add_all(A, M):
    for nm, fn in (('MenAtWork', s_men_at_work), ('Gravel', s_gravel), ('Slippery', s_slippery), ('SpeedBreaker', s_speed_breaker), ('School', s_school),
                   ('Cattle', s_cattle), ('NarrowBridge', s_narrow_bridge), ('SteepUp', s_steep_up)):
        A(M.triangle_plate('SM_HTS_Rd_SignW_' + nm, fn(M)), 'sign', 'IRC:67 600 triangle; pictogram traced from memory of the figure [design]')
    for n in (20, 30, 40): A(M.circle_plate('SM_HTS_Rd_SignM_Speed%d' % n, c_speed(M, n)), 'sign', 'speed limit')
    A(M.circle_plate('SM_HTS_Rd_SignM_NoEntry', c_no_entry(M)), 'sign'); A(M.circle_plate('SM_HTS_Rd_SignM_NoParking', c_no_parking(M)), 'sign')
    A(M.circle_plate('SM_HTS_Rd_SignM_NoTrucks', c_no_trucks(M)), 'sign'); A(M.circle_plate('SM_HTS_Rd_SignM_Height4p5', c_height(M, '4.5 m')), 'sign')
    A(conc_barrier(M, 3), 'barrier'); A(conc_barrier(M, 6), 'barrier'); A(conc_barrier_end(M), 'barrier', 'end ramp toward -X')
    A(pipe_railing(M), 'barrier', 'origin = first post; next piece at x + 3'); A(kerb(M), 'barrier'); A(kerb(M, True), 'barrier')
    A(fence_barbed(M), 'barrier'); A(fence_bamboo(M), 'barrier')
    A(gabion(M), 'wall'); A(retaining_wall(M), 'wall'); A(breast_wall(M), 'wall'); A(saucer_drain(M), 'drain')
    A(mobile_tower(M), 'utility'); A(water_tank(M), 'utility'); A(water_pipe(M), 'utility')
    A(checkpost_hut(M), 'shelter', 'boom: re-use SM_HTS_Toll_Boom_* / owned PoleBarrier'); A(fruit_stall(M), 'shop'); A(brake_water_point(M), 'shop')
    A(waiting_shed(M), 'shelter'); A(chabutra(M), 'shelter')
    A(rcc_frame(M), 'building'); A(cowshed(M), 'building'); A(kumaoni_house(M), 'building')
    A(prayer_flags(M), 'shrine'); A(memorial_stone(M), 'shrine'); A(naula(M), 'water'); A(standpost(M), 'water')
    A(debris_landslide(M), 'hazard'); A(log_pine(M), 'hazard'); A(tar_boiler(M), 'works'); A(labour_tent(M), 'works')
    A(bailey_panel(M), 'bridge'); A(lamp_tube(M), 'light'); A(lamp_bulb(M), 'light')
