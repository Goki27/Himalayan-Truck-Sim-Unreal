# World map and start towns

## Status (2026-10-23, in plain words)

- **Works and is tested, no editor needed:** the data (`Data/World/world_map.json`, `progress_rules.json`, the outline file), the plain C++ core (`Source/HimalayanTruckSim/World/Core`: projection of India, region frames, unlock rules, progress save, the map model with zoom, drag and hit tests) and 72 tests (`Tests/WorldCore/run_tests.bat`, 12 s; also clean under the address sanitizer). The three start towns are checked against the real road network of run `uk71`: each start lies on its road, in the left lane, facing along the road, on a level straight stretch with no junction near, and the road is part of the main network.
- **The map is the real map of India now.** The outline is the Natural Earth **India point-of-view** file (the Survey of India depiction), with Nepal, Bhutan, Bangladesh, Pakistan, China, Myanmar, Afghanistan and Sri Lanka as faint land around it, lines exactly as in that file. The 13 MB master (`Data/Raw/world/ne_10m_admin_0_countries_ind.geojson`, read-only, not in git) is cut down once to `Data/World/outline_ne10m_ind.geojson` (647 kB, in git) and the game and the tests read the cut; a test proves the cut is the same land as the master. The placeholder is gone. No OpenStreetMap border or label is drawn anywhere on the map.
- **Compiled by the engine's header tool and compiler, not linked or run yet:** the Unreal classes (`World/HtsProgressSave`, `World/HtsWorldMapSubsystem`, `World/HtsCareerGameMode` with the player controller, `UI/HtsWorldMapWidget`, `UI/SHtsWorldMapView`). `python scratch/main_compile_check.py 5 check` (2026-10-23, editor open, no link, 299 s, log `scratch/world_map/main_compile_check_1.log`): the header tool took all four classes, and the module's unit `Module.HimalayanTruckSim.cpp`, which holds every world map source, compiled with no error and no warning (the compiler's diagnostics file is empty); the driving session's files in the same module compiled too. The editor's own game DLL was not touched. The link (missing library modules would show there) and the first run in the editor (screen, spawn headings) wait for the main session's GO with the final road pipeline.
- **Not done yet:** pictures from the editor (map screen, spawn headings; the pictures in `scratch/world_map/pics` are drawn by the test program, not by the engine), a main menu button for the map (there is no main menu yet: the map is the first screen of the game), the road overview in the zoomed region, Data staging for a packaged build, the Himachal / Ladakh / Nepal-west levels (their squares are on the map, greyed, "Coming later").

## What the player sees

1. The game starts: the **map of India**, opened slightly zoomed in on Uttarakhand (2.6 times the size of the "whole India" view), so the three towns are in the middle and the rest of India is still there and can be moved into view. Real coastline with the islands, faint neighbour countries, a graticule, 57 big cities (27 more when zoomed in), and four **region squares**: Uttarakhand (gold, open) and Himachal, Ladakh, Nepal west (grey, "Coming later").
2. **Three pins**, in the style of the city choice of Euro Truck Simulator 2: **Almora, Nainital, Haldwani**. Each pin is a dot on the town with a card: the name, and one line "Start at 1,368 m - what you drive there" (the altitude of the start, in real metres). The cards that would touch stand in one column beside the dots and are joined to them by a thin line; when a zoom-in spreads the dots apart each card moves to its own dot.
3. **Move and zoom:** drag with the left mouse button; mouse wheel zooms around the pointer; the buttons `+`, `-`, `UTTARAKHAND` (home view) and `ALL INDIA`; keys `+` / `-` (also Page Up / Page Down), `Home` (home view), `End` (all India); right click goes home. The view glides (0.7 s) between the presets; the map cannot be dragged off the screen.
4. **Choose:** a click on a pin or its card selects the town (the side panel shows what you drive, the start road, how far the start is from the town centre, its altitude and position). **START HERE** (or Enter / Space) confirms: the career is saved, the map closes and the truck appears on the road of that town (`AHtsCareerGameMode`), facing along the road in the left lane. While no start is chosen the map cannot be closed.
5. In game, **key M** shows the same screen with a "YOU" arrow where the truck is (the game keeps running); M, Esc at the home view, or the button close it. Console: `hts.World.Map`.

## The three start towns (the producer's choice, 2026-10-23)

The pins are the producer's coordinates. The start spots were found with `Debug_PickStart` (wide, straight, junction-free, main network, in the town or on its main approach) and are checked by `StartAreas_LieOnTheRealRoads` on `scratch/uk_out/uk71/net_prepared.json`. A start is in the left lane (India drives on the left; `0.25 x width` of a two-way road, `0.375 x width` of a dual carriageway, the same rule as the gantry tool), the truck faces along the road, and the stretch of 50 m around it is straight, level and at least 14 m from every junction pad and 10 m from any other road. The preset says how strict: `flat` (6 degrees, 3.5 % game grade), `town` and `hill` are relaxed for hills.

| town | pin | start (lat, lon) | road | start from the pin | altitude of the start | heading | preset | the card says you drive |
|---|---|---|---|---|---|---|---|---|
| Haldwani | 29.218 N, 79.513 E | 29.2236 N, 79.5294 E | NH109 | 1.7 km from the pin | 449 m | north (7 deg) | flat | Wide plains highways, freight yards and city traffic: the easiest start. |
| Nainital | 29.380 N, 79.463 E | 29.3583 N, 79.4718 E | NH109 | 2.6 km from the pin | 1,368 m | north (2 deg) | town | Steep hill roads, lake-town traffic and tourist buses. |
| Almora | 29.597 N, 79.659 E | 29.5911 N, 79.6539 E | SH 37 | 0.8 km from the pin | 1,496 m | north-west (317 deg) | town | Narrow ridge roads, long climbs and tight bends. |

The altitude on the card is the **ground height of the game road at the start** (`z x v_scale`, `v_scale` = 10, i.e. real metres), not the official altitude of the town. The map audit (`Docs/MAP_ACCURACY.md`, 3.5 and D2) has the game ground at the OSM node of each town: Haldwani 433 m (real 424 m), Almora 1,504 m (real 1,638 m: the node is on the valley side), Nainital 2,050 m. **The Nainital start is 2.6 km down the NH109 approach, not in the town: the roads of the town itself are not joined to the main network yet (the audit's finding 6: Haldwani - Nainital and Kathgodam - Nainital have no route).** The card therefore says 1,368 m, the lake town is at about 2,000 m; when the connectivity work joins Nainital, re-pick (below) and the card changes with the data. Decision D2 (altitudes on town boards) is the audit's, not changed here.

The four other start areas of the first version (Dehradun - Rishikesh, Tanakpur - Banbasa, Kashipur, Kainchi - Nainital, Ranikhet, Pithoragarh) were removed on the producer's correction; the unlock rule table stays (below) and is tested with made-up locked areas, so more areas can be added as data.

To add or change a start town: put the pin in `world_map.json` (`start_areas`), find a spot with `run_tests.bat --filter Debug_PickStart --set anchor=<lat>,<lon> [--set toward=<lat>,<lon>] [--set radius=800] [--set spot=flat|town|hill] [--set rank=quality]` (it prints candidate spots with road id, class, ref, `x y z yaw`), copy the numbers, name a rule, run the tests. The test refuses a spot that is off the road, in the wrong lane, turned, on a junction, in a loose piece of the network, more than 4 km from its town (6 km in the data check), or closer than 150 m to another start. A new road network run (`uk72`, ...) can be tried with `--set net=<net_prepared.json>`: geometry is checked, the road ids only for the same run.

## The rules (data, not code): `Data/World/progress_rules.json`

Stats the career code feeds: `reputation`, `licence` (1 light vehicles, 2 heavy goods, 3 heavy goods with hill / hazardous endorsement), `money` (Rs), `deliveries`, `km_driven`. A **rule** is a list of minimums that must all hold; `world_map.json` names a rule for every region and start area (`open` = none). Once open, an area **stays open** (its id is remembered in the save), whatever the stats do later. A region without a game level (`playable: false`) says "Coming later" whatever the progress. To add an area or a region: add the entry to `world_map.json`, name a rule, run the tests. To change a threshold: edit the number.

| rule | needs | used by |
|---|---|---|
| `open` | nothing | Uttarakhand, Haldwani, Nainital, Almora |
| `terai_freight` | reputation 100 | (free for more start areas) |
| `kumaon_hills` | reputation 200, licence 2 | (free) |
| `kumaon_far` | reputation 350, licence 2 | (free) |
| `himachal` | reputation 500, licence 3 | region Himachal Pradesh |
| `nepal_west` | reputation 600, licence 2, deliveries 25 | region Nepal (west) |
| `ladakh` | reputation 800, licence 3, money 500,000 | region Ladakh |

Debug (non-shipping): `hts.World.SetStat reputation 250`, `hts.World.Unlock <id>`, `hts.World.Reset`, `hts.World.Dump`, `hts.World.Map`, and the variable `hts.World.AlwaysChooseStart` (1 = every start of the game shows the start choice, the default until there is a main menu with a Continue button; 0 = a career with a start area continues at its last position).

## Accuracy: what is verified and how

| what | how | state |
|---|---|---|
| outline of India and the neighbours | Natural Earth `ne_10m_admin_0_countries_ind` (India point of view), 13,242,091 bytes, git blob sha1 `852f3fdf92c01811d433e258b1475179184bd9b0`, never edited. `Outline_TheNaturalEarthFileIsTheOneThatWasChecked`: size, India 35 polygons / 8,474 points. `Outline_TheCutIsTheSameLandAsTheMasterFile`: every point of the cut within 6e-5 degree of the master. The game draws the file as it is (only simplified for the screen: Douglas-Peucker at five levels, 0 to 27 km tolerance, islands kept). `WorldData_TheOutlineIsTheSurveyOfIndiaDepiction`: Leh, Srinagar, Gilgit, Aksai Chin, Tawang and Itanagar lie inside the outline, Kathmandu, Thimphu, Dhaka, Islamabad, Lhasa and Colombo outside (a file with other borders fails) | passes; the cut-against-master tests are skipped when the master is not on the machine |
| no foreign border on a player-visible map | only this file draws a border; OpenStreetMap places are used as dots, never lines; the map audit (`Docs/MAP_ACCURACY.md` D6) has the OSM borders against this file | by design; **not legal advice** |
| the pins are the producer's three coordinates | `WorldData_CitiesAndStartAreasLieInIndia`: pin and start strictly inside India; `WorldData_HasNoProblems` (`ValidateWorldMap`): start within 6 km of its pin, inside its region square | passes |
| start areas on real roads | `StartAreas_LieOnTheRealRoads`: nearest road within the lane offset (0.35 m), road id, class and ref as recorded, left lane, heading along the road (2 degrees), height (0.35 m), straight / level / junction-free stretch, road in the main component. Seven mutants (spot moved 6 m, truck turned round or 30 degrees, wrong class, wrong height, spot outside the main network, ...) are all caught | passes on `uk71` |
| latitude / longitude of a start = its game x / y | `ValidateWorldMap` at every load and in the tests (frame of the region, 0.1 m) | passes |
| region squares = the landscape of `Data/Regions/regions.json` | `WorldData_RegionsAreTheSquaresOfRegionsJson`: centres, corners (8,128 game m from the centre), `playable` follows `status`. **Fails when the regions session moves a centre**: `run_tests.bat --filter Debug_PrintRegions --set print=regions` prints the new lines for `world_map.json` | passes (today's regions.json) |
| place of a start on the game map | the frame of the game (equirectangular around the region centre, `Tools/kumaon/geo.py`), the same frame every OpenStreetMap place of the map was put on (0.95 m, B4 of `Docs/MAP_ACCURACY.md`). Distances on the flat game map are stretched by up to 1.4 % east-west and 0.25 % north-south (B1-B3). `RegionFrame` (World/Core/HtsWorldGeo.h) mirrors that frame and must follow it if the projection of the next regions changes (D5 of the audit) | exact in latitude / longitude |
| projection of the world map | Lambert conformal conic of the Survey of India grid (24 N 80 E, parallels 12.47 and 35.17): round trip 1e-9 degree, true scale on the parallels, distances of five city pairs within 3 % | passes |
| cities | 84 cities: the 27 Uttarakhand-side ones use the coordinates of the OpenStreetMap place nodes the game map is built from; the others are typed (to 0.01 degree) from public knowledge. Checked: all inside India or within 15 km of its coast (Kathmandu and Mahendranagar are the two outside), no two within 5 km, six against known values; populations are census 2011, rounded, and only order the labels | typed, not machine-checked beyond that |
| the screen | the model (home view, zoom keeps the point under the mouse, drag, glide, pin layout, hit tests) has 11 tests; `Debug_RenderMap` draws the three views with a software canvas (`--set render=<folder>`) so the layout can be looked at without the editor | passes; **the real Slate drawing has never run** |

## Credits

`world_map.json` carries the credit text: "Made with Natural Earth. Free vector and raster map data at naturalearthdata.com (public domain)." The map screen prints "Made with Natural Earth (public domain, India point of view)" in its corner; the full line is what `UHtsWorldMapSubsystem::GetCreditsText` returns for the credits screen of the game (there is none yet). The source is in `Docs/THIRD_PARTY.md`.

## Files

| | |
|---|---|
| `Data/World/world_map.json` | outline source, credits, home view, 84 cities (tier 1: on the map of India, tier 2: only zoomed), 4 regions, 3 start towns (pin, start spot, road, rule, text) |
| `Data/World/outline_ne10m_ind.geojson` | the cut of the Natural Earth file the game reads (India and 8 neighbours); rebuild: `run_tests.bat --filter Debug_BuildOutline --set build_outline=1` (needs the master in `Data/Raw/world/`) |
| `Data/World/progress_rules.json` | stats and rules |
| `Source/HimalayanTruckSim/World/Core/` | plain C++: `HtsWorldJson` (strict JSON), `HtsWorldGeo` (LCC, region frame, rings, ear clipping, Douglas-Peucker, map view), `HtsWorldData` (model, loaders, GeoJSON, checks), `HtsWorldProgress` (rules, progress, save text), `HtsWorldMapModel` (levels of detail, view, zoom, drag, pin layout, hit tests) |
| `Source/HimalayanTruckSim/World/` | `HtsProgressSave` (the save slot `HtsProgress`, holds the progress text), `HtsWorldMapSubsystem` (game instance subsystem: data, unlocks, `SelectStart`, `GetSpawnTransform`, `OpenGameMap`, `ShowWorldMap`), `HtsCareerGameMode` (`AHtsCareerGameMode` holds the truck back until a start is chosen and spawns it on the road; `AHtsCareerPlayerController` shows the map, key M) |
| `Source/HimalayanTruckSim/UI/` | `HtsWorldMapWidget` (user widget, no Blueprint asset), `SHtsWorldMapView` (the Slate screen) |
| `Tests/WorldCore/` | `run_tests.bat`, 72 tests (4 of them are tools that do nothing unless asked: `Debug_PickStart`, `Debug_PrintRegions`, `Debug_BuildOutline`, `Debug_RenderMap`); `RoadNet.h` (road network reader, components, stretch checks) |

Tests: `Tests\WorldCore\run_tests.bat` (all), `--filter StartAreas`, `--set net=<other net_prepared.json>`, `set HTS_ASAN=1` (sanitizer; the speed check has a wider budget there). Tests that need files outside git (the road network, the 13 MB master) say so and skip when they are missing. Syntax check of the Unreal files without the build tool: `scratch/world_map/ue_syntax_check.py`.

## How to switch it on (needs the main session's GO: it rebuilds the main binary)

1. Build the main target: the compile without linking is done and clean (`scratch/main_compile_check.py 5 check`, rerun it after any change to the module); `main_rebuild2.sh` links and restarts the editor and is the step that needs the GO. `HimalayanTruckSim.Build.cs` has one line for this work: the modules `UMG`, `Slate`, `SlateCore`.
2. World Settings of the map Kumaon: **GameMode Override = HtsCareerGameMode** (or set it as the project default in `DefaultEngine.ini`: `GlobalDefaultGameMode=/Script/HimalayanTruckSim.HtsCareerGameMode`). Without it the old `AHtsDriveGameMode` starts the truck at the spot of `Data/Generated/ue_drive_args.json` as before and the world map only exists on `hts.World.Map`.
3. Play: the map shows first, pick a town, the truck appears. In a packaged build `Data/World` has to be staged (`+DirectoriesToAlwaysStageAsNonUFS=(Path="Data/World")` in `DefaultGame.ini`), like the other data files the game reads from the project folder.
4. To check by eye: pictures of every start from the truck's driver position (heading along the road, in the left lane), then of the map screen (`hts.World.Map`).

Hand-over to the driving session (`AHtsDriveGameMode` is theirs and was not edited): `AHtsCareerGameMode` repeats its 8-line pawn spawn because `MakeSpawn` / `ReadSpawn` are private. If they prefer one place, `ReadSpawn` can ask `UHtsWorldMapSubsystem::GetSpawnTransform` first and `RestartPlayer` can wait while `NeedsStartChoice()`; then the subclass can go.

## Open items / next

- Link and restart (GO of the main session), then the first run: pictures of the screen and of every start (needs the editor).
- Nainital: re-pick the start inside the town when the connectivity work joins its roads (the test fails if a start leaves the main network).
- Draw the NH / SH roads of the zoomed region (a small preview file) so the zoomed map shows where the towns are.
- Main menu: "New career" / "Continue" / "World map" buttons call `ShowWorldMap` / `SelectStart` / `OpenGameMap`; the map is the first screen until then.
- States (optional) from the Natural Earth admin-1 file; more start areas (Char Dham roads once the northern network is joined); a state outline of Uttarakhand around its square.
