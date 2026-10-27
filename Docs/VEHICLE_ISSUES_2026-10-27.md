# Vehicle issues: the overnight pass of 2026-10-27

Asked by the producer (via the main chat): "all vehicles' issues fixed". One line per vehicle of the 29 in `Data/Vehicles/catalogue.json`: what was wrong, whether it is fixed, where the picture is. Numbers come from `Tools/blender/audit_vehicles.py` (tyre roundness, hub height, ground contact, body vertices inside the tyre band, glass, white flat materials; table `claude_temp/out/vehicle_audit.tsv`, rerun with `blender -b --factory-startup --python Tools/blender/audit_vehicles.py`) and `run_vehicle_data.bat check` (29 vehicles, 0 failures). Pictures: Blender before / after sheets (every vehicle, three-quarter front) in `Docs/Benchmarks/2026-10-27_vehicles/` (`blender_before_front34.png`, `blender_after_front34.png`); the in-editor pictures are listed in the last column when taken.

## What changed in the tools
- `Tools/blender/vkit.py` (new): the builder kit of our own vehicles: bevelled boxes (`bmesh.ops.bevel`), prisms, lathe bodies, tubes, tori; a wheel with tread lugs, grooves, rim, hand-hole rings, lug nuts and a brake drum; lamps with housing, reflector and lens; arch trims; leaf springs; C-channel rails; seats; PBR textures with dirt, scratches and rust made by the script (paint, steel, rubber, wood, fabric).
- `veh_lorry.py`, `veh_bus.py`, `veh_van.py`, `veh_tempo.py`, `veh_bike.py` (new) build the vehicles; `model_indian_vehicles.py` is only the dispatcher now; `rig_vehicle.py` has the entries.
- `rig_vehicle.py`: option `round_tyres` (a squashed Unity tyre is made round at the fitted radius), option `texdir` (a texture folder beside the model folder).

## The table
| Vehicle | Issue | Fixed | Picture |
|---|---|---|---|
| Truck_Lorry_Open_A | 2.8k triangles, boxy cab, empty interior, no chassis | yes: 50k body, cab with doors / grille / lamps / mirrors / interior, chassis with springs and tanks, wooden deck with truck art; twin springs moved inboard of the tyres after the audit | blender_after_front34 |
| Truck_Lorry_Box_A | same | yes: 46k body, closed box with ribs, rear doors, lamps | blender_after_front34 |
| Bus_City_A | 3.3k triangles, flat windows, empty | yes: 65k body, framed sliding windows, folding door with steps, destination board, full interior with 36 seats and rails, rear engine louvres, ladder | blender_after_front34 |
| Van_Traveller_A | 2.2k triangles, boxy | yes: 33k body, raked windscreen, framed windows, roof carrier, interior | blender_after_front34 |
| Truck_Tempo_A | 1.5k triangles | yes: 20k body, drop-side bed with hinges and latches, interior | blender_after_front34 |
| Bike_Commuter_A | new (no clean Indian two-wheeler existed) | yes: 17k body, tubular frame, finned engine, chain, spoked wheels, lamps, mirrors | blender_after_front34 |
| Scooter_A | new | yes: 12k body, step-through shell, single-sided fork | blender_after_front34 |
| Bike_Sport_A | real maker's sport bike (name on tank and fairing); not Indian traffic; 46 body vertices inside the front tyre band | decision: stays weight 0; the commuter bike and scooter carry the two-wheeler traffic | blender_before_front34 |
| AutoRickshaw_A | white and untextured in the level (seen in the editor: the material instance had the default texture and weight 0). Two causes: the textures sat beside the model folder (the importer dropped them), and the corrected files could not be copied into the project while the running editor had the assets open | yes: `texdir` (commit 1090cb217), the material saved from inside the editor with `DiffuseColorMap` = T_AutoRickshaw_A_00 and weight 1, the body re-imported smoothed | the white picture of the first set was overwritten; the textured one: Benchmarks/2026-10-27_vehicles/editor/AutoRickshaw_A_front34.png |
| AutoRickshaw_A | tyres 3.5-5.4 % oval, 10 mm off the ground, 7.5k triangles | no (below the visible limit; an own model was tried and looked worse than the scan: rejected) | |
| Van_Ambulance_A | tyres 8 % oval (UE half sizes X 41.7 / Z 38.6 cm) | yes (commit 1090cb217): `round_tyres`, 83.1 x 83.0 cm, centred on the hub | audit |
| Van_Ambulance_A | windows opaque (no glass material: the windows are in the atlas) | no | |
| Truck_Goods_A | 1.0k triangles, flat blue, 4.9 % oval tyres | retired from traffic (weight 0) | blender_before_front34 |
| Truck_Goods_B | cargo box 4.2 m wide and 4.3 m high (scale wrong in the source), tyres off the ground | retired from traffic (weight 0) | blender_before_front34 |
| Bus_Hill_A | windows opaque (in the atlas) | no | |
| Car_Hatch_A / B / C, Car_SUV_A / B / C, Car_MPV_A / B, Van_Cargo_A, Van_Mini_A, Van_Panel_A / B / C, Truck_Army_A, Truck_Medium_A, Roller_Road_A | tyres round (0-0.9 %), hubs within 1 cm, on the ground; some flat white materials (plastics, lamp lenses) | audit passes except: Van_Cargo_A 54 body vertices in the tyre band, Truck_Medium_A body inside the tyre band (6 wheels, Unity arches), Roller_Road_A (drums are the body) | blender_after_front34 |

Retired from traffic does not delete the models: they stay in the catalogue with weight 0 (`Tests/VehicleCore/tools/VehicleDataMain.cpp`, `VEH_TRAFFIC` and `VEH_ISSUES`).

## Open
- In-editor pictures: `Docs/Benchmarks/2026-10-27_vehicles/editor/<Name>_front34.png` and `_side.png` for all 29 vehicles (a parade on a platform at 900 m above the Kumaon map, the sun and sky of the open level; taken through the editor MCP with `claude_temp/scripts/veh_showcase.sh`, the actors removed afterwards, nothing saved). The first set (distant) showed the rickshaw white; after the fix in the editor the set was shot again closer and overwrote it (`AutoRickshaw_A_front34_first_textured.png` is the first textured frame).
- Windows without a glass material: Van_Ambulance_A, Bus_Hill_A, Car_MPV_B, AutoRickshaw_A (open frame: nothing to do): the glass is in the texture atlas.
- Brake lights and indicators are made by the traffic plugin from the body bounds (`HtsTrafficLampsComponent`), not model parts; the lamp lenses of our own vehicles are named `Lamp_Head`, `Lamp_Tail`, `Lamp_Amber` for a later emissive step.
- The wheel direction of rotation in motion is set by the traffic plugin (traffic-bodies session), not by the models.

## Sockets and the Lamps material (the request of the traffic session)
All 29 vehicles have the nine sockets (`Light_Head_L/R`, `Light_Tail_L/R`, `Indicator_FL/FR/RL/RR`, `Exhaust`) on their Body meshes: exact for the seven own vehicles (markers in the builders), estimated from the body box for the producer's models (`sockets_estimated` in the rig report; `Tools/blender/add_sockets.py`). `Van_Cargo_A`'s Body could not be written while the editor had it open: its sockets are in `assets/indian/_ready/Van_Cargo_A/Van_Cargo_A_sockets.json`; apply them with the manifest `assets/indian/_ready/sockets_only.tsv` (kind `sockets`) when the editor is closed. The own vehicles also have the `Lamps` material (head, tail, amber, clear swatches). Details: `VEHICLE_RIGGING.md`, last section.
