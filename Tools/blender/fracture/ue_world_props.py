"""Imports the producer's roadside models (made ready by Tools/blender/make_world_props.py and, for the hay stack, fracture/fracture.py -- <glb> claude_temp/world_props/out/haystack 3.0 2 2 3 11) as props the destruction system knows:
/Game/HimalayanTruckSim/Props/Destruct/<id>/<id>_intact (and haystack_pNN). Run headless, with the editor closed or free; running it again replaces them."""
import glob, os, unreal

OUT = 'D:/HimalayanTruckSim_UE/claude_temp/world_props/out/'
BASE = '/Game/HimalayanTruckSim/Props/Destruct'
IDS = ('house_flat_roof', 'bazaar_shops', 'puncture_shop', 'backhoe', 'haystack')
eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
unreal.load_module('StaticMeshEditor')
sme = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
master = unreal.load_asset(BASE + '/M_HTS_DestructProp')
if sme is None or master is None:
    raise RuntimeError('no StaticMeshEditorSubsystem or no M_HTS_DestructProp')


def task(src, folder, name=None, options=None):
    t = unreal.AssetImportTask()
    t.filename, t.destination_path, t.automated, t.replace_existing, t.save = src, folder, True, True, True
    if name:
        t.destination_name = name
    if options:
        t.options = options
    tools.import_asset_tasks([t])
    return t


for pid in IDS:
    folder = BASE + '/' + pid
    opt = unreal.FbxImportUI()
    opt.import_mesh, opt.import_as_skeletal, opt.import_materials, opt.import_textures = True, False, False, False
    opt.static_mesh_import_data.combine_meshes = False
    opt.static_mesh_import_data.auto_generate_collision = False
    # a one-mesh FBX takes the file's name, so it is given the name the game looks for; the hay stack's FBX keeps its objects' names (intact + pieces)
    task(OUT + pid + '.fbx', folder, None if pid == 'haystack' else pid + '_intact', opt)
    if pid != 'haystack' and eal.does_asset_exist(folder + '/' + pid):
        eal.delete_asset(folder + '/' + pid)                                  # left by an earlier run under the file's name
    task(OUT + pid + '_tex/Image_0.png', folder, 'T_%s_Base' % pid)
    task(OUT + pid + '_tex/Image_2.png', folder, 'T_%s_Normal' % pid)
    base, normal = unreal.load_asset('%s/T_%s_Base' % (folder, pid)), unreal.load_asset('%s/T_%s_Normal' % (folder, pid))
    normal.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_NORMALMAP)
    normal.set_editor_property('srgb', False)
    eal.save_loaded_asset(normal)
    mi_name = 'MI_' + pid
    mi = unreal.load_asset(folder + '/' + mi_name) if eal.does_asset_exist(folder + '/' + mi_name) else tools.create_asset(mi_name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, master)
    mel.set_material_instance_texture_parameter_value(mi, 'BaseColor', base)
    mel.set_material_instance_texture_parameter_value(mi, 'Normal', normal)
    eal.save_loaded_asset(mi)
    meshes = [a for a in (unreal.load_asset(p) for p in eal.list_assets(folder, recursive=False)) if isinstance(a, unreal.StaticMesh)]
    if not any(m.get_name() == pid + '_intact' for m in meshes):
        raise RuntimeError('%s: no %s_intact after import, got %s' % (pid, pid, [m.get_name() for m in meshes]))
    for m in meshes:
        for i in range(len(m.static_materials)):
            m.set_material(i, mi)
        piece = '_p' in m.get_name()[len(pid):] and not m.get_name().endswith('_intact')
        sme.remove_collisions(m)
        hulls, verts = (4, 8) if piece or pid == 'haystack' else (8, 24)
        sme.set_convex_decomposition_collisions(m, hulls, verts, 100000)
        if not piece:
            nanite = sme.get_nanite_settings(m)
            nanite.enabled = True
            sme.set_nanite_settings(m, nanite, True)
        eal.save_loaded_asset(m)
        b = m.get_bounding_box()
        if m.get_name().endswith('_intact'):
            unreal.log('HTS_PROP %s %.2f x %.2f x %.2f m, bottom %.2f m, hulls %d, meshes %d' % (pid, (b.max.x - b.min.x) / 100, (b.max.y - b.min.y) / 100,
                       (b.max.z - b.min.z) / 100, b.min.z / 100, sme.get_convex_collision_count(m), len(meshes)))
unreal.log('HTS_PROP done')
