# Third-party code and content

| What | Where | Licence | Notes |
|---|---|---|---|
| RoadBuilder 0.5 (fullike) | `Plugins/RoadBuilder` | MIT (`Plugins/RoadBuilder/LICENSE`, keep it) | https://github.com/fullike/RoadBuilder, cloned 2026-10-18 (depth 1). Road scenes, lanes, markings, junctions, props, ground meshes, OpenDRIVE export |
| CDT (Artem Amirkhanov et al.), bundled by RoadBuilder | `Plugins/RoadBuilder/Source/ThirdParty/CDT` | **MPL-2.0** (file-level copyleft) | constrained Delaunay triangulation used for junction surfaces. We modified `KDTree.h` and `Triangulation.hpp` (below): MPL-2.0 requires the source of those modified files to be offered to anyone who receives the game; publish them (e.g. a public gist / credits page link) before release |
| RoadBuilder sample content (Content.zip from the author's Google Drive link in the README) | `Plugins/RoadBuilder/Content` (Materials, Meshes, Textures, Maps) | author's; some pieces are Quixel Megascans (`S_Concrete_Barrier`, `S_Modular_Metal_Guardrail_Kit`) | **do not ship the Megascans pieces** unless we own them on Fab; replace with our own / Fab-owned props before release |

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
