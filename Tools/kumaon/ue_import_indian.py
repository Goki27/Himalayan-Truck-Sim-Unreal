"""Imports the prepared Indian assets (Tools/blender/prepare_assets.py -> Data/Assets/Indian/<Category>/<Name>/SM_IN_<Name>.fbx)
into /Game/HimalayanTruckSim/Indian/<Category>/<Name>. Meshes over NANITE_TRIS triangles are built as Nanite (the
producer's cars and houses are 0.2-2.8 M triangles). Rerunnable: replaces existing assets. Prints size + triangle count
per mesh so the scale can be checked against manifest.json."""
import json, os, time, unreal
SRC = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim/Data/Assets/Indian'
DST = '/Game/HimalayanTruckSim/Indian'
NANITE_TRIS = 50000
t0 = time.time()
manifest = json.load(open(SRC + '/manifest.json'))
only = set(json.load(open(SRC + '/ue_import_only.json'))) if os.path.exists(SRC + '/ue_import_only.json') else None
tasks = []
for key, rec in sorted(manifest.items()):
    if not rec.get('fbx') or (only and rec['name'] not in only): continue
    t = unreal.AssetImportTask()
    t.filename = SRC + '/' + rec['fbx']
    t.destination_path = '%s/%s/%s' % (DST, rec['category'], rec['name'])
    t.replace_existing = True; t.automated = True; t.save = True
    ui = unreal.FbxImportUI()
    ui.import_mesh = True; ui.import_as_skeletal = False; ui.import_materials = True; ui.import_textures = True
    ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    sd = ui.static_mesh_import_data
    sd.combine_meshes = True; sd.auto_generate_collision = rec['category'] != 'Vehicles'
    sd.build_nanite = (rec.get('tris') or 0) > NANITE_TRIS
    sd.generate_lightmap_u_vs = False
    t.options = ui
    tasks.append((rec, t))
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t for _, t in tasks])
rows = []
for rec, t in tasks:
    for p in t.imported_object_paths:
        m = unreal.load_asset(p)
        if isinstance(m, unreal.StaticMesh):
            b = m.get_bounding_box(); s = (b.max - b.min) / 100.0
            rows.append('%-22s %-10s %5.1f x %4.1f x %4.1f m  (blender %s)  nanite %s' % (rec['name'], rec['category'], s.x, s.y, s.z, rec.get('dims_m'), (rec.get('tris') or 0) > NANITE_TRIS))
print('\n'.join(rows))
print('imported %d meshes in %.0f s' % (len(rows), time.time() - t0))
