# Performance investigation report (14 points), 29 Oct 2026

Required by `claude_temp/perf/INVESTIGATION_DIRECTIVE_2026-10-28.md` section G, under `Docs/MASTER_DIRECTIVE_2026-10-28.md`. **Analysis only: no project setting, code, asset or rendering change was made.** Nothing below is authorised as an optimisation; the producer decides after reading it. An independent fact-check of a first draft against the evidence was done; its valid corrections are included.

## The answer in one paragraph

The periodic freeze is found. Every ~1.5 s the game thread spends 290-580 ms inside one engine scope, `Tick_Core`, which runs our `UHtsInputDevices::Tick`. That tick re-scans for steering wheels every 1.5 s (`Source/HimalayanTruckSim/Input/HtsInputDevices.cpp:283`, `NextRefresh = Now + 1.5; RefreshDevices();`) by calling `IDirectInput8::EnumDevices` (`HtsDirectInput.cpp:197`). On this laptop that Windows call alone takes 147-192 ms even with no controller attached. The freeze costs 19-27 % of all frame time in PIE, Standalone and the packaged build alike, and it is why the 1 % lows are ~2.5-3 fps.

Removing it is a small input-code change with no visual effect. By estimate it would lift the packaged build from 26-40 fps to about 35-52 fps, and its 1 % lows from ~2.6 fps to about 19-36 fps. That is still short of 60 fps. Outside the stall frames the game thread already fits the 16.7 ms budget (10.5-15.8 ms), but the render thread takes 20-29 ms per frame, as long as the whole frame. **The render thread is the next limit.** The editor running in the background during every measurement, and low average CPU clocks, also compete for the CPU; their cost is not isolated yet.

## Reproducibility header

| Item | Value |
|---|---|
| Captures analysed | Pass 2 "PRE-ROAD-REBAKE PERFORMANCE BASELINE", 29 Oct 00:48-03:57 IST (`Docs/PERFORMANCE.md` B) |
| Source at capture | idle control and PIE pair: HEAD `63a93bb4b`; Standalone, packaged and soak: `a55e3ed8e` per their `meta.txt` (the difference between the two is docs only); dirty: `Plugins/HtsWorldGen/.../HtsImportAssetsCommand.cpp` (editor-only) |
| Binaries | editor `UnrealEditor-HimalayanTruckSim.dll` sha256 d6088f9e... (28 Oct 22:10); packaged `HimalayanTruckSim.exe` sha256 b7d374c4... (21:37) |
| Repository at analysis | HEAD `238e1957c` (docs only since the captures) |
| Engine | UE 5.8.3, CL 58210709 |
| Machine | Dell Pro Max 16 Plus, Core Ultra 9 285HX (24 cores, nominal 2.8 GHz), 128 GB RAM, RTX PRO 4000 Blackwell Laptop 16 GB (driver 573.49), Windows 11 25H2, AC power, Balanced plan |
| Settings | 1920x1080 windowed, Epic (sg.* 3, resolution quality 100), TSR history 200 %, Lumen software RT, r.RayTracing 1, MegaLights, VSM, vsync off, no frame cap |
| Analysis tools | Unreal Insights 5.8 headless exports (`claude_temp/perf/report_2026-10-29/ins.ps1`); `claude_temp/perf/analyze2.py` (render-perf's per-run tables); `thread_breakdown.ps1` and `without_stalls.ps1` (both self-tested on hand-made inputs); `di_enum_probe/di_enum_probe.cpp` (standalone DirectInput timing probe, not part of the game) |
| Evidence | `claude_temp/perf/baseline_2026-10-28/` (captures) and `claude_temp/perf/report_2026-10-29/` (exports, probe output, breakdowns) |

Labels: **MEASURED** = from a capture, trace or log; **ESTIMATE** = computed from measured data under a stated assumption; **HYPOTHESIS** = not proven. Units: CsvProfiler and Windows counters report MB, nvidia-smi reports MiB; values are copied as each tool reports them.

## 1. Idle-editor CPU

- MEASURED (idle control `idle_editor_control/ctrl1`, 150 s, PIE stopped, no build processes): the whole machine was 72 % busy (17.3 of 24 logical cores). The editor process alone used 4.77 cores on average (6.08 max): this is the "six cores" figure. Kernel (`System`) used 3.33 cores, security software (Defender, Defender for Endpoint, DLP, CrowdStrike service) ~1.4 cores. ~3 cores are not attributed to any process: interrupt/DPC time is a HYPOTHESIS, it was not sampled.
- MEASURED (Insights trace of the idle editor, `report_2026-10-29/trace_idle/`): the "idle" editor renders the Kumaon level continuously, at 34.6 fps (2,792 full scene renders in 80.6 s, one per editor frame). It runs Lumen, ray tracing and VSM, plus Slate painting, a landscape subsystem tick (11 s of CPU in 80 s) and editor Mass processing. The GPU sits at 33 % utilisation and 67 W with nothing playing, and the editor process holds 11.9 GB of dedicated VRAM (Windows counter).
- Conclusion: the idle CPU and GPU load is the realtime level viewport plus editor subsystems, not a fault in the game.
- Not done: a labelled diagnostic control with the viewport non-realtime or the editor minimised. What the 3.3 kernel cores do is also open: CrowdStrike Falcon's kernel sensor is a HYPOTHESIS, and proving it needs elevated ETW tracing.

## 2. Per-process CPU during the runs

MEASURED (typeperf 1 Hz, per-run `analysis.txt`): in every Standalone, packaged and soak run the **main editor stayed open and used 2.9-3.8 cores** in the background, `System` 2.0-2.4 cores, Defender + Sense ~0.8 cores, and one `svchost` 0.6-1.0 cores in 4 of the 6 packaged runs. The Standalone game process (second `UnrealEditor` instance) used 5.7-6.4 cores where it was captured (3 of 6 runs). In PIE the editor process used 4.1-4.2 cores, `System` 3.0, one `svchost` 1.0.

Limitation: typeperf expands its process list when it starts, so the packaged game exe (and 3 Standalone game processes) started after the sampler and has no row.

## 3. Thread-level CPU

- CSV per-thread means over **normal frames only** (frames up to 250 ms; MEASURED, recomputed from the run CSVs):
  - packaged: game thread 10.5-14.3 ms, render thread about equal to the frame time (e.g. highway noon: frame 24.9, render 25.3, game 13.2, GPU 8.9; hairpin dusk: frame 28.6, render 28.7, game 14.3);
  - Standalone: game thread 14.5-15.8 ms; soak: 15.7 ms (render 23.7, frame 25.0).
  - The all-frame means in `PERFORMANCE.md` B (game thread 16-24 ms) include the stall frames, which add 6-8 ms to each mean (a stall frame's game thread is 328-399 ms).
- Traced PIE run (1080p, highway noon), normal frames: the game thread takes 44.6 ms per frame in the 15 s window analysed (40.6 ms over the whole traced run). The untraced twin's median frame is 34.8 ms, so tracing adds roughly 6-10 ms. The breakdown is in point 5.
- Render thread (PIE trace): `SceneRender` 21.2 ms per game frame, waits inside it included; most of the top-level task-wait time in the window falls inside the stall frames.
- RHI thread: `RHI_Translate` 10.9 ms per frame, the rest of its time waiting for work.
- Standalone and packaged have no trace, so the render thread's internal breakdown is unknown for them.
- Limitation: the idle control's busiest OS threads (tid 15056 at 68 % of a core, then 41140, 18812 ...) cannot be named. Insights uses its own thread ids, not OS thread ids, and context-switch tracing was refused without elevation.
- Method note: Insights' `ExportTimerStatistics` did not apply the `-threads=` filter in this setup (the game-thread and render-thread exports returned the same counts and times for the same timers). Per-thread numbers were therefore rebuilt from raw `ExportTimingEvents` rows, with exclusive time = duration minus children (`thread_breakdown.ps1`).

## 4. The stall events (all 73 of the traced run, not just 10)

| # | Frame (ms) | `Tick_Core` inside it (ms) | Rest of the frame (ms) |
|---|---|---|---|
| 1 | 339 | 300 | 39 |
| 2 | 362 | 308 | 54 |
| 3 | 358 | 319 | 39 |
| 4 | 344 | 301 | 43 |
| 5 | 350 | 314 | 35 |
| 6 | 342 | 302 | 40 |
| 7 | 352 | 316 | 36 |
| 8 | 340 | 300 | 40 |
| 9 | 363 | 322 | 41 |
| 10 | 345 | 304 | 41 |
| 11 | 340 | 307 | 34 |
| 12 | 627 | 583 | 44 |
| all 73 | median ~350 | 287-583, median 316 | median 40 |

The evidence chain (MEASURED unless marked):
1. In the traced PIE run, 73 of 73 frames over 250 ms contain one `Tick_Core` scope of 287-583 ms. The other 2,076 `Tick_Core` scopes take a median 0.38 ms (max 1.16 ms). The rest of each stall frame is a normal ~40 ms frame.
2. The stalls repeat every 1.500-1.540 s (median 1.517 s), which is the code's `NextRefresh = Now + 1.5` checked once per frame.
3. In UE 5.8, `Tick_Core` wraps only `FTSTicker::GetCoreTicker().Tick()` and `FThreadManager::Tick()` (`Engine/Source/Runtime/Launch/Private/LaunchEngineLoop.cpp:6102-6105`). Our code registers four core tickers:
   - input devices: refreshes every 1.5 s;
   - economy: its only 1.5 s check fires when the truck stands at a job destination, and the benchmark drives were scripted route drives outside a career;
   - UI: saves settings only when they changed;
   - a UI self-test ticker (`HtsUiSubsystem.cpp:1246`), part of a self-test mode.
   A search of `Source/` for a 1.5 s timer finds only the input refresh.
4. Timed alone on this laptop with the game's arguments (`DI8DEVCLASS_GAMECTRL`, `DIEDFL_ATTACHEDONLY`), `EnumDevices` takes 147-192 ms per call, median 166 ms over 20 runs, and returns 0 devices (`di_enum_probe/probe_run1.txt`). For context, an all-class enumeration on the same machine lists 15 devices (mouse, keyboard, I2C HID devices, a headset, Intel HID event filters) in 154-160 ms. That the cost scales with the device count is NOT shown.
5. Control: the idle editor has no game instance, so the input subsystem does not run; its trace has no frame over 73 ms.
6. The device code arrived on 27 Oct 23:52 (`f00f293cf`). The first capture showing the 1.5 s signature (pass 1, 28 Oct 19:18) is ~19 hours newer. No frame-time capture from before that commit exists to compare against.
7. Standalone and packaged show the same 65-67 frames over 250 ms per 100 s, at the same 1.5 s rhythm (packaged hitch times 1.7, 3.2, 4.7, 6.2 s ...). The input subsystem runs the same way in every mode.

**Classification:** CPU execution on the game thread inside our input code's device refresh. Whether the thread is running or blocked inside the Windows driver stack cannot be told without context-switch data.

**Confidence: high** that the input refresh causes the stalls (the trace, the exact period, the code, the probe timing and the idle control). It rests partly on elimination: no profiler scope exists inside `RefreshDevices`, so how the in-game 316 ms splits between `EnumDevices` and the rest of the function is NOT measured. The rest does almost nothing when no device is found. In game the scope takes ~2x the probe's 166 ms; HYPOTHESES: lower clocks and contention under game load (points 2 and 11), or the game window's DirectInput state. A scope inside `RefreshDevices` (instrumentation only) or the fix's own before/after run would settle it.

## 5. Game-thread breakdown (PIE)

MEASURED, traced PIE run, 250 normal frames in a 15 s window, mean 44.6 ms per frame (ms per frame, inclusive unless noted):

| Item | ms/frame | Note |
|---|---|---|
| `UWorld_Tick` | 15.5 | runs twice per frame in PIE (editor world + PIE world: 4,286 calls for 2,143 frames); 4.4 ms of it is exclusive, unnamed work. HYPOTHESIS: this includes our tickable subsystems (traffic, world state, toll, smoke, frame stats), which have no profiler scopes; traffic's own log reports 1.5-4.5 ms |
| `UMassEntityEditorSubsystem::Tick` | 8.4 | editor-only Mass processing; not in a packaged build |
| Slate tick and draw (editor UI + PIE window) | 9.2 + 3.0 | partly editor-only |
| Waiting on task-graph work (`FTaskBase::WaitImpl` 6.3 + `WaitForTasks` 4.3, exclusive) | 10.6 | the game thread blocked on parallel tasks |
| Landscape subsystem (grass) | 4.4 | `ULandscapeSubsystem::Tick` incl. `UpdateGrass` 0.9 |
| Texture streaming | 1.9 | `UpdateResourceStreaming` (of which `IncrementalUpdate` 1.65) |
| End-of-frame render updates | 1.7 | `SendAllEndOfFrameUpdates` |
| Viewport draw | 2.0 | |
| Our named actors: truck pawn / controller / sky / traffic lamps / exhaust smoke | 0.43 / 0.10 / 0.10 / 0.08 / 0.08 | small |
| `Tick_Core` in a normal frame | 0.40 | 343 ms in a stall frame |

Standalone and packaged run the game thread at 10.5-15.8 ms in normal frames (point 3), with no editor Mass and no editor Slate. Their per-function breakdown is NOT measured (no trace of those modes).

## 6. File I/O and asset streaming

MEASURED (PIE trace, 110 s): async loading 0.11 s in total (longest 6.2 ms); 18 package loads; World Partition streaming updates under 0.1 s in total; texture streaming 1.9 ms per frame. The texture streaming pool averaged 0.73-1.15 GB of its 3.5 GB (peaks up to 1.36 GB in the soak), never over budget. None of the 1,419 hitches of the clean captures (PIE pair, Standalone x6, packaged x6, soak) coincides with a streaming or loading log line.

Conclusion: loading and streaming do not cause the periodic stall; texture streaming is a small steady cost.

Limitation: the trace had no file or load-time channels. The Standalone log shows `AsyncLoading2 - ... Async Loading Thread: false` (loading runs on the game thread in the editor binary's `-game` mode): a HYPOTHESIS for the rare long frames of point 13 R5. Whether the packaged build has the loading thread on was not checked.

## 7. Garbage collection

MEASURED: PIE trace, 2 GC passes in 110 s, `ConditionalCollectGarbage` 0.24 s in total, longest 98.7 ms; incremental purge 0.025 s. In the run CSVs a GC event lies within ±0.5 s of 1-4 hitches per 100 s run (16 hitches in the soak). That is chance: the stalls already cover a quarter of the time.

Conclusion: GC is not a cause; one ~100 ms hitch every ~50 s is a minor item.

## 8. GPU vs CPU

MEASURED: GPU frame time is 7.7-11.3 ms mean in every mode. Normal frames take 18-29 ms (packaged medians), and the render thread's time matches the frame time. The GPU is not the limiter; the render thread is. Its CSV time includes waits, so how much is own work is not known without a packaged trace.

Per-pass GPU numbers exist only from pass 1 (3825x2180, labelled contaminated): ShadowDepths 1.7-2.1 ms, TSR 1.8, BasePass 1.1-1.5, MegaLights 0.4-1.3. A 1080p per-pass table is NOT yet produced.

## 9. GPU memory, reconciled (each kind kept separate)

| Kind | Value (MEASURED) |
|---|---|
| Game process dedicated VRAM (CsvProfiler GPU local) | packaged 3,912-5,041 MB mean (peaks 4,439-5,445); Standalone 4,162-5,473 (peaks up to 6,313); soak 5,206 mean, 6,547 peak; PIE 8,266-8,278 (editor process including the editor) |
| Editor process dedicated VRAM (Windows per-process counter) | 11.9 GB while idle; 6.0-9.1 GB while a Standalone/packaged game ran beside it; 13.8 GB during PIE |
| Whole GPU, all processes (nvidia-smi) | mean 9,108-13,856 MiB, max 12,243-15,739 MiB, of 16,303 MiB |
| Shared GPU memory of the game process | 215-857 MB |
| Texture streaming pool | means 0.73-1.15 GB, peaks up to 1.36 GB, of 3.5 GB (never over budget) |
| Render-target pool peak | 1,075-3,855 MB |

- The producer's "13 of 16 GB" reading is the whole-GPU kind. It includes the editor's 6-12 GB, which depends on what the editor has loaded; the game alone uses 4-6.5 GB.
- Soak trend: the game's VRAM rose +103 MB/min over 10 minutes (5.2 GB mean, 6.5 GB peak). That is possible growth; a longer soak is needed before any leak claim. RAM was flat (+6 MB/min).
- The whole-GPU memory rose +0.3 to +1.5 GiB/min within the 100 s runs (Standalone highest). The cause is not verified (start-up loading is a HYPOTHESIS).

## 10. PIE, Standalone and packaged Development (1920x1080, Epic)

| Mode | avg fps (measured) | 1 % low fps (measured) | time in frames > 250 ms | game / render / RHI / GPU ms, all frames | game ms, normal frames | avg fps without the stall (ESTIMATE) | 1 % low without the stall (ESTIMATE) |
|---|---|---|---|---|---|---|---|
| PIE highway noon, traced | 19.4 | 2.7 | 24.1 % | 51.5 / - / - / 9.6 | - | - | - |
| PIE highway noon, untraced | 23.8 | 3.3 | 19.0 % | 42.0 / - / - / 9.9 | - | 28.5 | 20.8 |
| Standalone x6 | 33.8-38.5 | 2.7-3.1 | 21.9-25.5 % | 20.3-21.9 / 20.4-22.6 / 8.2-10.5 / 7.7-9.7 | 14.5-15.8 | 42.5-49.0 | 29.4-35.7 |
| Packaged x6 | 26.3-39.8 | 2.4-2.7 | 24.4-26.6 % | 16.3-23.7 / 19.6-28.7 / 8.4-10.2 / 8.0-11.3 | 10.5-14.3 | 34.9-51.9 | 18.7-36.2 |
| Soak, Standalone, 610 s | 30.6 | 2.8 | 25.4 % | 22.9 / 23.7 / 9.8 / 9.3 | 15.7 | 40.1 | 27.0 |

- ESTIMATE method (`without_stalls.ps1`, output in `without_stalls_estimate.txt`): each frame over 250 ms is replaced by the run's median frame, and the rest of the frames are assumed unchanged. Per-run rows are in `Docs/PERFORMANCE.md` B; the measured columns reproduce those tables exactly.
- Packaged is not faster than Standalone in every scenario: at hairpin dusk it ran 26.3 fps vs 35.0 (render thread 28.7 ms vs 20.5). Unexplained.
- PIE is not representative of the game: normal PIE frames are ~35 ms vs 18-29 ms packaged, because of editor-only work (point 5).

## 11. Thermals and clocks

- CPU (MEASURED, typeperf): the machine was 65-81 % busy during play. Processor performance was 56-78 % of nominal; average actual frequency 1,245-1,859 MHz (nominal 2,800 MHz). This is an all-core average including parked and E-cores, so the clock of the game thread's own core is NOT known. Thermal-zone counters are empty on this machine. The power plan is Balanced, on AC.
- The only clock-vs-fps pair is the PIE twins: the traced run averaged 1,298 MHz and 19.4 fps; the untraced 1,859 MHz and 23.8 fps. Tracing also differs between them, so this does not isolate the clock effect.
- GPU (MEASURED, nvidia-smi): 62-73 °C mean, 49-89 W mean (peaks up to 190 W). The only throttle reason seen is the software power cap (mask `0x4`), active in 25-59 % of sampled seconds. No thermal throttle reason was seen.
- nvidia-smi's SM-clock readings (means ~190 MHz; in PIE the max is only 180-285 MHz) are implausible and are not used.
- Conclusion: no evidence of thermal throttling. Average CPU clocks are low; the cause is not established (HYPOTHESES: Balanced plan, background load, E-core scheduling).

## 12. Shader compilation

- MEASURED: 0 of the 1,419 hitches across all modes carry a shader tag (PSO misses on the hitch frame 0; no ShaderCompileWorker CPU in that second).
- Standalone runs (editor binary in `-game` mode) start 12 asynchronous `PathTracingMainRG` RTPSO compiles (31-114 s each) at launch. In all 6 runs they finish 11-30 s INTO the 100 s capture window. That is background CPU load in the first part of each Standalone capture, not a frame stall. The packaged build has no such compiles (path tracing is editor-only). This settles the "pending" question in `PERFORMANCE.md` B: the compiles do overlap the capture.
- The packaged build has no PSO cache, so first-use PSO compiles are possible in a player's first session (a separate hitch class). `PSOPrecache` work in PIE totals 0.58 s across threads.

## 13. Root causes, ranked by evidence

| Rank | Cause | Share of lost frame time | Confidence | Proposed fix (NOT done) | Visual risk | How to validate |
|---|---|---|---|---|---|---|
| R1 | Periodic DirectInput device enumeration on the game thread (`UHtsInputDevices::Tick` -> `RefreshDevices` -> `EnumDevices`, every 1.5 s) | 19-27 % of all frame time in every mode; every frame over 250 ms; the 1 % lows of ~3 fps | High (trace 73/73, code, period, probe, idle control); the split inside `RefreshDevices` not measured | Stop the timed re-scan on the game thread: enumerate once at start, then only on a Windows device-change notification (`WM_DEVICECHANGE` / `CM_Register_Notification`) or while the controls screen is open; or run the scan off the game thread with care for DirectInput's COM threading. Keep wheel hot-plug working. A test first: the core must not scan in a frame without a device-change event | None (input only) | Same 6 scenarios x 3 modes + soak: expect no periodic frames over 250 ms. Plug and unplug a wheel during play (needs hardware, H1) |
| R2 | Render thread after R1: 20-29 ms per normal frame in packaged/Standalone, equal to the frame time; 60 fps needs at most 16.7 ms. The game thread (10.5-15.8 ms) already fits | most of the remaining frame time | Medium (thread times measured; the render thread's breakdown in packaged is unknown) | Measure first: an Insights trace of the packaged exe (cpu, gpu, frame, task, counters) focused on the render thread; named scopes in our subsystems (instrumentation only). Any render-side change after that needs same-camera A/B frames | None for the measuring; later fixes may touch rendering | A per-function render-thread table for packaged frames |
| R3 | Measurement and play environment: the editor ran in the background in every Standalone/packaged run (2.9-3.8 cores, 6-9 GB VRAM, realtime viewport at ~35 fps), the kernel took 2-3 cores and security software ~1 core, at low average CPU clocks | not isolated | Medium (load measured, cost not isolated) | A labelled diagnostic control: packaged runs with the editor closed (no project change). For play: close the editor, or turn the realtime viewport off / "Use Less CPU when in Background" (an editor preference: the producer's call) | None | Packaged x6 with the editor closed vs the baseline |
| R4 | PIE is not representative: editor-only Mass processing 8.4 ms, editor Slate ~9-12 ms and a second world tick on the game thread | explains the PIE vs packaged gap (normal frames ~35 ms vs 18-29 ms) | High (trace) | Judge performance on packaged builds; use PIE only for traces with this caveat | None | - |
| R5 | Minor and unexplained: GC ~100 ms about every 50 s; 7 soak frames of 1.0-2.7 s (about one per 85 s, no logged cause; HYPOTHESIS: game-thread loading in `-game`, point 6); soak VRAM +103 MB/min; RTPSO compile load in the first 11-30 s of Standalone; packaged slower than Standalone at hairpin dusk | small | Low | Measure in the packaged trace and a 30-60 min soak | - | - |

**Proposed order for the producer's decision** (one change at a time; A/B frames whenever rendering could be touched; none of 1-3 touches rendering):
1. R1 fix (input code), then re-run the baseline matrix.
2. R3 diagnostic control (editor closed).
3. Packaged Insights trace of the render thread, plus named scopes in our subsystems (R2 attribution).
4. Then the largest measured R2 items, one at a time.

Realistic gain from step 1 (ESTIMATE): packaged 26-40 -> ~35-52 fps average, 1 % low ~2.6 -> ~19-36 fps. 60 fps needs render-thread work as well.

**R1 outcome (29 Oct evening, after this report).**
- **What changed:** the fix was made and validated, then merged after the producer's approval (R1 commit "Input: read the device list at start and after a device change only"). The device list is read once at start and then only after `WM_DEVICECHANGE`: `HtsInp::ScanSchedule` waits 0.5 s for the messages to settle and keeps scans at least 2 s apart.
- **Validation:** packaged Development build, three exes:
  - A = the original exe
  - B = a control rebuilt without the fix
  - C = the fix

  B and C come from one snapshot whose source manifests differ only in the 7 R1 files; the pak/ucas/utoc are byte-identical. Interleaved session: 10 runs per exe on a quiet machine on AC. Report: `claude_temp/perf/r1fix/RESULTS.md`.
- **Results (A / B / C):**

  | Measure | A | B | C |
  |---|---|---|---|
  | Frames > 100 ms per 100 s | 66.1 | 59.5 | 0 |
  | 0.1 % low | 5.2 fps | 6.2 fps | 29.4 fps |
  | 1 % low | 15.3 fps | 19.7 fps | 50.9 fps |
  | Max frame in the capture window: mean of the per-run maxima | 210 ms | 212 ms | 48 ms |
  | Max frame in the capture window: worst single frame, all runs of both sessions | 417 ms | 303 ms | 65 ms |
  | Average | 66.1 fps | 67.9 fps | 71.8 fps |

  Render thread and GPU time are unchanged. In Insights, A shows 66 long `Tick_Core` scopes per 100 s and C shows none after the startup scan.
- **Two effects, kept apart:**
  - **(a) The recurring 1.5 s polling freeze is FIXED** in every test.
  - **(b) A game-thread hitch on each device-change event REMAINS.** The input subsystem is not hitch-free.
- **Why today's fps are higher than this report's:** the same exe A now runs at 60-76 fps instead of 26-40. Most likely the 28 Oct baseline carried the open editor's load (3.8 cores) and a 1.3 GHz CPU clock; this is not proven. So the estimate above does not apply to today's machine state.
- **Open:**
  - physical wheel / mouse / pad checks
  - (b) one 108-250 ms game-thread scan per device-change event (twice 0.78 / 1.79 s under a synthetic flood, cause unresolved); the fix bounds how often a scan runs, not how long it takes

## 14. Unresolved questions and limitations

- No context-switch or stack-sampling data (both need elevation, which was not requested). So it is unknown whether the game thread runs or waits inside `EnumDevices`, and why the in-game call takes ~2x the standalone probe.
- Only PIE was traced. The packaged render-thread breakdown (R2) is unknown.
- The Insights statistics export ignored its thread filter, so per-thread figures come from raw events (method in point 3). The idle-editor timer statistics are all-thread.
- The OS thread ids of the idle control cannot be mapped to Insights thread names.
- The process sampler missed processes that started after it (the packaged game exe, some Standalone runs).
- There is no 1080p GPU per-pass table. nvidia-smi's SM-clock readings are unusable. The per-core clock of the game thread is unknown. Thermal-zone counters are empty.
- A 10-minute soak is too short for a memory-leak verdict.
- At the time of writing, the R1 fix was only a proposal (no change was allowed). It has since been implemented, validated and merged; see "R1 outcome" in section 13.
- All of this is the PRE-ROAD-REBAKE baseline. The post-re-bake performance regression is a separate, later step (the re-bake of road data rb13 started on 29 Oct).
