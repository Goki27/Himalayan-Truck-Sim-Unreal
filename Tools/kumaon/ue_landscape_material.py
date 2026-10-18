"""Builds the Kumaon landscape auto material (run inside the editor):
  /Game/HimalayanTruckSim/Materials/Landscape/M_HTS_LandscapeAuto      (graph, owned by tools)
  /Game/HimalayanTruckSim/Materials/Landscape/MI_HTS_Landscape_Kumaon  (instance: artists tune the parameters)
and assigns the instance to the Kumaon landscape.

Rules (real altitude = game z x 10): steep ground is rock (triplanar so cliffs do not stretch); gentle ground is grass
in the warm valleys and forest floor higher up (chir pine / oak belts), with a large-scale tint so tiling does not
show; snow on gentle ground above the snow line. Textures come from the Iceland_Environment Fab pack (not edited).
"""
import unreal

DIR = '/Game/HimalayanTruckSim/Materials/Landscape'
MAT = 'M_HTS_LandscapeAuto'
MI = 'MI_HTS_Landscape_Kumaon'
TEX = '/Game/Iceland_Environment/Textures/'
T = dict(
    grass=TEX + 'T_Iceland_Grass/T_Iceland_Grass_BaseColor', grass_n=TEX + 'T_Iceland_Grass/T_Iceland_Grass_Normal',
    forest=TEX + 'T_ForestGround/T_ForestGround_A', forest_n=TEX + 'T_ForestGround/T_ForestGround_N',
    rock=TEX + 'T_Mountain_02/T_Mountain_02_BaseColor', rock_n=TEX + 'T_Mountain_02/T_Mountain_02_Normal',
    dirt=TEX + 'T_Iceland_Dirt/T_Iceland_Dirt_BaseColor',
    snow=TEX + 'T_Snow/T_Snow_BaseColor', snow_n=TEX + 'T_Snow/T_Snow_Normal',
    macro=TEX + 'T_Voronoi_Perturbed_4k',
)

mel = unreal.MaterialEditingLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
E = unreal


def load(p):
    a = unreal.load_asset(p)
    if not a: raise RuntimeError('missing ' + p)
    return a


if unreal.EditorAssetLibrary.does_asset_exist(DIR + '/' + MAT):
    m = load(DIR + '/' + MAT)
    mel.delete_all_material_expressions(m)
else:
    m = at.create_asset(MAT, DIR, unreal.Material, unreal.MaterialFactoryNew())

X = [0]
def node(cls, x, y, **props):
    n = mel.create_material_expression(m, cls, x, y)
    for k, v in props.items(): n.set_editor_property(k, v)
    return n
def scalar(name, val, x, y, group='Kumaon'):
    return node(E.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=val, group=group)
def link(a, b, out='', inp=''):
    mel.connect_material_expressions(a, out, b, inp)
def op(cls, a, b, x, y, ina='A', inb='B'):
    n = node(cls, x, y); link(a, n, '', ina); link(b, n, '', inb); return n
def sampler_for(t):
    """The sampler type a texture's own settings need (normal map / linear mask / sRGB colour)."""
    cs = t.get_editor_property('compression_settings')
    if cs in (E.TextureCompressionSettings.TC_NORMALMAP,): return E.MaterialSamplerType.SAMPLERTYPE_NORMAL
    if cs in (E.TextureCompressionSettings.TC_GRAYSCALE, E.TextureCompressionSettings.TC_ALPHA):
        return E.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE if not t.get_editor_property('srgb') else E.MaterialSamplerType.SAMPLERTYPE_GRAYSCALE
    if cs == E.TextureCompressionSettings.TC_MASKS or not t.get_editor_property('srgb'): return E.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR
    return E.MaterialSamplerType.SAMPLERTYPE_COLOR


def tex(key, uv, x, y, normal=False):
    t = load(T[key])
    n = node(E.MaterialExpressionTextureSample, x, y, texture=t, sampler_type=sampler_for(t))
    link(uv, n, '', 'UVs'); return n

# world position in metres, real altitude, slope
wp = node(E.MaterialExpressionWorldPosition, -2400, 0)
cm2m = node(E.MaterialExpressionConstant, -2400, 120, r=0.01)
wpm = op(E.MaterialExpressionMultiply, wp, cm2m, -2200, 0)
xy = node(E.MaterialExpressionComponentMask, -2000, -200, r=True, g=True, b=False, a=False); link(wpm, xy)
xz = node(E.MaterialExpressionComponentMask, -2000, -100, r=True, g=False, b=True, a=False); link(wpm, xz)
yz = node(E.MaterialExpressionComponentMask, -2000, 0, r=False, g=True, b=True, a=False); link(wpm, yz)
zc = node(E.MaterialExpressionComponentMask, -2000, 100, r=False, g=False, b=True, a=False); link(wpm, zc)
alt = op(E.MaterialExpressionMultiply, zc, scalar('VerticalScale', 10.0, -2000, 200), -1800, 100)     # real metres

nrm = node(E.MaterialExpressionVertexNormalWS, -2400, 400)
nz = node(E.MaterialExpressionComponentMask, -2200, 400, r=False, g=False, b=True, a=False); link(nrm, nz)
steep = node(E.MaterialExpressionOneMinus, -2000, 400); link(nz, steep)

def tiled(src, size_name, size, x, y):
    d = op(E.MaterialExpressionDivide, src, scalar(size_name, size, x - 200, y + 80), x, y)
    return d

uv_grass = tiled(xy, 'GrassTileM', 6.0, -1600, -600)
uv_forest = tiled(xy, 'ForestTileM', 6.0, -1600, -450)
uv_rock_xy = tiled(xy, 'RockTileM', 14.0, -1600, -300)
uv_rock_xz = tiled(xz, 'RockTileM', 14.0, -1600, -150)
uv_rock_yz = tiled(yz, 'RockTileM', 14.0, -1600, 0)
uv_snow = tiled(xy, 'SnowTileM', 8.0, -1600, 150)
uv_macro = tiled(xy, 'MacroTileM', 900.0, -1600, 300)

grass = tex('grass', uv_grass, -1200, -700); grass_n = tex('grass_n', uv_grass, -1200, -550, True)
grass_tint = node(E.MaterialExpressionVectorParameter, -1200, -820, parameter_name='GrassTint', default_value=unreal.LinearColor(0.62, 0.80, 0.42, 1), group='Kumaon')
grass = op(E.MaterialExpressionMultiply, grass, grass_tint, -1000, -760)
forest = tex('forest', uv_forest, -1200, -400); forest_n = tex('forest_n', uv_forest, -1200, -250, True)
rock_a = tex('rock', uv_rock_xy, -1200, -100); rock_b = tex('rock', uv_rock_xz, -1200, 50); rock_c = tex('rock', uv_rock_yz, -1200, 200)
rock_n = tex('rock_n', uv_rock_xy, -1200, 350, True)
snow = tex('snow', uv_snow, -1200, 500); snow_n = tex('snow_n', uv_snow, -1200, 650, True)
macro = tex('macro', uv_macro, -1200, 800)

# triplanar weights from the normal: |n|^4 normalised
absn = node(E.MaterialExpressionAbs, -1000, 1000); link(nrm, absn)
p2 = op(E.MaterialExpressionMultiply, absn, absn, -850, 1000)
p4 = op(E.MaterialExpressionMultiply, p2, p2, -700, 1000)
wx = node(E.MaterialExpressionComponentMask, -550, 950, r=True, g=False, b=False, a=False); link(p4, wx)
wy = node(E.MaterialExpressionComponentMask, -550, 1050, r=False, g=True, b=False, a=False); link(p4, wy)
wz = node(E.MaterialExpressionComponentMask, -550, 1150, r=False, g=False, b=True, a=False); link(p4, wz)
wsum = op(E.MaterialExpressionAdd, op(E.MaterialExpressionAdd, wx, wy, -400, 1000), wz, -250, 1050)
rock = op(E.MaterialExpressionAdd,
          op(E.MaterialExpressionAdd, op(E.MaterialExpressionMultiply, rock_a, wz, -900, -100),
             op(E.MaterialExpressionMultiply, rock_b, wy, -900, 50), -750, -50),
          op(E.MaterialExpressionMultiply, rock_c, wx, -900, 200), -600, 0)
rock = op(E.MaterialExpressionDivide, rock, wsum, -450, 0)
rock_tint = node(E.MaterialExpressionVectorParameter, -600, 120, parameter_name='RockTint', default_value=unreal.LinearColor(0.50, 0.46, 0.40, 1), group='Kumaon')
rock = op(E.MaterialExpressionMultiply, rock, rock_tint, -350, 60)

def smooth(val, lo_name, lo, hi_name, hi, x, y):
    s = node(E.MaterialExpressionSmoothStep, x, y)
    link(scalar(lo_name, lo, x - 220, y - 40), s, '', 'Min'); link(scalar(hi_name, hi, x - 220, y + 40), s, '', 'Max'); link(val, s, '', 'Value')
    return s

forest_mask = smooth(alt, 'ForestStartAltM', 900.0, 'ForestFullAltM', 1500.0, -800, -800)
rock_mask = smooth(steep, 'RockSlopeStart', 0.45, 'RockSlopeFull', 0.62, -800, 1300)   # Kumaon hills stay vegetated to ~55 deg
snow_alt = smooth(alt, 'SnowLineAltM', 4300.0, 'SnowFullAltM', 4900.0, -800, 1450)
snow_slope = smooth(steep, 'SnowSlopeStart', 0.55, 'SnowSlopeFull', 0.75, -1000, 1700)
snow_keep = node(E.MaterialExpressionOneMinus, -800, 1700); link(snow_slope, snow_keep)
snow_mask = op(E.MaterialExpressionMultiply, snow_alt, snow_keep, -600, 1600)

# base colour: grass -> forest by altitude, -> rock by slope, -> snow; macro tint against tiling
gf = node(E.MaterialExpressionLinearInterpolate, -400, -600); link(grass, gf, '', 'A'); link(forest, gf, '', 'B'); link(forest_mask, gf, '', 'Alpha')
gr = node(E.MaterialExpressionLinearInterpolate, -250, -300); link(gf, gr, '', 'A'); link(rock, gr, '', 'B'); link(rock_mask, gr, '', 'Alpha')
gs = node(E.MaterialExpressionLinearInterpolate, -100, 0); link(gr, gs, '', 'A'); link(snow, gs, '', 'B'); link(snow_mask, gs, '', 'Alpha')
mr = node(E.MaterialExpressionComponentMask, -400, 800, r=True, g=False, b=False, a=False); link(macro, mr)
tint = node(E.MaterialExpressionLinearInterpolate, -250, 800)
link(scalar('MacroDark', 0.75, -400, 900), tint, '', 'A'); link(scalar('MacroBright', 1.15, -400, 980), tint, '', 'B'); link(mr, tint, '', 'Alpha')
base = op(E.MaterialExpressionMultiply, gs, tint, 100, 0)
mel.connect_material_property(base, '', E.MaterialProperty.MP_BASE_COLOR)

ngf = node(E.MaterialExpressionLinearInterpolate, -400, 300); link(grass_n, ngf, '', 'A'); link(forest_n, ngf, '', 'B'); link(forest_mask, ngf, '', 'Alpha')
ngr = node(E.MaterialExpressionLinearInterpolate, -250, 400); link(ngf, ngr, '', 'A'); link(rock_n, ngr, '', 'B'); link(rock_mask, ngr, '', 'Alpha')
ngs = node(E.MaterialExpressionLinearInterpolate, -100, 500); link(ngr, ngs, '', 'A'); link(snow_n, ngs, '', 'B'); link(snow_mask, ngs, '', 'Alpha')
mel.connect_material_property(ngs, '', E.MaterialProperty.MP_NORMAL)

rough = node(E.MaterialExpressionLinearInterpolate, -100, 1200)
link(scalar('RoughnessGround', 0.9, -300, 1150), rough, '', 'A'); link(scalar('RoughnessSnow', 0.6, -300, 1230), rough, '', 'B'); link(snow_mask, rough, '', 'Alpha')
mel.connect_material_property(rough, '', E.MaterialProperty.MP_ROUGHNESS)

mel.recompile_material(m)
unreal.EditorAssetLibrary.save_loaded_asset(m)

if unreal.EditorAssetLibrary.does_asset_exist(DIR + '/' + MI):
    mi = load(DIR + '/' + MI)
else:
    mi = at.create_asset(MI, DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
mel.set_material_instance_parent(mi, m)
unreal.EditorAssetLibrary.save_loaded_asset(mi)

eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
for a in eas.get_all_level_actors():
    if a.get_class().get_name() == 'Landscape':
        a.set_editor_property('landscape_material', mi)
        a.post_edit_change() if hasattr(a, 'post_edit_change') else None
        print('landscape material ->', mi.get_path_name())
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
print('done')
