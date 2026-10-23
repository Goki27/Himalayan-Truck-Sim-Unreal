# Realism rules and the register of known fakes (producer order 2026-10-23 21:00)

Producer: "pick the best solution, don't mess up the graphics and the user experience, don't ruin the mood by making something fake", "we want the realistic behaviour", "graphics also, behaviour, graphics, all these things". The rule holds for every system: graphics, behaviour, sound, UI.

## The rules
1. **Nothing the player can see, hear or feel may be a visible fake.** No cars through cars, no pop-in, no teleport, no billboards or painted shadows where the player can look closely, no fog or darkness that only hides a seam, no arcade grip, no rubber-banding.
2. **Cost is paid where the player cannot tell:** beyond sight distance, out of sight, with the same code in every tier, with cross-faded LODs, with worker threads, instancing and caches. Never by removing a near feature.
3. **Quality levels (Low to Epic) scale counts, radii, resolution and update rates of far things.** They never change the behaviour of what is near. Epic is the look we show on Steam.
4. **A known shortcut is written in the register below** with how it shows, who owns it and the plan; a shortcut that nobody listed is a bug when found.
5. **Reference bar** (standing): ETS2 / SnowRunner for driving feel and world scale, The Bus (rainy, wet roads, RTX look) for the visual mood, real Uttarakhand photographs for places; every phase is compared in `Docs/Benchmarks`.

## Register of known fakes and shortcuts (2026-10-23 evening; owner = session that fixes it)
### Graphics
| # | What | How it shows | Plan | Owner |
|---|---|---|---|---|
| G1 | Fork slab: two arms at a small angle with opposite grades make a steep wedge (152 forks) | the pale slab with the orange hem at game (4826, -845) | fork opening in plan (legs leave the node apart), pad-cut change for stacked legs (I116) | roads |
| G2 | Pad twist at hairpin junctions (cross slope 7-13 % across the track at node 242) | truck on 2 of 6 wheels, stops | new pad cut for stacked legs, detector N42 exists | roads |
| G3 | Skirt material reads as rusted metal (orange) | hem under pads and slabs | real rock / retaining-wall material | materials |
| G4 | Stretched rock texture on steep carved slopes | smeared streaks beside tunnel portals | triplanar / slope-aware landscape material | landscape |
| G5 | Lakes that fail to triangulate (LK_Lake_314 and others in the editor log) | missing water surfaces | fix the spline loops in the lake builder | water |
| G6 | Tunnel faults: SH30 tube over a river valley, terrain lump at the NH109K 323 m portal | floating tube, lump in the lane | tunnel planner checks on open ground | roads |
| G7 | No weather: no rain, snow, fog, wet roads, wipers | dry, always the same light | weather and sky pack (Docs/ASSET_GAPS.md #2) plus wet-road material | environment |
| G8 | Mirrors are plain meshes, no reflection; no headlights, indicators, hazards or wipers | dead cab | model lamp and wiper parts, mirror capture with a cost budget | driving |
| G9 | Traffic vehicles: single meshes, wheels fixed, some 500k-1M triangles, European / Western look, maker logos in textures | not Indian, cannot turn wheels | Vehicle Variety Pack for now, Indian lorry / bus / scooter from the shopping list | assets, traffic |
| G10 | No tyre tracks, dust, mud, brake smoke | clean wheels | Docs/ASSET_GAPS.md #11, #12 | driving |
| G11 | World is compressed 1:19 in plan, 1:10 in height (a deliberate trade for a playable map) | hairpins squeezed, real widths kept; bends under 9 m radius | bend opener to the class radius (in progress), keep real widths | roads |

### Behaviour
| # | What | How it shows | Plan | Owner |
|---|---|---|---|---|
| B1 | Surface grip is the same everywhere (mu 1) | wet, gravel and snow feel like dry asphalt | surface from the road material, wetness from weather | driving |
| B2 | Brake heat scale is 1 in the game | no fade on normal descents although the model fades at higher scales | producer decides; low-gear advice and temperature warning first | driving |
| B3 | Traffic is not in the game yet; the offline core had an in-view phantom pass-through | would be a visible fake | replaced by a real back-out manoeuvre (traffic rule 1) | traffic |
| B4 | Truck cannot pass 81 % of the bends under 9 m radius in the lane drive | stops, off the road | bend radius fix, reverse-and-fill for the autopilot | roads, driving |

### Sound
| # | What | Plan | Owner |
|---|---|---|---|
| S1 | Engine is four crossfaded recorded loops by rpm and load, not synthesis | acceptable; MotoSynth / AudioMotorSim are installed to try later | driving |
| S2 | Missing: tyre roll by surface, wind, exhaust brake, indicator tick, brake squeal by speed (first version wired) | Docs/ASSET_GAPS.md #1, #4 | driving, assets |

When a row is fixed, move it to the end of this file with the date and the proof (picture or number).
