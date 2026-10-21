"""Imports the Indian road signs into the open editor (Kumaon map open):
    python Tools/kumaon/ue_run.py Tools/roads/ue_signs_import.py
  1. FBX  Data/Furniture/SM_HTS_Sign_*.fbx  ->  /Game/HimalayanTruckSim/Roads/Signs   (same import settings as Tools/kumaon/ue_import_furniture.py: combined, collision, no Nanite)
  2. materials  /Game/HimalayanTruckSim/Roads/Signs/Materials: M_HTS_Sign_Green / White / Yellow / Black / Metal (plain colour materials; slots are matched by NAME, so an artist
     can replace a material later and every sign follows)
  3. instances  Data/Generated/kumaon_signs.json (list of {mesh, x, y, z, yaw_deg, lines ...}; game metres, degrees) -> one StaticMeshActor per sign in the outliner folder Roads/Signs
     (the folder is emptied first, so the script can be run again). Actor label = the text on the board.
Face convention: the board face is +X in the mesh, yaw_deg = the direction the face points to (atan2(dy, dx), game x east / y south = Unreal yaw), z = ground height at the
lower post, the posts reach 1.6 m below it. Nothing else in the level is touched.
NOT RUN YET (written offline on 2026-10-21 while the editor was in use by another session). Do the first run with TEST_WINDOW set to one corner of the map, look at it, then set it to None.
Needs: the Kumaon map open (not the whole map loaded: only actors inside the loaded region get a visible sign)."""
import json, math, os, time, unreal

ROOT = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim'
SRC = ROOT + '/Data/Furniture'
GEN = ROOT + '/Data/Generated'
DST = '/Game/HimalayanTruckSim/Roads/Signs'
MATDIR = DST + '/Materials'
FOLDER = 'Roads/Signs'
TEST_WINDOW = None            # (x, y, radius_m) in game metres, e.g. (-1700.0, 2200.0, 700.0) = Haldwani - Kathgodam; None = all signs
CULL_M = 800.0                # the signs are not drawn beyond this distance

# linear base colours, metallic, roughness (same numbers as the Blender kit, Tools/blender/make_road_signs.py)
MATS = {
    'M_HTS_Sign_Green':  ((0.00, 0.145, 0.055), 0.0, 0.55),
    'M_HTS_Sign_White':  ((0.82, 0.82, 0.78), 0.0, 0.45),
    'M_HTS_Sign_Yellow': ((0.85, 0.60, 0.02), 0.0, 0.50),
    'M_HTS_Sign_Black':  ((0.02, 0.02, 0.02), 0.0, 0.60),
    'M_HTS_Sign_Metal':  ((0.42, 0.43, 0.45), 0.85, 0.42),
}

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
if world is None or not world.get_path_name().startswith('/Game/HimalayanTruckSim/Maps/Kumaon'):
    raise RuntimeError('Kumaon map is not open')
t0 = time.time()
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary

# ---------------------------------------------------------------------------------------------------- 1. materials
eal.make_directory(MATDIR)
at = unreal.AssetToolsHelpers.get_asset_tools()
mats = {}
for name, (rgb, metal, rough) in MATS.items():
    path = MATDIR + '/' + name
    m = unreal.load_asset(path) if eal.does_asset_exist(path) else at.create_asset(name, MATDIR, unreal.Material, unreal.MaterialFactoryNew())
    mel.delete_all_material_expressions(m)
    c = mel.create_material_expression(m, unreal.MaterialExpressionConstant3Vector, -400, 0)
    c.set_editor_property('constant', unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
    mel.connect_material_property(c, '', unreal.MaterialProperty.MP_BASE_COLOR)
    mm = mel.create_material_expression(m, unreal.MaterialExpressionConstant, -400, 150); mm.set_editor_property('r', metal)
    mel.connect_material_property(mm, '', unreal.MaterialProperty.MP_METALLIC)
    rr = mel.create_material_expression(m, unreal.MaterialExpressionConstant, -400, 300); rr.set_editor_property('r', rough)
    mel.connect_material_property(rr, '', unreal.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    mats[name] = m
print('sign materials ready:', len(mats))

# ---------------------------------------------------------------------------------------------------- 2. meshes
eal.make_directory(DST)
signs = json.load(open(GEN + '/kumaon_signs.json'))
if TEST_WINDOW is not None:
    x0, y0, r0 = TEST_WINDOW
    signs = [s for s in signs if math.hypot(s['x'] - x0, s['y'] - y0) <= r0]
needed = sorted({s['mesh'] for s in signs})
tasks = []
for name in needed:
    fn = SRC + '/' + name + '.fbx'
    if not os.path.exists(fn): print('missing FBX', fn); continue
    t = unreal.AssetImportTask()
    t.filename = fn; t.destination_path = DST; t.replace_existing = True; t.automated = True; t.save = True
    ui = unreal.FbxImportUI()
    ui.import_mesh = True; ui.import_as_skeletal = False; ui.import_materials = True; ui.import_textures = False
    ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    sd = ui.static_mesh_import_data
    sd.combine_meshes = True; sd.auto_generate_collision = True; sd.build_nanite = False
    sd.import_uniform_scale = 1.0
    t.options = ui
    tasks.append(t)
at.import_asset_tasks(tasks)
meshes = {}
for t in tasks:
    for p in t.imported_object_paths:
        m = unreal.load_asset(p)
        if isinstance(m, unreal.StaticMesh):
            meshes[m.get_name()] = m
            # the slots carry the Blender material names: point them at the plain materials above
            for i, sm in enumerate(m.get_editor_property('static_materials')):
                nm = str(sm.get_editor_property('material_slot_name'))
                if nm in mats: m.set_material(i, mats[nm])
            m.set_editor_property('support_ray_tracing', False)
print('meshes imported: %d of %d' % (len(meshes), len(needed)))
eal.save_directory(DST, only_if_is_dirty=True, recursive=True)

# ---------------------------------------------------------------------------------------------------- 3. actors
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
old = [a for a in eas.get_all_level_actors() if str(a.get_folder_path()).startswith(FOLDER)]
for a in old: eas.destroy_actor(a)
print('old sign actors removed:', len(old))
n = 0
for s in signs:
    mesh = meshes.get(s['mesh'])
    if mesh is None: continue
    loc = unreal.Vector(s['x'] * 100.0, s['y'] * 100.0, s['z'] * 100.0)
    a = unreal.EditorLevelLibrary.spawn_actor_from_object(mesh, loc, unreal.Rotator(roll=0.0, pitch=0.0, yaw=float(s['yaw_deg'])))
    if a is None: continue
    a.set_actor_label(('%s | %s' % (s['type'], ' / '.join(s['lines'])))[:120])
    a.set_folder_path(FOLDER)
    comp = a.get_component_by_class(unreal.StaticMeshComponent)
    if comp is not None:
        comp.set_editor_property('ld_max_draw_distance', CULL_M * 100.0)
    n += 1
print('sign actors placed: %d in %.0f s' % (n, time.time() - t0))
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
print('saved')
