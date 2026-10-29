# Road re-bake rb13 of the main level Kumaon (29 Oct 2026): what was done, the numbers, the verdict

Verdict: **KEEP**. The level holds the rb13 road data since 10:45 IST. Rollback (editor CLOSED): `bash claude_temp/backup_roads_20261029/restore.sh`.
Brings into the level: hairpin aprons 29e95590f, taut-string grades 74b147f75 (A3), switchbacks 50bdcdcdf + 63a93bb4b (A4 / A9: SH 10 above Haldwani).
Evidence folder (outside git): `claude_temp/rebake_rb13/` (SNAPSHOT.md, hash lists, run1/, sh10b/, nan_*.txt, validate_heavy.out, pad_flat.out).
Not done here, by order: the post-re-bake performance regression (EXECUTION_ORDER section 7) and the level Content commit (open producer decision OPD-15).

## 1. Source snapshot and build
- HEAD 238e1957c; dirty outside Content: `HtsImportAssetsCommand.cpp` (sockets from a file, already in the 28 Oct 22:10 binary), Data/Regions/uttarakhand/villages_instances.json (replaced by the re-bake), docs.
- SHA-256 of Source, Plugins/*/Source, Config, the .uproject (623 files) and of the staged data (rb13 graph, net, cells manifest, brb13 ground, grb13 instances, furniture manifest; 2,706 cells): `claude_temp/rebake_rb13/sha256_*.txt`.
- Main editor rebuilt 10:09-10:10 (`scratch/rebuild_main.sh`, 69 actions, exit 0): only HtsWorldGen changed (the switchback sources of 63a93bb4b); the game DLL is byte-identical to the baseline build (d6088f9e...). DLL hashes in SNAPSHOT.md.

## 2. Re-bake run (`claude_temp/scripts/rebake_level.sh rb13 brb13 grb13`, lock `rebake`, 10:11-11:01)
- backup 2.5 GB `claude_temp/backup_roads_20261029` + restore.sh (actors, external objects, map, Roads/Cells, FurnCells, WallCells, Signs, graph, village + sign instances).
- level refresh 10:29-10:45, 0 failed steps: 2,705 road cell meshes (178 s), landscape from brb13 (213 s), 1,353 furniture cells, water (957 old bodies replaced), villages, 1,351 wall cells (13 stale removed), forest, rocks, signs, gantries, landmarks, save. The camera step fails as on every refresh since 24 Oct (harmless).
- graph: `Data/Generated/uttarakhand/road_graph.json` = rb13 (the rb2 graph is in the backup's Data/).

## 3. Validation (numbers)
| check | before (rb2 level) | after (rb13 level) | source |
|---|---|---|---|
| SH 10 steepest sustained grade (30 m) at game 1306/3734 | 25.1 % (road-look, rb2 network) | **15.1 %** (bar 16 %) | GradeReport, validate_rebake.sh --heavy |
| SH 10 zigzag: points on the new legs / tightest radius / clearance to other roads | - | 57 / 13.9 m (>= 13.5) / 63.8 m (>= 6 m) | validate_rebake.sh |
| SH 10 drive through the switchback (1294,3781 -> 1316,3616, 200 s Play) | - | 296 of 304 m in 57 s, **0 anomaly lines**; HUD grade 14-17 %, 19-20 % sampled in the hairpin | claude_temp/rebake_rb13/sh10b |
| road surface at the 10.webp spot (1305.7, 3733.6) | terrain 0.3 m over the road (A9) | road 0.3-0.5 m over the ground on every probed point | GroundProbe |
| N47 hairpins the truck cannot turn / N48 jolts on numbered roads | (tests added after rb2) | 1,648 / 145 | rb13 quality.tests.md |
| N46 m of NH/SH over 14 % / N43 tight bends / N44 landmark terraces on roads | 16,132 / 116 / 146 | 16,099 / 114 / **0** | rb2 vs rb13 quality.tests.md |
| worse, accepted by road-look: G03 buried/floating spots / M04 overlaps | 66 / 2,804 | 80 / 2,861 | same |
| unchanged: N40 data roads kept (m missing) / N12 / N19 / N23 / N41 | 1,482 / 729 / 98.47 / 370 / 67 | same | same |
| self-test bench (main project binaries = HEAD) | 251 scen., 47,441 checks, 0 failed (full_bench14, 00:01) | **251 / 47,441 / 0 failed** | claude_temp/logs/validate_bench_rb13_main.txt |
| hero legs (3 x 175 s recorded Play): anomaly lines | 15 (haldwani 5, nainital_kainchi 8, bhowali_almora 2) | **10** (4, 4, 2) | rebake_level.sh report, warm run |
| hero legs: jolt samples | 7 (2, 3, 2) | **2** (0, 1, 1) | same |
| hero legs: metres covered in 175 s | 962 / 856 / 1,116 | 954 / 830 / 1,016 | same |
| lane probes 1, 4, 5 (Haldwani SH 41, Nainital straight + apex) | pictures | same road, paint dashes under the truck's middle | night_shots/rebake_*_lane_probe_* |
| toll plaza pads (18 discs) on the brb13 ground | - | flat: 0 discs over 0.05 m | pad_flat_check.sh |
| NaN bounds: SM_RoadCell_10_45 loaded in the editor | "found NaN in Bounds" + NIL-matrix error | **finite** (no warning) | editor log, CaptureAssetImage load |
| NaN bounds: the 55 cook-listed packages loaded in the editor | 51 reproduce | 1 (Cells/SM_RoadCell_35_40) | nan_load.sh |
| NaN bounds: every Cells/FurnCells/WallCells mesh loaded in a fresh editor | (cook 3: 55 packages: 35 Cells, 15 FurnCells, 5 WallCells) | **77 packages** (36 Cells, 22 FurnCells, 19 WallCells) of 5,540 loaded; only 1 (Cells 35_40) was in the old list; all 77 freshly imported | nan_sweep.sh, nan_sweep_after_full.txt |

Cold-editor note: the first after-run (10:45, right after the refresh) covered only 672 / 568 / 692 m: the editor was still building the new landscape's textures in Play (`Building texture` lines, none in the before window), the vehicle lost physics time (path 602 m with the same sampled speeds). After an editor restart the warm run above is normal. Raw: `claude_temp/rebake_rb13/run1/`.
The 17 bench failures of `validate_rebake.sh --heavy` came from `HtsDevLook`, another session's private copy rebuilt at 11:22-11:29 with a new red scenario (`roadgraph_mitered_joint`, kinked joins work); the HEAD build passes.

## 4. Still open (found or confirmed here)
- NaN bounds (S3) NOT fixed by the re-bake: 77 packages after (editor sweep) against 55 before (cook; different method), and 76 of the 77 are cells that were clean before: the defect moves from import to import while the generator output is finite, so it is in the Unreal import path (`HtsCellImport.cpp` builds with `BuildFromMeshDescriptions`, fast build; the editor rebuilds the render data on the first load and logs the NaN then). Leads for road-look: an empty or non-finite position set gives an infinite extent, which `ContainsNaN` reports as NaN; compare the mesh description of 35_40 (NaN twice) with a clean neighbour. Render-cost impact is still a hypothesis. Count method: `bash claude_temp/rebake_rb13/nan_sweep.sh <tag> Cells FurnCells WallCells` right after an editor start (~50 min, read-only).
- 131 old road cell assets in `Content/HimalayanTruckSim/Roads/Cells` were not touched by ImportCells (2,836 files, 2,705 imported): no actor uses them, the cook still packs them. Deleting them is a Content change for the main chat (not done).
- Junction pad edge at (1290, 3809), bottom of the SH 10 switchback: N45 'wheel off pad' in rb2 AND rb13 (pre-existing, A5 class); a route that U-turns on that pad drops the truck's rear wheels off the edge.
- At the SH 10 hairpin apex the chase camera passes through a tree (camera / foliage, not the road).
- Post-re-bake performance regression (section 7 of the execution order): not run, by order.
