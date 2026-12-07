"""Builds the landscape grass types of the Kumaon landscape material (run inside the editor, any map): tuned copies of four Landscape Pro grass types in
/Game/HimalayanTruckSim/Vegetation/Grass, so the pack stays untouched and the cost is ours to set:
  GT_HTS_Meadow   <- grass1_layer_grass       (grass clumps, flowers)           far grass layer capped at 90 m
  GT_HTS_Scrub    <- grass2_layer_grass       (grass bushes, bush)              capped at 60 m
  GT_HTS_Forest   <- forest_layer_main_v2     (boughs, ferns, clover)           ferns 20-45 m (the far fern LOD is a flat star that looks black from above)
  GT_HTS_Nettle   <- forest_layer_nessels_v2  (nettles)                         half the pack's density, capped at 60 m
Densities are instances per 10 x 10 m; start / end cull distances in cm. The landscape material (ue_landscape_material.py) weights them by its masks.
Usage: python Tools/kumaon/ue_run.py Tools/kumaon/ue_grass_types.py"""
import unreal

SRC = '/Game/ThirdParty/STF/Pack03-LandscapePro/Base/LandscapeGrassType/'
DST = '/Game/HimalayanTruckSim/Vegetation/Grass'
eal = unreal.EditorAssetLibrary
eal.make_directory(DST)

# name -> (source, density factor, max end cull cm, overrides {mesh name part: (density factor, start cm, end cm)})
PLAN = {
    'GT_HTS_Meadow': ('grass1_layer_grass', 1.0, 9000, {}),
    'GT_HTS_Scrub': ('grass2_layer_grass', 1.0, 6000, {}),
    'GT_HTS_Forest': ('forest_layer_main_v2', 1.0, 8000, {'farn': (1.0, 2000, 4500)}),
    'GT_HTS_Nettle': ('forest_layer_nessels_v2', 0.5, 6000, {}),
}

# mesh name start -> (scale min, max). The pack's scales stood grass tufts at 0.8 - 1.7 m and bushes at 2.4 m (measured 7 Dec 2026). Design values from the Bageshwar-Kanda road photo
# (weeds below the guard rail): tufts to 0.5 m, taller tufts, flowers and clumps to 0.9 m, the single bush to 1.7 m.
SCALE = {
    'sm_grassgroup01': (0.6, 1.5), 'sm_grassgroup02': (0.6, 1.4), 'sm_grassgroup03': (0.4, 1.0), 'sm_largeplant': (0.6, 1.2), 'sm_flowergroup': (0.6, 1.0),
    'sm_grass_bush': (0.4, 1.0), 'sm_bush01': (0.8, 1.4),
}


def pp_int(v): return unreal.PerPlatformInt(default=int(v))
def pp_float(v): return unreal.PerPlatformFloat(default=float(v))
def val(p):
    return getattr(p, 'default', p)


for name, (src, factor, cap, over) in PLAN.items():
    dst = '%s/%s' % (DST, name)
    if not eal.does_asset_exist(dst):                                  # never delete and recreate: the landscape material references these assets (a deleted reference silently removes the grass)
        eal.duplicate_asset(SRC + src, dst)
    g = unreal.load_asset(dst)
    g.set_editor_property('grass_varieties', unreal.load_asset(SRC + src).get_editor_property('grass_varieties'))      # start from the pack's values every run, then tune
    vs = list(g.get_editor_property('grass_varieties'))
    for v in vs:
        mesh = v.get_editor_property('grass_mesh')
        mn = mesh.get_name().lower() if mesh else ''
        f, start, end = factor, val(v.get_editor_property('start_cull_distance')), val(v.get_editor_property('end_cull_distance'))
        for part, (of, os_, oe) in over.items():
            if part in mn: f, start, end = of, os_, oe
        dens = val(v.get_editor_property('grass_density'))
        if end > 0 and end < start: end = start + 1000                      # (the pack has an entry with start 10000 > end 8000)
        if end > 0: end = min(end, cap)
        if end > 0 and start > end: start = int(end * 0.8)
        for part, (lo, hi) in SCALE.items():
            if mn.startswith(part):
                for axis in ('scale_x', 'scale_y', 'scale_z'): v.set_editor_property(axis, unreal.FloatInterval(lo, hi))
        v.set_editor_property('grass_density', pp_float(dens * f))
        v.set_editor_property('start_cull_distance', pp_int(start))
        v.set_editor_property('end_cull_distance', pp_int(end))
    g.set_editor_property('grass_varieties', vs)
    eal.save_loaded_asset(g)
    print('%-16s <- %-24s %d varieties, density x%.2f, cull end <= %d cm' % (name, src, len(vs), factor, cap))
