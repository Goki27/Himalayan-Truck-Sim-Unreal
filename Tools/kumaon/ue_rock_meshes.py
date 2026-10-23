"""Prepares the rock meshes of the baked rocks (run inside the editor, any map): one flat folder /Game/HimalayanTruckSim/Vegetation/Rocks with a copy of every rock build_rocks.py names, so the
instanced rocks load them by name and the Landscape Pro pack stays untouched:
  RK_Cliff_01..03   SM_cliff01..03 (8-20 m cliff faces, 5 LODs, 12k triangles)
  RK_Large_01..04   SM_cliffrock01..04 (4-9 m boulders)
  RK_Med_01..04     SM_rock01..04 (1.2-1.6 m, scaled up to 2.6)
  RK_Group_01..02   SM_RockGroup01..02 (small stone groups)
No ray tracing geometry, no collision (a million instances must not become physics bodies; build_rocks.py keeps every rock off the road and its margin: nothing solid in a drivable lane).
Usage: python Tools/kumaon/ue_run.py Tools/kumaon/ue_rock_meshes.py"""
import unreal

DIR = '/Game/HimalayanTruckSim/Vegetation/Rocks'
STF = '/Game/ThirdParty/STF/Pack03-LandscapePro/Environment/Foliage/'
eal = unreal.EditorAssetLibrary
sme = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
eal.make_directory(DIR)
jobs = []
for i in range(1, 4): jobs.append(('RK_Cliff_%02d' % i, STF + 'RocksCliff/SM_cliff%02d' % i))
for i in range(1, 5): jobs.append(('RK_Large_%02d' % i, STF + 'RocksLarge/SM_cliffrock%02d_lod00' % i))
for i in range(1, 5): jobs.append(('RK_Med_%02d' % i, STF + 'RocksMedium/SM_rock%02d_lod000' % i))
for i in range(1, 3): jobs.append(('RK_Group_%02d' % i, STF + 'RocksSmall/SM_RockGroup%02d' % i))
for name, src in jobs:
    dst = DIR + '/' + name
    if not eal.does_asset_exist(src):
        print('missing source', src); continue
    if not eal.does_asset_exist(dst): eal.duplicate_asset(src, dst)
    m = unreal.load_asset(dst)
    s_ = unreal.load_asset(src)
    for i, sm in enumerate(s_.get_editor_property('static_materials')):          # the slots come from the source mesh (see the empty slot pitfall in UTTARAKHAND_MAP.md)
        m.set_material(i, sm.get_editor_property('material_interface'))
    try: m.set_editor_property('support_ray_tracing', False)
    except Exception as e: print('  ray tracing flag', name, e)
    try: sme.remove_collisions(m)
    except Exception as e: print('  collision', name, e)
    b = m.get_bounding_box(); s = (b.max - b.min) / 100.0
    eal.save_loaded_asset(m)
    print('%-14s %5.1f x %4.1f x %4.1f m  LODs %d  tris %d  slots %d' % (name, s.x, s.y, s.z, m.get_num_lods(), m.get_num_triangles(0), len(m.get_editor_property('static_materials'))))
print('rock meshes ready in', DIR)
