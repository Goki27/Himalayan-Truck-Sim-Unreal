# Performance: plan, budgets, numbers, how to profile

Owner: render-perf side session (started 2026-10-28). Producer direction 2026-10-28: realistic quality like RDR / GTA / ETS2 with no visible compromise, and optimisation at that level; fix and optimise what exists, create nothing new. Target: 60 fps at 1080p on the dev laptop (Core Ultra 9 285HX, RTX PRO 4000 Blackwell Laptop 16 GB) in a packaged run, >= 60 fps in editor Play on the Haldwani highway, >= 45 on the hairpin, 1 % low within 25 % of the average.

**Rule: every row below is a measurement or marked HYPOTHESIS. A look change needs an A/B frame pair (same camera, full size) and is put back when it is visibly worse; the ms are then bought elsewhere (content side).**

## Starting point (2026-10-28, before any change)
Editor Play / Standalone from the editor, Epic level 3 everywhere, ~10-20 fps (log: 104-200 frames per 10 s), traffic 1.5-4.5 ms of it (not the cause), GPU 3D 40-84 %, VRAM 13.2 of 16.3 GB, editor 18.9 GB RAM. Project settings: Lumen GI + reflections (software), virtual shadow maps, MegaLights (needs hardware RT, so the RT scene exists), r.RayTracing on, Substrate, TSR with history at 200 % (Epic), pool 3500 MB. Unity reference game (URP forward, 2 pixel lights, 40 m shadow distance, no realtime GI, lodBias 2) ran without lag.

## Frame budget at 60 fps (16.6 ms), target split
| System | Budget ms | Measured before | Measured after | Notes |
|---|---|---|---|---|
| Game thread total | 8.0 | TBD | | traffic <= 2.0 (own budget), truck sim + wheel traces <= 1.5, UI <= 0.5, audio <= 0.5, weather/sky <= 0.3, other actors <= 3 |
| Render thread | 8.0 | TBD | | draw-call prep, culling, RT scene (should be 0 without HW RT) |
| GPU total | 14.0 | TBD | | |
| - Nanite + base pass | 3.5 | TBD | | |
| - Shadows (VSM or CSM) | 2.5 | TBD | | |
| - Lumen GI + reflections | 3.0 | TBD | | |
| - MegaLights | 0.0-1.0 | TBD | | headlights only |
| - TSR / upscale | 1.5 | TBD | | history 100 %, input 67-75 % |
| - Translucency, fog, clouds, sky | 1.5 | TBD | | |
| - Post (bloom, tonemap, DOF) | 1.0 | TBD | | |
| - UI + mirrors | 0.5 | TBD | | mirrors at 160x96 / 10 Hz |
| VRAM | <= 11 GB of 16 | 13.2 | | leaves room for the window manager and other apps |

## Plan, in this order
1. **Measure** (GPU pass table with `ProfileGPU`, CPU tick table with `DumpTicks` + `stat game`, VRAM with `memreport -full` and nvidia-smi, 1 % lows with the CSV profiler). One run per route (hairpin, highway), editor PIE vs Standalone vs packaged.
2. **Waste first** (no look change): hidden hardware-RT scene built for MegaLights (also the 1200 MB RT geometry pool), TSR history at 200 % (4x pixels), editor-only overhead during Play, unculled / always-visible draws, shadow casting from everything, over-detailed distant meshes, Niagara / mirror / translucency overdraw, texture pool vs VRAM.
3. **Content side** (the way RDR / GTA do it): HLOD / merged proxies for far villages and forest, impostor trees at distance, distance and cell culling for instanced road and furniture, Nanite only where it wins, LOD bias per class, virtual texture check, World Partition streaming distances.
4. **CPU**: tick audit of every actor and component, traffic actors, wheel traces, UI, audio; allocation-free hot paths (candidates from code reading: whole-world actor iterators in `HtsTrafficSmoke.cpp` and `HtsVehicleAudio.cpp`, camera traces and sweeps in `HtsTruckPawn.cpp`).
5. **Frame pacing**: hitches, streaming stalls, shader / PSO compile stalls; report worst frame and 1 % low, not only the average.
6. **Presets** in Settings > Graphics (the UI maps `sg.*` levels and `r.ScreenPercentage`); default = the preset that holds 60 fps here.

### Expected savings (HYPOTHESES until measured)
- Step 1 MEASURE: 0 ms, but names the top three costs.
- Step 2 WASTE: hidden RT scene + MegaLights-on-RT 2-4 ms GPU and ~1.5-2.5 GB VRAM; TSR history 200 -> 100 % 1-2 ms GPU; editor overhead outside PIE viewport 1-3 ms. Together about 5-8 ms with no look change expected (to be proven with A/B frames).
- Step 3 CONTENT: HLOD and impostors 1-3 ms render thread + GPU on forest / village views; road and furniture culling 0.5-1.5 ms render thread.

## Config changes made
- 4f013d8ab `Config/DefaultScalability.ini`: level 3 = engine High values + cascaded shadow maps, `r.RayTracing.Enable 0`, `r.MegaLights.Allowed 0`, TSR history 100 %; level 4 (Cine) keeps virtual shadow maps, MegaLights, ray tracing. Project `r.Shadow.Virtual.Enable=1` removed (a project setting beats scalability). **Visual cut, not yet A/B-proven: to be re-checked; any part that is visibly worse goes back, see the A/B table below.**

## A/B frames (same camera, full size)
| Scene | Before (Epic) | After | Verdict |
|---|---|---|---|
| Day highway | TBD | TBD | |
| Hairpin | TBD | TBD | |
| Night, headlights | TBD | TBD | |
| Cockpit / interior | TBD | TBD | |
| Rain | TBD | TBD | |

## How to profile
- Lock first: `bash scratch/editor_lock.sh status`; acquire as `render`, release yourself; never touch the editor while the producer plays.
- One recorded Play: `claude_temp/perf/run_perf.sh <tag>` (acquires the lock, runs `perf_hairpin.json` and `perf_highway.json`: a ladder of cumulative cuts, each window with `ProfileGPU` and `CsvProfile Frames=250`; the base window also runs `DumpTicks`, `memreport -full`, `stat gpu`). Drive-args `"wx": [[t, "console command"]]`.
- CSV to one line: `bash claude_temp/perf/csv_summary.sh Saved/Profiling/CSV/*.csv` (frames, average fps, 1 % low fps, worst frame, mean game / render / GPU ms).
- Scalability file generator: `claude_temp/perf/gen_scal.py`.
- Console: `stat unit`, `stat gpu`, `ProfileGPU`, `DumpTicks`, `stat rhi`, `memreport -full`, `r.ScreenPercentage 67`, `sg.ShadowQuality 3`.
