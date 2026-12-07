# HimalayanTruckSim — Project Master Discovery Assessment

Status: **DRAFT for the producer's review** (29 Oct 2026). Read-only discovery: no source, asset, Blueprint, plugin, config, lighting, physics or road-generation change was made; no build, cook, shader compile or GPU job was started; no editor lock was taken; no other session was interrupted. Repository read at HEAD `060eb130f` (29 Oct 12:40), branch `main`.

Prepared by the head Claude session ("Folder study and documentation", Opus 5.5, effort xhigh) with read-only helper agents (Sonnet 5.5): three code/doc explorers and two web-research agents. Every helper claim that matters was spot-checked in source (section "Verification" at the end).

This document supersedes nothing by itself. It builds on and corrects `Docs/PROJECT_ASSESSMENT_2026-10-28.md` (28 Oct discovery; see finding C-08 about its git state), `Docs/PERFORMANCE.md`, `Docs/PERF_INVESTIGATION_REPORT_2026-10-29.md` and `../KNOWN_ISSUES_SCAN_2026-10-28.md`. It is not a master directive: the Master Development Directive is written only after the producer reviews this.

## How to read this report

Status classes (as requested):
**IMPLEMENTED AND VERIFIED** (code + tests + shown working in the real game/package) ·
**IMPLEMENTED BUT NEEDS VALIDATION** (code + tests, not shown in the real game) ·
**PARTIALLY IMPLEMENTED** · **IMPLEMENTED INCORRECTLY** · **MISSING** · **PLANNED** (written plan, no code) · **PROPOSED** (this report's suggestion) · **UNKNOWN** (cannot be established read-only; the reason is given).

Finding IDs are `<section letter>-<nn>`. Each finding row gives: status, evidence (paths), confirmed/suspected, severity (S1 critical … S4 minor), recommendation with Build/Buy/Use-Unreal/Hybrid/Defer, impact (performance / visual), complexity (L/M/H), dependencies and required validation. Where a row would repeat, columns are merged.

A source file or a folder is never taken as proof that a feature works. "Shown working" means a film, screenshot, packaged run or measured log recorded in the repository or its evidence folders.

Paths are relative to `D:\HimalayanTruckSim_UE\HimalayanTruckSim\` unless they start with `..\` (= `D:\HimalayanTruckSim_UE\`).

---

## A. Executive summary

**What we have.** A C++-only Unreal 5.8.3 project (0 project Blueprints, by design) built as plain-C++ simulation cores with thin Unreal glue and ~1,700 standalone unit tests. The strongest systems are real and tested: a custom heavy-truck physics core validated against braking/rollover/gradeability standards (L-01, L-02), an astronomical day/night + altitude weather system (I-01, K-01), a tiered traffic AI that already negotiates narrow roads by reversing, yielding and waiting at hairpins (M-01, M-02), and an editor-only OSM-to-level generator with 91 acceptance tests per run (F.1). Nothing needs to be bought: for every major system the custom or built-in option beats what the market offers on UE 5.8 (section S).

**What is wrong.** The problems are mostly *decisions and glue*, not missing engines:
1. **The map's 19:1 compression and the "two trucks always pass" width rule erase what makes Himalayan roads Himalayan**: real hairpins cannot survive the compression, every road is widened, so the narrow-road traffic logic rarely triggers (B-01, F-01, F-02). This needs the producer's decision (AA-01, AA-02) before more road-algorithm work.
2. **Systems are built but not connected or not proven**: weather never changes grip (mu = 1 everywhere, K-02), the headlights are modelled but never filmed (J-02), trailers are off (L-04), the job loop has never been played end to end (O-02), key remapping is not applied (P-03).
3. **Repository and release integrity are at risk**: the level is not in git, config differs from git, 473 commits exist only on this laptop, a stale index already deleted a document (C-08, U-04); OSM-derived data ships in the package with an unresolved ODbL question (T-01, E-04); real-brand residue remains (T-02).
4. **Measurements need trust before budgets**: the input re-scan freeze (R1) dominated every frame-time number; its fix is validated in a private copy and awaits approval (P-05); the same exe measured 31 fps one day and 69 fps the next for reasons not yet proven (R-01).
5. **No streetlights and no lighting data** (J-01); night darkness has suspected exposure causes (I-02).

**What to do, in order.** P0: repository integrity, merge R1 after approval, trusted baseline, NaN-bound cells, packaging + licence register. P1: decide scale and width and apply them to ONE corridor (Almora-Ranikhet or Almora-Bhowali); swept-path-aware generation and routing; grip glue; night validation; a played job loop. P2: streetlights from data, HLOD/foliage, cliff realism, audio ambience, asset standard. P3: trailers, damage, ownership, company. P4: off-road, pedestrians/animals, other regions, consoles (section Z).

**What to preserve.** The plain-C++ core + test pattern, the primary-source physics validation, the traffic meeting logic, the astronomical sky, the reproducible generator runs with acceptance tests, the evidence-first performance process, the decision log.

**Vertical slice.** One real corridor with recognisable hairpins drivable by one validated RHD truck, grip from weather, working night lighting, one scripted narrow-road meeting with a bus, one complete delivery job with save/resume, stable 60 fps packaged with 0 frames over 100 ms (section X).

**Decisions only the producer can make:** 20, listed in section AA (scale, widths, trailers, hardware, freeze scope for grip, realism depth, company depth, UI stack, OSM legal route, brands, backup/push, version control, quality tiers, D3D11, mods, platforms, seasons, multiplayer, initial boundary).

---

## B. Confirmed game identity and product vision

**What the repository says the game is (EXISTING documents):** a realistic PC truck simulator on real Uttarakhand mountain roads, ETS2 / SnowRunner for gameplay, RDR2 / GTA V for visual ambition (added only by `Docs/MASTER_DIRECTIVE_2026-10-28.md` §1), The Bus / Alaskan Road Truckers for weather, fatigue and wet-road look (`CLAUDE.md` R1). Three pillars: realism, optimisation (60 fps 1080p High on the target laptop), "the toughest hills players love" (`Docs/GAME_DESIGN.md` "Pillars"). Premise: a young Kumaoni driver takes a job, truck career first, bus career later (`Docs/GAME_DESIGN.md`, `Docs/GAME_SCOPE.md` §6). Single-player, offline (`Docs/SECURITY_POLICY.md`).

**The world is a compressed real map**: OSM roads + SRTM terrain, 19:1 horizontal, 10:1 vertical, real kilometres shown and paid (`Docs/KUMAON_MAP.md` §1; `Plugins/HtsWorldGen/.../HtsGeoRef.h:16-17`). First region `uttarakhand`: a 16.256 km square landscape covering ~309 km real (`Docs/UTTARAKHAND_MAP.md`). Almora, Nainital, Haldwani, Kainchi Dham, Ranikhet, Bageshwar, Bhimtal all lie inside it.

| ID | Finding | Class | Evidence | Sev | Recommendation |
|---|---|---|---|---|---|
| B-01 | The **compressed-map decision (19:1 / 10:1) is the single most consequential product decision** and it conflicts directly with the new brief ("do not smooth out actual hairpins", "do not artificially widen every road", "people familiar with Uttarakhand must recognise the roads"). At 19:1 a real 10-25 m hairpin becomes 0.5-1.3 m, so it cannot be driven; only 90 of 28,660 OSM hairpin-like bends survive; prepared roads turn 80-118°/km against 529-772°/km in OSM; slopes are ~1.9× real (14 % game ≈ 7.4 % real). | IMPLEMENTED (by design) — conflicts with the vision | `Docs/Research/TOUGH_ROADS_GAME_SCALE.md:6-8`, `Docs/Research/TOUGH_ROADS.md:285`, `Docs/DECISIONS.md:353` (D-GRD1), `Docs/MAP_ACCURACY.md` item 2 | S1 (product) | **Owner decision AA-01.** Options: (a) keep 19:1 everywhere (ETS2 model; recognisable towns and landmarks, not recognisable road shapes); (b) a much lower compression (e.g. 3-5:1) on a small hero region (Almora–Ranikhet–Bageshwar triangle) so real hairpins survive at truck scale, the rest at 19:1; (c) 1:1 hero corridor. This report recommends (b) evaluated on ONE corridor first (PROPOSED), because every road-quality complaint in section F traces back to compression. |
| B-02 | **The USP candidates that already have real code**: narrow-road negotiation by traffic (meeting director with reverse/yield, section M), astronomical day/night + altitude weather (section K), truck physics validated against standards (section L), Indian road furniture/signs (section F). Candidates with **no code**: company building / fleet, pedestrians/animals, streetlights, damage. | EXISTING / MISSING | sections L, M, O | — | Lead the slice with what is real: mountain driving + narrow-road traffic + day/night/weather. Company/fleet is P3 (section Z). |
| B-03 | Vision documents disagree on details (starting money: "no money" vs Rs 25,000 vs "Rs 25,000 loan"; proof sprint never closed; trailer target 12 Dec "confirm after proof sprint"). | EXISTING contradiction | `Docs/GAME_DESIGN.md`, `Data/World/progress_rules.json`, `Docs/STORY_AND_OPENING.md`, `Docs/_archive/PROOF_SPRINT.md` | S3 | Resolve in the Master Directive's product section; one source of truth for scope (`Docs/GAME_SCOPE.md`, refreshed). |

---

## C. Current architecture inventory

### C.1 Modules, targets, plugins (EXISTING)

| Unit | Type | Size (code) | Role | Depends on |
|---|---|---|---|---|
| `Source/HimalayanTruckSim` | Runtime game module | Vehicle 21 files / 6.5 k lines glue + `Vehicle/Core` 49 / 11.5 k; World 17+22 / 7.2 k; UI 24+22 / 10.5 k; Jobs 16; Toll 4; Input 4; Audio 4 | pawn, physics bridge, HUD, audio, weather, UI, jobs, toll, input | Core, Engine, EnhancedInput, PhysicsCore, Chaos, Niagara, Json, HtsTraffic, HtsTrafficCore; private UMG/Slate/CommonUI/AudioMixer/RenderCore; `dinput8.lib` |
| `Source/HimalayanTruckSimEditor` | Editor module | 6 files / 2.1 k | vehicle asset builder, weather asset builder, weather automation tests | HimalayanTruckSim, RoadBuilder, Landscape, PCG, Water, MaterialEditor |
| `Plugins/HtsTraffic` | Runtime (Core + glue) + Editor | 12.4 k core / 3.9 k glue / 2.7 k editor | traffic brain, actors, lamps | HtsTrafficCore ← HtsTraffic ← HtsTrafficEditor |
| `Plugins/HtsWorldGen` | **Editor only** (both modules) | 68 k lines | OSM → network → carve → road cells → furniture, buildings, forest, signs, lane graph, acceptance tests | — (never ships) |
| `Plugins/RoadBuilder` | Runtime + Editor (third-party, MIT, ported to 5.8) | 13 k | legacy road tool; content ships in the package | — |
| `Plugins/HtsRoads` | Editor | 0.3 k | first importer, superseded | — |
| Targets | Game + Editor (`Source/*.Target.cs`, BuildSettings V7) | — | no Server/Client/Test target | — |

Evidence: `Source/*/*.Build.cs`, `Plugins/*/*.uplugin`, `HimalayanTruckSim.uproject`, counts from `Docs/PROJECT_ASSESSMENT_2026-10-28.md` §2.2 (re-checked: no commit touched `Source/` or `Plugins/HtsTraffic` after 28 Oct 22:00).

Dependency direction (EXISTING, no cycle found):

```
                 +-------------------------+
                 |  HimalayanTruckSimEditor |  (editor)
                 +-----------+-------------+
                             | uses
   +-------------------------v--------------------------+        +-----------------------+
   | HimalayanTruckSim (game module)                     |        | HtsWorldGen (editor)  |
   |  Vehicle/Core (plain C++) <- Vehicle glue (pawn)    |        |  Core: OSM, network,  |
   |  World/Core (HtsEnv, HtsWorld) <- subsystems/actors |        |  carve, mesh, graph,  |
   |  UI/Core <- Slate/CommonUI screens                  |        |  acceptance tests     |
   |  Jobs/Core <- Economy subsystem; Toll; Input; Audio |        +-----------+-----------+
   +-------------------------+---------------------------+                    | writes files
                             | links                                          v
   +-------------------------v---------------------------+     Data/Generated/<region>/road_graph.json,
   | HtsTraffic (glue) -> HtsTrafficCore (plain C++)     |<--- road cells (.hrc -> imported static meshes),
   +-----------------------------------------------------+     furniture/building/forest manifests
```

### C.2 Pattern and quality

| ID | Finding | Class | Evidence | Sev | Recommendation / validation |
|---|---|---|---|---|---|
| C-01 | **Plain-C++ cores with thin Unreal glue** for vehicle, environment, UI model, jobs, traffic; each core has a standalone test program (≈1,700 `HTS_TEST` cases). This is the project's strongest architectural asset: testable without the editor, deterministic, replaceable glue. | IMPLEMENTED AND VERIFIED (as a pattern) | `Vehicle/Core/HtsVehVehicle.h:1-3`, `Tests/*`, `Plugins/HtsTraffic/Tests`, `Docs/ENGINEERING_RULES.md` rule 1 | — | **Preserve.** Make it a written rule in the Master Directive (core has no UObject; glue owns UObjects; tests per core). |
| C-02 | **Runtime vs editor separation is correct** for the generator (editor-only modules) and tools; **exception:** the third-party `RoadBuilder` runtime module and its content ship in the package although no runtime code uses it. | EXISTING / IMPLEMENTED INCORRECTLY (packaging) | `Plugins/RoadBuilder/*.uplugin`, `..\Packaged\Win64Dev\Manifest_UFSFiles_Win64.txt`, assessment 28 Oct §7.2 | S3 | Use Unreal: give RoadBuilder `TargetAllowList: Editor` after checking no shipped asset references it (reference viewer). Validate with a cook diff. Low complexity, after the freeze. |
| C-03 | **The pawn is the coupling hub**: `AHtsTruckPawn` (1,928 lines, 48 includes) wires physics, traffic, view/cockpit/mirrors, economy, UI, input devices, world state, audio, smoke, lamps. Other big files: `HtsTrafficSubsystem.cpp` 1,581, `HtsDriver.cpp` 1,509, `HtsNetworkOps.cpp` 3,495. | EXISTING | `Source/HimalayanTruckSim/Vehicle/HtsTruckPawn.cpp` | S3 | Do not refactor during the freeze. Later: split the pawn into components by responsibility (lamps, camera, cockpit, input) only when a change needs it; no new layers. |
| C-04 | **No event bus; subsystems call each other directly**; 11 delegates in total. Acceptable at this size; becomes a coupling cost when more systems react to world time / weather. | EXISTING | grep `DECLARE_*DELEGATE` | S4 | PROPOSED: one read-only "world clock + environment sample" interface that consumers poll (already how `UHtsWorldStateSubsystem::SampleAt` works) instead of adding an event bus. |
| C-05 | **Runtime files read by project-relative path and assets loaded by string path** (99 load/soft-reference sites): the cooker cannot see them; two cooks missed content until `DirectoriesToAlwaysCook` was added. | IMPLEMENTED INCORRECTLY (robustness) | `Config/DefaultGame.ini` packaging section, commit `7c5511a1e`, assessment §2.7 item 4 | S2 | Use Unreal: Asset Manager primary asset types / soft references in data assets for assets; keep JSON for data but read it through one loader. Validation: a test that lists by-path assets and compares with the cook set. |
| C-06 | **Duplicated loaders**: catalogue JSON read by traffic, pawn and audio separately; five separate `FFileHelper::LoadFile*` sites for runtime data. | EXISTING | `HtsVehicleCatalogue.cpp`, pawn, `HtsVehicleAudio.cpp`; `Docs/PERFORMANCE.md` F | S3 | One data-loading service in the game module (Build). Low complexity. |
| C-07 | **Whole-world actor iterators in per-frame code** (`TActorIterator` in `HtsTrafficSmoke.cpp:147`, `HtsVehicleAudio.cpp:641`, `HtsWorldStateSubsystem.cpp` ×5). | EXISTING, cost UNMEASURED | assessment §2.7 item 2 | S3 | Registry joined in BeginPlay (Build), only after Insights shows a cost. |
| C-08 | **Repository integrity:** (1) `Docs/PROJECT_ASSESSMENT_2026-10-28.md` was accidentally deleted from git by commit `046be4153` (stale index) and now exists only as an untracked file; (2) the baked level (`Content/__ExternalActors__`, road cells) has not been committed since 28 Oct 02:13 although the level now holds the rb13 re-bake; (3) `Config/DefaultEngine.ini` and `HimalayanTruckSim.uproject` are `skip-worktree` and differ from HEAD (HEAD: hardware-RT Lumen on, traffic/worldgen plugins missing); (4) 473 commits are unpushed (no off-machine copy since 23 Oct). | CONFIRMED | `git show --stat 046be4153`, `git log -- Content/__ExternalActors__`, `git ls-files -v` (`S` flags), `git rev-list --count origin/main..HEAD` = 473 | **S1** | P0. Producer decisions AA-12/AA-13 (backup/push policy, level commit policy). Restore the deleted doc. A clean clone must build and open the same level. Validation: clean-clone build in a scratch folder. |
| C-09 | **Architecture is understandable** for a new engineer *per system* (each core has a doc and tests), but **not as a whole**: 72 docs in `Docs/`, two governing directives, a 2026-10-18 `CLAUDE.md` partly out of date, decisions spread over `DECISIONS.md` (1,100+ lines). | EXISTING | `Docs/` listing, `CLAUDE.md` banner "partly out of date" | S2 | One architecture overview page + system ownership map (section V) + ADR index. Delete or archive stale handover text. |

### C.3 System ownership map (current, by Claude session; humans not yet assigned)

| System | Code location | Current owner (session) | Doc |
|---|---|---|---|
| Truck physics, cockpit, cameras | `Vehicle/`, `Vehicle/Core` | truck-physics / HUD-camera sessions (idle) | `DRIVING.md`, `Research/TRUCK_PHYSICS_REFERENCE.md` |
| Input devices | `Input/`, `Vehicle/Core/HtsVehControls.h` | r1-validation (R1 fix, private copy) | `INPUT_DEVICES.md` |
| Roads / world generation | `Plugins/HtsWorldGen` | road-fixes, road-rebake | `HTS_WORLDGEN_PLUGIN.md`, `RUNBOOK_ROADS.md` |
| Traffic | `Plugins/HtsTraffic` | traffic / traffic-bodies sessions (idle) | `TRAFFIC_SYSTEM.md` |
| Sky / weather | `World/`, `World/Core/HtsEnv*` | sky session (idle) | `WEATHER_SYSTEM.md` |
| UI | `UI/` | UI session (idle) | `UI_SYSTEM.md` |
| Jobs / economy / tolls | `Jobs/`, `Toll/` | toll session (idle) | `TOLL_SYSTEM.md`, `GAME_SCOPE.md` |
| Audio | `Vehicle/Core/HtsAud*`, `Audio/` | audio session (idle) | memory `vehicle-audio-v3` |
| Performance | `Docs/PERFORMANCE.md` | render-perf / head | `PERFORMANCE.md` |

---

## D. Blueprint and C++ audit

| ID | Finding | Class | Evidence |
|---|---|---|---|
| D-01 | **The game is C++ only.** Project-owned Blueprints: **0** (no `BP_`, `WBP_`, `ABP_` asset under `Content/HimalayanTruckSim`). The folder `Content/HimalayanTruckSim/Blueprints` is **empty by design**: `CLAUDE.md` Plan "Code in C++ with data assets; Blueprints only as thin wrappers", `Docs/README.md` standing rule "always C++". No gameplay Blueprint exists anywhere else either. | CONFIRMED | `find Content -iname 'BP_*'` (this session) |
| D-02 | **All 24 Blueprint assets in the project belong to third-party packs**: `VehicleVarietyVol2/Blueprints` 16 `BP_` (Chaos demo cars, wheels, game modes) + 4 `ABP_` anim Blueprints; `Modern_Gas_Station/Blueprints` `BP_Lamp_1/2`; `Realistic_Starter_VFX_Pack_Vol2` `Spawn_Particle` + demo-room BP; `ThirdParty/PN_interactiveSpruceForest/Blueprints` `PN_Bending_Component`, `PN_GlobalUpdater`. The traffic code references only VehicleVarietyVol2 **meshes** (`Plugins/HtsTraffic/Source/HtsTraffic/Public/HtsTrafficSubsystem.h:126-147`), never its Blueprints; the pack is no longer a traffic fallback (`HtsTrafficSubsystem.cpp:877`). | CONFIRMED (by file name; binaries not opened) | `find Content/*/Blueprints` |
| D-03 | **Data-driven systems (entirely):** vehicle catalogue and specs (`Data/Vehicles/catalogue.json` → `UHtsVehicleDef`/`UHtsVehicleSpec` data assets `DA_*`), jobs/cargo/economy (`Data/Jobs/*.json`), world map and progression (`Data/World/*.json`), UI strings and presets (`Data/Ui/*.json`), input device profiles (`Data/Input/device_profiles.json`), traffic graph (`road_graph.json`). | EXISTING | `Data/` tree |
| D-04 | **C++ + data assets** (no Blueprint logic): vehicles (data assets generated by the editor tool `CreateVehicleAssets`), weather materials (built by C++ `HtsWeatherAssets.cpp`). | EXISTING | `Source/HimalayanTruckSimEditor/` |
| D-05 | **Systems combining C++ and Blueprint:** none. | CONFIRMED | D-01 |

Recommendation (PROPOSED): keep C++ + data. Allow Blueprints only for (a) designer-tunable presentation (camera shakes, VFX spawn rules), (b) third-party content that ships as Blueprint, each with an owner and a reason. Write this rule into the Master Directive so the empty folder is not mistaken for missing work.

Class inventory: see the module table in C.1 and the full list in Appendix 1 (filled from the inventory helper).

---

## E. Geographical data and licensing

Research method: official provider pages (web, 29 Oct 2026), OSM Foundation guidelines; anything not confirmed at a primary page is marked UNVERIFIED. **[LEGAL]** = needs professional review before commercial distribution. No dataset was downloaded.

### E.1 What the project uses today (EXISTING)
OSM Geofabrik extracts (central-zone, northern-zone, nepal; 2026-10-19), SRTM GL1 1 arc-second tiles N28-N31 x E077-E081, Natural Earth (borders, world map). No imagery, no building-footprint or land-cover dataset besides OSM. Credits on the in-game credits screen: OSM (ODbL, with the copyright link), SRTM, Natural Earth (`Data/Ui/strings.json:8,298`).

### E.2 Elevation sources for Almora (all cover Almora)

| Source | Resolution | Stated accuracy | DSM / DTM | Acquired | Access / commercial use / attribution | Integration | Ref |
|---|---|---|---|---|---|---|---|
| SRTM GL1 v3 (in use) | 1" (~30 m) | mission spec 16 m abs. vertical LE90, 20 m horizontal CE90 (secondary); USGS: nearer +-10 m | surface (radar) | Feb 2000, static, void-filled | NASA open data, no restriction; citation requested; no endorsement implied | HGT int16, EGM96 (secondary) | https://www.earthdata.nasa.gov/data/catalog/lpcloud-srtmgl1-003 |
| NASADEM | 1" | catalogue gives none; ~4.7 m RMSE near Dehradun (snippet, UNVERIFIED) | surface | SRTM reprocessed with ICESat control, ASTER, AW3D30 | NASA terms | HGT | https://www.earthdata.nasa.gov/data/catalog/lpcloud-nasadem-hgt-001 |
| **Copernicus GLO-30** | 30 m | abs. vertical < 4 m LE90; relative < 2 m (slopes <= 20 %); horizontal < 6 m CE90 | **surface (DSM)** | TanDEM-X Dec 2010 - Jan 2015; versioned releases | free worldwide licence, registration; redistribution needs the DLR/Airbus notice; licence PDF wording UNVERIFIED **[LEGAL]** | GeoTIFF, EGM2008; water flattened | https://dataspace.copernicus.eu/explore-data/data-collections/copernicus-contributing-missions/collections-description/COP-DEM |
| Copernicus GLO-90 / EEA-10 | 90 m / 10 m | as GLO-30 | DSM | — | GLO-90 open; EEA-10 Europe only, restricted | — | same |
| JAXA AW3D30 v4.1 | 1" | 5 m std. dev. (via OSM wiki) | surface | 2006-2011, v4.1 Apr 2024 | free, registration, credit "(c) JAXA"; explicit commercial grant NOT verified **[LEGAL]** | GeoTIFF, EGM96 | https://www.eorc.jaxa.jp/ALOS/en/aw3d30/terms.htm |
| FABDEM | 1" | MAE in forest 2.88 m (vs 5.15 m GLO-30) | **bare earth (DTM)** | derived from GLO-30 | **CC BY-NC-SA 4.0 = no commercial use** (secondary; primary page not opened; commercial licence via Fathom) **[LEGAL]** | GeoTIFF | https://www.fathom.global/product/fabdem/ |
| ISRO/NRSC CartoDEM (Bhuvan) | ~1" | ~8 m vertical at 90 % (NRSC FAQ) | surface | static | registration, 20 tiles/day, single-user non-transferable licence, no internet hosting, no explicit commercial grant **[LEGAL]** | tiles | https://bhuvan.nrsc.gov.in/wiki/index.php/Frequently_Asked_Questions |
| Airbus WorldDEM Neo | 5 m | 1.4 m LE90 (UP42) | DSM + DTM | 2017-2021 | commercial; India terms UNVERIFIED; may fall under India's high-accuracy threshold **[LEGAL]** | — | https://docs.up42.com/data/datasets/worlddem-neo |
| Intermap NEXTMap, Vantor (ex-Maxar) Precision3D | 1 m class | vendor | DSM + DTM | — | quote basis; India coverage/terms UNVERIFIED **[LEGAL]** | — | https://docs.up42.com/data/datasets/nextmap |

**India geospatial rules** (DST Guidelines 15 Feb 2021; National Geospatial Policy 2022): law-firm summaries state a threshold of 1 m horizontal / 3 m vertical accuracy; finer data must be owned and stored by Indian entities, foreign entities may only license it; coarser data is liberalised (primary DST text not opened: UNVERIFIED) **[LEGAL]**. 30 m global DEMs are far coarser than the threshold. Sources: https://khaitanco.com/thought-leaderships/New-Guidelines-on-Liberalisation-of-Acquisition-and-Production-of-Geospatial-Data, https://www.indiaenvironmentportal.org.in/reports-and-documents/national-geospatial-policy-2022.

| ID | Finding | Class | Sev | Recommendation |
|---|---|---|---|---|
| E-01 | **No free bare-earth DEM with clear commercial rights was found for Almora.** All free 30 m options are surface models (trees and buildings included); FABDEM is bare earth but non-commercial. For a 1:19 compressed map at 38 m real per landscape vertex the DSM/DTM difference (tree height, 10-30 m in forest) matters for road heights in forests, less for ridgelines. | CONFIRMED (research) | S2 | **PROPOSED:** evaluate Copernicus GLO-30 as the replacement of SRTM (newer, better stated accuracy) after legal review of the redistribution notice; correct road beds from the road profile (already done by the carve), not from the DEM; consider a licensed commercial DTM only for a 1:1 or low-compression hero corridor (AA-01), subject to the India rules. |
| E-02 | **Imagery may not be copied into the game**: Bing and Esri permit tracing for OSM only; Google prohibits 3D reconstruction and commercial use of Earth content; Sentinel-2 (10 m) and Landsat (30 m) are free incl. commercial with a source notice (Sentinel: "Contains modified Copernicus Sentinel data [year]"); Bhuvan imagery has no explicit commercial grant. | CONFIRMED (research) | S2 | Use Sentinel-2 / Landsat only as colour reference for land-cover masks; never ship Bing / Esri / Google imagery. |
| E-03 | **Footprints and land cover available**: Google Open Buildings v3 (CC BY 4.0 or ODbL, India covered); Microsoft Global ML Building Footprints (**README now says CDLA-Permissive-2.0**, older sources say ODbL; check per release); ESA WorldCover 10 m (CC BY 4.0, 2020/2021); Hansen Global Forest Change (CC BY 4.0). | CONFIRMED (research) | S3 | Candidates to improve village extents and forest masks (P2), each with its credit line. Mixing with OSM building data triggers ODbL share-alike questions (Horizontal Map Layers guideline) **[LEGAL]**. |

### E.3 OpenStreetMap licence (ODbL 1.0) as it applies to this game

Facts (https://opendatacommons.org/licenses/odbl/1-0/ and OSMF Community Guidelines):
- A **Produced Work** (images, audiovisual material) needs only a notice that it contains OSM data under ODbL (§4.3). The OSM Legal FAQ says a game using OSM data is a produced work. Attribution in a game may sit in a splash screen, in-game view, menu or credits (https://osmfoundation.org/wiki/Licence/Attribution_Guidelines). **The project meets this today** (credits screen).
- A **Derivative Database** used publicly (distributed) must be offered under ODbL, with the whole database or the alterations / method made available (§4.4, §4.6). A distributed machine-readable file derived from a substantial part of OSM is the usual Derivative Database case; the "Substantial" guideline sets the bar around ~100 features or an area of ~1,000 inhabitants (https://osmfoundation.org/wiki/Licence/Community_Guidelines/Substantial_-_Guideline).
- Format conversion alone is a "trivial transformation" (proposed guideline); added or corrected data is not.

| ID | Finding | Class | Sev | Recommendation |
|---|---|---|---|---|
| E-04 | **The package stages OSM-derived data files** (T-01: region data, minimap road lines, map atlases) and traffic needs the 185 MB road graph (N-05). These are database-like files from far more than a "substantial" part of OSM, with project-made alterations (re-routing, switchbacks, closures, widening). Under the guidelines they are likely a Derivative Database, which would require offering them (or the alteration method) under ODbL. No OSMF text addresses games that ship extracted data. | SUSPECTED (not a legal conclusion) | **S1 [LEGAL]** | Ask counsel and the OSMF Licensing Working Group (legal-questions@osmfoundation.org) before the Steam release. Engineering options for counsel: (a) accept share-alike for the derived road database and publish it; (b) ship only rendered geometry (meshes, images) plus a graph reduced to what the game needs. Do not decide by engineering preference. |

### E.4 Coordinates and accuracy (EXISTING code)

| ID | Finding | Class | Evidence | Sev | Recommendation |
|---|---|---|---|---|---|
| E-05 | **Projection**: a local equirectangular (plate carree) projection, no declared datum/ellipsoid: `MetresPerDegLon = 111320 cos(Lat0)`, `MetresPerDegLat = 110574` (the equator value; true value at 30 N is ~110,852). Axes +X east, +Y south, +Z up; game metres = real / 19 horizontally, / 10 vertically; doubles throughout. Documented error: the flat map is +1.37 % too wide at 31.3 N, -1.43 % too narrow at 28.6 N, -0.25 % north-south; corners ~2.5 km off a distance-true map; places within 0.95 m real of OSM at their own coordinates. The project decided to keep it (a change shifts content up to 2.6 km and forces a full rebuild). | IMPLEMENTED (accepted error) | `Plugins/HtsWorldGen/Source/HtsWorldGenCore/Public/HtsGeoRef.h:7-45`, `Docs/MAP_ACCURACY.md` B1-B4 | S3 | Acceptable at 19:1. For a low-compression hero corridor (AA-01) use a proper projected CRS: Almora lies in UTM zone 44N (EPSG:32644, 78-84 E; scale distortion at Almora ~0.02 %, agent calculation). Epic's GeoReferencing plugin supports PROJ CRS strings in double precision (https://dev.epicgames.com/documentation/en-us/unreal-engine/georeferencing-a-level-in-unreal-engine). |
| E-06 | **Origin trap**: `FHtsGeoRef` defaults to the legacy Kumaon origin (29.60 N, 79.88 E); the active region `uttarakhand` is centred at 29.95 N, 79.30 E. Code that builds an `FHtsGeoRef` without the per-run region override would place content ~56 km off; not every call site was audited. | CONFIRMED (default) / risk SUSPECTED | `HtsGeoRef.h:12-13` (verified), `HtsWorldGenSettings.cpp:81`, `Data/Regions/regions.json` | S2 | Remove the default (force the region to be passed); a unit test that fails on a default-constructed georef. |
| E-07 | **GeoReferencing plugin is enabled but used only by third-party RoadBuilder** (`AOSMActor : AGeoReferencingSystem`); the game uses its own `HtsGeoRef`. **Large World Coordinates**: the level is +-812,800 UU, far inside the double-precision limits. | EXISTING | `HimalayanTruckSim.uproject:40`, `Plugins/RoadBuilder/Source/RoadBuilder/Public/OSMActor.h` | S4 | No change needed now. |
| E-08 | **Vertical datum**: SRTM / AW3D30 use EGM96, Copernicus uses EGM2008; mixing sources needs one geoid convention (difference at Almora UNVERIFIED). | EXISTING (risk) | E.2 | S3 | Record the vertical datum in the region metadata when the DEM changes. |
| E-09 | **OSM attribute coverage around Almora** (lanes, width, surface, lit, street lamps, hgv) is UNKNOWN: no published statistic was found, and the project's own extraction has no tag-coverage report. | UNKNOWN | E research; Appendix 2 | S2 | Build a tag-coverage report as part of `ExtractOsm` (counts per tag per road class inside the region) before deciding width/lighting rules (F-02, J-01). |

Regional authenticity (brief §3.3), what is automatic vs manual: topography, valleys, ridges, river valleys, forest distribution and settlement positions come automatically from DEM + OSM + land-cover data (EXISTING pipeline); real road alignment is automatic only as far as compression allows (F-01); settlement *character* (bazaar streets, temples, building styles), viewpoints and landmark set-pieces need manual art direction from reference photos (135 landmark assets exist, `Content/HimalayanTruckSim/Landmarks`); manual fixes need a data-driven override layer to survive re-bakes (G-04).


## F. OSM and road-generation audit

### F.1 The pipeline as it exists (EXISTING; editor-only plugin `Plugins/HtsWorldGen`, run headless as `UnrealEditor-Cmd -run=HtsWorldGen -Task=...`, dispatcher `HtsWorldGenCommandlet.cpp:33-51`)

| Stage | Task | Key files (`HtsWorldGenCore/Private` unless noted) | Output |
|---|---|---|---|
| 1. Extract | `ExtractOsm`, `BuildOsmLayers` | `HtsPbf.cpp`, `HtsOsmExtract.cpp`, `HtsOsmControls.cpp` | roads, water, land cover, places, buildings from Geofabrik `.osm.pbf` (central-zone, northern-zone, nepal; downloaded 2026-10-19), 365,214 ways used |
| 2. Network + routing | `BuildRoadNetwork`, `RouteRoads` | `HtsRoadBuild*.cpp`, `HtsRouteRoads.cpp` (port of `network.py` / `route_roads.py`) | hairpin/steep roads re-laid by A* in a corridor |
| 3. Finalize | `FinalizeRepair`, `FinalizePads`, `FinalizeLate`, `DataStructures` | `HtsFinalize*.cpp`, `HtsBridgeGaps.cpp` | `kumaon_roads.json` (thinning, repair, pads, heights, islands) |
| 4. Prepare (inside `Generate`) | `Generate` | `HtsRoadMesher.cpp:188-725`, `HtsNetworkOps.cpp`, `HtsNetworkSimplify.cpp` | Sanitize, WidenRoads, LinkFreeEnds, RestoreMainRoads, OpenBends, RelaxGrades, MarkStackedLegs, SplitCrossings, water/bridge/tunnel marks, **Switchbacks::Lengthen**, OpenBends, **Grades::SolveNetwork** (taut string), CloseSteepLinks, **Hairpins::WidenApexes** |
| 5. Carve terrain | inside `Generate` / `Carve` | `HtsCarver.cpp`, `HtsGenerate.cpp:395-476` | road bed carved into a landscape edit layer |
| 6. Mesh | inside `Generate` / `BuildMeshes` | `HtsRoadMesher.cpp`, `HtsStrip.cpp`, `HtsPadBuilder.cpp`, `HtsMeshCells.cpp`, `HtsFurniture.cpp` | 256 m road cells (`.hrc`), junction pads, furniture |
| 7. Lane graph | `-RoadGraph` / `ExportRoadGraph`, `CheckRoadGraph` | `HtsRoadGraph*.cpp` | `road_graph.json` (~185 MB) for traffic and minimap routing |
| 8. Acceptance | same run | `HtsAcceptance.cpp`, `HtsDrivability` | `quality.tests.md` (91 tests) |
| 9. Import into level | console `Hts.WorldGen.ImportCells`, `UHtsLevelTools` | `HtsCellImport.cpp`, `claude_temp/scripts/rebake_level.sh` | the Kumaon World Partition level (holds **rb13** since 29 Oct 10:45, `Docs/ROAD_REBAKE_RB13_2026-10-29.md`) |

Note (UNKNOWN): rb runs start from `net_uk_v4.json`, the network of the older Python chain (`Docs/ROAD_HAIRPINS.md:5`, `Docs/RUNBOOK_ROADS.md:174`); the C++ chain's `net_uk_v5` exists but was never switched over (`Docs/OSM_DATA_STEP.md:114,125-140`). Which network rb13 used is not recorded.

### F.2 Findings

| ID | Finding | Class | Evidence | Sev | Recommendation (BvB) · impact · complexity · validation |
|---|---|---|---|---|---|
| F-01 | **Map compression is the root cause of "excessively curved / smoothed / missing hairpins"**: one vertex per ~95 m real after scaling + smoothing (sigma 3-6 game m); only 90 of 28,660 OSM hairpin-like bends survive; real hairpins become sub-truck radius. | CONFIRMED (documented measurement) | `Docs/Research/TOUGH_ROADS_GAME_SCALE.md` §1-3, `Docs/Research/TOUGH_ROADS.md:285` | S1 | Owner decision AA-01 (scale). Road algorithm work before that decision optimises the wrong target. |
| F-02 | **Every road is artificially widened** so that two 2.65 m trucks pass: carriageway minimum by class `{7.2, 6.6, 6.0, 5.6, 5.4, 4.4} m` + shoulders, against real single-lane 3.0-3.75 m. This was the producer's order of 2026-10-20 and contradicts the new brief ("do not artificially widen every road"). Tests N09/N18 ("two trucks pass") therefore pass trivially and narrow-road negotiation rarely triggers on the real map. | IMPLEMENTED (by an earlier order); conflicts with the new vision | `Plugins/HtsWorldGen/Source/HtsWorldGenCore/Public/HtsNetworkOps.h:360-375` (verified) | S1 (product) | Owner decision AA-02. PROPOSED: real width from OSM `width`/`lanes` where tagged, class default otherwise; single-lane roads stay single-lane, plus generated passing bays (F-05). Validation: width histogram vs OSM per class; N09/N18 rewritten as "a passing opportunity every X m". |
| F-03 | **N40 "missing road" (1,482 m since rb2) measures against the already-thinned network, not against OSM**, so it cannot detect real omissions. Real coverage within 200 m of OSM (uk71, 23 Oct): NH 74 %, SH 76 %, MDR 76 %, ODR 64 %, VIL 39 %; 528,862 built pieces became 83,715 after finalize; 354 km of islands removed. The README rule "N40 must stay 0" is broken. | IMPLEMENTED INCORRECTLY (test baseline) | `HtsAcceptance.cpp:873` (`AI.Source=&Net`), `Docs/MAP_ACCURACY.md` §3.4 | S1 | Build: an acceptance test against the OSM extract (coverage % per class within X m, length ratio). Then list deliberately dropped roads. Re-measure on rb14. |
| F-04 | **Untraversable hairpins N47 = 1,648** (rb13): NH 43, SH 85, MDR 76, ODR 454, VIL 985; 729 VIL ones deliberately left; 146 stacked-leg main-road hairpins blocked by a road at another level. Apex widening (D-HP1) adds up to 3 m (9 m apron on NH/SH/MDR). The swept-path radius (inner rear wheel 11.5 m, "until the physics session gives the Tahr's own figures") is **not reconciled** with the physics core's turning figures (22.5 m outer-front diameter, `DRIVING.md:105,661`). | PARTIALLY IMPLEMENTED; parameter UNVERIFIED | `HtsHairpins.h:15` (verified), `Docs/ROAD_HAIRPINS.md`, `..\scratch\uk_out\rb13\quality.tests.md` | S1 | Build: derive the swept-path envelope from the vehicle core per vehicle class (rigid 6x4; tractor + semi-trailer) and use it in the generator AND in the graph's per-class traversability (N-03). Validation: harness drive of each class through every flagged hairpin. |
| F-05 | **Passing places exist only as graph metadata**, not geometry: no lay-bys are generated (I62 open); 56 roads over 500 m have no passing place (T17). | PARTIALLY IMPLEMENTED | `Docs/HTS_WORLDGEN_PLUGIN.md` I62, tests T09/T17 | S2 | Build (generator stage): lay-bys on single-lane roads by spacing rule, with ground plan + furniture. Depends on F-02. |
| F-06 | **Switchbacks** (`HtsSwitchbacks`): NH/SH only, radius 14 m, at most 8 hairpins; on rb13 4 highways still have no room (11328, 270744, 270763, 271001). The "real hairpin stack" insertion of GAME_SCALE §3 is PLANNED ("nothing of this is built"). | PARTIALLY IMPLEMENTED | `Docs/Research/TOUGH_ROADS_GAME_SCALE.md` §3 | S2 | Revisit after AA-01. |
| F-07 | **Grades**: N46 sustained > 14 % on NH/SH = 16,099 m (roads too short for their drop at 19:1). SH 10 fixed by the rb13 re-bake (25.1 % to 15.1 %). N48 jolts 145. | PARTIALLY IMPLEMENTED | rb13 `quality.tests.md`, `Docs/ROAD_REBAKE_RB13_2026-10-29.md` | S2 | Depends on AA-01. |
| F-08 | **Junction quality**: N45 wheel-without-ground on junction paths 16,873; pad-over-pad (P04) 2,343 to 504 and kinked joins (T25) 581 to 435 fixed by `060eb130f` in **data run rb14 only, not in the level**; three follow-up regressions fixed in a private copy, not yet in main. M04 z-fighting 2,861 to 1,556, M07 non-manifold 1,555 to 411 on rb14. | IMPLEMENTED BUT NEEDS VALIDATION | commit `060eb130f`; road-fixes session report 29 Oct | S2 | Finish in the road session. Validation: rb14 acceptance + level re-bake + drive films. |
| F-09 | **Broken bounds**: 55 road-cell meshes with NaN bounds (214 cook warnings); the rb13 sweep found 77 NaN packages; a NIL-matrix ensure fires on the render thread in the packaged exe (hypothesis: the same cells). No acceptance test checks bounds. | CONFIRMED (link to the ensure SUSPECTED) | `Docs/PERFORMANCE.md` E, `..\KNOWN_ISSUES_SCAN_2026-10-28.md` S3 | S1 | Build: a NaN/bounds gate in the mesher before import (cheap, geometry is in memory). |
| F-10 | **Road cells are plain static meshes**: Nanite off, no distance field, and (per `DECISIONS.md:1008`) no RT geometry and no shadow casting. | EXISTING (state in today's level UNKNOWN) | `HtsCellImport.cpp:150-152`, `DECISIONS.md:1049-1053` | S3 | Measure in the editor (U3) before changing; affects the night / wet look. |
| F-11 | **Cut and fill flatten cliffs**: median steepest side slope within 150 m real is 1.7 deg carved vs 22.5 deg natural. Face softening/super-sampling options exist but default off (`HtsCarver.h:107,113`). | IMPLEMENTED (look defect) | `Docs/Research/TOUGH_ROADS.md` §4 | S2 | Build: keep natural ground beyond the road bed + retaining walls / rock faces as meshes on T4+ roads (PLANNED in TOUGH_ROADS §4). |
| F-12 | **Superelevation / banking and drainage**: no banking stage in the stage list; parapets, barriers, km stones, signs exist (`HtsFurniture.cpp`); `-Task=Guard` protects signs, not crash barriers. | MISSING (banking, drainage) / EXISTING (furniture) | F.1 stage list | S3 | Build later (P2); banking matters for feel only at speed. |
| F-13 | **Position and height accuracy**: kept roads lie a median 36 m from the OSM line (p90 ~215 m); road height vs SRTM median error 12-18 m (NH/SH). Figures are uk71 (23 Oct), not re-measured for rb13. | CONFIRMED (dated) | `Docs/MAP_ACCURACY.md` | S1 for "recognisable roads" | Re-measure on rb14 with the F-03 test. |

### F.3 OSM tags: used vs ignored
See Appendix 2 (from the source inventory).

### F.4 Validation architecture (what exists, what is missing)

| Concern | Exists (automatic, whole map, every run) | Gap |
|---|---|---|
| Continuity / connectivity | N29-N31 (must-reach routes), N05-N07, N21 dead ends, N22, N40 | N40 baseline wrong (F-03); OSM coverage only in a scratch Python script outside git (`..\scratch\accuracy\run_accuracy.py`, 77 gates) |
| Elevation | G01-G07, N11, N24, N25 (ground consistency) | no comparison with an independent DEM or survey points in the gate |
| Gradient | N10, N46, N48, `-Task=GradeReport` | no per-vehicle-class limit |
| Width | N09, N18, N19 | trivial because of F-02 |
| Intersections | N13/N14, N23 lane audit, N41, N42, N45, T01-T25, P01-P04 | the newest tests have no level result yet |
| Truck turning | N47 kinematic radius, `HtsSelfTestHairpin.cpp` | not a swept-path simulation; no trailer check (DRIVING plan step 2 PLANNED); radius unreconciled (F-04) |
| Geometry hygiene | M01-M07, G03/G04 | no NaN/bounds test (F-09); no named self-intersection test |
| Drivability | offline lane drive `Tests/VehicleCore/run_lane_drive.bat`; Play autopilot drives run by hand | not in the acceptance gate |
| Regression | self-test bench 253 scenarios / 49,078 checks, 0 failed (29 Oct) | none |

PROPOSED: keep **two separate gates**, as the brief asks. (1) A **topology gate** on network + graph: continuity vs OSM, junction connectivity, per-class traversability incl. swept path, grade, clearance; data only, minutes. (2) A **geometry / visual gate** on meshes: bounds, z-fighting, non-manifold, wheel-on-ground, seams, plus a fixed set of camera frames compared image-to-image. Both exist in parts inside one acceptance file today; the change is organisational, not a rewrite.

---

## G. Terrain and elevation systems

| ID | Finding | Class | Evidence | Sev | Recommendation |
|---|---|---|---|---|---|
| G-01 | **Terrain source**: SRTM 1 arc-second (~30 m), 20 tiles N28-N31 x E077-E081 (AWS "skadi" tiles), a year-2000 radar **surface model** (forest canopy and buildings included, not bare earth), resampled bilinear to an 8129 x 8129 landscape at 2 m game spacing (= 38 m real), plus ridged `terrain_detail` noise up to 68 m real on steep ground. | IMPLEMENTED | `Docs/MAP_ACCURACY.md` §3.2, `HtsHeightmap.h:6`, `Tools/osm/fetch_srtm.py` | S2 | See section E: Copernicus GLO-30 is the candidate replacement (also a surface model); a bare-earth DTM for India at usable resolution and licence is the open question. |
| G-02 | **Vertical accuracy as built**: summits 54 m low on median; town boards show game ground height (Rudraprayag 660 m instead of 895 m); road height vs SRTM median error 12-18 m (uk71). | CONFIRMED (dated) | `Docs/MAP_ACCURACY.md` | S2 | Re-measure on rb14; show real altitude on signs from data, not from game ground. |
| G-03 | **Road carve** writes into a separate landscape edit layer (artist sculpting stays separate); terraces for houses; Landscape-Pro photoscan paint layers, snow, grass types; ground 11-779 m game height. Carving flattens cliffs (F-11). | IMPLEMENTED | `Docs/UTTARAKHAND_MAP.md` | S2 | Keep the layer split (good for manual correction). |
| G-04 | **Manual vs automatic**: everything is generated; manual correction is possible in edit layers but has no workflow that survives a re-bake (a re-bake rewrites the carve layer and the road cells). | EXISTING (gap) | `Docs/RUNBOOK_ROADS.md` | S2 | PROPOSED: a "hand fix" data layer (overrides as data: moved vertices, forced widths, kept hairpins) that the generator reads, so manual geography fixes are reproducible. |

## H. World Partition and streaming

| ID | Finding | Class | Evidence | Sev | Recommendation |
|---|---|---|---|---|---|
| H-01 | **One World Partition map** `Content/HimalayanTruckSim/Maps/Kumaon.umap` (OpenWorld template): `WorldPartitionRuntimeHashSet` with a `RuntimePartitionLHGrid` main partition + a persistent partition, cell bounds "UseContent", HLOD setup with two layers (`Kumaon_HLODLayer_Merged`, `Kumaon_HLODLayer_Instanced`), a `WorldDataLayers` actor, One File Per Actor (12,506 external actor files + 248 external objects). Cell size, loading range and grid names are binary values not readable without the editor. | IMPLEMENTED (configuration UNKNOWN) | strings of `Kumaon.umap` (this assessment) | S2 | Read the values in the editor (U2) and record them in a doc. |
| H-02 | **HLOD built state UNKNOWN**; the docs say a packaged build needs forest-cell HLOD (D5) and that far hills show only the landscape canopy colour beyond 2.8 km; trees cull at 2.2-2.8 km, rocks at 0.7-2.8 km. Distant towns: instanced village tiers (`UHtsVillageTierHISM`). Distant mountains: the landscape itself (16 km square) and sky atmosphere. | UNKNOWN / PARTIALLY IMPLEMENTED | `Docs/DECISIONS.md:1148-1151` (D5), `Docs/UTTARAKHAND_MAP.md:58`, `World/HtsVillageTier.h` | S2 | Build HLODs and measure memory + visual pop-in on a fixed route (5.8 adds streaming debugging in Insights). |
| H-03 | **Streaming source**: no custom streaming source and no World Partition settings in config; the engine default (player controller) is assumed. **Traffic outside the view**: the traffic core's mid/far tiers simulate up to ~4 km without actors (M-01); nothing else simulates off-screen. | EXISTING | grep `StreamingSource` (0), `Config/*.ini` | S3 | Adequate for a truck at <= 90 km/h; verify no streaming gaps at speed on the long downhill routes with the 5.8 streaming debugger. |
| H-04 | **Data layers**: the generator places actors in outliner folders (`Roads_Generated`, Villages, VillageWalls, Forest, Rocks, Roads_Furniture); decisions plan real data layers; whether data-layer assets exist is UNKNOWN. **Asset Manager**: not configured; vehicle data assets derive `UPrimaryDataAsset` but are loaded by path; cooking forced with `DirectoriesToAlwaysCook`. | PARTIALLY IMPLEMENTED | `HtsLevelTools.cpp:672`, `Docs/DECISIONS.md:932,1066,1106`, `Config/DefaultGame.ini:38-45` | S2 | Use Unreal: real data layers per generated content type (lets a re-bake replace one layer) and Asset Manager primary asset types (C-05). |
| H-05 | **Size limits**: the level is a 16.256 km square (+-812,800 UU), far inside Large World Coordinates limits; the editor needs ~30 GB to load the whole map, so it keeps a region window loaded. A second region would be a second level (other regions exist as data only). | EXISTING | `CLAUDE.md` Roads; `Docs/GAME_SCOPE.md` §4 | S3 | One level per region, joined by a loading transition or a seamless border later (P4). Multiple developers: One File Per Actor already allows parallel edits of different actors; generated content should be edited only through the generator (G-04) to avoid conflicts. |


## I. Day/night and lighting architecture

| ID | Finding | Class | Evidence | Sev | Recommendation |
|---|---|---|---|---|---|
| I-01 | **The day/night system is astronomical, not a rotating light**: NOAA sun and moon positions from latitude/longitude/date/time, seasonal climate, seeded weather (`World/Core/HtsEnvAstro*`, `HtsEnvTime*`, `HtsEnvClimate*`), about 107 core tests; `AHtsSkyWeatherActor` drives Sky Atmosphere, Volumetric Clouds, Height Fog, Sky Light, sun and moon lights. The engine SunPosition plugin is enabled, but the own core is what runs. Day road verified in a film (`025bebabf`, "rhd5"). | IMPLEMENTED (day VERIFIED; night NEEDS VALIDATION) | `Docs/WEATHER_SYSTEM.md`, `World/HtsSkyWeatherActor.cpp` | — | **Keep (already built).** It meets "geographically and temporally believable for Almora". |
| I-02 | **Night is dark by design, and partly correctly so**: moon up to 0.25 lux (full, risen), starlight floor 0.0002 lux, a 0.04 lux "NightGlow" directional light; exposure EV100 = log2(lux/2.5) clamped -9..17, floored at EV 1 when headlights are needed, window min EV-10 / max EV+1.5, histogram auto-exposure. At the hero start (14 Oct 22:00) the moon has set. | IMPLEMENTED BUT NEEDS VALIDATION | `World/Core/HtsEnvState.cpp:594-661`, `HtsSkyWeatherActor.cpp:81-87,353-361,410-427` | S2 | Measure, do not brighten. SUSPECTED causes: (a) no light source besides the truck (J-01); (b) histogram percentiles at engine defaults let the headlight pool pull exposure down; (c) `r.EyeAdaptation.CachedLightingPreExposure=8` is commented "covers EV -4..16" while the window reaches -9 (possible Lumen precision issue); (d) no adaptation speed set. Validation: night A/B frames at a fixed camera with `hts.wx.ppdebug`. |
| I-03 | **Stars and moon are not shown working in the real level**; stars are a post-process effect masked by `SceneDepth >= 40 km` (suspect); the moon is a second directional light with no disc or texture. | IMPLEMENTED BUT NEEDS VALIDATION (likely incorrect in the level) | `Source/HimalayanTruckSimEditor/HtsWeatherAssets.cpp:42-119`, `WEATHER_SYSTEM.md:137` | S3 | Debug with the existing `hts.wx.report` line in a night film (sky owner). |
| I-04 | **World-time consumers**: weather, exposure, auto headlights, cab light, HUD dim, exhaust and audio read the environment sample; traffic spawn has a night factor; jobs use their own trip clock; streetlights, NPC schedules and environment audio by time are MISSING; time skip / sleep / rest are MISSING. | PARTIALLY IMPLEMENTED | `Plugins/HtsTraffic/.../HtsSpawn.cpp`, `Jobs/Core/HtsJobsTrip*` | S3 | One world clock owned by `UHtsWorldStateSubsystem` (exists) that jobs also read; time skip at rest stops (P3). |

## J. Streetlights and truck headlights

| ID | Finding | Class | Evidence | Sev | Recommendation |
|---|---|---|---|---|---|
| J-01 | **No streetlights exist.** No code reads OSM `highway=street_lamp` or `lit=*` (grep of `Plugins/HtsWorldGen/Source` and `Source/`: 0 hits, verified). The generator places no light component. Only static lamp-post meshes exist in the toll / fuel / station kits (`Toll_LampPost_H10`, `HtsInfraKit.cpp:143`), with always-on emissive materials `M_HTS_Infra_Lamp_*` that no code switches (`HtsInfraMaterials.h:9`). | MISSING | grep; `Docs/TOLL_AND_STATION.md:96-97` | S2 | PROPOSED (Build, data first): extract `highway=street_lamp` nodes and `lit` ways into the region data with a 4-way classification (verified lamp position / road tagged lit / tagged unlit / unknown); never invent positions. A coverage report for Almora decides whether lamps come from nodes, from `lit=yes` ways by a spacing rule (marked "derived" in data and docs), or not at all. Real OSM coverage around Almora is UNVERIFIED (section E). |
| J-02 | **Player headlights are physically modelled but unproven on screen**: dipped beam = 2 shadowed spot lights (18,750 cd hot spot, 140 m, left-hand-traffic cut-off +-20 deg, UN R112/R48 sourced) + 4 unshadowed wide spots; main beam 75,000 cd (K held); automatic dipped beam by lux and fog; stop lamps from brake demand; indicators and hazards at 90/min; emissive lens discs up to 500 cd/m2. Status "headless tests green, NOT yet filmed, GPU cost not measured". | IMPLEMENTED BUT NEEDS VALIDATION | `Plugins/HtsTraffic/Source/HtsTrafficCore/Private/HtsLamps.cpp`, `.../HtsTraffic/Private/HtsVehicleLampsComponent.cpp`, `HtsTruckPawn.cpp:374-380,1881-1893`, commit `7194a40ee`, KNOWN_ISSUES E1 | S1 (night unplayable if it fails) | Validate before building anything new: the night test matrix of section X with frames + ProfileGPU. |
| J-03 | **Lamp layouts exist only for 4 player truck families** (heavy_yak*, heavy_tahr, heavy_markhor, artic_monal); other vehicles drive dark. **Missing:** reverse lamps, fog lamps, front position lamps, side repeaters, roof markers, **trailer lamps**, headlamp levelling / pitch compensation (lights are fixed to the body), wipers. The gamepad has no lamp bindings. | PARTIALLY IMPLEMENTED | `HtsLamps.cpp:317-347`, `Docs/VEHICLE_LAMPS_REFERENCE.md:49`, `HtsVehControls.h:70-75` | S2 | Build (small, data-driven): the missing lamp roles in the layout table; reverse lamp from the gearbox state. |
| J-04 | **Cab / dashboard at night**: a 1500 cd cab fill light (view 1) fades to 0 at night because the night exposure turned the cab white, so the 3D dash is unlit at night; the HUD cluster dims to 0.55. | IMPLEMENTED INCORRECTLY (work-around) | `HtsTruckPawn.cpp:532-559`, `HtsVehCockpit.h:75-82`, `HtsVehCluster.h:175` | S2 | Fix the exposure model (I-02) first, then gauge backlight emissives instead of a fill light. |
| J-05 | **Traffic lamps**: every lit Tier-A vehicle within 150 m gets 2 head point lights + 4 indicators + 2 brake lights (no shadows); only the **nearest 4** lit vehicles get beam spots (a fixed constant; `TRAFFIC_SYSTEM.md:401` plans 0/2/6/12 by quality). | IMPLEMENTED BUT NEEDS VALIDATION | `HtsLamps.h:95` (verified), `HtsTrafficLampsComponent.cpp`, `HtsTrafficSubsystem.cpp:1522-1568` | S3 | Scale beam count by quality preset after measuring MegaLights cost per lit vehicle. |
| J-06 | **Lighting cost**: MegaLights on (hardware RT shadow rays), 0.4 ms noon to 1.3 ms night in PIE pass 1 (before the beams commit); the GPU is not the limiter today. | EXISTING (UNMEASURED with beams) | `Docs/PERFORMANCE.md` B | — | PROPOSED budget: real dynamic lights only near the player (beams of the player + N traffic; lamps of the nearest K streetlight cells); far lamps as emissive cards / HLOD; never thousands of shadowed lights. Measure before choosing N and K. |

Streetlight asset requirements (PROPOSED, nothing made): one kit per fixture type actually seen in regional photos (NH pole with LED head, village pole with tube or bulb, junction high-mast, toll canopy, shop/dhaba bulbs, bus-stop light). Each: pole as Nanite or at most 2 LODs; one shared material with an emissive scalar driven by a material parameter collection (`MPC_HTS_Weather` exists); instanced placement by the generator; capsule collision; an IES profile per fixture for the near real-light tier; colour temperature per type (legacy sodium about 2,000 K, LED 4,000-5,700 K). Model with the existing Blender kit scripts (`Tools/blender/make_*_kit.py`).

## K. Weather and environmental simulation

| ID | Finding | Class | Evidence | Sev | Recommendation |
|---|---|---|---|---|---|
| K-01 | **Weather core**: 8 presets, seeded chain, rain / snow / fog / wind, 9 altitude bands of wet / puddle / snow / black ice, gusts; `MPC_HTS_Weather`, post material `M_HTS_PP_Weather` (rain streaks, snow, stars), road / ground function `MF_HTS_WeatherSurface` (wet, puddles, snow, ice) hooked into `M_HTS_Road`; rain + wet road at dusk "verified in a film (wxm2)" per commit; lab shows all 8 presets at 8-14 ms per frame. | IMPLEMENTED (lab VERIFIED; main level NEEDS VALIDATION) | `Docs/WEATHER_SYSTEM.md`, commits `7bd8fe123`, `025bebabf` | — | Keep. |
| K-02 | **Weather does not change driving**: the ground callback sets `Out.Mu = 1.0` for every wheel; the vehicle's 11-surface friction table and `WetMu` have no caller outside tests. Rain, snow and ice change the look only. | IMPLEMENTED INCORRECTLY (missing glue) | `Source/HimalayanTruckSim/Vehicle/HtsVehicleSim.cpp:229-237` (verified), `Vehicle/Core/HtsVehSurface.h:45,59` | **S1** for the vision | Build (small): surface from physical material / road class + wetness from `SampleAt`, giving `Mu` and `RollMul`. Producer decision AA-05 (does the freeze allow it as completion of committed work?). Validation: dry / wet / ice braking-distance tests in the harness + one in-game stop film. |
| K-03 | **Traffic does not react to weather** (no `SetEnvironment` wiring). **Weather audio is partly wired**: the truck's audio pulls the environment sample 4x per second (`UHtsVehicleAudio::PullWeather`, `HtsVehicleAudio.cpp:420-434`) and plays rain, wind, wet-tyre and thunder curves from `HtsEnvAudio.h` via `HtsAudLogic.cpp:394-408`; but the planned world-side `UHtsWeatherAudio` does not exist, and the `bCovered` flag (rain/thunder muffled in tunnels or under roofs) is never set by anyone. | PARTIALLY IMPLEMENTED | as cited (verified) | S2 | Build glue (P2): traffic slows / keeps distance in rain and fog; `bCovered` from tunnel / bridge flags of the graph. |
| K-04 | **Wind on the truck**: deterministic Himalaya wind (altitude, exposure, gusts) acts on the vehicle core (horizontal only). | IMPLEMENTED BUT NEEDS VALIDATION | `Vehicle/Core/HtsVehWind.h` | — | Keep. |
| K-05 | **Not built**: wipers (key `N` reserved, no wiper code), windscreen rain, spray, lightning bolts, tree sway, mist; visible seasonal change beyond snow by altitude band. | MISSING | `WEATHER_SYSTEM.md:143` | S3 | Wipers + windscreen rain are cockpit-critical (P2); the rest P2/P4. |

## L. Vehicle and truck physics

| ID | Finding | Class | Evidence | Sev | Recommendation |
|---|---|---|---|---|---|
| L-01 | **Custom truck-simulation core, not Chaos Vehicles**: the core (`HtsVeh::Vehicle`, doubles, SI) steps wheels; suspension (ray cast per wheel, spring/damper, bump stops, wheel hop); tyres (TMeasy-style normalised slip, implicit wheel solve); drivetrain (engine curve, turbo, clutch with stall, manual/auto 5/9/13 speeds, transfer case high/low, manual + automatic diff locks, traction control, hill-start hold, tandem); air brakes (FMVSS 121 / UN R13 chamber lag), brake heat and fade, spring brake, 3-level exhaust brake, retarder fields, wind. It runs on the Chaos physics thread every 1/120 s substep and applies force + torque to one Chaos rigid body (`HtsVehiclePhysicsSubsystem.cpp:36`, `Couple_PT`). The `ChaosVehiclesPlugin` is enabled but unused by game code. | IMPLEMENTED (core VERIFIED offline) | `Vehicle/Core/*`, `Docs/Research/TRUCK_PHYSICS_REFERENCE.md` | — | **Keep (BUILD).** Chaos Vehicles is not a fit as the core (see S). Remove the unused plugin after a reference check. |
| L-02 | **Validation against primary sources** (standing order): `Test_ValidationTahr` 12 cases / 34 rows (maker data, FMVSS 121, UN R13, NHVR PBS, CMVR 118: torque curve, top speed, turning circle, braking, acceleration, gradeability, static rollover, swept path, coast-down, fuel, understeer), `Test_Validation` (ISO 4138, lane change, R13 stops), `Test_Realism` (about 30). VehicleCore suite 702/704 on 28 Oct (2 load-only). | IMPLEMENTED AND VERIFIED (offline) | `Tests/VehicleCore/Test_ValidationTahr.cpp` | — | Keep; add an in-game measured run of the same cases so offline and game agree. |
| L-03 | **Surface / terrain interaction is not wired** (K-02): grip 1.0 everywhere; mud, snow, gravel only as table rows. No tyre deformation, no terrain deformation, ruts or sinking (SnowRunner's core feature). | MISSING (glue) / MISSING (deformation) | `HtsVehicleSim.cpp:235` | S1 | Glue first (K-02). Deformable mud is a large new system: DEFER (P4) unless the producer makes off-road a pillar (AA-06). |
| L-04 | **Trailers**: articulated core done and tested (fifth wheel, kingpin load, brake line; Test_Trailer 9 incl. jackknife, sway, rollover; Test_Coupling 7); the physics-thread joint exists; but `bTrailerJoint = false` for every spec and no trailer vehicle is in the catalogue. | IMPLEMENTED BUT NEEDS VALIDATION (switched off) | `HtsVehicleSpec.h:277`, `HtsTruckPawn.cpp:1805-1808` | S2 | Per AA-03; needs trailer content, lamps (J-03) and swept path (F-04). |
| L-05 | **Missing simulation**: body/part damage, wear, breakdowns, punctures, overheating (only brake heat), cargo dynamics (mass only; no securing, shifting or cargo damage), axle lift, cruise control / limiter, recovery / winch / tow mechanic. | MISSING | grep `Vehicle/`, `GAME_SCOPE.md` §3 | S2 | Order by the loop: damage + repair cost first, since it makes the economy meaningful (P3). |
| L-06 | **Feel and in-game proof**: gearbox grade-hold / kickdown and steering retune (B1/B2) "dispatched"; smooth-motion fix (B5) has no before/after film; feel judged by producer play-tests only. | IMPLEMENTED BUT NEEDS VALIDATION | `..\KNOWN_ISSUES_SCAN_2026-10-28.md` B1/B2/B5 | S2 | A fixed set of feel films per release candidate. |
| L-07 | **Indian identity**: right-hand-drive cabs rebuilt for 7 trucks in Blender but **not imported** into the main project; left-hand traffic in the traffic core and lamp cut-off; fictional names (D-BRAND1) but real-brand residue in asset folders and ids (742 hits; folders `Kraz250`, `Magirus290`, `CT680`) and a Monal grille badge in the FBX. | PARTIALLY IMPLEMENTED | `Docs/RHD_CABS.md`, `Docs/TRAFFIC_MODEL_AUDIT_2026-10-28.md` | S1 (IP before release) | Content rename step 2 + RHD import (needs an editor slot). Legal review of vehicle designs (section T). |

## M. Traffic AI

| ID | Finding | Class | Evidence | Sev | Recommendation |
|---|---|---|---|---|---|
| M-01 | **Architecture**: plain-C++ brain `HtsTrafficCore` (about 15 k lines: graph + validating loader, road locator, passing places, meeting director, IDM driver, junctions, signals, spawn planner, budget governor, motion, contact, wheel fit, model picker) + UObject glue `HtsTraffic` (pooled actors near, instanced mid/far) + editor tests. Tiers: near (up to ~250-350 m, 30 Hz, actors), mid (~1.2 km, 10 Hz, instances), far (~4 km, 2 Hz, 1-D flow). The governor trims far, then mid, never near. Deterministic, seeded. | IMPLEMENTED (core VERIFIED headless, 443 tests) | `Plugins/HtsTraffic/Source/HtsTrafficCore/*`, `Docs/TRAFFIC_SYSTEM.md` §7.4, `Config/DefaultGame.ini:22-23` | — | **Keep (BUILD).** Mass Entity is not needed at the current scale (section S); revisit only if a measured density target exceeds the governor. |
| M-02 | **Narrow-road negotiation exists and covers the brief's uphill-truck-meets-bus scenario**: the meeting director picks Pass / Squeeze / Crawl / PullAhead / Reverse ("last vehicle first", cost-based) / Wait / Hold / PlayerReverse (asks the player to back up) / Respawn / PhaseThrough, with an escalation ladder (honk, tighter squeeze, other side gives way, crawl, respawn) and a watchdog. Drivers yield to a passing place behind (reversing), follow single-lane-bridge rules (the one inside goes first; a tie goes to the climber), WaitAtBend at hairpins with a long-vehicle setback, uphill right of way, courteous / pushy quirks, horn and flash language. Tests: Test_Meeting (31), MeetingRobust (13), MeetingFuzz (no collision over many seeds), HillBehaviour (~40). In game, a bus waited 2 m before a hairpin for 28 s (film folder). | IMPLEMENTED; partly VERIFIED in game | `HtsMeetingDirector.cpp:232,534-535,634,660-671,764-787`, `HtsDriver.cpp:358-452,503-507,1132-1154`, `Docs/Benchmarks/2026-10-27_hill_traffic_play/README.md` | — | Keep. Its effect is mostly hidden today because the generator widens every road (F-02). |
| M-03 | **In-game defects**: D1 cars climb the parapet (dispatched); D2 hairpin jam / player snapped to the oncoming path (core fixed, film pending); D4 menu-backdrop vehicles (guard committed, not filmed); D6 wrecks rolled onto the truck (fixed headless, not filmed); 2 wrecks in 180 s in the hill film; budget not met at density 2.5. | PARTIALLY IMPLEMENTED | `..\KNOWN_ISSUES_SCAN_2026-10-28.md` D1-D6 | S2 | A film-based regression set per release. |
| M-04 | **Cost**: 1.5-4.5 ms of game thread (design budget 1.2 ms + 1.8 ms workers on High); the subsystem has no profiler scopes. | EXISTING (over budget on the hairpin run) | `Docs/PERFORMANCE.md` B, `TRAFFIC_SYSTEM.md:26` | S2 | Add CPU profiler scopes (no behaviour change) and re-measure after the R1 fix. |
| M-05 | **Missing for Indian hill traffic**: pedestrians, animals, cattle, monkeys (none in code); bus stops/bays, crossings, speed bumps, checkpoints parsed from the graph but **unused** (buses never stop); no two-wheeler filtering; events (landslide, procession) open; stand-in models for tanker, pickup, bike/scooter. | MISSING / PARTIAL | `HtsGraph.h:61`, `Docs/TRAFFIC_MODEL_AUDIT_2026-10-28.md` | S2 | P2: buses stopping at stops + parked vehicles are the cheapest "alive" gains; pedestrians and animals P4 (animation and content budget). |

## N. Navigation and road graphs

| ID | Finding | Class | Evidence | Sev | Recommendation |
|---|---|---|---|---|---|
| N-01 | **One lane graph for traffic and player routing** (`road_graph.json`, schema `Docs/ROAD_GRAPH_SCHEMA.md`): lane widths, usable verge left/right and what lies beyond (open / wall / rock / drop), hairpin flags, junction kinds and control (priority / give-way / stop / signal), 135 k connectors, 991 k conflicts, places (passing, bus stop/bay, toll, gate, fuel, turn area, speed bump, crossing, checkpoint, parking); 24 generator-made links closed. It comes from the same prepared network as the meshes, so geometry and graph stay in sync by construction. | IMPLEMENTED (traffic use VERIFIED) | `Docs/ROAD_GRAPH_SCHEMA.md`, `HtsGraph.h`, `Docs/ROAD_CLOSED_LINKS.md` | — | Keep. |
| N-02 | **Player navigation**: Dijkstra over the graph (`HtsVehMiniMap.h:372` `FindRoute`), job route on the minimap with chevrons and km left (`HtsDriveHud.cpp:640-665`), Test_Route (7). Missing: turn-by-turn, ETA in the driving view, world-space route line, reroute, full-screen GPS. A world map (M key) exists. | PARTIALLY IMPLEMENTED (not filmed) | as cited | S2 | Build (P1 for the slice: minimal route guidance). |
| N-03 | **Truck-aware routing is missing**: the graph has no per-vehicle-class traversability (swept path, max grade, bridge weight, tunnel height); OSM `hgv`, `maxweight`, `maxheight` are not used (Appendix 2); a route can lead a semi-trailer into a village hairpin it cannot turn. | MISSING | F-04, Appendix 2 | S1 for trailers | Build: per-edge class flags computed by the generator from the same vehicle envelopes as F-04, plus route cost by class. "Exists geographically" and "traversable by class X" kept separate, as the brief asks. |
| N-04 | **Tolls** are graph places + the toll subsystem (fees by NHAI class, barrier arm, ledger, HUD); route time and distance from graph length x the real-km factor. Closures: closed links in the graph; dynamic closures are a traffic-core feature not used by routing. | IMPLEMENTED BUT NEEDS VALIDATION | `Docs/TOLL_SYSTEM.md`, `Source/HimalayanTruckSim/Toll/` | S3 | Keep. |
| N-05 | **Packaging gap**: the 185 MB graph lives in the git-ignored `Data/Generated` and is not staged; a packaged build runs traffic only if the file is copied next to it (the validation scripts copy it). | IMPLEMENTED INCORRECTLY (packaging) | `Docs/PERFORMANCE.md` F smoke 1 item 3 | S1 | Stage a runtime copy (binary, smaller) as part of the cook. It is also an OSM-licence question (section T). |

## O. Jobs, cargo, economy and company management

| ID | Finding | Class | Evidence | Sev | Recommendation |
|---|---|---|---|---|---|
| O-01 | **Job loop pieces exist as tested cores**: job generator and board (19 cargo types, 22 freight places, 231 measured routes, filter/sort, deadlines, urgent jobs), pay (fuel + wear Rs 9/km + wage Rs 180/h x cargo-class margin; company 30 % vs own 100 %; early bonus, late penalty), fuel (burn from distance and climb, 12 pumps), trip meter, career ledger (JobPay, Fuel, Repair, Fine, Fee, Purchase, Sale, Tow, Wage, Start, Toll, Other), economy subsystem, delivery summary, tolls. All numbers are placeholders. | IMPLEMENTED BUT NEEDS VALIDATION | `Source/HimalayanTruckSim/Jobs/Core/*`, `Data/Jobs/*.json` (`economy.json` `_note`), `HtsJobsCareer.h:14` | S2 | Keep. |
| O-02 | **No end-to-end job has been played by a human in the real game** (pick, load, drive, deliver, get paid, next job). UI docs repeat "pictures checked, not yet played"; UiCore `Test_Integration` / `Test_Flow` are headless. | UNKNOWN (most likely not working end-to-end) | `Docs/UI_SYSTEM.md`, `Docs/GAME_SCOPE.md`, KNOWN_ISSUES F1 | **S1** | P1: one scripted + one human play-through of the loop is the gate for the vertical slice. |
| O-03 | **Ownership**: a garage screen buys a catalogue truck (7 trucks, Rs 6.5-11 lakh, licence check), but the driven vehicle is not tied to the purchase ("the pawn builds the vehicle", GAME_SCOPE 23 Oct; not re-verified). **Company / fleet**: hiring drivers, fleet management, owned garages, company identity, insurance, loans beyond a debt cap, repair shops, trade-in, tuning: MISSING (no code, no data). Ledger kinds Repair / Fine / Wage have no gameplay source. | PARTIALLY IMPLEMENTED / MISSING | `Data/Jobs/trucks.json`, `GAME_SCOPE.md` §2 | S3 | P3 (after the driving slice), per AA-08. |
| O-04 | **Progression**: reputation, licence 1-3, money, deliveries, km; world map with 3 start pins and unlock rules for 6 regions (3 have no level). | IMPLEMENTED BUT NEEDS VALIDATION | `Data/World/progress_rules.json`, `World/Core/HtsWorldProgress*` | S3 | Trim to Uttarakhand regions until other levels exist. |
| O-05 | **Economy model**: fixed pricing from cost-plus with cargo margins; no dynamic demand. | EXISTING | `Data/Jobs/economy.json` | — | Keep fixed pricing for the slice; regional demand is P3, market fluctuation P4. |

Minimum loop for the first meaningful play (PROPOSED): accept one job at a yard, drive a real route (with fuel, toll and time), deliver, get paid by distance x cargo class with a deadline bonus/penalty, see the ledger, take the next job; save and resume. Everything else (company, fleet, dynamic economy) waits until driving is validated.

## P. UI, input and player experience

| ID | Finding | Class | Evidence | Sev | Recommendation |
|---|---|---|---|---|---|
| P-01 | **Front end** (Slate): main menu, career choice / world map, job board, preparation, delivery, garage, fuel stop, notifications, settings (graphics / audio / controls / gameplay / accessibility / language en+hi), pause, credits, loading screen with tips. A CommonUI layer exists behind `hts.Ui.Common`, default OFF, and logs `Using CommonUI without a CommonGameViewportClient` in the package. Not played by hand. | IMPLEMENTED BUT NEEDS VALIDATION | `Docs/UI_SYSTEM.md`, `Docs/UI_COMMONUI_PLAN.md`, `Source/HimalayanTruckSim/UI/` | S2 | Pick one stack (AA-09); a human play-through of every screen. |
| P-02 | **HUD**: instrument cluster (speed, rpm, air, brakes, gear, range), minimap with job route, toll messages + wallet chip, key help, views 1-7 (driver, chase, bumper, roadside, orbit, cinematic); duplicate gauges (HUD overlay + modelled dash); mirrors via scene capture (unproven, GPU cost unmeasured). | IMPLEMENTED BUT NEEDS VALIDATION | `Vehicle/HtsDriveHud.cpp`, `Vehicle/Core/HtsVehMirrors.h`, KNOWN_ISSUES E3/G2 | S2 | Validate mirrors (cost + content) before the slice. |
| P-03 | **Settings application is partial**: master volume, display / graphics preset (skipped in editor), text scale, language, cab FOV, look-into-turns, gearbox mode are applied; **key remapping is not applied to the truck**: `AHtsTruckPawn::BuildControlKeys` reads the fixed `HtsVeh::Bindings()` table (verified, `HtsTruckPawn.cpp:1080-1089`); overrides only change HUD labels. Accessibility settings exist in the model and screen (UI scale and text scale 0.8-1.6, HUD opacity, colour-blind mode protan/deutan/tritan, subtitles, reduce motion, high contrast; `UI/Core/HtsUiSettings.h:83-91`), but the colour-blind value is only stored and edited (no rendering or HUD code reads it, grep); which other flags have a visible effect is UNKNOWN. | IMPLEMENTED INCORRECTLY (remap) / PARTIAL (accessibility) | `UI/HtsUiSubsystem.cpp:148-150,323-336,374`, `UI/Core/HtsUiSettings.cpp:166,208,331` | S2 | Build (small): pawn reads effective keys; each accessibility flag gets a visible effect or is removed from the menu (a setting that does nothing is worse than none). |
| P-04 | **Input devices**: keyboard + gamepad in one binding table (a test guarantees no key is used twice); raw keys, not Enhanced Input actions, in the pawn; steering wheels, pedals, shifters, force feedback via DirectInput (`Input/HtsDirectInput*`, `HtsInputDevices*`, `Data/Input/device_profiles.json`) with calibration and dead zones in the profile data; **never tested on hardware** (H1). | IMPLEMENTED BUT NEEDS VALIDATION | `Vehicle/Core/HtsVehControls.h`, `Docs/INPUT_DEVICES.md` | S2 | Hardware test with a real wheel (producer). |
| P-05 | **Steering-wheel re-scan freeze (R1)**: DirectInput device enumeration ran on the game thread every 1.5 s (19-27 % of frame time, all frames over 250 ms). An approved event-driven fix (scan at start and on `WM_DEVICECHANGE`, settle 0.5 s, minimum gap 2 s; unit tests 9/9; Insights scopes) is built in a private copy and under A/B/C packaged validation: in every fixed-exe run so far, **0 frames over 100 ms** (66-67 per 100 s before), 1 % low 33-51 fps vs ~8 fps. Each real device change still costs one 155-250 ms scan. Not merged; physical hot-plug not tested. | IMPLEMENTED BUT NEEDS VALIDATION (private copy) | `Docs/PERF_INVESTIGATION_REPORT_2026-10-29.md` R1, `..\claude_temp\perf\r1fix\` | **S1** until merged | Await the validation report and the producer's merge approval. |
| P-06 | **Save / load**: career JSON (`Saved/Hts/career.json`), settings, profile, one `USaveGame` slot `HtsProgress`; atomic write (tmp, read-back, rename, 2 rolling backups, `.damaged` copy) tested on a failing in-memory file system; one career slot; no keyed checksum; corrupt / truncated / future-version tests listed as open. | PARTIALLY IMPLEMENTED | `UI/Core/HtsUiFile.h`, `World/HtsProgressSave.h:16`, `Docs/SECURITY_POLICY.md` item 3 | S2 | Build the open checklist items (multiple slots, autosave policy, version migration, tamper detection); proportionate for single-player. |
| P-07 | **Localisation**: own string table (`Data/Ui/strings.json`, about 593 texts, en + hi), Hindi falls back to English, Hindi needs a native proofread (F2). | IMPLEMENTED BUT NEEDS VALIDATION | `UI/Core/HtsUiStrings*` | S3 | Keep own table or move to Unreal's localisation (string tables / PO) before more languages; decide at P3. |
| P-08 | **Tutorial / driving school**: none (loading tips only). | MISSING | grep | S2 | P1 for the slice: a short guided first job is the tutorial. |

## Q. Environment art, asset pipeline and audio

| ID | Finding | Class | Evidence | Sev | Recommendation |
|---|---|---|---|---|---|
| Q-01 | **Generated environment**: 922 k trees (494 k conifer, 428 k broadleaf; 22 meshes + own deodar `CO_Deodar_01..04` and hemlock `CO_Hemlock_01..03`), 60 k cliff faces + 118 k boulders, 29-47 k houses/shops/stalls on terraces near 5,236 places, 791-809 bilingual signs (kit of 298 meshes), 21 gantries, toll plazas, fuel/rail station kits, parapets, km stones, 255 rivers + 94 lakes (Water plugin). | IMPLEMENTED (numbers from 21-27 Oct docs, not re-counted) | `Docs/UTTARAKHAND_MAP.md`, `Docs/HTS_WORLDGEN_PLUGIN.md` | — | Keep. |
| Q-02 | **Regional authenticity gaps**: the deodar stand-in is a Siberian pine model (CC BY); roadside life (dhabas, shrines, puncture shops, bus stands, weighbridges) open (D4); signs show as plain grey boards (A7); house kit Nanite open; 3 lake bodies without geometry. | PARTIALLY IMPLEMENTED | `Docs/DECISIONS.md:847`, KNOWN_ISSUES A7, `Docs/REALISM.md` G5 | S2 | A reference photo library per settlement type (Almora bazaar, village, highway town) before more modelling. |
| Q-03 | **No asset standards written down**: no LOD / triangle / texture-size / material-complexity / collision budget per asset class; import settings re-derived in each importer script (Interchange vs legacy differ on UCX collision). Naming prefixes exist by habit (`DA_`, `DS_`, `PM_HTS_`, `M_HTS_`, `MF_HTS_`, `T_HTS_`, `SM_RoadCell_<x>_<y>`, `CO_`). | MISSING | `Docs/PROJECT_ASSESSMENT_2026-10-28.md` §7.4 | S2 | Write one asset standard (naming, folders, budgets, Nanite policy, collision, import profile per type) and enforce it with Data Validation (S-16). |
| Q-04 | **Pipeline tools**: Blender kit and vehicle scripts (`Tools/blender`, 56 scripts: rigging, audits, RHD cabs), C++ importers, `audit_vehicles.py`, brand audit, ship audit. Python remains the production path for signs/gantries, Blender and `CreateVehicleAssets` (the producer's rule is "no new Python"). | IMPLEMENTED | `Tools/`, `Docs/README.md` §7 | S3 | Keep Blender as the DCC (no Maya in use). |
| Q-05 | **Audio**: own procedural engine synthesiser with per-vehicle profiles, recorded grains, gear whine/clicks/grind, tyre roar by physical-material surface, cab vs outside filtering, rattles, air-brake sounds, horns, traffic voice pool (6 loudest within 200 m, doppler), rain/wind/thunder from the weather sample (K-03), reverse beeper, menu raga + valley ambience, toll machine cues. **Missing**: environment ambience in the world (forest, village, river), reverb/occlusion (engine plugins unset; no tunnel reverb), MetaSounds not enabled; nobody has done a full listening test and the producer called the audio "very bad" earlier. 323 imported audio files, use not traced. | PARTIALLY IMPLEMENTED | `Vehicle/Core/HtsAud*`, `Vehicle/HtsVehicleAudio.cpp`, `Docs/DRIVING.md:243-350`, `Config/DefaultEngine.ini:53-73` | S2 | P2: ambience beds by place type + tunnel/cab reverb with MetaSounds (S-13). Verify the 5.8 WASAPI audio backend change against the synth before moving to 5.8.4. |
| Q-06 | **Source-file tracking**: Blender sources and FBX for kits/cabs live under `D:\HimalayanTruckSim_UE\assets` and `Tools/blender`; licence texts of some downloads not kept (Sketchfab). | PARTIALLY IMPLEMENTED | `Docs/CREDITS.md` | S2 | Per asset: source file path + licence file + author, in one manifest (exists for Indian assets: `manifest.json`). |


## R. Performance and optimization readiness

| ID | Finding | Class | Evidence | Sev | Recommendation |
|---|---|---|---|---|---|
| R-01 | **Measured state**: the 28 Oct baseline (pre road re-bake) measured the packaged Development exe at 26-40 fps avg, 1 % low ~2.5 fps, 66-74 frames over 250 ms per 100 s; the root cause of the periodic stall is R1 (P-05). On 29 Oct the **same exe** (identical SHA-256) measured 60-73 fps with ~130-140 ms stalls; the gap is unresolved. A suspect is CPU clock / power state (1.2-1.9 GHz average in the baseline vs ~3.2 GHz today; a battery period 15:30-16:18 was found and its runs discarded). | CONFIRMED numbers; cause SUSPECTED | `Docs/PERFORMANCE.md` B/C, `..\claude_temp\perf\r1fix\runs\all_metrics.txt`, `sysstate.txt` | S1 (measurement trust) | Every perf run must record power source, CPU clock, editor state and background load next to the numbers (the r1fix kit now does); re-baseline after R1 is merged. |
| R-02 | **After R1, the render thread is the suspected limiter** (20-29 ms per normal frame in the 28 Oct baseline; ~13-15 ms in today's runs); game thread 5.5-8 ms in normal frames today; GPU 7.7-14 ms, not the limiter. | SUSPECTED | `Docs/PERF_INVESTIGATION_REPORT_2026-10-29.md` R2 | S2 | Insights render-thread breakdown after the R1 merge (no optimisation before measurement, per the master directive). |
| R-03 | **No explicit budgets yet**: per-thread, VRAM, RAM, hitch, draw-call, triangle, texture, material, lights; the master directive asks for them "after the baseline". | MISSING | `Docs/MASTER_DIRECTIVE_2026-10-28.md` §5-8 | S2 | Set budgets from the post-R1 baseline: game, render, RHI, GPU each with headroom inside 16.7 ms; frames over 33.3/50/100/250 ms per minute; p99, 0.1 % low; VRAM and RAM ceilings per preset. |
| R-04 | **Quality presets are data only**: `Data/Ui/graphics_presets.json` maps 4 presets to `sg.*` and screen percentage 67-100 %, "first values until measured"; there is no `DefaultScalability.ini`; PIE runs at engine Epic while `-game` runs apply the UI High preset, so modes are not like-for-like. Hardware-RT Lumen is off on disk, on in HEAD. | PARTIALLY IMPLEMENTED | `Config/DefaultEngine.ini` (disk vs HEAD), `Data/Ui/graphics_presets.json` | S2 | PROPOSED tier structure: software Lumen default; hardware-RT Lumen as the top tier; per-tier MegaLights / VSM / TSR history / foliage density, each with a measured A/B frame (AA-14). |
| R-05 | **Packaging performance items**: no PSO cache (first-use shader hitches), D3D11 SM5 and D3D12 SM6 both cooked (shaders twice), 185 MB graph loaded synchronously at Play start (load time unmeasured), long-session behaviour (soak) only one 610 s run. | MISSING / UNMEASURED | `Docs/PERFORMANCE.md` F | S2 | PSO precaching + a bundled PSO cache; decide D3D11 (AA-15); a 60-minute soak in the gate. |
| R-06 | **Measurement kit exists and is good**: fixed drive routes with fixed weather/time/seed, CSV profiler, Insights export scripts, `nvidia-smi` + `typeperf` samplers, image diff, three-way A/B/C protocol with hashes and manifests. Session-local (in `claude_temp`), not committed. | EXISTING | `..\claude_temp\perf\` | S3 | Commit the kit as `Tools/perf/` so it becomes the performance gate. |

## S. Build-versus-buy analysis

Research method: web research on 29 Oct 2026 (official Epic docs and release notes, vendor pages). Fab, Audiokinetic, FMOD and the Epic EULA pages returned HTTP 403 to the research agent; figures taken from search-result snippets are marked "(snippet)"; anything not confirmed is UNVERIFIED. **Nothing was bought or installed.**

Engine facts: UE 5.8 was released 17 June 2026; hotfixes 5.8.1-5.8.4 exist, **5.8.4 released 20 Oct 2026** (the project is on 5.8.3). 5.8.4 fixes a Lumen SceneCapture2D regression, Landscape crashes and a Chaos Vehicles AI-input issue; users report higher RAM use after 5.8.4. In 5.8: MegaLights is Production Ready; Lumen Lite (Beta) is a new low-end path; Mass Signals moved to core (no MassTraffic changes); Chaos Modular Vehicles gained two-way ground interaction (plugin still under `Plugins/Experimental`, snippet); Enhanced Input is unified with Common Input/UI; Data Validation commandlet refactored; Insights adds World Partition streaming debugging and hitch snapshots; Horde adds experimental performance reporting; Windows audio moved from XAudio2 to WASAPI and MetaSounds gained a Grain Player node. Sources: https://dev.epicgames.com/documentation/unreal-engine/unreal-engine-5-8-release-notes, https://forums.unrealengine.com/t/5-8-4-hotfix-released/2842775, https://cdm.link/unreal-engine-5-8-and-audio/.

| ID | System | What we have | Options found (facts) | Recommendation | Why |
|---|---|---|---|---|---|
| S-01 | Day/night cycle, sky, atmosphere | Own astronomical core + sky actor on Epic Sky Atmosphere / Volumetric Clouds / Height Fog (section I) | Ultra Dynamic Sky (Everett Gunther; $49.99 list, snippet; **5.8 support not stated** on the vendor page, https://www.ultradynamicsky.com/); Sky Creator (itch.io builds to 5.6); TrueSky (Simul docs list UE 5.2-5.4); Epic SunPosition (built in, source) | **BUILD (keep) + USE UNREAL** | Ours is astronomical, seeded and tested; no product found is confirmed on 5.8 and better. Use SunPosition only as a test oracle for our sun. |
| S-02 | Weather | Own (section K) | Easy Weather & Sky System, AT Dynamic Weather (Fab, presets, versions per snippet) | **BUILD (keep)** | No astronomy / altitude / road-wetness model in products; ours exists. |
| S-03 | Vehicle simulation | Own core (section L) | Chaos Vehicles (built in; no trailer support documented, https://dev.epicgames.com/documentation/unreal-engine/how-to-set-up-vehicles-in-unreal-engine); Chaos Modular Vehicles (built in, source, modular engine/clutch/transmission/suspension parts, under Experimental, https://dev.epicgames.com/documentation/unreal-engine/chaos-modular-vehicles-overview); Vehicle Physics Pro / Edy's VPP (Unity only); Fab vehicle packs wrap Chaos Vehicles (5.8 not confirmed) | **BUILD (keep)** | No option is confirmed on 5.8 and better for articulated heavy trucks. Watch Modular Vehicles for detachable parts (damage) only. |
| S-04 | Traffic AI | Own core (section M) | Mass Entity / ZoneGraph (built in; lane-change, merge, signals not provided); City Sample MassTraffic (free sample, "not an official plugin", city grids, licence terms not stated on the page); MetaRoad (Mass + SUMO, 5.8 UNVERIFIED) | **BUILD (keep)** | Our narrow-road logic is the USP; Mass would replace the data layer, not the behaviour. Reconsider Mass only if a measured density target exceeds our governor. |
| S-05 | Road generation | Own OSM generator + RoadBuilder (MIT) | Landscape splines / PCG (built in); Road Creator Pro (Fab, 5.8 not confirmed); Houdini Engine (SideFX; Indie under $100K revenue, commercial tiers; https://www.sidefx.com/buy/); CityEngine + Vitruvio (commercial use needs a CityEngine licence, https://github.com/Esri/vitruvio) | **BUILD (keep); DEFER Houdini** | The generator embodies the OSM-specific logic and tests; tools for city grids do not solve Himalayan geometry. Houdini only if artists need a procedural tool later. |
| S-06 | Geographical data | OSM + SRTM 1" | see section E | **USE open data (Copernicus GLO-30 candidate) + legal review** | section E |
| S-07 | Terrain generation | SRTM import + carve edit layer + noise | Gaea (QuadSpinner; Indie $99, Pro $199, Enterprise $299 per cached page, snippet; free Gaea2Unreal plugin); Mesh Terrain (5.8 Experimental) | **BUILD (keep) + evaluate Gaea for erosion detail (DEFER)** | Geography must come from the DEM; Gaea could add erosion detail on top. |
| S-08 | Navigation | Own graph + Dijkstra | none needed | **BUILD** | Truck-aware routing is game-specific (N-03). |
| S-09 | Lighting | Lumen, VSM, MegaLights (Production Ready in 5.8) | built in | **USE UNREAL** | Stay on the engine path; budgets in R-03. |
| S-10 | Water | Epic Water plugin (rivers, lakes) | built in | **USE UNREAL** | Fix the 3 broken lake bodies (Q). |
| S-11 | Vegetation | Instanced foliage from the generator, Fab trees, own deodar/hemlock | Nanite Foliage + Procedural Vegetation Editor (Experimental in 5.7; PVE still Experimental in 5.8, snippet) | **USE UNREAL + HYBRID content** | Measure Nanite foliage on a private copy (HTS_WORLDGEN I130) before adopting. |
| S-12 | Procedural buildings | Buildings stage places kit houses on terraces | CityEngine (cost, city focus) | **BUILD (keep)** | Regional kit + placement exists. |
| S-13 | Audio | Own grain engine (USynthComponent) + clips | MetaSounds (built in; 5.8 Grain Player); Wwise (5.8 not confirmed, pricing page 403); FMOD (Indie free under $200K revenue, snippet; docs list up to 5.7) | **USE UNREAL (MetaSounds) for ambience/weather; keep own engine voice** | Middleware adds a version lag and a licence without a gap to fill. **Check the 5.8 WASAPI change against our USynthComponent engine before moving to 5.8.4.** |
| S-14 | UI | Slate + optional CommonUI | CommonUI (built in) | **USE UNREAL** (pick one stack, AA-09) | — |
| S-15 | Save/load | Own JSON + USaveGame | built in | **BUILD (keep)** + integrity items | — |
| S-16 | Asset validation | Own audits (brands, vehicles, roads) | Data Validation (built in, refactored in 5.8) | **USE UNREAL + HYBRID** | Move naming/bounds/by-path checks into Data Validation validators so they run in the editor and at cook. |
| S-17 | World streaming | World Partition + HLOD | built in; 5.8 streaming debug in Insights | **USE UNREAL** | Section H. |
| S-18 | Performance profiling | CSV profiler, Insights, own scripts | Insights (built in; 5.8 hitch snapshots), Horde perf reporting (Experimental) | **USE UNREAL + own scripts** | — |
| S-19 | Automation / CI | none | BuildGraph / BuildCookRun (built in), Gauntlet (packaged sessions), Horde (Epic CI; installer targets 5.5, heavy for one machine), Jenkins/TeamCity/GitHub Actions (EULA wording on build agents UNVERIFIED, page 403) | **USE UNREAL (BuildGraph + Gauntlet), DEFER Horde** | Staged CI (U-03). Check the Epic EULA before any build farm. |
| S-20 | Real-world 3D data | none | Cesium for Unreal (Apache-2.0 plugin, v2.30 supports 5.6-5.8); Google Photorealistic 3D Tiles (**offline use, caching and deriving 3D objects prohibited**, https://developers.google.com/maps/documentation/tile/policies) | **DO NOT USE for shipped content** | Licence forbids baking Google tiles into a game; Cesium ion commercial tiers are paid streaming. At most a reference viewer for artists. |

Bottom line: **buy nothing now.** Every core system that defines the product is already custom and tested; the engine provides the rest. The only third-party tools with a plausible future role are Houdini Engine and Gaea (DEFER), and Wwise/FMOD only if the audio team later asks for middleware.

## T. Security and intellectual property

Scope: single-player, offline; no accounts, network, telemetry or payment code exists (`Docs/SECURITY_POLICY.md`). Security work is proportionate to that surface: data integrity, safe parsing, shipping hygiene, licences. Nothing here is a legal conclusion; items marked **LEGAL REVIEW** need a professional before commercial release.

| ID | Finding | Class | Evidence | Sev | Recommendation |
|---|---|---|---|---|---|
| T-01 | **OSM-derived data ships inside the package**: `Config/DefaultGame.ini:28-36` stages `Data/Regions/uttarakhand` (village instances, building places, signs, infra), `Data/Map` (minimap road lines), `Data/Ui` (map atlases with road/place data), `Data/World` as UFS; this contradicts the standing rule "never ship extracted OSM data files" (`CLAUDE.md`). The 185 MB `road_graph.json` is not staged today but traffic needs it (N-05). Whether these files are a "Produced Work" or a publicly distributed "Derivative Database" under ODbL, with share-alike consequences, is unresolved. An OSM credit line exists in the credits screen (`Data/Ui/strings.json:298`, shown by `UI/SHtsMenuScreens.cpp:307`). | CONFIRMED (staging) / legal status UNKNOWN | as cited (verified) | **S1 LEGAL REVIEW** | Decide with counsel before release (AA-10). Technical options: ship only derived game geometry and a binary graph without OSM tags/ids; or accept ODbL share-alike for the derived database and offer it. See section E for the OSMF guidance. |
| T-02 | **Real-brand residue** (742 hits) in Content folders and ids of the three drivable trucks (`Kraz250`, `Magirus290`, `CT680`, 22 `cat_*` textures), in `catalogue.json`/`cab_gauges.json`, and a maker badge in the Monal FBX; the CT680 model (Sketchfab, geyges) carries "real maker badge: cut or replace before any public shot". Player-visible names are fictional. Vehicle *designs* recognisable as real trucks may still raise trade dress questions. | CONFIRMED | `Docs/TRAFFIC_MODEL_AUDIT_2026-10-28.md`, `Docs/CREDITS.md`, `Content/HimalayanTruckSim/Vehicles/` | S1 **LEGAL REVIEW** (designs) | Finish D-BRAND1 step 2 (rename) + badge removal; legal review of vehicle likeness before any public shot. |
| T-03 | **Licence inventory gaps**: required CC BY credits not on the credits screen (Cedar tree by Georgeous; hemlock RF terms); Unity Asset Store packs used as sources (licence verification "before Steam" open); Sketchfab downloads with licence text mostly not kept; 10 producer-dropped MP3s that "look like Pixabay" (source unconfirmed); 2 ElevenLabs AI-generated files (plan terms not stated); RoadBuilder bundles **MPL-2.0 CDT with modified files** (source of modified files must be offered) and sample content with Quixel pieces ("do not ship") that currently ships with the plugin content (C-02); Epic Vehicle Variety Pack "for use in Unreal Engine products only" (fine). | CONFIRMED | `Docs/CREDITS.md`, `Docs/THIRD_PARTY.md` | S1 before release | A licence register (one row per third-party item: source, licence, proof file, credit line, ship yes/no) and a ship gate that fails on any row without proof. |
| T-04 | **Save integrity**: atomic writes with backups exist; keyed checksum (HMAC), version migration and corrupt/truncated/future-version tests are open checklist items. Parsers are bounded (nesting limits, NaN rejection) and hostile-input tests exist for several cores. | PARTIALLY IMPLEMENTED | `Docs/SECURITY_POLICY.md` item 3, `UI/Core/HtsUiFile.h` | S2 | Finish the checklist. OWASP's relevant guidance is "software and data integrity failures / insecure deserialization": parse saves with a strict validated reader (already the pattern) and detect tampering (https://owasp.org/www-project-top-ten/2017/A8_2017-Insecure_Deserialization.html). |
| T-05 | **Shipping hygiene**: test hooks are compiled out of Shipping (`Test_ShipGate`, `Tools/ship/ship_audit.sh`); absolute `__FILE__` source paths remain in the Shipping exe; absolute studio paths in two staged data files; brand words in `building_places.json`; an engine-generated `SecurityToken` for the unused Android file server in a committed config; editor connector listens on 127.0.0.1 only. Code signing and DRM decision open. | PARTIALLY IMPLEMENTED | `Docs/SECURITY_POLICY.md`, `Docs/PERFORMANCE.md` F, `..\KNOWN_ISSUES_SCAN_2026-10-28.md` S2 | S2 | Close the pre-ship checklist. |
| T-06 | **Secure development process** (NIST SSDF SP 800-218 v1.1: Prepare the organisation, Protect the software, Produce well-secured software, Respond to vulnerabilities; https://csrc.nist.gov/pubs/sp/800/218/final): the project already does "produce" practices (tests, break tests, parser limits) but lacks "protect" practices (off-machine backup, signed commits/builds, dependency inventory) and "respond" (crash reports, patch process). | PARTIALLY IMPLEMENTED | sections U, C-08 | S2 | Proportionate set: backup + push policy, licence/dependency register, signed release builds, crash reporting, a patch checklist. No anti-cheat, no online security work (not part of the product). |
| T-07 | **Geodata licences other than OSM**: SRTM is public domain (US government); Natural Earth public domain; any future DEM/imagery choice must be checked for commercial use (section E). Google map/3D tiles must not be baked into the game (S-20). | EXISTING | `Docs/CREDITS.md`, section E | S2 | — |


## U. Testing and production infrastructure

| ID | Finding | Class | Evidence | Sev | Recommendation |
|---|---|---|---|---|---|
| U-01 | **Unit tests are strong**: standalone runners that need no editor: VehicleCore 708 tests (702/704 on 28 Oct), Traffic 443 (408/408 recorded 27 Oct), UiCore 186 (154/154 recorded), WorldCore 185 (176/177; G1 open), SignsCore 54/54, InfraCore 52/52, InputCore 110, TollCore 34; road plugin self-test bench 253 scenarios / 49,078 checks, 0 failed (29 Oct); 91 whole-map acceptance tests per road run. TDD and break-testing are written rules. | IMPLEMENTED AND VERIFIED | `Tests/*/run_tests.bat`, `Plugins/HtsTraffic/Tests`, `Docs/ENGINEERING_RULES.md` 1-5 | — | **Preserve.** |
| U-02 | **Integration tests exist but run by hand**: 71 editor automation tests (`Hts.Weather.*`, `Hts.Traffic.*`, `Hts.Ui.*`, frame stats) need the shared editor and its lock; no recorded last result for most. | PARTIALLY IMPLEMENTED | `Source/HimalayanTruckSimEditor/HtsWeatherAutomationTests.cpp`, `Plugins/HtsTraffic/Source/HtsTrafficEditor/` | S2 | Run them headless in the gate (UnrealEditor-Cmd -ExecCmds="Automation RunTests Hts") on a build machine, not on the shared editor. |
| U-03 | **No CI**: no `.github`, no build server; tests run when a session runs them. **No crash reporting** beyond Unreal's local `Saved/Crashes`. Packaged smoke tests (2, the second PASS), ship audit (`Tools/ship/ship_audit.sh`, `Test_ShipGate`), A/B frame protocol: manual. | MISSING | repo listing | S1 for a team | Staged CI (section V): stage 1 = a local script that runs every standalone suite + ship audit + by-path-asset check and writes a dated result; stage 2 = a build machine (Horde or another CI) with editor automation + nightly package + smoke test; stage 3 = performance and visual regression gates. |
| U-04 | **Source control practices are fragile**: one author identity; commits through a private git index because a plain commit re-hashes the LFS tree for minutes; a stale default index already deleted two docs from git (C-08); ~25 private `HtsDev*` copies to avoid the shared build lock (work reached git late; a stub broke the shared build); `.gitattributes` `* -text` with mixed CRLF/LF; level and two config files outside git. | EXISTING (risk) | `Docs/ENGINEERING_RULES.md` 6-10, memory notes | **S1** | P0: repository hygiene sprint (restore deleted doc, commit or document the level, un-skip config, decide push/backup). Long term: Perforce or a Git LFS server with locking for binary assets (AA-13). |
| U-05 | **Visual regression**: image-diff tooling exists in the r1fix kit (`imgdiff.ps1`), and the master directive requires same-camera A/B frames for every visual change; no committed baseline image set. | PARTIALLY IMPLEMENTED | `..\claude_temp\perf\r1fix\imgdiff.ps1`, `MASTER_DIRECTIVE` §11 | S2 | Commit a golden frame set (static camera, fixed weather/time) per release candidate. |
| U-06 | **Technical-debt tracking**: `shortcut:` markers in code (17 in game + traffic, 39 project-wide), KNOWN_ISSUES scan, DEFECTS register, DECISIONS log: four overlapping trackers. | EXISTING | as named | S3 | One register (the Master Directive will name it). |

## V. Team architecture and ownership

Current reality (EXISTING): one producer, no human engineers, several Claude sessions working in parallel on one laptop, coordinated by a head session, an editor lock (`scratch/editor_lock.sh`), private build copies and handover files. It works, but it depends on conversation memory and on one machine.

PROPOSED (no new abstraction layers; the module boundaries already exist):

| Area | Owns (paths) | Interface it offers others | Must not touch |
|---|---|---|---|
| Vehicle simulation | `Vehicle/Core`, `Vehicle/HtsVehicleSim*`, `HtsVehiclePhysicsSubsystem*`, `Tests/VehicleCore` | `HtsVeh::Vehicle` inputs/outputs; ground callback (surface, mu) | traffic, roads |
| Cockpit, camera, HUD | `Vehicle/HtsTruckPawn*` (view parts), `HtsDriveHud*`, `Vehicle/Core/HtsVehView*`, `HtsVehMirrors*` | — | physics internals |
| Input | `Input/`, `HtsVehControls.h`, `Data/Input` | effective key/axis table | — |
| Road + world generation | `Plugins/HtsWorldGen`, `Data/Regions`, rb runs | road cells, manifests, `road_graph.json` (schema doc = contract) | runtime code |
| Traffic | `Plugins/HtsTraffic` | `UHtsTrafficSubsystem` queries; reads the graph contract | vehicle core |
| Environment (sky, weather, time) | `World/HtsSky*`, `World/Core/HtsEnv*`, weather materials | `SampleAt()` value sample; world clock | — |
| Rendering and lighting | config, materials standard, lamps photometry with Vehicle | budgets, presets | gameplay code |
| Technical art + content pipeline | `Tools/blender`, importers, `Content/HimalayanTruckSim` structure | import profiles, naming, budgets | — |
| Audio | `Vehicle/Core/HtsAud*`, `Audio/`, `HtsEnvAudio` | — | — |
| UI and game flow | `UI/`, `Data/Ui` | — | — |
| Jobs, economy, progression | `Jobs/`, `Toll/`, `World/Core/HtsWorldProgress*`, `Data/Jobs`, `Data/World` | ledger API | — |
| Build, QA, release | `Tools/ship`, CI scripts, packaging config | the gate | — |
| Performance | `Docs/PERFORMANCE.md`, `Tools/perf` (to commit) | budgets, baseline | changes in others' code (proposes, owner implements) |

Rules to write into the Master Directive (PROPOSED): one owner per folder; cross-folder changes need the owner's review; plain-C++ core rule (C-01); a data contract document for every file passed between areas (the road graph schema is the model); Architecture Decision Records continue in `Docs/DECISIONS.md` but with an index and status; every system doc has "how to run its tests" and "how to see it work"; handover = the doc, never a conversation; shared files (`DefaultEngine.ini`, `.uproject`, `Build.cs`) change only through the build owner.

## W. Target hardware and platforms

| ID | Finding | Class | Evidence | Recommendation |
|---|---|---|---|---|
| W-01 | **Development machine** (the only test machine): Dell Pro Max 16 Plus laptop, Intel Core Ultra 9 285HX (24 cores), 128 GB RAM, NVIDIA RTX PRO 4000 Blackwell Laptop 16 GB, driver 573.49, Windows 11 Enterprise 26200; AC + Balanced power scheme; corporate security agents present (CrowdStrike Falcon, Defender passive). It is an **office laptop** with standing restrictions (no downloads/installs/system changes). | EXISTING | `Docs/PERFORMANCE.md` A | Not representative of players (workstation GPU, 128 GB). Get at least one mid-range test PC before setting minimum specs. |
| W-02 | **Minimum / recommended player hardware: not defined.** The design notes mention "Low on 4-6 GB VRAM" (D9); the 60 fps target is defined only "on the target laptop". | MISSING (decision) | `Docs/GAME_DESIGN.md`, `Docs/PERFORMANCE.md` A | Owner decision AA-04. PROPOSED starting point to test against (not a promise): recommended = a current mid-range desktop GPU with 8-12 GB VRAM at 1080p High 60 fps; minimum = 6-8 GB VRAM at 1080p Low 30-45 fps with upscaling. Verify with real machines before publishing. |
| W-03 | **Platform**: Windows PC, Steam first (Steam page / Next Fest plans exist in `SocialMedia/`). D3D12 SM6 and D3D11 SM5 both targeted. No console work. | EXISTING | `Docs/GAME_SCOPE.md` §11, `Config/DefaultEngine.ini` | PROPOSED: Windows + Steam only until release; drop D3D11 if the visual tiers need SM6 everywhere (AA-15). Consoles P4. |
| W-04 | **Wheels**: DirectInput support with device profiles and FFB exists but has never run on real hardware; the R1 fix changes device detection. | IMPLEMENTED BUT NEEDS VALIDATION | `Docs/INPUT_DEVICES.md`, KNOWN_ISSUES H1 | Buy or borrow 2-3 common wheels (e.g. a Logitech G-series and a Thrustmaster) for a test bench (owner decision on budget). |

## X. First playable vertical slice

**Purpose:** prove the game's identity with a complete loop on one route, not a graphics demo.

**Route (PROPOSED):** Almora to Ranikhet (or Almora to Kainchi Dham via Bhowali), about 40-50 real km: a town with streets, a state highway, at least two real hairpin sections, a single-lane village spur to a delivery point, a fuel pump, a toll is optional. Exact choice after AA-01 and an accuracy check of that corridor.

| Requirement | Essential / optional | Depends on | Acceptance test |
|---|---|---|---|
| Accurate road placement on the corridor | Essential | AA-01, F-03, F-13 | overlay vs OSM: every kept road within X m; named landmarks within Y m; documented exceptions |
| Mountain geometry incl. real hairpins drivable by the slice truck | Essential | F-04, AA-01 | harness + in-game drive of every hairpin by the slice truck with 0 anomaly lines |
| One heavy truck (rigid 6x4, RHD cab) with validated physics | Essential | L-02, L-07 (RHD import) | `Test_ValidationTahr` green + in-game measured braking / gradeability matches within band |
| Grip from surface and wetness | Essential | K-02 | wet vs dry stop distance in game within the harness band |
| Headlights that light the road; brake, indicator, reverse lamps | Essential | J-02, J-03 | night test matrix frames (unlit road, hairpin, fog, rain, oncoming) approved by the producer + GPU cost under budget |
| Day/night + weather on the corridor | Essential (already built) | I-02, I-03 | dawn/noon/dusk/night/rain frames at fixed cameras |
| Streetlights only where data supports them | Optional | J-01 + coverage report | lamp positions traceable to OSM nodes or `lit` ways |
| Regional traffic with one scripted narrow-road meeting (uphill truck vs bus) | Essential | F-02 for that road, M-02, M-03 | the meeting resolves without collision in 10 seeded runs; film |
| One delivery job end to end (accept, drive, fuel, deliver, paid, save, resume) | Essential | O-02, P-06 | human play-through checklist + automated flow test |
| HUD + minimal route guidance | Essential | N-02 | route line/arrow shown; correct km left |
| Wheel + keyboard + gamepad | Essential | P-04, P-05 | hardware checklist incl. hot-plug |
| Engine, tyre, wind, rain audio; basic ambience | Essential (engine) / optional (ambience) | K-03 | listening test |
| Save/load | Essential | P-06 | corrupt/truncated/old-version save tests |
| Stable performance on the dev laptop and one mid-range PC | Essential | R-01..R-05, W-02 | packaged: avg >= 60 fps at 1080p High (dev laptop), 0 frames > 100 ms per 10 min drive, 1 % low >= 45 fps; 60-minute soak without memory growth beyond budget |
| Company / fleet / dynamic economy / trailers / damage / pedestrians | **Deferred** | — | — |

## Y. Missing systems and technical debt (consolidated)

**Missing systems** (no code): streetlights and village lights (J-01); surface grip glue (K-02; small); weather audio component (K-03); wipers / windscreen rain (K-05); damage, wear, breakdowns (L-05); cargo dynamics; trailers switched on with content (L-04); truck-aware routing (N-03); turn-by-turn guidance (N-02); key-remap application (P-03); tutorial (P-08); company / fleet / hiring (O-03); pedestrians and animals (M-05); passing-bay geometry (F-05); banking (F-12); CI (U-03); crash reporting (U-03); PSO cache (R-05); budgets (R-03); minimum hardware (W-02).

**Technical debt** (exists but wrong or fragile): repository integrity (C-08, U-04: deleted doc, uncommitted level, skip-worktree config, 473 unpushed commits); N40 test baseline (F-03); NaN-bound road cells (F-09); swept-path parameter (F-04); by-path asset loading (C-05); duplicated loaders (C-06); RoadBuilder content in the package (C-02); unused ChaosVehiclesPlugin (L-01); OSM-derived graph not staged (N-05); CommonUI misconfiguration (P-01); cab-light work-around (J-04); exposure mismatch suspicion (I-02); stale docs (`CLAUDE.md` 18-19 Oct sections, README counts); four overlapping issue trackers (U-06); real-brand residue (L-07).

## Z. Recommended development roadmap

Ordering principle: dependencies and value, not apparent importance. Nothing below starts without the producer's approval and the Master Directive; the feature freeze stays in force until then.

### P0: Critical (correctness, stability, data integrity, security, blockers)

| # | Item | Findings | Depends on | Done when |
|---|---|---|---|---|
| P0-1 | Repository integrity: restore `Docs/PROJECT_ASSESSMENT_2026-10-28.md` to git; commit or reproducibly document the baked level; un-skip and commit `DefaultEngine.ini` and `.uproject`; off-machine backup / push policy | C-08, U-04 | AA-12, AA-13 | a clean clone builds and opens the same level; a backup exists outside the laptop |
| P0-2 | Merge the R1 input-freeze fix after the A/B/C validation report and approval; physical wheel hot-plug test | P-05 | validation report, producer approval, a wheel | 0 frames > 100 ms from device scans; wheel plug/unplug/replug works |
| P0-3 | Trustworthy performance baseline after R1 (power source, clock, editor state recorded; packaged; soak) | R-01, R-02 | P0-2 | baseline table with conditions; discrepancy 31 vs 69 fps explained |
| P0-4 | NaN-bound road cells and their render-thread ensure; a bounds gate in the generator | F-09 | road session | 0 NaN bounds in cook; ensure gone |
| P0-5 | Packaging correctness: stage the road graph as a runtime asset; RoadBuilder content out of the package; by-path asset check | N-05, C-02, C-05 | AA-10 (licence) | a fresh package runs traffic with no hand-copied files |
| P0-6 | Licence register + legal review items (OSM derived data in the package, vehicle likeness, MPL source offer, missing CC BY credits) | T-01..T-03 | counsel | register complete; no unproven item ships |

### P1: Core simulation foundations

| # | Item | Findings | Depends on |
|---|---|---|---|
| P1-1 | **Scale and width decision applied to ONE corridor** (Almora-Ranikhet or Almora-Bhowali): lower compression or real hairpins, real widths + passing bays, accuracy test against OSM | B-01, F-01..F-05, F-13, AA-01, AA-02 | product decisions |
| P1-2 | Swept-path envelopes from the vehicle core, used by the generator and by per-class traversability in the graph; truck-aware routing | F-04, N-03 | P1-1 |
| P1-3 | Surface + wetness grip glue | K-02, L-03 | AA-05 |
| P1-4 | Night validation of existing lamps; exposure fixes; missing lamp roles (reverse, trailer, fog) | J-02..J-04, I-02 | P0-3 |
| P1-5 | Job loop proven end to end (scripted + human), minimal route guidance, key remap applied, first-job tutorial | O-02, N-02, P-03, P-08 | — |
| P1-6 | Topology gate + geometry/visual gate split; CI stage 1 (local script) | F.4, U-03 | — |
| P1-7 | Traffic film regression set; profiler scopes; buses stopping at stops | M-03, M-04, M-05 | — |

### P2: Visual and environmental quality

Streetlights from OSM data (only where data supports them) and village lights; HLOD build and far-world look; foliage LOD/Nanite policy measured; cliff/cut realism (natural ground, retaining walls); stars/moon fix; wipers + windscreen rain; ambience and reverb (MetaSounds); asset standard + Data Validation; regional props (dhabas, shrines, bus stands); RHD cab import; quality tiers with measured A/B frames. (J-01, H-02, S-11, F-11, I-03, K-05, Q-05, Q-03, Q-02, L-07, R-04.)

### P3: Gameplay progression

Trailers on (content + lamps + swept path); damage + repair costs; truck ownership tied to the driven truck; cargo variety and delivery condition; company identity, garages, hiring drivers, fleet; regional demand economy; time skip / rest; more Uttarakhand regions. (L-04, L-05, O-03..O-05, I-04.)

### P4: Long-term expansion

Deformable mud / off-road; pedestrians and animals; dynamic events (landslides, processions); bus career; additional states (Himachal, Ladakh, Nepal west); mod support; consoles; dynamic market economy.

## AA. Product decisions requiring the producer's approval

Only decisions that depend on vision, budget, licensing or creative direction. Recommended option first.

| ID | Decision | Options and trade-offs | Recommendation |
|---|---|---|---|
| AA-01 | **Map scale** (compression) | (a) keep 19:1 everywhere: whole region small and fast to drive, roads not recognisable, hairpins impossible; (b) low compression (3-5:1) on a hero corridor + 19:1 elsewhere: recognisable hero roads, more content per km, two scales to explain; (c) 1:1 corridor only: most authentic, very small playable area | (b), tested on one corridor before any global change |
| AA-02 | **Road widths** | (a) keep "two trucks always pass" (current): easy driving, kills the narrow-road USP; (b) real widths + passing bays: authentic, needs traffic meeting logic (exists) and passing-bay geometry (new) | (b) |
| AA-03 | **Trailers in the first release?** | articulated core exists but is off; needs content, lamps, swept path, routing | not in the vertical slice; P3 |
| AA-04 | **Minimum / recommended hardware and the 60 fps definition** | tie to measured tiers; dev laptop is not representative | decide after testing one mid-range PC (W-02) |
| AA-05 | **Is wiring surface grip "completing committed work" under the freeze?** | 1-2 day glue between two existing tested pieces | yes |
| AA-06 | **Degree of driving realism / off-road** | road trucking with weather (current core) vs SnowRunner-style deformable terrain (large new system) | road trucking first; off-road P4 |
| AA-07 | **India-specific identity**: RHD cabs, left-hand traffic, Indian vehicle mix, horns | already the direction | confirm |
| AA-08 | **Depth of company / fleet progression** | ETS2-style company with hired drivers vs owner-driver career | owner-driver career for the first release; company later |
| AA-09 | **UI stack**: Slate front end vs CommonUI layer | two stacks cost twice | pick one (CommonUI if gamepad/console matters; else Slate) |
| AA-10 | **OSM-derived data in the shipped game** (ODbL) | counsel needed | legal review before Steam page claims |
| AA-11 | **Truck brands** | fictional names + designs reviewed vs licensing real brands | fictional; legal review of likeness |
| AA-12 | **Backup / push policy** | push to the private GitHub remote vs other off-site backup | push to the private remote (or an encrypted backup) at least daily |
| AA-13 | **Version control for binary assets** at team scale | Git LFS (current) vs Perforce | Git LFS with file locking until more than ~3 people edit content; then evaluate Perforce |
| AA-14 | **Quality tier structure** (hardware-RT Lumen as a top tier?) | | software Lumen default, hardware RT top tier |
| AA-15 | **D3D11 SM5 support** | cooks shaders twice; Nanite/RT need SM6 | drop D3D11 unless the minimum hardware needs it |
| AA-16 | **Mod support** | | not before release |
| AA-17 | **Platforms and stores** | Steam only vs Steam + Epic; consoles | Windows/Steam first |
| AA-18 | **Weather and season scope** | all seasons incl. snow on high roads vs monsoon/dry first | monsoon + dry for the slice; winter later |
| AA-19 | **Multiplayer** | none planned in any doc | single-player only; reassess later with a separate security assessment |
| AA-20 | **Initial geographic boundary** | whole Uttarakhand square (exists) vs Almora district first | Almora-Nainital-Ranikhet triangle as the polished area inside the existing square |

---

## Appendix 1. Class inventory (UCLASS by module; headers, excluding Intermediate)

| Module | UCLASS | Main classes and role |
|---|---|---|
| `Source/HimalayanTruckSim/Audio` | 4 | `UHtsMenuSynthComponent`, `UHtsMenuAudioSubsystem` (menu music, ambience); `UHtsWorldCueComponent`, `UHtsWorldCueSubsystem` (toll machine sounds) |
| `.../Input` | 1 | `UHtsInputDevices` (game-instance subsystem: wheels, FFB, capture, calibration) |
| `.../Jobs` | 1 | `UHtsEconomySubsystem` (job board, pay, fuel, arrival) |
| `.../Toll` | 2 | `AHtsTollBarrierActor`, `UHtsTollSubsystem` |
| `.../UI` | 5 | `UHtsSlateContent`, `UHtsScreenHost` (CommonUI host), `UHtsUiRootWidget`, `UHtsUiSubsystem`, `UHtsWorldMapWidget`; screens are Slate widgets (`SHtsMainMenu`, `SHtsHub`, `SHtsJobBoard`, `SHtsPrep`, `SHtsGarage`, `SHtsFuelStop`, `SHtsDelivery`, `SHtsSettings`, `SHtsDevicesPage`, `SHtsWorldMapView`, `SHtsPauseMenu`, `SHtsCredits`, `SHtsLoading`, `SHtsConfirm`, `SHtsNotifyStack`, profile screens) |
| `.../Vehicle` | 11 (+3 USTRUCT) | `AHtsTruckPawn` (input, sim bridge, cameras, lamps), `AHtsDriveGameMode`, `AHtsDriveHUD`, `UHtsVehicleAudio`, `UHtsVehicleSynthComponent`, `UHtsVehiclePhysicsSubsystem`, `UHtsExhaustSmoke`, `UHtsTrafficSmoke`, `UHtsVehicleDef`, `UHtsVehicleCatalogue`, `UHtsVehicleSpec` (data assets) |
| `.../World` | 9 | `AHtsCareerGameMode`, `AHtsCareerPlayerController`, `AHtsRoad`, `AHtsSkyWeatherActor`, `UHtsWorldStateSubsystem`, `UHtsWorldMapSubsystem`, `UHtsVillageTierHISM`, `UHtsFrameStatsSubsystem`, `UHtsProgressSave` |
| `Source/HimalayanTruckSimEditor` | 2 | `UHtsMapBuildLibrary`, `UHtsWeatherAssets` |
| `Plugins/HtsTraffic` | 8 | `UHtsTrafficSubsystem`, `AHtsTrafficVehicleActor`, `AHtsTrafficMidFarActor`, `AHtsTrafficPartVehicleActor`, `UHtsTrafficShellComponent`, `UHtsTrafficLampsComponent`, `UHtsVehicleLampsComponent`, `UHtsTrafficSettings` (plain-C++ `HtsTrafficCore` has no UObjects) |
| `Plugins/HtsWorldGen` | 8 | `UHtsWorldGenCommandlet` (`-Task=` runner: ExtractOsm, BuildRoadNetwork, RouteRoads, FinalizePads, Generate, BuildEnv, BuildLandCover, BuildWater, BuildPlaces, BuildLandmarks, BuildBuildingInputs, BuildOsmBridges, BuildOsmLayers, BuildHeightmap, ExportRoadGraph, CheckRoadGraph, Guard, Hairpins, AccuracyPlaces, SelfTest, ZipProject), `UHtsWorldGenSettings`, `UHtsLevelTools`, `UHtsLevelToolsFake`, `UHtsBuildingLibrary`, 3 test vehicle types |
| `Plugins/RoadBuilder` (third-party, MIT) | 33 (+21 USTRUCT) | `ARoadScene`, `ARoadActor`, `AJunctionActor`, `AGroundActor`, `URoadLane`, `URoadStyle`, `ULaneShape`, `ULaneMarkStyle`, `URoadProps`, `AOSMActor` (derives `AGeoReferencingSystem`), settings, 6 editor factories |
| `Plugins/HtsRoads` | 1 | `UHtsRoadImportLibrary` (superseded importer) |

Data assets: 44 `DA_*` (vehicle defs) in `Content/HimalayanTruckSim/Vehicles/Defs`, 15 `DS_*` specs in `Vehicles/Specs`, `Vehicles/VehicleCatalogue.uasset`.

## Appendix 2. OSM tags: used, extracted only, ignored

| Tag | Status | Use (evidence) |
|---|---|---|
| `highway` | used | required; mapped to road class (`HtsRoadBuild.cpp:319`, list `HtsOsmExtract.cpp:117`); `_link` roads kept apart |
| `width` | **extracted, never read** | width comes from the class table (F-02) |
| `lanes` (+ `:forward/:backward`) | used | lane counts per direction (`HtsRoadGraph.cpp:135-143`) |
| `surface` | stored, unused | part of a merge key; not used for physics or materials |
| `smoothness` | stored, exported, unused | — |
| `incline` | **ignored** | slope from the DEM |
| `maxspeed` | used | parsed, exported to the graph |
| `oneway` | used | flow direction; roundabouts one-way; dual carriageways merged |
| `access`, `hgv` | used | access bits NoMotor / NoGoods / destination (`HtsRoadNetwork.h:13-15`); **not used in player routing** (N-03) |
| `maxheight`, `maxweight` | used | parsed and exported to the graph; **not used in routing** |
| `bridge`, `tunnel`, `layer` | used | structures, bridge levels, carve |
| `lit` | **ignored** | no reference anywhere (J-01) |
| `highway=street_lamp` | **ignored** | not extracted |
| `name`, `name:en`, `name:hi`, `ref` | used | signs, road names, numbered-road filter |
| control nodes (`barrier`, `traffic_calming`, `crossing`, `traffic_signals`, `railway`) | extracted | controls file; crossings/speed bumps reach the graph but are unused by traffic (M-05) |

## Appendix 3. Verification of helper findings (spot checks in source by the head session)

| Claim | Checked at | Result |
|---|---|---|
| Road width table forces two-truck widths | `HtsNetworkOps.h:360-375` | confirmed |
| Ground callback sets mu = 1 | `HtsVehicleSim.cpp:229-237` | confirmed |
| Only 4 traffic vehicles get beams | `HtsLamps.h:95` | confirmed |
| No `lit` / `street_lamp` handling | grep `Plugins/HtsWorldGen/Source`, `Source/` | confirmed (0 hits) |
| Swept-path radius 11.5 m provisional | `HtsHairpins.h:15` | confirmed |
| N40 measured against the thinned network | `HtsAcceptance.cpp:870-876` | consistent (loop over `In.Source->Roads`) |
| Key remap not applied to the pawn | `HtsTruckPawn.cpp:1080-1089` | confirmed |
| Assessment doc deleted from git | `git show --stat 046be4153` | confirmed |
| Map origin default (Kumaon) vs active region | `HtsGeoRef.h:12-13` | default confirmed; per-run override not audited at every call site |
| OSM-derived data staged in the package | `Config/DefaultGame.ini:28-36` | confirmed |
| Weather audio pulled by the vehicle audio | `HtsVehicleAudio.cpp:420-434` | confirmed |
| Colour-blind setting has no visual effect | grep `ColourBlind` | only settings model and screen read it |
| Project Blueprints = 0 | `find Content -iname 'BP_*'` | confirmed (all 20 BP_ + 4 ABP_ in third-party packs) |

Not verified by the head session (taken from helper reports with their evidence): test counts per runner, rb13/rb14 acceptance numbers, audio feature list, UCLASS counts, licence table contents, web research facts (each row carries its URL).
