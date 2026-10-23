# World map and start areas

## Status (2026-10-23, in plain words)

- **Works and is tested, no editor needed:** the data (`Data/World/world_map.json`, `progress_rules.json`), the plain C++ core (`Source/HimalayanTruckSim/World/Core`: projection of India, region frames, unlock rules, progress save, the map model with its zoom and mouse hit tests) and 59 tests (`Tests/WorldCore/run_tests.bat`, 4 s, also clean under the address sanitizer). All 7 start areas are checked against the real road network of run `uk71`: each lies on its road, in the left lane, facing along the road, on a level, straight stretch with no junction near, and the road is part of the main network.
- **Written, syntax-checked, not yet compiled in the engine:** the Unreal classes (`World/HtsProgressSave`, `World/HtsWorldMapSubsystem`, `World/HtsCareerGameMode` with the player controller, `UI/HtsWorldMapWidget`, `UI/SHtsWorldMapView`). The editor is busy, so the real build (header tool + compile + link) waits for the main session's GO. Until then they are in the module folder but have never been through the header tool.
- **Waiting for the producer's yes:** the legal outline of India. The map draws a clearly marked **PLACEHOLDER** (typed, coarse, about 0.3 degree) until the Survey of India depiction file is in `Data/Raw/world/` (see "The outline of India").
- **Not done yet:** the real outline, a main menu button for the map (there is no main menu yet: the map is the first screen of the game), pictures from the editor (map screen, spawn headings), the road overview in the zoomed region, Data staging for a packaged build, the Himachal / Ladakh / Nepal-west levels (their squares are on the map, greyed, "coming later").

## What the player sees

1. The game starts: the **map of India** (outline, 57 big cities, graticule). Four **regions** are drawn as squares: Uttarakhand is **open** (gold); Himachal, Ladakh and Nepal (west) are **grey** ("Coming later. Opens with ..."). The side panel says what is selected; the tooltip follows the mouse.
2. Click Uttarakhand: the view **zooms** into the square (0.7 s glide). Its **start areas** appear as markers: three open at the beginning (gold), four locked (grey, "Locked: needs Reputation 200 ..."). More cities appear.
3. Click a start area, then **START HERE** (or double click, or Enter). The career is saved, the map closes and the truck appears on the road of that area (`AHtsCareerGameMode`). Right click, Backspace or Esc go back to India.
4. In game, **key M** shows the same screen with a "YOU" arrow where the truck is (the game keeps running); M, Esc or the button close it. Console: `hts.World.Map`.

## Start areas (decided 2026-10-23, the producer may change them)

The spots were found by `Debug_PickStart` and are checked by `StartAreas_LieOnTheRealRoads` on `scratch/uk_out/uk71/net_prepared.json`. A spot is in the left lane (India drives on the left; `0.25 x width` of a two-way road, `0.375 x width` of a dual carriageway, the same rule as the gantry tool), the truck faces along the road, the stretch of 50 m around it is straight (6 degrees), level (3.5 % game grade) and at least 14 m from every junction pad and 10 m from any other road. The mountain areas use the relaxed "hill" limits (40 m stretch, 12 degrees, 7 %).

| id | name | opens with | road | altitude | nearest city | note |
|---|---|---|---|---|---|---|
| `haldwani_kathgodam` | Haldwani - Kathgodam | open | NH109 (dual) | 460 m | Haldwani 1.9 km, Kathgodam 4.1 km | the NH109 hero road, heading north towards Kathgodam (Nainital itself is not joined to the main network yet) |
| `dehradun_rishikesh` | Dehradun - Rishikesh | open | NH307 (dual) | 361 m | Dehradun 27 km | **the NH7 pieces between Dehradun and Rishikesh are not in the main network yet** (components of 65, 5, 27 km); the nearest NH / SH of the main network is on the Dehradun road west of the city, heading to it. Re-pick when the connectivity session has joined them: `run_tests.bat --filter Debug_PickStart --set anchor=30.20,78.15 --set toward=30.3256,78.0437 --set radius=800` |
| `tanakpur_banbasa` | Tanakpur - Banbasa | open | NH9 | 249 m | Tanakpur 3.7 km, Banbasa 5.9 km | flat Terai freight road between the two border towns, heading to Tanakpur |
| `kashipur` | Kashipur | `terai_freight` (reputation 100) | NH309 | 241 m | Kashipur 2.6 km | industrial Terai (Rudrapur is 50 km east) |
| `kainchi_nainital` | Nainital - Kainchi Dham | `kumaon_hills` (reputation 200, licence 2) | NH109 | 933 m | Nainital 11 km | hill start (limits "hill") |
| `ranikhet` | Ranikhet | `kumaon_hills` | NH | 1705 m | Ranikhet 2.4 km | hill start |
| `pithoragarh` | Pithoragarh | `kumaon_far` (reputation 350, licence 2) | NH9 | 1361 m | Pithoragarh 17 km | far east of Kumaon |

Altitudes are `z x v_scale` and agree with the real places (Tanakpur 262 m, Kashipur 212 m, Pithoragarh 1500 m, Ranikhet 1870 m): the game frame and the heights are consistent.

## The rules (data, not code): `Data/World/progress_rules.json`

Stats the career code feeds: `reputation`, `licence` (1 light vehicles, 2 heavy goods, 3 heavy goods with hill / hazardous endorsement), `money` (Rs), `deliveries`, `km_driven`. A **rule** is a list of minimums that must all hold; `world_map.json` names a rule for every region and start area (`open` = none). Once open, an area **stays open** (its id is remembered in the save), whatever the stats do later. A region without a game level (`playable: false`) says "Coming later" whatever the progress. To add an area or a region: add the entry to `world_map.json` (a start area needs a spot: `Debug_PickStart`), name a rule, run the tests. To change a threshold: edit the number.

| rule | needs |
|---|---|
| `open` | nothing |
| `terai_freight` | reputation 100 |
| `kumaon_hills` | reputation 200, licence 2 |
| `kumaon_far` | reputation 350, licence 2 |
| `himachal` | reputation 500, licence 3 |
| `nepal_west` | reputation 600, licence 2, deliveries 25 |
| `ladakh` | reputation 800, licence 3, money 500,000 |

Debug (non-shipping): `hts.World.SetStat reputation 250`, `hts.World.Unlock ranikhet`, `hts.World.Reset`, `hts.World.Dump`, `hts.World.Map`, and the variable `hts.World.AlwaysChooseStart` (1 = every start of the game shows the start choice, the default until there is a main menu with a Continue button; 0 = a career with a start area continues at its last position).

## Accuracy: what is verified and how

| what | how | state |
|---|---|---|
| start areas on real roads | `StartAreas_LieOnTheRealRoads`: nearest road within the lane offset (0.35 m), road id, class and ref as recorded, left lane, heading along the road (2 degrees), height (0.35 m), straight / level / junction-free stretch, road in the main component. Seven mutants (spot moved 6 m, truck turned round or 30 degrees, wrong class, wrong height, spot in Dehradun city outside the main network, ...) are all caught | passes on `uk71` |
| latitude / longitude of every area = its game x / y | `ValidateWorldMap` at every load and in the tests (frame of the region, 0.1 m) | passes |
| region squares = the landscape of `Data/Regions/regions.json` | `WorldData_RegionsAreTheSquaresOfRegionsJson`: centres, corners (8128 game m from the centre), `playable` follows `status`. **Fails when the regions session moves a centre**: `run_tests.bat --filter Debug_PrintRegions --set print=regions` prints the new lines for `world_map.json` | passes (today's regions.json) |
| place of an area on the game map | latitude / longitude of an area = its game x / y through the frame of the game (equirectangular around the region centre, `Tools/kumaon/geo.py`), the same frame every OpenStreetMap place of the map was put on (0.95 m, B4 of `Docs/MAP_ACCURACY.md`). Distances on the flat game map are stretched by up to 1.4 % east-west and 0.25 % north-south (B1-B3); the map audit has the heights, the cut road network (Dehradun - Rishikesh, Haldwani - Nainital) and the other deviations. `RegionFrame` (World/Core/HtsWorldGeo.h) mirrors that frame and must follow it if the projection of the next regions changes (D5 of the audit) | exact in latitude / longitude |
| projection of the world map | Lambert conformal conic of the Survey of India grid (24 N 80 E, parallels 12.47 and 35.17): round trip 1e-9 degree, true scale on the parallels, distances of five city pairs within 3 % | passes |
| cities | the 27 Uttarakhand-side cities use the coordinates of the OpenStreetMap place nodes the game map is built from; the others are typed (to 0.01 degree) from public knowledge, checked for typos by "inside the outline" and "no two within 5 km" and six against known values; populations are census 2011, rounded, and only order the labels | typed, not machine-checked beyond that |
| outline of India | **PLACEHOLDER** | **not accurate**, see below |

## The outline of India

The legal rule is the official Survey of India depiction (Geospatial Information Regulation Act 2016: Jammu and Kashmir, Ladakh with Aksai Chin and Gilgit-Baltistan, Arunachal Pradesh as India claims them). The only suitable source is the Natural Earth **India point-of-view** countries polygon (public domain). **It is not downloaded: it needs the producer's yes.** Needed: file `ne_50m_admin_0_countries_ind` (GeoJSON, 50 m scale, India's point of view, public domain), from the `natural-earth-vector` repository on GitHub (`geojson` folder; check the exact name when downloading), about 2-5 MB; the 10 m file (about 25 MB) is not needed. Put it as `Data/Raw/world/ne_50m_admin_0_countries_ind.geojson` (the name in `world_map.json`, `outline.file`; `Data/Raw` is not in git). Nothing else changes: the game reads it in place of the typed polygon at start (`LoadGeoJsonOutline` picks the feature with `ADM0_A3` or `ISO_A3` = `IND`, `ApplyOutlineFile` checks that it looks like India), the tests then check every city and area against it (15 km tolerance instead of 60), and the on-screen warning goes. **A shipping build refuses the placeholder** (the map reports an error instead of showing a wrong outline). States and other countries are not drawn.

## Files

| | |
|---|---|
| `Data/World/world_map.json` | outline, 84 cities (tier 1: on the map of India, tier 2: only zoomed), 4 regions, 7 start areas (spot, road, rule) |
| `Data/World/progress_rules.json` | stats and rules |
| `Source/HimalayanTruckSim/World/Core/` | plain C++: `HtsWorldJson` (strict JSON), `HtsWorldGeo` (LCC, region frame, rings, ear clipping, map view), `HtsWorldData` (model, loaders, checks, GeoJSON), `HtsWorldProgress` (rules, progress, save text), `HtsWorldMapModel` (zoom, hit tests) |
| `Source/HimalayanTruckSim/World/` | `HtsProgressSave` (the save slot `HtsProgress`, holds the progress text), `HtsWorldMapSubsystem` (game instance subsystem: data, unlocks, `SelectStart`, `GetSpawnTransform`, `OpenGameMap`, `ShowWorldMap`), `HtsCareerGameMode` (`AHtsCareerGameMode` holds the truck back until a start is chosen and spawns it on the road; `AHtsCareerPlayerController` shows the map, key M) |
| `Source/HimalayanTruckSim/UI/` | `HtsWorldMapWidget` (user widget, no Blueprint asset), `SHtsWorldMapView` (the Slate screen) |
| `Tests/WorldCore/` | `run_tests.bat`, 59 tests; `RoadNet.h` (road network reader, components, stretch checks), `Debug_PickStart`, `Debug_PrintRegions` |

Tests: `Tests\WorldCore\run_tests.bat` (all), `--filter StartAreas`, `--set net=<other net_prepared.json>` (after a new plugin run: geometry is checked, road ids only for the same run), `set HTS_ASAN=1` (sanitizer). Syntax check of the Unreal files without the build tool: `scratch/world_map/ue_syntax_check.py`.

## How to switch it on (needs the main session's GO: it rebuilds the main binary)

1. Build the main target (`scratch/main_compile_check.py 5 check` compiles without linking, `main_rebuild2.sh` links and restarts the editor). The header tool sees the new classes at that build.
2. World Settings of the map Kumaon: **GameMode Override = HtsCareerGameMode** (or set it as the project default in `DefaultEngine.ini`: `GlobalDefaultGameMode=/Script/HimalayanTruckSim.HtsCareerGameMode`). Without it the old `AHtsDriveGameMode` starts the truck at the spot of `Data/Generated/ue_drive_args.json` as before and the world map only exists on `hts.World.Map`.
3. Play: the map shows first, pick an area, the truck appears. In a packaged build `Data/World` has to be staged (`+DirectoriesToAlwaysStageAsNonUFS=(Path="Data/World")` in `DefaultGame.ini`), like the other data files the game reads from the project folder.
4. To check the spawns by eye: pictures of every area from the truck's driver position (heading along the road, in the left lane), then of the map screen (`hts.World.Map`).

Hand-over to the driving session (`AHtsDriveGameMode` is theirs and was not edited): `AHtsCareerGameMode` repeats its 8-line pawn spawn because `MakeSpawn` / `ReadSpawn` are private. If they prefer one place, `ReadSpawn` can ask `UHtsWorldMapSubsystem::GetSpawnTransform` first and `RestartPlayer` can wait while `NeedsStartChoice()`; then the subclass can go.

## Open items / next

- Real outline file (needs the yes), then re-run the tests.
- Compile + header tool for the five Unreal files, then pictures of the screen and of every spawn (needs the editor).
- Re-pick `dehradun_rishikesh` and `kashipur` when the road connectivity joins Dehradun - Rishikesh (NH7) and Kashipur - Rudrapur; the test fails if a spot leaves the main network.
- Draw the NH / SH roads of the zoomed region (a small preview file) so the zoomed map shows where the areas are.
- Main menu: "New career" / "Continue" / "World map" buttons call `ShowWorldMap` / `SelectStart` / `OpenGameMap`; the map is the first screen until then.
- States (optional) from the Natural Earth admin-1 file; more start areas (Char Dham roads once the northern network is joined).
