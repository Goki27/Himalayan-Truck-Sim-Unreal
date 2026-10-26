# Sky, weather and time of day: what the paid tools do, what Unreal 5.8 gives us, real Kumaon numbers, and a proposal for our own system (2026-10-26)

Order from the lead (2026-10-26): the studio cannot buy Ultra Dynamic Sky / Weather, so we build our own sky, weather and time-of-day system with engine built-ins. This file is the research only. It writes no game code and changes no other file. It feeds `Docs/ASSET_GAPS.md` entry #2 and the register rows G7 and B1 in `Docs/REALISM.md`.

## 0. Evidence tags, limits, and what to trust

Every fact carries one tag. A number without a tag is not stated.

| Tag | Meaning |
|---|---|
| [WEB] | read on a web page by me on 2026-10-26 (URL in section 10). Where the fetch tool summarised the page, a number may carry paraphrase error; rows where a number matters say so. |
| [DOC] | Epic documentation page read on 2026-10-26. The fetched text did not show an engine version, so it may describe a version other than our 5.8.3. Three Epic pages (sun position, sky light capture, Movie Render Queue) returned only an empty table of contents and could not be read. |
| [SRC] | engine source, headers, shaders and plugin files in `D:\UE\UE_5.8\Engine` (our installed 5.8.3), read on 2026-10-26. The most reliable tag for API names, defaults and ranges. |
| [OWN] | from our project files (named). |
| [CALC] | my arithmetic on tagged inputs. Sun and moon tables come from `D:\HimalayanTruckSim_UE\claude_temp\scripts\sunmoon_calc.ps1` (run today; no game file touched). |
| [MEM] | from memory, not confirmed on a page today. Never build on it alone unless it is harmless if wrong. |
| [DESIGN] | a proposal of mine, not a fact. |

Limits of this pass:
- IMD sites rejected the fetch tool (certificate error), so no IMD document was read. Station numbers come from Wikipedia tables that copy IMD, plus one modelled source (climate-data.org via Wikipedia).
- Fab listings answer HTTP 403 to the fetch tool (same as `ASSET_GAPS.md`). The Ultra Dynamic Sky / Weather feature list below comes from the creator's own 9.5 documentation [WEB], which is better than a store page. Easy Weather & Sky comes from a search-tool quotation of its listing [WEB], not the listing itself.
- SnowRunner, The Bus, Lyra, City Sample and Valley of the Ancient weather could not be confirmed from any page today (rows marked [MEM]).
- The project map is compressed 1:19 in plan and 1:10 in height [OWN `Docs/KUMAON_MAP.md`], and the whole map spans about 28.6 N to 31.3 N [OWN `Docs/MAP_ACCURACY.md` B1], wider than the 29.2 to 29.6 N of the first Kumaon corridor. Several results below depend on that (section 8.6).

## 1. What the paid tools and reference games do

### 1.1 Ultra Dynamic Sky and Ultra Dynamic Weather (UDS / UDW), documentation V9.5 [WEB]

Source for every row of 1.1: https://www.ultradynamicsky.com/Documentation/V9/9-5 (read 2026-10-26; the page is 186k characters; I fetched it in two parts and the fetch tool summarised each part against my questions, so this is a summary, not the full text). Store listing facts from the search tool: a single time-of-day variable drives the sky; flat levels only, no spherical planets [WEB, Fab listing quoted by search].

| Area | What UDS / UDW does | Notes for us |
|---|---|---|
| Time of day | One value; set as hours, a string such as "3PM", or a time code. Animate Time of Day with Day Length and Night Length in minutes. Transition Time of Day. Getters and an "Is it daytime" test. | Separate day and night lengths are a game choice; with real sun geometry the night is seasonal, so we want one time scale. |
| Sun, moon, stars | Sun and moon placed by yaw, pitch, offsets, or by simulation from latitude, longitude, time zone, date, north yaw. Moon phases follow the simulation or advance by themselves. Real star map option. Simulation speed, system-time and daylight-saving options. | Same as what section 4 specifies, plus a star dome. |
| Sky modes | Volumetric Clouds, Static Clouds, 2D Dynamic Clouds, No Clouds, Volumetric Aurora, Space, Voxel Clouds. Colour modes: Sky Atmosphere, or Simplified Color (LUT, cheaper). Project mode Game vs Cinematic. | We need Volumetric + Sky Atmosphere only. |
| Clouds | Volumetric: bottom altitude, scale, view sample scale, optional second layer, profile authoring tool, cloud painter, cloud light-ray cards (Niagara). Wisps at high altitude. Cloud speed, direction, phase, time-synced movement. | Wind links cloud direction to the weather (UDS: wind direction sets cloud direction). |
| Lighting | Sun and moon directional lights, cloud shadows. Sky light modes: capture, custom cubemap, cubemap with dynamic colour tint (cheapest). Auto or manual exposure with bias and brightness range. | Section 2 gives the engine names. |
| Fog | Density = base + cloud coverage + fog amount + dust amount, with height falloff; colour from the atmosphere or set directly. Volumetric fog with a global volumetric material (noise, weather mask, ground fog, underwater). | UDS fog is a global layer; ours must be altitude-aware (valley banks). |
| Night | Night sky glow, light pollution, aurora, space layer, sun lens flare, light shafts. | Light pollution is useful for towns; aurora and space are not. |
| Control | Event dispatchers (sunrise, sunset, midnight, hourly, every minute, custom time). Sky modifiers (data assets). Saved configurations. Save and restore state. Multiplayer client controller. Interior adjustment and occlusion volumes. Water level, caustics, underwater fog. Time and weather controlled ambient sounds. On-screen controls and clock widgets. | Events: we want a queue (section 8). |
| Performance | Half-rate tick (default on above 45 FPS), sky-mode scalability map, max property cache period, cloud sample scales. | |
| Weather state | Cloud coverage, fog, wind intensity, rain, snow, dust, thunder/lightning, plus a material state: snow coverage, wetness, dust coverage. | Our state carries the same plus temperature, altitude, visibility. |
| Presets and change | Named presets (Rain, Light Rain, Partly Cloudy, Blizzard, Thunderstorm, Snow ...; full list not in the part I read). Change Weather with a transition length (the doc example uses 15 s). Random weather variation by interval, daily or hourly, weighted by seasonal probability maps. Manual state or per-value overrides. | The 15 s example is a demo number, not a physical one. |
| Regions | Weather Override Volumes: spline-shaped regions with transition width and priority. Radial Storms: circular storms that fade in and out and move. Weather above volumetric clouds. | Ours: a field by altitude and region instead of hand-placed volumes. |
| Precipitation | Niagara rain, snow, dust, wind debris with max counts, colour, scale; splashes for rain; CPU and GPU collision emitters. Collision modes: none, simple (line traces, ceiling check), distance field (GPU). A kill sphere. Spawn box around the camera. | Same camera-attached idea; collision method is our decision (8.4). |
| Wind | Direction, direction variation, gusts (Perlin-style), debris, directional source for cloth and trees, physics force component, camera shake. | We already own a deterministic wind core [OWN `Vehicle/Core/HtsVehWind.h`]. |
| Seasons and temperature | Season 0 to 4 (follows the date or set by hand), material functions for season colour. Temperature ranges, climate presets from real-world ranges, interior temperature. | Our climate is data from section 3. |
| Material effects | "Simulate Changing Material State Over Time" makes wetness, snow, dust build up and decay. Surface Weather Effects material function for props (wetness, snow, dust, dripping controlled by porosity). Dynamic Landscape Weather Effects V3 for ground: snow and dust, puddles, trails and ripples through a render target around the player. Glass window rain drips. Water surface ripples. Weather masks (brush, projection box). | The two things that matter most for us are wet road shading and puddles. |
| Lightning | Lightning flashes (bolts, thunder) and obscured lightning (flashes inside clouds); frequency scales with the thunder value; strikes on actors that implement an interface; thunder delay per km. | |
| Screen effects | Screen Droplets (texture size, strength, depends on looking into the rain) and Screen Frost (forms and clears over set durations, snow triggers it). No wipers or windscreen simulation is documented. | Wipers are ours to build (cab-specific). |
| Sound | Weather sounds on a sound class and audio bus, occlusion from the player's enclosure, outdoor sound class, environment sound data assets. | |
| Stated limits | Distance-field collision depends on distance fields being on; puddle fluid interaction gets expensive with area; Lumen update speed trades response for GPU cost; default volumetric cloud mode can blur in fast motion. | The blur is the engine's cloud temporal reprojection (2.2). |

Gap in UDS found while reading: the documentation I read has no altitude-dependent snow line, no valley fog banks, no coupling to a vehicle's grip or to traffic, and no windscreen wipers [WEB, absence in the pages I read; the part of the doc that lists the full preset names was not in the visible text].

### 1.2 Easy Weather & Sky System [WEB]

Source: Fab listing 36db89c8-e56b-4e02-8bc6-53fdb3f1ee4f as quoted by the search tool on 2026-10-26 (listing not opened; prices not read).

| Feature | What the listing says |
|---|---|
| Precipitation | Three independent Niagara systems (rain, snow, hail) each with intensity, amount, area; splashes, ripples, snow accumulation; follow-player or map-based placement; footprints in snow. Hail is named but not detailed. |
| Presets | Clear, Cloudy, Foggy, Rain, Storm, Snow, Blizzard; one switch reconfigures all systems. |
| Surfaces and screen | Ground darkens and shines in rain; post-process screen frost and camera lens droplets. |
| Indoors | A scene-capture occlusion mask follows the player so precipitation does not fall through roofs. |
| Sky | Time of day, day speed, sun and moon curves, volumetric clouds, stars, Milky Way, optional aurora. |
| Lightning | Bolt, flickering light, cloud flash, distance-timed thunder. |
| Requirements | Niagara only, no C++; DirectX 12 with Lumen and Virtual Shadow Maps recommended; project packages for UE 5.5 to 5.8. Its Run Setup can change the landscape material: back up first. |

### 1.3 Games and Epic samples

| Source | What I could confirm | Tag |
|---|---|---|
| ETS2 | Rain has one slider that sets both frequency and intensity; fog is rare in the base game; snow is not in the base game (mods only); players ask for puddles that grow with rainfall. Rain-on-windscreen and splash improvements exist as mods (changelog of a "Realistic Rain" mod). | [WEB] Steam discussion pages and mod changelog found by search; details are thin |
| ATS | Not looked up. | none |
| SnowRunner | Seasons, mud and snow tracks are well known; nothing read today about its weather system. | [MEM] |
| The Bus | Rain, wet roads and an RTX look are our standing visual reference [OWN `CLAUDE.md` rule R1]; nothing read today about its implementation. | [OWN] / [MEM] |
| Unreal Day Sequence plugin | Exists in 5.8 as an Experimental plugin (`IsExperimentalVersion: true`); an actor with Day Length, Time Per Cycle, Initial Time Of Day, Play, Pause, Set Time Of Day, Set Play Rate; a Sequencer-based day cycle; a `SunMoonDaySequenceActor` with a moon directional light; procedural sequences from sun angle or sun position. Not in our enabled plugin list. | [SRC] `Plugins/Experimental/DaySequence` |
| Unreal Sun Position plugin | Enabled in our project [OWN `CLAUDE.md`]; section 2.9. | [SRC] |
| Lyra, City Sample, Valley of the Ancient | Not opened. From memory: Lyra has no weather, City Sample has a day-night cycle, Valley of the Ancient has no weather system. Treat as unverified. | [MEM] |
| Water plugin | Enabled in our project [OWN]; I read nothing about rain interaction. | none |

## 2. Unreal 5.8 built-ins to use

Names below are the C++ member names and Blueprint setters in the installed 5.8.3 headers [SRC] unless a different tag is given. Costs come from documentation [DOC] and console variables in the renderer source [SRC]. The values are engine defaults at read time; our project overrides are in section 2.11.

### 2.1 SkyAtmosphereComponent

| Item | Detail | Tag |
|---|---|---|
| Planet and shape | Ground radius (km, UI 1 to 7000, clamp up to 10000; Earth 6360 km), atmosphere height (km), transform mode (planet top at absolute world position, at component transform, or planet centre at component transform). Setters: `SetBottomRadius`, `SetAtmosphereHeight`, `SetGroundAlbedo`, `SetMultiScatteringFactor`. | [SRC], [DOC] |
| Scattering | Rayleigh scale, colour, exponential distribution altitude (default 8 km, the altitude where the effect falls to 40 percent); Mie scale, scattering colour, absorption scale and colour, anisotropy (default 0.8), exponential distribution; ozone-style "other absorption" scale and colour. Setters `SetRayleighScatteringScale`, `SetMieScatteringScale`, `SetMieAnisotropy`, `SetMieExponentialDistribution`, `SetOtherAbsorptionScale`. | [SRC], [DOC] |
| Art direction | `SetSkyLuminanceFactor`, `SetSkyAndAerialPerspectiveLuminanceFactor`, `SetAerialPespectiveViewDistanceScale` (the spelling is the engine's; UI 0 to 3, clamp minimum 0, no clamp maximum), `SetAerialPerspectiveStartDepth`, `SetHeightFogContribution` (how much atmospheric light enters height fog; needs the project setting and black fog inscattering) , `SetTransmittanceMinLightElevationAngle`. | [SRC], [DOC] |
| Shadows | Cast shadow on atmosphere (light shafts), cast cloud shadows, per-pixel atmosphere transmittance on the light. | [DOC] |
| Cost | Low-resolution LUTs by default: FastSkyViewLUT, AerialPerspectiveLUT (a 3D volume texture, memory grows with width), MultipleScatteringLUT, TransmittanceLUT, DistanceSkyLightLUT. CVars `r.SkyAtmosphere.FastSkyLUT.Width/Height` (raise to about 256 for cloud shadows), `r.SkyAtmosphere.SampleCountMax`, `r.SkyAtmosphere.DistanceToSamplesCountMax`. Alpha holdout on any of fog, cloud or atmosphere with `r.PostProcessing.PropagateAlpha` makes clouds take an expensive path. | [DOC] |
| Limits | One planetary atmosphere on screen. Multi-scattering is not evaluated for the second light, so a moon has a lower effect on the sky than a sun of the same strength. Sun transmittance for surfaces is evaluated as if the camera is over the +Z pole. Nothing draws stars. | [DOC]; the star statement is [MEM] |
| Reference lights | Sun at zenith about 120,000 lux, 0.545 deg disc; moon at zenith about 0.26 lux, 0.568 deg. | [DOC] |

### 2.2 VolumetricCloudComponent and the cloud material

| Item | Detail | Tag |
|---|---|---|
| Layer | `LayerBottomAltitude` (km above the planet ground, UI 0 to 20), `LayerHeight` (km, clamp min 0.1), `TracingStartMaxDistance` (km, UI 100 to 500), `TracingStartDistanceFromCamera` (km), `TracingMaxDistance` (km, UI 1 to 500), `TracingMaxDistanceMode`, `PlanetRadius` (used only without a Sky Atmosphere), `GroundAlbedo`. Setters exist for all. | [SRC] |
| Quality | `ViewSampleCountScale`, `ReflectionViewSampleCountScale`, `ShadowViewSampleCountScale`, `ShadowReflectionViewSampleCountScale` (UI 0.05 to 8), `ShadowTracingDistance` (km, ray-marched shadows only), `StopTracingTransmittanceThreshold`, `SkyLightCloudBottomOcclusion`, `bUsePerSampleAtmosphericLightTransmittance` (cinematic look). | [SRC], [DOC] |
| Caps | `r.VolumetricCloud.ViewRaySampleMaxCount` default 768, `ReflectionRaySampleMaxCount` 80, `Shadow.ViewRaySampleMaxCount` 80, `Shadow.ReflectionRaySampleMaxCount` 24; `r.VolumetricCloud.ShadowMap.RaySampleMaxCount` 128; `r.VolumetricCloud.SkyAO.TraceSampleCount` 10. | [SRC] |
| Render target mode | `r.VolumetricRenderTarget.Mode` default 0 = quarter-resolution trace, recommended for fast gameplay; 1 = half resolution, better from the ground, dearer; 2 = full resolution, no cloud-versus-opaque-mesh intersection. Reprojection means clouds can blur in fast motion (UDS notes the same). | [SRC] default, [DOC] meaning |
| Material | Volume-domain material, output `Volumetric Advanced Material Output`: multi-scattering octave count 0 to 2, contribution, occlusion, ray-march volume shadow or Beer shadow map, ground contribution, grey-scale material, `Conservative Density` (the workaround that lets the engine skip expensive material work). Engine content ships a default cloud volume material with parameters for cloud types and storm clouds. | [DOC] |
| Game advice from Epic | One octave of multi-scattering for games; use high contribution and low occlusion for the same look at no cost; Beer shadow maps for clouds seen from the ground (faster, grey); ray-marched shadows for ground-to-space; drop Ground Contribution if the frame budget is tight; set sample scales per platform in device profiles. | [DOC] |
| Limits | No ray tracing of clouds: clouds appear in reflections only through the sky light capture. Not on mobile. | [DOC] |
| Cost numbers | The docs and source give no millisecond figure. A cost on our laptop (RTX PRO 4000 16 GB [OWN]) has to be measured. | gap |

### 2.3 SkyLightComponent real-time capture

| Item | Detail | Tag |
|---|---|---|
| Switch | `bRealTimeCapture` (`SetRealTimeCapture`, `SetRealTimeCaptureEnabled`), `SourceType`, `SetCubemap`, `SetCubemapBlend(Source, Destination, Fraction)` for a cubemap cross-fade (the cheap fallback), `RecaptureSky`, `SetCaptureIsDirty`, `SetIntensity`, `SetIndirectLightingIntensity`, `SetVolumetricScatteringIntensity`, `SetLightColor`, `SetLowerHemisphereColor`, `bLowerHemisphereIsBlack`. | [SRC] |
| Cloud occlusion | `bCloudAmbientOcclusion`, `CloudAmbientOcclusionStrength`, `...Extent`, `...MapResolutionScale`, `...ApertureScale`. | [SRC] |
| Time slicing | The cloud documentation says real-time capture is time-sliced over 9 frames and that its cost equals its most expensive frame. | [DOC] |
| CVars | `r.SkyLight.RealTimeReflectionCapture.TimeSlice` (1), `.TimeSlice.SkyCloudCubeFacePerFrame` (2; the source comment says use 6 for 30 Hz applications so faces do not differ when the sun moves fast), `.DepthBuffer` (1), `.ShadowFromOpaque` (0), `.VolumetricCloudResolutionDivider` (2), `.ResolutionOverride` (0), `.PreExposure`. | [SRC] |
| Why it matters | A fast time-of-day (trailer time-lapse) shows ambient colour lag and face-to-face differences unless the face-per-frame count is raised (source comment). | [SRC] |

### 2.4 DirectionalLightComponent as sun and moon

| Item | Detail | Tag |
|---|---|---|
| Atmosphere light | `bAtmosphereSunLight` (`SetAtmosphereSunLight`), `AtmosphereSunLightIndex` (`SetAtmosphereSunLightIndex`; 0 sun, 1 moon), `AtmosphereSunDiskColorScale`, `bPerPixelAtmosphereTransmittance`, `LightSourceAngle`, `LightSourceSoftAngle`, `ForwardShadingPriority`. | [SRC], [DOC] |
| Cloud shadows | `bCastCloudShadows`, `CloudShadowStrength`, `CloudShadowOnAtmosphereStrength`, `CloudShadowOnSurfaceStrength`, `CloudShadowDepthBias`, `CloudShadowExtent`, `CloudShadowMapResolutionScale`, `CloudShadowRaySampleCountScale`. | [SRC] |
| Moon recipe | Second directional light, Atmosphere Sun Light on, index 1, the sun stays 0. A light with intensity of about 0.26 lux at zenith is a full moon. | [DOC] |
| Exposure of the moonlit sky | EV100 from illuminance E in lux is log2(E / 2.5): sun 75,000 lux gives 14.9, overcast 10,000 lux 12.0, full moon 0.26 lux -3.3, starlight 0.001 lux -11.3. The project comment says daylight runs at EV100 10 to 16 and the cached lighting pre-exposure covers -4 to 16 [OWN `Config/DefaultEngine.ini`], so a full moon (-3.3) is near the bottom edge. | [CALC]; formula [MEM]; project values [OWN] |

### 2.5 ExponentialHeightFogComponent and Local Fog Volume

| Item | Detail | Tag |
|---|---|---|
| Density law | The shader comment: density = FogDensity * 2^(-FogHeightFalloff * (z - FogHeight)); the engine divides both the density and the falloff you type by 1000 and works per centimetre; transmittance is 2^(-integral) (`exp2`). | [SRC] `Renderer/Private/SceneCore.cpp`, `Shaders/Private/HeightFogCommon.ush` |
| What that means in metres | Extinction at fog height: beta = FogDensity / 10 * ln 2 per metre = 0.0693 * FogDensity per metre. The default 0.02 gives beta 0.00139 per metre, a Koschmieder visibility of about 2.8 km at fog height. Density halves every 10 / FogHeightFalloff metres (default falloff 0.2: every 50 m; maximum falloff 2.0: every 5 m). | [CALC] from [SRC] |
| Density needed for a visibility V | FogDensity = 56.4 / V (V in metres): 2000 m 0.028, 1000 m 0.056, 500 m 0.113, 200 m 0.28, 100 m 0.56. The editor slider tops out at 0.05 (visibility about 1.1 km), but the value is clamped only at 10, so dense fog must be typed or set from code. | [CALC] from [SRC] slider range and clamp |
| Properties | `FogDensity`, `FogHeightFalloff` (clamp 0 to 2), `SecondFogData` (`FogDensity`, `FogHeightFalloff`, `FogHeightOffset`; second density 0 turns it off), `FogInscatteringLuminance` (5.8 name; older projects had `FogInscatteringColor`), `SkyAtmosphereAmbientContributionColorScale`, directional inscattering exponent, start distance and luminance, `FogMaxOpacity`, `StartDistance`, `EndDistance`, `FogCutoffDistance`, `SkyLightCaptureAffectsHeightFogStrength` and `Roughness`. Setters: `SetFogDensity`, `SetSecondFogDensity`, `SetSecondFogHeightOffset`, `SetFogHeightFalloff`, `SetSecondFogHeightFalloff`, `SetFogInscatteringColor`, `SetSecondFogData`, `SetFogMaxOpacity`, `SetStartDistance`. | [SRC] |
| Volumetric fog | `bEnableVolumetricFog` (`SetVolumetricFog`), `VolumetricFogScatteringDistribution` (default 0.2; near 0 for side shafts), `VolumetricFogAlbedo`, `VolumetricFogEmissive`, `VolumetricFogExtinctionScale` (default 1; UI 0.1 to 10), `VolumetricFogDistance` (default 6000 cm, UI 1000 to 10000: only 60 to 100 m of the view), `VolumetricFogStartDistance`, `VolumetricFogNearFadeInDistance`. It ignores start distance, max opacity and cutoff distance and cannot exactly match height fog. | [SRC], [DOC] |
| Volumetric fog grid | `r.VolumetricFog.GridPixelSize` 16, `r.VolumetricFog.GridSizeZ` 64, `r.VolumetricFog.DepthDistributionScale` 32, temporal reprojection on. The unit of volumetric extinction versus the height-fog density is not the same path (`VolumetricFog.usf`): I did not verify the conversion. | [SRC] defaults; conversion gap |
| Cost | Epic: similar to two layers of constant-density height fog; a far start distance keeps the near field clear and can cut cost by 50 percent or more. | [DOC] |
| Sky atmosphere over fog | The project has `r.SupportSkyAtmosphereAffectsHeightFog=True` [OWN]; then the fog inscattering and directional inscattering colours must be black and `SetHeightFogContribution` sets the amount [DOC]. | [OWN], [DOC] |
| Local Fog Volume (new in our 5.8 headers) | Actor `ALocalFogVolume` with `ULocalFogVolumeComponent`: `RadialFogExtinction` (UI 0 to 2), `HeightFogExtinction`, `HeightFogFalloff` (1 to 5000), `HeightFogOffset`, `FogPhaseG` (0.2), `FogAlbedo`, `FogEmissive`, `FogStartDistance` (cm), `FogSortPriority`; setters for each. CVars `r.LocalFogVolume` (1), `.RenderIntoVolumetricFog` (1), `.MaxDensityIntoVolumetricFog` 0.01, `.ApplyOnTranslucent` 0, `.TilePixelSize` 128, `.TileMaxInstanceCount` 32. Radial and height fog combine through coverage = 1 - transmittance. | [SRC] |
| Fit | Global height fog gives one fog slab for the whole map, with a soft top (falloff at most 2). A valley fog bank with a defined top and an edge needs local volumes or a second height-fog layer with a height offset. Local Fog Volume is the built-in answer for bank-shaped fog; its cost and how many volumes the map may use are unmeasured. | [DESIGN] |

### 2.6 Post-process exposure

| Item | Detail | Tag |
|---|---|---|
| Methods | `AutoExposureMethod`: histogram, basic, manual. | [SRC] |
| Range | `AutoExposureMinBrightness`, `AutoExposureMaxBrightness` (clamp min -10, UI max 20; luminance in cd/m2, or EV100 when "extend default luminance range" is on; the project has `ExtendDefaultLuminanceRange=True`). Eye adaptation is off when min equals max. | [SRC], [OWN] |
| Speed | `AutoExposureSpeedUp` and `...SpeedDown` in f-stops per second. | [SRC] |
| Compensation | `AutoExposureBias` shown as "Exposure Compensation" (UI -15 to 15). | [SRC] |
| Use | Day-night needs a min/max EV curve driven by sun elevation: the night limit must allow EV -4 or lower for moonlight and headlights, and the day limit about 16 (section 2.4). Tunnel entry needs a fast speed-up. Trailer shots may fix exposure in manual mode. | [DESIGN] |

### 2.7 Lumen, wet roads, reflections

| Item | Detail | Tag |
|---|---|---|
| Project state | Lumen global illumination and reflections on (`r.DynamicGlobalIlluminationMethod=1`, `r.ReflectionMethod=1`), hardware ray tracing for Lumen off while developing (`r.Lumen.HardwareRayTracing=False`; set back to True for trailer captures), front-layer translucency reflections on, Substrate on, virtual textures on, TSR (`r.AntiAliasingMethod=4`). | [OWN `Config/DefaultEngine.ini`] |
| Wetness | There is no built-in wet-road system in what I read. Wet shading is a material job: lower roughness, darker base colour, a water layer on puddles, driven by one wetness value. Substrate gives layered materials. Lumen reflections then show the sky, lamps and headlights on the road. | [DESIGN]; no engine source read for wetness |
| Risk | Software Lumen reflections on a near-mirror road are the weak case; the sharp reflection needs hardware ray tracing or screen traces, which we have turned off while developing. A wet-road look has to be judged in both modes (section 8.6). | [DESIGN] |
| Update speed | UDS lists Lumen's update speed as a cost-for-latency trade [WEB]; its CVar names were not read by me. | gap |

### 2.8 Material Parameter Collection (global wetness, snow)

| Item | Detail | Tag |
|---|---|---|
| Blueprint library | `UKismetMaterialLibrary::SetScalarParameterValue(WorldContext, Collection, Name, Value)` and `SetVectorParameterValue(..., FLinearColor)`. | [SRC] |
| C++ instance path | Through the world's collection instance (`UWorld::GetParameterCollectionInstance`) for per-frame writes without the Blueprint library. | [MEM] |
| Limits | The collection holds up to 1024 scalar and 1024 vector parameters (scalars are packed four to a vector). | [MEM] |
| Use | One collection `HTS_Env` read by every road, landscape, vegetation and prop master material: wetness, puddle amount, snow cover, snow line altitude, rain intensity, wind, night factor. Material changes then need no per-material update. The same collection is keyable in Sequencer. | [DESIGN] |

### 2.9 SunPosition plugin (read in full)

| Item | Detail | Tag |
|---|---|---|
| Signature | `USunPositionFunctionLibrary::GetSunPosition(float Latitude, float Longitude, float TimeZone, bool bIsDaylightSavingTime, int32 Year, int32 Month, int32 Day, int32 Hours, int32 Minutes, int32 Seconds, FSunPositionData& Out)`. The struct `FSunPositionData` has `Elevation`, `CorrectedElevation` (refraction), `Azimuth` (clockwise from north), `SunriseTime`, `SunsetTime`, `SolarNoon` (all `FTimespan`, local time). Module `SunPosition`, runtime, loads at PostEngineInit. | [SRC] |
| Method | The NOAA spreadsheet series (Meeus based): Julian day from `FDateTime::GetJulianDay`, mean longitude and anomaly, equation of the centre, apparent longitude, obliquity, declination, equation of time, hour angle, zenith, an approximate refraction, sunrise at 90.833 deg zenith. Longitude is east positive (solar noon uses minus 4 minutes per degree east). | [SRC] |
| Gotcha 1 | `Elevation` and `CorrectedElevation` are returned as 180 + the real elevation ("to fit the engine coordinate system"). Subtract 180 before use. | [SRC] |
| Gotcha 2 | An invalid date logs a warning and returns with the output left at zero. The in-file self test against NOAA values is commented out (`//TestCalculator()`), so Epic does not run it. | [SRC] |
| Gotcha 3 | Inputs are `float`; time of day is whole seconds. Fine for a sun (a second of time is 0.004 deg). It cannot return a moon. | [SRC] |
| Accuracy | NOAA states sunrise and sunset accurate to within about a minute between plus and minus 72 deg latitude and the algorithm is "very good" 1800 to 2100 (their spreadsheets: 1901 to 2099). Epic's file tests against NOAA values at a tolerance of 0.01 percent of the value. | [WEB] NOAA page, [SRC] |
| Our use | Call it for the sun, or port the same series in plain C++ so the core stays free of Unreal types (section 4.3). | [DESIGN] |

### 2.10 GeoReferencing and DaySequence

| Item | Detail | Tag |
|---|---|---|
| GeoReferencing | Plugin enabled [OWN]. The subsystem `GeoReferencingSystem` exposes engine to projected, to ECEF, to geographic and back (K2_ functions), so any game position converts to latitude and longitude. I did not read its geographic type or its setup requirements. | [SRC] header names only |
| DaySequence | Experimental, not enabled. Useful as a time-of-day player inside Sequencer for trailer shots; not a dependency for gameplay (Experimental plugins carry Epic's caution to avoid shipping them [OWN `ASSET_GAPS.md`]). | [SRC], [OWN] |

### 2.11 Niagara camera-attached precipitation and MegaLights

| Item | Detail | Tag |
|---|---|---|
| Niagara collision | Niagara ships a Scene Depth collision test module (`Content/Modules/Collision/SceneDepthTest`) and an enum `SceneDepthCollisionQueryMethod`, besides CPU line traces and distance fields (UDS offers the same three choices). A GPU emitter that collides with the scene depth needs no mesh distance fields. | [SRC] file names, [WEB] UDS options |
| Roof problem | Depth collision from the camera view sees what the camera sees; rain over a covered bridge or a tunnel seen from the side needs an occlusion mask or kill volumes (Easy Weather uses a scene capture; UDS has kill sphere and occlusion volumes). Our road tools know every tunnel and bridge (section 7). | [WEB], [DESIGN] |
| Spawn | Spawn box around the camera with a forward offset, so cost is a function of box size and rate, not of the map. | [WEB] UDS spawn settings |
| MegaLights | Project: `r.MegaLights.EnableForProject=True`. Per light: `bAllowMegaLights`, `MegaLightsShadowMethod` (ray tracing preferred: fixed cost, area shadows, depends on the ray-tracing geometry quality). Post-process volume override `bMegaLights`. Source comment: "MegaLights requires Hardware Ray Tracing and Shader Model 6" and replaces other direct-lighting and shadow methods when on. Volume scattering has its own CVars (`r.MegaLights.Volume`, `.Volume.Unified`, `.Volume.GridPixelSize`, `.Volume.GridSizeZ`, `.Volume.NumSamplesPerVoxel`). `r.MegaLights.DirectionalLights` also exists. | [SRC], [OWN] |
| Headlights in fog | Headlight beams in volumetric fog depend on MegaLights volume support or on ordinary spot lights injected into volumetric fog. I could not verify which one works in 5.8 in our project; it has to be tested in the editor. | gap |

### 2.12 Project settings already present [OWN `Config/DefaultEngine.ini`]
`r.SupportSkyAtmosphereAffectsHeightFog=True`, `r.MegaLights.EnableForProject=True`, `r.Lumen.TranslucencyReflections.FrontLayer.EnableForProject=True`, `r.DefaultFeature.AutoExposure.ExtendDefaultLuminanceRange=True`, `r.EyeAdaptation.CachedLightingPreExposure=8`, `r.Substrate=True`, `r.VirtualTextures=True`, `r.RayTracing=True`. No sky actor, SunPosition call or weather code exists in `Source` or `Plugins` yet (grep of `SunPosition|DaySequence|SkyAtmosphere` found nothing) [OWN].

## 3. Real climate of Kumaon, by altitude band

### 3.1 Stations used and how good they are

| Station | Elevation | Source | Period | Quality |
|---|---|---|---|---|
| Pantnagar (Terai) | about 230 m (SRTM 236 m, surveyed 230 m [OWN `MAP_ACCURACY.md` B8]) | Wikipedia table crediting IMD | 1991-2020, extremes 1985-2020 | good; humidity at 17:30 IST [WEB] |
| Haldwani | 424 m | Wikipedia table crediting climate-data.org | not stated | modelled data, lower trust [WEB] |
| Nainital | 2084 m (infobox) or 1938 m (lead of the same article) | Wikipedia table crediting IMD | table titled 1961-1979 but cited as 1961-1990 | older period, inconsistent title [WEB] |
| Mukteshwar | 2171 m | Wikipedia table crediting IMD | 1991-2020, extremes 1901-2020 | good [WEB] |
| Almora | 1604 m (text) or 1642 m (infobox) | Wikipedia table crediting Weatherspark | not stated | poor: the article's own text and table disagree (annual rain 888.7 mm in the table, 1132.5 mm in the text) [WEB] |
| Kathgodam | 554 m | Wikipedia has no climate data for it | none | use Haldwani and Pantnagar |

All station URLs are in section 10. Rainy day = IMD's threshold is 2.5 mm per day [MEM]; the pages did not say.

### 3.2 Temperature, rainfall and rainy days by month

Rainfall mm / rainy days. T = mean daily maximum / minimum in deg C. N = Nainital, M = Mukteshwar, P = Pantnagar, H = Haldwani (rain only, climate-data.org), A = Almora (Weatherspark, rain only).

| Month | Pantnagar (230 m) Tmax/Tmin, rain/days, RH | Haldwani (424 m) Tmax/Tmin, rain | Nainital (about 2000 m) Tmax/Tmin, rain/days, RH | Mukteshwar (2171 m) Tmax/Tmin, rain/days, RH | Almora (about 1600 m) Tmax/Tmin, rain |
|---|---|---|---|---|---|
| Jan | 19.6 / 5.5, 28.0 / 1.6, 71 | 20.0 / 7.8, 57 | 10.9 / 1.7, 82.4 / 3.5, 65 | 12.1 / 1.7, 45.6 / 3.0, 61 | 13.9 / 5.6, 20.2 |
| Feb | 24.0 / 7.7, 34.6 / 2.2, 57 | 22.9 / 9.2, 33 | 11.9 / 3.3, 66.1 / 3.9, 60 | 13.5 / 2.7, 68.1 / 4.2, 63 | 16.1 / 7.2, 27.7 |
| Mar | 29.2 / 11.5, 22.4 / 1.6, 46 | 28.4 / 13.9, 35 | 16.1 / 7.3, 57.1 / 3.5, 53 | 17.9 / 5.8, 46.8 / 3.6, 57 | 20.6 / 10.6, 17.8 |
| Apr | 34.9 / 16.0, 15.0 / 1.3, 33 | 34.3 / 18.2, 8 | 20.7 / 11.8, 33.8 / 2.8, 49 | 22.4 / 9.7, 46.2 / 4.0, 45 | 25.6 / 15.0, 17.5 |
| May | 36.7 / 21.0, 46.4 / 3.3, 40 | 37.0 / 22.0, 40 | 23.2 / 14.3, 72.4 / 4.7, 48 | 24.2 / 12.1, 63.9 / 5.7, 56 | 28.3 / 17.8, 30.5 |
| Jun | 35.8 / 24.3, 179.7 / 7.6, 56 | 35.5 / 23.7, 256 | 23.4 / 16.2, 339.1 / 12.8, 66 | 23.7 / 13.8, 158.6 / 9.4, 71 | 27.8 / 18.9, 115.0 |
| Jul | 33.0 / 25.3, 397.7 / 14.0, 74 | 31.2 / 23.4, 649 | 21.7 / 16.3, 685.4 / 20.4, 82 | 21.4 / 14.2, 288.4 / 14.6, 88 | 25.6 / 20.0, 258.5 |
| Aug | 32.6 / 25.0, 412.0 / 14.6, 78 | 30.4 / 23.1, 587 | 21.0 / 16.0, 556.4 / 19.8, 84 | 20.9 / 13.9, 283.4 / 14.1, 90 | 25.6 / 20.0, 236.8 |
| Sep | 32.5 / 23.1, 263.5 / 8.5, 75 | 30.5 / 22.4, 301 | 20.5 / 13.7, 346.3 / 11.1, 79 | 20.8 / 12.6, 228.9 / 9.8, 86 | 25.0 / 18.9, 128.8 |
| Oct | 31.0 / 16.9, 30.0 / 1.3, 69 | 29.5 / 17.7, 110 | 18.8 / 9.7, 54.7 / 2.8, 65 | 19.7 / 9.3, 30.4 / 1.7, 73 | 23.3 / 15.0, 23.8 |
| Nov | 27.4 / 10.3, 3.1 / 0.3, 72 | 25.2 / 11.8, 5 | 15.3 / 5.8, 7.7 / 0.5, 62 | 17.2 / 6.1, 7.9 / 0.7, 67 | 20.0 / 10.6, 3.3 |
| Dec | 22.6 / 6.2, 11.6 / 0.6, 72 | 21.1 / 8.3, 14 | 12.8 / 2.9, 23.9 / 1.4, 59 | 14.4 / 3.6, 17.7 / 1.1, 58 | 16.1 / 7.2, 8.8 |
| Year | 30.0 / 16.1, 1443.9 / 56.9, 62 | 28.8 / 16.8, 2095 | 18.0 / 9.9, 2305.3 / 87.2, 64 | 19.0 / 8.8, 1286 / 71.6, 68 | 22.3 / 13.9, 888.7 |
| Tag | [WEB] Wikipedia Pantnagar (IMD) | [WEB] Wikipedia Haldwani (climate-data.org; daily means in source: 13.9 to 29.6) | [WEB] Wikipedia Nainital (IMD; humidity at 17:30 IST) | [WEB] Wikipedia Mukteshwar (IMD) | [WEB] Wikipedia Almora (Weatherspark; low trust) |

Observations from the table [CALC]:
- Monsoon months June to September carry about 80 to 90 percent of the year at every station: Pantnagar 1252.9 of 1443.9 mm (87 percent), Nainital 1927.2 of 2305.3 (84 percent).
- Rain per rainy day is large: Nainital July 33.6 mm, Pantnagar August 28.2 mm, Mukteshwar September 23.4 mm; even January at Nainital gives 23.5 mm per rainy day (winter storms are few but wet). Rainfall in the hills is heavier than in the Terai on the same day count.
- Monthly rainy days at Nainital reach 20.4 (July) and 19.8 (August): rain on two days of three; at Pantnagar 14 to 14.6 days.
- The Wikipedia text for Nainital says the monsoon "begins by mid-May"; the table shows May rain of only 72 mm and June 339 mm, so the text is wrong or loose. I use the table [WEB].
- Almora rain per month is low against Nainital (July 258.5 vs 685.4 mm); the Almora source is the weakest here. Do not tune Almora from it.

### 3.3 Temperature lapse rate from the tables

Station pairs with the same period (Pantnagar 230 m to Mukteshwar 2171 m, both 1991-2020), distance 1.94 km [CALC from section 3.2].

| Month | Tmax lapse (deg C per km) | Tmin lapse | Mean lapse |
|---|---|---|---|
| Jan | 3.9 | 2.0 | 2.9 |
| Feb | 5.4 | 2.6 | 4.0 |
| Mar | 5.8 | 2.9 | 4.4 |
| Apr | 6.4 | 3.2 | 4.8 |
| May | 6.4 | 4.6 | 5.5 |
| Jun | 6.2 | 5.4 | 5.8 |
| Jul | 6.0 | 5.7 | 5.8 |
| Aug | 6.0 | 5.7 | 5.9 |
| Sep | 6.0 | 5.4 | 5.7 |
| Oct | 5.8 | 3.9 | 4.9 |
| Nov | 5.3 | 2.2 | 3.7 |
| Dec | 4.2 | 1.3 | 2.8 |

Reading: the standard 6.5 K per km holds for afternoon maxima from April to September, and monsoon means sit at 5.8, close to the wet-adiabatic value. In winter the mean lapse is only 2.8 to 4 per km and the night lapse 1.3 to 2.6, which is the footprint of cold air pooling in the plains (inversions: the Terai is colder at night than a hill station at 2000 m is, relative to the standard atmosphere). Literature: a Western Himalaya study found a bimodal annual pattern of lapse rates and a better fit than the fixed 6.5; monsoon months lower, linked to latent heat; studies along Himalayan slopes quote a wide range from 3.0 to 10.8 K per km [WEB search summaries, not read in full]. Only Pantnagar is a plains point here; Pantnagar to Nainital (different periods) gives 6.5 for maxima, 3.4 for minima, 4.9 for means [CALC]. **For the game: a month-dependent lapse (table above) plus a night inversion term beats a fixed 6.5.**

### 3.4 Snow line and freezing level

| Fact | Value | Tag |
|---|---|---|
| Nainital snow | Light snow on the peaks above about 2000 m in winter, mostly with western disturbances; frost and mist in December and January | [WEB] Wikipedia Nainital |
| Mukteshwar snow | Occasional, sparse, December and January; no snow day count given | [WEB] Wikipedia Mukteshwar |
| Regional permanent snow line | about 4500 m for Kumaon and Garhwal, moving by more than 1000 m between summer and winter; only a quiz page, not a measurement | [WEB] weak |
| Seasonal snow line research | A 2024 paper on the Pindari basin (Kumaon) says the snow line moves strongly across seasons and years; monthly elevations are in the full paper, which I did not read | [WEB] abstract only |
| Mean-temperature freezing level (fair weather) | Z0 = 2171 m + 1000 m * Tmean(Mukteshwar) / 6.5: Jan 3233 m, Feb 3417, Mar 3994, Apr 4640, May 4963, Jun 5056, Jul 4909, Aug 4848, Sep 4740, Oct 4402, Nov 3963, Dec 3556 | [CALC] inputs [WEB], lapse 6.5 [MEM] |
| Night-minimum freezing level | Same with Tmin: Jan 2433 m, Feb 2586, Mar 3063, Apr 3663, May 4033, Jun 4294, Jul 4356, Aug 4309, Sep 4109, Oct 3602, Nov 3109, Dec 2725 | [CALC] |
| Caveat | The two rows above extrapolate upward from one station with the free-air 6.5 K per km. The surface-to-surface lapse in winter is much smaller (section 3.3), so near the ground the real freezing level in winter is lower than the surface trend suggests; treat these as rough levels, not snow lines. | [CALC] |
| During a western disturbance | Air is several degrees colder than the monthly mean; the snow level falls to the height where wet-bulb temperature is about 0 to 1 deg C. The "several degrees" and the wet-bulb criterion are textbook, not sourced today. | [MEM] |

Game rule proposal [DESIGN]: precipitation type by the temperature at the truck's real altitude (snow below about +1 deg C wet-bulb, sleet 1 to 2, rain above), with a storm cooling term in winter; ground snow cover builds above the freezing level and melts above it (rate by temperature and sun); "snow line" shown to materials as one real-altitude number in the MPC.

### 3.5 Monsoon dates, storms, fog, wind, cloud

| Item | What is known | Tag |
|---|---|---|
| Onset 2025 | The monsoon advanced into many parts of Uttarakhand on 20 June 2025 and covered the whole state on 24 June 2025 | [WEB] IMD figures via a search summary |
| Onset 2024 | Into most parts on 27 June 2024, whole state on 28 June | [WEB] same |
| Withdrawal | From the whole state on 2 October 2024 and on 26 September 2025 | [WEB] same |
| Normal dates | IMD revised its normals in 2020 (onset from 1961-2019, withdrawal from 1971-2019). For Delhi the new normal onset is 27 June and withdrawal 25 September. The Uttarakhand figure was not found: I use about 20 to 25 June onset and withdrawal late September to early October as a working range. | [WEB] Delhi; the Uttarakhand range is [MEM] |
| Intensity of storms | A news summary lists 24-hour totals in one extreme storm: Nainital 535 mm, Bhimtal 402, Mukteshwar 340.8, Haldwani 325.4, Ram Nagar 227 mm. The date was not in the summary (it may be 2021; unverified). Mukteshwar's record was described as breaking a 107-year record. | [WEB] weak, treat as "extremes of 300 to 500 mm in a day exist" |
| Trend | Annual precipitation is falling across Upper Kumaon districts in a Frontiers study; Almora monsoon rain about -3.3 mm per year over 1950-2018 | [WEB] search summary |
| Pre-monsoon thunderstorms | April to June convective storms and hail with afternoon build-up; Almora's text says much rain comes from convective thunderstorms | [MEM]; [WEB] Wikipedia Almora (low) |
| Winter storms | Western disturbances give widespread rain and snow on peaks in December to March; Nainital January: 82.4 mm in 3.5 rainy days | [WEB] Nainital text and table |
| Fog classes | IMD: dense fog is visibility 50 to 199 m and very dense below 50 m; moderate fog 200 to 499 m and shallow 500 to 1000 m | [WEB] dense / very dense from a December 2025 IMD bulletin summary; moderate / shallow [MEM] |
| Terai fog | Winter fog is frequent and widespread in the Indo-Gangetic plains in December and January, more at night than by day; a Nepal Terai study of 1980-2015 airport data puts the peak in December and January. In December 2023 IMD bulletins showed Pantnagar at visibility 25 m at 0830 IST (one morning, not a statistic). | [WEB] |
| Fog hours | Fog typically thickest around dawn and lifting by late morning | [MEM]; no source gives hours for Pantnagar |
| Hill fog and mist | Nainital: frost and mist common in December and January; monsoon: 82 to 84 percent humidity at 17:30 and rain on 20 days of 31 | [WEB] Nainital |
| Valley and mountain breeze | By day air flows up the slopes (valley breeze) and after sunset the cooled slope air flows down (mountain breeze), mostly in calm clear weather. The page gives no clock times and no speeds. | [WEB] Wikipedia; times and speeds [MEM] |
| Mean wind | Our own wind core assumes passes at a mean of 8 to 12 m/s with gusts to 20 to 25 m/s (memory number in `DRIVING.md`); not checked today. | [OWN], itself [MEM] |
| Cloud cover | Overcast most of June to September, clearest October to November, winter cloud with western disturbances | [MEM]; no cloud-fraction table found |
| Visibility, clear air | Very high in clear dry post-monsoon air (tens of km); in monsoon rain and haze 1 to 4 km | [MEM]; no number read |
| Rain intensity classes | See section 5.5 | [WEB] |

## 4. Sun and moon geometry

### 4.1 Sun at the map's latitude (computed with the same NOAA series Epic uses)

Latitude 29.4 N, longitude 79.5 E, UTC+5:30, year 2026; local mean time differs from IST by about 10 to 20 minutes (solar noon is 11:57 to 12:26 IST). Sunrise and sunset use the 90.833 deg zenith (refraction plus disc). Elevation is at solar noon, geometric. [CALC] by `sunmoon_calc.ps1`, series of Epic's `SunPosition.cpp` [SRC] / NOAA [WEB].

| Date | Declination (deg) | Sunrise | Solar noon | Sunset | Day (h) | Noon elevation (deg) | Sunrise azimuth (deg from N) | Civil / nautical / astronomical twilight (min after sunrise or before sunset, to -6 / -12 / -18 deg) |
|---|---|---|---|---|---|---|---|---|
| 21 Jan | -19.9 | 07:06 | 12:23 | 17:40 | 10.57 | 40.7 | 113 | 25 / 54 / 83 |
| 21 Feb | -10.5 | 06:46 | 12:26 | 18:05 | 11.33 | 50.1 | 102 | 24 / 52 / 79 |
| 20 Mar (equinox) | -0.1 | 06:16 | 12:20 | 18:23 | 12.12 | 60.5 | 90 | 24 / 51 / 79 |
| 21 Apr | 11.9 | 05:40 | 12:11 | 18:42 | 13.04 | 72.5 | 76 | 25 / 54 / 84 |
| 21 May | 20.2 | 05:17 | 12:09 | 19:01 | 13.73 | 80.8 | 67 | 26 / 58 / 91 |
| 21 Jun (solstice) | 23.4 | 05:13 | 12:14 | 19:15 | 14.03 | 84.0 | 63 | 27 / 60 / 96 |
| 21 Jul | 20.5 | 05:26 | 12:18 | 19:11 | 13.76 | 81.1 | 66 | 26 / 58 / 92 |
| 21 Aug | 12.1 | 05:44 | 12:15 | 18:47 | 13.06 | 72.7 | 76 | 25 / 54 / 84 |
| 23 Sep (equinox) | -0.1 | 06:01 | 12:04 | 18:08 | 12.12 | 60.5 | 90 | 24 / 51 / 79 |
| 21 Oct | -10.7 | 06:17 | 11:57 | 17:36 | 11.31 | 49.9 | 102 | 24 / 52 / 80 |
| 21 Nov | -19.9 | 06:41 | 11:58 | 17:15 | 10.57 | 40.7 | 113 | 25 / 54 / 83 |
| 21 Dec (solstice) | -23.4 | 07:02 | 12:10 | 17:18 | 10.26 | 37.2 | 117 | 26 / 56 / 85 |

Notes [CALC]:
- Twilight length is almost constant (civil 24 to 27 min), because the sun sets steeply at 29 N: dusk is short. Nautical dusk 51 to 60 min, astronomical 79 to 96 min. This tells the artist how fast dusk must go: the sun falls from the horizon to -6 deg in about 25 minutes.
- The sun is never lower than 37.2 deg at noon and reaches 84.0 deg at the June solstice: the sun passes almost overhead (zenith angle 6 deg). In summer the road shadow is short at noon.
- Latitude and longitude changes across the corridor are tiny: for 29.2 N 79.4 E and 29.6 N 79.7 E the solstice sunrise differs by under 2 minutes and the noon elevation by 0.2 deg. At the map's extremes the June day is 13.97 h at 28.6 N and 14.19 h at 31.3 N; the December day 10.32 h and 10.11 h; December noon elevation 38.0 and 35.3 deg. So **one latitude (29.4 N) is enough for the Kumaon corridor; for the wider map use the player's latitude from GeoReferencing**.
- Dates are for 2026; other years change the times by a few minutes at most (the equation of time repeats within a couple of minutes).

### 4.2 Moon: phase, position, brightness

| Item | Value / method | Tag |
|---|---|---|
| Mean synodic month | 29.530588 days (29 d 12 h 44 m 3 s); individual months vary between 29.26 and 29.80 days | [WEB] NASA eclipse site (search summary) |
| Mean value used by Wikipedia | 29.53059 days; counting from a known new moon, the remainder modulo 29.53059 is the age; this ignores the time of day and can be off by several hours; a single month can differ by up to about seven hours | [WEB] |
| Reference new moons | 6 January 2000 about 18:14 UTC (Meeus epoch, JDE 2451550.09766 is the mean-new-moon epoch in Meeus) and 8 April 2024 about 18:21 UTC (the total solar eclipse). Wikipedia confirms only the method and gives 11 August 1999 as an example epoch. The minute values are from memory. | [MEM] |
| Illuminated fraction | k = (1 - cos(elongation)) / 2, with elongation the Sun-Earth-Moon angle (about equal to the difference of ecliptic longitudes of moon and sun) | [WEB] Wikipedia |
| Moonrise shift | About 49 minutes later each day (derived from the phase-versus-moonrise table: about 6 h per 7.4 days) | [CALC] from [WEB] |
| Moon light level | Full moon at zenith about 0.26 lux, disc 0.568 deg; a quarter moon is much less than half of a full moon because of the opposition surge (a rough 10 percent is a memory figure) | [DOC]; the quarter figure [MEM] |
| Moon in the engine | The second atmosphere light at index 1 | section 2.4 |

### 4.3 Formulas to implement in the plain-C++ core

All angles in degrees unless stated. Nothing here needs a library. Every constant below is read from a source named in the row.

**Sun (NOAA / Meeus low-precision series; Epic uses the same).** Inputs: Julian day JD (UTC), latitude, longitude (east positive). Steps, in the order Epic's code [SRC] uses:
1. T = (JD - 2451545) / 36525.
2. Mean longitude L0 = 280.46646 + T * (36000.76983 + T * 0.0003032), reduced to 0..360.
3. Mean anomaly M = 357.52911 + T * (35999.05029 - 0.0001537 * T).
4. Eccentricity e = 0.016708634 - T * (0.000042037 + 0.0000001267 * T).
5. Equation of centre C = sin(M) * (1.914602 - T * (0.004817 + 0.000014 * T)) + sin(2M) * (0.019993 - 0.000101 * T) + sin(3M) * 0.000289.
6. True longitude = L0 + C; apparent longitude = true - 0.00569 - 0.00478 * sin(125.04 - 1934.136 * T).
7. Mean obliquity = 23 + (26 + (21.448 - T * (46.815 + T * (0.00059 - T * 0.001813))) / 60) / 60; corrected obliquity = mean + 0.00256 * cos(125.04 - 1934.136 * T).
8. Declination = asin(sin(obliquity) * sin(apparent longitude)).
9. Equation of time (minutes) = 4 * degrees(y * sin(2 L0) - 2 e sin(M) + 4 e y sin(M) cos(2 L0) - 0.5 y^2 sin(4 L0) - 1.25 e^2 sin(2M)), with y = tan^2(obliquity / 2).
10. True solar time TST (min) = local clock minutes + EoT + 4 * longitude - 60 * timezone, reduced modulo 1440; hour angle = TST / 4 + 180 if TST is negative, else TST / 4 - 180 (Epic's branch).
11. Zenith: cos(z) = sin(lat) sin(decl) + cos(lat) cos(decl) cos(HA); elevation = 90 - z.
12. Azimuth (clockwise from north) from cos(az) = (sin(lat) cos(z) - sin(decl)) / (cos(lat) sin(z)); azimuth = 540 - az when HA is negative, else az + 180 (mod 360).
13. Refraction (degrees) for elevation h: 0 above 85; between 5 and 85: (58.1 / tan h - 0.07 / tan^3 h + 0.000086 / tan^5 h) / 3600; between -0.575 and 5: (1735 - 518.2 h + 103.4 h^2 - 12.79 h^3 + 0.711 h^4) / 3600; below -0.575: -20.774 / tan h / 3600. The sunrise rule uses 90.833 deg zenith (zenith plus 0.833 deg of refraction and radius).
Accuracy: sunrise and sunset within about one minute for latitudes up to 72 deg; valid for years 1800 to 2100 well and 1901 to 2099 for the spreadsheet date approximation [WEB]. The date arithmetic in our core must use a proleptic Gregorian Julian day (same as `FDateTime::GetJulianDay`), not the spreadsheet shortcut. Visual error is far below one pixel of the disc.
Hour angle for a given altitude a (twilight, sunrise): cos(H) = (sin(a) - sin(lat) sin(decl)) / (cos(lat) cos(decl)); a = -0.833 sunrise, -6 civil, -12 nautical, -18 astronomical [CALC, standard formula, matches the NOAA code for 90.833]. Twilight durations in 4.1 come from this.

**Moon (Paul Schlyter's low-precision method, https://stjarnhimlen.se/comp/ppcomp.html [WEB]).** Day number d (valid 1900 to 2100): d = 367 y - 7 (y + (m + 9) / 12) / 4 + 275 m / 9 + D - 730530, integer divisions, plus UT / 24. Obliquity = 23.4393 - 3.563E-7 d.
- Sun: w = 282.9404 + 4.70935E-5 d, e = 0.016709 - 1.151E-9 d, M = 356.0470 + 0.9856002585 d; E = M + e (180 / pi) sin M (1 + e cos M); sun longitude = true anomaly v + w.
- Moon orbit: N = 125.1228 - 0.0529538083 d; i = 5.1454; w = 318.0634 + 0.1643573223 d; a = 60.2666 Earth radii; e = 0.054900; M = 115.3654 + 13.0649929509 d. Solve Kepler's equation for E, then position; rotate into ecliptic longitude and latitude with N, w, i.
- Perturbations to ecliptic longitude: -1.274 sin(Mm - 2D), +0.658 sin(2D), -0.186 sin(Ms), -0.059 sin(2Mm - 2D), -0.057 sin(Mm - 2D + Ms), +0.053 sin(Mm + 2D), +0.046 sin(2D - Ms), +0.041 sin(Mm - Ms), -0.035 sin(D), -0.031 sin(Mm + Ms), -0.015 sin(2F - 2D), +0.011 sin(Mm - 4D). To latitude: -0.173 sin(F - 2D), -0.055 sin(Mm - F - 2D), -0.046 sin(Mm + F - 2D), +0.033 sin(F + 2D), +0.017 sin(2Mm + F). Distance (Earth radii): -0.58 cos(Mm - 2D) - 0.46 cos(2D). Definitions: Ls = Ms + ws, Lm = Mm + wm + Nm, D = Lm - Ls, F = Lm - Nm.
- Then ecliptic to equatorial (rotate by the obliquity), hour angle from local sidereal time (GMST at 0h UT = sun mean longitude + 180 deg, plus 15 deg per hour of UT, plus longitude), altitude and azimuth as for the sun. Topocentric parallax: parallax = asin(1 / distance in Earth radii); altitude_topocentric = altitude_geocentric - parallax * cos(altitude). The azimuth needs no correction at this accuracy.
- Stated accuracy: 1 to 2 arc minutes with all terms; about 2 deg without perturbations; with only the three largest longitude terms and the largest latitude term errors rarely exceed 0.25 deg in longitude and 0.15 deg in latitude [WEB].
- **My check [CALC, script today]:** with all terms the elongation (moon longitude minus sun longitude) was 0.00 deg at 2000-01-06 18:14 UTC and at 2024-04-08 18:21 UTC (two new moons) and 179.97 deg at 2024-04-23 23:49 UTC (a full moon); those event times are [MEM], so this is a consistency check, not an independent proof. A late-November 2026 sample shows a full moon reaching 82 deg altitude over Kumaon at 23:30 IST, plausible for a winter full moon at 29.4 N (decl +20 to +25: 90 - 29.4 + about 22 = 82).
- Phase for the shader: k = (1 - cos(elongation)) / 2; waxing when elongation is between 0 and 180. The simple "age = (JD - new moon epoch) mod 29.53059" is within hours and good for the moon texture, but it will disagree with the position formula near the quarters by up to about 7 hours; use the elongation from the position formula and one source of truth.

**Stars.** Sidereal time (Meeus): GMST = 280.46061837 + 360.98564736629 * (JD - 2451545) + 0.000387933 T^2 [MEM]; local sidereal time = GMST + east longitude. A star dome texture rotates about the celestial pole (tilted by the latitude) by that angle. The engine draws no stars [MEM; confirm in the editor]. Star visibility depends on the sun below -18 deg (astronomical twilight, section 4.1), moon phase and height (a bright moon hides the Milky Way), clouds and hill-station light pollution (Haldwani is the only big glow on the map) [MEM / DESIGN].

**Coordinates.** Our game axes: +X east, +Y south (the wind direction note in `HtsVehWind.h` [OWN]), so a compass bearing A (clockwise from north) becomes game X = sin A, Y = -cos A [CALC from OWN]. The engine's directional light points along its forward vector; the sun's light direction is the opposite of the vector towards the sun. Check the map's north offset in `GeoReferencing` before shipping.

## 5. Physical facts for the physics and AI side

### 5.1 Friction on wet, damp, snow, ice

| Surface | Value | Tag |
|---|---|---|
| Dry asphalt concrete | 0.65 (a road-code table citing Noon 1994); nominal 0.8 for good tyres on a good road (HyperPhysics, kinetic is lower) | [WEB] both are search summaries |
| Wet asphalt concrete | 0.50 | [WEB] same table |
| Snow | 0.20 to 0.25 | [WEB] same table |
| Ice | 0.10 to 0.15 | [WEB] same table |
| Heavy vehicles | Lorry and bus tyres grip less than car tyres, often much less; at speeds above about 80 km/h the stopping distance is longer, often considerably longer, than the grip measured at 50 km/h predicts (Golden, Ireland, 1976). No truck figures given. | [WEB] TRID abstract |
| Wong textbook bands used by our driving model | dry 0.70-0.90, wet 0.40-0.65, gravel 0.40-0.60, dirt 0.35-0.60, grass 0.30-0.50, mud 0.15-0.40, snow 0.15-0.30, ice 0.05-0.15, scaled by 0.8 for truck tyres (0.80 / 0.52 / 0.52 / 0.48 / 0.40 / 0.28 / 0.20 / 0.08) | [OWN `Docs/DRIVING.md`], itself marked as memory |
| What the code already has | A surface table with asphalt dry, wet, snow, ice and more (`HtsVehSurface.h`) and `WetMu(Surface, Wetness)`: paved surfaces lose up to 35 percent of grip when fully wet (25 percent for a second group). The weather system must feed wetness 0..1 and the surface class. | [OWN] |

The web numbers (dry 0.65, wet 0.50) sit below our dry 0.8 and match our wet 0.52; the 0.8 dry is a tyre-on-good-road value, so the ratio wet/dry is 0.62 (web) versus 0.65 (our table). No truck-specific page was found.

### 5.2 Stopping distance, wet versus dry

Stopping distance = v * t_r + v^2 / (2 mu g) with t_r = 1.5 s, v = 60 km/h = 16.7 m/s [CALC].

| mu | Braking (m) | Total with reaction (m) | Typical surface |
|---|---|---|---|
| 0.8 | 17.7 | 42.7 | dry asphalt, good tyres |
| 0.65 | 21.8 | 46.8 | dry (road-code value) |
| 0.5 | 28.3 | 53.3 | wet asphalt |
| 0.25 | 56.6 | 81.6 | snow |
| 0.1 | 141.6 | 166.6 | ice |

Braking distance ratio wet to dry is 1.6 for mu 0.8 to 0.5 [CALC]. A 2023 simulation paper found a car at 100 km/h stopping in 89 m dry and 99 m wet on asphalt [WEB, single simulation, ABS/model details not read]; our own harness gives a wet to dry stopping ratio of 1.2 to 1.9 for an empty truck [OWN `DRIVING.md`, row "Braking, wet"]. These disagree because the ratio depends on tyre and brake limits: **the model's job is the friction ellipse, not a stored ratio**.

### 5.3 How fast a road wets and dries

| Item | What I found | Tag |
|---|---|---|
| Published model | WETTIME (Harwood and others, 1988): a model of the share of time a pavement is wet, built from laboratory and field tests plus weather records, which also addressed "the minimum wetness that reduces friction" and the drying time after rain. The abstract gives no numbers; the report is on TRID / ROSAP. | [WEB] abstract only |
| NIST | A one-dimensional finite-difference model of surface temperature and time of wetness of concrete pavements (Bentz, 2000): conduction, convection, radiation, precipitation and condensation. | [WEB] abstract only |
| Time constants | No published number was read. | gap |
| Proposal | First-order wetness w in 0..1: rises with rain intensity (about 1 to 2 minutes to saturate at 2.5 mm per h or more, [DESIGN] not sourced), falls by evaporation with a time constant depending on air temperature, sun on the surface, wind and shade (about 20 to 60 minutes sunny and warm, 2 to 6 hours cold or shaded, [DESIGN] not sourced). Keep the constants in a data asset so they can be tuned against reference video of Uttarakhand roads. A film of standing water (puddles) is a second state with its own depth and a drain rate from road cross-fall. | [DESIGN] |
| Drainage | Road drainage gradient should exceed 0.5 percent per design manuals; hot spots below that are typically under 1 percent of road length | [WEB] Wikipedia Aquaplaning |

### 5.4 Puddles and aquaplaning

| Item | Value | Tag |
|---|---|---|
| Onset speed (road vehicles, rough) | V_p = 10.35 * sqrt(p) with p in psi and V_p in mph (Horne and Dreher, NASA); for 35 psi 61 mph (99 km/h). The page calls this a very rough approximation. | [WEB] Wikipedia Aquaplaning |
| For truck tyres | At 80 psi 93 mph (149 km/h), at 120 psi 113 mph (182 km/h) from the same formula. Truck tyres at that pressure with real loads rarely aquaplane at hill-road speeds. | [CALC] from [WEB]; inflation values [MEM] |
| Water depth | The page gives no road depth threshold. For aircraft, dynamic aquaplaning needs a film of at least 2.5 mm; a source note gives 0.25 mm for worn tyres and 0.76 mm for new tyres without saying which type of aquaplaning that is. | [WEB] unclear |
| Tread | Half-worn tread aquaplanes about 4.8 to 6.4 km/h (3 to 4 mph) earlier. | [WEB] |
| Combinations | An unloaded trailer aquaplanes sooner than the cab (uneven weight distribution). | [WEB] |
| Game use | Make aquaplaning a puddle-depth and speed event for an empty trailer, worn tyres, cars and bikes; for a loaded truck on a hill road it shows up mostly in fords and deep ruts (the ford plan in `DRIVING.md`). | [DESIGN] |

### 5.5 Visibility and fog

| Item | Value | Tag |
|---|---|---|
| Koschmieder | x_V = 3.912 / b_ext (visual range from extinction coefficient); contrast falls as exp(-b_ext x); the contrast threshold used is 2 percent (0.02) and experiments found 0.018 to 0.03 visible in daylight | [WEB] Wikipedia Visibility |
| Fog, mist, haze | Fog below 1 km, mist 1 to 2 km, haze 2 to 5 km (meteorological convention on that page) | [WEB] |
| IMD fog classes | Dense 50 to 199 m, very dense below 50 m | [WEB] summary of an IMD bulletin |
| Conversion to Unreal | FogDensity = 56.4 / V(m) at the fog height (section 2.5) | [CALC] from [SRC] |
| Rain intensity classes | Light under 2.5 mm per hour; moderate 2.5 to 7.6; heavy above 7.6; or in the alternate scheme moderate up to 10, heavy 10 to 50, violent above 50 | [WEB] Wikipedia Rain |
| Drop size | Drizzle 0.5 mm falls at about 2 m/s, a 5 mm drop at about 9 m/s; mean diameters from 0.1 to 9 mm; Marshall-Palmer exponential size distribution with mean-inverse 41 R^-0.21 per cm (R in mm/h) | [WEB] |
| Mean drop diameter by intensity | R 1: 0.24 mm; 2.5: 0.30; 7.6: 0.37; 10: 0.40; 25: 0.48; 50: 0.55; 100: 0.64 mm | [CALC] from the Marshall-Palmer slope |
| Visibility in rain | Heavy rain cuts visibility to the order of 1 to 2 km and cloudburst intensity far lower | [MEM]; no number read |
| Behaviour rule for traffic AI | The fastest speed from which a vehicle can stop inside the visible distance V with reaction time t = 1.5 s and deceleration a: v = a (-t + sqrt(t^2 + 2V / a)). For a = 3 m/s2 (loaded truck, wet): V = 30 m gives 35 km/h, 50 m 48, 100 m 73, 200 m 110, 500 m 182 km/h. For a = 2 m/s2: 30, 41, 62, 92, 151 km/h. This is a ceiling set by physics; real drivers keep below it and the AI needs a slower style factor. | [CALC] [DESIGN] |

### 5.6 Air density, temperature, altitude

ISA: T = 288.15 K - 0.0065 K/m * h, p = 101325 Pa * (T / 288.15)^5.25588, density = p / (287.05 * T) [CALC; standard atmosphere constants from memory, [MEM]]. The project lapse of 6.5 K per km is the same.

| Altitude (m) | ISA temperature (deg C) | Pressure (Pa) | Density (kg/m3) | Fraction of sea level |
|---|---|---|---|---|
| 0 | 15.0 | 101325 | 1.225 | 1.000 |
| 230 (Pantnagar) | 13.5 | 98581 | 1.198 | 0.978 |
| 500 | 11.8 | 95461 | 1.167 | 0.953 |
| 1000 | 8.5 | 89875 | 1.112 | 0.907 |
| 1650 (Almora) | 4.3 | 83011 | 1.042 | 0.851 |
| 2000 | 2.0 | 79495 | 1.007 | 0.822 |
| 2084 (Nainital) | 1.5 | 78670 | 0.998 | 0.815 |
| 3000 | -4.5 | 70109 | 0.909 | 0.742 |
| 3500 | -7.8 | 65764 | 0.863 | 0.705 |
| 4000 | -11.0 | 61640 | 0.819 | 0.669 |
| 5000 | -17.5 | 54020 | 0.736 | 0.601 |

Real air is warmer than ISA by day in summer and colder than the plains night in winter; density = p / (R T) should use the weather's temperature, not ISA, once the weather provides it. Engine power and aerodynamic drag scale with density: a naturally aspirated diesel loses about the density fraction, a turbo diesel loses less until its compressor limit [MEM; no number read]. The existing model should use one density value from the snapshot [DESIGN].

### 5.7 Freezing level and ice
Black ice needs a wet road and a surface below 0 deg C: the night minimum freezing level (section 3.4) is 2433 m in January at Mukteshwar's mean minimum; in a cold spell lower. A road in shade at 2000 m in January can freeze overnight after rain [CALC / MEM]. The surface class of the grip table (ice 0.05 to 0.15 [OWN]) is reached through wetness plus surface temperature [DESIGN].

## 6. What a Steam trailer shot needs

| Need | Why | Evidence and proposal |
|---|---|---|
| State is a function of (seed, clock, director) | A re-render or a second take must show the same clouds, rain and fog | [DESIGN]: no hidden accumulated randomness; noise by hashing (seed, coordinates, time) |
| Fixed time of day | Golden hour is 25 minutes (section 4.1); a shot is planned against the sun's azimuth and elevation | Sequencer track on the clock, or the DaySequence plugin [SRC] with `SetTimeOfDay`; all our sky properties are `interp`, i.e. keyable in Sequencer (`FogDensity`, `LayerBottomAltitude`, the Sky Atmosphere scales: `interp` in the headers) [SRC] |
| Frozen clouds | A camera move must not be hidden by drifting clouds | cloud wind speed 0 or cloud phase as a Sequencer-driven parameter [DESIGN]; UDS offers cloud phase and time-synced movement [WEB] |
| Sequencer tracks | Weather presets, fog density, wetness, rain intensity as keyframes | MPC and component properties keyed in Sequencer [SRC for `interp`; MPC track [MEM]] |
| Movie Render Queue warm-up | Temporal effects (TSR history, Niagara GPU particles, virtual texturing, cloud reprojection) have no history at the first frame of a shot | Epic's 4.26/4.27 API text: Render Warm Up Count is a number of frames at the start of each shot that are rendered and discarded to build history for temporal effects; Engine Warm Up Count is cheaper and meant for particle warm-up; Sequencer docs say Render Warm Up Frames is off by default and must be on for GPU particles and virtual texturing [WEB, old doc versions]; a blog suggests 32 and for heavy Nanite or virtual textures 64 [WEB, low trust]; no official page on Lumen or cloud warm-up was found [gap] |
| Lumen and cloud settling | Quality of reflections and sky light in a short shot | Our rule: render with hardware ray tracing on (the project note says to set it True for trailer captures [OWN]); real-time sky light capture is time-sliced over about 9 frames [DOC]; clouds use temporal reprojection [DOC]; so at least 16 to 32 warm-up frames [DESIGN, not sourced] |
| Cloud quality | The game mode blurs in motion | Cinematic quality for clouds (`bUsePerSampleAtmosphericLightTransmittance`, higher sample scales, ray-marched shadows, volumetric render target mode) [DOC]; it "can significantly reduce performance" [DOC] |
| Time-lapse advances by frame | A render at 0.2 frames per second would take hours of wall time per second of film if the weather clock ran on wall time; MRQ steps with a fixed frame time | The clock must be set from the shot frame time (`frame / fps * timescale`) and never from `FPlatformTime`; this follows from fixed-step rendering [MEM for MRQ internals], and from our design that the core is stepped by an explicit dt [DESIGN] |
| 10 Hz core | A 10 Hz weather step makes cloud and fog changes stair-step at 24 to 60 fps | Interpolate between the previous and next snapshot with the frame's time fraction [DESIGN] |
| Motion blur and temporal samples | The renderer asks the world for sub-frame times | Stateless pure functions of time give the right sub-frame state for free [DESIGN] |
| Replay | Record the director track (a list of keyed weather changes) and the seed with the save or replay file | [DESIGN] |

## 7. Comparison: UDS / UDW and Easy Weather versus what we build

Plan codes: B = build now (needed for the trailer slice of about 12 Dec 2026 or for the driving model), L = build later (after the slice), S = skip. "Tag" is the source of the paid-tool column.

| Feature | What the paid tools do | Our plan | Better for our game because | Tag |
|---|---|---|---|---|
| Time of day, one variable | UDS: one value, string input, transitions | B | One game clock in seconds; the same clock drives sky, lights, shops, traffic behaviour | [WEB] |
| Day and night lengths separately | UDS: Day Length, Night Length | S (one time scale) | Real sun geometry means seasonal nights; one scale keeps dusk times right | [WEB] |
| Real sun from lat, lon, date | UDS simulation mode | B | Same NOAA series as the engine plugin; latitude from the player's map position (28.6 to 31.3 N) | [WEB], [SRC] |
| Moon phases and real moon position | UDS simulation | B | Phase decides how dark a night drive is; a bright moon matters for night driving on unlit hill roads | [WEB] |
| Real stars and Milky Way | UDS star map; Easy Weather stars and Milky Way | B (texture dome) | Cheap; sidereal time rotates it correctly; cloud cover hides it | [WEB] |
| Aurora | UDS volumetric aurora; Easy Weather optional | S | Not visible at 29 N | [WEB] |
| Space layer, planets | UDS | S | Not needed | [WEB] |
| Sky Atmosphere sky | UDS (colour mode) | B | Built-in; matches fog through `SetHeightFogContribution` | [WEB], [SRC] |
| Simplified colour sky (LUT) | UDS | S | Only if the Low preset needs it | [WEB] |
| Volumetric clouds | UDS profile tool, painter, second layer | B (engine default cloud material, our parameters) | Cloud base altitude by real altitude bands: low stratus at hill-road height, cumulus build-up in the afternoon in pre-monsoon months | [WEB], [DOC] |
| Static / 2D / voxel cloud modes | UDS | S, L for a 2D cloud fallback if the Low preset cannot afford volumetric clouds | One set of behaviours for every tier (rule 3 of `REALISM.md`) | [WEB] |
| Cloud wisps, light-ray cards | UDS | L | Cosmetic | [WEB] |
| Cloud painter | UDS | S | Weather is physical, not hand painted | [WEB] |
| Sky light modes | UDS capture, cubemap, tinted cubemap | B (real-time capture, cubemap blend as the Low fallback) | Capture cost is in the sky light (section 2.3) | [WEB], [SRC] |
| Exposure control | UDS auto or manual | B | Min/max EV curve by sun elevation; tunnels; headlights | [WEB], [SRC] |
| Light pollution and night glow | UDS | L | Haldwani and towns glow on cloud base | [WEB] |
| Sunrise / sunset / hourly events | UDS dispatchers | B (event queue) | Street lights, dhaba lamps, driver fatigue, schedules hook in without polling | [WEB] |
| Sky modifiers, configurations | UDS data assets | B (data assets for presets and climate) | R3 artist-editable rule in `CLAUDE.md` | [WEB], [OWN] |
| Save and restore state | UDS | B | State is seed + clock + director; tiny and deterministic | [WEB] |
| Multiplayer replication | UDS | S | Single player | [WEB] |
| Interior and occlusion volumes | UDS, Easy Weather capture mask | B for tunnels and bridges from our road data, L for the cab | We know exactly where tunnels and bridges are (HtsWorldGen); no hand-placed volumes | [WEB], [OWN] |
| Weather presets and transitions | UDS 15 s example; Easy Weather 7 presets | B (presets as data for director and cinematic; real transitions driven by the climate) | Real fronts take hours; speed-up only through the game clock | [WEB] |
| Random weather by season probabilities | UDS probability maps | B (Markov chain per month and altitude band from section 3, seeded) | Real monthly rain days and rain per day (section 3.2) instead of hand-set odds | [WEB] |
| Manual state and overrides | UDS | B | Needed by cinematics and tests | [WEB] |
| Override volumes (regions) | UDS splines | B as a field by altitude and region, not hand volumes | Terai in fog while Nainital is in sun above the inversion; the same hour, different weather by altitude | [WEB] |
| Radial storms | UDS | L (moving storm cells) | Afternoon thunderstorms are local in the hills; a cell that crosses the road matters for rain and lightning | [WEB] |
| Weather above clouds | UDS | B (inside the cloud layer at real altitude: fog) | The real cloud base at 1500 to 2500 m puts Nainital in cloud | [WEB] |
| Rain, snow, dust Niagara | UDS, Easy Weather | B (rain, snow); L (dust) | Intensity in mm per h and drop streak speed from section 5.5; hail only later | [WEB] |
| Splashes and ripples | UDS, Easy Weather | B splashes on the road; L ripples on water | Water plugin ripples are separate | [WEB] |
| Particle collision modes | UDS none / simple / distance field; Easy Weather scene capture | B depth-based collision plus our tunnel and bridge kill volumes | No distance-field dependence; tunnels known from data | [WEB], [SRC] |
| Wind direction, variation, gusts | UDS Perlin gusts, debris, physics force, camera shake | B (reuse `HtsVeh::WindField`) | One wind drives clouds, rain slant, foliage and the truck's crosswind force; deterministic seed already exists | [WEB], [OWN] |
| Wind debris | UDS | S | Cosmetic | [WEB] |
| Seasons 0 to 4 | UDS | B (month from the date) | Real Kumaon months, not four buckets | [WEB] |
| Temperature and climate presets | UDS ranges | B (monthly table by altitude band, lapse by month) | Precipitation type, ice and engine/brake behaviour follow the temperature at the truck's altitude | [WEB] |
| Snow line | not documented in UDS pages read | B | Snow cover by real altitude and month (section 3.4): the Terai never, Nainital rarely, the passes in winter; Easy Weather has snow accumulation but no altitude rule in the listing | [WEB] absence |
| Valley fog banks | UDS global fog | B (local fog volumes / second fog layer by real altitude and time of day, winter mornings) | The signature visual of the Terai and the hill valleys, with traffic and grip consequences | [WEB], [SRC] |
| Lightning, obscured lightning, thunder delay | UDS, Easy Weather | B (flash, cloud flash, thunder delay = distance / speed of sound, about 343 m/s [MEM]) | A distance-timed thunder crack is a single line of code in the core | [WEB] |
| Lightning strikes on actors | UDS interface | S | Not a gameplay need | [WEB] |
| Wetness, snow, dust material state | UDS "simulate changing material state over time" | B (wetness and snow from the core into the MPC) | The same wetness value feeds the road shader and the tyre grip (`WetMu`), so the picture and the physics agree | [WEB], [OWN] |
| Props material function | UDS Surface Weather Effects | L (a master-material function for props) | Roads and landscape first | [WEB] |
| Landscape dynamic effects, puddles, trails | UDS DLWE V3; Easy Weather ground shine | B puddle mask on the road (data from potholes and low points); L snow trails (see `ASSET_GAPS.md` #11) | Puddle depth also feeds aquaplaning and fording | [WEB] |
| Windscreen: rain drips, droplets, frost | UDS glass drips, screen droplets, screen frost; Easy Weather droplets and frost | B in the cab: droplets on the windscreen, wipers, defrost | Wipers and the heater are cab systems no paid tool models; the producer asked for working wipers (`REALISM.md` G8) | [WEB], [OWN] |
| Foliage wind movement | UDS | S (engine foliage wind, Pivot Painter) | Already part of the vegetation packs [OWN] | [WEB] |
| Weather masks | UDS brush / box | B as tunnel and bridge masks | Data from the road graph | [WEB] |
| Sound: weather and occlusion | UDS | L | Audio session; hooks exist in the event queue | [WEB] |
| Dust (amount, colour) | UDS | L | Dry pre-monsoon hill roads raise dust; tied to truck wheels | [WEB] |
| Hail | Easy Weather named | L | Pre-monsoon hail is real but rare in the trailer slice | [WEB] |
| Footprints and tracks in snow | Easy Weather | L | See #11 in `ASSET_GAPS.md` | [WEB] |
| Dev panel, clock widgets | UDS on-screen controls | B as an editor-only debug panel | Internal tools never ship (rule in `CLAUDE.md`) | [WEB], [OWN] |
| Run Setup edits landscape material (Easy Weather) | rewrites a material | S | A risk the paid product carries and ours does not | [WEB] |

Things our game gets that the paid tools do not give in the pages read [DESIGN, not claims about the tools]: grip from wetness and snow in the same call as the picture; per-vehicle samples (temperature, density, wet, snow, visibility, wind) at the truck's position; traffic AI speed from visibility (5.5); fog and snow by real altitude; deterministic seed for replays; rainfall accumulation over the previous 24 and 72 hours as an input to the landslide events of `Docs/Research/TOUGH_ROADS.md` (the tie is my suggestion; I did not re-read that file).

## 8. Architecture recommendation (a proposal for the lead to decide and log)

### 8.1 Layers

| Layer | What it is | Why |
|---|---|---|
| 1. Core `HtsEnv` (plain C++, no Unreal types) | A `State` struct stepped at 10 Hz by an explicit dt; pure functions: sun position, moon position and phase, climate lookup by month and altitude band, weather Markov state, wetness and puddle integrators, snow cover, fog extinction by altitude, wind (reuse `HtsVeh::WindField`), air density, visibility, lightning events. Sampling function `Sample(position, real altitude, time)` returns a `LocalEnv` by value. | Same pattern as `HtsVehSim` and `HtsTrafficCore`: unit-testable with no editor, deterministic, safe on the physics thread when given an immutable snapshot. |
| 2. `UHtsEnvSubsystem` (world subsystem) | Owns the core, steps it, and publishes an immutable snapshot (`FHtsEnvSnapshot`, double buffered) plus an event queue. Reads the clock from the game or the cinematic driver, never from wall time. | The single place gameplay code asks. |
| 3. `AHtsSkyActor` (visual) | Owns `SkyAtmosphere`, sun and moon `DirectionalLight` (atmosphere index 0 and 1), `SkyLight` (real-time capture), `VolumetricCloud`, `ExponentialHeightFog`, local fog volumes, an unbound post-process volume (exposure), Niagara precipitation systems attached to the camera. Writes the snapshot to those components and to the MPC; nothing else reads the components. | Visuals follow data, not the other way round. |
| 4. `HTS_Env` Material Parameter Collection | Global scalars and vectors read by the road, landscape, vegetation and prop materials: wetness, puddle amount, snow cover, snow line altitude in real metres, rain intensity, wind vector, night factor, time (derived from the frame time). | One write, every material updates (section 2.8). |
| 5. Per-vehicle sample | Each truck and each traffic vehicle asks `Sample` for temperature, wet state, surface snow or ice, visibility, wind, air density, by value, a few times per second (traffic) or per physics tick (player, from the snapshot). | No UObject calls on the physics thread; consistent with `HtsVehWind`. |
| 6. Event queue | Thunder (flash time and distance), sunrise, sunset, rain start and stop, fog onset, snow onset, ice warning, storm cell arrival. Consumers: audio, UI, traffic, landslide model. | UDS uses dispatchers; a queue is deterministic and testable. |

### 8.2 Order of build (evidence supports it; each step is testable alone)
1. Core: sun (port the NOAA series), moon (Schlyter), climate lookup, state stepping. Tests: sun against NOAA values and our table in 4.1; moon against known new and full moons; fog density conversion; determinism (same seed, same clock, same state); the replay rule (no wall clock).
2. Sky actor and MPC: sky, sun and moon lights, height fog, exposure curve, clouds with a few parameters; time controls; the Sequencer path.
3. Rain: Niagara camera box, wetness and puddle shading in the road material, wet grip through `WetMu`, windscreen droplets and wipers.
4. Fog banks and visibility: local fog volumes by real altitude and time, traffic speed rule, headlight check.
5. Snow line and snow cover: temperature at altitude, snow shading, snow grip, tyre tracks later.
6. Lightning, storm cells, wind coupling, sound.
Steps 1 to 4 are what the trailer slice (about 12 Dec 2026, December: dry, cold, long nights, Terai fog, dusk) needs; the monsoon and the snow line are the long-term game.

### 8.3 Cost and risk register (evidence in brackets)

| Risk | Evidence | Mitigation |
|---|---|---|
| Volumetric cloud cost on a laptop GPU | No ms number anywhere; default mode is a quarter-resolution trace with reprojection [SRC][DOC]; cinematic mode "can significantly reduce performance" [DOC] | Measure early (the proof-sprint rule: 60 fps at 1080p High); keep `r.VolumetricRenderTarget.Mode` 0; low sample scales; use one octave of multi-scattering [DOC]; a 2D fallback cloud for the Low tier is an option (UDS does that) |
| Sky light real-time capture cost | Cost equals its most expensive frame [DOC]; raise face-per-frame only for cinematics [SRC] | Cubemap blend fallback (`SetCubemapBlend`) on Low; the capture must match the cloud cost budget |
| Lumen reflections on a wet road | Software Lumen reflections are weak on near-mirror surfaces [MEM]; hardware ray tracing is off during development [OWN] | Judge in both modes; keep roughness of wet asphalt around a moderate value (not mirror) on the software tier; headlight reflections need testing |
| Height-fog shape limit | Falloff clamp 0 to 2; density halves every 5 m at best [SRC][CALC] | Local fog volumes and a second fog layer with a height offset; measure their cost |
| Volumetric fog grid | 16 px cells, 64 slices, default view distance 60 m [SRC]; headlight beams in fog depend on MegaLights volume support [SRC cvars exist; behaviour not verified] | Editor test with the headlight actors in fog before committing to a headlight design |
| MegaLights needs hardware ray tracing | Header comment [SRC]; the project turned HWRT off while developing [OWN] | The night headlight look is judged only with HWRT on; give the Low tier a classic spot-light fallback (rule 3 of `REALISM.md`) |
| Experimental plugins | DaySequence and the Experimental list carry Epic's caution [SRC][OWN] | Do not depend on them for shipping gameplay |
| API names I could not confirm | `UWorld::GetParameterCollectionInstance`, MPC limits, whether Sequencer has a MPC track (all [MEM]); whether `ALocalFogVolume` renders in volumetric fog on our settings (names confirmed [SRC], behaviour not) | A half-day editor spike |
| Map compression | Plan 1:19, height 1:10 [OWN] | Section 8.6 |
| Float precision of `GetSunPosition` | Inputs are floats [SRC] | None needed for a sun; our port uses doubles |

### 8.4 Where evidence is thin
- No source gave a cost in milliseconds for any of these features on a laptop like ours.
- The wetting and drying constants are my proposal (5.3).
- Valley fog frequency and hours have no hour-by-hour source; the plan uses the month and the winter pattern of the Terai only.

### 8.5 Decisions this file proposes (for the lead)

| # | Proposal | Reason | Reversible |
|---|---|---|---|
| D-A | Build our own system; buy nothing for sky and weather. Use UDS only as a reference list (section 1) | The studio cannot buy it; the gaps (altitude, vehicle coupling, deterministic seed) are the game's own | yes |
| D-B | Sun: port the NOAA series into the plain-C++ core with doubles; do not call `GetSunPosition` from the core. Keep the engine call only for editor preview. Moon: Schlyter low precision | The core must run in tests and on the physics thread; the engine function returns 180 + elevation and has a disabled self test | yes |
| D-C | One latitude per region from GeoReferencing; 29.4 N for the Kumaon corridor | Differences across the corridor are under 2 minutes | yes |
| D-D | Climate as data tables by month and altitude band (section 3), month-dependent lapse (section 3.3), seeded Markov weather | Real numbers, tunable by artists | yes |
| D-E | Fog: global height fog for the haze, local fog volumes (and a second layer) for banks, density from visibility (FogDensity = 56.4 / V) | Section 2.5 | yes |
| D-F | Physics couples to the core through the per-vehicle sample and the existing `WetMu`; wipers and droplets belong to the cab | Section 5, `REALISM.md` B1, G8 | yes |
| D-G | Cinematic safety: no wall-clock reads anywhere in the core; the clock is injected | Section 6 | yes |
| D-H | Order: steps 1 to 4 of 8.2 for the trailer; snow and storms after | The December slice | yes |

### 8.6 The 1:19 and 1:10 compression: effects on the sky and weather [CALC / DESIGN from OWN scale]
- **Altitude logic uses real altitude = game z * 10.** Snow line, lapse, density, valley fog tops and the cloud base are stored in real metres; the visuals use game units. A 200 m real valley fog bank is a 20 m game layer; a truck is 4 m tall, so such a bank still covers it, but a 1000 m real deep layer is only 100 m of game height. Fog thickness may need an art-directed factor; this must be checked on the map.
- **Cloud layer.** `LayerBottomAltitude` is in kilometres above the planet ground. Hill-road mist and low cloud at real 1500 to 2500 m sit at game z of 150 to 250 m, i.e. 0.15 to 0.25 km: a low layer must be placed by game altitude, not real altitude. High cloud (real 4 to 6 km) can stay at its real height; the peaks are 10 times lower in game than in reality, so a cloud layer that touches real summits does not touch the game ones.
- **Aerial perspective.** Atmospheric haze is a function of game distance, which is 19 times shorter than the real distance along the plan. The Sky Atmosphere `AerialPerspectiveViewDistanceScale` has no upper clamp [SRC] and can be raised; far hills at real 50 km are at about 2.6 game km and look too clear otherwise. Near-field fog and visibility (hundreds of metres) stay real, because the truck and the roads are real-size.
- **Shadows and sunrise.** Valleys and mountains cast shadows 10 times shorter in height; real hill valleys lose the sun earlier and gain it later. This is a known picture error of the compressed map.
- **Horizon.** Real sun and moon geometry is correct; only the relief against it is compressed.

## 9. Open questions and not verified

1. Official IMD normals (Uttarakhand monsoon onset and withdrawal dates, fog days, thunderstorm days, cloud cover by month, snow days) could not be read: the IMD host rejected the fetch tool. Wikipedia tables copy IMD but are secondary; Haldwani is modelled data; Almora's table is unreliable.
2. Month-by-month snow line elevation for Kumaon was not found; the freezing level in 3.4 is a calculation. A Pindari basin paper (Environmental Sciences Europe, 2024) may hold monthly snow lines.
3. Valley fog frequency and duration per hour of the day: no source. Winter dawn-morning pattern is from memory.
4. Wetting and drying time constants of asphalt: only the existence of the WETTIME model and a NIST model; no number read.
5. Cost in ms for volumetric clouds, real-time sky light capture, volumetric fog and local fog volumes on our laptop: unmeasured.
6. MegaLights headlights inside volumetric fog in 5.8: header comments confirm the volume CVars, behaviour untested.
7. Sky light real-time capture, SunPosition and Movie Render Queue Epic pages returned no content to the fetch tool; the MRQ warm-up facts are from old (4.26/4.27) API text and a blog.
8. Quarter-moon brightness, star-dome behaviour of Sky Atmosphere, MPC limits (1024 / 1024), `GetParameterCollectionInstance`, a Sequencer MPC track: memory only.
9. The behaviour of Lyra, City Sample, Valley of the Ancient, SnowRunner and The Bus weather: not read.
10. Truck-specific wet friction values and published stopping-distance ratios for loaded trucks: not found; the numbers in 5.1 are car or general values plus our own memory-based table.
11. The volumetric fog extinction unit (`VolumetricFog.usf`) versus the height-fog density: not verified; the visibility conversion in 2.5 is exact only for height fog.
12. The map's north offset, the GeoReferencing origin and whether our game +X east, +Y south convention holds for the sun's direction: to check in the editor.
13. Wikipedia elevations disagree (Nainital 1938 vs 2084 m, Almora 1604 vs 1642 m, Kathgodam 554 m with two foot conversions); use the project's own heights.
14. The Wikipedia Nainital text puts the monsoon start in mid-May; the table says June: the text is treated as wrong.

## 10. Source list (read on 2026-10-26)

Epic documentation [DOC]
- Sky Atmosphere component: https://dev.epicgames.com/documentation/en-us/unreal-engine/sky-atmosphere-component-in-unreal-engine
- Volumetric Cloud component: https://dev.epicgames.com/documentation/en-us/unreal-engine/volumetric-cloud-component-in-unreal-engine
- Exponential Height Fog: https://dev.epicgames.com/documentation/en-us/unreal-engine/exponential-height-fog-in-unreal-engine
- Not readable (empty page text): https://dev.epicgames.com/documentation/en-us/unreal-engine/sun-position-calculator-in-unreal-engine ; .../real-time-skylight-capture-in-unreal-engine ; .../high-quality-media-export-with-the-movie-render-queue-in-unreal-engine ; the API page for `GetSunPosition`.

Engine source and plugin files on disk [SRC] (`D:\UE\UE_5.8\Engine`)
- `Plugins/Runtime/SunPosition/Source/SunPosition/Public/SunPosition.h`, `Private/SunPosition.cpp`, `SunPosition.uplugin`
- `Plugins/Experimental/DaySequence/` (`DaySequence.uplugin`, `DaySequenceActor.h`, `Actors/SunMoonDaySequenceActor.h`, `DaySequenceTime.h`)
- `Plugins/Runtime/GeoReferencing/Source/GeoReferencing/Public/GeoReferencingSystem.h`
- `Plugins/FX/Niagara/Content/Modules/Collision/`, `Content/Enums/Collision/SceneDepthCollisionQueryMethod.uasset`
- `Source/Runtime/Engine/Classes/Components/` (`SkyAtmosphereComponent.h`, `VolumetricCloudComponent.h`, `ExponentialHeightFogComponent.h`, `SkyLightComponent.h`, `DirectionalLightComponent.h`, `LocalFogVolumeComponent.h`, `LightComponent.h`); `Classes/Engine/Scene.h` (post-process); `Classes/Kismet/KismetMaterialLibrary.h`; `Public/Rendering/ExponentialHeightFogData.h`
- `Source/Runtime/Renderer/Private/` (`SceneCore.cpp`, `FogRendering.cpp`, `VolumetricFog.cpp`, `ReflectionEnvironmentRealTimeCapture.cpp`, `VolumetricCloudRendering` and `VolumetricRenderTarget` CVars, `LocalFogVolumeRendering.cpp`, `MegaLights/*.cpp`); `Shaders/Private/HeightFogCommon.ush`, `VolumetricFog.usf`

Web [WEB]
- Ultra Dynamic Sky / Weather 9.5 documentation: https://www.ultradynamicsky.com/Documentation/V9/9-5 (versions 6.20, 7.9, 8.1 also exist; I used 9.5)
- Ultra Dynamic Sky Fab listing (search quotation only; fetch gave 403): https://www.fab.com/listings/84fda27a-c79f-49c9-8458-82401fb37cfb
- Easy Weather & Sky System Fab listing (search quotation only): https://www.fab.com/listings/36db89c8-e56b-4e02-8bc6-53fdb3f1ee4f
- Wikipedia climate tables: https://en.wikipedia.org/wiki/Nainital , https://en.wikipedia.org/wiki/Almora , https://en.wikipedia.org/wiki/Haldwani , https://en.wikipedia.org/wiki/Pantnagar , https://en.wikipedia.org/wiki/Mukteshwar , https://en.wikipedia.org/wiki/Kathgodam (no climate data)
- Wikipedia: https://en.wikipedia.org/wiki/Aquaplaning , https://en.wikipedia.org/wiki/Visibility , https://en.wikipedia.org/wiki/Rain , https://en.wikipedia.org/wiki/Lunar_phase , https://en.wikipedia.org/wiki/Valley_breeze , https://en.wikipedia.org/wiki/Monsoon_of_India (no Uttarakhand dates)
- NOAA solar calculation details: https://gml.noaa.gov/grad/solcalc/calcdetails.html
- Schlyter, "How to compute planetary positions": https://stjarnhimlen.se/comp/ppcomp.html
- NASA phases of the Moon (synodic month, search summary): https://eclipse.gsfc.nasa.gov/phase/phasecat.html
- IMD revised normal dates (search summary; the PDF itself was rejected by the fetch tool): https://mausam.imd.gov.in/backend/assets/press_release_pdf/IMD_Press_release_new_onset_and_withdrawal_dates%28Final%29.pdf ; news report on the 2020 revision: https://www.deccanherald.com/india/imd-changes-monsoon-onset-withdrawal-dates-for-regions-states-825826.html
- IMD Dehradun monsoon report (rejected by the fetch tool): https://mausam.imd.gov.in/dehradun/mcdata/MONSOON_REPORT.pdf
- Fog in the Terai (search summary): https://findanexpert.unimelb.edu.au/scholarlywork/1329525-trends-in-winter-fog-events-in-the-terai-region-of-nepal ; IMD bulletin 20231229: https://internal.imd.gov.in/press_release/20231229_pr_2721.pdf
- Snow line, Pindari basin (abstract): https://doaj.org/article/2d1abf4379144ff28d70671c6c5746a1 ; NASA Himalayan snow lines: https://earthobservatory.nasa.gov/images/153945/himalayan-snow-lines-on-the-rise
- Lapse rate studies (summaries): https://www.frontiersin.org/journals/environmental-science/articles/10.3389/fenvs.2018.00042/pdf , https://repository.ias.ac.in/141166
- Kumaon rainfall studies (summary): https://www.frontiersin.org/articles/10.3389/fclim.2025.1492260/full
- Friction and stopping distance (summaries): https://www.drivingtests.co.nz/roadcode-questions/car/core/if-its-wet-or-frosty-and-youre-driving-a/ , https://hyperphysics.gsu.edu/hbase/crstp.html , https://nepjol.info/index.php/jiee/article/view/60641 , https://trid.trb.org/View/64675 (Golden 1976, heavy vehicle grip)
- Wet pavement time (abstracts): https://trid.trb.org/View/280063 , https://www.nist.gov/node/1809881
- Movie Render Queue warm-up (old API text and blog): https://docs.unrealengine.com/4.27/en-US/API/Plugins/MovieRenderPipelineCore/UMoviePipelineAntiAliasingSettin-/RenderWarmUpCoun-/index.html , https://bugnet.io/blog/fix-unreal-movie-render-queue-black-output
- ETS2 weather (Steam discussions, search results): https://steamcommunity.com/app/227300/discussions/0/541907867771334014

Project files [OWN]
- `Docs/ASSET_GAPS.md` (#2, weather row), `Docs/REALISM.md` (G7, G8, B1), `Docs/Research/HILL_TRAFFIC_BEHAVIOUR.md` (style), `Docs/DRIVING.md` (friction and wind tables), `Docs/KUMAON_MAP.md`, `Docs/MAP_ACCURACY.md`, `Docs/WORLD_MAP.md`, `CLAUDE.md`, `Config/DefaultEngine.ini`, `Source/HimalayanTruckSim/Vehicle/Core/HtsVehWind.h`, `HtsVehSurface.h`, `HtsTruckPawn.h`
- Scratch calculation script: `D:\HimalayanTruckSim_UE\claude_temp\scripts\sunmoon_calc.ps1`
