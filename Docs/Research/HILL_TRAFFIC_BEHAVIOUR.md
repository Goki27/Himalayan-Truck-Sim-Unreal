# Hill-road traffic behaviour: what real drivers do on Uttarakhand roads, and what the core does today (2026-10-26)

Producer's words (2026-10-26): "we want the best traffic behaviour which is real life and in hills, like giving space to someone who is coming upward and stopping for them, sometimes some weird driver doesn't stop, responding to horn, things like this; keep in mind all the things."

This file is the research list and the audit of `Plugins/HtsTraffic` (core `HtsTrafficCore`) against it. Section 3 is the plan that follows from the audit; the code and tests are described in `Docs/TRAFFIC_SYSTEM.md` section 13.1 and `Docs/DECISIONS.md` (2026-10-26).

## 0. Evidence tags and limits

This laptop has no network, so no new web page was read for this file. Every fact below is tagged with where it comes from:
- **[LAW]** the Motor Vehicles (Driving) Regulations 2017 and the Uttarakhand Transport Department "Dos and Don'ts", as read on 2026-10-21 (`D:\HimalayanTruckSim_UE\scratch\traffic_research\india_hill_traffic_facts.md`, confidence HIGH there; the gazette PDF itself could not be read, so legal text is to be checked against the gazette before it is quoted to players).
- **[IRC]** IRC:64-1990 and IRC:73 texts, read the same day (HIGH).
- **[OBS]** observations from forums, blogs and news read the same day (LOW to MED in the notes): plausible practice, not law.
- **[VOICE]** what players of other games complained about or asked for (`Docs/TRAFFIC_SYSTEM.md` section 3 and appendix A).
- **[K]** common knowledge of Indian hill driving from memory, with no source retrieved. Not presented as fact; it is written here so that a later research pass can confirm or strike it. Nothing is built on a [K] item alone unless it is also harmless if wrong.
- **[C]** read in the code of the core on 2026-10-26 (file and function named).

Status of the audit: **done** = built and tested; **partly** = exists but with a real gap named; **missing** = not built.

## 1. How real drivers behave on Uttarakhand / Himalayan hill roads

### 1.1 Priority on narrow roads

| # | Behaviour | Evidence |
|---|---|---|
| 1 | On a mountain road too narrow to pass freely, the **downhill** driver pulls to the **left** and stops; the **uphill** vehicle goes first. No exception for heavy vehicles in the law. | [LAW] Reg 21(1); Uttarakhand "Do" no. 4 |
| 2 | The reason drivers give: restarting on a climb is the harder case, for a loaded truck above all. | [OBS] (a Ladakh road-culture article seen only in a search summary); [K] |
| 3 | In practice a car, jeep or bike meeting a loaded bus or truck often pulls over **whichever way it is going**; the big vehicle is waved through. | [OBS] LOW (satirical "size order", forum anecdotes); [K] widely reported |
| 4 | The vehicle nearer a lay-by, a wide bend or a junction mouth yields; the shorter queue yields. | [OBS] PLAUSIBLE, in the 2026-10-21 notes as rule L3 |
| 5 | Reversing to a passing place is a last resort; the law allows reversing only for a short distance to turn round, and keeps everybody clear of a reversing vehicle. In practice the lighter vehicle, or the last vehicle of a column, backs up tens of metres. | [LAW] Reg 18, 4(8); practice UNVERIFIED in the notes; [K] |
| 6 | Passing places on single-lane hill roads: 2-3 per km, about 3.75 m wide and 30 m long with tapers; our network is tighter than the real one (1:19, 1:10). | [IRC] IRC:73 6.2.3; `TRAFFIC_SYSTEM.md` 4.3 |
| 7 | Hairpins: design speed 20 km/h, inner radius 14 m; a bus or truck swings over the whole apex, so the other vehicle waits before the bend. | [IRC] IRC:73 10.6; [K] |
| 8 | A driver does not enter a single-lane bridge, culvert or a long single-lane stretch while a vehicle is coming through it; the one already on it goes first, else the nearer one, else uphill. | [LAW] Reg 14(5) forbids overtaking on a narrow culvert; the waiting itself is [K] |

### 1.2 Horn and lights

| # | Behaviour | Evidence |
|---|---|---|
| 9 | Sound the horn before blind bends and hairpins; "Compulsory Sound Horn" signs mark sharp hill curves; buses, trucks and jeeps honk most. | [LAW] Transport Dept "Do" no. 12; sign set; [OBS] |
| 10 | Needless, continuous or multi-tone horns are forbidden; silence zones. The horn is "a verb": one short blast says "I am here", a double toot before passing, a long lean when blocked. | [LAW] Reg 23; [VOICE] finding 19; [K] |
| 11 | A driver who wants to pass announces with a short horn or a headlight flash outside towns and goes only after a go-ahead or an empty road; the overtaken vehicle must not speed up. | [LAW] Reg 14(8),(9) |
| 12 | The vehicle ahead invites a pass with the **left** indicator or a hand wave (a right indicator means "do not pass"); flashing at oncoming traffic reads as "I am coming through". | [LAW] Reg 14(7) forbids the right-indicator go-ahead; [OBS] forum "Overtaking 101" LOW; [K] |
| 13 | At night: dip for oncoming traffic; a flash of the headlights before a blind bend or at a narrows means "I am here / I am coming"; a flash from a parked vehicle means "after you". | [LAW] Reg 31 (dip); the flash meanings are [OBS] LOW and [K] |
| 14 | Honking back at a horn: an impatient driver answers a horn with his own; a courteous one gives side and a left indicator. | [K]; [VOICE] finding 6 (reactions must be bounded and legible) |
| 15 | "Horn OK Please" / "Blow Horn" on truck tails: the follower honks before passing a truck that has no mirrors. | [OBS] Wikipedia MED |

### 1.3 Courtesy, impatience and the weird driver

| # | Behaviour | Evidence |
|---|---|---|
| 16 | Local drivers are disciplined on their own roads; outside-plate cars (DL, HR, UP, PB) speed and take risks; private "Express" buses are fast. | [OBS] forum 2012 LOW |
| 17 | Some drivers simply do not stop: they push into a narrows against priority, lean on the horn and expect the other to back up; the other usually does. | [K]; the producer's own words ("sometimes some weird driver doesn't stop") |
| 18 | Tailgating behind a slow vehicle, with the horn, until a straight opens; then a pass with little sight. | [OBS] overtaking anecdotes; [VOICE] finding 21 (12+ sources on overtaking on bends in ETS2) |
| 19 | Over 95 % of mountain accidents in Kumaon are attributed to over-speeding (police figure as cited in the media); the state's crash severity is 62 deaths per 100 crashes (2024). | [OBS] MED; transport.uk.gov.in HIGH |
| 20 | Two-wheelers filter past queues (legal only on signed 40 km/h urban roads; common everywhere). | [LAW] Reg 33; practice [OBS]/[K] |

### 1.4 Columns, bridges, closures, weather, villages

| # | Behaviour | Evidence |
|---|---|---|
| 21 | A loaded truck crawls at 12-20 km/h on 6-10 % grades; a column of 10-30 vehicles forms behind it at 1.5-3 s headways and stays there until a straight with 165-235 m of sight. | [IRC] IRC:73 sight table; physics in the notes (PLAUSIBLE) |
| 22 | Heavy vehicles engine-brake down at 20-30 km/h in a low gear. | [OBS] Mumbai-Pune ghat analogue MED |
| 23 | Gates on congested single corridors: one direction at a time, about 30 minutes each way; 90 minutes to clear after each hold; army convoys move as a block with other traffic held. | [OBS] 2026 news MED/HIGH; The Wire interview MED |
| 24 | Landslides close more than 100 state roads at once in the monsoon; small slides clear in 0.5-6 h; diversions where a bypass exists. | [OBS] newsonair 2025 MED; durations PLAUSIBLE |
| 25 | Fog, rain, snow: slow to stop within the range of sight; low beams; follow the left edge; no hazard lamps while moving. | [LAW] Reg 16(2), 31(5); Uttarakhand Traffic Police page HIGH |
| 26 | Dust from unmade shoulders and from a vehicle ahead in the dry season. | [K] (visual, not a driving rule) |
| 27 | Villages: 25 km/h where people walk on a carriageway with no footpath; cows and buffalo keep moving forward, dogs and monkeys may back up; stop for animals crossing. | [LAW] Reg 16(5), 25; Uttarakhand Traffic Police HIGH |
| 28 | Shared taxis and jeeps stop anywhere a passenger waves: a short roadside stop with hazards, the queue behind goes round or waits. | [OBS] shared jeeps as the village backbone MED; the stopping habit [K] |
| 29 | Hill driving windows: 05:00-19:00 (official list) or 04:00-22:00 (advisory); trucks are a night population in the Char Dham core. | [OBS] conflicting sources, MED |
| 30 | The player's truck is a road user like every other: every driver reads its position, speed, indicators, horn, flash and hazards, and every reaction is the same for the same cause. | [VOICE] findings 1, 2, 6; producer rule D43 |

## 2. Audit: what the core does today

Read in the code on 2026-10-26 [C]: `HtsDriver.cpp` (the single-driver rules), `HtsMeetingDirector.cpp` (two columns on a narrow road), `HtsVehicle.cpp` (personalities), `HtsWorld.cpp` (closures, convoys, jam rules), the test files under `Plugins/HtsTraffic/Tests`.

| # | Behaviour (section 1) | Status | What exists [C] | The gap |
|---|---|---|---|---|
| 1 | Downhill gives way to uphill | **done** | `Driver::ShouldYield` (grade over 30 m, bUphillRightOfWay) and `MeetingDirector::Priority` (grade of both leads); tests `Driver_ShouldYieldGivesUphillPriorityOnAGrade`, the 31 meeting cases | - |
| 1 | ... with a believable look (slow early, pull in, stop, wait, go) | **partly** | `StartYield` picks the first wide spot ahead within half the gap, `YieldToSpot` caps at 6 m/s and brakes to the spot by the following law, `EdgeD` pulls to the edge, `YieldWait` stands, the start delay before pulling away; the director's `PullAhead`/`Wait`/`Pass` roles do the same for columns | nothing visible says "after you" when the yielder is parked (no headlight flash, no event); the indicator only follows a lateral move of more than 0.5 m |
| 5 | Reversing when no passing place is near | **done** | `StartYield` reverses up to 80 m (400 m in a stand-off); `Assign(bBackward)` reverses a whole column last vehicle first; `MaxReverse` 400 m, five times that at stage 3 | legally weak in real life (Reg 18) but the only way out on our 5.4 m roads; keep |
| 1,5 | Never a deadlock | **partly** | escalation ladder (honk, tighter, swap, crawl, respawn out of sight, phase through in view), watchdog "A waits for B", jam rules of the world | **D47 open**: on a stretch with no passing place and barely enough width, 39 of 60 fuzz runs of `D47_Fuzz_...` end in a contact; root cause named as `SpotFits` vs `PassLine` (see DECISIONS 2026-10-24) |
| 2 | Loaded truck hates stopping on a climb | **done** | `YieldPlans`: cost x 1.5 for a heavy lead on a climb; `ShouldYield` is grade-first | - |
| 3 | A car waves a downhill bus through | **missing** | `Priority` and `ShouldYield` are grade-first with no size exception; size only breaks a flat tie | build: a deference trait by personality (courtesy) and vehicle kind; the director's `Why` says so |
| 4 | Nearer lay-by / shorter queue yields | **done** | the director compares the cost of every option (metres driven, reverse cost x 3) and the priority side only moves when the other is 3x dearer plus a band | - |
| 6 | Passing places | **done** | `PassingPlaces` from lay-bys, shoulders, verges, never the cliff side; the graph carries bays and verges | - |
| 7 | Wait before a hairpin for a big vehicle | **done** | `HairpinAhead` + `WaitAtBend`: whoever is nearer the bend goes, tie: the one coming down waits; `Driver_TwoBigTrucksMeetingAtAHairpinNeverTouchAndNeitherWaitsForever` | - |
| 8 | Wait at the entry of a single-lane bridge or stretch | **missing** | the director starts a meeting only within 120 m bumper to bumper (`MeetingParams::Horizon`); on a 150 m single-lane bridge both enter and one reverses; no look-ahead over a narrows | build: a narrows rule like the hairpin rule (the one already inside goes, else the nearer, else uphill) |
| 9 | Horn before blind bends | **done** | once per bend when sight < 35 m and the bend is tighter than 25 m, by `Personality::HornAtBends`; a shared horn budget (`HornSlot`) | the engine module does not play `DriverEvent`s at all (see section 4) |
| 10 | Horn discipline | **done** | `Driver::Honk`: one honk per situation, the next after 8-25 s by impatience, at most two (bends excepted), 2.5 s cooldown | - |
| 11 | Announce a pass with a short horn | **done** | `TryOvertake`: 15 % chance of a "horn OK please" toot | - |
| 12 | Invite a pass with the left indicator | **missing** | `Indicator` is derived only from a lateral move of more than 0.5 m | build: a courteous slow driver with a follower shows the left indicator and eases left (reuses the courtesy move) |
| 13 | Night flash before a bend, "after you" flash, "I am coming" flash | **missing** | `DriverEvent::Kind` has only Honk and DoubleHonk | build: `Flash` events with a situation ("bend", "giveway", "coming") |
| 14 | Reaction to the player's horn or flash | **partly** | courtesy: a same-direction driver within 70 m ahead of the player on a wide road makes room by `Personality::Courtesy` (`Driver_CourtesyMakesRoomWhenThePlayerHonksBehind`, `...FlashesHeadlightsBehind`); hazards shorten the patience of a follower | **a tap is missed**: the courtesy check runs only on a think tick (every reaction time, 0.5-2.2 s) while `bPlayerHonking` is true only for the ticks the horn is held, so a short toot is never heard by most drivers; an **oncoming** driver never reacts to a horn at a blind bend; nobody honks back; no reaction delay beyond the think clock |
| 14 | Flash at a meeting ("I am coming") | **missing** | the director sees the player only by position and speed | build: the player's flash reaches the director; a courteous lead yields at once, a rash one holds and honks |
| 10 | AI honks at a blocker | **partly** | the director's `bHonk` at stage 1 (4 s without progress); `HoldPriority` honks after 4 s; a held-up driver honks at a **player** lead after half his patience | an AI driver never honks at an AI lead; nothing legible on the pusher's side |
| 15 | "Horn OK please" | done | the overtaking toot above | - |
| 16 | Locals vs outsiders | **partly** | personalities by vehicle kind (`PersonalityBiasFor`: timid two-wheelers, patient bus drivers, rash cars and taxis) | no "outside plate" notion; not needed for the trailer |
| 17 | The weird driver who does not stop | **missing** | no driver ever breaks the priority rule; the only "pusher" is the player | build: seeded rule-breaker traits (does not give way, tailgates, passes on bends) by personality and vehicle kind, each with a stored reason, deterministic per seed |
| 18 | Tailgating and passing with little sight | **partly** | Rash: headway 0.7-1.0 s, overtake safety 0.6 (60 % of the sight the book wants) | no driver tailgates at 0.5 s; nobody honks at the car in front; no pass on a bend |
| 19 | Over-speeding | partly | Rash speed factor 1.0-1.15; limit scaled 0.8-1.1 | fine for now |
| 20 | Two-wheelers filter | **done** | lane split (`LaneCentre`), D44 clearance rule | - |
| 21 | Columns behind a slow truck | **done** (by construction) | IDM following, `TryOvertake` refuses without sight; platoon logic | add a scenario test that proves nobody passes on the blind stretch and the rash one goes on the straight |
| 22 | Engine braking downhill | **done** | heavy vehicles cut speed on descents steeper than 4 % | - |
| 23 | Gates and convoys | **done** | `SetRoadClosed` on a timer, `SetVehicleConvoy` (nobody overtakes a convoy); tested | - |
| 24 | Landslide closures and reroutes | **done** | `SetRoadClosed`, routes consult it; a vehicle already past the closure point is not turned back | - |
| 25 | Fog, night | **partly** | night 0.85, fog caps sight and speed | no rain or snow factor (no flag in the graph); the game does not set `bNight`/`bFog` yet |
| 26 | Dust | **missing** | - | visual only; the engine layer's job |
| 27 | Villages, animals, pedestrians | **missing** | `RoadFlag::Yard`/`RestStop` exist; 25 km/h village cap not applied; no animals or people | P7 of the plan; needs assets; not this pass |
| 28 | Shared taxis stop anywhere | **missing** | a same-direction agent that stands is "the end of a queue": nobody steers round it and `TryOvertake` refuses to pass a standing agent | build if time allows: a `RoadsideStop` state that other drivers treat like a parked obstacle (go round) |
| 29 | Driving windows | done | density by day and night in the spawn planner | the window itself is a region setting for the game layer |
| 30 | The player as a road user | **partly** | junctions, the director, following, obstacles all treat the player's body as any other; horn/flash/hazards read | the player's body is registered by the other session (traffic-bodies); the collision with the truck is theirs |

Count before this pass: 13 done, 9 partly, 8 missing.

**After the pass (2026-10-26 evening, commit `5f92dace6` and the one after it):** rows 1 (the look: "after you" flash, the left indicator while giving side), 3 (courtesy to the bus), 8 (narrows), 10 (AI honks at an AI blocker), 13 (flash language), 14 (horn tap latched; oncoming driver reacts; honk back; the flash at a meeting), 17 (the weird driver, three habits, seeded, with a stored reason) and 18 (tailgater, bend passer) are **done**, each with its scenario in `Plugins/HtsTraffic/Tests/Test_HillBehaviour.cpp`. Row 12 is **partly** (the left indicator comes with the courtesy move after a horn; a slow truck inviting a pass without being asked is not built). Rows 25-28 stay as they were. The deadlock row (D47) is **closed for the real road** (DECISIONS D49: the recorded contacts were the fuzz's own player body on the verge; what remains is on roads narrower than the vehicles). New count: 21 done, 4 partly, 5 missing.

## 3. What to build, in order (re-ranked after the audit)

The producer's order was (a) yielding look, (b) rule-breakers, (c) horn and light language, (d) the rest. The audit moves the horn latch bug to the front (a player-facing bug: a horn tap is not heard), keeps (b), folds the "after you" flash into (a), and adds the narrows rule to (d).

1. **Horn and light language both ways** (section 1.2, rows 13-14, 10): a heard-horn latch with a reaction delay by personality; an oncoming driver slows and keeps left when the player honks before a blind bend or a narrows; a rash driver honks back, a courteous one gives side and shows the left indicator; `Flash` events: night bend, "after you" when parked for the other, "I am coming" from the priority side at night; AI honks at AI blockers too.
2. **Rule-breakers** (rows 17, 18): one trait per driver, drawn once from the driver's own seed by personality share and vehicle kind: *does not give way* (pushes through a hill meeting with the horn; the correct driver yields; two pushers fall back to the law), *tailgater* (0.5 s headway, honks at a quarter of his patience), *passes on bends* (goes with a quarter of the sight the book wants, never on a hairpin, still aborts for a vehicle it sees). Stored reason, visible in the inspector and in the director's `Why`. A producer dial scales the share (0 = everybody obeys).
3. **Courtesy yield to the big vehicle** (row 3): a small vehicle whose driver is courteous waves a downhill bus or truck (or the player's truck) through, even with the law on his side; the director says so.
4. **The player's flash at a meeting** (row 14): a courteous AI lead yields at once instead of holding for 8 s.
5. **Narrows** (row 8): wait at the entry of a single-lane stretch while a vehicle is coming through it.
6. **D47**: a focused pass with the fuzz repro; closed or contained (a passer never steers into a yielder's actual body).
7. **Shared taxi roadside stop** (row 28) and the invite-to-pass indicator (row 12) if time allows.

Kept out on purpose: animals and pedestrians (assets), rain and snow (no graph flag yet), dust (visual), outside-plate drivers (no need for the trailer).

Done on 2026-10-26: items 1-6 (6 as D49: closed for the real road). Not done: item 7 (the shared-taxi roadside stop and the unasked invite-to-pass indicator); they are the next two pieces of this list.

## 4. What the engine module must do (not changed by this pass; the main chat owns the editor)

- `UHtsTrafficSubsystem` never reads `TrafficWorld::Events` (`DriverEvent`: Honk, DoubleHonk and now Flash with a `Situation` string and the `AgentId`), nor `Driver::Indicator`. For the trailer the audio layer plays one horn sample per vehicle class on Honk / DoubleHonk, the headlight material blinks on Flash, and the indicator lights follow `Indicator` (-1 left, +1 right). The core already fills these every step; the player's own signals already reach the core (`SetPlayerSignals`).
- `WorldParams::RuleBreakerScale` is the producer's dial for the share of weird drivers (default 1.0).
