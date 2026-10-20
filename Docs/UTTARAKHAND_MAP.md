# The Uttarakhand map: what is in it and how it is built (runbook, 2026-10-21)

The whole landscape square of region `uttarakhand` (309 km real = 16.256 km game at 1:19 horizontal / 1:10 vertical, centre 29.95 N 79.30 E, 28.55-31.35 N and 77.71-80.89 E): Dehradun, Haridwar,
Rishikesh, the Char Dham roads (Badrinath, Gangotri), Nainital, Almora, Haldwani, parts of Himachal, the plains of Uttar Pradesh, far-west Nepal and the edge of Tibet. Nothing is placed by hand: every
layer is made from OpenStreetMap + SRTM by a tool that can be run again, and every tool takes the region from `HTS_REGION` (`Data/Regions/regions.json`), so the next map (Himachal, Ladakh, Nepal) needs
only its own extract and tiles. Why this layout: DECISIONS.md D21 / D22.

## What the map holds now
| Layer | Source | Amount | Tool |
|---|---|---|---|
| Ground | SRTM 1 arcsec, 20 tiles | 8129 x 8129 vertices of 2 m, 11-779 m game height | `Tools/kumaon/build_heightmap.py` |
| Roads | OSM highways trunk ... track | 66,823 pieces, 19,744 junction pads, 1,620 km game (NH 140, SH 127, MDR 83, ODR 399, VIL 733, TRK 138) -> 27,911 roads, 16,282 pads after the plugin; 2,661 mesh cells | python chain + plugin |
| Structures | roads x rivers, deep fills, stacked legs | 28 tunnels, 832 viaducts, 935 river bridges, 296 water decks | `structures.py`, plugin passes |
| Road furniture | barriers, walls, posts | 1,295 cells, 3.2 million triangles | `Tools/roads/barriers.py` |
| Rivers, lakes | OSM waterways, water polygons | 632 river splines, 325 lakes (Water plugin bodies with the plugin's own materials) | `build_rivers.py`, `build_lakes.py`, `ue_build_rivers.py` |
| Signs | places + refs + roads | 749 boards in 147 cells (Hindi + English), kit of 298 meshes | `Tools/roads/gen_sign_manifest.py` (ROAD_SIGNS.md), `ue_sign_kit_import.py` |
| Land cover | OSM landuse / natural | 53,558 polygons: forest 27 %, farmland 1.6 %, built-up 1 % of the landscape | `Tools/osm/pbf_extract.py` -> `build_landcover.py` |
| Biome, forest | altitude + slope + land cover | 4096 px texture, PCG graph `PCG_HTS_Forest` (test volume 3 x 3 km at Nainital) | `build_biome.py`, `ue_import_biome.py`, `ue_forest_region.py` |
| Places | OSM place nodes | 19,772: 17 cities, 123 towns, 3,790 villages, 13,226 hamlets, 434 peaks, 436 passes | `build_places.py` |
| Landmarks | `Data/Regions/<region>/landmarks.json` | 15 temples (Kainchi Dham with its own model), terraces carved by the plugin | `build_landmark_sites.py`, `place_landmarks.py`, `ue_landmarks_region.py` |
| Villages | places + roads + the Indian pack | 27,473 houses, shops, stalls along the roads of 5,202 places | `build_villages.py`, `ue_villages_import.py` |
| Not yet | | trail layer (28,600 OSM paths and footways are in `roads.json`), buildings from OSM footprints (741,000 centroids in `buildings.npz`, the hills are barely mapped), broadleaf forest, farm terraces, traffic | |

## Build it again (about 35 minutes of machine time, one command per step; `Tools/region/` holds reference copies of the scripts, the working copies live in `scratch/`)
1. **Data** (once, D: only): `Tools/osm/fetch_geofabrik.py` (central-zone, northern-zone, nepal), `Tools/osm/fetch_srtm.py`; `Tools/osm/pbf_extract.py --region uttarakhand` (roads, water, places, admin, land cover, buildings, points
   of interest; 16 minutes), `HTS_REGION=uttarakhand python Tools/kumaon/build_heightmap.py`.
2. **Python chain** (`uk_chain2.sh`, 17 minutes): rivers, lakes, `network.py` (OSM -> network, clipped to the landscape), `route_roads.py`, `finalize_roads.py` (pads, trims, heights, thinning), `structures.py`, `validate_network.py`.
3. **Plugin run** (`run_gen_region.sh <tag> <network json>`, 64 seconds, 8 GB): prepares the network, carves the ground, builds 2,661 cells, writes `scratch/uk_out/<tag>/` (carved.r16, net_prepared.json, cells, quality.json = the
   defect register with lat / lon, quality.tests.json = the 39 acceptance tests). `uk_report.py <dir>` prints the tables; `-MaxExamples=N` lists every offender of a test.
4. **Furniture** (`run_furn.py <net_prepared> <carved.r16> <out>`, 5 minutes), then **the editor** (`editor_import_uk.sh <tag> <furniture dir>`, 12 minutes: cells, landscape, furniture, water bodies, light region, camera) and
   `water_fix_uk.py` for the water materials.
5. **Environment** (`env_prep.sh`: places, land cover, biome; then in the editor `ue_import_biome.py`, `ue_forest_region.py`, `ue_landmarks_region.py`, `ue_villages_import.py`, `ue_sign_kit_import.py`). The landmark placement must run BEFORE
   step 3 (the plugin carve reads `landmark_placements.json` from the region folder and flattens the terraces).
6. **Main binary** after plugin changes: `main_rebuild.sh` (saves, closes the editor, builds, reopens). The dev copy `HtsDev` (`hdev_build.sh`, `hdev_cmd.sh`) builds and runs everything headless while the editor stays open.

## How to judge a run
`uk_report.py`, `pick_sites.py <quality.json> <kind>` (sites to look at), `montage_net.py` (top-down pictures with the network), `pv_at.py` (offline 3D view of a spot), `xsec.py` (carved against natural ground along a line),
`net_connect.py` / `ref_connect.py` (is the highway connected), the editor screenshot tool `Tools/shot.py`, and the panel picture `Hts.WorldGen.PanelShot`. Acceptance values of the last run (uk16): 23 of 39 tests fail with small
counts (HTS_WORLDGEN_PLUGIN.md, issue rows I31-I48): 112-121 main road ends in the open (65 of them have no road within 600 m in OpenStreetMap), 63 buried or floating spots, 1,600 bends tighter than half the road width (most within
10 % of it), pad overlaps (invisible: same material), short bridge decks that leave a fill ridge (I46).

## Known limits and the next steps
- Towns are thin: the density cap of the Python stage keeps about 600 m of road per 256 m cell, so Dehradun (118 km of streets in one game square kilometre in the data) keeps its main roads only. The cap is a number in `finalize_roads.py`.
- Houses are placed by type and population (OpenStreetMap has few buildings in the hills); they use the producer's models, three of the pack's meshes (House_Village_A, Shop_B, Shop_Kiosk_A, Shop_PaanKiosk_A) have no textures and are not used.
- Forests: only the test volume exists; a partitioned runtime volume over the whole map is the next step. Landscape paint by land cover (fields, forest floor, built-up) needs a second texture in the landscape material.
- Neighbouring regions: roads end at the landscape border (the plugin clamps them there); a shared frame and shared border points are planned (D21).
