# Kumaon map (Unreal) - how it is built

> **Status 2026-10-23: partly historic.** Sections 1 (scale), 2 (sources, licences) and 4b (licence notes) are current. The pipeline of section 3 (RoadBuilder era, Python only) and the next steps of section 5 were replaced by the whole-landscape region map `UTTARAKHAND_MAP.md`, the C++ plugin `HTS_WORLDGEN_PLUGIN.md` and the run instructions in `RUNBOOK_ROADS.md`; start from `README.md`.

Producer direction 2026-10-18: build the level and road system before the truck physics; the FULL Kumaon map first,
with all six districts (Almora, Bageshwar, Champawat, Nainital, Pithoragarh, Udham Singh Nagar), from good research.
District research: `Docs/Research/KUMAON_DISTRICTS.md` (extends the Unity sheets `ROAD_NETWORK_UTTARAKHAND.md`,
`LANDMARKS_KUMAON.md`, `FREIGHT_FLOWS_KUMAON.md` in the Unity project's Docs/Research).

## 1. Scale (the decisions)
| What | Value | Why |
|---|---|---|
| Horizontal | 1 game m = 19 real m | ETS2 rural scale; producer decision 2026-10-14 (show and pay real km, drive compressed km) |
| Vertical | 1 game m = 10 real m | real ghats climb 3-5 %; at 1:19 flat and 1:10 up they become 6-9 % with 10-12 % pitches: tough hill roads, still drivable. 1:19 vertical would flatten the Himalaya into hills; 1:5 would make most roads 15 %+ |
| Slopes | about 1.9 x real | valley sides look like the real cut-into-cliff Himalayan roads; real roads are benched into 30-40 deg slopes |
| Road widths | real (not compressed) | NH 7 m, SH 5.5 m, other district roads 3.75 m; a dual carriageway becomes one 4-lane road |
| Real altitude | game z x 10 | biomes and snow use the real altitude (sal < 1000 m, chir pine 1000-2000 m, oak / rhododendron / deodar 1800-3000 m, alpine > 3500 m) |

Result: Kumaon (about 225 x 230 km real, 21,000 km2) is about 12 x 12 km in game. The landscape is 16.26 x 16.26 km:
Kumaon plus about 40 km (real) of Garhwal, Nepal, Tibet and the Uttar Pradesh plains around it as scenery.
Game road length came out at 1:22 of real (real hairpins smaller than ~76 m vanish at this scale; step 3 puts
designed hairpins back where the grade needs them).

## 2. Sources and licences
| Data | Source | Licence / credit |
|---|---|---|
| Elevation | SRTM-based 1-arcsecond "skadi" tiles, AWS Open Data `elevation-tiles-prod`, N28-N30 x E078-E081 (12 tiles, 163 MB) | SRTM is public domain (NASA/USGS); credit "Elevation: NASA SRTM via AWS Terrain Tiles" |
| Roads, rivers, places, district borders | OpenStreetMap via the Overpass API, 2026-10-18 extract, bbox 28.70-30.60 N, 78.70-81.10 E | ODbL: credit "(c) OpenStreetMap contributors" in the game credits and store page |
Raw files: `Data/Raw/dem`, `Data/Raw/osm` (not in git; re-download with the URLs above).

## 3. Pipeline (re-runnable; every step is a script)
| Step | Script | Output |
|---|---|---|
| 1 terrain | `-Task=BuildHeightmap` (C++, I121; was `Tools/kumaon/build_heightmap.py`) | `Data/Generated/kumaon_base.r16` (8129 x 8129, 2 m quads), `kumaon_base_z.npy`, `kumaon_base.json` (the preview picture of the Python tool is not made any more) |
| 2 roads | `Tools/kumaon/build_roads.py` | `kumaon_roads.json`: OSM trunk / primary / secondary inside Kumaon + 15 km beyond the border, joined between junctions, compressed, smoothed (DP 4 m + Chaikin), profile fitted to <= 10 / 11 / 12 % with one shared height per junction |
| 3 carving | `Tools/kumaon/carve.py` | `kumaon_carved.r16`: carriageway + 1.5 m shoulders + 1 m drain flat, cut faces 1 : 0.6, fill 1 : 1.5, max 40 m out; `kumaon_roads_preview.png` |
| 4 level | `Tools/kumaon/ue_build_level.py` (run in the editor: `python Tools/kumaon/ue_run.py Tools/kumaon/ue_build_level.py`) | `/Game/HimalayanTruckSim/Maps/Kumaon`: World Partition map, landscape (edit layer "Layer" = pipeline, "Artist_Sculpt" = artists), sky/sun/fog, one `HtsRoad` actor per road under Roads/NH, Roads/SH, Roads/ODR |
| 4b RoadBuilder | `Tools/kumaon/build_strokes.py` then `ue_road_styles.py`, `ue_rb_full.py` (editor) | through-road strokes + branch connections -> one RoadBuilder road per stroke, junctions built by the plugin; `kumaon_rb_geometry.json` = the final centre line and edges (the road defines the terrain: carve.py re-carves to it) |
| 5 rivers | `Tools/kumaon/build_rivers.py` | `kumaon_rivers.json`: OSM rivers in the valley floor (snapped to the lowest ground within 12 m, forced downhill, width clamp(real / 3, 5, 24) m); carve.py cuts a 1.2 m bed with 1 : 1.5 banks; `ue_build_rivers.py` spawns Water-plugin rivers (one WaterZone, local tessellation 4 km) |
| 6 bridges | `Tools/kumaon/build_bridges.py` | `kumaon_bridges.json`: every road x river crossing more than 1 m above the water; span = river width + 8 m; carve.py leaves the valley under the span |
| 7 furniture | `Tools/blender/make_road_furniture.py` (meshes), `Tools/kumaon/place_furniture.py`, `ue_import_furniture.py` | BRO parapets where the edge drops > 1.5 m, km stones every 5 real km, bridge decks / rails / piers; hierarchical instances per 1 km cell |
| 8 markings | `Tools/kumaon/ue_markings.py` | IRC:35 - NH / SH dashed white centre + solid edges, ODR none; applied in place to built roads |
| 8b lakes | `Tools/kumaon/build_lakes.py` | `kumaon_lakes.json`: OSM lakes / reservoirs >= 1 ha (94: Naini, Naukuchiatal, Nanak Sagar...), water level = 15th percentile of the shore ground - 0.2 m; carve.py cuts the bed (1 : 2 under water); `ue_build_rivers.py` spawns Water-plugin lakes with the rivers |
Editor commands used by step 4 live in the editor-only module `HimalayanTruckSimEditor` (`UHtsMapBuildLibrary`).
Constants (scales, landscape size, heights) are in `Tools/kumaon/mapspec.py`; the map centre is in `geo.py`.

## 4. Numbers from the first build (2026-10-18 evening)
- Heights: real 101 .. 7,794 m (Nanda Devi area) -> game 10 .. 779 m; no clipped vertices; no DEM voids.
- Districts measured from OSM: Almora 3,138 km2, Bageshwar 2,237, Champawat 1,757, Nainital 3,969, Pithoragarh 7,228,
  Udham Singh Nagar 2,641 (official: 3,144 / 2,241 / 1,766 / 4,251 / 7,090 / 2,542).
- Roads: 1,500 roads between junctions; real 4,896 km -> game 218 km (NH 81 km, SH/primary 96 km, secondary 42 km).
  Profile: cut p95 2-9 m, max 44 m; fill p95 3-6 m, max 42 m (these become cuttings, retaining walls and bridges).
  35 short spots still exceed the grade limit at a junction (flagged `needs_switchbacks` in the JSON).

## 4b. Licence notes (KUMAON_DISTRICTS.md section 5)
- The game is a Produced Work from OSM: credit "(c) OpenStreetMap contributors". Never ship `kumaon_roads.json` or any
  other extracted OSM data file in the game build (that would fall under ODbL share-alike).
- Kalapani-Lipulekh is disputed with Nepal: no labelled border line there.

## 5. Next steps
1. Contour routing: re-lay each road along the compressed contours (A* with grade and radius limits) instead of
   squeezing the real polyline, so curves stay drivable without deep cuts; hairpins per IRC:52-2019: inner radius
   >= 14 m, apex width 11.5 m (2-lane) / 9 m (1-lane), <= 2.5 % through the bend, 15 m transitions, >= 60 m apart.
   Grades: normal 5-6 %, exceptional 7-8 % for <= 100 m (our compressed map allows up to 10-12 % today).
2. Road meshes v2: lane markings by class (NH yellow / white edge lines), drains, BRO parapets on the valley side,
   km stones (NH yellow, SH green), bridges where fill > 8 m, retaining walls where cut > 12 m.
3. Rivers (Gaula, Kosi, Ramganga, Saryu, Gori, Kali, Sharda, Pindar) from OSM as water bodies in the carved valleys.
4. Towns and junction places from KUMAON_DISTRICTS.md (district HQs first) as editable place actors with names.
5. PCG dressing by real altitude and slope (forest bands, terraces, villages), streamed by World Partition.
6. Landscape material v2 (rock on cuts, terraces, snow by altitude) and a first lookdev pass against The Bus / ETS2.
