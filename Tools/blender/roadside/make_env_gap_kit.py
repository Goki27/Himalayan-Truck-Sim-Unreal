"""Roadside kit, env gap batch 1 (Blender, headless, no render):
  "C:/Program Files/Blender Foundation/Blender 5.2/blender.exe" -b --factory-startup --python make_env_gap_kit.py -- <out_dir>
Writes SM_HTS_Rd_*.fbx (+ UCX_ collision) and roadside_kit_manifest.json. Tests: check_env_gap_kit.py (run_tests.sh).
Uses the project's kit library (Tools/blender/hts_infra.py: materials M_HTS_Infra_*, vertex-colour tints, detail pass, FBX call) so the pieces import like the toll / station kits.

Numbers: D:/HimalayanTruckSim_UE/claude_temp/env_gap/research/standards.md (S1 IRC:67-2012, S3 IRC:35-2015, S4 IRC:8-1980, S5 IRC:26-1967, S6 IRC:25-1967, S7 IRC:79-2019,
S8 IRC:SP:73-2018, S9 IRC:119-2015, S10 IRC:SP:48-1998). "design" = no code number found, our value.
CONVENTIONS (hts_infra): 1 unit = 1 m, travel +X, left of the driver +Y, Z up, origin on the ground. Signs and stones face the oncoming driver (-X).
Barriers, parapets, drains: road side -Y, valley / outer side +Y (yaw 180 for the other side of the road).
Sign plates are modelled in the frame of their post (post axis at x = y = 0, lowest plate edge 2.0 m above the road, IRC:67 cl.4.3): place plate and post with the same transform."""
import bpy, math, os, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = next((p for p in (os.path.normpath(os.path.join(HERE, '..')), os.path.normpath(os.path.join(HERE, '..', '..', 'HimalayanTruckSim', 'Tools', 'blender'))) if os.path.exists(os.path.join(p, 'hts_infra.py'))), None)   # Tools/blender/roadside in the repo, or assets/env_gap
sys.path.insert(0, TOOLS)
import hts_infra as H
import hts_detail as D
from hts_infra import C, Part, Kit
import bmesh

_build_orig = getattr(Part, '_hts_build_orig', Part.build)


def _build_triangulated(self):
    """Part.build + n-gons (> 4 corners) cut into triangles in Blender: concave glyph / pictogram polygons and bevel corners came out as shards after the UE
    import (frames 30 Oct). Beauty fill keeps the loop data (vertex colour, UV). Only for this kit's process; hts_infra itself is unchanged."""
    me = _build_orig(self)
    bm = bmesh.new(); bm.from_mesh(me)
    for _ in range(2): bmesh.ops.dissolve_degenerate(bm, dist=0.0011, edges=bm.edges[:])         # zero-area faces and sub-mm edges (cone tips, touching boxes, bevel corners) render as shards on Nanite
    ng = [f for f in bm.faces if len(f.verts) > 4]
    if ng: bmesh.ops.triangulate(bm, faces=ng, quad_method='BEAUTY', ngon_method='BEAUTY')
    bm.to_mesh(me); bm.free(); me.update()
    return me


Part._hts_build_orig = _build_orig
Part.build = _build_triangulated

TEX_DIR = os.path.normpath(os.path.join(TOOLS, '..', '..', 'Data', 'Furniture', 'InfraTextures'))   # the shared sets (read, never regenerated here)
C = dict(C, green_sh=(0.02, 0.42, 0.10), whitewash=(0.88, 0.88, 0.84), mortar=(0.62, 0.60, 0.56), galv=(0.66, 0.68, 0.70))

SIGN_Z0 = 2.0          # lowest plate edge above the road (IRC:67 cl.4.3: 2.0 min, 2.5 max)
PLATE_X = -0.045       # plate front plane in the post frame (post 76.1 mm OD, plate in front of it)
POST_R = 0.038         # 65 NB GI pipe, OD 76.1 mm [mem: IRC:67 gives no diameter]
LAYOUT = dict(
    wbeam_post_pitch=2.0, wbeam_min_run_m=50.0, wbeam_on_curves_r_le=450.0, wbeam_beyond_curve_m=20.0,            # IRC:119 4.6 / 4.9, SP:73 9.7.1
    parapet_block_m=[2.0, 3.0, 4.0], parapet_gap_m=[0.6, 1.0],                                                     # SP:48 9.4.1
    km_stone_side='left from the starting station, beyond the shoulder, clear of the drain', hm_stones_m=[200, 400, 600, 800],   # IRC:8, IRC:26
    delineator_spacing_by_radius={30: 6, 50: 8, 100: 12, 200: 20, 300: 25}, delineator_straight_m=[50, 70],       # IRC:79 Table 1, cl.3.10
    chevron_spacing_by_radius={50: 15, 100: 20, 200: 30, 300: 45, 400: 60, 500: 70}, chevron_before_curve={50: 30, 100: 40, 200: 60, 300: 90},   # IRC:67 Table 15.3
    warning_sign_ahead_m=45.0, sign_lateral_m=[0.6, 3.0], sign_bottom_z=SIGN_Z0,                                  # IRC:67 Table 15.1, cl.4.2, 4.3
    cross_drains_per_km=[8, 10], cross_drain_before_hairpin_m=20.0,                                                # SP:48 8.4.2.4, IRC:52 6.10.5
)


# ------------------------------------------------------------------------------------------------ small helpers
def banded_cyl(p, r, z0, z1, band, first, second, segs=12, mat='paint'):
    """A round post painted in bands of `band` m from z0 up, starting with `first` (IRC:67 cl.8.2: 250 mm, lowest band black)."""
    z = z0; k = 0
    while z < z1 - 1e-6:
        zb = min(z1, z + band)
        p.cyl(0, 0, z, zb, r, segs, mat, first if k % 2 == 0 else second, cap_top=(zb >= z1 - 1e-6), cap_bot=False)
        z = zb; k += 1


def banded_box(p, hx, hy, z0, z1, band, first, second, mat='paint'):
    z = z0; k = 0
    while z < z1 - 1e-6:
        zb = min(z1, z + band)
        p.box(-hx, hx, -hy, hy, z, zb, mat, first if k % 2 == 0 else second, skip=(() if zb >= z1 - 1e-6 else ('+z',)) + (('-z',) if z > z0 else ()))
        z = zb; k += 1


def _area(pts): return 0.5 * sum(pts[i][0] * pts[(i + 1) % len(pts)][1] - pts[(i + 1) % len(pts)][0] * pts[i][1] for i in range(len(pts)))


def uvface(p, pts, x, mat, tint=None):
    """A flat polygon on a sign face looking at -X. pts in (u, v): u = the viewer's right (= -Y), v = up (= Z)."""
    if _area(pts) < 0: pts = pts[::-1]
    p.face([(x, -u, v) for u, v in pts], mat, tint, uvs=[(u, v) for u, v in pts])


def stroke(p, pts, w, x, mat='inkb', tint=None, arrow=None, ah=0.045, aw=0.042):
    """A thick polyline (round joints) on a sign face; arrow head at the end if arrow."""
    for a, b in zip(pts, pts[1:]):
        du, dv = b[0] - a[0], b[1] - a[1]; L = math.hypot(du, dv)
        if L < 1e-9: continue
        nu, nv = -dv / L * w / 2, du / L * w / 2
        uvface(p, [(a[0] + nu, a[1] + nv), (a[0] - nu, a[1] - nv), (b[0] - nu, b[1] - nv), (b[0] + nu, b[1] + nv)], x, mat, tint)
    for c in pts[1:-1]:
        uvface(p, [(c[0] + w / 2 * math.cos(k * math.pi / 4), c[1] + w / 2 * math.sin(k * math.pi / 4)) for k in range(8)], x, mat, tint)
    if arrow:
        a, b = pts[-2], pts[-1]; du, dv = b[0] - a[0], b[1] - a[1]; L = math.hypot(du, dv); du, dv = du / L, dv / L
        uvface(p, [(b[0] + du * ah, b[1] + dv * ah), (b[0] - dv * aw, b[1] + du * aw), (b[0] + dv * aw, b[1] - du * aw)], x, mat, tint)


def arc(cu, cv, r, a0, a1, n=10):
    return [(cu + r * math.cos(math.radians(a0 + (a1 - a0) * k / n)), cv + r * math.sin(math.radians(a0 + (a1 - a0) * k / n))) for k in range(n + 1)]


def mirror_u(pts): return [(-u, v) for u, v in pts]


def clip_rect(poly, u0, u1, v0, v1):
    """Sutherland-Hodgman clip of a convex polygon to a rectangle (hazard stripes)."""
    def clip(pts, inside, cut):
        out = []
        for i in range(len(pts)):
            a, b = pts[i - 1], pts[i]
            if inside(b):
                if not inside(a): out.append(cut(a, b))
                out.append(b)
            elif inside(a): out.append(cut(a, b))
        return out
    def cu(val):
        return lambda a, b: (val, a[1] + (b[1] - a[1]) * (val - a[0]) / (b[0] - a[0]))
    def cv(val):
        return lambda a, b: (a[0] + (b[0] - a[0]) * (val - a[1]) / (b[1] - a[1]), val)
    for inside, cut in ((lambda q: q[0] >= u0, cu(u0)), (lambda q: q[0] <= u1, cu(u1)), (lambda q: q[1] >= v0, cv(v0)), (lambda q: q[1] <= v1, cv(v1))):
        poly = clip(poly, inside, cut)
        if not poly: break
    return poly


def plate_back(p, outline_uv, x_front, thick=0.002):
    """Aluminium plate: front face is drawn by the caller; this makes the back (bare metal) and the rim."""
    xb = x_front + thick
    o = outline_uv if _area(outline_uv) > 0 else outline_uv[::-1]
    p.face([(xb, -u, v) for u, v in o][::-1], 'metal', C['galv'])                        # back looks at +X
    for (ua, va), (ub, vb) in zip(o, o[1:] + o[:1]):
        p.face([(x_front, -ua, va), (x_front, -ub, vb), (xb, -ub, vb), (xb, -ua, va)][::-1], 'metal', C['galv'])


def clamps(p, z_list, x_plate_back):
    """Two clamp brackets from the plate back round the post (post axis x = y = 0)."""
    for z in z_list:
        p.box(x_plate_back, -POST_R + 0.004, -0.05, 0.05, z - 0.025, z + 0.025, 'metal', C['galv'])               # stiffener strip on the plate back
        D.ring(p, (0, 0, z), (0, 0, 1), POST_R + 0.006, 0.006, 12, 4, 'metal', C['galv'])                        # U-bolt round the post
        for yb in (-0.03, 0.03): p.bolt((x_plate_back + 0.004, yb, z), (1, 0, 0), 0.008, 0.007)


# ------------------------------------------------------------------------------------------------ km, 200 m and boundary stones (IRC:8-1980 plates 1-3, IRC:26-1967, IRC:25-1967)
def km_stone(name, body_w, body_t, plinth_h, body_h, dome_r, dome_tint, flat=False):
    """Body white, dome coloured, plinth concrete; broad faces look along X (stone at right angles to the centre line). Plinth set-off 10 mm a side;
    the plinth runs 0.30 m into the ground so the stone sits on uneven verges."""
    p = Part(name); p.finish = dict(bevel=0.004, seg=1, subdiv=0.25, dirt=0.45)
    ht, hw = body_t / 2, body_w / 2
    p.box(-ht - 0.01, ht + 0.01, -hw - 0.01, hw + 0.01, -0.30, plinth_h, 'conc', C['conc'])
    p.box(-ht, ht, -hw, hw, plinth_h, plinth_h + body_h, 'paint', C['white'], skip=('-z',) + (() if flat else ('+z',)))
    if not flat:
        n = 16
        prof = [(dome_r * math.cos(math.pi * k / n), dome_r * math.sin(math.pi * k / n)) for k in range(n + 1)]
        p.sweep(prof, (-ht, 0, plinth_h + body_h), (ht, 0, plinth_h + body_h), up=(0, 0, 1), mat='paint', tint=dome_tint)
    p.col(-ht - 0.01, ht + 0.01, -hw - 0.01, hw + 0.01, 0, plinth_h + body_h + (0 if flat else dome_r))
    return p


def hm_stone():
    """200 m stone (IRC:26): slab 100 mm thick, white with the black numeral (2 / 4 / 6 / 8, 80 mm) put on by the placer. Outline: design 0.30 x 0.55."""
    p = Part('SM_HTS_Rd_HmStone'); p.finish = dict(bevel=0.004, seg=1, subdiv=0.25, dirt=0.45)
    p.box(-0.05, 0.05, -0.15, 0.15, -0.60, 0.47, 'paint', C['white'])
    p.sweep([(0.15 * math.cos(math.pi * k / 10), 0.08 * math.sin(math.pi * k / 10)) for k in range(11)], (-0.05, 0, 0.47), (0.05, 0, 0.47), mat='paint', tint=C['white'])
    p.col(-0.05, 0.05, -0.15, 0.15, 0, 0.55)
    return p


def boundary_stone():
    """Road-land boundary stone (IRC:25): 150 mm square, 300 mm above ground, 600 mm buried; whitewashed, "RB" by the placer."""
    p = Part('SM_HTS_Rd_BoundaryStone'); p.finish = dict(bevel=0.006, seg=1, subdiv=0.25, dirt=0.6)
    p.box(-0.075, 0.075, -0.075, 0.075, -0.60, 0.30, 'paint', C['whitewash'])
    p.col(-0.075, 0.075, -0.075, 0.075, 0, 0.30)
    return p


# ------------------------------------------------------------------------------------------------ delineators (IRC:79-2019, SP:73 9.4.1)
def delineator_steel():
    """Roadway indicator: circular MS post 1.0 m (NH), black paint and white retro-reflective bands about 150 mm, reflector panel on both faces near the top."""
    p = Part('SM_HTS_Rd_Delineator_Steel'); p.finish = dict(bevel=0.002, seg=1, subdiv=0.3, dirt=0.5)
    p.box(-0.10, 0.10, -0.10, 0.10, -0.25, 0.0, 'conc', C['conc'], skip=('+z',))        # anchor block, buried (200-300 mm base anchored)
    banded_cyl(p, 0.05, -0.05, 1.0, 0.15, C['black'], C['white'])
    for sx in (-1, 1):
        p.box(sx * 0.051 - 0.001, sx * 0.051 + 0.001, -0.035, 0.035, 0.80, 0.95, 'paint', C['white'])           # reflector sheeting front / back (white on the back on sharp curves, cl.3.4)
    p.col(-0.05, 0.05, -0.05, 0.05, 0, 1.0)
    return p


def delineator_conc():
    """Concrete delineator allowed on hill / low-volume roads (IRC:79 cl.3.1): 0.15 m square, 0.9 m, whitewashed with black bands, reflector."""
    p = Part('SM_HTS_Rd_Delineator_Conc'); p.finish = dict(bevel=0.006, seg=1, subdiv=0.3, dirt=0.6)
    p.box(-0.075, 0.075, -0.075, 0.075, -0.30, 0.0, 'conc', C['conc'], skip=('+z',))
    banded_box(p, 0.075, 0.075, 0.0, 0.90, 0.15, C['black'], C['whitewash'])
    for sx in (-1, 1): p.box(sx * 0.076 - 0.001, sx * 0.076 + 0.001, -0.04, 0.04, 0.72, 0.84, 'paint', C['white'])
    p.col(-0.075, 0.075, -0.075, 0.075, 0, 0.90)
    return p


def delineator_parapet():
    """Indicator on top of a parapet (IRC:79 cl.3.6, 3.8 'on hills: on the parapet'): design 0.08 m square stub, 0.30 m, black / white, reflector. Origin = parapet top."""
    p = Part('SM_HTS_Rd_Delineator_Parapet'); p.finish = dict(bevel=0.003, seg=1, subdiv=0.3, dirt=0.5)
    banded_box(p, 0.04, 0.04, 0.0, 0.30, 0.10, C['black'], C['white'])
    for sx in (-1, 1): p.box(sx * 0.041 - 0.001, sx * 0.041 + 0.001, -0.03, 0.03, 0.19, 0.28, 'paint', C['white'])
    return p


# ------------------------------------------------------------------------------------------------ signs (IRC:67-2012)
def sign_post():
    """GI pipe post, 250 mm black / white bands, lowest black (cl.8.2), concrete footing; one plate of <= 0.9 m2 per post (cl.7.1)."""
    p = Part('SM_HTS_Rd_SignPost_H2p6'); p.finish = dict(bevel=0.002, seg=1, subdiv=0.3, dirt=0.5)
    p.box(-0.15, 0.15, -0.15, 0.15, -0.60, 0.02, 'conc', C['conc'])
    banded_cyl(p, POST_R, 0.02, 2.0, 0.25, C['black'], C['white'], segs=14)
    p.cyl(0, 0, 2.0, 2.585, POST_R, 14, 'metal', C['galv'], cap_top=False)               # behind the plate: bare galvanised
    p.cyl(0, 0, 2.585, 2.60, POST_R + 0.004, 14, 'metal', C['dgrey'], cap_top=True)       # cap
    p.col(-POST_R, POST_R, -POST_R, POST_R, 0, 2.60)
    return p


TRI_SIDE, TRI_BORDER = 0.600, 0.045        # Table 15.1 small (<= 50 km/h)
CIR_D, CIR_BORDER = 0.600, 0.050           # Table 14.4 small


def triangle_plate(name, symbol=None):
    p = Part(name); p.finish = dict(bevel=0.0, seg=1, subdiv=0.0, dirt=0.25)
    h = TRI_SIDE * math.sqrt(3) / 2
    outer = [(-TRI_SIDE / 2, 0.0), (TRI_SIDE / 2, 0.0), (0.0, h)]
    ins = TRI_BORDER * math.sqrt(3); s_in = TRI_SIDE - 2 * ins; h_in = s_in * math.sqrt(3) / 2
    inner = [(-s_in / 2, TRI_BORDER), (s_in / 2, TRI_BORDER), (0.0, TRI_BORDER + h_in)]
    z0 = SIGN_Z0
    off = lambda pts: [(u, v + z0) for u, v in pts]
    o, i = off(outer), off(inner)
    for k in range(3):   # the red border as three trapezoids round the white field, all in one plane (they z-fought in UE when the field lay over a full red triangle)
        uvface(p, [o[k], o[(k + 1) % 3], i[(k + 1) % 3], i[k]], PLATE_X - 0.001, 'paint', C['red'])
    uvface(p, i, PLATE_X - 0.001, 'paint', C['white'])
    plate_back(p, o, PLATE_X - 0.001)
    clamps(p, [z0 + 0.10, z0 + 0.32], PLATE_X + 0.001)
    if symbol: symbol(p, z0, PLATE_X - 0.0025)
    return p


def ring_and_field(p, R, border, zc, ring_tint, field_tint, n=40):
    """The plate face in one plane: an annulus of quads for the ring, the field inside it (no face over another: they z-fought in UE). Returns the outline."""
    outer = [(R * math.cos(2 * math.pi * k / n), zc + R * math.sin(2 * math.pi * k / n)) for k in range(n)]
    inner = [((R - border) * math.cos(2 * math.pi * k / n), zc + (R - border) * math.sin(2 * math.pi * k / n)) for k in range(n)]
    for k in range(n):
        k1 = (k + 1) % n
        uvface(p, [outer[k], outer[k1], inner[k1], inner[k]], PLATE_X - 0.001, 'paint', ring_tint)
    uvface(p, inner, PLATE_X - 0.001, 'paint', field_tint)
    return outer


def circle_plate(name, symbol=None):
    p = Part(name); p.finish = dict(bevel=0.0, seg=1, subdiv=0.0, dirt=0.25)
    R = CIR_D / 2; zc = SIGN_Z0 + R
    outer = ring_and_field(p, R, CIR_BORDER, zc, C['red'], C['white'])
    plate_back(p, outer, PLATE_X - 0.001)
    clamps(p, [zc - 0.15, zc + 0.15], PLATE_X + 0.001)
    if symbol: symbol(p, zc, PLATE_X - 0.0025)
    return p


W = 0.034    # pictogram stroke


def sym_curve(left):
    def f(p, z0, x):
        pts = [(0.03, 0.07), (0.03, 0.15)] + arc(-0.04, 0.15, 0.07, 0, 90)[1:] + [(-0.06, 0.22)]      # arrow tip at v 0.22 stays inside the border (test)
        pts = [(u, v + z0) for u, v in (pts if left else mirror_u(pts))]
        stroke(p, pts, W, x, arrow=True)
    return f


def sym_hairpin(left):
    def f(p, z0, x):
        pts = [(0.055, 0.07), (0.055, 0.21)] + arc(0.0, 0.21, 0.055, 0, 180, 12)[1:] + [(-0.055, 0.14)]
        pts = [(u, v + z0) for u, v in (pts if left else mirror_u(pts))]
        stroke(p, pts, W, x, arrow=True)
    return f


def sym_bends(p, z0, x):
    pts = [(0.045 * math.sin(2 * math.pi * (v - 0.07) / 0.14), v + z0) for v in [0.07 + 0.012 * k for k in range(17)]]
    stroke(p, pts, W, x, arrow=True)


def sym_narrow(p, z0, x):
    left = [(-0.085, 0.07), (-0.085, 0.15), (-0.035, 0.21), (-0.035, 0.29)]
    for pts in (left, mirror_u(left)): stroke(p, [(u, v + z0) for u, v in pts], 0.028, x)


def sym_steep_down(p, z0, x):
    uvface(p, [(-0.13, 0.08 + z0), (0.13, 0.08 + z0), (-0.13, 0.20 + z0)], x, 'inkb')


def sym_falling_rocks(p, z0, x):
    uvface(p, [(-0.135, 0.07 + z0), (-0.07, 0.07 + z0), (-0.085, 0.13 + z0), (-0.06, 0.18 + z0), (-0.09, 0.22 + z0), (-0.12, 0.20 + z0)], x, 'inkb')      # cliff
    stroke(p, [(-0.07, 0.065 + z0), (0.13, 0.065 + z0)], 0.018, x)                                                                                     # road
    for cu, cv, r in ((-0.02, 0.19, 0.022), (0.025, 0.14, 0.026), (0.07, 0.095, 0.022)):
        uvface(p, [(cu + r * math.cos(k * 1.0472 + 0.3) * (1.0 + 0.2 * (k % 2)), cv + z0 + r * math.sin(k * 1.0472 + 0.3)) for k in range(6)], x, 'inkb')


def compulsory_plate(name, symbol=None):
    """Compulsory sign (IRC:67-2012 cl.14.11.1): blue disc, 2 mm white border, white symbol; Table 14.4 size."""
    p = Part(name); p.finish = dict(bevel=0.0, seg=1, subdiv=0.0, dirt=0.25)
    R = CIR_D / 2; zc = SIGN_Z0 + R
    outer = ring_and_field(p, R, 0.002, zc, C['white'], C['blue'])
    plate_back(p, outer, PLATE_X - 0.001)
    clamps(p, [zc - 0.15, zc + 0.15], PLATE_X + 0.001)
    if symbol: symbol(p, zc, PLATE_X - 0.0025)
    return p


def sym_horn_white(p, zc, x):
    """Fig 14.57: a white horn, the bell to the viewer's left, the bulb to the right (the old black, right-facing horn mirrored)."""
    for pts in ([(0.02, zc - 0.022), (0.11, zc - 0.075), (0.11, zc + 0.075), (0.02, zc + 0.022)], [(-0.10, zc - 0.013), (0.02, zc - 0.013), (0.02, zc + 0.013), (-0.10, zc + 0.013)],
                [(-0.13, zc - 0.03), (-0.10, zc - 0.03), (-0.10, zc + 0.03), (-0.13, zc + 0.03)]):
        uvface(p, mirror_u(pts), x, 'paint', C['white'])


def sym_horn(p, zc, x):
    uvface(p, [(0.02, zc - 0.022), (0.11, zc - 0.075), (0.11, zc + 0.075), (0.02, zc + 0.022)], x, 'inkb')       # bell
    uvface(p, [(-0.10, zc - 0.013), (0.02, zc - 0.013), (0.02, zc + 0.013), (-0.10, zc + 0.013)], x, 'inkb')       # tube
    uvface(p, [(-0.13, zc - 0.03), (-0.10, zc - 0.03), (-0.10, zc + 0.03), (-0.13, zc + 0.03)], x, 'inkb')         # mouthpiece / bulb


def _car(p, cu, cv, x, mat, tint):
    uvface(p, [(cu - 0.05, cv - 0.02), (cu + 0.05, cv - 0.02), (cu + 0.05, cv + 0.02), (cu - 0.05, cv + 0.02)], x, mat, tint)
    uvface(p, [(cu - 0.035, cv + 0.02), (cu + 0.035, cv + 0.02), (cu + 0.025, cv + 0.055), (cu - 0.025, cv + 0.055)], x, mat, tint)
    for su in (-1, 1): uvface(p, [(cu + su * 0.03 - 0.012, cv - 0.045), (cu + su * 0.03 + 0.012, cv - 0.045), (cu + su * 0.03 + 0.012, cv - 0.02), (cu + su * 0.03 - 0.012, cv - 0.02)], x, mat, tint)


def sym_no_overtake(p, zc, x):
    """Two cars side by side (Fig 14.23): left black, right red [mem: colours]."""
    _car(p, -0.065, zc - 0.01, x, 'inkb', None); _car(p, 0.065, zc - 0.01, x, 'paint', C['red'])


def _chevron_arms(tip_u, notch_u, outer_u, inner_u, z0, h, ah, right):
    """The two arms of one '<' (pointing -u, the viewer's left) as convex quads: tip at mid height, arm ends at z0 + ah / z0 + h - ah."""
    zm = z0 + h / 2
    top = [(tip_u, zm), (outer_u, z0 + h - ah), (inner_u, z0 + h - ah), (notch_u, zm)]
    bot = [(tip_u, zm), (notch_u, zm), (inner_u, z0 + ah), (outer_u, z0 + ah)]
    return [mirror_u(q) if right else q for q in (top, bot)]


def chevron(right=False, n=1):
    """Chevron board on the outside of a curve (IRC:67-2012 cl.15.63; SP:48-2023 cl.10.9.3 g: double where the deflection is over 90 deg, triple at hairpins),
    the arrows pointing the way the road turns. Plates from the IRC:67-2012 drawings:
      n = 1, Fig 15.72: 500 x 600, yellow plate, black arrow 251 wide (horizontal), arms 26 mm from the top and bottom edges, the tip at the left edge.
      n = 2 / 3, Fig 15.74 / 15.75: 1550 / 2300 x 600, black plate, yellow chevrons of 90 deg, 300 wide; the first arm end 400 from the left edge, 450 between, 100 at the right.
    Lower edge 1.2 m (IRC:35 14.3.4 object markers >= 1.2 m), 50 NB posts with 250 mm bands; one post for the single plate, two for the wide ones (DESIGN: posts 0.25 m in from the plate ends)."""
    p = Part('SM_HTS_Rd_Chevron' + ('' if n == 1 else str(n)) + ('_R' if right else '')); p.finish = dict(bevel=0.002, seg=1, subdiv=0.3, dirt=0.35)
    z0, h = 1.2, 0.60
    w = {1: 0.50, 2: 1.55, 3: 2.30}[n]
    posts = [0.0] if n == 1 else [-(w / 2 - 0.25), w / 2 - 0.25]
    for pu in posts:          # material slots in the order of the single board before 31 Oct: concrete, paint, metal, black
        y = -pu
        p.box(-0.12, 0.12, y - 0.12, y + 0.12, -0.50, 0.02, 'conc', C['conc'])
        z = 0.02; k = 0
        while z < 1.2 - 1e-6:     # banded_cyl, at the post's y: 250 mm bands, the lowest black (IRC:67 cl.8.2)
            zb = min(1.2, z + 0.25)
            p.cyl(0, y, z, zb, 0.030, 12, 'paint', C['black'] if k % 2 == 0 else C['white'], cap_top=(zb >= 1.2 - 1e-6), cap_bot=False)
            z = zb; k += 1
        p.cyl(0, y, 1.2, 1.82, 0.030, 12, 'metal', C['galv'])
        p.col(-0.03, 0.03, y - 0.03, y + 0.03, 0, 1.82)
        for z in (z0 + 0.12, z0 + 0.48): D.ring(p, (0, y, z), (0, 0, 1), 0.036, 0.005, 12, 4, 'metal', C['galv'])
    rect = [(-w / 2, z0), (w / 2, z0), (w / 2, z0 + h), (-w / 2, z0 + h)]
    xf = -0.035
    L = -w / 2
    if n == 1:
        uvface(p, rect, xf - 0.001, 'paint', C['yellow']); plate_back(p, rect, xf - 0.001)
        tip = L + 0.010; ext = 0.228 - 0.010      # the arm ends 228 from the left edge, the tip ~10 mm in
        for q in _chevron_arms(tip, tip + 0.251, tip + ext, tip + ext + 0.251, z0, h, 0.026, right): uvface(p, q, xf - 0.0025, 'inkb')
    else:
        uvface(p, rect, xf - 0.001, 'inkb')
        m = int(round(w / 0.1))      # the 2 mm rim of a long plate in 0.1 m pieces: the detail pass cut its long edges into collinear sliver triangles
        plate_back(p, [(L + w * k / m, z0) for k in range(m)] + [(-L, z0)] + [(-L - w * k / m, z0 + h) for k in range(m)] + [(L, z0 + h)], xf - 0.001)
        for k in range(n):
            xo = L + 0.400 + 0.750 * k          # the outer end of the arms; 90 deg chevron over the full 600 height: the tip 300 to the left
            for q in _chevron_arms(xo - 0.300, xo, xo, xo + 0.300, z0, h, 0.003, right): uvface(p, q, xf - 0.0025, 'paint', C['yellow'])
    return p


def hazard_marker(right=False):
    """Object hazard marker (IRC:79 cl.5, IRC:67 Fig 15.76/15.77): black / yellow stripes at 45 deg sloping down toward the side traffic passes.
    Plate DESIGN 300 x 900 [mem], lower edge 0.3 m, own post. _L stands left of the traffic (traffic passes on its right)."""
    p = Part('SM_HTS_Rd_HazardMarker_' + ('R' if right else 'L')); p.finish = dict(bevel=0.002, seg=1, subdiv=0.3, dirt=0.35)
    p.box(-0.10, 0.10, -0.10, 0.10, -0.40, 0.02, 'conc', C['conc'])
    p.cyl(0, 0, 0.02, 1.25, 0.025, 10, 'metal', C['galv'])
    z0, w, h = 0.30, 0.30, 0.90; xf = -0.03
    rect = [(-w / 2, z0), (w / 2, z0), (w / 2, z0 + h), (-w / 2, z0 + h)]
    uvface(p, rect, xf - 0.001, 'paint', C['yellow']); plate_back(p, rect, xf - 0.001)
    sw = 0.10 * math.sqrt(2)              # vertical thickness of a 100 mm stripe at 45 deg; black and yellow alternate
    s = -1 if right else 1                # slope sign: down toward the viewer's right for _L
    k = -8
    while k < 8:
        v0 = z0 + k * 2 * sw
        band = [(-w / 2, v0 + s * w / 2), (w / 2, v0 - s * w / 2), (w / 2, v0 - s * w / 2 + sw), (-w / 2, v0 + s * w / 2 + sw)]
        c = clip_rect(band, -w / 2, w / 2, z0, z0 + h)
        if len(c) >= 3: uvface(p, c, xf - 0.0025, 'inkb')
        k += 1
    p.col(-0.025, 0.025, -0.025, 0.025, 0, 1.25)
    return p


# ------------------------------------------------------------------------------------------------ parapets (IRC:SP:48-1998 cl.9.4.1)
def parapet(L, paint=None):
    """Dry rubble parapet block, 0.45 thick x 0.60 high, top and ends finished in cement masonry (150 mm), top sloped toward the valley (+Y).
    paint: None (bare stone, mortar coping), 'BW' black / white 0.5 m vertical stripes (IRC:35 14.3.5) or 'YB' yellow / black (BRO practice) on a plastered block, 'WW' plastered and whitewashed with a darker splash band at the foot (most common on the Ranikhet roads: photo Sarna Garden road)."""
    name = 'SM_HTS_Rd_Parapet_L%d' % L + ('_' + paint if paint else '')
    p = Part(name); p.finish = dict(bevel=0.012, seg=1, subdiv=0.5, dirt=0.9)
    hx, hy = L / 2.0, 0.225; top_road, top_valley = 0.60, 0.57; core = hy - 0.03
    p.box(-hx, hx, -hy, hy, -0.15, 0.0, 'stone', C['stone_d'], skip=('+z',))               # footing into the verge
    if paint is None:
        p.box(-hx + 0.02, hx - 0.02, -core, core, 0.0, 0.45, 'stone', C['mortar'], skip=('+z', '-z'))
        for sgn, y in ((-1, -core), (1, core)):
            D.stone_courses_y(p, y, -hx + 0.02, hx - 0.02, 0.0, 0.45, 3, seed=L * 7 + (sgn > 0), depth=0.02, sign=sgn, mat='stone', tint=C['stone'])
        for sx in (-1, 1): p.box(sx * hx - 0.02 if sx > 0 else -hx, hx if sx > 0 else -hx + 0.02, -hy, hy, 0.0, 0.45, 'conc', C['mortar'], skip=('+z', '-z'))   # cement end
        lo = [(-hx, -hy, 0.45), (hx, -hy, 0.45), (hx, hy, 0.45), (-hx, hy, 0.45)]
        hi = [(-hx, -hy, top_road), (hx, -hy, top_road), (hx, hy, top_valley), (-hx, hy, top_valley)]
        p.loft(lo, hi, 'conc', C['mortar'], cap_bot=False)
    else:
        cols = {'BW': (C['black'], C['white']), 'YB': (C['black'], C['yellow']), 'WW': (C['whitewash'], C['whitewash'])}[paint]
        n = 1 if paint == 'WW' else max(1, int(round(L / 0.5)))
        for i in range(n):
            xa, xb = -hx + i * L / n, -hx + (i + 1) * L / n
            t = cols[i % 2]
            lo = [(xa, -hy, 0.0), (xb, -hy, 0.0), (xb, hy, 0.0), (xa, hy, 0.0)]
            hi = [(xa, -hy, top_road), (xb, -hy, top_road), (xb, hy, top_valley), (xa, hy, top_valley)]
            p.loft(lo, hi, 'conc' if paint == 'WW' else 'paint', t, cap_bot=False)
        if paint == 'WW': p.box(-hx - 0.001, hx + 0.001, -hy - 0.001, hy + 0.001, 0.0, 0.12, 'conc', (0.42, 0.40, 0.36), skip=('+z', '-z'))   # mud-splash foot band (photo)
    p.col(-hx, hx, -hy, hy, 0, top_road)
    return p


# ------------------------------------------------------------------------------------------------ W-beam (IRC:119-2015 cl.4.6, AASHTO M180 profile [mem])
RAIL_ZC = 0.70 - 0.155        # rail top level with the post top (700 mm)


def wbeam_profile():
    """W-beam section (y toward the road negative, z up), 310 mm deep, 83 mm projection, 3 mm thick."""
    mid = [(-0.030, -0.155), (-0.075, -0.125), (-0.083, -0.080), (-0.060, -0.035), (-0.008, 0.0), (-0.060, 0.035), (-0.083, 0.080), (-0.075, 0.125), (-0.030, 0.155)]
    t = 0.0015
    prof = [(y - t, z) for y, z in mid] + [(y + t, z) for y, z in reversed(mid)]
    return prof if _area(prof) > 0 else prof[::-1]


def wbeam_post(p, x):
    D.channel(p, (x, 0.0, -1.10), (x, 0.0, 0.70), depth=0.15, fw=0.075, tw=0.005, tf=0.005, mat='metal', tint=C['galv'], up=(1, 0, 0))   # post, web across X
    p.box(x - 0.075, x + 0.075, 0.0, 0.003, RAIL_ZC - 0.165, RAIL_ZC + 0.165, 'metal', C['galv'])                                      # spacer face plate
    D.channel(p, (x, -0.006, RAIL_ZC - 0.165), (x, -0.006, RAIL_ZC + 0.165), depth=0.15, fw=0.075, tw=0.005, tf=0.005, mat='metal', tint=C['galv'], up=(1, 0, 0))
    p.bolt((x, -0.009, RAIL_ZC), (0, -1, 0), 0.011, 0.010)
    p.box(x - 0.04, x + 0.04, -0.086, -0.083, RAIL_ZC + 0.04, RAIL_ZC + 0.12, 'paint', C['yellow'])                                     # Type VI reflector on the rail (IRC:79 3.6)


def wbeam(L=4.0):
    """One run piece: posts at x = 0 and 2 (2 m c/c), one rail panel 4.32 m lapping 0.16 m at both ends (the next piece starts at x = 4). Origin = foot of the first post."""
    p = Part('SM_HTS_Rd_WBeam_L4'); p.finish = dict(bevel=0.0, seg=1, subdiv=0.6, dirt=0.6)
    prof = wbeam_profile()
    p.sweep([(y, z + 0) for y, z in prof], (-0.16, 0, RAIL_ZC), (L + 0.16, 0, RAIL_ZC), up=(0, 0, 1), mat='metal', tint=C['galv'])
    for x in (0.0, 2.0): wbeam_post(p, x)
    for xs in (-0.10, L + 0.10):
        for zz in (-0.10, -0.05, 0.05, 0.10): p.bolt((xs, -0.0095 - (0.07 if abs(zz) > 0.07 else 0.045), RAIL_ZC + zz), (0, -1, 0), 0.009, 0.008)
    p.col(-0.16, L + 0.16, -0.09, 0.08, 0, 0.70)
    return p


def wbeam_end():
    """Approach end (design: ramped-down end anchored in the ground; the code asks for a MELT terminal, IRC:119 4.10): rail drops from full height at x = 0 to the ground at x = -4."""
    p = Part('SM_HTS_Rd_WBeam_End'); p.finish = dict(bevel=0.0, seg=1, subdiv=0.6, dirt=0.7)
    prof = wbeam_profile(); n = 8
    for k in range(n):
        x0, x1 = -4.0 * k / n, -4.0 * (k + 1) / n
        z0 = RAIL_ZC - (RAIL_ZC - 0.05) * (k / n) ** 1.3; z1 = RAIL_ZC - (RAIL_ZC - 0.05) * ((k + 1) / n) ** 1.3
        p.loft([(x0, y, z0 + z) for y, z in prof], [(x1, y, z1 + z) for y, z in prof], 'metal', C['galv'], cap_top=(k == n - 1), cap_bot=False)
    wbeam_post(p, 0.0); wbeam_post(p, -2.0)
    p.box(-4.3, -3.7, -0.25, 0.15, -0.6, 0.02, 'conc', C['conc'])                            # end anchor block
    p.col(-4.0, 0.0, -0.09, 0.08, 0, 0.70)
    return p


# ------------------------------------------------------------------------------------------------ drainage (IRC:SP:48 cl.8.4.2, 8.10.5; IRC:SP:73 7.7)
def drain(L=4.0):
    """Pucca side drain on the hill side, trapezoidal, 0.60 wide x 0.60 deep (SP:48 8.4.2.2), cement-pointed stone lining, 0.1 m kerb slabs on both rims.
    Lies below the road level (z 0 = road edge): the corridor's cut must leave room for it (road-real-scale owns the cross-section)."""
    p = Part('SM_HTS_Rd_Drain_L4'); p.finish = dict(bevel=0.008, seg=1, subdiv=0.5, dirt=1.0)
    top, bot, d = 0.30, 0.15, 0.60
    prof_in = [(-top, 0.0), (-bot, -d), (bot, -d), (top, 0.0)]
    for (ya, za), (yb, zb) in zip(prof_in, prof_in[1:]):
        p.face([(0, ya, za), (L, ya, za), (L, yb, zb), (0, yb, zb)], 'stone', C['stone'])          # normals point into the channel (up / inward)
    for sy in (-1, 1):
        p.box(0, L, sy * top - (0.10 if sy < 0 else 0), sy * top + (0.10 if sy > 0 else 0), -0.12, 0.0, 'conc', C['conc'], skip=('-z',))
    for k in range(int(L / 0.6)):                                                                       # lining joints
        x = 0.3 + k * 0.6
        p.box(x - 0.01, x + 0.01, -bot, bot, -d + 0.001, -d + 0.006, 'conc', C['mortar'])
    return p


def culvert_head(dia=1.2, wall=0.125, cushion=0.6):
    """Outlet headwall of an NP4 pipe culvert (SP:73 7.7: >= 1200 mm on NH): rubble masonry wall 3.6 m along the road, pipe end, stone apron, parapet with
    black / white 45 deg stripes (IRC:35 14.3.1) and the culvert number panel (SP:48 14.8.9.4, painted by the placer).
    Origin = pipe invert at the outlet face, wall face toward +Y (the valley); the road level is cushion + pipe OD above."""
    p = Part('SM_HTS_Rd_Culvert_Head_D%d' % int(dia * 1000)); p.finish = dict(bevel=0.01, seg=1, subdiv=0.5, dirt=1.0)
    od = dia + 2 * wall; road_z = -wall + od + cushion; zc = dia / 2
    hx = 1.8; t = 0.5
    p.box(-hx, hx, -t, 0.0, -0.4, road_z, 'stone', C['mortar'], skip=('+y',))
    # the face with the pipe hole: four quads round a square hole of the pipe OD, stone courses left and right of it
    r_o = od / 2
    for (x0, x1, z0, z1) in ((-hx, -r_o, -0.4, road_z), (r_o, hx, -0.4, road_z), (-r_o, r_o, zc + r_o, road_z), (-r_o, r_o, -0.4, zc - r_o)):
        p.face([(x0, 0, z0), (x1, 0, z0), (x1, 0, z1), (x0, 0, z1)][::-1], 'stone', C['mortar'])
    D.stone_courses_y(p, 0.0, -hx, -r_o - 0.05, -0.3, road_z - 0.05, 5, seed=11, depth=0.02, sign=1)
    D.stone_courses_y(p, 0.0, r_o + 0.05, hx, -0.3, road_z - 0.05, 5, seed=12, depth=0.02, sign=1)
    segs = 24
    p.tube((0, -0.9, zc), (0, 0.06, zc), r_o, segs, 'conc', C['conc'], cap_a=False, cap_b=False)
    p.tube((0, 0.06, zc), (0, -0.9, zc), dia / 2, segs, 'conc', C['conc_d'], cap_a=False, cap_b=False)      # inner bore (reversed: faces inward)
    D.ring(p, (0, 0.06, zc), (0, 1, 0), dia / 2 + wall / 2, wall / 2, segs, 4, 'conc', C['conc'])
    p.box(-hx, hx, 0.0, 1.5, -0.4, 0.0, 'stone', C['stone_d'], skip=('-z',))                                   # apron
    # parapet on top of the wall (0.45 x 0.6), striped
    n = 8
    for i in range(n):
        xa, xb = -hx + i * 2 * hx / n, -hx + (i + 1) * 2 * hx / n
        p.box(xa, xb, -0.45, 0.0, road_z, road_z + 0.60, 'paint', C['black'] if i % 2 == 0 else C['white'], skip=('-z',))
    p.box(-0.25, 0.25, 0.0005, 0.002, road_z + 0.15, road_z + 0.45, 'paint', C['white'])                     # number panel
    p.col(-hx, hx, -t, 0.0, -0.4, road_z + 0.6)
    p.col(-hx, hx, 0.0, 1.5, -0.4, 0.0)
    return p


# ------------------------------------------------------------------------------------------------ km stones with their lettering (IRC:8-1980 cl.5-7)
KM_BASE = {   # class -> (stone name, body w, body t, plinth h, body h, dome r, dome tint, flat, dome ink)
    'NH': ('NH', 0.35, 0.25, 0.10, 0.385, 0.175, 'yellow', False, 'inkb'), 'SH': ('SH', 0.35, 0.25, 0.10, 0.385, 0.175, 'green_sh', False, 'ink'),
    'MDR': ('MDR', 0.35, 0.25, 0.10, 0.385, 0.175, 'white', False, 'inkb'), 'ODR': ('ODR', 0.35, 0.18, 0.10, 0.385, 0.0, 'white', True, 'inkb')}
KM_5TH = ('NH_5th', 0.50, 0.25, 0.13, 0.695, 0.25)
TXT = dict(place=0.080, route=0.100, dist=0.130, chain=0.130, margin_side=0.05, margin_top=0.05, margin_bottom=0.075, gap=0.05)      # IRC:8 cl.6
DIGIT_OVERSHOOT = 0.008   # round digits overshoot the base and cap lines by about this (the margin test measures the ink)
HINDI_CACHE = os.path.normpath(os.path.join(TOOLS, '..', '..', 'Data', 'Regions', 'uttarakhand', 'hindi_cache.json'))


def _fit_latin(s, nominal, maxw):
    """Cap height: IRC nominal, shrunk only when the text would cross the side margins (long names). Returns (cap, width)."""
    w = H.latin_width(s, nominal)
    cap = nominal if w <= maxw else nominal * maxw / w
    return cap, H.latin_width(s, cap)


def _load_hindi(keys):
    import json as _j
    keys = [k for k in keys if k and k not in H._words]
    if not keys or not os.path.exists(HINDI_CACHE): return
    cache = _j.load(open(HINDI_CACHE, encoding='utf-8'))
    sub = {k: cache[k] for k in keys if k in cache}
    if sub:
        path = os.path.join(tempfile.gettempdir(), 'hts_km_words.json'); _j.dump(sub, open(path, 'w', encoding='utf-8'))
        H.load_words(path)


def _letter_face(p, sx, g, side, script, sizes):
    """One broad face (sx = -1: the face at -X, read by a driver coming along +X; sx = +1 the other face). side = {'place', 'km', 'hindi'}."""
    x = sx * g['ht']; right = (0.0, -1.0) if sx < 0 else (0.0, 1.0)
    maxw = 2 * g['hw'] - 2 * TXT['margin_side']
    z_top = g['z_body_top'] - TXT['margin_top']; z_bot = g['z_plinth'] + TXT['margin_bottom'] + 0.008     # round digits overshoot the baseline by a few mm (test)
    # distance (largest, lowest line), then the place name above it
    dist = str(int(side['km']))
    cap_d, _ = _fit_latin(dist, TXT['dist'] - DIGIT_OVERSHOOT, maxw)                   # IRC:8's 130 mm is the visible height: the round digits overshoot the cap line
    H.add_text(p, dist, (x, 0.0, z_bot), right, cap_d, mat='inkb', align='center', raise_m=0.0015)
    z_place = z_bot + cap_d + TXT['gap']
    if script == 'hi':
        polys, wem = H._words[side['hindi']]
        # IRC:8's 80 mm read as the full height of the Devanagari word as drawn, matras included (the Ranikhet-1 stone fills its face that way) [interpretation]:
        # the word's own ink (1.08 em for RANIKHET, 1.24 em for ALMORA) is sized to 80 mm where the face's width and height allow, its lowest ink on the line
        vmin = min(v for poly in polys for _, v in poly); vmax = max(v for poly in polys for _, v in poly); ink = vmax - vmin
        # sideways the ink can reach a little past the advance width the text is centred on: the farther ink edge from the centre keeps the 50 mm margins
        half = max(abs(u - wem / 2) for poly in polys for u, _ in poly)
        em = min(TXT['place'] / ink, (z_top - z_place) / ink)
        # IRC:8 cl.5.2: a long name keeps its height; its letters get thinner and closer (the text is narrowed to the face, its farthest ink inside the 50 mm margins)
        k = min(1.0, (maxw / 2) / (half * em))
        H.add_text(p, '', (x, 0.0, z_place - vmin * em), (right[0] * k, right[1] * k), em, mat='inkb', align='center', hindi=side['hindi'], raise_m=0.0015)
        sizes['place'] = round(em * ink, 4)                                            # the height of the word's ink
    else:
        cap_p = min(TXT['place'], z_top - z_place - 0.005)                              # round letters overshoot the cap line (test)
        k = min(1.0, maxw / H.latin_width(side['place'], cap_p))                          # IRC:8 cl.5.2: a long name is narrowed, never lowered
        H.add_text(p, side['place'], (x, 0.0, z_place), (right[0] * k, right[1] * k), cap_p, mat='inkb', align='center', raise_m=0.0015)
        sizes['place'] = round(cap_p, 4)
    sizes['dist'] = round(cap_d, 4)
    if not g['flat']:
        r = g['dome_r']; zb = g['z_body_top'] + 0.03
        cap_r = min(TXT['route'], 0.55 * r)
        half = (r * r - (0.03 + cap_r) ** 2) ** 0.5 - 0.02                            # chord of the dome at the top of the letters, 20 mm clear
        cap_r, _ = _fit_latin(g['route'], cap_r, 2 * half)
        H.add_text(p, g['route'], (x, 0.0, zb), right, cap_r, mat=g['dome_ink'], align='center', raise_m=0.0015)
        sizes['route'] = round(cap_r, 4)


def km_stone_lettered(row, hindi_ok):
    cls = row['cls']; km = int(row['km']); fifth = (km % 5 == 0 and cls in ('NH', 'SH', 'MDR'))
    nm, bw, bt, ph, bh, dr, tint, flat, dink = KM_BASE[cls]
    if fifth: nm, bw, bt, ph, bh, dr = KM_5TH[0] if cls == 'NH' else cls + '_5th', KM_5TH[1], KM_5TH[2], KM_5TH[3], KM_5TH[4], KM_5TH[5]
    p = km_stone('SM_HTS_Rd_KmStone_%s_%s' % (cls, row['id']), bw, bt, ph, bh, dr, C[tint], flat)
    g = dict(ht=bt / 2, hw=bw / 2, z_plinth=ph, z_body_top=ph + bh, dome_r=dr, flat=flat, route=row['route'], dome_ink=dink)
    script = 'latin' if fifth or cls == 'ODR' else 'hi'                                # IRC:8 cl.7: Roman every 5th km, Hindi / local between
    fallback = []
    if script == 'hi':
        for s in ('fwd', 'back'):
            if not row[s].get('hindi') or row[s]['hindi'] not in H._words: fallback.append(row[s]['place'])
        if fallback: script = 'latin'
    sizes = {}
    _letter_face(p, -1, g, row['fwd'], script, sizes)                                  # the -X face looks at traffic going +X: it names the place ahead
    _letter_face(p, +1, g, row['back'], script, sizes)
    # chainage on the road-side edge (-Y), digits stacked (IRC:8 cl.6 "on a thin edge")
    digits = str(km); n = len(digits); avail = (g['z_body_top'] - 0.05) - (ph + 0.075)
    cap = min(TXT['chain'], (avail - (n - 1) * 0.03) / n, (bt - 0.06) / 0.75)
    for i, ch in enumerate(digits):
        H.add_text(p, ch, (0.0, -g['hw'], g['z_body_top'] - 0.05 - (i + 1) * cap - i * 0.03), (1.0, 0.0), cap, mat='inkb', align='center', raise_m=0.0015)
    sizes['chain'] = round(cap, 4)
    return p, dict(id=row['id'], cls=cls, base=nm, script=script, fallback=fallback, sizes=sizes, geom=g)


def build_km_set(list_json, out_dir, export=True):
    """One lettered stone per row of list_json ({"stones": [...]}, see km_stones_SAMPLE.json). Bad rows are refused together, with their reasons."""
    import json as _j
    rows = _j.load(open(list_json, encoding='utf-8'))['stones']
    errs = []
    for r in rows:
        why = []
        if r.get('cls') not in KM_BASE: why.append('class %r not NH/SH/MDR/ODR' % r.get('cls'))
        if not isinstance(r.get('km'), int) or r['km'] < 0: why.append('km %r not a whole number >= 0' % r.get('km'))
        for s in ('fwd', 'back'):
            if not str(r.get(s, {}).get('place', '')).strip(): why.append('%s place empty' % s)
            if not isinstance(r.get(s, {}).get('km'), int) or r[s]['km'] < 0: why.append('%s km bad' % s)
        if why: errs.append('%s: %s' % (r.get('id'), '; '.join(why)))
    if errs: raise ValueError('km stone rows refused: ' + ' | '.join(errs))
    if not H._images: H.build_textures(TEX_DIR)
    _load_hindi([r[s].get('hindi') for r in rows for s in ('fwd', 'back')])
    out = []
    kit = Kit('km_stones', out_dir or os.path.join(tempfile.gettempdir(), 'hts_km_stones'))
    for r in rows:
        p, info = km_stone_lettered(r, True)
        me = kit.add(p, 'stone', 'IRC:8 lettered, script %s' % info['script'])
        info['mesh'] = me.name; out.append(info)
    if export: kit.export(); kit.manifest(dict(stones=[{k: v for k, v in i.items() if k != 'geom'} for i in out]))
    return out


FOLDERS = dict(stone='stones', delineator='delineators', sign='signs', parapet='parapets', barrier='barriers', drain='drainage', utility='utilities',
               shrine='shrines', calming='traffic_calming', shop='roadside_shops', shelter='shelters', board='signs', prop='props', wall='walls', building='buildings', water='water',
               hazard='hazards', works='road_works', bridge='bridges', light='lights')


def export_grouped(kit):
    """FBX of every piece into <out>/<category folder>/ (the road accessories folder, sorted for the import)."""
    for name, p in kit.pieces.items():
        g = kit.pieces[name[:-6]]['group'] if p['group'] == 'glass' and name[:-6] in kit.pieces else p['group']      # glass sits beside its piece
        d = os.path.join(kit.out, FOLDERS.get(g, 'misc')); os.makedirs(d, exist_ok=True)
        H.export_part(p['me'], p['cols'], os.path.join(d, name + '.fbx'))
        p['folder'] = FOLDERS.get(g, 'misc')


# ------------------------------------------------------------------------------------------------ the kit
def build_all(out_dir, export=True):
    if out_dir is None: out_dir = os.path.join(tempfile.gettempdir(), 'hts_env_gap_kit')
    missing = [k for k in ('Concrete', 'Paint', 'Metal', 'Stone', 'Roof', 'Rubber') if not os.path.exists(os.path.join(TEX_DIR, 'T_HTS_Infra_%s_A.png' % k))]
    if missing:      # build_textures would otherwise generate the sets INTO the project tree (minutes of CPU): refuse instead
        raise RuntimeError('shared infra textures missing in %s: %s' % (TEX_DIR, missing))
    H.build_textures(TEX_DIR)
    kit = Kit('roadside_kit', out_dir); A = kit.add
    A(km_stone('SM_HTS_Rd_KmStone_NH', 0.35, 0.25, 0.10, 0.385, 0.175, C['yellow']), 'stone', 'IRC:8 plate 1; NH dome canary yellow; lettering by the placer (80 / 100 / 130 mm)')
    A(km_stone('SM_HTS_Rd_KmStone_SH', 0.35, 0.25, 0.10, 0.385, 0.175, C['green_sh']), 'stone', 'IRC:8 plate 1; SH dome green')
    A(km_stone('SM_HTS_Rd_KmStone_MDR', 0.35, 0.25, 0.10, 0.385, 0.175, C['white']), 'stone', 'IRC:8 plate 1; MDR dome white')
    A(km_stone('SM_HTS_Rd_KmStone_NH_5th', 0.50, 0.25, 0.13, 0.695, 0.25, C['yellow']), 'stone', 'IRC:8 plate 2; every 5th km')
    A(km_stone('SM_HTS_Rd_KmStone_ODR', 0.35, 0.18, 0.10, 0.385, 0.0, C['white'], flat=True), 'stone', 'IRC:8 plate 3; ODR / village road, flat top')
    A(hm_stone(), 'stone', 'IRC:26; outline design'); A(boundary_stone(), 'stone', 'IRC:25')
    A(delineator_steel(), 'delineator'); A(delineator_conc(), 'delineator'); A(delineator_parapet(), 'delineator', 'origin = parapet top')
    A(sign_post(), 'sign', 'post axis = origin; plates use the same transform')
    A(triangle_plate('SM_HTS_Rd_SignW_Blank'), 'sign', 'IRC:67 600 triangle, lower edge 2.0 m')
    for nm, fn in (('HairpinL', sym_hairpin(True)), ('HairpinR', sym_hairpin(False)), ('CurveL', sym_curve(True)), ('CurveR', sym_curve(False)), ('Bends', sym_bends),
                   ('NarrowRoad', sym_narrow), ('SteepDown', sym_steep_down), ('FallingRocks', sym_falling_rocks)):
        A(triangle_plate('SM_HTS_Rd_SignW_' + nm, fn), 'sign')
    A(circle_plate('SM_HTS_Rd_SignM_Blank'), 'sign', 'IRC:67 600 circle')
    A(compulsory_plate('SM_HTS_Rd_SignM_Horn', sym_horn_white), 'sign', 'compulsory sound horn, IRC:67-2012 Fig 14.57 (blue, cl.14.11.1)')
    A(circle_plate('SM_HTS_Rd_SignM_NoOvertake', sym_no_overtake), 'sign', 'overtaking prohibited, Fig 14.23')
    A(chevron(False), 'sign'); A(chevron(True), 'sign')
    for n in (2, 3): A(chevron(False, n), 'sign', ('double' if n == 2 else 'triple') + ' chevron, IRC:67-2012 Fig 15.7' + ('4' if n == 2 else '5')); A(chevron(True, n), 'sign')
    A(hazard_marker(False), 'sign'); A(hazard_marker(True), 'sign')
    for L in (2, 3, 4): A(parapet(L), 'parapet', 'SP:48 dry rubble block; gaps 0.6-1.0 m by the placer')
    A(parapet(3, 'BW'), 'parapet'); A(parapet(3, 'YB'), 'parapet'); A(parapet(3, 'WW'), 'parapet'); A(parapet(2, 'WW'), 'parapet')
    A(wbeam(), 'barrier', 'origin = foot of the first post; next piece at x + 4'); A(wbeam_end(), 'barrier', 'approach end, runs to -X')
    A(drain(), 'drain', 'below road level; hill side')
    A(culvert_head(), 'drain', 'outlet headwall; origin = pipe invert at the outlet')
    import parts_batch2 as B2, parts_batch3 as B3, parts_batch4 as B4, parts_batch5 as B5
    B2.add_all(A, sys.modules[__name__]); B3.add_all(A, sys.modules[__name__]); B4.add_all(A, sys.modules[__name__]); B5.add_all(A, sys.modules[__name__])
    if export: export_grouped(kit)
    return kit.manifest(dict(layout=dict(LAYOUT, **B2.LAYOUT, **B3.LAYOUT, **B4.LAYOUT, **B5.LAYOUT), folders=FOLDERS))


if __name__ == '__main__':
    argv = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
    man = build_all(argv[0] if argv else os.path.join(HERE, 'road_accessories'))
    print('KIT', man['piece_count'], 'pieces', man['tris_total'], 'triangles')
