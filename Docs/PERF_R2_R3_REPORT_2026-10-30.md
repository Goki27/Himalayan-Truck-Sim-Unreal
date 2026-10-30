# R2 (render thread) and R3 (editor background load): packaged measurements, 30 Oct 2026

Measurement only. No project code or config was changed, no scopes were added, nothing was disabled, and nothing was committed.

**Labels:**
- **N**: the new package `Packaged\Win64Dev_r2` (main HEAD `bae8c4417` + current content).
- **C**: the 29 Oct exe C package `Packaged\Win64Dev_r1fix` (R1 fix), unchanged.

Every frame number names its statistic. "Clean" means no foreign process ran during the run; see section 2.

**Config scope:** HEAD commits Lumen hardware ray tracing ON. These numbers come from the on-disk (skip-worktree) config with `r.Lumen.HardwareRayTracing=False` and `r.Streaming.PoolSize=3500`, the same as the A/B/C packages. So they describe the producer's local setup, not a build made from git. A run with HWRT on is **Not tested**.

## Summary for the producer

**What costs the frame time today.**
- **The GPU is the limit, not the render thread.**
  - In every run the render-thread time equals the GPU time plus 1-1.5 ms.
  - In the trace, the render thread spends **~4.2 ms per frame waiting** for the GPU's occlusion-query results (`WaitForVisibilityTasks` → `GPUBound_WaitingForGPUForOcclusionQueries`).
  - The GPU runs at 86-88 % utilisation.
- **The GPU is power-limited.** This laptop shares one power budget between CPU and GPU:
  - With the CPU at ~3.9 GHz, the GPU gets ~65 W and the game runs ~66 fps (hairpin noon).
  - With the CPU at 3.1-3.4 GHz, the GPU gets ~90 W and the game runs ~78 fps.
  - Across 39 runs the correlation of CPU clock with GPU power is −0.52, and of GPU power with GPU time −0.62.
- **The biggest GPU costs** (highway night, clean trace, ms per frame):

  | Cost | ms per frame | Where |
  |---|---|---|
  | Lumen, total | ~7-8 | |
  | Lumen screen-probe gather | 4.7 | async compute |
  | Lumen diffuse/AO | 1.6 | graphics |
  | Lumen reflections | 0.6 | graphics |
  | Lumen radiosity | 0.6 | async |
  | Non-Nanite base-pass draws | 2.2 | graphics |
  | Contrast Adaptive Shading (VRS) image | 2.0 | async |
  | TSR | 1.8 | graphics |
  | MegaLights | 1.5 | graphics |
  | Nanite (DrawGeometry 0.79 incl. VisBuffer, NaniteBasePass 0.24, EmitDepth 0.10) | ~1.1 | graphics |

- **The idle open editor (R3) costs nothing measurable, but only 2 clean runs back this.** Exe C with the editor closed today ran 68.6 fps (hairpin_dusk) and 78.7 fps (hairpin_night), inside the 29 Oct range with the editor open but idle (62.8-78.0). The 28 Oct baseline's low numbers came with a *busy* editor (3.8 cores) and a 1.3 GHz CPU; that state was not reproduced, so its exact attribution stays unresolved.

**Three biggest candidate fixes.** None was tried; all are measurement-based proposals. The gains are ESTIMATES and need A/B frames.

1. **Lumen GI settings** (~7-8 ms of GPU work per frame across graphics and async compute).
   - Tune the screen-probe gather, radiance cache and reflection quality, one cvar at a time, with A/B frames.
   - Expected gain: 1-3 ms GPU per frame.
   - **Visual risk: medium** (GI noise, softer bounce light, reflection quality). Needs the producer's eye.
2. **The remaining non-Nanite instanced meshes (HISM) and the per-frame mesh-draw-command re-caching.**
   - The cost: 2.2 ms GPU base pass; on the worker CPUs ~4 ms of draw recording, 1.6 ms of mesh-draw-command re-caching and 1.2 ms of HISM dynamic gathering per frame; plus the occlusion queries the render thread waits on.
   - The fix: convert those meshes to Nanite (foliage and masked materials included), and find what invalidates ~100 cached primitives every frame.
   - Expected gain: 1-2 ms GPU plus several ms of worker CPU. The CPU saving also leaves more of the shared power budget to the GPU (inferred, not measured).
   - **Visual risk: low** for opaque meshes (same geometry); **medium** for masked foliage.
3. **TSR history resolution and VRS.**
   - `r.TSR.History.ScreenPercentage` is 200: TSR costs 1.8 ms, and 100 % history would save an estimated 0.5-0.9 ms.
   - Contrast Adaptive Shading spends 2.0 ms of async compute per frame; an A/B with it off would show whether it pays.
   - **Visual risk:** medium for the TSR history (motion sharpness); none to slightly positive for VRS off, though the shading cost may rise.

**Lower priority while the GPU limits.** The canvas HUD costs 1.3 ms of render thread per frame (`DispatchCanvasRenderCommands`, ~100 buffer creations per frame). It only matters once the GPU is no longer the limit. Visual risk: none if the look is kept.

**What could not be completed.**
- Other sessions' builds, commandlets, test runners and git-lfs ran during 13 of the first 19 runs. Later runs hit a private editor and `cl` compiles too.
- The lock was lost once (16:34), see section 2.
- Not measured cleanly: C on the three highway drives, N on hairpin_night, and the hairpin_dusk Insights trace. See section 2 for what exists.

## 1. Package (Packaged\Win64Dev_r2)

- **Command:** UAT `BuildCookRun` with `-build -cook -map=/Game/HimalayanTruckSim/Maps/Kumaon+/Game/HimalayanTruckSim/Maps/Corridor/AlmoraRanikhet -stage -pak -archive`, Development Win64. The full command line is in `pkg_r2.bat`. `-skipbuildeditor` was dropped because the editor was closed, so the editor target was rebuilt too.
- **Log:** `pkg_r2.log`. UAT exit 0. Build: Succeeded. 13,804 packages cooked.
- **Cook errors:** only the 2 known MovieRenderPipeline UI blueprints, the same 2 as in the 28 Oct cook.
- **Code:** HEAD `bae8c4417` (`head_at_package.txt`). The worktree equals HEAD apart from line endings and the editor-only file `HtsImportAssetsCommand.cpp`, which is not in the game.
- **Config:** the on-disk `Config/DefaultEngine.ini`, which is skip-worktree. It differs from HEAD in two functional lines, `r.Lumen.HardwareRayTracing=False` and `r.Streaming.PoolSize=3500`. These are the values the A/B/C packages ran with (verified in their game.logs: HWRT 0, pool 3500), so the packages are comparable. HEAD's committed config would switch Lumen hardware ray tracing on; it was not packaged.
- **Manifest:** `manifests/package_Win64Dev_r2.sha256`, 63 files, the same file list as the A/B/C packages.
  - exe `2dde3839ce406831e7ba5805391066517913cb1fe349eca70de61fe931925ff5`
  - pdb `2aef7cf1…7325`
  - pak `74cad299…7593`, ucas `44130b46…0454`, utoc `377f6699…ddad`
  - global.ucas/utoc identical to C's
- **Package difference from C:** pak/ucas/utoc and the exe differ, because the code and the Kumaon content changed since 29 Oct (rb13 road re-bake, the corridor map, sky/grip/traffic code).
- Classification: **Packaged build tested** (it runs all six drives and the corridor map).

## 2. Method and data quality

- **Runner:** `run_r2.sh`, the same exe arguments, samplers, six drive args and CsvProfiler window (script 20-120 s) as the baseline and r1fix. Quiet check `quiet.sh` before each run: GPU < 15 %, editor < 1 core, total CPU < 25 %, **AC**.
- **Editor:** the main editor was **closed** for the whole block, closed by the head at 14:18.
- **Order:** C and N interleaved per drive.
- **Contamination check** (`foreign.sh`), applied after the runs:
  - First, typeperf process means (≥ 0.3 core). It misses processes that start after typeperf.
  - From 16:34, also a 5-s tasklist poll per run.
  - First pass (14:27-15:37): **13 of 19 runs contaminated** (`cl`, `dotnet`, `UnrealEditor-Cmd`, `hts_core_tests_asan_p3`, `git`/`git-lfs`, `python`).
  - Quiet pass (15:41-): 5 clean runs.
  - At 16:22 another session's private editor (env_gap, `HtsDevInfra`) started during a run. That run was set aside by hand: typeperf had missed it.
  - Later runs were rejected by the poll for `cl.exe`, `UnrealEditor.exe`, `hts_core_tests_release_p3` and `git-lfs`.
- **Lock:** held as perf-r2 from 14:20. Lost at 16:34: r1to1 and then sky took it over as stale, even though my keepalive process was still running (cause unexplained). Retaken at 16:50, now refreshed before every run.
- **Every run kept, clean or not:** `runs/<tag>/` with `meta.txt` (quiet values, foreign check), `<run>.csv`, `.sys.csv`, `.smi.csv`. The first-pass tables are in `runs/r2_runs.csv`.

**Clean runs used for conclusions** (statistics as in `ab_metrics.ps1`: average fps = frames / Σ frame time; 0.1 % low = 1000 / mean of the worst 0.1 % of frames; max = worst single frame in the capture window):

| drive | exe | tag | avg fps | median ms | p99 ms | 1 % low fps | 0.1 % low fps | max frame ms (worst single frame in the window) | frames > 50 ms | game ms (mean) | render ms (mean) | GPU ms (mean) | CPU clock / GPU power (means) | check |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| hairpin_noon | C | QC | 67.8 | 15.7 | 18.6 | 53.9 | 26.5 | 69 | 1 | 4.6 | 14.4 | 13.3 | 3952 MHz / 68 W | **BUSY** (15:42-15:45: env-gap Blender window and a road-real-scale git commit at 15:41:17) |
| hairpin_noon | C | R3C2 | 66.3 | 15.8 | 18.9 | 53 | 30.3 | 39 | 0 | 4.7 | 14.6 | 13.6 | 3892 MHz / 67 W | **BUSY** (15:12-15:15: env-gap headless Blender runs 15:05-15:45, reported by the head) |
| hairpin_dusk | C | QC | 68.6 | 15.8 | 18.4 | 54.4 | 31 | 42 | 0 | 4.5 | 14 | 13.2 | 3823 MHz / 71 W | **clean** (15:52-15:54) |
| hairpin_night | C | QC | 78.7 | 13.5 | 15.8 | 63.5 | 29.7 | 64 | 1 | 4.3 | 12.3 | 11.2 | 3876 MHz / 69 W | **clean** (15:55-15:58) |
| hairpin_noon | N | QN | 66.7 | 15.6 | 18.4 | 54.4 | 30.9 | 43 | 0 | 4.6 | 14.6 | 13.6 | 3882 MHz / 66 W | clean (15:45:17-15:48:09; the capture starts ~15:45:50, the head measured quiet from ~15:46: borderline) |
| hairpin_dusk | N | QN | 65.7 | 16.1 | 18.7 | 53.4 | 25.9 | 73 | 1 | 4.5 | 14.8 | 13.7 | 3842 MHz / 69 W | **clean** (15:48-15:51) |
| highway_noon | N | R3N1 | 52.8 | 18.3 | 33.7 | 29.7 | 18.3 | 68 | 3 | 9.2 | 18.9 | 10.5 | 2253 MHz / 79 W | typeperf clean (14:51-14:54), SUSPECT: CPU 2253 MHz, 56 % total CPU |
| highway_dusk | N | R3N1 | 59 | 16.8 | 24.6 | 40.6 | 31.9 | 35 | 0 | 4.6 | 16.9 | 15.4 | 3918 MHz / 62 W | **clean** (15:01-15:04, before the Blender window) |
| highway_night | N | R3N1 | 74.9 | 13.6 | 18.1 | 55.2 | 13.4 | 115 | 9 | 5.4 | 13.3 | 11.7 | 3777 MHz / 64 W | **BUSY** (15:05-15:07: env-gap Blender window) |
| highway_night | N | TRN | 74.5 | 13.7 | 17 | 58.8 | 33.4 | 43 | 0 | 5.3 | 13.4 | 11.8 | 3764 MHz / 64 W | **BUSY** (15:31-15:34: env-gap Blender window); Insights trace on (overhead) |
| corridor_static | N | COR | 207.2 | 4.7 | 9.5 | 105.2 | 74.8 | 31 | 0 | 2.1 | 4.8 | 3.7 | 3612 MHz / 77 W | **BUSY** (15:35-15:37: env-gap Blender window, git commit 15:36:37); bare terrain, not representative |

Labels follow the head's later report of other sessions' work (env-gap headless Blender test/export runs 15:05-15:45, road-real-scale git commits 15:36:37 / 15:39:00 / 15:41:17): runs overlapping those windows are **BUSY**. **5 runs remain clean** (C hairpin_dusk, C hairpin_night, N hairpin_noon (borderline), N hairpin_dusk, N highway_dusk). The typeperf check itself only saw processes present when the sampler started; the 5-s process poll that also catches processes starting during a run existed only from 16:34 (every later run failed it). So a short foreign process inside these runs cannot be excluded. The power-coupling evidence (section 4.5) and the R3 verdict hold within that limit.

## 3. R3: the editor's background load

| Drive | C, 29 Oct, editor open but idle (8-22 % of a core); average fps per run | C, today, editor closed, clean; average fps per run |
|---|---|---|
| hairpin_noon | 67.7, 68.3, 65.7, 71.4, 66.5, 73.0 | not measured cleanly (67.8 and 66.3 ran in the busy window) |
| hairpin_dusk | 66.8, 62.8 | 68.6 |
| hairpin_night | 78.0, 77.7 | 78.7 |
| highway noon / dusk / night | 70.6 / 64.1 / 80.5 (session 1); 72.1, 71.9, 72.6 / 67.1 / 82.4 (session 2) | not measured cleanly |

**Verdict:**
- **An open but idle editor costs nothing measurable, on the evidence of only TWO clean runs** (C hairpin_dusk 68.6 fps, hairpin_night 78.7 fps). Both lie inside or at the top of the 29 Oct range. Too few for a firm verdict; the follow-up runs (section 7) add C hairpin_noon and the three highway drives.
- The run-to-run spread on the same drive (about 66-80 fps) comes from the **CPU/GPU power split** (section 4.4), not from the editor.
- **Not reproduced:** the 28 Oct baseline, where the editor was *busy* (3.8 cores) and the CPU ran at 1.3 GHz. Its attribution stays **unresolved**.
- Classification: **Packaged build tested.**

## 4. R2: where the frame goes

**Source:** the Insights trace `runs/TRN/highway_night/trace.utrace`. **Caveat:** it ran 15:31-15:34, inside the env-gap headless-Blender window (BUSY by the head's report; typeperf saw no foreign process ≥ 0.3 core in it). A repeat trace is in the follow-up runs. (N, highway_night, `-trace=cpu,gpu,frame,task,counters,log,bookmark -statnamedevents`).
- **Window:** trace time 60-90 s, inside the drive, before the diagnostic console commands; 2,184 rendering frames.
- **Exports:** `insights/hn_*.csv`. Aggregators: `rt_breakdown.ps1` and `rt_breakdown_parent.ps1` (one thread; exclusive = duration minus its children), `worker_breakdown.ps1` (all worker threads).
- **Units:** ms per rendered frame; per-run means over the 30 s window (statistic: mean).
- **The same run's CsvProfiler numbers:** 74.5 fps average, render thread 13.4 ms, GPU 11.8 ms, game thread 5.3 ms.

### 4.1 Render thread (`RenderThread 0`): 13.7 ms per frame of wall time, including waits

| Item | incl. ms/frame | excl. ms/frame | Belongs to |
|---|---|---|---|
| InitViews → visibility → **WaitForVisibilityTasks** | 4.32 | 4.16 (wait) | visibility. On the workers the wait is `OcclusionCullPipe` → **`GPUBound_WaitingForGPUForOcclusionQueries`** (~4.3 ms/frame): hardware occlusion-query readback, i.e. the GPU limit showing on the render thread |
| RenderGraphExecute (RDG) | 2.95 | 0.07 | pass setup/execute; incl. CollectResources 0.94 and AllocateTransientResources 0.65 |
| **DispatchCanvasRenderCommands** | 1.31 | 0.09 (+0.98 `Execute`, `CreateBuffer` ~100×/frame) | **canvas**: the game's HUD, minimap and gauges, plus `stat unit` text |
| UpdatePrimitive / UpdateAllPrimitiveSceneInfos | 0.68 / 0.64 | 0.15 | primitive scene updates (moving and changing primitives) |
| Nanite::DrawGeometry / InitNaniteRaster | 0.55 / 0.48 | 0.05 | Nanite |
| DiffuseIndirectAndAO / UpdateLumenScene | 0.61 / 0.43 | 0.04 | Lumen |
| RenderLighting (MegaLights setup 0.31 excl.) | 0.53 | | MegaLights / lights |
| LumenScreenProbeGather / LumenReflections (setup) | 0.40 / 0.14 | | Lumen |
| FTaskBase waits | | 0.47 | other task waits |

The render thread's own work is about **13.7 − 4.2 (occlusion wait) ≈ 9.5 ms per frame**, at 74.5 fps average in this run. Classification: **Packaged build tested** (trace).

### 4.2 GPU graphics queue (`GPU0-Graphics0`), ms per frame

| Pass | excl. | incl. | Belongs to |
|---|---|---|---|
| BasePass → **ParallelDraw** | 2.16 | 2.16 | **non-Nanite meshes** (instanced/HISM, skeletal, procedural) |
| **TemporalSuperResolution** | 1.77 | 1.77 | **TSR** (history 200 %) |
| **MegaLights** | 1.46 | 1.46 | **MegaLights** (night headlights and lamps) |
| DiffuseIndirectAndAO | 0.96 | 1.56 | **Lumen** GI (graphics part) |
| LumenReflections | 0.61 | 0.61 | **Lumen** reflections |
| Nanite VisBuffer / DrawGeometry / cluster cull | | 0.65 / 0.79 / 0.33 | **Nanite** |
| RayTracingDynamicGeometry (Build 0.42) + RayTracingScene 0.25 | | 0.74 | ray-tracing scene for hardware RT (MegaLights shadows; Lumen HWRT is off) |
| Global distance field update | | 0.47 | Lumen software tracing (distance fields) |
| PostProcessing (incl. TSR) | | 2.27 | post |
| Translucency + translucent volume | | 0.35 | translucency |
| VolumetricCloud | 0.09 | | sky |

### 4.3 GPU async compute (`GPU0-Compute0`): overlaps the graphics queue

| Pass | incl. ms/frame | Belongs to |
|---|---|---|
| **LumenScreenProbeGather** (incl. UpdateWorldRadianceCaches 1.05) | 4.69 | **Lumen** |
| **ContrastAdaptiveShading** (PrepareImageBasedVRS) | 1.99 | **VRS** shading-rate image |
| Radiosity | 0.59 | Lumen |
| RayTracingDynamicGeometryUpdate | 0.54 | RT |
| TranslucencyVolumeLighting | 0.49 | translucency lighting |
| FXSystemPreRender | 0.48 | Niagara (exhaust, smoke, rain) |

### 4.4 Worker threads (60-66 s, 435 frames; CPU ms per frame summed over all workers)

| Item | ms/frame | Belongs to |
|---|---|---|
| ParallelDraw (base-pass recording) | 4.0 (background) + 0.35 (foreground) | **non-Nanite meshes** |
| FPrimitiveSceneInfo_CacheMeshDrawCommand | 1.37 + 0.21 | mesh draw commands **re-cached every frame** (something invalidates ~100 primitives per frame) |
| GenerateDynamicMeshDrawCommands | 1.07 + 0.70 | dynamic meshes |
| GatherDynamicMeshElements → HISM GetDynamicMeshElement | ~1.2 | **HISM** (non-Nanite instanced meshes, ~147 proxies per frame) |
| Async audio decode (procedural) | 0.62 + 0.20 | audio |
| Chaos acceleration structure | 0.46 | physics |
| OcclusionCullPipe → waiting for GPU occlusion queries | ~4.3 (wait) | the render thread's visibility wait (section 4.1) |

### 4.5 The power coupling: why the render thread "costs" what the GPU costs

- **The data:** 39 runs of 29 Oct and 30 Oct (per-run CPU clock and GPU power: `runs/clock_power.txt`; metrics: `runs/r2_runs.csv`, `runs/r2_quiet_runs.csv`, `../r1fix/runs/final_runs.csv`):
  - corr(CPU clock, GPU power) = −0.52
  - corr(GPU power, GPU ms) = −0.62
  - corr(CPU clock, GPU ms) = +0.54
- **Same drive, hairpin_noon:**

  | Run | CPU clock | GPU power | GPU time | Average fps |
  |---|---|---|---|---|
  | R3N1 | 3145 MHz | 91 W | 11.1 ms | 79.8 |
  | R3C1 | 3447 MHz | 87 W | 11.3 ms | 77.1 |
  | QC | 3952 MHz | 68 W | 13.3 ms | 67.8 |
  | QN | 3882 MHz | 66 W | 13.6 ms | 66.7 |

- **Reading:** the laptop gives the CPU more of the shared budget when it boosts, and the GPU, which limits the frame, loses clock.
- Classification: **Packaged build tested** (measured correlation). The mechanism (shared power budget / dynamic boost) is **inferred, not measured** (no power-management telemetry).

## 5. Corridor baseline: **bare terrain, not representative**

- **Run:** `/Game/HimalayanTruckSim/Maps/Corridor/AlmoraRanikhet`, cooked into the same package with no config change (`-map=` on the command line only). One static run with the engine's default pawn at the map's player start (the map sets no game mode), same scalability, capture window script 20-80 s.
- **Not entirely bare at runtime:** the game's weather subsystem spawned its sky/weather actor itself (`LogHtsWeather: no sky and weather actor in the level: spawned ...`).
- **Result (clean):** 207.2 fps average, median 4.7 ms, p99 9.5 ms, 0.1 % low 74.8 fps, max frame 31 ms; GPU 3.7 ms, render thread 4.8 ms, game thread 2.1 ms.
- **No screenshots:** the screenshot hook belongs to the truck pawn, so the camera view is not recorded.
- Classification: **Packaged build tested**, labelled **bare terrain, not representative**.

## 6. Claim classification

| Claim | Class |
|---|---|
| Package Win64Dev_r2 built and cooked from HEAD bae8c4417 (+ on-disk config) | Compiled; Packaged build tested |
| Corridor map cooks without a config change and runs | Packaged build tested |
| Idle open editor costs no measurable frame time (R3) | Packaged build tested (only 2 clean runs: C hairpin_dusk and hairpin_night) |
| Highway drives with the editor closed (C) | **Not tested** (no clean run) |
| 28 Oct baseline gap = busy editor + 1.3 GHz CPU | Known limitation / unresolved (not reproduced) |
| The render thread waits ~4.2 ms/frame for GPU occlusion queries | Packaged build tested (1 trace, highway_night, in a BUSY window; repeat pending) |
| GPU per-pass table (section 4.2-4.3) | Packaged build tested (1 trace in a BUSY window; repeat pending) |
| hairpin_dusk trace | **Not tested** (the run was contaminated by a commandlet; no clean repeat), so the R2 tables rest on ONE drive (highway_night) |
| Laptop CPU/GPU power coupling limits the frame | Packaged build tested (correlation); mechanism inferred |
| The three candidate fixes and their gains | **Not tested** (proposals; gains are estimates) |
| Canvas HUD 1.3 ms on the render thread | Packaged build tested (trace) |
| Mesh draw commands re-cached every frame (~1.6 ms of worker CPU) | Packaged build tested (trace); the cause is **not tested** |
| A package built from git with HEAD's committed config (Lumen HWRT on) | **Not tested** |

## 7. Follow-up runs (running now under the head's rules, results added as an update)

**Rules:**
- Wait up to 20 min for a quiet machine.
- Take the editor lock only if it is free; packaged runs do not need it.
- Allow at most one retry. A run still disturbed on the retry is kept and labelled **machine busy**, with its foreign load recorded in `runs/labels_r2d.txt`.

**Schedule:** `sched_r2d.sh`, tags FC (exe C) / FN (N) / FT (traces) / FCOR.

| Run | What it adds |
|---|---|
| FC hairpin_noon | a clean C point on the drive with the most 29 Oct repeats (R3) |
| FN hairpin_night | N vs C at night (N looked slower there, but in a contaminated run) |
| FC highway_noon / dusk / night | R3 on the highway drives (no clean C highway run yet) |
| FN highway_noon / night | clean N highway points (noon was suspect, night in a busy window) |
| FT highway_night (trace) | a repeat of the R2 trace outside a busy window |
| FT hairpin_dusk (trace) | a second drive for the R2 tables |
| FCOR corridor_static | a corridor run outside a busy window |
## 8. Files

- `pkg_r2.bat`, `pkg_r2.log`, `head_at_package.txt`, `manifests/package_Win64Dev_r2.sha256`.
- `run_r2.sh`, `sched_r2.sh`, `sched_r2b.sh`, `sched_r2c.sh`, `foreign.sh` (+ `../r1fix/quiet.sh`, `../r1fix/ab_metrics.ps1`), `r2_table.ps1`.
- `runs/<tag>/` (R3C1, R3N1, R3C2, R3N2, QC, QN, TRN, TRN2, COR; set-aside runs in `X_*`), `runs/r2_runs.csv`, `runs/r2_quiet_runs.csv`.
- `args/` (six drives + `corridor_static.json`).
- `insights/hn_frames.csv`, `hn_rt.csv` (+ `hn_rt_timers.csv`), `hn_gpu.csv` (+ `hn_gpu_timers*.csv`), `hn_workers.csv` (+ `hn_fg_timers.csv`, `hn_bg_timers.csv`).
- Scripts: `rt_breakdown.ps1`, `rt_breakdown_parent.ps1`, `worker_breakdown.ps1`.
