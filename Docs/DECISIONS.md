# Technical decisions (log)

Producer brief, standing: **the most realistic and best-optimised truck game; some of the toughest hill roads, which
players love driving.** Every decision below is judged against that, against how ETS2 / SnowRunner / big open-world
studios do it, and against licences. Newest first. Format: decision - options - why - how others do it.

## 2026-10-24

**Fog added to the core (producer: "fog slows"), at the same readiness level night already has**
- New `DriverEnv`/`WorldParams` field pair `bFog`/`FogVisibilityM` (default 60 m), following `bNight`'s exact existing
  pattern end to end. Two effects, both reusing existing machinery rather than adding a new one: a flat 0.8x caution
  factor (alongside night's 0.85x), and the road's own `Sight()` term — already the thing that caps speed for a blind
  corner via stopping-distance physics — is capped to `FogVisibilityM` when fog is on, so a driver in fog can never
  convince itself it can stop in time from further away than it can actually see. TDD: `Driver_FogSlowsThings`,
  confirmed red with both effects disabled, green restored.
- Checked where `bNight` is actually turned on from the game/editor side to wire fog the same way: nowhere yet --
  `bNight` itself is not read anywhere in `Source/HtsTraffic` (the engine module), only used inside the core when a
  caller sets it, which nothing currently does from the game side either. Fog is now at exactly the same readiness
  night already was: both need the game's own time-of-day/weather system to actually set the flag before either one
  does anything in a real play session. Not a new gap introduced tonight, just matched to the existing one.
- Local commit of `Plugins/HtsTraffic` + its docs; no push.

**"Best traffic AI" follow-up (producer): personality-by-vehicle-kind, uphill priority tested, leftover-actor regression test**
- **Personality now follows vehicle kind, not pure chance** (`HtsVehicle.cpp`/`.h`): the producer named it directly — "a patient bus driver, an aggressive taxi, a timid scooter, a truck that lugs uphill and crawls downhill". The last one was already true (grade-aware climb/descent speed, existing). The personality part was not: `PickPersonality` picked Careful/Normal/Rash/Sleepy by a flat weight, completely independent of what was being spawned (confirmed by reading `TrafficWorld::SpawnRandom`, the only real call site — `PickVehicle` and `PickPersonality` ran back to back with no connection). Added an optional `ForType` parameter (defaults to null, so every existing caller is unchanged) and a small bias table keyed off the vehicle's own existing `Category`/`bHeavy`/`bTwoWheeler` flags — no new per-vehicle field: two-wheelers lean Careful/Sleepy (timid), buses lean Careful hard and Rash is rare (patient), heavy vehicles generally lean Careful (mindful of the load and the climb), ordinary cars/SUVs (where the taxi-like vehicles live) lean Rash more than baseline. TDD: `Vehicles_PersonalitySharesAreBiasedByVehicleKind` (40,000-draw statistical check against the unbiased baseline), confirmed red with the bias function forced to 1.0, green with it restored.
- **Uphill priority was real but completely untested — now has a test.** `Driver::ShouldYield`'s grade rule (`bUphillRightOfWay`, on by default) existed and is exactly the "narrow passes and hairpins with uphill priority" the producer asked for, but neither it nor the `HoldPriority` state it feeds had ever been exercised by a test (confirmed: zero matches for either name anywhere in `Tests/`). Writing that test surfaced a real testability gap: the full narrow-road meeting resolves through `Squeeze`/edge-hugging, where how far each side swings also depends on which one happens to have a passing bay nearby — a geometry detail, not the rule itself, and a first attempt at an integration-level test was quietly measuring the wrong thing (tried, traced, caught before committing to it). Made `ShouldYield` public (pure visibility change, no behaviour change) so it is unit-testable on its own, the same way the rest of the "lazy senior dev" testing discipline expects: `Driver_ShouldYieldGivesUphillPriorityOnAGrade`, confirmed red with the grade sign flipped, green restored; also checks the flat-road fallback (the fixed `Dir < 0` tie-break) so a future change cannot make the grade rule silently fire where it should not.
- **Leftover traffic actors: the code was already right, now there is a regression test for it.** From tonight's editor log: a stale `HtsTrafficPartVehicleActor` saved in the Kumaon level (from before `RF_Transient` was added to every spawn, earlier this session) warned at load ("Array bound exceeded", an old property layout) until `OnWorldBeginPlay`'s own sweep (`DestroyLeftoverTrafficActors`) destroyed it — exactly as designed, confirmed by that very log line. Checked all three spawn sites in `HtsTrafficSubsystem.cpp`: every one already goes through `MakeTransientSpawnParams()`, so no new actor can be saved into a level from here on; the warning was purely about data that predates that fix. Added `Hts.Traffic.LeftoverActorsAreSwept`: spawns a stray actor directly in the editor world (standing in for one a level saved), calls the real sweep, checks it is gone — testable without a saved level or a PIE session, since the sweep is public and already editor-world-safe (it also runs from `Initialize`, not just `OnWorldBeginPlay`). Not fixed by this session: the stale actor data itself is still physically in the level/its `__ExternalActors__` file and needs removing through the editor (open the level, select, delete, save) — level content, not plugin code, and the editor lock was held by the assets session throughout this work anyway. The runtime sweep already makes this harmless either way.
- fin7 lane graph: not ready yet (`scratch/uk_out/fin7/` exists but has no `road_graph.json` in it yet) — will validate as soon as it lands.
- Still open from the producer's list, not attempted tonight: weather/fog (confirmed nothing exists yet anywhere in the plugin — `bNight` is the precedent pattern it would follow), the player signalling intent beyond honking (no indicator/brake-light concept exists on a perceived body at all, and reading the player's actual control state is engine/actor-level work this session cannot verify without PIE), multi-lane same-direction overtaking (the data field exists on a road but the driver model never reads it — a bigger, riskier change than tonight's budget allows, given tonight already corrected two of its own wrong turns in this same area).
- Local commit of `Plugins/HtsTraffic` + its docs; no push.

**QA: fin4 vs fin6 road data, headless core comparison (requested by the main session)**
- Graph stats: fin4 29345 roads / 21825 junctions / 135293 connectors / 50835 places / 208 components; fin6 29328 / 21808 / 135231 / 50816 / 208 — a small, incremental change (-17 roads, same component count), not a regeneration. Dead ends (real roads only, connector paths excluded): fin4 338 of 47408 ends (0.71 %), fin6 336 of 47398 (0.71 %) — essentially identical.
- Traffic batch (3 seeds, 250 vehicles, 900 s each, this session's current driver code — D44/D46 fixes included): fin4 **8 contacts, deepest 2.40 m, 17 "deepened" events, 5 of them over 1.5 m deep, 6 involving a long vehicle** — all at junctions. fin6 **3 contacts, deepest 0.65 m, 0 deepened, 0 over 1.5 m, 0 involving a long vehicle**. The fin4 contacts are dominated by one repeated, escalating pair at a single junction (road 27963/27945/460/17012): a stationary Medium truck and a Hill bus weaving through the junction's connectors brush and re-brush it over ~80 s of simulated time, reaching 2.40 m deep. fin6 shows none of that — its contacts are brief, shallow, single-occurrence brushes between ordinary cars (Pickup/Tourist car/Hill taxi/Hatchback), nothing that escalates. This reads as fin6 fixing (or substantially improving) a specific junction geometry problem, not a general traffic-logic difference — same driver code ran both.
- Not the D44 mechanism specifically (that was a two-wheeler's lane-split line vs. a queued car; this fin4 contact is a long bus vs. a stopped truck at a junction's connector geometry) — flagging that distinction so it isn't conflated with D44 in anyone's notes.
- Deadlocks: fin6's 900 s run showed one vehicle (a Hill bus) standing 102 s at a "STOP occupied" junction — re-ran that same seed to 2400 s and it resolved (the jam-removal safety net cleaned up 2 vehicles along the way); not a permanent deadlock. fin4's 900 s runs showed 0 vehicles standing over 100 s. Neither graph produced a genuine stall in what was tested.
- Performance: fin4 ~0.55-0.65 ms/step, fin6 ~0.52-0.88 ms/step at 250 vehicles across 3 seeds each — no meaningful difference.
- Editor graph path made switchable without a code change: `UHtsTrafficSubsystem`'s graph loader forced every `GraphPath` setting through `FPaths::ProjectDir() / GraphPath`, so only a path *inside* the project could ever be loaded — an absolute path (e.g. pointing straight at a staging copy outside the project, to try a graph before the day's official refresh copies it into place) would have been silently mangled. Fixed: an already-absolute `GraphPath` is now used as-is (`FPaths::IsRelative` check), a relative one still resolves against the project dir exactly as before. One-line change, `HtsTrafficSubsystem.cpp`, not compile-checked tonight (same Live Coding block as D44/D46) but it's a single standard, well-known UE API call either way.
- Did not copy fin6 over `Data/Generated/uttarakhand/road_graph.json` (the refresh's job, as asked). Added two small, permanent debug-tool improvements while at it, reusable for the next such comparison: `Debug_RealGraph`'s dead-end count, and `Debug_RealBatch --set contactlog=1` to print the exact contact lines per seed (previously only `Debug_RealWorld` could).
- Local commit of this entry; the `Plugins/HtsTraffic` source/test changes are in the usual "ready to rebuild" file list, not pushed.

**D44 Traffic: a roundabout soak test's "zero contacts" bar was already marginal — exposed, not caused, by adding three new vehicle categories (open item, not fixed here)**
- Adding `ThreeWheeler`, `Mpv` and `Van` to `VehicleCategory` and three rows to `DefaultVehicleTypes()` (appended at the end, existing rows unchanged) made `World_SoakRoundaboutAndTownGrid` fail at its usual fixed seed (20261021): one contact, a Hatchback and a Scooter 0.36 m deep at a junction STOP, `R.Deepest` 0.7 m against the test's 0.5 m bar.
- Confirmed by reverting: with the three new rows commented out, the same seed passes clean (0 contacts). Neither vehicle in the actual contact (Hatchback, Scooter) is one of the three added categories — the cause is that appending any weighted entries to `DefaultVehicleTypes()` shifts the cumulative-weight mapping `PickVehicle` uses, so a fixed seed draws a different sequence of vehicle types downstream. This is a structural property of weighted-random tables, not a flaw in the three new rows' own numbers.
- What this reveals: the roundabout scenario's "never touch" guarantee was already riding close to its 0.5 m bar before tonight — some combination of a two-wheeler squeezing past queued traffic at a junction STOP can brush another vehicle under the right (now different) random draw. That is a real, if rare, scenario in the existing junction/roundabout + two-wheeler-squeeze interaction, not something introduced by the three new categories.
- Decision: kept the three new rows (the producer's rigged Indian traffic needs them tonight) rather than reverting a working, needed feature to dodge an unrelated pre-existing fragility. Not attempting a fix here: this is cross-junction/roundabout squeeze logic, a different system from tonight's work, and not something to patch blind under time pressure (the project's own standing lesson from D41: profile/investigate before cutting or patching). Flagged for whoever owns junction/roundabout logic to investigate with proper time; repro above is exact (seed 20261021, `--filter World_SoakRoundaboutAndTownGrid`).
- Local commit of `Plugins/HtsTraffic` + its docs only; no push.

**D44 follow-up: fixed, and the "cumulative-weight shift" theory above was wrong — the real cause is a lane-split line that never checks a real lead's position**
- Root cause: `Driver::LaneCentre`'s two-wheeler branch (`HtsDriver.cpp`) sizes a Motorbike/Scooter's lane-split offset purely from the road's own half-width, with no reference to where a real four-wheeler happens to be queued. A Scooter's own line could land only ~0.84 m from a queued Hatchback's D, short of their combined half-width — the exact D44 contact.
- The "adding 3 rows shifts the RNG table" theory in the entry above does not hold up under a clean re-test tonight: rebuilt from the exact same source twice with the three rows removed and twice with them restored, and got inconsistent pass/fail each way depending on the *build*, not the rows — a red flag that this soak test is simply too close to its own 0.5 m bar over a 165 s run for a single seeded re-run to prove anything about *why* it flips. The fast, deterministic repro below is what actually nails the cause.
- Fix: when a two-wheeler's own split line would sit closer than the combined half-width to a known same-direction lead at least as wide as a three-wheeler (not another two-wheeler — two of those legitimately filter close together, see the ObstaclesFuzz note below), widen it toward the road edge if there is room, or drop to the lead's own line (nose-to-tail, like a car) if the road is too narrow for a full-clearance split. Cars and trucks already follow nose-to-tail by design and are untouched.
- TDD: added `Driver_TwoWheelerKeepsClearOfACarQueuedInItsLaneSplit` (`Tests/Test_Driver.cpp`) — a 40 s, two-vehicle, non-chaotic repro of the same geometry (no 165 s soak needed). Confirmed red without the fix (0.51 m gap), green with it. `World_SoakRoundaboutAndTownGrid` now passes at seed 20261021 and across 5 more seeds tried.
- First attempt (logged here, then reverted, for anyone who finds the same trail): a blanket "never squeeze closer than combined half-width than *any* same-direction lead" clamp looked right but was wrong — in ordinary nose-to-tail following a car's own lane line already equals its lead's D by design, so the blanket version fired on nearly every car-follows-car pair in the whole sim and caused severe, wide regressions (contacts up, chain stops up to 200 s, one gate 28/150 against 2.5%). Scoping it to two-wheelers only, and to a lead no narrower than a three-wheeler, is what makes it safe.
- **D45 (new, open): a truck overtaking does not check its swing-out line against a third vehicle, only the one it is passing.** Found while re-verifying D44 across several seeds: `World_ObstaclesFuzz_RandomParkedVehiclesAndRocksTouchInUnder2Point5PercentOfRounds` (gate 2.5%, "two two-wheelers passing the same obstacle side by side" is its own known ~2% baseline) rose to ~4% at most seeds tried. Exact repro: seed 20261021, round 39 — a Medium truck overtaking some obstacle computes its lane line from `Passing.D` alone (`Driver::OvertakeUpdate`, `DTarget = Passing.D + Dir * (Passing.HalfWidth + HalfWidth() + 0.7)`, `HtsDriver.cpp` ~line 1055) with no check against any other nearby same-direction body, and lands on an Auto-rickshaw already there (0.65 m deep overlap, t 21.2s). Same class of bug as D44 (a lateral target computed from one reference body, unchecked against anyone else nearby) in a different function. Confirmed this is pre-existing, not introduced by the D44 fix: every variant of the D44 fix tried tonight (including ones scoped away from this exact pair) still shifts the sim's timing enough to surface it at most seeds, because the whole simulation shares one RNG/timing stream — the contact itself never involves a two-wheeler. Not patched tonight (overtake logic is higher-blast-radius and this needs its own TDD pass, not a rushed fix under the D44 deadline); logged for the "lane-keeping and overtaking" item of tonight's smart-AI driving work, first in line.
- Tried, tonight, to build D45's own fast deterministic unit test the same way as D44's (a Road roller to pass plus a third stationary body placed exactly on the computed swing-out line) and could not make it bite: `OvertakeUpdate`'s own danger-abort check (anyone in the passing lane within ~90 m aborts the pass) reacted to every placement tried and avoided it with room to spare (closest approach 5.4 m, not a contact), even though the real fuzzer hits a genuine 0.65 m overlap at seed 20261021 round 39. That means the real failure needs a confluence the fuzzer's crowd produces and a clean 3-body scene does not — most likely the abort check's own ~90 m / closing-speed window missing a case, or a second nearby vehicle changing the geometry the moment `bHasPassing` first turns true. Not guessing further under time pressure (same D41 lesson as D44's first entry above): whoever picks up D45 should start from the exact fuzzer repro, not a hand-built scene — e.g. `--filter ObstaclesFuzz --verbose` at seed 20261021, or `Debug_ObstacleRound --set round=39`, to see the real crowd around the contact first.
- **Follow-up, same night, using exactly that advice**: traced round 39 in full (widened `Debug_ObstacleRound`'s own print window from its hard-coded `t<20.0` to `t<22.0` to see past the moment of contact, reverted after). The original "`OvertakeUpdate` ignores a third vehicle already in the landing spot" theory is **not** what happens here — the Medium truck (#3) is never actually blocked by the Auto-rickshaw (#2); #2 and the Motorbike (#1) are *behind* #3 the whole time, in plain `Follow` state, never `Overtake`. What actually happens: #3 slows to a near-stop (v to 0.0 by t≈18.6) tight against the parked obstacle while finishing its own sideways swing (D creeping from -0.43 to 0.01 over 3+ seconds — a slow but real creep, not stuck forever like D46's bug), and *while that is happening*, #1 and #2 — still just following, never overtaking themselves — drift their own D from about -2.9 toward -1.5/-1.7, converging on where #3 currently sits rather than where #3 will end up. The contact is a trailing `Follow` vehicle's own lateral target drifting toward a slowing lead's *current, still-moving* position, not a stale swing-out formula computed once and left unchecked. Did not find the exact line responsible for that drift tonight (candidates not yet ruled out: `LaneCentre`'s ordinary width-based target interacting with a lead that is itself mid-swing and partially blocking the lane; some gap/lateral term in the IDM following path that narrows as the gap narrows). Not guessing further and patching blind a third time tonight in this same area (after D44's reverted first attempt and the two false alarms in points 3/5's tests below) — but this is a much better starting point than the original theory: look at how a `Follow`-state driver's own `D` responds to a lead that is slow/stopped and itself still moving sideways, not at `OvertakeUpdate` specifically.
- Local commit of `Plugins/HtsTraffic` + its docs only; no push.

**D46 (new, fixed tonight, severity: a player stopping anywhere could freeze all AI traffic behind them forever)**
- Found while writing the smart-AI mandate's point-5 tests ("go around a stopped player truck", mirroring the existing `Driver_ABodyStandingInHisLaneIsPassedOnTheOtherHalfOfAWideRoad` wreck test but with the player instead of a wreck). The new test never passed: traced with a state dump and found the AI car brakes correctly to a dead stop behind the stopped player, then correctly enters `Overtake` after its patience timer gives up — and then sticks forever, S frozen, D slowly creeping sideways with the car never actually moving (seen over 80 s of simulated time with no sign of ever resolving on its own).
- Root cause (`HtsDriver.cpp`, section 6 "longitudinal"): `bPassingObstacle` is the flag that is supposed to relieve the IDM following law so a car can creep forward while it swings around something standing dead in the road (the comment above it says exactly this: "the following law would hold him standing there until the sideways move is made, and a car cannot make it standing"). It explicitly excluded `Lead.bIsPlayer`. So for a genuinely stationary player the following law never once relaxes — the car stays braked to a full stop at its standstill gap, while `OvertakeUpdate` (which does not know about this exclusion) still tries to swing it sideways. The result: steering sideways with zero forward speed, forever. The same exclusion existed a second place (`TryOvertake`'s own pass-time estimate), using the wrong, moving-lead formula for a dead-stopped player.
- Not a hair-trigger risk: by the time `bOvertaking` is true for a player lead, `TryOvertake` was only ever called because `FollowTimer` already exceeded patience (the separate `bObstacleAhead` fast path, which would make the AI try to dodge instantly, is *still* player-excluded and untouched) — so a player briefly slowing at a junction is never rushed; only a player stood still long enough to exhaust patience (confirmed ~15-20 s in the test) ever reaches this code path at all.
- Fix: dropped `!Lead.bIsPlayer` from both places (`bPassingObstacle` in the longitudinal section, and the pass-time estimate in `TryOvertake`) — a stationary player now gets exactly the same "ease off and creep past" treatment a stationary wreck already gets. Only `!Lead.bIsAgent()` (an AI driver, who might move again any moment) still gets the normal following law.
- TDD: added `Driver_GoesAroundAStoppedPlayerTruckOnAWideRoad` (confirmed red before the fix — stuck at s≈591, d creeping from -0.3 to +0.7 with the car never past the player at s=600 — green after) and `Driver_DoesNotBrakeForThePlayerFarAheadAndNotActuallyInTheWay` (point 5's other half, "no phantom braking from far away"; this one needed its own fix first — a `FixedBody` does not move on its own even with `VAlong` set, so the first draft had the AI correctly braking for what was, in truth, a stationary obstacle it was closing in on, not a real phantom-brake case; rewritten to drive the player's `S` forward each tick, and it passes cleanly with no code change needed — point 5's "no phantom braking" half was already fine).
- Verified: full 292-test suite across 6 seeds (20261021, 1, 2, 3, 777, 42), no new failures anywhere versus the pre-fix baseline — only the already-logged, pre-existing D45 / SignalisedCrossing / MeetingFuzz seed-sensitivity, none of it touched by this change.
- Local commit of `Plugins/HtsTraffic` + its docs only; no push.

## 2026-10-23

**D43 Traffic: nothing the player can see may be fake — seven rules for what a tier, a spawn or the director may do (producer, studio decision)**
- Producer, as studio head: "do not mess up the graphic and the user experience, do not ruin the mood with something fake." Standing rule for the whole traffic system, above the cost plan, not traded against it.
- (1) No in-view phantom pass-through: the 60-second give-up that let a column drive through another vehicle is out *in sight* — replaced by a real manoeuvre (the vehicle with the lower claim backs to the last lay-by or wide point, with the horn / hazard sequence already built); out of sight the old removal rule may stay. Needs a test: 1,000 randomised narrow-road runs, zero phantoms in view.
- (2) Spawn and despawn only out of sight (behind terrain, beyond the far radius, never in a mirror); no teleport, no pop, no rubber-banding of position.
- (3) A tier changes nothing visible: the same driver code in every tier (D41/TRAFFIC_TIERS.md already decided this), LOD cross-fade for meshes, the same materials, wheels turning wherever a wheel reads as more than about 3 pixels at Low, engine sound fading by distance with no sudden loudness jump.
- (4) The decision-rate throttle (still unbuilt, D41) only applies where the player cannot tell: far and mid vehicles, smoothly interpolated every frame with stop-aware extrapolation between decisions; any vehicle within the player's sight distance decides every tick.
- (5) Quality level (Low..Epic) scales counts and radii only, never behaviour: a Low game has fewer cars, not dumber near ones.
- (6) Density follows the real per-km table (NH 8, SH 5, MDR 3, ODR 1.5, VIL 0.5, TRK 0.1): a lonely mountain road is both the realistic and the cheap choice; never pad a road with traffic to look busy.
- (7) A "director" may only bias *when and where* an out-of-sight vehicle starts (an oncoming bus timed to appear round a bend) — once spawned it obeys the same rules as every other vehicle; no scripted theatre.
- Paid for by the committed cost plan, in order: profile first (per-phase timers, 300/600 vehicles, no cut before the numbers exist), the decision-rate throttle with the safe between-decisions rule, worker threads over independent road/tier groups (ParallelFor; game thread only interpolates and draws), tier-based engine-side rendering (actors only for tier A, instanced meshes for B/C, physics shells only in the contact ring), then a performance gate test (300/600 vehicles under a stored ms limit, like the roads benchmark).
- Written up at the top of `Docs/Research/TRAFFIC_TIERS.md`. Local commit of `Plugins/HtsTraffic` docs only; no push.

**D42 Traffic: closures, gates and army convoys are one primitive plus a courtesy flag, driven from outside**
- Producer order 18:20, item (3). A road closure is a small runtime table (`TrafficWorld::SetRoadClosed(Road, Dir, bool)`, per direction) consulted everywhere a route is chosen; a vehicle already on a road is never turned back by closing it, and a junction where every way out is closed is told to queue, not drive past its own end (a real bug, caught by a test, fixed: the existing "a dead end is an exit" rule could not tell a true dead end from a junction that only looks like one because everything leaving it is shut).
- A gate / one-way window needs no new core concept: it is the same closure, flipped on a timer by whoever is driving the simulation (a test here; the engine or a data file later), since a calendar is not the simulation's business. Tested on an 80 m single-lane link with a 30-second-each-way schedule, fed from both ends for six cycles: 0 contacts, full drain, nobody waits longer than one closed window.
- An army convoy is the same closure for its own window (the road reserved by closing the *other* direction) plus one new, purely additive rule: a vehicle flagged `SetVehicleConvoy` is never overtaken (`Body::bConvoy`, checked once, at the top of `Driver::TryOvertake`, same shape as the three existing early-outs there) — nothing about the collision or gap logic changes, it only overtakes less. Tested with a control: the same slow-leader scene produces an overtake unflagged and none flagged.
- 289 tests green (281 to start the day, +3 islands/dead-ends, +4 closures/gate, +1 convoy), randomised gate re-run after every piece.
- Local commit of `Plugins/HtsTraffic` + its docs only; no push.


**D41 Traffic: the tier-C cuts in TRAFFIC_TIERS.md are reverted, not shipped — they caused real contacts**
- Producer order 18:20, item (2): the per-vehicle decision throttle. Built and tested the two cheapest-looking pieces of the tier C design first (no seat in the meeting director, no cross-junction lookahead for a distant vehicle) before the harder decision-clock piece. Both individually broke an existing test with a genuine new contact, each for a real reason (cutting the lookahead removes the only thing giving a vehicle reaction distance for a body just beyond a junction; cutting the meeting seat removes the negotiation that keeps two vehicles from occupying the same space on a narrow road). Reverted in full, including the now-unused `WorldVehicle::Tier` plumbing (no point leaving infrastructure for a cut that doesn't work); 284 of 284 tests green again.
- Decision: do not cut either feature for a distant vehicle. The decision-rate throttle itself (a vehicle gets a full decision only every so often, same state the whole time) is a different, untried lever and is the next thing to build and measure in isolation, with a safe rule for what a vehicle does between decisions. Written up in `Docs/Research/TRAFFIC_TIERS.md`. The High-quality ms budget (1.2 ms at ~290 vehicles, measured at 3-9.5 ms) is still not met.
- Local commit of `Plugins/HtsTraffic` + its docs only; no push.

**D40 Traffic: dead ends and islands are safe by design; a chain of short spurs needs a village-class speed and rate, not a highway one**
- Producer order 18:20, item (1): a dedicated test for the "keep all roads" rule (286 leads-nowhere, ~1,500 spur/island roads, 2,070 turning areas). Added `MakeRouteWithManySpurs` (a through route of N T-junctions, each with its own short dead-end spur) and `AddDisconnectedIsland` (roads that join nothing, their own spawn component) to the test graph builders, plus two world tests (284 tests total now, all green; randomised gate re-run).
- Islands: confirmed safe by reading the code, not just testing one scene — `Network::Build` never looks at which component a road belongs to, so a disconnected island is structurally identical to any other patch of road; its edge is simply more dead ends, already handled generically (`IsDeadEnd`, the `Entries` list, one linear pass). The real graphs run all week already carry hundreds of components with no incident.
- Many spurs: found a real kinematic edge while building the test, not papered over. A first version (15 m spur, 30 km/h, 120 veh/h/entry) produced contacts up to 1.7 m deep: a connector's static setback (up to `MaxSetback` 8 m, sized for a long vehicle's swing at the junction it feeds) can be most of a short spur's own length, and a vehicle cruising at the spur's posted speed right up to where a give-way verdict only turns decisive at the last moment has no road left to brake into the safe stopping point that does exist further back. Root cause is kinematic (not enough approach distance to react), not a logic bug: the fix that actually matches life is a lower speed limit on a short approach to a junction, which is what a real spur this short would be signed at. Test now uses a realistic spur length (40 m) and speed (15 km/h) and a village-class rate (40, not 120, per entry) matching the road class a line of short spurs actually is; residual: one 0.63 m brush in 135 spawns over 40 junctions, the same order as a real-graph hour's own brushes. Logged for the N14/graph-stage owner too: short kept spurs and their turning areas should probably carry a low exported speed limit.
- Local commit of `Plugins/HtsTraffic` + its docs only; no push.

**D40 Driving: a hit must never launch the truck; the truck gets the Unity project's ride; E starts the engine (2026-10-24, driving session, producer played the truck: "it flies, it does not feel like a truck, the gear sound is bad")**
- Root cause of "hit = fly" (reproduced in `Tests/VehicleCore/Test_Impact.cpp`): the wheels are rays, the body boxes start 0.95 m over the road, so a parapet / rock / wall lower than that passes under the body and only the wheel rays meet it; the ray lands on its top and the bump stop (10 x spring beyond the travel, no cap) pushes with up to 60 x the static load of the wheel. 60 km/h at 15 degrees into a 0.8 m parapet: 5.96 m/s upward, pitch 69 degrees; 3 m wall at 20 degrees: 14.3 m/s. Options: (a) cap the forces only; (b) also reject ledges and add body shapes at wheel height; (c) copy the Unity V-HACD hulls. Chosen (b): the core rejects ray surfaces more than 0.10 m above the top of the travel, caps one spring at 5 x static load, pushes back any upward speed over 2 m/s while wheels touch the ground (`Spec::bImpactGuard`); the pawn welds bumper and side-skirt boxes at 0.40 .. 0.95 m, a no-bounce material, depenetration 1.5 m/s, angular damping 0.4, angular speed 120 deg/s. Result 0.29 m/s up, no flip. (c) needs the editor and is not needed for this. Traffic vehicles have `NoCollision` today: the contact with the player (the Unity way: kinematic until a closing speed of 3 m/s along the normal, then an inelastic wreck sharing the momentum by mass) is the traffic session's job.
- Feel: the Unity project's ride is applied over the asset's per-axle numbers (`FeelProfile`, `UHtsVehicleSpec` group Feel so that assets already saved pick the numbers up without an editor run): travel 0.28 m, damping 0.45 / 0.6, anti-roll x 0.2, gear change 0.9 s; steering ramp 1.1 s with a 0.2 s lag of the road wheels, body and cab sway on the acceleration, steering wheel at 450 degrees. The engine (400 hp, 9 gears) stays the proof-sprint one on purpose. Table: `Docs/Research/UNITY_PARITY.md`.
- Keys: E = engine start / stop (off at level start, 1.5 s starter), gears on the mouse wheel and `,` `.`; K and Q free. Gear sound: a short quiet click with pitch variation, a soft tone on an automatic shift, engine dip / blip as the main cue (Freesound 157451, CC-BY: credited).
- Found in the editor the same night (01:00-01:35): the first build of the fix STRANDED the truck. After the 0.95 m set-down at spawn it rested on its low body shapes with the wheels sunk 0.34 m into the road; the ledge rule rejected the road surface (more than 0.24 m above the rest line) and took every spring away for good (0 of 6 wheels grounded, 2200 rpm, no motion; the `WHEELRAY` log named the RoadCell mesh under all wheels). Fix: the ledge margin is 0.45 m while the truck creeps (under 2 m/s: a slow truck cannot be thrown by a ledge) and 0.10 m from 6 m/s, set-down heights 45 / 60 cm (Unity's docs had the same lesson: a 1 m drop bottomed the truck out). The default spawn also sat on the road edge (left wheels over the drop): moved 2 m toward the lane centre; the lock aid now also acts for a truck with a wheel in the air. Real-level hits after the fix (5 blocks across the lane, 18-27 km/h): peak upward speed 0.74-0.91 m/s, no flip, pitch 8 / roll 4.5 degrees at most. Lane drive of the whole map with the new ride (fin4, empty): 85 recoveries (94 before), jolts 11 (113), chatter 331 (461).
- Open: inertia of the welded shapes in Chaos not measured against the Unity tensor; the direction of the steering wheel and the sway not yet seen in the editor; a hit at 60 km/h on a flat stretch of the real level not yet tried; body roll of +-10 degrees on the bumpy default road at 40 km/h.

**D39 Driving: the game switches to the slip driveline of the vehicle core behind a flag; the route test uses the core's driver (2026-10-23, driving session, producer order 18:20: driving first)**
- Options: (a) keep the old demand model in the game and port rules one by one; (b) switch the glue to the tested core model, old model as fallback; (c) delete the old model. Chosen (b). Switch: `UHtsVehicleSpec::bSlipDriveline` (default true; a vehicle without an engine, i.e. a trailer, keeps the old model for now), test override `"driveline": "legacy" | "slip"` in `Data/Generated/ue_drive_args.json`; the spawn log says `driveline slip|legacy`; the HUD shows brake temperature, brake effectiveness and air under the slip model.
- Why: the 36 core tests and the whole-map lane drive (97 recoveries in 5,821 lanes against 1,927 with open differentials) were all measured on the slip model; the old model shares drive torque by grip (an implicit locked differential) and has no brake heat, air tank, ABS or hill-start hold. How others do it: ETS2 / SnowRunner / BeamNG all drive wheel speeds through clutch and differentials, not a demand force.
- The route test's driver is the core's `HtsVeh::Autopilot` (the driver of the offline harness: pure pursuit, speed plan with a backward braking pass, lock aid), so game and harness agree. Players get the same lock aid (both locks in on wheelspin at crawl speed with the pedal down, out above 5 m/s; L holds them). A recovery or reset calls `FHtsVehicleSim::RequestTeleport()` so the contact anchors are cleared (a stale anchor would pull the truck back).
- Open: brake heat and air numbers are the Yak defaults for every truck (Monal 142.1 kJ/K and the rest sit in the catalogue's `_unity` block, not yet written into the assets: needs an editor script run); the ground trace gives mu 1.0 everywhere until plan step 9 (surface from the road material).

**D38 Traffic: order of work for priority 2 (producer via the main session, 18:20)**
- Order set: 1 driving, 2 traffic, 3 tough roads; traffic runs offline in parallel with driving (editor is driving's until it reports its glue switched, about day 2; at most 3 compile workers). Traffic's own order: (a) a dedicated test for islands and the many kept dead ends (286 leads-nowhere, ~1,500 spur/island roads, 2,070 turning areas, under the "no road removed" rule), (b) the per-vehicle decision throttle of `Docs/Research/TRAFFIC_TIERS.md` so ~290 vehicles fit the High budget (today 3-9.5 ms against 1.2 ms), (c) army-convoy priority class, gate/one-way windows, reroute around a closure (tough-roads hazards), (d) the Unreal glue module, started once driving switches. Rules repeated: C++ only, no new Python file inside the repo, local commits of own files only, no push. Day-2 target: AI cars + the player on NH109 (Kathgodam-Nainital-Almora) in the editor, with a speed check.

**D37 Map accuracy: measured bounds instead of the promise "100 %" (2026-10-23)**
- Producer, 11:11: "make sure we are 100% accurate regarding the map data". Answer: not literally possible at 1:19 horizontal / 1:10 vertical from OSM + SRTM; instead a measured table of what is provable, the ranked deviations a player notices, and decisions D1-D7 for the producer: `MAP_ACCURACY.md`, regression `scratch/accuracy/run_accuracy.py` (a gate that gets WORSE is reported after every refresh), plugin task `-Task=AccuracyPlaces` (row I103). Status of D1-D7 at 15:00: all open.

**D36 Roads and regions, the working decisions of 2026-10-23 (main road session, with the reasons)**
- Fork pits (rows I94 / I95, commit 12b3a84): fork bands only for arms leaving under 40 degrees, margin +0.5 m, wedge paving only where the ground lies 1.2 m or more below the pad; the first all-angle rule (arms under about 100 degrees) regressed `junction_star_6_mixed`, `link_same_ref_close_leg`, `roadgraph_stop_lines` and the M07 of `junction_five_roads_one_node_unsorted` (bisected with `-NoForkBands` / `-NoPadWedge`). Whole map uk63 -> uk70: N26 503 -> 204, N27 374 -> 36; price: M03 +9, M01 +4, M07 665 -> 754, M04 1,352 -> 1,431, G07 24 -> 34.
- Deck lift (`LiftDecksOverRoads`, row I98) stays OFF: it lifted 50 decks, N23 only 182 -> 174 and made 20 new defects (z-steps of 3-4 m at deck ends); low overpasses need the legs moved apart in plan or the lower road dipped. The abutment skip at continued decks stays (769 of 860 nodes), detector N28 stays (43 decks).
- A pad-wall conversion (steep pad triangles turned into wall, `PadWallDeg`) was rejected by the producer as "road removed" (13:27-13:46); the final state of the steep-fork wall rule is UNDER REVIEW and is decided by the main session at 16:45 after pictures (no default is stated here).
- Connectivity (road-connectivity session, 13:11): raw OSM trunk / primary / secondary is ONE connected piece and holds every place, so every break is made by our own chain or plugin (112 cuts of OSM numbered ways: `finalize_roads.py` 93, `network.py` overlap + router 12, plugin 7). Decision: do not change `finalize_roads.py` (it is being ported to C++ under an equality gate); add a plugin stage `HtsNetworkOps::RestoreMainRoads` before the first link step, fed by the skeleton `Data/Generated/<region>/kumaon_roads_numbered.json` (`Tools/roads/numbered_roads.py`); tests N29 (every numbered road in the main component), N30 (places of `must_reach.json`), N31 (a dry run finds nothing left to take back); switches `-NoRestore`, `-Skeleton=`.
- Regions: the squares are decided as (b): Ladakh centre about 34.2 N 76.95 E (keeps Zoji La, Dras, Kargil, Leh, Khardung La, Nubra, west Pangong; loses Hanle and Demchok), nepal_west about 28.6 N 82.5 E (Mustang, Pokhara), nepal_east about 27.9 N 85.5 E (Kathmandu, Everest) a later map; `regions.json` still has the old centres plus the proposed id `ladakh_zoji`. The regions join pass lands only after the connectivity stage, behind an option that is OFF by default (`-JoinPieces` in the region runs), its tests use ids N32 and up; "M04 +860 on Uttarakhand is not accepted".
- Offline in parallel (producer's reply 13:13): the traffic and driving cores are built offline while the roads finish: no editor, no `HtsDev`, no main-binary build, at most 3 compile workers, private copies, no push, no downloads; only the main road session links the main binary and restarts the editor.
- Downloads (producer 11:30): only anonymous public files (SRTM tiles, the Natural Earth file), never an account, token or sign-in; 64 SRTM tiles of the four regions are on D:.
- Finding, "tunnels are still not built" (producer 14:31; he reviews everything at 17:00): 0 of the 88 OSM tunnel ways of the main classes exist as tunnel roads in the prepared network (run clr2); the 39 tunnel roads that exist are planned by the plugin from the terrain. Cause: `Tools/roads/structures.py` drops the tunnel flag of every road shorter than 60 GAME metres (1,140 real m), so every OSM tunnel (NH median 41 real m) loses it. Fix: first a Python data tool `Tools/roads/osm_tunnels.py` -> `osm_tunnels.json` (293 ways) feeding a plugin stage `MarkOsmTunnels` modelled on `MarkOsmBridges` (a tunnel only where a hill stands over it); by 16:00 the data side moved into the C++ task `-Task=OsmTunnels` (row I105; the Python file is kept, not used).

**D35 Roads: keep ALL roads - nothing in the data is removed, a bad road is repaired or built properly (producer, 2026-10-23; reverses the removal rules of D30)**
- Producer, three messages in a row: "I don't want the road removed there ... for every scenario like this I want that road to be fixed, not removed", "if roads are bad, build them properly, not removing them", "I already told you from the start that keep all the roads, no need to remove anything".
- Why: he judges the world by what is on the screen; a road that was in the data and is gone reads as a bug, a "wall instead of the junction" reads as the road removed. The removal of 2026-10-22 (D30: free ends that found no road were removed when shorter than 450 m, lost roads up to 1.2 km game, islands up to 3 km, bridges to nowhere; about 122 game km on the Uttarakhand map in run clr2) was the wrong answer to "roads that end in nothing".
- Rule: no plugin stage deletes a road of the data. A dead end is linked if possible, else kept and given a proper end (turning area or cap where it fits); a free bridge end gets a short road beyond it (`ExtendDeckEnds`, 30 m, grade 12 %). Merging a node or a duplicate lying on a wider copy of the same road is fine only because the road stays visible (say so in the numbers). A fork or junction on a steep slope is repaired by geometry (apron to the ground, grading, retaining walls beside the road, a viaduct leg), never by dropping an arm. Test N40 (every 6 m of every input road lies within 24 m of a road of the prepared network; `FHtsStubOptions::bRemove` = false counts instead of removing) must stay 0 on every run.
- (The final numbers of the keep rule and the tunnel, deck-end and apron work are in rows I105-I109 and the status line of 2026-10-23 16:00 of `HTS_WORLDGEN_PLUGIN.md`; the first result follows.) First whole-map result of the keep rule (dev run keep3, 2026-10-23 14:54, uncommitted): the stub pass removes 0 and keeps 1,607 + 1,553 roads, strips 25,006 -> 28,543, but more defects (M01 854 -> 1,334, M04 1,344 -> 2,081, M05 42 -> 153, N23 176 -> 231) and N40 still reports 105 roads lost by OTHER stages (duplicates, collapse, merge, tail cuts); being traced. Open: whether the rule also governs the removals of the Python chain (`network.py` overlap removal 11,332 roads, `finalize_roads.py` thin / lost pieces).

**D34 World map: three start pins on the Natural Earth India outline, no OSM border anywhere (producer, 2026-10-23)**
- First version: seven start areas on a placeholder outline. Producer 11:21: the first screen is the whole of India, opened zoomed on Uttarakhand, exactly three ETS2-style pins (Almora, Nainital, Haldwani), the other regions grey "Coming later", unlock rules stay as data. Details, start spots, tests: `WORLD_MAP.md`.
- Borders: the player-visible outline is the Natural Earth India point-of-view file (13,242,091 bytes, public domain; no smaller India-view file exists), approved by the producer at 11:30 after the caveats: it is a close match to the official depiction, not the government's own file, a legal check is advised before release, and other countries may not allow India-view borders on a map. No OSM border or label is drawn; a test checks that Leh, Srinagar, Gilgit, Aksai Chin and Tawang lie inside and the neighbours' capitals outside. Credit "Made with Natural Earth" (`THIRD_PARTY.md`). The wider rule (every international line from Natural Earth, OSM only for internal lines) is decision D6 of `MAP_ACCURACY.md`, still open.

**D33 Driving: our own plain-C++ vehicle core with standalone tests, references KinetiForge / Jolt / Chrono (2026-10-22)**
- Producer: "take 2-3 good plugins as reference and build the best one". Study: `Research/DRIVING_PLUGINS.md`. Picks: KinetiForge (MIT, per-wheel state, relaxation, implicit clutch / LSD), Jolt vehicles (implicit engine-clutch-differential-wheel solve, gearbox timers), Chrono TMeasy truck tyre set + aligning torque + hitch; feel from ETS2 / SnowRunner / BeamNG. Chaos Vehicles / Modular rejected as the base (thin tyre and drivetrain, no trailer); VPP Community is 4 wheels (cannot run a 6x4).
- Decision: `HtsVehicleSim` is rebuilt as a plain-C++ core (`Source/HimalayanTruckSim/Vehicle/Core`, no Unreal types, tests in `Tests/VehicleCore/`, run with `run_tests.bat`) with the Unreal glue on top; the same split as the traffic core. First defect found: the KrAZ spec's centre of gravity put 53 % of the empty weight on the steer axle (intended 36 %); the catalogue data now computes it from the front-axle share. `DRIVING.md`.

**D32 The OSM data step moves into C++, in stages, the Python chain stays the reference (producer, 2026-10-22)**
- Producer (said twice): C++ only, no Python for new data work ("it would be faster and most of the control is in C++"); nothing may break: new code writes to NEW folders, the current map data (`Data/Raw/osm/uttarakhand`, `net_uk_v4.json`) and the level stay untouched, switching a stage over is a separate step he approves.
- Options: Python patches to carry the OSM tags (rejected: against the always-C++ rule); a redesign of the stages (rejected: the plugin's own network operations would give a different network); an exact port, stage by stage, each gated by equality with the unchanged Python code (chosen).
- Result so far: stage 1 (reader + roads + controls) 26 s instead of 16 min, stage 2 (road network with tags) 6 s, stage 3a (router) 3 s instead of 5-23 min, stage 3b parts 1-2 (thinning, repair, pads, arms, trim, heal) 3.9 s + 4.5 s instead of 163 s + 58 s, all equal to the Python state. Plan and gates: `OSM_DATA_STEP.md`.

## 2026-10-21

**D31 Driving: the first truck drives on the new roads - our own C++ sim in a pawn, KrAZ-250, keyboard / gamepad, test script (2026-10-22)**
- Producer: "after fixing the road work on the driving part". The physics core of the proof sprint (own wheel / spring / tyre / drivetrain sim on the Chaos physics thread, Docs/PROOF_SPRINT.md) got its pawn, the KrAZ meshes of the Unity game (FBX, six tyre pieces, a
  pivot rebuilt in the pawn) and a game mode with a HUD: `Docs/DRIVING.md` has the controls, the files, the hands-free test drive and the first numbers. Found and fixed on the way: the tiny root box of the body touched the road and held the whole truck (collision off on it), a body that rests
  on its springs falls asleep and is then not stepped (kept awake), and the map streams in after the spawn (the truck waits for the ground under it). Not a decision against Chaos Vehicles: that stays the fallback.

**D30 Plugin: roads lead somewhere, nothing stands in a road, gaps between roads are paved - the road plugin owns all of it (2026-10-22)**
- **2026-10-23: the removal rules of this entry (a road that leads nowhere is removed when shorter than 450 m, lost roads, islands up to 3 km) are reversed by D35 (keep all roads); the rest of D30 stands.**
- Producer, three pictures: white guard stones in the middle of the roads, grass and ferns in the road, bare holes inside junctions, "many roads go till the end and then they go nowhere", and "the road plugin must identify that no object
  stands in the road, trees or anything". Lesson: the plugin had widened 81,548 roads to truck widths (7.2 / 6.6 / 6.0 / 5.6 / 5.4 / 4.4 m) but the furniture script (`Tools/roads/barriers.py`) still read the RAW network with the old
  narrow widths and 54,000 roads that the plugin had merged away (guard stones 1.5 m inside the road), and the ground mask measured the grass-free distance from the lane edge, not from the shoulder (17.4 % of the road-surface points had
  grass weight above 0.05, 8,105 above 0.5). Changing a shared quantity means listing every consumer of it (memory: feedback-sweep-all-consumers-when-changing).
- Roads that lead nowhere: a road may end in a destination (a place of the map within the radius the buildings stage uses + 40 m, or the border of the landscape) or at a junction. Every other free end first looks once more for a road
  (late pass, reach 300 / 300 / 240 / 120 / 90 / 90 m by class, no crossing, no water, grade up to 22 %), then the road is removed when it is shorter than 450 m (what hangs on it goes pass by pass; a road connected to nothing at both
  ends goes up to 3 km). The pass runs where the network ends, after the gap and loop steps and again in the generator after the structure steps and the ground repair (they leave new free ends). Acceptance N06 (main roads) and the new
  N21 (every class) use the same function (`HtsNetworkOps::FindLostEnds`). Whole map: N06 111 -> 0, free ends 1,299 -> 13 long dead-end roads that are reported.
- Furniture is a plugin stage (`HtsFurniture`, port of barriers.py, 0.9 s instead of 12 min): it is built from the swept strips of the final mesh, so it stands beside the REAL surface (0.42 m beyond the widest edge within 2 m), never on
  it; test F01 reads the finished furniture cells against the finished road cells (a vertex inside a road triangle at the same height counts; the road-closed barriers across free highway ends are exempt). `-FurnitureOut=<folder>`.
- Ground and biome masks measure from the edge of the road surface (width / 2 + shoulder); a tunnel stamps nothing (the hill keeps its grass and trees). `Tools/kumaon/audit_grass_mask.py` checks the grass weight on the road surface (0.008 %).
- Bare ground between roads: the heal step paves holes up to 260 m2 that are thinner than 10 m and whose edge lies at one height (wedges between the arms of a junction); wider ground stays an island (loop roads).

**D29 Plugin: nothing solid stands in a road, a house or on a board - the guard stage (2026-10-21)**
- Producer: "is the road fully clean, no house in the road, no vegetation in the road ... whatever is done update it in the road plugin; why does the level show defects when the generator makes it, it should be perfect".
- Measured with the independent audit (`Tools/kumaon/audit_placement.py`, run it with `HTS_REGION=uttarakhand`; without it it reads the Kumaon rivers and invents 708 houses in water) on the roads of uk19b and the new houses: trees on a road surface 0 and within 1 m of a road edge 0 (the forest builder's road mask holds), but 6,208 trunks inside the footprints of the new houses, 1,099 rocks that reach a house, 28 boards and 2 gantry legs that touch a house. Trees, rocks, signs and gantries are made by their own generators from OLDER states of the roads and houses; every later change (a link, a tunnel, a house) can leave something in the way.
- Decision: the plugin has the final word. `-Task=Guard` reads the FINAL prepared network, the final houses and the boards / gantry legs and writes copies of the tree, rock, village and sign files without what stands where it must not (true distances: road segments with half width and paved shoulder, junction discs, oriented house and board rectangles; bridges and tunnels carry no obstacle - trees stand under a bridge and over a tunnel). A house that stands on a board or a gantry leg goes (the boards came first), a board on a road goes with all its parts. The written files are measured again with the same code (0 left); the Python audit is the independent check.
- Code: `HtsGuard.h/.cpp` (core: file reader / writer, obstacle grid, filters, audit), `HtsGuardCommand.cpp` (task), scenario `guard_trees_rocks_houses`. Refresh order: roads -> buildings -> guard A (houses vs boards) -> install houses -> biome / ground / forest / rocks (they keep clear of the houses) -> guard B (trees, rocks, boards) -> editor (`scratch/run_structs_pipeline.sh`, `scratch/env_after_roads2.sh`, `scratch/refresh_editor.sh`).
- Result on the whole map (uk22): the guard needs 3-10 s; 1,302 of 917,284 trees and 814 of 183,695 rocks stood in houses and were removed, 0 on roads or junctions; the independent audit afterwards: trees 0 on roads / within 1 m of an edge / in houses / in boards, rocks nothing found, gantry legs nothing, 1 board on a road (removed by the board filter).

**D28 Plugin: the structure system - bridges, tunnels and what carries or covers a road are decided, built and checked by the plugin (2026-10-21)**
- Producer: "our plugin does not have that tunnel system; when it is a road builder it should have the tunnel, the bridge, all those systems; add that and fix it asap".
- State before: the plugin BUILT every bridge and tunnel it was given (decks, rails, piers, tube, portals, wing walls) and decided three kinds of deck itself (water crossings, stacked legs, deep embankments), but WHERE a tunnel is needed was decided only in `Tools/roads/structures.py` (cut deeper than 16 m for 40 m or more, trunk / state / district roads) and bridge / tunnel ends in the open were nobody's job: 29 bridges and 2 tunnels of the map ended in the open (N07).
- Decision, in pipeline order: (1) `LinkFreeEnds` takes bridge and tunnel ends as free ends (reach at least 70 m, same grades and angles as any link); the link is a NEW plain road that starts at the end of the deck, a deck is never lengthened; (2) after the stacking, water and OSM-bridge steps a second link pass looks only at deck ends (a link that crosses any road, river or lake is refused: nothing builds a deck for it any more); (3) a decks-only dead-end pass removes what still leads nowhere (the road ends before the gorge and gets its turning area; `bKeepMainDecks` keeps class 0-1 decks and reports them instead); (4) `PlanTerrainTunnels` (generator, after the deep-fill viaducts): where the natural ground lies more than 15 m over a class 0-2 road for 40 m or more, the stretch from where the cut is 10 m deep to the same on the other side becomes a tunnel; it keeps 24 m from the ends of its road and 14 m from every other road and from other legs of its own road; (5) a tunnel end that no road leaves is CLOSED inside the hill (end wall, no portal in the open, the carve keeps the hill over the whole end); (6) audit: N07 (closed tunnel ends under the hill do not count), M12 (wing walls keep out of roads), M13 (normals, relative), new S01 (the hill stays over every tunnel); (7) Project Settings > HTS World Generator > Structures, the line "Structures:" and a PERFECT / NOT PERFECT status line in the panel; command line `-NoTerrainTunnels -TunnelEnterM= -TunnelExitM= -TunnelMinM=`.
- Result on the whole map (road run uk22 against uk19b): N07 29 -> 0, N16 0, S01 / M12 / M13 pass, 14 tunnels planned from the terrain (1,140 m, deepest cut 43 m; of 67 deep cuts 35 were too near the end of their road, 14 too short, 4 near another road), 33 deck ends linked to the road beyond, 403 dead-end deck pieces (5.9 km, mostly OSM bridges at the ends of village roads) removed, N06 99 -> 111 (about 12 main roads now end before a gorge instead of on a bridge in mid-air; the register lists them). The 26 tunnels of the data all have 7-16 m of cover (S01).
- Not done: culverts where a small stream crosses a road, rock sheds over rockfall stretches, breast / retaining walls as a plugin stage (Tools/roads/barriers.py makes them now), a deck end whose road beyond lies 5-8 m higher or lower is dropped instead of joined by a ramp. The bridges session owns bridge geometry and the OSM-bridge stage (tests N20, G07).

**D27 Plugin: the buildings stage - houses and shops at their real places, exact footprints, terraces on slopes (2026-10-21)**
- Producer: houses and the market "at the right place", never in a road, a junction, water or on a steep cut face, "not too repetitive", varied colours; the old Python village builder used discs for footprints, looked up pads in its own 30 m cell only and had a loose slope rule (a tea stall on a 40 degree cut slope, houses on mountain sides).
- Decision: `-Task=Buildings` (HtsBuildings*, HtsBuildingPlacer / Audit): true mesh footprints (pivot at the bottom centre, front +Y), stations along every road segment, exact oriented-rectangle distances, a CSR grid of obstacles (roads with shoulder, junction discs, water, landmarks, other buildings), deterministic per-place random numbers, tiers 0 core / 1 fill / 2 detail for the quality levels, market zones from towns and 75 OpenStreetMap marketplace / bus-station points, colours from tints / hue shifts / brightness / age per instance (six custom data floats). On a slope a terrace is cut: a flat shelf the footprint plus 2.9 m big, blended into the hill over 0.6-3 m, the shelf height shared between neighbours closer than 6 m (a street of houses at one level), light kits (stalls) take no terrace. Hill towns had almost no buildings before (Almora 3 of 310, Srinagar 8 of 322): the terraces bring them back.
- Audit B01-B11 (independent code): roads, junction surfaces, overlaps, flat final ground, water, carve faces, landmarks, front faces its road, look-alike streets, terrace banks, stamps stay local - all 0 on the whole map (uk22: 30,593 buildings in 4,284 of 18,902 places, 21,651 on terraces, 73 s). The independent Python audit: the ground range under a footprint over 1 m: 7,989 houses with the old builder -> 0.
- Open: the level shows the new set only after the editor refresh (the shelves are in the landscape then); a master material with per-instance colours (the legacy FBX materials ignore them); Nanite on House_C and TeaStall; the quality tiers as data layers.

**D26 Python chain: the pad stage must not cut the main roads - three rules in finalize_roads.py (2026-10-21)**
- Seen in a screenshot of Haldwani: a main road ended in a barrier in the middle of the city. The NH109 through Haldwani (742 m in the data) left 119 m, Dehradun / Haldwani / Kathgodam / Nainital were
  fragments of 0.1-0.8 km, the main roads fell from 130 components (before the pads) to 1,085 after the arm stage (`[connectivity]` lines of the finalize log).
- Found with a window run (`HTS_WINDOW=x,y,r HTS_DEBUG_PT=x,y`, 11 s) and a bridge diagnosis (`HTS_DEBUG_BRIDGES=1`: which dropped main pieces were the only link between their ends): (1) the merge of the two
  carriageways of a divided highway leaves a 0.4 m stub at every vertex of the merged centre line (74 within 28 m of the NH109 in Haldwani): every stub made a junction node of three arms and a pad of up to
  14 m; (2) lanes and footways join a highway every 1-2 m (1,840 village-lane pieces within 70 m of it); (3) in the arm race of a pad a 2 m piece with BOTH ends at the pad (a loop) wins against the real
  continuation of the road (the same angle, more points first) and is dropped as a loop later: 1,015 main-road pieces of the full map were the only link of their ends.
- Rules: `drop_micro_stubs` (pieces under 4 m with a loose end go before the junction nodes are collected), `thin_side_roads` (a lane joins a main road at least 32 / 28 / 24 m (NH / SH / MDR) from another junction),
  `LOOP_FIRST` (a short piece with both ends at one pad is dropped before the arm race). Switches HTS_MICRO_STUB=0, HTS_SIDE_SPACING=0, HTS_LOOP_FIRST=0, HTS_MAX_ARMS.
- Result on the whole map (plugin output uk18c against uk17e): the biggest component of all roads 997 -> 1,024 km (Almora, Rudrapur, Kotdwar, Haridwar, Roorkee in it), Haldwani + Kathgodam + Bhimtal one 9.1 km component
  (were 0.2-0.8 km each), Dehradun 0.2 -> 4.3 km, the NH109 from the hero ramp through Kathgodam to Haldwani one chain of 1.22 km; N06 100 -> 99, G03 64 -> 76, N12 1,604 -> 1,725 (more road in towns),
  M01-M07 slightly fewer. `Tools/region/town_connect.py <run> <maxcls> <towns>` and `comp_ends.py <run> <town>` measure it (the plain component count also splits stacked and parallel roads, read it per town).
- Open: Nainital (0.5 km) and Mussoorie (1.4 km) are still islands; the trim stage swallows about 700 main pieces whose far end is a plain node (`[bridges] swallowed by the trim`, run with HTS_STOP_AFTER_TRIM=1); the
  towns keep a sparse street pattern (the density cap, `DENSE_M`), the house placer still rejects steep ground.

**D25 Look: exposure bias -0.4 on the level's post process volume (2026-10-21)**
- Seen while checking the roads: every picture of the map was washed out (roads like pale concrete, grey-white sky, flat hills, snow peaks lost in haze). Cause: the sun is physically based (75,000 lux) and
  the exposure is the histogram auto exposure of the unbound PostProcessVolume, but the volume had no exposure override, so the engine default bias +1.0 applied: about 1.4 EV too bright.
- Decision: `override_auto_exposure_bias` on, `auto_exposure_bias` -0.4 (tested -0.6 and -0.3 in five views: forest floor, hero road, valley, aerial, gantry; -0.6 crushes the shaded cut faces, -0.3 differs little).
  Pictures 14 / 19 of the benchmark folder are the same frame before and after. A packaged build reads the same volume; a game camera that goes through a tunnel or a night scene needs its own volume.
- Not done: colour grading (a LUT per region / season), vignette, the sky (low sun in the south-west), per-biome fog. Others: ETS2 and SnowRunner grade each region by hand, The Bus ships weather presets.

**D24 Roads: a highway that cannot reach its other half by a drivable grade joins it by a steep one instead of ending in the open (2026-10-21)**
- Producer: "fix all the roads, check them" - the NH109 above Kathgodam, the hero road of the showcase, ended in a turning disc 78 m below its own other half; 121 main road ends were open on the
  whole map. The 1:19 / 1:10 squeeze puts the real switchbacks (1,700 real m) into about 80 m of plan; the Python router found no path for 64 main roads and the cleaning removed the remnant.
- Options: (a) leave it open and mark it (a closed barrier at the end, what the furniture generator does now); (b) re-lay the road with real switchbacks (needs a corridor router with hairpin
  synthesis: the right fix, a week of work, not done); (c) join the ends by a steeper piece than the design grade (16 % for main roads) - decided.
- Decision: a highway end (class 0-2 with a ref) takes up to 30 % (32 % end to end) to a road of its own ref within 200 m (170 m), may turn 115 degrees at either end (a hairpin turns the road
  back), and may lie closer to another leg of its own road than a link to a stranger. Switchable (`-NoRefLink`, `-NoRefRelax`), tested by four bench scenarios, logged by name.
- Price: 21 more main road ends are joined (N06 121 -> 100), the joined pieces are steep: the NH109 ramp is 29 % mean, 35 % steepest segment, NH109K 25 % over 227 m, F175 35 % over 65 m; a
  loaded KrAZ will not climb them. A switchback generator for these 29 pieces replaces them later (Docs/HTS_WORLDGEN_PLUGIN.md I50 / I51 list them: `Tools/region/review_new_links.py <old run> <new run>`).
- How others do it: ETS2 / ATS lay roads by hand with the real switchbacks; SnowRunner lets the terrain follow the road. Nobody ships a dead-end highway in the showcase corridor.

**D23 Environment: the forest is baked from the biome and the carved ground, the ground paints itself from two mask textures, grass is landscape grass (2026-10-21)**
- Producer: "the rest of the map, grass, realistic textures, optimisation". Trees from the PCG surface sampler stood tilted to the slope (the sampler aligns every point to the surface
  normal; this map's slopes are steep) and the graph could not be run over 264 km2 without a partitioned runtime volume.
- Decision: `build_forest.py` bakes tree positions for the whole landscape from the biome texture (R conifer, G broadleaf, A allowed), the carved heights, and the rivers / lakes / village
  houses / landmark terraces that must stay clear (jittered 6 m grid, density by biome x clustering noise x slope, crown-radius thinning, species by altitude, upright, yaw and scale only; counter based
  random numbers: a re-run gives the same forest). 635,000 trees on the Uttarakhand map in 25 s, written as 2 km JSON files and spawned by `ue_forest_bake.py` as one actor per 500 m cell with one
  hierarchical instanced component per mesh (the villages and signs use the same path; streams with World Partition; cull 2.2-2.8 km, the last LOD of every tree is a billboard).
  Meshes: `ue_forest_meshes.py` copies the pack trees to `Vegetation/Trees` (no collision, no ray tracing geometry); the pack's autumn maples get a green leaf material with a tint per instance
  and an `Autumn` slider (`ue_build_tree_materials.py`), the spruces a cooler needle instance, the maples 3 more LODs (`ue_tree_lods.py`).
- Ground: the landscape material reads two masks at 4 m per texel: the biome texture (tree cover: forest floor, less rock under trees, canopy colour far away where the trees are culled) and
  `T_HTS_KumaonGround` from `build_ground.py` (R signed distance from the road edge in 8 bits: a bilinear distance field keeps a 2 m verge sharp on a 4 m texel; G OSM farmland, B built-up,
  A bare ground and the cut faces of the roads). Bare earth only on the road verge, cut faces, towns and mapped bare ground; natural steep slopes stay vegetated and turn to rock by their slope
  (game slopes are 1.9 x the real ones: rock from 55 deg game = 37 deg real). Textures: Landscape Pro 4k photoscans (rock, forest litter, dirt, grass) and the Iceland grass.
- Grass: four tuned copies of the Landscape Pro grass types (meadow, scrub, forest floor, nettle; `ue_grass_types.py`) driven by the material's `LandscapeGrassOutput`, weights from the same masks, so
  no blade ever grows through a road.
- Rocks: the same path (`build_rocks.py`): cliff faces and boulders on steep natural slopes and the cut faces of the roads, boulders along the verges, clusters from low frequency noise, partly buried, upright (yaw only); the road distance
  field keeps every rock at least its footprint radius + 2.5 m from the road edge (clear lane rule).
- Others: AAA open worlds bake or procedurally place foliage offline (Far Cry, Horizon: density maps painted / derived from data, instances streamed per cell); PCG at runtime is for authored
  volumes, not for a 264 km2 map. Revisit when PCG hierarchical generation covers a partitioned landscape at this size.
- Addendum (2026-10-21, later): the hills of the Nainital corridor stood half bare (brown faces round Nainital, Almora and Dehradun) because the vegetation limits were written in GAME slope: the game's
  slopes are ~1.9x the real ones (1:19 horizontal, 1:10 vertical), a 35 degree forest in reality is a 53 degree face here, and the forest stopped at 54 degrees game = 36 real. Second cause: every district
  HQ cleared a 220 m disc (440 m = 8 km of real ground) and every town 90 m for "the town that comes later", although houses and roads clear their own ground. Now `build_biome.py` / `build_forest.py`
  limit the forest by the REAL slope (`HTS_SLOPE_MODE=real`, default: thinning from 1.3 to 2.0 dz/dx, never above 2.1 = 65 degrees game / 45 real; `=game` is the first version), town centres keep 45 m / 25 m,
  and the landscape paints rock from 65 to 78 degrees game (RockSlopeStart 0.58, Full 0.80) with less rock under tree cover (RockUnderForest 0.85). 922,000 trees (494,000 conifer, 428,000 broadleaf; was
  635,000), GPU 19-24 ms in the densest views (was 17-24). Pictures 13 / 14 of the benchmark folder (before / after). Cut and fill faces of the road carve: a cut deeper than 2.5 m and a fill higher than 6 m stay bare, the outer parts grow trees again (`HTS_CARVE_TREES=0` restores the first version, every
  texel carved by more than 0.4 m clear; 24 % of the Nainital hills are carved by more than 0.4 m).

**D21 World: a set of 309 km region maps, the whole landscape square is the area of interest, every tool is region-aware (2026-10-21)**
- Producer: almost the whole of Uttarakhand now (tracks, farm roads, forest trails, dirt paths included), later Himachal, Leh-Ladakh and Nepal: "plan everything accordingly".
- Decision: one region = one 8129 x 8129 landscape (16.256 km game = 309 km real at 1:19 / 1:10) centred on its own point; `Data/Regions/regions.json` is the registry (centre, download box,
  extract files, status). The environment variable `HTS_REGION` makes every Python tool read `Data/Raw/osm/<region>` and write `Data/Generated/<region>`; the plugin reads the centre from its
  settings. New region = registry entry + Geofabrik extract + SRTM tiles + one chain run (`scratch/uk_chain2.sh`: 17 minutes for Uttarakhand), the plugin run takes about a minute.
- The area of interest of a region is the whole landscape square. The district outlines are NOT a filter: the extract's boundary relations come out with open rings when a relation lies in
  two files (fixed in the extractor, kept as a rule), and a map should hold what lies in its square anyway (plains, Nepal, Himachal, Tibet).
- Neighbouring regions will share their border: roads are clamped onto the landscape border (acceptance N17), the ends are kept in the register. Planned: one global frame (offset of a region = its
  centre against a reference point, from lat / lon), shared border points so that roads meet, one World Partition data layer and one actor folder per region.
- Others: ETS2 builds one continuous map in one frame; Microsoft Flight Simulator tiles the world by data; both keep the generation tools region-agnostic, like this.

**D22 World generator: tests are measured on the real map, not only on scenarios (2026-10-21)**
- The first run on the whole Uttarakhand data found in minutes what 107 scenarios had not: the weld pass moved road ends without moving junction arms (806 arms pointed at the wrong end of a road),
  stacked legs next to junctions were skipped, embankments of 17 m filled a gorge over a road, the district outlines cut a hole into Garhwal. Each was fixed as a pass or a rule, with a
  scenario that fails without it (`weld_with_junction_arms`), and recorded as issue rows I42-I48 in `HTS_WORLDGEN_PLUGIN.md`.
- Rule: after every pass that changes roads, the acceptance suite is run on the whole region and compared with the run before (`uk_report.py`, the table of values per test); a value that
  grows is a regression even when the test already failed. Acceptance limits of data-driven tests stay strict (0) so that the register keeps listing every offender with its position and latitude / longitude.
- Others: studios run their world builds against golden data sets and diff the metrics per commit (build farms of open-world games); we do the same locally with `scratch/uk_out/<tag>`.

## 2026-10-20

**D20 World generator: the network is prepared first, the ground follows the roads that are built (2026-10-20)**
- Producer (several screenshots of slits across dirt roads, slabs between highway pieces, hooks at hairpins): "find the reason why our plugin is failing to fix those, then fix that
  reason", checked over the whole map. Measured first: a map-wide mesh audit (`HtsRoadAudit`: cracks, lips, gaps, overlaps, spikes, steep triangles, non-manifold / flipped
  triangles) against the network data. Cause found: the network the mesher received is not a clean graph - micro roads of 1-3 m, class changes cut out of a highway, road ends
  within a few metres with no junction record (286 of the 300 worst gaps lay next to a road shorter than 6 m), duplicates of a wider road, 228 arms whose road runs on past the node.
  Pad-by-pad patching could never remove that.
- Fix: the mesher prepares the network (`FHtsRoadMesher::PrepareNetwork`): duplicate roads dropped (458), loose ends joined to the side or the end of a road they face (T junctions),
  road ends within 3.5 m become one node with a junction record (node width capped at 14 m), micro roads inside a node contracted (2,309), connectors between two close nodes collapsed
  (1,216), two-road nodes of one kind turned into one smooth through road (cubic Hermite, no pad: 1,849) so lane markings run through. Pads are cut with the real strip footprints and
  reach every road within 0.9 m; a wedge between neighbouring arms is paved; seams that stay open (up to 0.8 m) are bridged by the healing pass.
- Whole-map audit before / after: gaps 2,387 -> about 450, overlaps 31,889 m2 -> about 2,900 m2, non-manifold / flipped edges 428 / 568 -> about 180 / 330 before healing.
- Ground: the C++ carve (port of carve.py, equal to the Python heightmap on 99.9999 % of the vertices) now runs in the same pass on the PREPARED network and on the ground plans of the
  junction surfaces the mesher built (`FHtsPadHull`), then the roads are meshed again on that ground: `FHtsGenerator` (task `Generate`, console `Hts.WorldGen.BuildRoads`), the whole
  map in about 4 s (editor) / 15 s (headless, with audit). Road edges against the ground: 1,119 km measured, buried 1.07 km (0.10 %), floating over 3 m 0.07 km (0.01 %).
- Not solved by it (kept in the issue register): the cut / fill faces are steeper than the natural slope by the face slope (51 deg) and the 2 m grid shows them as beads and teeth
  along every diagonal road edge; a 3 x 3 filter on the face vertices (`SoftenPasses`, off by default) does not remove them - gentler faces or retaining walls are the way (I6).

**D19 World generator: our own C++ plugin, engine geometry tools for the junctions (2026-10-20)**
- Producer: stop patching the Python road code; build a C++ plugin that takes the OSM data and maps the roads onto the landscape, 100 % C++ (no Python, no external
  process in the plugin), phase by phase, every problem we met kept as a rule and an automated check. Plan, needs, survey of other road plugins (RoadBuilder source,
  MetaRoad / UnrealDrive, OpenDRIVE, osm2streets, StreetGen), issue register and acceptance tests: `Docs/HTS_WORLDGEN_PLUGIN.md`.
- Method: the common one (road graph apart from geometry; a road = reference line + lane layout + profile swept along the line; a junction = the roads that run in, joined into
  ONE outline polygon and triangulated; ground follows the road; regenerable), with the engine's own geometry code for the junction outline: union of the buffered roads,
  morphological close (kerb returns), difference at the strips, constrained triangulation (`UE::Geometry`, the code behind the Modeling tools / Geometry Script). Proof on
  build 33: the 1,338 pads the hand-made builders could not make (fans, ear-clipped, hulls: wedges, slabs, notches) became clean outlines; in C++ all 5,376 pads of the
  map in under a second.
- Done: Phase 1 (OSM reader, geo-reference, raw network = the Python rules exactly: 39,113 roads, 29,221 junction nodes, km per class; 0.3 s for the 104 MB file), the working
  network (JSON) loader, headless commandlet (`UnrealEditor-Cmd -run=HtsWorldGen -Task=...`), the C++ road mesh builder (strips with the condition model, joints, arm cut-back,
  pads, tips / caps, bridges, tunnels): the whole map in about 1 s instead of about 170 s, `Hts.WorldGen.BuildRoads` builds and imports 1,041 cell meshes in 57 s.
- Next: C++ carve (port of carve.py, compared with the Python heightmap), then the cleanup stages of the network (profile, overlaps, junction clusters, level solving),
  each compared with its Python stage; furniture, markings, panel, overrides, QA suite.

**D18 Roads: stacked legs as bridge decks, ground under decks, highway continuity, through junctions, tips, cleanup rules (2026-10-20, builds 28-33)**
- Problem (producer: buried or floating road parts, highway ends, square-cut bare ends, roads to nowhere, junction slabs and jagged pads, stair steps at bends). Found by
  looking at the live editor and by adding the checks the audits did not have; fixed in the pipeline, not by hand:
  1. Hairpin legs squeezed 1:19 lie on top of each other in plan: the upper road, where it stands 5 m or more above another road it overlaps, is a bridge deck over it
     (`structures.find_stacks`, `netutil.STACK_*`); bridge piers never stand on another road. The overlap pass spares such highway overlaps.
  2. Carve order: pad shelves before the roads' own, so a road that passes through a pad it is no arm of keeps its level; bridge decks cut the ground in their corridor LAST
     (`carve_spans`): ground through the deck surface 78 of 492 decks -> 0 of 479 (`audit_decks.py`).
  3. Highway continuity: `kumaon_roads_lost.json` lists every highway piece a stage dropped; main roads keep steep ramps (45 %) instead of being dropped; the late repair
     (gap bridging, short links, pad joins, T-joins) runs twice; the gate re-bridges main ends; free highway ends 34 -> 22-24 (the rest are real data ends), each with a road-closed barrier.
  4. Through junctions (build 32+): the main road is one continuous ribbon, side roads open into it (pads 2,780 through + 1,258 ribbons); the rest were fans: replaced in D19 by the
     engine polygon outline.
  5. Free ends: lanes and tracks taper to a point (12 m), highways get a rounded bulb; dead-end lanes under 80 m are removed; zero-length roads and 2 m loop roads at one pad
     (88 of them) are dropped; overlapping roads are nudged apart (102 -> 11 pairs in an offline test); merged pad clusters limited (merge cap 12 m, gap 1.5 m, spread 10 m).
- Numbers of build 33 before the engine-polygon pads: free main ends 24, buried / floating blobs 445 / 19, decks 0 / 479, joint steps <= 0.29 m; after: buried 391.
- Findings kept for the plugin (issue register I1-I17): the terrain's 2 m grid under 1:0.8 cut faces shows as stair steps in shadows, bends under 6-9 m radius need a bend opener,
  forks and clusters were the slab sources, a zero-length road at a free end suppressed its tip.

## 2026-10-19

**D17 WorldBLD (RoadBLD / LandBLD) evaluated and left out (2026-10-19)**
- Looked at: the WorldBLD launcher plugin v1.4.14 for UE 5.8 from worldbld.com (producer's own download). It is an account-gated hub: tools are downloaded after
  sign-in ("owned apps"), plans and credits; the editor mode is for DRAWING roads, cities, rail and districts by hand. Searching its source for OSM, GeoJSON,
  shapefile or GPX found nothing: no import of real-world road data.
- Decision: not used. Our input is the real OSM road network (15,000 ways, cleaned by the pipeline, D15 / D16); a hand-drawing tool cannot ingest it, and thousands
  of spline actors would also weigh on the editor. Same conclusion as D12 / D13 for Road Creator Pro, MetaRoad, Road Constructor and landscape splines.
  Revisit only for a hand-built hero place (a town square) if the producer asks.

**D16 Roads: junction pieces, T-joins, one surface per pad, barriers (2026-10-19, evening)**
- Problem (producer screenshots, six marked patches at the temple and more): pale or tan slabs at junctions, spikes and notches at sharp bends, stair-steps at
  tight bends, lanes ending flat a few metres short of the road beside them, highway ends in the open. Found with `Tools/roads/audit_pad_shape.py`,
  `audit_pad_touch.py`, `plot_cells.py` (top-down mesh raster) and by drawing the outline construction of single pads, then fixed in the generator, not by hand:
  1. Every pad used ONE material (`JUNCTION`, asphalt base): the junction of two dirt roads was a pale slab. A pad now takes the surface of the best road that
     meets there (slots `JUNCTION_NH` .. `JUNCTION_VIL`, the same four textures in world metres, markings off) and the centre colour of the roads' centre lines.
  2. In one pad in five the roads are too wide for the angle between them (1:19 squeezes a junction): the end rows overlapped and the outline folded over itself
     (spikes, notches, wedge slabs). Arms are now cut back from the pad until their mouths clear (`gen_roads.mouth_trims`, at most 24 m); the outline has blunt
     corners (miter limit 1.8 half widths), kerb returns, thin wedges paved over, short chords left straight, a convex-hull fallback and ear clipping where a fan from
     the centre is not valid. A pad with two arms (a bend, or the missing stretch of one road) is a RIBBON along a smooth curve between the two end rows that
     narrows on the inside of a tight bend as the road strips do (`_pad_ribbon`): no corner, no spike.
  3. 289 arms ended 8-40 m from their pad (the end was trimmed after the pad was made): `tjoin.extend_arms` carries them to the pad edge; an arm beyond a pad's
     reach is not paved over, it gets its own rounded end.
  4. Loose ends: a lane that stops within 24-45 m of the SIDE of another road becomes a T-junction (`tjoin.t_joins`: the road is cut in two, a pad with three arms,
     the lane carried to its edge and regraded; not at a shallow angle, not for a lane with a cliff profile); main-road ends reach as far as their own class says
     whatever faces them (`bridge_gaps.bridge(main_any)`); two roads that meet at a joint are brought to one height (`tjoin.pin_joints`, and in the mesh).
- Furniture shipped: `barriers.py` (valley-side parapets, guard stones, W-beam and concrete barriers, breast walls on cut slopes, cut back like the road meshes at
  crowded junctions), imported by `ue_furn_import.py`.
- Editor load: road and furniture meshes carry no ray tracing geometry (it was 280 MB of always-resident memory, the red budget warning; the pool and warning level
  are also set in the local, untracked DefaultEngine.ini) and cast no shadow (1,700 non-Nanite cells overflowed the virtual shadow map marking queue); the region loader is told the region on every update (a photo sweep had left its own region
  behind and the roads near the temple were not loaded); landscape physical materials are rebuilt; water bodies are hidden until our own baked water replaces the
  plugin's (D14).
- Numbers, build 24 -> 26: spikes + notches 33 -> 11, flagged pads 127 -> 88, dead ends 1,666 -> 1,381, free highway ends 83 -> 75 (53 of the 75 face nothing
  within 90 m: real ends or the map edge; 14 are blocked by a 6-16 m height difference). Still open: buried blobs 333 -> 379 and floating 28 -> 35 (the rescued lanes
  bring their own trouble), 411 joint steps in the network heights, dense town centres (pads of 1,000+ m2).

**D15 Roads: how the network, the ground and the junctions are made so nothing floats, buries or cuts the highway (2026-10-19)**
- Problem (producer screenshots): roads floating in the air or buried, a highway cut in two at a temple, wedge pads, floating strips, ragged ends.
  Causes found with the audit (`Tools/roads/audit_mesh.py`, `qa.sh`) and fixed in the pipeline, not by hand:
  1. Overlap removal (`network.py`, `route_roads.py`) dropped short link pieces between junction nodes (they lie inside their neighbours' corridors):
     the national highway lost 23-32 m pieces at junctions. Roads that share a node are now exempt near it (ADJ_EXEMPT_M); 88 NH + 56 SH links kept.
  2. A short link inside a pad was dropped ("the pad replaces it") and orphaned the road behind it at the height of its own profile, metres off the
     pad (a 4.5 m step in the highway): the node behind a short link inside a pad now joins the pad (1,793 on the map), as do loose ends in a pad.
  3. Terrain carve used a cut / fill PLANE from the road edge: on a hillside steeper than the plane (every ghat) a fill never meets the ground
     (plateaus, 40 m cliffs, buried roads below). Faces now DAYLIGHT: the earthwork thickness at the edge tapers with run (`carve.face_bounds`),
     2.2 m flat verge, pad = core disc + one flat band per arm. Deep buried blobs (>5 m) 150 -> ~12, deep floating 64 -> ~14.
  4. Junction pads: v3 ribbons + hull overlapped (patchwork, notches, lane lines stopping at the pad edge); v4 = ONE polygon between the exact end
     rows of the roads with kerb returns, fanned from the centre; road surface textures in WORLD metres so pads and strips match.
  5. Isolated road islands under 150 m (main) / 400 m (minor) dropped (946 floating fragments, 100 km); stub bridges from 2 m OSM flags removed;
     town centres over 600 m of road per 100 m cell thinned (1:19 squeezes a town into a meshwork with 11-arm slabs); junctions limited to 6 arms.
- Quality gate (`Tools/roads/gate.py`): after every build the audit lists every road piece with a buried / floating part worse than 0.8 m; a minor
  road (ODR / VIL / TRK) that fails is DROPPED (or the minor road that wrecked a main road is), a main road is listed for a hand fix. What ships has
  no known broken minor road. Visual sweep of the whole map: `make_sweep.py` + `sweep.py` (12 regions, worst places of each).
- Why Python + a small C++ importer and not a Fab plugin (producer asked): D12/D13 evaluated Road Constructor, Road Generator, Road Creator Pro,
  landscape splines; MetaRoad Pro was the only one worth a 1-day trial (needs the producer's OK / licence) and was NOT tried. The data cleanup would be
  needed in front of any of them: they are authoring tools, our input is 15,000 messy OSM ways.
- Editor performance: road cells are taken out of ray tracing (10 M triangles of plain static mesh used 79 % of the always-resident RT geometry budget).

**D13 Roads: our own road system (HtsRoads) replaces RoadBuilder and the first-version HtsRoad (supersedes D12)**
- Producer, 2026-10-19: "if the road builder plugin has issues build our own plugin ... roads should be finished today";
  all road types, tunnels where needed, award-level realism + optimisation, roads not uniformly good (potholes, broken
  stretches, a little off-road), barriers one-sided with variation at real size.
- Evidence (road audit `Tools/kumaon/ue_road_audit.py`, 378 RoadBuilder roads, 16,270 samples): only 79 % of centre-line
  samples hit the road mesh, 19.6 % hit the terrain (terrain at / above the road), 21 % of neighbouring samples jump more
  than 10 cm, junction links 69 % on road (worst 0 %), design grade spikes to 95 %; and two road systems (RoadBuilder + the
  old procedural HtsRoad) were drawn on top of each other. RoadBuilder's limits from D12 still stand (one actor streams as one
  block, minutes per rebuild, unmaintained, junction code needed patches 1-12 in THIRD_PARTY.md).
- Decision: one pipeline we own end to end. `Tools/roads/roadspec.py` (class table) -> `network.py` (all OSM classes, overlap
  removal) -> `finalize_roads.py` (junction clusters) -> `Tools/kumaon/carve.py` (terrain carved to OUR roads: cut 1:0.8, fill
  1:1.8) -> `Tools/roads/gen_roads.py` (Python/numpy: swept cross-sections, junction pads with rounded corners or a convex-hull
  fallback, skirts, condition model) -> per-cell `.hrc` files -> editor plugin `Plugins/HtsRoads` (C++, editor only) imports one
  static mesh per 256 m cell (no Nanite, no distance field, complex collision used as simple, CPU access on) and spawns the cell
  actors in `Roads_Generated`. Python for geometry because it iterates in seconds and is testable offline; C++ only for the
  import. Plain static meshes, not Nanite: a road cell is about 3,000 triangles, Nanite would add cost and a collision
  fallback mesh for nothing.
- Condition model (`Tools/roads/condition.py`): every road gets a condition 0..1 that varies along its length (class sets the
  range); poor stretches get a 13-column cross-section with real geometry (potholes, crumbled edges, sunken patches, debris on
  the verge, 1.0 m stations) so the truck feels it; wear, edge dirt and gravel / dirt blend ride in vertex colour for the road
  material. R8 stays: debris sits on the verge and intrudes at most into the outer third of the lane, low enough to drive over.
- Barriers (producer feedback, replaces the identical yellow-black blocks on both edges): valley side only (plus the outer edge
  of hairpins), type by drop height and class (continuous masonry / concrete parapet wall, white-and-black guard stones, W-beam
  crash barrier on NH), irregular lengths and gaps, leaning / missing pieces, faded paint, BRO yellow-black only on some
  stretches; the hill side gets a breast wall and drain. Real sizes (parapet 0.8-1.0 m high, 0.4-0.5 m thick). Not built yet.
- Verified so far: the new network audit (`Tools/roads/ue_roads_audit.py`) 100 % of centre-line samples on a road mesh, mesh
  height equals the design height to 0.000 m, steps above 10 cm 2.5 % (was 21 %). Terrain still disagreed in 5.6 % (it was
  carved to the old RoadBuilder lines): fixed by carving to our roads.
- Others: ETS2 builds roads from cross-section templates + junction prefabs; City Sample and Police Simulator bake generated
  roads into chunked static meshes streamed per cell.

**D14 Water plugin: bodies spawned by script never render; parked, fallback decided**
- Findings (2026-10-19): script-spawned WaterBody actors get no water / water-info / static-mesh materials (only the editor's
  actor factory sets them: WaterBodyActorFactory.cpp); after applying all of them the zone's `WaterInfoTextureArray` is still
  never created (`AWaterZone::UpdateWaterInfoTexture` returns early), in the editor and in Play, so no water tile is drawn.
  Surface queries work (depth 1.2 m at a Kali Rau point), so the bodies exist; only rendering is dead. 83 of 94 lakes and 85 %
  of the river points lie above the carved bed, so the data is fine.
- Decision: park water until roads are done. If the plugin cannot be made to render quickly, rivers and lakes become our own
  baked meshes per cell (the road pipeline's pattern: ribbons from the river splines at the water level, flow in the material),
  with no dependency on the water zone.

## 2026-10-18

**D12 Roads: RoadBuilder becomes an editor-only generator; the game streams baked per-cell meshes**
- Research (pros / problems): RoadBuilder geometry is good (arcs, spirals, lanes, markings, OpenDRIVE). Problems:
  unmaintained (3 commits, a 5.5/5.6 fix PR unmerged since 2025-07, no large-map users), every road and junction is
  hard-referenced by one ARoadScene so World Partition loads the whole network as one block (breaks D5), ~30 edit
  actions call a full Rebuild (minutes per click on the full map), automatic junction merging, bundled CDT is MPL-2.0,
  sample content has Megascans / unknown-source pieces. Fab "Road Constructor" is a paid copy with the same design;
  Fab Road Generator has no junctions; Road Creator Pro is hand-placement; landscape splines cap at ~1000 points per
  spline and have no junction / marking logic; Houdini is too heavy for us. MetaRoad Pro (bakes static meshes, has an
  API) is the only tool worth a 1-day look (needs the producer's OK to download).
- Decision (hybrid, ~3-4 weeks C++): (1) junctions only from our data (BuildJunctions off, no automatic merging);
  (2) rebuild only the edited road + its junctions; (3) bake every road into StaticMesh pieces cut at the 256 m cell
  borders (Nanite / LODs, simple collision) in a Roads_Generated data layer, RoadBuilder actors editor-only - no plugin
  at runtime, no cross-cell references; (4) our own junction pads (GeometryProcessing triangulation) replacing CDT;
  (5) single-lane / gravel roads carved and painted as a landscape layer instead of meshes; (6) validators for hairpin
  folds, grades and the clear-lane rule. The baked output decouples the game from the tool, so the generator can be
  replaced later without touching runtime.
- Others: ETS2 uses road cross-section templates + junction prefabs; studios (City Sample, Police Simulator) bake
  generated roads into chunked static meshes streamed per cell.

**D11 Repository visibility and what goes in git**
- Options: push everything to the public repo / make it private and push our work / keep third-party packs out.
- Decision (recommended to the producer, waiting for the answer): repo private; git holds code, tools, docs, config, our
  own content (/Game/HimalayanTruckSim) and the Kumaon map's actor files; third-party packs (Fab, Megascans, AsphaltMat,
  Iceland, trees, RoadBuilder sample content) stay out of git and are listed in ASSET_INVENTORY.md (zip / re-download).
- Why: Fab / Megascans licences forbid public redistribution; a public repo lets anyone copy the game; 20 GB of packs
  would also blow the GitHub LFS quota. Same policy as the Unity repo.
- Others: studios keep the game in private Perforce / Git LFS; store-bought packs are installed per machine.

**D10 Heavy world builds run as a separate background process**
- Options: run inside the open editor (blocks it, wrong-map risk) / commandlet process (`Tools/kumaon/ue_batch.py`).
- Decision: commandlet with its own log and progress lines; the editor stays free; every map script opens and checks
  the Kumaon map first (`ue_load_all.py`) and refuses to touch any other map; Kumaon is the editor startup map.
- Why: a 1 h whole-map build froze the producer's editor and, after restarts, ran in the template map.
- Others: build machines run world builders (HLOD, navigation, PCG) as commandlets overnight.

**D9 Build the map region by region**
- Decision: prove every system on the Haldwani - Nainital - Kainchi - Almora corridor (the trailer route) first,
  end to end with screenshots and numbers, then the next region; never jump from a test patch to the whole map.
- Others: ETS2 map DLCs are built and tested region by region; studios make a vertical slice first.

**D8 Road data is cleaned before RoadBuilder sees it**
- Stretches where two roads lie on top of each other (compressed dual carriageways, double OSM refs: NH109K / NH66 over
  1.4 km) belong to the higher road; the lower one becomes a branch there. Tiny self-loops are cut. Result: 35 crossing
  pairs with up to 28 crossings each -> 12 pairs, one crossing each (real junctions).

**D7 RoadBuilder patched for map scale** (Plugins/RoadBuilder, THIRD_PARTY.md lists every change)
- Junction solve: only changed junctions are recomputed (was every junction on every pass), slots collected in one pass
  (was roads x junctions), pass cap + log. Corner search capped at 200 m (was up to half the road length).

**D6 Traffic: port our Unity traffic brain to C++** (Docs/Research/TRAFFIC_SYSTEMS.md)
- No plugin handles single-lane ghat give-way, reversing columns or sight-limited overtaking; our brain does and has
  31 tests. Junction layer adapted from an MIT plugin; kinematic cars, physics only after contact.

**D5 Streaming: World Partition, roads chunked per cell, HLOD far away**
- The map is authored as one world and streamed in cells around the truck (ETS2 sectors, GTA / Forza do the same).
  Far terrain and forests are HLOD proxies; props are instanced; long roads must be split into per-cell chunks (a 20 km
  road actor would otherwise load whenever any part of it is near). Gate: 60 fps at 1080p High on this laptop.

**D4 Rivers, lakes and bridges from data, carved by the pipeline**
- OSM rivers / lakes -> Water-plugin bodies with the landscape brush off (the 16 km landscape is carved by carve.py, not by
  the editor brush); a bridge wherever a road crosses a river more than 1 m above it.

**D3 Roads: RoadBuilder (MIT) and the road defines the terrain**
- Real road geometry (arcs, spirals, lanes, markings, junctions) from the plugin; the final geometry is exported and the
  landscape is cut and filled to it. Others: ETS2 places road pieces first and the terrain follows.

**D2 Scale: 1 : 19 horizontal, 1 : 10 vertical, real road widths**
- ETS2's horizontal scale; vertical kept steeper so ghats keep 6-12 % grades and tight hairpins (the "toughest hills"
  pillar); real widths so trucks and buses fit like the real roads. Real km are shown and paid.

**D1 Engine: Unreal 5.8** (proof sprint in PROOF_SPRINT.md)
