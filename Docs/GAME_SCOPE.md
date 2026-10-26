# Game scope: everything the finished game needs, with today's state (2026-10-23 evening)

Written after the producer's note "you forget a lot of things: fuel, job market, main menu and a lot of other things". State words: **done**, **partial** (something exists, not finished), **open** (nothing yet), **later** (planned after the truck game). Design source: `GAME_DESIGN.md` (pillars: realism, best optimisation, toughest hills). Differentiators D1-D11 and table stakes T1-T8: `Research/PLAYER_WANTS_TRUCK_SIMS.md`. Open work of the road side: `NEXT_STEPS.md`, known fakes: `REALISM.md`.

## 1. Menus and game flow
| Item | State |
|---|---|
| Main menu: new game, continue, load, settings, credits, quit | partial (built 2026-10-26, pictures checked, not yet played (`UI_SYSTEM.md`); load = one career) |
| Career choice (truck / bus) and the start-area world map with 3 pins | partial (world map screen and unlock rules exist, `WORLD_MAP.md`) |
| Profiles, save slots, autosave that never loses progress (T2) | partial (atomic saves with two backups done; one career, no slots yet) |
| Pause menu (resume, restart, give the job up, settings, map, menu) | partial (built 2026-10-26, pictures checked, not yet played (`UI_SYSTEM.md`); the HUD still draws its own pause text) |
| Settings: graphics presets Low to Epic, resolution, upscaling and AA (T5), audio, controls and remapping (T3), language, accessibility (colour-blind, text size, subtitles), HUD options (T4) | partial (graphics, audio, controls rebinding, gameplay, access, language in Hindi + English: built 2026-10-26, pictures checked, not yet played (`UI_SYSTEM.md`); pawn keys, audio buses, colour-blind filter not yet applied) |
| Loading screens with tips, tutorial / driving school, assist presets (T7) | partial (loading screen with tips done; tutorial and assist presets open) |
| Credits and licences screen | partial (built 2026-10-26, pictures checked, not yet played (`UI_SYSTEM.md`)) |
| Photo mode, statistics, achievements | later |
| Recovery: stand upright (done), tow / reset to road with a cost, game over rules | partial |

## 2. Jobs, money and economy
| Item | State |
|---|---|
| Job market / freight board: cargo types, distance paid in real km, deadlines, urgency, fragile and hazardous cargo | partial (19 cargo, 22 places, 231 measured routes, board with filter and sort, deadlines, urgent; built 2026-10-26, pictures checked, not yet played (`UI_SYSTEM.md`)) |
| Company contracts, reputation, licence classes, XP | partial (company jobs pay 30 %, own-truck jobs pay all; reputation and licence 1 to 3 feed the world map unlocks; all numbers are placeholders) |
| Money: earnings, expenses, receipts, delivery summary screen | partial (ledger, statement screen, garage money page; built 2026-10-26, pictures checked, not yet played (`UI_SYSTEM.md`)) |
| **Fuel**: tank, consumption by load and grade, fuel stations and prices, refuelling, running dry | partial (burn from real distance and climb, 12 pumps with prices, fuel screen, warnings; running dry only warns, no tow) |
| Tolls (cash lane, FASTag), fines (speeding, overload), checkposts, weighbridge | open (road furniture partly planned) |
| Insurance, repair bills, wages, loans | open |
| Truck shop (7 trucks), buying your own truck, trade-in, tuning and parts, garage / depot | partial (buy with licence and money checks, garage screen; the driven vehicle is still the one the pawn builds) |
| Cargo: loading and unloading, weight, securing, shifting, damage | open |
| Trailers: coupling, trailer brakes, off-tracking, reversing | open |
| Fair incident system: closures with a way round, explained penalties (D8) | open |

## 3. Truck simulation
| Item | State |
|---|---|
| Engine, gearbox (auto / manual), slip driveline, hill-start hold, diff locks, traction control, exhaust brake, brake heat and fade, parking brake, horn | done (core), editor try-out open |
| Descent aids: low-gear advice, brake temperature warning; the heat scale in play is 1 | open (producer's call on the scale) |
| Tyres: wear, puncture, spare, puncture shop; surfaces and wetness (grip is mu 1 everywhere today) | open |
| Engine overheating, wear, service intervals, breakdowns | open |
| Damage model and repair places | open |
| Lights: headlights, high beam, indicators, hazards, fog; wipers; working mirrors; switches | open (keys reserved, need modelled parts) |
| Cab: look-around, cockpit camera, gauges | done (look-around and gauges), seat adjustment parked |
| Radio / music in the cab | open |
| GPS, route line, minimap, ETA | open |
| Fatigue and rest, sleeping to skip time, time of day, night driving | open |
| Cruise control and speed limiter | open |
| Snow chains and snow handling | open |
| Wheel, pedals, force feedback, gamepad parity | partial (keyboard and gamepad mapped, wheel open) |
| Fords: depth, drag, engine stall | open |
| Reversing out of hairpins, shunting aid for the autopilot | open |

## 4. World
| Item | State |
|---|---|
| Roads, bridges, tunnels, junctions (Uttarakhand, 1,590 km) | mostly done, open items in `NEXT_STEPS.md` |
| Tough roads: real hairpins, natural cliffs, hero-route gaps, narrow roads with passing places | open |
| Towns, villages, 47,000 houses, walls, terraces | done (first version), roadside life open |
| Roadside places: dhabas, shrines, fuel pumps, puncture shops, bus stands, toll plazas, checkposts, weighbridges, parking | open (D4) |
| Landmarks (Kainchi Dham, temples) | partial |
| Signs and gantries | partial (placed on the morning network, to be regenerated in C++) |
| Vegetation and rocks | done (first version), deodar and Himalayan species open |
| Water: rivers, lakes (some lakes fail to triangulate), fords | partial |
| Weather and seasons: rain, snow, fog, wet roads, landslides with a way round (D2) | open |
| Day / night cycle and lighting look (The Bus mood) | partial |
| Events: landslide, army convoy, procession, cattle on the road, fog, closure | open |
| Ambient life: pedestrians, animals, monkeys, school children | open |
| Distant snow peaks, skyline | open |
| Other maps: Himachal, Ladakh, Nepal-west | data built offline, level build open |

## 5. Traffic
| Item | State |
|---|---|
| Core (driver, meetings on single lanes, junctions, spawn planner, governor, closures, gates, convoy) | done offline, 289 tests |
| Engine module and docked tab, first cars on the hero road | in progress tonight |
| Cost plan: profile, decision rate, worker threads, instancing, limiter, performance gate | open |
| Signals, towns, roundabouts, buses with stops, toll plaza queues | open |
| Indian vehicle set (lorry, bus, scooter, e-rickshaw, tractor) | open (shopping list `ASSET_GAPS.md`) |

## 6. Bus career (later)
Passengers, stops and stands, timetables, fares, comfort on hairpins (D6), bus vehicle and interior, ticketing. State: later.

## 7. Audio
| Item | State |
|---|---|
| Engine layers, start / stall, shift clunk and grind, brake squeal, horns, air, beeper | done (wired), listening try-out open |
| Tyre roll by surface, wind, exhaust brake, indicator tick | open |
| Ambience (birds, rivers, wind, villages), tunnel reverb and echo | open |
| Music: menu, radio stations | open |
| UI sounds, dispatcher voice or messages | open |

## 8. UI
| Item | State |
|---|---|
| Driving HUD (speed, gear, rpm, grade, wheels, help) | partial (developer HUD; the real HUD shows money, ETA, damage, fuel) |
| Configurable HUD that never hides money, ETA or damage (T4) | open |
| Job board, shop, map, notification and tutorial screens | partial (job board, prep, fuel stop, delivery, garage, notifications built; tutorial open) |
| Hindi and Devanagari from day one (D11) | partial (every screen in Hindi and English, Devanagari fonts and digits; the Hindi needs a native review) |

## 9. Quality, performance, tech
Low to Epic presets with Low on 4-6 GB VRAM (D9), stutter-free streaming, a benchmark per phase against ETS2 / SnowRunner, memory and save integrity, crash and GPU-hang handling, internal test tools kept out of builds (guard exists), automated tests and gates, controller and wheel compatibility, accessibility options, a real player build and installer (never started, only when asked). State: partial.

## 10. Engineering
Python to C++ (56 editor scripts, sign generator, data-step stages, forest / rock / biome builders), editor automation in C++, documentation, commits and pushes. State: in progress, plan in `NEXT_STEPS.md` section D.

## 11. Release
Steam page and capsule art, trailer (about 12 December), social glimpses (one hook and 1-2 pictures per post), price pledge (D10: honest, complete pricing), EULA and privacy text, age rating, licence and credit check (Epic vehicle pack, Pixabay and ElevenLabs sounds, fonts), press kit, feedback channel. State: open.
