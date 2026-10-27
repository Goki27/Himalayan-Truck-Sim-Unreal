# UI system, jobs and economy (2026-10-26)

Producer's order: "I want the best UI, better than ETS; take all the references from there; if it is not being built, start building."
Research and the audit of what existed: `Research/GAME_UI_REFERENCE.md`. Decisions D-UI1 .. D-UI9: `DECISIONS.md`. This file says how it is built, where everything is, what is proven and what is not.

## 1. How it is built

Two layers, so that the rules can be tested without the engine:

| Layer | Where | What it holds | Tested by |
|---|---|---|---|
| Plain C++ cores (no Unreal types) | `Source/HimalayanTruckSim/UI/Core/`, `Jobs/Core/` | texts (en + hi), settings and their file, control rebinding, the screen flow (a state machine that returns *effects*), notifications, loading model, safe file saving, the job data, pay, fuel, the job board, the career with its ledger, the road routes, the trip meter | `Tests/UiCore` (132 tests, `Tests/UiCore/run_tests.bat`, no engine needed) |
| Engine side | `UI/` (Slate screens and `UHtsUiSubsystem`), `Jobs/HtsEconomySubsystem.*` | draws the screens, executes the effects (save, pause, input mode, load), reads the truck's position and speed | compile in a private copy, automation tests `Hts.Ui.Data`, `Hts.Ui.Screens` (pictures) |

Slate, not CommonUI, for the screens (D-UI1): full control of focus, gamepad and Hindi shaping with no Blueprint assets. The font faces are the only imported assets (`Content/HimalayanTruckSim/UI/Fonts`).

Flow: a screen only draws and calls `UHtsUiSubsystem::Post(FlowEvent)`. The event is handled at the start of the next frame (a click never rebuilds the screen it came from). `HtsUi::Flow::Dispatch` returns a list of effects (`SaveCareer`, `AcceptJob`, `StartJob`, `DeliverJob`, `AbandonJob`, `ReturnToDepot`, `PauseGame`, `InputMenu`, ...) and `UHtsUiSubsystem::RunEffect` executes them.

```
Boot -> MainMenu -> (Continue | New career -> name form -> world map: choose start -> Loading) -> Hub (depot)
Hub -> Job board -> (take a job) Prep -> Start -> Drive
Hub -> Garage and company | Fuel | World map | Settings | back to the menu
Drive -> Pause menu (resume, restart, give the job up, settings, map, menu) | Fuel stop (stopped at a pump) | Delivery (arrived or gave up) -> Hub
```

## 2. Screens and their state

State words: **built** = written, compiled, flow and texts tested; **pictures** = drawn offscreen by the automation test (see section 7).

| Screen | Slate class | State |
|---|---|---|
| Boot, main menu (Continue, New, Load, Settings, Credits, Quit), credits and licences | `SHtsMainMenu`, `SHtsCredits` | built |
| New driver form (name, company, difficulty) | `SHtsProfileCreate` | built |
| World map (choose the start, look) | `SHtsWorldMapView` (older) | partly new: Back goes to the form, no half-made save |
| Settings: graphics (presets, resolution, window mode, 15 s auto revert), audio buses, controls (rebinding with conflict swap, keyboard / gamepad), gameplay, accessibility (text size, colour-blind, Devanagari digits), language (English / Hindi at once) | `SHtsSettings` | built |
| Depot (hub) | `SHtsHub` | built |
| Job board: type-ahead town filter (English or Hindi), sort (pay, pay per km, distance, time), urgent filter, card with "your truck can / cannot take this load" and the reasons | `SHtsJobBoard` | built |
| Preparation: truck choice, tank gauge, range against the trip, refuel at a depot pump, Start locked until the truck fits the load and has fuel | `SHtsPrep` | built |
| Fuel stop: price per litre, fill up / +20 / +50 / +100 litres, who pays | `SHtsFuelStop` | built |
| Delivery statement: freight pay, early bonus, late penalty, damage, fines, abandon fee, net, balance, reputation | `SHtsDelivery` | built |
| Garage and company: the six trucks (own / in use / buy with the reason it is locked), balance, reputation, licence, deliveries, kilometres, last ledger entries | `SHtsGarage` | built |
| Pause menu, loading screen (stages, tips, never-going-back bar), question dialogs, notification toasts | `SHtsPauseMenu`, `SHtsLoading`, `SHtsConfirm`, `SHtsNotifyStack` | built |
| Profile slots (several careers) | | **open**: one career, one file (`Saved/Hts/career.json`) |

Look (D-UI6): painted-lorry palette (marigold, saffron, signal red, deep teal on warm near-black and cream), truck-art band at the top and bottom, Teko for headings, Rajdhani for the interface, Noto Sans Devanagari behind both. Everything comes from `HtsUiStyle`; no colour or font is written into a widget. Input: every control is a focusable widget (keyboard, mouse, gamepad), the key hints follow the last device used, Esc / B go back.

## 2a. The main menu (2026-10-27)

The menu is a live shot of the game map: the camera flies about 8 m above a real road ahead of one of the three start areas (random at each start), looking down the road with a slight sway, at 11 m/s of game time (about 40 km/h of the map), through about 700 m of road (30 to 65 seconds); at the end of a pass a black curtain closes and opens again at the start, so the loop never jumps. Reduced screen motion makes the picture nearly still. The panel on the left melts into the world; the screens fade in over a fifth of a second (not with reduced motion).

* Path data: `Data/Ui/menu_paths.json`, cut from the road graph by `Tests\UiCore\run_tests.bat --filter Debug_BuildMenuPaths --set build_menu_paths=1` (the road graph itself is 185 MB and never read by the game). Plain C++: `UI/Core/HtsUiFlyPath.*` (smooth path, look-ahead window that never looks at the camera's own feet, curtain), 9 tests including a hairpin (no turn faster than 12 degrees in a tenth of a second) and every refused input (empty, NaN, repeats, too short).
* Engine side: `UHtsUiSubsystem::SpawnMenuCamera` / the tick; `SHtsUiRoot::SetCurtain`. Without the data file the old slow drift is used.
* Start: boot goes straight to the main menu: Continue (when a career exists), New career, Load career, Settings, Credits and licences, Quit; keyboard, mouse and gamepad; English and Hindi (`-HtsLang=hi` in a recorded run).
* In the main menu the road ahead of the area must be loaded to be seen: World Partition streams around the camera; the curtain hides the first seconds.
* **How the game starts (2026-10-27).** The map Kumaon names `HtsDriveGameMode` as its game mode, which puts the truck on the road at once. `HtsCareerGameMode` (a subclass, same HUD) is the entry with the front end: a `[CoreRedirects]` line in `Config/DefaultEngine.ini` redirects the old name to it (that file is skip-worktree, so the line is local and NOT in git; the permanent fix is World Settings > GameMode Override = HtsCareerGameMode in Kumaon.umap at the next map save). `-HtsDirectDrive` on the command line or the cvar `hts.Ui.FrontEnd 0` gives the old direct start for scripted drives and tests (no menu, no map).
* **Proven in the real editor Play (2026-10-27 02:00 to 02:55, pictures in `claude_temp/out/play_proof/`)**: menu over the live Kumaon road, New career, name, world map (Tab picks a town, Enter starts), loading, depot, job board, truck preparation, drive with the HUD session's instrument cluster. Found there and fixed: the world map crashed the editor (`Array.Add(Array[0])` in its OnPaint), the prep and delivery screens were built before the effect that fills them, the menu camera letterboxed. Not yet seen in the real Play: the pause menu, settings and controls over the world, the Hindi run (`-HtsLang=hi`), the delivery statement after a real arrival, and the map screen after its restyle. In the editor Esc ends the Play session before the game sees it: pause with P there.
* The world map screen is an older widget: it now uses the shared fonts and its fixed texts are in the string table (English and Hindi); the names of areas and their descriptions still come from `world_map.json` in English only.

## 3. Data (tables, not code)

| File | What |
|---|---|
| `Data/Ui/strings.json` | every sentence, `en` + `hi`, `{0}` arguments; a test checks both languages, the placeholders, and that every key a screen asks for exists |
| `Data/Ui/graphics_presets.json` | Low .. Epic as console variables |
| `Data/Jobs/cargo.json` | 19 cargo: class, truck bodies, weight range, fragile, hazard, licence, loading minutes, premium |
| `Data/Jobs/places.json` | 22 places of Kumaon: coordinates, size, what each produces and wants, pumps (`fuel`), start area |
| `Data/Jobs/trucks.json` | 6 trucks as the economy sees them (kerb, load limit, tank, consumption, price, licence) |
| `Data/Jobs/economy.json` | prices, margins, deadlines, late and early rules, fines, fuel price rules, licence and reputation, presets relaxed / normal / hard with their start money |
| `Data/Jobs/routes.json`, `yards.json` | measured on the generated road network (`Debug_BuildRoutes`): 231 routes (km, climb, steepest grade), and the road point of each place |

## 4. The economy model

* **Distance** is real km of the 1:19 map; height is real metres (x10 of the game map). The generated roads are straighter than the real ones, so a route is about 0.6x the real road length (producer decision, see section 8).
* **Freight price** = haul cost x cargo-class margin x cargo premium (x1.2 urgent). Haul cost = fuel (rolling + drag + climb from the truck's mass, bsfc 215 g/kWh, driveline 0.85) x the reference diesel price + wear per km + driver wage for the drive time. Rounded up to tens of rupees.
* **Pay** = price x 0.30 for a company job (the company pays the fuel) or x 1.0 for an own-truck job (you pay the fuel), x the difficulty's pay factor.
* **Deadline** in game minutes: drive time x 1.4 (x 1.15 urgent) + loading time + 20. The game clock runs 19x real time, so a 50 km/h truck takes the "game" minutes the board shows in about a nineteenth of that in play (the longest route is about 23 minutes of play).
* **Settlement**: early bonus (10 % when 25 % of the time is left), stepped late penalty (8 % per 10 minutes, at most 50 %), damage, fines (speeding, overload, red light, wrong side), abandon fee 15 %, reputation +1 per 10 km, +2 early, -5 late, -10 failed.
* **Fuel burn in play** is measured from what the truck really covers: `TripMeter` turns game metres into real km and a climb with a half-metre jitter band; `FuelLitres` turns that into litres at the weight of the load. A test drives a route and checks the burn against the estimate on the board (within 5 %).
* **Pumps**: price = reference x remote markup (higher up) x a small wobble per station and day x the difficulty's factor, kept between 70 and 130. A purchase never goes into debt; a fine, fee or tow can (debt limit Rs 50,000, then "bankrupt").
* **Licence** level 1 / 2 / 3 from reputation (0 / 150 / 400). Money, reputation, licence, deliveries and km feed the unlock rules of the world map (`Data/World/progress_rules.json`) through `SetStat`.

Typical jobs (`--filter Debug_PrintEconomy --set print=economy`): Haldwani to Almora, 7.5 t vegetables: price Rs 8,620, 48 L fuel, own-truck net Rs 4,252, company job pays Rs 2,586, deadline 218 game minutes (about 11.5 minutes of play). Haldwani to Pithoragarh: price Rs 17,090, company job Rs 5,127.

## 5. Saving

Settings, profile and career go through `HtsUi::SaveTextSafely`: write `NAME.tmp`, read it back and compare, keep `.bak1` / `.bak2` only when the old file is itself valid, one rename. Loading takes the main file, then `.bak1`, then `.bak2`, and keeps a damaged file as `.damaged`. Files: `Saved/Hts/settings.json` (only the control overrides are stored), `profile.json`, `career.json` (day, place, ledger, reputation, trucks, tank, the running job with its clock, damage and fines: a game closed on the road resumes the same job).

## 6. Where the code is

```
Source/HimalayanTruckSim/UI/Core/   Strings, Settings, Bindings, Flow, Notify, File     (plain C++)
Source/HimalayanTruckSim/Jobs/Core/ Data, Pay, Fuel, Gen (board), Career, Routes, Trip  (plain C++)
Source/HimalayanTruckSim/Jobs/HtsEconomySubsystem.*   the career in the running game: file, board, fuel, arrival, pumps, stats
Source/HimalayanTruckSim/UI/        HtsUiSubsystem (flow host), HtsUiStyle, SHts*Screens, SHtsJobScreens, SHtsUiControls, SHtsUiRoot
Source/HimalayanTruckSim/UI/Tests/  HtsUiAutomationTests.cpp  (Hts.Ui.Data, Hts.Ui.Screens)
Tests/UiCore/                       the core tests and the integration tests (real data files, real folder on disk)
```

Console (non-shipping): `hts.Ui.Show <Screen>`, `hts.Ui.Start`, `hts.Ui.Lang en|hi`, `hts.Ui.Notify <key>`.

## 7. Proof

* Core: `Tests\UiCore\run_tests.bat` (and `set HTS_ASAN=1` for the address sanitizer). 132 tests: strings, files (a crash in the middle of a save, a damaged main file, a locked file), settings, rebinding, the flow (a random-walk test over every event), notifications, the job data and its consistency, pay, fuel, the board, the career, routes on the real road graph, the trip meter, and the integration tests (the whole flow with real files, a whole job from board to delivery and save, a break in the middle of the road, an empty tank, giving up on the road).
* Engine: the game module compiles and links in the private copy (`claude_temp/scripts/ui_build.sh`).
* Pictures: automation test `Hts.Ui.Screens` (run in `HtsDevUiEd` with `claude_temp/scripts/ui_editor.sh`, no editor lock needed) draws every screen offscreen at 1280x720, 1920x1080, 2560x1080, 3840x2160, in English and Hindi, text scale 1.0 and 1.6, into `claude_temp/out/ui_shots`. Each picture is drawn twice (the second frame is what the player sees: wrapped text finds its width on the first). Both automation tests pass.
* Found by running it in the engine: `FromUtf8` left garbage after every text (fixed here and in the two world-map copies of it), two engine modules were missing in `HimalayanTruckSim.Build.cs` (EngineSettings, RenderCore: the monolithic game build hid it, the editor build failed), the Nainital start had an empty job board (`nainital_market` produced nothing).

## 8. Producer decisions needed (placeholders until then)

1. **Brand and style**: the studio name, game title and the painted-lorry look are my proposal; the three company names (Kumaon Hills Transport, Deodar Cargo Lines, Kosi Valley Movers) are fictional.
2. **Pay scale**: every number in `economy.json` is a placeholder from a cost model (margins per cargo class, the company's 30 % share, start money Rs 15,000 / 25,000 / 40,000 for hard / normal / relaxed, truck prices). Say how fast a first truck should be earned.
3. **Distances** are about 0.6x the real roads (the generated roads are straighter). Keep the pay "per real km" as it is, or scale the pay up to match the real road length?
4. **Languages**: English and Hindi are in. The Hindi was written for the first version and needs a native review before release. More languages (Nepali, Garhwali) are possible: add a column to `strings.json`.
5. **Pumps** are a flag on 12 of the 22 places; the depot in the middle of the hills (Kainchi Dham) has none, on purpose: fuel is far apart up there.
6. **The 19x game clock** in deadlines: the board shows game minutes. Show real play minutes instead?

## 9. Not done / not proven (be honest)

* Looked at: 121 pictures of 26 screens (English, Hindi, 720p, 1080p, ultrawide, 4K, text size 1.6) from the editor build of a private copy; Hindi shaping and the three font families render. Not yet seen: the screens over the live 3D world, the flow clicked through in a real Play session, a gamepad in hand.
* The truck pawn does not yet ask `UHtsUiSubsystem::GetEffectiveKey` for its keys (rebinding changes the setting but not the pawn), the HUD still draws its own pause text, audio buses other than master and the colour-blind filter are not applied, FOV and traffic density from the settings are not read. These are small wiring changes in code other sessions own.
* The truck chosen in the garage is remembered but the driven vehicle is still the one the pawn builds (`heavy_kraz250`); swapping the vehicle at the depot needs the pawn spawn to take a vehicle id.
* Fines and cargo damage have hooks (`AddFine`, `SetCargoDamage`) that the traffic and physics sessions must call.
* Towing, repair, insurance, trailers, cargo shifting and tolls are not in this pass.
* Profile slots and the migration of the old `HtsProgress` save to several slots.
* Packaging: `Data/Ui`, `Data/Jobs` and the font assets must be staged (`+DirectoriesToAlwaysStageAsNonUFS`, `+DirectoriesToAlwaysCook`), and `CommonUI.Debug.CheckGameViewportClientValid=0` silences the CommonUI warning (D-UI8).

## Mouse, input log and the Hts.Ui.Mouse / Hts.Ui.Flow tests (27 Oct)

* Bug found after the producer played by hand: the mouse did nothing. The three empty overlay boxes of `SHtsUiRoot` (screen, question, loading) were hit-testable and lay above the screen, so they took every click; keys were not affected. They are `SelfHitTestInvisible` now. `Hts.Ui.Mouse` draws each screen in a virtual window, hit-tests the middle of every button and row, routes a click the way Slate does and checks that the click on "Free driving" queues its event; it also holds a probe that an empty visible box over a button takes the click and a non-hit-testable one does not.
* Mouse: hover lights the control (the one focus the keyboard also uses), left click confirms, the wheel scrolls lists and changes values, right click and the mouse back button go back (`SHtsScreenBase`), the left button cannot be bound in the controls screen.
* Input log: `LogHtsUi: Input: key X on screen Y` and `... mouse X on screen Y` for the first key and the first click of each screen, `Input mode: menu|game|menu over the paused game` at each switch. A dead key shows as a missing line.
* Console (not in shipping builds): `hts.Ui.Post <FlowEvent>` (FreeDrive, OpenJobBoard, JobAccepted, StartDrive, PauseKey, Resume, ToMenu, ConfirmYes ...), `hts.Ui.PickJob`, `hts.Ui.State`: they drive the real front end in Play without sending keys through the operating system.
* `Hts.Ui.Flow` walks the real `UHtsUiSubsystem`, economy and effects: menu, new career, loading, depot, free driving, pause, resume, to the menu with its question; board, take job, preparation, start (job driving), pause, arrival and statement, back at the depot. The map subsystem and the player controller are not in that test: `AssumeCareerForTesting` stands in for them. The same walk with the real game mode and pawn is still a proof run in the editor.
* Engine at the start (producer decision, 27 Oct): `gameplay.engine_running` ("Start with the engine running") is OFF by default: a drive starts with the engine off, handbrake on, neutral, and the player starts it with the sequence of the HUD session (clutch, hold E). When the setting is ON the front end still calls `AHtsTruckPawn::StartReadyToDrive` (flow effect `ReadyTruck`, only if the setting is ON). Settings file version 2: a `true` written by version 1 was the old default, not a choice, so it is ignored on load (tests `Settings_TheTruckStartsWithTheEngineOff...`, `Settings_AnEngineRunningTrueOfTheOldDefaultIsNotAChoice`).
* Transmission (producer decision, 27 Oct): `gameplay.gearbox_mode` = "auto" | "manual" | "pure" (`HtsUi::GearboxMode`, `Settings.Gameplay.Gearbox`, default manual; the old "manual_clutch" / "clutch" read as pure). Settings > Gameplay has the row (Automatic / Manual / Pure real) with a one-line description that follows the value; the Controls page says the clutch is used only in Pure real and gives the gamepad hint (LB); the pause menu shows "Transmission: ...". Helpers for the drive: `NextGearboxMode` (T), `GearboxModeHudKey` (chip: hud.gear.auto / manual / pure), toast `hud.gearbox_pure`. The vehicle core keeps its own enum `HtsVeh::TransmissionMode` in the same order; the pawn glue maps by value.
* Cab view settings (27 Oct, HUD session): `gameplay.cab_fov` (`Settings.Gameplay.CabFovDeg`, 60 to 110, default 89, slider on Settings > Gameplay) and `gameplay.look_into_turns` (`bLookIntoTurns`, default on); the pawn polls both. Input devices: `controls.devices` (an object of the input-devices layer) is carried verbatim by the settings file; the input.* texts are in the table, the Devices page follows when the input code is in the main tree.
* Settings > Devices (28 Oct, `UI/SHtsDevicesPage.cpp`, tab 7 of the settings screen; the device layer is `Input/`, Docs/INPUT_DEVICES.md): the devices that are plugged in, "press the pedal you want" for steering / throttle / brake / clutch / handbrake / combined pedals, a live bar, calibrate (press and release, press again), dead zone / full at / curve / invert, the wheel turn, force feedback sliders, reset of a device (asks twice), toasts when a device comes or goes (`UHtsUiSubsystem::OnDeviceEvent`). Every change goes through `UHtsInputDevices::SetProfile`; the device layer saves Saved/Config/HtsDevices.json itself, so the `controls.devices` object of the settings file is carried but not needed. Tests: UiCore `Devices_*` (key names, roles, live bar), editor `Hts.Ui.Devices` (a simulated wheel: capture, bind, calibrate, sliders, steal, timeout, unplug, pictures in claude_temp/out/ui_shots/devices). Not on the page yet: the shifter (gates, range, splitter), which needs a "press the gate" capture per position.
* Devices page, lever and keys (28 Oct): the gear lever has a row per control (gates one after another, reverse, range, splitter): press to assign a button of the device, Backspace on the row clears (the last gate goes); a control another job uses is refused with the device layer's sentence. Devices are named by their translated kind (`input.kind.*`, the database name is the fallback). In Controls > Keys a wheel button or a pad key pressed while a key slot waits goes into the slot (`GetCaptureKey`). The `controls.devices` object is gone from the settings file (the device layer keeps Saved/Config/HtsDevices.json).
