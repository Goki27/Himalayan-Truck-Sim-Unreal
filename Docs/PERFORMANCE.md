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
Result table: TBD.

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
- Unverified: the 13 of 16 GB VRAM reading, that traffic is not the bottleneck (producer's Play showed ~10 fps with 5 tier-A actors), that the hidden RT scene is a real cost.

## How to profile
- Lock: `bash scratch/editor_lock.sh status`; acquire as `render`, release yourself; never touch the editor while the producer plays.
- Baseline: `bash claude_temp/perf/run_baseline.sh baseline` (all six runs; or name runs, e.g. `hairpin_noon`). Generator: the `base_*.json` files in `claude_temp/perf`. Summarise: `bash claude_temp/perf/csv_summary.sh Saved/Profiling/CSV/*.csv`.
- Console: `stat unit`, `stat gpu`, `ProfileGPU`, `DumpTicks`, `stat rhi`, `memreport -full`, `stat texturegroup` (documented UE commands only).
