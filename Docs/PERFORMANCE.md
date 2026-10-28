# Performance (structure A-E as MASTER_DIRECTIVE_2026-10-28.md section 12; never invented numbers)

Owner: render-perf side session. Governing rule: `Docs/MASTER_DIRECTIVE_2026-10-28.md` (do not make the game look worse to make it faster; baseline first; one change at a time; A/B frames; revert if visibly worse). Every number below is measured and dated, or marked TBD / HYPOTHESIS.

## A. Goals
- Visual target: RDR2 / GTA V level of detail and lighting with Lumen GI + reflections, hardware ray tracing (project setting), virtual shadow maps, Nanite, MegaLights unchanged as features.
- Hardware (verified from the machine, 2026-10-28): Intel Core Ultra 9 285HX (24 cores), NVIDIA RTX PRO 4000 Blackwell Laptop GPU (16303 MiB total per nvidia-smi), 128 GB RAM, Windows 11. Engine UE 5.8.3 (installed build D:\UE\UE_5.8).
- Resolution 1080p, 60 fps = 16.67 ms with headroom; target for Play in the editor: >= 60 fps highway, >= 45 hairpin; packaged Development build for the final numbers.
- Budgets (TBD until the baseline is measured; set after measuring, CPU and GPU independently, not added): game thread, render thread, RHI thread, GPU per pass, VRAM, system RAM.

## B. Baseline (no setting changed)
Status 2026-10-28 19:45: NOT MEASURED YET. The producer holds the editor lock while playing; the benchmark is ready and runs when the lock is free (`claude_temp/perf/run_baseline.sh baseline`).
Observations from the producer's own Play (not a benchmark, different settings state): ~104-200 frames per 10 s in the log (10-20 fps), traffic 1.5-4.5 ms of the game thread, nvidia-smi 13204 of 16303 MiB used while at the hairpin (a one-off reading, to be verified, not to be confused with the texture streaming pool), GPU 3D utilisation 40-84 %, editor process 18.9 GB RAM, played as Standalone from the editor (second process, the editor viewport also renders).

### Benchmark design (repeatable)
Same build, resolution, settings, weather, time, traffic seed and vehicle for every run; 100 s per run, fixed route speed; two recorded routes x three lightings = six runs, each in PIE-in-viewport, then Standalone, then a packaged Development build.
| Route (drive-args) | Covers | Lightings (weather_preset, hour) |
|---|---|---|
| `perf/base_highway_*` (Haldwani leg, 531 route points, 12 m/s) | dense town start, open highway, traffic road, streaming along the route | ClearNoon 12 h, GoldenHour 18 h, NightHeadlights 22 h |
| `perf/base_hairpin_*` (hairpin 7 climb, 513 points, 5.5 m/s) | forest / foliage, mountain terrain, hairpin streaming, truck close-up in chase view | same three |
Per run: `CsvProfile Start/Stop` over t = 12..72 s (FrameTime, GameThread, RenderThread, GPU per frame, summarised by `csv_summary.sh`: average fps, 1 % low, worst frame; the p95 / p99 / 0.1 % / hitch count come from the same CSV), then `ProfileGPU` (per-pass GPU table in the log), `stat gpu`, `DumpTicks` (every enabled tick function), `memreport -full` (RHI and texture memory), `stat rhi`; nvidia-smi once a second to `<tag>_<run>.smi.csv` (dedicated VRAM used / total over time). Screenshots at fixed route times come from the drive-args `shots` list (the same camera, the same route time, for the A/B frames). Unreal Insights / RenderDoc for the top item after the first table.
Evidence folder (raw CSVs, nvidia-smi, logs, memreports, screenshots): `D:\HimalayanTruckSim_UE\claude_temp\perf\baseline_2026-10-28\` (one sub-folder per pass; `analyze2.py` prints the tables).

### Pass 1: PIE in viewport, 2026-10-28 19:18-19:36 (UNSAMPLED: no CPU/thermal sampler ran; other sessions' compile jobs were seen right after, contamination neither proven nor excluded; to be re-run with samplers on a quiet machine)
Config: HEAD efc97fef5, revert f888dea6d verified, live cvars read before the first run (`baseline_prelim_contaminated/live_cvars_before_PIE.txt`): Epic (sg.* = 3), VSM on, r.RayTracing 1, MegaLights allowed + hardware RT, Lumen software RT, TSR with history 200 %, r.ScreenPercentage default, pool 3500 MB, vsync off, no frame cap (CSV: target 120). CSV system resolution 3825x2180 (the desktop); the PIE viewport size is not recorded (shots are 1920x1080). Build Development, device profile WindowsEditor. No setting changed.
| Run | frames | s | avg fps | median ms | p95 ms | p99 ms | 1 % low fps (p99 / worst-1 % mean) | 0.1 % low fps | worst 3 ms | hitches (n / total ms) | game ms | render ms | RHI ms | GPU ms |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| hairpin_noon | 1542 | 107.1 | 14.4 | 47.3 | 125.1 | 528.4 | 1.9 / 1.8 | 1.7 | 603, 580, 576 | 74 / 35550 | 69.4 | 28.2 | 12.2 | 13.3 |
| hairpin_dusk | 1352 | 106.6 | 12.7 | 49.3 | 329.9 | 565.6 | 1.8 / 1.4 | 0.8 | 1304, 926, 853 | 103 / 40540 | 78.7 | 27.1 | 11.2 | 14.3 |
| hairpin_night | 1901 | 101.8 | 18.7 | 39.2 | 79.6 | 414.0 | 2.4 / 2.0 | 1.6 | 625, 613, 599 | 74 / 27406 | 53.5 | 23.1 | 10.6 | 11.4 |
| highway_noon | 1648 | 102.3 | 16.1 | 44.9 | 89.5 | 452.4 | 2.2 / 2.0 | 1.7 | 594, 556, 552 | 69 / 28230 | 61.8 | 28.7 | 12.3 | 12.2 |
| highway_dusk | 2069 | 102.2 | 20.2 | 36.1 | 73.5 | 398.8 | 2.5 / 2.0 | 1.4 | 817, 647, 585 | 72 / 26533 | 48.7 | 28.0 | 11.5 | 12.7 |
| highway_night | 2035 | 99.9 | 20.4 | 39.2 | 56.6 | 348.2 | 2.9 / 2.7 | 2.3 | 448, 407, 403 | 68 / 22573 | 49.1 | 23.8 | 11.0 | 10.7 |
Method: avg fps = frames / sum(FrameTime); percentiles on sorted frame times; 1 % low = 1000/p99 and 1000/mean(worst 1 %); hitch = frame > 3x median and > 50 ms. Per-thread ms are CsvProfiler means (CPU and GPU measured independently, never added).
- GPU passes, mean ms (CsvProfiler GPU stats, highway noon / hairpin noon): ShadowDepths 1.7 / 2.1, TemporalSuperResolution 1.8 / 1.8, Basepass 1.2 / 1.5, ShadowProjection 0.5 / 0.7, SlateUI 0.7 / 0.5, Prepass 0.4 / 0.5, NaniteVisBuffer 0.5 / 0.4, LumenSceneUpdate 0.4 / 0.4, LumenReflections 0.4 / 0.4, MegaLights 0.4 (noon) to 1.3 (night), PostProcessing 0.35. GPU total 10.7-14.3 ms: the GPU is not the bottleneck in PIE.
- Game thread exclusive, mean ms (hairpin noon): DeferredTickTime 20.8, UI 10.9, Landscape 5.8, Tickables 5.7, EventWait/EndPhysics 4.9, RenderAssetStreaming 2.9, EndOfFrameUpdates 2.6, QueueTicks 2.5 (max 3825), PlayerControllerTick 1.5 (max 2180), TickActors 1.0. Render thread: RenderOther 8.5, RDG 2.5 + 2.5, RenderShadows 1.6. Traffic (own log): 3.7 ms game thread.
- Hitches: a 300-600 ms frame about every 1.5 s in every run (highway noon: 1.3, 2.9, 4.4, 5.9, 7.4, 9.1 s ...). On those frames the game thread is ~400 ms, the render thread idles (RenderThreadIdle 367 vs 19 ms), no named game-thread stat grows, Scheduler/Oversubscription rises (130 vs 72), 2 of 69 coincide with a CSV GC event, 0 with shader or streaming log lines: cause UNKNOWN (candidates: CPU contention from other processes, a blocking wait outside the stat scopes). Unreal Insights trace needed on the quiet re-run.
- Memory, kept separate: (a) the game process's dedicated VRAM (CsvProfiler GPUMem/LocalUsedMB) 7.9-9.1 GB mean, peak 9.18 GB, of a 14.6-14.8 GB local budget; (b) the whole GPU (nvidia-smi memory.used, all processes) 10.5 GB before the first run (idle editor + desktop), 11.4-12.7 GB during play, of 16.3 GB: the earlier "13 of 16 GB" reading is of this kind and is NOT the game's own use; (c) shared GPU memory of the process ~0.85 GB; (d) Unreal's texture streaming pool 1.15-1.32 GB used of the 3.5 GB pool (not over budget); (e) render-target pool peak 3.9 GB, RT geometry resident 170-190 MB; (f) process RAM 4.1-5.0 GB physical. Trends within 100 s: GPU local -13 MB/min, process RAM +42 MB/min (hairpin noon); long-session trend from the 10-min soak pending.
- Draw calls 2.1-3.1 k mean (max 6.9 k), primitives 2.6-4.2 M, GPU-scene instances 460-915 k.

## C. Bottlenecks (system, evidence, measured cost, root cause, priority, proposed fix)
Empty until B exists. Candidates from reading code and engine source (UNVERIFIED, each needs the measurement that proves or kills it):
| Candidate | Evidence so far | To measure |
|---|---|---|
| Ray-tracing scene participation (MegaLights uses hardware RT shadow rays; engine source 5.8 `MegaLightsRayTracing.cpp`: `r.MegaLights.HardwareRayTracing` default 1; the project also sets a 1200 MB RT geometry pool) | project settings, source read | RT scene build ms (render thread / GPU pass `RayTracingScene`), RT geometry memory in `memreport` |
| TSR history resolution at Epic scalability (`r.TSR.History.ScreenPercentage=200` in the engine's BaseScalability level 3) | BaseScalability.ini read | TSR pass ms at 200 vs 100 (same look expected), A/B frames |
| Whole-world actor iterators per update: `HtsTrafficSmoke.cpp:147`, `HtsVehicleAudio.cpp:636-637` (10 Hz) | code read | `DumpTicks`, game thread table, Insights |
| Camera ground line traces + sphere sweeps each new frame in `HtsTruckPawn.cpp` (about lines 913-966) | code read | game thread table |
| Editor Play overhead (second editor viewport, Standalone = second process) | window title 'Standalone Game' from the producer | same route PIE-in-viewport vs Standalone vs packaged |
| Shadow casters / VSM invalidation by moving traffic and foliage wind | not looked at | `stat gpu` VSM passes, `r.Shadow.Virtual.Visualize` |

## D. Optimization log
| Date | Files / assets | What | Why | Before | After | Gain | Visual comparison | Test | Rollback |
|---|---|---|---|---|---|---|---|---|---|
| 2026-10-28 | `Config/DefaultScalability.ini`, `Config/DefaultEngine.ini` (commit 4f013d8ab) | Level 3 = engine High, virtual shadow maps / MegaLights / ray tracing off | first guess before any baseline | not measured | not measured | none claimed | none | none | REVERTED in f888dea6d: the directive forbids disabling these features and requires a baseline first; project back to its committed look (`r.Shadow.Virtual.Enable=1`) |

## E. Remaining work, failed attempts, unverified assumptions
- Baseline (section B) is the next step and blocks everything else; needs the editor lock (the head calls me).
- A packaged Development build for the same route: first attempt stopped (UAT builds the editor target too and the open editor's Live Coding blocks it; `-skipbuildeditor` got the game target compiled). Restart at low priority as part of the baseline (`claude_temp/perf/pkg.bat`).
- Research notes (source, engine version 5.8, problem, expected benefit, risk, test) are added to section C per technique before it is applied: Epic docs to read first: Performance and Profiling, Unreal Insights, Nanite, Virtual Shadow Maps, Lumen technical details and performance guide, World Partition / HLOD, Texture Streaming, ISM/HISM culling, Hardware Ray Tracing performance guidance; then Unreal Fest / GDC talks and NVIDIA / AMD / Intel pages. None adopted yet.
- Packaging finding (2026-10-28, not fixed: a config change is not allowed before the baseline): the game reads loose files from `Data/` at runtime (`Data/Vehicles/catalogue.json`, `Data/Regions`, `Data/Map/minimap_roads.bin`, `Data/Furniture`, `Data/Audio`, `Data/Ui/*.json`, `Data/Generated/*.json`) and `DefaultGame.ini` stages none of them (no `DirectoriesToAlwaysStageAsNonUFS`): a packaged build has no vehicles, UI strings or road data until those folders are copied next to it (the baseline runner copies the ~150 MB runtime set as a documented deviation; `Data/Generated` holds 9.5 GB of build inputs that must not ship).
- Like-for-like deviations of the baseline: PIE renders in the editor viewport (size not recorded), Standalone and packaged run 1920x1080 windowed; the packaged build compiles the working tree (other sessions' uncommitted C++) while the editor binaries are older; the 10-min soak drives Haldwani->Almora (4.8 km of highway and hill road at 8 m/s) because no continuous 10-min highway route exists.
- Unverified: the 13 of 16 GB VRAM reading (now explained by pass 1: whole-GPU use incl. the idle editor; the game's own dedicated use is 8-9 GB), that traffic is not the bottleneck (producer's Play showed ~10 fps with 5 tier-A actors), that the hidden RT scene is a real cost.

## F. Packaging and build (baseline support only; no rendering or gameplay change)
### Runtime data staging (commits 43540e2eb, then 1d3aaed33 after the classification)
Classification of every folder the game reads at runtime, from the C++ loaders (2026-10-28). None holds .uasset / .umap / Blueprints, so nothing needs cooking; every file is an external file.
| Folder | Files | Loader (code) | Mechanism | Staging |
|---|---|---|---|---|
| Data/Vehicles | 4 json (catalogue, traffic_wheel_rigs, cab_side, cab_gauges) | `Plugins/HtsTraffic/.../HtsVehicleCatalogue.cpp`, `Vehicle/HtsTruckPawn.cpp`, `Vehicle/HtsVehicleAudio.cpp` | `FFileHelper::LoadFileToString` (IFileManager) | non-UFS loose copy |
| Data/Regions | 62 json; runtime reads `uttarakhand/infra_manifest.json` | `Toll/HtsTollSubsystem.cpp` | FFileHelper | non-UFS |
| Data/Toll | 2 json (plazas, fees) | `Toll/HtsTollSubsystem.cpp` | FFileHelper | non-UFS (missing in the first commit, added in 1d3aaed33) |
| Data/Map | 1 bin (minimap_roads) | `Vehicle/HtsDriveHud.cpp` | `FFileHelper::LoadFileToArray` | non-UFS |
| Data/Audio | 1 json + 14 wav | `Vehicle/HtsVehicleAudio.cpp` -> pure C++ `HtsAud::LoadGrainSet` / `LoadUnityRecordings` (std::ifstream in `Vehicle/Core/HtsAudWav.h`) | plain OS file I/O: must be loose | non-UFS |
| Data/Ui | 4 json, 4 txt, 1 bin | `UI/HtsUiSubsystem.cpp` (`UiSubReadProjectFile` = FFileHelper), `UI/HtsWorldMapAtlas.cpp` (FFileHelper) | FFileHelper | non-UFS |
| Data/Furniture | 588 fbx, 18 png, 7 json, 4 tsv | only `HtsWorldGenEditor/HtsInfraTests.cpp` (editor) | build input | NOT staged (was in the first commit, removed in 1d3aaed33) |
| Data/Generated | 9.5 GB build inputs; runtime reads only `ue_drive_args.json` / `traffic_test_args.json` (test hooks, `#if !UE_BUILD_SHIPPING`) | pawn, game mode, UI, audio, weather, traffic | FFileHelper | NOT staged; the benchmark runner writes the one args file next to the package |
Note on the mechanism: `FFileHelper` goes through `IFileManager`; in a packaged game the pak platform file serves pak (UFS) content and falls through to the physical file for paths outside the paks, so loose non-UFS files are reachable by both the FFileHelper readers and the OS-level audio core. This is the reason one mechanism (non-UFS) is used for all of them; the packaged smoke test (below) is the proof: every loader must log success and no "cannot be read / failed to load / file not found" line may appear.
### Cooks
- Cook 1 (19:58-21:31, `baseline_2026-10-28/manifests/cook1_failed_pkg.log`): 12046 of 12048 packages cooked, FAILED on 2 errors: the engine plugin MovieRenderPipeline's `UI_MovieGraphImagePreview` and `UI_MovieGraph_PreviewWindowBannerMessage` import `MovieRenderPipelineCore.MovieGraphImagePreviewData`, a module absent from the Game target. The plugin is `TargetAllowList: Editor` in the .uproject; the cooker still visits its content. Harmless for the runtime (editor UI widgets of a capture tool). Follow-up for the shipping pipeline, NOT done now: keep `/MovieRenderPipeline` content out of the Game cook (`DirectoriesToNeverCook`).
- Cook 2 (started 21:33) runs with UAT's `-IgnoreCookErrors`; acceptance rule: its error list must equal exactly those two packages; any error or warning on a HimalayanTruckSim asset or Data file = not clean (checked after it ends, result recorded here).
- The project targets D3D12 SM6 and D3D11 SM5, so every shader is cooked twice (time only; noted, not changed).
- Re-staging after cook 2: the staging commits postdate the cook; non-UFS data needs no recook, only a re-stage / re-archive (to be verified: the staged folder must contain the six folders and not Data/Furniture).
### Packaged exe acceptance (pending)
Smoke test before any packaged capture: starts, loads Kumaon, vehicles spawn, UI works, toll and road data load, no missing-file errors in its log (grep `Failed to load|file not found|Cannot open|cannot be read|missing`), a short scripted drive works; `Tools/ship/ship_audit.sh` on the staged folder (no absolute paths, no internal tools). Result: TBD.
### Build consistency (pending)
Per mode: binary path, size, mtime, sha256; target, configuration, build time; source manifest (`baseline_2026-10-28/manifests/`); cl/dotnet/UBT absence logged before each capture. PIE and Standalone-from-the-editor run the editor DLLs; the packaged exe runs the Game target.

## How to profile
- Lock: `bash scratch/editor_lock.sh status`; acquire as `render`, release yourself; never touch the editor while the producer plays.
- Baseline: `bash claude_temp/perf/run_baseline.sh baseline` (all six runs; or name runs, e.g. `hairpin_noon`). Generator: the `base_*.json` files in `claude_temp/perf`. Summarise: `bash claude_temp/perf/csv_summary.sh Saved/Profiling/CSV/*.csv`.
- Console: `stat unit`, `stat gpu`, `ProfileGPU`, `DumpTicks`, `stat rhi`, `memreport -full`, `stat texturegroup` (documented UE commands only).
