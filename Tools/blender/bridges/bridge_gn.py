"""Geometry Nodes bridge generators: one node group per bridge type, placing the kit's pieces (Object Info instances) from the bridge parameters.
They are the reference assembler: road-real-scale's C++ follows the same rules (Docs/BRIDGE_KIT.md 'Assembly rules') and is tested against the golden
instance lists these groups produce. The Python driver (make_bridge_kit.apply_params) fills the inputs from bridge_params.derive(), so the code rules
(girder count, depth by span, piece variant) live in one place; the groups only place.

Bridge frame (every group): origin = road surface on the centre line where the bridge starts, +X along the road, +Y left, Z up; the bed is level at
z = -HeightM. The deck frame is the bridge frame turned up by atan(Gradient) about Y (deck pieces); piers, abutments and towers stay vertical."""
import bpy, math
from hts_gn import GN
import bridge_params as BP
from bridge_pieces import TRUSS_P, TRUSS_H, TRUSS_ZB, BP_L
V = BP.V
WC = V('gen.wearing_coat_m')


def variants(pieces, prefix, suffix):
    """A collection holding the UV-offset variants prefix0..N (name order = pick index) for Collection Info picking."""
    name = 'GNV_' + prefix + suffix
    coll = bpy.data.collections.get(name) or bpy.data.collections.new(name)
    for ob in list(coll.objects): coll.objects.unlink(ob)
    for n in sorted(k for k in pieces if k.startswith(prefix)): coll.objects.link(pieces[n])
    return coll


def common(g):
    """Inputs every type has. Returns a dict of sockets."""
    P = dict(L=g.inp('LengthM', 40.0, 0.0, 2000.0, desc='deck length = sum of spans (m)'),
             N=g.inp('Spans', 2.0, 1.0, 60.0, desc='number of equal spans'),
             W=g.inp('DeckWidthM', 8.5, 0.5, 40.0, desc='out-to-out deck width (m)'),
             H=g.inp('HeightM', 8.0, 0.0, 150.0, desc='road surface above the bed at the start (m)'),
             SK=g.inp('SkewRad', 0.0, -0.8, 0.8, desc='skew of piers / abutments (rad)'),
             GR=g.inp('Gradient', 0.0, -0.12, 0.12, desc='deck rise / run'))
    P['TH'] = g.atan(P['GR']); P['S'] = P['L'] / g.max(P['N'], 1.0)
    return P


def tiles(g, obj, P, length, width, z=0.0, x0=0.0, mod=2.0, frame=True, sz=1.0):
    """Square tiles (2 x 2 m pieces) over [x0, x0 + length] x [-width / 2, width / 2] in the deck frame, scaled to fit exactly."""
    nx = g.fit(length, mod); ny = g.fit(width, mod)
    sx = length / (nx * mod); sy = width / (ny * mod)
    return g.row(obj, g.count(nx * ny * g.gt(length, 0.01)),
                 pos=lambda i: g.vec(x0 + g.mod(i, nx) * mod * sx, -width / 2 + (g.floor(i / nx) + 0.5) * mod * sy, z),
                 scale=lambda i: g.vec(sx, sy, sz), frame=deck_frame(g, P) if frame else None)


def deck_frame(g, P): return (g.vec(0, 0, 0), g.vec(0, -P['TH'], 0))


def edges(g, obj, P, length, half_w, mod=2.0, on=1.0):
    """Edge modules (barrier, railing, parapet) on both deck edges: left at +half_w yaw 0, right at -half_w turned 180 deg."""
    n = g.fit(length, mod); sc = length / (n * mod)
    def pos(i):
        side = g.floor(i / n); k = g.mod(i, n)
        return g.vec((k + side) * mod * sc, half_w * (1 - 2 * side), 0.0)
    return g.row(obj, g.count(2 * n * on), pos, rot=lambda i: g.vec(0, 0, g.floor(i / n) * math.pi), scale=lambda i: g.vec(sc, 1, 1), frame=deck_frame(g, P))


def z_top_bed(g, P, bed_z): return -bed_z                 # embankment height at the abutment = road above the bed


def sloped_wings(g, obj, roots, n_wings, H, bed_z, cap=None):
    """Wing walls as 0.5 m columns: wing w starts at roots(w) -> (x, y, road z, yaw) and runs along its local -X for L = min(1.5 H, 6 m)
    (IRC:SP:13-2004 cl.13.5.9: straight return 1.5 x embankment height; 6 m cap = design); each column's top sits on the 1:1.5 embankment
    + 0.1 m (IRC:78 cl.710.6.6), never above the road; columns stack down to the bed."""
    k = V('rcc.wing_len_per_h'); L = g.min(k * H, V('rcc.wing_len_cap_m')); nc = g.max(g.ceil(L / 0.5 - 1e-4), 1.0)
    def top(j):                                            # column top at its LOW (far) edge; the wedge cap rises 1 in 1.5 back to the near edge
        w = g.floor(j / nc); c = g.mod(j, nc); x, y, z, yaw = roots(w); s_ = c * 0.5
        return x - g.cos(yaw) * s_, y - g.sin(yaw) * s_, z - (s_ + 0.5) / k + V('rcc.wing_above_fill_m')
    g.stack(obj, n_wings * nc, top, lambda j: top(j)[2] - bed_z, rot=lambda j: g.vec(0, 0, roots(g.floor(j / nc))[3]), nmax=60)
    if cap is not None:
        g.row(cap, g.count(n_wings * nc), lambda i: g.vec(*top(i)), rot=lambda i: g.vec(0, 0, roots(g.floor(i / nc))[3]),
              keep=lambda i: g.gt(top(i)[2], bed_z))


def abutments(g, P, shelf, ballast, stem, wing, seat_z, wing_half_w, bed_z, width=None, wing_cap=None):
    """Both abutments: shelf tiles along the (skewed) bearing line, ballast wall stacked up to the road, stem stacked down to the bed, two wing walls each.
    seat_z = shelf top in the deck frame (below the road at the deck end). End abutment = the start one turned 180 deg at x = L."""
    W = width if width is not None else P['W']; SK = P['SK']; TH = P['TH']; L = P['L']
    Wsk = W / g.cos(SK); n = g.fit(Wsk, 2.0); sy = Wsk / (n * 2.0)
    def end_xyz(e, zdeck):           # deck-frame point at the start (e = 0) or end (e = 1) on the centre line -> bridge frame
        return g.deck_to_world(e * L, zdeck, TH)
    def line_pt(e, s, zdeck):        # point s along the skewed abutment line
        x, z = end_xyz(e, zdeck); yaw = SK + e * math.pi
        return x - s * g.sin(SK), s * g.cos(SK), z - s * g.sin(SK) * P['GR'], yaw       # on the deck plane: a skewed line on a graded deck is not level (31 Oct: 39 corridor bridges, up to 9 cm)
    def tile(j):                     # j over 2 * n: end e, tile k
        e = g.floor(j / n); k = g.mod(j, n); s = -Wsk / 2 + (k + 0.5) * 2.0 * sy
        return e, s
    def shelf_pos(i):
        e, s = tile(i); x, y, z, yaw = line_pt(e, s, seat_z); return g.vec(x, y, z)
    g.row(shelf, g.count(2 * n), shelf_pos, rot=lambda i: g.vec(0, 0, SK + g.floor(i / n) * math.pi), scale=lambda i: g.vec(1, sy, 1))
    def top_ballast(j):
        e, s = tile(j); x, y, z, yaw = line_pt(e, s, 0.0); return x, y, z
    g.stack(ballast, 2 * n, top_ballast, lambda j: -seat_z, rot=lambda j: g.vec(0, 0, SK + g.floor(j / n) * math.pi), scale_xy=lambda j: (1.0, sy))
    def top_stem(j):
        e, s = tile(j); x, y, z, yaw = line_pt(e, s, seat_z); return x, y, z - 1.0
    g.stack(stem, 2 * n, top_stem, lambda j: top_stem(j)[2] - bed_z, rot=lambda j: g.vec(0, 0, SK + g.floor(j / n) * math.pi), scale_xy=lambda j: (1.0, sy), nmax=60)
    # wing walls: 4 per bridge (end e, side sd), at the ends of the abutment line, running back from the deck end
    spl = math.radians(V('rcc.wing_splay_deg'))      # IRC:78 cl.710.6.9 / IRC:5 cl.101.56: splayed 45 deg; left wing turns to +Y, right to -Y (seen from its own abutment)
    def root(w):
        e = g.floor(w / 2); sd = g.mod(w, 2) * 2 - 1
        x, y, z, yaw = line_pt(e, sd * (Wsk / 2 - V('rcc.wing_t_m') / 2 / g.cos(SK)), 0.0)
        return x, y, z, e * math.pi + SK - sd * spl * (1 - 2 * e)
    sloped_wings(g, wing, root, 4, z_top_bed(g, P, bed_z), bed_z, cap=wing_cap)


# ================================================================================================ RCC girder / slab
def gn_rcc(pieces, suffix=''):
    """RCC T-beam (or solid slab when Girders = 0) bridge: deck tiles, girders, cross girders, bearings, piers with caps and well caps, abutments, edges."""
    g = GN('GN_HTS_Bridge_RCC' + suffix); P = common(g)
    G = g.inp('Girders', 4.0, 0.0, 12.0, desc='T-beams across the deck (0 = solid slab)')
    GS = g.inp('GirderSpacingM', 2.1, 0.5, 4.0); GD = g.inp('GirderDepthM', 1.6, 0.3, 3.5, desc='overall depth, road to soffit minus the wearing coat')
    GDP = g.inp('GirderPieceDepthM', 1.6, 0.3, 3.5, desc='depth the chosen girder piece was modelled at')
    PW = g.inp('PierLengthM', 7.0, 1.0, 30.0, desc='pier wall length across the road (before skew)'); PWN = g.inp('PierPieceLengthM', 8.0, 1.0, 30.0)
    PT = g.inp('PierScaleX', 1.0, 0.3, 2.0, desc='pier top width (IRC:78 by span) / modelled 1.2 m'); XL = g.inp('CrossGirderLines', 3.0, 2.0, 12.0, desc='cross girder lines per span (ends + intermediates at 6 m)')
    CPN = g.inp('CapPieceLengthM', 9.0, 1.0, 30.0)
    WEAR = g.inp('DrawWear', 1.0, 0.0, 1.0, desc='asphalt tiles (56 mm wearing coat, MoST SD/200) on the slab: the drive surface at the road profile (31 Oct: the road mesh stops at the bridge; without them a 56 mm step at each joint)')
    o_g = g.obj('GirderPiece', pieces['SM_HTS_Br_Girder_D1p6_L2']); o_slab = g.obj('SlabPiece', pieces['SM_HTS_Br_DeckSlab_2x2'])
    o_edge = g.obj('EdgePiece', pieces['SM_HTS_Br_CrashBarrier_L2']); o_pier = g.obj('PierPiece', pieces['SM_HTS_Br_PierWall_L8_1m'])
    o_cap = g.obj('CapPiece', pieces['SM_HTS_Br_PierCap_L9']); o_base = g.obj('BasePiece', pieces['SM_HTS_Br_PierBase_L8'])
    L, N, W, H, SK, TH, S = P['L'], P['N'], P['W'], P['H'], P['SK'], P['TH'], P['S']
    bed = -H
    SZ = g.inp('SlabScaleZ', 1.0, 0.5, 2.0, desc='solid slab: depth / piece depth')
    g.part('MoST SD/200, SP:13 | Deck slab + 56 mm asphalt')
    tiles(g, o_slab, P, L, W, sz=SZ)
    g.row(pieces['SM_HTS_Br_DeckWear_2x2'], g.count(g.fit(L, 2.0) * g.fit(W, 2.0) * WEAR), lambda i: g.vec(g.mod(i, g.fit(L, 2.0)) * L / g.fit(L, 2.0), -W / 2 + (g.floor(i / g.fit(L, 2.0)) + 0.5) * W / g.fit(W, 2.0), 0),
          scale=lambda i: g.vec(L / g.fit(L, 2.0) / 2, W / g.fit(W, 2.0) / 2, 1), frame=deck_frame(g, P))
    g.part('IRC:5 Fig.2 | Crash barrier 1.10 m')
    edges(g, o_edge, P, L, W / 2)
    g.part('MoST SD/211 | Girders, cross girders 6 m, bearings')
    # girders: span s, girder k, module m; 20 mm joint at each span end
    M = g.fit(S - 0.04, 2.0); scm = (S - 0.04) / (M * 2.0); gz = GD / GDP
    def gy(k): return -(G - 1) * GS / 2 + k * GS
    g.row(o_g, g.count(N * G * M), lambda i: g.vec(g.floor(i / (M * G)) * S + 0.02 + g.mod(i, M) * 2.0 * scm, gy(g.mod(g.floor(i / M), G)), 0.0),
          scale=lambda i: g.vec(scm, 1, gz), frame=deck_frame(g, P))
    # cross girders: at both ends + mid span (3 per span) in every girder gap
    o_d = g.obj('DiaphragmPiece', pieces['SM_HTS_Br_Diaphragm_D1p5']); DD = g.inp('DiaphragmPieceDepthM', 1.5, 0.3, 3.0)
    t_sl = V('rcc.deck_slab_t_m'); dz_d = g.max(GD - t_sl - 0.15, 0.2) / DD
    def dpos(i):
        gg = g.max(G - 1, 1); s = g.floor(i / (XL * gg)); r = g.mod(i, XL * gg); line = g.floor(r / gg); k = g.mod(r, gg)
        return g.vec(s * S + 0.30 + line * (S - 0.60) / g.max(XL - 1, 1), gy(k) + GS / 2, -WC - t_sl)
    g.row(o_d, g.count(N * XL * g.max(G - 1, 0)), dpos, scale=lambda i: g.vec(1, (GS - V('rcc.girder_web_m')) / 2.0, dz_d), frame=deck_frame(g, P))
    # bearings: two lines per span under every girder
    soffit = -WC - GD
    g.row(pieces['SM_HTS_Br_Bearing'], g.count(N * 2 * G), lambda i: g.vec(g.floor(i / (2 * G)) * S + 0.4 + g.mod(g.floor(i / G), 2) * (S - 0.8), gy(g.mod(i, G)), soffit),
          frame=deck_frame(g, P))
    g.part('IRC:78 cl.710.8.5 | Piers: cap, wall, well cap')
    # piers at the span joints: cap (top = bearing seat), wall stacked to the well cap, well cap top 0.3 m above the bed
    seat = soffit - V('rcc.bearing_h_m'); capd = V('rcc.pier_cap_h_m')
    def joint(j): return g.deck_to_world((j + 1) * S, seat, TH)
    def cap_pos(i): x, z = joint(i); return g.vec(x, 0, z)
    PWsk = PW / g.cos(SK)
    g.row(o_cap, g.count(N - 1), cap_pos, rot=lambda i: g.vec(0, 0, SK), scale=lambda i: g.vec(1, (PWsk + 1.0) / CPN, 1))
    g.stack(o_pier, N - 1, lambda j: (joint(j)[0], 0.0, joint(j)[1] - capd), lambda j: joint(j)[1] - capd - (bed + 0.3), rot=lambda j: g.vec(0, 0, SK),
            scale_xy=lambda j: (PT, PWsk / PWN), nmax=150)
    g.row(o_base, g.count(N - 1), lambda i: g.vec(joint(i)[0], 0, bed + 0.3), rot=lambda i: g.vec(0, 0, SK), scale=lambda i: g.vec(PT, PWsk / PWN, 1))
    g.part('IRC:78 710.6, SP:13 13.5.9 | Abutments + wings')
    abutments(g, P, pieces['SM_HTS_Br_AbutShelf_W2'], pieces['SM_HTS_Br_AbutBallast_W2_1m'], pieces['SM_HTS_Br_AbutStem_W2_1m'], pieces['SM_HTS_Br_WingCol_0p5_1m'], seat, W / 2, bed, wing_cap=pieces['SM_HTS_Br_WingCap_0p5'])
    return g.done()


GENERATORS = dict(rcc_girder=('GN_HTS_Bridge_RCC', gn_rcc), rcc_slab=('GN_HTS_Bridge_RCC', gn_rcc))      # type -> (group name, builder)


# ================================================================================================ masonry arch
def gn_arch(pieces, suffix=''):
    """Stone arch bridge: voussoir courses on the intrados circle of every span, spandrel stacks on both faces down to the extrados (or the
    springing over a pier), masonry abutment mass from the road to the bed, cutwater piers, parapets with coping, splayed masonry wings.
    Arch frame per span k: springing at x = AbutLen + k (S + PierT), intrados crown at z = -(Cushion + Ring). No gradient (old arches are level)."""
    g = GN('GN_HTS_Bridge_Arch' + suffix); P = common(g)
    S = g.inp('ClearSpanM', 30.8, 1.0, 60.0); RISE = g.inp('RiseM', 7.7, 0.1, 30.0); R = g.inp('RadiusM', 19.25, 0.5, 200.0)
    PHI = g.inp('HalfAngleRad', 0.927, 0.01, 1.5708); RING = g.inp('RingM', 1.2, 0.2, 3.0); RINGP = g.inp('RingPieceM', 1.2, 0.2, 3.0)
    CU = g.inp('CushionM', 0.6, 0.0, 5.0); AB = g.inp('AbutLenM', 4.57, 0.0, 50.0); PT = g.inp('PierT', 6.0, 0.5, 20.0)
    NV = g.inp('Voussoirs', 135.0, 3.0, 2000.0); WALK = g.inp('DrawWear', 1.0, 0.0, 1.0, desc='asphalt tiles over the fill between the spandrels: the drive surface and its collision (31 Oct: without them a wheel meets the voussoirs 2-4 m down)')
    o_v = g.obj('VoussoirPiece', pieces['SM_HTS_Br_Voussoir_D1p2_W2'])
    L, N, W, H = P['L'], P['N'], P['W'], P['H']
    bed = -H; zc = -(CU + RING); cz = zc - R; zsp = zc - RISE
    g.part('SP:13 T14.2, Plate 6 | Arch ring (voussoirs)')
    # voussoir courses: span k, course i, tile across the barrel t
    ny = g.fit(W, 2.0); sy = W / (ny * 2.0)
    arcs = 2 * PHI * R / NV / V('arch.voussoir_len_m')
    def vpart(i):
        k = g.floor(i / (NV * ny)); r = g.mod(i, NV * ny); c = g.floor(r / ny); t = g.mod(r, ny)
        a = -PHI + (c + 0.5) * 2 * PHI / NV; cx = AB + S / 2 + k * (S + PT)
        return k, a, t, cx
    def vpos(i):
        k, a, t, cx = vpart(i)
        return g.vec(cx + R * g.sin(a), -W / 2 + (t + 0.5) * 2.0 * sy, cz + R * g.cos(a))
    g.row(o_v, g.count(N * NV * ny), vpos, rot=lambda i: g.vec(0, vpart(i)[1], 0), scale=lambda i: g.vec(arcs, sy, RING / RINGP))
    g.part('IRC:40 cl.403.3.2 | Spandrels, cushion >= 0.5 m')
    # spandrel strips 0.5 m on both faces over the clear length of the spans (+ piers): bottom = extrados at the strip edge nearer the springing
    sw = V('arch.spandrel_strip_m'); CL = N * S + (N - 1) * PT; ns = g.ceil(CL / sw - 1e-4); face = W / 2 - 0.05
    Re = R + RING
    def strip(j):
        side = g.floor(j / ns); q = g.mod(j, ns); x0 = AB + q * sw
        u0 = x0 - AB; k = g.floor(u0 / (S + PT)); lu0 = u0 - k * (S + PT); lu1 = g.min(lu0 + sw, S)
        over_pier = g.gt(lu0, S - 1e-4)
        dx = g.max(g.abs(lu0 - S / 2), g.abs(lu1 - S / 2))          # the strip edge farther from the crown has the lower extrados
        dn = g.min(g.abs(lu0 - S / 2), g.abs(lu1 - S / 2))
        ext = cz + g.sqrt(g.max(Re * Re - dx * dx, 0.0))
        intr = cz + g.sqrt(g.max(R * R - dn * dn, 0.0))               # never below the intrados of the crown-side edge: no steps into the opening
        zb = g.sel(over_pier, zsp, g.max(g.max(ext, intr + 0.02), zsp))
        return side, x0, zb
    def sp_top(j):
        side, x0, zb = strip(j)
        return x0 + side * sw, face * (1 - 2 * side), 0.0
    g.stack(variants(pieces, 'SM_HTS_Br_Spandrel_0p25_1m_U', suffix), 2 * ns, sp_top, lambda j: -strip(j)[2], rot=lambda j: g.vec(0, 0, g.floor(j / ns) * math.pi), nmax=40,
            pick=lambda j: g.mod(g.mod(j, ns), 8) + g.floor(j / ns) * (7 - 2 * g.mod(g.mod(j, ns), 8)))      # right face runs backwards (turned 180 deg)
    g.part('IRC:40 | Abutments: masonry road to bed')
    # abutments: masonry blocks 2 x 2 m from the road to the bed over [0, AbutLen] (start) and [L - AbutLen, L] (end), across the full width
    na = g.fit(AB, 2.0); sa = AB / (na * 2.0)
    def ab_top(j):
        e = g.floor(j / (na * ny)); r = g.mod(j, na * ny); a = g.floor(r / ny); t = g.mod(r, ny)
        return e * (L - AB) + a * 2.0 * sa, -W / 2 + (t + 0.5) * 2.0 * sy, 0.0
    g.stack(pieces['SM_HTS_Br_MasonryBlock_2x2_1m'], 2 * na * ny, ab_top, lambda j: H, scale_xy=lambda j: (sa, sy), nmax=60)
    g.part('IRC:40 cl.403.11.2 | Piers with cutwaters')
    # piers between spans: cutwater piers from the springing down to the bed
    g.stack(pieces['SM_HTS_Br_ArchPier_1m'], N - 1, lambda j: (AB + (j + 1) * S + j * PT + PT / 2, 0.0, zsp), lambda j: zsp - bed, scale_xy=lambda j: (PT / 2.0, W / 10.0), nmax=60)
    g.part('SP:13 13.5.1, 13.5.9 | Parapets 450 mm + wings')
    # parapets over the whole length, wings
    edges(g, pieces['SM_HTS_Br_MasonryParapet_L2'], P, L, W / 2)
    spl = math.radians(V('rcc.wing_splay_deg'))
    def root(w):
        e = g.floor(w / 2); sd = g.mod(w, 2) * 2 - 1
        return e * L, sd * (W / 2 - 0.3), 0.0, e * math.pi - sd * spl * (1 - 2 * e)
    sloped_wings(g, pieces['SM_HTS_Br_MasonryWingCol_0p5_1m'], root, 4, H, bed, cap=pieces['SM_HTS_Br_MasonryWingCap_0p5'])
    g.part('MoST SD/200 | Road surface: 56 mm asphalt')
    g.row(pieces['SM_HTS_Br_DeckWear_2x2'], g.count(g.fit(L, 2.0) * ny * WALK), lambda i: g.vec(g.mod(i, g.fit(L, 2.0)) * L / g.fit(L, 2.0), -W / 2 + (g.floor(i / g.fit(L, 2.0)) + 0.5) * 2 * sy, 0),
          scale=lambda i: g.vec(L / g.fit(L, 2.0) / 2, sy, 1))
    return g.done()


GENERATORS['masonry_arch'] = ('GN_HTS_Bridge_Arch', gn_arch)


# ================================================================================================ steel through truss
def gn_truss(pieces, suffix=''):
    """Through truss per span: end panels with inclined end posts, inner panels (Pratt: diagonals fall to mid span, second half turned 180 deg;
    Warren: every other panel turned), floor beams at the panel points, top bracing, portals, RCC deck tiles and steel railings inside, piers between spans."""
    g = GN('GN_HTS_Bridge_Truss' + suffix); P = common(g)
    NP = g.inp('Panels', 8.0, 2.0, 40.0, desc='panels per span (even)'); HD = g.inp('DepthM', 7.0, 3.0, 20.0, desc='truss depth between chord centres')
    TY = g.inp('TrussHalfSpacingM', 4.5, 1.0, 10.0); WARREN = g.inp('Warren', 0.0, 0.0, 1.0); LAT = g.inp('Lattice', 0.0, 0.0, 1.0, desc='1 = lattice: every panel crossed, vertical end posts')
    o_p = g.obj('PanelPiece', pieces['SM_HTS_Br_TrussPanel_Pratt'])
    L, N, W, H, S = P['L'], P['N'], P['W'], P['H'], P['S']
    PL = S / NP; sx = PL / TRUSS_P; sz = HD / TRUSS_H; zb = TRUSS_ZB
    g.part('IRC:24 cl.504.3, IRC:5 104.4 | Truss girders')
    # panels: span s, side, panel k (inner panels 1..NP-2)
    def pp(i):
        s = g.floor(i / (2 * NP)); r = g.mod(i, 2 * NP); side = g.floor(r / NP); k = g.mod(r, NP)
        turned = g.sel(WARREN, 1 - g.mod(k, 2), g.gt(k, NP / 2 - 0.5))
        return s, side, k, turned
    def inner(i):
        s, side, k, t = pp(i); return g.max(g.gt(k, 0.5) * g.lt(k, NP - 1.5), LAT)
    g.row(o_p, g.count(N * 2 * NP), lambda i: g.vec(pp(i)[0] * S + (pp(i)[2] + pp(i)[3]) * PL, TY * (1 - 2 * pp(i)[1]), zb),
          rot=lambda i: g.vec(0, 0, pp(i)[3] * math.pi), scale=lambda i: g.vec(sx, 1, sz), keep=inner, frame=deck_frame(g, P))
    # end panels: 2 per side per span
    def ep(i):
        s = g.floor(i / 4); r = g.mod(i, 4); side = g.floor(r / 2); e = g.mod(r, 2); return s, side, e
    g.row(pieces['SM_HTS_Br_TrussEndPost'], g.count(N * 4 * LAT), lambda i: g.vec(ep(i)[0] * S + ep(i)[2] * S, TY * (1 - 2 * ep(i)[1]), zb), scale=lambda i: g.vec(1, 1, sz), frame=deck_frame(g, P))
    g.row(pieces['SM_HTS_Br_TrussEnd'], g.count(N * 4 * (1 - LAT)), lambda i: g.vec(ep(i)[0] * S + ep(i)[2] * S, TY * (1 - 2 * ep(i)[1]), zb),
          rot=lambda i: g.vec(0, 0, ep(i)[2] * math.pi), scale=lambda i: g.vec(sx, 1, sz), frame=deck_frame(g, P))
    # Pratt centre vertical
    g.row(pieces['SM_HTS_Br_TrussVertical'], g.count(N * 2 * (1 - WARREN) * (1 - LAT)), lambda i: g.vec(g.floor(i / 2) * S + S / 2, TY * (1 - 2 * g.mod(i, 2)), zb), scale=lambda i: g.vec(1, 1, sz), frame=deck_frame(g, P))
    g.part('IRC:24 | Floor beams, top bracing, portals')
    # floor beams at every panel point, top bracing on the inner bays, portals at the first / last top panel point
    g.row(pieces['SM_HTS_Br_TrussFloorBeam'], g.count(N * (NP + 1)), lambda i: g.vec(g.floor(i / (NP + 1)) * S + g.mod(i, NP + 1) * PL, 0, zb), scale=lambda i: g.vec(1, 2 * TY, 1), frame=deck_frame(g, P))
    g.row(pieces['SM_HTS_Br_TrussTopBracing'], g.count(N * NP), lambda i: g.vec(g.floor(i / NP) * S + g.mod(i, NP) * PL, 0, zb + HD), scale=lambda i: g.vec(sx, 2 * TY, 1),
          keep=lambda i: g.max(g.gt(g.mod(i, NP), 0.5) * g.lt(g.mod(i, NP), NP - 1.5), LAT), frame=deck_frame(g, P))
    g.row(pieces['SM_HTS_Br_TrussPortal'], g.count(N * 2), lambda i: g.vec(g.floor(i / 2) * S + PL * (1 - LAT) + g.mod(i, 2) * (S - 2 * PL * (1 - LAT)), 0, zb + HD), scale=lambda i: g.vec(1, 2 * TY, 1), frame=deck_frame(g, P))
    g.part('MoST SD/200, IRC:5 109.7 | Deck, asphalt, railing')
    tiles(g, pieces['SM_HTS_Br_DeckSlab_2x2'], P, L, W)
    WEAR = g.inp('DrawWear', 1.0, 0.0, 1.0, desc='asphalt tiles (56 mm wearing coat) on the deck slab: the drive surface at the road profile (31 Oct)')
    g.row(pieces['SM_HTS_Br_DeckWear_2x2'], g.count(g.fit(L, 2.0) * g.fit(W, 2.0) * WEAR), lambda i: g.vec(g.mod(i, g.fit(L, 2.0)) * L / g.fit(L, 2.0), -W / 2 + (g.floor(i / g.fit(L, 2.0)) + 0.5) * W / g.fit(W, 2.0), 0),
          scale=lambda i: g.vec(L / g.fit(L, 2.0) / 2, W / g.fit(W, 2.0) / 2, 1), frame=deck_frame(g, P))
    edges(g, pieces['SM_HTS_Br_SteelRailing_L2'], P, L, W / 2)
    g.part('IRC:78 710.6, 710.8.5 | Abutments + piers')
    # supports: abutments at both ends, piers at the joints (as the RCC group, without girders)
    seat = zb - 0.55
    abutments(g, P, pieces['SM_HTS_Br_AbutShelf_W2'], pieces['SM_HTS_Br_AbutBallast_W2_1m'], pieces['SM_HTS_Br_AbutStem_W2_1m'], pieces['SM_HTS_Br_WingCol_0p5_1m'], seat, W / 2, -H, width=2 * TY + 1.0, wing_cap=pieces['SM_HTS_Br_WingCap_0p5'])
    capd = V('rcc.pier_cap_h_m')
    def joint(j): return g.deck_to_world((j + 1) * S, seat, P['TH'])        # the bearing seat on the deck frame (as gn_rcc)
    g.row(pieces['SM_HTS_Br_PierCap_L9'], g.count(N - 1), lambda i: g.vec(joint(i)[0], 0, joint(i)[1]), scale=lambda i: g.vec(1, (2 * TY + 1.0) / 9.0, 1))
    g.stack(pieces['SM_HTS_Br_PierWall_L8_1m'], N - 1, lambda j: (joint(j)[0], 0.0, joint(j)[1] - capd), lambda j: joint(j)[1] - capd + H - 0.3, scale_xy=lambda j: (1.33, 2 * TY / 8.0), nmax=150)
    g.row(pieces['SM_HTS_Br_PierBase_L8'], g.count(N - 1), lambda i: g.vec(joint(i)[0], 0, -H + 0.3), scale=lambda i: g.vec(1.33, 2 * TY / 8.0, 1))
    return g.done()


# ================================================================================================ Bailey (M1, TM 5-277)
def gn_bailey(pieces, suffix=''):
    """Bailey bridge of whole bays (3.048 m): panel trusses each side (Trusses = 1 single, 2 double, 3 triple; one storey), transoms every 1.524 m,
    stringers and chess per bay, end posts, ramps at both ends, bank seats (abutment pieces). Deck top (chess) = road level."""
    g = GN('GN_HTS_Bridge_Bailey' + suffix); P = common(g)
    NB = g.inp('Bays', 10.0, 1.0, 40.0); T = g.inp('Trusses', 2.0, 1.0, 3.0); YI = g.inp('InnerTrussY', 1.94, 1.0, 4.0)
    L, H = NB * BP_L, P['H']
    zp = -(V('bailey.chess_t_m') + 0.102 + V('bailey.transom_d_m')) - 0.102           # panel bottom: chess, stringer, transom on the bottom chord
    def pq(i):
        b = g.floor(i / (2 * T)); r = g.mod(i, 2 * T); side = g.floor(r / T); t = g.mod(r, T); return b, side, t
    g.part('TM 5-277 par.7, 17, 18 | Panels, transoms, chess')
    g.row(pieces['SM_HTS_Br_BaileyPanel'], g.count(NB * 2 * T), lambda i: g.vec(pq(i)[0] * BP_L, (YI + pq(i)[2] * 0.25) * (1 - 2 * pq(i)[1]), zp), frame=deck_frame(g, P))
    g.row(pieces['SM_HTS_Br_BaileyTransom'], g.count(2 * NB + 1), lambda i: g.vec(i * V('bailey.transom_pitch_m'), 0, -(V('bailey.chess_t_m') + 0.102)), frame=deck_frame(g, P))
    g.row(pieces['SM_HTS_Br_BaileyStringers'], g.count(NB), lambda i: g.vec(i * BP_L, 0, -V('bailey.chess_t_m')), frame=deck_frame(g, P))
    g.row(pieces['SM_HTS_Br_BaileyChess'], g.count(NB), lambda i: g.vec(i * BP_L, 0, 0), frame=deck_frame(g, P))
    def eq(i):
        e = g.floor(i / (2 * T)); r = g.mod(i, 2 * T); side = g.floor(r / T); t = g.mod(r, T); return e, side, t
    g.part('TM 5-277 | End posts + ramps')
    g.row(pieces['SM_HTS_Br_BaileyEndPost'], g.count(2 * 2 * T), lambda i: g.vec(eq(i)[0] * L, (YI + eq(i)[2] * 0.25) * (1 - 2 * eq(i)[1]), zp), frame=deck_frame(g, P))
    g.row(pieces['SM_HTS_Br_BaileyRamp'], g.count(2), lambda i: g.vec(i * L, 0, 0), rot=lambda i: g.vec(0, 0, i * math.pi), frame=deck_frame(g, P))
    P2 = dict(P, L=L)
    g.part('IRC:78 cl.710.6 | Bank seats / abutments')
    abutments(g, P2, pieces['SM_HTS_Br_AbutShelf_W2'], pieces['SM_HTS_Br_AbutBallast_W2_1m'], pieces['SM_HTS_Br_AbutStem_W2_1m'], pieces['SM_HTS_Br_WingCol_0p5_1m'],
              zp - 0.11, YI + 0.6, -H, width=2 * (YI + T * 0.25) + 0.6, wing_cap=pieces['SM_HTS_Br_WingCap_0p5'])
    return g.done()


# ================================================================================================ jhula pul (suspension footbridge)
def gn_jhula(pieces, suffix=''):
    """Towers at both ends, main cables on a parabola (sag = SagRatio x span below the saddles), suspenders every 1.2 m to the walkway crossbeams,
    walkway bays on a small upward camber, backstays to anchor blocks behind the towers. Walkway level at the towers = road level (z = 0)."""
    g = GN('GN_HTS_Bridge_Jhula' + suffix); P = common(g)
    SAG = g.inp('SagM', 6.0, 0.1, 60.0); TH = g.inp('TowerHM', 6.0, 2.0, 40.0); CAM = g.inp('CamberM', 1.2, 0.0, 10.0); SY = g.inp('WalkScaleY', 1.0, 0.5, 2.0)
    NH = g.inp('Bays', 50.0, 2.0, 400.0, desc='walkway bays (span / 1.2 m, even)'); BL = g.inp('BackstayM', 12.0, 2.0, 80.0)
    S = P['L']; pl = S / NH; zs = TH + 0.18; yc = 0.9 * SY
    def cz(x): return zs - 4 * SAG * x * (S - x) / (S * S)
    def dz(x): return 4 * CAM * x * (S - x) / (S * S)
    g.part('S18 Annex II | Walkway 1.06 m, netting')
    # walkway bays, pitched along the camber
    g.row(pieces['SM_HTS_Br_WalkDeck_Steel_1p2'], g.count(NH), lambda i: g.vec(i * pl, 0, dz(i * pl)),
          rot=lambda i: g.vec(0, -g.atan2(dz((i + 1) * pl) - dz(i * pl), pl), 0), scale=lambda i: g.vec(pl / 1.2, SY, 1))
    MESH = g.inp('Netting', 1.0, 0.0, 1.0, desc='1 = wire-mesh netting panels on both walkway sides')
    def mp(i):
        side = g.floor(i / NH); k = g.mod(i, NH); return side, k
    g.row(pieces['SM_HTS_Br_JhulaMesh_1p2'], g.count(2 * NH * MESH),
          lambda i: g.vec((mp(i)[1] + mp(i)[0]) * pl, (V('jhula.walkway_m') / 2 + 0.02) * SY * (1 - 2 * mp(i)[0]), dz((mp(i)[1] + mp(i)[0]) * pl)),
          rot=lambda i: g.vec(0, -g.atan2(dz((mp(i)[1] + 1) * pl) - dz(mp(i)[1] * pl), pl) * (1 - 2 * mp(i)[0]), mp(i)[0] * math.pi), scale=lambda i: g.vec(pl / 1.2, 1, 1))
    g.part('S19 F2.3.2, F2.5 | Main cables 32 mm, sag')
    # main cables (2 x NH segments)
    def cs(i):
        side = g.floor(i / NH); k = g.mod(i, NH); x0 = k * pl; x1 = x0 + pl; return side, x0, x1
    g.row(pieces['SM_HTS_Br_Cable_1m'], g.count(2 * NH), lambda i: g.vec(cs(i)[1], yc * (1 - 2 * cs(i)[0]), cz(cs(i)[1])),
          rot=lambda i: g.vec(0, -g.atan2(cz(cs(i)[2]) - cz(cs(i)[1]), pl), 0),
          scale=lambda i: g.vec(g.sqrt(pl * pl + (cz(cs(i)[2]) - cz(cs(i)[1])) ** 2), 1, 1))
    # suspenders at the inner panel points, both sides
    def hs(i):
        side = g.floor(i / (NH - 1)); k = g.mod(i, NH - 1) + 1; return side, k * pl
    g.row(pieces['SM_HTS_Br_Hanger_1m'], g.count(2 * (NH - 1)), lambda i: g.vec(hs(i)[1], yc * (1 - 2 * hs(i)[0]), dz(hs(i)[1]) - 0.05),
          scale=lambda i: g.vec(1, 1, cz(hs(i)[1]) - dz(hs(i)[1]) + 0.05))
    g.part('S19 Table F.3.1 | Towers, backstays, anchors')
    # towers, backstays, anchors
    o_t = g.obj('TowerPiece', pieces['SM_HTS_Br_JhulaTower_H6']); TP = g.inp('TowerPieceHM', 6.0, 1.0, 40.0)
    g.row(o_t, g.count(2), lambda i: g.vec(i * S, 0, 0), rot=lambda i: g.vec(0, 0, i * math.pi), scale=lambda i: g.vec(1, 1, TH / TP))
    def bs(i):
        e = g.floor(i / 2); side = g.mod(i, 2); return e, side
    ax = lambda e: -BL + e * (S + 2 * BL)
    g.row(pieces['SM_HTS_Br_Cable_1m'], g.count(4), lambda i: g.vec(bs(i)[0] * S, yc * (1 - 2 * bs(i)[1]), zs),
          rot=lambda i: g.vec(0, -g.atan2(-1.0 - zs, ax(bs(i)[0]) - bs(i)[0] * S), 0),
          scale=lambda i: g.vec(g.sqrt(BL * BL + (zs + 1.0) ** 2), 1, 1))
    g.row(pieces['SM_HTS_Br_JhulaAnchor'], g.count(2), lambda i: g.vec(ax(i), 0, 0), rot=lambda i: g.vec(0, 0, i * math.pi))
    return g.done()


# ================================================================================================ causeway, box and pipe culverts
def gn_culvert(pieces, suffix=''):
    """Kind 0 causeway (flush slab, or vented cells when HeightM > 0.3), 1 box culvert (cells along X, barrel along Y), 2 pipe culvert (NP4 rows,
    env-gap headwalls). Road along +X; the stream crosses along Y."""
    g = GN('GN_HTS_Bridge_Culvert' + suffix); P = common(g)
    KIND = g.inp('Kind', 0.0, 0.0, 2.0); CW = g.inp('CellWM', 2.0, 0.5, 8.0); CT = g.inp('CellWallM', 0.36, 0.1, 1.5); BARREL = g.inp('BarrelM', 9.0, 1.0, 60.0)
    DS = g.inp('DownSign', 1.0, -1.0, 1.0, desc='+1: downstream (valley) side is left = +Y'); FALL = g.inp('PipeFall', 1 / 30.0, 0.0, 0.2, desc='pipe gradient (SP:48-2023 >= 1 in 30)')
    o_cell = g.obj('CellPiece', pieces['SM_HTS_Br_BoxCell_2x2_1m'])
    L, N, W, H = P['L'], P['N'], P['W'], P['H']
    k0 = g.lt(KIND, 0.5); k1 = g.gt(KIND, 0.5) * g.lt(KIND, 1.5); k2 = g.gt(KIND, 1.5)
    vented = g.gt(H, 0.3)
    g.part('SP:82 3.2.2, SP:48 F8.15 | Causeway')
    # causeway: slab tiles on the bed (flush) or vented cells; cut-off walls on both edges; kerb runs (1.5 m + 0.3 m gaps)
    nx = g.fit(L, 2.0); ny = g.fit(W, 2.0)
    def tile(i): return g.vec(g.mod(i, nx) * L / nx, -W / 2 + (g.floor(i / nx) + 0.5) * W / ny, 0)
    g.row(pieces['SM_HTS_Br_CauseSlab_2x2'], g.count(nx * ny * k0 * (1 - vented)), tile, scale=lambda i: g.vec(L / nx / 2, W / ny / 2, 1))
    g.row(pieces['SM_HTS_Br_CauseVent_D1p0_2x2'], g.count(nx * ny * k0 * vented), tile, scale=lambda i: g.vec(L / nx / 2, W / ny / 2, H / 1.35))
    nc = g.fit(L, 2.0); scc = L / (nc * 2.0)
    down_side = (1 - DS) / 2                              # edge index of the downstream side: 0 = +Y, 1 = -Y
    for piece_name, is_down in (('SM_HTS_Br_CauseCutoff_L2', 0.0), ('SM_HTS_Br_CauseCutoff_D2_L2', 1.0)):     # 1 m upstream, 2 m downstream (SP:48 Fig 8.15)
        g.row(pieces[piece_name], g.count(2 * nc * k0), lambda i: g.vec((g.mod(i, nc) + g.floor(i / nc)) * 2.0 * scc, W / 2 * (1 - 2 * g.floor(i / nc)), -H * vented),
              rot=lambda i: g.vec(0, 0, g.floor(i / nc) * math.pi), scale=lambda i: g.vec(scc, 1, 1),
              keep=lambda i, d=is_down: 1 - g.abs(g.abs(g.floor(i / nc) - down_side) - (1 - d)))      # deep wall on the downstream edge only
    PP = 2 * L / nx                                       # guide posts at every second tile joint (~4 m [design]): between the vents, the 0.5 m buried foot clear of them
    npst = g.floor(L / PP + 1e-4) + 1
    nk = g.floor(L / 1.8)                                 # kerb runs 1.5 m + 0.3 m gaps (SP:20 cl.7.8.1), skipped where a post stands
    def kerb_keep(i):
        c = 0.15 + g.mod(i, nk) * 1.8 + 0.75; d = g.abs(c - g.round(c / PP) * PP); return g.gt(d, 0.92) * k0
    g.row(pieces['SM_HTS_Br_CauseKerb_L1p5'], g.count(2 * nk * k0), lambda i: g.vec(0.15 + g.mod(i, nk) * 1.8 + g.floor(i / nk) * 1.5, W / 2 * (1 - 2 * g.floor(i / nk)), 0),
          rot=lambda i: g.vec(0, 0, g.floor(i / nk) * math.pi), keep=kerb_keep)
    external = pieces                                     # env-gap pieces are imported into the same dict (make_bridge_kit.external_pieces)
    if external.get('SM_HTS_Rd_CausewayPost'):
        g.row(external['SM_HTS_Rd_CausewayPost'], g.count(2 * npst * k0), lambda i: g.vec(g.clamp(g.mod(i, npst) * PP, 0.2, L - 0.2), (W / 2 - 0.15) * (1 - 2 * g.floor(i / npst)), 0))      # end posts 0.2 m in from the slab ends
    g.part('IRC:SP:13 cl.14.5 | Box culvert cells + wings')
    # box culvert: N cells at pitch CW + 2 CT along X, barrel in 1 m modules along Y, top slab top at the road (no cushion)
    nb = g.ceil(BARREL - 1e-4); sb = BARREL / nb; pitch = CW + 2 * CT
    g.row(o_cell, g.count(N * nb * k1), lambda i: g.vec((g.floor(i / nb) + 0.5) * pitch, -BARREL / 2 + g.mod(i, nb) * sb, 0), scale=lambda i: g.vec(1, sb, 1))
    def croot(w):                                           # splayed 45 deg out of the culvert ends
        return g.floor(w / 2) * N * pitch, (BARREL / 2) * (1 - 2 * g.mod(w, 2)), 0.0, -(1 - 2 * g.mod(w, 2)) * (math.pi / 4 + g.floor(w / 2) * math.pi / 2)
    sloped_wings(g, pieces['SM_HTS_Br_WingCol_0p5_1m'], croot, 4 * k1, H, -H, cap=pieces['SM_HTS_Br_WingCap_0p5'])
    g.part('SP:48 2.10.5.2, SP:13 13.3.3 | Pipe culvert')
    # pipe culvert: N rows of NP4 pipes (pitch D + 2 x wall + 0.6 m [design]), barrels of 2.5 m along Y, invert on the bed, env-gap headwalls at both ends
    np_ = g.ceil(BARREL / 2.5 - 1e-4); pp = 3.6      # INTERIM: env-gap's headwall is single-pipe and 3.6 m wide; real rows are ~D + 0.8 apart (multi-pipe headwall asked from env-gap)
    th = g.atan(FALL); sb2 = BARREL / (np_ * 2.5)
    def pz(y): return -H + (BARREL / 2 - DS * y) * FALL     # invert falls toward the outlet on the downstream side (SP:48-2023 cl.2.10.5.2(a))
    g.row(pieces['SM_HTS_Br_PipeBarrel_D1p2_L2p5'], g.count(N * np_ * k2), lambda i: g.vec((g.floor(i / np_) + 0.5) * pp, -BARREL / 2 + g.mod(i, np_) * 2.5 * sb2, pz(-BARREL / 2 + g.mod(i, np_) * 2.5 * sb2)),
          rot=lambda i: g.vec(-DS * th, 0, 0), scale=lambda i: g.vec(1, sb2 / g.cos(th), 1))
    if external.get('SM_HTS_Rd_Culvert_Head_D1200'):
        g.row(external['SM_HTS_Rd_Culvert_Head_D1200'], g.count(N * 2 * k2), lambda i: g.vec((g.floor(i / 2) + 0.5) * pp, (BARREL / 2) * (1 - 2 * g.mod(i, 2)), pz((BARREL / 2) * (1 - 2 * g.mod(i, 2)))),
              rot=lambda i: g.vec(0, 0, g.mod(i, 2) * math.pi))
    edges(g, pieces['SM_HTS_Br_MasonryParapet_L2'], P, N * pitch, W / 2, on=k1)
    return g.done()


GENERATORS.update(steel_truss=('GN_HTS_Bridge_Truss', gn_truss), bailey=('GN_HTS_Bridge_Bailey', gn_bailey), jhula=('GN_HTS_Bridge_Jhula', gn_jhula),
                  causeway=('GN_HTS_Bridge_Culvert', gn_culvert), box_culvert=('GN_HTS_Bridge_Culvert', gn_culvert), pipe_culvert=('GN_HTS_Bridge_Culvert', gn_culvert))
