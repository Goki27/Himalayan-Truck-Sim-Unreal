"""Builds the Kumaon forest PCG graph (run inside the editor):
  /Game/HimalayanTruckSim/PCG/PCG_HTS_Forest
Two layers, both driven by the biome texture (R conifer, G broadleaf, A allowed: no roads / pads / cuts / towns):
  conifer    Landscape -> Surface Sampler -> x biome R -> x biome A -> noise -> density filter -> random yaw + scale -> self pruning -> Static Mesh Spawner (spruce mix)
  broadleaf  Landscape -> Surface Sampler -> x biome G -> x biome A -> noise -> density filter -> random yaw + scale -> Difference (minus the conifer points)
                                                                                     -> self pruning -> Static Mesh Spawner (Desktop_Trees_60, green leaf material, tint per instance)
Artists tune: sampler density, scale range, mesh weights (all on the nodes), the leaf material parameters (M_HTS_BroadleafLeaf: tints, Brightness, Autumn),
or repaint the biome texture. Run ue_build_tree_materials.py first (the leaf material).
"""
import unreal                                  # (assets only: no map is needed, so no region is loaded or unloaded)

GRAPH_DIR = '/Game/HimalayanTruckSim/PCG'
GRAPH = 'PCG_HTS_Forest'
BIOME = '/Game/HimalayanTruckSim/Data/Kumaon/T_HTS_KumaonBiome'
VEG = '/Game/HimalayanTruckSim/Vegetation'
LEAF = VEG + '/M_HTS_BroadleafLeaf'
TRUNK = '/Game/ThirdParty/Desktop_Trees_60/Materials/M_Trees60_Trunk'
HALF_EXTENT_CM = 812800.0
CULL_START_CM, CULL_END_CM = 90000, 120000
# Crown size (local half extent, cm) = the stem density: the pruning keeps trees apart by their bounds (x 1.5 for the density bounds, x ~1.27 for the yaw), which gave
# in the 3 x 3 km Nainital test (simulated on the biome texture, scratch/forest_expect.py): broadleaf 200 -> ~30,000 trees (~80 / ha in the forest), conifer 110 -> ~13,000.
BROADLEAF_CROWN_CM, CONIFER_CROWN_CM = 200, 110
SPRUCES = [('/Game/ThirdParty/PN_interactiveSpruceForest/Meshes/full/high/spruce_full_01', 3), ('/Game/ThirdParty/PN_interactiveSpruceForest/Meshes/full/high/spruce_full_02', 3),
           ('/Game/ThirdParty/PN_interactiveSpruceForest/Meshes/full/high/spruce_full_03', 3), ('/Game/ThirdParty/PN_interactiveSpruceForest/Meshes/half/high/spruce_half_01', 1),
           ('/Game/ThirdParty/PN_interactiveSpruceForest/Meshes/half/high/spruce_half_02', 1)]
BROADLEAF = [('/Game/ThirdParty/Desktop_Trees_60/Meshes/SM_Trees60_%d' % i, 1) for i in range(1, 11)]

eal = unreal.EditorAssetLibrary
path = GRAPH_DIR + '/' + GRAPH
if eal.does_asset_exist(path):
    graph = unreal.load_asset(path)          # keep the asset (volumes reference it); rebuild its nodes
    old_nodes = list(graph.get_editor_property('nodes'))
    for n in old_nodes: graph.remove_node(n)
else:
    graph = unreal.AssetToolsHelpers.get_asset_tools().create_asset(GRAPH, GRAPH_DIR, unreal.PCGGraph, unreal.PCGGraphFactory())

def add(cls, x, **props):
    node, settings = graph.add_node_of_type(cls)
    for k, v in props.items():
        try: settings.set_editor_property(k, v)
        except Exception as e: print('  !', cls.__name__, k, e)
    node.set_editor_property('position_x', x * 300) if hasattr(node, 'position_x') else None
    return node, settings

def edge(a, b, a_pin='Out', b_pin='In'):
    graph.add_edge(a, a_pin, b, b_pin)

def spawner(x, meshes, materials=None):
    """Static Mesh Spawner node with weighted mesh entries; materials = function(mesh) -> override materials of the descriptor (slot order), or None."""
    node, sp = add(unreal.PCGStaticMeshSpawnerSettings, x)
    sel = sp.get_editor_property('mesh_selector_parameters')
    entries = []
    for mesh_path, w in meshes:
        if not eal.does_asset_exist(mesh_path):
            print('  missing', mesh_path); continue
        mesh = unreal.load_asset(mesh_path)
        e = unreal.PCGMeshSelectorWeightedEntry()
        d = e.get_editor_property('descriptor')
        d.set_editor_property('static_mesh', mesh)
        for k, v in (('instance_start_cull_distance', CULL_START_CM), ('instance_end_cull_distance', CULL_END_CM)):
            try: d.set_editor_property(k, v)
            except Exception as ex: print('  ! descriptor', k, ex)
        mats = materials(mesh) if materials else None
        if mats:
            try: d.set_editor_property('override_materials', mats)
            except Exception as ex: print('  ! descriptor override_materials', ex)
        e.set_editor_property('descriptor', d)
        e.set_editor_property('weight', w)
        entries.append(e)
    sel.set_editor_property('mesh_entries', entries)
    return node, len(entries)

def leaf_swap(leaf_for):
    """override_materials for a mesh: its own slot materials, the leaf slot replaced by leaf_for(mesh) (None: keep)."""
    def f(mesh):
        mats = [sm.get_editor_property('material_interface') for sm in mesh.get_editor_property('static_materials')]
        for i, m in enumerate(mats):
            if m is not None and m.get_name().endswith('_leaf') or (m is not None and m.get_name().endswith('Leaf')):
                new = leaf_for(mesh)
                if new is not None: mats[i] = new
        return mats
    return f

land, _ = add(unreal.PCGGetLandscapeSettings, 1)
tex_xform = unreal.Transform(location=unreal.Vector(0, 0, 0), rotation=unreal.Rotator(0, 0, 0), scale=unreal.Vector(HALF_EXTENT_CM, HALF_EXTENT_CM, 1))
biome = unreal.load_asset(BIOME)
CH = unreal.PCGTextureColorChannel
texR, _ = add(unreal.PCGTextureSamplerSettings, 2, texture=biome, use_absolute_transform=True, transform=tex_xform, color_channel=CH.RED, use_density_source_channel=True)
texG, _ = add(unreal.PCGTextureSamplerSettings, 2, texture=biome, use_absolute_transform=True, transform=tex_xform, color_channel=CH.GREEN, use_density_source_channel=True)
texA, _ = add(unreal.PCGTextureSamplerSettings, 2, texture=biome, use_absolute_transform=True, transform=tex_xform, color_channel=CH.ALPHA, use_density_source_channel=True)
MUL = unreal.PCGDensityMergeOperation.MULTIPLY

def layer(x, name, tex, per_m2, crown, seed, scale, meshes, materials=None, minus=None, floor=0.30):
    """One forest layer; returns (last point node before the spawner, spawner node). crown = local extents (cm) of the tree for pruning (scaled by the point scale);
    minus = point node of another layer to cut out (Difference); floor = density a point needs after the biome x noise product."""
    # Pruning keeps points at least 2 x extents x scale apart (steepness 1: the density bounds are the bounds), so the crown extents set the stem density:
    # jammed squares of side L give about 0.56 / L^2 trees per m2 (see BROADLEAF_CROWN_CM / CONIFER_CROWN_CM).
    # The sampler grid is cell = sqrt(1 / points per m2) with the points placed freely inside the cell minus their extents: tiny extents give a random-looking
    # scatter (extents of crown size gave a regular grid of trees 6 m apart). The crown size is set afterwards for the pruning.
    samp, _ = add(unreal.PCGSurfaceSamplerSettings, x + 1, points_per_squared_meter=per_m2, looseness=1.0, point_extents=unreal.Vector(60, 60, 300), point_steepness=1.0, apply_density_to_points=False, seed=seed)
    smpT, _ = add(unreal.PCGSampleTextureSettings, x + 2, density_merge_function=MUL)
    smpA, _ = add(unreal.PCGSampleTextureSettings, x + 3, density_merge_function=MUL)
    # biome x noise: dense forest (biome ~1) keeps nearly every candidate, thin ground (biome 0.3-0.6) keeps a share, below `floor` nothing grows
    noise, _ = add(unreal.PCGAttributeNoiseSettings, x + 4, mode=unreal.PCGAttributeNoiseMode.MULTIPLY, noise_min=0.45, noise_max=1.0)
    filt, _ = add(unreal.PCGDensityFilterSettings, x + 5, lower_bound=floor, upper_bound=1.0)
    # absolute_rotation: the surface sampler tilts every point to the slope normal (this map's slopes are steep: trees grew sideways out of the hill, 2026-10-21);
    # a tree stands upright and only turns about the vertical
    jit, _ = add(unreal.PCGTransformPointsSettings, x + 6, absolute_rotation=True, rotation_min=unreal.Rotator(roll=0.0, pitch=0.0, yaw=0.0), rotation_max=unreal.Rotator(roll=0.0, pitch=0.0, yaw=360.0),
                 scale_min=unreal.Vector(scale[0], scale[0], scale[0]), scale_max=unreal.Vector(scale[1], scale[1], scale[1]), uniform_scale=True)
    ext, _ = add(unreal.PCGPointExtentsModifierSettings, x + 7, mode=unreal.PCGPointExtentsModifierMode.SET, extents=crown)
    prune, _ = add(unreal.PCGSelfPruningSettings, x + 9)
    spawn, n = spawner(x + 10, meshes, materials)
    print('%s: %d mesh entries' % (name, n))
    edge(land, samp, 'Out', 'Surface')
    edge(samp, smpT, 'Out', 'Point'); edge(tex, smpT, 'Out', 'BaseTexture')
    edge(smpT, smpA, 'Out', 'Point'); edge(texA, smpA, 'Out', 'BaseTexture')
    edge(smpA, noise); edge(noise, filt); edge(filt, jit); edge(jit, ext)
    last = ext
    if minus is not None:
        diff, ds = add(unreal.PCGDifferenceSettings, x + 8, mode=unreal.PCGDifferenceMode.DISCRETE, density_function=unreal.PCGDifferenceDensityFunction.BINARY)
        edge(ext, diff, 'Out', 'Source'); edge(minus, diff, 'Out', 'Differences')
        last = diff
    edge(last, prune); edge(prune, spawn)
    return prune, spawn

# conifer: spruce, ~10 m tall as modelled, scaled up to 14-25 m (deodar / blue pine / fir are 25-45 m in the Himalayas)
con_pts, con_spawn = layer(2, 'conifer', texR, 0.045, unreal.Vector(CONIFER_CROWN_CM, CONIFER_CROWN_CM, 500), 1, (1.3, 2.4), SPRUCES,
                          materials=leaf_swap(lambda m: unreal.load_asset(VEG + '/MI_HTS_%s_leaf' % m.get_name())), floor=0.30)
# broadleaf: 14-27 m autumn maples of the Desktop_Trees_60 pack, made green by the leaf material (sal / oak / mixed)
trunk, leaf = unreal.load_asset(TRUNK), unreal.load_asset(LEAF)
bro_pts, bro_spawn = layer(16, 'broadleaf', texG, 0.035, unreal.Vector(BROADLEAF_CROWN_CM, BROADLEAF_CROWN_CM, 800), 2, (0.75, 1.15), BROADLEAF,
                           materials=lambda m: [trunk, leaf], minus=con_pts, floor=0.35)
out = graph.get_output_node()
edge(con_spawn, out, 'Out', 'Out')
edge(bro_spawn, out, 'Out', 'Out')
eal.save_loaded_asset(graph)
print('graph saved', graph.get_path_name(), 'nodes', len(graph.get_editor_property('nodes')))
