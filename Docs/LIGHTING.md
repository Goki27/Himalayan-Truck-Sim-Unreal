# Lighting: headlamps, night exposure, overcast daylight, wet roads (2026-10-30)

The headlamp, exposure and sky-light work of the "sky" session (Phase 5 of the real-scale directive), written so a new team or session can continue without the chat history. The producer's rule applies to every number: a primary source or a measurement, otherwise a design value listed as a risk. Classes: **S** source read, **S2** source known second-hand, **M** measured by us, **P** physics from S/M numbers, **D** design value (risk), **E** estimate (risk).

Sky, weather, presets and the road-wetness model are in `WEATHER_SYSTEM.md`; this file covers what lights the scene and how it is exposed.

## 1. What is where

| Piece | Code | Tests |
|---|---|---|
| Lamp core (beam shape = the UMTRI table under the cut-off, the light profile, lamp states, lens luminance) | `Plugins/HtsTraffic/Source/HtsTrafficCore/Public/HtsLamps.h`, `Private/HtsLamps.cpp` | `Plugins/HtsTraffic/Tests/Test_Lamps.cpp` (run `Plugins/HtsTraffic/Tests/run_tests.bat --filter Lamps`) |
| Lamps in the engine (spot lights, lens discs, lens glow tick, cvars) | `Plugins/HtsTraffic/Source/HtsTraffic/Private/HtsVehicleLampsComponent.cpp` | in-game frames (section 8) |
| Exposure, sky light amounts, overcast boost and tint | `Source/HimalayanTruckSim/World/Core/HtsEnvState.cpp` (`World::MakeLook`) | `Tests/WorldCore/Test_EnvState.cpp` (run `Tests/WorldCore/run_tests.bat`) |
| Applying them to the engine | `Source/HimalayanTruckSim/World/HtsSkyWeatherActor.cpp` (`ApplyLook`) | in-game frames |
| Wet look numbers | `Source/HimalayanTruckSim/World/Core/HtsEnvWetLook.h` (pinned to the HLSL of `MF_HTS_WeatherSurface` by a test) | `Tests/WorldCore/Test_EnvWetLook.cpp` |
| Graphics default (Epic) and the fog grid at High | `Source/HimalayanTruckSim/UI/Core/HtsUiSettings.h`, `Config/DefaultScalability.ini` | `Tests/UiCore/Test_Settings.cpp` |

Commits on main (not pushed): 84dc6f837 lamp core (lens luminance, AIS-010 refit, UMTRI fall-off), ed206bfc1 lens glow in the component, 9e83545a0 the drawn beam refitted to UMTRI, 39f5c14aa then db25a217e night exposure floor, 0be459495 overcast diffuse light, 45a8adbed StormInCloud / StormBelowCloud, 4ef73c798 wet look + frozen-clock surfaces, 9901bd862 / 55e546297 Epic default, 303c37e8b the overcast tint and this file; proof frames in `Benchmarks/2026-10-30_lighting/`.

## 2. The dipped beam

India is left-hand traffic: every R112 / AIS-010 table is mirrored (the kerb is on the left, the cut-off rises on the left).

**Shape** (`DippedBeamShare`, used by the AI, the tests, the lens glow and the light profile): cut-off line at the aim (R48 6.2.6.1.2: -1.75 % for lamps over 1 m, -1.25 % up to 1 m), rising 15 deg to the kerb side up to 1.6 deg. **Under the line the beam is the UMTRI-2003-37 median table itself** (since 31 Oct; below), mirrored for left-hand traffic and scaled x 1.16 to the truck's lamp (peak 20,000 cd); between the line and the table's first row (1 D) the first row rises from the line over 0.35 deg [D]; above the line a little sign light (R112 points 1-8) under zone III. The table replaced a hot spot and a wide Gaussian that were too narrow deep down and twice too bright at the verges near the line (rms natural-log error against the median 0.62 -> 0.0005).

**Drawn beam** (since 31 Oct, what the engine renders): ONE spot light a lamp (shadowed) shaped by a light profile made at start from `BeamProfile` (512 x 512 texels, 0.35 deg a texel; the spot's axis 45 deg under the nose, its cone 80 deg, so the cone holds the road just ahead, the verges and 35 deg over the horizon); the light profile atlas is raised to 512 by code (`r.IESAtlas.Resolution`, else the cut-off blurs over two texels). The tests read the texture back through a copy of the engine's own lookup (`IESLightProfilesCommon.ush`): every R112 class B and AIS-010 point passes as drawn, zone IV and the sign light included (the 8 round spots of 30 Oct reached 1,000 cd in zone IV and had no sign light); against the UMTRI median 0.077 (a factor 1.08; the spots 0.57 = 1.8); the drawn flux equals the shape's within 5 %; the cut-off meets the road where R48 aims it (`Lamps_TheCutOffMeetsTheRoadWhereR48AimsIt`: the line 68 m ahead for the Tahr's 1.19 m, half the light gone at 0.8 .. 1.0 of that, a quarter further dark). 2 lights on the player's truck instead of 9. Traffic: the nearest 4 lit vehicles get ONE spot each with the same profile at both lamps' intensity, no shadow (was two round spots). In the game log: `LAMPLUX ... a profiled spot a lamp 1.19 m up (peak 19093 cd, 512 px profile): road 5.0 lux at 10 m, 3.3 at 20 m, 0.33 at 50 m, verges 5 m aside at 15 m 0.92 / 1.13 lux, the cut-off meets the road 68 m ahead, 2 lights`.

**UMTRI-2003-37** (Schoettle, Sivak, Flannagan, Kosmatka, Nov 2003; 20 European halogen low beams, sales-weighted, 12.8 V; Table 4 (rows 1 .. 5 D, 45L .. 45R), the PDF saved by the producer and checked): median peak 17,250 cd at 2 D, 0.5R [S]. Beyond 5 D (not printed) the last degree's e-fold 2.2 deg is carried on [E]: a truck lamp 1.19 m up sees the road 10 m ahead at 6.8 deg, inside that tail; beyond 45 deg aside (6-24 cd measured there) the light fades to 0 at 60 deg [D]. The road 10 m ahead gets 2.6 lx from one lamp.

**AIS-010 Part 1 Table 1** (class B, left-hand traffic; lux at 25 m x 625 = cd): B50R <= 250 cd, 75R <= 7,500, 50R <= 9,375, 75L >= 7,500, 50L >= 7,500, 50V >= 3,750, 25L / 25R >= 1,250, zone III <= 437.5, zone IV >= 1,875 [S, clause text in `claude_temp/sky_p5/INDIA_BASIS_AIS_QUOTES.md`]: the shape and the drawn profile meet all of it.

**Main beam**: 75,000 cd lobe on the horizon (R112 6.3.3: 40,500 .. 215,000) [D inside S]. **Bulb**: 24 V H4 75/70 W, 1,200 lm low / 1,900 lm high (OSRAM truck datasheet) [S]; the dipped beam carries 399 lm, under the 480 .. 840 lm a 40-70 % efficient lamp would give [E]: most likely the foreground below 5 D (the E tail) is too dark (risk 1).

**In fog and rain** (31 Oct): the lamps scatter in the volumetric fog at the physical 1 (`hts.Lamps.Scatter`, was 0). Two findings made that possible: (1) the engine injects a light that casts a volumetric shadow into the fog by a separate pass WITHOUT its light profile (`VolumetricFog.usf`, `InjectShadowedLocalLightPS`), so the whole 80 deg cone lit the rain white (and the point light of 27 Oct lit the fog all round); the headlamps therefore cast no volumetric shadow and reach the fog through MegaLights' volume, which draws the profile (`MegaLightsVolume.ush`, `r.MegaLights.IESProfiles`); (2) the fog's phase function is now the water droplets' (`HtsEnv::FogDropletPhaseG` = 0.85; g 0.83 .. 0.87 for spherical droplets in the visible, about 97 % scattered forward of 90 deg: Kokhanovsky, "Optical properties of terrestrial clouds", sec. 3.1.4 / 3.2.4 [S]); the engine's 0.2 sent 35 % of the scattered light back toward the driver. Haze aerosols scatter less forward [not sourced: risk where the volumetric fog runs in haze].

**Lens glow** (`HeadlampNits`): the lamp face shows its own beam intensity over the lens area toward the camera, I / A (about 1.3e6 cd/m2 along the beam for a 14 cm lens) [P], dark from behind, a 15 cd side floor [D], capped at `hts.Lamps.LensMaxNits` 20,000 cd/m2 where the bloom stays clean [E]. Ticked only while a headlamp burns.

**Console**: `hts.Lamps.Player -1|0|1|2` (automatic / off / dipped / main forced), `hts.Lamps.LensMaxNits`, `hts.Lamps.Scatter` (fog scatter of the lamps, default 1 = physical since 31 Oct).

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

**Corridor proof, 31 Oct (main binary #53: 300026d4f + 305b820b6, assets 21d1f9058).** Runner `claude_temp/sky_p5/corr_night.ps1` (corridor hairpin 7568.5 / 13.1 m, yaw 127, NightHeadlights 22:00; `-ArgsFile` for other sets, `-NoLock` inside a hold), holds `sky_hold2.sh` / `sky_hold3.sh`; frames `claude_temp/sky_p5/out/corr_night1`, `corr_night2`, `corr_ovc_before`, `corr_ovc_after`. Sheets: `sheets/night_corridor_vs_wayanad.png` (dry, 28 m up: a warm pool on the road, the parapet lit head-on, no discs or wedges), `sheets/night_front_vs_indore.png` (the lamp faces from in front, the wet road after rain), `sheets/ovc_wet_before_vs_monsoon.png` / `ovc_wet_after_vs_monsoon.png` (the landscape as natural ground: the sky mirror gone, ground saturation 0.07 -> 0.18 at the same camera, brightness unchanged). Not settled: the grey veil in the rain frames away from the beam (scatter 1 / 0 / lamps off were shot under a moving auto exposure, so they do not separate the lamps' share; the next set uses a fixed exposure, `hts.wx.exposure`). A camera arm of 4 m puts the camera inside the truck; front views need about 22 m with a look of 170-175 deg, and a scripted "route" drive skips the look (park the truck).

**Correction, 31 Oct evening (sky hold5): the night sheets above are WITHDRAWN.** In every corridor night run the player's lamps were OFF: the truck spawns parked with the engine off, and the automatic dipped beam needs the ignition (R48 Annex 13; `StepPlayerLamps` clears it without `bIgnition`). The lit road, parapet and lamp faces in `night_corridor_vs_wayanad.png` and `night_front_vs_indore.png` are traffic's lights, not the profiled beam. The beam on the corridor is not proven yet: the redo (night24) forces the lamps (`hts.Lamps.Player 1`) and spawns at the lane centre (7567.0 / 12.49 m, yaw 104.8: roll 0.00 deg, pitch -3.25 deg measured; the old spot 7568.5 / 13.1, yaw 127 is a camera spot 1.6 m off the centreline across the road's cross-fall, where the truck leaned about 20 deg in visual review 16), with linear EXR at a fixed EV and the Wayanad hill-road photo.

**The rain veil is traffic's light** (hold5, fixed EV -2, pre-tonemap EXR means of four boxes off the beam): rain 0.123 / 0.122 / 0.168 / 0.084; traffic cleared 0.0099 / 0.0123 / 0.0039 / 0.0052; then the player's lamps off, then the volumetric fog off: no further change. The traffic lamps' omni point lights (glow stand-ins of 2,500 / 600 / 400 units) scattered in the rain fog with the engine default scatter 1, in every direction a real lamp does not shine. Fixed: they stay out of the fog as the player's signal lamps do; traffic's profiled beam keeps the physical scatter (`hts.Lamps.Scatter`, droplet phase g 0.85). Test: `Hts.Traffic.HornsAndLampsReachTheActors` (8 point lamps, none scatters). The A/B in rain with traffic on is part of night24.

## 9. Open (risks, in order)

1. The beam tail beyond 5 D (E): a lamp maker's photometric file or UMTRI-2001-19 would close it; the near road 5-10 m ahead depends on it, and the beam's flux (399 lm against 480 .. 840 lm expected from the bulb) says it is too dark there.
2. Beam peak 20,000 cd and the 1.5 deg hot-spot offset (D, inside the UMTRI quartiles).
3. Exposure floor EV -2 (D, from frames).
4. Landscape rock albedo on cut faces (not measured).
5. Overcast tint: the engine's clear-sky colour taken as 15,000 K (E); an overcast dome should also be a cloud layer, not a scaled atmosphere.
6. ~~Zone IV 1,000 cd and no sign light with round spots~~: closed 31 Oct by the light profile (all R112 / AIS-010 points as drawn). Open: haze aerosols scatter less forward than the droplets' g 0.85 (not sourced).
7. Cost: 2 profiled lights a truck (was 9) and one a traffic beam (was 2), the lens tick for traffic: not measured (perf session).
8. In-cloud fog thins for a high camera (the height fog sits at the camera): noted, not fixed.
9. The corridor ground under overcast daylight read near white after the boost and tint (`Benchmarks/2026-10-30_lighting/overcast_corridor_boost_tint.png`): the boost reached the ground twice (section 5, fixed 31 Oct); road measured the corridor ground BaseColor on target (Y 0.085). The corridor frame after the fix still needs a main rebuild. Road's t16e "overcast" frames were clear 09:00 weather: `hts.wx.preset Overcast` is not a preset name (use OvercastWet). 31 Oct (#53): the ground still reads about 0.37 of the sky (linear, from tone-mapped frames) where a flat open ground under the CIE standard overcast sky (Moon and Spencer 1942; CIE S 011:2003, L = Lz (1 + 2 sin a) / 3, horizontal illuminance 7 pi Lz / 9) gives (7/3) albedo of the horizon sky, 0.13 .. 0.21 for albedo 0.056 .. 0.09: TIMELINE #23, to be measured on linear HDR captures (`r.BufferVisualizationDumpFramesAsHDR 1`, `HighResShot 1 dumpbuffervisualizationtargets`). **Measured 31 Oct (sky4, linear EXR at a fixed exposure, NH start, OvercastWet): the 0.37 was wrong** (tone-mapped frames); ground luminance / base colour 1.12 .. 1.43 against the CIE overcast sky's (7/3) x horizon sky = 1.12, plus fog in-scatter: the light is right and stays (head's decision). The pale look is land cover: the ground's base colour is grass / soil, 0.08 .. 0.21 wet, 0.11 .. 0.28 dry, where the photos show forest canopy (broadband albedo of conifer forest 0.08 .. 0.15, grass 0.20 .. 0.25 [S2]); handed to road, TIMELINE #16. Closed for lighting.
10. Night: the ground away from the beam reads lighter than the Wayanad photo (exposure floor EV -2 is a design value; the photo is a long exposure), with glossy speckles where the beam's edge grazes it (dry run, no moon: normal-mapped relief or a low dry roughness of the landscape: a roughness / base-colour buffer frame decides); TIMELINE #23. 31 Oct: the speckles are the terrain's relief catching the grazing light (the roughness buffer reads 0.898 there, not a gloss). The light under them was a design night glow of 0.04 lux, 50 times the natural sky: now the moonless natural sky, 0.8 mlux under a clear sky (US National Park Service Night Skies Program, natural reference for moonless nights, horizontal) [S], about 0.1 mlux under an overcast [S2], commit 026da7f96, test `EnvState_TheMoonlessNightIsAsDarkAsTheNaturalSky`. Open: a town's glow only near settlements (needs settlement positions and a sourced sky brightness), the A/B beside the Wayanad photo (night24).
11. Wet road: the puddle mask covers most of a flat road at a puddle state of 0.72 (threshold 1.15 x P against a 0 .. 1 noise), so the road reads silvery under an overcast sky (visual review sheet 14); puddles belong in ruts and low spots, a minority of the surface; TIMELINE #23.
