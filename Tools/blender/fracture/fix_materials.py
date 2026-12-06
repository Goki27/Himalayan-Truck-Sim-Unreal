import unreal
mel = unreal.MaterialEditingLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
base = "/Game/HimalayanTruckSim/Props/Destruct"
mpath = base + "/M_HTS_DestructProp"
if unreal.EditorAssetLibrary.does_asset_exist(mpath): unreal.EditorAssetLibrary.delete_asset(mpath)
m = at.create_asset("M_HTS_DestructProp", base, unreal.Material, unreal.MaterialFactoryNew())
bc = mel.create_material_expression(m, unreal.MaterialExpressionTextureSampleParameter2D, -600, -200)
bc.set_editor_property("parameter_name", "BaseColor"); bc.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
nm = mel.create_material_expression(m, unreal.MaterialExpressionTextureSampleParameter2D, -600, 100)
nm.set_editor_property("parameter_name", "Normal"); nm.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
rough = mel.create_material_expression(m, unreal.MaterialExpressionConstant, -300, 300); rough.set_editor_property("r", 0.85)
bc.set_editor_property("texture", unreal.load_asset(base + "/crate_stack/Image_0")); nm.set_editor_property("texture", unreal.load_asset(base + "/crate_stack/Image_2"))
print("HTS_CONN", mel.connect_material_property(bc, "RGB", unreal.MaterialProperty.MP_BASE_COLOR))
print("HTS_CONN", mel.connect_material_property(nm, "RGB", unreal.MaterialProperty.MP_NORMAL))
print("HTS_CONN", mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS))
mel.recompile_material(m)
unreal.EditorAssetLibrary.save_loaded_asset(m)
n = 0
for prop in ["crate_stack", "tea_stall", "bus_shelter", "shrine", "sack_stack", "rock_pile"]:
    for path in unreal.EditorAssetLibrary.list_assets(base + "/" + prop, recursive=False, include_folder=False):
        a = unreal.load_asset(path)
        if isinstance(a, unreal.MaterialInstanceConstant):
            c = unreal.load_asset(base + "/" + prop + "/Image_0"); nrm = unreal.load_asset(base + "/" + prop + "/Image_2")
            a.set_editor_property("parent", m)
            mel.set_material_instance_texture_parameter_value(a, "BaseColor", c)
            mel.set_material_instance_texture_parameter_value(a, "Normal", nrm)
            unreal.EditorAssetLibrary.save_loaded_asset(a); n += 1
            print("HTS_FIXED", path, c is not None, nrm is not None)
print("HTS_DONE", n)
