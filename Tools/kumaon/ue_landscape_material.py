"""Builds the Kumaon landscape auto material (run inside the editor, any map):
  /Game/HimalayanTruckSim/Materials/Landscape/M_HTS_LandscapeAuto      (graph, owned by tools)
  /Game/HimalayanTruckSim/Materials/Landscape/MI_HTS_Landscape_Kumaon  (instance: artists tune the parameters)
and assigns the instance to the Kumaon landscape.

Rules (real altitude = game z x 10; game slopes are ~1.9x the real ones): steep ground is rock (triplanar so cliffs do not stretch); gentle open ground is grass,
fields in the low valleys, forest floor where the biome texture (T_HTS_KumaonBiome: R conifer, G broadleaf cover) says trees stand, bare earth on the cut faces of the roads,
in towns and on mapped bare rock, a gravel verge along every road (T_HTS_KumaonGround: R distance from the road edge, G farmland, B built-up, A bare + cuts; build_ground.py);
natural steep slopes stay vegetated and turn to rock only by their slope; snow on gentle ground above the snow line. Far away the forest floor turns canopy green
(the instanced trees are culled at ~1.2 km, the hills must still read as forest). Large-scale tint against tiling.
Textures: STF Landscape Pro (4096 photoscans: rock, forest litter, dirt, grass) and the Iceland_Environment grass; neither pack is edited.

Landscape grass (LandscapeGrassOutput): four of the pack's own grass types - meadow grass + flowers, scrub (grass bushes), forest floor (boughs, ferns, clover), nettles -
weighted by the same masks, so grass never grows on the road, its verge and cut faces (biome A) or on rock.

Parameters on the instance: ForestFloorAmount, ForestTint, Canopy*, RockUnderForest, Field* (slope / altitude limits, patch size, colours), *Tile (texture sizes in metres).
"""
import unreal

DIR = '/Game/HimalayanTruckSim/Materials/Landscape'
MAT = 'M_HTS_LandscapeAuto'
MI = 'MI_HTS_Landscape_Kumaon'
ICE = '/Game/ThirdParty/Iceland_Environment/Textures/'
STF = '/Game/ThirdParty/STF/Pack03-LandscapePro/Environment/Landscape/Landscape/'
GRASS_TYPES = '/Game/HimalayanTruckSim/Vegetation/Grass/'                  # tuned copies of the pack's grass types (ue_grass_types.py)
T = dict(
    grass=ICE + 'T_Iceland_Grass/T_Iceland_Grass_BaseColor', grass_n=ICE + 'T_Iceland_Grass/T_Iceland_Grass_Normal',
    grass2=STF + 'T_ground_grass_01_diffuse', grass2_n=STF + 'T_ground_grass_01_normal',
    forest=STF + 'T_ground_forest_diffuse', forest_n=STF + 'T_ground_forest_normal',
    rock=STF + 'T_ground_rock_01_diffuse', rock_n=STF + 'T_ground_rock_01_normal',
    dirt=STF + 'T_ground_dirt_01_diffuse', dirt_n=STF + 'T_ground_dirt_01_normal',
    snow=ICE + 'T_Snow/T_Snow_BaseColor', snow_n=ICE + 'T_Snow/T_Snow_Normal',
    macro=ICE + 'T_Voronoi_Perturbed_4k',
)
BIOME = '/Game/HimalayanTruckSim/Data/Kumaon/T_HTS_KumaonBiome'      # R conifer cover, G broadleaf cover (linear), over the landscape square
GROUND = '/Game/HimalayanTruckSim/Data/Kumaon/T_HTS_KumaonGround'    # R road edge distance (v x 32 - 4 m), G farmland, B built-up, A bare + cut faces
HALF_M = 8128.0
# landscape grass: (input name, grass type asset, what weights it)
GRASS = [('Meadow', 'GT_HTS_Meadow'), ('Scrub', 'GT_HTS_Scrub'), ('Forest', 'GT_HTS_Forest'), ('Nettle', 'GT_HTS_Nettle')]

mel = unreal.MaterialEditingLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
E = unreal


def load(p):
    a = unreal.load_asset(p)
    if not a: raise RuntimeError('missing ' + p)
    return a


if unreal.EditorAssetLibrary.does_asset_exist(DIR + '/' + MAT):
    m = load(DIR + '/' + MAT)
    for _ in range(60):                                   # (one call removes only part of the nodes)
        if mel.get_num_material_expressions(m) == 0: break
        mel.delete_all_material_expressions(m)
else:
    m = at.create_asset(MAT, DIR, unreal.Material, unreal.MaterialFactoryNew())


def node(cls, x, y, **props):
    n = mel.create_material_expression(m, cls, x, y)
    for k, v in props.items(): n.set_editor_property(k, v)
    return n
def scalar(name, val, x, y, group='Kumaon'):
    return node(E.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=val, group=group)
def vector(name, rgb, x, y, group='Kumaon'):
    return node(E.MaterialExpressionVectorParameter, x, y, parameter_name=name, default_value=unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1), group=group)
def link(a, b, out='', inp=''):
    if not mel.connect_material_expressions(a, out, b, inp):
        raise RuntimeError('cannot connect %s -> %s.%s' % (a.get_name(), b.get_name(), inp))
def op(cls, a, b, x, y, ina='A', inb='B'):
    n = node(cls, x, y); link(a, n, '', ina); link(b, n, '', inb); return n
def lerp(a, b, alpha, x, y):
    n = node(E.MaterialExpressionLinearInterpolate, x, y); link(a, n, '', 'A'); link(b, n, '', 'B'); link(alpha, n, '', 'Alpha'); return n
def one_minus(a, x, y):
    n = node(E.MaterialExpressionOneMinus, x, y); link(a, n); return n
def sat(a, x, y):
    n = node(E.MaterialExpressionSaturate, x, y); link(a, n); return n
def mul(a, b, x, y): return op(E.MaterialExpressionMultiply, a, b, x, y)
def cmask(src, ch, x, y):
    n = node(E.MaterialExpressionComponentMask, x, y, r=(ch == 'r'), g=(ch == 'g'), b=(ch == 'b'), a=(ch == 'a'))
    # a texture sample's first output is RGB (no alpha to mask): take its RGBA output (a texture PARAMETER too: the first regenerate with texp made 'a' masks of float3, 31 Oct 2026)
    link(src, n, 'RGBA' if src.get_class().get_name() in ('MaterialExpressionTextureSample', 'MaterialExpressionTextureSampleParameter2D') else ''); return n
def const(v, x, y): return node(E.MaterialExpressionConstant, x, y, r=v)
def sampler_for(t):
    """The sampler type a texture's own settings need (normal map / linear mask / sRGB colour)."""
    cs = t.get_editor_property('compression_settings')
    if cs in (E.TextureCompressionSettings.TC_NORMALMAP,): return E.MaterialSamplerType.SAMPLERTYPE_NORMAL
    if cs in (E.TextureCompressionSettings.TC_GRAYSCALE, E.TextureCompressionSettings.TC_ALPHA):
        return E.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE if not t.get_editor_property('srgb') else E.MaterialSamplerType.SAMPLERTYPE_GRAYSCALE
    if cs == E.TextureCompressionSettings.TC_MASKS or not t.get_editor_property('srgb'): return E.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR
    return E.MaterialSamplerType.SAMPLERTYPE_COLOR
def tex(key, uv, x, y):
    t = load(T[key] if key in T else key)
    n = node(E.MaterialExpressionTextureSample, x, y, texture=t, sampler_type=sampler_for(t),
             sampler_source=E.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)           # shared wrap sampler: more than 16 textures per material
    link(uv, n, '', 'UVs'); return n
def texp(pname, key, uv, x, y):
    """A texture sample as a parameter (the data textures: the 1:1 corridor's instance MI_HTS_Landscape_Corridor sets them to black, HtsCorridorMaterial.cpp)."""
    t = load(T[key] if key in T else key)
    n = node(E.MaterialExpressionTextureSampleParameter2D, x, y, parameter_name=pname, group='Kumaon', texture=t, sampler_type=sampler_for(t),
             sampler_source=E.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
    link(uv, n, '', 'UVs'); return n
def smooth(val, lo_name, lo, hi_name, hi, x, y):
    s = node(E.MaterialExpressionSmoothStep, x, y)
    link(scalar(lo_name, lo, x - 220, y - 40), s, '', 'Min'); link(scalar(hi_name, hi, x - 220, y + 40), s, '', 'Max'); link(val, s, '', 'Value')
    return s
def tiled(src, size_name, size, x, y):
    return op(E.MaterialExpressionDivide, src, scalar(size_name, size, x - 200, y + 80), x, y)

# ---- world position in metres, real altitude, slope -------------------------------------------------------------------------------------------------------------
wp = node(E.MaterialExpressionWorldPosition, -2600, 0)
wpm = op(E.MaterialExpressionMultiply, wp, const(0.01, -2600, 120), -2400, 0)
xy = node(E.MaterialExpressionComponentMask, -2200, -200, r=True, g=True, b=False, a=False); link(wpm, xy)
xz = node(E.MaterialExpressionComponentMask, -2200, -100, r=True, g=False, b=True, a=False); link(wpm, xz)
yz = node(E.MaterialExpressionComponentMask, -2200, 0, r=False, g=True, b=True, a=False); link(wpm, yz)
zc = node(E.MaterialExpressionComponentMask, -2200, 100, r=False, g=False, b=True, a=False); link(wpm, zc)
alt = op(E.MaterialExpressionMultiply, zc, scalar('VerticalScale', 10.0, -2200, 200), -2000, 100)       # real metres

nrm = node(E.MaterialExpressionVertexNormalWS, -2600, 400)
nz = cmask(nrm, 'b', -2400, 400)
steep = one_minus(nz, -2200, 400)

# ---- texture coordinates ---------------------------------------------------------------------------------------------------------------------------------------
uv_grass = tiled(xy, 'GrassTileM', 6.0, -1800, -900)
uv_grass_b = tiled(xy, 'Grass2TileM', 9.0, -1800, -750)
uv_forest = tiled(xy, 'ForestTileM', 6.0, -1800, -600)
uv_dirt = tiled(xy, 'DirtTileM', 6.0, -1800, -450)
uv_rock_xy = tiled(xy, 'RockTileM', 14.0, -1800, -300)
uv_rock_xz = tiled(xz, 'RockTileM', 14.0, -1800, -150)
uv_rock_yz = tiled(yz, 'RockTileM', 14.0, -1800, 0)
uv_snow = tiled(xy, 'SnowTileM', 8.0, -1800, 150)
uv_macro = tiled(xy, 'MacroTileM', 900.0, -1800, 300)
uv_macro2 = tiled(xy, 'Macro2TileM', 140.0, -1800, 450)

# ---- samples --------------------------------------------------------------------------------------------------------------------------------------------------
grass_a = tex('grass', uv_grass, -1400, -900); grass_a_n = tex('grass_n', uv_grass, -1400, -750)
grass_b = tex('grass2', uv_grass_b, -1400, -600); grass_b_n = tex('grass2_n', uv_grass_b, -1400, -450)
forest = tex('forest', uv_forest, -1400, -300); forest_n = tex('forest_n', uv_forest, -1400, -150)
dirt = tex('dirt', uv_dirt, -1400, 0); dirt_n = tex('dirt_n', uv_dirt, -1400, 150)
rock_a = tex('rock', uv_rock_xy, -1400, 300); rock_b = tex('rock', uv_rock_xz, -1400, 450); rock_c = tex('rock', uv_rock_yz, -1400, 600)
rock_n = tex('rock_n', uv_rock_xy, -1400, 750)
snow = tex('snow', uv_snow, -1400, 900); snow_n = tex('snow_n', uv_snow, -1400, 1050)
macro = tex('macro', uv_macro, -1400, 1200)
macro2 = tex('macro', uv_macro2, -1400, 1350)
mr = cmask(macro, 'r', -1100, 1200)
mr2 = cmask(macro2, 'r', -1100, 1350)

# ---- the biome texture (tree cover) and the ground-use texture (road distance, farmland, built-up, bare) -------------------------------------------------------------------------------------------------------------------
# the data textures' square: Kumaon's landscape is 2 x HALF_M wide, centred on the origin; the 1:1 corridor's instance sets its own square (HtsCorridorLevel.cpp: DataOffsetM = (-x0, y0), DataSizeM = the side; 31 Oct)
data_off = node(E.MaterialExpressionComponentMask, -1900, -1300, r=True, g=True, b=False, a=False); link(vector('DataOffsetM', (HALF_M, HALF_M, 0.0), -2100, -1300), data_off)
bio_uv = op(E.MaterialExpressionDivide, op(E.MaterialExpressionAdd, xy, data_off, -1800, -1300), scalar('DataSizeM', 2.0 * HALF_M, -1800, -1200), -1600, -1300)   # 0..1, row 0 = north (game +Y = south)
bio = texp('BiomeTex', BIOME, bio_uv, -1400, -1300)
cover = sat(op(E.MaterialExpressionMax, cmask(bio, 'r', -1100, -1350), cmask(bio, 'g', -1100, -1250), -950, -1300), -800, -1300)    # tree cover 0..1
gnd = texp('GroundTex', GROUND, bio_uv, -1400, -1500)
road_d = op(E.MaterialExpressionSubtract, op(E.MaterialExpressionMultiply, cmask(gnd, 'r', -1100, -1550), const(32.0, -1100, -1450), -950, -1500), const(4.0, -950, -1400), -800, -1500)   # metres from the road edge
verge = one_minus(smooth(road_d, 'VergeBareM', 0.5, 'VergeGrassM', 2.5, -650, -1500), -450, -1500)      # 1 on the road and its shoulder, 0 from 2.5 m beyond the edge: gravel strip, no grass
farm_t = cmask(gnd, 'g', -1100, -1650); built_t = cmask(gnd, 'b', -1100, -1750); bare_t = cmask(gnd, 'a', -1100, -1850)
bare = sat(op(E.MaterialExpressionMax, op(E.MaterialExpressionMax, verge, bare_t, -650, -1650), mul(built_t, scalar('BuiltUpBare', 0.85, -800, -1800), -650, -1800), -450, -1700), -300, -1700)    # bare earth: verge, cut faces, mapped bare ground, towns

# ---- triplanar rock ----------------------------------------------------------------------------------------------------------------------------------------
absn = node(E.MaterialExpressionAbs, -1000, 1000); link(nrm, absn)
p2 = op(E.MaterialExpressionMultiply, absn, absn, -850, 1000)
p4 = op(E.MaterialExpressionMultiply, p2, p2, -700, 1000)
wx = cmask(p4, 'r', -550, 950); wy = cmask(p4, 'g', -550, 1050); wz = cmask(p4, 'b', -550, 1150)
wsum = op(E.MaterialExpressionAdd, op(E.MaterialExpressionAdd, wx, wy, -400, 1000), wz, -250, 1050)
rock = op(E.MaterialExpressionAdd,
          op(E.MaterialExpressionAdd, mul(rock_a, wz, -900, 300), mul(rock_b, wy, -900, 450), -750, 350), mul(rock_c, wx, -900, 600), -600, 400)
rock = op(E.MaterialExpressionDivide, rock, wsum, -450, 400)
rock = mul(rock, vector('RockTint', (0.38, 0.36, 0.33), -600, 520), -350, 460)

# ---- masks -----------------------------------------------------------------------------------------------------------------------------------------------------
forest_alt = smooth(alt, 'ForestStartAltM', 900.0, 'ForestFullAltM', 1500.0, -800, -800)
rock_mask0 = smooth(steep, 'RockSlopeStart', 0.58, 'RockSlopeFull', 0.80, -800, 1300)                   # steep = 1 - normal.z: rock from 65 to 78 degrees GAME slope (the forest holds to 65, build_biome.py; game slopes are ~1.9x the real ones)
rock_keep = one_minus(mul(cover, scalar('RockUnderForest', 0.85, -900, -1450), -750, -1450), -600, -1450)
rock_mask = mul(rock_mask0, rock_keep, -450, 1300)                                                       # trees hold the slope: less rock under forest
snow_alt = smooth(alt, 'SnowLineAltM', 4300.0, 'SnowFullAltM', 4900.0, -800, 1450)
snow_slope = smooth(steep, 'SnowSlopeStart', 0.55, 'SnowSlopeFull', 0.75, -1000, 1700)
snow_mask = mul(snow_alt, one_minus(snow_slope, -800, 1700), -600, 1600)
floor_amt = mul(cover, scalar('ForestFloorAmount', 0.95, -900, -1550), -750, -1550)
forest_mask = op(E.MaterialExpressionMax, forest_alt, floor_amt, -600, -1550)                           # forest floor by altitude belt OR by tree cover

flat = one_minus(smooth(steep, 'FieldSlopeStart', 0.10, 'FieldSlopeFull', 0.22, -500, -1700), -300, -1700)
lowalt = one_minus(smooth(alt, 'FieldAltStartM', 1400.0, 'FieldAltFullM', 2000.0, -500, -1850), -300, -1850)
# the patches are warped by a second noise so that they are not a regular hexagon pattern from the air (organic field shapes)
warp_t = tex('macro', tiled(xy, 'FieldWarpM', 230.0, -2000, 1400), -1700, 1400)
warp_xy = node(E.MaterialExpressionComponentMask, -1500, 1400, r=True, g=True, b=False, a=False); link(warp_t, warp_xy, 'RGB')
warp = mul(op(E.MaterialExpressionSubtract, warp_xy, node(E.MaterialExpressionConstant2Vector, -1600, 1300, r=0.5, g=0.5), -1350, 1400), scalar('FieldWarpAmountM', 160.0, -1500, 1500), -1200, 1400)
xy_w = op(E.MaterialExpressionAdd, xy, warp, -1000, 1450)
uv_fieldp = tiled(xy_w, 'FieldPatchM', 150.0, -1800, 1550)
uv_fieldc = tiled(xy_w, 'FieldColorM', 60.0, -1800, 1700)
vp = cmask(tex('macro', uv_fieldp, -1400, 1550), 'r', -1100, 1550)
vc = cmask(tex('macro', uv_fieldc, -1400, 1700), 'r', -1100, 1700)
patch = smooth(vp, 'FieldPatchLo', 0.28, 'FieldPatchHi', 0.72, -800, 1550)        # a wide blend (0.38-0.46 gave hard polygon edges from the air, 2026-10-21)
field_proc = mul(mul(flat, lowalt, -150, -1750), mul(one_minus(cover, -450, -1500), patch, -150, -1600), 0, -1700)
field_amt = op(E.MaterialExpressionMax, field_proc, mul(farm_t, one_minus(bare, -300, -1900), -150, -1900), 150, -1750)       # procedural patches on flat low ground, OpenStreetMap farmland where mapped

# ---- colours -----------------------------------------------------------------------------------------------------------------------------------------------------
grass_mix = lerp(mul(grass_a, vector('GrassTint', (0.50, 0.66, 0.30), -1100, -950), -900, -900),
                 mul(grass_b, vector('Grass2Tint', (1.35, 1.45, 1.00), -1100, -650), -900, -600), mr2, -700, -800)    # fresh grass blades / mossy dark grass, patchy
field_tint = lerp(vector('FieldColorA', (1.12, 1.04, 0.62), -800, 1850), vector('FieldColorB', (0.98, 0.82, 0.56), -800, 1950), vc, -600, 1900)
grass_f = lerp(grass_mix, mul(grass_mix, field_tint, -450, -650), field_amt, -300, -700)
forest_lit = mul(forest, vector('ForestTint', (0.80, 0.75, 0.65), -1100, -330), -900, -300)
canopy_t = smooth(op(E.MaterialExpressionDivide, node(E.MaterialExpressionPixelDepth, -1300, -2100), const(100.0, -1300, -2000), -1100, -2050),
                  'CanopyNearM', 350.0, 'CanopyFarM', 1000.0, -900, -2050)                              # distance in metres: the culled trees are replaced by canopy colour
forest_c = lerp(forest_lit, vector('CanopyColor', (0.040, 0.085, 0.040), -900, -2200), mul(canopy_t, cover, -700, -2100), -600, -300)
dirt_c = mul(dirt, vector('DirtTint', (1.00, 0.92, 0.82), -1100, 0), -900, 0)

gf = lerp(grass_f, forest_c, forest_mask, -400, -600)
gd = lerp(gf, dirt_c, mul(bare, one_minus(rock_mask, -600, -250), -450, -200), -300, -450)
gr = lerp(gd, rock, rock_mask, -250, -300)
gs = lerp(gr, snow, snow_mask, -100, 0)
tint = lerp(scalar('MacroDark', 0.75, -400, 900), scalar('MacroBright', 1.15, -400, 980), mr, -250, 800)
scalar('Season', 2.0, -400, 1060, group='Season')    # G6 (31 Oct 2026): the season the sim renders, 0 pre-monsoon (Apr-Jun) / 1 monsoon (Jul-Sep) / 2 post-monsoon (Oct-Nov) / 3 winter (Dec-Mar); unconnected: the parameter first (the corridor instance sets it from the date), the per-season tints are the follow-up
base = mul(gs, tint, 100, 0)
mel.connect_material_property(base, '', E.MaterialProperty.MP_BASE_COLOR)

ngf = lerp(lerp(grass_a_n, grass_b_n, mr2, -600, 200), forest_n, forest_mask, -400, 300)
ngd = lerp(ngf, dirt_n, mul(bare, one_minus(rock_mask, -600, 350), -450, 380), -300, 400)
ngr = lerp(ngd, rock_n, rock_mask, -250, 450)
ngs = lerp(ngr, snow_n, snow_mask, -100, 500)
mel.connect_material_property(ngs, '', E.MaterialProperty.MP_NORMAL)

rough = lerp(scalar('RoughnessGround', 0.9, -300, 1150), scalar('RoughnessSnow', 0.6, -300, 1230), snow_mask, -100, 1200)
mel.connect_material_property(rough, '', E.MaterialProperty.MP_ROUGHNESS)

# ---- landscape grass ---------------------------------------------------------------------------------------------------------------------------------------------
ok_ground = one_minus(bare, -450, -2250)                                                                      # no grass on the road verge, cut faces, towns, mapped bare ground
open_ground = mul(mul(one_minus(cover, -450, -2300), one_minus(rock_mask, -450, -2350), -250, -2300), ok_ground, -50, -2300)
scrub_patch = smooth(mr2, 'ScrubPatchLo', 0.50, 'ScrubPatchHi', 0.62, -450, -2500)
nettle_patch = smooth(mr, 'NettlePatchLo', 0.45, 'NettlePatchHi', 0.60, -450, -2650)
treed = mul(mul(cover, one_minus(rock_mask, -450, -2700), -250, -2700), ok_ground, -50, -2700)
above_tree = one_minus(smooth(alt, 'GrassMaxAltM', 3600.0, 'GrassMaxAltFullM', 4200.0, -450, -2850), -250, -2850)    # no grass on the high rock / snow
w_meadow = mul(mul(open_ground, one_minus(scrub_patch, -250, -2500), 150, -2350), above_tree, 350, -2350)
w_scrub = mul(mul(open_ground, scrub_patch, 150, -2550), above_tree, 350, -2550)
w_forest = mul(treed, above_tree, 150, -2750)
w_nettle = mul(w_forest, nettle_patch, 350, -2750)
weights = dict(Meadow=w_meadow, Scrub=w_scrub, Forest=w_forest, Nettle=w_nettle)
gout = node(E.MaterialExpressionLandscapeGrassOutput, 600, -2500)
entries = []
for name, asset in GRASS:
    gi = unreal.GrassInput()
    gi.set_editor_property('name', name)
    gi.set_editor_property('grass_type', load(GRASS_TYPES + asset))
    entries.append(gi)
gout.set_editor_property('grass_types', entries)
for name, asset in GRASS:
    if not mel.connect_material_expressions(weights[name], '', gout, name):
        print('! grass input not connected:', name)

mel.recompile_material(m)
unreal.EditorAssetLibrary.save_loaded_asset(m)
print('material expressions', mel.get_num_material_expressions(m))

# The graph above is rebuilt from nothing, so it has lost the wet / puddle / snow / ice hook (MF_HTS_WeatherSurface, Docs/WEATHER_SYSTEM.md): every map's ground
# (Kumaon and the corridor instance) would stay dry in rain. Hook it again and stop loudly if the hook is not there.
# hooked WITHOUT saving: the compile check below decides; a broken graph must never reach the disk (31 Oct 2026: a regenerate with compile errors was saved before the guard ran, Kumaon's parent broken on disk)
report = unreal.HtsWeatherAssets.hook_weather_surface_by_path(DIR + '/' + MAT, False)
print(report)
node = mel.get_material_property_input_node(m, unreal.MaterialProperty.MP_BASE_COLOR)
fn = node.get_editor_property('material_function') if isinstance(node, unreal.MaterialExpressionMaterialFunctionCall) else None
bad = [l for l in report.splitlines() if 'not hooked' in l or 'BROKEN' in l or 'FAILED' in l or ('shader compile errors' in l and not l.rstrip().endswith(': 0 shader compile errors'))]
if not fn or fn.get_name() != 'MF_HTS_WeatherSurface' or bad:
    raise RuntimeError('M_HTS_LandscapeAuto is NOT hooked to MF_HTS_WeatherSurface (the ground stays dry in rain): ' + report)

if unreal.EditorAssetLibrary.does_asset_exist(DIR + '/' + MI):
    mi = load(DIR + '/' + MI)
else:
    mi = at.create_asset(MI, DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
mel.set_material_instance_parent(mi, m)
# values the previous versions of this script stored on the instance (rock / grass colours were tuned for other textures): the new defaults apply
for k, v in (('RockTint', (0.38, 0.36, 0.33)), ('GrassTint', (0.50, 0.66, 0.30)), ('ForestTint', (0.80, 0.75, 0.65)), ('DirtTint', (1.00, 0.92, 0.82))):
    mel.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(v[0], v[1], v[2], 1.0))
for k, v in (('RockSlopeStart', 0.58), ('RockSlopeFull', 0.80), ('RockUnderForest', 0.85)):          # (the instance of an earlier version overrode these: the tuned defaults apply; 2026-10-21: forest on steep slopes, less rock under it)
    mel.set_material_instance_scalar_parameter_value(mi, k, v)
for k, v in (('FieldPatchLo', 0.28), ('FieldPatchHi', 0.72)):
    mel.set_material_instance_scalar_parameter_value(mi, k, v)
for k, v in (('FieldColorA', (1.12, 1.04, 0.62)), ('FieldColorB', (0.98, 0.82, 0.56))):
    mel.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(v[0], v[1], v[2], 1.0))
mel.update_material_instance(mi)
unreal.EditorAssetLibrary.save_loaded_asset(mi)

eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
for a in eas.get_all_level_actors():
    if a.get_class().get_name() in ('Landscape', 'LandscapeStreamingProxy'):
        a.set_editor_property('landscape_material', mi)
        print('landscape material ->', a.get_actor_label(), mi.get_path_name())
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
print('done')
if '-unattended' in unreal.SystemLibrary.get_command_line():
    # an unattended regenerate (claude_temp/r1to1/main_look12.sh): the editor closes itself; the console 'quit' of -ExecCmds does not take at start-up (the editor idled 25 min, 31 Oct)
    unreal.SystemLibrary.quit_editor()
