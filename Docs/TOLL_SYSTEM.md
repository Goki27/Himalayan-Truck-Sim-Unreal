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

`UHtsTollSubsystem::OnTollEvent` broadcasts every `HtsToll::Event` with the barrier hinge as its place: `ArmOpening` (motor up), `ArmClosing` (motor down), `ArmStopped`, `Paid` (receipt beep), `Denied` (buzz), `FreePass`, `Prompt`, `Left`. The audio session was asked for cue names and the API (message of 2026-10-27); until they answer the events only go to the log (`LogHtsToll`).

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

(filled in at the end of the work; see the last section of this file)
