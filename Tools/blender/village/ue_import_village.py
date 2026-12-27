"""Brings one prepared village house (claude_temp/asset_prep, skill game-asset-prep) into the project: textures, materials with rain and night light, the standing mesh and its falling pieces.
Run headless on a COPY of the project first (Docs/Rules 13), then test_ue_village.py; running it again replaces what it made.
HTS_PROP_DIR=<out folder> UnrealEditor-Cmd <copy>.uproject -run=pythonscript -script=<this file> -unattended -nullrhi -nosound

The glass sheet of the Blender build is not imported: Nanite draws no translucent surface, and the plate behind the panes is opaque, so the plate itself is the glass (dark and smooth by day, lit at night)."""
import os, sys
import unreal
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ue_village_common import *

eal, mel = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
P = unreal.MaterialProperty
WEATHER = '/Game/HimalayanTruckSim/Materials/Weather/MPC_HTS_Weather'


ENDS = {'.fbx': bytes.fromhex('f85a8c6adef5d97eece90ce3758f290b'), '.png': (b'IEND\xaeB`\x82', b'\xff\xd9')}     # the last bytes of a finished binary FBX and PNG (or JPEG: a download's own colour picture can be one under a .png name)


def whole(path):
    return open(path, 'rb').read().endswith(ENDS.get(os.path.splitext(path)[1].lower(), b''))


def files():
    """Everything the import needs, checked before anything is written."""
    need = ['%s/fbx/%s.fbx' % (SRC, n) for n in [ID + '_intact'] + PIECES['pieces']]
    lost = [f for f in need if not os.path.isfile(f)]
    if lost: raise RuntimeError('missing: ' + ', '.join(lost[:5]))
    cut = [f for f in need + [SRC + '/textures/' + t for t in os.listdir(SRC + '/textures')] if not whole(f)]
    if cut: raise RuntimeError('cut off or damaged: ' + ', '.join(cut[:5]))     # Unreal only logs a warning for these and keeps the mesh of the last import
    for s in MAN['materials']: material_of(s)
    for a in (WEATHER, INFRA + 'A', INFRA + 'N', INFRA + 'ORM'):
        if not eal.does_asset_exist(a): raise RuntimeError('missing in the project: ' + a)
    return need


def run_tasks(rows):
    tasks = []
    for src, folder, name, opt in rows:
        t = unreal.AssetImportTask()
        t.filename, t.destination_path, t.destination_name, t.automated, t.replace_existing, t.save = src, folder, name, True, True, False
        if opt: t.options = opt
        tasks.append(t)
    tools.import_asset_tasks(tasks)
    for t in tasks:
        if not eal.does_asset_exist(t.destination_path + '/' + t.destination_name): raise RuntimeError('not imported: ' + t.filename)


def textures():
    rows, d = [], SRC + '/textures/'
    for k, end in enumerate('CRN'): rows.append((d + 'T_HTS_%s_Body_%d.png' % (ID, k), FOLDER, 'T_HTS_%s_Body_%s' % (ID, end), None))
    for f in sorted(os.listdir(d)):
        if f.startswith('T_HTS_House_'): rows.append((d + f, SHARED, f[:-4], None))
    run_tasks(rows)
    for _, folder, name, _ in rows:
        t = unreal.load_asset(folder + '/' + name)
        kind = {'C': 'TC_DEFAULT', 'N': 'TC_NORMALMAP', 'R': 'TC_MASKS'}[name[-1]]
        t.set_editor_property('compression_settings', getattr(unreal.TextureCompressionSettings, kind))
        t.set_editor_property('srgb', name.endswith('_C'))
        if name.endswith('_N'): t.set_editor_property('flip_green_channel', True)     # Blender and glTF bake +Y, Unreal reads -Y
        eal.save_loaded_asset(t)


def node(m, cls, x, y, **props):
    e = mel.create_material_expression(m, cls, x, y)
    for k, v in props.items(): e.set_editor_property(k, v)
    return e


def master(path):
    folder, name = path.rsplit('/', 1)
    m = unreal.load_asset(path) if eal.does_asset_exist(path) else tools.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())
    while mel.get_num_material_expressions(m):                                # one call leaves some behind, and a stale weather call would count as hooked but be connected to nothing
        n = mel.get_num_material_expressions(m)
        mel.delete_all_material_expressions(m)
        if mel.get_num_material_expressions(m) == n: raise RuntimeError(path + ': the old nodes cannot be deleted')
    m.set_editor_property('used_with_nanite', True)
    m.set_editor_property('used_with_instanced_static_meshes', True)
    return m


def custom_in(name):
    i = unreal.CustomInput(); i.set_editor_property('input_name', name)
    return i


def surface():
    """Colour x painted dirt (vertex colour), normal, roughness (green) and metal (blue), wetted by the weather as natural ground: a rough wall keeps its roughness under the film and holds no puddles."""
    m = master(SURFACE)
    E, S = unreal, unreal.MaterialSamplerType
    tex = lambda n, y, default, st: node(m, E.MaterialExpressionTextureSampleParameter2D, -1100, y, parameter_name=n, texture=unreal.load_asset(default), sampler_type=st)
    c = tex('Color', -300, INFRA + 'A', S.SAMPLERTYPE_COLOR)
    n = tex('Normal', 0, INFRA + 'N', S.SAMPLERTYPE_NORMAL)
    r = tex('Rough', 300, INFRA + 'ORM', S.SAMPLERTYPE_MASKS)
    vc = node(m, E.MaterialExpressionVertexColor, -1100, -550)
    lin = node(m, E.MaterialExpressionPower, -850, -550, const_exponent=2.2)          # the FBX carries the colours sRGB-encoded and the mesh keeps them so
    mel.connect_material_expressions(vc, '', lin, 'Base')
    one = node(m, E.MaterialExpressionConstant3Vector, -850, -420, constant=unreal.LinearColor(1, 1, 1, 1))
    use = node(m, E.MaterialExpressionScalarParameter, -850, -320, parameter_name='VertexColour', default_value=1.0)
    lerp = node(m, E.MaterialExpressionLinearInterpolate, -650, -500)
    mel.connect_material_expressions(one, '', lerp, 'A'); mel.connect_material_expressions(lin, '', lerp, 'B'); mel.connect_material_expressions(use, '', lerp, 'Alpha')
    mul = node(m, E.MaterialExpressionMultiply, -450, -350)
    mel.connect_material_expressions(c, 'RGB', mul, 'A'); mel.connect_material_expressions(lerp, '', mul, 'B')
    metal = node(m, E.MaterialExpressionScalarParameter, -650, 450, parameter_name='Metal', default_value=0.0)
    mm = node(m, E.MaterialExpressionMultiply, -450, 400)
    mel.connect_material_expressions(r, 'B', mm, 'A'); mel.connect_material_expressions(metal, '', mm, 'B')
    # a grain of a tiling picture over the generated one, which has only 72 px per metre; the far mips are flat, so it is seen up close only
    uv = node(m, E.MaterialExpressionTextureCoordinate, -1500, 700); tile = node(m, E.MaterialExpressionScalarParameter, -1500, 800, parameter_name='GrainTile', default_value=14.0)
    guv = node(m, E.MaterialExpressionMultiply, -1300, 750); mel.connect_material_expressions(uv, '', guv, 'A'); mel.connect_material_expressions(tile, '', guv, 'B')
    gc, gn = tex('GrainColor', 650, INFRA + 'A', S.SAMPLERTYPE_COLOR), tex('GrainNormal', 900, INFRA + 'N', S.SAMPLERTYPE_NORMAL)
    for g in (gc, gn): mel.connect_material_expressions(guv, '', g, 'UVs')
    k = node(m, E.MaterialExpressionCustom, -700, 700, code='return Base * max(0.2, 1 + (dot(Grain, float3(0.2126, 0.7152, 0.0722)) / max(Mean, 0.01) - 1) * Amount);',
             output_type=E.CustomMaterialOutputType.CMOT_FLOAT3, inputs=[custom_in(i) for i in ('Base', 'Grain', 'Mean', 'Amount')])
    kn = node(m, E.MaterialExpressionCustom, -700, 950, code='return normalize(float3(Base.xy + Grain.xy * Amount, Base.z));', output_type=E.CustomMaterialOutputType.CMOT_FLOAT3, inputs=[custom_in(i) for i in ('Base', 'Grain', 'Amount')])
    mean, amount = node(m, E.MaterialExpressionScalarParameter, -1100, 1150, parameter_name='GrainMean', default_value=0.69), node(m, E.MaterialExpressionScalarParameter, -1100, 1250, parameter_name='GrainColorAmount', default_value=2.5)
    bump = node(m, E.MaterialExpressionScalarParameter, -1100, 1350, parameter_name='GrainNormalAmount', default_value=0.8)
    for a, to, pin in ((mul, k, 'Base'), (mean, k, 'Mean'), (amount, k, 'Amount'), (bump, kn, 'Amount')): mel.connect_material_expressions(a, '', to, pin)
    for a, to, pin in ((gc, k, 'Grain'), (n, kn, 'Base'), (gn, kn, 'Grain')): mel.connect_material_expressions(a, 'RGB', to, pin)
    col, nor = (node(m, E.MaterialExpressionStaticSwitchParameter, -450, y, parameter_name='Grain', default_value=False) for y in (700, 950))
    mel.connect_material_expressions(k, '', col, 'True'); mel.connect_material_expressions(mul, '', col, 'False')
    mel.connect_material_expressions(kn, '', nor, 'True'); mel.connect_material_expressions(n, 'RGB', nor, 'False')
    mel.connect_material_property(col, '', P.MP_BASE_COLOR); mel.connect_material_property(nor, '', P.MP_NORMAL)
    # a window that is only a picture (curtain, bars, frame): the room's light comes through it at night, so bright cloth glows and iron bars stay dark
    tint = node(m, E.MaterialExpressionVectorParameter, -700, 1500, parameter_name='Light', default_value=unreal.LinearColor(1, 1, 1, 1))
    through = node(m, E.MaterialExpressionScalarParameter, -700, 1700, parameter_name='GlowNits', default_value=1.5)
    g1, g2, g3 = (node(m, E.MaterialExpressionMultiply, -450 + 150 * k, 1500) for k in range(3))
    for a, to, pin in ((mul, g1, 'A'), (tint, g1, 'B'), (g1, g2, 'A'), (through, g2, 'B'), (g2, g3, 'A'), (night(m, -700, 1850), g3, 'B')): mel.connect_material_expressions(a, '', to, pin)
    glow = node(m, E.MaterialExpressionStaticSwitchParameter, 150, 1500, parameter_name='Glow', default_value=False)
    mel.connect_material_expressions(g3, '', glow, 'True'); mel.connect_material_expressions(node(m, E.MaterialExpressionConstant3Vector, 0, 1650), '', glow, 'False')
    mel.connect_material_property(glow, '', P.MP_EMISSIVE_COLOR)
    more = node(m, E.MaterialExpressionScalarParameter, -650, 250, parameter_name='RoughMore', default_value=0.0)
    ra, rs = node(m, E.MaterialExpressionAdd, -450, 200), node(m, E.MaterialExpressionSaturate, -300, 200)
    mel.connect_material_expressions(r, 'G', ra, 'A'); mel.connect_material_expressions(more, '', ra, 'B'); mel.connect_material_expressions(ra, '', rs, '')
    mel.connect_material_property(rs, '', P.MP_ROUGHNESS); mel.connect_material_property(mm, '', P.MP_METALLIC)
    mel.recompile_material(m); eal.save_loaded_asset(m)
    report = unreal.HtsWeatherAssets.hook_weather_surface_by_path(SURFACE, True, True)
    unreal.log('HTS_VILLAGE ' + report)
    if ': hooked' not in report: raise RuntimeError(report)
    # rain (and snow) only where the point lies open: the alpha of the vertex colour, painted in Blender (house_keep.shelter); a mesh without colours has 1
    call = mel.get_material_property_input_node(m, P.MP_BASE_COLOR); half = node(m, E.MaterialExpressionConstant, 200, 500, r=0.5)
    for k, (dry, pin, prop) in enumerate(((col, 'BaseColor', P.MP_BASE_COLOR), (rs, 'Roughness', P.MP_ROUGHNESS), (half, 'Specular', P.MP_SPECULAR))[:3 if '(Specular fed)' in report else 2]):      # the saved weather function of 31 Oct has no Specular output yet
        mix = node(m, E.MaterialExpressionLinearInterpolate, 500, 200 * k)
        if not (mel.connect_material_expressions(dry, '', mix, 'A') and mel.connect_material_expressions(call, pin, mix, 'B') and mel.connect_material_expressions(vc, 'A', mix, 'Alpha') and mel.connect_material_property(mix, '', prop)):
            raise RuntimeError('the shelter is not connected: ' + pin)
    mel.recompile_material(m); eal.save_loaded_asset(m)
    return m


def night(m, x, y):
    """0 by day, 1 at night: the weather's Darkness from 0.4 to 0.6 (the sun 1 to 3 degrees under the horizon)."""
    E = unreal
    d = node(m, E.MaterialExpressionCollectionParameter, x, y, collection=unreal.load_asset(WEATHER), parameter_name='Darkness')
    lo, hi = node(m, E.MaterialExpressionConstant, x, y + 120, r=0.4), node(m, E.MaterialExpressionConstant, x, y + 200, r=0.6)
    s = node(m, E.MaterialExpressionSmoothStep, x + 250, y + 50)
    mel.connect_material_expressions(lo, '', s, 'Min'); mel.connect_material_expressions(hi, '', s, 'Max'); mel.connect_material_expressions(d, '', s, 'Value')
    return s


def window():
    """A pane: dark and smooth by day; at night the lit room behind it, in cd/m2, switched by the weather's Darkness (0.4 to 0.6: the sun 1 to 3 degrees under the horizon)."""
    m = master(WINDOW)
    E = unreal
    s = night(m, -1000, 0)
    col = node(m, E.MaterialExpressionVectorParameter, -750, -250, parameter_name='Light', default_value=unreal.LinearColor(1, 1, 1, 1))
    nits = node(m, E.MaterialExpressionScalarParameter, -750, -60, parameter_name='Nits', default_value=0.4)
    a, b = node(m, E.MaterialExpressionMultiply, -500, -150), node(m, E.MaterialExpressionMultiply, -300, -50)
    mel.connect_material_expressions(col, '', a, 'A'); mel.connect_material_expressions(nits, '', a, 'B')
    mel.connect_material_expressions(a, '', b, 'A'); mel.connect_material_expressions(s, '', b, 'B')
    vc, lin, c = node(m, E.MaterialExpressionVertexColor, -750, 250), node(m, E.MaterialExpressionPower, -500, 250, const_exponent=2.2), node(m, E.MaterialExpressionMultiply, -150, 50)
    mel.connect_material_expressions(vc, '', lin, 'Base'); mel.connect_material_expressions(b, '', c, 'A'); mel.connect_material_expressions(lin, '', c, 'B')     # painted in Blender: bright round the bulb, darker to the corners
    mel.connect_material_property(c, '', P.MP_EMISSIVE_COLOR)
    mel.connect_material_property(node(m, E.MaterialExpressionConstant3Vector, -300, -300, constant=unreal.LinearColor(0.03, 0.03, 0.035, 1)), '', P.MP_BASE_COLOR)
    mel.connect_material_property(node(m, E.MaterialExpressionConstant, -300, 150, r=0.08), '', P.MP_ROUGHNESS)
    mel.recompile_material(m); eal.save_loaded_asset(m)
    return m


def instance(path, parent, tex=(), scalars=(), colour=None, grain=False, glow=False):
    folder, name = path.rsplit('/', 1)
    mi = unreal.load_asset(path) if eal.does_asset_exist(path) else tools.create_asset(name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, parent)
    for k, v in tex:
        t = unreal.load_asset(v)
        if t is None: raise RuntimeError('no texture ' + v)
        mel.set_material_instance_texture_parameter_value(mi, k, t)
    for k, v in scalars: mel.set_material_instance_scalar_parameter_value(mi, k, v)
    if colour: mel.set_material_instance_vector_parameter_value(mi, 'Light', colour)
    if parent.get_name() == SURFACE.rsplit('/', 1)[1]:
        for k, v in (('Grain', grain), ('Glow', glow)): mel.set_material_instance_static_switch_parameter_value(mi, k, v)
    mel.update_material_instance(mi); eal.save_loaded_asset(mi)


def light(r, g, b):
    y = 0.2126 * r + 0.7152 * g + 0.0722 * b                                  # luminance 1, so Nits is the brightness of the pane
    return unreal.LinearColor(r / y, g / y, b / y, 1)


def materials():
    s, w = surface(), window()
    t = FOLDER + '/T_HTS_' + ID + '_Body_'
    body = lambda slot, **k: instance(material_of(slot), s, [('Color', t + 'C'), ('Normal', t + 'N'), ('Rough', t + 'R'), ('GrainColor', SHARED + '/T_HTS_House_Plaster_C'), ('GrainNormal', SHARED + '/T_HTS_House_Plaster_N')], [('Metal', 1.0), ('VertexColour', 0.0), ('RoughMore', 0.27)], grain=True, **k)     # the generated picture has one roughness for all, 0.58: the old roof went white in the noon sun; weathered tin, plaster and stone are near 0.85
    body('_Body')
    if any(n.endswith('_Pane') for n in MAN['materials']): body('_Pane', glow=True, colour=light(1.0, 0.55, 0.2))
    for key in ('Plaster', 'Stone', 'Wood'):
        t = SHARED + '/T_HTS_House_' + key + '_'
        instance(material_of('M_HTS_House_' + key), s, [('Color', t + 'C'), ('Normal', t + 'N'), ('Rough', t + 'R')])
    instance(material_of('M_HTS_Infra_Metal'), s, [('Color', INFRA + 'A'), ('Normal', INFRA + 'N'), ('Rough', INFRA + 'ORM')])            # the window bars: painted iron, bare metal glints in dots from the road
    instance(material_of('M_HTS_Infra_Lamp_Amber'), w, colour=light(1.0, 0.40, 0.09))            # a 2700 K bulb
    instance(material_of('M_HTS_Infra_Lamp_White'), w, scalars=[('Nits', 5.0)], colour=light(1.0, 0.95, 0.85))            # the veranda lamp, a white tube: brighter than a lit room


def meshes(need):
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')     # Interchange ignores these options (HtsImportAssetsCommand.cpp)
    o = unreal.FbxImportUI()
    o.import_mesh, o.import_as_skeletal, o.import_materials, o.import_textures, o.automated_import_should_detect_type = True, False, False, False, False
    o.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    d = o.static_mesh_import_data
    d.combine_meshes, d.auto_generate_collision, d.one_convex_hull_per_ucx, d.generate_lightmap_u_vs, d.build_nanite = True, False, True, False, True
    d.vertex_color_import_option = unreal.VertexColorImportOption.REPLACE
    run_tasks([(f, FOLDER, os.path.basename(f)[:-4], o) for f in need])
    for f in need:
        m = unreal.load_asset(FOLDER + '/' + os.path.basename(f)[:-4])
        for i, s in enumerate(m.static_materials): m.set_material(i, unreal.load_asset(material_of(str(s.material_slot_name))))
        eal.save_loaded_asset(m)


need = files()
textures(); materials(); meshes(need)
unreal.log('HTS_VILLAGE_IMPORT OK %s: %d meshes' % (ID, len(need)))
