"""Builds the HtsRoads road material (run inside the editor):
  /Game/HimalayanTruckSim/Roads/Materials/M_HTS_Road          master (graph owned by this script)
  /Game/HimalayanTruckSim/Roads/Materials/MI_HTS_Road_<slot>  one instance per road class / junction (artists tune these)
The road meshes (Tools/roads/gen_roads.py) carry UV = (metres across the road from its left edge, metres along the road) and vertex
colour R = wear, G = edge dirt, B = gravel / dirt blend, so the material draws its own lane markings from the geometry:
  edge lines inset EdgeInset m inside the carriageway edge, a centre line (CentreMode 0 none, 1 dashed white, 2 solid yellow),
  worn away by the wear mask and a fine noise, hidden where the road turns to dirt;
  asphalt (two texture scales against tiling, wear bleaching, darker repair patches) blends into dirt / gravel by the dirt mask
  (vertex B plus edge dirt with a ragged edge), so a village lane or a washed-out stretch shows gravel and mud, not clean tar.
DebugVC = 1 shows the raw vertex colour (to check the data).
Textures (2026-10-19): the producer's Poly Haven packs (CC0) in /Game/HimalayanTruckSim/Roads/Textures (Tools/roads/prep_textures.py + ue_import_textures.py),
four layers per instance: clean asphalt, worn / damaged asphalt, gravel, pebbles; every layer has its own tile size = the real size of the scan."""
import unreal

DIR = '/Game/HimalayanTruckSim/Roads/Materials'
MAT = 'M_HTS_Road'
E = unreal
mel = unreal.MaterialEditingLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
IC = '/Game/ThirdParty/Iceland_Environment/Textures/'
PH = '/Game/HimalayanTruckSim/Roads/Textures/T_%s_%s'
SIZE_M = dict(asphalt_02=3.0, asphalt_snow=2.0, brick_gravel=2.0, cobblestone_embedded_asphalt=1.9, dry_river_pebbles=2.0, ganges_river_pebbles=2.16,
              gravel_road=2.0, river_small_rocks=2.9, road_damaged=2.2, road_damaged_2=2.2)          # real size of each scan (metres), from the packs' own .blend
# default set of the master (the instances override it per class)
DEFAULT_SET = dict(Asphalt='asphalt_02', Worn='road_damaged_2', Dirt='gravel_road', Stone='dry_river_pebbles')
TEX = {}
for layer, nm in DEFAULT_SET.items():
    for suf, kind in (('BC', 'BC'), ('N', 'N'), ('R', 'R')): TEX[layer + suf] = PH % (nm, kind)
TEX['Noise'] = IC + 'T_Voronoi_Perturbed_4k'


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
    try: n.set_editor_property('sampler_source', E.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)       # shared wrap sampler: the 16-sampler limit does not apply
    except Exception: pass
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
# aprons (the SKIRT slot: vertical walls under road edges) use the mesh UV (u = depth, v = along, metres) so the texture is not smeared down the wall
tcm = node(E.MaterialExpressionComponentMask, -3100, -150, r=True, g=True, b=False, a=False); link(tc, tcm)
tcu = lerp(tcw, tcm, scalar('MeshUV', 0.0))
tile = scalar('TileM', 3.0)
uvA = div(tcw, tile)
uvB = add(mul(uvA, 0.37), node(E.MaterialExpressionConstant2Vector, -3000, 40, r=0.31, g=0.77))
uvWorn = div(tcw, scalar('WornTileM', 2.2))
uvDirt = div(tcu, scalar('DirtTileM', 2.0))
uvStone = div(tcu, scalar('StoneTileM', 2.0))
vc = node(E.MaterialExpressionVertexColor, -3300, 300)
wear = ch(vc, 'r'); edgeDirt = ch(vc, 'g'); dirtB = ch(vc, 'b')


def noise(size):
    return ch(tex('Noise', div(tcu, size), 'Noise'), 'r')


n_big = noise(41.0); n_mid = noise(7.3); n_small = noise(2.3); n_fine = noise(0.9)

# ---- asphalt: clean layer, worn / damaged layer, blended by the wear mask (vertex R) and a mid-scale noise
aBC = lerp(tex('AsphaltBC', uvA), tex('AsphaltBC', uvB), mul(n_big, 0.5))
aBC = mul(aBC, lerp(0.88, 1.12, n_big))
aBC = mul(aBC, colour('AsphaltTint', (1.0, 1.0, 1.0)))
aN = tex('AsphaltN', uvA); aR = ch(tex('AsphaltR', uvA), 'r')
wearAmt = scalar('WearAmount', 1.0)
wear = mul(wear, wearAmt)
wBC = mul(tex('WornBC', uvWorn), colour('WornTint', (0.74, 0.72, 0.70)))                  # the damaged scans are rusty brown: pull them towards the grey of the clean tar
wN = tex('WornN', uvWorn); wR = ch(tex('WornR', uvWorn), 'r')
worn_m = smooth(add(mul(wear, 1.0), mul(sub(n_mid, 0.5), 0.22)), 0.30, 0.90)               # soft: the wear runs along the road, the noise only roughens it (a harder blend read as camouflage)
asph = lerp(aBC, wBC, worn_m)
asphN = lerp(aN, wN, worn_m)
asphR = lerp(aR, wR, worn_m)

# ---- dirt / gravel with pebble patches
gBC = mul(tex('DirtBC', uvDirt), colour('DirtTint', (1.0, 1.0, 1.0)))
gN = tex('DirtN', uvDirt); gR = ch(tex('DirtR', uvDirt), 'r')
sBC = mul(tex('StoneBC', uvStone), colour('StoneTint', (1.0, 1.0, 1.0)))
sN = tex('StoneN', uvStone); sR = ch(tex('StoneR', uvStone), 'r')
stone_m = sat(mul(smooth(n_small, 0.45, 0.72), mul(dirtB, scalar('PebbleAmount', 1.0))))
ground = lerp(gBC, sBC, stone_m)
groundN = lerp(gN, sN, stone_m)
groundR = lerp(gR, sR, stone_m)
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
rough = lerp(asphR, groundR, dirt_m)
rough = lerp(rough, 0.55, paint_a)
rough = sat(add(rough, mul(wear, 0.04)))
normal = un(E.MaterialExpressionNormalize, lerp(asphN, groundN, dirt_m))

mel.connect_material_property(final, '', E.MaterialProperty.MP_BASE_COLOR)
mel.connect_material_property(rough, '', E.MaterialProperty.MP_ROUGHNESS)
mel.connect_material_property(normal, '', E.MaterialProperty.MP_NORMAL)
mel.recompile_material(m)
unreal.EditorAssetLibrary.save_loaded_asset(m)
print('master built:', m.get_path_name())

# ---- instances per slot: texture set (the four layers), tile sizes from the real scan sizes, and the road's own numbers
SETS = dict(
    NH=dict(Asphalt='asphalt_02', Worn='road_damaged_2', Dirt='gravel_road', Stone='dry_river_pebbles'),
    SH=dict(Asphalt='asphalt_02', Worn='road_damaged_2', Dirt='gravel_road', Stone='dry_river_pebbles'),
    MDR=dict(Asphalt='asphalt_02', Worn='road_damaged_2', Dirt='gravel_road', Stone='dry_river_pebbles'),
    ODR=dict(Asphalt='asphalt_02', Worn='road_damaged', Dirt='gravel_road', Stone='ganges_river_pebbles'),
    VIL=dict(Asphalt='asphalt_02', Worn='road_damaged_2', Dirt='brick_gravel', Stone='ganges_river_pebbles'),
    TRK=dict(Asphalt='gravel_road', Worn='river_small_rocks', Dirt='river_small_rocks', Stone='dry_river_pebbles'),
    JUNCTION=dict(Asphalt='asphalt_02', Worn='road_damaged_2', Dirt='gravel_road', Stone='dry_river_pebbles'),
    SKIRT=dict(Asphalt='gravel_road', Worn='gravel_road', Dirt='gravel_road', Stone='river_small_rocks'),
)
PARAMS = dict(
    NH=dict(HalfWidth=3.5, Half=5.0, EdgeLines=1, CentreMode=1, DirtStrength=1.0, WearAmount=0.8, PebbleAmount=0.6),
    SH=dict(HalfWidth=2.75, Half=4.25, EdgeLines=1, CentreMode=1, DirtStrength=1.0, WearAmount=0.9, PebbleAmount=0.6),
    MDR=dict(HalfWidth=1.875, Half=3.375, EdgeLines=0, CentreMode=0, DirtStrength=1.0, WearAmount=1.0, PebbleAmount=0.8),
    ODR=dict(HalfWidth=1.875, Half=2.875, EdgeLines=0, CentreMode=0, DirtStrength=1.0, WearAmount=1.0, PebbleAmount=1.0),
    VIL=dict(HalfWidth=1.5, Half=2.1, EdgeLines=0, CentreMode=0, DirtStrength=1.0, WearAmount=1.0, PebbleAmount=1.0),
    TRK=dict(HalfWidth=1.3, Half=1.3, EdgeLines=0, CentreMode=0, DirtStrength=1.0, WearAmount=1.0, PebbleAmount=1.5),
    JUNCTION=dict(HalfWidth=0.0, Half=0.0, EdgeLines=0, CentreMode=0, DirtStrength=1.0, WearAmount=0.9, PebbleAmount=0.6),
    SKIRT=dict(HalfWidth=0.0, Half=0.0, EdgeLines=0, CentreMode=0, DirtStrength=1.0, WearAmount=1.0, PebbleAmount=1.0, MeshUV=1.0),      # the earth edge / wall under the road: always dirt
)
for _base in ('NH', 'SH', 'MDR', 'ODR', 'VIL', 'TRK'):          # a junction pad has the surface of the best road that meets there (gen_roads.pad_slot): the same four textures, no markings
    SETS['JUNCTION_' + _base] = dict(SETS[_base])
    PARAMS['JUNCTION_' + _base] = dict(PARAMS[_base], HalfWidth=0.0, Half=0.0, EdgeLines=0, CentreMode=0)
for slot, par in PARAMS.items():
    name = 'MI_HTS_Road_' + slot
    mi = load(DIR + '/' + name) if unreal.EditorAssetLibrary.does_asset_exist(DIR + '/' + name) else at.create_asset(name, DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, m)
    for k, val in par.items(): mel.set_material_instance_scalar_parameter_value(mi, k, float(val))
    if slot not in ('TRK', 'SKIRT', 'JUNCTION_TRK'): mel.set_material_instance_vector_parameter_value(mi, 'AsphaltTint', unreal.LinearColor(0.8, 0.8, 0.8, 1.0))      # 31 Oct: the tarred classes read 0.12-0.13 in daylight (the desk + sky): 0.8 brings asphalt_02 to about 0.10, an aged bituminous surface (design value)
    st = SETS[slot]
    mel.set_material_instance_scalar_parameter_value(mi, 'TileM', SIZE_M[st['Asphalt']])
    mel.set_material_instance_scalar_parameter_value(mi, 'WornTileM', SIZE_M[st['Worn']])
    mel.set_material_instance_scalar_parameter_value(mi, 'DirtTileM', SIZE_M[st['Dirt']])
    mel.set_material_instance_scalar_parameter_value(mi, 'StoneTileM', SIZE_M[st['Stone']])
    for layer, nm in st.items():
        for suf in ('BC', 'N', 'R'):
            mel.set_material_instance_texture_parameter_value(mi, layer + suf, load(PH % (nm, suf)))
    mel.update_material_instance(mi)
    unreal.EditorAssetLibrary.save_loaded_asset(mi)
    print('instance', name, st)
print('done')
