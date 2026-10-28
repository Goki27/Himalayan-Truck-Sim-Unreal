# Reference: what ETS2's cockpit and HUD have, and where we stand (producer method: reference first)

Written 2026-10-27 night by the HUD / camera session. Every line says where it comes from: **[S]** a source read tonight (link at the end), **[M]** the session's memory of the game (NOT verified, treat as a lead), **[P]** a producer statement. The web search found little hard data (SCS publishes almost nothing numeric about the interior camera); what is missing is marked, not invented. Our status: **done** (tests, and seen in a picture), **built** (code and tests, not yet seen in a picture), **open**.

## 1. Camera views and keys
| ETS2 | Source | Ours |
|---|---|---|
| Key 1 = interior camera, key 2 = third-person (outside) camera | [S] wiki Controls | built: key 1 driver's eye, 2 chase near, 3 chase far, 4 bumper, 5 roadside, 6 orbit, 7 cinematic (C / Y cycle); ETS2 has more views (hood, roadside, free camera, TV) [M] |
| Interior look-around by mouse; looking left reaches the mirror at about 30 degrees and the side window at about 80 degrees; looking up and down up to 90 degrees | [S] a camera mod changelog (values of the mod, not of the base game) | built: mouse free look, yaw limit 110 degrees, pitch -35 / +30, swings back after 1.5 s (`Cockpit::LookReturnDelayS`); the mirror and the side window at 40 / 80 degrees are NOT yet checked in a picture (`claude_temp/out/cockpit_look_args.json` is ready) |
| Look back key | [M] | done: B (hold) |
| Interior camera motion (the camera simulates the driver's body and the movement of the seat), since update 1.15 | [S] wiki patch notes 1.15 | built: head bob from the body acceleration (2.5 Hz spring, 4 cm) + the cab sway; no setting to turn it off yet (open) |
| FOV: a setting, per truck (it may need resetting for each truck), range 35 to 180 horizontal; the interior files carry `camera_fov` (77 for one DAF) | [S] forum posts + a sim-racing guide (the 77 is one truck's file value, version unknown) | built: default 89 horizontal (the producer's 88-90), setting 60-110 asked of the UI session (open until it lands) |
| Seat / head adjustment: `head_offset` x y z in the interior camera file; an in-game seat adjustment [M] | [S] forum (file values) | open: no seat adjustment; the eye is derived from the steering wheel (0.93 m back along the column, hub at 93 % of the picture height, 8 degrees down) |
| Look into turns (the head follows the curve) [M, to be verified: the producer asked for it] | [P] | built: a quarter of the road wheel angle, 12 degrees at most, 0.4 s, a little down on descents; setting "Look into turns" asked of the UI session |

## 2. Dashboard: needles, lamps, in-cab displays
| ETS2 | Source | Ours |
|---|---|---|
| Working gauges: speedometer, tachometer, fuel, temperature, air; flashing indicators, temperature and low-fuel warning lights, wipers | [S] wiki (Euro Truck Simulator page) | built: the cab model's needles (Gauge_*) are turned from the sim: speed, rpm, air, fuel; coolant, oil, volts have no sim value (rest); NOT yet checked against the numbers in a zoomed picture (open, needs the editor slot) |
| Lamps with trigger rules: low oil pressure, damage warning at 15 % or more, critical damage at 50 % or more, differential lock, trailer lift axle | [S] SCS modding wiki (via a search summary) | partly: HUD lamps for engine off, parking brake, spring brakes, low air, traction, wheelspin, diff lock, high beam, exhaust brake, lights; none of them on the cab model's own lamps (the red ones appear in the small chip only); damage, oil, lift axle: no data (open) |
| Retarder shown as "R" on the dashboard when active (R-series) | [S] wiki | open: the exhaust brake lamp is a HUD lamp only |
| Dashboard computer with several display modes (key I), backlight colours since 1.15 | [S] wiki Controls / patch notes | open: the cab model has a GPS / clock prop only (being cleaned), nothing is drawn on it |
| Indicator and hazard lamps on the dash blink with the stalk | [M] | built: indicators and hazards are signals (keys Z / X / V, reserved: no lamps on the model); the HUD minimal readout shows the arrows; the cab chip does not (open, first build tonight) |

## 3. Mirrors
| ETS2 | Source | Ours |
|---|---|---|
| Side mirrors with live reflections (and wide-angle mirrors on some trucks) [M]; a quality setting and a mirror scaling setting (the wiki's Graphics Options: scaling renders at a scaled resolution, costs performance) | [S] wiki Graphics Options + guides | built: Mirror_L / Mirror_R of the model get a scene capture (320 x 192, 20 Hz), the HUD draws it over the glass; the setting 'Live mirrors'; not yet seen in a picture (needs the look-left shot); no wide-angle mirror, no adjustment (open) |

## 4. Steering wheel
| ETS2 | Source | Ours |
|---|---|---|
| The wheel animation maps full left to full right; the modding wiki recommends keyframes under 45 degrees; a Steering Animation slider in the controller options reaches 2500+ degrees; Logitech recommends 2520 for the RS50, a forum claims 1400-1500 for real trucks (unsourced) | [S] SCS modding wiki, Steam forum, Logitech guide | done: +-450 degrees at the lock of the sim (900 lock to lock), the picture follows at 160 degrees a second at most with an ease in and out, unwrapped, about the fitted column axis; a slider is open |

## 5. HUD overlay
| ETS2 | Source | Ours |
|---|---|---|
| Speed limit sign, navigation / route advisor, cruise control status, gear, fuel range, clock, cargo [M]; the navigation's limit can differ from the signs (a known complaint, not a bug per a player thread) | [S] threads | built: our own instrument cluster, mini map (heading up, route chevrons), job / cargo panel, distance chip; open: the speed limit sign (no limit data), cruise control (not built), the fuel range |
| Mini map | [M] | built (restyled tonight) |

## 6. Controls (ETS2 defaults, from the wiki Controls page) against ours
Camera 1 / 2; lights L (modes), K high beam, F hazards, O warning lights, J light signal; indicators [ and ]; wipers P; horn H, pneumatic horn N; handbrake Space; engine start / stop E; gear up Shift, gear down Alt; engine brake B; cruise control C; retarder ; and '; world map M; dashboard display mode I [S]. Ours: see `Docs/DRIVING.md` (clutch Q, gears Left Shift / Left Ctrl, exhaust brake J, start E held, lights F / K, indicators Z / X, hazards V, wipers N reserved).

## 7. Gap list (what the producer notices first), status
1. **Cab needles vs the sim numbers, dial numerals day and night, the needle sign and pivots** - built, UNCHECKED in a picture: first job when the editor slot is free (film with `claude_temp/out/cockpit_look_args.json` and a driving script at three speeds).
2. **Lamps on the cab's own dash** (indicators, handbrake, engine, low air, high beam, diff lock): open; this session can drive them only if the model has emissive lamp parts or a lamp texture mask (vehicles session); as a first step the cab chip now carries the indicator arrows (the red lamps stay in the lamp strip).
3. **Wipers, headlight lamps, indicators on the truck**: parked (no model parts, no emissive materials).
4. **Speed limit sign, cruise control**: open (needs limit data on the roads; cruise control is a physics-core item).
5. **Mirror adjustment, wide-angle mirror, seat / eye adjustment**: open.
6. **Damage and oil lamps, coolant and oil needles**: open (no data in the sim).
7. **A zoomed inspection of the cab** (z-fighting on the dash, glass, props, shadows on the dash, the hub text): open, needs the editor slot; the dash cleanup and the glass recipe are with the vehicles session.

## Sources
- Wiki Controls (ETS2): https://trucksimulator.wiki.gg/wiki/Controls/Euro_Truck_Simulator_2
- Wiki patch notes 1.15 (interior camera motion, dashboard computer backlight): https://trucksimulator.wiki.gg/wiki/Patch_Notes/Euro_Truck_Simulator_2/Update_1.15
- Wiki Graphics Options (mirror scaling): https://trucksimulator.wiki.gg/wiki/Graphics_Options
- SCS forum, moving the camera / head in the cabin: https://forum.scssoft.com/viewtopic.php?t=293731 and https://forum.scssoft.com/viewtopic.php?t=101933
- SCS forum, seat setup (an ATS thread: `head_offset` example values): https://forum.scssoft.com/viewtopic.php?t=287276
- A sim-racing FOV guide (35-180 degrees horizontal): https://simracingcockpit.gg/fov-calculator/
- A camera mod's changelog (look-left angles 30 / 80 degrees): https://steamcommunity.com/sharedfiles/filedetails/changelog/3003629942
- Logitech G, ETS2 wheel settings: https://www.logitechg.com/en-ae/discover/learn/ets2-rs50-wheel-settings
- Steam discussions on steering animation range and on speed limit signs vs navigation (several threads under https://steamcommunity.com/app/227300/discussions/).
