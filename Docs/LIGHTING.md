# Lighting: headlamps, night exposure, overcast daylight, wet roads (2026-10-30)

The headlamp, exposure and sky-light work of the "sky" session (Phase 5 of the real-scale directive), written so a new team or session can continue without the chat history. The producer's rule applies to every number: a primary source or a measurement, otherwise a design value listed as a risk. Classes: **S** source read, **S2** source known second-hand, **M** measured by us, **P** physics from S/M numbers, **D** design value (risk), **E** estimate (risk).

Sky, weather, presets and the road-wetness model are in `WEATHER_SYSTEM.md`; this file covers what lights the scene and how it is exposed.

## 1. What is where

| Piece | Code | Tests |
|---|---|---|
| Lamp core (beam shapes, drawn spots, lamp states, lens luminance) | `Plugins/HtsTraffic/Source/HtsTrafficCore/Public/HtsLamps.h`, `Private/HtsLamps.cpp` | `Plugins/HtsTraffic/Tests/Test_Lamps.cpp` (run `Plugins/HtsTraffic/Tests/run_tests.bat --filter Lamps`) |
| Lamps in the engine (spot lights, lens discs, lens glow tick, cvars) | `Plugins/HtsTraffic/Source/HtsTraffic/Private/HtsVehicleLampsComponent.cpp` | in-game frames (section 8) |
| Exposure, sky light amounts, overcast boost and tint | `Source/HimalayanTruckSim/World/Core/HtsEnvState.cpp` (`World::MakeLook`) | `Tests/WorldCore/Test_EnvState.cpp` (run `Tests/WorldCore/run_tests.bat`) |
| Applying them to the engine | `Source/HimalayanTruckSim/World/HtsSkyWeatherActor.cpp` (`ApplyLook`) | in-game frames |
| Wet look numbers | `Source/HimalayanTruckSim/World/Core/HtsEnvWetLook.h` (pinned to the HLSL of `MF_HTS_WeatherSurface` by a test) | `Tests/WorldCore/Test_EnvWetLook.cpp` |
| Graphics default (Epic) and the fog grid at High | `Source/HimalayanTruckSim/UI/Core/HtsUiSettings.h`, `Config/DefaultScalability.ini` | `Tests/UiCore/Test_Settings.cpp` |

Commits on main (not pushed): 84dc6f837 lamp core (lens luminance, AIS-010 refit, UMTRI fall-off), ed206bfc1 lens glow in the component, 9e83545a0 the drawn beam refitted to UMTRI, 39f5c14aa then db25a217e night exposure floor, 0be459495 overcast diffuse light, 45a8adbed StormInCloud / StormBelowCloud, 4ef73c798 wet look + frozen-clock surfaces, 9901bd862 / 55e546297 Epic default, 303c37e8b the overcast tint and this file; proof frames in `Benchmarks/2026-10-30_lighting/`.

## 2. The dipped beam

India is left-hand traffic: every R112 / AIS-010 table is mirrored (the kerb is on the left, the cut-off rises on the left).

**Shape** (`DippedBeamShare`, used by the AI, the tests and the lens glow): 20,000 cd peak, cut-off line at the aim (R48 6.2.6.1.2: -1.75 % for lamps over 1 m), rising 15 deg to the kerb side up to 1.6 deg; a 0.35 deg rise under the line; the road ahead falls off as the **UMTRI-2003-37 median** (below); across the beam a 1.5 deg kerb-side hot spot, narrower on the oncoming side (AIS-010 caps 50R and 75R).

**Drawn beam** (`HeadlampSpots`, what the engine renders): 8 round spot lights a lamp (the first shadowed, the other seven shared by both lamps without shadows: 9 lights on the player's truck), fitted by `Debug_FitTheBeamSpots` (`run_tests.bat --filter Debug_FitTheBeamSpots --set fit=1`, about 90 s) to: the AIS-010 / R112 points, the UMTRI median (rows 1 D .. 5 D, 30 deg each side, x 1.16 for the truck lamp), one lamp's flux under 1,000 lm, the road guards. Result: rms natural-log error 0.57 against UMTRI (a factor 1.8); the old table was 1.03 (2.8: a hard-edged 17,899 cd disc and verges 2-6 times too bright). The hot spot's edge is soft (inner 1.49 of outer 3.00 deg).

**UMTRI-2003-37** (Schoettle, Sivak, Flannagan, Kosmatka, Nov 2003; 20 European halogen low beams, sales-weighted, 12.8 V; Table 4, the PDF saved by the producer and checked): median peak 17,250 cd at 2 D; relative to the peak 0.85 / 0.63 / 0.50 / 0.37 / 0.30 / 0.24 at 2.5 / 3 / 3.5 / 4 / 4.5 / 5 D [S]. Beyond 5 D (not printed) the last degree's e-fold 2.2 deg is carried on [E]: a truck lamp 1.19 m up sees the road 10 m ahead at 6.8 deg, inside that tail. Result: the road 10 m ahead gets 2.2 lx from one lamp (was 6.7).

**AIS-010 Part 1 Table 1** (class B, left-hand traffic; lux at 25 m x 625 = cd): B50R <= 250 cd, 75R <= 7,500, 50R <= 9,375, 75L >= 7,500, 50L >= 7,500, 50V >= 3,750, 25L / 25R >= 1,250, zone III <= 437.5, zone IV >= 1,875 (the drawn round spots reach 1,000: known miss) [S, clause text in `claude_temp/sky_p5/INDIA_BASIS_AIS_QUOTES.md`].

**Main beam**: 75,000 cd lobe on the horizon (R112 6.3.3: 40,500 .. 215,000) [D inside S]. **Bulb**: 24 V H4 75/70 W, 1,200 lm low / 1,900 lm high (OSRAM truck datasheet) [S]; the drawn dipped beam carries 1,000 lm.

**Lens glow** (`HeadlampNits`): the lamp face shows its own beam intensity over the lens area toward the camera, I / A (about 1.3e6 cd/m2 along the beam for a 14 cm lens) [P], dark from behind, a 15 cd side floor [D], capped at `hts.Lamps.LensMaxNits` 20,000 cd/m2 where the bloom stays clean [E]. Ticked only while a headlamp burns.

**Console**: `hts.Lamps.Player -1|0|1|2` (automatic / off / dipped / main forced), `hts.Lamps.LensMaxNits`, `hts.Lamps.Scatter` (fog scatter of the lamps, default 0).

**Main-beam veil in fog**: the real K key at 200 m and 50 m visibility triples the windscreen luminance (25.9 -> 77.0, 32.8 -> 99.1): the wall appears; no extra scatter tuning was needed [M].

## 3. Night exposure

White clips at L >= 1.2 x 2^EV100 cd/m2 [P]. With the lights on the auto-exposure window is centred on EV 1 (the lit road) and reaches `NightWindowBelowEV` below it.

| Floor | White at | What it does (fixed-pose ladder, `claude_temp/sky_p5/sheets/exposure_floor_ladder.png`) |
|---|---|---|
| EV -4 (was, window 5) | 0.075 cd/m2 | every lit surface white: a verge 20 m ahead at 5 lx clips with an albedo of 0.05 |
| EV -2 (**now**, window 3) | 0.3 cd/m2 | lit road and pools of light, dark hillside, cab readable |
| EV 0 (tried) | 1.2 cd/m2 | cab and road near black |

Real night pictures under headlamps are exposed around EV 1 .. 3 (ISO 3200, f/2, 1/30 s = EV100 1.9) [P]; -2 is brighter than a camera, closer to a dark-adapted eye: **design value** chosen from the frames. Test `EnvState_ANightWithLampsDoesNotBrightenTheDarkAHeadlampLitSceneIsNotWhite`.

Why walls and parapets still glow: a vertical face 20 m ahead gets the beam head-on (5-12 lx), the road at a grazing 3 deg about 20 times less; a 0.18 concrete wall is then 0.3-0.7 cd/m2, at or over the white point [P]. Real parapets glow the same.

## 4. Albedo check (nothing out of range)

Base colour = the linear mean of the texture (sRGB decoded per pixel) x the tints of the material graph (`claude_temp/sky_p5/alb/avgalb.ps1`; the buffer visualisation does not work in `-game` runs) [M]:

| Surface | Base colour Y | Sourced range |
|---|---|---|
| Road asphalt (`M_HTS_Road`) | 0.116 | aged asphalt 0.10-0.15 [S2] |
| Plain parapet / barrier concrete (`M_HTS_Furn_Stone`) | 0.11-0.20 | rough concrete 0.20-0.30 (Engineering ToolBox) |
| Whitewashed parapet style | 0.42-0.77 | lime whitewash 0.7-0.85, white paint 0.75-0.85 |
| Bridges, portals (`M_HTS_Structure`) | 0.18 clean, 0.12 stained | rough concrete 0.20-0.30 |
| Breast walls (`M_HTS_Furn_Rock`) | 0.13 | rock 0.1-0.3, dry soil 0.22-0.34 |
| Landscape rock on cut faces | **not measured** (STF source image not on disk; graph tint 0.38) | rock 0.1-0.3 |

## 5. Daylight under cloud

The core sets the exposure from `SceneLux` = sun on the ground + `SkyLux`, but the engine renders the sun (cut to 3 % under thick cloud) plus a SkyLight that captures the atmosphere lit by that cut sun: the diffuse light of an overcast day (15 klx of 19 klx in OvercastWet) was missing, the picture two stops dark.

- `Look.SkyDiffuseBoost` = SkyLux / (ClearSky x SunTopLux / 127,500), 1 .. 12, by day only; the sky actor multiplies the SkyAtmosphere `SkyLuminanceFactor` by it, ONCE: the real-time SkyLight capture sees the brighter dome and lights the world with it (31 Oct: the first version also multiplied the SkyLight intensity, so the ground got the boost squared). Test `EnvState_AnOvercastDayRendersTheDiffuseLightTheCoreAdvertises` (rendered light = SceneLux within 10 %).
- `Look.SkyDiffuseTint`: the boosted sky is the clear atmosphere's blue (taken as 15,000 K [E]; a clear blue sky is 12,000-27,000 K), an overcast sky is about 6,750 K (uniform overcast 7,000 K, overcast daylight 6,500 K: colour-temperature tables [S2]). Tint = linear sRGB of the Planckian 6,750 K over 15,000 K, luminance 1 = (1.253, 0.964, 0.605), weighted by the cloud's attenuation [P from S2/E]. Applied to the sky luminance (the capture carries it to the light). Test `EnvState_AnOvercastSkyLightsInNeutralGreyNotBlue`.
- Frames (`Benchmarks/2026-10-30_lighting/`): Kumaon OvercastWet before / boost / boost + tint: the blue cast is gone, neutral grey-green like the Lansdowne monsoon photo. On the corridor start the light is now right for the exposure, but the corridor's pale ground (the road session's landscape material) reads near white (open item 9).
- The physical check (31 Oct): under a uniform overcast a flat ground's luminance is its albedo times the sky's (E = pi x L_sky, L = rho E / pi). Measured on Kumaon OvercastWet frames (display values, same pose): boost on SkyLight + dome: verge 0.43-0.55 of the sky, cut face 0.47 (3-4 times too bright: the boost squared); dome only: verge 0.12-0.16, cut face 0.12 (= the verge albedo 0.13-0.2) [M]. The Lansdowne monsoon photo: forest 0.07 of the sky [M]. Fixed: the dome only (`Benchmarks/2026-10-31_overcast/`, `claude_temp/sky_p5/sheets/overcast_boost_once_vs_lansdowne.png`). `ShowFlag.Tonemapper 0` does nothing in the package build, so the ratios are display-referred (the filmic curve is near linear in that range).

## 6. Wet roads (see also `WEATHER_SYSTEM.md`)

- A frozen clock holds the sun and the hour only; once the weather is changed the wet film, puddles and mist follow it. A rain preset starts at the film model's steady state (`SettleSurfaces`). Tests in `Test_EnvSurface.cpp`.
- Wet look (`HtsEnvWetLook.h`): albedo x 0.62 at full film [D between wet sand 0.5 and wet concrete 0.65, S2], film roughness down to 0.25 [E], puddles 0.03 roughness, x 0.45 [E/D]; CIE wet road classes W1-W4 Q0 0.11-0.25 vs dry 0.07-0.10, r(0,2) of wet rough asphalt over 12 times the dry [S2]. The road and the landscape are hooked (road session commit 36995d5f1).

## 7. Storms

`StormInCloud` (the old `StormAfternoon`): the regime's cloud base is 1,100 m above sea level, a road at 1,600 m is inside it: 74 mm/h, 44 m of sight [M, corridor log]. `StormBelowCloud`: the same storm with its base 1,000 m above the road (monsoon cloud bases 500-1,000 m above ground in Pune lidar, below 2 km in aircraft data; nothing Kumaon-specific: **E**): 74 mm/h, 534 m of sight (the rain's own extinction 4.356e-4 x R^0.652 per m) [M]. Frames: `claude_temp/sky_p5/sheets/storm_in_vs_below.png`, beside the Lansdowne monsoon photo `storm_below_vs_lansdowne.png`.

## 8. Evidence and how to repeat it

Frames, sheets (game frame beside a CC reference photo) and reports stay outside the repo in `claude_temp/sky_p5/`: `sheets/` (exposure_best_pair, exposure_floor_ladder, ghat2_*, overcast_*, storm_*), `refs/` (reference photos with a .txt each: licence, author, source page; UMTRI-2003-37.pdf + SOURCE.txt), `HEADLIGHT_NUMBERS_REGISTER.md`, `ALBEDO_REPORT.md`, `WET_STEP1_REPORT.md`, `N1_REPORT.md`, `B6_REPORT.md`. Runners (editor binary `-game` under `scratch/editor_lock.sh`, owner sky): `kumaon_ab2.ps1` (night chase + cab), `kumaon_lad.ps1` (exposure ladder), `corr_storm.ps1` (corridor storms), `corr_wxdiag.ps1` (fog / exposure diagnostics). Reference photos used: Wayanad Churam NH 766 at night (Dhruvaraj S, CC BY 2.0), Lansdowne in monsoon (Navdeep Gusain, CC BY-SA 4.0), Indore night traffic (CC BY 2.0), Almora-Nainital midway and Kosi valley (env-gap's refs).

## 9. Open (risks, in order)

1. The beam tail beyond 5 D (E): a lamp maker's photometric file or UMTRI-2001-19 would close it; the near road 5-10 m ahead depends on it.
2. Beam peak 20,000 cd and the 1.5 deg hot-spot offset (D, inside the UMTRI quartiles).
3. Exposure floor EV -2 (D, from frames).
4. Landscape rock albedo on cut faces (not measured).
5. Overcast tint: the engine's clear-sky colour taken as 15,000 K (E); an overcast dome should also be a cloud layer, not a scaled atmosphere.
6. Zone IV 1,000 cd and no sign light with round spots (an IES profile would fix it; the 27 Oct profile lit the whole fog).
7. Cost of 9 lights a truck and the lens tick for traffic: not measured (perf session).
8. In-cloud fog thins for a high camera (the height fog sits at the camera): noted, not fixed.
9. The corridor ground under overcast daylight read near white after the boost and tint (`Benchmarks/2026-10-30_lighting/overcast_corridor_boost_tint.png`): the boost reached the ground twice (section 5, fixed 31 Oct); road measured the corridor ground BaseColor on target (Y 0.085). The corridor frame after the fix still needs a main rebuild. Road's t16e "overcast" frames were clear 09:00 weather: `hts.wx.preset Overcast` is not a preset name (use OvercastWet).
