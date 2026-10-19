"""Imports the converted texture packs (Tools/roads/prep_textures.py -> tex_out/<name>_BC|N|R.png) into the project (run inside the editor):
  /Game/HimalayanTruckSim/Roads/Textures/T_<name>_BC   base colour, sRGB
  /Game/HimalayanTruckSim/Roads/Textures/T_<name>_N    normal map (DirectX), normal-map compression, linear
  /Game/HimalayanTruckSim/Roads/Textures/T_<name>_R    roughness, linear grey
Arguments from Data/Generated/ue_tex_args.json: {"src": folder, "only": ["name", ...]} (defaults: scratch/tex_out, every pack found)."""
import json, os, unreal

ROOT = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim'
args = dict(src='D:/HimalayanTruckSim_UE/scratch/tex_out', only=[])
p = ROOT + '/Data/Generated/ue_tex_args.json'
if os.path.exists(p): args.update(json.load(open(p)))
DST = '/Game/HimalayanTruckSim/Roads/Textures'
names = sorted({f[:-len('_BC.png')] for f in os.listdir(args['src']) if f.endswith('_BC.png')})
if args['only']: names = [n for n in names if n in args['only']]
unreal.EditorAssetLibrary.make_directory(DST)
tasks = []
for nm in names:
    for kind in ('BC', 'N', 'R'):
        f = '%s/%s_%s.png' % (args['src'], nm, kind)
        if not os.path.exists(f): continue
        t = unreal.AssetImportTask()
        t.filename = f; t.destination_path = DST; t.destination_name = 'T_%s_%s' % (nm, kind)
        t.automated = True; t.replace_existing = True; t.replace_existing_settings = True; t.save = False
        tasks.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
n = 0
for nm in names:
    for kind in ('BC', 'N', 'R'):
        path = '%s/T_%s_%s' % (DST, nm, kind)
        tex = unreal.load_asset(path)
        if tex is None: print('MISSING', path); continue
        if kind == 'BC':
            tex.set_editor_property('srgb', True)
            tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_DEFAULT)
            tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_WORLD)
        elif kind == 'N':
            tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_NORMALMAP)
            tex.set_editor_property('srgb', False)
            tex.set_editor_property('flip_green_channel', False)                     # already DirectX (prep_textures.py flipped the OpenGL green)
            tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP)
        else:
            tex.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_GRAYSCALE)
            tex.set_editor_property('srgb', False)
            tex.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_WORLD)
        unreal.EditorAssetLibrary.save_loaded_asset(tex)
        n += 1
print('textures imported and configured:', n, 'of', len(names), 'packs')
