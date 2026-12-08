"""Meshes for the corridor's trees. Run headless before ue_corridor_trees.py; running it again replaces what it made.
1. CHIR_01..05: the chir pines built from the producer's pictures (Tools/blender/make_chir_pine.py writes their FBX into claude_temp/pine/out), with 3 LODs, masked two-sided needles and a bark material.
2. Trees/Solid/<same names>: a copy of every corridor tree with one capsule round the trunk, used only for the trees beside a road. The shared meshes get no collision
   (the old Kumaon map places a million of them)."""
import json, os, unreal

PINE = 'D:/HimalayanTruckSim_UE/claude_temp/pine/out/'
DIR = '/Game/HimalayanTruckSim/Vegetation/Trees'
TEX = DIR + '/ChirPine'
SOLID = DIR + '/Solid'
SCREEN = [1.0, 0.4, 0.15]                       # LOD switch sizes: design values, about 25 m and 70 m for a 19 m tree
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
sme = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
if sme is None:                                   # a headless run has not loaded the module that owns the subsystem yet
    unreal.load_module('StaticMeshEditor')
    sme = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
if sme is None:
    raise RuntimeError('no StaticMeshEditorSubsystem: run in the full editor')
tools = unreal.AssetToolsHelpers.get_asset_tools()
stats = json.load(open(PINE + 'stats.json'))
for d in (TEX, SOLID):
    eal.make_directory(d)


def task(src, folder, name, options=None):
    t = unreal.AssetImportTask()
    for k, v in (('filename', src), ('destination_path', folder), ('destination_name', name), ('automated', True), ('replace_existing', True), ('save', True)):
        t.set_editor_property(k, v)
    if options:
        t.set_editor_property('options', options)
    tools.import_asset_tasks([t])
    a = unreal.load_asset('%s/%s' % (folder, name))
    if a is None:
        raise RuntimeError('import failed: ' + src)
    return a


needle_tex = task(PINE + 'T_ChirPine_Needle.png', TEX, 'T_ChirPine_Needle')
needle_tex.set_editor_property('do_scale_mips_for_alpha_coverage', True)          # else the needles thin away in the distance
needle_tex.set_editor_property('alpha_coverage_thresholds', unreal.Vector4(0.0, 0.0, 0.0, 0.3))
eal.save_loaded_asset(needle_tex)
bark_tex = task(PINE + 'T_ChirPine_Bark.png', TEX, 'T_ChirPine_Bark')


def material(name, tex, needles):
    path = TEX + '/' + name
    m = unreal.load_asset(path) if eal.does_asset_exist(path) else tools.create_asset(name, TEX, unreal.Material, unreal.MaterialFactoryNew())
    mel.delete_all_material_expressions(m)
    t = mel.create_material_expression(m, unreal.MaterialExpressionTextureSample, -700, 0)
    t.set_editor_property('texture', tex)
    tint = mel.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -700, 260)
    tint.set_editor_property('parameter_name', 'Tint')
    # measured against the reference photo: the generated needles are far brighter than a real crown
    tint.set_editor_property('default_value', unreal.LinearColor(0.46, 0.58, 0.43, 1.0) if needles else unreal.LinearColor(0.72, 0.72, 0.72, 1.0))
    col = mel.create_material_expression(m, unreal.MaterialExpressionMultiply, -400, 80)
    mel.connect_material_expressions(t, 'RGB', col, 'A')
    mel.connect_material_expressions(tint, '', col, 'B')
    grey = mel.create_material_expression(m, unreal.MaterialExpressionDesaturation, -280, 80)
    amount = mel.create_material_expression(m, unreal.MaterialExpressionConstant, -430, 190)
    amount.set_editor_property('r', 0.25 if needles else 0.55)              # chir bark is grey-brown outside, only the furrows are red
    mel.connect_material_expressions(col, '', grey, '')
    mel.connect_material_expressions(amount, '', grey, 'Fraction')
    mel.connect_material_property(grey, '', unreal.MaterialProperty.MP_BASE_COLOR)
    rough = mel.create_material_expression(m, unreal.MaterialExpressionConstant, -400, 300)
    rough.set_editor_property('r', 0.85)
    mel.connect_material_property(rough, '', unreal.MaterialProperty.MP_ROUGHNESS)
    spec = mel.create_material_expression(m, unreal.MaterialExpressionConstant, -400, 380)
    spec.set_editor_property('r', 0.15)
    mel.connect_material_property(spec, '', unreal.MaterialProperty.MP_SPECULAR)
    m.set_editor_property('used_with_instanced_static_meshes', True)
    if needles:
        m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_MASKED)
        m.set_editor_property('two_sided', True)
        m.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
        m.set_editor_property('opacity_mask_clip_value', 0.3)
        mel.connect_material_property(t, 'A', unreal.MaterialProperty.MP_OPACITY_MASK)
        through = mel.create_material_expression(m, unreal.MaterialExpressionMultiply, -150, 200)
        mel.connect_material_expressions(grey, '', through, 'A')
        through.set_editor_property('const_b', 0.5)
        mel.connect_material_property(through, '', unreal.MaterialProperty.MP_SUBSURFACE_COLOR)
        # keep the crown-shaped vertex normal on both faces: UE turns the normal round on a back face, multiplying by the sign turns it back
        up = mel.create_material_expression(m, unreal.MaterialExpressionConstant3Vector, -700, 450)
        up.set_editor_property('constant', unreal.LinearColor(0.0, 0.0, 1.0, 0.0))
        sign = mel.create_material_expression(m, unreal.MaterialExpressionTwoSidedSign, -700, 560)
        n = mel.create_material_expression(m, unreal.MaterialExpressionMultiply, -400, 480)
        mel.connect_material_expressions(up, '', n, 'A')
        mel.connect_material_expressions(sign, '', n, 'B')
        mel.connect_material_property(n, '', unreal.MaterialProperty.MP_NORMAL)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    return m


mats = {'M_ChirPine_Needle': material('M_ChirPine_Needle', needle_tex, True), 'M_ChirPine_Bark': material('M_ChirPine_Bark', bark_tex, False)}
if os.environ.get('HTS_PINE_MATERIALS_ONLY'):                                 # colour tuning without replacing the meshes the map holds
    unreal.log('HTS_PINE materials done')
    raise SystemExit

opt = unreal.FbxImportUI()
for k, v in (('import_mesh', True), ('import_as_skeletal', False), ('import_materials', False), ('import_textures', False), ('mesh_type_to_import', unreal.FBXImportType.FBXIT_STATIC_MESH)):
    opt.set_editor_property(k, v)
data = opt.static_mesh_import_data
for k, v in (('combine_meshes', True), ('auto_generate_collision', False), ('generate_lightmap_u_vs', False), ('normal_import_method', unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS), ('build_nanite', False)):
    data.set_editor_property(k, v)
for v in range(1, 6):
    name = 'CHIR_%02d' % v
    if eal.does_asset_exist(DIR + '/' + name):
        eal.delete_asset(DIR + '/' + name)
    m = task(PINE + name + '_LOD0.fbx', DIR, name, opt)
    for lod in (1, 2):
        if sme.import_lod(m, lod, PINE + '%s_LOD%d.fbx' % (name, lod)) != lod:
            raise RuntimeError('LOD %d of %s did not import' % (lod, name))
    for i, slot in enumerate(m.get_editor_property('static_materials')):
        key = str(slot.get_editor_property('material_slot_name'))
        if key not in mats:
            raise RuntimeError('unknown material slot %s on %s' % (key, name))
        m.set_material(i, mats[key])
    try:
        sme.set_lod_screen_sizes(m, SCREEN)
    except Exception as e:
        unreal.log_warning('HTS_PINE screen sizes not set: %s' % e)
    m.set_editor_property('support_ray_tracing', False)
    sme.remove_collisions(m)
    eal.save_loaded_asset(m)


def trunk_of(mesh):
    """Centre and radius (cm) of the trunk about 1 m up, from the mesh's own vertices: the median distance, so a stray low twig does not fatten it."""
    desc = mesh.get_static_mesh_description(0)
    pts = [desc.get_vertex_position(unreal.VertexID(i)) for i in range(desc.get_vertex_count())]
    low = min(p.z for p in pts)
    ring = [p for p in pts if 50.0 < p.z - low < 150.0] or [p for p in pts if p.z - low < 250.0]
    xs, ys = sorted(p.x for p in ring), sorted(p.y for p in ring)
    cx, cy = xs[len(xs) // 2], ys[len(ys) // 2]
    d = sorted(((p.x - cx) ** 2 + (p.y - cy) ** 2) ** 0.5 for p in ring)
    return cx, cy, min(60.0, max(8.0, d[len(d) // 2]))


names = ['BL_%02d' % i for i in range(1, 11)] + ['CO_Deodar_%02d' % i for i in range(1, 5)] + ['CO_Hemlock_%02d' % i for i in range(1, 4)] + ['CO_Spruce_Full_%02d' % i for i in range(1, 4)] + ['CO_Spruce_Half_%02d' % i for i in range(1, 3)] + ['CHIR_%02d' % i for i in range(1, 6)]
for name in names:
    src = unreal.load_asset(DIR + '/' + name)
    if src is None:
        raise RuntimeError('missing tree ' + name)
    if name.startswith('CHIR'):
        t = stats['trunk'][str(int(name[-2:]))]
        cx, cy, r = t[0] * 100.0, -t[1] * 100.0, t[2] * 100.0                # Blender y is UE -y
    else:
        cx, cy, r = trunk_of(src)
    dst = SOLID + '/' + name
    if eal.does_asset_exist(dst):
        eal.delete_asset(dst)
    m = eal.duplicate_asset(DIR + '/' + name, dst)
    sme.remove_collisions(m)
    sme.add_simple_collisions(m, unreal.ScriptCollisionShapeType.CAPSULE)    # makes the body setup; the shape is then set to the trunk
    body = m.get_editor_property('body_setup')
    geom = body.get_editor_property('agg_geom')
    cap = unreal.KSphylElem()
    cap.set_editor_property('center', unreal.Vector(cx, cy, 250.0))
    cap.set_editor_property('radius', r)
    cap.set_editor_property('length', 500.0 - 2.0 * r)                       # foot to 5 m native: higher than any truck once scaled
    geom.set_editor_property('sphyl_elems', [cap])
    geom.set_editor_property('box_elems', [])
    geom.set_editor_property('convex_elems', [])
    geom.set_editor_property('sphere_elems', [])
    body.set_editor_property('agg_geom', geom)
    body.set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
    eal.save_loaded_asset(m)
    b = m.get_bounding_box()
    g = m.get_editor_property('body_setup').get_editor_property('agg_geom')
    unreal.log('HTS_PINE %s height %.1f m, LODs %d, triangles %d/%d, trunk radius %.2f m, capsules %d, shared copy capsules %d' % (
        name, (b.max.z - b.min.z) / 100.0, m.get_num_lods(), m.get_num_triangles(0), m.get_num_triangles(m.get_num_lods() - 1), r / 100.0,
        len(g.get_editor_property('sphyl_elems')), sme.get_simple_collision_count(src)))
unreal.log('HTS_PINE done')
