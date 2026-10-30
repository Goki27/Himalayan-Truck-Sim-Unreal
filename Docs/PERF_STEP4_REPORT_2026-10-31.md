# Step 4 optimization results (30 Oct 2026, evening): measured, one change at a time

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