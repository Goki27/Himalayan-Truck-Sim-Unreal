# Right-hand-drive cabs (producer order 2026-10-28)

India drives on the left of the road and the driver sits on the RIGHT of the cab. The three purchased cabs (Kraz250 family = Yak / Tahr, Magirus290 = Markhor, CT680 = Monal) were left-hand drive. They are rebuilt: the interior is the mirror image, the exterior is untouched.

## What was done
| Rule | Where |
|---|---|
| Interior faces mirrored across the centre plane (world x = 0): dash with its dials, wipers, seats, console, floor with pedals and gear lever, hanging props. The faces get their own corners, the winding is reversed (they still face outwards), custom normals are mirrored | `Tools/blender/rhd_cab.py` `mirror_faces` |
| The picture stays the right way round: every UV island of a mirrored piece is flipped inside its own bounds (the dial numerals, the CT680 "MPH KM/H" read as before; checked in renders) | same |
| Steering wheel and every needle are MOVED to the mirrored place, not mirrored (a needle that rests at 7 o'clock still rests there; the needle moves about its dial centre) | `move_part` |
| Locators `Loc_CamEye`, `Loc_CamHood` mirrored; the mirror housings stay on both sides (exterior); nothing outside the cab box is touched, so no badge or lettering is turned round | `move_empty`, `Tools/blender/make_rhd_cabs.py` (per cab: interior materials, box) |
| Data: `Data/Vehicles/catalogue.json` `camera_eye` Y > 0, `cab_gauges.json` pivots Y > 0 (pivot and axis from `assets/trucks_rhd/<folder>/<folder>_report.json`, the Unity report with the interior numbers mirrored), `cab_side.json` = right | `VehicleDataMain.cpp` (prefers the RHD report), `make_cab_gauges.py` |

Counts (faces mirrored, LOD0 / 1 / 2): Yak flatbed 7566 / 2073 / 481 (the four Yak variants 7488 to 7566), Markhor 12872 / 4422 / 1490, Monal 29409 / 6713 / 2075.

## UV sets (found when the first import showed flat orange props and a black cluster)
The Unity exports carry three UV sets per mesh and the real texture UV differs per material; the engine reads the LAST Blender layer as its set 0. The Content meshes had been merged once (`Docs/VEHICLE_CATALOGUE.md`); a re-import brings the raw order back. `rhd_cab.merge_uv_sets` repeats the merge per material in Blender (the layer with the most faces that have a UV area wins, the last layer within 2 %), before the mirror; it reproduces the choices of the first merge slot for slot (`scratch/uv_fix_all.log`). The import does not touch the materials (checked: their files keep their old time stamps), so `cab_materials.sh` is NOT needed after it.

## Tests
- `blender -b --factory-startup --python Tools/blender/test_rhd_cab.py`: 39 checks on small meshes (mirror, winding, normals, UV island flip, shared corners, a moved needle, twice = start, nothing selected, empty mesh, no UV layer, an 8-sided face).
- `Tests/VehicleCore/run_tests.bat --filter CabGauges` (the existing `CabGauges_Driver_Side_Setting_Matches_The_Cabs_In_The_Build`: camera_eye and every dash gauge on the side of `cab_side.json`): 3 / 3.
- Round trip: Blender exports the same file settings as the Unity export (Y up, -Z forward, unit 100, smoothing FACE: identical `GlobalSettings`, checked on four trucks) and re-imports to the same coordinates (1e-6).

## Make / import (needs the editor CLOSED for `main`)
```
blender -b --factory-startup --python Tools/blender/make_rhd_cabs.py -- [--only Kraz250,CT680]   # -> assets/trucks_rhd/<folder>/<folder>.fbx + _report.json + textures
bash scratch/run_import_trucks_rhd.sh private     # a test import into HtsDevAssets (done: 7 / 7, 146 s)
bash scratch/run_import_trucks_rhd.sh main        # the same into the main project, editor closed
```
The import replaces the meshes (and re-imports the textures, identical) and leaves the materials alone: `Body`, `Body__Lv1/2`, `Gauge_*`, `Steering_Wheel`, the Loc empties are not imported. The textures of `assets/trucks_rhd/*/textures` are the Unity ones with the cleaned cab textures (`claude_temp/out/truck_cab`) on top, so the clean-up is not undone by the import. Check in the editor: the Body bounds equal the catalogue `size_m` (9.57 x 3.02 x 3.26 for the Yak), `Steering_Wheel` centre at Y > 0.

## Traffic vehicles: audit (renders `claude_temp/rhd/out/cut3`, top / front cut-aways)
| Steering wheel found | Models |
|---|---|
| right (RHD) | Car_Hatch_A, Car_Hatch_C, Car_MPV_A, Car_SUV_C, Van_Cargo_A |
| LEFT (LHD) | Car_SUV_A, Car_SUV_B |
| no interior modelled | Car_Hatch_B, Van_Ambulance_A, Truck_Goods_A, AutoRickshaw_A, Bus_Hill_A (rough), bikes and scooter (no cab) |
| cannot tell from the cut-aways | Car_MPV_B, Van_Mini_A, Van_Panel_A/B/C, Van_Traveller_A, Bus_City_A, Truck_Army_A, Truck_Goods_B, Truck_Lorry_Box_A / Open_A, Truck_Medium_A, Truck_Tempo_A, Roller_Road_A |
The traffic bodies have numbered material names (`M_Car_SUV_A_07`), so the interior cannot be told from the shell by material as in the trucks: converting Car_SUV_A and Car_SUV_B needs a geometric rule (faces inside the cabin) and a check per model. Not done: the wheel is seen through the windscreen only at a few metres.
