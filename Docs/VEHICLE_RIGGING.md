# Rigging the producer's Indian / local vehicles (2026-10-23 / 24)

The 15 vehicle models the producer put into `D:\HimalayanTruckSim_UE\assets\indian` are rigged for the traffic and drive systems by one headless Blender script. This note is the method, the convention, the per-car results and what is still open. The car list, nose, marks and options live in `CARS` at the top of the script.

## Run
```
blender.exe -b --factory-startup --python Tools/blender/rig_vehicle.py -- <Name> [<Name> ...] [--stage detect|rig] [--wheel-tris N]
```
`<Name>` is the generic in-game name of `Docs/Research/AssetOriginals/names.json` (Car_Hatch_B, Car_SUV_B, Van_Panel_A, ...). Output per car in `assets/indian/_ready/<Name>/`: `<Name>.fbx` (Body, Body__Lv1/2, Tyre_xx, Tyre_xx__Lv1/2), `textures/`, `<Name>_rig.json` (hubs, radius, width, runout, sizes, triangles, notes), `<Name>.blend`, `qa/*.png`. A separate Blender process is always used: never a window the producer has open. Blender's scripting is the one place Python is accepted (`Tools/blender`); nothing in it runs in the game or in a pipeline step. Helpers: `rig_inspect.py` (object tree of a source), `rig_materials.py` (materials with textures and face counts), `rig_region.py` (which parts sit in a box: logo hunting), `rig_wheel_test.py` (decimation recipes on one wheel).

Import: `scratch/make_cars_manifest.sh` writes `assets/indian/_ready/import_cars.tsv`, `scratch/run_import_cars.sh private|main` runs `-Task=ImportAssets` (destination `/Game/HimalayanTruckSim/Vehicles/Indian/<Name>`, textures capped 2048). The private copy (`HtsDevAssets`) imports without touching the main editor; the uassets are then copied into the main Content folder. The importer turns every material named `*_Glass_*` translucent (the FBX carries no scalar opacity).
Catalogue: copy the `<Name>_rig.json` to `Docs/Research/AssetOriginals/Rigged/<Name>.json`, run `Tests/VehicleCore/run_vehicle_data.bat catalogue` (and `doc`): the entries get body, LODs, `art_dir`, wheels with hubs, size, triangles, notes.

## Convention (the same as the trucks)
- Blender: Z up, nose +X, left = +Y. In the engine (X forward, Y right, Z up) left wheels are at -Y; the catalogue hubs are in that space. `art_yaw` 0.
- Ground at z 0 (every wheel stands on it: hub height = its radius, an axle that sat high in the source is lowered), origin on the ground at mid-wheelbase, centred on the axle midline, real length from `names.json`.
- Body + `Tyre_FL / FR / RL / RR` (`Tyre_F`, `Tyre_RL`, `Tyre_RR` for the rickshaw, `Tyre_F`, `Tyre_R` for the bike). A wheel mesh keeps its geometry at the hub and its pivot at the model origin after the import (checked in the importer log: the mesh centre equals the hub); the pawn offsets by `ArtHub` as for the trucks. Twin rear tyres (Crafter) are one wheel.
- Wheel hub = circle fit of the tyre's outer ring; the wheel is every face whose vertices all lie in the cylinder (radius x 1.03, width + 4 cm), which also cuts wheels that are fused with the body. Numeric check: the fitted rim centre against the hub is under 1 mm (a 200-triangle rickshaw wheel 3.5 mm); `qa/steer_spin34.png` and `steer_spin_top.png` show the front wheels steered 28 degrees with every wheel spun, `qa/body_only.png` the body without wheels (no stray wheel faces), `qa/wheel.png` one wheel close.
- LOD0 about 55k triangles (body 40k exterior + 6k interior + 4 wheels x 3000). LOD1 / LOD2 (10k / 3k) only where the source is a clean low-poly mesh (Alto Works): Blender's collapse shreds the layered shells of the others, they need engine LODs or Nanite (open).
- The interior is one dark material (visible through the glass only); glass materials are named `M_<Name>_Glass_xx`.

## Clean-up before the reduction
Hidden parts (ID renders from 14 directions: door mechanics, seals behind the skin, engine bay) are deleted; ground planes; parts and materials with logo / badge / emblem / plate / decal names and textures; hub caps; thin loose pieces on the centre line near the nose and the tail (letters, emblems); per car: parts by name (`drop`, `dropname`, `dropexact`) and marks cut by material and place (`cut`). Importer animations are cleared first (the Kia configurator GLBs animate wheels and doors: a rendered frame moved them).

## Source survey (2026-10-24, `--stage survey`: every ORIGINAL source opened headless, nothing prepared)
The earlier single-mesh traffic meshes came from our own preparation (`prepare_assets.py` joined everything); the sources keep their wheel parts. Producer files touched on 2026-10-23 and used: `2017 Suzuki Alto Works/01.fbx` (22:29) and `2026kiasportage_obj/01.fbx` (22:41) are his splits (wheels as objects), `Autorikshaw FBX.fbx` was re-saved by him at 22:47.

| car | source file | wheel parts found | split | hub empties | animation clips | how rigged |
|---|---|---|---|---|---|---|
| Car_Hatch_A | k10.zip: k10.fbx (604k tris) | roda, roda.001 to .003 (tyre + rim + disc each) | yes | wheel_rf_dummy (one parent of the four) | none | parts; marks cut by hand |
| Car_Hatch_B | `2017 Suzuki Alto Works/01.fbx` (the OBJ in the zip is one mesh) | `2017 Suzuki Alto Works.002` to `.005` (1,760 tris each) | yes in 01.fbx | none | none | parts |
| Car_Hatch_C | alto.zip: alto.fbx (634k) | wheel, wheel.001 to .003 | yes | wheel_rf_dummy | none | parts; marks cut by hand |
| Car_SUV_A | `2026kiasportage_obj/01.fbx` (the OBJ in the zip is one 688k mesh) | Front RIght, Rear right, Rear left, Front left (43k each) | yes in 01.fbx | none | none | parts; one stray vertex 178 units off removed |
| Car_SUV_B | Mexico_Seltos_PE_pc13.glb (500k, 415 meshes) | groups tire FL / FR / RL / RR: Tire_18inch_lowpol, disc brake, wheel parts, wheel logo (28 meshes) | yes | none | 7: Doors_Close / Open, Front_Wheel_Turn, Lights_On / Off, Mirrors_Fold, Turn_Signal | parts; logo parts dropped |
| Car_SUV_C | India_Sonet_pc2.glb (566k) | wheel_FL / FR / LR / RR, wheeldisc_L / R / rear, Tire_18inch_lowpol (28) | yes | Rear_Tire_Dummy | the same 7 | parts |
| Car_MPV_A | India_Carens_pc3.glb (521k) | wheel rear, wheel brake rear, Tire_02 / 004, wheel_Cap (29) | yes | none | the same 7 | parts; lettering part dropped |
| Car_MPV_B | kia_carnival.glb (537k) | 36 anonymous meshes (mi158 ...) plus tire 1 / tire 2 (the clip targets) | yes | none | 8: Doors_Open, Front_Wheel_Turn, Lights_DRL / HighBeam / LowBeam / Off / TurnSignal, Mirrors_Fold | parts; lettering part dropped |
| Van_Mini_A | suzuki_eeco glb (987k) | Rim front / Rim rear and Tyre front / Tyre Rear: ONE object per axle holding both wheels (rim 67k tris) | per axle, not per wheel | none | none | cut per wheel by cylinder; decimated unwelded |
| Van_Cargo_A | sucock.glb | one mesh of 158k tris, wheels are faces of the materials EXT_rim.007 / Tyre.007 | no | none | none | cut by hand (material + cylinder) |
| Van_Panel_A | ford_transit_l2h2.glb (274k) | 25 meshes: mesh_272 (tyres, Rubber_Tire), steel rims | yes | none | 4: All_Panels_Open, OpenDoors, OpenSide, OpenTailgate | parts; emblem dropped |
| Van_Panel_B | gmc_savana_2003.glb (187k) | 12: Tire, Aluminum rims | yes | none | 3: OpenBack, OpenDoors, OpenSide | parts; chrome lettering dropped |
| Van_Panel_C | crafter_custom.glb (1.0 M) | wheel_1_back, wheel_2_back (rear twin), wheel_front_tyre / rim / brakeDisk / bracketBrake (10) | yes | none | 7 door clips | parts; the twin tyres are one wheel; plate parts dropped |
| AutoRickshaw_A | Autorikshaw FBX.fbx (the producer's save, 4 objects, 8.1k) | Autorickshaw.001 / .002 / .004 (200 to 209 tris, unnamed) | yes | none | none | parts (welded to the body at the axles: taken by object) |
| Bike_Sport_A | hayab.fbx (29k, 72 nodes) | Wheel_F_pivot_rims / tyres, Wheel_B_pivot_rims / tyres (plus Motion blur copies, dropped) | yes | Wheel_F_pivot, Wheel_B_pivot (and Motion) | none | parts; glow planes dropped |

No source has a skin (armature) or a wheel-spin clip; the Kia clips are doors, lights, mirrors and a steering demonstration (Front_Wheel_Turn), nothing the traffic needs: the wheels are driven by the game. Check pictures per car: `assets/indian/_ready/<Name>/qa/` (side, steer_spin34, steer_spin_top, body_only, wheel, front, rear, lod1 / lod2 where made).

## Results (2026-10-24)
Size L x W x H m (with wheels), LOD0 triangles (body + wheels), materials, LOD1 / LOD2, largest wheel runout. Each rig report (`Docs/Research/AssetOriginals/Rigged/<Name>.json`) lists what was cut.

| car | size | tris | mat | LODs | runout |
|---|---|---|---|---|---|
| Car_Hatch_A (K10) | 3.53 x 1.83 x 1.48 | 57k | 14 | no | 0.3 mm |
| Car_Hatch_B (Alto Works) | 3.40 x 1.77 x 1.63 | 19k | 9 | yes | 0.02 mm |
| Car_Hatch_C (Alto 800) | 3.43 x 1.76 x 1.52 | 56k | 23 | no | 0.5 mm |
| Car_SUV_A (Sportage) | 4.66 x 2.16 x 1.73 | 55k | 18 | no | 0.6 mm |
| Car_SUV_B (Seltos) | 4.37 x 2.03 x 1.66 | 55k | 44 | no | 0.2 mm |
| Car_SUV_C (Sonet) | 3.99 x 1.96 x 1.65 | 55k | 36 | no | 0.07 mm |
| Car_MPV_A (Carens) | 4.54 x 2.02 x 1.73 | 54k | 38 | no | 0.06 mm |
| Car_MPV_B (Carnival) | 5.16 x 2.28 x 1.80 | 54k | 39 | no | 0.2 mm |
| Van_Mini_A (Eeco) | 3.68 x 1.78 x 1.77 | 58k | 12 | no | 0.2 mm |
| Van_Cargo_A (Carry) | 3.40 x 1.66 x 1.74 | 44k | 24 | no | 1.0 mm |
| Van_Panel_A (Transit) | 5.53 x 2.49 x 2.76 | 58k | 16 | no | 0.03 mm |
| Van_Panel_B (Savana) | 5.69 x 2.34 x 2.14 | 52k | 13 | no | 0.3 mm |
| Van_Panel_C (Crafter) | 5.99 x 1.94 x 2.14 | 57k | 40 | no | 0.2 mm |
| AutoRickshaw_A | 2.63 x 1.36 x 1.73 | 8k | 1 | yes | 3.5 mm |
| Bike_Sport_A (Hayabusa) | 2.19 x 0.83 x 1.19 | 25k | 5 | yes | 0.3 mm |

The widths include the mirrors. The Alto Works is a clean 20k source (its LODs are made); the Kia, Alto 800, K10 and Sportage meshes are layered shells.

## Open
- Marks inside the textures are not checked. Known: the Kia ambient-occlusion maps carry the baked shadow of the logo / lettering (a dark mark on the hood and tailgate of the Carens), the Hayabusa tank decals carry the maker name.
- Material counts: 9 to 46 per car (Kia models up to 46). An atlas bake would cut the draw calls.
- Glass: the FBX carries the opacity (0.28) and the engine import makes 38 of the 45 glass materials translucent; 7 small ones (lamp lenses, mirror glass of Carens, Seltos, Sonet, Transit, Savana) stay opaque. Not looked at in the editor.
- LOD1 / LOD2 for the heavy sources: engine LODs, or a remesh with re-projected UVs and materials.
- The Workbench QA shows an unwired map as the colour (pink tyres on the Eeco and the Transit); the FBX carries constant colours there (checked by re-importing it).
- The first five cars (Car_Hatch_A / B / C, Car_SUV_B / C) were imported before the final tool state; the main editor keeps their old uassets open, the newer ones wait in `scratch/cars_new` (`scratch/install_cars_new.sh` copies them when the editor is closed).

## Unity-era traffic rigs adopted (2026-10-26)
Eight traffic vehicles had been rigged in the Unity project (`assets/unity_import/vehicles/traffic_unity/<Type>/<Type>_rig.fbx`: Body, Body__Lv1/2, Tyre_xx, Tyre_xx__Lv1/2, in the Unity export frame). A first look (Blender renders, `claude_temp/out/vehicles/before`) found them unusable as delivered: every material is a default grey (the export kept no texture link: the textures are in the source packs), the bus body sits 0.6 m beside its wheels, every vehicle is yawed 0.5 to 1.2 degrees against its own axles, the Unity left / right names (`FL` = the right side of the Blender import) do not follow our rule, hubs are 1 to 26 mm off their radius, and the lengths are Unity's own (the ambulance 4.2 m for a 5.0 m model). `rig_vehicle.py` got an **adopt mode** (`prerig=True` entries in `CARS`, function `adopt`; the rest of the script is unchanged: the 15 earlier cars give the identical rig report when re-run, checked on Car_Hatch_B and AutoRickshaw_A):
- the world transforms are baked, the nose turned to +X (`nose` option, here `-Y` for all), the length set to the real one (`length`, measured again after the yaw fix), textures re-attached per material (`texmap`: image of the source pack, or a flat colour; glass-named materials get dark glass), `*.bmp` / `*.tga` / over-2048 textures saved as PNG of at most 2048 (`TEX_MAX`);
- wheels: the circle fit of each LOD0 tyre ring (hub, radius, width), named by position (`Tyre_FL/FR/ML/MR/RL/RR`, left = +Y; 6-wheel trucks got the middle pair), the **yaw** found from the line through each left / right hub pair is removed from the whole vehicle (body and wheels), axle pairs snapped, hub height = radius (the script stops with an error when a wheel is not on the ground: self-check), origin at mid-wheelbase on the axle midline, the body moved onto the axle midline (`centre_body`, the bus: 605 mm), the LOD meshes kept as delivered, windows found by texture alpha (`glass_from_alpha`), thin loose pieces on the nose / tail line removed;
- outputs and the QA renders are the same as for the cars (`assets/indian/_ready/<Name>/`), then catalogue / import as above. Numeric checks: `run_vehicle_data.bat check` (22 vehicles: wheel count of the role, hub height = radius within 2 mm, left wheels at -Y, length within 1 % of `names.json`, traffic kind and weight present; it fails when a rig report is edited, tried) and the importer log (wheel centre of every imported tyre equals the catalogue hub).

| name | Unity source | real length | wheels | tris LOD0 / LOD1 / LOD2 | notes |
|---|---|---|---|---|---|
| `Bus_Hill_A` | HillBus | 11.0 m | 4 | 7.9k / 2.5k / 0.5k (body 7,264) | body moved 605 mm onto the axles; yaw 0.47 deg removed; destination board "ALMORA", Uttarakhand-format plate made for the game; second livery `textures/livery_B_albedo.png` (same UVs) delivered next to it, not wired |
| `Van_Ambulance_A` | Ambulance | 5.0 m (was 4.2) | 4 | 2.4k | green cross texture; yaw 0.75 deg |
| `Truck_Army_A` | ArmyTruck | 6.7 m | 4 (twin rear = one wheel) | 36k | yaw 0.77 deg; canopy frame |
| `Truck_Medium_A` | MediumTruck | 6.9 m (was 7.2) | 6 | 80k | 3 axles; the wooden body is a flat brown, the other textures from the pack |
| `Truck_Goods_A` | GoodsTruck | 8.0 m | 4 | 1.0k | placeholder low-poly box lorry, flat blue; a filler for far traffic |
| `Truck_Goods_B` | GoodsTruck_Detailed | 8.0 m | 6 | 38k | cab-over tractor with a container body; 4.2 m wide with the mirror arms |
| `Roller_Road_A` | RoadRoller | 4.5 m | 2 (drums) | 17k | each drum is one part together with its yoke (the drum is not separable by its ring): spinning it turns the yoke too; hub = bounding box of the part |

Not delivered: **ArmyJeep** (an armoured fantasy vehicle with a gun turret, a dozer blade and a part floating 1.0 m beside it: not a road vehicle, no Indian jeep; the shared hill jeep stays a gap), the **five trailers** (Box136, DryVan32, Pup28, CarCarrier, Tanker11: European / US semi-trailers with the Unity trailer convention (kingpin, legs, lamps as empties); they belong to the artic coupling work of the driving session, batch B02), **GoodsTruck** is delivered but is a 1k-triangle placeholder.

## Open (2026-10-26)
- **Bike_Sport_A carries the maker name** (tank logo, fairing kanji and name, tail mark) in its textures: traffic weight set to 0 until the decals are removed or a commuter bike replaces it. A try at flooding the decal footprints in UV space failed (the footprints are the whole painted panels: black patches), the script was not kept.
- Bus: the doors are on the right side (the model is a right-hand-traffic bus); mirroring needs the destination board redrawn. Windows are painted dark in the texture (not translucent). Ambulance: same (no glass material, windows are texture).
- Traffic plugin: `HtsTrafficSubsystem.cpp` loads a fixed id list (the 15 cars). The new ids `traffic_bus_hill_a`, `traffic_van_ambulance_a`, `traffic_truck_army_a`, `traffic_truck_medium_a`, `traffic_truck_goods_a`, `traffic_truck_goods_b`, `traffic_roller_road_a` need adding there (or the list should read `traffic_weight > 0` from `catalogue.json`): not touched (traffic session). Wheel counts 6 and a roller with 2 drums go through the same part-vehicle actor.
- The vehicle defs (`DA_*`) are made by the editor tool `CreateVehicleAssets(Force, DryRun)` (`UHtsLevelTools`, C++, `Docs/LEVEL_TOOLS.md`; it replaces `Tools/vehicles/ue_make_vehicle_assets.py`, moved to `scratch/unused_from_repo` after the live run matched it): create-once, sets `TrafficWeight`, Force remakes the existing ones. Run the dry run first.
- Drivable: none of the new vehicles is `drivable` yet: that needs a `UHtsVehicleSpec` (axles, engine, gearbox of the real vehicle) and cockpit parts (steering wheel, mirrors, gauges) which the Unity rigs do not have. Sensible first candidates: `Truck_Medium_A`, `Truck_Goods_B`, `Bus_Hill_A`, `Truck_Army_A`. The cars stay `drivable = false`.
- Not looked at in the editor (the level, front / side / rear screenshots against the truck): needs the main editor (`Docs/ASSET_MIGRATION.md`).

## Modelled vehicles: Indian lorry, bus, minibus, tempo (2026-10-26)
The main chat asked for an Indian cargo lorry (open and box body), a city / hill bus, a minibus and a tempo. **Found in the producer's folders: none that is Indian** (`assets/indian` holds cars, vans, the rickshaw and the bike; the Unity set has the Scania-type hill bus (`Bus_Hill_A`, usable as a hill bus), a ZIL army lorry, a Praga 6x6 and two Western box / cab-over lorries; `D:\assetseuro` has the rejected Tata Signa with 914 triangles). The Carry-type `Van_Cargo_A` already covers a closed mini-tempo, the Crafter `Van_Panel_C` a Western minibus. So five vehicles were **modelled** by `Tools/blender/model_indian_vehicles.py` (boxes and side profiles extruded across the width, wheel wells cut with a boolean, bevelled; run through `rig_vehicle.py` `modelled()` = the same convention, LODs by decimation, QA renders, rig report, FBX as the cars):

| name | class size (real length) | wheels | tris LOD0 | notes |
|---|---|---|---|---|
| `Truck_Lorry_Open_A` | 6-wheel lorry, forward-control red cab, 9.0 m | 4 meshes: front pair, rear twin tyres as ONE mesh per side (0.62 m wide) | 104k (body 50k + wheels 9k each; rebuilt 2026-10-27, `veh_lorry.py`) | open body, truck-art side panels (generated 1024 x 256 texture: diamonds, rosettes, border bands), yellow trim, exhaust stack, fuel tanks |
| `Truck_Lorry_Box_A` | same chassis and cab, closed box, 9.0 m | same | 100k (body 46k; `veh_lorry.py`) | white box with an art band along the lower side |
| `Bus_City_A` | city / hill bus, 10.5 m, green / cream, door on the left | 4 (rear twin) | 119k (body 65k, interior with 36 seats; `veh_bus.py`) | side windows, windscreen, blank destination board, roof rack rails, wheel wells |
| `Van_Traveller_A` | Traveller-class minibus, 5.7 m | 4 | 64k (body 33k; `veh_van.py`) | white with a blue stripe, sliding door line on the left |
| `Truck_Tempo_A` | Ace-class cargo pickup (tempo), 3.8 m | 4 | 50k (body 20k; `veh_tempo.py`) | short cab, blue open bed |

No maker name, no plate text (plates are not modelled). Glass materials are named `*_Glass_*` (the import makes them translucent: checked in the importer report). Hub height = radius (script self-check), the imported tyre centres equal the catalogue hubs; the whole model is scaled to the real length by at most 6 % (bumpers and lamps stick out of the box layout), so the lorry's tyre radius is 0.509 m. Limits: boxy low-poly look, the interior is empty, no door handles / wipers, one LOD recipe (decimation of clean boxes: the tempo's LOD1 is 200 triangles). Traffic: open lorry 3.0, box lorry 2.0, city bus 2.5, minibus 2.0, tempo 3.0 (kinds truck / truck / bus / minibus / tempo).

## Lamp and exhaust sockets, the `Lamps` material (2026-10-27)
Asked by the traffic and exhaust-smoke sessions: every vehicle gets sockets with fixed names and its lamp lenses in one material slot named `Lamps`.
- Sockets: `Light_Head_L`, `Light_Head_R`, `Light_Tail_L`, `Light_Tail_R`, `Indicator_FL`, `Indicator_FR`, `Indicator_RL`, `Indicator_RR`, `Exhaust` (L = the vehicle's left = +Y in Blender). `Tools/blender/vsockets.py` computes them in `rig_vehicle.py` `emit()`: from the lamp materials of the body by their original names (head / tail / brake / indicator / amber / orange), from explicit markers when the builder has them (`vkit.lamp()` marks the lens of a head, tail or amber lamp, `vkit.socket()` marks the exhaust: a tiny box in a material `Socket_<Name>`, removed from the mesh afterwards), else from the body box (listed in the rig report as `sockets_estimated`). Written as `<Name>_sockets.json` beside the FBX (cm, y mirrored like the engine's import of the Body) and into the rig report (`sockets`, Blender metres).
- Import: `-Task=ImportAssets` adds the sockets of `<Name>_sockets.json` to the `Body` meshes (the report line says `N sockets`).
- `Lamps`: the lens faces of the Body meshes are moved into one material named `Lamps` (a four-swatch texture: head, tail, amber, clear; the name is kept by `save_textures`); the engine side makes it emissive by night and dull by day. Only models built or re-rigged with this version have it (the own lorries, bus, minibus, tempo, bike, scooter); the producer's cars keep their glass materials until they are re-rigged.
- A locked file: the running editor keeps every loaded asset of a vehicle open (`cp` fails with "Device or resource busy" and a failed copy is easy to miss in a long log): copy the uassets of a re-imported vehicle only while the editor is closed, or save the changed asset from inside the editor (MCP `save_assets`), as was done for `M_AutoRickshaw_A_00`.
