# Himalayan Truck Sim - read this first (index of the project, 2026-10-23)

Studio: Cargo Craft Games. A realistic PC truck simulator on the mountain roads of Uttarakhand (Kumaon first, then Himachal, Ladakh and western Nepal), Unreal Engine 5.8.3, game code in C++.
The player is a young unemployed man from Kumaon who takes a truck driving job (bus career later): `GAME_DESIGN.md`. The map is real: roads from OpenStreetMap, heights from SRTM, squeezed 19:1
horizontally and 10:1 vertically like ETS2 (`KUMAON_MAP.md` section 1); nothing is placed by hand, every layer comes from a tool that can be run again. Real km are shown and paid, the drive is compressed.
(The handover file of the first days sits in the project root, local only. This README wins where they disagree.)

## 1. Folder map (the newest structure work: `PROJECT_STRUCTURE.md`)
| Where | What |
|---|---|
| `Source/HimalayanTruckSim/` | the game module: `Vehicle/` (truck pawn, wheel / drivetrain sim, plain-C++ `Vehicle/Core`), `World/` (world map, career game mode, progress save; plain-C++ `World/Core`), `UI/` |
| `Plugins/HtsWorldGen/` | the road and world generator (editor only): `HtsWorldGenCore` (network preparation, meshes, carve, structures, buildings, guard, lane graph export, OSM data step in C++, acceptance tests) and `HtsWorldGenEditor` (headless tasks, importer, panel, self-test bench) |
| `Plugins/HtsTraffic/` | the traffic runtime plugin (dormant: not in the .uproject yet): plain-C++ core `HtsTrafficCore` + standalone tests `Tests/run_tests.bat` (not yet under git) |
| `Plugins/RoadBuilder/`, `Plugins/HtsRoads/` | third-party road tool ported to 5.8 (`THIRD_PARTY.md`) and the first small importer; the map is now built by `HtsWorldGen` |
| `Tools/` | offline Python tools and editor automation: `kumaon/` (heights, finalize, editor scripts, `ue_run.py`), `roads/` (structures, furniture, signs, gantries), `region/` (region builds), `osm/` (PBF reader, fetchers), `blender/`, `vehicles/`, `uemcp.py` (editor tool server client) |
| `Data/` | `Regions/<id>/` (region data, `regions.json` = the squares), `World/` (world map data), `Vehicles/catalogue.json`, `Furniture/` (sign and gantry kits); `Data/Raw` and `Data/Generated` are rebuildable and not in git |
| `Tests/` | standalone test programs `WorldCore/`, `VehicleCore/` (run with their `run_tests.bat`, no editor needed) |
| `Content/` | Unreal assets (Git LFS), 10 folders since the clean-up: `HimalayanTruckSim/` (ours), `ThirdParty/` (new packs go here), four packs left in place because plugin C++ or the landscape master material points at them, World Partition files; layout and the pack table in `PROJECT_STRUCTURE.md` |
| `Docs/` | this folder: one document per system, `Research/` (evidence), `Benchmarks/` (proof pictures by date), `_archive/` (finished plans) |
| outside the repo, on D: | `D:\HimalayanTruckSim_UE\scratch\` (every run script, run outputs `uk_out/<tag>`, logs: never on C:), `_quarantine\` (12 unused Content packs moved, not deleted, with a manifest: 18 GB), `HtsDev*` (private build copies of the plugin of the working sessions: do not touch), `assets\` (the producer's downloads, not part of the project), `Share`, `ForKaram_Assets` and two .7z (made for the friend, not needed, do not delete without asking), `D:\HimalayanTruckSim` (the frozen Unity project with the old design numbers) |

## 2. Where each system is documented
| System | Read | In one line |
|---|---|---|
| Roads, junctions, carve, structures (plugin) | `HTS_WORLDGEN_PLUGIN.md` | needs, architecture, the issue register I01.. (every problem we hit as a rule AND an automated check; ids I63 and I87-I90 exist twice, cite a row with its title) and the status log |
| Is the road right? | `ROAD_QA.md`, `DECISIONS.md` | the lane audit, the edge-case catalogue, the decisions log (D1..D37, newest first) |
| Run, build, refresh | `RUNBOOK_ROADS.md` | dev build, headless runs, site lab, the whole refresh chain, QA tools, pitfalls |
| Data: OSM to road network | `OSM_DATA_STEP.md`, `UTTARAKHAND_MAP.md`, `KUMAON_MAP.md` | the C++ data step (stages 1 to 3b part 2 done, part 3 running), what the map holds and the Python chain that is still the reference, the first map |
| Bridges and tunnels | `Research/BRIDGES.md` + register rows, `DECISIONS.md` D36 | audit, first slice (decks, span opening, water window), open: channel blocked, style kit, OSM tunnels |
| Signs and gantries | `ROAD_SIGNS.md`, `ROAD_SIGNS_GANTRY.md` | Indian direction boards in Hindi + English, region kit, manifest generator |
| Villages, towns, landmarks | register rows I91-I93, `LANDMARKS_MODELS.md`, `ASSET_INVENTORY.md` | houses on terraces, tiers, landmark model list, pack inventory (packs moved by the clean-up: see `PROJECT_STRUCTURE.md`) |
| Traffic | `TRAFFIC_SYSTEM.md`, `ROAD_GRAPH_EXPORT.md`, `ROAD_GRAPH_SCHEMA.md` | decision, plan, 40-row complaint register, state (13.1); the lane graph `road_graph.json` |
| Driving and vehicles | `DRIVING.md`, `VEHICLE_CATALOGUE.md`, `Research/DRIVING_PLUGINS.md` | the drivable truck, controls, autopilot test, 7 trucks + 15 traffic vehicles, reference study |
| World map and start towns | `WORLD_MAP.md` | the map of India, three start pins, unlock rules (data) |
| Map accuracy | `MAP_ACCURACY.md` | what is true and what is not, decisions D1-D7, the regression `scratch/accuracy/run_accuracy.py` |
| Regions, connectivity | `../Data/Regions/regions.json`, `UTTARAKHAND_MAP.md`; the regions and the connectivity work are writing their own documents | squares and data; the join pass; making the numbered roads one network |
| Tough roads, player wishes | `Research/TOUGH_ROADS.md`, `Research/PLAYER_WANTS_TRUCK_SIMS.md` | 58 roads on one scale; what players want and cannot get (our differentiators D1-D11) |
| Design, licences, history | `GAME_DESIGN.md`, `THIRD_PARTY.md`, `UNREAL_EVALUATION.md`, `Research/KUMAON_DISTRICTS.md`, `Research/TRAFFIC_SYSTEMS.md` (superseded by `TRAFFIC_SYSTEM.md`, kept because the plan cites it) | premise and careers, credits (OSM, SRTM, Natural Earth), why Unreal |

Docs that are GENERATED (edit their source, not the file, or the next run loses the change): `TRAFFIC_SYSTEM.md` (from `scratch/traffic_research/parts/` by `assemble_doc.py`), `MAP_ACCURACY.md` (from `scratch/accuracy/MAP_ACCURACY.template.md`), `Research/TOUGH_ROADS.md` (from `scratch/tough/build_doc.py`).

## 3. How a full road refresh runs (details and pitfalls: `RUNBOOK_ROADS.md`)
Scripts are in `D:\HimalayanTruckSim_UE\scratch`. 1) Build the plugin dev copy after a code change: `python scratch/hdev_manual_build2.py 8` (1-3 min; the editor can stay open; never `Build.bat`, it waits on a machine-wide lock).
2) One headless whole-map run: `bash scratch/run_gen_region.sh <tag> <network json>` writes `scratch/uk_out/<tag>/` (cells, `net_prepared.json`, `quality.json` = the defect register with lat / lon, `quality.tests.json` = acceptance tests; 4-5 min). A single defect is reproduced in 15 s with `crop_net.py` + `-Window=x,y,half`.
3) The whole level: `bash scratch/chain4.sh <road> <bld> <guard> <guard2>` (new sign manifest) or `chain5.sh` (reuses one): roads + buildings + guard, environment (forest, rocks, villages), clean every World Partition actor of the old sets, import cells, landscape, furniture, signs, then the viewport; measured 25 minutes on an idle machine (`chain4.sh uk71`, 2026-10-23 11:07-11:31), an hour when other jobs run; the editor must be idle and the laptop awake.
4) After ANY editor work: `bash scratch/viewport_refresh.sh`. Check the refresh log for "ERROR" and look at one place on the real map before calling it done. The main binary is rebuilt only by the main road session (`scratch/main_rebuild2.sh`, editor closed); other sessions use private copies.

## 4. The producer's standing rules (the short list; every one has a reason in the project notes)
1. **Keep ALL roads** (2026-10-23, `DECISIONS.md` D35): nothing in the data is removed; a bad road is repaired or built properly (dead ends are linked or given a proper end, a steep fork is fixed by geometry). Test N40 (road coverage) must stay 0.
2. **Decide like a studio head**: once told to work, decide, log in `DECISIONS.md` and continue; answer every question as text; brief in plain words with numbers; small, then one region, then the whole map.
3. **Research before building, then always C++**: look at engine built-ins, GitHub, Fab and the producer's folders first, write the findings, take references (licence read), list the edge cases and tests, build in C++ (plain-C++ cores with standalone tests; Python only for the offline reference chain and editor automation).
4. **Quality bar**: PC first, scalable from Low to Epic and measured, judged by the LOOK next to ETS2 / SnowRunner / The Bus; verify in numbers AND pictures, review every own screenshot, sweep every sibling of a defect, find the root cause once and fix it in the plugin (every fix = a feature + a detector; the defect list must be empty; nothing solid in any lane).
5. **No pirated or cracked assets**, ever; paid packs only through the producer's Fab account; never run installers from the assets folder; unused packs are quarantined, not deleted; fictional truck names and no real brands in anything public.
6. **The machine is the producer's office laptop**: local commits only (identity Goki27, one commit per shipped feature, no AI wording, no push, no upload), no downloads or installs (approved data downloads: anonymous public files only, never an account), no system changes, offline jobs, one heavy job at a time, write only under `D:\HimalayanTruckSim_UE` (scratch there), never on C:, no unattended recurring prompts; sleep / Modern Standby kills long runs (sleep must be Never on AC before an overnight job).
7. **After any editor work restore the viewport** (his camera spot, region loaded and lit, the whole terrain stays loaded); never leave actors hidden or regions unloaded; side sessions never touch the editor.
8. Line endings: the repo is `* -text`, files keep their own CRLF or LF; patch with tools that keep them; other sessions edit the same files, so re-read right before an edit and commit only your own paths.

## 5. Open items per system (2026-10-23, 15:20; the working sessions update this list)
- **Today's plan (producer, 13:59)**: roads first (about two hours), then the driving system is built; the final road refresh (about 40 min, editor idle) was planned for 15:15; he reviews everything at 17:00. "The tunnels are still not built": the cause is found (D36: the OSM tunnel flag is dropped for every road under 60 game m; fix `MarkOsmTunnels` in progress).
- **Roads / plugin**: keep-all-roads is being built (D35; first whole-map result: more defects, N40 still 105 lost roads from other stages); connectivity of the numbered roads (uk71: 15 of 27 known town pairs have no route; plugin stage `RestoreMainRoads` + tests N29-N31 in progress; the join pass of the regions work waits behind it, off by default). Defect families still open: N12 tight bends (~630), N23 low decks (~175 lane samples, row I98), N08 tapered ends, M01-M07 seams, the vertical fork class (slab at game 4826 / -845), short village decks in junction clusters (I101), channel blocked under 15 % of river decks (target 10 %). The mountain roads are about 6 times too straight and the carve flattens the cliffs (`Research/TOUGH_ROADS.md` section 4).
- **Data step in C++**: stage 3b part 3 (height solve, profiles) is running; part 4 next; open: the Python reference drifted (`HTS_STUB_CHAIN` default on); then the producer's yes to run the chain on the C++ network into a new folder.
- **Traffic**: core done and tested (273 tests, spawn planner done); next tier clocks + budget governor, engine module, real signals; the core has no git history yet; the real-graph numbers are on the old export, none exists for the uk71 map.
- **Driving**: first drivable truck exists; the plain-C++ vehicle core with a lane drive-through harness is being built; the driving system is the next big job after the roads.
- **World map**: link and first run need the main session's GO; the Almora start is lost on every road run newer than uk71; `regions.json` has a proposed 5th region the map data lacks (test fails); unlock numbers are placeholders.
- **Map accuracy and regions**: decisions D1-D7 (`MAP_ACCURACY.md`) wait for the producer; the final region squares (Ladakh 34.2 N 76.95 E, Nepal west 28.6 N 82.5 E) are decided but not yet in `regions.json`; `build_places.py` re-run pending.
- **Signs**: kit v2 meshes to import, Hindi forms missing (24), signs are regenerated after any network change; check the Hindi font licence before shipping.
- **Vehicles, towns, look**: vehicle issues in `VEHICLE_CATALOGUE.md`; town population with the producer's hometown assets after the roads are accepted; colour grading, cut-face look, trail layer; the engine-sound base pack (`GranularToolkit`) is in the quarantine and is the first to restore for audio.

## 6. Archive (`_archive/`, never deleted)
- `_archive/PROOF_SPRINT.md` - the 4-day Unreal gate of 2026-10-18; never closed (the map came first), superseded by `DRIVING.md` and `Benchmarks/`.
- `_archive/WORLD_DRESSING.md` - the world-dressing plan of 2026-10-18 with its status table; superseded by the plugin stages (forest, rocks, villages, buildings) and the table in `UTTARAKHAND_MAP.md`.
- Older and partly historic but still referenced, so left in place (banner or pointer inside): `KUMAON_MAP.md` (sections 1, 2, 4b current), `UTTARAKHAND_MAP.md` (the 2026-10-21 state); `ARTIST_GUIDE.md` and `ASSET_INVENTORY.md` already point to `PROJECT_STRUCTURE.md` for the pack locations changed by the clean-up.
