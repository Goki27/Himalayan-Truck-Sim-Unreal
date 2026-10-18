"""Builds the Kumaon forest PCG graph (run inside the editor):
  /Game/HimalayanTruckSim/PCG/PCG_HTS_Forest
Landscape -> Surface Sampler -> x biome R (conifer belt) -> x biome A (allowed: no roads / pads / cuts / towns)
-> density noise -> density filter -> random yaw + scale -> self pruning -> Static Mesh Spawner (spruce mix).
Artists tune: sampler density, scale range, mesh weights (all on the nodes), or repaint the biome texture.
"""
import unreal
exec(open('D:/HimalayanTruckSim_UE/HimalayanTruckSim/Tools/kumaon/ue_load_all.py').read())

GRAPH_DIR = '/Game/HimalayanTruckSim/PCG'
GRAPH = 'PCG_HTS_Forest'
BIOME = '/Game/HimalayanTruckSim/Data/Kumaon/T_HTS_KumaonBiome'
HALF_EXTENT_CM = 812800.0
SPRUCES = [('/Game/PN_interactiveSpruceForest/Meshes/full/high/spruce_full_01', 3), ('/Game/PN_interactiveSpruceForest/Meshes/full/high/spruce_full_02', 3),
           ('/Game/PN_interactiveSpruceForest/Meshes/full/high/spruce_full_03', 3), ('/Game/PN_interactiveSpruceForest/Meshes/half/high/spruce_half_01', 1),
           ('/Game/PN_interactiveSpruceForest/Meshes/half/high/spruce_half_02', 1)]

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

land, _ = add(unreal.PCGGetLandscapeSettings, 1)
# 250 points per hectare at full density (real Himalayan conifer forest: 300-600 stems/ha); points start at density 1
# (the sampler's random per-point density halved everything in the first test, 2026-10-18)
samp, ss = add(unreal.PCGSurfaceSamplerSettings, 2, points_per_squared_meter=0.025, looseness=1.0,
               point_extents=unreal.Vector(250, 250, 600), apply_density_to_points=False)
tex_xform = unreal.Transform(location=unreal.Vector(0, 0, 0), rotation=unreal.Rotator(0, 0, 0), scale=unreal.Vector(HALF_EXTENT_CM, HALF_EXTENT_CM, 1))
biome = unreal.load_asset(BIOME)
texR, tr = add(unreal.PCGTextureSamplerSettings, 2, texture=biome, use_absolute_transform=True, transform=tex_xform,
               color_channel=unreal.PCGTextureColorChannel.RED, use_density_source_channel=True)
texA, ta = add(unreal.PCGTextureSamplerSettings, 2, texture=biome, use_absolute_transform=True, transform=tex_xform,
               color_channel=unreal.PCGTextureColorChannel.ALPHA, use_density_source_channel=True)
smpR, _ = add(unreal.PCGSampleTextureSettings, 3, density_merge_function=unreal.PCGDensityMergeOperation.MULTIPLY)
smpA, _ = add(unreal.PCGSampleTextureSettings, 4, density_merge_function=unreal.PCGDensityMergeOperation.MULTIPLY)
noise, _ = add(unreal.PCGAttributeNoiseSettings, 5, mode=unreal.PCGAttributeNoiseMode.MULTIPLY, noise_min=0.0, noise_max=1.0)
filt, _ = add(unreal.PCGDensityFilterSettings, 6, lower_bound=0.22, upper_bound=1.0)
jit, _ = add(unreal.PCGTransformPointsSettings, 7, rotation_min=unreal.Rotator(roll=0.0, pitch=0.0, yaw=0.0), rotation_max=unreal.Rotator(roll=0.0, pitch=0.0, yaw=360.0),
             scale_min=unreal.Vector(0.75, 0.75, 0.75), scale_max=unreal.Vector(1.35, 1.35, 1.35), uniform_scale=True)
prune, _ = add(unreal.PCGSelfPruningSettings, 8)
spawn, sp = add(unreal.PCGStaticMeshSpawnerSettings, 9)
sel = sp.get_editor_property('mesh_selector_parameters')
entries = []
for mesh_path, w in SPRUCES:
    if not eal.does_asset_exist(mesh_path):
        print('  missing', mesh_path); continue
    e = unreal.PCGMeshSelectorWeightedEntry()
    d = e.get_editor_property('descriptor')
    d.set_editor_property('static_mesh', unreal.load_asset(mesh_path))
    for k, v in (('instance_start_cull_distance', 90000), ('instance_end_cull_distance', 120000)):
        try: d.set_editor_property(k, v)
        except Exception as ex: print('  ! descriptor', k, ex)
    e.set_editor_property('descriptor', d)
    e.set_editor_property('weight', w)
    entries.append(e)
sel.set_editor_property('mesh_entries', entries)
print('spruce entries', len(entries))

edge(land, samp, 'Out', 'Surface')
edge(samp, smpR, 'Out', 'Point'); edge(texR, smpR, 'Out', 'BaseTexture')
edge(smpR, smpA, 'Out', 'Point'); edge(texA, smpA, 'Out', 'BaseTexture')
edge(smpA, noise); edge(noise, filt); edge(filt, jit); edge(jit, prune); edge(prune, spawn)
edge(spawn, graph.get_output_node(), 'Out', 'Out')
eal.save_loaded_asset(graph)
print('graph saved', graph.get_path_name(), 'nodes', len(graph.get_editor_property('nodes')))
