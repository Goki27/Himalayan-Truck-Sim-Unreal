"""Prepares the tree meshes of the baked forest (run inside the editor, any map): one flat folder /Game/HimalayanTruckSim/Vegetation/Trees with a copy of every tree the
baker (build_forest.py) names, so the instanced forest loads them by name and the packs stay untouched:
  BL_01..BL_10   Desktop_Trees_60 (autumn maples) with the green leaf material M_HTS_BroadleafLeaf (tint per instance, Autumn slider)      [ue_build_tree_materials.py first]
  BL_G1, BL_G2   Landscape Pro green trees 01 and 02 (7-9 m, scaled up by the baker)
  CO_Spruce_Full_01..03, CO_Spruce_Half_01..02   PN interactive spruce with the cooler needle instances MI_HTS_<mesh>_leaf
  CO_Pine_01..05  Landscape Pro pines (5 LODs down to a billboard)
Ray tracing geometry is off (Lumen software tracing / distance fields still see the trees), collision is removed from the copies (a million instances must not become a million physics bodies; the roads keep their own clearance, rule R8).
Usage: python Tools/kumaon/ue_run.py Tools/kumaon/ue_forest_meshes.py"""
import unreal

DIR = '/Game/HimalayanTruckSim/Vegetation/Trees'
VEG = '/Game/HimalayanTruckSim/Vegetation'
STF = '/Game/ThirdParty/STF/Pack03-LandscapePro/Environment/Foliage/'
PN = '/Game/ThirdParty/PN_interactiveSpruceForest/Meshes/'
eal = unreal.EditorAssetLibrary
sme = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
eal.make_directory(DIR)
leaf = unreal.load_asset(VEG + '/M_HTS_BroadleafLeaf')
if leaf is None: raise RuntimeError('run ue_build_tree_materials.py first (M_HTS_BroadleafLeaf)')

jobs = []                                    # (copy name, source mesh, leaf override or None: 'bl' / 'spruce')
for i in range(1, 11):
    jobs.append(('BL_%02d' % i, '/Game/ThirdParty/Desktop_Trees_60/Meshes/SM_Trees60_%d' % i, 'bl'))
jobs += [('BL_G1', STF + 'GreenTrees/tree01/SM_green-tree01', None), ('BL_G2', STF + 'GreenTrees/tree02/SM_green-tree02', None)]
for i, (kind, nm) in enumerate((('full/high', 'spruce_full_01'), ('full/high', 'spruce_full_02'), ('full/high', 'spruce_full_03'), ('half/high', 'spruce_half_01'), ('half/high', 'spruce_half_02'))):
    jobs.append(('CO_Spruce_%s_%s' % ('Full' if 'full' in nm else 'Half', nm[-2:]), PN + kind + '/' + nm, 'spruce'))
for i in range(1, 6):
    jobs.append(('CO_Pine_%02d' % i, STF + 'Pines/pine%02d/SM_pine%02d' % (i, i), None))

for name, src, ov in jobs:
    dst = DIR + '/' + name
    if not eal.does_asset_exist(src):
        print('missing source', src); continue
    if not eal.does_asset_exist(dst):
        eal.duplicate_asset(src, dst)
    m = unreal.load_asset(dst)
    if ov == 'bl':
        m.set_material(1, leaf)                                        # slot 1 = leaves, slot 0 = trunk
    elif ov == 'spruce':
        # slots come from the SOURCE mesh (a copy whose leaf instance was deleted and recreated has an empty slot: the grey default material), the leaf slot gets our needle instance
        for i, sm in enumerate(unreal.load_asset(src).get_editor_property('static_materials')):
            mi = sm.get_editor_property('material_interface')
            if mi is not None and mi.get_name().endswith('_leaf'):
                new = unreal.load_asset('%s/MI_HTS_%s_leaf' % (VEG, src.split('/')[-1]))
                mi = new if new is not None else mi
            m.set_material(i, mi)
    try: m.set_editor_property('support_ray_tracing', False)
    except Exception as e: print('  ray tracing flag', name, e)
    try: sme.remove_collisions(m)
    except Exception as e: print('  collision', name, e)
    b = m.get_bounding_box(); s = (b.max - b.min) / 100.0
    eal.save_loaded_asset(m)
    print('%-18s %5.1f x %4.1f x %4.1f m  LODs %d  tris %d' % (name, s.x, s.y, s.z, m.get_num_lods(), m.get_num_triangles(0)))
print('tree meshes ready in', DIR)
