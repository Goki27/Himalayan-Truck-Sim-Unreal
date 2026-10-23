"""Gives the single-LOD broadleaf trees of the Desktop_Trees_60 pack (6.6-7.8k triangles, no LODs) three more LODs by automatic reduction, so a forest of them
is affordable: LOD1 45 % of the triangles from screen size 0.30, LOD2 18 % from 0.12, LOD3 6 % from 0.04. Meshes that already have LODs are left alone.
Usage: python Tools/kumaon/ue_run.py Tools/kumaon/ue_tree_lods.py"""
import unreal

MESHES = ['/Game/ThirdParty/Desktop_Trees_60/Meshes/SM_Trees60_%d' % i for i in range(1, 11)]
STEPS = [(1.00, 1.00), (0.45, 0.30), (0.18, 0.12), (0.06, 0.04)]          # (share of the triangles, screen size)

sme = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
for p in MESHES:
    m = unreal.load_asset(p)
    if m is None:
        print('missing', p); continue
    if m.get_num_lods() > 1:
        print('%-16s already has %d LODs' % (p.split('/')[-1], m.get_num_lods())); continue
    opts = unreal.EditorScriptingMeshReductionOptions()
    opts.auto_compute_lod_screen_size = False
    opts.reduction_settings = [unreal.EditorScriptingMeshReductionSettings(percent_triangles=t, screen_size=s) for t, s in STEPS]
    n = sme.set_lods(m, opts)
    unreal.EditorAssetLibrary.save_loaded_asset(m)
    print('%-16s LODs %d, triangles %s' % (p.split('/')[-1], n, [sme.get_number_verts(m, i) if False else m.get_num_triangles(i) for i in range(m.get_num_lods())]))
