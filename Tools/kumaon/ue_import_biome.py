"""Imports the two landscape-wide masks of a region as linear BC7 textures with a mip chain (the landscape material reads them over the whole map), never streamed:
  Data/Generated/<region>/kumaon_biome.png  -> /Game/HimalayanTruckSim/Data/Kumaon/T_HTS_KumaonBiome   (R conifer, G broadleaf, B undergrowth, A allowed)
  Data/Generated/<region>/kumaon_ground.png -> /Game/HimalayanTruckSim/Data/Kumaon/T_HTS_KumaonGround  (R road edge distance, G farmland, B built-up, A bare + cuts)
Run inside the editor."""
import json, os, unreal
GEN = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim/Data/Generated'
_reg = GEN + '/ue_region.json'                     # {"region": "uttarakhand"}: the biome of that region folder (none: the Kumaon file)
if os.path.exists(_reg): GEN = GEN + '/' + json.load(open(_reg))['region']
DST = '/Game/HimalayanTruckSim/Data/Kumaon'
JOBS = [('kumaon_biome.png', 'T_HTS_KumaonBiome'), ('kumaon_ground.png', 'T_HTS_KumaonGround')]
for png, name in JOBS:
    src = GEN + '/' + png
    if not os.path.exists(src):
        print('missing', src); continue
    task = unreal.AssetImportTask()
    task.set_editor_property('filename', src)
    task.set_editor_property('destination_path', DST)
    task.set_editor_property('destination_name', name)
    task.set_editor_property('replace_existing', True)
    task.set_editor_property('automated', True)
    task.set_editor_property('save', False)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    t = unreal.load_asset(DST + '/' + name)
    t.set_editor_property('srgb', False)
    t.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_BC7)
    t.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_SIMPLE_AVERAGE)
    t.set_editor_property('filter', unreal.TextureFilter.TF_BILINEAR)
    try:
        t.set_editor_property('never_stream', True)
    except Exception as e:
        print('never_stream', e)
    unreal.EditorAssetLibrary.save_loaded_asset(t)
    print('imported', t.get_path_name(), t.blueprint_get_size_x(), t.blueprint_get_size_y())
