# ETS2 study handover: review (2026-12-06)

Reviewer: side session of the main chat. Subject: `C:\Users\GS119577\Downloads\ETS2_Study_Handover.zip` (224,748 bytes, 46 files, 12 chapters + README + `data/` + `tools/`).
Method: extracted to `claude_temp/ets2_study/x/` (nothing run; all files read as text; no exe/dll/java/python from the zip was executed). Compared with `Docs/ETS2_BEHAVIOUR_STUDY.md` (49 rows), `Docs/README.md` (rules 1-5), `Docs/MASTER_DIRECTIVE_2026-10-28.md`, `Docs/PERFORMANCE.md` (the last two only scanned for ETS2 / licence rules and perf scope), `Docs/DECISIONS.md`, `Docs/Research/COCKPIT_VIEW.md`, `Docs/DRIVING.md`.
Nothing in the project was changed except this file. Uncommitted.

## Verdict (short)

- **Useful: partly.** As a map of *what ETS2 tunes and how it is structured* it is a good checklist. As a source of numbers it is **not usable**: nearly all numbers come from unpacking the game's archives and decompiling the game program, which our own rule forbids (`ETS2_BEHAVIOUR_STUDY.md` line 3: "Not by decompiling or unpacking the game").
- **Legal/rule status: red for the package as a file.** Keep it out of the repo and out of any shared drive. Use it only as a list of questions; re-derive every value from public sources or our own measurement before it enters the project.
- Covers none of the 49 rows we expected as *measured behaviour* (it has no gameplay measurements at all, only definition-file constants), so the producer's measurement sheet still has to be filled by playing / public material.
- Contains no performance data (`PERFORMANCE.md` is unaffected).

## 1. What the package contains

| Part | Size | What it holds | Origin of the content |
|---|---|---|---|
| `README.md` | 4.6 KB | index, evidence labels [DATA] / [INFERRED] / [SUGGESTION] / [EXE], "do not redistribute" | author's text |
| `01_how_the_game_is_packaged.md` | 3.5 KB | `.scs` archive sizes, HashFS v2, SII text format, how `def.scs` was extracted (third-party extractor, GPL-2.0, deep scan) | observation of the install folder + unpacking |
| `02_camera_system.md` | 8 KB | chase-camera numbers (distance 4-9 m, FOV 62, pivot, speed offset), interior-camera angle tables, bumper/wheel/window/top/TV, shake loop, assists list | def.scs values; one chapter-11 cross-check from decompiled code |
| `03_traffic_and_ai.md` | 8 KB | lane-rule model, 196 traffic rules, density by hour, country car weights, speed limits, spawn/despawn distances | def.scs values + exe constants |
| `04_vehicle_and_physics_data.md` | 8.8 KB | engines (torque curves), gearboxes, chassis axle masses, tyres, trailers, cargo, damage coefficients and wear | def.scs values |
| `05_rules_police_economy.md` | 6.5 KB | 14 fines + formulas, speeding multiplier, driving hours, job/economy constants, XP, loans, garages, hired drivers | def.scs values |
| `06_world_roads_signs.md` | 4.3 KB | catalogue counts (3,366 prefabs, 8,564 sign models...), 42 s two-phase traffic light | def.scs values |
| `07_blueprint_for_your_own_game.md` | 6.2 KB | author's suggestions: architecture, drivetrain formulas (standard), camera pseudo-code, 4-step traffic, 10-week plan | author's own advice |
| `08_honest_limits_and_next_steps.md` | 5 KB | what is known / unknown; story of REA + Ghidra runs on `eurotrucks2.exe` | author's log |
| `09_program_architecture_evidence.md` | 9.1 KB | engine = Prism3D, PhysX 3.4 + Bullet, 322 source file names, 338 `g_*` setting names | read from the exe's embedded strings/metadata |
| `10_second_pass_physics_ai_data_model.md` | 12.9 KB | global physics table (brakes, steering, drivetrain viscosity, air drag, tyre bristle factors), driver-head spring model, AI global rules, force feedback, exe field tables | def.scs values + exe tables |
| `11_tracing_the_code.md` | 9.1 KB | chase-camera smoothing "verified from the code" as pseudocode, function addresses in the exe, inertia code summary | **decompilation** (Ghidra) of the exe |
| `12_ai_driving_model_and_surfaces.md` | 5.8 KB | all AI tuning defaults, AI kinematics formulas "verified from decompiled code", surface friction table | **decompilation** + extraction from `base.scs` |
| `data/tables/*.csv` (7) | 31 / 30 / 1.4 / 78 / 51 / 32 / 22 KB | cargo, engines, tires, traffic vehicles, trailers, transmissions, truck chassis, row by row | dump of def.scs |
| `data/material_db.txt` | 7.3 KB | the surface list (20 surfaces: friction, restitution, bump, `pt_crr`, static/dynamic friction, particles) | **verbatim copy of a game file** from `base.scs` (still contains SCS's internal comments) |
| `data/vocab.json` | 186 KB | all 284 unit types and every attribute name of the game's data model | dump of def.scs |
| `data/exe/property_tables.json`, `unit_layouts.json` | 656 KB / 191 KB | 5,325 field names + byte offsets + type codes of the game's classes | read out of the exe's memory image |
| `data/exe/traffic_data_defaults.json` | 3 KB | ~90 AI default values from the exe's constructor | read out of the exe's code |
| `data/exe/rtti_classes.txt`, `rtti_namespaces.txt`, `source_tree.txt`, `settings_names.json` | 21 KB / 0.3 / 11 / 15 | class names, internal source tree of the vendor, setting names | exe metadata |
| `tools/` (14) | 1-9 KB each | 11 small Python readers of the exe/archives, 2 Ghidra Java scripts, `tables.py`, `vocab.py` | author's scripts (not run) |

Note: the README says "Not included: raw copies of the game's files". That is not true for `data/material_db.txt`, and the CSV/JSON files are row-by-row dumps of game data.

## 2. Is it helpful for Himalayan Truck Sim?

Rule used for every row: an *idea or structure* (what to tune, how to organise it) is fine; a *number copied from the game's files or program* is not. "Safe source" says where we get a clean value instead.

### Traffic (`Plugins/HtsTraffic`, `Docs/TRAFFIC_SYSTEM.md`, `Docs/Research/HILL_TRAFFIC_BEHAVIOUR.md`)
| Idea in the zip | Maps to | Status in our project | Usable as |
|---|---|---|---|
| Rules live on lanes/zones, not in cars (ch03) | `HtsGraph.h`, `HtsGraphV2.h`, `HtsRoad.h`, `HtsJunction.h`, `HtsPassingPlaces.h` | already our design (lane graph + closed links + passing places) | confirms; nothing to add |
| Spawn / despawn in distance bands with hysteresis, never in view (ch10 §3) | `HtsSpawn.h`, `Docs/TRAFFIC_SYSTEM.md` | we have spawn rules; check that despawn > spawn radius by a margin | idea only (the 600/200/80 m figures are from the data/exe: do not use; our radii come from our own FOV/visibility tests) |
| Density table by hour per road class (ch03) | `HtsSpawn.h`, `HtsBudget.h` | day/night density exists in part | idea; calibrate to Indian hill-road traffic counts (published surveys, e.g. IRC / MoRTH classified counts) |
| Two personality sliders (safety, patience) scaling gaps, braking, horn delay (ch10, ch12) | `HtsVehicle.h:68` (`TimeHeadway{1.4,1.8}` range), `HtsDriver.h` | we already have per-driver ranges | idea; ranges stay ours (TRAFFIC_MOTION_REFERENCE.md has the published headway sources) |
| Yield event to break small-road deadlocks, timer-based (ch10) | `HtsNegotiation.h`, `HtsMeetingDirector.h`, `Docs/TRAFFIC_RIGHT_OF_WAY.md` | we have a richer negotiation + meeting director for hill roads | idea only; ours is further along |
| Kinematic AI with constant-power acceleration, "time to cover a distance" (ch12 §2) | `HtsMotion.h`, `HtsEnvelope.h` | different approach (envelopes, swept path) | **do not use**: this is derived from decompiled code |
| Virtual shortening of long vehicles in turns (ch10) | `HtsEnvelope.h` swept path | we do true swept-path | ours is better; skip |
| Per-country car weights as a weighted list | `HtsModelPicker.h` | exists | idea; weights from Indian registration/market data |

### Truck physics (`Vehicle/Core`, `Docs/DRIVING.md`, `Docs/Research/TRUCK_PHYSICS_REFERENCE.md`, `Docs/SURFACE_GRIP.md`)
| Idea | Maps to | Status | Usable as |
|---|---|---|---|
| Drivetrain as inertias coupled by viscous torques; clutch/converter strength jumps when connected (ch10) | `HtsVehClutch.h`, DRIVING.md D-CLUTCH1 | we already have a slip/clutch model measured in tests | idea; the 1.0 / 10.0 / 0.2 factors are dev-tuning constants, skip |
| Brake temperature state / fade (ch10) | DRIVING.md rows "Brake fade", `Realism_Brake_Heat_And_Fade` | **already built, with real values (350 C fade)** | nothing to take |
| Air drag = k v^2 (ch10) | DRIVING.md row "Air drag" (0.5 x 1.225 x Cd A) | already physical, with altitude | skip |
| Per-axle masses, powered/steerable/liftable axle lists, cargo COG limits (ch04) | truck catalogue `Data/Vehicles/catalogue.json`, `HtsVehLoad` | have our own trucks | structure only (fields list is a good completeness check) |
| Surface table: friction, rolling resistance per surface, wet/snow values (ch12 §4, `material_db.txt`) | `HtsVehGrip.h`, `Docs/SURFACE_GRIP.md` | we have PM_HTS-style surface grip phase 4 | **do not use the values**; take the surface *list* idea and fill from published tyre-road friction data (e.g. standard handbooks), `SURFACE_GRIP.md` already cites sources |
| Trailer fifth-wheel limits (pitch 20 / roll 3) | `Docs/TRAILER_PLAN.md` | trailer not yet built | idea; use real fifth-wheel specs (SAE / manufacturer, published) |
| Assist list (ABS, hill brake assist, trailer stability, anti-slip, retarder auto...) from `g_*` names (ch09 §4) | `HtsVehAlerts.h`, UI settings | partially present | feature checklist; setting names are visible in the game's option screens, so the feature list is observable |
| Inertia of bodies from analytic primitives + parallel axis (ch11) | n/a | standard textbook | nothing new |

### Jobs / economy (`Data/Jobs/economy.json`, `Docs/UI_SYSTEM.md`, `Docs/TOLL_SYSTEM.md`)
| Idea | Maps to | Status | Usable as |
|---|---|---|---|
| All rules in one data file (fines, loans, thresholds) (ch05, ch07) | `Data/Jobs/economy.json` | already so | confirms |
| Fine escalation per 10 km/h over limit, cap; level scaling; police nearby x2 (ch05 §1) | `UI_SYSTEM.md` fines hooks (`AddFine`) | speeding/overload/red-light fines exist; no escalation curve yet | **structure only**. Amounts and the multiplier come from Indian traffic law (Motor Vehicles Act 1988 as amended 2019; published; to be verified by us) |
| Delivery rating bands by damage % (7 grades) (ch05 §4) | `SHtsDelivery` | we have damage in the statement | idea; bands are design values |
| Cargo damage cost = flat + % of reward (ch05) | `SetCargoDamage` hook | open | idea; design value, label it |
| Driving-hours rule (11 h / 9 h) | none | EU law, not India | skip (India has its own rules; research separately) |
| Loans, garages, hired drivers, XP | none | not in scope for the first slice | later; numbers must be ours |
| Cargo CSV (322 cargos with mass, reward/km, fragility, body types) | cargo list in jobs data | we have a small India-specific set | **do not import**; only the list of attribute names (mass, fragility, body type, min/max distance) is a useful schema check |

### UI (`UI/Core`, `Docs/UI_SYSTEM.md`, `Docs/Research/GAME_UI_REFERENCE.md`)
Little. The zip says the UI is one handler per screen and lists screens (truck config, lights, mirrors, assistant). We already have `HtsUiFlow`, `HtsUiJobMap`, `HtsUiSettings`. Only the settings-name list (HUD speed-limit warning, GPS routing mode, blind spot...) is a checklist for the settings menu. D-UI6 says "Himalayan truck art, not an ETS2 copy": keep it.

### Camera (`Docs/Research/COCKPIT_VIEW.md`, `Docs/DECISIONS.md` D-COCK1, `HtsVehCockpit.h`)
| Idea | Status | Usable as |
|---|---|---|
| Exponential smoothing `x += (target - x) * (1 - exp(-rate dt))`, frame-rate independent (ch07; ch11 shows the game uses `min(dt*rate,1)`) | standard control math; our chase cam already lags (steering late 30 Oct note) | **yes**, textbook; use the exp form, not the game's |
| Speed-dependent camera pull-back, ramp between two speeds | our chase 16/1.3/6 m | idea; tune by our own frames next to real photos (producer rule) |
| Head-offset table by look angle (lean to see past the pillar) | `HtsVehCockpit.h` has head tilt | idea; measure our cab |
| Spring-damper driver head (pitch +-5/8 deg, bob 8 cm) (ch10 §2) | D-COCK1 has seat eye + tangent look | idea (2-DOF spring-damper with acceleration input is standard); limits are our design values |
| Camera options layered on a basic camera (steering look, physics sway, blinker look, auto-centre delay, horizon lock) | partly built (look into turns) | feature checklist |
| Numbers (62 deg FOV, 4-9 m, 70 deg interior) | we already hold a public-source note: SCS config `camera_fov: 70`, `g_fov` 50 vertical default (COCKPIT_VIEW.md rows 16-17 cite their public source) | skip the zip's copies; keep the cited public ones |

### Audio (`Vehicle/Core/HtsAud*`)
Almost nothing: interior attenuation 5 % / pitch 0.6 and force-feedback numbers (ch05 §7, ch10 §4). Our audio is our own synthesis plus licensed recordings (D-AUD*). Skip; measure by ear if wanted.

### Damage / destruction (`Docs/DESTRUCTION_PLAN.md`, `HtsDestruct`)
| Idea | Usable as |
|---|---|
| Damage per part (cabin, chassis, engine, transmission, wheels, cargo), energy ~ v^2 and masses, share passed truck to trailer, slow wear per km with a permanent "unfixable" share (ch04, ch07) | structure: yes (it is what a damage model looks like). Coefficients (0.0007, 0.8/1.0/0.5/0.3/0.15, 4/5/2/1/1 %) are game data: **no**. Ours come from crash-energy physics (published) and are design values labelled with risk |
| Damaged-vehicle-use fine, trailer-dragging damage | idea |

### Weather
Nothing direct. The AI speed factors for sun/wet/fog (0.9/0.93/0.85) in ch12 are exe defaults (tainted). Use published speed-reduction-in-rain/fog studies for `HtsEnv` / traffic (`Docs/WEATHER_SYSTEM.md`, `Research/SKY_WEATHER_REFERENCE.md` already source theirs).

### World / roads / signs
Catalogue idea (road look + prefab + sign templates with real mileage targets) matches `ROAD_SIGNS.md` and the generated sign manifests. Traffic-light timetable idea (two phases offset half a cycle) is trivial; our own timing should follow Indian practice (IRC:93 signal guidelines, published; verify).

### Where it helps nothing
`PERFORMANCE.md`, level streaming numbers, rendering, Lumen/Nanite: the zip only says sectors are streamed by tasks. Nothing to act on.

## 3. Licence / legal risk

Our rule (`ETS2_BEHAVIOUR_STUDY.md`, `README.md` rule 3, this task's brief): no reverse engineering, no copying ETS2 code/assets/data files. Observed behaviour and published facts are fine.

| Item in the zip | What it is | Verdict |
|---|---|---|
| Method: `def.scs` unpacked with a third-party extractor; `base.scs` / `base_vehicle.scs` / `base_map.scs` listed and partly read | **unpacking the game's archives** | breaks our acquisition rule. The extractor is GPL-2.0 (a tool licence, not a data licence) |
| Ch11, ch12 §2, `tools/ghidra_*.java`, `tools/exe_*.py`, `data/exe/*` | **decompiled / disassembled program code**, function addresses, constants read from code, field tables and defaults read from the program's memory image | **Must NOT enter the project.** This is reverse engineering of the program. The pseudocode is the author's paraphrase, but derived from decompiled code |
| `data/material_db.txt` | verbatim copy of a game file | **Must NOT enter the project** (copyrighted game data) |
| `data/tables/*.csv`, `data/vocab.json` | systematic dumps of the game's definition files (every engine, gearbox, cargo, traffic vehicle...) | **Must NOT enter the project.** Extracted game data; a database of it is also at risk as a derivative |
| `data/exe/source_tree.txt`, `rtti_classes.txt`, `settings_names.json` | the vendor's internal source file names, class names, setting names from the program | do not copy into our docs (internal vendor information obtained by reading the binary) |
| Ch02-06, ch10 constant tables (camera, fines, coefficients, density) | the game's tuning constants, in prose | the numbers are game data: do not paste into our data or code. Structure/ideas are fine |
| Ch07 blueprint, standard formulas (drivetrain, resistances, IDM, exponential smoothing) | author's advice + textbook | fine (standard engineering) |
| Ch08 | narrative of tooling | harmless, but confirms the decompile happened |
| Package self-description | "Do not redistribute"; claims no raw copies; says tables to stay private | the claim of "no raw copies" is wrong (see material_db) |

Other points:
- I have not reviewed the ETS2 EULA text; EULAs of this kind normally forbid extracting and decompiling. The producer should treat that as probable and check the licence before keeping the zip, since keeping it is lower risk than shipping anything derived from it.
- **Clean-room caution:** I and any session that reads the zip now know its numbers. For every system we build next, the implementer must cite a *public or measured* source for each value (our standing real-data rule) and must not take the number from this zip. If a value is only "known" from this zip, mark it "no clean source yet" and measure or find one.
- Do not commit the zip, do not place it under the repo or `Docs/`, do not let it go into any build or shared cloud folder. It is currently only in `Downloads` and in `claude_temp/ets2_study/x/` (inside the project's temp tree, outside git).
- Suggested handling: keep one copy in `claude_temp/ets2_study/` (done), delete `x/` when finished, and note in `Docs/DECISIONS.md` that the package was reviewed and rejected as a number source.

## 4. Verdict and top 10 items to adopt (as ideas, with clean sources)

**Helpful: partly.** Useful as a design checklist and as a list of "what to measure"; not usable as data.

Labels: **published** = a public source exists and we cite it; **measured** = we measure in game or in tests; **design value** = our decision, risk stated.

| # | Adopt | Where | Label / source to use | Risk |
|---|---|---|---|---|
| 1 | One data file for every tunable rule (fines, thresholds, camera, traffic) | `Data/Jobs/economy.json` pattern extended to camera/traffic | design value (pattern, textbook) | none |
| 2 | Frame-rate-independent exponential smoothing for the chase camera and any lagged value; fixes the late-steering feel in the 30 Oct note | chase camera code, `HtsVehCockpit.h` | textbook formula `1 - exp(-rate*dt)`; rate tuned by our frames next to real photos | low; rate is a design value |
| 3 | Spawn and despawn bands with hysteresis, despawn only out of sight | `HtsSpawn.h` | radii **measured** from our own FOV/visibility and hill-road sight distance; hysteresis is the idea | low |
| 4 | Time-of-day density curve per road class | `HtsSpawn.h`, `HtsBudget.h` | **published** Indian traffic count data (IRC / MoRTH surveys) for the shape, our road classes | medium: hill-road data is thin; label as design value where missing |
| 5 | Two driver personality sliders (safety, patience) scaling headway, braking, horn delay | `HtsDriver.h`, `HtsVehicle.h:68` | ranges **published** (headway literature already in `TRAFFIC_MOTION_REFERENCE.md`), slider mapping is design | low |
| 6 | Timer-based yield event only as a last-resort deadlock breaker on single-lane hill roads | `HtsNegotiation.h`, `HtsMeetingDirector.h` | design value; our negotiation stays primary | low |
| 7 | Speeding fine that grows per 10 km/h over the limit, capped, doubled with police nearby; level/reputation scaling | economy.json, `AddFine` hook | amounts **published** (Motor Vehicles Act 1988, 2019 amendment; to verify); the curve shape is a design value | medium: the actual Indian fine table must be checked before use |
| 8 | Damage split by part with energy ~ v^2 and a permanent wear share ("never fully repaired") | `DESTRUCTION_PLAN.md`, `HtsDestruct` | structure idea; coefficients from crash-energy physics (**published**) and **design values** with risk noted | medium (balance) |
| 9 | Spring-damper driver head for cab sway, fed by acceleration, with limits | `HtsVehCockpit.h`, D-COCK1 | textbook 2-DOF spring-damper; limits **measured** against our cab frames | low |
| 10 | Assist and difficulty options list (ABS, hill-start hold, trailer stability, anti-slip, retarder auto, speed-limit warning) as settings in the menu | `HtsUiSettings`, `HtsVehAlerts.h` | feature list is observable in the shipped game's options (**published**: manual/wiki) | low |

Not on the list on purpose: any number from ch03-05, ch10, ch12 or the CSV/JSON files; the AI kinematic formulas; the tyre/bristle factors; the surface table values; the 11 h / 9 h driving rule (EU, not India).

## 5. What to ask the producer

1. Confirm the zip stays outside git and is not shared further (recommended).
2. Fill the 49-row sheet by playing and public material as planned; this zip does not shorten that work except as a prompt of which rows matter.
3. If the producer wants, record the "reviewed and rejected as number source" decision in `DECISIONS.md` (main chat commits).
