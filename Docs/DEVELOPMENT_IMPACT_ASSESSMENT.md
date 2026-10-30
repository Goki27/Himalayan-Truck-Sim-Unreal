# HimalayanTruckSim — Development Impact and Rework Assessment

29 Oct 2026 (first issue). For the producer. Scope: what the approved decisions of 29 Oct cost the existing project. The decisions are 1:1 geographic scale, real road widths with no artificial widening, traffic AI that adapts to real roads, a rigid truck first, owner-driver progression and Windows first.

**Evidence base.** Source inspection by the head session and four read-only scans:
- a generator scan of `Plugins/HtsWorldGen`, 242 files and 68,991 lines of `.cpp`/`.h`;
- a scan of the rest of the code, data, saves and tests;
- the road session's forensic audit (`HtsDevRoad1to1/Docs/ROAD_SOURCE_FORENSICS.md`, moving to `Docs/` after review);
- the traffic session's Phase 3 audit (`traffic_phase3_audit.md` in the session notes).

Key claims were spot-checked in source (section 11).

**Labels.**
- **VERIFIED**: seen in code or data.
- **ESTIMATE**: an engineering judgement. Every effort number is an ESTIMATE.
- **UNKNOWN**: needs the corridor prototype to settle.

This issue does not yet include the per-component tables the road and traffic sessions are preparing. When they arrive they refine sections 3 and 6; the structure and recommendation do not depend on them.

---

## 1. Executive summary

**No rewrite is needed. A partial redesign (option B) is enough and is the least disruptive option that meets the requirements.** The project's valuable systems hold their assumptions in metres and physical units, so they survive 1:1 unchanged or with retuning:
- the truck physics core;
- the traffic core's architecture;
- the astronomical sky and weather;
- the job, pay and fuel cores;
- the UI;
- the OSM extraction;
- the meshing, furniture, signs and graph export.

What does **not** survive is a well-defined set of things built only to compensate for 19:1 compression or for widened roads:
- In the generator, about 16,300 lines are compression-only or need logic changes: bend opening, switchbacks, the re-router, stacked-leg marking, 13 widening paths, and the terrain height encoding (VERIFIED).
- On the game side, 29 files hold hard-coded 19x/10x conversions that must change:
  - the economy clock is 19x real time;
  - the HUD multiplies distance by 19;
  - three separate `AltitudeScale = 10` copies;
  - aerial perspective is tuned to 1:19.
  - These fail silently (wrong pay, fuel, deadlines, altitude) if left (VERIFIED).
- In traffic AI, 11 defective behaviours must be replaced inside the existing core:
  - clearance shrinks to 0.1 m;
  - stuck vehicles teleport or phase through each other;
  - reversing is an unsteered slide;
  - speeds use fudge multipliers;
  - vehicles can see through terrain.
  - These are the AI's real gaps, which wide roads had hidden (VERIFIED by the traffic audit).
- All game-space data must be regenerated: road cells, graph, terrain, furniture, places, start areas, yards, routes, minimap. All lat/lon inputs are reused.

**Cost (ESTIMATE, engineer-days for one professional engineer who knows the codebase, to the first playable 1:1 corridor milestone): low 82, likely 145, high 240.**
- Add 10-20 days if the chosen corridor does not fit one landscape and needs tiling (UNKNOWN until the corridor is fixed).
- Expanding beyond the corridor to a whole region is NOT included. It needs the prototype's numbers first.

**Existing work kept intact:**
- The Kumaon level (rb13) stays playable and serves as the comparison reference.
- A verified 17.1 GB backup exists: `backup_phase0_20261029`.
- Every area commits separately.

---

## 2. Current architecture and the dependencies that matter

- **Plain C++ cores with thin Unreal glue** (vehicle, environment, UI model, jobs, traffic), and ~1,700 standalone tests. Cores work in SI units, so geography scale is not their concern. VERIFIED.
- **The scale enters in two ways:**
  - in the generator, through `FHtsGeoRef` (HScale 19, VScale 10). It is also hard-coded as literal `19.0` / `8128` / `8129` in about 19 further sites that bypass `FHtsGeoRef`, e.g. `HtsNetworkOps.cpp:1019` `C.RealMetres = Lc * 19.0`;
  - on the game side, through constants that undo the compression. **No game code reads the scale from `Data/Regions/regions.json`**; `Data/World/world_map.json` holds a second copy. VERIFIED.
- **Widening enters in the generator** in many places:
  - `WidenRoads` raised 81,548 of rb13's 83,715 roads (97 %) to the 7.2/6.6/6.0/5.6/5.4/4.4 m floor (`HtsNetworkOps.h:360-375`);
  - a hidden second copy of the floor sits in Project Settings (`HtsWorldGenSettings.h:42-77`);
  - 13 enlargement paths in total: apex widening, shoulders on every road, carve drain, pads, dual roads x2, copied widths and others;
  - the lane graph measures width from the mesh and never reads Width;
  - the OSM `width` tag is extracted but never used.
  VERIFIED (forensics).
- **Width assumptions in traffic are spread across numbers**, not held in one constant:
  - "single lane if half-width < 3.0 m" (`HtsRoad.h:97`);
  - verges never usable (`VergeUsableMax = 0`, `HtsTrafficSubsystem.cpp:81`);
  - clearances 0.5/0.6 m;
  - an overtake needs the sum of the vehicle widths plus 1.2 m;
  - hairpin = curvature >= 1/20, "calibrated on 1:19 switchbacks" (`HtsRoad.cpp:130-140`).
  VERIFIED.
- **Network source:** rb13 starts from the old Python network `net_uk_v4.json`, which carries no OSM tags. The C++ `net_uk_v5` was never used. VERIFIED (forensics).

---

## 3. Subsystem-by-subsystem impact

Classes: **KEEP** · **SMALL** (retune / few lines) · **SUBSTANTIAL** (logic changes inside the existing design) · **ARCHITECTURAL** (a structural change in that subsystem) · **REPLACE** (assumption fundamentally incompatible) · **OBSOLETE AT 1:1**.

| Subsystem | Class | What changes (evidence) | What is kept |
|---|---|---|---|
| Geographic coordinate system | SUBSTANTIAL | Equirectangular with an equator constant and 19/10 scale → a proper projection for the corridor (UTM 44N / transverse Mercator), measured distortion, one vertical datum (SRTM is EGM96). One scale source for generator AND game: remove ~19 literal sites and 3 game-side copies. Remove the default Kumaon origin trap (`HtsGeoRef.h:12-13`). | `FHtsGeoRef` API and doubles throughout. |
| OSM extraction | KEEP + SMALL | Writes lat/lon only (`HtsOsmExtract.cpp:315`); add `lit`, `highway=street_lamp`, use `width`/`incline`/`smoothness`/`tracktype`, keep source vs derived values, tag-coverage report. The corridor must start from the `.pbf` files, NOT from `net_uk_v4` (tagless). | The whole PBF reader and layer extractor (3,355 lines, scale-neutral). |
| Road generation pipeline | ARCHITECTURAL (one new stage) + SUBSTANTIAL | A new source-true corridor stage (OSM → network with real widths and provenance). Compression-only steps become OBSOLETE at 1:1: OpenBends, Switchbacks::Lengthen, MarkStackedLegs, the re-router (`HtsRouteRoads.h`: exists because 1:19 squashes curves), terrain detail noise. Kept behind the legacy region. `WidenRoads` and the settings copy are removed for 1:1. The grade solve retunes to real limits. | Finalize (retune), meshing (`HtsStrip`, `HtsPadBuilder`, cells), furniture, buildings, environment, signs, graph export, the acceptance and self-test frameworks. Line counts by class: scale-neutral 21,379; retune 28,739; logic-change/obsolete 16,274; tooling 6,869 (VERIFIED counts, class judgement by scan). |
| Existing road network data | REPLACE (regenerate) | rb13 / rb14 geometry is in compressed game space and derived from the tagless v4 network. | rb13 stays as the legacy reference level; all lat/lon inputs (OSM layers, SRTM, places, landmarks, must-reach) are reused. |
| Road meshes and collision | REGENERATE + SMALL | Mesher is metre-based; width must come from one width model shared by mesh, collision and graph (today the graph re-measures the mesh). Fold guard (`HtsStrip.cpp:247`) rarely triggers at 1:1. | Strip/pad/cell code. |
| Terrain and elevation | ARCHITECTURAL (bounded) | Height encoding is `uint16` with Z scale 160, about +-409 m around the actor. That cannot hold real relief at 1:1 (`HtsGeoRef.h:21-24`, `HtsCarver.cpp:1961`): a Z-scale and actor-Z change is needed, sized for the corridor's real relief (Almora corridor roughly 1,000-2,500 m → ~1,500 m range → a step of a few cm: ESTIMATE). Single heightfield arrays are `int32`-indexed (limit about 46k vertices per side ≈ 93 km at 2 m). The landscape grid spacing can grow (SRTM is 30 m data), so a ~25 km corridor fits one 8,129-vertex landscape at 3-4 m spacing (ESTIMATE; tiling only if the corridor is larger). Terrain detail noise (added to restore compressed roughness) is OBSOLETE. Cliffs are to be preserved, not flattened. | Heightmap import, carve on an edit layer, paint layers. |
| Hairpin and switchback generation | KEEP finder / OBSOLETE widening + switchbacks | `HtsHairpins::Find` (swept-path finder) stays as a validation tool with real vehicle envelopes; apex widening and switchback insertion are OBSOLETE at 1:1 (real hairpins survive). The 11.5 m inner-radius placeholder gets replaced by the vehicle core's real envelope. | Finder, scenarios as tests. |
| Traffic AI | SUBSTANTIAL (inside the existing architecture) | Replace defective T-01..T-12 (traffic audit): escalation shrinking clearance to 0.1 m; Respawn teleport; PhaseThrough; swept-path cap without wheelbase/overhang; reverse as a slide up to 2 km; right-of-way fudges; speed multipliers; corridor-proxy sight; vehicle type without wheelbase/overhang/axles; no class traversability; unlimited verge default. Add envelopes, kinematic reverse planner, traversability, documented right of way, physics speeds, terrain occlusion, deadlock state machine. Retune width-linked numbers. | Graph/loader, road locator, junctions, spawn, budget governor, passing-place limits, meeting detection and persistence, "last vehicle first", the tier architecture, 474 tests (most valid; traffic session will list changed ones). |
| Traffic lane graph | SMALL + SUBSTANTIAL (schema) | Width from the width model (not the mesh), per-edge class traversability fields (width, height, weight, swept path), schema version 2 (loader requires version 1 today, `HtsGraphLoader.cpp:273`). | Graph architecture, connectors, conflicts, places. |
| Vehicle physics | KEEP + SMALL | Core unchanged. Game-side: `AltitudeScale = 10` in the pawn (`HtsTruckPawn.h:73`, feeds thin-air loss and wind) → 1; `BrakeHeatScale` must be 1 (tooltip says 10 offsets 1:10 relief; asset value to check); ground traces start at 6,000 m (real peaks ~7,800 m at 1:1, only matters for very large regions); autopilot `RoadHalfWidthM = 3.6` (design value for a 7.2 m road) → from the road. Grip glue (Phase 4) is new work, not rework. | Entire `Vehicle/Core` (11,525 lines), validation suite. |
| Rigid truck | SMALL | Choose the rigid model, use its real dimensions everywhere (envelope source for traffic and swept path), import the RHD cab already rebuilt in Blender, lamp layout exists for the four player families. | Catalogue, specs, data assets. |
| Day/night | KEEP + SMALL | Two more `AltitudeScale = 10` copies (`HtsWorldStateSubsystem.h:53`, `HtsSkyWeatherActor.h:148`) → 1; `AerialPerspectiveScale = 8` (tuned to 1:19) → 1; valley-depth logic "40 game m = 400 m real" re-derived; weather test scene and one automation test hard-code /10. | NOAA sun/moon core, climate, exposure model, sky actor. |
| Weather | KEEP + SMALL | Altitude bands are already in real metres (`HtsEnvState.h:26-28`); only the conversions above change. Weather `TimeScale = 15` is a separate clock to reconcile with the economy clock. | Whole core, materials. |
| Tyre grip and road surfaces | NEW GLUE (not rework) | `mu = 1.0` in the ground callback → surface + wetness (Phase 4). | Surface table, tyre model. |
| Headlights and streetlights | KEEP (lamps) + NEW (streetlights) | Lamps are physical units and scale-neutral; streetlights are new work from the OSM classification. | Lamp core, photometry. |
| Navigation and route planning | SUBSTANTIAL (small code) | Truck-aware restrictions from the new per-edge fields; minimap zoom 150-600 m (was 2.9-11 km real, becomes 150-600 m real) and the class/segment budgets retune; the HUD distance (×19) and minimap chip (no ×19) disagree today and both change; minimap `.bin` regenerates. | Dijkstra route, minimap renderer. |
| Jobs and economy | SMALL (but critical) | `clock_scale` 19 → 1 (`Data/Jobs/economy.json:4`); `TripMeter(HScale=19, VScale=10)` default-constructed (`HtsJobsTrip.h:17`, `HtsEconomySubsystem.h:139`) → real metres; arrival/pump/depot radii in game metres → real; yards (22, game-space) and routes (231) regenerate for the corridor; places (lat/lon) kept. Deadlines become real driving time: a 40 km mountain job is about 1-1.5 h of driving (design consequence, ESTIMATE). | Pay, fuel, ledger, career cores. |
| UI and settings | SMALL | World map legend "309 × 309 km", "1:19 across, 1:10 up" (`SHtsWorldMapView.cpp:521,920`, `strings.json:525`). Settings untouched. | All screens. |
| Save/load | SMALL (compatibility break, handled) | `HtsProgress` stores the last position in game metres (breaks after regeneration); an in-flight job carries old-scale km/deadline/fuel; career/progress have version 1 with no migration path (`HtsJobsCareer.cpp:291-293`, `HtsWorldProgress.cpp:87-93`). Bump versions, validate the stored position (fall back to the start area), cancel an in-flight job from the old scale. Settings (v2, migrates) unaffected. | Atomic writer, backups, place ids, stats. |
| Automated tests | SMALL + REGENERATE fixtures | ~70 of ~1,700 standalone tests are map-dependent (ESTIMATE from the scan); ~1,630 pure physics/logic stay valid. Generator: 10 of 67 acceptance ids encode compression/widening (N09, N18, N19, N10, N46, N48, N43, N47 semantics, N40, N20), 5 need retuning, 52 stay valid; self-test bench 250 scenarios: ~15 deletable (width/switchback/hairpin-widening), an estimated 60-120 carry game-scale fixtures. Traffic: 474 pass today; new 20 scenarios + red-before/green-after logs required. | Test frameworks and runners. |
| Packaged build and performance | REVALIDATE | New level content and density at 1:1 (furniture ~19× more objects per km of map edge, ESTIMATE); traffic tier radii and town hotspot radii were sized for shrunk towns; full A/B/C-style baseline on the corridor; R1 input fix to be merged first. | Measurement kit, ship audit, packaging config. |
| Level and World Partition | NEW LEVEL | The corridor becomes its own level/region; Kumaon stays. HLOD, data layers, streaming re-measured. | WP setup, importers, level tools. |

Additional dependencies found by inspection: `Data/World/world_map.json` start areas (game x/y/z + road uid); `Data/Ui/menu_paths.json`; `Data/Regions/uttarakhand/infra_manifest.json` (toll plazas with road uid, width, lanes); hero route files; hard-coded default spawn (`HtsDriveGameMode.cpp:33`) and traffic observer (`HtsTrafficModule.cpp:39-46`, used by ~12 editor automation tests). All BREAK on regeneration and must be regenerated or re-pointed (VERIFIED).

---

## 4. Files and modules affected (VERIFIED counts)

| Area | Change | Regenerate/re-point (BREAKS) | Retune | Stays valid |
|---|---|---|---|---|
| `Plugins/HtsWorldGen` (242 files) | prepare + network + terrain stages: 16,274 lines | all game-space outputs | finalize, carve, mesh, buildings, env, acceptance, self-test: 28,739 lines | extraction, furniture, signs, graph export: 21,379 lines |
| Game module + editor module | 17 files | 1 | 2 | ~40 |
| `Plugins/HtsTraffic` | 11 defective behaviours in core (traffic audit) | 2 (default observer, real-graph tools) | 13 | ~30 |
| `Data/` | 5 (economy, world_map, regions, strings, route outputs) | 8 (start areas, yards, routes, menu paths, minimap bin, infra manifest, story coords, hero route) | 0 | ~12 (lat/lon) |
| Tests | 7 | ~14 | 2 | the rest |
| Saves | 0 | 1 (stored position) | 0 | 3 |

New files likely (ESTIMATE): corridor source stage + projection (5-10), width model with provenance (2-4), tag coverage + lighting classification (2-4), per-edge traversability (2-3), traffic envelopes / reverse planner / negotiation state machine / sight (8-14), scenario tests (20+), save migration (1-2), streetlight placement + fixtures (3-6 code files + Blender kits). Roughly 45-70 new source files plus tests.

---

## 5. Existing work at risk and how it is protected

| Risk | Affected | Protection |
|---|---|---|
| Traffic behaviour regresses on real widths | meeting/passing numbers never tested below 6 m roads | 474 existing tests kept as a regression floor; new scenarios red-before/green-after; synthetic real-width roads |
| Network connectivity changes | N29-N31 must-reach, junctions | Corridor has its own acceptance run; N40 re-based on OSM |
| Spawn positions, AI spawn points | default spawn, traffic observer, start areas, hotspots | Regenerated from lat/lon places; legacy level keeps old values |
| Road ids and references | graph uids in start areas, infra manifest, tests (road 1004) | Re-point by lat/lon matching; tests that need a specific id get fixtures |
| Junctions / pads | P04/T25 work (`060eb130f`, `194a81996`) | Reused by the 1:1 stage (scale-neutral code) |
| Level placement and coordinates | everything in game space | New level; Kumaon untouched; backup tars |
| Terrain carving / landscape assets | carve layer, paint layers | Carve code kept; new landscape for the corridor |
| Collision and physics | road cells | Regenerated; physics core unchanged |
| Minimap and GPS | minimap bin, zoom, HUD distance | Regenerated + retuned; HUD/minimap distance bug fixed in passing |
| Job destinations | yards, routes | Regenerated for corridor places; pay/fuel cores unchanged |
| Save-game references | stored position, in-flight job | Version bump + validation + fallback |
| Performance | object density, traffic radii, lights | Corridor baseline before any optimisation (master directive) |
| Tests and acceptance criteria | ~70 runtime tests, 10+5 acceptance ids, 60-120 scenarios | Old results archived in `claude_temp/phase0/test_baseline/` (Phase 0); each change of a test recorded with its reason |

---

## 6. Engineering effort (ESTIMATE; engineer-days, one experienced engineer; to the first playable 1:1 corridor)

| # | Work item | Low | Likely | High |
|---|---|---|---|---|
| 1 | Coordinate system + single scale source (projection, datum, remove ~19 literal sites, 3 game-side copies, origin trap) | 3 | 5 | 8 |
| 2 | OSM extraction additions + provenance + tag-coverage report | 2 | 4 | 6 |
| 3 | Generator: source-true corridor stage, width model, remove widening (13 paths + settings copy), retire compression-only stages for 1:1, passing bays from evidence | 8 | 14 | 22 |
| 4 | Terrain: height encoding / Z scale, grid spacing, int64 where needed, cliff preservation | 4 | 8 | 15 |
| 5 | Meshing, furniture, buildings, environment, signs: retune + regenerate | 4 | 7 | 12 |
| 6 | Graph export: width from model, per-edge traversability, schema v2 | 3 | 5 | 8 |
| 7 | Acceptance + self-test re-basing; new 1:1 tests (scale, length, centreline, width, curvature, swept path, NaN, coverage vs OSM) | 6 | 10 | 16 |
| 8 | Traffic AI: replace T-01..T-12, envelopes, reverse planner, traversability, right-of-way doc, physics speed, terrain sight, deadlock machine, 20 scenarios | 15 | 25 | 40 |
| 9 | Vehicle physics game-side constants + grip glue (Phase 4) | 3 | 5 | 8 |
| 10 | Rigid truck: dimensions as single source, RHD cab import, lamps | 2 | 4 | 7 |
| 11 | Day/night + weather constants, astronomy validation, night exposure (Phase 5) | 3 | 6 | 10 |
| 12 | Streetlights from OSM classification + fixtures + light budget | 5 | 9 | 15 |
| 13 | Navigation: truck-aware routing, minimap/HUD retune and fixes, minimap regeneration | 3 | 6 | 10 |
| 14 | Jobs/economy: clock, trip meter, radii, corridor yards/routes | 3 | 5 | 8 |
| 15 | UI strings / world map for the corridor | 1 | 2 | 4 |
| 16 | Save versioning, validation, migration | 1 | 2 | 3 |
| 17 | Runtime tests outside the generator (~70) | 3 | 5 | 8 |
| 18 | Corridor level build: import, HLOD, data layers, places | 4 | 8 | 14 |
| 19 | Packaged build + performance baseline on the corridor | 4 | 7 | 12 |
| 20 | Integration and regression across areas | 5 | 8 | 14 |
| | **Total** | **82** | **145** | **240** |

Not included: landscape tiling if the corridor exceeds one landscape (+10-20, UNKNOWN until the corridor is chosen); new art beyond streetlight fixtures (regional buildings, props); expansion from the corridor to a whole region (needs prototype data: generation time, memory, object counts at 1:1); producer play-testing time. Wall-clock time with several parallel sessions is shorter than the engineer-day total, but machine time (re-bakes, packaging, measurements on one laptop) is a shared bottleneck.

---

## 7. Options compared

| Option | What it means | Meets the requirements? | Consequences |
|---|---|---|---|
| **A. Targeted modifications** (flip the scale to 1, switch off widening) | Smallest change | **No.** The generator cannot run at 1:1 by a flag (literal 19s, height encoding, tagless v4 network, compression-only stages); traffic defects stay; game-side 19x/10x constants give wrong pay, fuel, altitude. | Looks cheap, produces a broken 1:1 map. Rejected on evidence. |
| **B. Partial redesign inside the existing architecture** | New source-true corridor stage + width model in HtsWorldGen; compression-only stages retired for 1:1 (kept for the legacy level); terrain encoding fixed; traffic defects replaced inside HtsTrafficCore; one scale source on the game side | **Yes** | Reuses ~50,000 generator lines (scale-neutral + retune), the whole physics core, the traffic architecture, sky, jobs, UI. Legacy level remains as reference and fallback. **Recommended.** |
| **C. Replace the road-generation pipeline**, keep simulation | Write a new generator | Yes, but | Discards ~21,000 scale-neutral and ~29,000 retunable lines, 250 self-test scenarios and the acceptance framework, which already work in metres. Higher risk, more time, no evidence that it is needed. Only if the B prototype proves the pipeline cannot reach the requirements. |
| **D. Larger reconstruction** | Rebuild core systems | Not needed | No subsystem's core assumption was found incompatible beyond those listed in B. |

---

## 8. Recommended migration strategy

1. **Phase 0 done** (backup, restored doc, test baseline). Commits per area, private index, no push (producer: "Skip push for now").
2. **Corridor first, side by side**: the 1:1 corridor is a new region/level; Kumaon (rb13) stays untouched as the legacy reference. One region setting decides scale (1 for the corridor; the legacy region keeps its numbers until retired), read by BOTH the generator and the game (replacing the hard-coded copies).
3. **Order**: coordinate + scale source → extraction/provenance → corridor network with real widths → terrain encoding → mesh/collision/graph from one width model → acceptance on the corridor → traffic on the corridor geometry (unchanged) → grip/lighting/day-night on the corridor → jobs/save/minimap → packaged validation.
4. **Old vs new comparison**: the same acceptance metrics on rb13 and on the corridor; side-by-side frames at named places.
5. **Retire legacy** compression-only code only after the corridor passes; never scale the prototype across the map before that.

## 9. Prototype and acceptance plan (the corridor)
Acceptance before any wider rollout (each as an automated test or recorded evidence):
- 1:1 horizontal and vertical (distance between named places, elevation of named places vs DEM within its stated accuracy);
- road length vs OSM, centreline offset, width provenance (source / estimate with method and confidence), curvature and bend spacing preserved;
- mesh, collision and graph widths identical;
- every hairpin classified by swept path for the rigid truck;
- no NaN / invalid bounds; coverage vs OSM per class;
- the 20 traffic scenarios green with no widening, including on the corridor geometry;
- rigid truck drives every corridor road it is allowed on; wet/ice stopping distances within sourced bands;
- one complete job loop with save/resume;
- packaged build: 0 frames over 100 ms in a 10-minute scripted drive, budgets set from the measured baseline.

## 10. Rollback strategy
- Repository: `backup_phase0_20261029` (bundle of all refs, LFS objects, level tars, configs, road data; `restore.md`, `MANIFEST.sha256`).
- Per-area commits (input, roads, traffic, grip, sky) are independently revertible.
- The legacy Kumaon level and rb13 data remain playable; the corridor is additive.
- Private copies (`HtsDev*`) keep in-progress work out of main until reviewed.

## 11. Verification (spot checks by the head session)
`Data/Jobs/economy.json:4` `clock_scale 19.0`; `HtsDriveHud.cpp:520` `* 19.0 / 1000.0`; `AltitudeScale = 10.f` at `HtsTruckPawn.h:73`, `HtsWorldStateSubsystem.h:53`, `HtsSkyWeatherActor.h:148`; `AerialPerspectiveScale = 8.f` at `HtsSkyWeatherActor.h:171`; `HtsNetworkOps.cpp:1019` `C.RealMetres = Lc * 19.0`; `HtsGeoRef.h:23` `LandscapeZScale = 160.0`; `HtsNetworkOps.h:370` width floor; `HtsVehicleSim.cpp:235` `Out.Mu = 1.0`. All confirmed. Counts per stage and per file are from the scans (not re-counted by the head).

## 12. Expected impact on the playable game
- During the migration the current game (Kumaon, 19:1) stays playable; nothing is removed.
- The first 1:1 milestone is smaller in area (one corridor, roughly 25-50 km of real road) but every road is real: real hairpins, real widths, real grades. A job between corridor towns takes real driving time (about 1-1.5 h for a 40 km mountain run, ESTIMATE).
- Traffic encounters on narrow roads become frequent and must be resolved by real manoeuvres (yield, reverse, wait), which is the game's intended identity.
- Saves from the old map keep money, reputation and stats; the stored position and an in-flight job from the old scale are reset.

---

## 13. Refinement 1 (30 Oct): road session's per-stage table

Source: `HtsDevRoad1to1/Docs/ROAD_SOURCE_FORENSICS.md` section 10 (copy `claude_temp/r1to1/impact_section.md`). All its figures are estimates made by reading the code. The road session has also built and tested the Almora-Ranikhet corridor stage: 16 of 16 acceptance tests and 147 self-test checks pass. Note that the corridor is 25 x 17 km.

| Stage | Verdict | Corridor (L / likely / H days) | Whole map (L / likely / H days) |
|---|---|---|---|
| S1 Extract | KEEP | 0 / 0.5 / 1 | same |
| S2 Network build | SUBSTANTIAL | replaced by the corridor stage | 3 / 5 / 8 |
| S3 A* routing | OBSOLETE AT 1:1 | 0 | 0 |
| S4 Finalize + structures | SUBSTANTIAL | n/a | 5 / 8 / 13 |
| S5 Prepare | ARCHITECTURAL | 4 / 7 / 12 | 8 / 13 / 20 |
| S6 Carve + terrain | SUBSTANTIAL (corridor) / ARCHITECTURAL (whole map) | 4 / 6 / 10 | 10 / 15 / 25 |
| S7 Mesh | SMALL | 2 / 4 / 7 | same |
| S8 Collision (+ NaN gate) | KEEP | 0.5 / 1 / 2 | same |
| S9 Lane graph | SUBSTANTIAL | 3 / 5 / 8 | same |
| S10 Acceptance | small: N40 done; N09/N18 obsolete; N46/N47 retuned | 2 / 3 / 5 | same |
| S11 Level tools | ARCHITECTURAL (whole map) | 3 / 5 / 8 | more |
| S12 Signs / environment | SUBSTANTIAL (whole map) | 1 / 3 / 5 | more |
| S13 Game consumers (other owners) | small each | 2 / 4 / 6 | same |
| **Total, road pipeline** | | **15 / 25 / 42** | **45 / 74 / 116** |

Effect on section 6:
- For the corridor milestone, the road-pipeline items (1, 3, 4, 5, 6, 7, 18) had been estimated at 34 / 61 / 101 days. The road session's corridor figure, 15 / 25 / 42, is lower because part of that work is already done.
- Corrected milestone estimate: about **65 / 110 / 185 days**, against 82 / 145 / 240 before. The non-road items are unchanged until the traffic session's table arrives.
- New figure: **whole map at 1:1, road pipeline only: 45 / 74 / 116 days.**

Corrections to the head's scan:
- 14 hard-coded 8129/8128 code sites outside tests, not 12.
- 7 literal x19 sites confirmed, plus `HtsDriveHud.cpp:520` (x19) and `HtsBuildingPlacer.cpp:962` (x10).
- Height range: U16 +-409.6 m (819 m of relief) confirmed.
- The 46,340 vertices-per-side array cap is confirmed.

Saves: `HtsProgress` stores `LastRegion` beside `LastX/Y/Z`, so a position can be keyed by region. Whether loading validates the position against the current level is not verified; section 3 Save/load still applies.

Data finding that affects scope:
- In the corridor, 0 of 83 roads carry an OSM `width`. In the whole region 1 of 1,979 does.
- The region has 2 `highway=street_lamp` nodes and 1 `lit` way.
- So every corridor width is a labelled IRC class estimate, and streetlights will be "unknown" almost everywhere (no invented lamps).
- Better widths or lamp positions need another evidence source (field survey or licensed imagery measurements). That is a product decision for later.

## 14. Refinement 2 (30 Oct): traffic session's per-component table

Source: the traffic session notes, `traffic_phase3_impact_table.md`: 13 rows with verdict, files and lines, reason from the code, effort, test impact and graph-format dependencies. All figures are estimates.

**Verdicts:**
- KEEP: budget, motion/contact, lamps, junctions (small changes).
- SMALL: graph/loader, road + locator, spawn, UE glue.
- SUBSTANTIAL: passing places, driver, traffic world.
- REPLACE: the meeting director, replaced by `HtsNegotiation`, already built and tested headless.

**Traffic total: 27.5 / 46.5 / 74 engineer-days.** That includes in-game validation (3 / 5 / 8). Section 6 item 8 had 15 / 25 / 40, so traffic is the largest single item and was under-estimated by the head.

**Tests (producer requirement 8):**
- The existing traffic suite has 474 tests; 443 was a stale count. None was changed or retired so far, and all 474 pass before and after.
- 53 new tests in separate files: Envelope 12, Manoeuvre 13, Negotiation 7, Scenario 20, ScenarioFuzz 1. Total 527/527 green; ASan 54/54 clean.
- Expected at integration (keyword-scan estimate): about 55 old tests updated and about 18 retired, each with a recorded reason.
- Honest gap: the intermediate red-run logs were overwritten; `claude_temp/traffic_p3/logs/RED_RUNS.md` was transcribed from session output. The baseline, green and ASan raw logs are kept, and every run is kept from now on.

**Corrected milestone estimate (first playable 1:1 corridor):** about **78 / 132 / 219 engineer-days**. That is section 13's 65 / 110 / 185 with item 8 replaced by the traffic session's figure.

The rigid truck's front overhang is agreed by both sessions at 1.307 m, from one source.

### 14.1 Update (30 Oct): junction metering
Real-width junction arms can be too narrow for two trucks to pass, and at busy junctions that leads to gridlock. To prevent it, the traffic session adds per-junction metering, built on SetRoadClosed. While metering is engaged, only one arm at a time carries inbound traffic. The other arms are closed at their far ends, where vehicles have room to wait. Metering engages before a second inbound queue forms. Cost: +3 / +5 / +8 engineer-days. Traffic total: 30.5 / 51.5 / 82. Milestone (first playable 1:1 corridor): about **81 / 137 / 227 engineer-days**.
