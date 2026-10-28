# Vehicle audio reference: how truck engine sound is made, what players want, how Indian hill trucks sound (2026-10-26)

Why this file exists: the producer cannot buy the Fab pack "Magic Sound Effects - Truck Engines" (nor any other paid audio pack), so the studio builds its own engine and vehicle sound, better than ETS2, from what we own plus synthesis, in time for the Steam trailer. Before writing the audio core (`Source/HimalayanTruckSim/Vehicle/Core/HtsAud*`), the web was read on three questions: how engine sound is built in games and simulators (appendix A), what players of truck and bus sims say about it (appendix B), and how Indian hill-road trucks really sound (appendix C). Every number used in the code points back to a line here.

**Method.** Web reading only (no downloads, no accounts), every page read on 2026-10-26, about 165 distinct sources. Three research passes, kept as raw notes with every URL: `vehicle_audio_raw/A_synthesis.md`, `vehicle_audio_raw/B_players.md`, `vehicle_audio_raw/C_india.md`. This front part is the synthesis; "A3.1" means appendix A section 3.1.

**Evidence tags** (as in `Docs/DRIVING.md`): **(web)** read on the page; **(web, search extract)** only in the search engine's extract (weaker); **(derived)** arithmetic from a confirmed formula; **(memory)** not confirmed on a page; **(measured)** measured by our own tests on our own files.

Related: `Docs/DRIVING.md` (what was built, "Vehicle audio v3"), `Docs/DECISIONS.md` D-AUD1 (the choice), `Docs/ASSET_GAPS.md` rows 1 and 4 (the paid packs this replaces), `Docs/Research/PLAYER_WANTS_TRUCK_SIMS.md` (wider player research).

## 1. How engine sound is built (the four ways)

| Way | How it works | Who ships it | Strengths | Weaknesses | Source |
|---|---|---|---|---|---|
| RPM-sliced loops, cross-faded | 4-5 loops (idle + steps of about 1000 rpm) or 100+ files per car (on-load / off-load / interior / exterior), each pitched with the rpm, neighbours cross-faded | ETS2 (FMOD, four events: engine, exhaust, turbo, failed start), Project CARS, most games | easy to author, real timbre | muddy when pitched down, "chipmunk" when pitched up; a cross-fade of two decorrelated loops dips or "swims"; loops that reset on throttle; 3-4 days per engine | A1.1-1.9 (web); B S4 (web) |
| Granular from a recorded sweep | one grain per engine cycle cut from an up and a down sweep, replayed at the rpm (skip / repeat cycles) | Forza Horizon 5 (all cars), REV / Crankcase in Wwise, Sega Rally (time-stretch), Epic MotoSynth (experimental) | the recording's own timbre, fast response, no pitch-bent loops | needs a clean sweep of THE engine (we have none: appendix C 5), "robotic" at steady rpm, MotoSynth undocumented and silent outside City Sample | A2.3-2.9 (web) |
| Physically informed synthesis | each cylinder's exhaust pressure pulse at its crank angle, through pipe resonances; combustion noise gated by load; noise for airflow | Farnell "Designing Sound" practical 22, Baldan 2015 (driving simulator), the Pulse-Train-Resonator paper (2026), Engine Simulator (AngeTheGreat), Truck Driver's "custom audio synthesizer" | every engine follows its own cylinders and firing; exact rpm tracking; no cross-fade; cheap; testable | can sound synthetic ("weed-whacker") when tone-generated without noise and resonances | A3.1-3.7 (web); B S37 (web) |
| Hybrid | a synthesised or granular core plus recorded layers | Truck Driver (synth layered over samples), Forza (modular recordings over granular) | the core follows the physics, the recordings bring texture | two systems to balance | A2.6, B S37 (web) |

A York PhD (2021) found fully procedural traffic engines about as plausible as recording-based granular ones in ABX / MUSHRA tests (A2.9, web).

## 2. The physics of a diesel truck's sound (numbers used in the code)

| Quantity | Value | Tag (appendix) | Where in our code |
|---|---|---|---|
| Firing frequency, four-stroke | f = rpm / 60 x N / 2 (inline 6: 30 Hz at 600 rpm, 115 Hz at 2300) | (web) A3.1 | `VehicleSynth` crank phase: one impulse per cylinder per 720 degrees |
| Engine cycle and half orders | rpm / 120 (5 Hz at 600 rpm): cylinder-to-cylinder differences put energy on the half orders, the lumpy idle "chug" | (derived) A3.1 | `CylTrim` (each cylinder +-7 %), event jitter 3 % + roughness |
| Timing / amplitude jitter | Farnell: noise low-passed at 20 Hz driving 5-20 ms delays; rpm ramp 250 ms | (web) A3.2 | per-firing jitter, `Rough` on catch / cranking / run-down |
| Exhaust resonances | fixed pipe and silencer modes: the harmonics move with the rpm, the formants do not (PTR paper: Karplus-Strong manifold + common pipe) | (web) A3.4 | three state-variable band-passes per profile (82 / 168 / 315 Hz heavy, 105 / 220 / 410 Hz medium: judgement values) |
| Combustion noise bands | to 300 Hz follows peak pressure, 300 Hz-2 kHz the rate of pressure rise, above 2 kHz its second derivative; diesel pressure rise 3x petrol; block response dominates 0.5-4 kHz | (web, search extract) A3.8 | the knock: a 3.5 ms noise burst per firing through a band-pass at 2.2-2.6 kHz, louder at idle and cold |
| Load | on-load louder, stronger low harmonics, brighter edge; off-load thin; combustion gate max(torque, 0.02)^0.7 | (web) A3.4, A4.1 | `Fuel` drives pulse amplitude and pulse brightness (180 Hz + 900 x fuel corner); overrun = compression pulses only |
| Turbo | blade-pass 7-17 kHz at load (derived); the audible whistle is the spool region 2-6 kHz; games scale it down; ETS2 had to add a turbo slider | (derived / web) A4.2, B S3, S12, S13 | sine at 0.3 + 0.7 x boost of 3.0 kHz (heavy) / 3.7 kHz (medium), boost^1.5, own volume (`TurboVolume`) |
| Blow-off | diesels have no throttle plate, so no petrol blow-off valve; the lift-off sound is wastegate / VGT flutter | (web, search extract) A4.3 | `bBlowOff` false on both profiles; a whoosh event exists for a profile that wants it |
| Compression ("Jake") brake | exhaust valve opened near top dead centre: a "machine gun" bark per cylinder, 10-13 dB louder than an exhaust brake; rate k x rpm / 120 | (web) A4.4, C1c; rate (derived) | `bCompressionBrake`: 2.5 ms bright bursts at 2.2 kHz per compression |
| Exhaust (flap) brake | butterfly in the exhaust: back-pressure, quieter, a hollow choke; fitted on Tata LPT 1615 / 1618; Jake brakes not found on Indian mid-size trucks | (web) C1c | both profiles: compression pulses x (1 + 4.5 x brake) plus a 6 ms burst through 650 Hz |
| Gear whine | gear mesh frequency = teeth x shaft rps (30 teeth at 1800 rpm = 900 Hz) plus 2x; heavy trucks 400-1500 Hz | (web) A4.5 | `GearTeeth` x rpm / 60; the direct gear loads no pair (near silent); reverse's straight-cut idler whines most |
| Cab boom | below 200 Hz; 20-80 Hz (tractor cab), 30-35 Hz roof mode, about 110 Hz (Deere); exhaust noise in a truck cab greatest at or below 350 Hz; no heavy-truck cab measurement found | (web, mixed) A5.1 | cab resonator at 66 Hz (heavy) / 82 Hz (medium), Q 3: it drones when a firing harmonic crosses it |
| Cab insulation | typical interior = low-pass 12 dB/oct at 1.5-3 kHz, +3-6 dB at 40-90 Hz; turbo and gear whine relatively louder inside | (memory) A5.2 | two 2-pole low-passes at 1.8 kHz (24 dB/oct), cab boom, turbo x 0.5 and whine x 1 after the cab filter |
| Doppler | f / (1 - v / c), c = 343 m/s; 25 m/s pass = +-1.3 semitones; UE 5.7 / 5.8 delay-line Doppler in MetaSounds is broken (UE-393204) | (web) A5.3, A5.4 | `DopplerFactor` in C++ as a pitch (the traffic voice's rpm x factor), clamped 0.5-2 |
| Distance | inverse distance (-6 dB per doubling), air absorption takes the highs (UE "Air Absorption") | (web) A5.5 | `DistanceGain` (full level inside 10 m), `AirLowpassHz` (20 kHz near to 4 kHz at 300 m) |
| Smoothing | tau = settle / 3; rpm 30-80 ms, load 40-120 ms up / 120-300 ms down, gain 5-20 ms, phase-integrated oscillators | (web / memory) A6 | logic: rpm 30 ms + 9000 rpm/s slew, fuel 80 / 200 ms; synth: every gain ramped over a 32-sample block, every oscillator phase-integrated |
| Engines at once | no primary source; a racing patent: up to 16 voices per car, a combined "general car noise" as level of detail | (web, search extract) A5.7 | 6 shared light voices for the traffic, chosen by loudness with 3 dB hysteresis |

## 3. What players say (and what we must beat)

From about 55 sources (36 read on the page; Reddit was blocked): appendix B section 6 ranks 28 features by how often they are named. The ones with the strongest PLAYER voice, and what our build does about each:

| Players say | Evidence | Our answer |
|---|---|---|
| "all trucks sound the same", stock engines sound nothing like the real ones | B S7, S8, S16, S24, S28 (web) | the engine is synthesised from its profile (cylinders, firing, exhaust, cab, turbo, personality seed); two profiles now, every traffic kind its own |
| engine tone not tied to rpm and load; loops reset on throttle; pitch in steps | B S24, S30, S49 (web) | phase-continuous synthesis from the physics rpm and fuel; nothing loops, nothing restarts |
| weak, generic engine brake ("more like a fart"), one `brake` parameter in ETS2 | B S4, S15, S16, S27 (web) | the exhaust-brake bark is part of the pulse model (louder with rpm), a compression brake option per profile |
| unbearable turbo whistle; ETS2 added a slider | B S3, S12, S13 (web) | turbo as its own layer with its own volume, quieter at low boost, filtered in the cab |
| engine "in the passenger seat", chase view too loud, interior louder than outside | B S9, S11, E2 (web / extract) | one listener model per camera view: inside = cab filter + drone, outside = distance and air |
| no surface tyre sounds, no wind, no rattle (mods add them) | B E2, S22, S25, S29 | asphalt hum, wet hiss, gravel crunch, dirt and mud, skid, wind by speed, cargo rattle and body creak driven by the suspension |
| shift sounds random, not the real shift | B E8, S18 | a click on the real gear change (manual louder than automated), the note dips / blips with the rpm, grinding on a missed shift |
| thin air system (ETS2: brake puff and compressor cut-off only) | B S5 | puff after an application, parking valve on / off, compressor unload, all from the air model |
| state bugs: a loop playing after load, engine noise of parked vehicles, audio drop-outs | B S30, S33, S40 | tests for start, stall, key spam, garbage input; nothing plays with the engine off |
| a reverse beeper that is too loud | B S10, S17 | beeper at half level; the jingle as an option |

## 4. The real sound of Indian hill-road trucks

- **Engines** (appendix C 1, web): 6x4 tippers are inline sixes of 5.6-6.7 L (Tata Signa 2823.K: 5635 cc, 220 hp at 2300; Ashok Leyland H-series 5660 cc, 246 hp at 2400, 9-speed synchromesh), 7.2 L and 8.9 L at the top; the 12 L class is the OM457 (idle 560, max 2300 rpm). Medium trucks are inline fours of about 3.8 L (Eicher E494: 120 kW at 2600). Torque plateaus at 1000-1900 rpm: the trucks live between 1200 and 2000 rpm. Common rail on BS IV / VI, mechanical pumps on older BS III trucks (more knock). **Our profiles**: heavy six idle 600 / governor 2300, 9 gears; medium four idle 700 / governor 2900, 6 gears.
- **Engine braking**: the exhaust (flap) brake is fitted on Tata LPT trucks and is used on ghat descents; a compression brake on Indian mid-size trucks was not found (C1c). Our default: the flap brake.
- **Horns**: CMVR rule 119 forbids multi-tone horns and the Supreme Court banned multi-tone and pressure horns in 2013, but the musical pressure horn is still common and seized by police (C3a, web). Uttarakhand's transport department tells drivers to sound the horn on hill bends; Nainital's Mall Road has been a no-honk zone since 1 Aug 2026 (C3b, search extract). No horn frequency was found (memory: 300-500 Hz fundamentals). We keep our three recorded horns.
- **Reversing alert**: AIS-145 covers reverse alerts for M and N vehicles; in practice film-song alarms (copyrighted tunes) and older Tata trucks' continuous reverse horn (C3c). The "Happy Birthday" jingle was NOT confirmed. Our jingle is an original eight-note tune (no film song); the heavy profile plays it, the medium one the recorded beeper.
- **Environment**: Nainital monsoon about 1000-1500 mm, July peak, mostly steady stratiform rain; a wet road adds about 4 dB(A) of pass-by noise; tyre noise is minor at hill speeds of 20-40 km/h, the engine dominates (C2, C4, search extract). Kainchi Dham gridlock = long idling queues with horns.
- **Recordings that exist** (licence read on the page): two CC0 Indian street scenes by kyles (Freesound 451524, 451502), CC-BY 4.0 Kolkata traffic (466271), CC-BY 3.0 Haridwar street (248231). No clean Indian truck engine recording exists anywhere free (C5). Not downloaded (office rule); candidates for the ambience pass.

## 5. Audit of what we own (2026-10-26)

| Item | What it is | Licence (read) | Verdict |
|---|---|---|---|
| `UHtsVehicleAudio` v2 (DRIVING.md 1b) | four recorded loops cross-faded by a normalised rpm with arbitrary pitch curves (0.8 + 0.65 x r ...), one load layer, 2D voices, a cockpit low-pass at 2.4 kHz; measured 0.009 ms a frame | ours | kept as the sample-voice layer; its loop pitch now follows the measured recording rpm; the engine itself is synthesised |
| Unity engine loops `EngineIdle/Mid/Run/Load_Loop` (assets/audio/unity_set) | cut from CC0 Freesound truck idle loops (qubodup 187564, kyles 637514) and the CoolWorks PV3S set | CC0 (LICENSE.txt read) / Asset Store EULA (PV3S, engine use unverified) | **measured** (Test_AudData): idle 11.2 Hz revolution comb = 672 rpm, "mid" a 5.5 Hz crank-cycle comb = about 660 rpm (a second idle take), run 24.45 Hz = 1467 rpm, load 10.7 Hz = 642 rpm (a lugging take). The range between idle and run is 2.2x: one recorded set cannot cover 600-2300 rpm without being pitched beyond about +-60 % (A1.7: "chipmunk"). Usable as texture near their own rpm only |
| Producer's drop (`D:\HimalayanTruckSim_UE\audio`, 10 MP3) | horns x2, diesel idle 34 s, stall, brake squeal, truck passing, reverse beeper, starting, grind (ElevenLabs), clunk + hiss (ElevenLabs) | cleared by the producer 2026-10-23 (source pages not recorded, CREDITS.md) | kept for one-shots (start, stall, grind, horns, squeal) |
| `GranularToolkit` (quarantine, 12 files, 4.3 MB: `MSS_GranularVehicle` and four other MetaSound sources, five patches, a showcase map) | MetaSound granular sources | **not recorded anywhere**: the quarantine MANIFEST has no licence column, `UNREAL_EVALUATION.md` says only "shows $0, check" | not used: an unknown licence cannot ship (Docs/SECURITY_POLICY.md, the producer's rule), restoring it needs the editor closed, and granular needs a clean sweep of our engine, which we do not have. Restore only after its Fab licence page is read |
| `MotoSynth` + `AudioMotorSim` (engine plugins, installed, not enabled) | Epic's experimental granular engine and a motor simulation | Epic's engine licence | not used: experimental, "not supported", documented with copy-paste errors, users report silence outside City Sample (A2.7, A2.8); our own core gives the rpm. Kept as reference |
| MetaSounds | Epic's DSP graph (oscillators, SVF, noise, InterpTo, builder API in beta) | engine | not used for the truck: a graph authored blind cannot be unit-tested, measured by FFT or run under the address sanitizer; the same DSP in plain C++ (`HtsAudSynth`) can. A MetaSound wrapper remains possible later for designers |
| Audio Synesthesia | offline loudness / constant-Q / onset analysis of assets | engine | not needed: our own FFT test (`Test_AudData`, `Test_AudSynth`) does the analysis |

## 6. Decision (D-AUD1, full text in DECISIONS.md)

**Hybrid, synthesis first**: a physically-informed diesel synthesiser in plain C++ (tested, measured) is the engine from crank to governor, rendered on the audio thread by a USynthComponent; the recordings we own play on top as texture where they sound right (the loops near their own rpm) and as one-shots (start, stall, click, grind, puff, valve, squeal, horns, beeper). Granular from our recordings was rejected (no clean sweep of our engine; the loops are four takes of different machines); a MetaSound-only engine was rejected for testability; the quarantined GranularToolkit is not used until its licence is read.

## 7. What is still not real (honest list, 2026-10-26)

- Nobody has listened to it yet: every timbre number (formants, knock band, cab boom, mix levels) is a judgement value until the producer's listening test; the WAVs to listen to are in `claude_temp/out/aud` (DRIVING.md "Vehicle audio v3").
- No recording of a real Indian truck exists to compare against; the reference is the description in section 4 and the producer's ear.
- The exhaust formants are fixed band-passes, not a waveguide pipe (the PTR paper's Karplus-Strong manifold would add the pipe's comb of reflections).
- Turbo: one sine; no surge flutter, no spool-down hiss tail. Wind: filtered noise without the mirror whistle. Rain on the roof: synthetic drops (the 36 lumino rain WAVs are imported but their licence is unverified).
- Interior: one cab filter; no window or door state, no seat / structure-borne vibration layer.
- Traffic engines are light synthesised voices panned by the engine; bus and truck traffic have no exhaust-brake or horn logic of their own (the traffic plugin plays horns).
- Tyre surfaces come from a physical-material probe under the truck; the road meshes carry no physical materials yet, so the game hears asphalt until the road team assigns them (or the physics core reports its surface per wheel: `SetWheelSurface`).

## 8. The Yak's engine: an old naturally aspirated V8 (2026-10-27)

The studio head's decision after the physics sourcing audit (2026-10-27): the Yak, the story's old company truck, is the real KrAZ-250 class. Its engine sound is now a data profile (`Data/Audio/engine_sounds.json`, `diesel_v8_na_a`), next to the modern turbo sixes. Evidence tags: **[source]** read on the page that day, **[judgement]** our value, to tune by ear.

| Fact | Value | Tag and source |
|---|---|---|
| Engine | YaMZ-238 family, 90 deg V8, 14,866 cc, bore 130 x stroke 140 mm | [source] https://mymotorlist.com/engines/yamz/e-238/ (read 2026-10-27) |
| Firing order | 1-5-4-2-6-3-7-8 | [source] https://www.tractordata.com/farm-tractors/008/5/2/8521-kirovets-k-700-engine.html and https://mymotorlist.com/engines/yamz/e-238/ (both 2026-10-27); TractorData warns its data can hold errors |
| KrAZ-250 engine and power | YaMZ-238M2, V8, 240 hp at 2100 rpm | [source] https://fb.ru/article/339139/avtokran-na-baze-kraz- (2026-10-27) |
| Naturally aspirated | yes (240 hp M2) | [source, weak] sale listings of the YaMZ-238M2 (olx.kz, 2026-10-27) say no turbo; the turbo variants (238N, 238B) are other ratings. The studio head's decision says NA |
| Torque | 90 kgf m (about 880 N m) at 1500 rpm (KrAZ-255 family, same 240 hp engine); the brief gives the peak at 1250-1450 rpm | [source] https://dic.academic.ru/dic.nsf/ruwiki/649245 (2026-10-27). The torque curve belongs to the physics session; the sound only needs the rpm |
| Gearbox | YaMZ-236N, 5 speeds: 5.26 / 2.90 / 1.52 / 1.00 / 0.66, reverse 5.48 (4th is direct, 5th an overdrive) | [source] same page (KrAZ-255B infobox) |
| Transfer box | two ranges, 2.28 low / 1.23 high; axles 8.21 | [source] same page |
| Brakes | drums with air actuation; an auxiliary engine brake that the page calls "compression type" | [source] same page. On YaMZ trucks this is the exhaust flap (the engine compresses against the closed flap), so the profile keeps `engine_brake: flap` [judgement] |
| Why a cross-plane V8 burbles | the engine fires every 90 deg, but each bank fires 180-90-180-270; each bank's manifold merges its four ports, so the pipe hears the uneven pattern | [source] https://en.wikipedia.org/wiki/Crossplane (2026-10-27) |
| Bank numbering | 1-4 one bank, 5-8 the other | [judgement] not found on a page; it is the numbering that gives every bank exactly the 180-90-180-270 pattern with the firing order above (`Test_AudProfiles` AudProfiles_V8_Banks_Fire_180_90_180_270 checks it) |
| Bank gain 0.5, bank delay 0.6 ms | the far bank's longer downpipe: weaker and later | [judgement] tuned so that the banks add 5-8 dB of sub-firing orders over a V8 with even banks, the V8 is 2-10 dB lumpier than the six and the firing orders still lead (`AudProfiles_The_Banks_Make_The_V8_Burble`). A longer delay (1.2 ms) notches the firing orders where the two pipes meet out of phase (about 417 Hz) and the burble swamps the note above 1500 rpm |
| Formants 64 / 132 / 250 Hz, knock 2000 Hz at 0.75, cab boom 58 Hz, spread 0.18 | a big slow V8 through a large silencer, a mechanical in-line pump (more knock), a bonneted steel cab, a worn old engine | [judgement] |
| Gear teeth 29, transfer teeth 23 | the whine pitch | [judgement]; the transfer box sings only in low range, at teeth x rpm / gear ratio / 60 |

How it is built (code: `Vehicle/Core/HtsAudProfiles.*`, `HtsAudSynth.cpp`):
- The synthesiser fires the cylinders in the profile's firing order (`FiringCylinder`). Each cylinder's pulse goes into the pipe of its bank: bank 1's pulses come `bank_delay_ms` later and `bank_gain` weaker. The injection knock is the block's, so it has no bank.
- `turbo: false` means no boost, no whistle and no blow-off. The vehicle's spec can also switch the turbo off, never on.
- The firing frequency follows from the cylinder count. At 1000 rpm the V8 fires at 66.7 Hz, against 50 Hz for the six. The V8's firing order leads its other orders by 6-14 dB; the six's leads by 17-21 dB (measured, `AudProfiles_The_Switch_Changes_The_Firing_Frequency`).

Still not real for the Yak: nobody has heard it. No recording of a YaMZ-238 truck was used: they exist only on video sites, and ripping one is against the rules. The recorded loops mixed on top are the Unity set (other machines, section 5), so the producer should judge `highlight_yak_v8_synth_only.wav` as well as the hybrid. The Markhor (Magirus 290 class: an air-cooled V10 in the real truck) still uses the six's profile until its own research is done.

## 9. Every vehicle of the catalogue (2026-10-27)

The producer's order for the morning: "good sounds, all vehicles". All 36 catalogue vehicles now map to 16 profiles (the commuter bike and the scooter added later the same night). The player trucks' idle, governor, gears and turbo are not in these profiles: they come from each vehicle's catalogue spec, the physics session's numbers, through `ApplySpec` (the same rule in the game and the tests) in `Data/Audio/engine_sounds.json`. The full research notes are in `vehicle_audio_raw/D_all_vehicles.md`, with each fact tagged by source, read 2026-10-27. Tags:
- **[source]**: the agent read the page.
- **[source, search]**: the page was blocked; the figure comes from the search engine's summary of it.
- **[judgement]**: no source was found.

The main gap: Indian makers publish power, torque and rated rpm, but almost never idle rpm, redline or firing order. Those live in paid workshop manuals. So most idle values below are judgement.

| Profile | Vehicles | Facts used | Tags |
|---|---|---|---|
| `diesel_v8_na_a` | the five Yak bodies | section 8 | section 8 |
| `diesel_v10_aircooled_a` | Markhor | Deutz F10L413 air-cooled 90 deg V10, naturally aspirated, an axial cooling fan (thermostatic, oil-hydraulic drive); "circular-saw-like" air-cooled noise; the later 413F range is rated 2500 rpm (kfz-tech.de, museum-digital Deutz brochure, Commercial Motor archive 1975/78) | rated rpm [source, search]; firing order 1-6-5-10-2-7-3-8-4-9, fan blades 10 and ratio 1.6 [judgement]. A 90 deg V10 on a five-throw crank fires unevenly (90/54 deg); our synthesiser fires evenly: **not real yet** |
| `diesel_i6_turbo_brake_a` | Monal (CT680) | Cat CT13, 12.4 L inline six (Navistar MaxxForce 13 base), 475 hp at 1700 rpm, Jacobs three-stage compression brake on the MaxxForce 13 (truckinginfo.com, trucknews.com) | governed 2100 and idle 650 [judgement] |
| `diesel_i6_na_a` | hill bus, box and open lorries, box lorry | Tata 697 = licensed Mercedes OM352, 5.755 L naturally aspirated six, firing order 1-5-3-6-2-4, rated 2400 rpm, 5 speeds (GBS-40); LPT 1613 listed with an exhaust brake (Wikipedia Tata LPT 613, Mercedes-Benz OM352) | idle 600 and governor 2600 [judgement] |
| `diesel_i6_turbo_bus_a` | city bus | Tata Starbus 697 TCIC turbo six; Ashok Leyland JanBus with an AMT (truckdeal, motorindiaonline) | rpm numbers [judgement] |
| `diesel_i6_turbo_a` | cab-over goods lorry, army lorry, default | army lorry = Ashok Leyland Stallion: W06DT 5.76 L turbo six, 2400 rpm rated, 6 speeds + 2-range transfer box (truck-encyclopedia.com, ashokleyland.com) | the same profile as the modern heavy six [judgement] |
| `diesel_i4_turbo_a` | medium 6x6 lorry | Tata 1109 / Eicher 1110: 3.78 L turbo four, rated 2400-2600 (trucksbuses) | governor 2900 kept from v3 [judgement] |
| `diesel_twin_na_a` | tempo, mini cargo van | Tata Ace: 702 cc two-cylinder indirect-injection diesel, rated 3200 rpm, 4 speeds (trucksbuses) | governor 3500, idle 850 [judgement] |
| `diesel_i4_roller_a` | road roller | tandem rollers: four-cylinder diesel, rated 2200, held at constant speed while working (commercialvehicle.in, ritchiespecs) | idle 850, top 12 km/h [judgement] |
| `petrol_i3_a` | the three Alto-based hatchbacks | Suzuki F8D 796 cc three-cylinder, rated 6000, family redline 6500-7000 (Wikipedia Suzuki F engine); idle 950-1000 (owner forum) | firing order 1-3-2 [judgement] |
| `petrol_i4_a` | people carrier A, minibus van (Eeco) | K12 / K15 1.2-1.5 L petrol fours, rated 6000 (Wikipedia Suzuki K engine, carwale, 91wheels) | redline 6200 [judgement] |
| `diesel_i4_turbo_car_a` | the SUVs, people carrier B | Mahindra 2.2 mHawk turbo four, rated 3750; Toyota 2GD-FTV 2.4 L VNT turbo, rated 3400 (cartoq, Wikipedia Toyota GD engine) | governor 4500 [judgement] |
| `diesel_i4_turbo_van_a` | minibus, panel and passenger vans, field ambulance | Force Traveller FM 2.6 (Mercedes-derived) 2596 cc turbo four, rated 2950, 5 speeds (Wikipedia Force Traveller) | governor 3400 [judgement] |
| `petrol_single_sport_a` | sport motorbike (as an Indian 150-200 cc single) | Bajaj Pulsar 150 / NS200 singles, rated 8500 / 9750, 5-6 speeds (bajajauto.com) | idle 1400 [judgement]; the model is a big sport bike, played as the common Indian single [judgement] |
| `petrol_single_rickshaw_a` | auto-rickshaw | Bajaj RE 236.2 cc four-stroke air-cooled single, petrol / CNG / LPG, rated 4500-5000, 4 speeds (bajajauto.com) | idle 1300 [judgement] |
| `petrol_single_commuter_a` | commuter motorbike (added 2026-10-27) | Hero Splendor+ class 97 cc four-stroke single, rated about 8000 rpm, 4 speeds (heromotocorp.com, D_all_vehicles.md 4a) | idle 1400, gearing and level [judgement] |
| `petrol_single_cvt_a` | scooter (added 2026-10-27) | Honda Activa class 109.5 cc four-stroke single, about 7.8 PS at 8000 rpm, 8.9-9.05 N m at 5500 rpm, CVT (bikewale.com, bajajfinserv.in, en.wikipedia.org/wiki/Honda_Activa, read 2026-10-27). The CVT holds the engine near its power while the scooter gathers speed (no gear steps), and its belt and variator whine | idle 1500, the whine order 8 and the hold band 55-85 % of the governor [judgement] |

Common facts (D_all_vehicles.md sections 14-16):
- **Turn signal:** 60-120 flashes a minute (90 +- 30) under UN R48 and AIS-008 (Wikipedia "Automotive lighting", NZTA vehicle inspection manual). The clause text itself could not be read. We play 90 a minute.
- **Tyre/road noise:** it dominates the engine above about 30 km/h for cars and about 50 km/h for heavy vehicles. It grows 9.3-10.8 dB per doubling of speed (Haider, PIARC 2007, citing Sandberg & Ejsmont). We play amplitude ~ v^1.66, which is 10 dB per doubling.
- **Air brakes:**
  - The governor cuts the compressor out at about 125 psi (8.6 bar); the dryer purges at that moment.
  - The brake release exhausts through the quick-release and relay valves: the stop puff.
  - Sources: Bendix service bulletin hosted by NHTSA; Rhode Island DMV CDL manual.

**What is synthesised and what is sampled (honest):**
- **Synthesised**, by our own code, for every vehicle: the engine, turbo, gear and transfer-box whine, fan howl, compression and flap engine brakes, tyres on every surface, wind, rain, the body (rattle, creaks, thumps), the air hiss (puff, valve, dryer purge), thunder, the reversing tune, the indicator relay. All traffic engines and their tyres, puffs and purges.
- **Sampled** (our recordings): on the player's truck only, as texture and one-shots:
  - the four Unity engine loops (other machines), the starter loop;
  - the producer's start, stall and grind;
  - the gear click (qubodup), the brake puff, the parking valve, the brake squeal;
  - three horns, the beeper.
  - Traffic horns are the traffic plugin's recorded Horn_* sounds.
- **Not real yet:**
  - The V10's uneven firing (see the table).
  - No real recording of any of these vehicles was compared: nobody may rip one, and none was recorded. The producer's ear is the reference.
  - Traffic voices have no intake, knock or body in their light mode.
  - The horn type per vehicle is the traffic plugin's per-class choice: car, bike, small, bus, truck.

## 10. Brand-free audio data (2026-10-27)

The producer's order: nothing real remains in what ships. `Data/Audio/engine_sounds.json` ships with the game, so its profile ids and `_source` notes name no maker, model or engine code; they describe the engine kind ("an air-cooled V10 diesel of a 1980s heavy truck") and point here. The real classes and every citation stay in this document (Docs/ does not ship): section 8 for the Yak, the table of section 9 for the rest. The shared test `Brands_Nothing_Real_In_The_Shipped_Data` (Tests/VehicleCore/Test_Brands.cpp, the one word list `Tests/VehicleCore/data/brand_words.txt`) scans `Data/Audio` with the other shipped data and fails on a hit; `AudAll_Profile_Ids_Are_Fictional_Engine_Kinds` keeps the id style. Known limit: a split spelling ("Ya-MZ") is two plain words and passes.

The vehicle ids of the map were the catalogue's brand-named ids until the physics session's rename (commit 31a7b3798): now `heavy_yak`, `heavy_yak_dump`, `heavy_yak_tanker`, `heavy_yak_cement`, `heavy_yak_mixer`, `heavy_markhor`, `artic_monal`.

| Old id | New id | Real class it was tuned on (sources: section 8 / 9) |
|---|---|---|
| `yamz_v8_na` | `diesel_v8_na_a` | KrAZ-250, YaMZ-238M2 V8 |
| `deutz_v10_aircooled` | `diesel_v10_aircooled_a` | Magirus-Deutz 290 D 26, Deutz F10L413 V10 |
| `inline6_13l_jake` | `diesel_i6_turbo_brake_a` | Caterpillar CT680, CT13 with a Jacobs brake |
| `inline6_turbo_heavy` | `diesel_i6_turbo_a` | a modern Indian 6-cylinder lorry (section 4) |
| `inline6_na_old` | `diesel_i6_na_a` | Tata 697 / Leyland ALU 400 |
| `inline6_turbo_bus` | `diesel_i6_turbo_bus_a` | Tata Starbus / Ashok Leyland city bus |
| `inline4_turbo_medium` | `diesel_i4_turbo_a` | Tata 1109 / Eicher 1110 class |
| `twin_diesel_mini` | `diesel_twin_na_a` | Tata Ace / Maruti Super Carry |
| `roller_diesel` | `diesel_i4_roller_a` | tandem road rollers |
| `petrol3_small` | `petrol_i3_a` | Maruti Alto (Suzuki F8D) |
| `petrol4_car` | `petrol_i4_a` | Kia Carens petrol, Maruti Eeco (Suzuki K12 / K15) |
| `diesel4_turbo_car` | `diesel_i4_turbo_car_a` | Kia Seltos / Sportage / Carnival diesel, Mahindra mHawk |
| `diesel4_van` | `diesel_i4_turbo_van_a` | Force Traveller FM 2.6 |
| `single_bike` | `petrol_single_sport_a` | Bajaj Pulsar / TVS Apache |
| `single_rickshaw` | `petrol_single_rickshaw_a` | Bajaj RE |
| `single_commuter` | `petrol_single_commuter_a` | Hero Splendor+ (heromotocorp.com) |
| `scooter_cvt` | `petrol_single_cvt_a` | Honda Activa (bikewale.com, bajajfinserv.in, en.wikipedia.org/wiki/Honda_Activa) |

## 11. Menu audio: music, valley ambience, UI sounds (2026-10-27)

The producer played the game: "no audio: in the main menu there should be audio". Everything below is synthesised by our own code (`Vehicle/Core/HtsAudMenu.*`, tests `Tests/VehicleCore/Test_AudMenu.cpp`); no recording, no download, no sample pack.

**Music (a 72 s score that repeats; every voice runs on through the repeat, so there is no seam to click):**
- Raga Pahadi, the raga of the hill songs (Jammu, Himachal, Kumaon): aroha S R G P D S', avaroha S' D P G R S, Bilawal thaat, Ga weighted ([ragajunglism.org/ragas/pahadi](https://ragajunglism.org/ragas/pahadi), [soundofindia.com](https://soundofindia.com/posts/raga-pahadi-majestic-maharani-of-mountain-melodies), [songsofyore.com](https://songsofyore.com/film-songs-based-on-classical-ragas-3-music-from-the-mountains)). The score uses only Sa Re Ga Pa Dha; the composition (five phrases of an alap, rests between) is ours [judgement].
- Tanpura: four strings tuned Pa, Sa, Sa, low Sa (5-8-8-1) and plucked in that order without stopping; the jawari bridge gives the buzzing band of overtones ([Wikipedia "Tanpura" via encycloreader.org](https://encycloreader.org/r/wikipedia.php?q=Tanpura), [tosslevy.nl, the science of jawari](https://www.tosslevy.nl/jawari/the-science-of-jawari/), C. V. Raman's thread observations cited there). Our model: 16 harmonics a string, a band of strong harmonics that climbs the series in the first second after a pluck, then rings; Sa = 138.59 Hz (C#3, a common male pitch), one string every 1.2 s [the band shape, decay rates and timing: judgement].
- Flute (bansuri-like): a nearly pure tone (2nd harmonic 0.16, 3rd 0.05), breath noise around twice the note, a breath "chiff" at a phrase start, meend glides between notes, vibrato that grows after 0.4 s [all numbers judgement].
- Pad: Sa, Pa and the high Sa, each a slowly beating pair, very quiet. Reverb: Jezar's Freeverb (public domain) for the valley.
- Just intonation over Sa: Re 9/8, Ga 5/4, Pa 3/2, Dha 5/3.

**Ambience:** wind as pink noise through a gusting low-pass (gusts every 3-9 s) with a faint whistle in strong gusts; the valley's low air (brown noise under 120 Hz); small birds' chirps (3-6 sweeps around 3 kHz); a great barbet far down the valley (its loud two-note call, Wikipedia ["Great barbet"](https://en.wikipedia.org/wiki/Great_barbet): "piou", territorial "kay-oh"; a Himalayan forest bird trekkers know by its call, [sanctuarynaturefoundation.org](https://www.sanctuarynaturefoundation.org/article/wild-encounter%3A-july-2022)); a truck's two-tone horn far down the valley every 45-100 s with echoes off the slopes (0.42 / 0.67 / 1.1 / 1.3 s). Bird and horn pitches, levels and rates: judgement.

**UI sounds** (tuned to the music's Sa, so they sit in its key): move = a soft wooden tick; value step = a finer tick; confirm = Pa then Sa, a small bell; back = Sa then the Pa below; refused = two low dull knocks with a beating second; screen change = air sweeping past left to right; job taken = Sa Ga Pa rising and a small temple bell. The same sound again within 40 ms is dropped.

**Levels (measured, 48 kHz):** music -28.6 dBFS rms, ambience -33.2 dBFS rms, every chime peaks at least 8 dB over the music. Cost: about 5-7 ms of CPU per second of audio with everything on, 0.1-0.2 ms when silent.

**Volumes:** the settings' sliders. Music = music slider, ambience = world slider, UI = ui slider, each times master unless the engine applies master itself (a packaged game: `FApp` volume; in the editor that is off while `hts.Ui.ApplyInEditor` is 0, so the menu's own gains carry master). `HtsAud::BusGain`, tested.

**Not real yet:** nobody has listened to it; the flute is a model, not a recorded bansuri; the tanpura's jawari is an envelope on additive harmonics, not a physical string on a curved bridge; the birds are generic sweeps, not species recordings.

## 12. World machine sounds: the toll plaza (2026-10-27)

For the toll gameplay (the toll-plaza session): `HtsWorldCue(WorldContext, EHtsWorldCue, Location, SourceId)` in `Audio/HtsWorldCues.h`; the sound in `Vehicle/Core/HtsAudWorldCue.*`, tests `Tests/VehicleCore/Test_AudWorldCue.cpp`; all synthesised. One 3D voice per source (full level within 3 m, gone at about 40 m), freed after 2 s of silence, at most 32; the world slider sets the volume.
- **Barrier motor:** a brushed gear motor (boom barriers commonly run on 24 V DC gear motors) whose whine climbs with its speed over about 0.1 s, the gear mesh at 2.3 times the whine, brush hiss; lowering runs 8 % slower. It runs until Stop (the arm's end-stop clunk: 70 / 180 Hz knock and a 950 Hz ring) or stops itself after 8 s. [numbers: judgement]
- **Receipt:** a thermal printer feeding lines (noise around 2.8 kHz pulsing 45 times a second for 0.7 s), then a 2.7 kHz beep of 0.12 s. **Refused:** two 0.25 s buzzes of a 220 Hz square through a 900 Hz low-pass. [judgement]
- **Booth hum:** a transformer's hum is twice the mains frequency (magnetostriction); India's mains is 50 Hz, so 100 Hz with its overtones, and a small fan. Fades in over about a second, out in about half. [100 Hz: physics; levels: judgement]

## 13. The engine body from recordings: pitch-synchronous grains (2026-10-27)

The producer's hand test: "the audio of the truck is very bad". The synthesised engine (sections 5, 8, 9) with the four pitched loops at 0.35 on top was measured: its idle combs (cepstral comb score 8.35, section 13.4), the loops slide their recorded resonances with the rpm (a pitched loop at double speed moves a 900 Hz ring to 1800 Hz), and the synthesised firing is an impulse through three fixed formants, which a listener hears as a buzz. Decision D-AUD4 (Docs/DECISIONS.md): the engine body of the player's trucks is made of the firings of a real diesel; the synthesiser keeps the layers a recording cannot follow (turbo whistle, exhaust and compression brake, the injection / valve tick, gear and transfer whine, fan howl, starter, tyres, wind, rain, body, air).

### 13.1 Method

- **Pitch-synchronous overlap-add on firing epochs.** TD-PSOLA (Moulines and Charpentier, *Speech Communication* 9, 1990) applied to engines by Jagla, Maillard and Martin, "Sample-based engine noise synthesis using an enhanced pitch-synchronous overlap-and-add method", *J. Acoust. Soc. Am.* 132(5), 3098-3108, 2012 (doi 10.1121/1.4754663, open copy hal-00730614). They cut one engine cycle per sample from a run-up recording. We cut one **firing** per grain from **steady** recordings (we have no clean run-up of a truck diesel), and the synthesiser's own firing scheduler (every cylinder on its crank angle, the firing order, the V8's banks and their delay, the cylinder-to-cylinder spread) starts a grain at the instant and with the strength it used to give its impulse. So the rhythm is the profile's engine and the sound of each bang is the recorded one.
- **The cut** (`BuildGrainBank`): the firing frequency is the strongest periodicity of the pulse envelope within 25 % of the frequency the data names (autocorrelation over the first 8 s, parabola between lags); the epochs are placed one interval apart where the signal best matches a running template of the firings before (cross-correlation, +-15 % search): every epoch sits at the same point of its firing, so consecutive grains add in phase. Firings more than 6 dB over or 12 dB under the median level are left out (a knock on the microphone, wind, a dropout). The cut reads the first 20 s at most (ten minutes took 13 s; 20 s take 0.19 s).
- **Playing** (`GrainEngine`): a grain is read from its epoch +- one interval of the moment under a Hann window, so two neighbours always overlap to a steady level. Its content is resampled by at most **15 %** (the main chat's limit: a real exhaust's resonances stay where they are); the rest of the rpm change is the spacing of the grains. The grains of a recording are read in their recorded order (the cylinder-to-cylinder pattern and the slow hunting of the idle stay) with a jump to a random firing every 8-24 grains (no stretch repeats in a pattern). **Loads:** an off-load bank (idle, overrun) and an on-load bank (pulling); each firing starts one grain from each in proportion to the fuel, **at the same instant**, so the blend never combs (test: the same recording 3 ms later mixed as a plain loop scores 13.9, blended per firing 4.3). Banks at other speeds blend on a log scale of the firing frequency.
- **Sub-systems kept synthesised:** the cranking and the last of a run-down are the synthesised compression pulses (a starter turning a dead engine is not an idling one); the grains take over between 55 and 85 % of the idle.

### 13.2 The recordings

| Bank | File | From | Firing | Load | Licence |
|---|---|---|---|---|---|
| heavy_diesel_a idle | `Data/Audio/grains/heavy_diesel_idle_a.wav` (10 s) | an air-cooled six-cylinder truck diesel idling, 24-34 s of the store pack's idle take | 41.9 Hz | 0 | store pack the producer bought (Docs/CREDITS.md). The standard Unity Asset Store EULA (unity.com/legal/as-terms, read 2026-10-27) licenses an asset for a "Licensed Product" and names no engine; only a "Restricted Asset" says otherwise in its own materials. The same pack's starter loop and the derived loops are already in the game. Check the store page before the Steam build, as for the rest of the pack. |
| heavy_diesel_a load | `Data/Audio/grains/heavy_diesel_load_a.wav` (6.8 s) | the same engine pulling at the same speed, 0-6.8 s of the pack's load take | 42.1 Hz | 1 | as above |

Measured with the cut (claude_temp/scripts/grain_probe.cpp): the idle's energy sits 95 % under 250 Hz (its 42 Hz firing and a strong 21 Hz half order: the two exhaust manifolds of an inline six alternate), harmonic share 0.70; the pulling take 0.41 (combustion noise between the lines). Probed and **not used**: qubodup 187564 (CC0) cuts cleanly at 31 Hz but holds only 2-3 % of its energy under 250 Hz (a thin microphone); kyles 637514 (CC0) and the pack's "run" take are refused (no firing rhythm within 25 % of the guess: a combine's threshing noise; a pitched loop).

### 13.3 Levels (judgement values, tuned to the measurements of 13.4)

- Firing strength of a grain: 0.6 + 0.4 x fuel (idle to full load about 12 dB with the engine level of the logic); on the overrun 0.22 x (1 + 1.5 x exhaust brake).
- GrainLevel 1.68: a pull matches the old synthesised engine's level (1500 rpm full load: -25.5 LUFS at 1.0, the old engine -21.4).
- Output gain 2.0 (+6 dB) on the whole mix: the truck outside at idle about -26 LUFS and at full load about -14 (the main chat's targets; the old mix sat 6-7 dB under). Tyres, wind and the rest keep their balance to the engine.
- Inside the cab the turbo whistle is 0.15 (was 0.5): the cab shuts most of it out.
- Key-off: the firings thin out over about 0.3 s (a mechanical pump still delivers a few strokes), the sound's rpm runs down at most 700 rpm/s (a heavy diesel coasts down in 0.5-1.5 s from the idle: judgement), so the sound fades even when the sim drops its rpm in two frames.

### 13.4 Numbers (Tests/VehicleCore/Test_AudGrainEngine.cpp, 2026-10-27)

Loudness (ITU-R BS.1770-4 K-weighting, gated), outside (chase view):

| Truck | Idle | Full load (0.8 x governor) | Span |
|---|---|---|---|
| heavy_yak (V8) | -27.2 LUFS | -14.2 LUFS | 13.0 dB |
| heavy_markhor (V10) | -25.2 | -13.6 | 11.6 |
| artic_monal (six) | -28.7 | -12.2 | 16.5 |

A/B of the Yak (`claude_temp/out/aud_ab/<clip>_A_old.wav` / `_B_new.wav`; old = the synthesised engine and the four pitched loops at 0.35, as the game played until now, at the same output gain; new = the recorded firings):

| Clip | | LUFS | comb | worst step / rms | 60-250 Hz | > 2 kHz | peak |
|---|---|---|---|---|---|---|---|
| idle 10 s | old | -27.2 | **8.35** | 1.36 | 0.61 | 0.04 | 0.30 |
| | new | -27.4 | 3.48 | 2.69 | 0.08 | 0.01 | 0.23 |
| 1500 rpm pull | old | -15.4 | 4.65 | 1.31 | 0.48 | 0.02 | 0.90 (limiter) |
| | new | -15.0 | 5.22 | 1.28 | 0.37 | 0.09 | 0.72 |
| redline | old | -12.4 | 4.80 | 1.05 | 0.51 | 0.02 | 0.90 (limiter) |
| | new | -13.6 | 5.12 | 1.37 | 0.43 | 0.08 | 0.83 |
| gear shifts (19 s) | old | -15.3 | 5.91 | 3.12 | 0.48 | 0.04 | 0.90 |
| | new | -15.6 | 6.00 | 2.89 | 0.41 | 0.07 | 0.90 |
| hill climb, cab (10 s) | old | -14.7 | 3.78 | 1.16 | 0.35 | 0.01 | 0.90 |
| | new | -17.0 | 4.54 | 0.47 | 0.53 | 0.00 | 0.55 |

Comb: the cepstrum of the spectral envelope through the harmonic peaks (Tests/VehicleCore/AudQuality.h); a copy of the sound 3 ms later scores 13.9, a clean engine 3.5-6. The new idle's 60-250 Hz share is low because its body is under 60 Hz (the V8 fires 43 times a second at 650 rpm). Other checks (all three trucks, idle / 1200 rpm / governor / overrun, outside and cab): comb < 8, no step over 3 x the local rms, peak < 0.9, the limiter takes more than 1 dB on 0.000 % of a 12 s drive, no grain resampled beyond 15 %, the strongest low line a firing harmonic with the firing comb at least 1.5 x the comb 13 % away, a rev at 60 frames a second no brighter above 8 kHz than a steady hold (16.2 vs 15.8 dB under the level: no zipper), the cab 16 dB less above 2 kHz than outside (the six 13 dB) and its idle a low boom (over 60 % under 250 Hz), the start: silence, cranking -30 dB, idle -26 dB, the key-off a run-down of about 2 s (300 ms steps: -26, -38, -48, -57 ... silent). Cost: 13.6 ms of CPU per second of audio with grains against 9.0 without (a V10 at 2200 rpm, the dearest mix); reading and cutting the set 0.28 s once per set at load, shared by every truck.

### 13.5 What is sampled, what is synthesised, what is not known

- **Sampled:** the engine body of the three player trucks (the default heavy profile too): every firing heard while the engine runs is a recorded firing of one real six-cylinder diesel at idle and under load. The starter loop, brake puff, parking valve, shift click, horns and beeper stay the recordings they were.
- **Synthesised:** the rhythm (cylinders, firing order, banks), the cranking, the end of the run-down, turbo whistle, exhaust / compression brake bark, the injection / valve tick (at 35 % of its old level), gear and transfer whine, the V10's fan, tyres, wind, rain, body, air, the cab's filter and boom. The traffic's engines stay synthesised (light voices; grains for them are a follow-up).
- **One engine for three trucks:** the V8, the V10 and the six play the same recorded firings in their own rhythm. A recording of each engine type would be better; none is in the producer's folders.
- **Not verified:** nobody has listened. The numbers say no comb, no zipper, no click, no clipping, the right loudness and a firing body; whether it sounds like a truck to the producer is the listening test. The cab's interior filter, the cab boom and the starter were not retuned by ear. Doppler: the player's camera views are fixed to the truck, so there is no shift to hear; the traffic has its own (section 9).

## 14. The Unity project's truck sound, ported (2026-10-27): the default

The producer, having heard the UE game: "the audios are too bad: the starting of the truck, everything; earlier when we built in Unity the audios were good". Decision D-AUD5: the player's truck plays the Unity project's mix, ported number for number into `Vehicle/Core/HtsAudUnity.*`, with the same recording files (`Data/Audio/unity/`). The synthesiser (sections 5-9) and the recorded firings (section 13) stay one switch away (`hts.audio.style unity | grains | synth`, `UHtsVehicleAudio::SetEngineStyle`).

### 14.1 What the Unity project played (read from its files, 2026-10-27)

Source: `D:\HimalayanTruckSim\Assets\_MAIN_DoNotDelete\HimalayanTruckSim\` (frozen, the producer's own): `Scripts/Audio/TruckAudio.cs`, `ProceduralTruckNoise.cs`, `TruckSoundProfile.cs`, `Data/Sound/TruckSound_Diesel6.asset` (on every player truck prefab there: the KrAZ-family Yak and its bodies, the CT680-class Monal, the BigRig, the 1613 lorry), `TruckSound_PV3S.asset` (the medium truck only), `Editor/AudioClipCutter.cs` (how the loops were cut).

**Engine layers (Diesel6)**, each a looping AudioSource started at a random point of its first 90 %, through its own AudioLowPassFilter:

| Layer | Clip | Volume | Fades in (rpm) | Fades out (rpm) | Recorded at | Pitch clamp | Load |
|---|---|---|---|---|---|---|---|
| idle | EngineIdle_Loop | 0.9 | (always) | 900-1300 | 650 | 0.55-2 | 0.5 (always) |
| coast | EngineRun_Loop | 0.6 | 800-1100 | - | 1500 | 0.55-2 | 0.15 (coasting) |
| load low | EngineLoad_Loop | 1.0 | 700-1050 | 1700-2100 | 1300 | 0.55-2 | 0.85 (pulling) |
| load high | EngineMid_Loop | 0.9 | 1300-1750 | - | 1800 | 0.55-2 | 0.7 (pulling) |

- volume = layer volume x fade-in x fade-out x lerp(0.15, 1, loadGain) x start fade x engine slider (0.9), loadGain = lerp(1, load or 1 - load, |layer load - 0.5| x 2); pitch = rpm / recorded rpm within the clamp; low-pass = lerp(900, 4500 Hz, max(load, throttle x 0.6)).
- rpm smoothed with 1 - exp(-dt / 0.08) a frame, the load with 0.6 of that; the load is the combustion's share of the torque in gear, the pedal x 0.4 out of gear or in a shift.
- **Start:** the starter loop (Starter_PV3S_Loop, made from the medium truck pack's start take) at 0.8 x Sfx while the key is held, at least 0.35 s (a tap is heard as a tap); when the engine fires, the starter stops and the start take (PV3S_Start) plays from 0.55 s (its catch) at Sfx; the layers fade in behind at 0.8 a second (from -0.5 at the crank: they wait for the catch). **Key off:** the stop take (PV3S_Stop) at 0.8 x Sfx, the layers fade out at 0.8 a second (1.25 s).
- **One-shots:** the air puff (cut from goose278's CC0 air-brake recording) at 0.35 x Sfx on a shift between forward gears and at 0.25 x Sfx on the turbo dump (boost over 0.6, the pedal lifted); the release hiss (same recording) at 0.55 x Sfx when the brakes let go; the horn (mcpable's CC0 industrial air horn) at Sfx; the reverse beeper at 0.5 x Sfx. Diesel6 had no gear-shift clip.
- **Procedural** (ProceduralTruckNoise): road roar = 0.15 x speed/80 km/h (x 1.4 on gravel or a broken road) x Sfx, brown noise through a 260 Hz one-pole x 2.2; wind = 0.12 x (speed/80)^2 x Sfx, white noise through 1400 Hz minus 350 Hz one-poles x 0.9; turbo whistle = 0.25 x boost^2 x start fade x engine slider, a sine at 2200 x (0.5 + boost) Hz with a slow flutter, x 0.05; exhaust brake = 0.6 x rpm/1800 x engine slider, noise bursts (6 ms) at the 6-cylinder firing rate through a 1600 Hz one-pole, x 3, clipped, x 0.6. Levels glide with 50 ms.
- Sliders at their defaults: engine 0.9, effects 0.9. Spatial blend 0.7, logarithmic roll-off from 8 m.

### 14.2 What UE played instead, and why it sounded worse

- The synthesiser's engine (an impulse through three formants: a buzz) with the four Unity loops at 0.35 on top, and the loops pitched from rpm values measured on the files, which made the "mid" take a 660 rpm loop (Unity used it as its 1800 rpm load layer); the idle combed against the synthesiser (section 13: comb score 8.35).
- The start: the starter loop, but the catch was a different recording from the producer's drop (an unknown truck), not the Unity start take from its catch point; the stall was another drop recording.
- The horn: Horn_Truck and the drop's horns, not the Unity truck's air horn.
- Every recording Unity played except PV3S_Start and PV3S_Stop was already in UE byte for byte (`Content/HimalayanTruckSim/Audio`, md5 checked).

### 14.3 The port

- `UnityDiesel6()` / `UnityPV3S()`: the two assets. `UnityLayerGain`, `UnityLayerPitch`, `UnityLowPassHz`: TruckAudio.Update's maths. `UnityState` (in `VehicleAudioLogic`, game thread): the smoothing, the start fade, the starter's timing, the one-shot counters, the procedural levels. `UnityVoice` and `UnityNoise` (in `VehicleSynth`, audio thread): the loops (resampled by their pitch, one state-variable low-pass at Q 1 on their sum: Unity's filter on each source is linear, so this is the same), the starter, catch, stop, puff, release, horn, beeper, and ProceduralTruckNoise sample for sample.
- The recordings: `Data/Audio/unity/` (16-bit PCM; the stop take was 32-bit float and the horn 24-bit stereo, converted with SoX): engine_idle_loop, engine_mid_loop, engine_run_loop, engine_load_loop, starter_loop, engine_start, engine_stop, air_puff, air_release, horn_air, reverse_beeper_loop. Every loop's seam is smaller than its own 99.9th-percentile step (no click at the wrap).
- In the Unity mix the synthesiser is silent except what Unity had no equivalent for or could not keep: the tyres off the tarmac (Unity's RVP dirt/mud/snow loops are prototype-only Freesound material), the skid, the bumps, rain and thunder, the indicator relay, and the cab view's muffling. The glue's own sample voices (the pitched loops, the drop's start and stall, the click, the puff and release, the horns, the beeper, the squeal) stay silent.
- Levels: Unity's AudioSource volumes are the output (the synthesiser's +6 dB make-up of section 13 is taken back off them); the camera's distance gain of the logic stands in for Unity's 3D roll-off.

### 14.4 Numbers (Tests/VehicleCore/Test_AudUnity.cpp, Test_AudUnityMix.cpp)

- The maths: every layer gain, pitch and low-pass value checked against the hand-worked Unity formula (e.g. 1500 rpm full load: coast 0.243, load low 1.0, load high 0.4; coasting: 0.6, 0.405, 0.264).
- The Yak outside: idle -23.7 LUFS, a 1500 rpm pull -17.8 LUFS (6 dB over the idle). The idle's spectrum against the Unity idle loop through the 900 Hz idle low-pass: r = 0.997 (the synthesiser alone 0.58). The pull's spectrum is nearest the load loop (r 0.73 against 0.47 for the idle loop).
- The start in the scripted drive: silence, the starter -25 dB, the catch take -16 dB, the idle -18 dB; the key-off -25 dB, silent 3.5 s later.
- The horn stands 3 dB over the idling engine (Unity's own levels: the horn at 0.9, the idle at 0.81 behind a 900 Hz low-pass) and takes over the colour.
- 15-20 ms of CPU per second of audio (the synthesiser alone about 9).
- A/B/C listening files of the Yak's drive (start, idle, pull away, three gear changes, the hill climb in the cab, the air brake release, the horn, the whole minute) with their numbers: `claude_temp/out/aud_ab/` and its `LISTENING_LOG.md`.

### 14.5 Honest

- Sampled: all of the engine, the start, the stop, the air, the horn, the beeper (as in Unity). Synthesised: the road roar, wind, turbo whistle and exhaust brake (as in Unity, the same code), and what 14.3 lists.
- Not the same as Unity: the 3D roll-off (Unity's 0.7 spatial blend from 8 m against our distance gain per camera view), the cab's muffling (Unity had none), the surface sounds off the tarmac (synthesised, not Unity's RVP loops), the horn (one 2.6 s blast per press: the pawn reports a press, not a hold).
- Not heard by anyone yet. The producer's ear in the editor decides between unity, grains and synth (`hts.audio.style`).

## 15. The event cues over the engine bed (2026-10-28)

The producer, after Play: "the gear change sound was very minimal, not audible". The main chat's order: the shift thump, the clutch pedal, the grind, the stall, the starter, the air-brake release and the horn must read 6-10 dB over the engine bed at the moment they play, in the cab and outside; the shift ducks the engine about 3 dB for 0.3 s; one CUE log line per sound; an ETS2 comparison and the gaps built.

### 15.1 Why it was not heard

- In the Unity mix (the default, section 14) a gear change played only Unity's air puff (0.35 x 0.9, a quiet hiss), and only on a direct change between two forward gears: a manual shift through neutral (2 -> N -> 3) played nothing at all. The glue's click sample was silent in the Unity mix.
- The starter loop played about 7 dB under the idle that followed (section 14.4: starter -25 dB, idle -18 dB).
- Nothing knew the sim's new Pure-real events (StallCount, GrindCount, the clutch pedal: physics commit 9b94fb1b1); the pawn's Fault() played the old grind sample at a fixed volume.

### 15.2 ETS2's truck sound set (SCS modding wiki, sound events since 1.39) against ours

| ETS2 event | Ours (Unity style, default) | State |
|---|---|---|
| engine, exhaust (rpm, load, brake parameters) | Unity's 4-layer crossfade by rpm and load, cab low-pass | had |
| turbo | Unity's procedural whistle | had |
| start_bad (a failed start) | the starter cue runs while the key is held; no failure take | gap (needs the ignition's "did not catch" from the pawn) |
| air_gear_noise | the air puff cue (+5 dB, with the clunk) | had, now levelled |
| retarder | the synthesiser's whine: silent in the Unity mix | gap |
| gear_grind, gear_wrong | the clash cue (GrindCount + Fault, once) | built |
| (no separate gear-engage event in the documented list) | the gear clunk cue + 3 dB engine duck | built |
| air_brake | the release cue: service brakes let go, the parking valve both ways | built (the parking valve was silent in the Unity mix) |
| air_cutoff | the dryer purge: the release cue -2 dB | built (was silent in the Unity mix) |
| reverse | Unity's beeper | had |
| lift_axle, hook_attach / detach, trailer_cables | none | gap: no gameplay yet |
| blinker_on / off | the synthesiser's relay tick / tock | had (not levelled) |
| stick_* (stalks and switches), window_*, weigh_* | none | gap: no events or gameplay |
| air_warning (low-air buzzer) | none | gap |
| wipers_up / down | none | gap: wipers are a reserved key, no gameplay |
| horn, air_horn | the air horn cue | had, now levelled |
| aero_noise, rain_noise | Unity's wind; the synthesiser's rain on the cab | had |
| tyre / road noise | Unity's road roar; the synthesiser's surfaces off the tarmac | had (the roads have no physical materials: asphalt everywhere) |
| (exhaust brake) | Unity's jake bark | had |
| (none in ETS2) | the clutch pedal (floor stop, top stop), the stall shudder | built |

### 15.3 The design

- `Vehicle/Core/HtsAudCue.*`. `CueBank`: every cue's sound at the voice's rate, built once off the audio thread (the synth component builds it in Configure / Init), each with an outside version and a driver's-seat version (the cab's 2.5 kHz two-pole low-pass for the air and the horn), its momentary loudness and its peak. `CueBus` (inside `VehicleSynth`, audio thread, no allocation): the bed's BS.1770 K-weighted mean square (0.3 s running mean; the coefficients from the standard's analogue prototype at any rate); a cue starts at `target dB + trim` over max(bed, the idle floor) and keeps that gain; 6 voices.
- Targets: shift 8, clutch down 7, clutch up 7, grind 8.5, stall 8, release 8 (parking fill 6.5, dryer purge 6), horn 9, starter 7 over the idle floor, air puff 5 (it goes with the clunk). The idle floor (`CueIdleBedMsOutside` at distance gain 1, `CueIdleBedMsCab`) is the Unity idle's measured bed: a cue at a dead truck, or the cranking starter, is set against the idle the driver knows.
- The duck: a shift ducks the engine (the synthesiser's engine gain and the Unity layers) 3 dB: down in 10 ms, held 0.3 s, up in 50 ms.
- Make room (as in an HDR mix): a cue never peaks over 0.85 alone; when its peak would not fit over the bed's peak under the 0.9 limiter, the whole bed dips (6 dB at most) while it plays. Without it, a clunk over a full-load bed lost 3-5 dB to the limiter.
- The mechanical cues are synthesised (deterministic):
  - the clunk: a selector clack, then 95 / 190 / 610 / 1450 Hz rings and a 700 Hz rattle;
  - the pedal on its floor stop (70 / 140 Hz and a click) and on its top stop (120 / 330 Hz, brighter);
  - the clash: impulses at about 260 a second through 1.7 / 3.1 / 4.6 kHz rings, with a 19 Hz roughness, 0.42 s;
  - the stall: four last firings at a falling rate at 46 / 92 Hz, then a driveline clank.
  
  Each is made dense with a soft saturation (tanh, drive 3; the stall 2). This brings its peak-to-loudness ratio down from 16-18 dB to 10-12, which lets it read at 6-10 dB under the limiter. The air, the horn and the starter are the Unity recordings (section 14).
- The logic:
  - A gear going in is a shift: a direct change, a change through neutral from the last gear, or a gear engaged from neutral at a standstill.
  - StallCount and GrindCount steps are cues. A falling count is a new sim and is taken as it is; the first frame's counts play nothing.
  - The pawn's Fault() and a GrindCount step within 0.1 s are one clash.
  - The pedal fires at 0.92 (re-armed under 0.8) and at 0.05 (re-armed over 0.2).
  - Unity's puff, release and horn counters and its starter gain become cues. The recorded cues play only in the Unity style; the other styles keep the glue's sample voices.
- The glue:
  - the clutch pedal comes from `AHtsTruckPawn::GetClutchPedal()` (Pure real; 0 otherwise), plus the sim's counts;
  - `Fault()` calls `Logic->Grind()`, and a shift no longer plays the click sample;
  - one log line per cue (not in Shipping): `CUE <name> t=<s> level=<+dB> dB over the bed (bed <dB> dB, cab|outside)`, and the starter as `CUE starter ... over the idle floor`.

### 15.4 Numbers (Tests/VehicleCore/Test_AudCue.cpp, 10 tests)

- **How measured:** each cue alone (the render with it minus the same deterministic render without it), by its largest 400 ms momentary loudness against the bed's.
- **Results, dB over the bed:**

  | Cue | Where | dB over the bed |
  |---|---|---|
  | every cue | idle, outside and in the cab | +7.2 to +9.2 |
  | shift | off the throttle at 1500 and 1900 rpm | +7.3 to +8.1 |
  | pedal | off the throttle at 1500 and 1900 rpm | +6.5 to +7.1 |
  | clash | off the throttle at 1500 and 1900 rpm | +7.5 to +8.7 |
  | clutch up | in a launch (1100 rpm, load 0.5), outside / cab | +7.4 / +7.3 |
  | stall | lugging at full load, outside / cab | +7.8 / +8.0 |
  | release and horn | full load | +7.2 to +9.1 |
  | mechanical cues, worst case | over a full-load bed, outside | +7.1 to +8.2 |

  Peaks never go over the limiter's 0.9.
- **Starter:** +6.4 dB over the idle (it was -7).
- **Duck:** -3.00 dB at 0.05 s and 0.25 s, 0.00 dB at 0.45 s; no step over 0.002.
- **Journey timeline** (the keys of `claude_temp/out/journey_args.json`): every cue fires once at its second (15.5), five shifts, no doubles; the cranking is 5.5 dB over the settled idle in the cab.
- **Break attempts, all passed:**
  - every cue every frame for 2 s with NaN or 1e30 trims and a NaN starter: output finite, peak 0.9;
  - voices capped at 6;
  - a silent bed and a NaN bed;
  - banks at 8, 22.05 and 192 kHz;
  - no recordings: the mechanical cues stay, the recorded ones are silent;
  - a light traffic voice (no bank).
- **Address sanitizer:** clean.
- **Cost:** the bus takes about 0.8 ms per second of audio.
- **Listening files:** `claude_temp/out/aud_ab/cue_levels.wav` (every cue at its moments, outside) and `journey_cues.wav` (the journey's 44 s in the cab).

### 15.5 Listening checklist: the journey test (`claude_temp/scripts/player_journey.sh`, Pure real gearbox)

1. 1.2 s, outside: the clutch pedal hits the floor: a soft rubber thud with a click.
2. 1.5 s: the starter cranks, a loud whirring grind (about 6 dB over the idle that follows), until the engine catches about a second later and settles to idle.
3. 5.5 s: the parking brake comes off: an air "psssht", clearly over the idle.
4. 6.0 s: first gear goes in: a lever clack and a heavy gearbox clunk; the engine dips for a moment.
5. 7.0 s: the cockpit view: the engine, the air and the horn sound muffled through the cab; the clunks and the pedal are just as clear.
6. 9.3 s: the clutch comes up: the pedal knocks on its top stop as the truck pulls away.
7. 16.2 s, 22.2 s, 28.2 s: three upshifts. Each one: the pedal thud (16.18 s), the clunk with a short air puff and the engine dip (16.2 s), the pedal knock (17.1 s).
8. 30.0 s: the air horn, loud over the engine (about 9 dB), muffled by the cab.
9. 34.2 s: the downshift, the same clunk; 38.5-42 s the brakes; 42.0 s the release "psssht" when they let go.
10. Never: a click or crackle at a cue's start or end, the engine pumping or cutting out, or a cue so loud it hurts. Off the script: a shift without the clutch is a harsh metallic clash; a stall is four heavy shudders and a clank.

### 15.6 Honest

- **Not heard by anyone:** the producer's ear decides two things:
  - the timbre of the synthesised clunk, pedal, clash and stall (judgement shapes, not recordings);
  - whether 6-10 dB of momentary loudness reads as "clearly audible". BS.1770's 400 ms window is the conservative measure: a 0.1 s knock at +8 dB momentary sounds louder to the ear than a sustained sound at +8.
- **What the bed covers:** only the synthesiser's own mix. The traffic, the menu, the world cues and the UE mixer are not in it.
- **Gaps from 15.2 not built:** start_bad, the retarder in the Unity mix, the stalks and switches, the low-air buzzer, wipers, windows, lift axle, coupling.
- **No over-rev or clutch-slip sound** beyond the engine following the rpm. A slipping truck clutch is nearly silent; the smell and the smoke are the smoke session's.

## 16. The engine follows its load; the shift is a torque break; the engine brake barks (2026-10-28)

The producer did not like the gear sound, and on a steep climb the engine "sounds like a car cruising in D6 at 23 km/h". The main chat's order:
- engine noise follows LOAD (torque demand, the grade), not only rpm;
- a real truck shift (torque break, rpm drop or rise, whine, a soft synchro and clunk), different for the automatic and the manual, with a lower peak;
- the exhaust / engine brake on descents.

### 16.1 What changed

- **Load:**
  - `HtsAud::TractiveLoad` (HtsAudProfiles): the engine's torque share from the sim's drive force, DriveN x drive radius / (gear x final drive x transfer x efficiency), over a diesel full-load curve (judgement shape: 75 % of peak at the idle, the peak from the peak-torque speed, 80 % at the redline).
  - The glue sends it as `AudioIn::EngineLoad`, with the grade.
  - The logic's load is the engine's, not the pedal's. A climb at part pedal labours; without the numbers it falls back to the pedal.
- **Strain** (`SynthParams::Strain`): load^1.5, more when lugging under the torque band, more on a grade over 2-12 %. In the Unity mix (the default):
  - the engine is up to +4.4 dB louder at full strain;
  - the synthesiser's injection knock and intake roar come in (also through the cab's firewall: the cab's 2-6 kHz share goes from 0.005 to 0.11 at full load);
  - the cab rattles.
  - The gear whine and the retarder now sound in the Unity mix too (they were muted).
- **Level:** the whole Unity bed is 3 dB down, so the main chat's targets hold. Outside: idle -26.2 LUFS, a 2nd-gear climb at 12 km/h laden -14.4, a 50 km/h cruise -21.1.
- **The shift:**
  - The gap cuts the fuel at once (0.04 s; the Unity mix gets no throttle in the gap). The engine drops 6.6 dB in the gap of an upshift, then comes back at the new rpm.
  - The manual's cue: a soft lever tock, the synchroniser's whirr falling in pitch for 0.2 s, then a softer clunk and rattle (peak to loudness 8.5 dB, was 10.0; 7.5 dB over the bed).
  - The automatic's own cue (`CueKind::ShiftAuto`): the actuator's short air breath and a slow-rising thunk (10-90 % rise 60+ ms, peak to loudness 7.2 dB, 6.5 dB over the bed).
  - Both duck the engine 3 dB for 0.3 s.
- **The engine brake:** the synthesiser's bark per firing (compression pulses against the closed flap) joins Unity's. On a descent at 1800 rpm: +6.5 dB over the coast outside, +6.0 in the cab, the envelope peaking at the firing rate. It plays whenever the sim says `bEngineBrake`.
- **Cue headroom:**
  - The horn and the release recordings are lightly saturated (peak to loudness 7.4 and 8.1 dB), so they keep 6-10 dB over a full-load bed under the limiter.
  - The idle floors were re-measured after the trim: outside 3.4e-3 at distance gain 1, cab 1.0e-3.

### 16.2 Tests (Tests/VehicleCore/Test_AudLoad.cpp, 7)

- **TractiveLoad:** full and half torque, the idle curve, low range, engine braking, and unknown cases (neutral, past the box, NaN, an empty spec).
- **Load:** the logic's load follows the engine, not the pedal; the gap is zero; strain grows with load and grade.
- **Same rpm:** 1400 rpm light vs full is +7.2 dB outside and +8.2 dB in the cab, and harsher.
- **Climb vs cruise:**
  - the climb is +6.7 dB over the cruise outside and +7.9 in the cab;
  - the 2-5 kHz turbo / knock share is 3x the cruise's.
- **Shift cues:** the peak and shape of both shift cues; the automatic's gear change picks ShiftAuto, the manual's Shift.
- **The torque break:** heard, with no click and no clip.
- **The engine brake:** level and firing-rate bark.
- **Listening files (`claude_temp/out/aud/`):**
  - load_idle.wav;
  - load_climb_2nd_12kmh_laden.wav (and _cab);
  - load_cruise_50kmh.wav;
  - shift_up_auto.wav, shift_down_auto.wav, shift_up_manual.wav;
  - engine_brake_descent.wav.

### 16.3 Honest

- **Not tuned against the sim:** the torque curve is a judgement shape (the physics session's own curve is not exposed). If the automatic still picks a high gear on a climb, the engine sits at low rpm: the strain now makes that sound laboured, but the gear choice is the physics session's.
- **Strain rattle:** only in the Unity mix. The grain and synth styles keep their own tests.
- **Not heard by anyone yet.**

## 17. The gear change is Unity's again (2026-10-28, D-AUD8)

The producer (18:40): "the GEAR CHANGE audio is very bad ... in Unity the audio was good".

### 17.1 What Unity did (D:\HimalayanTruckSim, read-only)

- `Scripts/Audio/TruckAudio.cs`, OnGearChanged: on every gear change, PlayOneShot of `gearShift[]` at 0.7 x SfxVolume.
  - TruckSound_Diesel6.asset has one clip: `Audio/gear_shift_qubodup_157451.wav`, qubodup, Freesound 157451, CC BY 4.0. Its credit line is in `Docs/CREDITS.md`.
  - The clip: 0.6 s, 48 kHz stereo, peak 0.645.
- The air puff at 0.35 x Sfx when both gears are forward gears.
- Update: while shifting (InGear false) the load target is ThrottleInput x 0.4, smoothed with k x 0.6 (0.08 s smoothing).
  - The rpm follows the sim with 0.08 s.
  - The low-pass opens with max(load, throttle x 0.6).
  - No ducking, no clutch sound, no synthesised clunk.
- Measured with the ported state and voice (`claude_temp/shiftu/measure.cpp`), the clip's 400 ms loudness against Unity's own bed:

| State | Against the bed |
|---|---|
| idle | +0.1 dB |
| coast 1500 | -3.2 dB |
| cruise 1400 | -5.7 dB |
| climb 1700, full | -10.0 dB |

  The puff sits 6.4 dB under the clip. A short click reads over an engine at that level: it was never a loud event.

### 17.2 Why ours went wrong

- 429db3000 (the Unity port) muted the glue's own sample voices in the Unity mix, the qubodup click included: only the puff was left ("not audible").
- f8115000c and 5a759ecc7 replaced it with synthesised cues at +6.5 to +7.5 dB over the bed, with a duck and a torque cut. With the "make room" bed dip they reached the limiter (0.90) on every shift.

### 17.3 Now

- `UnityClip::Shift` (Data/Audio/unity/gear_shift_qubodup_157451.wav).
- `UnityParams::ShiftCount` and `ShiftGain` from UnityState on every gear change (neutral and reverse too); UnityVoice plays it on its one-shot path.
- The synth keeps the gear change and the puff in the Unity voice (the bus no longer takes the puff). Its one-shots get the bed's trim and strain lift, so the clip keeps Unity's level against the engine at any load.
- The logic, in the Unity mix:
  - Unity's throttle in the gap (pedal x 0.4 load).
  - The strain holds through the gap.
  - No Shift, ShiftAuto, ClutchDown or ClutchUp cue (no duck either).
  - The grain and synth styles keep them.
- The glue logs `CUE shift_unity t= gain=` for each change (non-shipping).
- Tests: `Tests/VehicleCore/Test_AudShiftUnity.cpp` (7).
  - The clip and its credit.
  - The state's counters, as Unity.
  - The voice plays the clip sample for sample.
  - The level against the engine vs the Unity reference within 2 dB:

| Moment | Unity | Ours |
|---|---|---|
| idle N->1 | +0.5 | +0.3 |
| cruise 3->4 | -3.6 | -2.7 |
| climb 2->3 full | -5.9 | -4.8 |

  - The gap's dip within 1.5 dB (Unity -2.2, ours -2.5).
  - No synthesised shift or clutch cue in the Unity mix.
  - Break attempts: no clip, a shift every block with NaN and 1e9 gains, rates of 8 to 192 kHz, a shift every frame at full load under the limiter.
- A/B for the producer: `claude_temp/out/aud_compare` (README + levels.txt). The four versions (Unity reference, f8115000c, 5a759ecc7, now) cover the auto up/down, the manual, the kickdown, the start, the idle and the climb.

### 17.4 Honest

- **Not heard by the producer yet.**
- The physics' own rpm in a shift (a dip or a blip) is what the layers follow: the A/B files use scripted rpm.
- Unity's level is subtle under full load by design. If the producer wants it louder, raise the 0.7 (one constant in UnityState).
