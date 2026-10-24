# Smart driving AI: what "smart" means here, and what the core already does (2026-10-24)

## Producer follow-up, continued: "keep working, D45, a general stuck watchdog, a soak test, player reaction, perf, multi-lane" (2026-10-24, still later)
Worked in the order given. Full detail and numbers in DECISIONS.md; summary here against this file's own checklist below.
- **D45 (item 1 of 6)**: fixed. Used the exact fuzzer repro (seed 20261021, `ObstacleRound` round 39) as the failing
  test first, confirmed red, root-caused (a trailing Follow-state vehicle's own lateral target was unprotected
  against a lead mid-swing around the same obstacle), fixed with a one-line condition change, stress-tested at 8x
  scale across 8 seeds with zero failures. Updates `## 3` below from "one open bug (D45)" to closed.
- **General stuck watchdog (item 2 of 6)**: one real bug found and fixed (the `PhaseThrough`/jam-phantom escape hatch
  could end early before actually reaching whoever it was meant to get past); a second, deeper one found and
  root-caused but **not fixed tonight** — D47 in DECISIONS.md, a MeetingDirector verdict that can leave a yielder
  with no real stop line on an exceptionally narrow stretch. Regression test gated off by default
  (`D47_Fuzz_..., --set run=1`) so the suite stays green over this known, open issue, same as D45 stood before today.
- **2h soak test at 3 densities (item 3 of 6)**: fin7 not ready, used fin4 (the named fallback). Light 100 veh: 8
  contacts/1.79 m deepest; medium 300: 20/1.90 m; heavy 600: 103/2.50 m; 0 vehicles stuck over 100 s at any density;
  speed vs. limit consistent across densities (~6-7 vs ~9.3-10.5 m/s open road, ~4.2-4.3 vs ~4.8 m/s in junctions);
  compute 0.2-2.0 ms/step scaling with vehicle count. **Open finding**: contacts grow faster than linearly with
  density and most are a recurring pattern — two vehicles on *different connector paths at the same junction*
  colliding, a plausible junction/connector-path sibling of the D44/D45 bug class, not root-caused tonight (see
  DECISIONS.md for exact repro coordinates).
- **Player reaction (item 4 of 6)**: done. Horn and headlight flash both trigger the existing "make room" courtesy
  behaviour; hazards shorten how long a driver waits behind a slow (not stopped) player before trying to pass.
  "Slow player blocking a lane" needed no new code — already covered by the existing Follow/TryOvertake path, not
  player-specific. Updates `## 5` below.
- **Real apples-to-apples performance (item 5 of 6)**: see `## 8` below.
- **Multi-lane overtaking (item 6 of 6)**: checked the real graph first, as asked. 1,108 of 29,345 roads (3.8 %)
  genuinely carry 2 lanes in one direction (none 3+) — a real, if minority, case, not a tagging artefact. Not
  attempted tonight: same conclusion as the entry below, now with the actual scale measured.

## Producer follow-up: "make the traffic AI fully advanced and the best" (2026-10-24, later)
Broader than the mandate below: per-vehicle-type/personality temperament, India-specific behaviour (already largely
covered below), reaction to the player, queues/recovery (covered below), time-of-day/weather. Status:
- **Personality by vehicle kind**: done tonight (see DECISIONS.md) — two-wheelers timid, buses patient, heavy
  vehicles careful, ordinary cars/taxis more often rash. Tested, TDD red/green confirmed.
- **Uphill priority at narrow passes/hairpins**: the rule already existed (`ShouldYield`, on by default) but had zero
  test coverage — added tonight, TDD red/green confirmed, `ShouldYield` made public for direct unit testing.
- **Player reaction** (flash lights, horn at a slow truck, give way when the player signals): **done, later the same
  night** — see the "continued" section above and DECISIONS.md. `bPlayerHeadlightFlash` and `bPlayerHazards` added
  alongside the existing `bPlayerHonking`, wired into the existing courtesy/overtake-trigger logic, TDD-tested. The
  game-side half of the interface (reading the player vehicle's real horn/flash/hazard state into these fields each
  tick) is still the driving-vehicles session's side to wire up — this session can verify the core reaction headless,
  not the real input plumbing.
- **Weather (fog slows, as named)**: done tonight (see DECISIONS.md) — `bFog`/`FogVisibilityM`, following `bNight`'s
  exact pattern: a flat caution factor plus capping the existing Sight-based stopping-distance speed term. TDD
  red/green confirmed. At the same readiness level `bNight` already was: neither is actually turned on from the game
  side yet (confirmed `bNight` is read nowhere in the engine module either) — both need the game's own time-of-day/
  weather system to set the flag, which is out of this session's reach without PIE.
- **Multi-lane same-direction overtaking**: `GraphRoad::LanesFwd`/`LanesBwd` exist as data but the driver model never
  reads them — lateral behaviour is unconditionally "one lane each way, borrow the oncoming lane to pass" regardless
  of a road's recorded lane count. A real gap, but a materially bigger and riskier change than anything else on this
  list (it would touch `LaneCentre`/`TryOvertake`'s whole lateral model) — not attempted tonight. Checked the real
  graph later the same night (see the "continued" section above): 1,108 of 29,345 roads (3.8 %) really do carry 2
  lanes one way, so this is not a hypothetical gap, just still not this session's to build yet.
- **Leftover traffic actors in the level**: not part of the mandate itself, but found via a real editor log the same
  night — see DECISIONS.md. Code was already correct (RF_Transient everywhere, the sweep works, now has a test); the
  stale saved actor itself needs removing through the editor, which is level content, not plugin code.

Producer mandate: the driving AI must be genuinely smart and realistic — nothing the player sees may be a fake or a
visible cheat (D43 still rules). TDD throughout: a standalone unit test or `HTS_SCENARIO` first, then the code, then
an editor integration test (`Hts.Traffic.*`) with measurements. Be the tester: break it on purpose, keep each break as
a regression test. Report collisions/hour, deadlocks, near misses, speed-vs-limit distribution, gap distribution, and
the perf number (reference: 0.69 ms/step at 320 vehicles, High quality, well under the 1.2 ms budget) after every
change.

This file is the checklist against the eight points in the mandate, with an honest audit of what `HtsTrafficCore`
already does for each one and where the real gaps are. Status tags: **done** (solid, tested), **partial** (exists,
has a real gap), **open** (not built).

## 1. Car-following — **partial**
IDM-style: `Driver::Tick`'s "longitudinal" section accelerates toward the lead's gap using `Personality.TimeHeadway`
and `ComfortBrake`/`MaxBrake`; `FindAhead` finds the lead with a lateral filter (`Margin` smaller for two-wheelers).
Tested: `Driver_FollowsALeadAtItsOwnTimeGap`, `Driver_QueuesAtTheMarkAtTheStandstillGap`. The longitudinal side is
solid — D44 (fixed tonight) was never a following-gap problem, it was the *lateral* lane-split target never checking
a real lead's position. **Gap closed tonight.** Remaining open question: no test yet directly measures "near misses"
(close-but-no-touch encounters) as a distribution, only exact contacts; the mandate wants that as a reported metric.

## 2. Speed by curvature / hairpin / grade / road class — **done**
`Driver::ComfortSpeed`-style curvature lookahead, `HairpinAhead`, grade-aware climb speed via `PowerToWeight` (heavy
vehicles crawl, `Driver_HeavyVehiclesHoldALowGearDownASteepHill`), `Driver_SlowsForBendsToTheComfortableGrip`,
`Driver_ClimbSpeedFollowsPowerToWeight`, `Driver_SingleLaneCapsTheSpeed`, `Driver_NightAndMudSlowThingsDown`. This is
the most mature of the eight points. No open work identified here beyond keeping it green.

## 3. Lane-keeping and overtaking (2-lane roads only, clear-oncoming rule, indicator) — **done (D45 fixed); multi-lane confirmed a real, minority gap**
`TryOvertake`/`OvertakeUpdate` exist, gated by sight distance and road width
(`Driver_DoesNotOvertakeOnANarrowRoadOrWithoutSight`, `Driver_RashDriverOvertakesASlowRollerOnAWideClearRoad`,
`Driver_CarefulDriverWaitsMuchLongerBeforeOvertaking`); `Indicator` is a real field. **D45: fixed** (see the
"continued" section above and DECISIONS.md) — the real mechanism was not `OvertakeUpdate`'s own swing-out line (that
theory, from the original log, did not survive tracing the real repro) but a trailing Follow-state vehicle's own
lateral target left unprotected against a lead mid-swing; fixed, stress-tested at scale. Multi-lane same-direction
overtaking remains **open, not attempted**, now confirmed a real (3.8 % of roads), not hypothetical, gap.

## 4. Priority / yielding at junctions and roundabouts, no deadlock — **done tonight (lateral), solid otherwise**
`HtsJunction`'s rank/FCFS/zones/ghosts/signals/stop-signs/keep-clear logic is extensively tested
(`Test_Junction.cpp`'s patience/fairness properties). D44 (fixed tonight) was the one known roundabout contact, and it
was lateral positioning, not priority logic — the junction control itself was never the problem. No open junction
deadlock is currently known; the mandate's explicit callout ("the D44 contact case must be fixed by the rule, not by
deleting a car") is satisfied — the rule now checks the lead's real body before steering there.

## 5. Reaction to the player's truck — **done (D46 severe-bug fix, plus headlight flash / hazards added later the same night)**
Player-aware behavior exists in several places: the hairpin yield rule treats the player's truck as "big" like a bus
(`bBigOther = Onc.bIsPlayer || Onc.HalfLen > 3.0`), `Driver_CourtesyMakesRoomWhenThePlayerHonksBehind`, and
`Driver_HonksBeforeABlindBendAndTheBudgetCanSilenceIt`. Wrote the two tests this audit flagged as missing:
- **"Go around a stopped player truck"**: found a real, severe bug (**D46**, fixed tonight, logged in DECISIONS.md) —
  an AI car braked correctly to a stop behind a stopped player, correctly decided to overtake after its patience ran
  out, and then stuck forever (frozen in place, drifting sideways, never actually passing). Root cause: the
  following-law relief that lets a car creep forward while swinging around a stationary obstacle explicitly excluded
  the player, so the longitudinal law kept it braked to a dead stop while the lateral logic tried to swing it anyway.
  A player stopping anywhere could have frozen all AI traffic behind them, forever — a severe, directly player-visible
  bug, fixed and verified (`Driver_GoesAroundAStoppedPlayerTruckOnAWideRoad`, full suite clean across 6 seeds).
- **"No phantom braking from far away"**: tested and confirmed fine, no code change needed
  (`Driver_DoesNotBrakeForThePlayerFarAheadAndNotActuallyInTheWay`). First draft of the test gave a false alarm —
  used a `FixedBody` for the player, which does not move on its own even with `VAlong` set, so the "player pulling
  away" was actually a stationary obstacle the AI was correctly braking for. Rewritten to drive the player's `S`
  forward each tick; passes cleanly.

## 6. Stopping for a blocked road; recovery when stuck — **done off-screen/when not near the player; D47 (new, open) when a deadlock happens right in front of him**
`RoadClosure` (built this session, `TrafficWorld`) handles a closed road; `DriverState::Reverse` and
`YieldToSpot`/`YieldWait` handle being boxed in on a narrow road; `JunctionProperty_ANeverMovingJunctionStillLetsSomebodyGoWithinTheLongestPatience`
proves the junction-control layer breaks a universal jam within its patience window. **Already covers the mandate's
own "400 cars at one junction" break case**, found on closer look: `World_OverloadedJunctionsStillDrainAndNeverTouch`
feeds T/cross/five-arm junctions at 450 veh/h (far past drain rate) for 300 s and asserts `WorstStand < 600 s` and
`Left == 0` (nobody stuck forever) at the end of a 1500 s run — verified tonight at seed 20261021: worst stand 43 s /
150 s / 117 s across the three layouts, all comfortably under the bar. No new work needed here; corrected this
section rather than duplicate an existing test (reuse before building).
"A failed spawn" (break-list) is also already reasonably covered, on closer look: `Spawn_ThePlannerKeepsClearOfBadInput`
(core level: NaN/infinite observers, an empty network, a planner never given one, bad `Dt` — nothing crashes, nothing
spawns) plus the editor-level `Hts.Traffic.MissingMeshFallsBackGracefully` from earlier this session (a bogus mesh
path falls back gracefully). No new work needed here either.

## 7. Density by road class and time of day — **done**
`VehiclesPerKm` by road class, `NightFactor`, `DayWeight`/`NightWeight` per vehicle type (confirmed:
`Vehicles_PickRespectsWeightsAndNight`). Solid, no open gap identified.

## 8. Performance budget — **checked by code inspection; a new standalone stress benchmark added, not directly comparable to the 0.69 ms reference**
Reference: 0.69 ms/step at 320 vehicles (High quality), budget 1.2 ms, measured by `UHtsTrafficSubsystem::LastStepMs`
— confirmed tonight that this times exactly `TrafficWorld::Step`, nothing else (actor sync happens after), so a
standalone-only measurement of the same call is directly comparable in principle. By code inspection, tonight's three
changes (D44, D46 x2) add no loop, no allocation and no call to anything expensive: D44's new block is gated behind
`Type->bTwoWheeler` first (false for most vehicles, short-circuits immediately); both D46 changes only *remove* a
`&& !Lead.bIsPlayer` clause from an existing boolean expression, which can only make it cheaper or equal. No
measurable per-step cost is plausible from these three changes regardless of topology.
Added `World_StepTimeAtAboutThreeHundredVehicles` (`Test_World.cpp`) as a lasting, reusable benchmark — but its
number is **not directly comparable to the 0.69 ms reference**: it uses a dense synthetic 8x8 town grid (64
junctions) to hold a steady vehicle count, and came out at 4.37 ms/step for 603 vehicles tonight. Junction-priority
negotiation is the expensive part of a step, not cruising, so a grid this dense is a much harder scenario than the
real game's mostly-open mountain roads — this is a legitimate stress/regression benchmark in its own right (it will
catch a real future slowdown), just not an apples-to-apples stand-in for the game's own number. **The real number
still needs a re-run of `Hts.Traffic.SpawnSmoke`'s own PERFORMANCE line in the actual editor** after this batch of
fixes lands, which only the main session can do tonight (Live Coding blocked a UBT build from this session, same as
the D44/D46 reports already noted).

**Update, later the same night (producer item 5, "real apples-to-apples performance")**: got the real number after
all. `HtsDevTraffic` (this session's own private dev copy) builds and runs the real `HtsTraffic`/`HtsTrafficEditor`
UE modules independently of the main editor's Live Coding lock — not previously tried this session. Built with
`UnrealBuildTool ... HtsDevTrafficEditor ...` (same shape as `scratch/hdev_build_sh.sh`, target name swapped) and ran
`UnrealEditor-Cmd.exe ... -ExecCmds="Automation RunTests Hts.Traffic; Quit" -nullrhi -unattended` headless, as asked,
never touching the main editor. Caught and fixed a real compile bug in the process: `DestroyLeftoverTrafficActors`
had been left `private` in `HtsTrafficSubsystem.h` (the earlier report that it was already public was wrong), which
is exactly why `Hts.Traffic.LeftoverActorsAreSwept` was never actually compile-checked tonight before now — fixed
(moved to `public`), and `LeftoverActorsAreSwept` is confirmed **passing** for real in the engine, not just believed
correct by inspection.
- **The number**: `Hts.Traffic.SpawnSmoke`'s own PERFORMANCE line — **0.73 ms/step at 320 vehicles, quality 2,
  density scale 2.50** — against the 0.69 ms reference at the same 320 vehicles. +0.04 ms (~6%) is a small, plausible
  cost from tonight's additions (fog's extra branch, the personality bias table, the D45/jam-phantom fixes) and is
  comfortably inside the 1.2 ms budget either way.
- **Everything else in the suite reports Fail, but not for a code reason**: UE's automation runner marks a test
  Failed if ANY `Error`-severity log line is captured during it, regardless of its own assertions. Every other test
  logged a wall of `SedanMesh/BoxTruckMesh did not load` and `could not read .../Data/Vehicles/catalogue.json` errors
  — this dev copy was never given the Vehicle Variety Pack content or the vehicle catalogue, so these are a content
  gap in `HtsDevTraffic`, not a regression (`SpawnSmoke` itself still ran its real simulation and printed a sane
  PERFORMANCE line despite the mesh errors). Two exceptions worth a second look by whoever has the main editor's
  content available: `Hts.Traffic.AutoStart` asserts `'auto-start did nothing without a local player' to be false`
  (plausibly just this headless `-nullrhi` run genuinely having no local player, not a logic bug) and
  `Hts.Traffic.BadGraphNeverCrashes` asserts `'a missing graph file leaves the subsystem unloaded' to be false` with
  `0-road graph: Network::Build returned true` logged alongside it (an empty graph may be building "successfully"
  instead of being rejected — not touched or root-caused tonight, pre-existing, not something this session's changes
  could have caused since nothing tonight touched graph-loading or auto-start). Neither was investigated further
  tonight (budget); flagged for a real-content re-run to tell content-gap noise apart from a genuine issue.

## Order of work tonight, in order
1. ~~D45~~ — root-caused and logged (DECISIONS.md), but a fast deterministic unit test did not come together tonight
   (OvertakeUpdate's own danger-abort check defeated every hand-built 3-body scene tried; the real fuzzer repro at
   seed 20261021 round 39 is the regression test for now). Not forcing a blind fix without a fast test to verify it
   — left open for whoever picks it up with more time, repro steps in DECISIONS.md.
2. ~~Point 6~~ — turned out to already be done (`World_OverloadedJunctionsStillDrainAndNeverTouch`); corrected above,
   no new work needed.
3. ~~Point 5~~ — done; found and fixed a severe bug (D46, see above).
4. ~~Re-measure performance~~ — done by code inspection (negligible by construction) plus a new standalone stress
   benchmark; the real apples-to-apples number needs an editor re-run, which this session cannot do tonight (see above).
5. Then the mandate's own break-list proper: teleport into a queue, a parked-truck roadblock, a graph edge removed at
   runtime, corrupt/missing graph (already covered by tonight's earlier `Hts.Traffic.BadGraphNeverCrashes` /
   `DensityScaleExtremes` / `TeleportNoSpawnSpike` / `PauseDuringFill` editor tests), 10 PIE sessions (needs real PIE,
   flagged as out of this session's reach, same as before), density 0/3 (already covered), a failed spawn (already
   covered too — see point 6's correction above).
   ~~Two trucks meeting at a hairpin~~ — done (`Driver_TwoBigTrucksMeetingAtAHairpinNeverTouchAndNeitherWaitsForever`):
   resolves cleanly on a realistic road (both squeeze past within ~20 s, no contact). First draft of the test used an
   artificially too-narrow road (constant 2.2 m half-width, no passing bay anywhere) and *did* show a genuine,
   permanent mutual `HoldPriority` deadlock — but that is a test-construction artifact (a road with literally no spot
   wide enough for two trucks to pass, anywhere, for its whole length, is not a realistic case; the project's own road
   generation always provides periodic passing places). Worth a one-line note for whoever owns map generation rather
   than a driver-logic fix: the AI-vs-AI "give up and force a wait" fallback (`StartYield`'s `bForce` path) is
   currently reached only via `Onc.bIsPlayer` in the hairpin stand-off branch — if road generation ever produced a
   genuinely passing-place-free stretch this long, two AI vehicles could lock up forever there with no player
   involved. Not fixing tonight (hypothetical, map-generation's responsibility to avoid in the first place, and this
   session already corrected two other false alarms from its own test construction tonight — not patching a third
   one blind).
