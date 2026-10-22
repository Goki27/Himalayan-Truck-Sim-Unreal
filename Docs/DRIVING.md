# Driving - the first drivable truck (2026-10-22)

The KrAZ-250 flatbed drives on the roads of the Kumaon / Uttarakhand map in the editor: press **Play** (the map's game mode is `HtsDriveGameMode`).
The truck is put down on the state road west of Haldwani (game metres 516 / 4197, heading -176 degrees); it waits, frozen, until the ground under it has streamed in, then sits down on its springs.

## Controls
| key | action |
|---|---|
| W / Up, gamepad right trigger | throttle (the parking brake comes off) |
| S / Down, gamepad left trigger | service brake; held at a stop the automatic box selects reverse and the pedals swap |
| A / D / arrows, gamepad left stick | steering (full lock at walking pace, a third of it at 20 m/s) |
| Space | parking brake on / off |
| R | reverse / forward when stopped |
| T | automatic / manual box; E / Q shift up / down |
| Left Shift | exhaust brake |
| C | camera: chase / driver's eye |
| Backspace, gamepad Y | stand the truck upright on the spot |

## What is where
- `Source/HimalayanTruckSim/Vehicle/HtsVehicleSim.*` - the physics (wheel traces, springs, tyres, drivetrain), stepped on the Chaos physics thread every substep. `HtsVehicleSpec.*` holds every tuning number (`MakeKraz250` is the first truck).
- `HtsTruckPawn.*` - the pawn: a tiny simulating box at the vehicle origin with the collision boxes welded to it, the KrAZ body and six wheels (tyres follow the sim: compression, steering, spin), a spring-arm chase camera and the driver's eye (`Loc_CamEye` of the rig report), polled keyboard / gamepad input, the hands-free test script. It waits for the ground (a trace under it) before the physics starts, and keeps the body awake (a sleeping body is not stepped).
- `HtsDriveGameMode.*` - the spawn spot (`Data/Generated/ue_drive_args.json`: `x`, `y` in game metres, `yaw`, `cargo` in tonnes) and the HUD (speed, gear, rpm, grade, wheels on the ground, keys).
- Art: `/Game/HimalayanTruckSim/Vehicles/Kraz250/` (FBX of the Unity game, imported as separate static meshes: Body and Tyre_FL .. Tyre_RR; the art faces +Y with its left side at +X, the pawn turns it by -90 degrees).

## Hands-free test drive (no keyboard)
Put `"script": [[t, throttle, brake, steer], ...]`, `"log": "<file>"` and optionally `"shots": [seconds, ...]` into `Data/Generated/ue_drive_args.json` and press Play (`Tools/kumaon/ue_run.py` with `LevelEditorSubsystem.editor_request_begin_play()`): the pawn drives the script, writes a line every 0.5 s (position, attitude, speed, rpm, gear, wheels on the ground, load and compression of every wheel) and saves the game view as a picture at the shot times (Saved/Screenshots/WindowsEditor). **Remove the `script` key afterwards**, or every Play is a scripted drive.

## First numbers (road 270463, unladen 12.7 t)
Full throttle: 11 km/h after 2.5 s, 21 km/h after 5.5 s, 33 km/h after 10 s (9-speed box, 0.6 s shifts); a turn at 33 km/h with 0.35 steer gives 17 degrees of yaw per second; braking at 0.5 stops 9 m/s in 3 s. The wheels stay on the ground (6 / 6) on the road; off the road on a cross slope the body rolls 10-15 degrees (the anti-roll bars are not tuned yet).

## Open
- ride on the "poor" roads (potholes) was rough (a wheel was one ray, it fell into every hole): since 2026-10-22 every wheel takes the mean of three rays along its 0.6 m contact patch (`HtsVehicleSim.cpp`, `Foot`); the dampers and bump stops still want tuning once the autopilot has measured the new ride (jolt count on the same route); engine sound, steering wheel and gauges, trailers, the Magirus and the dump / mixer / tanker variants, a menu to choose truck and cargo.
- the gearbox is the first simple port of the Unity logic; the start of a 14 t load on a slope has not been tried.

## Autopilot drive-through (road QA by driving, 2026-10-22)
`"route": [[x, y], ...]` (game metres), `"route_speed"` (m/s, default 9), `"route_max_s"` and `"log": "<file>"` in `Data/Generated/ue_drive_args.json` make the truck drive the route by itself (pure pursuit on a point 6-26 m ahead, speed slowed for bends at about 2.2 m/s2 sideways and at the end) and write one `TRACK` line every 5 s and an `ANOM` line (one per kind and 4 s) for: `jolt` (vertical acceleration over 14 m/s2), `airborne` (3 or fewer of 6 wheels on the ground for 0.35 s), `roll` (over 9 degrees), `pitch` (over 16 degrees), `stuck` (under 0.35 m/s for 5 s while the target is over 2 m/s), `offroad` (7 m from the route for 3 s), `fall` (no wheel on the ground for 1.5 s); after stuck / offroad / fall the truck is put back on the route 10-15 m ahead. `SUMMARY` closes the log. `scratch/make_route.py <net_prepared.json> <out.json> <x> <y> <length> [max class] [speed] [log]` builds a route along the real roads through the junctions (the arm that continues the heading best). Copy the result over the args file, start Play (`ue_pie_start.py`), read the log, stop Play (`ue_pie_stop.py`) and **put the default args back** (`scratch/ue_drive_args_default.json`).

First result (uk32 roads, 3.1 km from the state road west of Haldwani): 454 s, three stuck places (NH 109 at 31-34 % grade, s 1715-1790; a 3.6 m radius hairpin on NH 109E, s 1959), one off-road moment at a junction slab (s 735), jolts of 15-18 m/s2 on two class 3 roads; nothing on the SH 41 stretch (lateral error under 1 m, 6 / 6 wheels).

## Hill climbing (2026-10-22, from the autopilot drive)
The first two drives stopped at the same places on NH 109 (31-34 % grade, a 3.6 m radius hairpin). A standing start on the 30 % stretch showed why: the drive torque was shared EQUALLY by the four driven wheels, and on that stretch (7 degrees of roll) two of them carried 1-8 kN - their share was thrown away. Now the torque is shared by grip (`GripSumDriven` in `HtsVehicleSim.cpp`, a locked differential as off-road trucks have it); the automatic box keeps 25 % more pull in reserve before it upshifts and may downshift 0.7 s after a shift (was 1.5 s). The road side: `RelaxGrades` (plugin, I86) presses stretches over 22 % down to 20 %. A 12.7 t truck on a 30 % climb with 7 degrees of cross slope is at the edge of what the tyre model allows (traction about 66 kN against 45 kN of resistance and the lateral force); test with `scratch/run_route_test.sh`.

## Vehicle catalogue (2026-10-22)
The pawn now builds itself from a vehicle def (`Vehicle/HtsVehicleDef.*`, `UHtsVehicleDef` + `UHtsVehicleCatalogue`), not from hard-wired KrAZ meshes: body, tyres, parts, cameras, art yaw and the spec come from the def; `"vehicle": "<id>"` in `Data/Generated/ue_drive_args.json` picks one (default `heavy_kraz250`). Seven rigged trucks (Yak flatbed / tipper / tanker / cement / mixer, Markhor tipper, Monal tractor) and fifteen traffic vehicles (cars, vans, auto-rickshaw, bike) are in the project: list, sizes, open issues in `Docs/VEHICLE_CATALOGUE.md`; pictures in `Docs/Benchmarks/2026-10-22_vehicles/` (`raw_trucks`, `raw_indian`, `drive`). Source of the data: `Tools/vehicles/build_vehicle_data.py` (Unity rig reports + TruckSpec + catalog -> `Data/Vehicles/catalogue.json`), assets made by `Tools/vehicles/ue_make_vehicle_assets.py` (editor), meshes repaired by `Tools/vehicles/ue_fix_uv_sets.py` (the Unity export had three UV sets per mesh; the cab sampled a corner of its texture and came out charcoal instead of cream), showroom map `Maps/Showroom`.

## Reference study and plan (2026-10-22)
`Docs/Research/DRIVING_PLUGINS.md` (raw notes in `Docs/Research/driving_raw/`): references KinetiForge (structure, per-wheel state, implicit clutch / LSD, relaxation), Jolt vehicles (implicit engine - clutch - differential - wheel solve, gearbox timers), Chrono TMeasy truck tyre + aligning torque + hitch; feel from ETS2 / SnowRunner / BeamNG. Decision: extend `HtsVehicleSim`, rebuilt as a plain-C++ core (`Vehicle/Core/`, tests in `Tests/VehicleCore/`, run `Tests/VehicleCore/run_tests.bat`) with the Unreal glue on top. Defect found first: the KrAZ spec's centre of gravity put 53 % of the empty weight on the steer axle (intended 36 %), starving the drive tandem on climbs; the catalogue data computes it from the front-axle share.
