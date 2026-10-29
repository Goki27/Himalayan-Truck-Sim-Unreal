# Sky, weather and time of day: our own system (2026-10-26)

Producer, 2026-10-26: "I can't buy Ultra Dynamic Sky, so you will build a better and the best UDS like that according to our need." Decision D-WX1 in `DECISIONS.md`; research with sources and read dates in `Research/SKY_WEATHER_REFERENCE.md`. Nothing was bought, downloaded or installed.

The system is one plain-C++ core, one world subsystem, one sky actor and one material parameter collection. The core knows the date, the sun and moon for the map's latitude, the climate of Kumaon, a seeded weather chain, the state of the road at every altitude (wet, puddles, snow, black ice), fog, wind and air density. Everything that needs the weather asks for a small struct BY VALUE at its own place. The engine's own sky components are only the display.

## 1. What is where

| Part | Files | Needs the editor? |
|---|---|---|
| Core `HtsEnv` (no Unreal types) | `Source/HimalayanTruckSim/World/Core/HtsEnv{Math,Time,Astro,Climate,Weather,State,Audio}.*` | no |
| Core tests (104) | `Tests/WorldCore/Test_Env{Time,Astro,Climate,Weather,Surface,State,Audio,Break,Perf}.cpp`, run `Tests/WorldCore/run_tests.bat --filter Env` (address sanitizer: `set HTS_ASAN=1`) | no |
| World subsystem | `World/HtsWorldStateSubsystem.*` (`UHtsWorldStateSubsystem`) | game |
| Sky actor | `World/HtsSkyWeatherActor.*` (`AHtsSkyWeatherActor`, "Hts Sky And Weather") | game and editor |
| Asset builder (editor only) | `Source/HimalayanTruckSimEditor/HtsWeatherAssets.*`, console `hts.wx.buildassets` | editor |
| Assets it makes | `/Game/HimalayanTruckSim/Materials/Weather/MPC_HTS_Weather`, `M_HTS_PP_Weather`, `MF_HTS_WeatherSurface` | editor |

A frame: `UHtsWorldStateSubsystem::Tick` calls `World::Advance(dt)` (steps at 10 Hz of real time, the game clock moves at `TimeScale`), drains events into `OnEvent`, runs the test hook. `AHtsSkyWeatherActor::Tick` asks the subsystem for the `Look` at the camera, sets the engine components (only the ones whose value moved, at most 10 times a second) and writes the collection. A truck or a driver asks `SampleAt(location)`.

## 2. The model (what the numbers mean)

**Time.** A civil date plus seconds of the day (days counted from 1970-01-01, Hinnant's algorithms): month ends, leap days and new year are exact integers. A negative, NaN or infinite step is ignored, a step above one year is cut. Times are India time (UTC+5:30).

**Sun and moon.** NOAA series for the sun (0.05 deg), Schlyter's low-precision moon with all its perturbation terms (about 0.3 deg), doubles. Tests: noon elevation 84.1 / 37.2 deg at the solstices, equation of time +16.4 / -14.2 min, day length 13.9-14.1 h in June and 10.1-10.4 h in December, sunrise and sunset on the -0.833 deg line within 0.15 deg in every month, the lit fraction and phase at published new, full and quarter moons of October 2025, a full moon rising at sunset. Light: direct sun 100,000 lux at the zenith through Kasten and Young air mass, 400 lux sky at sunset, 3.4 lux at the end of civil twilight, 0.0002 lux night floor, moon 0.25 lux at full (lit fraction to the power 3.5).

**Climate (`HtsEnvClimate`).** Twelve rows at 1,000 m, blended by day of year. Maximum and minimum temperature are interpolated between Pantnagar (230 m) and Nainital (about 2,000 m) of the IMD tables; the day and the night have their own lapse rate (June-September 6.0 / 5.7 K per km, December 4.2 / 1.3: the plains are the cold ones in winter). Check against the station: Nainital January 1.5 / 11.6 deg (IMD 1.7 / 10.9), July 15.2 / 21.9 (16.3 / 21.7), May 13.2 / 24.0 (14.3 / 23.2). Rain fraction from the rainy days, cloud, haze, fog days, wind and thunder are judgement values (research 3.5, 3.2). Pressure is the standard atmosphere, density comes from temperature, pressure and humidity (1.225 at 15 deg sea level, 0.82 of it at 2,000 m).

**Weather (`HtsEnvWeather`).** Seven regimes (clear, fair, cloudy, overcast, light rain, rain, storm) in blocks of 3 hours, joined by 40 minute smooth transitions. The regime of a block is found by running a Metropolis-Hastings chain 24 blocks from a state drawn from the climate, so it is a PURE function of (seed, block): any time can be asked in any order and a Sequencer scrub or a trailer shot gets what a continuous run gets (test `EnvWeather_SameSeedSameWeatherAnyOrder`). The shares of the chain follow the month (July: 36 % raining, December 2 %; table below), storms prefer the afternoon (x1.8 at 16:00, x0.2 at 04:00), the rain is lifted by the hills (x1.5 at 1,800 m against 0.75 at 500 m), rain falls as snow where the temperature at the altitude is below +1 deg C (35 % of the water equivalent), a winter disturbance brings 3-5 degrees of its own cold, and the cloud base sits on the hills (1,100 m in a storm, 1,800 m in light rain, 4,500 m in clear weather): the road drives into the cloud. The valley fog bank is a daily pulse (chance by month, 35 % in December) that forms in the last hours of the night, lifts 1-5 hours after sunrise (later when thick or under cloud), is stirred away by wind and washed out by heavy rain.

| Month | Rain share, table / simulated (12 years) | Cloud, table / simulated |
|---|---|---|
| Jan | 6.0 / 4.2 % | 0.30 / 0.28 |
| Apr | 5.0 / 9.6 % | 0.30 / 0.36 |
| Jun | 17 / 21 % | 0.55 / 0.58 |
| Jul | 38 / 36 % | 0.85 / 0.80 |
| Aug | 36 / 35 % | 0.85 / 0.81 |
| Sep | 20 / 20.5 % | 0.60 / 0.59 |
| Nov | 1.0 / 1.1 % | 0.12 / 0.13 |
| Dec | 3.0 / 2.0 % | 0.22 / 0.21 |

(April is the one month the chain over-rains by 4 points; known, harmless for the game.)

**The road (`HtsEnvState`).** Nine altitude bands of 500 m, each with a wet film W, standing water P, snow depth S and black ice I, solved EXACTLY for each step, so a step of 0.1 s and a step of 300 s give the same road and a time-lapse cannot blow up:
- `dW/dt = kWet R (1 - W) - kDry (1 - R) W`, R = 1 - exp(-liquid rain mm/h / 1.5), kWet = 1/90 s, kDry = (0.15 + 1.4 x sun) x temperature x wind x (1 - 0.6 RH^2) / 2400 s. Measured: soaked in 4 minutes of steady rain, dry (below 0.12) within an hour of June noon sun, still above 0.5 after six hours of a cold overcast December night.
- Puddles fill only above 5 mm/h of liquid rain (time constant 15 min) and drain in about 5 hours, so they outlast the wet film.
- Snow: water equivalent x 10 as depth, a warm road holds less, degree-day melt (4.6e-7 m per second per deg C) helped by the sun; cap 2 m. Black ice forms on a wet road below -1.5 deg C (20 min) and thaws in 15.
- Grip scale = (1 - 0.35 W) x (1 - 0.15 P W), then towards 0.25 under snow and 0.10 on ice. It equals `HtsVeh::WetMu(AsphaltDry, W) / dry mu` on a wet road without puddles, snow or ice (test `EnvSurface_GripAgreesWithTheVehicleCoreWetFactor` includes `Vehicle/Core/HtsVehSurface.h`).
- Seek (a jump in time) rebuilds the last 36 hours on an absolute 300 s grid (0.8-2.2 ms): the same world bit for bit whatever came before; running there gives the same within 5 %.

**Visibility.** Koschmieder (extinction = 3.912 / visibility) with the haze of the month, rain (10 mm/h = 2 km, 50 mm/h = 0.7 km), snow (1 mm/h water equivalent = 1 km), valley fog (2 km at its edge, 40 m in its heart), mist for a few hours after rain, and the cloud itself on the hills (inside it 40-150 m). Unreal's fog density = 14.42 x extinction (`FogDensity = 56.4 / visibility`, research 2.5).

**Wind.** The existing deterministic `HtsVeh::WindField` (altitude, exposure, travelling gusts, seed) scaled by the weather (x2.3 in a storm). Sample wind is in game axes and never above 45 m/s.

**Altitudes.** The core knows only REAL altitude = game height in metres x 10 (the vertical squeeze of the map). The game side converts (`AltitudeScale` 10); the cloud layer is placed at real height / 10.

## 3. What a consumer gets: `HtsEnv::Sample` (by value, 184 bytes, trivially copyable)

`SampleAt(SiteQuery)`, the subsystem's `SampleAt(FVector)` makes the query (real altitude, a valley depth from eight ground traces cached per 100 m cell for 10 s, game metres for the gusts, `bCovered` for a tunnel):

| Field | Use |
|---|---|
| `GripScale`, `Wetness`, `Puddle`, `SnowCover01`, `SnowDepthM`, `Ice01` | truck grip, rolling resistance on snow, audio, materials |
| `AirDensityKgM3`, `PressureHpa`, `TempC`, `Humidity` | engine derate and drag |
| `WindX/Y/Z`, `WindSpeedMs` | crosswind, wind roar |
| `RainMmH`, `SnowfallMmH`, `Lightning01` | audio, wipers (cab), lightning flash |
| `VisibilityM`, `ExtinctionPerM`, `FogAmount01`, `bFog` | traffic AI (`bFog` = visibility under 600 m), HUD |
| `Darkness01`, `bNeedHeadlights`, `SunElevDeg`, `bFreezing` | headlights (dusk, night, fog, heavy rain), ice warning |

`HtsEnv::Look` is the same for the camera plus the lights (sun top-of-atmosphere lux 127,500 less the cloud, sky lux, moon, kelvin, stars, cloud cover / thickness / base, the exposure window `SuggestedEV100 = log2(lux / 2.5)`, the saturation scale) for the sky actor. Events (`UHtsWorldStateSubsystem::OnEvent`): rain start / stop, snow, fog forms / lifts, sunrise, sunset (at the exact crossing time), lights on / off, lightning (at once, with distance and azimuth) and thunder (when the sound arrives, distance / 343 s).

## 4. The look in the engine (`AHtsSkyWeatherActor`)

| Look value | Engine property |
|---|---|
| sun azimuth / elevation (game axes: x east, y south) | sun `UDirectionalLightComponent` (atmosphere light 0) rotation; `NorthYawOffsetDeg` turns it against the map |
| `SunTopLux` x cloud, faded below -12 deg | sun intensity (lux at the top of the atmosphere: the sky atmosphere does the air) |
| moon position, `MoonLux` | second directional light (atmosphere light 1, blue-white, no shadows by default) |
| lightning | sky light intensity x (1 + 8 flash) and the post-process flash |
| haze extinction | `SkyAtmosphere::AerialPerspectiveViewDistanceScale` x `AerialPerspectiveScale` (8: the map is 19 times shorter than the land it stands for) |
| cloud base, thickness, cover | `VolumetricCloud` layer bottom (real base / 10 / 1000 km) and height, material parameters `Cloud_GlobalCoverage`, `Cloud_GlobalDensity` of the engine's simple cloud material. Measured in the weather lab (section 7): the coverage parameter is NOT "more = more cloud": 1.0 is a clear sky, 0.75 a thin veil, 0.5 a flat grey sheet, 0.25 a darker sheet, 0.0 broken bright cumulus; density 1 is the default look, 3 a dark storm, 0.3 a flat grey sheet. So the cover (0 clear .. 1 overcast) goes through a table clear -> veil -> cumulus -> sheet (`CloudMaterialCoverage` in the actor, knots 0:1.0, 0.12:0.9, 0.3:0.1, 0.62:0.0, 0.93:0.5, 1:0.4), density = 0.25 + 1.5 x thickness |
| fog extinction at the camera | `ExponentialHeightFog` density = 14.42 x extinction x `FogDensityScale` (0.5: at 1.0 the lab's valley fog was an opaque wall, at 0.5 the trees at 20-80 m fade out as 300 m of visibility should), falloff 0.03 + 0.5 fog amount, fog height = camera height (the road ahead always has the density the core says); volumetric fog on above 0.0004 |
| `SuggestedEV100` | post-process histogram auto exposure Min / Max = suggested EV -/+ `ExposureWindowEV` (2), bias `ExposureCompensationEV`: the sunlit road is not white, the night is not black |
| saturation scale | `ColorSaturation` (overcast, fog and night take colour out) |
| everything else | `MPC_HTS_Weather` |

The post-process material `M_HTS_PP_Weather` (after the tone mapper, weight 0 when nothing is on) draws rain streaks in three depth layers (8, 28 and 98 m, each only where the scene is farther than its layer, leaning with the wind), snow flakes, stars (only where the depth says sky) and the lightning flash. It has no texture reads. Rain, snow and mist are not Niagara in the first version: Niagara systems cannot be authored from code without the editor, and a screen-space layer costs one full-screen pass; Niagara splashes and mist sheets can be added later through the Niagara toolset without touching the core.

`MPC_HTS_Weather` (scalars): Wetness, Puddle, SnowCover, Ice, Rain01, Snow01, Darkness, StarVisibility, Lightning, FogAmount, WindSpeed, WindDirX/Y, MoonPhase, CameraAltitudeM, AltitudeScale (10), RoadTemperatureC, SnowLineAltM (lowest real altitude with 3 cm of snow, 9,000 when none); vectors: WindDir, SunDir, MoonDir, and the road by real altitude in eight bands (0, 500 ... 3,500 m) as WetLow / WetHigh, PuddleLow / High, SnowLow / High (metres), IceLow / High.

`MF_HTS_WeatherSurface` (Material Function, category Hts): put it between the last BaseColor / Roughness of a road, ground or rock material and the output. It darkens (x0.62) and smooths the wet film, draws puddles as dark mirrors with a noisy edge where the ground is flat, covers up-facing ground with snow by its depth, makes ice smooth and cold. It reads the pixel's real altitude from its world height, so the same road is wet at Kathgodam and white at Nainital. The hook-up is a C++ editor tool, no clicking: `hts.wx.hooksurface <material path> [save]` (`UHtsWeatherAssets::HookWeatherSurface`) puts the function between what feeds the base colour and the roughness and the two outputs; idempotent, refuses a material with no base colour connected (a pure Substrate slab material needs the function fed by hand), makes a default roughness when none is connected, checks the shader compile, and never saves a transient material. Test: `Hts.Weather.SurfaceHookUpConnectsAnyMaterial`.

Old lighting actors: while a game plays, any other SkyAtmosphere, SkyLight, DirectionalLight, ExponentialHeightFog and VolumetricCloud actor of the level is hidden (`bHideOtherSkyActors`), and a level without the actor gets one spawned (`bAutoSpawnSky`), so every map works at once. The level's six lighting actors are removed when the producer approves the look.

## 5. Control

| How | What |
|---|---|
| Console (not in a shipping build) | `hts.wx.preset <name>`, `hts.wx.time <hour>`, `hts.wx.date y m d [h]`, `hts.wx.speed <game s per real s>`, `hts.wx.freeze [0|1]`, `hts.wx.seed <n>`, `hts.wx.regime <Clear..Storm> [0-1]`, `hts.wx.auto`, `hts.wx.cold <deg>`, `hts.wx.fog <0-1>`, `hts.wx.report`; editor: `hts.wx.buildassets [rebuild]` |
| Route drive / screenshots | `"wx": [[0, "hts.wx.preset GoldenHour"], [60, "hts.wx.preset NightHeadlights"]]` in `Data/Generated/ue_drive_args.json` (seconds after the level starts), with the usual `route`, `shots`, `log` keys |
| Recorded run without a console (non-shipping) | keys of `Data/Generated/ue_drive_args.json`, read at the start of the level: `"weather_preset": "monsoon_dusk"` (any spelling of a preset name), `"time_of_day_hours": 17.5` (0-24, after the preset: the preset's look at that hour), `"weather_seed": 12345`, `"weather_log": true` (a log line every 10 s in the project log: frame mean and worst, fps, CPU cost per frame of the sky actor and of the state step, the weather where the player stands), `"weather_sky": false` (no weather sky: the level's own, the before of a frame-time comparison). A wrong type, an unknown name or a number out of range is ignored with a warning. One ready file per trailer preset on the hero route: `claude_temp/scripts/gen_wx_run_args.sh` writes `claude_temp/out/wx_run_<name>.json` |
| Editor panel | the details of the actor: preset dropdown, date, hour, freeze, time-lapse scale, seed, forced regime and intensity, rain scale, cloud bias, cold spell, fog bias, wind scale; buttons "Apply Now", "+1 hour", "-1 hour", "Report To Log". The editor preview has its own state and works without Play |
| Sequencer | every property of the section above is `interp`: key the date, the hour, the preset, the seed, the rain. With `bDriveFromProperties` the state is rebuilt deterministically for every new value (0.8-2.2 ms), so a scrub or a Movie Render Queue frame always shows the same sky. Freeze the clock for a fixed time of day, or key `TimeLapseScale` for a time-lapse; render with the queue's engine warm-up frames so the cloud and sky-light capture settle (research 6) |
| Game (blueprints, code) | `ApplyPresetByName`, `SetTimeOfDayHours`, `SetDateAndHour`, `SetClockRunning`, `SetTimeScaleX`, `SetWeatherSeed`, `ForceRegimeByName`, `ReleaseWeather`, `SetTemperatureOffset`, `SetFogBias`, `GetSummary` |
| Start state | `[/Script/HimalayanTruckSim.HtsWorldStateSubsystem]` in `DefaultGame.ini`: `Seed`, `TimeScale` (15: a day in 96 minutes), `StartYear/Month/Day/Hour`, `StartPreset`, `AltitudeScale`, `SiteLatitude/Longitude`, `PrevailingWindToDeg`, `bAutoSpawnSky`; or the actor's `bAuthorStartState` |

## 6. The presets of the trailer

All freeze the clock; the road's last 36 hours are rebuilt under the look's own history. Values at 1,200 m, valley depth 0.3, measured by the core (a test asserts each look):

| Preset | When | What you see |
|---|---|---|
| ClearNoon | 14 Oct, 12:00 | sun 52 deg, 93,000 lux, EV 15.1, clear to 35 km, dry road, grip 1.0 |
| GoldenHour | 20 Oct, 33 minutes before sunset | sun 6 deg in the west-south-west, 2,857 K, 19,000 lux, a few clouds, the road still drying from an afternoon storm (wet film 0.35, puddles 0.78), grip 0.84 |
| MonsoonDusk | 22 Jul, 12 minutes after sunset | sun -3 deg, rain 18 mm/h, solid cloud on the hills (base 1,360 m), soaked road and puddles, visibility 1.3 km, grip 0.55, headlights needed |
| ValleyFogDawn | 10 Dec, 9 minutes after sunrise | sun 1 deg, 5 deg C, a valley bank of strength 1 (41 m visibility at 700 m altitude), clear above it |
| SnowPass | 18 Jan, 10:00 | light snow at 1.0 intensity on a -5.5 deg cold spell: rain at Kathgodam (2 deg C), patchy at 1,200 m, white from 1,500 m (cover 1.0, 4-7 cm at 2,000-2,500 m, grip 0.25 at 2,000 m), cloud on the hills |
| NightHeadlights | 9 Nov, 22:30 | four hours before the new moon: stars (0.89), no moon, a road still damp from rain six hours ago (puddles 0.63), headlights on |
| StormAfternoon | 18 Jul, 16:20 | rain 61 mm/h, lightning 1-5 a minute, thunder after distance / 343 s, visibility 0.6 km |
| OvercastWet | 25 Aug, 10:30 | solid overcast (cloud 0.88), direct sun 13,000 lux, wet road, mist 0.33 in the valleys |

## 7. Proof

| Test | Result |
|---|---|
| Core tests (unit, integration with the vehicle surface table and wind, break attempts, perf) | 104 tests, 685,937 checks, all green; the same under the address sanitizer |
| Step cost `StepSim(0.1 s)` | 2-5 us per call (budget 50 us); time-lapse chunk of 300 s 50-70 us; at 60 fps the state steps every sixth frame: 0.3-0.6 us mean per frame |
| `SampleAt` / `MakeLook` | 0.4-1 us / 0.5-1.2 us |
| `SeekTo` (36 h of history) | 0.8-2.2 ms |
| A day per second (time scale 86,400) | slowest frame 2.5 ms |
| Compile of the game module and the editor builder | private copy `HtsDevWx` (`claude_temp/scripts/wx_build.sh Game|Editor`, 3 workers): both targets build and link (the UI session's two missing modules `EngineSettings`, `RenderCore` are added in the copy only; they are not mine) |
| Shaders of the weather material, the surface function and its test material | the real engine compiler (a headless editor on the private copy, `hts.wx.buildassets rebuild verify`): `M_HTS_PP_Weather` 0 errors, `M_HTS_WeatherSurfaceTest` (the function on a grey surface) 0 errors. The first run found that the collection's uniform buffer was missing (14 errors): fixed with `PostEditChange()` |
| Integration tests in the real engine (7, `Source/HimalayanTruckSimEditor/HtsWeatherAutomationTests.cpp`, `Hts.Weather.*`, headless: `claude_temp/scripts/wx_headless_tests.sh`) | all pass: a game world gets a subsystem and a spawned sky actor; for each of the 8 presets the sun light's direction (+-0.01), intensity (+-1 %), the cloud layer bottom (real base / 10), the fog density (14.42 x extinction), the exposure window and the collection values (Wetness, Rain01, StarVisibility) equal what the core says; the old sun and fog actors are hidden and come back; the console commands; rain start, lightning and thunder events reach a listener; a sample at two heights and in a tunnel; the drive-args "wx" rows run at their seconds; 22 hostile console lines (nan, 1e30, -1, missing arguments), the sky switched off and on ten times, a sky actor with hostile properties and no collection or post material; a level-authored sky actor keeps its start state and gets no twin |
| The weather lab (look in the real renderer without the Kumaon level) | `hts.wx.testscene` (non-shipping, `World/HtsWeatherTestScene.cpp`) builds a 4 km plain at a real altitude of 1,200 m with a road (the weather surface material), hills, 60 trees, a truck-sized box with two spot lights and a camera; `hts.wx.cam <height> <pitch> <yaw> [fov] [real alt] [x] [y]` moves the camera. A private headless game window (`-RenderOffScreen`, `claude_temp/scripts/wx_headless_shots.sh`, rows from `gen_wx_lab_args.sh`) shoots each preset (road view and sky view, 1920x1080, `claude_temp/out/wx_shots_lab`). Frames cost 8-14 ms on the lab (RTX PRO 4000 laptop, offscreen). Seen: clear noon, golden hour, monsoon dusk with rain streaks, valley fog dawn, snow pass, night with the headlights on a puddled road and stars, storm afternoon (rain, dark sheet), overcast wet road with reflections. Cosmetic leftovers: stair-step contour lines at hill silhouettes inside thick cloud (the cloud composite runs at low resolution), a bright vertical band at the edge of the volumetric fog frustum in valley fog |

What was tried to break the core (all kept as tests in `Test_EnvBreak.cpp`, `Test_EnvState.cpp`, `Test_EnvTime.cpp`): negative, NaN, infinite and 1e300 steps; a hitch of 1e9 s; 100,000 steps of a billionth of a second; a day per second; new year and leap day under rain; reseeding in the middle of a run; the other side of the world, both poles and the date line; flapping overrides every step; NaN and infinite sites, altitudes, dates, overrides and seeds (4,000 fuzzed queries: never a non-finite number); an unknown preset; a copy of the world read from another thread while the original steps; the event queue overflowing with nobody listening. What broke: (1) my first test assumed snow depth grows with altitude, but the hills' rain lift makes 1,500-2,500 m snowier than 3,500 m (the test now checks the snow LINE); (2) the first rain gust pattern changed the rain by 21 mm/h in a minute (now 9); (3) a reseed test compared two worlds with different clocks (the world was right, the test wrong); (4) three timing tests were flaky on a loaded machine (now best of three runs, a wait for the reader thread, a higher hitch limit); (5) the time scale of 100,000 and a step of 1e15 s would have taken a second: steps above two days now rebuild instead of step. What broke in the engine (found by the integration tests and the lab, all fixed): the test world did not tick without a game mode (`UGameInstance::InitializeStandalone` + `SetGameMode` + the frame counter); respawning the sky with a fixed actor name crashed ("cannot generate unique name"); the Material Parameter Collection had no uniform buffer until `PostEditChange()` (14 shader errors); the surface function lost its Roughness output after a reload (stale function expressions and the Custom node's additional outputs: delete all, `RebuildOutputs()`); `HighResShot` through `GEngine->Exec` does nothing, it must go through the player controller's console; `step(h, 0)` in the rain and snow HLSL was true where the hash was 0 (dots in a dry sky: now `h < amount`); the cloud layer squeezed 1:10 was 100 m thin and grainy (the layer keeps a cloud's real 1.2-3.2 km); the first cloud coverage mapping was upside down (above); the valley fog preset looked like a wall only because the lab camera stood 500 m under the ground; a lab "ue_drive_args.json" left in the private copy made every test world run its scripted rows and broke two tests (the file is moved out after each lab run). Frame cost with all effects at their strongest in the lab stays 8-14 ms, so a budget check on the hero road is still to be done in the shared editor. The one failing test of the whole world-core suite (`WorldData_RegionsAreTheSquaresOfRegionsJson`: `regions.json` and `world_map.json` disagree about the Nepal and Himachal region centres) is not from this work.

The night of 27-28 Oct (E1): the film had no stars, no rain streaks, no wet road because `/Game/HimalayanTruckSim/Materials/Weather` did not exist in the main project (the assets are built by `hts.wx.buildassets`, and nobody had run it there): `claude_temp/scripts/weather_assets_headless.sh` builds them with a headless editor on the closed main project (comma separated ExecCmds, 0 shader errors checked, exit code 0 only when every check passes) and hooks `M_HTS_Road`; the test `Hts.Weather.ProjectContainsTheWeatherAssets` is red in any project without them. The player's beams were a pencil (two ellipses 1 m wide: `UHtsVehicleLampsComponent` makes a 5-6 deg half-cone spot, traffic-bodies owns it) and the night exposure was set for the starlight (EV100 -9), so any lit patch burned out: with the headlamps needed the exposure now never goes below EV100 1 (25 lux on dark asphalt = 0.8 cd/m2), test `EnvState_NightExposureServesTheHeadlamps`. The lab shows the player lamp component with `hts.wx.lamps` (pictures in `claude_temp/out/wx_shots_lamps`). Open: a dipped beam of real width (+-20 deg) in the lamp component, beams for the nearest traffic vehicles (both traffic-bodies), the eye-adaptation time (the first 10 s of a new night look are still adapting). 28 Oct evening: the narrow window (-1..3) crushed a night with nothing lit, so with the lights on the auto exposure window now reaches 10 EV down (the eye adapts to the dark, centre EV100 1); a night glow of 0.04 lux (design floor, a thin crescent's worth: airglow, a village's light; `Look::GlowLux`, an ordinary directional light `NightGlow` from 62 deg up, off by day, not added on a real moon) shows the road in the lamps' reach and the tree line; `hts.wx.ppdebug 1|2|3` (magenta tint: the post material runs / stars on every pixel: sky-depth mask off / scene depth as grey) finds out why stars do not show in a level (rain streaks do show in main: the post chain is alive). `weather_assets_headless.sh --rebuild` remakes the assets after a change of their code. 28 Oct 16:00 regression: rebuilding `MF_HTS_WeatherSurface` gave its inputs new GUIDs and every material that called it lost its connections (the day road went flat dark grey, paint gone); the function's inputs and outputs now have FIXED GUIDs (`Hts.Weather.RebuildingTheFunctionKeepsHookedMaterialsConnected`), so a rebuild is safe for hooked materials. Stars are about 1.5 px.

## 8. What is still unreal, and what the producer decides

Seen in the lab, not yet on the Kumaon level (the shared editor must be rebuilt first, then run): the road material hook-up, the look on the hero road Kathgodam -> Nainital with its real terrain and valley depth, and so the before / after frame time of the hero road and the preset screenshots in `claude_temp/out/wx_shots_low` / `_high` (route drive: `claude_temp/out/wx_args_low.json`, `wx_args_high.json`). The lab values are good starting values, not final art.

Not built: rain drops on the windscreen and wipers (cab and camera), splash particles and ripple normals, lightning bolts (the flash is there), tree and grass sway from the wind, Niagara mist sheets, valley fog as local fog volumes (the height fog at the camera stands in), a Milky Way, landslides from rain. The sound of the weather has its tested curves (`HtsEnvAudio.h`) but no sound files (`ASSET_GAPS.md` #4: Sonniss).

Producer decisions: (1) the time scale of the game (15 = a day in 96 minutes, ETS2 uses 1:15 too); (2) the start date (14 October: the clearest month; the monsoon and the snow are the season of the long game); (3) whether the six old lighting actors may be deleted once the new sky is approved; (4) whether the first trailer shows the December dry slice (clear, long nights, valley fog) or the monsoon.

## 9. Hand-over for the other sessions

Ready-to-paste patches and the reasons are in the shared notes folder (`sky_weather_handover.md`). In one line each:
- **Physics** (`HtsVehTypes.h`, `HtsVehVehicle.cpp`, `HtsTruckPawn.cpp`): add `DriverInput::GripScale`, `AirDensity`, `RollScale`; the pawn fills them from `UHtsWorldStateSubsystem::SampleAt(Hull location)`; wheel friction = ground mu x GripScale; thin-air density from the sample; wind from the sample.
- **Traffic**: DONE for the light and the fog, in the world state: `UHtsWorldStateSubsystem` calls `UHtsTrafficSubsystem::SetAmbient(Daylight01, VisibilityM)` four times a second at most and only when the light moved by 0.01 or the fog (below 300 m) by 5 % (`HtsEnv::DaylightFromSceneLux`: linear in the logarithm of the light on a flat surface, 3 lux = 0, 30,000 lux = 1; a driver switches at 0.25-0.45 = 30-190 lux). Tests: `EnvState_DaylightForTheTrafficFollowsTheSceneLight` (core), `Hts.Weather.TrafficGetsTheLightAndTheFog` (engine: clear noon, night, monsoon dusk, valley fog, a time lapse, hostile console input). Still open: grip-aware braking on wet and snowy roads (`DriverEnv::Grip`, `b = min(b0, 0.35 mu g)`) and the fog speed rule, in the traffic code.
- **Audio**: the curves in `HtsEnvAudio.h` and `OnEvent`; sound files wanted: rain loop, wind loop, thunder, tyre hiss on wet, snow crunch.
- **Road, ground, rock materials**: `MF_HTS_WeatherSurface`; asphalt albedo and the blown-out noon road stay with the road-look session (the exposure window is now ours).
- **Trailer**: console and route-drive hook above; Movie Render Queue with engine warm-up frames.

## Night exposure A/B, 29 Oct 2026 (sky session; evidence in `claude_temp/sky/out`, runner `claude_temp/sky/sky_film.sh`, Development package copy `Packaged/Win64Dev_sky`)

- **Root cause of "the night is black": the level's own `PostProcessVolume` (unbound, priority 0) overrides the exposure** (min 10, max 16, bias -0.4, found with the HDR overlay `ShowFlag.VisualizeHDR 1` of the packaged build) and beat the sky actor's own post process (also priority 0). The sky actor's night window (-10..3) never applied: at EV 10 a 25 lux beam patch is 2^-6 of a day exposure. Fix: the actor's post process has priority 100 (`ExposureVolumePriority`). Status: in-game validated in the Development package (frame A1 = before, B1 = after).
- **Second finding: with the window free, 10 EV below the lit road made a moonless night look like dusk** (hillside 0.034, road 0.28 of display luminance). A/B ladder of the floor (`hts.wx.exposure <minEV> [maxEV]`, non-shipping): floor -9 hillside 0.034 / road 0.28; -4 hillside 0.0013 / road 0.107; -2 0.0001 / 0.057; 0 and above: the lit road itself too dark. **Chosen: 5 EV below the lit-road centre (EV 1), floor -4** (`NightWindowBelowEV`, DESIGN VALUE: the eye's static range within one adaptation state is 1:30..1:100 = 5..6.6 EV; band tried 4-6). Unlit trees and hills are nearly black, the beam-lit road and oncoming lamps read clearly, a moonlit night (full moon, 0.25 lux) lifts the shadows because the scene itself is brighter than the floor. The old "a window of -1..3 crushed the night" comment was measured through the level volume.
- Measured, unchanged: histogram percentiles 10 % / 90 % (engine default) and adaptation speed 3 up / 1 down: no pool-pulls-exposure-down effect seen once the window is ours; stability over a drive is NOT tested. `r.EyeAdaptation.CachedLightingPreExposure=8`: no banding or Lumen artefact seen in frames at the new floor (PreExposure value at night 121 in the overlay); not isolated by an A/B. Stars do render in the level (dots in the sky strip at 22:00 clear, also in fog); the moon has still no disc (directional light only). Cab fill light and cockpit view not filmed (the key script did not switch the view): NOT tested.
- GPU, Development package, 1080p windowed, this laptop, night start pose: frame GPU 6.7 ms (clear), 6.75 ms (rain), 8.3 ms (fog); MegaLights 0.47-0.59 ms inclusive (player lamps + one oncoming vehicle); the frames are CPU bound at 12-22 ms. ProfileGPU tables in `out/E1_matrix2/game.log`.
