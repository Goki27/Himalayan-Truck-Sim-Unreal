# Traffic right of way on narrow hill roads (Phase 3, 30 Oct 2026)

What decides who makes room when two vehicles meet where they cannot pass, as implemented in `Plugins/HtsTraffic/Source/HtsTrafficCore` (`HtsNegotiation`, `HtsManoeuvre`, `HtsEnvelope`). Directive 29 Oct, Part 3.3-3.5. Every rule is either cited or labelled **game policy**.

Status of each claim: Implemented and Automated tests passed (headless, private copy `HtsDevTraffic`). Not compiled in the engine, not in game, not in a packaged build.

## 1. When there is no meeting at all
Two facing vehicles first check whether they fit side by side over the whole stretch where they can be alongside (`Negotiator::StretchMargin`, carriageway only, no bays):

need(s) = passing width of A + off-tracking of A + passing width of B + off-tracking of B + clearance + edge margin on each side

- **Passing width**: half the width over the mirrors where a mirror meets the other's body (mirror glass lower than the other's roof), else the body (`PassingHalfWidth`). A truck's mirror at 1.85 m passes over a car's 1.53 m roof.
- **Off-tracking**: exact steady-state rigid-body swept band (`SweptOnArc`): rear axle on sqrt(R² − L²), outer front corner and rear-overhang swing. The radius is the tightest within a vehicle length, on the inner lane (centreline radius − width/4).
- **Clearance** between the two: 0.3 m at walking pace (≤ 2 m/s) to 1.0 m at 40 km/h (`PassingClearance`). 1.0 m comes from IRC:73's two-lane 7.0 m road with two 2.5 m vehicles (about 1.0 m between, 0.5 m to each edge); 0.3 m at walking pace is **game policy**. The clearance depends on speed only, never on how long anyone has waited (the old director shrank it to 0.1 m: defect T-01).
- **Edge margin**: 0.15 m from a plain edge, 0.30 m from a drop (**game policy**), plus 0.05 m for the controller's tracking error.

If it fits, both keep hard to their own edge and pass at the speed the spare width allows.

## 2. Each side's options
For each column (the lead and the vehicles close behind it):
- **Refuge ahead**: the nearest stretch it can still stop in (its stopping distance with a 1.5 s alert reaction, **game policy**; the 2.5 s design value of IRC:66 is for unexpected hazards) where the other column gets past it, standing tucked to its own edge (`SpotFits`). Bays count only on its own side; the passer stays on the carriageway, and the narrowest carriageway within the passer's own length is what it has. Spots on a bridge, in a tunnel, on a junction or on a bend of 20 m radius or less are excluded (Motor Vehicles (Driving) Regulations 2017, Reg 22: no stopping on sharp bends, where the road is narrow). The chosen spot is the middle of the part of the refuge with the most room. The passer must be able to stop short of it.
- **Reverse**: the nearest refuge behind, within 150 m for cars and 100 m for heavy vehicles (**game policy** under Reg 18: reversing only as far as needed; 300 m in recovery only). The reverse is simulated with the vehicle's wheelbase, steering lock and steering rate (`PlanReverse`): every point of the outline is checked against the road edges (drop margin on a drop side) and every vehicle behind, on up to eight lines; it must end tucked in far enough to leave the other room. A whole column reversing together is not attempted (known limitation).

## 3. Who makes room: the first rule that decides
1. **Feasibility**: if only one side can make room, it does.
2. **Obstruction**: the side whose own lane is blocked between the two gives way (**game policy**, common practice of the road).
3. **Entered first**: a vehicle already on a stretch where stopping is not allowed (Reg 22: bridge, tunnel, sharp bend) goes on; the other gives way.
4. **No reversing if avoidable**: a side that can make room ahead (no reversing) gives way before one that would have to reverse (Reg 18).
5. **Time**: if one side's manoeuvre takes more than twice as long as the other's (rough time: distance / 5 m/s + 3 s ahead; reverse distance / reverse speed + 5 s), the quicker one makes room (**game policy**; the factor 2 keeps the law where it costs little).
6. **Grade**: on a grade of 2 % or more, the vehicle going downhill gives way: Motor Vehicles (Driving) Regulations 2017, Reg 21(1) ("the downhill driver pulls to the left and stops; the uphill vehicle goes first"), also the Uttarakhand Transport Department's "Do" no. 4. The 2 % threshold for "steep" is **game policy**. Caveat already recorded in `TRAFFIC_SYSTEM.md` §4: the gazette PDF itself was not read.
7. **Level road**: the quicker manoeuvre; if within 10 %, the lighter vehicle gives way (**game policy**).

Not rules: "uphill always", "larger always reverses", "tie goes to the climber". Scenario 5 (the climbing car gives way to a truck on a hairpin), scenario 8 (the bus with a bay just ahead gives way to a car) and scenario 11 (the downhill truck cannot reverse through a village hairpin, so the climbing car does) show the law being overruled by feasibility and refuge position.

## 4. Execution, verification, recovery
States per vehicle (`NegState`): Drive, Hold (stop short of the yielder's zone, never on a no-stopping stretch), PullIn, Reverse, Refuge, Pass, Recover, Blocked. A yielder counts as parked only when the passer actually gets by where it stands (`RoomLeft`, from its real outline), not when it is near its target. Clearance between the columns is measured every tick.
- A yielder that stopped past its spot (it could not stop in time: snow, a descent) or at it without leaving room is re-planned at once.
- No progress for 30 s: re-plan; the side already making room keeps doing so while it still can (latched: no flip-flop).
- No feasible manoeuvre: **Blocked**, every vehicle stands, the reason of each side is logged, re-checked every 10 s with the recovery reversing limit. Nobody is respawned, nobody drives through anybody (the old Respawn and PhaseThrough: defects T-02, T-03).
- The meeting starts when both see each other over the terrain (`Corridor::CanSee`) or are within 10 m (hearing the horn on a fully blind bend), at a distance of at least twice both stopping distances + 60 m (**game policy**, so a refuge can still be reached on snow).

## 5. Speed (no multipliers)
Speed comes from physics only (`HtsEnvelope`): curve speed from the lateral friction a driver uses, min(0.15 (IRC:73 design side friction), half the grip (friction circle), half the static rollover threshold); stopping distance with grade, grip, brake hardware sized for the gross mass, 2.5 s reaction (IRC:66); on a single lane (carriageway under 5.5 m) the sight must cover twice the stopping distance (IRC:52 hill roads); planned stops at 3.4 m/s² (AASHTO). Night, fog and rain act through sight and grip, not through factors.

## 6. Evidence
`Plugins/HtsTraffic/Tests`: Test_Envelope (12), Test_Manoeuvre (13), Test_Negotiation (7), Test_Scenarios (the 20 scenarios of Part 10.2, each with positions, headings, road width, envelopes, minimum clearance, transitions, yielder, reverse feasibility, collisions, outcome; CSV + text with `HTS_SCENARIO_OUT`), Test_ScenarioFuzz (random real-width roads: no contact, nothing off the road, no flip-flop). Run: `run_tests.bat --filter Scenario`.

## 7. Known limitations
- Column reverse (several vehicles backing up together) is not attempted; such a meeting ends Blocked if nothing else works.
- Reverse feasibility means one continuous reverse along one of eight lines; shunting (multi-point) manoeuvres are not attempted.
- Superelevation is not in the data: taken as zero.
- Test roads are synthetic at real widths; the 1:1 Almora corridor and its terrain line of sight are not used yet.
- The negotiation is not yet wired into `TrafficWorld` / `HtsDriver` (the old `MeetingDirector` with Respawn and PhaseThrough is still the game's path).
