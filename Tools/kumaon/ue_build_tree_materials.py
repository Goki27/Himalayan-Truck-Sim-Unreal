"""Builds the vegetation materials the forest graph uses (run inside the editor, any map):
  /Game/HimalayanTruckSim/Vegetation/M_HTS_BroadleafLeaf
      The leaf material of the Desktop_Trees_60 pack (every tree of that pack is an autumn maple, red-orange). Same masked two-sided foliage
      setup and the same leaf texture, but the colour comes from the leaf luminance times a green tint that is picked PER INSTANCE
      (PerInstanceRandom: deep green -> fresh green for most trees, yellow-olive for about one in seven), so one mesh never reads as a copy.
      Parameters the artist can change: TintDeep, TintFresh, TintYellow (linear colours), Brightness, Autumn (0 = summer green, 1 = the
      pack's own red-orange autumn leaves; the producer's rainy-autumn look is one slider away).
  /Game/HimalayanTruckSim/Vegetation/MI_HTS_<spruce>_leaf  (one per spruce mesh of the forest graph)
      The spruce leaf instance of the PN pack with a cooler, darker needle colour (Leaf Tint, Leaf Brightness): the pack's own green reads yellow-olive in the
      warm Himalayan sun; deodar / fir / blue pine are blue-green.
Usage: python Tools/kumaon/ue_run.py Tools/kumaon/ue_build_tree_materials.py
"""
import unreal

SRC = '/Game/ThirdParty/Desktop_Trees_60/Materials/M_Trees60_Leaf'
DIR = '/Game/HimalayanTruckSim/Vegetation'
DST = DIR + '/M_HTS_BroadleafLeaf'

eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
eal.make_directory(DIR)
src = unreal.load_asset(SRC)
src_tex = mel.get_material_property_input_node(src, unreal.MaterialProperty.MP_BASE_COLOR)
if src_tex is None or src_tex.get_class().get_name() != 'MaterialExpressionTextureSample':
    raise RuntimeError('the pack leaf material has no texture sample on its base colour')
src_rough = mel.get_material_property_input_node(src, unreal.MaterialProperty.MP_ROUGHNESS)
if eal.does_asset_exist(DST):                          # rebuilt in place (the forest graph and its generated trees keep pointing at the asset)
    mat = unreal.load_asset(DST)
    for _ in range(20):                                # (one call removes only part of the nodes)
        if mel.get_num_material_expressions(mat) == 0: break
        mel.delete_all_material_expressions(mat)
else:
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset('M_HTS_BroadleafLeaf', DIR, unreal.Material, unreal.MaterialFactoryNew())
for prop in ('blend_mode', 'shading_model', 'two_sided', 'opacity_mask_clip_value'):      # masked, two sided foliage, as the pack's own
    mat.set_editor_property(prop, src.get_editor_property(prop))
tex = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -1700, 0)
tex.set_editor_property('texture', src_tex.get_editor_property('texture'))
tex.set_editor_property('sampler_type', src_tex.get_editor_property('sampler_type'))
rough = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -300, 500)
rough.set_editor_property('r', src_rough.get_editor_property('r') if src_rough is not None else 0.8)
if not mel.connect_material_property(tex, 'A', unreal.MaterialProperty.MP_OPACITY_MASK):
    raise RuntimeError('opacity mask not connected')
mel.connect_material_property(rough, '', unreal.MaterialProperty.MP_ROUGHNESS)


def node(cls, x, y):
    return mel.create_material_expression(mat, cls, x, y)


def link(a, ao, b, bi):
    if not mel.connect_material_expressions(a, ao, b, bi):
        raise RuntimeError('cannot connect %s.%s -> %s.%s' % (a.get_name(), ao, b.get_name(), bi))


def vec(name, rgb, x, y):
    n = node(unreal.MaterialExpressionVectorParameter, x, y)
    n.set_editor_property('parameter_name', name)
    n.set_editor_property('default_value', unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
    return n


def scal(name, v, x, y):
    n = node(unreal.MaterialExpressionScalarParameter, x, y)
    n.set_editor_property('parameter_name', name)
    n.set_editor_property('default_value', v)
    return n


def const(v, x, y):
    n = node(unreal.MaterialExpressionConstant, x, y)
    n.set_editor_property('r', v)
    return n


# leaf luminance (the texture carries the autumn colour, only its light / dark pattern is kept)
lumw = node(unreal.MaterialExpressionConstant3Vector, -1400, -200)
lumw.set_editor_property('constant', unreal.LinearColor(0.30, 0.59, 0.11, 0.0))
dot = node(unreal.MaterialExpressionDotProduct, -1150, -150)
link(tex, 'RGB', dot, 'A'); link(lumw, '', dot, 'B')
bright = scal('Brightness', 1.35, -1150, -40)
lum = node(unreal.MaterialExpressionMultiply, -950, -120)
link(dot, '', lum, 'A'); link(bright, '', lum, 'B')

# the tint per instance
rnd = node(unreal.MaterialExpressionPerInstanceRandom, -1400, 150)
c125 = const(1.25, -1400, 260)
t1m = node(unreal.MaterialExpressionMultiply, -1200, 180)
link(rnd, '', t1m, 'A'); link(c125, '', t1m, 'B')
t1 = node(unreal.MaterialExpressionSaturate, -1000, 180)
link(t1m, '', t1, '')
deep = vec('TintDeep', (0.050, 0.165, 0.030), -1000, 320)
fresh = vec('TintFresh', (0.190, 0.350, 0.060), -1000, 440)
yellow = vec('TintYellow', (0.400, 0.340, 0.060), -1000, 560)
lab = node(unreal.MaterialExpressionLinearInterpolate, -750, 300)
link(deep, '', lab, 'A'); link(fresh, '', lab, 'B'); link(t1, '', lab, 'Alpha')
c085 = const(0.85, -1200, 330)
t2s = node(unreal.MaterialExpressionSubtract, -1000, 650)
link(rnd, '', t2s, 'A'); link(c085, '', t2s, 'B')
c667 = const(6.6667, -1200, 700)
t2m = node(unreal.MaterialExpressionMultiply, -800, 650)
link(t2s, '', t2m, 'A'); link(c667, '', t2m, 'B')
t2 = node(unreal.MaterialExpressionSaturate, -600, 650)
link(t2m, '', t2, '')
tint = node(unreal.MaterialExpressionLinearInterpolate, -450, 400)
link(lab, '', tint, 'A'); link(yellow, '', tint, 'B'); link(t2, '', tint, 'Alpha')

# summer colour = tint x leaf luminance; Autumn blends the pack's own texture colour back in
summer = node(unreal.MaterialExpressionMultiply, -250, 100)
link(tint, '', summer, 'A'); link(lum, '', summer, 'B')
autumn = scal('Autumn', 0.0, -250, 300)
final = node(unreal.MaterialExpressionLinearInterpolate, -50, 150)
link(summer, '', final, 'A'); link(tex, 'RGB', final, 'B'); link(autumn, '', final, 'Alpha')

if not mel.connect_material_property(final, '', unreal.MaterialProperty.MP_BASE_COLOR):
    raise RuntimeError('base colour not connected')
mel.connect_material_property(final, '', unreal.MaterialProperty.MP_SUBSURFACE_COLOR)
mat.set_editor_property('used_with_instanced_static_meshes', True)
mel.recompile_material(mat)
eal.save_loaded_asset(mat)
print('material ready', DST, 'expressions', mel.get_num_material_expressions(mat),
      'vectors', [str(n) for n in mel.get_vector_parameter_names(mat)], 'scalars', [str(n) for n in mel.get_scalar_parameter_names(mat)])


# ---- spruce needles: a cooler, darker tint per spruce mesh (instances of the pack's own leaf instances) ----
SPRUCE_MESHES = ['/Game/ThirdParty/PN_interactiveSpruceForest/Meshes/full/high/spruce_full_01', '/Game/ThirdParty/PN_interactiveSpruceForest/Meshes/full/high/spruce_full_02',
                 '/Game/ThirdParty/PN_interactiveSpruceForest/Meshes/full/high/spruce_full_03', '/Game/ThirdParty/PN_interactiveSpruceForest/Meshes/half/high/spruce_half_01',
                 '/Game/ThirdParty/PN_interactiveSpruceForest/Meshes/half/high/spruce_half_02']
NEEDLE_TINT = unreal.LinearColor(0.78, 0.92, 0.82, 1.0)
NEEDLE_BRIGHTNESS = 1.15
for mp in SPRUCE_MESHES:
    mesh = unreal.load_asset(mp)
    leaf = None
    for sm in mesh.get_editor_property('static_materials'):
        mi = sm.get_editor_property('material_interface')
        if mi is not None and mi.get_name().endswith('_leaf'): leaf = mi
    if leaf is None:
        print('no leaf slot on', mp); continue
    dst = '%s/MI_HTS_%s_leaf' % (DIR, mesh.get_name())
    if not eal.does_asset_exist(dst):                                  # never delete and recreate: the tree meshes of the forest reference this asset (a deleted reference renders as the grey default material)
        eal.duplicate_asset(leaf.get_path_name().split('.')[0], dst)
    new = unreal.load_asset(dst)
    mel.set_material_instance_vector_parameter_value(new, 'Leaf Tint', NEEDLE_TINT)
    mel.set_material_instance_scalar_parameter_value(new, 'Leaf Brightness', NEEDLE_BRIGHTNESS)
    mel.update_material_instance(new)
    eal.save_loaded_asset(new)
    print('needle instance', dst)
