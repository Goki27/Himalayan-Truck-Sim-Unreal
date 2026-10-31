# Traffic Phase 3: old tests changed and retired (30 Oct 2026)

Head rulings: keep the 474-test baseline list apart, record every changed or retired test with its name, the reason and whether it encoded defective behaviour; change a test only where the new behaviour is physically right, otherwise fix the code.

Suite now: 507 tests, all pass (`run_tests.bat`). Baseline 474: 446 kept (13 of them changed), 28 retired. New: 53 in commit (a) (envelopes, manoeuvre, negotiation, 20 scenarios, scenario fuzz) and 8 here.

## Fixed in the code, not in the test (they failed after the wiring and pass unchanged)
MeetingRobust_ALeadThatLeavesIsReplacedByTheNextOfItsColumn (a member that leaves hands the lead to the next of its column), MeetingRobust_EmptyAndSingleParticipants (road -1 is ignored, not counted bad), MeetingRobust_InsaneParticipantsAreSkippedAndCounted (negative or absurd sizes are bad data), MeetingRobust_PlacesVanishAndReturn (a streamed-out road forgets its meetings; one id counter for all roads), Hill_TheOneAlreadyOnTheBridgeGoesFirstAndATieGoesToTheClimber and Hill_NobodyEntersASingleLaneBridge... (section reservation in sight), Motion_* (pass line driven, not slid; the driver's first-brain meeting rules off), Player_TheHalvesKeepEveryHairpinMeetingSafe (the truck's own shape for the meetings), Hill_TwoPushersFallBackToTheLawAndNeverLock, the World soaks (heavy-only metering made deadlock-free, entry tie-break, abort beside a standing vehicle).

## Changed (13)
| Test | Change | Reason | Encoded a defect? |
|---|---|---|---|
| MeetingRobust_AbsurdParametersNeverHangOrCrash | absurd parameters ported to NegParams (31 Oct: the never-hang bound is 200 s under the address sanitizer, 20 s otherwise) | the old director's parameters are retired | no, intent kept |
| World_AVehicleAboutToComeOutOfTheSideRoadIsSeenOnTheMainRoad | hatchback starts 8 m from the end, not 11 m | "committed" is measured to the line; from 11 m it can still stop (needs 5.9 m) | partly: the old commitment counted a vehicle that could stop |
| Meeting_C12_OncomingBeyondHorizon_NoMeeting | a lay-by at the meeting point | with no refuge anywhere the section reservation rightly starts the meeting early; the lay-by keeps the case it is about | no |
| Hill_NobodyEntersASingleLaneBridgeWhileTheOtherIsComingThroughIt | B's wait counted as WaitAtBend or the director's YieldWait | the director now holds B at the mouth (s 613) | no |
| Hill_AnOncomingDriverSlowsAndKeepsLeftWhenThePlayerHonksBeforeABlindBend | "slowed by 1.5 m/s" -> "never faster" | the director holds him for the truck with or without the horn (slowest 0 both); on 7.0 m the bend's own speed is below the horn's | partly: the horn's slowing was a speed multiplier |
| Hill_ALongVehicleWaitsItsOwnLengthFurtherBackFromAHairpin | upper bound 7 m -> 20 m (lower bound kept) | the coach waits where the meeting puts it (12 m further back than the car), outside the no-stopping approach | no |
| Hill_ALorryYieldingToTheStandingPlayerKeepsItsWheelsOnTheRoad | lorry spawned before the truck stops; the open-verge run now must also stay on the road | nothing is spawned into a stretch reserved against the player; the meetings never use the verge, so the old defect cannot recur | the first check recorded a defect on purpose |
| Hill_ThePlayerParkedInTheOnlyPassingPlaceIsNeverHitAndTheMeetingStillEnds | ends, or is reported Blocked | the near bay is taken by the truck, the far one is out of reach; no squeeze, no phase-through | yes: the old end relied on squeeze/phase-through |
| Player_TheHairpinRuleStillLetsTrafficPassWhereThereIsRoom | the bus needs 7.5 m (half width 3.75 added) | with the design margins the bus misses the truck parked mid-lane on 7.0 m R60 by 0.07 m (RoomLeft) | yes: the old squeeze passed at a smaller clearance |
| DriverFuzz_NarrowRoadsNoCollisionsAndEverybodyGetsThrough | unpassed pairs allowed only in negotiator-Blocked meetings (counted, 124 in 50 runs) | no verge, no phase-through: Blocked is ended by removal out of view | yes: "everybody gets through" relied on the verge squeeze |
| World_TwoTrucksHeadOnOnAShortSingleLaneLinkDoNotStandForEver | policy: out of view one removed (logged); in view nobody pops out, no phase-through, no contact | phase-through and the jam phantom are retired (head decision) | yes: a truck drove through the other in view |
| Spawn_AHighwayAheadFillsBeyondTheViewConesReach | checks spawns placed ahead (37 vs 0) and ahead > 1.5 x the cone-to-horizon run | the mean ahead moves with how traffic drives (2.73 -> 1.8-2.4) with the same 154/155 spawns | no, intent kept |
| Meeting harness (MeetingSim.h), 10 kept cases | a plan's stop line is where the FRONT stops | the negotiator's contract (the driver had the same bug, fixed) | yes |
| Meeting_C18_DecisionDoesNotFlipWhileTheyManoeuvre | its passing places 40 m -> 60 m (31 Oct) | with the 8 m swing-in lead-in a 40 m place without tapers is too short for a bus to pass a truck waiting opposite it, so the meeting was Blocked; the case is about the decision not flipping | no |

## Retired (28; head approval 30 Oct 2026: each MeetingSim case names the scenario that covers it, or NOT COVERED: those get a new scenario later)
Why the MeetingSim cases go: the harness is a toy kinematic (sideways at a fixed 1.2 m/s at any speed, no lane keeping without a plan, box overlap); it cannot carry out the negotiator's plans. Where a case asked for retired behaviour (verge squeeze T-01, stage escalation T-01, respawn T-02, phase-through T-03) the behaviour is gone on purpose.

| Retired case | Situation | Covered by |
|---|---|---|
| Meeting_C01 LayByBetweenThem_DownhillCarPullsInClimberPasses | lay-by between two cars, one pulls in, the other passes | Scenario01_CarMeetsCarOnASingleLane, Scenario21_WaitOppositeAPassingPlace |
| Meeting_C02 LayByOnlyBehindDownhillCar_ItReverses | the only refuge is behind one car: it reverses to it | Scenario10_SafeReversing, Scenario09_NoBay |
| Meeting_C04 ColumnOfThree_OneIntoShortBayTwoIntoLongOne | a column split between a short and a long bay | Scenario22_AColumnSplitsBetweenAShortAndALongPassingPlace (31 Oct) |
| Meeting_C05 SqueezeOntoVerge_SideWithGroundGoesOntoDirt | squeeze onto the verge | NOT COVERED: behaviour retired (verges never used; shoulder use after the DEM edge kinds) |
| Meeting_C06 OnlyVergeIsCliffSide_NeverUsedNobodySqueezes | never onto a cliff-side verge | NOT COVERED (holds by construction: the corridor never uses verges) |
| Meeting_C07 TruckVsBus_DownhillSideYields | truck and bus on a grade, the downhill one yields | Scenario04_BusMeetsTruckOnAGrade |
| Meeting_C08 PlayerClimbingLeads_AiDownhillReverses | the player climbs, the AI coming down reverses | Scenario23_ThePlayerDrivesOnTheAICarBacksUpToItsPassingPlace (31 Oct) |
| Meeting_C09 PlayerDownhillNotMoving_AiHoldsHonksAsksThenGivesWay | the player stands, the AI asks him to back up, then gives way | Scenario24_ThePlayerStandsTheAICarMakesRoomAndWaitsForHim (the hint asking the player to back up: PlayerReverse, next) (31 Oct) |
| Meeting_C10 Watchdog_BothWaiting_Stage3AtOnce_CrawlGetsThemThrough | both wait, nothing works | Scenario15_DeadlockRecovery (Blocked, re-check, recovery reverse; the crawl is retired) |
| Meeting_C11 NothingWorksFor90s_UnseenColumnRespawns | an unsolvable meeting out of view | NOT COVERED by a scenario: respawn retired; the world's removal out of view is tested by World_TwoTrucksHeadOnOnAShortSingleLaneLinkDoNotStandForEver |
| Meeting_C14 TwoMeetingsAtOnce_BothResolve | two meetings on one road at once | Scenario25_TwoMeetingsOnOneRoadAtOnceBothEnd (31 Oct) |
| Meeting_C17 TwoLaneRoad_BothPassNoSqueezeNoCap | a two-lane road: both pass, nobody stops | Scenario02_CarMeetsRigidTruck (and OneWayArms_IrcTwoLaneRoadNeverEngagesTheMetering) |
| Meeting_C19 BayShorterThanTruck_Rejected | a bay shorter than the truck is not a refuge | Scenario26_APassingPlaceShorterThanTheTruckIsNoRefugeForIt (31 Oct) |
| Meeting_C21 BikeMeetsTruckOnSingleLane_Squeeze | a bike squeezes past a truck | NOT COVERED: behaviour retired (squeeze, T-01) |
| Meeting_C22 LineReversesLastVehicleFirst | a column reverses, last vehicle first | Scenario27_AColumnBacksUpLastVehicleFirst (31 Oct) |
| Meeting_C25 YielderParksOnRoadNeverOnCliffVerge | the yielder parks on the road, never on a cliff verge | NOT COVERED (holds by construction) |
| Meeting_C26 ThirdVehicleBehindBlocksReversing | a vehicle behind the yielder blocks its reverse | Scenario28_AVehicleBehindTheYielderBlocksItsReverse (31 Oct) |
| Meeting_C27 YielderCannotMove_After15sOtherSideGivesWay | the yielder cannot move: the other side makes room | Scenario15_DeadlockRecovery (re-plan after no progress) |
| Meeting_C29 PlayerSqueezesPastReversingYielder_NeverBacksUpBesideHim | the player squeezes past a reversing yielder: it never backs up beside him | Scenario29_ABusNeverBacksUpBesideThePlayer (new rule: a reversing yielder stands while one of the other side is beside it or about to be) (31 Oct) |
| Meeting_C30 PlayerPullsOverAndStops_ReversingBusStopsAndPasses | the player pulls over and stops: the bus passes him | Scenario30_ThePlayerPullsInAndStopsTheBusPassesHim (new: yielders parked for a player who stops aside re-plan at once, rule 0) (31 Oct) |
| Meeting_C31 RoomWhereTheyMeet_NarrowStretchFurtherBack_NobodyYields | room where they meet, a narrow stretch further back: nobody yields | Scenario31_RoomWhereTheyMeetANarrowStretchBehindNobodyYields (changed expectation: the lighter car waits briefly in the wide part; nobody backs up) (31 Oct) |
| Meeting_C32 StandOffInView_After60s_OneColumnGoesThrough | a stand-off in view | NOT COVERED by a scenario: phase-through retired; the policy is tested by World_TwoTrucksHeadOn... |
| MeetingFuzz_NeverACollision, MeetingFuzz_ManySeedsShortRuns | random meetings in the same harness | ScenarioFuzz_NoContactNoEdgeNoFlipFlop (real kinematics, outlines), DriverFuzz (real drivers) |
| Hill_ACourteousCarWaves..., Hill_ACourteousDriverYields...Flashes, Hill_ADriverWhoDoesNotGiveWayPushes..., Hill_APusherAgainstAStoppedPlayer... | personality overrides of the documented right of way (T-06); the horn and flash as signals stay | approved (T-06) |

All ten NOT COVERED situations got their scenario on 31 Oct 2026 (Scenario22-31, real widths; the harness drives the player by script, never commanded).

## Design-value risk (head, 30 Oct 2026)
Player_TheHairpinRuleStillLetsTrafficPassWhereThereIsRoom: with the current margins (mirrors +0.2 m, 0.3 m walking clearance, 0.2 m edges) a 2.6 m bus misses passing a 2.5 m truck parked mid-lane on a 7.0 m R60 bend by 0.07 m, so on 7.0 m IRC roads players will see buses wait behind parked trucks. Accepted as the result of the margins, not changed; the producer judges it on the corridor drive.

## Known limitations (open failures, not part of the default-seed suite)
The DriverFuzz and ScenarioFuzz numbers are after the last negotiator fix (the bay-pass line). The World items were measured before it and will be checked again.
- DriverFuzz_NarrowRoads: the stalls (1-3 pairs standing in latched re-plans on seeds 1-5 and 4242) are FIXED 31 Oct: a passing place on the passer's side counts as a refuge only with 8 m to swing in before the waiting vehicle and 8 m after it (NegBayLeadIn); 0 unpassed pairs and 0 contacts on all 10 seeds (more pairs end Blocked instead, honestly: those places are too short).
- Seed 5, run 35: one contact (a bike moved over into a truck still half in a passing place): FIXED 31 Oct (HtsDriver: nobody moves sideways into a body beside it), regression DriverFuzz_Seed5Run35ABikeAndATruckRejoiningFromOneBayNeverTouch; DriverFuzz seeds 1-6: 0 contacts.
- World_RandomisedRuns fails at seeds 2, 5, 7, 8 and 99 (a vehicle stuck about 150 s, e.g. two T junctions 3 m apart, sub-seed 9161) and World_ManyKeptDeadEnds at seeds 1, 4, 6 and 4242 (worst stand over 90 s); 0 contacts. Identical on the committed code before the last fixes (checked 31 Oct), so not from them; open.
- World_SoakTwoJunctions at seed 4242: throughput 89-91 (limit 100), also failing with the old code.
- World_TwoTrucksHeadOn on a 2.2 m link (narrower than the trucks): junction priority and the entry reservation hold each other at one junction; out of view it ends by a removal, in view they stand.
- The old code also failed one test at each of seeds 7, 99 and 4242.

## New (8, then 31 Oct: 14 more: the 10 scenarios 22-31, the two P1 tests, Scenario32_ThePlayerIsAskedToBackUpAndTheMeetingEnds and MeetingDirector_ThePlayerHintSaysWhereToBackUp (both red without the hint))
OneWayArms_FourWayJunctionAtFullLoadDrains, OneWayArms_TwoJunctionsOnAShortLinkDrain, OneWayArms_IrcTwoLaneRoadNeverEngagesTheMetering, Negotiation_APlayerParkedWithRoomBesideHimIsTheRefuge (red before: the car reversed), Player_TheBodyKeepsTheTrucksOwnShapeForTheMeetings, Scenario21_WaitOppositeAPassingPlace (red before: oscillation PullIn/Reverse, 136 m reversed), Hill_APassGivenUpBesideAVehicleThatThenStandsIsNotHeldBesideItForEver (the soak is its real reproduction), Debug_HairpinRun (debug aid, runs only with --set hairpin=1).

## New 31 Oct (perf regression P1)
StepCost_A317VehicleTownStepsWithinItsBudget (Test_StepCost.cpp): ~317 vehicles in a 40 x 40 town of 3.6 m roads (1,600 metered junctions); the best of three 100-step batch medians <= 2.5 ms and the first step <= 250 ms, both design values (TRAFFIC_RIGHT_OF_WAY.md section 9). Red before the fix (median 4.48 ms, first step 1,240 ms), green after (1.0-1.1 ms, 50-70 ms). No timing check under the address sanitizer. No existing test changed; all 74 scenario captures byte-identical before and after.

## New 31 Oct (traffic on the 1:1 corridor, head order)
Test_GraphV2.cpp, 24 tests. The synthetic ones (GraphV2_*) build small graph v2 texts. The Corridor_* ones read the real corridor files beside the project (Data/Map/AlmoraRanikhet: graph_v2.json, terrain.json and hairpins.csv of road's ar_square_level17) and fail loudly when the files are missing. One Json test was added, Json_MixedArraysOnlyWhenAsked.
- The reader (HtsGraphV2.h/.cpp):
  - Cuts the ways at the nodes they share, and makes junctions, joints and connectors.
  - Uses the level frame of terrain.json, and lanes = min(hw, ml, mr).
  - Takes class, lanes and speed from the world builder's own tables.
  - What lies beyond the edge comes from the edge kinds, and drops from gl / gr.
  - Sight distance is a geometric proxy (design values).
  - The result passes through WriteRoadGraph and LoadRoadGraph, so the v1 checks apply unchanged.
  - Red first: every test failed on the stub. The first real-file run then found two issues:
    - Mixed JSON arrays in the edge runs. The fix is ParseOptions::bAllowMixedArrays, off by default, so road_graph.json stays strict.
    - Stations repeated 1 mm apart where two pieces of a way join. These are merged, and the narrower mesh edge is kept.
- The world (HtsWorld):
  - CanClimb: a vehicle type is kept off a road whose steepest grade it cannot climb or hold. This uses HtsEnvelope ClimbSpeed and BrakingDecel at mu 0.8, and covers the corridor's 79 % service link.
  - Spawn rule by class: no heavy vehicle on TRK roads (service roads, tracks). Design value.
  - In SpawnRandom, a refused type is drawn again (up to 8 times). PickConnector prefers climbable exits while one is open.
  - No other test changed.
- Corridor numbers: 641 ways become 1,061 roads, 448 junctions, 225 joints, 3,146 connectors and 26 components, in 2.0-2.3 s. 567 of the 641 ways are narrower than 5.4 m. 0 errors and 3 warnings: steep grades at the starts of three short pieces, including a 14 m jump in 4 m on trunk way 37827305 near the north-west edge of the map (road data).
- Corridor_StepCostWithinItsBudget (best of 3 runs of 300 steps, at the route start):

  | Density | Vehicles | Median step | First step |
  |---|---|---|---|
  | 1.5 (the game's DefaultGame.ini, High profile) | 316 | 1.07 ms | 156 ms |
  | 2.5 | 326 | 1.39 ms | 199 ms |

  Budget: 2.5 ms (best 100-step batch median) and a 600 ms first step, design values. The first step builds the passing profiles of the long arms the prefilled heavy vehicles stand on: 184 of 195 ms are in the guard phase. It is a one-time hitch on the traffic worker at map start. Under full-suite load the median read 2.78 ms (alone 1.07-1.5), so the test takes batch medians.
- Corridor_ATruckAndABusMeetAtEachRouteHairpin: a Goods truck and a Hill bus meet at each of road's 39 route hairpins, both ways round (78 scenes).
  - 76 are placed. Hairpin 38 is 2 m from a junction with no place for the harness.
  - 0 contacts. 56 scenes get through within 240 s; 16 needed reversing.
  - 20 end with both vehicles Blocked. 19 of them are on the 7 m trunk (ways 357309439, 357342492, 357342517, 581344973), plus hairpin 0 (3.75 m secondary).
  - Cause: the pass rule counts mirrors over both edges, edge margins of 0.15-0.2 m, 0.3 m clearance and no shoulder. With these it finds no passing place on any bend under about 35-70 m radius, and no reverse that keeps the margins. The policy never reduces margins, and the start check refuses a bus whose box already overhangs the edge on a 14 m bend.
  - This extends the head's accepted design-value risk of 30 Oct (buses wait behind trucks on 7 m roads) to a permanent stand-off between two moving vehicles. It needs the head's decision; options are in the 31 Oct report.
  - The test holds 0 contacts as a hard check and the through-count as a ratchet (>= 56).

## New 31 Oct, later (the deadlock breaker, head decision: "a permanent stand-off is never acceptable")
- Reg 21(1) was read in the India Code text: on mountain and steep roads too narrow for vehicles to cross freely, the downhill driver stops on the left and lets the uphill vehicle pass first. Reversing is game policy. See TRAFFIC_RIGHT_OF_WAY.md §3 rule 6 and §4.
- **Changed expectation:** Scenario15 (b), "15b_deadlock_impossible". The refuges are 390 m behind each truck, beyond the 300 m recovery limit. Before, the meeting stayed Blocked for ever and the test required that. Now the breaker sends exactly one truck back the 390 m: both arrive, nobody flip-flops, 0 contacts. This is the only scenario capture of the 74 that changed. The others are byte-identical.
- **Changed expectation:** Corridor_ATruckAndABusMeetAtEachRouteHairpin.
  - Every placed scene must end with both through within 420 s, with 0 contacts. The 420 s is a design value: the slowest scene, 329 s, is a bus backing about 150 m at walking pace.
  - The exception is hairpin 0. Way 120106737 is 3.75 m wide and a sidehill (drops and walls, or open ground of 20-40 % slope, on both sides) with no passing place for 1.4 km, so two heavy vehicles face to face there have nowhere to go.
  - The game never lets that meeting happen. The new test Corridor_TheEntryRuleKeepsASecondHeavyOffTheHairpin0Road shows that no bus is put on that road facing a truck anywhere.
  - Result: 74 of 76 through (before: 56), 0 contacts. The old ratchet (>= 56) is gone.
- **New tests:**
  - Manoeuvre_AnOverhangingStartIsNoPlanUnlessTheBreakerAllowsIt: of 26 overhanging offsets on a 14 m bend, the breaker backs out from 9. The rest swing out more than the allowance while backing, and on a straight it never works.
  - Manoeuvre_ABreakerReverseMayBackAwayFromAVehicleItAlreadyTouchesTheGapOf.
  - Corridor_TheEntryRuleKeepsASecondHeavyOffTheHairpin0Road.
  - Corridor_TheEntryRuleHoldsAgainstThePlayerOnTheHairpin0Road (head, 31 Oct): with the player's truck on that stretch, standing and then driving, no bus is spawned on it facing him (0 of 34 places), and a bus planned in from the far junction is held there for 90 s and never enters. It passed on the first run; switching the entry reservation off makes all four of its checks fail.
- **Found by the suite and fixed on the way:**
  - The breaker overrode the player's back-up hint. Scenario32 now passes again; breaker meetings skip a pending player hint.
  - With every timeout at 0, the breaker re-planned every step (MeetingRobust_AbsurdParameters took 52 s). It now re-plans at most every 2 s, and the reverse search is 400 m instead of 1,500 m.
  - Creeping both vehicles past at once spoiled the 5-minute hill soak (Motion_FiveMinutes: creeping frames, off-line p99 0.82 m). Now only the smaller creeps, at 1 m/s, on its own line: off-line p99 0.21 m.
  - A trial that let breaker meetings use open verges (from the DEM slope) gave contacts and a DriverFuzz stall. It was removed and nothing of it remains.
