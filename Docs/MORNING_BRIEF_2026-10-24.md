# Morning brief, 2026-10-24 (the night you were away)

93 local commits (Goki27, nothing pushed). This page: what needs you, then what was done, then where each thing lives. Written by the main session at 06:50; the sessions kept working after that, `git log` has the rest.

## 1. What needs you (in this order)

1. **One click in the main editor.** A modal dialog "Insert New Landscape Edit Layer" (Water layer position, button *Complete*) has blocked the level refresh since 04:09. It cannot be clicked by us (the permission layer refuses input to your editor). The refresh script gave up at 05:39 (step `water`, 90 minute timeout). The `assets` session has been asked to run a watcher that notices the click and then rebuilds the editor (the fix for the dialog, e02aa67d, and PlaceLandmarks come with that build), continues the refresh from the water step on (`CONTINUE=1 refresh_level.sh fin7 bfin7 gfin7`: villages, walls, forest, rocks, signs, gantries, landmarks), swaps the lane graph last, does a Play check and releases the lock. The manual steps are in `Docs/RUNBOOK_ROADS.md` (a37016aa). The editor lock is held by `assets` (`bash scratch/editor_lock.sh status`).
2. **Push.** 93 commits wait on this laptop. Say "push" and where (office laptop rule: nothing leaves without your word).
3. **Decisions** (each is small, none blocks the night's work):
   - Cab lean: the asset's suspension gives 4.6 deg/g, the game feel 11.1 deg/g (`Docs/DRIVING.md`).
   - Laden braking 0.43 g (load-sensing valve as the specs say) or 0.5 g.
   - ABS, roll stability control and the new yaw ESC are OFF in the game specs (flags exist: `bStabilityControl`, `bYawControl`): on or off?
   - Install the cleaned place names (3,601 names fixed by `clean_name`) into the live Data? The signs and buildings of the level were made with the old names.
   - Disclosure: the fin6 data of the night used five Python builders once (land cover, biome, ground, forest, rocks); they are C++ now and the result is proven identical.
   - Road data: part 4 of the C++ data step removes 354 km of islands, dead lanes and stubs (I111) against your "keep all roads"; the map still uses the Python-chain network; the switch to net_uk_v5 is your step.
   - World-map start towns (re-pick / link GO), tough roads (nothing started: real hairpins at game scale, natural cliffs beside hard roads, the NH7 gap: `Docs/NEXT_STEPS.md` section A; real hairpins have a radius of 10-25 m, 0.5-1.3 m at 1:19, so they must be rebuilt at truck scale, not copied; the proposal with a first slice and the decision it needs is `Research/TOUGH_ROADS_GAME_SCALE.md`).
   - `Tools/roads/validate_network.py` (a diagnostic nothing reads) and `gen_sign_manifest.py` (the signs session's C++ stage replaces it): retire or port. Checked tonight for the first: its four checks are covered in substance by acceptance tests N04-N07 / N21 / N22 (road ends, joints), N10 (grade), N12 / N43 (tight bends), N13 / N14 / N19 (overlap, crossings, squeeze); only the number "m2 of footprint overlap on a 2 m raster" has no twin. Recommendation: retire (copy to scratch/unused_from_repo), add the footprint number to N14 later if wanted.

## 2. Done tonight

**Python out of the data step (rule "always C++").** Each port was compared with the Python output on whole maps, break tests first.
| What | Task | Proof |
|---|---|---|
| land cover, biome, ground, forest, rocks | `BuildLandCover`, `BuildEnv` | 100 % identical on the fin6 map (883,011 trees, 183,755 rocks) |
| rivers, lakes, places, landmarks (+ audit) | `BuildWater`, `BuildPlaces`, `BuildLandmarks`, `LandmarkAudit` | identical; the audit found 5 of 15 temple terraces ON roads of the final network (fin7 fixes them, acceptance test N44) |
| terrain (SRTM -> heights, numpy's random numbers reproduced bit for bit) | `BuildHeightmap` | Kumaon and Uttarakhand byte-identical to the Python files and to the live Data, 6 s |
| inputs of the buildings stage | `BuildBuildingInputs` | four maps byte-identical |
| OpenStreetMap bridges | `BuildOsmBridges` | three maps byte-identical (Ladakh: only the old region name) |
| all other OSM layers (water, land cover, places, points of interest, buildings, admin) | `BuildOsmLayers` | 7 s against 17 minutes; identical for four maps |
| numbered-road skeleton (input of the restore stage) | `BuildRoadNetwork -Numbered` | four maps: every road matched, 0 differences, 0.0000 m |
| the whole chain of a region | `Tools/region/region_build.sh <region>` (C++ only, `OUT_ROOT=<folder>` for a trial run) | Himachal, Ladakh and (08:00) Nepal west from the SRTM tiles and the Geofabrik files to the network in 2-3.7 minutes (Nepal west: base heights, rivers, bridges, controls, roads.json byte-identical; the five OSM layers equal to the live files apart from the generator line; places equal with CR removed); base heights and layers byte-identical to the live data, 73,027 roads / 16,420 junctions like the live Himachal network |
Self tests: `EnvSelfTest` 402 checks, `PbfSelfTest` 60, `RoadBuildSelfTest` 134, the road bench 231 scenarios / 44,086 checks, 0 failed. The data step needs no Python any more; left in Python: `validate_network.py` (a diagnostic, covered by the acceptance tests), `gen_sign_manifest.py` (the signs session's C++ stage replaces it), the three downloaders (network). A code review (xhigh) of the new code found 14 points, 12 fixed. Register rows I118-I126 in `Docs/HTS_WORLDGEN_PLUGIN.md`.

**Project zip** (panel button and `-Task=ZipProject`): 5 break tests, no half-written zip left, accented and en-dash names stored as UTF-8 (the 91 Fab folders), whole project 25,896 files / 31.7 GB in 1 min 31 s, listed again and complete.

**Driving** (session `driving-vehicles`, `Docs/DRIVING.md`): audit table against your list, articulated lorry test bed, wind, roll stability and yaw ESC, air-brake timing, turbo lag, ten surfaces, thin air, steering feel (self-aligning torque), player signals (horn, flash, hazards) for the traffic, spec parity with the game's catalogue. Fixes found by the tests: air compressor pumped with the engine off, factory KrAZ centre of gravity, a held steering key at 80 km/h tipped the laden truck. 134 core tests green, also under the address sanitizer. Live checks (sign test, engine rules, 60 km/h hit tests, hero route) wait for the editor lock.

**Traffic** (session `traffic-research`, `Docs/Research/SMART_DRIVING_AI.md`, `DECISIONS.md`): D44, D45 (the overtake swing-out bug, fixed from the fuzzer repro), D46 (a stopped player truck froze all AI behind it), fog, personalities by vehicle kind, player reaction (horn, headlight flash, hazards), 302 standalone tests. 2 h soak at 100 / 300 / 600 vehicles: 0 stuck over 100 s, contacts 8 / 20 / 103 (open: connector-path collisions at junctions, D47 reverse verdict that never moves). Real number: 0.73 ms per step at 320 vehicles (reference 0.69, budget 1.2). **Found at 08:00: the traffic code lived only in the session's private copy `HtsDevTraffic` (not under git); only its docs were committed. Synced into the main tree and committed (5dddab12): 16 files, core suite run from the main tree 306/306, UBT build of the copy Succeeded; helper `scratch/sync_traffic_to_main.sh` for the next syncs.** The editor part (SetPlayerSignals, absolute graph path, 5 new break tests) waits for the next main-editor rebuild; the pawn side (`scratch/apply_signals_wiring.sh`) can run now that the header is in the main tree; nobody registers the player body (`TrafficWorld::SetPlayer`) yet.

**Level refresh tools** (session `asset-migration`): the refresh as C++ editor tools (`UHtsLevelTools`, 20 automation tests), the toolset registration fix, PlaceLandmarks, editor lock and curl clients, no Python.

**Signs and gantries** (session `blender-signs`): C++ gantry stage, 42 sign tests, no sign near bridge or tunnel ends.

**Rules** added to `Docs/ENGINEERING_RULES.md` (6-9): one editor lock, one shared plugin tree that must keep compiling, placed data goes stale when the roads change, grep a class name before writing it.

## 3. Where things are
- Dev builds and checks: `scratch/hdev_cmd.sh "-Task=..."`, chain scripts `scratch/hm_chain.sh`, `bi_chain.sh`, `ob_chain.sh`, `ol_chain.sh`, `env_regress.sh`; goldens in `scratch/hm_gold_*`, `pbf_gold_*`.
- Retired Python files: copies in `scratch/unused_from_repo`.
- Level refresh state: `scratch/refresh_fin7.out`, `scratch/refresh_level_fin7.log`.
- Memory notes of the night: `truck-sim-night-2026-10-24-status`, `hts-env-data-cpp`.
