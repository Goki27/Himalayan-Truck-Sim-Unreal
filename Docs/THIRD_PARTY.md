# Third-party code and content

| What | Where | Licence | Notes |
|---|---|---|---|
| RoadBuilder 0.5 (fullike) | `Plugins/RoadBuilder` | MIT (`Plugins/RoadBuilder/LICENSE`, keep it) | https://github.com/fullike/RoadBuilder, cloned 2026-10-18 (depth 1). Road scenes, lanes, markings, junctions, props, ground meshes, OpenDRIVE export |
| CDT (Artem Amirkhanov et al.), bundled by RoadBuilder | `Plugins/RoadBuilder/Source/ThirdParty/CDT` | **MPL-2.0** (file-level copyleft) | constrained Delaunay triangulation used for junction surfaces. We modified `KDTree.h` and `Triangulation.hpp` (below): MPL-2.0 requires the source of those modified files to be offered to anyone who receives the game; publish them (e.g. a public gist / credits page link) before release |
| RoadBuilder sample content (Content.zip from the author's Google Drive link in the README) | `Plugins/RoadBuilder/Content` (Materials, Meshes, Textures, Maps) | author's; some pieces are Quixel Megascans (`S_Concrete_Barrier`, `S_Modular_Metal_Guardrail_Kit`) | **do not ship the Megascans pieces** unless we own them on Fab; replace with our own / Fab-owned props before release |
| Natural Earth `ne_10m_admin_0_countries_ind` (India point of view) | master `Data/Raw/world/ne_10m_admin_0_countries_ind.geojson` (read-only, not in git); the game reads the cut `Data/World/outline_ne10m_ind.geojson` (India and 8 neighbours, coordinates to 1e-4 degree, in git) | public domain (naturalearthdata.com terms of use: no permission and no credit needed; we credit anyway) | https://github.com/nvkelso/natural-earth-vector (`geojson/ne_10m_admin_0_countries_ind.geojson`), downloaded 2026-10-23 with the producer's yes, 13,242,091 bytes, git blob sha1 `852f3fdf92c01811d433e258b1475179184bd9b0`. Draws India (the Survey of India depiction) and its neighbours on the world map screen; lines are drawn as the file has them. Credit "Made with Natural Earth" on the map screen and in `Data/World/world_map.json` (`credits`). Rebuild the cut: `Tests/WorldCore/run_tests.bat --filter Debug_BuildOutline --set build_outline=1` |

## Our changes to RoadBuilder (UE 5.3 -> 5.8 port, 2026-10-18)
1. `Public/Settings.h` renamed to `Public/RoadBuilderSettings.h` (UHT forbids two headers with one name; 5.8 has
   `WorldBookmark/.../Settings.h`); all includes updated.
2. `RoadMarking.h`: `DisallowedClasses = "PolygonMarkStyle"` -> `"/Script/RoadBuilder.PolygonMarkStyle"` (5.8 needs
   full class paths in metadata).
3. `RoadBuilder.uplugin`: added the ProceduralMeshComponent plugin dependency; EngineVersion 5.8.0.
4. `RoadBuilderEditor.Build.cs`: added the `PCG` module (its headers were used without the dependency; link error).
5. `RoadScene.cpp` `AJunctionActor::Build`: guard against an empty lane-shape map / too few corner points (null
   dereference crashed the editor when a junction got road ends instead of crossing roads).
6. `RoadScene.cpp` `ARoadScene::Rebuild`: ground generation behind console variable `rb.BuildGrounds` (default 0);
   the CDT ground triangulation ran out of memory (210 GB) on mountain-sized areas. Our landscape is the ground.
7. `RoadScene.cpp` `ARoadScene::GetAllJunctionSlots`: one pass over the junctions' gates instead of roads x junctions.
8. `RoadScene.cpp` `ARoadScene::Rebuild`: the junction merge loop recomputes only junctions changed by a merge, logs each
   pass and stops after `rb.MaxJunctionSolvePasses` (500); timing logs for junction and road mesh building.
9. `RoadScene.cpp` `AJunctionActor::Update`: corner search along a road edge capped at `rb.JunctionCornerSearchCm`
   (200 m); it walked up to half the road (kilometres of octree queries) and froze whole-map rebuilds.
10. `RoadScene.cpp` `AJunctionActor::Build`: junction outlines over 3,000 points are logged with their position and left
    unpaved (data error to fix in the road data).
11. `RoadMesh.cpp` `FStaticRoadMesh::AddPolygon`: repeated outline points (< 5 cm) removed, refinement capped at 4,000
    Steiner points.
12. CDT `Triangulation.hpp` `refineTriangles`: skip non-finite circumcenters (near-degenerate triangles; the original only
    asserted, compiled out in Development). CDT `KDTree.h` `insert`: non-finite points rejected (extendTree looped forever
    and allocated 71 GB), split depth capped at 64 (coincident points).

## Vehicle sounds (2026-10-23)
`assets/audio/unity_set/` (copied from the Unity project, `Assets/_MAIN_DoNotDelete/HimalayanTruckSim/Audio/Derived`) and `Content/HimalayanTruckSim/Audio/` (imported): EngineIdle / EngineMid / EngineRun / EngineLoad loops, Horn_* , AirPuff, AirRelease, ReverseBeeper_Loop, Starter_PV3S_Loop. The sources named in the Unity project's `LICENSE.txt` (verified there on 2026-10-13, all **CC0**, no credit needed): Freesound 187564 qubodup (truck engine idle loops), 637514 kyles (big truck diesel engine), 131930 mcpable (industrial air horn), 165167 goose278 (tractor connecting to a trailer with air brake). Used since 2026-10-24: **Freesound 157451, "car gear shift change up / down" by qubodup, licence CC-BY 4.0 (credit required)**: the short click of every gear change (imported as Content/HimalayanTruckSim/Audio/Raw/SW_gear_shift_qubodup_157451). Credit line for the game credits: "Gear shift sound by qubodup (freesound.org/s/157451), CC BY 4.0". The origin of `ReverseBeeper_Loop` and `Starter_PV3S_Loop` is not written in that licence file: check before shipping.

**Producer drop (2026-10-23, `audio/` -> `Content/HimalayanTruckSim/Audio/ProducerDrop`):** ten mp3 files the producer collected and cleared for use on 2026-10-23 19:50 ("you can use them"): `freesound_community-truck-brakes-33606`, `-oldtruckcutsoff-79844`, `-truck-starting-83415`, `-truck-passing-2-27104`, `-truck-reverse-beeper-88017`, `-diesel-truck-idling-frontwav-14418` (Pixabay uploads of the user "freesound_community"; Pixabay content licence, no credit needed), `audley_fergine-truck-horn-2-280800`, `universfield-truck-horn-153263` (Pixabay), and two ElevenLabs generated sounds (`ElevenLabs_Heavy_truck_gear_change...`, `ElevenLabs_Grinding_manual_transmission_shift...`; the producer's own use, licence terms to be kept with the account). Wired: brakes (squeal), oldtruckcutsoff (stall), truck-starting (start), gear change (clunk), grinding (fault), the two horns. Unused so far: truck-passing (traffic), diesel-truck-idling, the second reverse beeper.
