# The toll system (2026-10-27)

Producer order 2026-10-27: "make that toll system work properly: currently our truck is not able to pass; make it fully work, money deducted and everything." This document is the design, the numbers with their sources, the data files, the tests and what is not proven yet. The plaza geometry and the placement stage are in `Docs/TOLL_AND_STATION.md`.

## 1 What a driver sees

1. A plaza within 300 m wakes up: its boom arms appear (one per lane, hinge and heading from the manifest, nothing in the level data).
2. 35 m before the booth a message names the plaza and the fee: "Sal Valley Toll Plaza: toll Rs 315. Stop at the booth to pay." (the fee of **this** vehicle: its class and the return rule are included).
3. The truck stops with its front between 2.5 m before the stop line and the arm and stands **1 second** (speed under 0.35 m/s): the fee is taken from the company balance, the receipt shows ("Toll paid Rs 315, balance Rs 6,255"), the arm lifts in 1.5 s.
4. The truck drives through; when its rear is 1.2 m past the arm and nothing stands under it, the arm drops in 2 s. The arm never comes down on a vehicle.
5. Not enough money: the arm stays down, "Not enough money for the toll (Rs 315, you have Rs 100). The barrier stays down: reverse out of the lane." Nothing is taken. Backing out of the lane ends the attempt; coming back is a new one.
6. ETC lanes (red / green lamp signs): rolling in at 30 km/h or less through the read window (25 m to 8 m before the arm) pays without stopping and the arm is up on arrival; faster is not read, the truck then stops at the arm like in a cash lane.
7. No career (free drive, no account): the plaza lets the truck through and says so; nothing is charged.

**Decision (payment): automatic after one second of standing, no key.** Why: the producer wants it to work, and a key press adds a step that is easy to miss at a booth; standing for a second is what a driver does at a window anyway. A pay-on-key variant would be a second trigger in `HtsToll::Controller` (the "Waiting" phase is where it goes); it is not built.

**Decision (AI traffic): the cheaper correct option, no stop and no charge.** The traffic's bodies have no collision with the arm (kinematic, shells off), so no AI vehicle can get stuck at it. The price: a closed arm is drawn across a lane that an AI car drives through. Making the traffic brain queue at the booth line is the traffic session's work (`lane_paths` in the manifest is the data for it).

## 2 Fees (real structure, numbers with sources)

A plaza fee = the plaza's **car fee** x the **class multiplier**, rounded to the nearest 5 rupees (never below 5). Classes (`HtsToll::Classify`): car / jeep / van (2 axles, not commercial, up to 3.5 t), light commercial / mini bus (2 axles up to 7.5 t), bus or truck of 2 axles, 3 axles, 4 to 6 axles (multi-axle, earth moving, heavy construction), 7 or more axles (oversized). A trailer counts: a tractor with a semi-trailer is 5 axles, a 6x4 truck 3.

| Class | Base rate per km (National Highways Fee Rules 2008, base year 2007-08) | Multiplier of the car fee |
|---|---|---|
| Car, jeep, van | 0.65 | 1.00 |
| Light commercial, mini bus | 1.05 | 1.62 |
| Bus or truck, 2 axles | 2.20 | 3.38 |
| 3 axles | 2.40 [E] | 3.69 |
| 4 to 6 axles | 3.45 | 5.31 |
| 7 or more axles | 4.20 | 6.46 |

Sources: the per-km base rates of the Fee Rules are in the Lok Sabha / Rajya Sabha answers on user fee (the 2-axle 2.20, the multi-axle 3.45 and the oversized 4.20 rows) and in NHAI plaza notifications (web search 2026-10-27: Rajya Sabha PQ 262 of 6 December 2023, rsdebate.nic.in; NHAI notice of the Mathani plaza, tis.nhai.gov.in); the rates are revised every April by the wholesale price index, which scales every class alike, so the **ratios** hold. The 3-axle rate is [E]: it is the ratio of a notified plaza (3-axle 370 against car 100 = 3.7). Checks against notified plazas: a 2-axle truck at car fee 100 pays 340 here against 345 notified; at a plaza with a car fee of 75 the notified truck / bus fee is 245, here 255. A **return** crossing of the same plaza within 24 hours by the same vehicle pays half the single fee (the 24-hour pass of the notifications is 1.5 times the one-way fee). Not built: monthly passes, local-resident passes, the doubled cash fee of a vehicle without a valid tag.

The car fee of each plaza is a **design value** inside the range of notified single-journey car fees of national highway plazas (75 and 100 rupees at two plazas of the region): `Data/Toll/plazas.json` (generic fictional names, English and Hindi). A plaza that is not in the file takes the default of its road class; a plaza with no fee at all is not tolled (a fee is never invented). The multipliers are in `Data/Toll/fees.json`.

## 3 Lanes the truck can pass

The kit's clear lane between two islands is **4.0 m** (it was 3.4 m): pitch 5.9 m, islands 1.9 m; the canopy span, the aprons, the rumble strips and the hump follow, and the boom arm is 4.4 m (`Boom_Arm_L4p4`; the renamed pieces are `Apron_5p9x12`, `RumbleStrip_W4p0`, `SpeedHump_W4p0`). Checks that run on every kit build (`Tools/blender/check_infra_kits.py`, 464 checks): a truck of 12 x 2.6 x 4.0 m centred in every lane of every plaza size from x = -60 to +20 touches no collision box (islands, booths, canopy pillars, boom housings, signal posts); the open arm and the hinges are on the islands. The widest drivable vehicle of the catalogue (`Data/Vehicles/catalogue.json`, mesh including mirrors: 3.02 m) has 0.49 m each side (`Tests/TollCore`, `plaza_real_lanes_clear_the_widest_vehicle_with_margin`). The collision shapes of the imported meshes are the kit's UCX boxes (`Hts.Infra.RealAssets` compares their count with the manifest); there is no other blocker: the arm, the housing, the booth and the pillars are the only solid things in a plaza apart from the islands.

## 4 Code and data

| What | Where |
|---|---|
| Classes, fee table, return rule | `Source/HimalayanTruckSim/Toll/Core/HtsTollFees.*` |
| Plaza geometry (frame, lanes, barriers), reading the manifest and the rates | `Toll/Core/HtsTollPlaza.*` |
| The behaviour of a plaza: lane phases, payment, arm angle, events | `Toll/Core/HtsTollController.*` |
| Engine: the subsystem (data, near plazas, the player truck, messages, events) and the boom arm actor | `Toll/HtsTollSubsystem.*`, `Toll/HtsTollBarrierActor.*` |
| Money: `UHtsEconomySubsystem::PayToll` (ledger kind `toll`, saved at once, never below the balance) | `Jobs/HtsEconomySubsystem.*`, `Jobs/Core/HtsJobsCareer.*` (`TxKind::Toll`), label `tx.toll` |
| Texts (en + hi): `toll.prompt`, `toll.paid`, `toll.denied`, `toll.free`, `tx.toll` | `Data/Ui/strings.json` |
| Data | `Data/Toll/fees.json`, `Data/Toll/plazas.json`, `Data/Regions/uttarakhand/infra_manifest.json` (per plaza `pitch`, `lane_clear`, `island`, `barriers[]` with hinge x, y, z, closed heading, kit position) |
| Tests | `Tests/TollCore` (`run_tests.bat`, plain C++), `Toll/Tests/HtsTollAutomationTests.cpp` (`Hts.Toll.*`, engine) |

The stage no longer writes the boom arms into `infra_instances.json`: they move, so the game spawns them from the manifest (`ImportInfra` must run again to remove the old static arms of the level).

## 5 Hooks for sound (the audio session)

`UHtsTollSubsystem::OnTollEvent` broadcasts (and `HtsWorldCue` plays, see section 7) every `HtsToll::Event` with the barrier hinge as its place: `ArmOpening` (motor up), `ArmClosing` (motor down), `ArmStopped`, `Paid` (receipt beep), `Denied` (buzz), `FreePass`, `Prompt`, `Left`. The audio session answered with `HtsWorldCue(context, cue, location, source)` (`Audio/HtsWorldCues.h`).

## 6 Rules in one table (the state machine of a lane)

| Phase | Enters when | Leaves when |
|---|---|---|
| Idle (arm down) | start; the passage ended | a vehicle that points along the lane's direction has its front within 35 m of the arm and its rear not yet 1.2 m past it -> Waiting (message) |
| Waiting | see above | no such vehicle any more -> Idle; stood 1 s in the window, or (ETC) rolled through the read window at up to 30 km/h -> pay |
| pay | | fee taken: Open; free drive: Open (no charge); balance lower than the fee, or the ledger refuses: Denied |
| Open (arm up) | paid | the payer's rear is 1.2 m past the arm (or it backed out 6 m from where it paid) and nothing stands under the arm -> Idle |
| Denied (arm down) | not enough money | nothing is waiting in the lane any more -> Idle |

A vehicle that points against the lane's direction is never paid for and never lifts the arm; the closed arm is solid, so it cannot pass. A vehicle that reverses in from the exit side meets the closed arm with its rear. Known shortcut (marked in the code's design, `Docs`): a second vehicle that stands physically under the raised arm when the arm should close is let through (the arm never lowers onto a vehicle); the player is one vehicle with its trailer, AI is not modelled.

## 7 Results and what is not proven

### Tests (2026-10-27)

| Level | What | Result |
|---|---|---|
| Plain C++ `Tests/TollCore/run_tests.bat` (also `set HTS_ASAN=1`) | classes and fees (every class, every car fee 5 to 400 in steps of 5, rounding, return rule, hostile numbers), the fee file and its refusals, the frame arithmetic of the plaza, the real manifest (8 plazas, hinge = kit position, 4 m clear, widest catalogue vehicle), the controller (stop, pay, lift, pass, drop in every lane; timing 1.5 s / 2 s; closed arm solid; 60 km/h approach; not enough money, reverse out, pay again; exact fee; refusing ledger; second vehicle; return rule; ETC slow and fast; half in the zone; crawl through the window; reverse in from the exit; wrong direction; arm never on a vehicle; free drive; NaN, infinite, negative, 1e30 step; frame rate independence; lanes independent), the real ledger (reason, kind, save and load, never below the balance despite the 50,000 debt limit), every lane of the 8 real plazas for a 3-axle truck and a multi-axle combination | **34 tests, 1,244 checks, 0 failed; ASAN green** |
| Mutations of the controller (break my own work) | no balance check; the arm may close on a vehicle; a wrong-way vehicle counts as forward; paying without standing; a vehicle outside the booth window pays | each one fails at least one test (M2 and M3 needed a new test each) |
| What the tests found | an ETC payer was judged "backed out" the moment it paid 25 m before the booth and was charged again every frame, the arm never rose: the passage ends when the payer backs out 6 m from WHERE IT PAID (`PaidS`), not from the stop line | fixed, regression test `toll_etc_lane_reads_a_slow_tag...` |
| Engine, private copy HtsDevToll (headless, `claude_temp/scripts/toll_dev_build.sh`, `toll_dev_test.sh`) | `Hts.Toll.Data` (8 plazas, none left out, 3-axle fee 315 at car fee 85), `Hts.Toll.Economy` (the real `UHtsEconomySubsystem`: one payment, balance lower by the fee, ledger entry kind toll with the plaza as reason, a save and a load keep it, a denial moves nothing and writes nothing, `PayToll` refuses above the balance / zero / negative / NaN, the exact balance is paid and leaves 0), `Hts.Toll.Arms` (with the arm mesh imported: one arm per lane at its hinge, closed it lies across the lane, open it stands 3.5 m above the hinge, solid) | **3 of 3 green** |
| Kit (Blender) | `check_infra_kits.py` 464 checks and `check_infra_fbx.py` 610 checks with the 4 m lane; the golden recipes of the Python assembly equal the C++ recipes | green |
| Placement stage (`Tests/InfraCore`) | 52 tests, 210 checks (the barriers array of the manifest is tested; the strips-on-a-curve test) | green |
| UI core | 154 tests, 148,047 checks with `TxKind::Toll` and the new texts | green |

### Not proven yet (stated plainly)

- **In the real game with the shared editor: nothing yet.** The level still holds the OLD static always-closed boom arms of the first import (3.4 m lanes): that is why the truck could not pass. To fix: close the editor, `claude_temp/scripts/infra_fresh_import_main.sh` (new kit, fresh meshes, vertex colour), editor: `HtsLevelTools ImportInfra {"region": "uttarakhand"}` (no arm rows any more), restart once. Then the proof run: `claude_temp/scripts/toll_proof_args.ps1` writes the drive args (a start 22 m before the arm, `toll_balance` makes a test career that is never saved), `infra_play.sh` takes the pictures (approach, stop, barrier up, the receipt with the balance, not enough money with `-Balance 100`). The pictures of the pay sequence need the lock; they are not taken.
- **`SampleOf` on a real `AHtsTruckPawn`** (extents from the spec boxes, trailer axles, speed from the velocity) is the only engine code without a test: it needs a drivable pawn with its assets (the private copy has no vehicle content); it is exercised by the proof run. The arm lift direction is found from the mesh itself and tested (`Hts.Toll.Arms`).
- **Sound:** wired to the audio session's `HtsWorldCue` (commit 56b3300a6): barrier motor up / down / stop per lane, receipt beep, denied buzz, booth ambience on / off per plaza; one voice per barrier (SourceId = plaza index x 16 + lane). Compiles and the tests run with it; nobody has listened to it in the game.
- **The look of the notifications** (position, readability while driving) was not seen; they use the front end's own notification list like the fuel warnings.
- **Not built:** pay-on-key, monthly and local passes, the cash surcharge without a tag, AI traffic queueing at the booth, a job-level toll refund (the economy has no such field), the plazas that the stage cannot place (17 of 25 toll nodes), a hill-road toll without a plaza.

## 8 First Play with the real truck (2026-10-28): what it showed and what was changed

Run in the main editor (the level had the new plazas, the Tahr truck with 12 t, a test career with a balance of Rs 800 or Rs 100 from `toll_balance` in `Data/Generated/ue_drive_args.json`), plaza T448467387 on NH 7, scripts `claude_temp/scripts/toll_proof_args.ps1` + `toll_play.sh`, pictures in `claude_temp/out/toll_station/proof/`, log lines `LogHtsToll` in `Saved/Logs/HimalayanTruckSim.log` (`event 0` prompt, `1` paid, `2` denied, `4` arm opening, `5` closing, `6` arm stopped, `7` vehicle left).

**What works in the engine** (numbers from the log, 3-axle truck, car fee Rs 85 -> Rs 315): the truck stands in the lane (speed 0 for 1 s inside the window) -> prompt (event 0, balance 800) -> paid (event 1, Rs 315, balance 485, the career ledger takes it) -> arm opens (event 4, up after 1.5 s, event 6) -> the truck drives through (lanes 1 and 2 of 4: through the booths and 30 m beyond) -> the arm closes behind it (event 5, 6). With a balance of Rs 100 the plaza answers `event 2` (denied, balance 100, nothing taken) and never opens the arm (no event 4).

**What was broken (the reasons "the truck cannot pass"), found by driving, and the change**

| # | Finding | Cause | Change | Status |
|---|---|---|---|---|
| 1 | The truck drove through a CLOSED arm (balance Rs 100: denied, arm down, truck passes at 8 km/h) | the kit's `Boom_Arm_L4p4` has no simple collision shape (kit table: collision 0) and a physics body does not collide with the triangles of a mesh | `AHtsTollBarrierActor` has a solid `UBoxComponent` on the arm (the mesh bounds, at least 30 x 30 cm, turns with the arm); test `Hts.Toll.ArmSolid` (box blocks physics body / vehicle / pawn, lies across the lane closed, stands up open, is a simple box shape) | **code done, test green in the private copy; needs a main-editor build and a Play to be proven** |
| 2 | The truck stops in front of the apron: a vertical step | the plaza is flat, the road under it climbs 2.2 % (inside the 2.5 % grade limit): the slab stands 0.39 m above the road at the entrance | stage rule `LipM` = 0.12 m: the road under the aprons must stay within 12 cm of the level plaza; test `break_toll_kerb_at_the_aprons` (2.2 % refused, 0.3 % placed); the data is regenerated: **6 plazas, not 8** (T448467387 and T11982614843 have no other place on their roads, T9816764604 moved 30 m) | stage and data done, 54 stage tests green; needs `ImportInfra` + one restart in the main editor |
| 3 | The truck stops after the plaza on a yellow post | the height gate (8.4 m span, posts 4.0 m off its middle) stood on the centre line of the 14 m road, so its posts stood in the middle of both through lanes (lane centres 3.5 m off the centre line) | the gate stands over the carriageway of its own direction (y = RoadHalf / 2 on a road wider than 9 m); test `break_toll_height_gate_posts_stay_out_of_the_through_lanes` | same as 2 |
| 4 | The outer lanes (0 and 3 of a 4-lane plaza whose funnel is 0 m) cannot be reached from the road: their pavement starts 18 m before the booths, 8.85 m from the centre line, the road ends at 7 m; a truck put there tilted to 16 and 33 degrees at the edge of the slab | funnel 0 m (the road is not straight for 40 m): no wedge, the lane is a slab in the grass | not changed | **open**: a plaza with funnel 0 m should not have outer lanes the truck cannot enter; T9816764604 is the only plaza left with funnel 0 m (4 lanes) |

**Not proven**: the arm solid in the engine with the real truck (item 1 is the code of the fix, not yet driven); the on-screen prompt and receipt (`toll.prompt` / `toll.paid` messages did not show in the recorded runs: the direct-drive proof has no front end, the Notify path is covered by the UI core tests only); the sounds; ETC lanes at speed; a truck coming from the road at 20 km/h onto the new plaza; the menu-flow player truck (StartReadyToDrive) at a plaza; the proof pictures of the open arm are from the chase camera behind the truck (the arm stands in front of it).

### 8b The "invisible blocker" (2026-10-28 02:00-02:40): stale actors of every earlier import

After the re-bake import the truck on lane 2 stopped dead at 8 m/s 75 m before the plaza, no event, nothing visible. Traces along the lane (`claude_temp/scripts/toll_trace.sh`, `trace_world`) found four posts of height gates where the data has two: the level held THREE generations of the Infra actors (UAID ...220F03 = 27 Oct 12:21, ...490F03 = 23:53, ...500F03 = 28 Oct 02:00; 77 + 77 + 74 actors). `ImportInfra` (`SpawnInstancedPerCell`) destroys only the actors that are LOADED in the editor, so every import on a partly loaded map left a full copy behind (old gates in the lanes, the old static closed arms, stale stations and lettering, plazas that the stage no longer places). Fix: `claude_temp/scripts/infra_purge_stale.sh` loads each infra cell in turn and deletes the old generations (154 actors removed, saved; the files are gone). **Rule: after every `ImportInfra`, check `grep -rl "UAID_FC4CEA767F7C<gen>_" Content/__ExternalActors__` for older generations, or purge the folders cell by cell before importing; the importer should destroy unloaded actors too (open).**

Proof after the purge, plaza T5489723743 (NH 9, 4 lanes, car fee Rs 105, 3-axle Rs 385), 40 m approach at 5 m/s: lane 2: prompt, **paid Rs 385 (800 -> 415)**, arm up (events 1, 4, 6), the truck drove through, arm closed behind it (5, 6); lane 1 (other direction) the same; lane 2 with Rs 100: prompt, **denied (balance stays 100)**, the closed arm stopped the truck at the arm line (the arm box works in the engine); pictures `claude_temp/out/toll_station/proof/rb_slow*_*.png`. A 150 m approach at 33 km/h with open-loop brakes hit the island-nose crash cushion off the lane centre (yaw 9 degrees after braking): the lane is 4.0 m for a 3.02 m truck, so +-0.5 m of steering is the margin.

## 9 The corridor plaza on Almora-Ranikhet (2026-12-07)

**Deodar Ridge Toll Plaza** (invented name), id T900000, on the NH 109 trunk road at game metres -3420, -4421 (1:1 corridor). Two stop-and-pay lanes ("All"); car Rs 70 (design value), the other classes by section 2.

| What | Where |
| --- | --- |
| Plaza and lanes | `Data/Map/AlmoraRanikhet/toll_manifest.json` (a map with its own data folder takes only its own plazas) |
| Pieces | `Data/Map/AlmoraRanikhet/toll_instances.json`: rows of x y z yaw sx sy sz [pitch], spawned at world start by `UHtsFixtureSubsystem` |
| Name and car fee | `Data/Toll/plazas.json` |
| Traffic | slows to 3 m/s, takes its booth lane, no overtaking (`Hts::LaneZone`); pays nothing, the arm lifts for it |
| Rate board | the six fees are written by `UHtsFixtureSubsystem::WriteRates` into the kit's blank column |

The infra stage plans a flat plaza; this road climbs 0.36 m past it, so `claude_temp/toll/drape.py` lays each piece on the road height and slope (apron top within 3 cm of the road) and flattens the rumble bars to 15 mm (design value, not checked against IRC:99). Re-run it after any re-plan.

Proven in game (muted runs): prompt, Rs 260 taken from Rs 2000, arm up, truck through; with Rs 100 the arm stays down and the HUD says to reverse out; traffic passes both lanes. The test autopilot brakes for a closed arm (without that it drove into it at 6 m/s).

Not proven: a trailer truck, night, the return-fee case in game, reversing out by hand. Open: traffic can stand up to 2 minutes at the side-road junction 80 m east; it does so without the plaza too.
