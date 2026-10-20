"""Imports Data/Generated/kumaon_biome.png as /Game/HimalayanTruckSim/Data/Kumaon/T_HTS_KumaonBiome (linear RGBA8, no
mips, CPU-readable for PCG). Run inside the editor."""
import json, os, unreal
GEN = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim/Data/Generated'
_reg = GEN + '/ue_region.json'                     # {"region": "uttarakhand"}: the biome of that region folder (none: the Kumaon file)
if os.path.exists(_reg): GEN = GEN + '/' + json.load(open(_reg))['region']
SRC = GEN + '/kumaon_biome.png'
DST = '/Game/HimalayanTruckSim/Data/Kumaon'
task = unreal.AssetImportTask()
task.set_editor_property('filename', SRC)
task.set_editor_property('destination_path', DST)
task.set_editor_property('destination_name', 'T_HTS_KumaonBiome')
task.set_editor_property('replace_existing', True)
task.set_editor_property('automated', True)
task.set_editor_property('save', False)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
t = unreal.load_asset(DST + '/T_HTS_KumaonBiome')
t.set_editor_property('srgb', False)
t.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP)
t.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
t.set_editor_property('filter', unreal.TextureFilter.TF_BILINEAR)
try:
    t.set_editor_property('never_stream', True)
except Exception as e:
    print('never_stream', e)
unreal.EditorAssetLibrary.save_loaded_asset(t)
print('imported', t.get_path_name(), t.blueprint_get_size_x(), t.blueprint_get_size_y())
