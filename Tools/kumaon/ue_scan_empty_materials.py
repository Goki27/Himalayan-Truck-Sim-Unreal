"""Scans the generated static meshes of the project for material slots without a material (a deleted referenced asset leaves an empty slot that renders as the grey default material). Run inside the editor:
    python Tools/kumaon/ue_run.py Tools/kumaon/ue_scan_empty_materials.py"""
import unreal
eal = unreal.EditorAssetLibrary
bad = 0
for root in ('/Game/HimalayanTruckSim/Vegetation/Trees', '/Game/HimalayanTruckSim/Indian/Village', '/Game/HimalayanTruckSim/Roads/Signs/Kit', '/Game/HimalayanTruckSim/Landmarks'):
    n = 0; nb = 0
    for a in eal.list_assets(root, recursive=True, include_folder=False):
        ad = eal.find_asset_data(a)
        if str(ad.asset_class_path.asset_name) != 'StaticMesh': continue
        m = unreal.load_asset(a.split('.')[0]); n += 1
        for i, sm in enumerate(m.get_editor_property('static_materials')):
            if sm.get_editor_property('material_interface') is None:
                nb += 1; print('NONE material', a.split('.')[0], 'slot', i, str(sm.get_editor_property('material_slot_name')))
    print('ROOT', root, 'meshes', n, 'slots without material', nb)
