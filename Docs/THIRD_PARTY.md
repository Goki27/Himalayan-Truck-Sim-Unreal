# Third-party code and content

| What | Where | Licence | Notes |
|---|---|---|---|
| RoadBuilder 0.5 (fullike) | `Plugins/RoadBuilder` | MIT (`Plugins/RoadBuilder/LICENSE`, keep it) | https://github.com/fullike/RoadBuilder, cloned 2026-10-18 (depth 1). Road scenes, lanes, markings, junctions, props, ground meshes, OpenDRIVE export |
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
