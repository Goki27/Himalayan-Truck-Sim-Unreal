# The Uttarakhand map: what is in it and how it is built (runbook, 2026-10-21)

The whole landscape square of region `uttarakhand` (309 km real = 16.256 km game at 1:19 horizontal / 1:10 vertical, centre 29.95 N 79.30 E, 28.55-31.35 N and 77.71-80.89 E): Dehradun, Haridwar,
Rishikesh, the Char Dham roads (Badrinath, Gangotri), Nainital, Almora, Haldwani, parts of Himachal, the plains of Uttar Pradesh, far-west Nepal and the edge of Tibet. Nothing is placed by hand: every
layer is made from OpenStreetMap + SRTM by a tool that can be run again, and every tool takes the region from `HTS_REGION` (`Data/Regions/regions.json`), so the next map (Himachal, Ladakh, Nepal) needs
only its own extract and tiles. Why this layout: DECISIONS.md D21 / D22.

## What the map holds now
| Layer | Source | Amount | Tool |
|---|---|---|---|
| Ground | SRTM 1 arcsec, 20 tiles | 8129 x 8129 vertices of 2 m, 11-779 m game height | `Tools/kumaon/build_heightmap.py` |
| Roads | OSM highways trunk ... track | 66,823 pieces, 19,744 junction pads, 1,620 km game (NH 140, SH 127, MDR 83, ODR 399, VIL 733, TRK 138) -> 27,962 roads, 16,290 pads after the plugin; 2,662 mesh cells | python chain + plugin |
| Structures | roads x rivers, deep fills, stacked legs | 28 tunnels, 832 viaducts, 935 river bridges, 296 water decks | `structures.py`, plugin passes |
| Road furniture | barriers, walls, posts | 1,291 cells, 3.2 million triangles | `Tools/roads/barriers.py` |
| Rivers, lakes | OSM waterways, water polygons | 632 river splines, 325 lakes (Water plugin bodies with the plugin's own materials) | `build_rivers.py`, `build_lakes.py`, `ue_build_rivers.py` |
| Signs | places + refs + roads | 768 boards in 149 cells (Hindi + English), kit of 298 meshes | `Tools/roads/gen_sign_manifest.py` (ROAD_SIGNS.md), `ue_sign_kit_import.py` |
| Gantries | the biggest junction approaches of 10 cities | 20 overhead gantries (984 instances of 98 meshes, 13 on NH and 7 on SH, 59 bilingual board lines; Dehradun has none: the roads round it are thinned) | `Tools/roads/gen_gantries.py` (ROAD_SIGNS_GANTRY.md), `ue_gantry_import.py` |
| Land cover | OSM landuse / natural | 53,558 polygons: forest 27 %, farmland 1.6 %, built-up 1 % of the landscape | `Tools/osm/pbf_extract.py` -> `build_landcover.py` |
| Biome, ground | altitude + slope + land cover; roads, cuts | 4096 px textures `T_HTS_KumaonBiome` (conifer, broadleaf, undergrowth, allowed) and `T_HTS_KumaonGround` (road edge distance, farmland, built-up, bare + cuts), BC7 | `build_biome.py`, `build_ground.py`, `ue_import_biome.py` |
| Forest | biome + carved heights, clear of water, houses, terraces | 922,000 trees (494,000 conifer, 428,000 broadleaf, 22 meshes), 15,000 instanced components, cull 2.2-2.8 km; the limits follow the REAL slope (`HTS_SLOPE_MODE=real`, default; `game` = first version) | `build_forest.py`, `ue_forest_meshes.py`, `ue_forest_bake.py` (D23) |
| Rocks | carved slopes, cut faces, road distance | 60,000 cliff faces and large boulders (cull 2.2-2.8 km) and 118,000 boulders along verges and cut faces (cull 700-1,000 m), 13 meshes, never in a lane or its 2.5 m margin | `build_rocks.py`, `ue_rock_meshes.py`, `ue_rocks_bake.py` |
| Landscape paint + grass | biome + ground masks, slope, altitude | Landscape Pro rock / litter / dirt / grass photoscans, snow, fields, canopy colour far away; 4 landscape grass types | `ue_landscape_material.py`, `ue_grass_types.py` |
| Places | OSM place nodes | 19,772: 17 cities, 123 towns, 3,790 villages, 13,226 hamlets, 434 peaks, 436 passes | `build_places.py` |
| Landmarks | `Data/Regions/<region>/landmarks.json` | 15 temples (Kainchi Dham with its own model), terraces carved by the plugin | `build_landmark_sites.py`, `place_landmarks.py`, `ue_landmarks_region.py` |
| Villages | places + roads + the Indian pack | 27,685 houses, shops, stalls along the roads of 5,205 places | `build_villages.py`, `ue_villages_import.py` |
| Not yet | | trail layer (28,600 OSM paths and footways are in `roads.json`), buildings from OSM footprints (741,000 centroids in `buildings.npz`, the hills are barely mapped), farm terraces, rocks / boulders along the roads, undergrowth by the B channel, traffic | |

## Build it again (about 35 minutes of machine time, one command per step; `Tools/region/` holds reference copies of the scripts, the working copies live in `scratch/`)
1. **Data** (once, D: only): `Tools/osm/fetch_geofabrik.py` (central-zone, northern-zone, nepal), `Tools/osm/fetch_srtm.py`; `Tools/osm/pbf_extract.py --region uttarakhand` (roads, water, places, admin, land cover, buildings, points
   of interest; 16 minutes), `HTS_REGION=uttarakhand python Tools/kumaon/build_heightmap.py`.
2. **Python chain** (`uk_chain2.sh`, 17 minutes): rivers, lakes, `network.py` (OSM -> network, clipped to the landscape), `route_roads.py`, `finalize_roads.py` (pads, trims, heights, thinning), `structures.py`, `validate_network.py`.
3. **Plugin run** (`run_gen_region.sh <tag> <network json>`, 64 seconds, 8 GB): prepares the network, carves the ground, builds 2,661 cells, writes `scratch/uk_out/<tag>/` (carved.r16, net_prepared.json, cells, quality.json = the
   defect register with lat / lon, quality.tests.json = the 39 acceptance tests). `uk_report.py <dir>` prints the tables; `-MaxExamples=N` lists every offender of a test.
4. **Furniture** (`run_furn.py <net_prepared> <carved.r16> <out>`, 5 minutes), then **the editor** (`editor_import_uk.sh <tag> <furniture dir>`, 12 minutes: cells, landscape, furniture, water bodies, light region, camera) and
   `water_fix_uk.py` for the water materials.
5. **Environment** (`env_prep.sh`: places, land cover, biome, then `build_ground.py` and `build_forest.py --r16 <run>/carved.r16` (25 s); then in the editor `ue_import_biome.py` (both textures),
   `ue_build_tree_materials.py`, `ue_tree_lods.py`, `ue_forest_meshes.py`, `ue_forest_bake.py`, `build_rocks.py` + `ue_rock_meshes.py` + `ue_rocks_bake.py`, `ue_grass_types.py`, `ue_landscape_material.py`, `ue_landmarks_region.py`, `ue_villages_import.py`, `ue_sign_kit_import.py`).
   The landmark placement must run BEFORE step 3 (the plugin carve reads `landmark_placements.json` from the region folder and flattens the terraces). The forest is baked from the carved
   heights: bake it again after every plugin run (the trees follow the ground).
5b. **After every new plugin run, in this order** (the order matters, 2026-10-21 refresh to `uk17e` took 25 minutes of machine time plus the two side sessions): (1) `uk_env_rebuild.sh <tag>` (carved heights, biome, ground, villages, forest, rocks: 40 s) and `run_furn.py` (furniture, 6.5 minutes) in the background; (2) the sign generator (`gen_sign_manifest.py --region uttarakhand --tag <tag>`, 8-10 minutes, needs the villages of step 1) and AFTER it the gantry generator (`gen_gantries.py --tag <tag>`, it keeps clear of sign posts and village buildings); (3) in the editor: `ue_import_biome.py`, `ue_villages_import.py`, `ue_forest_bake.py`, `ue_rocks_bake.py`, `Hts.WorldGen.ImportCells <run>/cells` (3 minutes), `editor_import_uk_part2.sh <tag> <furniture dir> <x> <y>` (landscape 4 minutes, furniture, water, region, camera), `ue_sign_kit_import.py` (with `{"import_meshes": false}` in `Data/Generated/ue_signs_args.json` when the kit did not change), `ue_gantry_import.py`; (4) `cell_slots_check` against `<run>/cells/manifest.json` must say mismatch 0, then pictures of the places that changed (`Tools/region/review_new_links.py <old> <new>` lists them, `cmp_tests.py <tag> <tag>...` compares the acceptance tests of runs).
6. **Main binary** after plugin changes: `main_rebuild.sh` (saves, closes the editor, builds, reopens). The dev copy `HtsDev` (`hdev_build.sh`, `hdev_cmd.sh`) builds and runs everything headless while the editor stays open.

## How to judge a run
`uk_report.py`, `pick_sites.py <quality.json> <kind>` (sites to look at), `montage_net.py` (top-down pictures with the network), `pv_at.py` (offline 3D view of a spot), `xsec.py` (carved against natural ground along a line),
`net_connect.py` / `ref_connect.py` (is the highway connected), the editor screenshot tool `Tools/shot.py`, and the panel picture `Hts.WorldGen.PanelShot`. Acceptance values of the last run (uk17e, the one in the editor): 22 of 39 tests fail with small
counts (HTS_WORLDGEN_PLUGIN.md, issue rows I31-I51): 100 main road ends in the open (about 25 have no road within 600 m in OpenStreetMap), 64 buried or floating spots, 1,600 bends tighter than half the road width (most within
10 % of it), pad overlaps (invisible: same material), short bridge decks that leave a fill ridge (I46).

## Known limits and the next steps
- Highways that end in the open: 100 main road ends (acceptance N06, 119 before the plugin joined broken highways, HTS_WORLDGEN_PLUGIN.md I51), of them about 25 are real data ends (at the border of the map or where the data stops), the others broken chains at compressed hairpins or links that the carve could not hold: I50 has the diagnosis (the NH109 above Kathgodam, 945 / 3554, is one road again) and the debugging recipe (a 10 s window run of the finalize step).
- Towns are thin: the density cap of the Python stage keeps about 600 m of road per 256 m cell, so Dehradun (118 km of streets in one game square kilometre in the data) keeps its main roads only. The cap is a number in `finalize_roads.py`.
- Houses are placed by type and population (OpenStreetMap has few buildings in the hills); they use the producer's models, three of the pack's meshes (House_Village_A, Shop_B, Shop_Kiosk_A, Shop_PaanKiosk_A) have no textures and are not used.
- Cut and fill faces of the road carve (|carved - natural| > 0.4 m, 24 % of the Nainital hills, 13 % of the whole map): cuts deeper than 2.5 m and fills higher than 6 m stay bare (no trees, bare-earth paint), the rest grows trees again (`HTS_CARVE_TREES`). Deep cuts of the hairpin roads remain big brown faces.
- Forest density follows `--conifer` / `--broadleaf` (stems per hectare in full forest, now 190 / 150; the real stand is 200-400); the far hills show the canopy colour of the landscape material beyond 2.8 km. The editor
  streams the instanced cells with the region loaded; a packaged build needs the HLOD of the forest cells (D5) and `r.Streaming.PoolSize` in DefaultEngine.ini (the editor session was set to 6000 MB by hand).
- The field patches are voronoi cells (a hexagon pattern shows from the air): replace with the farmland polygons of OpenStreetMap plus terrace stripes along the contours.
- Neighbouring regions: roads end at the landscape border (the plugin clamps them there); a shared frame and shared border points are planned (D21).
- Pitfall (2026-10-21): never delete and recreate an asset that other assets reference (the needle material instances of the spruces, the grass types of the landscape material): the references turn
  into empty slots without a message; the spruces rendered with the grey default material (pale, faceted trees) until the slot was set again. The tool scripts update such assets in place; after any
  rebuild run a scan for empty material slots (`Tools/kumaon/ue_scan_empty_materials.py`: every static mesh of Vegetation/Trees, Indian/Village, Roads/Signs/Kit, Landmarks).
