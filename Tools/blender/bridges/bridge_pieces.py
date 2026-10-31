"""Bridge kit pieces (Blender, hts_infra Part): real-size modules that the assemblers TILE (Geometry Nodes here, road-real-scale's C++ in the game).
Numbers: bridge_params.DIMS (value, tag, source). Frames (all pieces): 1 unit = 1 m, travel +X, left +Y, Z up.
  deck modules     origin at the module start (x = 0), on the deck centre line or the member axis, z = 0 = road surface (top of the wearing coat)
  edge modules     (barriers, railings, parapets) origin at the deck edge, the body inside it (-Y); the right side is the same piece turned 180 deg
  stacks           (piers, abutments, walls, tower legs) origin at the TOP centre, body down to z = -1 (1 m module); the assembler stacks them
  free-scale       cables / hangers: unit length along their axis, the assembler scales that axis (texture-free members)
Each piece: closed shells, n-gons triangulated, UCX boxes, materials M_HTS_Infra_*, colour + dirt in the vertex colour (two finishes: clean / _Old)."""
import math, os, sys
import bmesh
from mathutils import Vector
HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = next((p for p in (os.path.normpath(os.path.join(HERE, '..')), os.path.normpath(os.path.join(HERE, '..', '..', 'HimalayanTruckSim', 'Tools', 'blender'))) if os.path.exists(os.path.join(p, 'hts_infra.py'))), None)
sys.path.insert(0, TOOLS); sys.path.insert(0, HERE)
import hts_infra as H
from hts_infra import Part
import bridge_params as BP
V = BP.V

C = dict(H.C, rcc=(0.66, 0.65, 0.62), rcc_old=(0.52, 0.51, 0.48), stone_k=(0.58, 0.53, 0.46), ashlar=(0.64, 0.60, 0.52), silver=(0.70, 0.71, 0.70),
         bro_green=(0.165, 0.222, 0.198), rust_plate=(0.40, 0.32, 0.28), timber=(0.40, 0.27, 0.15), black=(0.05, 0.05, 0.05), whitewash=(0.88, 0.88, 0.84), yellow=(0.95, 0.70, 0.04))
WC = V('gen.wearing_coat_m')
# bro_green: photo-measured (Tandi B11, sunlit members, paint / sunlit-concrete ratio in linear light, 31 Oct): dark blue-green; the old (0.20, 0.30, 0.18)
# rendered ~1.8x too bright and too yellow. Colours are sRGB (the 'Col' attribute is BYTE_COLOR).
FIN_CLEAN = dict(bevel=0.006, seg=1, subdiv=0.6, dirt=0.35)
FIN_OLD = dict(bevel=0.006, seg=1, subdiv=0.6, dirt=1.0, old=True)
PIECES = []          # (builder, group, note, free_scale)


def piece(group, note='', free_scale=()):
    def deco(fn):
        PIECES.append((fn, group, note, tuple(free_scale))); return fn
    return deco


TILE_XY = [('x', 0.0), ('x', 2.0), ('y', -1.0), ('y', 1.0)]
ALONG_X = [('x', 0.0), ('x', 2.0)]
STACK = [('z', -1.0), ('z', 0.0)]
STACK_Y = STACK + [('y', -1.0), ('y', 1.0)]


def _new(name, fin, joints=()):
    p = Part(name); p.finish = dict(fin); p.joints = list(joints); return p


# ================================================================================================ deck
@piece('deck', 'slab tile 2 x 2 m; tile along X and across Y; scale 0.8-1.25 to fit')
def deck_slab(fin, tint):
    t = V('rcc.deck_slab_t_m'); p = _new('SM_HTS_Br_DeckSlab_2x2', fin, TILE_XY)
    p.box(0, 2, -1, 1, -WC - t, -WC, 'conc', tint)
    p.col(0, 2, -1, 1, -WC - t, -WC); return p


@piece('deck', 'asphalt wearing coat tile 2 x 2 m (only where the road mesh does not run over the bridge)')
def deck_wear(fin, tint):
    p = _new('SM_HTS_Br_DeckWear_2x2', fin, TILE_XY); p.finish['dirt'] *= 0.5
    p.box(0, 2, -1, 1, -WC, 0.0, 'rubber', C['asphalt'])
    p.col(0, 2, -1, 1, -WC, 0.0); return p


def solid_slab(depth):
    @piece('deck', 'solid RCC slab deck tile, depth %.1f m (span / 12); scale Z 0.8-1.25 to the span' % depth)
    def b(fin, tint):
        p = _new('SM_HTS_Br_SolidSlab_D%s_2x2' % _n(depth), fin, TILE_XY)
        p.box(0, 2, -1, 1, -WC - depth, -WC, 'conc', tint); p.col(0, 2, -1, 1, -WC - depth, -WC); return p
    return b


def _n(v): return ('%.2f' % v).rstrip('0').rstrip('.').replace('.', 'p')


for _d in (0.5, 0.8): solid_slab(_d)


def girder(depth):
    """RCC T-beam web + bottom bulb below the deck slab (the slab tiles are the flange). depth = overall (slab top to girder soffit)."""
    @piece('deck', 'RCC T-beam web, overall depth %.1f m (span / 12); 2 m module along X; scale Z 0.85-1.15' % depth)
    def b(fin, tint):
        t = V('rcc.deck_slab_t_m'); w = V('rcc.girder_web_m') / 2; wb = V('rcc.girder_bulb_m') / 2; hb = 0.25
        top = -WC - t + 0.02; bot = -WC - depth
        prof = [(-wb, bot), (wb, bot), (wb, bot + hb), (w, bot + hb + 0.15), (w, top), (-w, top), (-w, bot + hb + 0.15), (-wb, bot + hb)]
        p = _new('SM_HTS_Br_Girder_D%s_L2' % _n(depth), fin, ALONG_X)
        p.sweep(prof, (0, 0, 0), (2, 0, 0), up=(0, 0, 1), mat='conc', tint=tint)
        p.col(0, 2, -wb, wb, bot, top); return p
    return b


GIRDER_DEPTHS = (1.2, 1.6, 2.0)
for _d in GIRDER_DEPTHS: girder(_d)


def diaphragm(depth):
    @piece('deck', 'cross girder between two T-beams: 2.0 m nominal clear gap across Y, %.1f m deep below the slab, origin at the gap centre on the slab soffit; scale Y to the gap' % depth)
    def b(fin, tint):
        tt = V('rcc.diaphragm_t_m') / 2
        p = _new('SM_HTS_Br_Diaphragm_D%s' % _n(depth), fin, [('y', -1.0), ('y', 1.0)])
        p.box(-tt, tt, -1.0, 1.0, -depth, 0.0, 'conc', tint)
        p.col(-tt, tt, -1.0, 1.0, -depth, 0.0); return p
    return b


DIAPHRAGM_DEPTHS = (0.9, 1.5)
for _d in DIAPHRAGM_DEPTHS: diaphragm(_d)


@piece('deck', 'elastomeric bearing on a pedestal; origin = top centre (girder soffit)')
def bearing(fin, tint):
    p = _new('SM_HTS_Br_Bearing', fin); p.finish['subdiv'] = 0
    p.box(-0.20, 0.20, -0.25, 0.25, -0.05, 0.0, 'rubber', C['black'])
    p.box(-0.30, 0.30, -0.35, 0.35, -V('rcc.bearing_h_m'), -0.05, 'conc', tint)
    return p


@piece('edge', 'RCC crash barrier (New Jersey face) 2 m module; origin at the deck edge, body to -Y; right side = turn 180 deg about Z and start at x + 2')
def crash_barrier(fin, tint):
    h = V('gen.crash_barrier_h_m'); b = V('gen.crash_barrier_w_m'); tw = V('gen.crash_barrier_top_m')
    # IRC:5-2015 Fig.2: back face battered 50, top 175, front face 50 batter over the upper 750, 175 slope over 250, 100 vertical kerb
    prof = [(0.0, -WC - 0.02), (0.0, 0.0), (-0.05, h), (-0.05 - tw, h), (-0.05 - tw - 0.05, 0.35), (-b, 0.10), (-b, -WC - 0.02)]
    p = _new('SM_HTS_Br_CrashBarrier_L2', fin, ALONG_X)
    p.sweep(prof, (0, 0, 0), (2, 0, 0), up=(0, 0, 1), mat='conc', tint=tint)
    p.col(0, 2, -b, 0.0, -WC, h); return p


@piece('edge', 'old-style RCC post-and-rail railing on a safety kerb, 2 m module (post at x = 0; add one SM_HTS_Br_RailPost at the far end)')
def rcc_post_railing(fin, tint):
    hr = V('gen.railing_h_m'); kw, kh = V('gen.rail_kerb_w_m'), V('gen.kerb_h_m')
    p = _new('SM_HTS_Br_RccRailing_L2', fin, ALONG_X)
    p.box(0, 2, -kw, 0.0, -WC - 0.02, kh, 'conc', tint)
    _rail_post(p, 0.0, kh, hr, tint)
    for z in (kh + 0.35, hr - 0.08):
        p.box(0.10, 1.90, -0.15, -0.05, z - 0.06, z + 0.06, 'conc', tint)
    p.col(0, 2, -kw, 0, -WC, hr); return p


def _rail_post(p, x, z0, hr, tint):
    p.box(x - 0.10 if x > 0 else 0.0, x + 0.10, -0.20, 0.0, z0, hr, 'conc', tint)


@piece('edge', 'end post of the RCC railing (x = 0 .. 0.1)')
def rail_post(fin, tint):
    p = _new('SM_HTS_Br_RailPost', fin); p.box(-0.10, 0.0, -0.20, 0.0, 0.225, V('gen.railing_h_m'), 'conc', tint); return p


# ================================================================================================ substructure (stacks)
def pier_wall(length):
    @piece('stack', 'solid wall pier with round cutwaters, 1 m module; plan %.0f m across the road x %.1f m; origin top centre; stack down to the bed; X scales to the IRC:78 top width' % (length, V('rcc.pier_wall_t_m')), free_scale=('x', 'z'))
    def b(fin, tint):
        t = V('rcc.pier_wall_t_m') / 2; L = length / 2 - t; n = 8
        xy = [(t * math.cos(math.pi * k / n), L + t * math.sin(math.pi * k / n)) for k in range(n + 1)] + \
             [(t * math.cos(math.pi + math.pi * k / n), -L + t * math.sin(math.pi + math.pi * k / n)) for k in range(n + 1)]      # counter-clockwise: +Y cutwater, then -Y
        p = _new('SM_HTS_Br_PierWall_L%s_1m' % _n(length), fin, STACK)
        p.prism(xy, -1.0, 0.0, 'conc', tint); p.col(-t, t, -L - t, L + t, -1.0, 0.0); return p
    return b


PIER_LENGTHS = (5.0, 8.0)
for _l in PIER_LENGTHS: pier_wall(_l)


def pier_cap(length):
    @piece('stack', 'pier cap beam %.0f m across the road, 1.8 m along it, 1.0 m deep with a chamfered soffit; origin top centre (bearing seat)' % length, free_scale=('z',))
    def b(fin, tint):
        hx, hy, d = 0.9, length / 2, V('rcc.pier_cap_h_m')
        p = _new('SM_HTS_Br_PierCap_L%s' % _n(length), fin)
        lo = [(-hx + 0.15, -hy + 0.3, -d), (hx - 0.15, -hy + 0.3, -d), (hx - 0.15, hy - 0.3, -d), (-hx + 0.15, hy - 0.3, -d)]
        mid = [(-hx, -hy, -d * 0.45), (hx, -hy, -d * 0.45), (hx, hy, -d * 0.45), (-hx, hy, -d * 0.45)]
        hi = [(-hx, -hy, 0.0), (hx, -hy, 0.0), (hx, hy, 0.0), (-hx, hy, 0.0)]
        p.loft(lo, mid, 'conc', tint, cap_top=False, cap_bot=True); p.loft(mid, hi, 'conc', tint, cap_top=True, cap_bot=False)
        p.col(-hx, hx, -hy, hy, -d, 0.0); return p
    return b


for _l in (6.0, 9.0): pier_cap(_l)


def pier_base(length):
    @piece('stack', 'well cap / footing seen at the bed: pier plan + 0.6 m each way, 1 m module, origin top centre', free_scale=('x', 'z'))
    def b(fin, tint):
        t = V('rcc.pier_wall_t_m') / 2 + 0.6; L = length / 2 + 0.6
        p = _new('SM_HTS_Br_PierBase_L%s' % _n(length), fin)
        p.box(-t, t, -L, L, -1.0, 0.0, 'conc', tint); p.col(-t, t, -L, L, -1.0, 0.0); return p
    return b


for _l in PIER_LENGTHS: pier_base(_l)


@piece('stack', 'abutment bearing shelf 2 m wide (across Y), front face at x = +0.75, 1 m deep; origin at the deck end line on the shelf top; tile across the width', free_scale=('z',))
def abut_shelf(fin, tint):
    s = V('rcc.abut_seat_m'); t = V('rcc.abut_wall_t_m')
    p = _new('SM_HTS_Br_AbutShelf_W2', fin, [('y', -1.0), ('y', 1.0)])
    p.box(s - t - 0.3, s, -1, 1, -1.0, 0.0, 'conc', tint); p.col(s - t - 0.3, s, -1, 1, -1.0, 0.0); return p


@piece('stack', 'ballast (dirt) wall above the shelf, behind the deck end: x -0.30..0, 1 m module, stack from the shelf up to the road', free_scale=('z',))
def abut_ballast(fin, tint):
    p = _new('SM_HTS_Br_AbutBallast_W2_1m', fin, STACK_Y)
    t = V('rcc.dirt_wall_t_m'); p.box(-t - 0.02, -0.02, -1, 1, -1.0, 0.0, 'conc', tint); p.col(-t - 0.02, -0.02, -1, 1, -1.0, 0.0); return p


@piece('stack', 'abutment stem below the shelf: front face at x = +0.75, %.1f m thick, 1 m module' % V('rcc.abut_wall_t_m'), free_scale=('z',))
def abut_stem(fin, tint):
    s = V('rcc.abut_seat_m'); t = V('rcc.abut_wall_t_m')
    p = _new('SM_HTS_Br_AbutStem_W2_1m', fin, STACK_Y)
    p.box(s - t, s, -1, 1, -1.0, 0.0, 'conc', tint); p.col(s - t, s, -1, 1, -1.0, 0.0); return p


def wing_col(name, mat, colkey, t):
    @piece('stack', 'wing wall column 0.5 m along -X, %.2f m thick, 1 m module; origin top front centre; the generators stack one column per 0.5 m of the wing '
                    '(length 1.5 x height, top on the 1:1.5 embankment + 0.1 m: IRC:SP:13-2004 cl.13.5.9, IRC:78 cl.710.6.6), splayed 45 deg' % t, free_scale=('z',))
    def b(fin, tint):
        p = _new(name, fin, [('x', -0.5), ('x', 0.0), ('z', -1.0), ('z', 0.0)])
        c = tint if colkey is None else aged(colkey, fin)
        p.box(-0.5, 0.0, -t / 2, t / 2, -1.0, 0.0, mat, c); p.col(-0.5, 0.0, -t / 2, t / 2, -1.0, 0.0); return p
    return b


# ================================================================================================ masonry arch (stone; SP:13 Plate 6, IRC:40)
def aged(key, fin):
    """Colour of a non-concrete piece: the _Old finish is darker and browner (soot, lichen)."""
    c = C[key]
    return (c[0] * 0.82, c[1] * 0.80, c[2] * 0.76) if fin.get('old') else c


def voussoir(depth, r_ref):
    """One course of the arch ring across 2 m of the barrel: intrados length 0.45 m (design), radial depth `depth`, cut as a wedge for radius r_ref
    (the variant with the nearest ring depth also has the nearest radius: ring ~ sqrt(R), SP:13 Plate 6). Origin = intrados centre, X tangent, Z radial out."""
    @piece('arch', 'voussoir course 2 m across the barrel, ring %.1f m, wedge for R %.0f m; origin intrados centre; X along the arc, Z radial; scale Z to the ring' % (depth, r_ref))
    def b(fin, tint):
        a = V('arch.voussoir_len_m') / 2; k = (r_ref + depth) / r_ref
        p = _new('SM_HTS_Br_Voussoir_D%s_W2' % _n(depth), fin, [('y', -1.0), ('y', 1.0)])
        lo = [(-a, -1.0, 0.0), (a, -1.0, 0.0), (a * k, -1.0, depth), (-a * k, -1.0, depth)]
        hi = [(x, 1.0, z) for x, y, z in lo]
        p.loft(hi, lo, 'stone', aged('ashlar', fin))          # rings at y = +1 then -1: outward winding
        p.col(-a, a, -1.0, 1.0, 0.0, depth); return p
    return b


VOUSSOIR_DEPTHS = ((0.6, 4.0), (0.9, 9.0), (1.2, 16.0))
for _d, _r in VOUSSOIR_DEPTHS: voussoir(_d, _r)


SPANDREL_UV = 8          # 8 x 0.25 m = 2 m = one texture repeat (TILE_M): strip k is cut from x = 0.25 k of a 2 m wall, so its UVs carry on from strip k - 1


def spandrel(k):
    @piece('arch', 'spandrel wall strip 0.25 m along X (UV variant %d of %d: place it at strip index mod %d), %.2f m thick (body to -Y from the face), 1 m module; '
                   'origin top front corner on the face; stack from the road down to the extrados' % (k, SPANDREL_UV, SPANDREL_UV, V('arch.spandrel_t_m')), free_scale=('z',))
    def b(fin, tint):
        t = V('arch.spandrel_t_m'); w = V('arch.spandrel_strip_m'); x0 = k * w
        p = _new('SM_HTS_Br_Spandrel_0p25_1m_U%d' % k, fin, [('x', 0.0), ('x', w), ('z', -1.0), ('z', 0.0)])
        p.box(x0, x0 + w, -t, 0.0, -1.0, 0.0, 'stone', aged('stone_k', fin))
        for v in p.bm.verts: v.co.x -= x0                 # UVs stay those of the 2 m wall; the geometry moves back to the origin
        p.col(0.0, w, -t, 0.0, -1.0, 0.0); return p
    return b


for _k in range(SPANDREL_UV): spandrel(_k)


@piece('edge', 'masonry parapet 2 m (0.45 m thick, SP:13 cl.13.5.1) with a 0.15 m coping (IRC:40 cl.403.15) and a string course at road level; origin at the deck edge')
def masonry_parapet(fin, tint):
    t = V('arch.parapet_t_m'); h = V('gen.railing_h_m'); ct = V('arch.coping_t_m')
    p = _new('SM_HTS_Br_MasonryParapet_L2', fin, ALONG_X)
    p.box(0, 2, -t, 0.0, -0.30, h - ct, 'stone', aged('stone_k', fin))
    p.box(0, 2, -t - 0.04, 0.04, h - ct, h, 'stone', aged('ashlar', fin))                     # coping, 40 mm drip both sides
    p.box(0, 2, -t + 0.10, 0.08, -0.30, -0.08, 'stone', aged('ashlar', fin))                   # string course, 80 mm proud of the face
    p.col(0, 2, -t, 0.0, -0.30, h); return p


@piece('stack', 'masonry block 2 x 2 m in plan, 1 m module: abutment and approach mass of arch bridges; origin = road level at centre-start (x 0..2), the block hangs one wearing coat below it', free_scale=('z',))
def masonry_block(fin, tint):
    # top under the asphalt tile (DeckWear -WC..0), as the RCC deck slab: at z = 0 both top faces z-fought (31 Oct, Kosi in game: stone patches through the asphalt)
    p = _new('SM_HTS_Br_MasonryBlock_2x2_1m', fin, [('x', 0.0), ('x', 2.0), ('y', -1.0), ('y', 1.0), ('z', -1.0 - WC), ('z', -WC)])
    p.box(0, 2, -1, 1, -1.0 - WC, -WC, 'stone', aged('stone_k', fin)); p.col(0, 2, -1, 1, -1.0 - WC, -WC); return p


@piece('stack', 'masonry arch pier with pointed cutwaters, 1 m module, 2.0 m thick along X, 10 m across with 1.5 m cutwaters; origin top centre; X and Y scale to the bridge (risk: stretched texture on narrow decks)', free_scale=('x', 'y', 'z'))
def arch_pier(fin, tint):
    t = 1.0; L = 5.0; c = 1.5
    xy = [(t, -L), (t, L), (0.0, L + c), (-t, L), (-t, -L), (0.0, -L - c)]
    p = _new('SM_HTS_Br_ArchPier_1m', fin, [('z', -1.0), ('z', 0.0)])
    p.prism(xy, -1.0, 0.0, 'stone', aged('stone_k', fin)); p.col(-t, t, -L - c, L + c, -1.0, 0.0); return p


wing_col('SM_HTS_Br_WingCol_0p5_1m', 'conc', None, V('rcc.wing_t_m'))
wing_col('SM_HTS_Br_MasonryWingCol_0p5_1m', 'stone', 'stone_k', 0.6)


def wing_cap(name, mat, colkey, t):
    @piece('stack', 'wing wall cap: wedge 0.5 m long rising 1 in 1.5 toward the abutment (the embankment slope), %.2f m thick; sits on the wing column top; '
                    'origin = the column top at its near (high) edge, x = 0; it covers x -0.5..0' % t)
    def b(fin, tint):
        h = 0.5 / 1.5; c = tint if colkey is None else aged(colkey, fin)
        p = _new(name, fin, [('x', -0.5), ('x', 0.0)])
        lo = [(0.0, -t / 2, 0.0), (-0.5, -t / 2, 0.0), (0.0, -t / 2, h)]
        hi = [(x, t / 2, z) for x, y, z in lo]
        p.loft(lo, hi, mat, c)                      # ring at -y then +y: outward winding (volume test)
        p.col(-0.5, 0.0, -t / 2, t / 2, 0.0, h); return p
    return b


wing_cap('SM_HTS_Br_WingCap_0p5', 'conc', None, V('rcc.wing_t_m'))
wing_cap('SM_HTS_Br_MasonryWingCap_0p5', 'stone', 'stone_k', 0.6)


# ================================================================================================ steel truss (through truss; IRC:24, clearance IRC:5; photos B11 Tandi, B12 Khairna)
TRUSS_P, TRUSS_H, TRUSS_ZB = 5.5, 7.0, -0.5     # panel, depth between chord centres, bottom chord centre below the road (design: panel ~ depth [mem])


def _member(p, a, b, w, d, mat, tint):
    """A rectangular steel member from a to b: w across (Y), d in the truss plane."""
    a = Vector(a); b = Vector(b); ax = (b - a); L = ax.length; ax.normalize()
    ay = Vector((0, 1, 0)); az = ax.cross(ay); az.normalize(); ay = az.cross(ax)
    p.obox((a + b) / 2, (L / 2, w / 2, d / 2), tuple(ax), tuple(ay), tuple(az), mat, tint)


def truss_panel(form):
    @piece('truss', '%s truss panel of one side truss: %.1f m x %.1f m between chord centres (scale X / Z 0.8-1.25), chords, %s; origin = bottom chord centre at the panel start, '
                    'members symmetric about y = 0; second half of the span = turned 180 deg' % (form, TRUSS_P, TRUSS_H, 'vertical at x = 0 + diagonal' if form == 'Pratt' else 'diagonal only'))
    def b(fin, tint):
        P, Hh = TRUSS_P, TRUSS_H; c = aged('bro_green', fin)
        p = _new('SM_HTS_Br_TrussPanel_%s' % form, fin, [('x', 0.0), ('x', P)])
        p.box(0, P, -0.22, 0.22, -0.25, 0.25, 'paint', c)                  # bottom chord 450 x 500 box
        p.box(0, P, -0.22, 0.22, Hh - 0.25, Hh + 0.25, 'paint', c)          # top chord
        if form == 'Pratt': p.box(-0.15, 0.15, -0.18, 0.18, 0.25, Hh - 0.25, 'paint', c)
        _member(p, (0.2, 0, Hh - 0.25), (P - 0.2, 0, 0.25), 0.32, 0.30, 'paint', c)
        p.col(0, P, -0.22, 0.22, -0.25, Hh + 0.25); return p
    return b


for _f in ('Pratt', 'Warren'): truss_panel(_f)


@piece('truss', 'lattice truss panel (photo B11 Tandi: parallel chords, crossed diagonals in every panel, vertical end posts); %.1f x %.1f m, scale X / Z 0.8-1.25; origin as the other panels' % (TRUSS_P, TRUSS_H))
def truss_panel_lattice(fin, tint):
    P, Hh = TRUSS_P, TRUSS_H; c = aged('bro_green', fin)
    p = _new('SM_HTS_Br_TrussPanel_Lattice', fin, [('x', 0.0), ('x', P)])
    p.box(0, P, -0.22, 0.22, -0.25, 0.25, 'paint', c); p.box(0, P, -0.22, 0.22, Hh - 0.25, Hh + 0.25, 'paint', c)
    _member(p, (0.2, -0.06, Hh - 0.25), (P - 0.2, -0.06, 0.25), 0.12, 0.24, 'paint', c)          # the two flats of a crossing pair, side by side (no shared faces)
    _member(p, (0.2, 0.06, 0.25), (P - 0.2, 0.06, Hh - 0.25), 0.12, 0.24, 'paint', c)
    p.col(0, P, -0.22, 0.22, -0.25, Hh + 0.25); return p


@piece('truss', 'vertical end post of a lattice truss (0.5 x 0.45 m box, full depth + bearing shoe); origin bottom chord centre')
def truss_end_post(fin, tint):
    c = aged('bro_green', fin); p = _new('SM_HTS_Br_TrussEndPost', fin)
    p.box(-0.25, 0.25, -0.22, 0.22, -0.25, TRUSS_H + 0.25, 'paint', c); p.box(-0.40, 0.40, -0.35, 0.35, -0.55, -0.25, 'metal', C['dgrey'])
    p.col(-0.25, 0.25, -0.22, 0.22, -0.55, TRUSS_H + 0.25); return p


@piece('truss', 'truss end panel: inclined end post from the bearing to the first top panel point, bottom chord; origin as the panels')
def truss_end(fin, tint):
    P, Hh = TRUSS_P, TRUSS_H; c = aged('bro_green', fin)
    p = _new('SM_HTS_Br_TrussEnd', fin, [('x', P)])
    p.box(0, P, -0.22, 0.22, -0.25, 0.25, 'paint', c)
    _member(p, (0.0, 0, 0.0), (P, 0, Hh), 0.44, 0.50, 'paint', c)
    p.box(-0.40, 0.40, -0.35, 0.35, -0.55, -0.25, 'metal', C['dgrey'])     # bearing shoe
    p.col(0, P, -0.22, 0.22, -0.25, Hh); return p


@piece('truss', 'truss vertical (the centre vertical of a Pratt span, and end-panel hangers)')
def truss_vertical(fin, tint):
    c = aged('bro_green', fin); p = _new('SM_HTS_Br_TrussVertical', fin)
    p.box(-0.15, 0.15, -0.18, 0.18, 0.25, TRUSS_H - 0.25, 'paint', c); p.col(-0.15, 0.15, -0.18, 0.18, 0.25, TRUSS_H - 0.25); return p


@piece('truss', 'floor beam (cross girder) between the trusses at a panel point, 1 m long across Y (free scale Y), 0.9 m deep under the deck; origin centre at the bottom chord level', free_scale=('y',))
def truss_floor_beam(fin, tint):
    c = aged('bro_green', fin); p = _new('SM_HTS_Br_TrussFloorBeam', fin)
    p.box(-0.15, 0.15, -0.5, 0.5, -0.45, 0.30, 'paint', c)
    p.box(-0.06, 0.06, -0.5, 0.5, -0.40, 0.25, 'paint', c); return p


@piece('truss', 'top lateral bracing of one bay: strut at x = 0 + X diagonals in the top chord plane; 1 m across (free scale Y), panel long (scale X); origin top chord level, centre', free_scale=('y', 'x'))
def truss_top_bracing(fin, tint):
    c = aged('bro_green', fin); P = TRUSS_P; p = _new('SM_HTS_Br_TrussTopBracing', fin)
    p.box(-0.12, 0.12, -0.5, 0.5, -0.15, 0.15, 'paint', c)
    for s in (-1, 1):
        a = Vector((0.1, -0.48 * s, 0)); b = Vector((P - 0.1, 0.48 * s, 0)); ax = b - a; L = ax.length; ax.normalize()
        az = Vector((0, 0, 1)); ay = az.cross(ax); ay.normalize()
        p.obox((a + b) / 2, (L / 2, 0.05, 0.08 + 0.01 * s), tuple(ax), tuple(ay), tuple(az), 'paint', c)
    return p


@piece('truss', 'portal frame between the end posts: portal strut + knee braces, 1 m across (free scale Y), 1.2 m deep; origin at the top chord level, centre', free_scale=('y',))
def truss_portal(fin, tint):
    c = aged('bro_green', fin); p = _new('SM_HTS_Br_TrussPortal', fin)
    p.box(-0.15, 0.15, -0.5, 0.5, -1.20, 0.15, 'paint', c)
    p.box(-0.18, 0.18, -0.48, 0.48, -1.20, -1.05, 'paint', c); return p


@piece('edge', 'steel pipe railing on a 0.225 m kerb inside a truss (IRC:5 1.1 m), 2 m module, posts at x = 0; origin at the kerb outer edge')
def steel_railing(fin, tint):
    hr = V('gen.railing_h_m'); kh = V('gen.kerb_h_m'); c = aged('bro_green', fin)
    p = _new('SM_HTS_Br_SteelRailing_L2', fin, ALONG_X)
    p.box(0, 2, -0.45, 0.0, -WC - 0.02, kh, 'conc', aged('rcc', fin))
    p.box(0.0, 0.08, -0.12, -0.04, kh, hr, 'paint', c)
    for z in (kh + 0.40, hr - 0.04):
        p.box(0.0, 2.0, -0.11, -0.05, z - 0.03, z + 0.03, 'paint', c)
    p.col(0, 2, -0.45, 0, -WC, hr); return p


# ================================================================================================ Bailey (TM 5-277 M1, FM 5-277; photos B14 Darcha, B15 Nurnis)
BP_L, BP_H, BP_T = V('bailey.panel_m'), V('bailey.panel_h_m'), V('bailey.panel_t_m')


@piece('bailey', 'Bailey panel 3.048 x 1.549 x 0.178 m (TM 5-277 par.7): chords of two channels, end and intermediate verticals, diagonals (member layout from photos, sizes read); '
                 'origin = bottom of the bottom chord at the male end, centre of the thickness')
def bailey_panel(fin, tint):
    c = aged('bro_green', fin); p = _new('SM_HTS_Br_BaileyPanel', fin, [('x', 0.0), ('x', BP_L)])
    t = BP_T / 2; ch = 0.102
    for z0 in (0.0, BP_H - ch):
        for s in (-1, 1): p.box(0.0, BP_L, s * t - (0.05 if s > 0 else 0.0), s * t + (0.0 if s > 0 else 0.05), z0, z0 + ch, 'paint', c)
    for x in (0.0, 0.762, 1.524, 2.286):
        x0 = max(0.0, x - 0.04); p.box(x0, x0 + 0.08, -0.04, 0.04, ch, BP_H - ch, 'paint', c)
    p.box(BP_L - 0.08, BP_L, -0.04, 0.04, ch, BP_H - ch, 'paint', c)
    _member(p, (0.08, 0, ch), (1.524, 0, BP_H - ch), 0.06, 0.07, 'paint', c)
    _member(p, (BP_L - 0.08, 0, ch), (1.524, 0, BP_H - ch), 0.06, 0.07, 'paint', c)
    p.col(0, BP_L, -t, t, 0, BP_H); return p


@piece('bailey', 'Bailey transom: 10 in (0.254 m) I-beam, 5.486 m long across the bridge (TM 5-277 par.9); origin centre top')
def bailey_transom(fin, tint):
    c = aged('bro_green', fin); L = V('bailey.transom_len_m'); d = V('bailey.transom_d_m'); p = _new('SM_HTS_Br_BaileyTransom', fin)
    p.box(-0.057, 0.057, -L / 2, L / 2, -0.012, 0.0, 'paint', c); p.box(-0.057, 0.057, -L / 2, L / 2, -d, -d + 0.012, 'paint', c)
    p.box(-0.006, 0.006, -L / 2, L / 2, -d + 0.012, -0.012, 'paint', c); return p


@piece('bailey', 'Bailey stringers of one bay: 5 x 4 in I-beams 3.048 m (TM 5-277 par.17), the outer two "button" stringers; origin bay start, centre, top')
def bailey_stringers(fin, tint):
    c = aged('bro_green', fin); p = _new('SM_HTS_Br_BaileyStringers', fin, [('x', 0.0), ('x', BP_L)])
    w = V('bailey.roadway_m')
    for k in range(5):
        y = -w / 2 + 0.15 + k * (w - 0.30) / 4
        p.box(0.0, BP_L, y - 0.038, y + 0.038, -0.102, 0.0, 'paint', c)
    return p


@piece('bailey', 'Bailey chess (deck planks) of one bay: 13 timber planks 0.222 x 0.051 x 3.632 m (TM 5-277 par.18) + 2 ribbands (4 x 5.5 in); origin bay start, centre, deck top = 0')
def bailey_chess(fin, tint):
    p = _new('SM_HTS_Br_BaileyChess', fin, [('x', 0.0), ('x', BP_L)]); tim = aged('timber', fin)
    w, t, L = V('bailey.chess_w_m'), V('bailey.chess_t_m'), V('bailey.chess_len_m'); gap = (BP_L - 13 * w) / 13
    for k in range(13):
        x0 = gap / 2 + k * (w + gap); p.box(x0, x0 + w, -L / 2, L / 2, -t, 0.0, 'conc', tim)
    for s in (-1, 1):
        y = s * (V('bailey.roadway_m') / 2 + 0.05); p.box(0.0, BP_L, y - 0.05, y + 0.05, 0.0, 0.14, 'conc', tim)
    p.col(0, BP_L, -L / 2, L / 2, -t, 0.0); return p


@piece('bailey', 'Bailey end post 1.727 m high (FM 5-277), at the bearing; origin bottom centre')
def bailey_end_post(fin, tint):
    c = aged('whitewash', fin); p = _new('SM_HTS_Br_BaileyEndPost', fin)
    p.box(-0.10, 0.10, -0.09, 0.09, 0.0, 1.727, 'paint', c); p.box(-0.25, 0.25, -0.20, 0.20, -0.11, 0.0, 'metal', C['dgrey']); p.col(-0.25, 0.25, -0.2, 0.2, -0.11, 1.727); return p


@piece('bailey', 'Bailey ramp bay: 3 x 5 in beams 3.048 m + chess, tapered (FM 5-277); origin at the bridge end, deck top, running down along -X to the ground')
def bailey_ramp(fin, tint):
    p = _new('SM_HTS_Br_BaileyRamp', fin); tim = aged('timber', fin); L = V('bailey.chess_len_m')
    a = math.atan2(0.45, BP_L)
    for k in range(13):
        x = -(k + 0.5) * BP_L / 13; z = -0.45 * (k + 0.5) / 13
        p.obox((x, 0, z - 0.025), (0.11, L / 2, 0.025), (math.cos(a), 0, -math.sin(a)), (0, 1, 0), (math.sin(a), 0, math.cos(a)), 'conc', tim)
    p.col(-BP_L, 0, -L / 2, L / 2, -0.5, 0.0, -0.45); return p          # wedge: the hull follows the 0.45 m fall of the ramp


# ================================================================================================ jhula pul (Helvetas / Nepal SSTB; photos B01 Hawalbagh Kosi, B02 Saryu Bageshwar)
@piece('jhula', 'main / handrail cable 1 m segment, 32 mm wire rope (S19), free scale X (segment length); origin at the segment start, along +X', free_scale=('x',))
def cable(fin, tint):
    p = _new('SM_HTS_Br_Cable_1m', fin); p.finish['bevel'] = 0; p.finish['subdiv'] = 0
    p.tube((0, 0, 0), (1, 0, 0), V('jhula.cable_d_m') / 2, 6, 'metal', C['dgrey']); return p


@piece('jhula', 'suspender (hanger) rod 16 mm (S18), 1 m, free scale Z; origin at the bottom (deck crossbeam end), up +Z', free_scale=('z',))
def hanger(fin, tint):
    p = _new('SM_HTS_Br_Hanger_1m', fin); p.finish['bevel'] = 0; p.finish['subdiv'] = 0
    p.tube((0, 0, 0), (0, 0, 1), 0.008, 6, 'metal', C['dgrey']); return p


@piece('jhula', 'walkway bay 1.2 m (suspender pitch, S18): steel crossbeam + steel deck plates 1.06 m wide (S18 SSTB) with toe angles, handrail posts and mesh frame 1.1 m (design); '
                'origin bay start, centre, deck top = 0; scale Y to the walkway width')
def walk_deck(fin, tint):
    p = _new('SM_HTS_Br_WalkDeck_Steel_1p2', fin, [('x', 0.0), ('x', 1.2)]); c = aged('brown', fin); w = V('jhula.walkway_m') / 2; hr = V('jhula.handrail_h_m')
    p.box(0.0, 1.2, -w, w, -0.006, 0.0, 'paint', aged('rust_plate', fin))             # deck plate: painted, rusted, matt (photo B01)
    p.box(0.0, 0.05, -w - 0.12, w + 0.12, -0.10, -0.006, 'paint', c)                  # crossbeam (angle), sticks out to the suspenders
    for s in (-1, 1):
        y = s * (w + 0.02); p.box(0.0, 1.2, y - 0.02, y + 0.02, -0.04, 0.05, 'paint', c)          # toe angle
        p.box(0.0, 0.04, y - 0.02, y + 0.02, 0.05, hr, 'paint', c)                                 # post
        p.box(0.0, 1.2, y - 0.02, y + 0.02, hr - 0.04, hr, 'paint', c)                             # top rail
    p.col(0, 1.2, -w, w, -0.10, 0.0); return p


def jhula_tower(Hh):
  @piece('jhula', 'masonry portal tower (Kumaon type, photo B01): whitewashed pylon with an arched gateway over the walkway, cable saddles on top; %.0f m high, 3.2 m wide (photo, design); '
                'origin = walkway level at the tower centre; scale Z 0.8-1.25' % Hh)
  def b(fin, tint):
    p = _new('SM_HTS_Br_JhulaTower_H%s' % _n(Hh), fin); ww = aged('whitewash', fin); W = 3.2; D = 1.2 + 0.08 * (Hh - 6.0); ow = 0.65; oh = 2.4
    p.box(-D / 2, D / 2, -W / 2, -ow, -1.0, Hh - 0.5, 'conc', ww); p.box(-D / 2, D / 2, ow, W / 2, -1.0, Hh - 0.5, 'conc', ww)      # lime plaster on rubble (photo B01)
    n = 10                                                          # wall over the gateway with the arched soffit: one profile in (y, z) swept through the tower
    e = 0.05                                                        # 5 cm into each pylon and under the cornice: no coincident faces between the shells
    prof = [(ow + e, oh), (ow, oh)] + [(ow * math.cos(math.pi * k / n), oh + ow * math.sin(math.pi * k / n)) for k in range(1, n)] + [(-ow, oh), (-ow - e, oh), (-ow - e, Hh - 0.5 - 0.01), (ow + e, Hh - 0.5 - 0.01)]
    p.sweep(prof[::-1], (-D / 2, 0, 0), (D / 2, 0, 0), up=(0, 0, 1), mat='conc', tint=ww)
    p.box(-D / 2 - 0.1, D / 2 + 0.1, -W / 2 - 0.1, W / 2 + 0.1, Hh - 0.5, Hh, 'stone', aged('stone_d', fin))       # cornice / coping
    for s in (-1, 1): p.box(-0.25, 0.25, s * 0.9 - 0.12, s * 0.9 + 0.12, Hh, Hh + 0.18, 'metal', C['dgrey'])          # saddles
    p.col(-D / 2, D / 2, -W / 2, -ow, -1.0, Hh); p.col(-D / 2, D / 2, ow, W / 2, -1.0, Hh); p.col(-D / 2, D / 2, -ow, ow, oh + ow, Hh); return p
  return b


JHULA_TOWERS = (6.0, 10.0)
for _h in JHULA_TOWERS: jhula_tower(_h)


@piece('jhula', 'wire-mesh netting panel of one walkway side, 1.2 m bay (scale X with the bay), from the deck to the handrail; 3 mm wires at 50 mm pitch '
                'as geometry (photo estimate B01 / B08: ~50 mm square mesh; a masked mesh material would be cheaper, none exists in M_HTS_Infra_*, risk R11); origin bay start '
                'on the post line, panel in the X-Z plane', free_scale=('x',))
def jhula_mesh(fin, tint):
    p = _new('SM_HTS_Br_JhulaMesh_1p2', fin); p.finish['bevel'] = 0; p.finish['subdiv'] = 0; c = aged('grey', fin)
    hr = V('jhula.handrail_h_m') - 0.04; t = 0.0015; n = 24                 # 1.2 m / 24 = 50 mm
    for k in range(n + 1):                                     # verticals every 50 mm
        x = 1.2 * k / n; x0 = min(max(x - t, 0.0), 1.2 - 2 * t); p.box(x0, x0 + 2 * t, -t, t, 0.05, hr, 'metal', c)
    nz = int(round((hr - 0.05) / 0.05))
    for k in range(nz + 1):                                    # horizontals every ~50 mm, on the verticals' back faces
        z = 0.05 + (hr - 0.05) * k / nz; z0 = min(max(z - t, 0.05), hr - 2 * t); p.box(0.0, 1.2, -t * 2.6, -t * 1.1, z0, z0 + 2 * t, 'metal', c)   # 0.15 mm off the verticals: touching shells merged into open edges
    p.col(0.0, 1.2, -0.01, 0.01, 0.05, hr); return p


@piece('jhula', 'cable anchorage block (concrete + masonry, S18), 2.0 x 3.0 x 1.5 m; origin top front centre')
def jhula_anchor(fin, tint):
    p = _new('SM_HTS_Br_JhulaAnchor', fin); p.box(-2.0, 0.0, -1.5, 1.5, -1.5, 0.0, 'conc', aged('rcc', fin)); p.col(-2.0, 0.0, -1.5, 1.5, -1.5, 0.0); return p


# ================================================================================================ causeway, culverts (IRC:SP:82, SP:20, SP:13; env-gap reuses: CausewayPost, Culvert_Head_D1200)
@piece('culvert', 'causeway slab tile 2 x 2 m, 0.3 m concrete (75 mm concrete wearing coat on top, SP:20 cl.7.4) on the bed; origin tile start, centre, top = road')
def cause_slab(fin, tint):
    p = _new('SM_HTS_Br_CauseSlab_2x2', fin, TILE_XY); p.box(0, 2, -1, 1, -0.30, 0.0, 'conc', tint); p.col(0, 2, -1, 1, -0.30, 0.0); return p


@piece('culvert', 'causeway cut-off wall along the up / downstream edge, 2 m module, 0.3 m thick, 1.0 m below the slab (SP:48 Fig 8.15: cut-off >= 1 m u/s); origin at the slab edge')
def cause_cutoff(fin, tint):
    p = _new('SM_HTS_Br_CauseCutoff_L2', fin, ALONG_X); p.box(0, 2, -0.30, 0.0, -1.30, 0.0, 'conc', tint); p.col(0, 2, -0.30, 0.0, -1.30, 0.0); return p


@piece('culvert', 'downstream causeway cut-off wall, 2 m module, 0.3 m thick, 2.0 m below the slab (IRC:SP:48 Fig 8.15: >= 2 m d/s); origin at the slab edge')
def cause_cutoff_down(fin, tint):
    p = _new('SM_HTS_Br_CauseCutoff_D2_L2', fin, ALONG_X); p.box(0, 2, -0.30, 0.0, -2.30, 0.0, 'conc', tint); p.col(0, 2, -0.30, 0.0, -2.30, 0.0); return p


@piece('culvert', 'submersible kerb run 1.5 m x 0.25 x 0.30 m (SP:20 cl.7.8.1: 1.5 m runs, 0.3 m gaps); origin run start at the slab edge')
def cause_kerb(fin, tint):
    p = _new('SM_HTS_Br_CauseKerb_L1p5', fin); p.box(0, 1.5, -0.25, 0.0, 0.0, 0.30, 'conc', tint); p.col(0, 1.5, -0.25, 0.0, 0.0, 0.30); return p


def _ring_block(p, x0, x1, y0, y1, z0, z1, cy, cz, r, mat, tint, n=16):
    """A block x0..x1 (along X) with a round hole of radius r along X centred at (cy, cz): box minus cylinder by Blender's exact boolean
    (closed, manifold), each result polygon added through Part.face (material slot, world-metre UVs, colour as every other face)."""
    import bpy
    def tmp(name, verts, faces):
        me = bpy.data.meshes.new(name); me.from_pydata(verts, [], faces); ob = bpy.data.objects.new(name, me)
        bpy.context.scene.collection.objects.link(ob); return ob
    box = tmp('_hts_box', [(x, y, z) for x in (x0, x1) for y in (y0, y1) for z in (z0, z1)],
              [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)])
    cv = [(x, cy + r * math.cos(2 * math.pi * k / n), cz + r * math.sin(2 * math.pi * k / n)) for x in (x0 - 0.1, x1 + 0.1) for k in range(n)]
    cf = [tuple(range(n))[::-1], tuple(range(n, 2 * n))] + [(k, (k + 1) % n, n + (k + 1) % n, n + k) for k in range(n)]
    cyl = tmp('_hts_cyl', cv, cf)
    for o in (box, cyl): o.data.validate(); o.data.update(); o.data.normals_split_custom_set(None) if False else None
    bpy.context.view_layer.update()
    md = box.modifiers.new('cut', 'BOOLEAN'); md.operation = 'DIFFERENCE'; md.solver = 'EXACT'; md.object = cyl
    dg = bpy.context.evaluated_depsgraph_get(); ev = box.evaluated_get(dg); me = ev.to_mesh()
    for poly in me.polygons:
        p.face([tuple(me.vertices[i].co) for i in poly.vertices], mat, tint)
    ev.to_mesh_clear()
    for o in (box, cyl): m = o.data; bpy.data.objects.remove(o, do_unlink=True); bpy.data.meshes.remove(m)


@piece('culvert', 'vented causeway cell 2 m along the road: concrete body with one NP3 1.0 m pipe vent across the road (SP:82 cl.3.2.2, SP:13 cl.13.3.3), 1.35 m deep; '
                  '2 m across (tile across the road); origin top centre-start')
def cause_vent(fin, tint):
    p = _new('SM_HTS_Br_CauseVent_D1p0_2x2', fin, TILE_XY)
    # the hole runs across the road (Y): build along X in a rotated frame, then swap axes
    _ring_block(p, -1.0, 1.0, 0.0, 2.0, -1.35, 0.0, 1.0, -0.80, 0.5, 'conc', tint)
    for v in p.bm.verts: v.co.x, v.co.y = 2.0 - v.co.y, v.co.x       # turn 90 deg about Z (keeps the winding): the vent runs across the road (Y)
    p.col(0, 2, -1, 1, -1.35, -1.31); p.col(0, 2, -1, 1, -0.30, 0.0); return p


def box_cell(w, h, t):
    @piece('culvert', 'RCC box culvert cell %g x %g m clear, members %.2f m (MoST 1992 SD/107, OCR), 1 m along the barrel (Y); origin = top slab top, centre of the opening, module start' % (w, h, t))
    def b(fin, tint):
        p = _new('SM_HTS_Br_BoxCell_%gx%g_1m' % (w, h), fin, [('y', 0.0), ('y', 1.0)])
        X = w / 2 + t
        p.box(-X, X, 0.0, 1.0, -t, 0.0, 'conc', tint); p.box(-X, X, 0.0, 1.0, -t - h - t, -t - h, 'conc', tint)
        p.box(-X, -w / 2, 0.0, 1.0, -t - h, -t, 'conc', tint); p.box(w / 2, X, 0.0, 1.0, -t - h, -t, 'conc', tint)
        p.col(-X, X, 0.0, 1.0, -t, 0.0); p.col(-X, -w / 2, 0.0, 1.0, -2 * t - h, 0.0); p.col(w / 2, X, 0.0, 1.0, -2 * t - h, 0.0); return p
    return b


box_cell(2, 2, V('culv.box_wall_2_m')); box_cell(3, 3, V('culv.box_wall_3_m'))


def pipe_barrel(d, name):
    @piece('culvert', 'RCC pipe %s (IS 458), D %.1f m, wall %.3f m (= env-gap headwall), 2.5 m long (IS 458 [mem]) along Y; origin = invert centre at the start' % (name, d, V('culv.pipe_wall_m')))
    def b(fin, tint):
        p = _new('SM_HTS_Br_PipeBarrel_D%s_L2p5' % _n(d), fin, [('y', 0.0), ('y', 2.5)]); r = d / 2; t = V('culv.pipe_wall_m'); n = 20
        ri = [(r * math.cos(2 * math.pi * k / n), r + r * math.sin(2 * math.pi * k / n)) for k in range(n)]
        ro = [((r + t) * math.cos(2 * math.pi * k / n), r + (r + t) * math.sin(2 * math.pi * k / n)) for k in range(n)]
        for k in range(n):
            k2 = (k + 1) % n
            p.face([(ro[k][0], 0, ro[k][1]), (ro[k2][0], 0, ro[k2][1]), (ro[k2][0], 2.5, ro[k2][1]), (ro[k][0], 2.5, ro[k][1])][::-1], 'conc', tint)
            p.face([(ri[k][0], 0, ri[k][1]), (ri[k2][0], 0, ri[k2][1]), (ri[k2][0], 2.5, ri[k2][1]), (ri[k][0], 2.5, ri[k][1])], 'conc', tint)
            for y, f in ((0.0, False), (2.5, True)):
                q = [(ro[k][0], y, ro[k][1]), (ro[k2][0], y, ro[k2][1]), (ri[k2][0], y, ri[k2][1]), (ri[k][0], y, ri[k][1])]
                p.face(q[::-1] if f else q, 'conc', tint)
        p.col(-r - t, r + t, 0, 2.5, -t, d + t); return p
    return b


pipe_barrel(V('culv.pipe_d_np3_m'), 'NP3'); pipe_barrel(V('culv.pipe_d_np4_m'), 'NP4')


# ================================================================================================ build
def build(fn, old=False):
    fin = FIN_OLD if old else FIN_CLEAN
    p = fn(fin, C['rcc_old'] if old else C['rcc'])
    if old: p.name += '_Old'
    joint_bevel(p)
    return p


def joint_bevel(p):
    """Bevel every sharp edge EXCEPT edges lying in a module joint plane (p.joints = [(axis, value), ...]): tiled modules then meet without a groove,
    and the chamfered profile matches the neighbour's. hts_infra's own bevel is switched off for the piece (dirt and subdivision stay)."""
    w = p.finish.get('bevel', 0.0); p.finish['bevel'] = 0.0
    if w <= 0: return
    bm = p.bm; bmesh.ops.remove_doubles(bm, verts=bm.verts[:], dist=1e-5); bm.normal_update()
    planes = getattr(p, 'joints', [])
    ax = {'x': 0, 'y': 1, 'z': 2}
    def on_joint(e): return any(all(abs(v.co[ax[a]] - val) < 1e-4 for v in e.verts) for a, val in planes)
    edges = [e for e in bm.edges if len(e.link_faces) == 2 and e.calc_length() > 3.0 * w and e.calc_face_angle(0.0) > math.radians(25.0) and not on_joint(e)]
    if edges:
        try: bmesh.ops.bevel(bm, geom=edges, offset=w, segments=1, profile=0.5, affect='EDGES', clamp_overlap=True)
        except Exception as ex: print('bevel failed on', p.name, ex)


def triangulate_ngons(me):
    bm = bmesh.new(); bm.from_mesh(me)
    for _ in range(2): bmesh.ops.dissolve_degenerate(bm, dist=0.0011, edges=bm.edges[:])
    ng = [f for f in bm.faces if len(f.verts) > 4]
    if ng: bmesh.ops.triangulate(bm, faces=ng, quad_method='BEAUTY', ngon_method='BEAUTY')
    bm.to_mesh(me); bm.free(); me.update()
    return me
