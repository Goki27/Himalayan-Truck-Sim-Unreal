"""Builds the HtsRoads road material (run inside the editor):
  /Game/HimalayanTruckSim/Roads/Materials/M_HTS_Road          master (graph owned by this script)
  /Game/HimalayanTruckSim/Roads/Materials/MI_HTS_Road_<slot>  one instance per road class / junction (artists tune these)
The road meshes (Tools/roads/gen_roads.py) carry UV = (metres across the road from its left edge, metres along the road) and vertex
colour R = wear, G = edge dirt, B = gravel / dirt blend, so the material draws its own lane markings from the geometry:
  edge lines inset EdgeInset m inside the carriageway edge, a centre line (CentreMode 0 none, 1 dashed white, 2 solid yellow),
  worn away by the wear mask and a fine noise, hidden where the road turns to dirt;
  asphalt (two texture scales against tiling, wear bleaching, darker repair patches) blends into dirt / gravel by the dirt mask
  (vertex B plus edge dirt with a ragged edge), so a village lane or a washed-out stretch shows gravel and mud, not clean tar.
DebugVC = 1 shows the raw vertex colour (to check the data). Textures: the project's AsphaltMat set, Iceland dirt / creek stones."""
import unreal

DIR = '/Game/HimalayanTruckSim/Roads/Materials'
MAT = 'M_HTS_Road'
E = unreal
mel = unreal.MaterialEditingLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
AS = '/Game/AsphaltMat/Textures/'
IC = '/Game/Iceland_Environment/Textures/'
TEX = dict(
    AsphaltBC=AS + 'T_AsphaltMat1_basecolor', AsphaltN=AS + 'T_AsphaltMat1_normal', AsphaltR=AS + 'T_AsphaltMat1_roughness',
    DirtBC=IC + 'T_Iceland_Dirt/T_Iceland_Dirt_BaseColor', DirtN=IC + 'T_Iceland_Dirt/T_Iceland_Dirt_Normal', DirtORM=IC + 'T_Iceland_Dirt/T_Iceland_Dirt_ORM',
    StoneBC=IC + 'T_Mountain_02/T_Mountain_02_BaseColor',                       # grey rock for gravel (the creek-stone set is mossy: it read green on the road)
    Noise=IC + 'T_Voronoi_Perturbed_4k',
)


def load(p):
    a = unreal.load_asset(p)
    if not a: raise RuntimeError('missing ' + p)
    return a


unreal.EditorAssetLibrary.make_directory(DIR)
if unreal.EditorAssetLibrary.does_asset_exist(DIR + '/' + MAT):
    m = load(DIR + '/' + MAT)
    mel.delete_all_material_expressions(m)
else:
    m = at.create_asset(MAT, DIR, unreal.Material, unreal.MaterialFactoryNew())


def node(cls, x, y, **props):
    n = mel.create_material_expression(m, cls, x, y)
    for k, v in props.items(): n.set_editor_property(k, v)
    return n


def link(a, b, out='', inp=''):
    mel.connect_material_expressions(a, out, b, inp)


def sampler_for(t):
    cs = t.get_editor_property('compression_settings')
    if cs == E.TextureCompressionSettings.TC_NORMALMAP: return E.MaterialSamplerType.SAMPLERTYPE_NORMAL
    if cs in (E.TextureCompressionSettings.TC_GRAYSCALE, E.TextureCompressionSettings.TC_ALPHA):
        return E.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE if not t.get_editor_property('srgb') else E.MaterialSamplerType.SAMPLERTYPE_GRAYSCALE
    if cs == E.TextureCompressionSettings.TC_MASKS or not t.get_editor_property('srgb'): return E.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR
    return E.MaterialSamplerType.SAMPLERTYPE_COLOR


class G:
    x = -3000; y = 0


def P():
    G.y += 90
    if G.y > 2400: G.y = 0; G.x += 260
    return G.x, G.y


def const(v):
    x, y = P(); return node(E.MaterialExpressionConstant, x, y, r=float(v))


def scalar(name, v, group='Road'):
    x, y = P(); return node(E.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=float(v), group=group)


def colour(name, rgb, group='Road'):
    x, y = P(); return node(E.MaterialExpressionVectorParameter, x, y, parameter_name=name, default_value=unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1), group=group)


def binop(cls, a, b):
    x, y = P(); n = node(cls, x, y)
    a = const(a) if isinstance(a, (int, float)) else a
    b = const(b) if isinstance(b, (int, float)) else b
    link(a, n, '', 'A'); link(b, n, '', 'B'); return n


def mul(a, b): return binop(E.MaterialExpressionMultiply, a, b)
def add(a, b): return binop(E.MaterialExpressionAdd, a, b)
def sub(a, b): return binop(E.MaterialExpressionSubtract, a, b)
def div(a, b): return binop(E.MaterialExpressionDivide, a, b)
def vmax(a, b): return binop(E.MaterialExpressionMax, a, b)


def lerp(a, b, t):
    x, y = P(); n = node(E.MaterialExpressionLinearInterpolate, x, y)
    a = const(a) if isinstance(a, (int, float)) else a
    b = const(b) if isinstance(b, (int, float)) else b
    t = const(t) if isinstance(t, (int, float)) else t
    link(a, n, '', 'A'); link(b, n, '', 'B'); link(t, n, '', 'Alpha'); return n


def un(cls, a):
    x, y = P(); n = node(cls, x, y); link(const(a) if isinstance(a, (int, float)) else a, n); return n


def sat(a): return un(E.MaterialExpressionSaturate, a)
def absv(a): return un(E.MaterialExpressionAbs, a)
def frac(a): return un(E.MaterialExpressionFrac, a)


def smooth(v, lo, hi):
    x, y = P(); n = node(E.MaterialExpressionSmoothStep, x, y)
    for src, pin in ((lo, 'Min'), (hi, 'Max'), (v, 'Value')):
        link(const(src) if isinstance(src, (int, float)) else src, n, '', pin)
    return n


def ch(src, c):
    x, y = P(); n = node(E.MaterialExpressionComponentMask, x, y, r=(c == 'r'), g=(c == 'g'), b=(c == 'b'), a=(c == 'a')); link(src, n); return n


def tex(name, uv, key=None):
    t = load(TEX[key or name]); x, y = P()
    n = node(E.MaterialExpressionTextureSampleParameter2D, x, y, parameter_name=name, texture=t, sampler_type=sampler_for(t))
    link(uv, n, '', 'UVs'); return n


# ---- coordinates: UV in metres (u across from the left edge, v along)
tc = node(E.MaterialExpressionTextureCoordinate, -3300, 0, coordinate_index=0)
u = ch(tc, 'r'); v = ch(tc, 'g')
# the surface textures (asphalt, dirt, stone, noise) are laid out in WORLD metres, not in the road's own (across, along) UV: a junction pad, a road
# strip and the next strip then show the same texture at the same place (in the road UV every piece had its own texture origin: patchwork at every
# junction and joint). The markings keep the road UV (u across, v along): a pad uses the JUNCTION instance, which draws none.
wp = node(E.MaterialExpressionWorldPosition, -3300, -300)
wpm = node(E.MaterialExpressionComponentMask, -3100, -300, r=True, g=True, b=False, a=False); link(wp, wpm)
tcw = mul(wpm, 0.01)
tile = scalar('TileM', 4.0)
uvA = div(tcw, tile)
uvB = add(mul(uvA, 0.37), node(E.MaterialExpressionConstant2Vector, -3000, 40, r=0.31, g=0.77))
uvDirt = div(tcw, scalar('DirtTileM', 2.5))
uvStone = div(tcw, scalar('StoneTileM', 1.7))
vc = node(E.MaterialExpressionVertexColor, -3300, 300)
wear = ch(vc, 'r'); edgeDirt = ch(vc, 'g'); dirtB = ch(vc, 'b')


def noise(size):
    return ch(tex('Noise', div(tcw, size), 'Noise'), 'r')


n_big = noise(41.0); n_mid = noise(7.3); n_small = noise(2.3); n_fine = noise(0.9)

# ---- asphalt
asph = lerp(tex('AsphaltBC', uvA), tex('AsphaltBC', uvB), mul(n_big, 0.5))
asph = mul(asph, lerp(0.8, 1.2, n_big))
asph = mul(asph, colour('AsphaltTint', (0.46, 0.46, 0.48)))                                  # real asphalt reflects 5-20 %: the texture set is far lighter
wearAmt = scalar('WearAmount', 1.0)
wear = mul(wear, wearAmt)
asph = lerp(asph, add(mul(asph, 1.45), 0.02), mul(wear, 0.35))                                # worn tar turns pale
patch = mul(smooth(n_mid, 0.58, 0.64), sat(sub(mul(wear, 1.6), 0.25)))
asph = lerp(asph, mul(asph, 0.5), patch)                                                        # repair patches: new dark tar

# ---- dirt / gravel
dirt_col = tex('DirtBC', uvDirt)
stone_col = mul(tex('StoneBC', uvStone), colour('StoneTint', (0.78, 0.70, 0.60)))
stone_m = mul(smooth(n_small, 0.52, 0.72), dirtB)
ground = lerp(dirt_col, stone_col, mul(stone_m, 0.5))
ground = mul(ground, colour('DirtTint', (0.85, 0.80, 0.72)))
dirt_raw = add(mul(dirtB, scalar('DirtStrength', 1.0)), mul(edgeDirt, lerp(0.25, 1.0, n_small)))
dirt_raw = add(dirt_raw, mul(sub(n_fine, 0.5), 0.28))
dirt_m = smooth(dirt_raw, 0.30, 0.70)
base = lerp(asph, ground, dirt_m)

# ---- markings (metres across the road: lat = u - Half, 0 on the centre line)
Half = scalar('Half', 5.0); HW = scalar('HalfWidth', 3.5)
lat = sub(u, Half); alat = absv(lat)
LW = scalar('LineWidth', 0.12)
inset = scalar('EdgeInset', 0.28)
d_edge = absv(sub(alat, sub(HW, inset)))
hw_line = mul(LW, 0.5)
edge = mul(sub(1.0, smooth(d_edge, sub(hw_line, 0.012), add(hw_line, 0.012))), scalar('EdgeLines', 1.0))
centre = sub(1.0, smooth(alat, sub(hw_line, 0.012), add(hw_line, 0.012)))
dl = scalar('DashLen', 3.0); dg = scalar('DashGap', 4.5)
period = add(dl, dg)
dash = sub(1.0, smooth(frac(div(v, period)), sub(div(dl, period), 0.01), add(div(dl, period), 0.01)))
mode = scalar('CentreMode', 1.0)
m1 = sat(sub(1.0, absv(sub(mode, 1.0)))); m2 = sat(sub(1.0, absv(sub(mode, 2.0))))
white = vmax(edge, mul(mul(centre, dash), m1))
yellow = mul(centre, m2)
paint = vmax(white, yellow)
keep = sat(add(mul(sub(n_fine, mul(wear, 0.8)), 3.0), 0.8))
paint_a = mul(mul(paint, keep), sub(1.0, dirt_m))
paint_col = lerp(colour('PaintWhite', (0.62, 0.62, 0.60)), colour('PaintYellow', (0.70, 0.52, 0.06)), yellow)
final = lerp(base, paint_col, mul(paint_a, 0.92))
final = lerp(final, ch(vc, 'r') if False else vc, scalar('DebugVC', 0.0))                       # 1 = show the raw vertex colour

# ---- roughness / normal
r_asph = ch(tex('AsphaltR', uvA), 'r')
r_ground = ch(tex('DirtORM', uvDirt), 'g')
rough = lerp(r_asph, r_ground, dirt_m)
rough = lerp(rough, 0.55, paint_a)
rough = sat(add(rough, mul(wear, 0.06)))
normal = lerp(tex('AsphaltN', uvA), tex('DirtN', uvDirt), dirt_m)

mel.connect_material_property(final, '', E.MaterialProperty.MP_BASE_COLOR)
mel.connect_material_property(rough, '', E.MaterialProperty.MP_ROUGHNESS)
mel.connect_material_property(normal, '', E.MaterialProperty.MP_NORMAL)
mel.recompile_material(m)
unreal.EditorAssetLibrary.save_loaded_asset(m)
print('master built:', m.get_path_name())

# ---- instances per slot
A = dict(NH=1, SH=2, MDR=3, ODR=5, VIL=4, TRK=4, JUNCTION=2, SKIRT=4)
PARAMS = dict(
    NH=dict(HalfWidth=3.5, Half=5.0, EdgeLines=1, CentreMode=1, DirtStrength=1.0, WearAmount=0.8),
    SH=dict(HalfWidth=2.75, Half=4.25, EdgeLines=1, CentreMode=1, DirtStrength=1.0, WearAmount=0.9),
    MDR=dict(HalfWidth=1.875, Half=3.375, EdgeLines=0, CentreMode=0, DirtStrength=1.0, WearAmount=1.0),
    ODR=dict(HalfWidth=1.875, Half=2.875, EdgeLines=0, CentreMode=0, DirtStrength=1.0, WearAmount=1.0),
    VIL=dict(HalfWidth=1.5, Half=2.1, EdgeLines=0, CentreMode=0, DirtStrength=1.0, WearAmount=1.0),
    TRK=dict(HalfWidth=1.3, Half=1.3, EdgeLines=0, CentreMode=0, DirtStrength=1.0, WearAmount=1.0),
    JUNCTION=dict(HalfWidth=0.0, Half=0.0, EdgeLines=0, CentreMode=0, DirtStrength=1.0, WearAmount=0.9),
    SKIRT=dict(HalfWidth=0.0, Half=0.0, EdgeLines=0, CentreMode=0, DirtStrength=1.0, WearAmount=1.0),      # the earth edge under the road: always dirt
)
for slot, par in PARAMS.items():
    name = 'MI_HTS_Road_' + slot
    mi = load(DIR + '/' + name) if unreal.EditorAssetLibrary.does_asset_exist(DIR + '/' + name) else at.create_asset(name, DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, m)
    for k, val in par.items(): mel.set_material_instance_scalar_parameter_value(mi, k, float(val))
    n = A[slot]
    for key, suffix in (('AsphaltBC', 'basecolor'), ('AsphaltN', 'normal'), ('AsphaltR', 'roughness')):
        mel.set_material_instance_texture_parameter_value(mi, key, load(AS + 'T_AsphaltMat%d_%s' % (n, suffix)))
    mel.update_material_instance(mi)
    unreal.EditorAssetLibrary.save_loaded_asset(mi)
    print('instance', name)
print('done')
