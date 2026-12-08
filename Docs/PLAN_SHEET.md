# Himalayan Truck Sim: production board

Updated 8 Dec 2026. One item open at a time: finished, you drive it, you say yes, then the next.

**Status:** ✅ accepted by you · 🟢 in the game, not signed off · 🟡 part built · ⬜ not started

## Milestones

| | Milestone | What it means | Where we are |
|---|---|---|---|
| **M1** | **One road, finished** (Almora - Ranikhet, 1:1) | Drive it for 30 minutes and nothing looks or acts fake | **open now** |
| M2 | Trailer | 60 to 90 s from real game footage; launch in the new year | plan and camera tool only |
| M3 | The wider map | Uttarakhand, then Himachal, Ladakh, Nepal | roads barely started |
| M4 | Release | Packaged game, store page, licences cleared | not started |

## NOW: trees on the whole corridor

| Step | State |
|---|---|
| New chir pine from your pictures | 🟢 |
| 3.57 million trees placed, 87,822 solid beside roads (counted in the saved map) | 🟢 |
| Trunks off every road, no branch in the truck space (checked on the positions) | 🟢 |
| Speed and pictures at four places | 🟢 |
| **You drive it and say what is wrong** | ⬜ |

## NEXT, in this order (change it as you like)

| # | Item | Finished means | I need from you |
|---|---|---|---|
| 2 | Your 5 models (house, shops, puncture shop, backhoe, hay stack) | Standing at real places, wet in rain, lit at night, speed measured | your look |
| 3 | Open driving bugs (list below) | Each one reproduced, fixed, driven | 20 minutes of play |
| 4 | Vehicles, one at a time | Hatchback first, then the bus, each in traffic | your look at each |
| 5 | Houses, walls and villages along the road | Ranikhet and Almora edges look lived in | Leonardo models |
| 6 | Sound pass | Engine, tyres, rain, horns | your ears |
| 7 | Trailer shot 1: dawn from the Almora road | Next to a real photo | your look |

## The whole game, area by area

| Area | Have | Missing | |
|---|---|---|---|
| Corridor roads | 1:1 from real data, bridges, walls, signs | 4 small seams (2 to 8 cm) | ✅ 1 Nov |
| Hills and ground | Grass, forest colour far away | Terraced fields, rock, rivers | 🟢 |
| Forest | Pine, broadleaf, deodar, spruce | Banj oak, buransh, lantana (your models) | 🟡 |
| Roadside | Tea stalls, shrines, shelters, crates, sacks | Houses, shop rows, power lines to check | 🟡 |
| Breaking things | 10 kinds break by hit energy; buildings and trees stand | Truck damage | 🟡 |
| Fuel stations | 4 real sites, night lights, price board | Refuel screen never run in game | 🟢 |
| Toll plaza | On the corridor, arms and rate board | your drive-through | 🟢 |
| Truck and cab | Physics, gears, air brakes, 7 views, mirrors | Headlights not final; air pressure to check | 🟢 |
| Traffic | Meeting, overtaking, junctions, rush hour | Two playtest cases open | 🟡 |
| Vehicles on the road | A mixed fleet drives | New models; all 53 files checked, 2 ready for your look | 🟡 |
| Weather and light | Rain, fog, snow, day and night | Overcast ground a bit bright | 🟢 |
| Sound | Engine, rain, tyres, wind, menu music | Your judgement | 🟢 |
| Jobs and career | 3 places, accept, deliver, pay | More places; abandon job never run | 🟡 |
| Menus and job map | New menu, 3D job map, settings, pause | My Truck and Driver screens | 🟢 |
| Story and voice | 42 voice lines, story player (off by default) | Switched on and tested | 🟡 |
| People and animals | models for monkey, mule, goat | Everything in the game | ⬜ |
| Wider map | region button part built | Almost all of it | ⬜ |

## Open bugs (from play and tests)

| Bug | Seen |
|---|---|
| Downhill SUV stops nose to nose (not reproduced in tests) | 16 Nov |
| "No room to pass" on a 6 m straight | 7 Dec |
| Chase camera can sit inside a traffic vehicle | 6 Dec |
| Blue water-like plane with floating boxes from the Almora start | 6 Dec |
| Headlights look like a spotlight | open since Oct |
| Stutters on the highway: 1 frame in 10 takes 25 to 30 ms (parked truck) | 8 Dec |

## Optimisation: part of "finished", for every item

**Rules:** measure before and after, same place and camera, one change at a time. Never lower Lumen, ray tracing, shadows or Nanite to gain speed.

| Trees: what keeps them cheap | |
|---|---|
| Near / mid / far versions of the pine | 8,460 / 690 / 268 triangles |
| Fewer trees far from roads | all within 150 m, 1 in 4 to 600 m, 1 in 8 beyond |
| Not drawn past | 2.8 km |
| Solid only beside roads | 87,822 of 3.57 million |

| Scene (1080p, your laptop), 8 Dec | Target | Measured average |
|---|---|---|
| Hairpin above Kosi | 22 ms (45 fps) | 12.0 ms (trees hidden 11.0) |
| Highway | 17 ms (60 fps) | 14.6 ms (before the planting 12.5) |
| High ridge, long view | 17 ms | 12.9 ms |
| Toll approach | 17 ms | 11.8 ms |

| What the whole forest costs | Before | Now |
|---|---|---|
| Memory | 5.3 GB | 5.6 GB |
| Loading the map | 6.9 s | 7.9 s |
| Map on disk | 0.9 GB | 2.0 GB |

**Open:** short stutters (about 1 frame in 10 takes 25 to 30 ms) on the highway. The old map has them too, so not the trees. Cause not found.

## Waiting on you

1. Drive the trees and say what looks wrong.
2. Look at the hatchback and the state bus.
3. Say if this order is right.

## Parked

Ponytail from GitHub, skills for repeated work, your unfinished "point 3".
Older plan details: `Docs/_archive/PLAN_SHEET_2026-12-08_detail.md`.
