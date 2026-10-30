"""Creates the road wear decal materials next to their textures (headless, any project):
  UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<this file>" -unattended -nullrhi
Before: import the 12 textures T_HTS_Decal_<Name>_A / _N into DEST (HtsWorldGen -Task=ImportAssets, kind texture).
Makes M_HTS_Decal_<Name>: blend mode Translucent FIRST, then the DeferredDecal domain (the other order fails to compile), colour + opacity from _A,
normal from _N (compression set to normal map, sRGB off), roughness from wear_decals_manifest.json. Writes a JSON check next to the manifest and
exits with an error when a material is missing or wrong."""
import unreal, json, os, sys

DEST = '/Game/HimalayanTruckSim/Roads/Accessories/Decals'
MAN = os.environ.get('HTS_DECAL_MANIFEST', 'D:/HimalayanTruckSim_UE/HimalayanTruckSim/Data/Furniture/RoadsideKit/wear_decals_manifest.json')
OUT = os.environ.get('HTS_DECAL_REPORT', 'D:/HimalayanTruckSim_UE/claude_temp/env_gap/ue/decal_materials_report.json')
lib = unreal.EditorAssetLibrary; mel = unreal.MaterialEditingLibrary
decals = json.load(open(MAN, encoding='utf-8'))['decals']
report = dict(made=[], kept=[], errors=[])

for name, d in decals.items():
    mpath = '%s/M_HTS_Decal_%s' % (DEST, name)
    ta = lib.load_asset('%s/T_HTS_Decal_%s_A' % (DEST, name)); tn = lib.load_asset('%s/T_HTS_Decal_%s_N' % (DEST, name))
    if not ta or not tn:
        report['errors'].append('%s: texture missing in %s' % (name, DEST)); continue
    tn.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_NORMALMAP); tn.set_editor_property('srgb', False); lib.save_loaded_asset(tn)
    if lib.does_asset_exist(mpath):
        m = lib.load_asset(mpath); report['kept'].append(name)
    else:
        m = unreal.AssetToolsHelpers.get_asset_tools().create_asset('M_HTS_Decal_' + name, DEST, unreal.Material, unreal.MaterialFactoryNew())
        m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
        m.set_editor_property('material_domain', unreal.MaterialDomain.MD_DEFERRED_DECAL)
        sa = mel.create_material_expression(m, unreal.MaterialExpressionTextureSample, -400, 0); sa.set_editor_property('texture', ta)
        sn = mel.create_material_expression(m, unreal.MaterialExpressionTextureSample, -400, 300); sn.set_editor_property('texture', tn)
        sn.set_editor_property('sampler_type', unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
        r = mel.create_material_expression(m, unreal.MaterialExpressionConstant, -400, 550); r.set_editor_property('r', d['roughness'])
        mel.connect_material_property(sa, 'RGB', unreal.MaterialProperty.MP_BASE_COLOR); mel.connect_material_property(sa, 'A', unreal.MaterialProperty.MP_OPACITY)
        mel.connect_material_property(sn, 'RGB', unreal.MaterialProperty.MP_NORMAL); mel.connect_material_property(r, '', unreal.MaterialProperty.MP_ROUGHNESS)
        mel.recompile_material(m); lib.save_loaded_asset(m); report['made'].append(name)
    dom, blend = m.get_editor_property('material_domain'), m.get_editor_property('blend_mode')
    nexpr = len([e for e in (mel.get_material_property_input_node(m, unreal.MaterialProperty.MP_BASE_COLOR), mel.get_material_property_input_node(m, unreal.MaterialProperty.MP_OPACITY), mel.get_material_property_input_node(m, unreal.MaterialProperty.MP_NORMAL)) if e])
    if dom != unreal.MaterialDomain.MD_DEFERRED_DECAL: report['errors'].append('%s: domain %s' % (name, dom))
    if blend != unreal.BlendMode.BLEND_TRANSLUCENT: report['errors'].append('%s: blend %s' % (name, blend))
    if nexpr != 3: report['errors'].append('%s: %d of colour / opacity / normal connected' % (name, nexpr))

json.dump(report, open(OUT, 'w'), indent=1)
unreal.log('DECAL MATERIALS made %d kept %d errors %d' % (len(report['made']), len(report['kept']), len(report['errors'])))
if report['errors']: unreal.log_error('DECAL MATERIALS: ' + '; '.join(report['errors']))
