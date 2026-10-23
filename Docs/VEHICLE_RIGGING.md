# Rigging the producer's Indian / local vehicles (2026-10-23 / 24)

The 15 vehicle models the producer put into `D:\HimalayanTruckSim_UE\assets\indian` are rigged for the traffic and drive systems by one headless Blender script. This note is the method, the convention, the per-car results and what is still open. The car list, nose, marks and options live in `CARS` at the top of the script.

## Run
```
blender.exe -b --factory-startup --python Tools/blender/rig_vehicle.py -- <Name> [<Name> ...] [--stage detect|rig] [--wheel-tris N]
```
`<Name>` is the generic in-game name of `Data/Assets/Indian/names.json` (Car_Hatch_B, Car_SUV_B, Van_Panel_A, ...). Output per car in `assets/indian_rigged/<Name>/`: `<Name>.fbx` (Body, Body__Lv1/2, Tyre_xx, Tyre_xx__Lv1/2), `textures/`, `<Name>_rig.json` (hubs, radius, width, runout, sizes, triangles, notes), `<Name>.blend`, `qa/*.png`. A separate Blender process is always used: never a window the producer has open. Blender's scripting is the one place Python is accepted (`Tools/blender`); nothing in it runs in the game or in a pipeline step. Helpers: `rig_inspect.py` (object tree of a source), `rig_materials.py` (materials with textures and face counts), `rig_region.py` (which parts sit in a box: logo hunting), `rig_wheel_test.py` (decimation recipes on one wheel).

Import: `scratch/make_cars_manifest.sh` writes `assets/indian_rigged/import_cars.tsv`, `scratch/run_import_cars.sh private|main` runs `-Task=ImportAssets` (destination `/Game/HimalayanTruckSim/Vehicles/Indian/<Name>`, textures capped 2048). The private copy (`HtsDevAssets`) imports without touching the main editor; the uassets are then copied into the main Content folder. The importer turns every material named `*_Glass_*` translucent (the FBX carries no scalar opacity).
Catalogue: copy the `<Name>_rig.json` to `Data/Assets/Indian/Rigged/<Name>.json`, run `Tests/VehicleCore/run_vehicle_data.bat catalogue` (and `doc`): the entries get body, LODs, `art_dir`, wheels with hubs, size, triangles, notes.

## Convention (the same as the trucks)
- Blender: Z up, nose +X, left = +Y. In the engine (X forward, Y right, Z up) left wheels are at -Y; the catalogue hubs are in that space. `art_yaw` 0.
- Ground at z 0 (every wheel stands on it: hub height = its radius, an axle that sat high in the source is lowered), origin on the ground at mid-wheelbase, centred on the axle midline, real length from `names.json`.
- Body + `Tyre_FL / FR / RL / RR` (`Tyre_F`, `Tyre_RL`, `Tyre_RR` for the rickshaw, `Tyre_F`, `Tyre_R` for the bike). A wheel mesh keeps its geometry at the hub and its pivot at the model origin after the import (checked in the importer log: the mesh centre equals the hub); the pawn offsets by `ArtHub` as for the trucks. Twin rear tyres (Crafter) are one wheel.
- Wheel hub = circle fit of the tyre's outer ring; the wheel is every face whose vertices all lie in the cylinder (radius x 1.03, width + 4 cm), which also cuts wheels that are fused with the body. Numeric check: the fitted rim centre against the hub is under 1 mm (a 200-triangle rickshaw wheel 3.5 mm); `qa/steer_spin34.png` and `steer_spin_top.png` show the front wheels steered 28 degrees with every wheel spun, `qa/body_only.png` the body without wheels (no stray wheel faces), `qa/wheel.png` one wheel close.
- LOD0 about 55k triangles (body 40k exterior + 6k interior + 4 wheels x 3000). LOD1 / LOD2 (10k / 3k) only where the source is a clean low-poly mesh (Alto Works): Blender's collapse shreds the layered shells of the others, they need engine LODs or Nanite (open).
- The interior is one dark material (visible through the glass only); glass materials are named `M_<Name>_Glass_xx`.

## Clean-up before the reduction
Hidden parts (ID renders from 14 directions: door mechanics, seals behind the skin, engine bay) are deleted; ground planes; parts and materials with logo / badge / emblem / plate / decal names and textures; hub caps; thin loose pieces on the centre line near the nose and the tail (letters, emblems); per car: parts by name (`drop`, `dropname`, `dropexact`) and marks cut by material and place (`cut`). Importer animations are cleared first (the Kia configurator GLBs animate wheels and doors: a rendered frame moved them).

## Results (2026-10-24)
Size L x W x H m (with wheels), LOD0 triangles (body + wheels), materials, LOD1 / LOD2, largest wheel runout. Each rig report (`Data/Assets/Indian/Rigged/<Name>.json`) lists what was cut.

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
