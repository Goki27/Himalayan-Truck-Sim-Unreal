# Level tools: the level refresh in C++ (2026-10-24)

The refresh of the Kumaon map (clean, cells, landscape, furniture, water, villages, walls, forest, rocks, signs, gantries, landmarks, region, save) is no longer Python: `UHtsLevelTools`
(`Plugins/HtsWorldGen/Source/HtsWorldGenEditor/Private/HtsLevelTools.cpp`, tools listed in `Public/HtsLevelTools.h`) is a toolset of the editor's MCP server (`HtsWorldGenEditor.HtsLevelTools`,
`call_tool`), and `scratch/refresh_level.sh <road tag> <buildings tag> <guard tag> [step ...]` drives it with curl (steps and environment: the head of that script). Every tool answers one JSON text:
`{"ok": true, "seconds": ..., counts}` or `{"ok": false, "error": ...}`; a step that did its work but met a problem on the way (a cell file that failed, a package that could not be saved) answers
`ok: false` WITH its counts. The editor must be open with the Kumaon map (the tools refuse to edit any other map), the plugin built into it, and the staged files installed first (`scratch/install_*.sh`, editor closed).

## Rules of the tools (each one is a test)

1. **All input is checked before the first actor or asset is removed**: the map, the folder or file, its JSON and every row, the meshes, the materials, the libraries called by name. A bad input leaves the map as it was.
2. **Every step replaces what it made**, so running it again is the way back (no cancel exists: a tool is synchronous on the game thread; closing the client does not stop it).
3. **No success without proof**: counts are compared with the file (`3 of 5 sign instances spawned` is a failure), a failed save is a failure (`SaveAll` too), actors that cannot be destroyed are a failure.
4. Outliner folders are matched by prefix; an empty name matches nothing, and actors without a folder are in no folder (their path `None` is not a folder name).
5. A region is a folder name (letters, digits, `_`, `-`), never a path.

## Two things only the live editor showed (2026-10-24, first real refresh)

1. **The toolset must be registered after the engine is up.** Registered in `StartupModule` it never reached the MCP (`IsToolsetClassRegistered: Editor is not available`); `FHtsWorldGenEditorModule` registers on `FCoreDelegates::GetOnPostEngineInit()` and not in commandlets (test `Registered`, which calls the tool through the registry as the MCP does).
2. **No modal dialog may open in a tool call.** The first Water body of a fresh landscape makes the engine ask "Insert New Landscape Edit Layer" (list Water / Artist_Sculpt / Layer, button Complete) and the call waits for a click for ever. `ReplaceLandscape` and `BuildWaterBodies` switch `ULandscapeSettings::bShowDialogForAutomaticLayerCreation` off for the length of the call (the fake library records it; the tests check it is off during the call and restored after).

## Tests (`Hts.LevelTools.*`, `HtsLevelToolsTests.inc`, fake libraries `HtsLevelToolsFake.*`)

Run: `bash scratch/hlt_build.sh` (private build copy `HtsDevAssets`, the main editor can stay open), then `bash scratch/hlt_test.sh [filter]` (headless, no rendering: the tests that need a map replace the
open map with a blank one and make it count as "the Kumaon map"; in an editor window they report "skipped" and leave the open map alone). The libraries the tools call by name are replaced by
`UHtsLevelToolsFake` (records the calls, spawns marker actors in the folder it is given), so no Kumaon assets are needed. Every refusal test puts a marker actor in every folder the tools empty and checks that
all of them are still there and that the library was not called.

| Test | What it checks |
|---|---|
| `MapGuard` | all tools but SaveAll refuse when the Kumaon map is not open, before anything else |
| `Clean` | the folders of CleanEnvActors, exact counts, twice in a row, blank / empty names, the folder `None`, 2,500 actors in chunks |
| `ShowRegion` | radius 0 / negative / NaN / infinity, NaN centre; a valid call on a map without World Partition |
| `ReplaceLandscape` | 18 bad inputs (missing files, missing / text / negative keys, size not 254k+1, short file, size x size x 2 beyond 32 bits, library missing) leave the old landscape; a valid run twice leaves one |
| `ImportFurniture`, `ImportVillageWalls` | 11 bad inputs (missing folder, 8 bad manifests, missing materials, library missing), a failing importer: no asset deleted; the valid run deletes only stale `SM_RoadCell_*`, ray tracing off, twice |
| `ImportSigns`, `ImportGantries` | empty / corrupt / short-row files, missing meshes and FBX, bad region names, library missing, too few spawned, failing library; production arguments; twice |
| `BakeForest`, `BakeRocks` | missing / empty folder, names without a cell, one bad file among three (all or nothing), missing mesh, bad culling, library missing; one file failing in the middle and the rerun; empty cells |
| `BuildWaterBodies` | missing / corrupt / empty rivers and lakes, library missing (no zone made, nothing removed); one zone after two runs |
| `PlaceLandmarks` | 17 bad inputs (missing / corrupt / empty list, bad entries, model with a path, text numbers, outside the map, duplicate names, a model not in the project, bad region): the old temples stay; two temples at (x, y, z - 0.45 m) with yaw, label `LM <name>`, folder `Landmarks`, the three old actors replaced, twice without duplicates |
| `ImportVillages`, `ImportCells` | bad files, NaN cell size, an empty manifest is no success |
| `LockedFiles` | a signs file another program holds open; a package that cannot be saved: `SaveAll` says so |
| `Signatures` | the parameter blocks of every call by name match the real libraries and the fake (names, types, offsets) |
| `Units` | cell names of files, folder lists, region names and files, number fields, instance files (200,000 rows in 0.5 s), cell manifests |
| `RealData` | the real files (213 instance files, 1,137,897 rows; rivers, lakes, landscape meta) pass the checks. Needs `Data/` (main project; the private copy sees it through a temporary junction) |
| `Live.Refusals` | in the editor window with the real map open: every refusal leaves the loaded actors unchanged (read only) |

Not testable, so not tested: a cancel in the middle (see rule 2) and half of the World Partition unloaded (the blank map has none: `Live.Refusals` and the real refresh cover that).
