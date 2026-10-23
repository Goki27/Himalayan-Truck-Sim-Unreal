"""Builds the concrete of the bridges and tunnel portals (run inside the editor):
  /Game/HimalayanTruckSim/Roads/Materials/M_HTS_Structure      graph: world aligned (triplanar) concrete, weathering streaks that run down the faces and large damp patches
  /Game/HimalayanTruckSim/Roads/Materials/MI_HTS_Road_STRUCT   instance: the cell importer takes it for the STRUCT slot (it used the legacy Phong M_HTS_Concrete before, which ignores its colour: every face was pure white)
The vertex colour of the structure meshes: G = weathering (0 clean .. 1 stained). Textures: the project's own 4k asphalt / concrete set (Roads/Textures), nothing is imported."""
import unreal

DIR = '/Game/HimalayanTruckSim/Roads/Materials'
MAT = 'M_HTS_Structure'
MI = 'MI_HTS_Road_STRUCT'
TEX = '/Game/HimalayanTruckSim/Roads/Textures/'
NOISE = '/Game/ThirdParty/Iceland_Environment/Textures/T_Voronoi_Perturbed_4k'

mel = unreal.MaterialEditingLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
E = unreal


def load(p):
    a = unreal.load_asset(p)
    if not a: raise RuntimeError('missing ' + p)
    return a


if unreal.EditorAssetLibrary.does_asset_exist(DIR + '/' + MAT):
    m = load(DIR + '/' + MAT)
    for _ in range(60):
        if mel.get_num_material_expressions(m) == 0: break
        mel.delete_all_material_expressions(m)
else:
    m = at.create_asset(MAT, DIR, unreal.Material, unreal.MaterialFactoryNew())


def node(cls, x, y, **props):
    n = mel.create_material_expression(m, cls, x, y)
    for k, v in props.items(): n.set_editor_property(k, v)
    return n
def scalar(name, val, x, y, group='Structure'):
    return node(E.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=val, group=group)
def vector(name, rgb, x, y, group='Structure'):
    return node(E.MaterialExpressionVectorParameter, x, y, parameter_name=name, default_value=unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1), group=group)
def link(a, b, out='', inp=''):
    if not mel.connect_material_expressions(a, out, b, inp):
        raise RuntimeError('cannot connect %s -> %s.%s' % (a.get_name(), b.get_name(), inp))
def op(cls, a, b, x, y, ina='A', inb='B'):
    n = node(cls, x, y); link(a, n, '', ina); link(b, n, '', inb); return n
def mul(a, b, x, y): return op(E.MaterialExpressionMultiply, a, b, x, y)
def lerp(a, b, alpha, x, y):
    n = node(E.MaterialExpressionLinearInterpolate, x, y); link(a, n, '', 'A'); link(b, n, '', 'B'); link(alpha, n, '', 'Alpha'); return n
def one_minus(a, x, y):
    n = node(E.MaterialExpressionOneMinus, x, y); link(a, n); return n
def sat(a, x, y):
    n = node(E.MaterialExpressionSaturate, x, y); link(a, n); return n
def const(v, x, y): return node(E.MaterialExpressionConstant, x, y, r=v)
def cmask(src, ch, x, y):
    n = node(E.MaterialExpressionComponentMask, x, y, r=(ch == 'r'), g=(ch == 'g'), b=(ch == 'b'), a=(ch == 'a'))
    link(src, n, 'RGBA' if src.get_class().get_name() == 'MaterialExpressionTextureSample' else ''); return n
def sampler_for(t):
    cs = t.get_editor_property('compression_settings')
    if cs == E.TextureCompressionSettings.TC_NORMALMAP: return E.MaterialSamplerType.SAMPLERTYPE_NORMAL
    if cs in (E.TextureCompressionSettings.TC_GRAYSCALE, E.TextureCompressionSettings.TC_ALPHA):
        return E.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE if not t.get_editor_property('srgb') else E.MaterialSamplerType.SAMPLERTYPE_GRAYSCALE
    if cs == E.TextureCompressionSettings.TC_MASKS or not t.get_editor_property('srgb'): return E.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR
    return E.MaterialSamplerType.SAMPLERTYPE_COLOR
def tex(path, uv, x, y):
    t = load(path)
    n = node(E.MaterialExpressionTextureSample, x, y, texture=t, sampler_type=sampler_for(t), sampler_source=E.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
    link(uv, n, '', 'UVs'); return n
def tiled(src, size_name, size, x, y):
    return op(E.MaterialExpressionDivide, src, scalar(size_name, size, x - 200, y + 80), x, y)

# ---- world position in metres, triplanar weights -----------------------------------------------------------------------------------------------------------------
wp = node(E.MaterialExpressionWorldPosition, -2000, 0)
wpm = op(E.MaterialExpressionMultiply, wp, const(0.01, -2000, 120), -1800, 0)
xy = node(E.MaterialExpressionComponentMask, -1600, -150, r=True, g=True, b=False, a=False); link(wpm, xy)
xz = node(E.MaterialExpressionComponentMask, -1600, 0, r=True, g=False, b=True, a=False); link(wpm, xz)
yz = node(E.MaterialExpressionComponentMask, -1600, 150, r=False, g=True, b=True, a=False); link(wpm, yz)
zc = node(E.MaterialExpressionComponentMask, -1600, 300, r=False, g=False, b=True, a=False); link(wpm, zc)
nrm = node(E.MaterialExpressionVertexNormalWS, -2000, 500)
absn = node(E.MaterialExpressionAbs, -1800, 500); link(nrm, absn)
p2 = op(E.MaterialExpressionMultiply, absn, absn, -1650, 500)
p4 = op(E.MaterialExpressionMultiply, p2, p2, -1500, 500)
wx = cmask(p4, 'r', -1350, 450); wy = cmask(p4, 'g', -1350, 550); wz = cmask(p4, 'b', -1350, 650)
wsum = op(E.MaterialExpressionAdd, op(E.MaterialExpressionAdd, wx, wy, -1200, 500), wz, -1050, 550)

uvz = tiled(xy, 'TileM', 3.0, -1300, -300)
uvy = tiled(xz, 'TileM', 3.0, -1300, -150)
uvx = tiled(yz, 'TileM', 3.0, -1300, 0)
c_z = tex(TEX + 'T_asphalt_02_BC', uvz, -1000, -300)
c_y = tex(TEX + 'T_asphalt_02_BC', uvy, -1000, -150)
c_x = tex(TEX + 'T_asphalt_02_BC', uvx, -1000, 0)
conc = op(E.MaterialExpressionDivide, op(E.MaterialExpressionAdd, op(E.MaterialExpressionAdd, mul(c_z, wz, -800, -300), mul(c_y, wy, -800, -150), -650, -250), mul(c_x, wx, -800, 0), -500, -200), wsum, -350, -200)
conc = mul(conc, vector('ConcreteTint', (1.55, 1.52, 1.46), -500, -50), -200, -200)

# ---- weathering: streaks that run down the faces (the noise is stretched along the height) and large damp patches ------------------------------------------------------
uv_s1 = op(E.MaterialExpressionDivide, op(E.MaterialExpressionAppendVector, cmask(wpm, 'r', -1300, 700), zc, -1100, 700), node(E.MaterialExpressionConstant2Vector, -1100, 800, r=2.2, g=0.35), -900, 700)
uv_s2 = op(E.MaterialExpressionDivide, op(E.MaterialExpressionAppendVector, cmask(wpm, 'g', -1300, 850), zc, -1100, 850), node(E.MaterialExpressionConstant2Vector, -1100, 950, r=2.2, g=0.35), -900, 850)
st1 = cmask(tex(NOISE, uv_s1, -700, 700), 'r', -450, 700)
st2 = cmask(tex(NOISE, uv_s2, -700, 850), 'r', -450, 850)
streak = op(E.MaterialExpressionMax, mul(st1, wy, -300, 700), mul(st2, wx, -300, 850), -150, 750)                  # streaks on the faces that stand along x or y
patch = cmask(tex(NOISE, tiled(xy, 'PatchM', 11.0, -1300, 1050), -700, 1050), 'r', -450, 1050)                      # large damp / clean patches
vcol = node(E.MaterialExpressionVertexColor, -1300, 1250)
wv = node(E.MaterialExpressionComponentMask, -1100, 1250, r=False, g=True, b=False, a=False); link(vcol, wv)
wv = op(E.MaterialExpressionMax, wv, scalar('WeatherMin', 0.45, -1100, 1350), -900, 1250)                          # the mesh says how stained it is; never perfectly clean
stain = sat(mul(mul(op(E.MaterialExpressionAdd, mul(streak, const(0.65, -150, 700), 50, 700), mul(patch, const(0.35, -450, 1100), -250, 1100), 200, 750), wv, 350, 750), scalar('StainAmount', 1.35, 350, 850), 500, 750), 650, 750)
dirt = vector('StainColor', (0.34, 0.31, 0.27), 350, 600)
base = lerp(conc, mul(conc, dirt, 850, 500), stain, 950, 300)
mel.connect_material_property(base, '', E.MaterialProperty.MP_BASE_COLOR)

rough_t = cmask(tex(TEX + 'T_asphalt_02_R', uvz, -1000, 1500), 'r', -800, 1500)
rough = lerp(scalar('RoughnessBase', 0.88, 700, 1450), scalar('RoughnessStained', 0.97, 700, 1550), stain, 900, 1500)
mel.connect_material_property(rough, '', E.MaterialProperty.MP_ROUGHNESS)
mel.connect_material_property(scalar('SpecularAmount', 0.3, 700, 1650), '', E.MaterialProperty.MP_SPECULAR)

mel.recompile_material(m)
unreal.EditorAssetLibrary.save_loaded_asset(m)
print('STRUCTMAT expressions', mel.get_num_material_expressions(m))
try:
    st = mel.get_statistics(m)
    print('STRUCTMAT instructions ps %s vs %s samplers %s' % (st.num_pixel_shader_instructions, st.num_vertex_shader_instructions, st.num_samplers))
except Exception as e:
    print('STRUCTMAT stats', e)

if unreal.EditorAssetLibrary.does_asset_exist(DIR + '/' + MI):
    mi = load(DIR + '/' + MI)
else:
    mi = at.create_asset(MI, DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
mel.set_material_instance_parent(mi, m)
unreal.EditorAssetLibrary.save_loaded_asset(mi)
print('STRUCTMAT instance', mi.get_path_name())
