import unreal, os, glob
src = r"D:\HimalayanTruckSim_UE\claude_temp\destruct\out"
dst = "/Game/HimalayanTruckSim/Props/Destruct"
tasks = []
for f in sorted(glob.glob(os.path.join(src, "*.fbx"))):
    name = os.path.splitext(os.path.basename(f))[0]
    t = unreal.AssetImportTask()
    t.filename = f; t.destination_path = dst + "/" + name; t.automated = True; t.replace_existing = True; t.save = True
    opt = unreal.FbxImportUI(); opt.import_mesh = True; opt.import_as_skeletal = False; opt.import_materials = True; opt.import_textures = True
    opt.static_mesh_import_data.combine_meshes = False
    t.options = opt
    tasks.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
n = 0
for t in tasks:
    for p in t.imported_object_paths:
        a = unreal.load_asset(p)
        if isinstance(a, unreal.StaticMesh):
            n += 1
            if "_p" in p.split("/")[-1]:
                unreal.EditorStaticMeshLibrary.set_convex_decomposition_collisions(a, 4, 8, 100000)
            unreal.EditorAssetLibrary.save_loaded_asset(a)
print("HTS_IMPORTED", n, [len(t.imported_object_paths) for t in tasks])
