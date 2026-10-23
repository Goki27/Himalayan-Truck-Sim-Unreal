# Smart driving AI: what "smart" means here, and what the core already does (2026-10-24)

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

## 3. Lane-keeping and overtaking (2-lane roads only, clear-oncoming rule, indicator) — **partial, one open bug (D45)**
`TryOvertake`/`OvertakeUpdate` exist, gated by sight distance and road width
(`Driver_DoesNotOvertakeOnANarrowRoadOrWithoutSight`, `Driver_RashDriverOvertakesASlowRollerOnAWideClearRoad`,
`Driver_CarefulDriverWaitsMuchLongerBeforeOvertaking`); `Indicator` is a real field. **D45 (open, logged in
DECISIONS.md):** `OvertakeUpdate`'s swing-out line (`DTarget = Passing.D + Dir * (Passing.HalfWidth + HalfWidth() +
0.7)`) is computed from the one vehicle being passed only, with no check against any other nearby same-direction body
— the same class of bug D44 was, in a different function. Repro: seed 20261021, round 39 of
`World_ObstaclesFuzz_...`, a truck swings onto an Auto-rickshaw it never looked at. **First item of this work**, since
it is already root-caused.

## 4. Priority / yielding at junctions and roundabouts, no deadlock — **done tonight (lateral), solid otherwise**
`HtsJunction`'s rank/FCFS/zones/ghosts/signals/stop-signs/keep-clear logic is extensively tested
(`Test_Junction.cpp`'s patience/fairness properties). D44 (fixed tonight) was the one known roundabout contact, and it
was lateral positioning, not priority logic — the junction control itself was never the problem. No open junction
deadlock is currently known; the mandate's explicit callout ("the D44 contact case must be fixed by the rule, not by
deleting a car") is satisfied — the rule now checks the lead's real body before steering there.

## 5. Reaction to the player's truck — **partial**
Player-aware behavior exists in several places: the hairpin yield rule treats the player's truck as "big" like a bus
(`bBigOther = Onc.bIsPlayer || Onc.HalfLen > 3.0`), `Driver_CourtesyMakesRoomWhenThePlayerHonksBehind`, and
`Driver_HonksBeforeABlindBendAndTheBudgetCanSilenceIt`. **Not yet directly tested:** going around a *stopped* player
truck (vs. a stopped AI vehicle, which `Driver_StopsShortOfAWreckInHisWay` /
`Driver_PassesAStandingBodyOnTheOtherHalfOfTheRoad` cover for AI-only scenes), and "no phantom braking from far away"
specifically against the player (braking too early/too hard just because the player is visible, not because gap or
speed actually demands it) has no dedicated test. **Open test to write.**

## 6. Stopping for a blocked road; recovery when stuck — **partial**
`RoadClosure` (built this session, `TrafficWorld`) handles a closed road; `DriverState::Reverse` and
`YieldToSpot`/`YieldWait` handle being boxed in on a narrow road. `Driver_SurvivesNonsenseInTheEnvironment` covers bad
input, not a genuine traffic-jam deadlock. **Open:** no test yet proves "never a permanent stall" under real jam
pressure (e.g. 400 cars at one junction, as the mandate's own break-list asks) — `StoppedTime`/patience fields exist
on `Driver` ("a long stop with nobody to wait for is a deadlock") but nothing currently asserts an upper bound on it
under heavy load. **Candidate second item** after D45, since the mandate explicitly calls out this exact break case.

## 7. Density by road class and time of day — **done**
`VehiclesPerKm` by road class, `NightFactor`, `DayWeight`/`NightWeight` per vehicle type (confirmed:
`Vehicles_PickRespectsWeightsAndNight`). Solid, no open gap identified.

## 8. Performance budget — **tracked, not yet re-measured after tonight's changes**
Reference: 0.69 ms/step at 320 vehicles (High quality), budget 1.2 ms. D44's fix is a handful of arithmetic ops gated
behind cheap checks (`Type->bTwoWheeler` first) — expected to be free, but not yet re-measured. **Do before closing
out tonight's batch of fixes.**

## Order of work tonight, in order
1. **D45** (overtake swing-out vs. a third vehicle) — already root-caused, same fix shape as D44 (check the computed
   lateral target against every nearby same-direction body, not just the one reference body; widen or fall back to
   nose-to-tail, never leave a half-clear position). TDD: a fast deterministic 3-vehicle repro first (truck overtaking
   an obstacle with a third vehicle already in the landing spot), confirmed red, then the fix, confirmed green,
   confirmed the ObstaclesFuzz gate returns under 2.5% across several seeds.
2. **Point 6** (stuck recovery under real jam pressure) — a deliberate break test first (400 vehicles at one
   junction, or the mandate's other break-list items), measuring `StoppedTime`/patience actually bounds the stall.
3. **Point 5** (player-specific reaction tests) — "go around a stopped player truck" and "no phantom braking from far"
   as two small, fast, dedicated tests.
4. Re-measure performance after all of the above against the 0.69 ms/320-vehicle reference.
5. Then the mandate's own break-list proper: teleport into a queue, a parked-truck roadblock, a graph edge removed at
   runtime, corrupt/missing graph (already covered by tonight's earlier `Hts.Traffic.BadGraphNeverCrashes` /
   `DensityScaleExtremes` / `TeleportNoSpawnSpike` / `PauseDuringFill` editor tests), 10 PIE sessions (needs real PIE,
   flagged as out of this session's reach, same as before), density 0/3 (already covered), a failed spawn, two trucks
   meeting at a hairpin (not yet tested — candidate addition alongside point 3's work, since it is also a two-wheeler/
   wide-vehicle-adjacent hairpin scenario close to tonight's D44 fix).
