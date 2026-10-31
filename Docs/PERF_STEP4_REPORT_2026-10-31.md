<!-- Deliverable of the perf-r2 session, 31 Oct 2026 07:1x: the producer summary first, then claude_temp/perf/r2/STEP4_RESULTS.md in full. Raw data claude_temp/perf/r2/runs, crops claude_temp/perf/r2/visual, scripts claude_temp/perf/r2/*.ps1 *.sh, R2/R3 baseline report claude_temp/perf/r2/RESULTS.md (section 7c = the 31 Oct re-runs). -->

# Optimization report for the producer — 30-31 Oct 2026 (perf-r2 session; measured values only, every statistic named)

## The short version

**Frame budget today (package of HEAD bae8c4417, Epic settings, 1080p, this laptop):** 65-80 fps on the Kumaon drives, GPU-bound on the graphics queue (base pass, TSR, MegaLights, Lumen, Nanite; the render thread waits 6 ms a frame for occlusion queries); the game thread ~5 ms. Numbers in `claude_temp/perf/r2/RESULTS.md` (R2/R3) and the sections below.

**Kept (committed, measured):**
1. **Traffic far-instance re-cache** — `HtsTrafficSubsystem.cpp` marked ~30 ISM scene proxies dirty 20× a second; one flag. −1.3..−4.3 ms of worker CPU, −0.3 ms render thread; pictures identical (section 4). Commit cf9ebb5c5.
2. **HUD waited for the traffic worker step** — the meeting prompt's `GetMeetingHint()` blocked the game thread 12-13 ms a frame in HEAD; now a per-frame copy. Game thread 16.5 → 6.9 ms (highway_night), 17.0 → 8.4 (hairpin_night); with traffic's own fix 0f57665e0 the step is 2-4 ms again and the game thread is 4.0-4.9 ms, at or under the old build (sections 14.3-14.8). Commit 9b707872b, with a guard test and a runner guard that flags any capture with game-thread UI > 2 ms.

**Rejected after measuring (nothing applied):** VRS contrast-adaptive shading off (−0.1 ms, noise); the canvas HUD as a GPU lever (0 ms); Lumen reflections downsample (0); **road / furniture / wall cells as Nanite** (+0.35 ms at dusk, 0 at night, the look changes through Lumen cards; the 20 Oct decision stands for a measured reason); **vegetation, rocks, signs, furniture as Nanite** (0 to −0.3 ms, neutral pictures); far-traffic shadow invalidations (at most −0.3 ms, section 17.2); the five 0.5-1 M-triangle traffic cars as a frame-time case (their Nanite path never ran in two drives).

**For the producer to look at, with pictures, not applied:**
- **Today's 125 Nanite meshes (landmarks, toll, fuel station, village houses, Iceland rocks, five cars) as classic meshes with LODs:** −0.7..−0.9 ms GPU whenever the sun casts shadows — the fixed cost of Nanite's shadow pipeline, not geometry (sections 12, 17.1). Fallback pictures at 15-40 m show no difference (`visual/PN_*`); close range unchecked; a content task with proper LOD chains.
- **Lumen:** probe spacing 32 (−0.4 ms, visible in the metric, subtle), radiance cache 16 (−0.2, slight), short-range AO half res (−0.3, invisible on the test scene; close-up check pending) — crops `visual/lumen_*` (section 8).
- **TSR history 100 %:** −0.7 ms, softer and 0.5/255 darker on the highway — not recommended (section 10).
- **HEAD's night is 5-9/255 darker than the old build with the engine off** (the sky session's night exposure) — crops `visual/r3_vs_n_*`, reported, not judged (14.4).

**Things found on the way (owners told, nothing changed here):** the road cells carry the importer's fast-build flag and ship empty if ever rebuilt with Nanite on (11.0); 138 cells cook with NaN bounds; the traffic core step had grown to 20-26 ms (fixed by traffic, 0f57665e0); the weather presets freeze the clock, so no drive ever had a moving sun (17.1).

**How it was measured:** on a machine other sessions used all night (builds, cooks, editors, test runners — every run carries its load in `runs/labels_*.txt`), the only method that held was the **in-run toggle**: the thing under test switched every 2 s inside one 100-s drive, paired difference of 25 adjacent segments (median / mean ± sd). Pictures: same parked camera, three shots, mean absolute difference and 32-px block difference against a same-state repeat (the noise floor). Absolute fps from the busy slots are labelled and not compared across packages. Full detail and every number follow.

---

# Step 4 optimization results (30 Oct 2026 evening - 31 Oct 03:20): measured, one change at a time

Package N (`Packaged\Win64Dev_r2`, main HEAD `bae8c4417`, on-disk config: Lumen HWRT off, pool 3500, Epic sg 3 set by the drive args). Other sessions ran builds, commandlets and tests throughout (producer's order: no freezes), so **every A/B here is made inside one run** where possible, with the state toggled every 2 s of script time during the 100 s CsvProfiler window (script 20-120 s). The paired difference of the 25 adjacent 2-s segments is immune to slow drifts and to a background job that hits one segment; a job that hits only one segment shows as an outlier in the per-pair list. Statistics are named at each table. Foreign load per run is recorded in `runs/labels_step4c.txt`.

## 1. VRS Contrast Adaptive Shading (`r.VRS.ContrastAdaptiveShading`, Windows engine default 1): **REJECTED as a gain. No measurable frame-time difference, no visible difference.**

- Method: `args_tog/vrs_*.json`, CAS 1 for 20-22 s, 0 for 22-24 s, ... (50 segments, 25 pairs), the first 0.5 s after each switch dropped; read-backs in game.log confirm the switches. Script `segments.ps1`.

| Drive | state | frames | frame ms (mean) | avg fps | GPU ms (mean) | paired difference CAS0 − CAS1, frame ms: median / mean ± sd over 25 pairs | GPU ms: median / mean ± sd |
|---|---|---|---|---|---|---|---|
| highway_night (poll: cl, UnrealEditor-Cmd during the run) | CAS1 | 2745 | 13.68 | 73.1 | 12.07 | **−0.19 / −0.06 ± 0.47** | −0.06 / +0.05 ± 0.45 |
| | CAS0 | 2751 | 13.63 | 73.4 | 12.13 | | |
| hairpin_dusk (cl, UnrealEditor-Cmd during the run) | CAS1 | 2254 | 16.66 | 60.0 | 15.15 | **−0.11 / −0.15 ± 0.20** | −0.08 / −0.11 ± 0.22 |
| | CAS0 | 2270 | 16.51 | 60.6 | 15.05 | | |

- **Reading:** turning CAS off changes the frame by **−0.1 to −0.2 ms** (about 1 %), within the segment noise. The ~2 ms of `ContrastAdaptiveShading` seen on the async compute queue in the R2 traces is overlapped work, not frame time, on this GPU.
- With CAS off, VRS has no shading-rate image, so the variable-rate shading itself is also off: no gain either.
- **Visual:** same-camera parked pictures CAS 1/0/0/1: no visible difference (section 5).
- **Decision: keep the engine default (CAS on).** Nothing to gain by switching it off; nothing to lose either.
- Classification: Packaged build tested (2 drives, in-run A/B).

## 2. Canvas HUD (`showhud` toggled every 2 s): **the HUD costs ≈ 0 ms of frame time. REJECTED as an optimization target.**

| Drive | state | frames | frame ms (mean) | GPU ms | game thread ms | paired difference NOHUD − HUD, frame ms: median / mean ± sd |
|---|---|---|---|---|---|---|
| highway_night (cl during the run) | HUD | 2859 | 13.13 | 11.37 | 5.50 | **−0.22 / −0.04 ± 1.06** (one outlier pair +4.78, a background spike) |
| | no HUD | 2853 | 13.15 | 11.53 | 4.76 | |
| hairpin_dusk (UnrealEditor + cl during the run; 9 of 25 pairs hit by spikes of ±5-21 ms) | HUD | 1637 | 22.90 | 20.72 | 5.52 | **−0.31** / −0.69 ± 8.18 (median only is usable) |
| | no HUD | 1632 | 22.91 | 20.72 | 5.00 | |

- **Reading:** the HUD's 1.3 ms of render-thread time in the R2 traces is **hidden under the GPU wait**: the render thread waits ~6 ms per frame for the GPU anyway, so its canvas work costs nothing at the frame level. The only visible effect is **0.5-0.7 ms of game thread** (DrawHUD runs on the game thread), which is not on the critical path either.
- The cause the code reading found (interleaved line / disc / text batches giving ~50 batches and ~100 buffer creations a frame; ~700 `DrawLine` calls for the dial arcs; all strings rebuilt every frame: `Source/HimalayanTruckSim/Vehicle/HtsDriveHud.cpp:113-123` `Arc()`, `:201-966` `DrawHUD`) is real, but **fixing it would not raise fps while the GPU is the limit**. Filed as a later CPU-side cleanup.
- Classification: Packaged build tested (2 drives, in-run A/B).

## 3. The power-budget idea, tested directly: **CONFIRMED as measured, but it works the other way round for our purpose.**

- Method: unchanged drives; 8 cores of synthetic CPU load (busy-loop processes) 6 s on / 6 s off from launch+40 s for 2 min; the 1 Hz samplers and the frames classified per second by the load windows (`power_ab.ps1`, loadlog times, 1 s after each switch dropped).

| Drive | state | GPU power (mean W) | GPU util | total CPU | CPU clock (MHz) | frames | frame ms (mean) | avg fps | GPU ms (mean) |
|---|---|---|---|---|---|---|---|---|---|
| highway_night (cl ran too, in both states) | no load | **60.4** | 97 % | 50 % | 3710 | 2934 | 13.83 | 72.3 | 12.22 |
| | +8 cores | **55.2** | 87 % | 84 % | 3315 | 3173 | 14.00 | 71.4 | 12.40 |
| hairpin_dusk (clean by typeperf) | no load | **62.5** | 98 % | 63 % | 3919 | 2126 | 19.73 | 50.7 | 17.89 |
| | +8 cores | **57.8** | 91 % | 87 % | 3642 | 1957 | 22.02 | 45.4 | 19.97 |

- **Measured:** adding 8 cores of CPU load **takes 5 W from the GPU** (60-62 → 55-58 W), lowers the CPU clock by ~300-400 MHz (both sides of the shared budget throttle), and costs **0.2-2.3 ms per frame** (1-10 %, the hairpin drive suffers more).
- So the coupling is real and causal, not just a correlation. But the reverse direction is bounded: our worker threads use ~15-20 ms of CPU per frame across 24 cores, i.e. about 1-1.5 cores; removing even half of that is a much smaller change than the 8 cores added here. **Expected GPU gain from CPU savings: ESTIMATE under 1 W, under 0.5 ms per frame.** Not a lever on its own.
- Note the 29 Oct observation (CPU at 3.1-3.4 GHz with ~90 W GPU) was a different power state of the laptop (the GPU got up to 90 W then; today it sits at 55-70 W at 87-98 % utilisation). That state was not reproducible tonight.
- Classification: Packaged build tested (2 drives, in-run load A/B).

## 4. Per-frame mesh-draw-command re-caching (traffic ISM batch marking the render state dirty): **KEPT. Patch sent to the head.**

- **Cause (code, confirmed in the engine source):** `Plugins/HtsTraffic/Source/HtsTraffic/Private/HtsTrafficSubsystem.cpp:989` called `BatchUpdateInstancesTransforms(0, Batch, true, /*bMarkRenderStateDirty=*/true, true)` for every touched far-traffic ISM component (about 30 components, ~290 instances) on every 0.05 s simulation step. The engine already pushes each changed instance transform to the renderer through `PrimitiveInstanceDataManager::TransformChanged` (`Engine/Source/Runtime/Engine/Private/InstancedStaticMesh.cpp:4514`); the extra dirty flag (`:4537` → `MarkRenderStateDirty`) destroys and re-creates the scene proxy, which re-caches its mesh draw commands for every LOD, section and pass, and its ray-tracing instances, ~30 × 20 times per second.
- **Change (private copy only, one line + comment):** the 4th argument `true` → `false`. Exe F1 `5cd6c3f1…`, control N1 `c2633fb7…` built from the identical copy at `bae8c4417` (UBT, Development). Packages `Win64Dev_r2_f1` / `_n1` = N with that exe.
- Expected: the ~1.6 ms of worker `FPrimitiveSceneInfo_CacheMeshDrawCommand` per frame and part of `UpdatePrimitive` disappear; frame time changes little while the GPU limits.
- Visual risk: none in principle (same instances, same transforms, sent through the engine's incremental path). To be confirmed with pictures.

### 4.1 Result (traced runs RN1a, RF1a, RF1b, RN1b and untraced MN1a, MF1a, MF1b, MN1b; highway_noon, 22:02-23:00)

**Data quality.** All eight runs were disturbed by other sessions' builds, commandlets, editors or a long ind (loads in `runs/labels_step4d.txt`); RN1b had a private UnrealEditor at 2.9 cores. The RF1a trace stopped after 7 MB (unusable; its CSV capture was also lost). So the trace comparison is **2 control traces (N1a, N1b) against 1 fix trace (F1b)**, and the frame metrics are 2 vs 2 untraced runs.

**Trace, worker threads (ms of CPU per rendered frame, 60-66 s window; `insights/recache_trace_comparison.csv`):**

| Item | N1a (control) | N1b (control, editor busy) | **F1b (fix)** |
|---|---|---|---|
| FPrimitiveSceneInfo_CacheMeshDrawCommand | 1.35 | 4.32 | **0.03** |
| UpdatePrimitive (render thread) | 0.96 | 0.88 | **0.60** |
| UpdateAllPrimitiveSceneInfos (render thread) | 0.61 | 0.82 | 0.55 |
| GenerateDynamicMeshDrawCommands | 1.85 | 2.68 | 3.01 |
| HISM GetMeshElements | 1.84 | 2.36 | 2.76 |
| ParallelDraw (base-pass recording) | 3.76 | 5.57 | 4.81 |

- **The re-caching is gone:** 1.35-4.32 ms → 0.03 ms per frame of worker CPU. The render thread's UpdatePrimitive falls by ~0.3 ms. (N1b's larger numbers are the busy editor's doing; the fix run's dynamic-mesh numbers are higher because that run had more traffic in view, the usual run-to-run spread.)

**Frame metrics (CsvProfiler, 100 s; means; `runs/recache_runs.csv`):**

| Run | avg fps | median ms | p99 ms | 0.1 % low fps | max frame ms (worst single frame) | render ms | GPU ms | foreign load |
|---|---|---|---|---|---|---|---|---|
| MN1a control | 62.0 | 16.0 | 19.5 | 33.2 | 36 | 16.1 | 14.6 | find, UnrealInsights (mine, 1 export), cl |
| MF1a fix | 63.8 | 15.8 | 19.1 | 21.4 | 76 | 15.7 | 14.2 | find, UnrealEditor-Cmd |
| MF1b fix | 62.8 | 16.0 | 19.7 | 28.6 | 44 | 15.9 | 14.4 | blender 3.3 cores, find, UnrealEditor-Cmd |
| MN1b control | 61.5 | 16.1 | 22.2 | 16.4 | 75 | 16.2 | 14.6 | find, UnrealEditor, UnrealEditor-Cmd |

- **Frame time: +1.5 fps (about 2 %) in the fix's favour**, both fix runs above both control runs, render thread 0.3-0.5 ms lower. This is inside the busy-machine noise, as expected while the GPU limits; the measured gain is the CPU time above.

**Decision: KEEP (send to the head for commit).** One line in HtsTrafficSubsystem.cpp (plus a comment), no visual effect in principle; the pictures in 4.2 check for artefacts.
- Classification: Implemented (private copy HtsDevR1Fix); Compiled (UBT Game target, 0 errors); Packaged build tested (traces + 4 runs); visual: see 4.2; Not tested: HtsTraffic unit tests after the change (the line is engine-call only, no core logic).

### 4.2 Visual check (drive screenshots at script 123 / 133 s, same truck pose within 0.5 m / 0.6°; `runs/recache_imgdiff.csv`)

| Pair | shot | MAE (0-255) | block-32 MAE | PSNR dB | mean-brightness diff |
|---|---|---|---|---|---|
| control vs control (MN1a-MN1b), the noise floor | t123 | 19.98 | 5.35 | 17.2 | −0.09 |
| | t133 | 13.97 | 2.12 | 19.6 | −0.07 |
| control vs fix (MN1a-MF1a) | t123 | 21.84 | 7.06 | 16.6 | −0.20 |
| | t133 | 18.13 | 4.31 | 17.8 | +0.26 |
| control vs fix (MN1b-MF1a) | t123 | 25.13 | 10.42 | 15.6 | −0.11 |
| | t133 | 19.87 | 5.61 | 17.2 | +0.34 |

- The fix-vs-control differences are at the control-vs-control level (moving traffic and wind-blown foliage differ between any two runs). By eye (MN1a vs MF1a at 133 s): the same far car, the same village, the same far traffic; no missing or frozen instances.
- t143 is excluded: both control runs had reached the route end and stopped, while MF1a was still rolling 25 m further on (a timing difference of the scripted drive, not a rendering one).
- Classification: In-game validated (packaged, 2 same-pose pairs at 2 times, numeric + by eye). Not tested: night (far traffic lamps are separate point lights, untouched by this change).

## 5. VRS same-camera pictures

Same camera (truck parked, engine off, identical pose to 0.01 m), CAS set at t = 1 s, three pictures 10 s apart, order 1 / 0 / 0 / 1 per scene (the repeats are the noise floor). MAE per channel (0-255), block-32 MAE in brackets; `runs/vrs_imgdiff_*.csv`. Other sessions ran a long `find`, Blender and a roadside tool during these runs (loads in `runs/labels_step4e.txt`); that affects timing, not pictures.

| Scene | CAS1 vs CAS1 (noise) | CAS0 vs CAS0 (noise) | CAS1 vs CAS0 (4 cross pairs) |
|---|---|---|---|
| hairpin noon | 2.5-2.6 (0.14-0.15) | 3.4-3.7 (0.18-0.20) | 1.7-4.2 (0.11-0.23) |
| highway noon | 2.4-2.5 (0.33-0.36) | 1.6-2.0 (0.17-0.24) | 1.6-2.3 (0.18-0.33) |

- **No visible difference** between CAS on and off: the cross pairs sit inside the same-state noise (wind-blown foliage and TSR history). Mean brightness differs by ≤ 0.08.
- This matches the timing result and the config: `r.VRS.Enable` is 0 on this project, so the CAS shading-rate image only drives Nanite's software VRS (`r.VRS.EnableSoftware=1` + `r.Nanite.SoftwareVRS`), a small part of the frame. Hardware VRS was never on.
- Classification: In-game validated (packaged, 2 scenes × 3 pictures × 4 cross pairs).

## 6. Not done tonight, and why

- **HISM → Nanite** (forest trees, rocks, signs, gantries) and the **non-Nanite road/furniture cells** (`HtsCellImport.cpp:150-152` sets Nanite off on purpose when the cells are imported): both are content changes (mesh asset flags) that need an editor pass and a re-cook, i.e. a Content copy for the private project (16 GB) and ~1 h; and the masked tree foliage is the producer's call by eye. The measured stake: non-Nanite base pass 2.1-2.9 ms GPU + ~5 ms of worker recording + 1-3 ms HISM gathering per frame. **ProfileGPU is not available in the packaged build** (`Command not recognized: r.ProfileGPU.Print`), so the split between road cells, trees and others could not be measured; it needs an editor-side pass or a Nanite-visualisation A/B.
- **Lumen cvars one at a time:** done, section 8.
- **The 7 missing R2/R3 runs:** no quiet stretch tonight after 20:25 (every run since then was machine-busy; loads recorded).

## 7. Summary table

| Item | Measured effect | Decision | Visual | Class |
|---|---|---|---|---|
| VRS CAS off | −0.1..−0.2 ms/frame (noise) | keep default | identical | Packaged build tested; In-game validated |
| HUD | 0 ms/frame (0.5-0.7 ms game thread) | reject for now | n/a | Packaged build tested |
| CPU load → GPU power | +8 cores: −5 W GPU, +0.2..2.3 ms | understood; not a lever | n/a | Packaged build tested |
| Traffic ISM re-cache | −1.3..−4.3 ms worker CPU, −0.3 ms render thread, +2 % fps (noise) | **KEEP** (patch to head) | identical | Implemented; Compiled; Packaged build tested; In-game validated |
| Lumen probe spacing 16→32 | −0.4 ms | producer's call (not recommended until judged) | measurable, subtle in the crop | Packaged build tested; pictures |
| Lumen radiance cache 32→16 | −0.2 ms | producer's call | slight | Packaged build tested; pictures |
| Lumen reflections downsample 2 | 0 | reject | none | Packaged build tested; pictures |
| Lumen short-range AO half res | −0.3 ms | candidate (needs a close-up check) | none here | Packaged build tested; pictures |
| TSR history 200 → 100 % (section 10) | −0.66 / −0.74 ms | producer's call; **not recommended** (softer, −0.5/255 darker on the highway) | visible on the highway, 2× noise on the hairpin | Packaged build tested; pictures |
| highway_dusk 52 fps outlier (section 9) | re-run 63.5 fps: the 52 was a busy-machine run | resolved | n/a | Packaged build tested |
| Road / furniture / wall cells → Nanite (section 11.3) | **+0.35 ms GPU at dusk** net of the control, 0 at night; classic base pass only −0.15..−0.23 | **REJECTED** (decision of 20 Oct stands, measured reason) | road identical; lighting changes measurably (Lumen cards on the cells), not visible in crops | Packaged build tested (own cook, 2 toggle drives, 4 picture runs) |
| Vegetation, rocks, signs, furniture, accessories → Nanite (11.1 − 11.2) | ≈ −0.9 ms frame / −0.4 ms GPU at dusk, 0 at night (additivity assumed; cells absent in that package) | **not kept**: needs its own picture pair (Nanite foliage cards vs the HISM LOD chain) and a clean package before anything | not judged | Packaged build tested, visual pending |
| Today's Nanite buildings → classic meshes (11.2 control) | −0.84 ms GPU / −1.3 ms frame at dusk, 0 at night | option for the producer, **not applied** (the fallback is the auto-simplified mesh) | pictures not taken | Packaged build tested |

**Kept: 1 (traffic ISM re-cache, committed by the head as cf9ebb5c5). Rejected as gains: VRS CAS, HUD, Lumen reflections downsample, Nanite cells. Producer's call with pictures: Lumen probe 32, radiance cache 16, short-range AO half res (crop verdict pending), TSR 100 %. Not finished: vegetation → Nanite pictures, Nanite buildings → classic pictures, the night run with traffic for the sky commits (needs a package of the current HEAD).**

## 8. Lumen cvars, one at a time (in-run 2-s toggles on hairpin_dusk, the Lumen-heavy drive; same-camera parked pictures on static_hairpin_noon against the default pictures VP1 / VP1R; `runs/LT`, `runs/LP`, `runs/lumen_imgdiff_hairpin.csv`, `visual/lumen_*_crop.png`)

Candidates = the engine's own scalability steps below Epic for each setting. **Nothing is applied**; the producer decides by the pictures. Paired difference = candidate − default over 25 adjacent 2-s pairs (median / mean ± sd). Picture noise floor on this scene: MAE 2.5-3.7, block-32 MAE 0.14-0.20 (section 5).

| Setting (Epic value → candidate) | frame ms | GPU ms | picture vs default: MAE (block-32) over 6 pairs | visible? | verdict |
|---|---|---|---|---|---|
| `r.Lumen.ScreenProbeGather.DownsampleFactor` 16 → 32 (probe every 32 px instead of 16) | **−0.42** / −0.27 ± 0.74 | −0.43 / −0.24 ± 0.69 | **6.7-7.6 (0.51-0.59)** | measurable (3x the noise floor); subtle to the eye in the crop `visual/lumen_probe32_vs_default_hairpin_crop.png`, so the producer should judge on the full frames (runs/LP/pic_probe32/shots vs runs/VP1/static_hairpin_noon/shots) | producer's call; under "keep the look" **not recommended** until judged on full frames and at dusk/night |
| `r.Lumen.ScreenProbeGather.RadianceCache.ProbeResolution` 32 → 16 | −0.18 / −0.09 ± 0.74 | −0.20 / −0.08 ± 0.68 | 2.3-3.8 (0.26-0.32) | slight, at the edge of noise (crop `..._rcres16_...`) | small gain, small change: producer's call |
| `r.Lumen.Reflections.DownsampleFactor` 1 → 2 | −0.05 / −0.09 ± 0.46 | −0.06 / 0.00 ± 0.26 | 1.1-2.7 (0.08-0.16) | no | **no gain**: reject |
| `r.Lumen.ScreenProbeGather.ShortRangeAO.DownsampleFactor` 1 → 2 (contact AO at half resolution) | **−0.29** / −0.09 ± 0.96 | −0.26 / −0.08 ± 0.88 | 1.3-3.0 (0.12-0.18) | no, on this scene (crop `..._ao2_...`) | **candidate**: −0.3 ms, no visible change here; needs a close-up / foliage scene check by the producer before it goes into the Epic preset |

- The loads during these runs: a long `find`, `hts_roadside`, UnrealEditor-Cmd and cl from other sessions (`runs/labels_step4f.txt`); the in-run pairing cancels them except for single-segment spikes, which show as the one +3..+4 ms outlier pair in three of the runs (the medians are the robust number).
- Lumen's big cost (screen-probe gather 4.6-6.4 ms of async compute) does not translate into frame time one-for-one: halving the probe count saved 0.4 ms of frame, not 2-3 ms, because the async queue overlaps the graphics queue. **The frame is bound by the graphics queue** (base pass, TSR, MegaLights, Lumen's graphics-side passes), not by the async Lumen work.
- Classification: Packaged build tested (4 toggle runs); In-game validated for the pictures (1 scene, 3 pictures × 2 references each). Not tested: night / dusk pictures (headlight-lit scenes may show the AO and probe changes more).
## 9. highway_dusk 52 fps outlier, re-checked (head's request, 31 Oct 00:2x)

Exe C, highway_dusk, one run (`runs/HC`), quiet before launch (GPU 0 %, editor 0, total 13 %), UnrealEditor-Cmd + git-lfs from other sessions during it; all 11 `sg.*Quality` read-backs = 3 (Epic) at script 6 s.

| run | date | avg fps | median ms | p99 ms | 0.1 % low | frames > 33 ms | render ms | GPU ms | CPU clock / GPU W |
|---|---|---|---|---|---|---|---|---|---|
| 29 Oct S1C / C1 | 29 Oct | 67.1 / 64.1 | 15.1 / 14.6 | 24.4 / 30.5 | 28.5 / 24.8 | 6 / 27 | 14.9 / 15.6 | 13.5 / 14.2 | 3951 / 3261 MHz, 74 / 88 W |
| R3C1 | 30 Oct 15:01 | 61.3 | 16.5 | 24.6 | 31.8 | 2 | 16.3 | 14.8 | 3924 MHz / 65 W |
| FC (the outlier) | 30 Oct 19:45 | **52.0** | 17.0 | 43.7 | 17.3 | **389** | 19.2 | 17.4 | 3719 MHz / 67 W |
| **HC (re-check)** | 31 Oct 00:19 | **63.5** | 16.0 | 24.2 | 29.3 | 2 | 15.7 | 14.3 | 3958 MHz / 69 W |

- **Resolved:** the 52 fps run was a disturbed run (389 frames over 33 ms, i.e. a long hitchy stretch while a `find` and UnrealEditor-Cmd ran), not a regression. The re-check lands on the 61-67 fps band of all other C highway_dusk runs. The R3 verdict (idle editor ≈ no cost) now has 4 consistent clean-or-near-clean C runs.
## 10. TSR history 200 → 100 % (`r.TSR.History.ScreenPercentage`; in-run 2-s toggles; pictures pending)

| Drive | 200 % (frame ms / GPU ms, means) | 100 % | paired difference 100 − 200, frame ms: median / mean ± sd (25 pairs) | GPU ms |
|---|---|---|---|---|
| hairpin_dusk (cl + hts_roadside during the run) | 16.16 / 14.64 | 15.49 / 13.91 | **−0.66** / −0.67 ± 0.34 (24 of 25 pairs negative) | −0.71 / −0.74 ± 0.25 |
| highway_night (hts_roadside + UnrealEditor-Cmd 6.4 cores during the run) | 13.47 / 11.84 | 12.91 / 11.37 | **−0.74** / −0.62 ± 0.84 (23 of 25 negative; one +3.06 outlier pair) | −0.69 / −0.53 ± 0.76 |

- The 25 switches are confirmed by the read-backs in game.log (`scripted at 22.0 s: r.TSR.History.ScreenPercentage 100` → `= "100"`).
### 10.1 Pictures (parked scenes, 100 % against the 200 % defaults VP1 / VP1R; `runs/tsr_imgdiff.csv`, crops `visual/tsr100_vs_200_*_crop.png`)

| Scene | 100 % vs 200 %: MAE (block-32) over 6 pairs | mean-brightness difference | same-state noise (block-32) |
|---|---|---|---|
| hairpin noon | 2.0-3.1 (0.24-0.28) | −0.14..−0.18 | 0.14-0.15 |
| highway noon | 3.1-3.9 (**0.73-0.93**) | **−0.53..−0.61** | 0.33-0.36 |

- **Measurable, and visible on the highway scene:** at 100 % history the picture is a little softer and about 0.5/255 darker overall (less of TSR's resolved detail and sharpening); on the hairpin it is at twice the noise. A parked scene understates it: the history resolution matters most in motion.
- **Gain:** −0.66 / −0.74 ms per frame (4-5 %). **Verdict: the producer's call; under "keep the look" not recommended** (it is the High-preset value, i.e. a quality step down).
- Classification: Packaged build tested (toggle runs); pictures pending.

## 11. Nanite for the non-Nanite base pass (private copy HtsDevR1Fix, own content copy and three cooks; 00:5x-03:15): **REJECTED for the cells; vegetation open**

- **Why the road cells are non-Nanite (evidence):** `Docs/DECISIONS.md:1073-1076`: the cell importer makes "one static mesh per 256 m cell (no Nanite, no distance field, complex collision used as simple, CPU access on)" and "Plain static meshes, not Nanite: a road cell is about 3,000 triangles, Nanite would add cost and a collision fallback mesh for nothing"; `DECISIONS.md:1031`: the cells "cast no shadow (1,700 non-Nanite cells overflowed the virtual shadow map marking queue)". The code: `Plugins/HtsWorldGen/Source/HtsWorldGenEditor/Private/HtsCellImport.cpp:150-152` (`Nanite.bEnabled = false`, same commit as the importer, 989babea4, 20 Oct). So the reasons on record are **triangle count** (assumed low) and **collision** (the fallback mesh), not decals or markings.
- **Measured today:** the 2,836 Kumaon road-cell meshes hold **27.2 million LOD0 triangles, about 9,600 per cell**, three times the 3,000 the decision assumed (SetNanite dry run, `claude_temp/perf/step4/nanite/dryrun.log`). At that density the base-pass cost of ~1,700 loaded cells is the 2.1-2.9 ms measured in the R2 traces.
- **The collision concern is handled:** the Nanite settings are set with the fallback at 100 % of the source triangles (`FallbackPercentTriangles = 1.0`, `FallbackRelativeError = 0`), so the complex-as-simple collision keeps today's geometry, and `r.Nanite 0` inside a run renders exactly today's mesh (the in-run A/B).
- **Scope of the test package:** Roads/Cells, FurnCells, WallCells, Signs, Furniture, Accessories, Vegetation/Trees, Vegetation/Rocks (the HISM sources). Base materials get the Nanite usage flag. Private copy only: `HtsSetNaniteCommand.cpp` (editor task) exists only in HtsDevR1Fix; nothing in main changes.
- **Measurement:** in-run 2-s toggles of `r.Nanite` 1/0 on hairpin_dusk and highway_night inside the Nanite package (`Packaged\Win64Dev_nanite`, exe 1fc37277…; cook of the private copy, 7 m 44 s, plus the loose `Data` files from package N); same-camera parked pictures Nanite on vs off, and against package N; markings, decals, foliage and the VSM shadow of the cells checked by eye and by region diff. `r.Nanite 0` switches Nanite off for **every** mesh, including what the main project already renders as Nanite (package N: 0.49 ms `GPU/NaniteVisBuffer`, 0.22 MB of Nanite root data on hairpin_dusk), so a second toggle run on package N (section 11.2) is the control.

### 11.0 The first Nanite package had NO road cells (found 01:10 by the pictures; `visual/nanite_on_vs_today_hairpin_crop.png`, `runs/NV` Nanite visualization)

The parked pictures of `Packaged\Win64Dev_nanite` show the landscape where the road, kerbs and retaining walls should be, with Nanite on **and** off (N1 vs N0 MAE 2.0 = noise; both vs today's VP1 MAE 22, block-32 19), and `r.Nanite.Visualize Triangles` shows trees, signs, rocks and buildings as Nanite but nothing at the road. The 24 cell meshes around the hairpin do load ("Mesh is marked for CPU read"); they have no geometry. **Cause (engine source read, 01:30):** `HtsCellImport.cpp:155-166` builds the cells with `UStaticMesh::BuildFromMeshDescriptions(bFastBuild = true)`. That call does commit the mesh description, but it also sets the mesh's persistent `bDoFastBuild` flag (`StaticMesh.cpp:8932`), and from then on every build of the mesh takes the fast path, which never builds Nanite (`StaticMesh.cpp:4323`; the commandlet log: cells "Built static mesh [0.02s]" against 2-3.5 s for the FBX trees and rocks). The editor clears the flag only when the Nanite settings are edited as a property (`PostEditChangeProperty`, `StaticMesh.cpp:5454`); my task called `PostEditChange()` without one, so the flag stayed, and a Nanite-enabled mesh with no Nanite data and a fast-built LOD renders nothing in the cooked game. FBX-imported trees, rocks, signs, furniture and accessories never had the flag and converted correctly. For the main project this means: **the cells cannot be switched to Nanite by setting the flag alone**; `bDoFastBuild` has to be cleared (and `GenerateFallback = Enabled` kept, since the cells' complex-as-simple collision reads the fallback geometry). Also pre-existing, both cooks: 138 cell meshes carry a non-finite vertex ("FStaticMeshRenderData::Serialize found NaN in Bounds", 288 warnings in package N's cook, `pkg_r2.log`).

**Fix in the private copy (`HtsSetNaniteCommand.cpp`, 01:33-01:58, three attempts):** `bDoFastBuild = false` and `GenerateFallback = Enabled` were necessary but not sufficient: with the flag cleared, the **asynchronous** build that `PostEditChange()` queues in the commandlet still wrote 0 Nanite clusters and garbage bounds (road cell: Y extent 0; furniture cell: 1e33) into the DDC, and the cells-only package of 01:39 was as empty as the first (`runs/NPC` of 01:50, MAE 21.7 against today). A diagnostic task (`HtsMeshInfoCommand.cpp`, 01:54) showed the source geometry intact (15,004 triangles, 1 UV channel, no NaN, no degenerate triangle) and a **synchronous** `UStaticMesh::Build()` of the same cell giving 243 clusters and sane bounds. The task now builds synchronously, verifies clusters > 0 and finite bounds per mesh, and sets full-precision UVs on the cells (a new DDC key, and 16-bit UVs on a 256 m cell are a quality risk anyway). My first guess, an empty source model, was wrong; the restore-from-render-data path stays in the task but is not used. Second package = **road, furniture and wall cells only** (the 5 FBX folders set back to non-Nanite at 01:26), section 11.3.

So the 11.1 numbers below are **vegetation, rocks, signs, furniture and accessories → Nanite, with the cells absent in both states** (the cells' own effect is in 11.3).

### 11.1 In-run toggles, Nanite package (`runs/NT`, `runs/nanite_segments_*.txt`, `runs/nanite_segcols_*.txt`; N1 = Nanite on, N0 = off; first 1.0 s after each switch dropped because a toggle re-creates every proxy; 25 adjacent pairs; GPU pass times = CsvProfiler `GPU/*` stats, means over frames)

| Drive | Frame N1 / N0 (ms) | N0 − N1 frame, median / mean ± sd | GPU median | Load during the run |
|---|---|---|---|---|
| hairpin_dusk (01:00) | 15.24 / 14.80 (65.6 / 67.6 fps) | **−0.51** / −0.45 ± 0.52 | −0.42 | Windows BackgroundDownload 56 % of a core, git-lfs |
| highway_night (01:04) | 11.80 / 11.87 (84.7 / 84.2 fps) | **−0.03** / +0.08 ± 0.91 | −0.05 | clean (one pair at +4.0 ms = a foreign spike) |

Where the GPU time moves (N1 → N0, ms per frame, medians of the pair differences):

| Pass | hairpin_dusk N1 / N0 | highway_night N1 / N0 |
|---|---|---|
| `GPU/Basepass` (non-Nanite) | 0.82 / 1.51 (**−0.77 with Nanite**) | 0.76 / 1.51 (**−0.75**) |
| `GPU/Prepass` | 0.31 / 0.65 (−0.37) | 0.24 / 0.83 (−0.61) |
| `GPU/RenderVelocities` | 0.16 / 0.51 (−0.39) | 0.23 / 0.23 (0) |
| `GPU/MegaLights` | 1.17 / 1.47 (−0.34) | 1.22 / 1.24 (0) |
| `GPU/NaniteVisBuffer` | 1.37 / 0.04 (**+1.52 with Nanite**) | 1.16 / 0.02 (**+1.26**) |
| `GPU/NaniteBasePass` | 0.27 / 0.01 (+0.31) | 0.22 / 0.00 (+0.25) |
| `GPU/ShadowDepths` (VSM) | 2.25 / 1.35 (**+1.02 with Nanite**) | 0.01 / 0.01 (no sun at night) |
| `DrawCall/Basepass` | 422 / 695 | 443 / 702 |
| render thread | 15.14 / 14.73 | 11.77 / 11.85 |

- **Reading:** moving the cells, furniture, signs, trees and rocks into Nanite takes **1.1-1.5 ms out of the classic base pass + prepass (+0.4 velocities at dusk)** and puts **1.5-1.8 ms into the Nanite visibility buffer + Nanite base pass**: on this GPU the cluster rasterizer is not cheaper than ~700 plain draws of ~9,600-triangle cells. At dusk the **virtual shadow map of the Nanite trees and rocks costs another 1.0 ms** (the cells themselves cast no shadow; the HISM trees used LODs in the VSM before, Nanite rasterizes the full cards). Net: **+0.45 ms (−2 fps) on hairpin_dusk, 0 on highway_night**. No gain.
- The render-thread side is unchanged (the CPU-side mesh draw commands for 270 fewer draws are not the bottleneck; the GPU is).

### 11.2 Control: the same toggles on package N = today's content (`runs/NTN`, `runs/nanite_*_ctrl_*.txt`; N1 = today's Nanite meshes as Nanite, N0 = the same meshes as their fallback)

| Drive | Frame N1 / N0 (ms) | N0 − N1 frame, median / mean ± sd | GPU median | where | Load |
|---|---|---|---|---|---|
| hairpin_dusk (01:18) | 16.57 / 15.20 (60.4 / 65.8 fps) | **−1.34** / −1.41 ± 0.87 | **−0.84** (sd 0.19) | VisBuffer +0.51, Nanite base +0.14, **VSM ShadowDepths +0.65** with Nanite; classic base pass −0.08, prepass −0.05, MegaLights −0.21 | my editor-module build (cl.exe) overlapped |
| highway_night (01:22) | 12.41 / 12.47 (80.6 / 80.2 fps) | −0.13 / +0.07 ± 1.25 | −0.07 | VisBuffer +0.58, Nanite base +0.15; base pass −0.31, prepass −0.26 | git-lfs 83 % of a core, a commandlet (one +4.9 ms pair) |

- **What is Nanite in the main project today:** 0.2-0.7 MB of Nanite root data, 0.47-0.50 ms of visibility buffer: the buildings and props (the shop at the hairpin shows as Nanite in `r.Nanite.Visualize`), not the roads, cells or HISM vegetation.
- **Reading:** on this GPU today's Nanite buildings cost **0.84 ms more as Nanite than as their fallback meshes at dusk** (the Nanite virtual-shadow-map raster is the big part, +0.65 ms) and nothing at night. That is a lever in the *opposite* direction (Nanite → classic meshes with LODs, −1.3 ms at dusk), but the fallback is the auto-simplified mesh (engine default relative error), so it is **not visually free** and is listed as an option for the producer, with pictures still to take, not applied.
- **Vegetation, rocks, signs, furniture, accessories → Nanite, corrected by the control** (11.1 minus 11.2, assuming the costs add; the cells were absent in 11.1): dusk **−0.9 ms frame / −0.4 ms GPU** in favour of Nanite (the HISM trees' classic VSM raster with LODs is dearer than Nanite's), night **+0.1 ms** (noise). A small gain at dusk with the sun up, nothing at night. Its visual side (Nanite foliage cards vs the HISM LOD chain) is in the 11.1 pictures only with the cells missing, so it needs its own picture pair before anything is kept; not done tonight.

### 11.3 Road, furniture and wall cells as Nanite (package `Packaged\Win64Dev_nanite_cells`, cook 02:42, exe 1fc37277…; 5,540 cell meshes, 32.4 M triangles, synchronous Nanite build, 0 failures; the 5 FBX folders back to non-Nanite; `runs/NPC`, `runs/NTC`)

**Pictures, hairpin noon, Nanite on vs today (package N):** `visual/nanite_cells_vs_today_hairpin_crop.png` (road), `..._trees_crop.png`, `..._diffmap.png`.

| Region (same camera) | cells-Nanite vs today, MAE | same-state noise (VP1 vs VP1R) |
|---|---|---|
| road near (300-1600 × 600-780) | 1.87 | 0.83 |
| road far, through the valley | 3.39 | 1.12 |
| left edge line | 2.83 | 1.14 |
| right retaining wall | 4.24 | 1.75 |
| tree canopy, top of frame | 17.3 | 6.1 |
| HUD gauge (reference) | 1.57 | 0.83 |
| whole frame (3 shots) | 6.3-6.5 (block-32 0.63-0.65, 12-13 % of pixels > 16) | 2.5-2.6 (0.14-0.15) |

- **The road itself is the same:** markings, kerbs, the retaining wall and the asphalt detail match the classic mesh in the crop; the edge lines show only the thin sub-pixel outline of a different rasterizer in the diff map; the road regions sit at about 2× the noise, which is what a different raster path and TSR give. **No missing decal, marking or kerb.**
- **The frame differs mostly away from the road** (55 % of the difference in the top third: trees, cliffs, grass; +0.3/255 brighter overall). Two candidates, which the n0 picture of the same package separates (below): the Nanite cells now carry Lumen cards, so the road bounces light into the scene (today's cells have no distance field and, being plain meshes, only the screen-space contribution), or the trees' LOD screen sizes changed when the FBX folders were rebuilt back to non-Nanite at 01:26. Subtle to the eye in `..._trees_crop.png`; the producer judges on the full frames (`runs/NPC/pic_n1_hairpin_noon/shots` vs `runs/VP1/static_hairpin_noon/shots`).
- The `TMatrix::InverseFast NIL matrix` errors that package N logs in about half of its runs (the known VisualizeMeshDistanceField ensure) do not appear in this package's parked run (0 of 3 earlier packages' parked runs had 4-8). Hypothesis only: the fast-built cells' bounds (138 of them NaN in every cook of the main project, `pkg_r2.log`) are the source; the full build gives finite bounds (`HtsMeshInfoCommand`). Not proven.

**In-run toggles, cells-only package** (`runs/NTC`, `runs/nanite_*_cells_*.txt`; N1 = cells and today's Nanite buildings as Nanite, N0 = all as fallback; the machine was busy during the runs: another session's commandlet at 4.7 cores, a compiler at 78 polls, `labels_step4k.txt`; the paired in-run difference is robust to that, the absolute fps are not):

| Drive | Frame N1 / N0 (ms) | N0 − N1 frame, median / mean ± sd | GPU median (sd) | GPU passes, N0 − N1 medians |
|---|---|---|---|---|
| hairpin_dusk (02:47) | 17.09 / 16.12 (58.5 / 62.0 fps) | **−1.26** / −1.03 ± 1.73 | **−1.20** (1.29, one +5.2 outlier) | VisBuffer −0.51, Nanite base pass −0.46, VSM ShadowDepths −0.77, LumenSceneUpdate −0.25, readback −0.05; classic base pass +0.23, prepass +0.05, MegaLights +0.11, TSR +0.06; 39 fewer base-pass draws |
| highway_night (02:51) | 14.76 / 15.32 (67.8 / 65.3 fps) | **0.00** / +0.89 ± 2.43 (two foreign spikes +6.0, +9.9 ms) | **+0.02** (0.97) | VisBuffer +0.11, Nanite base +0.06, LumenSceneUpdate −0.10, classic base pass −0.08: nothing; no sun, so no VSM term |

**Pictures, same package, Nanite on (n1) against off (n0 = the same cells as their fallback mesh, the buildings as theirs), and both against today (`runs/nanite_cells_imgdiff.csv`; MAE / block-32 MAE / % pixels > 16, three shots each):**

| Scene | n1 vs n0 | n1 vs today (VP1) | n0 vs today | noise (VP1 vs VP1R) |
|---|---|---|---|---|
| hairpin noon | 6.9-7.3 / 0.50-0.52 / 14-15 % | 6.3-6.5 / 0.63-0.65 / 12-13 % | **2.8-3.1 / 0.43-0.44 / 3-4 %** | 2.5-2.6 / 0.14-0.15 / 2.7-3.0 % |
| highway noon | 3.5-3.7 / 0.70-0.74 / 5.6-6.0 % | 3.8 / 0.78-0.80 / 6.5-6.7 % | 2.8-3.1 / 0.71-0.77 / 4.4-5.3 % | 2.4-2.5 / 0.33-0.36 / 3.7-4.0 % |

Regions, hairpin shot 1 (MAE): n1 vs n0 — road near 2.0, road far 3.8, edge line 2.9, retaining wall 5.0, **tree canopy 19.4**, HUD 1.8; n0 vs today — 1.1 / 1.3 / 1.3 / 2.3 / **6.7** / 1.0 (noise 0.8 / 1.1 / 1.1 / 1.8 / 6.1 / 0.8). Highway shot 1: n1 vs n0 — road right 2.3, road left 2.9, centre line 0.8, trees 3.4 (noise 0.6 / 1.4 / 0.5 / 3.0).

- **With Nanite off, the package looks like today** (n0 vs VP1 at the noise floor on the hairpin, trees included): the rebuilt trees are not the cause of anything. **The whole difference is the Nanite state**, and it sits mostly off the road: the canopy and cliffs (56 % of the n1-n0 difference in the top third, `visual/nanite_cells_on_vs_off_hairpin_diffmap.png`), i.e. **lighting, not geometry** — the Nanite cells carry Lumen cards and get captured into the Lumen scene (`GPU/LumenSceneUpdate` +0.25 ms at dusk), so the road now bounces light into the trees and cut slopes; today's fast-built cells have no distance field and only the screen-space contribution. In the crops (`visual/nanite_cells_on_vs_off_hairpin_cliff_crop.png`, `..._vs_today_highway_crop.png`) the difference is not visible at frame size; the metric sees it. Whether that bounce is wanted is the producer's call; it is a look change either way.
- **Verdict, cells as Nanite: REJECTED as an optimization.** +0.35 ms GPU at dusk (−1.3 fps with the buildings' share), 0 at night, the classic base pass only loses 0.15-0.23 ms (the R2 "non-Nanite base pass" is mostly not the cells), the Lumen scene update grows, and the look changes measurably. The 20 Oct decision (`DECISIONS.md:1073`) stands, for a measured reason now: not "3,000 triangles" (they are 9,600) but because Nanite's fixed per-material and Lumen-card costs exceed what it saves on big, flat, 11-material meshes on this GPU. The collision argument also holds in a new form: shipping Nanite cells needs `GenerateFallback = Enabled` or the complex-as-simple collision loses its geometry.
- **What the attempt found that matters beyond Nanite** (follow-ups for the head, nothing changed in main): (1) `bDoFastBuild` pins every cell to the fast build; any future full rebuild of a cell in the editor (a Nanite tick, a build-settings edit) must clear it or ship an empty mesh — `HtsCellImport` could clear the flag after the fast build; (2) 138 cells have NaN bounds in every cook (`pkg_r2.log`, 288 warnings) — their render-data bounds come from the fast path; the synchronous full build gave all 5,540 finite bounds; a check of those 138 in the main level (do they draw at all?) is worth a look; (3) the `TMatrix::InverseFast NIL matrix` ensure (the hung run of 30 Oct 22:07, half of all runs) did not occur in any of the 6 runs of this package — hypothesis, not proof, that it comes from the same bad bounds.

- **The cells' own cost at dusk = this toggle minus the control (11.2, same toggle on package N: GPU +0.84 with the buildings as Nanite):** **about +0.35 ms GPU per frame with the cells as Nanite**, made of Nanite base pass +0.32 (11 road materials per cell = many shading bins), Lumen scene update +0.25 (the cells now have Lumen cards and get captured), VSM +0.12, against a classic base pass saving of only −0.15 ms. The visibility buffer itself does not move (−0.51 in both the control and here): rasterizing 1,700 cells of 9,600 triangles through Nanite's cluster path costs the same as the ~40 plain draws it replaces.
- **Reading so far: no gain; a small loss at dusk.** The road cells are big flat meshes with few triangles per pixel and many materials; Nanite's advantages (cluster LOD, overdraw-free raster of dense geometry) do not apply, and its fixed costs (shading bins, card capture) do. The 2.1-2.9 ms "non-Nanite base pass" of the R2 traces is not reducible this way: the classic base pass only drops by 0.15-0.23 ms when the cells leave it, so most of that time is the other classic meshes (landscape, foliage, vehicles, props).


## 12. Today's Nanite buildings as their fallback meshes: the picture pairs (head's follow-up, 31 Oct 03:23-03:42; package N, `runs/PN`, `runs/PN_imgdiff.csv`, crops `visual/PN_*`)

Same parked cameras as before, `r.Nanite 1` (today) against `r.Nanite 0` (every Nanite mesh in package N drawn as its auto-generated fallback; nothing else in package N is Nanite), three shots each, noon / dusk / night on the hairpin (the shop 15 m to the left) and the highway (the row of shops 25-40 m behind the truck). Other sessions' editor, Blender and tools ran throughout (`labels_step5.txt`); that moves timing, not pictures.

| Scene, time | Nanite vs fallback: MAE / block-32 / % px > 16 (3 shots) | building region MAE (noise in the same region) | canopy / trees region |
|---|---|---|---|
| hairpin noon | 2.7-2.9 / 0.18-0.20 / 3.1-3.8 % (noise 2.5-2.6 / 0.14-0.15 / 2.7-3.0 %) | 2.90 (2.27) | 6.67 (6.08) |
| hairpin dusk | 1.3-1.4 / 0.25-0.44 / 0.7-0.8 % | 2.58 | 2.69 |
| hairpin night | 0.67 / 0.08-0.09 / 0.2 % | 0.43 | 1.40 |
| highway noon | 2.4-2.5 / 0.42-0.44 / 3.4-3.8 % (noise 2.4-2.5 / 0.33-0.36 / 3.7-4.0 %) | shops 2.10 (1.42), far houses 2.56 (2.39) | 2.52 (2.96) |
| highway dusk | 2.4 / 0.55-0.59 / 2.9-3.1 % | shops 2.13, far houses 2.44 | 3.00 |
| highway night | 0.5-0.9 / 0.25-0.62 / 0.4-1.2 % | shops 0.35, far houses 1.28 | 0.49 |

- **Whole frames at the noise floor; the building regions at 1.0-1.5× the noise.** In the 2× zoom crops (`visual/PN_hairpin_noon_building_zoom2x.png`, `PN_hairpin_dusk_building_zoom2x.png`, `PN_highway_night_shops_zoom2x.png`) the shutters, meters, roof edges and wall textures are the same; the fallback's shading is marginally softer on the shutter ribs at 2×, nothing at 1×. At 15-40 m the auto-simplified fallback is not distinguishable in these frames.
- **With 11.2's numbers (−0.84 ms GPU / −1.3 ms frame at dusk, 0 at night) this is the one candidate with a measured gain and no measured visual cost in the test scenes.** What it is not yet: (a) a close-range check (< 10 m, where a simplified fallback shows first — the drive passes shops at 5-8 m in villages); (b) the proper form of the change, which is not `r.Nanite 0` but turning Nanite off on the building assets themselves and giving them real LODs (the auto fallback is a single LOD at the engine's default relative error); (c) the list of those assets (the dry-run listing is queued after the vegetation package, section 13). **Not applied; recommended for the producer's close-range check.**

**12.1 What today's Nanite content is** (dry run of the SetNanite task over all of `/Game` in the private copy, `claude_temp/perf/step4/nanite/dryrun_all.log`, 04:25; 11,893 static meshes scanned): **125 Nanite meshes, 3.50 M LOD0 triangles**, of which **3.09 M are five traffic vehicles**: `SM_IN_Van_Panel_C` 994,153, `SM_IN_Car_SUV_C` 559,503, `SM_IN_Car_MPV_B` 535,824, `SM_IN_Car_MPV_A` 516,950, `SM_IN_Car_SUV_B` 481,955 (the other 12 vehicles are 10-19 k, e.g. `SM_IN_Car_SUV_A` 14,685). The rest: Landmarks/Station 36 meshes (37 k), Roads/Toll 32 (20 k), FuelStation 20 (37 k), ThirdParty/Iceland_Environment 14 (149 k), Indian/Village houses 7 (62 k), Kainchi Dham 6 k, temple kit 3.8 k.

- So "Nanite buildings" is mostly **five 0.5-1.0 M-triangle traffic cars**, 30-70× the other vehicles. Moving Nanite meshes invalidate their virtual-shadow-map pages every frame, which is where the control's +0.65 ms of `ShadowDepths` at dusk most plausibly comes from (hypothesis from the breakdown; the per-primitive split needs an Insights trace); at night there is no sun shadow and the cost is 0, which fits.
- **The proper change is content, not a cvar:** decimate those five meshes to the 15-20 k of their siblings with LODs (Nanite off), and leave the landmark and village meshes as they are until measured on their own. That is a vehicles-owner task; nothing changed here. Expected gain by the control: up to −0.84 ms GPU / −1.3 ms frame at dusk, none at night; the picture pairs of section 12 cover buildings at 15-40 m, the cars only in passing.

## 13. Vegetation, rocks, signs, furniture and accessories as Nanite, measured properly (package `Packaged\Win64Dev_nanite_veg`, cook 04:12: the 5 FBX folders Nanite ON (484 meshes, 1.21 M triangles, synchronous builds, 0 failures), the cells OFF as today; `runs/VT`, `runs/nanite_*_veg_*.txt`)

The first estimate (11.2, "≈ −0.9 ms at dusk") came from a package without road cells and is withdrawn. With the road in place:

| Drive | Frame N1 / N0 (ms) | N0 − N1 frame, median / mean ± sd | GPU median (sd) | minus the control (11.2) = the vegetation's own effect | passes, N0 − N1 medians |
|---|---|---|---|---|---|
| hairpin_dusk (04:13) | 16.60 / 16.10 (60.3 / 62.1 fps) | **−0.52** / −0.44 ± 1.06 | **−0.58** (0.61) | frame **+0.8 in favour of Nanite**, GPU **+0.26 in favour**: at the edge of what the pairs resolve | base pass +0.80, prepass +0.36, velocities +0.40, MegaLights +0.33 saved; VisBuffer −1.60, Nanite base −0.31, **VSM −1.09** spent; 274 fewer draws |
| highway_night (04:17) | 15.84 / 15.74 (63.1 / 63.5 fps) | −0.15 / −0.11 ± 1.13 | −0.04 (0.47) | 0 (control −0.07) | base pass +0.93, prepass +0.70 saved; VisBuffer −1.39, Nanite base −0.26, Lumen scene −0.12 spent |

- **Reading:** the HISM vegetation as Nanite takes 1.1-1.6 ms out of the classic base pass + prepass and puts 1.7-1.9 ms into the Nanite visibility buffer and base pass; at dusk the Nanite foliage cards in the virtual shadow map cost another ~0.4 ms over the HISM LOD chain. Net **0 to −0.3 ms GPU at dusk, 0 at night**, inside the pair noise (sd 0.5-0.6). **REJECTED as a gain**; the 274 fewer draw calls do not matter while the GPU limits. Pictures (`runs/VPIC`, dusk and night, both scenes) follow in 13.1 for completeness.

**13.1 Pictures, vegetation package** (`runs/VPIC`, `runs/VPIC_imgdiff.csv`, crops `visual/VPIC_*`; n1 = trees, rocks, signs, furniture as Nanite (and today's Nanite meshes), n0 = all as HISM / fallback; the package-N pairs of section 12 are the "buildings only" baseline for the same cameras and times):

| Scene, time | n1 vs n0: MAE / block-32 / % px > 16 | canopy or trees region (section 12 baseline) | road region |
|---|---|---|---|
| hairpin dusk | 3.6 / 0.33-0.40 / 4.1-4.2 % | canopy 10.5 (2.7) | 0.93 |
| hairpin night | 0.7-0.8 / 0.10 / 0.2 % | 1.5 (1.4) | 0.33 |
| highway dusk | 2.8-3.1 / 0.60-0.89 / 4.0-4.7 % | trees 3.2 (3.0) | 1.14 |
| highway night | 0.4-0.7 / 0.12-0.36 / 0.2-1.0 % | 0.6 (0.5) | 0.70 |

- The road and the HUD do not move; the canopy at dusk is where Nanite foliage and the HISM LOD chain differ (leaf-level detail of the far trees, 4× the buildings-only baseline in that region). In the crops (`visual/VPIC_hairpin_dusk_canopy_zoom2x.png` at 2×, `VPIC_highway_dusk_trees_crop.png`) the silhouettes, density and lighting of the trees are the same to the eye; at night nothing differs. **Visually neutral in these frames; no gain to pay for it (13): REJECTED.**

## 14. The current HEAD at night with traffic (head's follow-up; package `Packaged\Win64Dev_r3` = main HEAD `1a48d5fa8` cooked read-only at 04:35, exe 2da490a3…; against package N = `bae8c4417`; `runs/R3`, `runs/N3`, `runs/R3L`, `runs/R3P`, `runs/r3_imgdiff.csv`, crops `visual/r3_vs_n_*_night_crop.png`)

HEAD is 93 commits past package N: the sky session's headlamp refit (9 lamps, UMTRI low beam, 9e83545a0) and lens tick (ed206bfc1, `hts.Lamps.LensMaxNits`, default 20000), the roadside kit, the corridor profile, the default graphics preset (9901bd862: Epic, mirrors 3, traffic 3), the HUD meeting prompt (c05a5740f), the minimap road file (4cf9fdb0c), the re-cache fix. So "R3 vs N" is all of that, not the lamps alone.

**14.1 Absolute frame times: not usable from this slot.** All stage-3 drives ran under another session's editor at 3.3-3.5 cores plus compilers (`labels_step5.txt`); both packages sat at **31-32 ms frames with 27-28 ms of GPU** (package N's own highway_night was 12-14 ms on 30 Oct): the GPU was shared. Adjacent quiet-gated re-runs are queued (`sched_step5b.sh`, tags R3Q / N3Q) and go into 14.4 when they land.

**14.2 The lens tick costs nothing measurable.** In-run toggle `hts.Lamps.LensMaxNits` 20000 / 0 every 2 s on R3 highway_night (`runs/R3L`, `runs/lens_segments_highway_night.txt`): no-lens − lens = **−0.12 ms frame (median) / −0.18 GPU, sd 0.55**; MegaLights +0.06, translucency 0.01, post 0.03: noise. Game thread −0.24 ms with the lens off, also inside the noise. The 9-lamp beam has no toggle; its CPU side sits in `Tickables` / `TickActors`, which are the same in both packages (1.06 / 0.28 vs 1.01 / 0.27 ms).

**14.3 A game-thread regression in HEAD, independent of the machine load: `Exclusive/GameThread/UI` 12.1-12.9 ms per frame against 0.7-1.0 ms in every package-N run** (R3 highway_night 12.11, hairpin_night 12.86, the lens run 12.50; N3 highway_night 0.70, hairpin_night 0.70, R2's runs 0.69-0.97; `runs/*/…csv`). The game thread is 16.5-17.0 ms in HEAD against 5.0-5.4 ms in N, so HEAD is CPU-bound at about 60 fps before the GPU is asked. That stat wraps the Slate tick and the viewport draw: the canvas HUD (meeting prompt, minimap), **and** the scene-capture setup of the cab mirrors (the default preset now sets mirrors 3). Two in-run toggles on R3 split it (`sched_step5c.sh`: `hts.Mirrors` 1/0 and `showhud`), results in 14.5.

**14.4 Night look, HEAD vs N (parked, engine off, same cameras; `runs/R3P` vs `runs/PN/pic_n1_*_night`):** whole frame MAE 6.0-9.4, block-32 5.9-9.1, **mean −5 to −9 /255: HEAD's night is darker** (highway: beam-road region 9.7, lamps 5.3; hairpin: 14.7 / 12.3; sky and trees 1.4-4.2). In the crops the road, kerbs and markings that package N shows in moon/sky light are near black in HEAD with the engine off; the oncoming car's lamps are the only bright thing. That is the sky session's night-exposure work (f8740647e, "night exposure") and the lamp refit, not a perf change; whether a moonless night should read this dark is the producer's and the sky session's call — reported, not judged here.

**14.5 The 12 ms found: the HUD waits for the traffic step** (`runs/R3M`, `runs/R3H`, `runs/mirrors_*`, `runs/hud_r3_*`; R3 highway_night, 2-s in-run toggles, 25 pairs, same loaded machine):

| Toggle | Game thread A / B (ms) | `Exclusive/GameThread/UI` A / B | B − A, median |
|---|---|---|---|
| `hts.Mirrors` 1 / 0 | 17.79 / 17.60 | 13.49 / 13.41 | UI −0.34, game thread −0.52, frame −0.16: **the mirrors are not it** |
| `showhud` (on / off) | **18.03 / 4.87** | **13.62 / 0.41** | **UI −12.5, game thread −13.2** (frame −0.43 only because the GPU was the limit in this slot; EventWait +12.0 took the time back) |

- **Cause (source read):** the HUD's meeting prompt (`HtsDriveHud.cpp:830`, commit c05a5740f, 30 Oct 18:57) calls `UHtsTrafficSubsystem::GetMeetingHint()` every `DrawHUD`, and `HtsTrafficSubsystem.h:95` is `{ WaitStep(); return World->MeetingHint(); }`: the traffic world's steps run on a worker from the end of the traffic tick to the next tick's join, overlapping the rest of the frame by design (D75), and the HUD now **blocks the game thread until that step finishes, every frame** — the 13 ms is the step's remaining time. The only other caller of a `WaitStep()` reader per frame is the subsystem's own cost log (inside its tick, world idle). Nobody measured the prompt commit; package N predates it.
- **Fix (two lines, private copy = HEAD code):** a `MeetingHintNow` member copied once per frame in `FrameSimulation` after the per-frame phases (`Lap(4)`), where the world is idle (joined at `Tick`, this frame's synchronous steps done); `GetMeetingHint()` returns the copy without waiting — one step of lag, as everything drawn is. Behaviour of the prompt otherwise unchanged. Measured in 14.6 (exe swap into a copy of the HEAD package).

**14.6 The fix, measured and committed.** The fixed game exe (private copy = HEAD code 4e91107c0 + the change) swapped into a copy of the HEAD package (`Packaged\Win64Dev_r3f`, exe 4a538aff…; same cooked content as R3), the same two night drives, same loaded machine (`runs/R3F`, `labels_step5.txt`):

| Drive | `Exclusive/GameThread/UI` R3 → R3F | game thread R3 → R3F | frame R3 → R3F (contaminated absolute) |
|---|---|---|---|
| highway_night | **12.11 → 0.78 ms** | **16.46 → 6.87 ms** | 24.8 → 17.2 ms |
| hairpin_night | **12.86 → 0.86 ms** | **17.01 → 8.43 ms** | 32.3 → 21.0 ms |

Committed on main as **9b707872b** (Goki27, private index, not pushed; 3 files, +29 −1): `HtsTrafficSubsystem.h` (`MeetingHintNow`, `GetMeetingHint()` returns it, the reason in the comment), `HtsTrafficSubsystem.cpp` (the one-line copy after `Lap(4)`), and the guard test `HimalayanTruckSim.Traffic.MeetingHintReaderDoesNotWait` in `HtsTrafficAutomationTests.cpp` (reads the header: fails if the reader waits or the per-frame copy is gone; green in the private editor at 05:35; its red state is by construction — HEAD's line contains `WaitStep` — not executed, a known shortcut). The runner guard `gt_guard.sh` now runs after every capture (`run_r2.sh`): FLAG when the UI mean is above 2 ms or the game thread above 8 ms (R3F hairpin_night flags GT 8.43, see 14.7).

**14.7 Second regression, the traffic's own: the core step is 20-26 ms in HEAD against 1.8-2.0 ms on package N.** `Hts.Traffic.Cost` log lines (`runs/*/…/game.log`): package N "core step 1.822 / 1.984 ms last, 317-318 vehicles, waiting for the worker 0.000"; HEAD (R3, R3F) "core step 20.7 / 24.6 / 26.4 ms last, 317 vehicles". With the HUD no longer absorbing it, the subsystem's `JoinStep` at the next tick waits **3.8-5.9 ms a frame** for the worker (R3F; 0.0 on N), which is the remaining gap between R3F's 6.9-8.4 ms game thread and N's 5.0-5.3 (`Tickables` 3.3-4.8 vs 1.1 ms). A 20-26 ms step against a 17 ms frame also means the simulation runs late and drops steps (`FrameSimulation` keeps at most three). It came in with the Phase 3 negotiator wiring (fbdb3e43e, 30 Oct 16:07, and the commits after it). Both packages ran under the same load (an editor at 3.3-3.5 cores and up to six compilers), and N's step stayed at 1.8 ms under it, so the order of magnitude is real; the quiet re-runs (5b) give the clean numbers. **Reported to the head for the traffic session; not touched here.**

## 15. Summary after the 31 Oct follow-ups (adds to section 7)

| Item | Measured effect | Decision | Visual | Class |
|---|---|---|---|---|
| HUD meeting prompt waiting for the traffic step (14.3-14.6) | game thread −9.6 / −8.6 ms, `UI` 12.1-12.9 → 0.8-0.9 ms | **KEPT, committed 9b707872b** (+ guard test + runner guard) | n/a (one step of lag in a text prompt) | Implemented; Compiled; Packaged build tested (exe swap); In-game validated |
| Traffic core step 1.8-2.0 → 20-26 ms in HEAD (14.7) | JoinStep waits 3.8-5.9 ms a frame; simulation late | **reported** (traffic session), not touched | n/a | Packaged build tested (log lines); quiet re-run pending |
| Lens tick `hts.Lamps.LensMaxNits` (14.2) | −0.12 ms (noise) | keep (no cost) | n/a | Packaged build tested |
| HEAD night exposure (14.4) | −5 to −9 /255 darker than N with the engine off | producer's / sky's call | crops `visual/r3_vs_n_*` | pictures |
| Road / furniture / wall cells → Nanite (11) | +0.35 ms GPU at dusk, 0 at night | REJECTED | road identical, GI differs measurably | Packaged build tested |
| Vegetation → Nanite, with the road present (13) | 0 to −0.3 ms GPU at dusk, 0 at night | REJECTED | neutral (canopy metric only) | Packaged build tested; pictures |
| Today's Nanite meshes as fallback (12) | −0.84 ms GPU / −1.3 ms frame at dusk, 0 at night | candidate: the five 0.5-1 M-triangle traffic cars → decimate + LODs (vehicles owner); cars-only toggle pending (16) | no visible change at 15-40 m | Packaged build tested; pictures |

**Kept: 2 (traffic ISM re-cache cf9ebb5c5; HUD meeting-hint read 9b707872b). Reported for other sessions: the traffic core step, the five heavy cars, the `bDoFastBuild` trap on the cells, the 138 NaN-bounds cells, the night exposure.**

## 16. The five heavy traffic cars alone (head's follow-up; package `Packaged\Win64Dev_nanite_cars`, cook 06:02: every Nanite mesh of the project set back to classic except `Indian/Vehicles` (597 meshes rebuilt, synchronous; two spruce trees came back with their FBX LOD0 of 20.7 k / 24.2 k triangles instead of the 51.7 k / 80.6 k their Nanite fallback had, a hi-res-source effect that the task's off-path check flagged — a false alarm, noted), code = HEAD + the meeting-hint fix; `runs/CT`, `runs/cars_*`)

- **No Nanite GPU pass ran in either 100-s drive**: the capture has no `GPU/NaniteVisBuffer` / `GPU/NaniteBasePass` columns at all (they appear in every other package's capture), i.e. in the hairpin_dusk and highway_night drives none of the five car types was close enough to be a tier-A actor with its Nanite mesh on screen; the far tiers are instances of other meshes. The paired `r.Nanite` toggle therefore measured nothing that belongs to the cars: dusk −0.40 ms GPU median (sd 0.51), night −2.6 (sd 8.8), both under an editor at 3.7 cores, compilers and a test runner sharing the GPU (frames 40 / 78 ms, `labels_step5.txt`): **noise, not a car cost.**
- **Reading:** the cars' Nanite cost is bounded by how often one of the five is near the player; in two drives it was never. The +0.84 ms GPU at dusk of the control (11.2) therefore belongs to the *static* Nanite scenery (landmarks, toll, fuel station, village, Iceland rocks: 120 meshes, 0.4 M triangles) — most plausibly its virtual-shadow-map re-raster while the dusk sun moves — not to the cars. **Per the head's rule (gain > 0.3 ms with no visible change, else leave it): leave the cars.** Their 0.5-1 M triangles remain a content oddity (30-70× their siblings; disk, memory, streaming) for the vehicles owner, not a frame-time case tonight. A static-scenery-only package (landmarks etc. as classic, everything else as today) would settle the 0.84 ms; not done, the slot is gone.

## 17. The static Nanite scenery's +0.84 ms at dusk: the shadow map never caches while the sun moves (head's follow-up; mechanism from the source, test runs `runs/VF`, `runs/VN`)

- **What the engine does:** a virtual-shadow-map clipmap caches its pages only while the directional light stands still; any movement invalidates the clipmap, and "continuously moving lights automatically take the uncached path" (`VirtualShadowMapCacheManager.cpp:376-389`), i.e. the whole shadow map is re-rasterized every frame, Nanite and non-Nanite alike. An object only enters the *static* cache after `r.Shadow.Virtual.Cache.FramesStaticThreshold` = 100 frames without an invalidation.
- **What the sky does:** `AHtsSkyWeatherActor::ApplyLook` (`HtsSkyWeatherActor.cpp:355`) moves the sun whenever its azimuth or elevation has changed by more than 0.02°, and the clock runs at `TimeLapseScale` 60 (a day in 24 minutes): the sun moves 0.25° per second, so it steps every 0.08 s, about every fifth frame. Between steps the cache can never reach 100 static frames: **the virtual shadow map is effectively uncached all day**, and every Nanite mesh in it (today: the landmarks, toll, fuel station, village houses, Iceland rocks, and the five cars when near) is re-rastered through Nanite's shadow path every frame — the +0.65 ms of `GPU/ShadowDepths` in the control (11.2) and the +1.0 ms when the trees were Nanite (11.1).
- **Test (package N, hairpin_dusk, `-csvCategories=VSM` for the shadow map's own counters):** VF = the clock frozen / running every 2 s (`hts.wx.freeze 1/0`): what the moving sun costs the frame and the shadow map with today's content; VN = `r.Nanite` 1/0 with the clock frozen: the Nanite scenery's cost once the VSM can cache. Results below when the runs land (queued behind the busy re-runs).
- **The fix, if the numbers say so, must not change the look:** the sun's motion at 60× is a design value (the producer's day in 24 min); the candidates are (a) a larger sun step with the cache kept between steps — a 0.25° step once a second moves a 50 m shadow by 22 cm at once, visible, so no; (b) keeping the 0.02° step but letting the cache survive it, which the engine does not offer for a clipmap (a moved light invalidates); (c) a lower time-lapse while driving (design, producer's call); (d) nothing, and accept the ~1 ms at dusk as the price of a moving sun. The test tells how much is on the table.

**17.1 Results (package N, hairpin_dusk, `-csvCategories=VSM`; `runs/VF`, `runs/VN`, `runs/vsm_*`):**

- **The clock is frozen in every drive, by the weather preset** (`HtsWorldStateSubsystem.cpp:150`: "a preset's frozen clock stays frozen"; the log's "18:00 (frozen)"), so the sun never moved in any run of R2, R3 or step 4, and the moving-sun mechanism above does not apply to the measurements. VF (clock frozen / running every 2 s, 150 switches executed): **nothing** — frame −0.03 ms (sd 0.15), `GPU/ShadowDepths` 1.769 vs 1.756, static cached pages 559 in both, static invalidations 0.09 vs 0.02 per frame. Either the sun's 0.02° steps are too rare to matter at 60× or the running clock moved nothing in 2 s; both say the sun is not the shadow cost. The mechanism stays a note for free play with a running clock, untested.
- **With the sun frozen, the Nanite scenery still costs +0.93 ms GPU** (VN, `r.Nanite` 1/0, sd 0.16 over 25 pairs: `ShadowDepths` +0.72, `NaniteVisBuffer` +0.53, Nanite base +0.15, classic base pass −0.07) while rasterizing only **~180 Nanite clusters a frame into the shadow map** (`VSM/NANITE_CLUSTERS_SW` 140 + `HW` 41, `NUM_HZB_PAGES_BUILT` 28). 0.7 ms for 180 clusters is not geometry: it is the **fixed cost of running Nanite's shadow pipeline at all** (its culling, raster and page-HZB passes per clipmap level), paid whenever any Nanite primitive sits in the virtual shadow map. That is the 11.2 / 12 candidate explained: **today's 125 Nanite meshes as classic meshes with LODs would skip that pipeline for −0.7..−0.9 ms GPU in daylight**, and the pictures of section 12 say the fallback geometry is not distinguishable at 15-40 m. The five cars are part of it only when one is near.
- **The bigger number in the counters:** `VSM/DYNAMIC_INVALIDATED_PAGES` **539 of ~558 requested pages every frame** (`STATIC_CACHED_PAGES` 545, `DYNAMIC_CACHED_PAGES` 19, `NUM_PAGES_TO_CLEAR` 448): the dynamic layer of nearly every shadow page is thrown away each frame, which is why `ShadowDepths` is 1.4-1.8 ms with a static sun and ~4,500 non-Nanite instances drawn into the shadow map per frame (`NON_NANITE_INSTANCES_DRAWN`) out of 402,000. The suspects are the moving things spread over the whole clipmap: the far-traffic instances (hundreds of vehicles, transforms updated 20× a second, each update invalidating its pages) and the tier-A vehicles. An upper bound is being measured with the engine's debug switch that skips dynamic invalidations (`runs/VD`, 17.2; wrong shadows, measurement only); the proper change, if it pays, is **far-traffic instances not casting virtual-shadow-map shadows** (their shadows are sub-pixel beyond the near tier) — a traffic-code change (`HtsTrafficMidFarActor`), look to be checked with pictures, not done here.

**14.8 Traffic's fix confirmed in a package (07:00; head's order).** Traffic committed 0f57665e0 ("the world step no longer grows with the map"); the game exe of HEAD 0f57665e0 (which includes 9b707872b) was built in the private copy and swapped into a copy of the HEAD package (`Packaged\Win64Dev_r3t`, exe f7ee4d7b…), then the two Kumaon night drives and the corridor run (`runs/R3T`):

| Drive (Kumaon, with traffic) | core step, every `Hts.Traffic.Cost` line of the run | waiting for the worker | game thread (mean) | `UI` | vehicles |
|---|---|---|---|---|---|
| highway_night | **2.03-3.66 ms** (14 lines; was 19.1-26.4 on R3 / R3Q) | 0.000-0.004 ms (was 3.8-5.9 on R3F) | **4.94 ms** (R3 16.46, R3F 6.87, package N 5.22-5.34) | 0.72 | 319-328, 16-26 tier-A |
| hairpin_night | **2.62-3.86 ms** | 0.000-0.011 | **4.04 ms** (R3 17.01, R3F 8.43, N 4.82-4.99) | 0.75 | 330, 31 tier-A |

- Both regressions of section 14 are gone in one package: the HUD no longer waits (9b707872b) and the step is back near package N's 1.8-2.3 ms (0f57665e0); HEAD's game thread now sits at or under bae8c4417's. The hairpin_night run even came out at 14.4 ms frames / 69.5 fps with the GPU free (a 15-core commandlet ran beside it), the first HEAD number of the night worth reading against N's 71-75.
- **Corridor:** `corridor_static` (the AlmoraRanikhet map, parked) starts no traffic — no `Hts.Traffic.Cost` line in its log and no capture — so the corridor half of the head's request has no number from this harness; a corridor *drive* with traffic would need its own args (none exist yet).

**17.2 The dynamic invalidations' upper bound (`runs/VD`, package N, hairpin_dusk, `r.Shadow.Virtual.Cache.DebugSkipDynamicPageInvalidation` 0/1 every 2 s; 1 = the dynamic layer never re-rendered, so shadows go stale — a measurement, never a setting):** −0.34 ms frame / **−0.32 ms GPU** (sd 0.09 over 25 pairs; `ShadowDepths` 1.60 → 1.36 ms; `DYNAMIC_INVALIDATED_PAGES` 529 → 0, `NUM_PAGES_TO_CLEAR` 422 → 0, non-Nanite instances drawn into the shadow map 3,683 → 3,154). So the 530 invalidated pages a frame cost **at most 0.3 ms**: the far-traffic shadow-casting change would return no more than that, under the head's 0.3 ms bar → **leave it**. What remains of `ShadowDepths` (1.36 ms) with everything cached is the clipmap's own work as the truck drives on: new pages at the frontier, merges and HZB.

**17.3 What section 17 leaves:** one lever with a measured gain and no measured visual cost — **today's 125 Nanite meshes rendered as classic meshes with LODs** (−0.7..−0.9 ms GPU whenever the sun casts shadows: the Nanite shadow pipeline's fixed cost, 17.1), which is a content change for the landmark / toll / fuel-station / village / vehicle owners with proper LOD chains, not `r.Nanite 0`; its pictures at 15-40 m are in section 12, close range unchecked. The moving-sun question is moot for the presets (clock frozen) and open for free play.
