# Toll plazas and railway stations (2026-10-26)

Producer order 2026-10-26: "start building the toll station and the modular train station which will be placed in our game; do research properly; wherever there is a toll, add this." Two Blender kits modelled from scratch (nothing taken from the Fab listing or from the producer's dropped model), a C++ stage that places them where the map data has a toll node or a railway station node, tests for every part, the import runbook and the hand-over to the traffic AI. Research and evidence tags: `Docs/Research/TOLL_AND_STATION_REFERENCE.md`. Credits: `Docs/CREDITS.md`.

## 1 What exists

| Part | Where | State |
|---|---|---|
| Toll plaza kit, 37 meshes (32 pieces + 5 glass companions), 246,608 triangles | `Data/Furniture/TollKit/*.fbx` + `toll_kit_manifest.json`, built by `Tools/blender/make_toll_kit.py` + `toll_kit_parts.py` | modelled with real detail (rule 12), rendered, checked (464 checks), FBX re-import checked (610) |
| Train station kit, 41 meshes (36 pieces + 5 glass companions), 668,892 triangles | `Data/Furniture/StationKit/*.fbx` + `station_kit_manifest.json`, `Tools/blender/make_station_kit.py` + `station_kit_parts.py` | the same |
| Textures: six generated PBR sets, 1024 px (albedo, normal, ORM) | `Data/Furniture/InfraTextures/*.png`, made by `Tools/blender/hts_infra.py` (own noise code: no outside pixel) | done |
| Placement stage `-Task=Infra` | `Plugins/HtsWorldGen/.../HtsInfra{Kit,Geo,Toll,Station,Run,Audit}.cpp`, `Public/HtsInfra.h`, `HtsInfraCommand.cpp` | 52 tests / 210 checks green (unit, integration, 34 break tests), acceptance tests IN01-IN15 |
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
### Detail (rule 12: detail where it is seen) and Nanite
Since 2026-10-27 both kits are modelled as high-detail static meshes, not boxes. What every piece gets from the **detail pass** of `hts_infra.Part.build()`: corner points merged, every edge sharper than 25 degrees bevelled (4 mm, 1 segment; real rounded edges catch the light), long edges cut to 0.5 m so the dirt has resolution, smooth / sharp edges by angle (FBX edge smoothing), and **dirt and wear written into the vertex colour** (ambient occlusion from six rays per vertex in crevices and under overhangs, mud splash on the lower 0.9 m, soft rain streaks, a little grime; the tint is multiplied, so the same six grey texture sets look aged). On top of that the hero pieces are modelled with real structure (`Tools/blender/toll_kit_parts.py`, `station_kit_parts.py`, helpers in `hts_detail.py`):
- **Toll:** booth cabin with ribbed FRP walls, sliding window in an aluminium frame with two sashes, door with raised panels, louvre, lever handle and hinges, ribbed roof sheet, gutter, downpipe, air conditioner with fins and fan ring, beacon, camera, handrail; **canopy span** with a box girder beam (flange plates, stiffeners every 0.5 m, 44 bolts, hatch), four I-section rafters with cleats and bolts, hat purlins, trapezoid roof sheet (21 ribs), X bracing, fascia with rivets and a gutter, 6 LED luminaires; round pillar with crash wrap, weld rings, hatch, anchor bolts; barrier cabinet with louvres, lock, hinges, bearing hub and bolts, 4.16 m boom with 8 reflective bands, LED strip and rubber end cap; lane signs with extruded frame, rivet rows, lamp housings and hanger rods; kerb with chamfer, painted blocks, expansion joints and road studs; crash cushion with ribbed drums; height gate with seven hanging chains of 20 links; fence with welded mesh; lamp posts with tapered poles, weld rings, swept brackets and finned luminaires; offices with framed windows, grilles, sunshades, door panels, rain pipes, air conditioners, water tank with ribs.
- **Station:** platform with coursed stone faces, 0.6 m coping slabs with joints, a tactile band of **about 1,000 truncated domes**, contraction joints and gullies; sheds with I rafters, hat purlins, ribbed sheet roofs, gutters and downpipes, round columns with base plates and anchor bolts; buildings with stone plinth, cornice with dentils, framed windows with glazing bars and louvred shutters, tile roofs with real courses and ridge caps, chimneys, panelled doors, verandah pillars with moulded bases and capitals, clock faces with ticks and hands; **ballast of 650 individual stones** with concrete sleepers, rail pads, elastic clips, UIC60 rails and fishplates with bolts; buffer stop with spring rings; fob with plate girders, stiffeners, mesh railings, treads with nosing and anti-slip strips; benches with separate timber slats; signals with ladders and hooded lamps.
- **Glass is a mesh of its own** (`<piece>_Glass`, 5 per kit): Nanite draws no translucency, so the body is Nanite and the glass is a plain static mesh placed with the same transform; the C++ placer writes both rows (`glass_companion` in the kit manifest; tests `integration_toll_straight_nh`, `integration_station_halt`).
- **Nanite:** the headless importer (`kind fbxkit`) builds Nanite for every kit mesh without a glass slot (commit d08384898); `Hts.Infra.RealAssets` checks Nanite on / off per mesh.
- Textures stay 1024 px (six sets, 18 PNG, about 14 MB); the macro variation of three sets (Concrete, Paint, Roof) was reduced on 2026-10-27 because it repeats every 2 m and showed as camouflage at a distance. **Not done: hero 2048 px sets, trim sheets, decals, hand-painted wear masks** (the wear is vertex colour only).

### Budgets (source triangles; Nanite draws what the screen needs; `Tools/blender/infra_budget.py`)
| Assembly | Instances | Distinct meshes | Source triangles | of which glass (not Nanite) |
|---|---|---|---|---|
| Toll plaza, 2 lanes (fences, lamps, office, approach furniture) | 82 | 22 | 360,920 | 44 |
| Toll plaza, 4 lanes | 118 | 26 | 543,727 | 68 |
| Toll plaza, 6 lanes | 154 | 26 | 726,657 | 92 |
| Station, halt | 72 | 17 | 804,910 | 4 |
| Station, medium (island, shed, bridge, crossing) | 173 | 25 | 3,044,200 | 56 |
| Station, terminus | 257 | 21 | 5,300,098 | 64 |

The heaviest part of a station is the ballast of the track stubs (32,144 triangles per 6 m, 44 of them in a medium station); the canopy span (44,004 triangles) dominates a plaza. **The frame cost in the level is NOT measured yet** (rule 11c, rule 12): it needs the hero road at the real toll in Play with Nanite on, in the main project (list for the main chat in section 8).

### Viewable files and renders
`claude_temp/out/toll_station/toll_kit_lineup.blend` and `station_kit_lineup.blend`: every piece in a lineup, a collection per piece named like the mesh (the glass companion stands in the collection of its piece), textures packed. Renders: `toll_lineup_small / medium / large.png`, `station_lineup_*.png`, the plaza shots `toll_booth.png`, `toll_booth_close.png`, `toll_barrier_close.png`, `toll_canopy_low.png`, `toll_canopy_under.png`, `toll_aerial*.png`, `toll_driver*.png`, and the station shots `station_*_aerial / platform_eye / track_eye / front.png`. The renders are Blender EEVEE in neutral daylight, **not** the game's lighting (sun, shade, rain, dusk still to be reviewed in the level).

### Real sizes (research tags in the research file)
| Thing | Value | Source |
|---|---|---|
| Lane between islands | 4.0 m clear (producer 2026-10-27: a 2.6 m wide, 12 m long truck must pass with room; SP:84 gives 3.2 m as the minimum for cars), pitch 5.9 m with a 1.9 m island | IRC SP:84 [A], producer |
| Island | 1.9 m wide, 0.20 m kerb, yellow / black blocks, 12 m core + 2 noses of 3 m with a crash cushion | SP:84 [A] / [E] |
| Booth | 2.4 x 1.6 x 2.8 m, window sill 0.9 m over the road, windows to both lanes, door at the back, roof AC unit and beacon; double booth = two cabins | sill [A], size [E] |
| Canopy | module 5.9 x 13 m per lane, beam lowest edge 5.5 m, columns round on the islands, never in a lane | SP:84 [A] |
| Boom barrier | housing + separate arm, 4.4 m, red / white; the arm turns on x about its hinge at (0, 0, 1.0) of the housing | [E] |
| Lane signs | green "E-TOLL" / "ई-टोल", yellow "CASH" / "नकद", blue "ALL VEHICLES" / "सभी वाहन" with a red lens and a green lens; no brand text | [A] lane signal rule |
| Rate board | 3.4 x 2.3 m, Hindi + English vehicle classes, blank numbers column (display slot) | Fee Rules 2008 [A] |
| Platform | top 0.84 m over the rail head (rail head z 0.20, ground z 0), coping face 1.675 m from the track centre, side platform 4.5 m, island 6.0 m, yellow line + tactile band | IRSOD slides [B] |
| Track | broad gauge 1.676 m, 60 kg rails (UIC60 profile), sleepers 2.6 m every 0.6 m on ballast | [B] |
| Foot overbridge | 6.5 m clear over the rail head (25 kV), 3.0 m wide, stairs 19 risers x 0.16 m in two flights | [B] |
| Structure gauge | nothing within 2.36 m of a track centre between 0.3 and 4.4 m over the rail head except platforms, tracks, signals, crossings (test) | [B] |
| Truck | a 12.7 t Yak is 8 x 2.5 x 3.5 m: it has 0.45 m each side in a lane and 2.0 m under the canopy beam (preview report) | |

## 3 What was built (piece, size, triangles, material)

### Toll plaza kit (`Data/Furniture/TollKit`, prefix `SM_HTS_`)

| Piece | Size x y z (m) | Triangles | Material slots | Collision shapes | Nanite | What |
|---|---|---|---|---|---|---|
| `Toll_Island_Core_L12` | 12.00 x 1.91 x 0.20 | 3,500 | Concrete, Paint, Rubber, Metal, Lamp_White | 1 | on | 12 m core; yellow / black kerb blocks |
| `Toll_Island_Nose_L3` | 3.00 x 1.90 x 1.48 | 5,063 | Paint, Concrete, Metal | 1 | on | nose points +X, joint at x = 0; crash cushion drums |
| `Toll_Booth_Single` | 2.95 x 1.96 x 3.07 | 10,510 | Concrete, Metal, Paint, Rubber, Roof, Lamp_Amber, Sign_Black, Lamp_White | 1 | on | 2.4 x 1.6 x 2.8 m, sill 0.9 m above the road, centre x = 0, stands on the island (z = 0.20 is the island top) glass: Toll_Booth_Single_Glass |
| `Toll_Booth_Single_Glass` | 2.06 x 1.52 x 1.00 | 12 | Glass_Clear | 0 | off (glass) | glass of SM_HTS_Toll_Booth_Single: placed with the same transform |
| `Toll_Booth_Double` | 6.25 x 1.96 x 3.07 | 22,672 | Concrete, Metal, Paint, Rubber, Roof, Lamp_Amber, Sign_Black, Lamp_White | 1 | on | two cabins 3.3 m apart glass: Toll_Booth_Double_Glass |
| `Toll_Booth_Double_Glass` | 5.36 x 1.52 x 1.00 | 24 | Glass_Clear | 0 | off (glass) | glass of SM_HTS_Toll_Booth_Double: placed with the same transform |
| `Toll_Boom_Housing` | 0.40 x 0.49 x 1.28 | 2,030 | Metal, Paint, Lamp_Amber | 1 | on | origin = ground at the housing; hinge at (0, 0, 1.0) |
| `Toll_Boom_Arm_L4p4` | 0.12 x 4.86 x 0.13 | 1,640 | Paint, Metal, Rubber, Lamp_Red | 0 | on | ANIMATED: origin = hinge, closed along +y, open = rotate 85 deg about x |
| `Toll_Signal_Post` | 0.30 x 0.28 x 1.81 | 1,406 | Metal, Lamp_Red, Lamp_Green | 1 | on |  |
| `Toll_LaneSign_ETC` | 0.25 x 3.21 x 0.95 | 2,753 | Paint, Metal, Lamp_Red, Lamp_Green, Sign_White | 1 | on | hangs from the canopy beam, face -X, lens slots red / green |
| `Toll_LaneSign_Cash` | 0.25 x 3.21 x 0.95 | 2,755 | Paint, Metal, Lamp_Red, Lamp_Green, Sign_Black | 1 | on |  |
| `Toll_LaneSign_All` | 0.25 x 3.21 x 0.95 | 2,878 | Paint, Metal, Lamp_Red, Lamp_Green, Sign_White | 1 | on |  |
| `Toll_Reader_Pole` | 0.99 x 1.40 x 5.40 | 3,426 | Concrete, Metal, Sign_Black | 1 | on | ETC reader pole, 5.4 m |
| `Toll_RateBoard` | 0.28 x 3.40 x 4.10 | 7,551 | Paint, Metal, Sign_Black, Sign_White, Display | 1 | on | slot M_HTS_Infra_Display = numbers column UV 0..1 |
| `Toll_RumbleStrip_W4p0` | 1.95 x 3.40 x 0.05 | 2,768 | Paint, Lamp_White | 0 | on |  |
| `Toll_SpeedHump_W4p0` | 0.90 x 3.40 x 0.08 | 87 | Paint | 1 | on |  |
| `Toll_Cone` | 0.40 x 0.40 x 0.70 | 920 | Rubber, Paint | 0 | on |  |
| `Toll_JerseyBlock_L2` | 2.00 x 0.60 x 0.83 | 392 | Concrete, Paint, Lamp_White, Metal | 1 | on |  |
| `Toll_Bollard` | 0.19 x 0.19 x 0.90 | 1,882 | Paint, Metal | 1 | on |  |
| `Toll_Drum` | 0.60 x 0.60 x 0.88 | 2,230 | Paint, Rubber, Metal | 1 | on |  |
| `Toll_Office_Small` | 10.60 x 7.30 x 5.80 | 15,898 | Concrete, Metal, Paint | 1 | on | front = +y glass: Toll_Office_Small_Glass |
| `Toll_Office_Small_Glass` | 7.77 x 5.10 x 1.10 | 20 | Glass_Clear | 0 | off (glass) | glass of SM_HTS_Toll_Office_Small: placed with the same transform |
| `Toll_Office_Admin` | 19.80 x 10.30 x 9.10 | 47,222 | Concrete, Metal, Paint | 1 | on | front = +y glass: Toll_Office_Admin_Glass |
| `Toll_Office_Admin_Glass` | 16.10 x 8.10 x 4.40 | 92 | Glass_Clear | 0 | off (glass) | glass of SM_HTS_Toll_Office_Admin: placed with the same transform |
| `Toll_LampPost_H10` | 0.60 x 2.77 x 10.09 | 3,122 | Concrete, Metal, Lamp_White | 1 | on |  |
| `Toll_LampPost_H10_Double` | 0.60 x 4.94 x 10.09 | 4,202 | Concrete, Metal, Lamp_White | 1 | on |  |
| `Toll_CctvPole` | 0.84 x 0.50 x 6.00 | 1,286 | Concrete, Metal, Sign_Black | 1 | on |  |
| `Toll_Fence_Seg3` | 3.14 x 0.14 x 1.28 | 2,916 | Metal | 1 | on | origin = start post, runs +x 3 m |
| `Toll_HeightGate_S8` | 0.40 x 8.40 x 5.35 | 11,865 | Paint, Metal, Sign_Black | 2 | on | limit bar 4.5 m |
| `Toll_HeightGate_S12` | 0.40 x 12.40 x 5.35 | 11,873 | Paint, Metal, Sign_Black | 2 | on |  |
| `Toll_Canopy_Span` | 13.00 x 5.90 x 1.00 | 44,004 | Roof, Metal, Paint, Lamp_White | 0 | on | one lane module 5.9 x 13 m, lowest edge 5.5 m, beam at x = 4.0 |
| `Toll_Canopy_EndCap` | 13.00 x 0.18 x 1.00 | 4,488 | Paint, Metal | 0 | on |  |
| `Toll_Canopy_Pillar` | 1.10 x 1.10 x 5.50 | 3,260 | Concrete, Metal, Paint | 1 | on | stands on the island at x = 4.0 |
| `Toll_Apron_5p9x12` | 12.00 x 5.90 x 0.47 | 1,236 | Concrete, Rubber | 0 | on | concrete lane slab 5.9 x 12 m, top +0.02 |
| `Toll_Apron_Wedge_L10` | 10.00 x 1.00 x 0.47 | 205 | Rubber | 0 | on | funnel wedge, scale x / y per instance |
| `Toll_Weighbridge_L18` | 18.00 x 6.45 x 3.13 | 20,416 | Metal, Paint, Roof | 1 | on | steel deck flush with the road, cabin at +y glass: Toll_Weighbridge_L18_Glass |
| `Toll_Weighbridge_L18_Glass` | 1.40 x 0.00 x 0.90 | 4 | Glass_Clear | 0 | off (glass) | glass of SM_HTS_Toll_Weighbridge_L18: placed with the same transform |
| **37 meshes (32 pieces + 5 glass)** | | **246,608** | | | | |

### Train station kit (`Data/Furniture/StationKit`, prefix `SM_HTS_`)

| Piece | Size x y z (m) | Triangles | Material slots | Collision shapes | Nanite | What |
|---|---|---|---|---|---|---|
| `Stn_Platform_Side_L6` | 6.00 x 4.55 x 1.05 | 23,760 | Concrete, Stone, Paint, Rubber, Metal | 1 | on | side platform 4.5 m, coping face 1.675 m from the track centre, top 1.04 m (0.84 over the rail head) |
| `Stn_Platform_Island_L6` | 6.00 x 6.10 x 1.05 | 41,908 | Concrete, Stone, Paint, Rubber | 1 | on | island platform 6.0 m, origin on its own axis |
| `Stn_Platform_Side_Ramp_L6` | 6.00 x 4.50 x 1.04 | 1,906 | Concrete, Rubber | 1 | on | end ramp 1:6, falls toward +x |
| `Stn_Platform_Island_Ramp_L6` | 6.00 x 6.00 x 1.04 | 506 | Concrete | 1 | on |  |
| `Stn_Shed_Side_Bay_L6` | 6.01 x 4.11 x 5.64 | 12,430 | Roof, Metal, Paint, Concrete, Lamp_White | 1 | on | steel Y-column bay 6 m, roof underside 4.8 .. 5.6 m over the platform |
| `Stn_Shed_Island_Bay_L6` | 6.00 x 6.46 x 5.79 | 17,034 | Roof, Metal, Paint, Concrete | 1 | on |  |
| `Stn_Shelter_Gable_6x3` | 6.48 x 3.61 x 3.92 | 11,996 | Metal, Roof, Paint | 1 | on | open gable shelter for halts |
| `Stn_Building_Small` | 13.40 x 9.08 x 8.09 | 59,504 | Stone, Concrete, Paint, Roof, Metal | 2 | on | 12 x 6 m, front facade y = 0 faces -y (the platform), floor at platform level glass: Stn_Building_Small_Glass |
| `Stn_Building_Small_Glass` | 9.35 x 6.12 x 1.50 | 32 | Glass_Clear | 0 | off (glass) | glass of SM_HTS_Stn_Building_Small: placed with the same transform |
| `Stn_Building_Medium` | 25.40 x 11.15 x 8.69 | 115,968 | Stone, Concrete, Paint, Roof, Metal | 2 | on | 24 x 7 m + porch with clock glass: Stn_Building_Medium_Glass |
| `Stn_Building_Medium_Glass` | 20.27 x 7.12 x 1.50 | 48 | Glass_Clear | 0 | off (glass) | glass of SM_HTS_Stn_Building_Medium: placed with the same transform |
| `Stn_Building_Terminus` | 41.40 x 16.56 x 19.16 | 169,106 | Stone, Concrete, Paint, Roof, Metal | 3 | on | 40 x 12 m with a clock tower glass: Stn_Building_Terminus_Glass |
| `Stn_Building_Terminus_Glass` | 35.10 x 12.12 x 1.50 | 64 | Glass_Clear | 0 | off (glass) | glass of SM_HTS_Stn_Building_Terminus: placed with the same transform |
| `Stn_Ticket_Hut_4p5x3` | 5.58 x 4.62 x 5.16 | 13,616 | Stone, Concrete, Paint, Roof, Metal | 1 | on | glass: Stn_Ticket_Hut_4p5x3_Glass |
| `Stn_Ticket_Hut_4p5x3_Glass` | 1.10 x 0.00 x 1.50 | 4 | Glass_Clear | 0 | off (glass) | glass of SM_HTS_Stn_Ticket_Hut_4p5x3: placed with the same transform |
| `Stn_Kiosk_3x3` | 3.60 x 3.40 x 2.65 | 8,942 | Concrete, Paint, Metal, Roof | 1 | on | glass: Stn_Kiosk_3x3_Glass |
| `Stn_Kiosk_3x3_Glass` | 1.90 x 2.41 x 1.00 | 8 | Glass_Clear | 0 | off (glass) | glass of SM_HTS_Stn_Kiosk_3x3: placed with the same transform |
| `Stn_Goods_Shed` | 25.28 x 10.02 x 7.12 | 89,212 | Stone, Concrete, Metal, Roof, Paint | 1 | on |  |
| `Stn_Wall_Stone_L3` | 3.10 x 0.68 x 2.42 | 7,484 | Stone, Concrete | 1 | on |  |
| `Stn_Pillar_Verandah` | 0.60 x 0.60 x 3.20 | 406 | Concrete | 1 | on |  |
| `Stn_Water_Column` | 2.06 x 1.03 x 5.02 | 4,890 | Concrete, Metal, Paint | 1 | on |  |
| `Stn_Fob_Deck_L6` | 3.40 x 6.08 x 3.54 | 17,138 | Concrete, Metal, Paint, Roof | 1 | on | deck over the tracks: runs along y, top at 7.15 m (6.5 m clear over the rail head) |
| `Stn_Fob_Landing_3x3` | 3.00 x 3.00 x 1.62 | 2,995 | Concrete, Metal, Paint | 1 | on |  |
| `Stn_Fob_Stair_Flight_H3` | 5.82 x 3.00 x 4.03 | 9,480 | Concrete, Rubber, Metal | 1 | on | climbs toward -x, 19 risers |
| `Stn_Fob_Column` | 0.90 x 0.90 x 5.66 | 920 | Concrete | 1 | on |  |
| `Stn_Bench_Steel_L2` | 2.00 x 0.54 x 0.95 | 1,528 | Metal, Paint | 1 | on |  |
| `Stn_Lamp_Post_H4p5` | 0.64 x 0.40 x 4.60 | 1,708 | Concrete, Metal, Lamp_White | 1 | on |  |
| `Stn_Bin` | 0.60 x 0.64 x 0.93 | 1,192 | Paint, Metal | 1 | on |  |
| `Stn_Clock_Post` | 1.00 x 0.30 x 3.70 | 2,610 | Metal, Paint | 1 | on |  |
| `Stn_NameBoard_L30` | 3.00 x 0.24 x 3.15 | 2,634 | Paint, Metal | 1 | on | lettering by the placer: sign kit glyphs + Hindi word |
| `Stn_PlatformNo_1` | 1.03 x 0.08 x 1.57 | 587 | Paint, Metal, Sign_White | 0 | on |  |
| `Stn_PlatformNo_2` | 1.03 x 0.08 x 1.57 | 598 | Paint, Metal, Sign_White | 0 | on |  |
| `Stn_PlatformNo_3` | 1.03 x 0.08 x 1.57 | 602 | Paint, Metal, Sign_White | 0 | on |  |
| `Stn_Signal_Post` | 0.68 x 0.60 x 5.72 | 3,716 | Concrete, Metal, Lamp_Red, Lamp_Amber, Lamp_Green | 1 | on |  |
| `Stn_Fence_Seg3` | 3.14 x 0.14 x 1.43 | 1,244 | Metal | 1 | on |  |
| `Stn_Track_Stub_L6` | 6.10 x 4.90 x 0.55 | 32,144 | Rubber, Concrete, Metal | 0 | on | broad gauge 1.676 m, 60 kg rails, sleepers 2.6 m every 0.6 m, ballast; no collision |
| `Stn_Track_Buffer_Stop` | 1.76 x 3.60 x 1.70 | 4,012 | Concrete, Metal, Paint | 1 | on |  |
| `Stn_Crossing_Panel_L6` | 6.00 x 5.00 x 0.50 | 2,120 | Concrete, Metal, Rubber | 1 | on |  |
| `Stn_Crossing_Housing` | 0.44 x 0.60 x 4.00 | 2,208 | Paint, Metal, Lamp_Red | 1 | on |  |
| `Stn_Crossing_Arm_L4p5` | 0.10 x 4.95 x 0.12 | 1,754 | Paint, Metal, Rubber, Lamp_Red | 0 | on | ANIMATED: origin = hinge |
| `Stn_Crossing_Cross_Sign` | 0.20 x 1.17 x 2.77 | 878 | Metal, Paint | 1 | on |  |
| **41 meshes (36 pieces + 5 glass)** | | **668,892** | | | | |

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
- the barrier arm is a separate mesh with its pivot at the hinge: animate a rotation about the travel axis (x of the kit) from 0 (closed, across the lane) to 85 degrees (open); arm and housing positions are in `infra_instances.json` (`SM_HTS_Toll_Boom_Housing`, `SM_HTS_Toll_Boom_Arm_L4p4`, z = island top 0.20 + hinge 1.0);
- the toll fee and the payment belong to the economy / UI sessions: the rate board has the blank `M_HTS_Infra_Display` slot for the numbers, the lane signs have the red / green lens materials (`Strength` parameter) to show open / closed.

## 6 Import into the game (runbook; the main chat does the editor steps, the editor is closed for the headless ones)

```
1  D:\UE\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe <uproject> -run=HtsWorldGen -Task=ImportAssets -Manifest=Data/Furniture/InfraTextures/import_manifest.tsv -MaxTexture=2048 -unattended -nosplash -nullrhi
2  ... -Task=InfraMaterials -Dest=/Game/HimalayanTruckSim/Roads/Toll        and again with -Dest=/Game/HimalayanTruckSim/Landmarks/Station        (ONE folder per run: cmd.exe cuts an argument at a comma; the FBX import finds a material of the slot name in the folder of the mesh)
3  ... -Task=ImportAssets -Manifest=Data/Furniture/TollKit/import_manifest.tsv        and the same for StationKit/import_manifest.tsv     (kind fbxkit: one mesh per FBX, the UCX_ boxes become its collision; the plain kind fbx would import every object as a mesh of its own and no collision; -Replace imports again)
   !! Manifest paths must be ABSOLUTE (the commandlet runs from the engine folder: a relative path is "cannot read the manifest"). From Git-Bash set MSYS_NO_PATHCONV=1 (it rewrites -Dest=/Game/... into C:/Program Files/Git/Game/...).
   !! Import the kit meshes FRESH: delete Content/.../Roads/Toll/SM_HTS_*.uasset and Landmarks/Station/SM_HTS_*.uasset first. A -Replace of an existing mesh is an atomic re-import with the OLD import options stored in the asset, which dropped the vertex colour (dirt, tint) of all 78 meshes. Script: claude_temp/scripts/infra_fresh_import_main.sh (editor closed).
4  check: automation test Hts.Infra.RealAssets (size, collision boxes, material slots, the saved usage flags of every slot material, the vertex colour of every mesh, Nanite on / off, against the kit manifests)
5  ... -Task=Infra -Network=<net_prepared.json> -Ground=<carved.r16> -OutDir=Data/Regions/uttarakhand        (writes infra_*.json next to the signs data)
6  copy infra_pads.json to Data/Generated/uttarakhand/ BEFORE the carve / forest / rocks / villages stages of the next level refresh
7  editor open, the Kumaon map: HtsWorldGenEditor.HtsLevelTools ImportInfra {"region": "uttarakhand"}        (folders Infra/Toll, Infra/Station, Infra/Lettering, emptied first; then restart the editor once: a Play in the session that spawned the actors does not stream them)
```
`Tools/blender/make_infra_import_manifests.sh` rewrites the three manifests (rows `source<TAB>destination<TAB>name<TAB>kind`). To rebuild the kits: `blender -b --python Tools/blender/make_toll_kit.py -- <out_dir> --words Tools/blender/infra_words_outlines.json` and the same for the station kit; `check_infra_kits.py` and `check_infra_fbx.py` are the tests; the Hindi words of the signs come from the repo's `hindi_outlines.ps1` (WPF shaping, offline) with the words of `Tools/blender/infra_words_in.json` (outlines: `infra_words_outlines.json`).


## 7 Results (2026-10-26 / 27)

### Real map (Uttarakhand, 16.3 km landscape, network `fin7`, OSM toll nodes, `pois.json`, `rail.json`)
**Update 2026-10-28: 6 plazas, not 8** (7,469 instances). The first Play with the real truck found a 0.39 m kerb where the truck comes onto the apron of the NH 7 plaza (T448467387: the plaza lies flat, the road under it climbs 2.2 %): the stage now needs the road under the aprons within `LipM` = 0.12 m of the level plaza, which drops T448467387 and T11982614843 (no other place on their roads) and moves T9816764604. The table below is the new one; the sentence under it counts the old 8 / 17. A paved ramp piece (kit) or a levelled road under the plaza would bring them back (Docs/TOLL_SYSTEM.md section 8).
`-Task=Infra` took 2.6 s: **25 toll sites (49 nodes, 29 of them outside the landscape), 8 plazas placed, 17 not; 108 station places, 66 placed, 42 not; 7,759 instances of 78 meshes (1,103 rows per mesh kind); audit IN01-IN15 all green. The source triangles of everything placed: 4.0 million in the 8 plazas, 68.8 million in the 66 stations (the ballast of the tracks is most of it; Nanite draws only what is on the screen, the frame cost is not measured yet).**

| Plaza (first node) | Road | Lanes (road width) | Funnel | Earthwork / grade / bend | Where (game m) |
|---|---|---|---|---|---|
| T4766185725 | SH, 6 m | 2 (6 m) | 40 m | 0.15 m / 0.1 % / 0.2 deg | 3805, 6942 |
| T5489723741 | NH 9 | 4 (14 m) | 24 m | 0.06 m / 0.1 % / 0.0 deg | -4908, 6476 |
| T5489723743 | NH 9 | 4 (14 m) | 40 m | 0.05 m / 0.2 % / 0.0 deg | -6002, 6899 |
| T5976185202 | NH 334 | 4 (14 m) | 40 m | 0.05 m / 0.0 % / 0.1 deg | -7889, 2344 |
| T9816764604 | NH 9 | 4 (14 m) | none | 0.08 m / 0.2 % / 0.7 deg | 893, 5931 |
| T9992032762 | NH 9 | 2 (7.2 m) | 24 m | 0.09 m / 0.1 % / 0.0 deg | 2962, 5878 |

The 17 plazas that are **not** placed are listed with their reasons in `infra_manifest.json` (`unplaced`): the mountain roads of the sites are full of bridges, hairpins and short pieces (for example the NH at -2102, 4111: 1,073 m corridor, 435 positions on a bridge or tunnel, 70 on a bend, 7 not level), two sites sit on 14-106 m long road pieces, one has no road within 40 m. **They were not forced**: a plaza on a bend or on a bridge would break the lane rule. Options for the producer: relax `-MaxBend` / `-Planar` (data run `-MaxBend=8 -Planar=0.5`), let the road generator straighten a stretch at each toll node, or accept that the hill tolls (Almora and Nainital roads) are drawn as a booth pair only (not built).

Stations: 7 medium (Laksar Jn, Raiwala Jn, Raja Ka Sahaspur Jn, Ramnagar, Kashipur Jn, Dehradun, Gajraula Jn) and 59 halts; 32 of the 66 use the mirrored kit (platform on the other side). Not placed (42): 17 where the rail line leaves the landscape within the search range, 12 with a road in every footprint tried, 12 within 100 m of a neighbouring station, 1 without a rail line within 160 m. **Kathgodam (terminus) and Haldwani (medium) are not placed**: roads and rail run side by side there, so neither the big recipe nor the halt recipe finds a footprint without a road (`infra_manifest.json` lists the counts per rule). A medium or terminus station that does not fit falls back to the next smaller recipe (terminus, medium, halt) before it is given up (test `integration_station_falls_back_to_a_smaller_kind`); the terminus recipe is proven on the test map only (`integration_station_terminus_at_the_end_of_the_line`). OSM cuts the track into many short ways: ways that meet at a node shared by exactly two ways are joined to one line (a switch stays a break), which raised the placed stations from 57 to 63 (test `integration_station_across_two_rail_ways`), the fallback to 66.


### In the main project and in the level (2026-10-27, first real look)

**Done.** Runbook steps 1-4 ran on the MAIN project (headless commandlets beside the open editor, 12:04-12:10): 18 textures, 14 + 14 materials, 37 + 41 meshes, 0 failures; `Hts.Infra.RealAssets` and `Hts.Infra.*` green on the main project. Step 5 (`hts_infra.exe`, network `fin7`, ground `bfin7/carved_buildings.r16`): same 8 plazas and 66 stations as before; the files are in `Data/Regions/uttarakhand/infra_*.json`, `infra_pads.json` is also in `Data/Generated/uttarakhand/` (step 6). Step 7 `ImportInfra` in the open Kumaon map: **7,759 of 7,759 rows spawned** (toll 864, station 5,459, lettering 1,436) in 77 cell actors, folders `Infra/Toll`, `Infra/Station`, `Infra/Lettering`, saved. Pictures (copies of six of them in `Docs/Benchmarks/2026-10-26_toll_station/level_*.png` and `play_*.png`): `claude_temp/out/toll_station/level/` (24 plaza and 6 station views from the editor camera: truck eye 40 m before the plaza, 75 m back, 40 m up; station aerial and track view) and `claude_temp/out/toll_station/play/` (Play with the truck parked on the approach and at the booth, one set per light).

**What the pictures show.** The plazas and stations stand where the data says, on the road and the rail line, the right way round, with signs, booths, canopy, boom arms, gate, rate board, lamps, fence; at 40 m they read as a real plaza (`level/toll1_NH7_driver.png`, `play/p1_atbooth_2.png`). A station fits its rails, shelters, footbridge and signals (`level/stn_LaksarJunction_track.png`).

**Defects found by looking, and what was done about each**
| # | Found | Cause | State |
|---|---|---|---|
| 1 | In Play every kit mesh was the engine's grey checker material | the 28 materials were saved without the usage flags Nanite and instanced meshes; the editor viewport sets them in memory when it first draws, a Play session and a build do not | **fixed**: `HtsInfraMaterials.cpp` sets both flags (not Nanite on the translucent glass), test in `Hts.Infra.Materials` and in `Hts.Infra.RealAssets` (the saved flags of every slot), seen red first, 28 materials remade in the main project, green |
| 2 | Rumble strips and the hump lay beside the pavement on the grass | the straightness check covers the booths and the funnel, the strips stand 26-46 m back where a curving road has moved 1 m or more | **fixed in the stage**: a strip or hump is left out where it would not lie on the paved width (road, wider inside the funnel); test `break_toll_approach_furniture_on_a_curve` red first (5 of 8 beside the pavement), 52 tests / 210 checks green; real map 7,759 -> 7,712 rows (47 pieces left out). **Needs `ImportInfra` again** (new `infra_instances.json` is in `Data/Regions`) |
| 3 | Concrete and paint are blown out white in sun, no dirt, no wear | **the vertex colour of the FBX (dirt, wear, tint) does not reach the engine meshes: 0 of every mesh's vertex instances are coloured, 78 of 78 meshes** (Blender export proven to carry it: `LayerElementColor`, non-white values). A `-Replace` import is an atomic re-import with the old import options of the asset;  | **cause found and fixed in the private copy, not yet in the main project**: the 2026-10-27 first import of the kits used `-Replace`, which is a re-import with the old options of the asset (`VertexColorImportOption` Ignore). The importer now sets Replace for kit imports (`HtsImportAssetsCommand.cpp`, with a count of coloured vertex instances in its report line) and the test "the vertex colour came through the import" (red for 78 of 78 meshes) is green after a FRESH import (delete the meshes, import): 2,760-9,990 coloured instances per mesh. **The main project still holds the colourless meshes**: `claude_temp/scripts/infra_fresh_import_main.sh` (editor closed) does the fresh import and the tests. The palette is also too bright (white 0.92, concrete 0.70; weathered concrete is 0.3-0.5): judge it in the level once the colour is there, then lower it in `hts_infra.py` and rebuild the kits |
| 4 | The editor showed the new actors only in the viewport, a Play in the same session showed none | in-session streaming of freshly spawned actors | the editor must be restarted once after `ImportInfra` (done), nothing to fix in code |
| 5 | Rate board and approach furniture float, forest and grass stand on the platforms and tracks (Ramnagar: trees through the platforms), the apron edges stand above the ground | the ground, forest, rocks and villages of the level were made before the plazas and stations existed | **level refresh needed**: `infra_pads.json` is in place for the next carve, forest, rocks and villages stages (runbook step 6); not run (it replaces the landscape and takes 25-40 minutes of the shared editor) |

**Light.** Sun (`clear_noon`): the plaza is a clean white block, the worst of the looks (defect 3). Overcast (`overcast_wet`) and golden hour: acceptable, the shapes read, shadows under the canopy are right. Night (`night_headlights`): the lane lamps (red / green lenses) glow and the booths show, **but the plaza has no light sources**: the luminaires are emissive meshes only, so the canopy does not light the booths or the road; a real toll is the brightest place on a night road. `storm_afternoon` and `monsoon_dusk` were taken but the weather assets of the sky session (`MPC_HTS_Weather`, `M_HTS_PP_Weather`: "run hts.wx.buildassets") are not built in the project, so there is no wet road and no rain on the kit: **rain is not reviewed**.

**Frame cost (measured, but not an A/B).** Play in the editor at the plaza (truck parked, default traffic, 1080p, window 35-47 s after begin play, `HtsFrameStats`): `clear_noon` 22.5 ms mean (44 fps, p95 25.3 ms), `overcast_wet` 24.8 ms (40 fps), `golden_hour` 25.3 ms (39.5 fps), `night_headlights` 20.8 ms (48 fps). These are the whole frame of the game in the editor (forest, villages, traffic, sky included); **the cost of the plaza itself was not separated** (the planned run with and without the `Infra` folder was stopped when the shared editor was needed for the producer's tests). Nanite draws only what the screen needs, the 8 plazas are 4.0 million and the 66 stations 68.8 million source triangles, the nearest plaza was in view in all of these frames.

### Tests (all green unless noted)
| Level | What | Result |
|---|---|---|
| Unit + integration + break (plain C++, `Tests/InfraCore/run_infra_tests.bat`, MSVC release; also ASAN variant) | transform / recipe / geometry units, golden parity of the C++ recipes with the Blender `assemble()` (65 checks), synthetic maps for toll and station, 22 break tests (empty / NaN / hostile files, bridge-only roads, zigzag rail, houses everywhere, road across the line, duplicate nodes, nodes at and beyond the edge, unknown kinds, UTF-8 output folder, rail beyond the landscape edge, ...), mutation checks | **52 tests, 210 checks, 0 failed, 0 crashes** |
| Kit checks in Blender (`check_infra_kits.py`, `check_infra_fbx.py`) | pieces, grid, gauge, 4.5 m height gate, canopy 5.5 m, truck clearance, UV, material slots, collision, FBX re-import (610 checks), triangle budgets per piece (rule 12) | 464 + 610 checks green |
| Unreal automation (private build copy, nullrhi) | `Hts.Infra.Materials` (18 textures, 14 materials, wiring, refusals, all-or-nothing, keep / replace), `Hts.Infra.CarveInput` (infra_pads.json read next to temples and fuel pads, broken file refused), `Hts.Infra.RealAssets` (the 78 imported meshes against the kit manifests: Nanite on (off on glass), size 3 cm, collision shapes, material slots), `Hts.LevelTools.ImportInfra` | green |
| Real map | acceptance IN01-IN15 on the written files | green |

What I tried to break and what broke (each is a regression test now): rail positions past the end of a line looked "straight" (clamped walk) -> line-extent check; the solid footprint was far too wide (used the whole kit) -> solid rectangle from the outermost track; approach furniture fell inside a compact plaza -> clamp of x; heading audit failed for the reverse direction -> mod 180; walk degenerated at the end of a road -> arc clamp; NaN ground and invalid option values -> refused with a message; **station pieces beyond the landscape edge (found on the real map: rows at y = 8,205 m) -> footprint must lie inside the landscape**; the two editor tests expected log lines that the code never writes (errors are returned as text) -> tests fixed; **OSM cuts rails into short ways** (Kathgodam: "rail line too short") -> ways joined at nodes of exactly two ways; a big station in a tight town found no room -> falls back to the smaller recipe; an unknown kind must NOT fall back (test kept); an unplaced station now lists every reason with its count. **The real import (found by `Hts.Infra.RealAssets`):** manifests of kind `fbx` imported every FBX object as a mesh of its own, so the UCX_ boxes were visible geometry and there was no collision (-> kind `fbxkit`); the legacy FBX importer that kind needs read the metre numbers as centimetres (meshes 100 times too small -> the Blender export writes centimetres, `FBX_SCALE_NONE`, 540 FBX round-trip checks still green); `-Dest=A,B` was cut at the comma by cmd.exe and the station folder got no materials (-> one folder per run); an engine LOD group moved three meshes by up to 18 cm (-> removed); in my private build copy `robocopy` kept the old time stamps and UBT called a changed source up to date (-> the build script touches the files).

### Not proven yet
- **What the plaza costs per frame** (rule 11c): the whole-frame numbers above are measured, the run with and without the `Infra` folder (same spot, same seconds) is not. Run it once the colour fix is in: `claude_temp/scripts/infra_play.sh` (drive args with `frame_log`), then `CleanFolders {"FoldersCsv": "Infra/Toll,Infra/Station,Infra/Lettering"}`, the same run, `ImportInfra`. A medium station (3.0 M source triangles, Laksar Junction -6543, 1108) has pictures but no frame numbers.
- **The look in rain and at dusk** with the sky session's weather assets (see "Light" above), and the look of the kit once the vertex colour has arrived (sun was the worst look because of the missing colour).
- **The level refresh** that makes room for the plazas and stations: carve (`infra_pads.json`), forest, rocks, villages, grass (defect 5). Not run.
- **The toll as gameplay** (truck passes, barrier opens, fee deducted, ledger): the producer asked for it on 2026-10-27 13:11 and it belongs to this session's hand-over (section 5) with the traffic and economy sessions; nothing of it exists yet except the data (`lane_paths`, arm and housing rows).

## 8 What is missing (plain words)
1. **In the main project and in the level, but not finished.** Imported, placed (7,759 rows), looked at in sun, overcast, golden hour, night; found and fixed: material usage flags, approach furniture on curves (the data is regenerated, the level still holds the old rows: `ImportInfra` again). **Open and blocking the look: the meshes in the main project are the colourless first import** (run `claude_temp/scripts/infra_fresh_import_main.sh`, editor closed); **the level around the plazas and stations is not refreshed** (forest and grass on the platforms, ground not carved to the aprons). No light sources at night (the luminaires are emissive meshes only; real lights per canopy span and per lamp post are to be added to the placement). The producer's toll gameplay (pass, barrier, fee, ledger) is not built.
2. **17 of 25 toll sites have no plaza** (bridges, hairpins, pieces of road that are too short; listed with reasons). The rules were not bent. Decision for the producer: relax the rules, make the road generator straighten a stretch there, or leave those tolls as they are.
3. **Kathgodam and Haldwani have no station** (road next to the rail line). The two big stations of the story need a hand-placed spot or a road change.
4. **The barrier arm does not move in game.** The arm is a separate mesh with its pivot at the hinge and the positions are written; the animation, the stop at the booth, the payment, the fee UI and the red / green lamps belong to the traffic and economy sessions (hand-over in section 5; the slow-down rule there is a proposal, nobody wired it).
5. **No trains, no timetable, no level crossing logic, no station announcements.** The crossing panel, arm and sign are modelled only.
6. **Station names in Hindi are not done** (the English name is built from the sign kit letters; the Hindi words need word meshes). The Hindi lane signs and the rate board have their Hindi words.
7. **Below the bar of rule 12 still:** no LODs (Nanite only; the glass meshes are plain static meshes); the textures are six 1024 px generated sets tinted by vertex colour (no 2048 hero sets, no trim sheets, no decals); wear and dirt are vertex colour only (baked ambient occlusion, splash, streaks) and cannot show a scratch or a rust edge; the in-level frame cost and the look in sun, shade, rain and dusk are unreviewed; piece sizes tagged [E] in the research file (booth, boom arm, lane sign layout) still need a second source.
8. **Traffic lane graph is not changed**: `lane_paths` is data for the traffic sessions; until they read it, cars would drive through the plaza as through a plain road (lanes are 3.4 m, the islands are solid).
9. The Brazilian toll model the producer dropped (`assets\posto-pedagio...`) is **not used**: no licence file, a real company's brand, 105k polygons; layout numbers only.
