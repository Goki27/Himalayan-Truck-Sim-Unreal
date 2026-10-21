# Benchmark: environment of the Uttarakhand map (2026-10-21)

What the map looks like after the environment pass (forest, rocks, grass, ground paint, villages, signs) and what it costs. All pictures: the editor viewport at 2647 x 1689 (halved here), Epic scalability,
Lumen + virtual shadow maps + TSR, the whole landscape loaded as streamed (3 km region around the showcase spot), sun low in the south-west.

Pictures 01-09 and 13 were taken before the exposure fix (bias +1.0) and with the first vegetation limits; 10-12 and 14-19 show the final look.

| # | Picture | What it shows |
|---|---|---|
| 01 | `01_hero_aerial.png` | the showcase pose (Nainital - Haldwani corridor, camera 45 m up): conifers above 1,600 m, broadleaf mix below, bare ridges, snow peaks far north |
| 03 | `03_driver_sh10_a.png` | cab height on SH 10: crash barrier, tea stalls, spruces with their own needle colour, edge lines and centre dashes |
| 05 | `05_viaduct.png` | a 426 m viaduct (deep fill turned into a bridge by the plugin) |
| 06 | `06_direction_board.png` | a bilingual direction board of the sign kit (Nainital / Bhimtal / Almora), 15 % smaller than the first version |
| 08 | `08_forest_floor.png` | forest floor: litter texture, nettles and ferns (landscape grass), broadleaf stems |
| 09 | `09_road_cut_rocks.png` | a cut slope with boulders (baked rocks) and scrub |
| 10 | `10_hero_road_joined_aerial.png` | the NH109 above Kathgodam (945 / 3554) after the broken-highway link (road run uk17e): the lower leg climbs the slope and meets the winding road above; before, it ended in a turning disc 78 m below it |
| 11 | `11_hero_road_joined_junction.png` | the T junction at the top of the ramp, seen from above (lane markings, retaining wall, crash barrier, tea stalls) |
| 12 | `12_hero_ramp_driver.png` | the ramp at cab height: 29 % mean grade, the steepest road piece the link rule makes (Docs/DECISIONS.md D24) |
| 13 | `13_nainital_hills_before.png` | the hills round Nainital before the vegetation pass: brown bare faces (forest stopped at 54 degrees game slope, 220 m town clearing) |
| 14 | `14_nainital_hills_after.png` | the same pose after: forest to 65 degrees game (45 real), town clearing 45 m; the cut faces of the road carve stay bare |
| 15 | `15_showcase_final_look.png` | the showcase pose with the final look (vegetation pass + exposure) |
| 16 | `16_gantry_driver.png` | an overhead gantry (Haldwani, SH 5: Lalkuan / Gadarpur / Rudrapur, bilingual) from 70 m ahead, first gantry import into the editor |
| 17 | `17_direction_board_nh109.png` | a new bilingual board on the joined NH109 above Kathgodam (Nainital / Betalghat / Bageshwar) |
| 18 | `18_haldwani_valley.png` | Haldwani, the valley floor with the village houses, the SH 5 road snaking in, forest on the foothills (final look) |
| 19 | `19_nainital_exposure_before.png` | the pose of 14 with the engine default exposure bias +1.0 (new forest): pale concrete roads, grey sky, flat hills; 14 is the same frame with bias -0.4 |
| 20 | `20_haripura_water_before.png` | the Haripura Reservoir before the water zone binding: a dry brown bed with the shore lines (no water info texture, I53) |
| 21 | `21_haripura_water_after.png` | the same pose with water: lake, river inflow, shore foam |
| 22 | `22_tehri_reservoir.png` | the Tehri reservoir with the road cut into its slopes, snow range behind (the whole landscape loaded) |
| 23 | `23_temple_before_tilted.png` | Kainchi Dham before the fix: the temple lies tilted on the slope (`Rotator(0, yaw, 0)` set the pitch) |
| 24 | `24_temple_naina_devi_after.png` | the Naina Devi temple after the fix, upright on its terrace with steps, Himalaya behind |
| 25 | `25_haridwar_village.png` | the plains at Haridwar: village houses and shops, a river with water, forest on the foothills |
| 26 | `26_kathgodam_forest_fixed.png` | the Kathgodam slope after the dead-tree meshes left the forest (no black blobs) |

## Reference, ours, gap, fix, proof

| Topic | Reference (ETS2 / SnowRunner / The Bus) | Ours now | Gap | Fix | Proof |
|---|---|---|---|---|---|
| Exposure and contrast | ETS2 / SnowRunner: mid-grey asphalt with readable white lines, deep green forest, blue sky with cloud shapes | physically based sun (75,000 lux) with histogram auto exposure and, until 2026-10-21, the engine default bias +1.0 (the unbound post process volume had no override): everything about 1.4 EV too bright, roads like pale concrete, grey-white sky, flat hills | no colour grading, vignette or sky tuning, low sun in the south-west gives long shadows only in the evening pictures | `auto_exposure_bias -0.4` (override on) on the PostProcessVolume of the Kumaon map | 14 / 19, 15, 10-12 |
| Vegetation on steep ground | SnowRunner: forest on every slope the real terrain carries | 922,000 trees: limits by the REAL slope (45 degrees real = 65 game), town clearings 45 m / 25 m, rock paint from 65 degrees game; cut faces of the carve stay bare | deep cut and fill faces of roads (24 % of the Nainital hills carved > 0.4 m) | `build_biome.py` / `build_forest.py` (`HTS_SLOPE_MODE`, `HTS_CARVE_TREES`), `ue_landscape_material.py` | 13 / 14 |
| Forest density and variety | SnowRunner: dense mixed forest, 3-6 tree species per biome, undergrowth | 922,000 baked trees (22 meshes, conifer 190 and broadleaf 150 stems per ha in full forest, limits by the real slope), undergrowth by landscape grass | stands are less dense than the real 250-400 stems/ha, far hills only canopy colour beyond 2.8 km, no dead wood | `build_forest.py --conifer / --broadleaf`; HLOD of forest cells for the packaged build | 01, 08; GPU 17-24 ms at 2647 x 1689 |
| Tree orientation | upright | upright (PCG's slope aligned points leaned: fixed by baking yaw only) | none | `build_forest.py` | 01, 03 |
| Ground | ETS2 / SnowRunner: photoscanned layers with grass, mud, rock by slope and road wear | 4k Landscape Pro layers (rock, litter, dirt, grass) + snow + fields, gravel verge from a road distance field, canopy colour far away | field patches are procedural (warped voronoi), no mud / wheel ruts, no terrace stripes | `ue_landscape_material.py`, `build_ground.py`; terraces and OSM farmland polygons next | 03, 09 |
| Rocks | ETS2 Scandinavia / SnowRunner: boulders along cuts, cliff faces on steep slopes | 60,000 cliff faces and large boulders + 118,000 boulders, clustered, partly buried | upright only (no align to slope), no rock cuts that match the cut face | `build_rocks.py`; slope alignment needs a C++ change in `SpawnInstancedPerCell` | 09 |
| Grass | SnowRunner: grass that bends and thins out with distance | landscape grass (4 tuned types, culled 45-90 m, no grass on the road verge) | no wind interaction with the truck, no flowers by season | `ue_grass_types.py` | 03, 08 |
| Signs | ETS2: readable direction boards with distances | 749 boards in 147 cells, Hindi + English, 15 % smaller boards | gantries over the big junctions are in progress; dead ends have no sign | blender-signs session, `ue_sign_kit_import.py` | 06 |
| Performance | 60 fps at 1080p High | 19-24 ms GPU at 2647 x 1689 (22.2 showcase, 24.2 Nainital aerial, 19.5 forest floor, after the vegetation pass) (about 4.5 megapixel) in the densest views, 3,400-9,000 draws, 3.4-5.5 million primitives | no measurement in a packaged build, no truck yet | LODs (4-5 per tree, billboard last), cull 2.2-2.8 km trees / 0.7-1 km boulders, no ray tracing / collision on instances | `Tools/region/perf_at.py` (ProfileGPU in the log) |

Known defects of this pass: see `Docs/UTTARAKHAND_MAP.md` (limits) and `Docs/HTS_WORLDGEN_PLUGIN.md` (I46, I50).
