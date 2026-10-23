# Project structure (Content clean-up of 2026-10-23)

Producer's order, 2026-10-23 14:05 IST: clean the project structure, remove what is not needed, then the driving system is built.
Done in two windows of the live editor (14:10 to 15:00 and 15:28 to 15:43 IST), in small reversible steps. Nothing was deleted: unused
packs and demo levels went to a quarantine folder, used packs were moved with the editor's own rename (it repoints and re-saves every referencer).

## Result

| | before | after |
|---|---|---|
| `Content` size | 30.90 GB | 11.31 GB |
| folders at the `Content` root | 23 | 8 |
| asset packages under `/Game` (registry) | 25,433 | 20,914 |
| missing references from our content (`HimalayanTruckSim`, World Partition actors and objects): edges / distinct targets | 10 / 10 | 10 / 10 |
| missing references inside packs (not ours, old) | 109 edges | 41 edges (the 68 that went were inside the quarantined packs) |

The 10 missing references of ours are old and untouched here: 9 point from one World Partition actor file to another (a parent or
child actor that a clean-up removed earlier) and 1 is a PivotPainter texture `/Game/TreeTemplate/...` used by
`MI_HTS_spruce_full_03_leaf` (that folder never existed in this project). The numbers come from
`scratch/structure/missing_refs.py` (checks the dependency list of every package against the files on disk; output
`scratch/structure/missing_<time>.json`), run before and after every step. A second, independent check scanned every `.uasset`/`.umap` of
our content, the 12,272 World Partition files and the plugins for the text `/Game/<Pack>/`: it found exactly the referencers listed below and
no World Partition actor refers to any pack directly (they only use our own meshes in `/Game/HimalayanTruckSim`).

## Content root

Before (23): `AsphaltMat` 2.36 GB, `CitySampleVehicles` 7.94, `Collections`, `Desktop_Trees_60` 0.02, `Developers`, `Fab` 1.93,
`GranularToolkit` 0.004, `HimalayanTruckSim` 2.62, `Iceland_Environment` 1.26, `IndustrialPropsPack` 0.34,
`JVAD3D_SimpleWaterPuddles` 0.02, `Modular_Rural_Cabin` 1.66, `PN_Fern` 1.51, `PN_coniferBushes_I` 0.49,
`PN_interactiveSpruceForest` 1.57, `STF` 3.23, `Street_Props_Pack_V1` 1.56, `StylizedBridge` 1.21, `TileableForestRoad` 0.08,
`TrafficSignPackVOL1` 0.02, `VehicleVarietyPack` 1.47, `__ExternalActors__` 1.60, `__ExternalObjects__`.

After (8):

| Folder | Size | What |
|---|---|---|
| `HimalayanTruckSim` | 2.62 GB | everything we make (layout below) |
| `ThirdParty` | 4.65 GB | `Desktop_Trees_60` 0.02, `Iceland_Environment` 1.06, `PN_interactiveSpruceForest` 1.24, `STF` 2.33 (re-saved packs are smaller than before) |
| `AsphaltMat` | 2.36 GB | left in place, see below |
| `TileableForestRoad` | 0.08 GB | left in place, see below |
| `__ExternalActors__`, `__ExternalObjects__` | 1.60 GB | World Partition files of Kumaon: never touched by hand |
| `Collections`, `Developers` | 0 | editor-managed, empty |

Our own folder `Content/HimalayanTruckSim` keeps its layout: `Data` 0.03 GB, `Indian` 0.65, `Landmarks` 0.48, `Maps`, `Materials`,
`PCG`, `Roads` 1.15, `Vegetation` 0.02, `Vehicles` 0.29. New empty homes for the driving work, created through the editor (each has
a `.gitkeep` so the folder exists after a clone): `Blueprints` (pawns, game mode, thin wrappers over the C++),
`Input` (Enhanced Input actions and mapping contexts), `UI` (HUD, menus), `Audio` (MetaSounds, sound classes), `Effects` (Niagara:
dust, rain, smoke, brake heat), `Physics` (physical materials, tyre and surface tables). Vehicle assets stay in `Vehicles`.

Policy from now on: a new third-party pack goes to `Content/ThirdParty/<Pack>` (Fab and the launcher install to the root: move
it with the steps below, or ask for it). `.gitignore` keeps everything under `Content` except our three folders out of git.

## Every pack: size, who uses it, decision

"Referenced" = the registry (hard and soft references) and the byte scan agree. Script mentions are in `Tools` unless noted.
Sizes are those before the clean-up.

| Pack | GB | Assets | Referenced by | Decision |
|---|---|---|---|---|
| `AsphaltMat` | 2.36 | 53 | 4 assets of ours (lane shapes `LS_HTS_Asphalt`, `_NH`, `_ODR`, `_SH`); **plugin C++** `HtsCellImport.cpp` (road material fallback `MI_AsphaltMat_Inst1-4`); `kumaon/ue_road_styles.py`, `roads/ue_roads_import.py`, `kumaon/ue_build_level.py` | used, **left in place: path is hard-coded in plugin C++ (not to be touched in this task) and the road refresh loads it** |
| `TileableForestRoad` | 0.08 | 6 | `LS_HTS_Gravel`; the same C++ file (track road material); `ue_road_styles.py`, `ue_roads_import.py` | used, **left in place: same reason** |
| `Desktop_Trees_60` | 0.02 | 18 | 12 assets (`PCG_HTS_Forest`, `M_HTS_BroadleafLeaf`, `Vegetation/Trees/BL_01..10`); `kumaon/ue_build_pcg_forest.py`, `ue_build_tree_materials.py`, `ue_forest_meshes.py`, `ue_tree_lods.py` | used, **moved to `ThirdParty`** |
| `PN_interactiveSpruceForest` | 1.57 | 363 | 11 assets (`PCG_HTS_Forest`, `Vegetation/MI_HTS_spruce_*_leaf`, `Trees/CO_Spruce_*`); `ue_build_pcg_forest.py`, `ue_build_tree_materials.py`, `ue_forest_meshes.py` | used, **moved to `ThirdParty`** |
| `Iceland_Environment` | 1.26 | 80 | 5 assets (landscape master `M_HTS_LandscapeAuto`, road master `M_HTS_Road`, `M_HTS_Structure`, `M_HTS_Furn_Steel`, `M_HTS_Furn_Stone`); `kumaon/ue_build_level.py`, `ue_landscape_material.py`, `ue_structure_material.py`, `roads/ue_furn_material.py`, `roads/ue_road_material.py` | used, **moved to `ThirdParty`** (its demo level `Example_Map` went to the quarantine first) |
| `STF` | 3.23 | 492 | 25 assets (`M_HTS_LandscapeAuto`, `Vegetation/Grass/GT_HTS_*`, `Vegetation/Rocks/RK_*`); `kumaon/ue_grass_types.py`, `ue_forest_meshes.py`, `ue_rock_meshes.py`, `ue_landscape_material.py` | used, **moved to `ThirdParty`** (its 4 demo levels `Pack03-LandscapePro/Maps` went to the quarantine first) |
| `CitySampleVehicles` | 7.94 | 1,405 | nothing | **quarantined** (Epic City Sample cars, European look, UE-only licence; `TRAFFIC_SYSTEM.md` names it only as quick test traffic; 65 missing references inside the pack already) |
| `VehicleVarietyPack` | 1.47 | 156 | nothing | **quarantined** (Epic Chaos vehicle blueprints; `TRAFFIC_SYSTEM.md`: physics hand-over tests only) |
| `Fab` | 1.93 | 495 | nothing (probe `scratch/tex_export2.py`) | **quarantined** (Megascans placeholder materials, a fantasy-village GLB demo) |
| `Modular_Rural_Cabin` | 1.66 | 587 | nothing | **quarantined** (European cabin kit) |
| `Street_Props_Pack_V1` | 1.56 | 191 | nothing | **quarantined** (planned for road dressing, never used) |
| `PN_Fern` | 1.51 | 227 | nothing (probe `scratch/list_trees.py`) | **quarantined** |
| `StylizedBridge` | 1.21 | 932 | nothing; one constant `ROAD_MAT` in the one-off bootstrap `kumaon/ue_build_level.py` | **quarantined**, the constant now points to `AsphaltMat/MI_AsphaltMat_Inst1` |
| `PN_coniferBushes_I` | 0.49 | 189 | nothing (probes `scratch/list_trees.py`, `tree_row.py`) | **quarantined** (3 missing references inside the pack already) |
| `IndustrialPropsPack` | 0.34 | 183 | nothing | **quarantined** (planned for dhabas and fuel stations, never used) |
| `TrafficSignPackVOL1` | 0.02 | 63 | nothing | **quarantined** (European signs; Indian signs are our own) |
| `JVAD3D_SimpleWaterPuddles` | 0.02 | 20 | nothing | **quarantined** (planned for the weather pass) |
| `GranularToolkit` | 0.004 | 12 | nothing | **quarantined** (MetaSound granular synth: `ASSET_INVENTORY.md` plans it as the base of the engine sound, so it is the first pack to restore when the audio pass of the driving work starts) |

Disk-only analysis for the two late moves (`scratch/structure/ref_paths.py`, 20,974 files): outside the packs only 5 Iceland textures
(`T_Iceland_Grass` base colour and normal, `T_Snow` base colour and normal, `T_Voronoi_Perturbed_4k`) and 89 STF assets (81 under
`Pack03-LandscapePro/Environment/Foliage`, 8 under `Environment/Landscape`) are named, and nothing names the demo levels.

## Quarantine and how to put things back

Everything is under `D:\HimalayanTruckSim_UE\_quarantine\2026-10-23\` (`README.txt` there), with the same relative path as in `Content`:

- `Content\<Pack>` the 12 packs above (18.16 GB, 4,460 files) plus two demo-level folders (0.84 GB, 60 files):
  `Content\STF\Pack03-LandscapePro\Maps` (4 worlds up to 370 MB with build data and shared assets) and `Content\Iceland_Environment\Example_Map`
  (a 180 MB world). `MANIFEST.tsv` lists pack, files, bytes, time, old path and the reason. The demo levels still name `/Game/STF/...` and
  `/Game/Iceland_Environment/...`: put back under `ThirdParty` they would show missing references, so restore them only to look at them.
- `dev_runs\HtsDevRun_<n>` the 10 old snapshot folders of the private dev copies (541 files, 2.3 GB, newest file 38 to 48 hours old at the move, no
  process named them), moved from the disk root on the producer's yes (15:27 IST). Move one back to `D:\HimalayanTruckSim_UE\` if a script needs it;
  `scratch/bridges/dev/rsnap.sh` creates a new `HtsDevRun_<name>` on demand.
- `regroup_leftovers\Content\...` the superseded originals the editor leaves behind after a rename (1 build-data file of the
  `Desktop_Trees_60` demo level, 17 UE4 Mannequin example files of `PN_interactiveSpruceForest`). The re-saved copies live under `ThirdParty`.

Restore a pack (PowerShell), then let the editor see it (or restart it):

```powershell
Move-Item 'D:\HimalayanTruckSim_UE\_quarantine\2026-10-23\Content\GranularToolkit' 'D:\HimalayanTruckSim_UE\HimalayanTruckSim\Content\GranularToolkit'
```
```bash
python Tools/kumaon/ue_run.py ../scratch/structure/ar_rescan_count.py 300   # after writing /Game/GranularToolkit into scratch/structure/ar_count_args.txt
```

The editor's registry keeps listing a folder that was moved out on disk until that path is rescanned
(`AssetRegistry.scan_paths_synchronous(['/Game/<Pack>'], True)`, done for every moved folder). The packs are not in git (`.gitignore`), so the
quarantine and these moves do not show up in `git status`.

## What was changed and how it was checked

1. Inventory, read only: `scratch/structure/size_scan.py`, `ar_refs.py` (registry referencers and dependencies of every pack,
   `ar_refs.json`), `bin_grep.py` / `bin_grep2.py` / `ref_paths.py` (byte search), `grep_refs.py` and ripgrep over `Tools`, `Data`, `Config`,
   `Plugins`, `Source`, `Tests`, `scratch`, `Docs`.
2. Quarantine: `scratch/structure/quarantine_move.py` (rename on the same drive, instant, fails safe when a file is open; takes a pack or a
   sub-folder), then the registry rescan. After it: 0 assets listed under the moved folders, our missing references unchanged (10), the editor
   log shows no new warning, Kumaon still the edited world.
3. Regroup: `scratch/structure/regroup_pack.py` (needs 0 unsaved packages, runs `EditorAssetLibrary.rename_directory`, which
   loads every asset of the pack and its referencers, repoints and re-saves them, and removes the redirectors it created, so
   there is no separate fix-up step; the call blocks the editor). `Desktop_Trees_60`: 18 packages, 12 referencers, 8 s.
   `PN_interactiveSpruceForest`: 363 packages, 11 referencers, 97 s. `Iceland_Environment`: 78 packages, 5 referencers, 567 s (loading its
   mountain meshes of up to 8 million triangles rebuilds their LODs and distance fields: 187 s of mesh reduction alone). `STF`: 434 packages,
   25 referencers, 93 s. After each: 0 packages left at the old path, the byte scan found no old-path text in our assets and the new path in exactly
   the old referencers, missing references 10, 0 unsaved packages; `scratch/structure/update_paths.py` rewrote the paths in the scripts in the same step.
   `scratch/structure/regroup_window.sh` strings the steps together (checks, quarantine, rescan, regroup, paths, verify, viewport); the 15:28 run
   was done by hand in the same order.
4. The editor leaves superseded originals for some assets (Blueprint and skeletal example assets of PN, a demo level's build data). Their
   loaded copies held file handles and were dirty, so `move_leftovers.py` could not move them until `set_dirty_flag(False)` and an
   unload (`clean_old_inmemory.py`); the loaded ghosts (10 packages) have no file and no unsaved state and disappear at the next editor
   start. Loading the pack's example Blueprint `ThirdPersonCharacter` during the PN move logs about ten compile errors (the old UE4 template
   input actions do not exist here): they belong to that pack example, not to the game. Iceland and STF left nothing behind.
   Re-saved by the regroups and **not committed**, because they carry other sessions' uncommitted work or were never committed: the tracked
   `PCG/PCG_HTS_Forest.uasset`, `Materials/Landscape/M_HTS_LandscapeAuto.uasset`, `Roads/Materials/M_HTS_Road.uasset`, and the untracked
   `Vegetation/` (`BL_*`, `CO_Spruce_*`, `MI_HTS_spruce_*`, `M_HTS_BroadleafLeaf`, grass types, rocks), `Roads/Furniture/M_HTS_Furn_*`,
   `Roads/Materials/M_HTS_Structure`: commit them with that work, together, so the repo never holds old pack paths next to the new folders.
   The landscape and road master materials were re-saved, so their shaders recompile once in the editor.
5. Empty homes: `scratch/structure/make_homes.py` (`EditorAssetLibrary.make_directory`).
6. Viewport: `scratch/viewport_refresh.sh` at the end of each window (camera and loaded region as the producer keeps them); 0 unsaved
   packages, main map loaded.

Scripts changed (paths `/Game/<Pack>/` -> `/Game/ThirdParty/<Pack>/` for the four moved packs, `ROAD_MAT` for StylizedBridge):
`Tools/kumaon/ue_build_level.py`, `ue_build_pcg_forest.py`, `ue_build_tree_materials.py`, `ue_forest_meshes.py`, `ue_tree_lods.py`,
`ue_grass_types.py`, `ue_landscape_material.py`, `ue_rock_meshes.py`, `ue_structure_material.py`; `Tools/roads/ue_furn_material.py`,
`ue_road_material.py`; the snapshot copies in `scratch/dev/Tools` and `scratch/osm_cpp/chain_tools/Tools`; the probes directly in `scratch`.
A search over `Tools`, `Data`, `Config`, `Plugins`, `Source`, `Tests` finds no `/Game/<moved pack>/` text any more. Not changed: plugin sources,
road data, `Config`, `Data`. `TRAFFIC_SYSTEM.md` still names `CitySampleVehicles` and `VehicleVarietyPack` (another session has uncommitted
edits in that file): they are in the quarantine now.

## Left for later

- `AsphaltMat` and `TileableForestRoad` can move into `ThirdParty` once `HtsCellImport.cpp` takes the two road material paths from data (a C++
  change in the plugin: not made here); then `update_paths.py run AsphaltMat TileableForestRoad` and `regroup_pack.py` do the rest.
- `HtsDev`, `HtsDevAcc`, `HtsDevBridges`, `HtsDevConn`, `HtsDevGraph`, `HtsDevOsm`, `HtsDevReg`, `HtsDevSl`, `staging`, `Share`, `assets`,
  `ForKaram_Assets` (+ `.7z`), `HimalayanTruckSim.7z`, `scratch` were not touched.
- Decide whether the quarantine can be deleted (19.0 GB of packs and demo levels, 2.3 GB of dev runs) once the traffic and audio work no
  longer needs `CitySampleVehicles`, `VehicleVarietyPack` and `GranularToolkit`.
