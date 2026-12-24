# Rain and storm audio from recordings (2026-10-30)

The producer's Pixabay rain set (`D:\HimalayanTruckSim_UE\audio\rain\` and `audio\`, 30 Oct) now plays the rain, the storm and the wet road of the player's truck. Decision D-AUD9.
Inventory, measurements, licence, what each file became and what is still missing: `D:\HimalayanTruckSim_UE\claude_temp\audio_rain\INVENTORY.md` (copied below in short).

## How it plays
- **Files:** `Data/AudioWeather/*.wav` (25 clips, 48 kHz 16-bit, 66 MB), made from the MP3s by `claude_temp/audio_rain/scripts/prep_all.sh` (ffmpeg cut and level, `rainprep.cpp` seamless loops), sources kept in `D:\HimalayanTruckSim_UE\assets\audio_rain\prepared\` with `levels.txt`. Staged into the .pak (`DirectoriesToAlwaysStageAsUFS` in `Config/DefaultGame.ini`): the Pixabay licence forbids giving the clips away on their own, so they are not a loose folder in the package; they must not be extracted from the game or shared (CREDITS).
- **Core:** `Source/HimalayanTruckSim/Vehicle/Core/HtsAudRain.{h,cpp}`: `RainPhys` (the sourced numbers), the WAV reader and bank, `RainLogic` (game thread: loop levels, wipers, splashes, pass-bys, thunder timing), `RainVoice` (audio thread: loops, one-shots, the cab's low-pass, a -1 dBFS safety limiter). Tests `Tests/VehicleCore/Test_AudRain.cpp` (25).
- **Glue:** `Vehicle/HtsRainVoiceComponent.*` (a 2D synth component on the world bus, the player's truck only) and `Vehicle/HtsVehicleAudio.cpp` (`UpdateRain`, `ProbeRainPlace`). When the files are there the vehicle synthesiser's own rain is muted (its rain input is 0) and the lightning events of the world state go to the recorded thunder; without them everything sounds as before.
- **Inputs:** rain mm/h, wetness, puddles and temperature from the world state at the truck; the cab view blend of the vehicle logic; the truck's speed and cargo (a loaded truck has a tarpaulin); trees and village buildings within 40 m (counted from the instanced meshes, once a second; the forest has no collision); the nearest Water-plugin river spline; the traffic the engine voices already gather (pass-bys).
- **Console:** `hts.audio.wipers` 0 off, 1 auto (default), 2 intermittent, 3 low, 4 high; `hts.audio.rainlog 1` (non-shipping) logs a `RAIN` line every 2 s and a `RAINSHOT` line per one-shot. `"audio_stats": true` in the drive arguments turns the rain log on too.

## Sourced numbers
| what | value | source |
|---|---|---|
| rain classes | light < 2.5 mm/h, moderate 2.5-10, heavy 10-50, violent > 50 | WMO-No. 8, Guide to Instruments and Methods of Observation (CIMO Guide), intensity of precipitation for present-weather reports; AMS Glossary of Meteorology "rain" gives 2.5 / 7.6 mm/h (cross-check) |
| loudness against intensity | sound power follows the drops' kinetic energy flux R e(R), e = 0.29 (1 - 0.72 e^(-0.05 i)) MJ/(ha mm) | Brown & Foster 1987 (Trans. ASAE 30(2)), the RUSLE equation (Renard et al. 1997, USDA Agriculture Handbook 703). 1 -> 50 mm/h = +21.7 dB |
| speed of sound | 331.3 sqrt(1 + T/273.15) m/s, T from the world state | ISO 9613-1, any acoustics text |
| air absorption | 0.1 / 0.3 / 1.1 / 2.8 / 5.0 / 9.0 / 22.9 / 76.6 dB/km at 63 Hz .. 8 kHz (20 C, 70 % RH) | ISO 9613-2:1996 table 2 |
| crack or rumble | crack while the 4 kHz band has lost < 30 dB: < 1.3 km | from the ISO 9613-2 4 kHz figure |
| thunder level | spherical spreading -20 log10(D / Dref) | point source in free field |
| thunder dullness | low-pass corner where the extra air absorbs 6 dB | ISO 9613-2 table, inverted |
| wiper rates | FMVSS 104 S4.1.1: >= 2 speeds, one >= 45 cycles/min, the lower >= 20 and >= 15 below the highest; we use 40 (the recording's own 39.7) and 60, intermittent 10 | 49 CFR 571.104 |
| drop speed | 6.49 m/s (2 mm drop) | Gunn & Kinzer 1949, J. Meteorol. 6 |
| windscreen vs roof | impacts per area x energy per impact: v (v^2 + vt^2) / vt^3 when moving, sin 20 deg standing | kinematics with the drop speed above |
| cab insulation bound | mass law TL = 20 log10(m f) - 47: 35 dB for 5 mm glass at 1 kHz | field-incidence mass law (Beranek & Ver, Noise and Vibration Control Engineering) |
| tyre spray against speed | +35 log10(v) | tyre/road noise rises 30-40 log10(v): Sandberg & Ejsmont 2002, Tyre/Road Noise Reference Book |

## Design values (risks: tune by listening)
| value | number | risk |
|---|---|---|
| exterior bed in a 50 mm/h downpour | -24 LUFS | the absolute level of rain against the engine (Unity mix: idle -26, climb -14 LUFS): may be too loud or too soft |
| cab roof drumming (in the cab) | -21 LUFS at 50 mm/h | the take is a tin roof, not a truck cab |
| windscreen at the roof's share | -31 LUFS (4 dB under the roof: air over the cab deflects drops) | at 15 m/s the screen is +16 dB: cab can get loud (cab -19 LUFS at 25 mm/h, 54 km/h, in the storm render) |
| cab insulation | 18 dB, low-pass 1.2 kHz | an old cab leaks; the mass law bound is 35 dB |
| cab roof heard from outside | -16 dB | |
| tunnel / roof cover | -20 dB on the exterior bed, no roof / screen / tarp / leaves | nobody sets "covered" yet (the world state has no tunnel query) |
| tarp, leaves | -27 LUFS at 50 mm/h | tarp only when loaded (cargo > 5 %) |
| puddles, gutter | -30 LUFS at 50 mm/h; gutter runoff rises in 5 s, drains in 30 s | gutter needs village buildings within 40 m (4 = full) |
| river | -38 LUFS within 10 m (12 dB under the idling truck; was -28, the producer heard it "very loud" on 24 Dec), +3 dB on soaked ground; -3 dB per doubling of distance (line source), fades from 50 m, silent at 80 m; heard from its point nearest to the camera, at most 0.6 to its side | one recording for every river, big or small; no published in-air level of a calm river found; the closest-point method: [BeamNG audio ribbon](https://documentation.beamng.com/world_editor/tools/audio_ribbon_editor/overview/), [Audiokinetic spline emitter](https://audiokinetic.com/en/blog/volumetric_audio_emitter_for_custom_shapes_in_ue4) |
| leaves | every tree instance within 150 m adds (20 m / d)^2 / 12 (incoherent sources, spherical spreading): a dozen trees at 20 m = full, 100 trees 80-150 m back = 0.28 | the 20 m / 12-tree reference and the 150 m cut are design values; cut slopes that hide the trees are ignored |
| tyre spray | -26 LUFS at 15 m/s on a flooded road | added to the synthesiser's wet hiss (not instead) |
| splashes | 0.04 per metre of puddled road, -28 LUFS at 10 m/s, +20 log10(v/10) | one take only |
| wet pass-by | -24 LUFS at 4 m and 25 m/s closing, needs wetness > 0.2, closing > 8 m/s, miss < 12 m; the clip's loudest 50 ms lands on the closest approach | cars only; pan fixed to the passing side |
| thunder | crack -22 LUFS at 1 km, rumble -26 LUFS at 3 km; under a roof x 0.3 | recordings' real distance unknown |
| wiper | -24 LUFS in the cab | one recorded rate pitched for high speed (x 1.51) |
| intensity cross-fade | equal power between 0.7 / 5 / 25 mm/h in log rain | |
| cloudburst cap | +6 dB over 50 mm/h | |

## Thunder: recorded replaces synthesised
The recorded cracks and rumbles replace the synthesiser's thunder when the files are there (two thunders per flash would double it); the synthesised one stays the fallback. The logic delays each flash by D / c(T) (6 pending at most, the farthest gives way), picks a crack under 1.3 km else a rumble, levels it by spreading and dulls it by ISO absorption, pans by the flash's direction against the camera.

## Tests and proof
- `Test_AudRain.cpp`, 25 tests: the numbers against their sources, the WAV reader (mono, stereo, 44.1 kHz, truncated, 6-channel, 8-bit, junk, empty), the bank (missing files named; a missing exterior loop = synthesiser fallback), the logic (no rain no sound, the intensity and energy law, the cab, tunnel, the place voices, wipers at FMVSS rates, splashes, a pass-by timed to its closest moment, thunder at the speed of sound and the storm of flashes), the voice (silence, gain, 44.1 kHz, loop wrap without a click, the one-shot ring), break cases (400 -> 0 mm/h, pause, NaN and junk input, view switch mid-loop) and an offline storm with the real files (`rain_storm.wav`).
- Storm render LUFS (real files): clear silent, drizzle 0.8 mm/h -42.6, steady 5 mm/h -33.7, cab at 25 mm/h and 54 km/h -19.1, downpour 25 mm/h outside -24.8, cloudburst 400 mm/h -14.7, after the rain silent; peak 0.89 (the limiter caught a near crack).

## In-game run (30 Oct 17:41, main -game at 4b3e614b2, storm_afternoon, drive argument rain_schedule; logs `claude_temp/audio_rain/logs/rain_lines_A.txt`, `_B.txt`)
- Bank read in 156 ms, 65 MB, all 25 clips. Voice 0.4-9 ms of CPU per second of audio; game-thread cost inside the 0.04-0.23 ms of the whole truck audio.
- Logged gains (chase view, 3-11 m/s): 0.8 mm/h ext_light 0.081, cab_roof 0.014; 5 mm/h ext_steady 0.272, cab_roof 0.043, windscreen 0.016 (4 m/s) .. 0.052 (11 m/s); 25 mm/h ext_downpour 0.579 (= -27.7 LUFS, the -24 + energy flux design), cab_roof 0.130; 400 mm/h ext_downpour 1.778 (cap +6 dB), voice peak 0.43. 400 -> 0 at once: 1.778 -> 0.092 (2 s) -> 0.002 (4 s) -> silent, wipers parked after their cycle.
- One-shots in 150 s: 75 wiper cycles (intermittent, low, high by class), 27 splashes, 3 wet pass-bys (traffic), no thunder (the run's weather made no lightning event).
- A river spline beside the road: stream 0.7-1.0. Trees and village houses: 0 (no collision near this road), tarpaulin 0 (cargo not seen by the audio in a route run).
- The synthesiser's rain stayed 0.00 while the recordings played; with `Data/AudioWeather` hidden the bank refused (every file named), and the synthesiser's rain played (0.93): the fallback works.
- Not proven in the game: the cab view and the pause (the key script's view and Esc keys reached the controller but the view stayed 2 and nothing paused in this route-driven run); both are covered by the core tests only.

## In-game run C (30 Oct 17:57, main at 28648397c, player mode: no route; drive arguments `wx` freeze 0 / speed 1 / regime Storm, cargo 12 t; logs `claude_temp/audio_rain/logs/rain_lines_C.txt`, `game_run_c.log`)
- Thunder (14.9 C, c = 340.2 m/s), flash -> sound: 3606 m, due 10.60 s, rumble after 10.60 s (-4.6 dB, low-pass 2146 Hz, pan -0.35 for -26 deg); 1096 m, due 3.22 s, crack after 3.23 s (low-pass 7118 Hz, -13.6 dB = +4.4 design - 18 cab); 7997 m, due 23.51 s, rumble after 23.67 s (-29.5 dB, 267 Hz). The 0.16 s lag: the logic caps a frame at 0.25 s and the run had 400 ms hitches.
- Cab view: interior 1.0 within 2 s of key 1: the outside rain -17.3 dB under a 1.2 kHz low-pass, the roof 0.19 -> 1.20 (+16 dB), the windscreen 0.05 -> 0.33; a 1 s flip to the cab and back blends without a step.
- Pause: Esc paused 6 s; the rain logic froze (8 s of real time, 2 s of world time between two RAIN lines) and resumed in sequence.
- Tarpaulin: 12 t of cargo -> 0.74 outside at 47 mm/h, 0.09 in the cab. Gutter 0.11 beside village houses. Place cache 0.2-0.6 ms every 20 s.
- Why the earlier runs missed these: the weather presets freeze the weather clock (lightning only comes from clock steps); a route run never reads the driver's keys (harness limit, not a player issue); the "cargo" drive argument is in tonnes.
- Open: trees. The forest's instances have no collision (by design), so they are now counted from the instanced meshes, but at a spot where the baked forest has ~26 trees within 40 m the cache found only the 105 village sets. The diagnostic line RAINPLACE (39571231f) is not in a built binary yet; follow-up.

## In-game runs D / E: trees (30 Oct 18:24-19:17)
- The place cache finds 75-106 forest tree sets and 30-58 village house sets in 0.3-0.8 ms every 20 s; the forest's engine bounds hold their instances (0 sets off, run E 18:49).
- Along the 150 s route at 8 mm/h the forest stands 89-199 m from the cut road: no tree within 40 m, so the first rule (a dozen trees within 40 m) never heard it. With the spreading rule (a353cdbe3, main 5b14fdde8): 7 trees within 150 m, nearest 89-105 m -> foliage 0.02, leaves_heavy 0.002-0.004 under the steady bed 0.335; houses within 40 m 0-9 -> gutter. The leaves voice works end to end; on this road it is faint because the trees are far (cut slopes between road and forest are not modelled).
