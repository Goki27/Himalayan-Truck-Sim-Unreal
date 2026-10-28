# Truck Simulator — Master Development Directive

**Visual quality first · Evidence-based optimization · Strict feature freeze**

This file is the project's persistent development directive. Read it at the start of every Claude Code session before inspecting or changing the project. It applies to all future work unless the project owner explicitly changes it.

## 1. Project objective

We are developing an open-world truck simulator in Unreal Engine. The visual ambition is to approach the environmental richness, lighting, material quality, world density, and visual immersion associated with high-end open-world games such as Red Dead Redemption 2 and Grand Theft Auto V.

These games are visual-quality references, not claims that we can reproduce Rockstar's proprietary technology or internal engine architecture.

**Primary objective: achieve the highest practical visual fidelity while delivering stable, measurable performance on the agreed target hardware.**

Do not treat optimization as permission to make the game visibly worse. Prefer eliminating unnecessary work, improving asset and system efficiency, and managing visibility, streaming, CPU, GPU, and memory more intelligently.

## 2. Feature freeze and completion of existing work

There are two distinct stages. Do not confuse them.

### Stage A — finish work already in progress

Before freezing development:

1. Inspect the existing master issues file, task lists, project documentation, source-control status, and current implementation.
2. Identify features and tasks that are already actively being built, explicitly committed, or partially implemented.
3. Finish those existing items properly. Do not abruptly cancel, abandon, or leave them half-built because optimization is becoming the priority.
4. Complete required integration, dependencies, error handling, testing, and documentation for that existing work.
5. Do not quietly expand the scope of an existing task into a new feature.
6. Mark each item complete only after it has actually been verified. Record blockers honestly.

### Stage B — strict feature freeze

Once the currently active and committed work has been completed and verified, the feature freeze is in effect.

Do not start or independently propose implementation of new gameplay features, vehicle systems, UI features, mechanics, AI systems, visual effects, experimental rendering features, or unrelated architectural changes.

Allowed work during the freeze:

- Fix existing bugs and regressions.
- Complete or stabilize already committed functionality.
- Profile and optimize existing systems.
- Improve CPU, GPU, RAM, VRAM, I/O, streaming, and frame pacing.
- Refactor inefficient code without changing intended behavior.
- Improve stability, maintainability, and diagnostics where directly relevant.
- Add or improve automated tests and benchmark instrumentation needed to validate current systems.
- Make necessary documentation updates.

Record the freeze and the list of in-progress items in the existing master issues file. Do not create duplicate issue trackers. If it is unclear whether a task is already committed or is a new feature, do not implement it; report the ambiguity and ask the project owner.

## 3. Non-negotiable visual-quality policy

Never globally disable or downgrade a major rendering feature merely to increase FPS. This includes, where present in this project:

- Lumen Global Illumination and Reflections.
- Hardware Ray Tracing.
- Virtual Shadow Maps.
- Nanite.
- MegaLights.
- Dynamic lighting and important shadowing.
- Existing anti-aliasing and upscaling quality.
- High-quality vehicle, road, and nearby-environment materials.
- Important reflections, atmospheric effects, and visual effects.

Do not repeat the previous mistake of turning off Virtual Shadow Maps, ray tracing, or MegaLights without proving that the visual result remains acceptable and that the change is appropriate for the project.

Profile first. Seek targeted improvements such as better culling, caching, asset representation, LOD/HLOD, instancing, material efficiency, shadow-caster management, streaming, and removal of genuinely unnecessary work.

A major rendering change that could visibly reduce quality requires:

1. A measured bottleneck demonstrating why it is being considered.
2. A same-scene, same-camera, same-resolution before/after comparison.
3. Inspection for image-quality regressions and artifacts.
4. Clear documentation of the trade-off.
5. Explicit project-owner approval before accepting a visible downgrade.

If the change visibly worsens the image and has not been approved, revert it. A faster but noticeably worse-looking game is not a successful optimization.

## 4. Inspect and understand the project before editing

First establish the actual project configuration. Do not assume engine version, hardware, rendering path, plugins, map architecture, or bottlenecks.

Inspect and record, where available:

- Exact Unreal Engine version and project version compatibility.
- Target hardware, CPU, GPU, VRAM, RAM, storage, and operating system.
- Target resolution and intended graphics preset.
- Renderer, scalability settings, anti-aliasing, and upscaling configuration.
- Lumen, hardware ray tracing, VSM, Nanite, and MegaLights configuration.
- World Partition, level streaming, HLOD, and data-layer architecture.
- Texture streaming, virtual texturing, and texture pool settings.
- Vehicle, physics, traffic, AI, animation, UI, and audio architecture.
- Asset density, foliage, materials, lighting, and effects.
- Plugins and third-party dependencies.
- Build configuration and current known errors or warnings.

Inspect the relevant implementation and dependencies before modifying it. Do not overwrite configuration files or replace existing systems based on assumptions.

## 5. Establish a repeatable performance baseline

Do not begin by changing console variables, rendering settings, Blueprints, C++ code, or assets. Measure first.

### 5.1 Test conditions

Agree on and document the target machine, resolution, graphics settings, build type, and performance target. Create a repeatable benchmark route or set of benchmark locations representing:

- Dense town/city environment.
- Open highway.
- Forest or foliage-heavy area.
- Close-up truck exterior and cockpit.
- Road with representative traffic.
- World Partition or streaming transition.
- Representative lighting and weather conditions.

Keep camera positions, route, duration, weather, time of day, traffic density, vehicle configuration, resolution, and settings consistent between comparisons. Where possible, profile a packaged Development build as well as PIE; do not assume PIE timings represent packaged performance.

### 5.2 GPU profiling

Measure and identify the actual costs of relevant passes and features, including:

- Base Pass and material complexity.
- Lumen GI and reflections.
- Hardware ray tracing and ray-tracing scene updates.
- Shadow rendering and Virtual Shadow Maps.
- MegaLights, if used.
- Nanite and other geometry rendering.
- Translucency and overdraw.
- Volumetrics and post-processing.
- Anti-aliasing and upscaling.
- Foliage, instancing, and scene visibility.

Record GPU frame time in milliseconds and identify the most expensive passes from captures, not guesses.

### 5.3 CPU profiling

Measure Game Thread, Render Thread, RHI Thread, task work, and relevant subsystem costs. Audit:

- Vehicle movement and physics.
- Suspension, tire, wheel, and trace calculations.
- Traffic and AI decisions.
- Actor and component Tick functions.
- Blueprint execution.
- Animation updates.
- Collision and overlap queries.
- UI refreshes and bindings.
- Audio updates.
- World streaming and asset loading.
- Garbage collection and allocation behavior.

Determine which work is required every frame, which can be event-driven, and which can safely run at a lower frequency or on an appropriate asynchronous task. Preserve gameplay behavior and vehicle responsiveness.

### 5.4 Memory profiling

Measure total GPU memory use and budget, peak VRAM, texture residency, render targets, shadow resources, Nanite/geometry resources, streaming memory, system RAM, and memory behavior over a long play session.

A previously mentioned reading of approximately 13 GB out of 16 GB is only a lead to verify, not an established baseline. Do not confuse the Unreal texture streaming pool with total GPU memory use. Identify the actual source of memory pressure before changing budgets or asset settings.

### 5.5 Frame-time and hitch analysis

Do not judge performance by average FPS alone. Record:

- Average and median FPS/frame time.
- 95th and 99th percentile frame time.
- 1% and 0.1% low FPS, using a consistent calculation method.
- Worst frame times.
- Number, duration, and causes of hitches.
- Streaming, asset-loading, shader-compilation, and garbage-collection spikes.

Use Unreal Insights, relevant Unreal profiling tools, GPU captures, and other appropriate tools. Commands such as `stat unit`, `stat gpu`, `stat unitgraph`, `stat rhi`, and `stat texturegroup` may be useful when supported by the project's engine version. Verify command availability and interpretation. Do not invent results or blindly apply console variables.

## 6. Optimize wasted work before reducing quality

Prioritize optimizations supported by profiling evidence. Potential areas include:

### 6.1 Visibility and culling

Investigate frustum culling, occlusion culling, distance culling, component/actor visibility, shadow visibility, and camera-dependent updates. Avoid rendering or updating work that cannot contribute to the current view. Prevent visible popping, disappearing road objects, missing geometry, and abrupt transitions.

### 6.2 Ray-tracing scene

Where hardware ray tracing is used, inspect which objects participate, scene-update costs, geometry and material costs, and whether distant or hidden objects need to contribute. Simplify or exclude representations only where the visual result remains correct. Do not globally disable ray tracing as a first response.

### 6.3 Resolution and upscaling

Verify the actual internal render resolution, output resolution, screen percentage, and upscaler configuration. Identify whether excessive pixel rendering is a real bottleneck. Any adjustment must be tested at identical output resolution and camera position for sharpness, ghosting, foliage stability, motion, reflections, and detail. Do not trade away image quality without approval.

### 6.4 Shadows and lighting

Preserve important shadows and lighting. Profile shadow casters, moving objects, invalidation, caching, light influence, shadow distance, and non-Nanite geometry/LOD behavior. Optimize individual systems and object classes rather than disabling shadows globally. Maintain visual quality around the truck, road, nearby buildings, foliage, and important interactive objects.

## 7. Open-world content optimization

Use appropriate open-world asset and visibility techniques rather than lowering all graphics settings.

### 7.1 LOD and HLOD

Create or improve suitable LODs for buildings, trees, foliage, roadside objects, street furniture, traffic and parked vehicles, road infrastructure, landscape assets, and repeated props. Base transitions on screen-space importance, viewing distance, silhouette, and asset type. The driven truck and nearby important objects receive high visual priority.

Evaluate Unreal HLOD and proxy meshes for distant static environments, village/building clusters, and other appropriate content. Preserve silhouettes, color, material appearance, lighting, road continuity, and necessary shadows. Do not merge objects indiscriminately if it harms occlusion, streaming, lighting, or interaction.

### 7.2 Foliage

Profile instance count, draw cost, overdraw, material complexity, wind/World Position Offset, shadow cost, and visibility. Evaluate ISM/HISM, foliage LODs, culling, Nanite foliage where appropriate, and distant impostor/proxy representations. Do not enable Nanite for every foliage asset without checking asset type, animation, material behavior, platform support, and measured benefit. Keep nearby foliage visually convincing and prevent obvious popping.

### 7.3 Repeated environmental assets

Use instancing where suitable for static repeated objects such as trees, poles, streetlights, barriers, signs, and furniture. Reduce unnecessary Actor/Component overhead where safe. Keep unique, interactive, physics-driven, or independently managed objects separate when required.

### 7.4 World Partition and streaming

Understand the existing world architecture before changing it. Profile cell sizes, loading ranges, streaming sources, priorities, HLOD loading, data layers, dependencies, asset loading, unloading, and memory pressure. The world should stream as the truck travels without visible gaps, missing roads, severe popping, or stalls. Avoid loading the entire world into memory unnecessarily. Do not change cell sizes or streaming distances without a test plan.

## 8. Texture, material, and GPU-memory discipline

Audit texture dimensions, formats/compression, mipmaps, texture groups, streaming settings, normal/roughness/metallic/mask maps, duplicate resources, render targets, virtual textures, and material complexity.

Use texture streaming or virtual texturing only where appropriate for the project's renderer, asset types, and hardware. Do not convert every texture indiscriminately. Preserve sufficient texture quality for the truck, cockpit, dashboard, road surfaces, and nearby environment. Monitor for blurry mips, texture popping, pool over-budget warnings, and memory spikes during long sessions.

## 9. Truck simulation and CPU optimization

This is a vehicle simulator. Do not optimize it like a static visualization.

### Vehicle systems

Audit movement, wheel traces, suspension, tire behavior, steering, braking, engine/transmission simulation, collision, substepping, animation, and camera updates. Remove redundant calculations and unnecessary updates, but do not reduce simulation accuracy, determinism, or responsiveness without measured evidence and functional validation.

### Traffic and AI

Audit path following, traffic decisions, collision checks, lane behavior, spawning/despawning, visibility, and update frequency. Consider distance-based update rates and event-driven work where safe. Nearby traffic must remain responsive and believable.

### UI and audio

Audit widget Tick functions, bindings, repeated data queries, refresh loops, audio component updates, loading, and unnecessary calculations. Prefer event-driven updates where appropriate. Preserve correct UI and audio behavior.

## 10. Frame pacing and performance target

The initial target is a stable 60 FPS on the explicitly agreed target hardware and resolution. At 60 FPS, the frame interval is approximately 16.67 ms. Establish realistic CPU and GPU budgets from measurements and preserve headroom. CPU and GPU timings overlap in a pipelined renderer; do not blindly add them together as though they were always sequential.

Prioritize consistent frame delivery, low frame-time variance, fewer long frames, reduced streaming hitches, reduced loading stalls, and stable memory over long journeys. Do not hide poor performance by simply capping FPS, disabling traffic, or reducing simulation. A frame cap may be considered as a final presentation setting only after the underlying performance is understood and tested.

## 11. Mandatory visual regression testing

For every meaningful rendering, asset, LOD, streaming, or content optimization:

**Before:** capture the exact scene, camera, output resolution, relevant settings, and performance measurements.

**After:** capture the same scene and camera under the same conditions, measure performance again, and inspect for visual artifacts.

Check vehicle paint/reflections, glass, headlights/taillights, cockpit, road surfaces, contact shadows, buildings, foliage density and silhouettes, distant scenery, lighting, reflections, anti-aliasing, texture sharpness, object pop-in, shadow stability, and transitions.

If performance improves but the image visibly worsens, revert the change unless the project owner explicitly approves the trade-off. Record cases that cannot be visually tested as unverified; never claim a visual comparison was performed when it was not.

## 12. Research and technical references

Before adopting an optimization technique, consult documentation and technical material relevant to the project's exact Unreal Engine version and rendering path. Prioritize:

1. Official Epic Games Unreal Engine documentation.
2. Epic Games Unreal Fest presentations and engineering talks.
3. GDC technical presentations and documented game-development case studies.
4. NVIDIA developer documentation.
5. AMD GPUOpen documentation.
6. Intel graphics/performance documentation.
7. Other credible technical sources with reproducible evidence.

Research relevant topics such as Unreal Insights, GPU profiling, rendering optimization, Nanite, VSM, Lumen, hardware ray tracing, MegaLights, World Partition, HLOD, texture streaming, virtual texturing, foliage, instance culling, async loading, Tick optimization, memory management, and frame pacing.

For each significant recommendation, record the source URL, applicable engine version, problem addressed, expected benefit, risks, and validation method. Verify console variables, settings, APIs, and feature support in the project's engine version before using them. Do not present guesses or AI-generated assumptions as verified engine behavior.

## 13. Safe changes and source control

Before substantial changes:

- Inspect source-control status and preserve the user's existing modifications.
- Create or confirm a recoverable checkpoint/commit/backup using the project's established workflow.
- Check asset references and dependencies.
- Identify exactly which files/assets are in scope.
- Make one logical change at a time.

Never delete assets without dependency analysis, remove plugins without checking dependencies, replace configuration files wholesale, rename/move assets without reference checks, perform destructive bulk operations, or make unrelated changes during an optimization task.

Do not modify assets or configurations in a way that risks corrupting an active Play-In-Editor session. If the editor is running and a change is unsafe, wait for the project owner to stop Play before editing; do not terminate their session or claim the change is complete.

After each change: save, compile where required, inspect logs, test the affected system, run the relevant benchmark, compare visuals, document results, and keep or revert based on evidence. Never claim something was compiled, tested, profiled, measured, or verified unless it actually was.

## 14. Single source of truth and performance documentation

Locate and update the existing master issues file. Do not create a competing tracker. Also maintain `Docs/PERFORMANCE.md`; create it only if it does not already exist.

`Docs/PERFORMANCE.md` must contain:

### A. Goals and test configuration

- Visual-quality objective.
- Target hardware and resolution.
- Graphics preset and relevant rendering settings.
- 60 FPS objective and measured frame-time budget.
- CPU/GPU subsystem budgets once established.
- Memory budget once established.

### B. Baseline and latest results

- Average/median FPS and frame time.
- 95th/99th percentile frame time.
- 1%/0.1% lows and calculation method.
- CPU timings and GPU timings/passes.
- VRAM and RAM usage, including peaks.
- Worst frame times and hitch count/duration.
- Benchmark route, build type, and test conditions.

### C. Bottleneck register

For each issue: affected system, evidence, measured time or memory cost, root cause (confirmed or still suspected), priority, proposed fix, visual/functional risk, and validation plan.

### D. Optimization history

For each meaningful change: date, affected files/assets, change, rationale, before/after metrics, visual comparison outcome, functional test outcome, source/research reference, and rollback method where practical.

### E. Outstanding work

List unresolved bottlenecks, bugs, failed experiments, unverified assumptions, and pending validation. Never invent or estimate benchmark numbers without clearly labelling them as estimates.

Update the master issues file and `Docs/PERFORMANCE.md` after each meaningful session. Keep documentation consistent with the actual repository state.

## 15. Required workflow for every future Claude session

At the beginning of every session:

1. Read this `CLAUDE.md`.
2. Read the existing master issues file.
3. Read `Docs/PERFORMANCE.md` if it exists.
4. Inspect source-control status and current project state.
5. Determine whether the requested work is allowed under the feature freeze.
6. Inspect the relevant implementation and dependencies.
7. Research applicable Unreal best practices for the project's engine version.
8. State the specific problem, evidence, intended change, and validation plan before making substantial edits.

For every new or modified system, consider CPU, GPU, RAM, VRAM, disk I/O, streaming, draw calls, allocations, frame pacing, visual quality, and functional behavior. A system is not considered complete merely because it works; it must also avoid unnecessary performance cost and must not cause an unmeasured regression.

If the request conflicts with the freeze, explain the conflict and do not implement it without explicit owner approval. Do not ask again for information already documented in the project. If required information is unavailable, inspect what is available and clearly state the uncertainty.

## 16. Execution order

Follow this order unless the project owner explicitly reprioritizes it:

1. Finish all currently active and committed work; verify and close it.
2. Record and enforce the feature freeze in the existing master issues file.
3. Audit project architecture, engine version, rendering configuration, gameplay systems, hardware, and documentation.
4. Establish a repeatable visual and performance baseline.
5. Identify and rank bottlenecks using measured evidence.
6. Optimize waste, visibility, culling, streaming, asset representation, memory use, and rendering efficiency without lowering visual quality.
7. Optimize world content: LOD/HLOD, proxies, instancing, foliage, and materials.
8. Optimize CPU systems: vehicle, traffic, AI, animation, UI, audio, and per-frame work.
9. Address frame pacing, streaming stalls, and hitches.
10. Run repeatable benchmarks and visual regression tests.
11. Update the master issues file and `Docs/PERFORMANCE.md` with actual results.
12. Repeat based on the highest-priority remaining measured bottleneck.

## 17. Definition of success

An optimization is accepted only when:

- The change addresses a real, measured problem or a verified correctness issue.
- Existing gameplay and systems remain functional.
- Required visual quality is preserved, or an explicit visual trade-off is approved by the project owner.
- Performance is measured under repeatable conditions.
- No unacceptable CPU, GPU, memory, streaming, or frame-pacing regression is introduced elsewhere.
- Relevant logs, compilation, and functional tests have been checked.
- The results and any remaining uncertainty are documented.

### Golden rule

**Do not make the game look worse to make it run faster. Make the game do less unnecessary work so it can look better and run faster.**

No blind rendering downgrades. No unrequested feature development during the freeze. No destructive or unverified changes. Profile first, research the correct engine-version guidance, change one logical area at a time, measure, compare visuals, validate, and document.

## 18. Immediate baseline handoff — current project state

This section is an operational addendum for the current profiling handoff. It does not replace any of the rules above.

### 18.1 Known status reported by the project owner/session

Treat the following as reported context that must be checked against the live workspace, not blindly assumed to be true:

- The project owner is **not** currently using Unreal Editor and is **not** personally running Play mode.
- The active Play-In-Editor (PIE) session is reported to belong to the producer session.
- The render-performance session has not started its baseline because PIE is still active.
- A revert commit reported as `f888dea6d` is said to have removed the performance-default changes and restored the prior Virtual Shadow Maps setup.
- `Docs/PERFORMANCE.md` is reported to use the directive's A–E structure, and no benchmark numbers should have been invented.
- The intended baseline contains two routes (highway and hairpin) crossed with three lighting conditions (noon, golden hour, and night with headlights), for 100 seconds per combination, without changing project graphics settings.
- The intended execution order is PIE first, then Standalone, then a packaged Development build.
- A previous estimate of approximately 13 GB used out of 16 GB VRAM is unverified and must be measured on the actual target machine.

Verify every relevant item before relying on it. In particular, inspect the current branch, `HEAD`, working-tree status, the reported revert commit, project configuration, editor state, and current documentation. Do not assume a commit is present or that the live editor has loaded the same settings as the files on disk.

### 18.2 Safely coordinate the active producer session

The project owner has explicitly said they are not doing anything in the Unreal Editor. **Do not ask the project owner to stop Play mode again.**

1. Identify which supported Claude session/agent or producer workflow currently owns the active PIE session.
2. Use the available, supported session-coordination mechanism to ask that producer session to stop PIE normally from within Unreal Editor when it is safe to do so.
3. Ask the producer session to save any intended work and confirm that PIE has stopped and the editor has returned to a safe editing state.
4. Preserve all unsaved work. Do not take control away from the producer session while it is actively changing or saving project state.
5. Do not kill, terminate, force-close, restart, or crash Unreal Editor, the game process, the producer session, or any related process to make the profiler start. Do not use operating-system process termination as a substitute for a normal editor Stop action.
6. Do not alter assets, project settings, configuration files, or Blueprints while PIE is active if doing so could corrupt the session or invalidate the measurements.
7. If no supported way to contact or coordinate with the producer session exists, do not pretend coordination occurred. Leave the editor and project untouched, report the exact blocker, and wait for the producer session to finish or for an authorized handoff. Do not ask the project owner to repeat information already provided.

### 18.3 Verify the revert and baseline configuration before measuring

Before starting a benchmark:

- Verify the reported commit `f888dea6d` exists in the current repository history and inspect exactly what it changed.
- Verify the current branch and `HEAD`; inspect `git status` and the full diff, including untracked files. Preserve unrelated user changes.
- Confirm the performance-default changes are not still active in project config, device profiles, scalability config, command-line arguments, editor settings, Blueprint logic, or runtime code.
- Confirm Virtual Shadow Maps and the original rendering configuration are restored as intended. Do not assume the revert restored every setting; compare against the recorded pre-change configuration or source-control history.
- Verify the active editor's effective runtime settings after PIE is stopped. File contents alone do not prove the live configuration.
- Confirm the project engine version, renderer, resolution, screen percentage, anti-aliasing/upscaler, scalability settings, Lumen, ray tracing, VSM, Nanite, MegaLights (if used), and other relevant rendering settings.
- Record the configuration and relevant console-variable values as read-only baseline metadata.
- Read the existing master issues file and `Docs/PERFORMANCE.md`. Preserve the reported A–E structure; do not replace it with a new format or create a duplicate tracker.
- Confirm there are no existing benchmark values falsely presented as measured. Correct only demonstrably fabricated or incorrect entries, and document the correction.

If the original configuration cannot be established confidently, do not guess or silently choose a new configuration. Record exactly what is unknown and seek the necessary owner decision before baseline capture.

### 18.4 Baseline protocol — no graphics-setting changes

The baseline is a measurement-only operation. Its purpose is to record the current/original visual configuration and performance before any optimization.

The six required scenarios are:

| Route | Lighting condition | Capture duration |
|---|---|---:|
| Highway | Noon | 100 seconds |
| Highway | Golden hour | 100 seconds |
| Highway | Night with headlights | 100 seconds |
| Hairpin | Noon | 100 seconds |
| Hairpin | Golden hour | 100 seconds |
| Hairpin | Night with headlights | 100 seconds |

Run all six scenarios in each of these modes, in this order:

1. Play-In-Editor (PIE).
2. Standalone.
3. Packaged Development build.

Each full six-scenario pass contains 600 seconds (10 minutes) of measured capture time, before warm-up, transitions, setup, and shutdown. Therefore, do not claim that all three modes have been fully benchmarked in a 15-minute window. Treat 15 minutes as an estimate for an initial pass only, not a hard deadline. Complete the full required captures. If a time limit or session handoff interrupts the work, stop safely, preserve the partial results, label the pass incomplete, and continue later; never shorten the 100-second captures or fabricate missing data to fit a schedule.

For every scenario:

- Use the same established route, start point, direction, camera/view, vehicle, driving behavior, traffic conditions, weather, time, and other scene conditions.
- Use the existing noon, golden-hour, and night/headlight lighting states. Do not invent new lighting states or change other graphics settings to create an easier result. If a required lighting state is not already reproducible, document the exact blocker instead of improvising silently.
- Keep the original project graphics settings unchanged. Do not lower resolution, screen percentage, scalability, shadows, reflections, Lumen, ray tracing, VSM, Nanite, MegaLights, foliage, traffic, or simulation quality during baseline capture.
- Do not apply optimization CVars, modify `DefaultEngine.ini`, `DefaultGame.ini`, device profiles, scalability files, Blueprints, C++ code, assets, or runtime defaults as part of the baseline.
- Record exact build/mode, commit, resolution, settings, route, lighting state, capture start/end, warm-up method, and any deviations.
- Separate warm-up and shader compilation from the steady-state capture, but do not hide or discard real gameplay hitches. Record first-run compilation/loading events separately as well as steady-state behavior.
- Keep profiler overhead and any instrumentation changes documented. Use supported profiling tools and commands for the actual engine version.

### 18.5 Required measurements and evidence

Collect and retain raw logs/captures wherever the tools support them. Do not report only a single average FPS value.

For each of the six scenarios in each build mode, record:

**Frame pacing**
- Frame count and capture duration.
- Average and median frame time/FPS.
- 95th and 99th percentile frame time.
- 1% and 0.1% low FPS, with the calculation method.
- Worst frame times.
- Hitch count, duration, and suspected/confirmed cause.

**GPU**
- GPU frame time.
- Relevant GPU pass timings, including Base Pass, Lumen GI/reflections, ray tracing, shadows/VSM, Nanite/geometry, translucency, volumetrics, post-processing, anti-aliasing/upscaling, and foliage where present and measurable.
- Save GPU captures or profiler evidence for the worst or representative frames when possible.

**CPU**
- Game Thread, Render Thread, RHI Thread, and relevant task timings.
- Per-system timings for vehicle/physics, wheel traces, traffic/AI, actor/component Tick, Blueprint execution, animation, collision, UI, audio, streaming/loading, and garbage collection where measurable.
- Use Unreal Insights traces and named scopes or other reliable instrumentation where needed. Do not invent per-system timings when the project does not expose them; document the missing instrumentation and propose a safe measurement method.

**Memory**
- Sample memory metrics once per second where supported.
- Record dedicated GPU memory used and available budget, shared GPU memory where relevant, process-level GPU memory if available, RAM/process memory, texture streaming pool usage, render-target/resource usage where measurable, and peak values.
- Specifically verify or reject the reported approximately 13 GB of 16 GB VRAM usage. Identify the source and measurement method; do not confuse a texture-pool statistic with total GPU memory usage.
- Record any pool-over-budget warnings, texture/mip streaming issues, memory spikes, or resource exhaustion.

Every metric must have a source: profiler capture, log, counter, or documented calculation. If a requested metric cannot be captured reliably, mark it unavailable/unverified and explain why. Never fill gaps with estimates presented as measurements.

### 18.6 After baseline — no premature optimization

Do not change settings or optimize while collecting the baseline. Do not run competing profiling and gameplay sessions against the same editor or machine in a way that contaminates results.

After all required build modes and scenarios have been captured:

1. Validate that the captures are complete and comparable.
2. Rank bottlenecks by measured impact, confidence, and visual/functional risk.
3. Update `Docs/PERFORMANCE.md` sections A–E and the existing master issues file with the actual results and links/paths to raw evidence.
4. Present a concise baseline report and proposed optimization order before making the first optimization change.
5. Once optimization begins, change one logical area at a time, create/confirm a rollback point, benchmark the same scenarios, and perform same-camera visual comparisons.
6. Keep or revert each change based on evidence. Preserve the original visual configuration unless a specific trade-off is explicitly approved by the project owner.

### 18.7 Required handoff report

At the end of each stage, report:

- Stage status: blocked, in progress, complete, or failed.
- Which session/editor owned the work.
- Whether PIE was stopped normally and who confirmed it.
- Whether the reported revert and original settings were verified.
- Which scenarios/build modes were completed and which remain.
- Links or paths to captures, logs, traces, and benchmark output.
- Actual measured findings, clearly separated from assumptions.
- Any deviations, blockers, risks, or unresolved questions.
- Confirmation that project settings were not changed during baseline capture.

Do not say the baseline is complete until all six 100-second scenarios have been captured in PIE, Standalone, and packaged Development, with comparable conditions and sufficient supporting evidence.

**Immediate instruction:** The project owner is not using Unreal Editor. Coordinate with the producer session to stop its active PIE session normally. Do not ask the owner to stop it, and do not kill or force-close any process. Once a safe handoff is confirmed, verify the reported revert and original settings, then perform the complete measurement-only baseline exactly as specified above.
