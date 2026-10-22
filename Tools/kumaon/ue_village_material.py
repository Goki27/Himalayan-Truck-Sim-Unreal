"""The village material: one master material with the colour of every house in per-instance custom data, one material instance per mesh slot, Nanite on every village mesh (Kumaon map need not be open):
    python Tools/kumaon/ue_run.py Tools/kumaon/ue_village_material.py
M_HTS_Village (/Game/HimalayanTruckSim/Indian/Village):
  parameters  BaseColorMap, NormalMap (the textures of the pack), WallMode (0 pale walls take the tint, 1 the blue / green walls turn their hue, 2 untouched: roofs, shops with painted signs)
  per instance custom data (the buildings stage writes it, HtsBuildingLibrary puts it into the instances): 0 r, 1 g, 2 b (wall tint), 3 hue shift (turns), 4 brightness, 5 age (0 new .. 1 weathered)
MI_HTS_Village_<mesh>[_<slot>] takes the textures of the legacy FBX material of the slot and the wall mode of the kit (Data/Regions/<region>/building_kits.json, wall_mode).
Every village mesh gets Nanite (the pack's meshes are 18,000 triangles and more), no collision, no ray tracing geometry (the villages are far away and numerous)."""
import json, os, unreal

ROOT = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim'
DST = '/Game/HimalayanTruckSim/Indian/Village'
MASTER = DST + '/M_HTS_Village'
REGION = 'uttarakhand'
args_file = ROOT + '/Data/Generated/ue_villages_args.json'
if os.path.exists(args_file): REGION = json.load(open(args_file)).get('region', REGION)

mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()

HLSL = r"""
float3 c = saturate(Base);
float mx = max(c.r, max(c.g, c.b));
float mn = min(c.r, min(c.g, c.b));
float d = mx - mn + 1e-5;
float sat = (mx - mn) / max(mx, 1e-4);
float h = 0.0;
if (mx == c.r) h = frac(((c.g - c.b) / d) / 6.0 + 1.0);
else if (mx == c.g) h = ((c.b - c.r) / d + 2.0) / 6.0;
else h = ((c.r - c.g) / d + 4.0) / 6.0;
float lum = dot(c, float3(0.299, 0.587, 0.114));
float3 tint = float3(Tr, Tg, Tb);
float3 outc = c;
if (Mode < 0.5)
{
    // pale walls (low saturation, bright) take the tint; roofs, wood and trim stay
    float mask = saturate((0.30 - sat) / 0.15) * saturate((lum - 0.40) / 0.2);
    outc = lerp(c, c * tint, mask);
}
else if (Mode < 1.5)
{
    // blue and green walls (hue 0.34 .. 0.74): turn the hue, fade it to paint, then the neutral tint
    float mask = saturate((sat - 0.10) / 0.15) * smoothstep(0.30, 0.38, h) * (1.0 - smoothstep(0.70, 0.78, h));
    float3 k = float3(0.57735, 0.57735, 0.57735);
    float a = 6.2831853 * Hue;
    float3 rot = c * cos(a) + cross(k, c) * sin(a) + k * dot(k, c) * (1.0 - cos(a));
    // faded paint, not a saturated tin: half of the colour is taken out and the rest lifted towards chalk
    float3 r = saturate(rot);
    float lr = dot(r, float3(0.299, 0.587, 0.114));
    r = lerp(float3(lr, lr, lr), r, 0.55);
    r = lerp(r, float3(1.0, 1.0, 1.0), 0.12);
    outc = lerp(c, r * tint, mask);
}
outc *= Bright;
float l2 = dot(outc, float3(0.299, 0.587, 0.114));
outc = lerp(outc, float3(l2, l2, l2) * 0.85, Age * 0.25) * lerp(1.0, 0.72, Age);
return outc;
"""


def build_master():
    if eal.does_asset_exist(MASTER):
        eal.delete_asset(MASTER)
    mat = at.create_asset('M_HTS_Village', DST, unreal.Material, unreal.MaterialFactoryNew())
    def node(cls, x, y):
        return mel.create_material_expression(mat, cls, x, y)
    flat_n = unreal.load_asset('/Engine/EngineMaterials/DefaultNormal')
    white = unreal.load_asset('/Engine/EngineResources/WhiteSquareTexture') or unreal.load_asset('/Engine/EngineResources/DefaultTexture')
    tex = node(unreal.MaterialExpressionTextureSampleParameter2D, -1200, -300)
    tex.set_editor_property('parameter_name', 'BaseColorMap'); tex.set_editor_property('texture', white)
    nrm = node(unreal.MaterialExpressionTextureSampleParameter2D, -1200, 100)
    nrm.set_editor_property('parameter_name', 'NormalMap'); nrm.set_editor_property('texture', flat_n)
    nrm.set_editor_property('sampler_type', unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    mode = node(unreal.MaterialExpressionScalarParameter, -1200, 500)
    mode.set_editor_property('parameter_name', 'WallMode'); mode.set_editor_property('default_value', 2.0)
    defaults = [1.0, 1.0, 1.0, 0.0, 1.0, 0.0]
    data = []
    for i, dflt in enumerate(defaults):
        n = node(unreal.MaterialExpressionPerInstanceCustomData, -1200, 700 + 120 * i)
        n.set_editor_property('data_index', i); n.set_editor_property('const_default_value', dflt)
        data.append(n)
    cust = node(unreal.MaterialExpressionCustom, -600, -100)
    cust.set_editor_property('description', 'VillageColor')
    cust.set_editor_property('code', HLSL)
    cust.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    names = ['Base', 'Tr', 'Tg', 'Tb', 'Hue', 'Bright', 'Age', 'Mode']
    ins = []
    for nm in names:
        ci = unreal.CustomInput(); ci.set_editor_property('input_name', nm); ins.append(ci)
    cust.set_editor_property('inputs', ins)
    mel.connect_material_expressions(tex, 'RGB', cust, 'Base')
    for nm, nd in zip(['Tr', 'Tg', 'Tb', 'Hue', 'Bright', 'Age'], data):
        mel.connect_material_expressions(nd, '', cust, nm)
    mel.connect_material_expressions(mode, '', cust, 'Mode')
    mel.connect_material_property(cust, '', unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(nrm, 'RGB', unreal.MaterialProperty.MP_NORMAL)
    rough = node(unreal.MaterialExpressionConstant, -600, 300); rough.set_editor_property('r', 0.86)
    mel.connect_material_property(rough, '', unreal.MaterialProperty.MP_ROUGHNESS)
    spec = node(unreal.MaterialExpressionConstant, -600, 400); spec.set_editor_property('r', 0.28)
    mel.connect_material_property(spec, '', unreal.MaterialProperty.MP_SPECULAR)
    for flag in ('used_with_instanced_static_meshes', 'used_with_nanite'):
        try: mat.set_editor_property(flag, True)
        except Exception as e: print('flag', flag, 'not set:', e)
    mel.recompile_material(mat)
    eal.save_loaded_asset(mat)
    print('master material built:', MASTER)
    return mat


def main():
    kits = {}
    kp = ROOT + '/Data/Regions/%s/building_kits.json' % REGION
    if os.path.exists(kp):
        for k in json.load(open(kp))['kits']: kits[k['mesh']] = k
    mat = build_master()
    names = ['SM_IN_House_Plains_A', 'SM_IN_House_Village_B', 'SM_IN_House_Village_C', 'SM_IN_Shop_A', 'SM_IN_Shop_Kirana_A', 'SM_IN_Shop_TeaStall_A', 'SM_IN_Shop_TinShed_A']
    for nm in names:
        mesh = unreal.load_asset(DST + '/' + nm)
        if not isinstance(mesh, unreal.StaticMesh):
            print('no mesh', nm); continue
        mode_of_kit = float(kits.get(nm, {}).get('wall_mode', 2))
        for i, sm in enumerate(mesh.static_materials):
            old = sm.material_interface
            if old is None: continue
            if old.get_class().get_name() == 'MaterialInstanceConstant' and old.get_path_name().split('.')[0].split('/')[-1].startswith('MI_HTS_Village'):
                # already ours: the textures live in it
                src = old
            else:
                src = old
            base_tex = mel.get_material_instance_texture_parameter_value(src, 'BaseColorMap') if hasattr(mel, 'get_material_instance_texture_parameter_value') else None
            diff = None; nrm_t = None
            try:
                diff = mel.get_material_instance_texture_parameter_value(src, 'DiffuseColorMap')
                nrm_t = mel.get_material_instance_texture_parameter_value(src, 'NormalMap')
            except Exception as e:
                print('texture read failed', nm, i, e)
            if diff is None or diff.get_path_name().startswith('/Engine/'):
                diff = base_tex
            mi_name = 'MI_HTS_Village_%s_%d' % (nm.replace('SM_IN_', ''), i)
            if eal.does_asset_exist(DST + '/' + mi_name): eal.delete_asset(DST + '/' + mi_name)
            mi = at.create_asset(mi_name, DST, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
            mi.set_editor_property('parent', mat)
            if diff is not None and not diff.get_path_name().startswith('/Engine/'):
                mel.set_material_instance_texture_parameter_value(mi, 'BaseColorMap', diff)
            if nrm_t is not None and not nrm_t.get_path_name().startswith('/Engine/'):
                mel.set_material_instance_texture_parameter_value(mi, 'NormalMap', nrm_t)
                try: nrm_t.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_NORMALMAP)
                except Exception: pass
            mode = mode_of_kit if i == 0 else 2.0                       # the second slot of a mesh is a sign, a door, glass: untouched
            mel.set_material_instance_scalar_parameter_value(mi, 'WallMode', mode)
            mel.update_material_instance(mi)
            mesh.set_material(i, mi)
            eal.save_loaded_asset(mi)
            print('%-26s slot %d  %-30s wall mode %.0f  colour %s normal %s' % (nm, i, mi_name, mode, diff.get_name() if diff else None, nrm_t.get_name() if nrm_t else None))
        # Nanite, no collision, no ray tracing geometry
        ns = mesh.get_editor_property('nanite_settings')
        ns.set_editor_property('enabled', True)
        sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
        sub.set_nanite_settings(mesh, ns, True)                       # builds the Nanite data
        try: mesh.set_editor_property('support_ray_tracing', False)
        except Exception: pass
        eal.save_loaded_asset(mesh)
        print('%-26s nanite %s' % (nm, mesh.get_editor_property('nanite_settings').get_editor_property('enabled')))


main()
