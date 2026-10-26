# Toll plazas and railway stations (2026-10-26)

Producer order 2026-10-26: "start building the toll station and the modular train station which will be placed in our game; do research properly; wherever there is a toll, add this." Two Blender kits modelled from scratch (nothing taken from the Fab listing or from the producer's dropped model), a C++ stage that places them where the map data has a toll node or a railway station node, tests for every part, the import runbook and the hand-over to the traffic AI. Research and evidence tags: `Docs/Research/TOLL_AND_STATION_REFERENCE.md`. Credits: `Docs/CREDITS.md`.

## 1 What exists

| Part | Where | State |
|---|---|---|
| Toll plaza kit, 32 pieces, 7,108 triangles | `Data/Furniture/TollKit/*.fbx` + `toll_kit_manifest.json`, built by `Tools/blender/make_toll_kit.py` | modelled, rendered, checked (414 checks), FBX re-import checked (540) |
| Train station kit, 36 pieces, 4,529 triangles | `Data/Furniture/StationKit/*.fbx` + `station_kit_manifest.json`, `Tools/blender/make_station_kit.py` | the same |
| Textures: six generated PBR sets, 1024 px (albedo, normal, ORM) | `Data/Furniture/InfraTextures/*.png`, made by `Tools/blender/hts_infra.py` (own noise code: no outside pixel) | done |
| Placement stage `-Task=Infra` | `Plugins/HtsWorldGen/.../HtsInfra{Kit,Geo,Toll,Station,Run,Audit}.cpp`, `Public/HtsInfra.h`, `HtsInfraCommand.cpp` | 51 tests / 203 checks green (unit, integration, 33 break tests), acceptance tests IN01-IN15 |
| Materials, level import | `HtsInfraMaterials.cpp` (`-Task=InfraMaterials`), level tool `ImportInfra`, `Hts.Infra.*` and `Hts.LevelTools.ImportInfra` automation tests | written; `Hts.Infra.*` (also on the imported meshes) and `Hts.LevelTools.ImportInfra` green in a private build; see section 7 |
| Terrain flattening and clearing | `infra_pads.json` is read by the carve, forest, rock and house stages like `fuel_pads.json` | written, test `Hts.Infra.CarveInput` |
| Railway lines | `rail.json` added to `-Task=BuildOsmLayers` (ways with `railway=rail / narrow_gauge`) | written |

## 2 The kits

### Conventions (as the sign kit and the vehicles)
1 unit = 1 m, Z up, ground z = 0, FBX export `axis_forward -Y`, `axis_up Z`, `FBX_SCALE_ALL`. **Travel direction +X, the LEFT of a driver is +Y** (traffic drives on the left), origin on the ground at the footprint centre. The FBX import turns Blender +Y into Unreal -Y, so a kit instance at the plaza reference `P` with heading psi (`atan2(dy, dx)` of the travel direction in game axes) lands at `P + R(psi) * (x, -y)` with yaw `psi - kit yaw` (`HtsInfraInternal.h`, `ToWorld`, test `unit_transform`). A mirrored station flips y and the yaw sign.

### Materials and textures
Six tileable sets made by `hts_infra.py` (spectral noise, periodic by construction; no texture of any other source): Concrete, Paint, Metal, Stone, Roof (corrugated), Rubber; each `T_HTS_Infra_<Set>_A / _N / _ORM` at 1024 px (limit 2048). The albedo is grey: **the vertex colour tints it** (cream, maroon, yellow, blue ...), so one set gives every colour. UVs are world metres (one repeat = 2 m). Slots: `M_HTS_Infra_Concrete / Paint / Metal / Stone / Roof / Rubber`, `M_HTS_Infra_Glass_Clear` (named `*_Glass_*`: translucent), `M_HTS_Infra_Lamp_Red / Green / Amber / White` (emissive, parameter `Strength`), `M_HTS_Infra_Display` (blank: parameters `Display` texture and `Brightness`: the rate numbers of the toll board), `M_HTS_Sign_White / Black` (lettering). The Unreal materials are made by `-Task=InfraMaterials` (the textured ones wire albedo x vertex colour, the ORM channels and the normal map; the texture settings are switched to normal map / mask there).

### Collision
Every piece that is solid carries simple collision boxes named `UCX_<mesh>_NN` in its FBX (the engine's own FBX import turns them into the simple collision of the mesh; the headless importer only switches the automatic collision off). Signs, tracks, rumble strips, cones and the roofs have none (a truck must roll over the rails and the rumble strips; the canopy is above 5.5 m).

### LODs
The pieces are light (the whole toll kit is 7,108 triangles, the whole station kit 4,529) and instanced with cull distances (toll 1,200 / 1,800 m, station 1,500 / 2,200 m, lettering 400 / 700 m). **No LODs and no engine LOD group**: setting the group (LargeProp / SmallProp) on the imported meshes rebuilt LOD0 and moved three pieces by up to 18 cm (found by `Hts.Infra.RealAssets`), so the task was removed. If the kits need LODs later, make them in Blender (the fbxkit import takes `_LODn` objects).

### Real sizes (research tags in the research file)
| Thing | Value | Source |
|---|---|---|
| Lane between islands | 3.4 m (code 3.2 m, +0.2 for a keyboard driver), pitch 5.3 m with a 1.9 m island | IRC SP:84 [A] |
| Island | 1.9 m wide, 0.20 m kerb, yellow / black blocks, 12 m core + 2 noses of 3 m with a crash cushion | SP:84 [A] / [E] |
| Booth | 2.4 x 1.6 x 2.8 m, window sill 0.9 m over the road, windows to both lanes, door at the back, roof AC unit and beacon; double booth = two cabins | sill [A], size [E] |
| Canopy | module 5.3 x 13 m per lane, beam lowest edge 5.5 m, columns round on the islands, never in a lane | SP:84 [A] |
| Boom barrier | housing + separate arm, 3.8 m, red / white; the arm turns on x about its hinge at (0, 0, 1.0) of the housing | [E] |
| Lane signs | green "E-TOLL" / "ई-टोल", yellow "CASH" / "नकद", blue "ALL VEHICLES" / "सभी वाहन" with a red lens and a green lens; no brand text | [A] lane signal rule |
| Rate board | 3.4 x 2.3 m, Hindi + English vehicle classes, blank numbers column (display slot) | Fee Rules 2008 [A] |
| Platform | top 0.84 m over the rail head (rail head z 0.20, ground z 0), coping face 1.675 m from the track centre, side platform 4.5 m, island 6.0 m, yellow line + tactile band | IRSOD slides [B] |
| Track | broad gauge 1.676 m, 60 kg rails (UIC60 profile), sleepers 2.6 m every 0.6 m on ballast | [B] |
| Foot overbridge | 6.5 m clear over the rail head (25 kV), 3.0 m wide, stairs 19 risers x 0.16 m in two flights | [B] |
| Structure gauge | nothing within 2.36 m of a track centre between 0.3 and 4.4 m over the rail head except platforms, tracks, signals, crossings (test) | [B] |
| Truck | a 12.7 t Yak is 8 x 2.5 x 3.5 m: it has 0.45 m each side in a lane and 2.0 m under the canopy beam (preview report) | |

## 3 What was built (piece, size, triangles, material)

### Toll plaza kit (`Data/Furniture/TollKit`, prefix `SM_HTS_`)

| Piece | Size x y z (m) | Triangles | Material slots | Collision boxes | What |
|---|---|---|---|---|---|
| `Toll_Island_Core_L12` | 12.0 x 1.9 x 0.2 | 54 | Concrete, Paint | 1 | 12 m core; yellow / black kerb blocks |
| `Toll_Island_Nose_L3` | 3.0 x 1.9 x 1.45 | 96 | Paint, Concrete | 1 | nose points +X, joint at x = 0; crash cushion drums |
| `Toll_Booth_Single` | 2.93 x 1.96 x 2.87 | 292 | Concrete, Paint, Glass_Clear, Metal, Lamp_Amber | 1 | 2.4 x 1.6 x 2.8 m, sill 0.9 m above the road, centre x = 0, stands on the island (z = 0.20 is the island top) |
| `Toll_Booth_Double` | 6.23 x 1.96 x 2.87 | 604 | Concrete, Paint, Glass_Clear, Metal, Lamp_Amber | 1 | two cabins 3.3 m apart |
| `Toll_Boom_Housing` | 0.4 x 0.44 x 1.3 | 58 | Paint, Metal, Lamp_Amber | 1 | origin = ground at the housing; hinge at (0, 0, 1.0) |
| `Toll_Boom_Arm_L3p8` | 0.1 x 4.16 x 0.12 | 108 | Paint, Metal | 0 | ANIMATED: origin = hinge, closed along +y, open = rotate 85 deg about x |
| `Toll_Signal_Post` | 0.162 x 0.28 x 1.8 | 38 | Metal, Lamp_Red, Lamp_Green | 1 |  |
| `Toll_LaneSign_ETC` | 0.09 x 3.2 x 0.95 | 235 | Paint, Metal, Lamp_Red, Lamp_Green, Sign_White | 1 | hangs from the canopy beam, face -X, lens slots red / green |
| `Toll_LaneSign_Cash` | 0.09 x 3.2 x 0.95 | 237 | Paint, Metal, Lamp_Red, Lamp_Green, Sign_Black | 1 |  |
| `Toll_LaneSign_All` | 0.09 x 3.2 x 0.95 | 360 | Paint, Metal, Lamp_Red, Lamp_Green, Sign_White | 1 |  |
| `Toll_Reader_Pole` | 0.9 x 1.4 x 5.4 | 70 | Metal, Concrete | 1 | ETC reader pole, 5.4 m |
| `Toll_RateBoard` | 0.128 x 3.4 x 4.1 | 2277 | Paint, Metal, Sign_Black, Sign_White, Display | 1 | slot M_HTS_Infra_Display = numbers column UV 0..1 |
| `Toll_RumbleStrip_W3p4` | 1.95 x 3.4 x 0.035 | 40 | Paint | 0 |  |
| `Toll_SpeedHump_W3p4` | 0.9 x 3.4 x 0.075 | 80 | Paint | 1 |  |
| `Toll_Cone` | 0.4 x 0.4 x 0.7 | 48 | Rubber, Paint | 0 |  |
| `Toll_JerseyBlock_L2` | 0.6 x 2.0 x 0.8 | 18 | Concrete, Paint | 1 |  |
| `Toll_Bollard` | 0.184 x 0.184 x 0.9 | 38 | Paint | 1 |  |
| `Toll_Drum` | 0.56 x 0.533 x 0.88 | 88 | Paint | 1 |  |
| `Toll_Office_Small` | 10.6 x 6.95 x 5.35 | 260 | Concrete, Metal, Glass_Clear, Paint | 1 | front = +y |
| `Toll_Office_Admin` | 19.8 x 9.95 x 8.65 | 560 | Concrete, Metal, Glass_Clear, Paint | 1 | front = +y |
| `Toll_LampPost_H10` | 0.6 x 2.75 x 10.0 | 60 | Concrete, Metal, Lamp_White | 1 |  |
| `Toll_LampPost_H10_Double` | 0.6 x 4.9 x 10.0 | 86 | Concrete, Metal, Lamp_White | 1 |  |
| `Toll_CctvPole` | 0.75 x 0.5 x 6.0 | 46 | Concrete, Metal | 1 |  |
| `Toll_Fence_Seg3` | 3.08 x 0.08 x 1.25 | 144 | Metal | 1 | origin = start post, runs +x 3 m |
| `Toll_HeightGate_S8` | 0.36 x 8.36 x 5.35 | 299 | Paint, Metal, Sign_Black | 2 | limit bar 4.5 m |
| `Toll_HeightGate_S12` | 0.36 x 12.36 x 5.35 | 299 | Paint, Metal, Sign_Black | 2 |  |
| `Toll_Canopy_Span` | 13.0 x 5.3 x 1.0 | 176 | Roof, Paint, Metal, Lamp_White | 0 | one lane module 5.3 x 13 m, lowest edge 5.5 m, beam at x = 4.0 |
| `Toll_Canopy_EndCap` | 13.0 x 0.18 x 1.0 | 24 | Paint | 0 |  |
| `Toll_Canopy_Pillar` | 1.1 x 1.1 x 5.5 | 140 | Concrete, Paint, Metal | 1 | stands on the island at x = 4.0 |
| `Toll_Apron_5p3x12` | 12.0 x 5.3 x 0.471 | 60 | Concrete, Paint | 0 | concrete lane slab 5.3 x 12 m, top +0.02 |
| `Toll_Apron_Wedge_L10` | 10.0 x 1.0 x 0.47 | 7 | Rubber | 0 | funnel wedge, scale x / y per instance |
| `Toll_Weighbridge_L18` | 18.0 x 6.35 x 3.1 | 206 | Metal, Paint, Glass_Clear | 1 | steel deck flush with the road, cabin at +y |
| **32 pieces** | | **7108** | | | |

### Train station kit (`Data/Furniture/StationKit`, prefix `SM_HTS_`)

| Piece | Size x y z (m) | Triangles | Material slots | Collision boxes | What |
|---|---|---|---|---|---|
| `Stn_Platform_Side_L6` | 6.0 x 4.55 x 1.052 | 98 | Concrete, Stone, Paint | 1 | side platform 4.5 m, coping face 1.675 m from the track centre, top 1.04 m (0.84 over the rail head) |
| `Stn_Platform_Island_L6` | 6.0 x 6.1 x 1.046 | 76 | Concrete, Stone, Paint | 1 | island platform 6.0 m, origin on its own axis |
| `Stn_Platform_Side_Ramp_L6` | 6.0 x 4.5 x 1.04 | 10 | Concrete | 1 | end ramp 1:6, falls toward +x |
| `Stn_Platform_Island_Ramp_L6` | 6.0 x 6.0 x 1.04 | 10 | Concrete | 1 |  |
| `Stn_Shed_Side_Bay_L6` | 6.0 x 3.968 x 5.6 | 106 | Roof, Paint, Metal, Concrete | 1 | steel Y-column bay 6 m, roof underside 4.8 .. 5.6 m over the platform |
| `Stn_Shed_Island_Bay_L6` | 6.0 x 6.2 x 5.8 | 60 | Roof, Paint, Metal, Concrete | 1 |  |
| `Stn_Shelter_Gable_6x3` | 6.4 x 3.6 x 3.8 | 80 | Metal, Roof, Paint | 1 | open gable shelter for halts |
| `Stn_Building_Small` | 13.4 x 8.95 x 6.94 | 326 | Stone, Concrete, Paint, Roof, Glass_Clear | 2 | 12 x 6 m, front facade y = 0 faces -y (the platform), floor at platform level |
| `Stn_Building_Medium` | 25.4 x 11.02 x 7.74 | 522 | Stone, Concrete, Paint, Roof, Glass_Clear | 2 | 24 x 7 m + porch with clock |
| `Stn_Building_Terminus` | 41.4 x 16.4 x 19.04 | 836 | Stone, Concrete, Paint, Roof, Glass_Clear | 3 | 40 x 12 m with a clock tower |
| `Stn_Ticket_Hut_4p5x3` | 5.5 x 4.4 x 5.04 | 72 | Stone, Concrete, Paint, Roof, Glass_Clear | 1 |  |
| `Stn_Kiosk_3x3` | 3.6 x 3.4 x 2.62 | 86 | Concrete, Paint, Glass_Clear, Roof, Metal | 1 |  |
| `Stn_Goods_Shed` | 25.2 x 10.0 x 7.0 | 120 | Stone, Concrete, Metal, Roof, Paint | 1 |  |
| `Stn_Wall_Stone_L3` | 3.1 x 0.64 x 2.4 | 20 | Stone, Concrete | 1 |  |
| `Stn_Pillar_Verandah` | 0.6 x 0.6 x 3.2 | 34 | Concrete | 1 |  |
| `Stn_Water_Column` | 1.924 x 0.951 x 4.6 | 72 | Concrete, Metal | 1 |  |
| `Stn_Fob_Deck_L6` | 3.4 x 6.0 x 3.27 | 120 | Metal, Concrete, Paint, Roof | 1 | deck over the tracks: runs along y, top at 7.15 m (6.5 m clear over the rail head) |
| `Stn_Fob_Landing_3x3` | 3.0 x 3.0 x 1.6 | 36 | Metal, Concrete, Paint | 1 |  |
| `Stn_Fob_Stair_Flight_H3` | 5.723 x 3.0 x 4.077 | 222 | Concrete, Paint, Metal | 1 | climbs toward -x, 19 risers |
| `Stn_Fob_Column` | 0.9 x 0.9 x 5.66 | 22 | Concrete | 1 |  |
| `Stn_Bench_Steel_L2` | 2.0 x 0.54 x 0.95 | 132 | Metal, Paint | 1 |  |
| `Stn_Lamp_Post_H4p5` | 0.6 x 0.4 x 4.55 | 48 | Concrete, Metal, Lamp_White | 1 |  |
| `Stn_Bin` | 0.57 x 0.542 x 0.8 | 48 | Paint | 1 |  |
| `Stn_Clock_Post` | 1.0 x 0.24 x 3.7 | 82 | Metal, Paint | 1 |  |
| `Stn_NameBoard_L30` | 3.0 x 0.08 x 3.15 | 60 | Paint, Metal | 1 | lettering by the placer: sign kit glyphs + Hindi word |
| `Stn_PlatformNo_1` | 1.0 x 0.072 x 1.55 | 147 | Paint, Metal, Sign_White | 0 |  |
| `Stn_PlatformNo_2` | 1.0 x 0.072 x 1.55 | 158 | Paint, Metal, Sign_White | 0 |  |
| `Stn_PlatformNo_3` | 1.0 x 0.072 x 1.55 | 162 | Paint, Metal, Sign_White | 0 |  |
| `Stn_Signal_Post` | 0.68 x 0.6 x 5.72 | 64 | Concrete, Metal, Lamp_Red, Lamp_Amber, Lamp_Green | 1 |  |
| `Stn_Fence_Seg3` | 3.08 x 0.08 x 1.4 | 144 | Metal | 1 |  |
| `Stn_Track_Stub_L6` | 6.0 x 4.9 x 0.55 | 200 | Rubber, Concrete, Metal | 0 | broad gauge 1.676 m, 60 kg rails, sleepers 2.6 m every 0.6 m, ballast; no collision |
| `Stn_Track_Buffer_Stop` | 1.75 x 3.6 x 1.7 | 106 | Concrete, Metal, Paint | 1 |  |
| `Stn_Crossing_Panel_L6` | 6.0 x 5.0 x 0.5 | 34 | Concrete, Metal | 1 |  |
| `Stn_Crossing_Housing` | 0.4 x 0.6 x 4.0 | 50 | Paint, Metal, Lamp_Red | 1 |  |
| `Stn_Crossing_Arm_L4p5` | 0.1 x 4.85 x 0.12 | 120 | Paint, Metal | 0 | ANIMATED: origin = hinge |
| `Stn_Crossing_Cross_Sign` | 0.12 x 1.17 x 2.768 | 46 | Metal, Paint | 1 |  |
| **36 pieces** | | **4529** | | | |

Lane module, island, canopy, booth, barrier and the station grid are listed with their numbers in the `layout` block of `toll_kit_manifest.json` / `station_kit_manifest.json`: the C++ placer reads them (single source), the Blender script writes them.

## 4 The placement stage `-Task=Infra`

Plain C++ like the sign stage (`HtsInfra*.cpp` build in the plugin and in `Tests/InfraCore`, no engine types in the core). One run reads the prepared network (`net_prepared.json`), the carved ground (`carved.r16`), the OSM controls (`Data/Raw/osm/<region>/controls.json`, the toll nodes of `-Task=ExtractOsm`), the OSM points of interest (`pois.json`, `railway=station|halt`), the rail lines (`rail.json`), rivers, lakes and house centres, and writes `infra_manifest.json`, `infra_instances.json`, `infra_pads.json`, `infra_report.json`, `infra_audit.json`.

```
-run=HtsWorldGen -Task=Infra -Network=<net_prepared.json> -Ground=<carved.r16> -OutDir=<folder> [-Root=..] [-Region=..] [-NoToll] [-NoStation] [-Gate] [-MaxBend= -MaxDev= -MaxGrade= -Planar= -OtherRoad= -House= -Earthwork= -Search= -Snap=]
-run=HtsWorldGen -Task=Infra -Audit=<infra_manifest.json> -Network=.. -Ground=..                            IN01-IN15 of an existing manifest
Tests/InfraCore/run_infra.bat --net .. --ground .. --controls .. --pois .. --rail .. --out .. --root <project> [--set max_bend=8 ...]
Tests/InfraCore/run_infra_tests.bat [--only break_]                                                       all tests, no Unreal needed
```

### Toll plazas
1. **Sites**: every `kind: toll` node inside the landscape; nodes closer than 40 game metres are one plaza (single linkage: the two directions of a plaza, the lanes of a big one).
2. **Road**: the non-bridge road nearest to the node within 40 m, NH before SH (an 8 m bonus per class step). The corridor is that road plus the roads that continue it straight on (the walk of the sign stage), up to 800 m each way.
3. **Lane count** = round(road width / 3.5), 2 to 8 (7 m: 2 booth lanes; 14 m dual carriageway: 4; the plaza REPLACES the clear lanes by lanes that lead through the booths, so it is always wider than the road and the road's width is kept in the funnel: a paved wedge widens the road to the plaza over 40 m, shorter funnels 24 / 12 / 0 m where the road is not straight for longer).
4. **The place**: the plaza slides along the corridor (5 m steps, up to 700 m) and takes the place with the best score where ALL of this holds: no bridge or tunnel; the road bends less than 6 degrees and stays within 1.0 m of a straight line over the aprons and the funnel; grade under 2.5 % and the surface within 0.35 m of a plane; no other road edge, junction pad (2-arm joints of the same road excepted) within 6 m of the footprint; no river or lake within 4 m; no house within 8 m; mean earthwork under 3.5 m (ground against the carved level, over the paved core); the lane count is the same on the whole plaza. Otherwise the site is listed in `unplaced` with the counts of what failed (`bridge or tunnel`, `road bends`, `road too short` ...), the road class and the corridor length.
5. **Bidirectional**: lanes on the left of the centre line serve the travel direction, lanes on the right the opposite direction (their lane signs, barrier arms, humps and rumble strips are the same pieces turned 180 degrees about the lane centre); the approach furniture (rate board, E-TOLL reader pole, 4.5 m height gate) stands at both ends.
6. **Terrain**: three flat discs (`infra_pads.json`, radius half the plaza width + 1 m, at road level) go to the carve like a temple terrace (flat to radius + 3.2 m, faces beyond): the ground under the aprons is level and 0.45 m under the surface; the forest, rock and house stages keep the same discs clear (radius + 8 m for trees). **Copy `infra_pads.json` next to `landmark_placements.json` (`Data/Generated/<region>/`) BEFORE the carve and the environment stages.**

### Stations
1. **Sites**: `railway=station` and `halt` nodes (not subway / light rail); nodes within 250 m are one place (a station and its halt: the bigger kind wins). Kind from `Data/Regions/<region>/infra_overrides.json` (`Kathgodam: terminus`, `Haldwani Railway Station: medium` ...), else a name with "Junction" = medium, else halt.
2. **Direction**: the nearest rail line within 160 m gives the track axis and the heading (tangent); a terminus turns so that the buffer stops (+x of the kit) stand at the end of the line when that end is within 500 m. The platform side is chosen by trying both (mirrored kit) and taking the side with the better ground and no road.
3. **Rules** (solid part = platforms and buildings, 2.5 m beyond the outermost track): the whole platform lies on the rail line and the rail is within 2.5 m of straight; no road within 3 m, no river or lake, no house within 3 m; the ground within 3 m (mean) and 6 m (largest) of the platform level; slides along the line up to 700 m.
4. **Name boards**: the English name in upper case as sign-kit glyph instances (black), centred on the board; the Hindi name needs the Hindi word meshes of the sign kit (not done for station names, see section 8).

### Outputs
| File | Content |
|---|---|
| `infra_manifest.json` | `toll`: id, nodes, x y z psi, road uid / ref / class / width, lanes, `double_islands`, width, node distance, earthwork, grade, bend, `funnel_len`, **`lane_paths`**; `stations`: id, name, kind, x y z psi, mirror, bays, footprint, solid rect; `unplaced`: kind, id, name, x y, reason |
| `infra_instances.json` | `{mesh: [[x, y, z, yaw, sx, sy, sz], ...]}` in game metres and degrees (the format of `signs_instances.json`; negative scale = mirrored piece) |
| `infra_pads.json` | flat discs in the schema of `landmark_placements.json` (`name, model, x, y, z, yaw, r, road, road_dist`) |
| `infra_audit.json` | IN01-IN15 (table below) |

### Acceptance tests IN01-IN15 (measured on the written files against the network, ground, water, houses, rail lines and the kits, not against what the planner believed)
IN01 plaza on its road, IN02 heading = road heading (mod 180), IN03 road straight through plaza and funnel, IN04 level, IN05 no other road or junction within reach, IN06 no river / lake, IN07 no house, IN08 lane count follows the road width, **IN09 nothing solid in a booth lane (3.4 x 4.5 m box of every lane, -18 .. +20 m; the barrier arm, aprons, humps and strips lie on / over the road by design)**, IN10 the lane paths join the road at both ends, IN11 station platform parallel to the rail line with the track on it, IN12 no road in a station, IN13 level ground under a station, IN14 every mesh has its FBX and every row is finite and inside the landscape, IN15 spacing (plazas 140 m, stations 90 m). `-Gate` makes a critical failure exit 5.

## 5 Hand-over to the traffic AI (not done by this session: the traffic files belong to the traffic sessions)

`infra_manifest.json` carries for every plaza the paths of its booth lanes (`lane_paths`): world points `[x, y, z]` every 4 m from the start of the funnel (or 6 m before the aprons) to its end, in travel order, with `dir` (+1 = the direction of the plaza heading `psi`, -1 = the opposite one), `type` (`ETC` / `Cash` / `All`), `speed_kmh` and `stop_index`. The lane graph must stay connected:
- the two ends of every path lie on the road (IN10: within half the road width + 0.6 m of the centre line), so each path joins the road's own lane at both ends; the plaza's lanes REPLACE the road's lane graph between the two funnel ends (the road mesh stays under the aprons);
- **slow-down rule** (proposal): from 60 m before the funnel start (the rate board stands there) vehicles slow to 30 km/h at the funnel start, 20 km/h on the aprons; a lane of type `ETC` is driven through at 20 km/h (the barrier opens ahead of the vehicle); `Cash` and `All` lanes: **stop line 1.5 m before the booth window (kit x = -1.5)**, a full stop of 2-4 s while the boom arm lifts, then drive on; heavy vehicles use the outer lanes (the oversize / truck lanes), cars the inner ones; a lane the player blocks is passed by taking another;
- the barrier arm is a separate mesh with its pivot at the hinge: animate a rotation about the travel axis (x of the kit) from 0 (closed, across the lane) to 85 degrees (open); arm and housing positions are in `infra_instances.json` (`SM_HTS_Toll_Boom_Housing`, `SM_HTS_Toll_Boom_Arm_L3p8`, z = island top 0.20 + hinge 1.0);
- the toll fee and the payment belong to the economy / UI sessions: the rate board has the blank `M_HTS_Infra_Display` slot for the numbers, the lane signs have the red / green lens materials (`Strength` parameter) to show open / closed.

## 6 Import into the game (runbook; the main chat does the editor steps, the editor is closed for the headless ones)

```
1  D:\UE\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe <uproject> -run=HtsWorldGen -Task=ImportAssets -Manifest=Data/Furniture/InfraTextures/import_manifest.tsv -MaxTexture=2048 -unattended -nosplash -nullrhi
2  ... -Task=InfraMaterials -Dest=/Game/HimalayanTruckSim/Roads/Toll        and again with -Dest=/Game/HimalayanTruckSim/Landmarks/Station        (ONE folder per run: cmd.exe cuts an argument at a comma; the FBX import finds a material of the slot name in the folder of the mesh)
3  ... -Task=ImportAssets -Manifest=Data/Furniture/TollKit/import_manifest.tsv        and the same for StationKit/import_manifest.tsv     (kind fbxkit: one mesh per FBX, the UCX_ boxes become its collision; the plain kind fbx would import every object as a mesh of its own and no collision; -Replace imports again)
4  check: automation test Hts.Infra.RealAssets (size, collision boxes and material slots of every imported mesh against the kit manifests)
5  ... -Task=Infra -Network=<net_prepared.json> -Ground=<carved.r16> -OutDir=Data/Regions/uttarakhand        (writes infra_*.json next to the signs data)
6  copy infra_pads.json to Data/Generated/uttarakhand/ BEFORE the carve / forest / rocks / villages stages of the next level refresh
7  editor open, the Kumaon map: HtsWorldGenEditor.HtsLevelTools ImportInfra {"Region": "uttarakhand"}        (folders Infra/Toll, Infra/Station, Infra/Lettering, emptied first)
```
`Tools/blender/make_infra_import_manifests.sh` rewrites the three manifests (rows `source<TAB>destination<TAB>name<TAB>kind`). To rebuild the kits: `blender -b --python Tools/blender/make_toll_kit.py -- <out_dir> --words Tools/blender/infra_words_outlines.json` and the same for the station kit; `check_infra_kits.py` and `check_infra_fbx.py` are the tests; the Hindi words of the signs come from the repo's `hindi_outlines.ps1` (WPF shaping, offline) with the words of `Tools/blender/infra_words_in.json` (outlines: `infra_words_outlines.json`).


## 7 Results (2026-10-26 / 27)

### Real map (Uttarakhand, 16.3 km landscape, network `fin7`, OSM toll nodes, `pois.json`, `rail.json`)
`-Task=Infra` took 2.6 s: **25 toll sites (49 nodes, 29 of them outside the landscape), 8 plazas placed, 17 not; 108 station places, 66 placed, 42 not; 7,658 instances of 72 meshes; audit IN01-IN15 all green.**

| Plaza (first node) | Road | Lanes (road width) | Funnel | Earthwork / grade / bend | Where (game m) |
|---|---|---|---|---|---|
| T448467387 | NH 7 | 4 (14 m) | none | 0.36 m / 2.2 % / 3.5 deg | -5870, -1244 |
| T4766185725 | SH, 6 m | 2 (6 m) | 40 m | 0.15 m / 0.1 % / 0.2 deg | 3805, 6942 |
| T5489723741 | NH 9 | 4 (14 m) | 24 m | 0.06 m / 0.1 % / 0.0 deg | -4908, 6476 |
| T5489723743 | NH 9 | 4 (14 m) | 40 m | 0.05 m / 0.2 % / 0.0 deg | -6002, 6899 |
| T5976185202 | NH 334 | 4 (14 m) | 40 m | 0.05 m / 0.0 % / 0.1 deg | -7889, 2344 |
| T9816764604 | NH 9 | 4 (14 m) | 40 m | 0.18 m / 0.4 % / 0.3 deg | 914, 5944 |
| T9992032762 | NH 9 | 2 (7.2 m) | 24 m | 0.09 m / 0.1 % / 0.0 deg | 2962, 5878 |
| T11982614843 | NH / SH | 4 (14 m) | none | 0.19 m / 0.0 % / 0.7 deg | 2860, 7981 |

The 17 plazas that are **not** placed are listed with their reasons in `infra_manifest.json` (`unplaced`): the mountain roads of the sites are full of bridges, hairpins and short pieces (for example the NH at -2102, 4111: 1,073 m corridor, 435 positions on a bridge or tunnel, 70 on a bend, 7 not level), two sites sit on 14-106 m long road pieces, one has no road within 40 m. **They were not forced**: a plaza on a bend or on a bridge would break the lane rule. Options for the producer: relax `-MaxBend` / `-Planar` (data run `-MaxBend=8 -Planar=0.5`), let the road generator straighten a stretch at each toll node, or accept that the hill tolls (Almora and Nainital roads) are drawn as a booth pair only (not built).

Stations: 7 medium (Laksar Jn, Raiwala Jn, Raja Ka Sahaspur Jn, Ramnagar, Kashipur Jn, Dehradun, Gajraula Jn) and 59 halts; 32 of the 66 use the mirrored kit (platform on the other side). Not placed (42): 17 where the rail line leaves the landscape within the search range, 12 with a road in every footprint tried, 12 within 100 m of a neighbouring station, 1 without a rail line within 160 m. **Kathgodam (terminus) and Haldwani (medium) are not placed**: roads and rail run side by side there, so neither the big recipe nor the halt recipe finds a footprint without a road (`infra_manifest.json` lists the counts per rule). A medium or terminus station that does not fit falls back to the next smaller recipe (terminus, medium, halt) before it is given up (test `integration_station_falls_back_to_a_smaller_kind`); the terminus recipe is proven on the test map only (`integration_station_terminus_at_the_end_of_the_line`). OSM cuts the track into many short ways: ways that meet at a node shared by exactly two ways are joined to one line (a switch stays a break), which raised the placed stations from 57 to 63 (test `integration_station_across_two_rail_ways`), the fallback to 66.


### Tests (all green unless noted)
| Level | What | Result |
|---|---|---|
| Unit + integration + break (plain C++, `Tests/InfraCore/run_infra_tests.bat`, MSVC release; also ASAN variant) | transform / recipe / geometry units, golden parity of the C++ recipes with the Blender `assemble()` (65 checks), synthetic maps for toll and station, 22 break tests (empty / NaN / hostile files, bridge-only roads, zigzag rail, houses everywhere, road across the line, duplicate nodes, nodes at and beyond the edge, unknown kinds, UTF-8 output folder, rail beyond the landscape edge, ...), mutation checks | **51 tests, 203 checks, 0 failed, 0 crashes** |
| Kit checks in Blender (`check_infra_kits.py`, `check_infra_fbx.py`) | pieces, grid, gauge, 4.5 m height gate, canopy 5.5 m, truck clearance, UV, material slots, collision, FBX re-import (540 checks) | 414 + 540 checks green |
| Unreal automation (private build copy, nullrhi) | `Hts.Infra.Materials` (18 textures, 14 materials, wiring, refusals, all-or-nothing, keep / replace), `Hts.Infra.CarveInput` (infra_pads.json read next to temples and fuel pads, broken file refused), `Hts.Infra.RealAssets` (the 68 imported meshes against the kit manifests: size 3 cm, collision shapes, material slots), `Hts.LevelTools.ImportInfra` | green |
| Real map | acceptance IN01-IN15 on the written files | green |

What I tried to break and what broke (each is a regression test now): rail positions past the end of a line looked "straight" (clamped walk) -> line-extent check; the solid footprint was far too wide (used the whole kit) -> solid rectangle from the outermost track; approach furniture fell inside a compact plaza -> clamp of x; heading audit failed for the reverse direction -> mod 180; walk degenerated at the end of a road -> arc clamp; NaN ground and invalid option values -> refused with a message; **station pieces beyond the landscape edge (found on the real map: rows at y = 8,205 m) -> footprint must lie inside the landscape**; the two editor tests expected log lines that the code never writes (errors are returned as text) -> tests fixed; **OSM cuts rails into short ways** (Kathgodam: "rail line too short") -> ways joined at nodes of exactly two ways; a big station in a tight town found no room -> falls back to the smaller recipe; an unknown kind must NOT fall back (test kept); an unplaced station now lists every reason with its count. **The real import (found by `Hts.Infra.RealAssets`):** manifests of kind `fbx` imported every FBX object as a mesh of its own, so the UCX_ boxes were visible geometry and there was no collision (-> kind `fbxkit`); the legacy FBX importer that kind needs read the metre numbers as centimetres (meshes 100 times too small -> the Blender export writes centimetres, `FBX_SCALE_NONE`, 540 FBX round-trip checks still green); `-Dest=A,B` was cut at the comma by cmd.exe and the station folder got no materials (-> one folder per run); an engine LOD group moved three meshes by up to 18 cm (-> removed); in my private build copy `robocopy` kept the old time stamps and UBT called a changed source up to date (-> the build script touches the files).

### Not proven yet
- **Level screenshots and a Play drive through a plaza**: need the main project, the editor and a refresh of the level (steps 5-7 of the runbook), which the main chat does; the screenshot list for it: the 8 plaza positions of the table and 3 stations (Laksar Jn -6543, 1108; Ramnagar -1400, 3725; Kashipur Jn -1628, 4064).
- The import into the main project: steps 1-4 ran on a private copy of the project (18 textures, 14 materials per folder, 32 + 36 meshes, 0 failures; `Hts.Infra.RealAssets` green); the main project itself was not touched (the editor is open there).

## 8 What is missing (plain words)
1. **Nothing is in the main project or the level yet.** The kits, textures, materials and meshes were imported only into a private copy of the project to prove the path; the main chat imports them (runbook section 6, steps 1-7) and looks at the plazas and stations in the editor. No in-level screenshot exists yet.
2. **17 of 25 toll sites have no plaza** (bridges, hairpins, pieces of road that are too short; listed with reasons). The rules were not bent. Decision for the producer: relax the rules, make the road generator straighten a stretch there, or leave those tolls as they are.
3. **Kathgodam and Haldwani have no station** (road next to the rail line). The two big stations of the story need a hand-placed spot or a road change.
4. **The barrier arm does not move in game.** The arm is a separate mesh with its pivot at the hinge and the positions are written; the animation, the stop at the booth, the payment, the fee UI and the red / green lamps belong to the traffic and economy sessions (hand-over in section 5; the slow-down rule there is a proposal, nobody wired it).
5. **No trains, no timetable, no level crossing logic, no station announcements.** The crossing panel, arm and sign are modelled only.
6. **Station names in Hindi are not done** (the English name is built from the sign kit letters; the Hindi words need word meshes). The Hindi lane signs and the rate board have their Hindi words.
7. **No LODs for the kit pieces** (7,108 + 4,529 triangles, cull distances only); the textures are 1024 px generated sets (grey, tinted by vertex colour): good for the distance of a truck cab, not a hero asset for a close-up cutscene.
8. **Traffic lane graph is not changed**: `lane_paths` is data for the traffic sessions; until they read it, cars would drive through the plaza as through a plain road (lanes are 3.4 m, the islands are solid).
9. The Brazilian toll model the producer dropped (`assets\posto-pedagio...`) is **not used**: no licence file, a real company's brand, 105k polygons; layout numbers only.
