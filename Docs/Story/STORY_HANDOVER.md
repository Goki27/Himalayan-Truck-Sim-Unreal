# STORY_HANDOVER: what the other sessions must build so the story works

Written 2026-10-26 by the story session. Read after `STORY_SUMMARY.md`. This file lists, per session, the work the story needs, in order of value, with the trigger names (`TRIGGERS.md`), the data files (`Data/Story/`) and a test each. Nothing here was built by the story session: it only added documents and data. Every item has a **fallback** so the story degrades to text rather than breaking.

Priority: **P1** = needed for the story to run at all; **P2** = needed for the set pieces; **P3** = polish and later regions.

## 1. UI session (owner of the story core: plain C++ like `UI/Core`)

| P | Work | Details | Test |
|---|---|---|---|
| P1 | **Story data loader and validator** | read the ten JSON files of `Data/Story/` with the strict JSON reader; refuse the story if the checks of `STORY_DATA_SPEC.md` section 5 fail (the free game must still start) | the same 12 checks as `validate_story.ps1`, plus mutants: a wrong trigger name, a duplicate id, a missing speaker are each caught |
| P1 | **Story state in the career save** | flags, mission states, played lines, revealed pages, choices, dark level (spec section 3) | save in the middle of M01, reload: no line plays twice |
| P1 | **The story player** | the playing rules of the spec section 2.1: trigger, args, conditions, groups, weights, once, cooldown, queue, skip, must | scenario tests for variants (never the last), once, cooldown, skip-returns-as-hint |
| P1 | **Mission gating on the job board** | `gates` of `missions.json`; the story missions are jobs with extras (passenger, start time, weather preset, scripted pay) | M02 is not offered before M01; a window falls back |
| P1 | **The loan bar** | a ledger start of -Rs 25,000, `loan.paid.25/50/75/100`, `loan.balance.changed`; a bar on the HUD and the receipt screen | the first receipt: +1,800, -550, +500 = 1,750 = 7 percent |
| P1 | **The logbook screen** (`ui.logbook.opened`) | 80 pages; blank, faded preview, written; the "messages" page for skipped lines; a handwriting font (Devanagari and Latin) | reveal by trigger; a page revealed in a menu is kept |
| P2 | **Hint cards with key labels** | `{key:Action}`; off switch; "driving school" mode | remap a key: the card changes |
| P2 | **Loading screen tips from the logbook** | the 55 pages with `tip: true`, no repeat before all were shown (`LoadingModel`) | |
| P2 | **Phone and message cards** (`msg` and `phone`) | 3 lines, a soft tone, a stack of the last messages | |
| P2 | **The choice UI** | M16 (two options with the pay) and M20 (wait / push), and the wall rule (4 options, EP.010 to EP.014) | `story.choice.made` |
| P3 | Career menu: New career (story) vs Free drive, the "Skip intro" button, the dark-level and subtitle settings | | |
| P3 | Credits: fonts, the music brief; "Fictional vehicles and companies" is already in `brand.legal` | | |

## 2. World-map session

| P | Work |
|---|---|
| P1 | `start.chosen` and the opening: whichever pin is picked, the opening plays at the Haldwani depot first; after M01 the chosen town is where free play begins |
| P2 | `place.entered` / `place.near` for the 31 places of `story_meta.json` (a radius test; jobs places have yard radii) and `region.entered` for the four region squares |
| P2 | Mark places with a revealed logbook page on the map ("visited") |
| P3 | Unlock the region squares by the rules of `progress_rules.json` (unchanged) |

## 3. Sky and weather session (`Docs/WEATHER_SYSTEM.md`)

| P | Work | Used in |
|---|---|---|
| P1 | Presets for the opening: `ValleyFogDawn` then `GoldenHour` for the village; `ClearNoon` with haze for the plains | S02 to S09 |
| P1 | Story weather by mission (`missions.json` `weather`): heavy rain with wet roads and fog patches (M06), night fog with visibility 25 m (M07), monsoon rain (M08, M09), warm clear (M10), snow and fog (M15), night frost and black ice (M16); set by the story when a mission starts, released when it ends | M06, M07, M15, M16 |
| P2 | The events as story triggers: `env.rain.first`, `env.fog.first`, `env.snow.first`, `env.night.first`, `env.time.at`, `env.visibility.below`, `env.grip.below`, `calendar.date`, `calendar.window.*` (a small mapper over `HtsEnv::Event` and the date) | lines, pages |
| P2 | A **calendar clock that a story can read** (date, season, month) and a statement of how fast the year turns (open question 10) | all windows |
| P3 | Forest-fire smoke in spring (optional, a visual); first-snow and black-ice grip values (0.25 and 0.35 used in the pages) | |

## 4. Audio session

| P | Work |
|---|---|
| P1 | The opening sound bed (S01 and the montage): cowbell, wind in pine, pressure cooker, rooster, bus horn (two blasts), conductor's whistle (two for go, one for stop), temple bell, train horn; original flute and hudka music; no existing song |
| P1 | A **voice channel** with ducking: engine and ambience drop 6 dB under a voiced line; phone filter for `phone`; radio filter for `radio` |
| P2 | The cab radio: the pool of `radio_pool.json` plays one item per slot when the radio is on; jingles; a Kumaoni folk tune hummed, never sampled |
| P2 | Horn variants: the traffic session's `DriverEvent` events (honk, double honk, flash) reach the audio layer (`HILL_TRAFFIC_BEHAVIOUR.md` section 4); the bus's two-blast signal |
| P2 | **Dev's signal and the apparition (M17B):** his horn (two short blasts, one long) as a distant sound; one recorded voice for four short lines (or text only); fog and light cues without horror music |
| P3 | Voice recording (open question 9): Phase 1 seven voices, about 10 minutes of finished audio |

## 5. Traffic sessions (hill traffic and bodies)

| P | Work | Used in |
|---|---|---|
| P1 | **`traffic.bus.yield.request` and `traffic.bus.passed`** raised to the player: a bus (Bhuwan da's) meets the truck at a bend; the meeting director's decision "who yields" becomes an event | M01 (the first lesson) |
| P1 | **Scripted meeting for M01**: the bus comes down at the first hairpin where the road holds one vehicle; the stand-off ends in 20 s by the escalation ladder | M01 |
| P2 | `traffic.convoy.active` / `.passed` (a convoy event with a label "army convoy"), and a one-way gate with a **player notice** (`road.gate.hold`, the minutes) | M05, M08 |
| P2 | `road.closure.ahead` / `.entered` / `.cleared` raised to the player, including a **partial closure** (one lane open) and the heavy-vehicle ban on the Kainchi road with a barrier prop | M05, M06, M09 |
| P2 | **The weird driver as a named character**: `traffic.weird_driver.pushed` fires when a pusher drives against priority near the player; a "Sunny's jeep" livery | M04, M08 |
| P3 | Shared-jeep roadside stops (HILL_TRAFFIC row 28); the weighbridge queue | |

## 6. Truck-physics / driving session

| P | Work |
|---|---|
| P1 | **Derived triggers** from `VehicleOut`: `veh.moving.first`, `veh.stopped`, `veh.speed.above/below`, `veh.rpm.lugging` (rpm below 0.8 x peak-torque rpm with throttle above 0.8 on a grade), `veh.brake.temp.warn` (250 C) and `.fade` (350 C or effectiveness under 0.9), `veh.grade.steep`, `veh.altitude.above`, `veh.gear.first` |
| P1 | The tutorial order of the truck's first minute works as the HUD session already built it (engine off, cranking, handbrake) and raises `veh.engine.*` and `veh.parkbrake.*` edges |
| P2 | `veh.overload` from the job's weight against `max_t`, with the brake heat of an overloaded truck (the model has it); a **load weight display** at loading and on the HUD |
| P2 | **Design triggers with a scripted fallback:** `veh.engine.overheat` (lugging raises coolant temperature), `veh.tyre.puncture` (a nail on a gravel diversion), `veh.fatigue.high`, `veh.chains.on` (a chain-up bay and a 30 km/h cap), wipers |
| P2 | The hill-start test of M03: `veh.hillhold.active` and the roll-back fault |
| P3 | Thin-air power loss (exists in the vehicle core) tuned for Ladakh; a tow service with the economy's cost |

## 7. Road and level sessions

| P | Work |
|---|---|
| P1 | **Player-side hairpin events** (`road.hairpin.ahead/entered/passed`, the `Hairpin` road flag exists for the AI); counted by order along the road |
| P1 | The story places: a dhaba at the bend near Kainchi (`kainchi_dhaba`), the village Dhaunikhet (a branch from the Almora road, proposed on the map node "Lodhiya"), two named bends: `teen_dhara_mod` (three springs; the third hairpin after Kathgodam) and `do_peepal_mod` (two peepal trees and a shrine nook; below Garampani); a weighbridge at the Ranikhet entrance; a landslide-warning board on the Nainital road |
| P2 | The depot level piece for the opening: a yard, a glass office, a wall with four rules, the old truck, a workshop; the walk or the dolly |
| P2 | `road.sign.landslide_zone.passed`, `road.narrows.ahead`, `road.single_lane_bridge.ahead` events from the signs and the graph |
| P2 | **Do-Peepal Mod for M17B:** a hairpin with a real drop on the valley side, a shrine nook with two peepal trees on the hill side, a place for a standing figure by the nook; the same bend serves M16 |
| P3 | A Kainchi barrier prop for the fair; chain-up bays; check posts |

## 8. Jobs and economy (inside the UI session or its own)

| P | Work |
|---|---|
| P1 | Story missions as **scripted jobs**: fixed pay (M01), a passenger, a start time, a weather preset, a declared and an actual weight (M10), a licence reward (M03, M15), a bonus reputation list (`STORY_STRUCTURE.md` 4.2) |
| P2 | The overload fine on the weighbridge; the tow cost; a "money below zero" event (`stat.money.below`) |
| P2 | The **distance scale** (open question 11): table km against real km |

## 9. Assets and characters

| P | Work |
|---|---|
| P1 | The Yak 6x4 with green and cream livery and a "Kumaon Hills Transport" decal; the Indian bus (exists) with a window-seat shell |
| P2 | Three character models (Dinesh, Joshi-ji, Ustad) for the depot; Aama and Hima only at a distance; a "truck art" decal sheet (the five 2D things in `ASSET_ORDERS_2026-10-26.txt`) and a painter's UI (M17) |
| P2 | **Dev's figure for M17B:** a standing man in a blue shirt and a woollen cap with a steel tea glass, seen at 15 to 25 m; no face detail needed (fog, backlight)
| P3 | Hira Devi, Hemwati Didi, Bhuwan da as roadside figures (a standing figure at a place) |

## 10. HUD and camera session

| P | Work |
|---|---|
| P1 | The hint cards of the tutorial set (`HC.*`) with the keys from the control table; one card at a time; a card shows 3 s unless the situation lasts |
| P1 | The cinematic bus-window camera rig for the montage (cinematic view 7 exists) and a title card |
| P2 | A subtitle line for spoken dialogue (2 lines of 42 characters) and a message stack (3 lines) |

## 11. Order of work (a suggestion)

1. **Week 1:** the loader, the state, the player and the hint cards (UI); the derived vehicle triggers (driving). Result: M01 plays as text with hint cards on a plain drive.
2. **Week 2:** the loan bar, the logbook screen, mission gating (UI); the bus meeting (traffic); the player-side hairpin events (road). Result: M01 to M04 complete, the logbook fills.
3. **Week 3:** weather mapper and the story weather; closures; convoys; the depot piece; the bus montage; sound bed. Result: the opening and Act 1.
4. **Week 4 on:** Act 2 set pieces with their fallbacks; the radio; voice phase 1; then the regions.

## 12. What the story session leaves behind

`Docs/Story/` (10 files and this one), `Data/Story/` (10 JSON files), and the scripts that made and checked them in `D:\HimalayanTruckSim_UE\claude_temp\story\` (PowerShell: `validate_story.ps1`, `gen_triggers.ps1`, `gen_dialogue_md.ps1`, `gen_logbook_md.ps1`, `gen_opening_md.ps1`, the template `SCRIPT_OPENING.tpl.md`). The scripts live outside the repository (a producer rule: temp files on D: in `claude_temp`); to keep them with the project, copy them to `Tools/story/` (the producer decides: no Python, PowerShell only).

## 13. The award-level pass: what it adds for each session (2026-10-26, evening)

| Session | Work | Priority |
|---|---|---|
| **World / traffic** | the **ambient-event spawner** `world.moment.roll` (zone, time, rarity, cooldown) that plays the 28 moments of `moments.json`; goats, a langur, school children, a wedding band, a convoy salute: all optional props with a single animation; never in a drivable lane | P2 |
| **Road and level** | the 20 original road signs at their placements (`ROAD_LIFE.md`); roadside shrine props with a lamp; a shrine nook and two peepal trees at Do-Peepal Mod (the same bend as M16 and M17B) | P2 |
| **UI** | **reply chips** under 8 of Aama's messages; the **tea list** logbook page and tea rings on the map; a "word of the road" in the loading tips (a recorded Kumaoni word, later); truck name entry at the purchase | P2 / P3 |
| **Audio** | Dev's horn signal (two short, one long); the soft bed under the awe moments; the father's one voice (M17B, lines M17B.010 to M17B.016) | P2 |
| **Assets** | figures: a goat herd, a langur, children, a wedding band, an old man at a shop, a man in a blue shirt with a woollen cap and a steel tea glass (the father, seen at 15 to 25 m in fog and backlight) | P3 |
| **Economy / jobs** | the two tiny favours (a letter for the next village, two litres of diesel) as zero-risk optional jobs | P3 |
