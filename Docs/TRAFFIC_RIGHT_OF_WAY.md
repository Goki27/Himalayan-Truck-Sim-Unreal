# Traffic right of way on narrow hill roads (Phase 3, 30 Oct 2026)

What decides who makes room when two vehicles meet where they cannot pass, as implemented in `Plugins/HtsTraffic/Source/HtsTrafficCore` (`HtsNegotiation`, `HtsManoeuvre`, `HtsEnvelope`). Directive 29 Oct, Part 3.3-3.5. Every rule is either cited or labelled **game policy**.

Status of each claim: Implemented and Automated tests passed (headless, private copy `HtsDevTraffic`, 507/507). Wired into `TrafficWorld` / `HtsDriver` / `MeetingDirector` (section 8). Not in game, not in a packaged build.

## 1. When there is no meeting at all
Two facing vehicles first check whether they fit side by side over the whole stretch where they can be alongside (`Negotiator::StretchMargin`, carriageway only, no bays):

need(s) = passing width of A + off-tracking of A + passing width of B + off-tracking of B + clearance + edge margin on each side

- **Passing width**: half the width over the mirrors where a mirror meets the other's body (mirror glass lower than the other's roof), else the body (`PassingHalfWidth`). A truck's mirror at 1.85 m passes over a car's 1.53 m roof.
- **Off-tracking**: exact steady-state rigid-body swept band (`SweptOnArc`): rear axle on sqrt(R² − L²), outer front corner and rear-overhang swing. The radius is the tightest within a vehicle length, on the inner lane (centreline radius − width/4).
- **Clearance** between the two: 0.3 m at walking pace (≤ 2 m/s) to 1.0 m at 40 km/h (`PassingClearance`). 1.0 m comes from IRC:73's two-lane 7.0 m road with two 2.5 m vehicles (about 1.0 m between, 0.5 m to each edge); 0.3 m at walking pace is **game policy**. The clearance depends on speed only, never on how long anyone has waited (the old director shrank it to 0.1 m: defect T-01).
- **Edge margin**: 0.15 m from a plain edge, 0.30 m from a drop (**game policy**), plus 0.05 m for the controller's tracking error.
- **Design values** (head decision 30 Oct 2026, kept as they are, not sourced): the mirror allowance (+0.2 m each side over the body, from the class presets), the 0.3 m walking-pace clearance and the 0.2 m to an edge. With them two 2.5 m trucks need 6.11 m side by side: a 6.0 m road is one-way for a truck pair (a car and a truck still pass), a 7.0 m IRC two-lane road is not.
- **Comfortable fit** (design value): a fit with 1.0 m or more to spare needs nothing from anybody; both drive on (`NegParams::ComfortSpare`).

If it fits, both keep hard to their own edge and pass at the speed the spare width allows.

## 2. Each side's options
For each column (the lead and the vehicles close behind it):
- **Refuge ahead**: the nearest stretch it can still stop in (its stopping distance with a 1.5 s alert reaction, **game policy**; the 2.5 s design value of IRC:66 is for unexpected hazards) where the other column gets past it, standing tucked to its own edge (`SpotFits`). A bay on its own side is where it tucks in; a passing place on the passer's side also makes a refuge: the yielder stops at its own edge opposite it and the passer swings into it ("wait opposite a passing place on your right", UK Highway Code rule 155, the practice of single-track roads). Such a refuge costs 10 s more than one on the own side (`OppositePenalty`, **game policy**), so a bay on the own side is preferred. The narrowest width within the passer's own length is what it has. Spots on a bridge, in a tunnel, on a junction or on a bend of 20 m radius or less are excluded (Motor Vehicles (Driving) Regulations 2017, Reg 22: no stopping on sharp bends, where the road is narrow). The chosen spot is the middle of the part of the refuge with the most room. The passer must be able to stop short of it.
- **Reverse**: the nearest refuge behind, within 150 m for cars and 100 m for heavy vehicles (**game policy** under Reg 18: reversing only as far as needed; 300 m in recovery only). The reverse is simulated with the vehicle's wheelbase, steering lock and steering rate (`PlanReverse`): every point of the outline is checked against the road edges (drop margin on a drop side) and every vehicle behind, on up to eight lines; it must end tucked in far enough to leave the other room. A whole column reversing together is not attempted (known limitation).

## 3. Who makes room: the first rule that decides
0. **The player stands where the other fits past**: the AI never commands the player, but a player who stands alone where the other side gets past him (`RoomLeft` from his real outline, no-stopping stretch or not: he is already there) is the refuge, and the other side passes. Nobody waits in a bay for a truck that is not coming.
1. **Feasibility**: if only one side can make room, it does.
2. **Obstruction**: the side whose own lane is blocked between the two gives way (**game policy**, common practice of the road).
3. **Entered first**: a vehicle already on a stretch where stopping is not allowed (Reg 22: bridge, tunnel, sharp bend) goes on; the other gives way.
4. **No reversing if avoidable**: a side that can make room ahead (no reversing) gives way before one that would have to reverse (Reg 18).
5. **Time**: if one side's manoeuvre takes more than twice as long as the other's (rough time: distance / 5 m/s + 3 s ahead; reverse distance / reverse speed + 5 s), the quicker one makes room (**game policy**; the factor 2 keeps the law where it costs little).
6. **Grade**: on a grade of 2 % or more, the vehicle going downhill gives way: Motor Vehicles (Driving) Regulations 2017, Reg 21(1), "Vehicles going uphill to be given precedence" (India Code text, read 31 Oct 2026). On mountain and steep roads too narrow for vehicles to cross freely, the downhill driver stops on the left side and lets the uphill vehicle pass first. Also the Uttarakhand Transport Department's "Do" no. 4. The 2 % threshold for "steep" is **game policy**. Reg 21 says nothing about reversing: who reverses when the downhill vehicle cannot clear is game policy (the head's order of 31 Oct below).
7. **Level road**: the quicker manoeuvre; if within 10 %, the lighter vehicle gives way (**game policy**).

Not rules: "uphill always", "larger always reverses", "tie goes to the climber". Scenario 5 (the climbing car gives way to a truck on a hairpin), scenario 8 (the bus with a bay just ahead gives way to a car) and scenario 11 (the downhill truck cannot reverse through a village hairpin, so the climbing car does) show the law being overruled by feasibility and refuge position.

## 4. Execution, verification, recovery
States per vehicle (`NegState`): Drive, Hold (stop short of the yielder's zone, never on a no-stopping stretch), PullIn, Reverse, Refuge, Pass, Recover, Blocked. A yielder counts as parked only when the passer actually gets by where it stands (`RoomLeft`, from its real outline), not when it is near its target. Clearance between the columns is measured every tick.
- A yielder that stopped past its spot (it could not stop in time: snow, a descent) or at it without leaving room is re-planned at once.
- No progress for 30 s: re-plan; the side already making room keeps doing so while it still can (latched: no flip-flop).
- No feasible manoeuvre: **Blocked**, every vehicle stands, the reason of each side is logged, re-checked every 10 s with the recovery reversing limit. Nobody is respawned, nobody drives through anybody (the old Respawn and PhaseThrough: defects T-02, T-03).
- **Deadlock breaker** (head decision 31 Oct 2026: "a permanent stand-off is never acceptable"). A meeting Blocked for `BreakerAfter` (15 s) is planned again, and keeps these settings for the rest of that meeting:
  - edge margin 0, drop margin 0.15 m, tracking allowance 0, refuge margin 0.15 m;
  - passing with the mirrors folded (body widths);
  - reverses up to `BreakerMaxReverse` (400 m), starting from a pose that already overhangs the edge or is inside the 0.5 m gap to a vehicle (`ReverseRequest::bStartOverhang`). For the first body length the overhang or gap may not get worse by more than 5 cm (2 cm for the gap); the margins rule after that.
  - The usual rules then pick who moves: feasibility first (so when the downhill vehicle cannot clear, the other one moves), then Reg 22, the reversing rule, time, and Reg 21.
  - Two leads already standing alongside, with the walking-pace clearance between their bodies on a carriageway wide enough for both: the larger stands where it is, and the smaller creeps on past at 1 m/s on the line it stands on.
  - Not applied while the player has been asked to make room (the HUD hint is his to follow).
  - Re-planned at most every `BreakerRecheck` (2 s).
  - Design values, each a risk: a wheel on a crumbling drop edge; mirrors closer than drivers like.
- A yielder backing up stands while one of the other side is beside it or about to be (the player, who is not held, squeezing past). Yielders parked for a player who has pulled over and stopped where they fit past him re-plan at once: he is the refuge (rule 0).
- A member that leaves the road leaves the meeting; the next of its column takes the lead (a meeting ends only when one side is empty).
- Passing a parked yielder: the passing speed comes from the spare width there; before reaching it the passer brakes down to it at 3.4 m/s² (AASHTO Green Book 2018, 3.2.2), it does not crawl the whole approach. Easing to its edge for the pass is done by driving: never more than a 12° heading off the lane, nothing at a standstill.
- The meeting starts when both see each other over the terrain (`Corridor::CanSee`) or are within 10 m (hearing the horn on a fully blind bend), at a distance of at least twice both stopping distances + 60 m (**game policy**, so a refuge can still be reached on snow). Section reservation (**game policy**): within 400 m it also starts out of sight when there is no refuge between them, and in sight beyond that distance when there is no refuge within a quarter of it around where they will meet (a 200 m single-lane bridge: each still stops at its own mouth instead of meeting inside it).

## 5. Speed (no multipliers)
Speed comes from physics only (`HtsEnvelope`): curve speed from the lateral friction a driver uses, min(0.15 (IRC:73 design side friction), half the grip (friction circle), half the static rollover threshold); stopping distance with grade, grip, brake hardware sized for the gross mass, 2.5 s reaction (IRC:66); on a single lane (carriageway under 5.5 m) the sight must cover twice the stopping distance (IRC:52 hill roads); planned stops at 3.4 m/s² (AASHTO). Night, fog and rain act through sight and grip, not through factors.

## 6. Evidence
`Plugins/HtsTraffic/Tests`: Test_Envelope (12), Test_Manoeuvre (13), Test_Negotiation (8), Test_Scenarios (the 20 scenarios of Part 10.2; 21, waiting opposite a passing place; 22-31, the situations of the retired first-brain cases, with a scripted player where the player is in it; each with positions, headings, road width, envelopes, minimum clearance, transitions, yielder, reverse feasibility, collisions, outcome; CSV + text with `HTS_SCENARIO_OUT`), Test_ScenarioFuzz (random real-width roads: no contact, nothing off the road, no flip-flop). Run: `run_tests.bat --filter Scenario`.

## 7. Known limitations
- Column reverse (several vehicles backing up together) is not attempted; such a meeting ends Blocked if nothing else works.
- Reverse feasibility means one continuous reverse along one of eight lines; shunting (multi-point) manoeuvres are not attempted.
- Superelevation is not in the data: taken as zero.
- Test roads are synthetic at real widths; the 1:1 Almora corridor and its terrain line of sight are not used yet.
- A meeting with nowhere to pass ends Blocked; in view of the player it stands until it is out of view (then one side is removed, logged). When only the player can end it, the meeting carries the player-reverse hint (TrafficWorld::MeetingHint, UHtsTrafficSubsystem::GetMeetingHint: where to move his truck, backing up or pulling ahead, how far: his option worked out with the same refuge and reverse rules as for any driver); once he stands there, rule 0 ends the meeting. While the other side makes room for him the hint says wait (bWait, with what is coming). The HUD shows it (HtsDriveHud: "REVERSE 60 m TO THE PASSING PLACE" with an arrow, "WAIT: ONCOMING TRUCK"; text in Vehicle/Core/HtsVehMeetingPrompt.h).
- Junctions: on a link narrower than the trucks (2.2 m, World_TwoTrucksHeadOn) junction priority and the entry reservation can hold each other at one junction; out of view it ends by a removal. Not seen on the real-width soaks.
- Shoulders and verges are never used (follow-up after the DEM edge kinds).
- Graph v2 reading (open): links no vehicle class can climb (way 484273039, 79 %) are not closed by the traffic loader yet (CheckTraversable is not used for routing); at 1 % of mesh stations (one-vertex OSM corners) the mesh is narrower than the graph half width, so the corridor sees more room than the mesh there.

## 8. In the world (`TrafficWorld`, game policies, head decisions 30 Oct 2026)
- **The director is the only meeting authority**: `MeetingDirector` runs one `Negotiator` per road; drivers carry out its plans. With no plan a driver does nothing for an oncoming vehicle: the first brain's own rules (squeeze to the shoulder, its own yielding and holding: audit T-01, T-06) are off (`DriverEnv::bMeetingsDirected`). The hairpin wait and the signals (horn, flash) stay. A plan's stop line is where the FRONT stops.
- **The player's shape**: the meetings get the truck's own width, length and middle (`Body::ShapeHalfWidth/ShapeHalfLen/ShapeD`); the bend allowance of the player's body is for the contact test only (the meetings take the bend from the road).
- **Entry reservation**: a vehicle does not enter a road it cannot pass an oncoming vehicle on (no fit, no refuge between: same rules as the meetings) while one is on it or about to enter it from the other end; the first to reach its entry goes, a tie (0.5 s) to the lower id. Two vehicles at the two sides of one junction, each waiting to enter the road the other is on, never both wait for ever: the one climbing into the other's road goes first (Reg 21(1)), on the level the lower id (31 Oct 2026). Nothing is spawned into such a stretch, against a vehicle in the junction box heading into it, or against one waiting at its far entry.
- **Junction metering**: a junction with an arm one-way for two of the widest heavy vehicles meters its arms for heavy vehicles only (cars still pass): one arm at a time has the window (30 s, held while its trucks drain or a truck waits at its far end), the others are closed to heavies at their far ends; a heavy vehicle with no plan of its own does not pick a closed arm while another is open; two junctions on one link that each wait for the other's window: the one whose truck stood less gives way; a window whose first truck is held at the line by a truck waiting on another arm goes to that arm. Every engage and disengage is logged with the junction and the reason (`WorldStats::MeterLog`). A 7.0 m road never engages.
- **Removal**: a vehicle standing past `JamRemoveAfter` is removed only out of the player's view, logged with the reason (`WorldStats::RemovalLog`) and counted. Target 0 on real-geometry scenarios and the junction soaks (met: the soaks drain with 0 removals and 0 contacts).

## 9. Design values (no primary source: each one a risk, producer standing order 30 Oct 2026)
Sourced numbers in Phase 3: Reg 21(1), 22, 18 (MV Driving Regulations 2017), IRC:73 side friction 0.15 and the 7.0 m two-lane clearance, IRC:66 2.5 s reaction, IRC:52 twice the stopping sight distance on a single lane, AASHTO Green Book 2018 3.2.2 (3.4 m/s² comfortable deceleration), UK Highway Code rule 155 (waiting opposite a passing place). Everything below has no source; a measurement on the corridor or a better reference replaces it.

| Value | Where | What it does | Risk if wrong |
|---|---|---|---|
| Mirror +0.2 m, 0.3 m walking clearance, 0.2 m edges | NegParams, class presets | widths for passing (head: keep) | 6.0 m one-way for truck pairs; a bus waits behind a truck parked mid-lane on 7.0 m |
| ComfortSpare 1.0 m | NegParams | a fit with this much spare needs nothing | too low: tight passes at speed; too high: needless slowing |
| HoldGap 6 m | NegParams | the passer's stop short of the yielder's zone | queues longer or tighter than real |
| OppositePenalty 10 s | NegParams | prefers a bay on the own side to waiting opposite | the other side yields more or less often than real |
| TimeRatio 2, FlatGrade 2 %, lighter vehicle on a level tie | NegParams | right-of-way rules 5-7 | who yields differs from local practice |
| ProgressTimeout 30 s, MaxReplans 3, BlockedRecheck 10 s | NegParams | re-plan and Blocked timing | stand-offs last longer or flip sooner |
| Horizon 150 m, twice both stopping distances + 60 m, ReserveHorizon 400 m, the Hz/4 window round the meeting point | NegParams, StartMeetings | when a meeting starts | starts too late (both inside a narrows) or too early |
| Reverse limits 150 m (car) / 100 m (heavy), 300 m in recovery | NegParams | how far a yielder backs up | Blocked where a real driver would reverse further |
| Pass easing <= 12° heading off the lane, none at a standstill | HtsDriver | how the pass line is driven | too stiff or too loose against real lane changes |
| A reversing yielder stands when one of the other side is within 2 s of his approach plus 2 m | Negotiator::Run | stop before the player is beside it | stops too early (slow) or too late (moving beside him) |
| Bay lead-in 8 m before and after a vehicle waiting opposite a passing place | Negotiator::SpotFits, RoomLeft | the passer can swing into the bay and out | short bays offered (stand-offs) or long bays refused (more Blocked) |
| Bay pass at walking pace (the 0.3 m clearance speed) | Negotiator::Run | swing into a passing place round a parked vehicle | slower than real drivers |
| EntryLookahead 40 m, EntryRecheck 0.5 s, the 0.5 s tie | WorldParams | entry reservation | early or late holds at junction entries |
| MeterWindow 30 s | WorldParams | a metered junction's window per arm | throughput and waits at narrow-arm junctions |
| JamRemoveAfter 150 s (out of view only) | WorldParams | removal of a stand-off nobody sees | traffic thins or stands too long out of view |
| Size sanity: half length <= 15 m, half width <= 3 m | MeetingDirector | rejects bad data | none for real vehicles (largest: articulated 18.75 m) |
| Step budget: 2.5 ms a world step (the best of three 100-step batch medians: the machine is shared) with ~317 vehicles; first step 250 ms | Test_StepCost.cpp (a 40 x 40 town of 3.6 m roads, every junction metered) | catches a step that grows with the map instead of the traffic (31 Oct: 20-26 ms in the game from the junction metering, fixed) | a slower machine fails it without a code fault; a cost below the budget can still be too much on a loaded frame |

### Cost of a step (31 Oct 2026, perf regression P1)
The metering decides only for the junctions a heavy vehicle concerns this step (one pass over the heavy vehicles, bucketed by junction) and the ones metering already, in the meters' own order; whether a junction can meter is checked the first time a heavy vehicle comes near it. The passing profiles are found by the exact bits of the two shapes before the text key is built. Behaviour unchanged: all 74 scenario captures byte-identical before/after, 530/530. Real map headless (`Debug_StepProfile`, 325 vehicles, density 2.5, Almora): median 27.1 ms -> 1.42 ms (bae8c4417 before the wiring: 1.0-1.8 ms, same load), first step 5,326 ms -> 62 ms.
