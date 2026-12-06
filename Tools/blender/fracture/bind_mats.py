import unreal
base = "/Game/HimalayanTruckSim/Props/Destruct"
n = 0
for prop in ["crate_stack", "tea_stall", "bus_shelter", "shrine", "sack_stack", "rock_pile"]:
    mi = unreal.load_asset(base + "/" + prop + "/Material_0")
    for path in unreal.EditorAssetLibrary.list_assets(base + "/" + prop, recursive=False, include_folder=False):
        a = unreal.load_asset(path)
        if isinstance(a, unreal.StaticMesh):
            for i in range(len(a.static_materials)): a.set_material(i, mi)
            unreal.EditorAssetLibrary.save_loaded_asset(a); n += 1
print("HTS_BOUND", n)
