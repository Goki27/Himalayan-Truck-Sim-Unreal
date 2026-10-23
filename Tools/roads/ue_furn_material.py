"""Builds the road furniture materials (run inside the editor), /Game/HimalayanTruckSim/Roads/Furniture:
  M_HTS_Furn_Stone   parapet walls, guard stones, concrete crash barriers: a scanned concrete (Poly Haven asphalt_02 tinted light) with the paint style from the
                     vertex colour the generator writes (Tools/roads/barriers.py): R = style (0 plain, 64 whitewash, 128 BRO yellow-black blocks on the top band,
                     192 white-black blocks), G = weathering, B = random per piece, A = alternating-block flag; UV = (metres along, metres up the face)
  M_HTS_Furn_Steel   W-beam rails and posts: galvanised steel
  M_HTS_Furn_Rock    breast walls on the hill side: river rubble (Poly Haven river_small_rocks)
Run Tools/roads/ue_import_textures.py first (the textures)."""
import unreal

DIR = '/Game/HimalayanTruckSim/Roads/Furniture'
E = unreal
mel = unreal.MaterialEditingLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
PH = '/Game/HimalayanTruckSim/Roads/Textures/T_%s_%s'
IC = '/Game/ThirdParty/Iceland_Environment/Textures/'
TEX = dict(
    ConcBC=PH % ('asphalt_02', 'BC'), ConcN=PH % ('asphalt_02', 'N'), ConcR=PH % ('asphalt_02', 'R'),
    RockBC=PH % ('river_small_rocks', 'BC'), RockN=PH % ('river_small_rocks', 'N'), RockR=PH % ('river_small_rocks', 'R'),
    Noise=IC + 'T_Voronoi_Perturbed_4k',
)
m = None


def load(p):
    a = unreal.load_asset(p)
    if not a: raise RuntimeError('missing ' + p)
    return a


def new_material(name):
    global m
    unreal.EditorAssetLibrary.make_directory(DIR)
    path = DIR + '/' + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        m = load(path); mel.delete_all_material_expressions(m)
    else:
        m = at.create_asset(name, DIR, unreal.Material, unreal.MaterialFactoryNew())
    G.x = -3000; G.y = 0
    return m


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


def scalar(name, v, group='Furniture'):
    x, y = P(); return node(E.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=float(v), group=group)


def colour(name, rgb, group='Furniture'):
    x, y = P(); return node(E.MaterialExpressionVectorParameter, x, y, parameter_name=name, default_value=unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1), group=group)


def rgbc(rgb):
    x, y = P(); return node(E.MaterialExpressionConstant3Vector, x, y, constant=unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1))


def binop(cls, a, b):
    x, y = P(); n = node(cls, x, y)
    a = const(a) if isinstance(a, (int, float)) else a
    b = const(b) if isinstance(b, (int, float)) else b
    link(a, n, '', 'A'); link(b, n, '', 'B'); return n


def mul(a, b): return binop(E.MaterialExpressionMultiply, a, b)
def add(a, b): return binop(E.MaterialExpressionAdd, a, b)
def sub(a, b): return binop(E.MaterialExpressionSubtract, a, b)
def div(a, b): return binop(E.MaterialExpressionDivide, a, b)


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


def tex(name, uv):
    t = load(TEX[name]); x, y = P()
    n = node(E.MaterialExpressionTextureSampleParameter2D, x, y, parameter_name=name, texture=t, sampler_type=sampler_for(t))
    try: n.set_editor_property('sampler_source', E.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
    except Exception: pass
    link(uv, n, '', 'UVs'); return n


# ================================================================================ M_HTS_Furn_Stone
new_material('M_HTS_Furn_Stone')
tc = node(E.MaterialExpressionTextureCoordinate, -3300, 0, coordinate_index=0)
u = ch(tc, 'r'); v = ch(tc, 'g')
vc = node(E.MaterialExpressionVertexColor, -3300, 300)


def vcc(pin):
    x, y = P(); n = node(E.MaterialExpressionAbs, x, y); link(vc, n, pin, ''); return n


style = mul(vcc('R'), 255.0); weather = vcc('G'); rnd = vcc('B'); alt = vcc('A')
uvT = div(tc, scalar('TileM', 3.0))
noise = ch(tex('Noise', div(tc, 3.7)), 'r')
conc = mul(tex('ConcBC', uvT), colour('ConcreteTint', (1.55, 1.52, 1.48)))
conc = mul(conc, lerp(0.85, 1.15, rnd))


def style_mask(centre): return sat(sub(1.0, div(absv(sub(style, centre)), 20.0)))


is_white = style_mask(64.0); is_bro = style_mask(128.0); is_blocks = style_mask(192.0)
block_m = scalar('BlockM', 0.9)
first_half = sub(1.0, smooth(frac(div(u, mul(block_m, 2.0))), 0.49, 0.51))               # 1 along the first half of every pair of blocks
parity = absv(sub(first_half, alt))                                                        # alternating blocks, flipped per piece by the alt flag
band = smooth(v, scalar('BandStart', 0.55), add(scalar('BandStart', 0.55), 0.03))
paint_keep = sat(add(mul(sub(noise, mul(weather, 0.8)), 3.0), 0.8))
whitewash = lerp(conc, mul(rgbc((0.80, 0.78, 0.72)), lerp(1.0, 0.7, mul(weather, noise))), 0.9)
col = lerp(conc, whitewash, is_white)
bro = lerp(rgbc((0.02, 0.02, 0.02)), rgbc((0.72, 0.54, 0.03)), parity)
col = lerp(col, bro, mul(mul(is_bro, band), paint_keep))
blocks = lerp(rgbc((0.02, 0.02, 0.02)), rgbc((0.78, 0.77, 0.72)), parity)
col = lerp(col, blocks, mul(mul(is_blocks, band), paint_keep))
col = mul(col, lerp(1.0, 0.6, mul(weather, sub(1.0, noise))))                             # grime
rough = sat(add(ch(tex('ConcR', uvT), 'r'), 0.1))
nrm = tex('ConcN', uvT)
mel.connect_material_property(col, '', E.MaterialProperty.MP_BASE_COLOR)
mel.connect_material_property(rough, '', E.MaterialProperty.MP_ROUGHNESS)
mel.connect_material_property(nrm, '', E.MaterialProperty.MP_NORMAL)
mel.recompile_material(m); unreal.EditorAssetLibrary.save_loaded_asset(m)
print('built M_HTS_Furn_Stone')

# ================================================================================ M_HTS_Furn_Steel
new_material('M_HTS_Furn_Steel')
tc = node(E.MaterialExpressionTextureCoordinate, -3300, 0, coordinate_index=0)
vc = node(E.MaterialExpressionVertexColor, -3300, 300)
weather = vcc('G'); rnd = vcc('B')
noise = ch(tex('Noise', div(tc, 1.9)), 'r')
steel = mul(rgbc((0.62, 0.64, 0.66)), lerp(0.8, 1.1, noise))
steel = lerp(steel, rgbc((0.35, 0.22, 0.14)), mul(weather, sat(sub(noise, 0.55))))        # rust where weathered
mel.connect_material_property(steel, '', E.MaterialProperty.MP_BASE_COLOR)
x, y = P(); met = node(E.MaterialExpressionConstant, x, y, r=0.85)
mel.connect_material_property(met, '', E.MaterialProperty.MP_METALLIC)
mel.connect_material_property(lerp(0.38, 0.7, noise), '', E.MaterialProperty.MP_ROUGHNESS)
mel.recompile_material(m); unreal.EditorAssetLibrary.save_loaded_asset(m)
print('built M_HTS_Furn_Steel')

# ================================================================================ M_HTS_Furn_Rock
new_material('M_HTS_Furn_Rock')
tc = node(E.MaterialExpressionTextureCoordinate, -3300, 0, coordinate_index=0)
uvR = div(tc, scalar('TileM', 2.9))
rock = mul(tex('RockBC', uvR), colour('RockTint', (0.85, 0.82, 0.78)))
mel.connect_material_property(rock, '', E.MaterialProperty.MP_BASE_COLOR)
mel.connect_material_property(ch(tex('RockR', uvR), 'r'), '', E.MaterialProperty.MP_ROUGHNESS)
mel.connect_material_property(tex('RockN', uvR), '', E.MaterialProperty.MP_NORMAL)
mel.recompile_material(m); unreal.EditorAssetLibrary.save_loaded_asset(m)
print('built M_HTS_Furn_Rock')
print('done')
