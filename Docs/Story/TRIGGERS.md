# TRIGGERS: everything the story may react to, and what the game can report today

Part 6b of the writing package in `Docs/Story/`. **Generated from `Data/Story/triggers.json` (the master) by `claude_temp/story/gen_triggers.ps1`; edit the JSON, not this file.** Companion of `STORY_DATA_SPEC.md`: every `trigger` of every story data file must be a name in this list (check 1 of the validation checklist).

Written 2026-10-26 from what the vehicle core, the job and economy code, the world map and progress rules, the world-state (sky and weather) core and the traffic core already report. **142 triggers: 67 exist, 29 can be derived by a threshold or an edge, 38 are new (they need code), 8 depend on systems that are still open in Docs/GAME_SCOPE.md.** The code was read, not run, on 2026-10-26.

## Status words

| Status | Meaning | What the story does about it |
|---|---|---|
| **exists** | the value, event or enum is in the code today (file named in "Source") | use it as is |
| **derive** | computed from values that exist, by a threshold or by detecting an edge; no new system | the story player computes it (a few lines each) |
| **new** | needs new code; the data it would use already exists | the owner session builds it (see `STORY_HANDOVER.md`) |
| **design** | the system behind it is open (fatigue, puncture, overheating, weighbridge, damage, chains, wipers) | the mission has a scripted fallback (`missions.json` field `fallback`) and plays the same without the mechanic |

## How a trigger is used in a data entry

```json
{"id": "M02.heat.warn", "speaker": "ustad", "trigger": "veh.brake.temp.warn", "args": {"c": 250},
 "conditions": ["mission:M02:active", "!flag:heat_warned"], "once": true, ...}
```

`args` gives the parameters the trigger declares (below). `conditions` is a list of tests that must all hold when the trigger fires; the vocabulary is in the second half of this file.

## Vehicle (the truck)

| Trigger | Args | Status | Source | Note |
|---|---|---|---|---|
| `veh.engine.off` | - | exists | HtsVeh::EngineView::Off, Vehicle/Core/HtsVehView.h (MakePrompt) | the engine is off (the truck starts like this) |
| `veh.engine.cranking` | - | exists | HtsVeh::EngineView::Cranking | the starter turns |
| `veh.engine.running` | - | exists | HtsVeh::EngineView::Running | edge: the engine caught |
| `veh.engine.stalled` | - | derive | VehicleOut.EngineRpm and DriverInput.bIgnition | running to stopped with the ignition still on |
| `veh.parkbrake.on` | - | exists | DriverInput.bParkingBrake (Vehicle/Core/HtsVehTypes.h) | edge |
| `veh.parkbrake.off` | - | exists | DriverInput.bParkingBrake | edge |
| `veh.gear.changed` | gear | exists | VehicleOut gear / bShifting | a shift finished |
| `veh.gear.first` | - | derive | VehicleOut gear == 1 | first time per job |
| `veh.moving.first` | - | derive | VehicleOut.SpeedMs > 0.5 | first movement of a job |
| `veh.stopped` | - | derive | VehicleOut.SpeedMs < 0.3 for 2 s | standing still |
| `veh.speed.above` | kmh | derive | VehicleOut.SpeedMs x 3.6 | crossing upward |
| `veh.speed.below` | kmh | derive | VehicleOut.SpeedMs x 3.6 | crossing downward |
| `veh.rpm.high` | rpm | derive | VehicleOut.EngineRpm against Spec.RatedRpm / RedlineRpm | over-revving |
| `veh.rpm.lugging` | - | derive | EngineRpm below 0.8 x PeakTorqueRpm with throttle above 0.8 and a grade | too high a gear for the climb |
| `veh.exhaustbrake.on` | - | exists | VehicleOut.bEngineBrake / Action::ExhaustBrake | edge |
| `veh.exhaustbrake.off` | - | exists | VehicleOut.bEngineBrake | edge |
| `veh.brake.temp.warn` | c | derive | VehicleOut.BrakeTempMax >= 250 C (0.7 x Spec.FadeStartTemp 350) | brakes hot, before fade |
| `veh.brake.temp.fade` | - | derive | VehicleOut.BrakeTempMax >= Spec.FadeStartTemp or BrakeEffectiveness < 0.9 | brake fade has started |
| `veh.brake.effectiveness.low` | value | exists | VehicleOut.BrakeEffectiveness | below the given value, 1 = cold |
| `veh.air.low` | - | exists | VehicleOut.AirBar < Spec.AirWeakBar | air brake pressure weak |
| `veh.wheel.spin` | - | exists | VehicleOut.bWheelspin | driven wheels spin |
| `veh.wheel.locked` | - | exists | VehicleOut.bLocked | a wheel locks under braking |
| `veh.stability.intervention` | - | exists | VehicleOut.StabilityIntervention > 0 | roll or yaw control acts |
| `veh.hillhold.active` | - | exists | VehicleOut.bHillHold | hill-start hold has the brake on |
| `veh.diff.lock.on` | - | exists | DriverInput.bDiffLock | edge |
| `veh.horn.blast` | - | exists | PlayerSignals.HornBlasts (Vehicle/Core/HtsVehSignals.h) | each key-down is one blast |
| `veh.flash` | - | exists | PlayerSignals.Flashes | a high-beam tap |
| `veh.headlights.on` | - | exists | PlayerSignals.Headlights >= 1 | signal only until the lamps are modelled |
| `veh.headlights.off` | - | exists | PlayerSignals.Headlights == 0 | edge |
| `veh.indicator.left` | - | exists | PlayerSignals.Indicator == -1 | edge |
| `veh.indicator.right` | - | exists | PlayerSignals.Indicator == +1 | edge |
| `veh.hazards.on` | - | exists | PlayerSignals.bHazards | edge |
| `veh.wipers.on` | - | design | Action::Wipers (key reserved, parked) | needs the wiper part and material |
| `veh.camera.view` | n | exists | Action::View1..View7 / CameraToggle | a camera view was chosen |
| `veh.impact` | speed_kmh | derive | the pawn's IMPACT contact (HtsTruckPawn) | a hit above a speed |
| `veh.grade.steep` | pct | derive | VehicleOut.GradePct | the road under the truck is steeper than pct |
| `veh.altitude.above` | m | derive | DriverInput.AltitudeM (real metres) | crossing upward |
| `veh.overload` | - | derive | job weight against Data/Jobs/trucks.json max_t; the fine value exists (economy fines.overload_per_tonne) | the load is over the truck's limit; the event itself is new |
| `veh.tyre.puncture` | - | design | GAME_SCOPE section 3 (tyres: wear, puncture, spare) | story fallback: a scripted warning and a scripted fix |
| `veh.engine.overheat` | - | design | GAME_SCOPE section 3 (engine overheating) | story fallback: the engine stops after the lugging warning |
| `veh.fatigue.high` | - | design | GAME_SCOPE section 3 (fatigue and rest) | story fallback: a timer after 25 real minutes of night driving |
| `veh.chains.on` | - | design | GAME_SCOPE section 3 (snow chains) | story fallback: a card at the chain-up bay |
| `veh.damage.major` | - | design | GAME_SCOPE sections 3 and 2 (damage model) | ActiveJob.Damage exists as a number; the event is new |

## Fuel and economy events

| Trigger | Args | Status | Source | Note |
|---|---|---|---|---|
| `fuel.low` | - | exists | EHtsEconomyEvent::LowFuel (Jobs/HtsEconomySubsystem.h) | tank under a fifth |
| `fuel.out` | - | exists | EHtsEconomyEvent::OutOfFuel | tank empty |
| `fuel.stop` | - | exists | EHtsEconomyEvent::FuelStop | standing at a pump |

## Road and bends

| Trigger | Args | Status | Source | Note |
|---|---|---|---|---|
| `road.hairpin.ahead` | distance_m, index | new | road flag Hairpin = 4 (Plugins/HtsTraffic HtsRoad.h) and Driver::HairpinAhead exist for the AI; a player-side query is new | index counts hairpins along the road from its start; our map has far fewer hairpins than the real roads (TOUGH_ROADS finding 8) |
| `road.hairpin.entered` | index | new | same | the truck is on the bend |
| `road.hairpin.passed` | index | new | same | the bend is behind the truck |
| `road.narrows.ahead` | distance_m | new | the narrows rule of the traffic core exists (HILL_TRAFFIC_BEHAVIOUR row 8); a player-side query is new | a single-lane stretch |
| `road.single_lane_bridge.ahead` | distance_m | new | bridge structure data (road graph) | single-lane bridge |
| `road.feature.entered` | id | new | a named point on a road (the father's nicknamed bends); data in missions.json 'features' | id such as teen_dhara_mod (M01) or do_peepal_mod (M16) |
| `road.sign.landslide_zone.passed` | - | new | signs exist (Docs/ROAD_SIGNS.md); the event is new | a landslide-warning board was passed |
| `road.closure.ahead` | id, distance_m | new | TrafficWorld::SetRoadClosed exists (Plugins/HtsTraffic HtsWorld.h); the player notice is new | a closed road or a barrier is near |
| `road.closure.entered` | id | new | same | the truck reaches the closure |
| `road.closure.cleared` | id | new | SetRoadClosed(false) | the road reopens |
| `road.gate.hold` | minutes | new | one-way gate windows exist in the traffic core (HILL_TRAFFIC_BEHAVIOUR row 23); the player notice is new | the player must wait for a one-way window |
| `road.weighbridge.entered` | - | design | GAME_SCOPE section 2 and 4 (weighbridge, checkposts: open) | story fallback: the fine is charged on arrival at the place |
| `road.checkpost.entered` | - | design | GAME_SCOPE section 4 | road furniture not built |

## Places and regions

| Trigger | Args | Status | Source | Note |
|---|---|---|---|---|
| `place.entered` | id | new | places in Data/Jobs/places.json and Data/Generated/uttarakhand/kumaon_places.json; a radius test is new | id is a place id of Data/Jobs/places.json or a story place of story_meta.json |
| `place.left` | id | new | same | leaving the radius |
| `place.near` | id, m | new | same | within m metres (real) |
| `region.entered` | id | new | region squares of Data/World/world_map.json | kumaon, himachal, nepal_west, ladakh |

## Other road users

| Trigger | Args | Status | Source | Note |
|---|---|---|---|---|
| `traffic.bus.yield.request` | - | new | the meeting director decides who yields (HtsMeetingDirector); a player-facing event is new | a bus meets the truck on a narrow road and one must give way |
| `traffic.bus.passed` | - | new | the meeting director finishes the meeting (HtsMeetingDirector); a player-facing event is new | the bus that asked the truck to give way has gone by |
| `traffic.horn.heard` | kind | exists | DriverEvent::Kind Honk / DoubleHonk (HtsDriver.h) | an AI vehicle honked |
| `traffic.flash.heard` | situation | exists | DriverEvent::Kind Flash, Situation string | an AI vehicle flashed (bend, giveway, coming) |
| `traffic.weird_driver.pushed` | - | new | rule-breaker traits with a stored reason exist (D48); a player-facing event is new | a pusher drove through against priority near the truck |
| `traffic.convoy.active` | - | new | TrafficWorld::SetVehicleConvoy exists (HtsWorld.h); the event for the player is new | an army convoy is on the road ahead or coming |
| `traffic.convoy.passed` | - | new | same |  |
| `traffic.courtesy.given` | - | derive | Driver courtesy move after the player's horn or flash (Test_HillBehaviour) | a driver gave way to the player |

## Weather, light and time

| Trigger | Args | Status | Source | Note |
|---|---|---|---|---|
| `env.rain.start` | - | exists | HtsEnv Event::Kind::RainStart (World/Core/HtsEnvState.h) |  |
| `env.rain.stop` | - | exists | Event::Kind::RainStop |  |
| `env.rain.first` | - | derive | first RainStart of the career above a rain rate | story flag first_rain_seen |
| `env.fog.forms` | - | exists | Event::Kind::FogForms |  |
| `env.fog.lifts` | - | exists | Event::Kind::FogLifts |  |
| `env.fog.first` | - | derive | first FogForms of the career |  |
| `env.snow.start` | - | exists | Event::Kind::SnowStart |  |
| `env.snow.stop` | - | exists | Event::Kind::SnowStop |  |
| `env.snow.first` | - | derive | first SnowStart of the career |  |
| `env.lightning` | distance_m | exists | Event::Kind::Lightning (Value = distance) |  |
| `env.thunder` | - | exists | Event::Kind::Thunder |  |
| `env.sunrise` | - | exists | Event::Kind::Sunrise |  |
| `env.sunset` | - | exists | Event::Kind::Sunset |  |
| `env.lights.on` | - | exists | Event::Kind::LightsOn (Sample.bNeedHeadlights) | dusk, night, fog or heavy rain: headlights wanted |
| `env.lights.off` | - | exists | Event::Kind::LightsOff |  |
| `env.night.first` | - | derive | first time the sun is under the horizon while driving |  |
| `env.time.at` | hhmm | derive | local time of the world state (World/Core/HtsEnvTime.h) | fires once when the clock passes hhmm |
| `env.visibility.below` | m | derive | HtsEnv Sample::VisibilityM | fog depth |
| `env.grip.below` | scale | derive | HtsEnv Sample::GripScale (wet 0.65, snow 0.25) |  |

## Calendar

| Trigger | Args | Status | Source | Note |
|---|---|---|---|---|
| `calendar.date` | mmdd | derive | HtsEnvTime date | fires at 00:00 of that day |
| `calendar.window.start` | id | derive | windows listed in missions.json 'windows' | a dated story window opens |
| `calendar.window.end` | id | derive | same | a dated story window closes (fallback runs) |
| `calendar.season.start` | season | derive | HtsEnvClimate season (winter, spring, summer, monsoon, autumn) |  |

## Jobs, trucks and the economy

| Trigger | Args | Status | Source | Note |
|---|---|---|---|---|
| `job.board.opened` | - | exists | HtsUi::FlowEvent::OpenJobBoard |  |
| `job.accepted` | id | exists | FlowEvent::JobAccepted / CareerState::Accept | id = the story mission id when it is one |
| `job.started` | id | exists | FlowEvent::StartDrive |  |
| `job.arrived` | id | exists | EHtsEconomyEvent::Arrived / FlowEvent::Arrived | the truck stands at the destination |
| `job.delivered` | id, from, to | exists | Effect::DeliverJob / CareerState::Deliver | paid |
| `job.failed` | id | exists | FlowEvent::JobFailed |  |
| `job.abandoned` | id | exists | FlowEvent::AbandonJob / CareerState::Abandon |  |
| `job.late` | id | exists | EHtsEconomyEvent::Late | the deadline passed |
| `job.ontime` | id | derive | Settlement of CareerState::Deliver |  |
| `job.early` | id | derive | Settlement (early bonus) |  |
| `job.pay.received` | rs | exists | Ledger Tx JobPay |  |
| `job.fine.charged` | kind, rs | exists | Ledger Tx Fine; economy fines | speeding, overload, red light, wrong side |
| `job.damage.reported` | fraction | exists | ActiveJob.Damage (0..1) |  |
| `truck.purchased` | id | exists | CareerState::Buy, BuyResult::Ok |  |
| `truck.garage.opened` | - | exists | FlowEvent::OpenGarage |  |
| `fuel.screen.opened` | - | exists | FlowEvent::OpenFuel |  |

## Career, progress and loan

| Trigger | Args | Status | Source | Note |
|---|---|---|---|---|
| `area.unlocked` | id | exists | HtsWorldProgress unlock rules; notify.new_area in Data/Ui/strings.json | a region or start area opened |
| `start.chosen` | town | exists | HtsUi::FlowEvent::StartChosen | haldwani, nainital or almora |
| `career.created` | - | exists | HtsUi::Effect::CreateCareer | a new career starts: the story intro may play |
| `career.loaded` | - | exists | HtsUi::Effect::LoadCareer |  |
| `stat.reputation.reached` | n | exists | CareerState::Stats, progress_rules.json stat reputation | crossing upward |
| `stat.licence.reached` | n | exists | stat licence |  |
| `stat.money.reached` | rs | exists | stat money (Ledger balance) | crossing upward |
| `stat.money.below` | rs | derive | Ledger balance | crossing downward (the bad month) |
| `stat.deliveries.reached` | n | exists | stat deliveries |  |
| `stat.km_driven.reached` | km | exists | stat km_driven (real km) |  |
| `loan.paid.25` | - | new | Ledger balance with a start of -25,000 (STORY_STRUCTURE section 2) | fires once, upward |
| `loan.paid.50` | - | new | same |  |
| `loan.paid.75` | - | new | same |  |
| `loan.paid.100` | - | new | same |  |
| `loan.balance.changed` | rs | new | same | the bar moved |

## Screens

| Trigger | Args | Status | Source | Note |
|---|---|---|---|---|
| `ui.screen.opened` | screen | exists | HtsUi::Screen (Boot, MainMenu, Settings, Credits, ProfileSelect, ProfileCreate, WorldMap, Hub, JobBoard, Prep, Garage, Loading, Drive, Pause, Delivery, Fuel) | the logbook screen is new |
| `ui.map.opened` | - | exists | Screen::WorldMap / FlowEvent::OpenMap |  |
| `ui.pause.opened` | - | exists | Screen::Pause |  |
| `ui.logbook.opened` | - | new | a logbook screen is part of the story proposal |  |
| `ui.loading.tip` | - | exists | LoadingModel tips (UI/Core/HtsUiNotify.h) | a loading screen asks for a tip |
| `ui.skip.pressed` | scope | new | the skip key of the story player | scope: line, shot, intro |

## World spawner

| Trigger | Args | Status | Source | Note |
|---|---|---|---|---|
| `world.moment.roll` | region | new | an ambient-event spawner of the world/traffic sessions: rolls for a road moment by zone, time and rarity (Data/Story/moments.json) | conditions and the moment's cooldown decide whether it plays |

## Story core (internal)

| Trigger | Args | Status | Source | Note |
|---|---|---|---|---|
| `story.intro.shot` | id | new | the opening sequence (SCRIPT_OPENING.md) | a shot of the opening starts |
| `story.flag.set` | flag | new | the story core |  |
| `story.mission.available` | id | new | the story core | gates satisfied |
| `story.mission.started` | id | new | the story core |  |
| `story.mission.completed` | id | new | the story core |  |
| `story.page.revealed` | page | new | the logbook |  |
| `story.choice.made` | choice | new | the choice UI (M16, M20) |  |
| `story.test.fault` | kind | new | the RTO test rules (M03) | stop_line, indicator, speed, rollback |
| `story.line.played` | id | new | the story player | a dialogue entry was spoken or shown |
| `story.line.skipped` | id | new | the story player | a skipped teaching line returns once as a hint card |

## Condition vocabulary (the `conditions` list of a data entry)

Every condition is a short string; a leading `!` negates it. All conditions of an entry must hold.

| Condition | Meaning | Read from |
|---|---|---|
| `flag:<name>` | a story flag is set (`story.flag.set`) | story state |
| `mission:<id>:<state>` | state is `locked`, `available`, `active`, `completed` | story state |
| `time:<dawn|day|dusk|night>` | by sun elevation: dawn and dusk between -6 and +6 degrees, night below -6 | `Sample::SunElevDeg` |
| `hour:<hh>-<hh>` | local hour range (wraps midnight) | `HtsEnvTime` |
| `weather:<clear|rain|fog|snow|storm>` | the present weather class | `HtsEnv Sample` |
| `season:<winter|spring|summer|monsoon|autumn>` | the climate season | `HtsEnvClimate` |
| `month:<mm>` | calendar month | `HtsEnvTime` |
| `region:<kumaon|himachal|nepal_west|ladakh>` | the truck is inside the region | world map regions |
| `place:<id>` | the truck is inside the radius of the place | places data |
| `stat:<id>>=<n>` | a stat reaches n (reputation, licence, money, deliveries, km_driven) | `progress_rules.json` stats |
| `loan:<n>` | the loan bar has paid at least n percent | ledger |
| `truck:<id>` | the truck in use | `Data/Jobs/trucks.json` |
| `speed:<lo>-<hi>` | speed in km/h | vehicle |
| `gearbox:<auto|manual>` | the gearbox mode (key T) | vehicle controls |
| `passenger:<id>` | a person rides in the passenger seat (`ustad`, `pant`) | story state |
| `difficulty:<learn|normal|expert>` | the assist preset of the player (driving school) | settings |

## The new triggers, by owner (what each session must build)

| Trigger | Owner session | What it needs |
|---|---|---|
| `road.hairpin.ahead` | traffic and road sessions (player-side queries on the road graph) | road flag Hairpin = 4 (Plugins/HtsTraffic HtsRoad.h) and Driver::HairpinAhead exist for the AI; a player-side query is new |
| `road.hairpin.entered` | traffic and road sessions (player-side queries on the road graph) | same |
| `road.hairpin.passed` | traffic and road sessions (player-side queries on the road graph) | same |
| `road.narrows.ahead` | traffic and road sessions (player-side queries on the road graph) | the narrows rule of the traffic core exists (HILL_TRAFFIC_BEHAVIOUR row 8); a player-side query is new |
| `road.single_lane_bridge.ahead` | traffic and road sessions (player-side queries on the road graph) | bridge structure data (road graph) |
| `road.feature.entered` | traffic and road sessions (player-side queries on the road graph) | a named point on a road (the father's nicknamed bends); data in missions.json 'features' |
| `road.sign.landslide_zone.passed` | traffic and road sessions (player-side queries on the road graph) | signs exist (Docs/ROAD_SIGNS.md); the event is new |
| `road.closure.ahead` | traffic and road sessions (player-side queries on the road graph) | TrafficWorld::SetRoadClosed exists (Plugins/HtsTraffic HtsWorld.h); the player notice is new |
| `road.closure.entered` | traffic and road sessions (player-side queries on the road graph) | same |
| `road.closure.cleared` | traffic and road sessions (player-side queries on the road graph) | SetRoadClosed(false) |
| `road.gate.hold` | traffic and road sessions (player-side queries on the road graph) | one-way gate windows exist in the traffic core (HILL_TRAFFIC_BEHAVIOUR row 23); the player notice is new |
| `place.entered` | UI / world session (radius test on places data) | places in Data/Jobs/places.json and Data/Generated/uttarakhand/kumaon_places.json; a radius test is new |
| `place.left` | UI / world session (radius test on places data) | same |
| `place.near` | UI / world session (radius test on places data) | same |
| `region.entered` | world map session | region squares of Data/World/world_map.json |
| `traffic.bus.yield.request` | hill-traffic session (expose events to the player) | the meeting director decides who yields (HtsMeetingDirector); a player-facing event is new |
| `traffic.bus.passed` | hill-traffic session (expose events to the player) | the meeting director finishes the meeting (HtsMeetingDirector); a player-facing event is new |
| `traffic.weird_driver.pushed` | hill-traffic session (expose events to the player) | rule-breaker traits with a stored reason exist (D48); a player-facing event is new |
| `traffic.convoy.active` | hill-traffic session (expose events to the player) | TrafficWorld::SetVehicleConvoy exists (HtsWorld.h); the event for the player is new |
| `traffic.convoy.passed` | hill-traffic session (expose events to the player) | same |
| `loan.paid.25` | UI / economy session | Ledger balance with a start of -25,000 (STORY_STRUCTURE section 2) |
| `loan.paid.50` | UI / economy session | same |
| `loan.paid.75` | UI / economy session | same |
| `loan.paid.100` | UI / economy session | same |
| `loan.balance.changed` | UI / economy session | same |
| `world.moment.roll` | world and traffic sessions (ambient event spawner) | an ambient-event spawner of the world/traffic sessions: rolls for a road moment by zone, time and rarity (Data/Story/moments.json) |
| `ui.logbook.opened` | UI session | a logbook screen is part of the story proposal |
| `ui.skip.pressed` | UI session | the skip key of the story player |
| `story.intro.shot` | story core (UI session, plain C++) | the opening sequence (SCRIPT_OPENING.md) |
| `story.flag.set` | story core (UI session, plain C++) | the story core |
| `story.mission.available` | story core (UI session, plain C++) | the story core |
| `story.mission.started` | story core (UI session, plain C++) | the story core |
| `story.mission.completed` | story core (UI session, plain C++) | the story core |
| `story.page.revealed` | story core (UI session, plain C++) | the logbook |
| `story.choice.made` | story core (UI session, plain C++) | the choice UI (M16, M20) |
| `story.test.fault` | story core (UI session, plain C++) | the RTO test rules (M03) |
| `story.line.played` | story core (UI session, plain C++) | the story player |
| `story.line.skipped` | story core (UI session, plain C++) | the story player |

## Sources

Read in the code on 2026-10-26: `Source/HimalayanTruckSim/Vehicle/Core/HtsVehTypes.h`, `HtsVehSignals.h`, `HtsVehView.h`, `HtsVehControls.h`; `Source/HimalayanTruckSim/Jobs/HtsEconomySubsystem.h` and `Jobs/Core/HtsJobsCareer.h`, `HtsJobsData.h`; `Source/HimalayanTruckSim/UI/Core/HtsUiFlow.h` and `HtsUiNotify.h`; `Source/HimalayanTruckSim/World/Core/HtsEnvState.h` and `HtsWorldProgress.h`; `Plugins/HtsTraffic/Source/HtsTrafficCore/Public/HtsDriver.h`, `HtsWorld.h`, `HtsRoad.h`; `Docs/WORLD_MAP.md`, `Docs/WEATHER_SYSTEM.md` (via the sky and weather hand-over note), `Docs/Research/HILL_TRAFFIC_BEHAVIOUR.md`, `Docs/GAME_SCOPE.md`.
