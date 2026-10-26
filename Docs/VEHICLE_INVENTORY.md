# Vehicle inventory and the new Vehicle Variety Pack Vol. 2 (2026-10-23)

Asked by the main session (2026-10-23 19:15): (1) a full scan of `D:\HimalayanTruckSim_UE\VehicleVarietyPackVolume2`, (2) every vehicle we have, with a role table for traffic, (3) the pack into the project. Deadline 20:30, offline.
How the numbers were made: the pack and the quarantined packs were opened **headless** (`UnrealEditor-Cmd -nullrhi`, a throwaway scan project in `scratch\vscan` whose Content holds junctions to the packs, nothing written into them): triangles per LOD, vertices, bounds, material slots, skeleton bones, texture sizes. Unity vehicles: the rig reports (`*_rig.json`, `*_report.json`) of the frozen Unity project. Unreal trucks and traffic: `VEHICLE_CATALOGUE.md` / `catalogue.json`. **Nothing was seen rendered** (no GPU in a headless run): "look" is judged from sizes, names and the exported texture atlases (8 textures looked at); a showroom check of the new pack is still open.

## 0. In short
- **Vol. 2 is Epic's free marketplace pack** (4 vehicles, Sedan, SUV, Box Truck, Campervan; the listing says "for absolutely free", UE 4.26-5.3 listed, a project folder, no licence file in it). Licence not stated in the folder: treated as Epic content for Unreal products only, recorded in `CREDITS.md`; the producer should confirm the Fab / launcher library entry.
- It is in the project and compiles: `/Game/VehicleVarietyVol2/` (152 assets, Maps folder left out), 0 load errors, 48 compile warnings (legacy input events the project has no mappings for).
- **It does not solve the traffic art problem by itself:** ONE LOD per vehicle and no Nanite, 66k to 130k triangles (static), wheels are skinned to 4 wheel bones of one shared skeleton, 84 of 88 textures are 4096 x 4096 (1.3 GB), everything Western and full-size. The quarantined **Vehicle Variety Pack Vol. 1 has 5 LODs** (49k to 106k down to 7k to 14k) and is the better traffic base; CitySample vehicles are 1.3 to 3.2 million triangles.
- What it adds that we do not have: a **sedan**, a **box truck with a Chaos setup**, a **tourist campervan**, and a rigged SUV. What it replaces: the broken `Car_SUV_A`. It does not replace the Indian-looking hatchbacks, MPVs and vans.
- **Biggest real gaps** in the role table (section 3): Indian lorry, tipper / tanker as traffic, shared jeep, minibus (Tempo Traveller), scooter, commuter bike, e-rickshaw, tractor-trolley. The 7 accepted Unity traffic types (hill bus, medium / goods / army truck, army jeep, ambulance, road roller) are rigged, light (0.8k to 80k triangles) and waiting in import batch 3.

## 1. Vehicle Variety Pack Vol. 2: the scan
Pack content: 160 files, 1.4 GB: `Blueprints` (26: per vehicle `BP_<X>_Chaos`, game mode `BP_GM_<X>`, anim BP `ABP_<X>_Chaos`, front / rear wheel BPs; Box truck, Sedan and SUV also `SlipGraph_<X>` and `TQC_<X>` torque curve; **the Campervan has neither**), `Skeletons` (4 skeletal meshes, 4 physics assets, 1 shared `SK_Vehicle_Skeleton`), `Meshes` (4 static copies), `Materials` (25: `M_Master`, `M_Glass`, one folder per vehicle), `Textures` (88, 1,290 MB as uasset), `Maps` (a demo map, not migrated).

| Vehicle | Size L x W x H (m) | Static mesh tris (LODs) | Skeletal verts (LODs) | Material slots | Wheels | Textures |
|---|---|---|---|---|---|---|
| Box truck (`SM_BoxTruck_01a`, `SK_BoxTruck_01a`) | 5.5 x 2.7 x 2.9 | 113,090 (1) | 78,220 (1) | 7 | wheel BP: radius 44 cm, width 24 cm, steer 45 degrees (front) | 29 (7 exterior colour variants of DIF / NRM / ORM) |
| Campervan (`SM_Campervan_01a`, `SK_CamperVan_01a`) | 6.0 x 2.6 x 2.9 | 125,406 (1) | 96,533 (1) | 8 | wheel BPs; no SlipGraph / torque curve | 24 + shared interior sets |
| Sedan (`SM_Sedan_01a`, `SK_Sedan_01a`) | 4.9 x 2.2 x 1.4 | 130,157 (1) | 86,576 (1) | 4 | wheel BPs, SlipGraph, TQC | 14 |
| SUV (`SM_SUV_01a`, `SK_SUV_01a`) | 5.1 x 2.4 x 1.8 | 66,393 (1) | 50,742 (1) | 4 | wheel BPs, SlipGraph, TQC | 17 |

- **LODs: none** (every mesh has 1 LOD; Nanite off). Traffic budget in `TRAFFIC_SYSTEM.md` is LOD0 up to 60k, LOD1 15k, LOD2 3k, LOD3 600: only the SUV is near LOD0, the other three need generated LODs or a Nanite static mesh for far use (skeletal meshes cannot use Nanite in the standard path).
- **Bones / wheels:** the shared skeleton has 6 bones: `Vehicle_ROOT`, `Wheel_Front_Left`, `Wheel_Front_Right`, `Wheel_Rear_Left`, `Wheel_Rear_Right` and one more not named by my probe. **Wheels are separate bones but not separate meshes** (one skinned mesh per vehicle). That is what Chaos needs, but our traffic asset standard wants wheel meshes at the hubs (`TRAFFIC_SYSTEM.md` section 10): rework or accept bone-driven wheels for these four. The box truck's physics asset has 4 constraints (the other three were not probed).
- **Size / scale:** all four are full-size American proportions: the sedan 4.9 m and the SUV 5.1 m are 0.5 to 1 m longer and wider than typical Indian hill-road cars (about 4.0 to 4.5 m long: my recollection, not checked); a scaled copy at about 0.85 is an option.
- **Textures:** 88 textures: 84 at 4096 x 4096, 3 at 128 x 128 (`TX_Default_*`), 1 at 512 x 512. A 4096 texture with mips is about 21 MB of video memory, 2048 about 5 MB (-75 %). **Halve all body / chassis / interior DIF, NRM and ORM to 2048 for traffic** (`MaxTextureSize` = 2048, about 73 textures); keep the 128 / 512 defaults; the interior sets (`TX_CampervanInterior_*`, `TX_CarpetFloor_*`, `TX_WoodWithCoving_*`, `TX_Sedan_Interior_*`) only matter in a cockpit view and can drop to 1024. Seven exterior colour variants of the box truck are 21 of the 88 textures: leave the unused variants out of any build.
- **Brand marks:** no maker name in any of the 154 asset names; the eight colour atlases I exported (box truck x2, campervan, sedan body, SUV, interiors, glass; 512 px contact sheet) show white / grey paint, rust, lamps and **a licence plate "ZCF 071"** (box truck) in a European-style format: replace by an Indian plate. No readable emblem at that size; a grille or tailgate badge cannot be excluded without a render: **check in the showroom** (`Maps/Showroom`) before any public shot.
- **Look vs an Indian hill road:** fine for tourist and plains traffic (campervan = a Spiti-style tourist camper; box truck = a light goods box body, wrong cab); wrong as hill taxis (a US sedan), as the common SUV (too big) and as anything "local". Paint variants (white, rust) are right for the dusty, old fleet look. Left-hand-drive cabins are likely (not verified, needs a render): India drives on the left, so a mirrored or right-hand cab is needed only if the cockpit is visible.
- **Compile:** all 152 assets load; the vehicle BPs log 48 warnings of the kind "Input Axis Event references unknown Axis 'MoveForward' / 'MoveRight' / 'Turn' / 'LookUp' / 'Reverse/Brake', unknown Action 'Handbrake'": the pack's own project (`Config/DefaultInput.ini`) defines these mappings, ours uses Enhanced Input. Harmless for AI-driven traffic; a drive test of the BPs needs the mappings added (not done: shared project config).
- **Memory of the Chaos setup:** the BPs are standard Chaos Wheeled Vehicles (`UChaosWheeledVehicleMovementComponent`); our own driving core is `HtsVehicleSim`, so these BPs are useful as physics-hand-over test vehicles and as skeletal bodies, not as the shipped traffic drivetrain (`TRAFFIC_SYSTEM.md` section 14).

## 2. Inventory of everything we have
Legend: **rigged** = wheels as separate parts (meshes or bones); tris are LOD0 (then LOD1 / LOD2 when known); status: works / broken / heavy (over 500k triangles) / waiting. Licences as recorded; "unrecorded" = not in any file (see `ASSET_MIGRATION.md` section 7).

### 2.1 In Unreal now
| id / folder | Source | Rigged | Tris (LODs) | Size L x W x H m | Look | Licence | Status |
|---|---|---|---|---|---|---|---|
| `heavy_kraz250` Yak 6x4 Flatbed | purchased KrAZ-250 pack | yes: Body + 6 Tyre_xx + wheel, mirrors, gauges | 126,191 / 39,656 / 11,540 | 9.6 x 3.0 x 3.3 | ex-army heavy truck | purchased, store licence not recorded | works (player) |
| `heavy_kraz250_dump` Yak 6x4 Tipper | same family | yes | 120,307 / 37,597 / 10,893 | 8.7 x 3.0 x 3.0 | same | same | works (player) |
| `heavy_kraz250_tanker` Water Tanker | same | yes | 120,017 / 37,495 / 10,861 | 9.8 x 3.0 x 2.8 | same | same | works (player) |
| `heavy_kraz250_cement` Cement Bulker | same | yes | 124,483 / 39,058 / 11,352 | 9.6 x 3.0 x 3.4 | same | same | works (player) |
| `heavy_kraz250_mixer` Mixer | same | yes | 132,077 / 41,715 / 12,187 | 8.8 x 3.0 x 3.5 | same | same | works (player) |
| `heavy_magirus290` Markhor V10 Tipper | purchased Magirus 290 pack | yes | 263,626 / 88,633 / 27,139 | 7.9 x 2.9 x 3.0 | German cab-over tipper | purchased, not recorded | works (player), heavy LOD0 |
| `artic_ct680` Monal 6x4 Day Cab | Sketchfab, geyges | yes | 133,404 / 44,831 / 13,846 | 8.4 x 3.0 x 3.9 | US tractor | Sketchfab Standard (credited in `CREDITS.md`) | works; **maker badge on the grille** |
| `traffic_autorickshaw_a` | Sketchfab (producer download) | no (one mesh) | 8,127 | 2.5 x 1.3 x 1.7 | Indian auto, good | Sketchfab, unrecorded | works |
| `traffic_bike_sport_a` | Sketchfab (Hayabusa) | no | 29,112 | 2.2 x 0.7 x 1.0 | sport bike, wrong class | Sketchfab, unrecorded | works, wrong type |
| `traffic_car_hatch_a` / `_c` | Sketchfab (Alto-type) | no | 604,441 / 633,969 | 3.5 x 1.8 x 1.5 | right look | unrecorded | heavy, opaque glass |
| `traffic_car_hatch_b` | Sketchfab (Alto Works) | no | 20,139 | 3.4 x 1.8 x 1.6 | right look | unrecorded | **works, light** |
| `traffic_car_mpv_a` / `_b` | Sketchfab (Carens / Carnival types) | no | 519,304 / 536,595 | 4.5 x 2.0 x 1.7 / 5.2 x 2.3 x 1.8 | right look | unrecorded | heavy, maker logos in textures |
| `traffic_car_suv_a` | Sketchfab (Sportage type) | no | 687,877 | **5.1 x 0.7 x 1.6** | - | unrecorded | **BROKEN** (lies on its side) |
| `traffic_car_suv_b` / `_c` | Sketchfab (Seltos / Sonet types) | no | 497,495 / 565,088 | 4.4 x 2.0 x 1.6 / 4.0 x 2.0 x 1.6 | right look | unrecorded | heavy, logos in textures |
| `traffic_van_cargo_a` | Sketchfab (Carry type) | no | 158,069 | 3.5 x 1.7 x 1.8 | right look | unrecorded | works, heavy-ish |
| `traffic_van_mini_a` | Sketchfab (Eeco type) | no | 941,934 | 3.7 x 1.8 x 1.8 | right look | unrecorded | **heavy (0.94 M)** |
| `traffic_van_panel_a` / `_b` | Sketchfab (Transit / Savana types) | no | 273,538 / 184,936 | 5.5 x 2.5 x 2.8 / 5.7 x 2.4 x 2.1 | Western | unrecorded | works, Western |
| `traffic_van_panel_c` | Sketchfab (Crafter type) | no | 1,000,782 | 5.6 x 1.8 x 2.0 | Western | unrecorded | **heavy (1.0 M)**, maker name |
| **`VehicleVarietyVol2`** (this pack, section 1) | Epic marketplace | wheel bones, one skinned mesh | 66k-130k, 1 LOD | see section 1 | Western | Epic content, UE only | works (compiles), no LODs |

### 2.2 Quarantined in `D:\HimalayanTruckSim_UE\_quarantine\2026-10-23\Content` (scanned today)
| Pack | Vehicles (size L x W x H m) | Rigged | Tris | Look | Licence | Status |
|---|---|---|---|---|---|---|
| **VehicleVarietyPack (Vol. 1)** | Hatchback 3.9 x 1.8 x 1.2; Pickup 4.3 x 1.9 x 1.4; Sports car 4.4 x 2.2 x 1.1; SUV 4.2 x 2.0 x 1.7; Box truck 7.3 x 3.1 x 3.2 (+ a truck chassis, skeletal only) | wheel bones, one skinned mesh (6 skeletal meshes, 39k-86k verts) | static LOD0 / LOD4: Hatchback 49,959 / 7,493; Pickup 58,738 / 8,811; Sports car 94,135 / 14,120; SUV 106,173 / 7,962; Box truck 99,414 / 7,456; **5 LODs each** | Western | Epic free pack, UE only | quarantined; **best light traffic base** |
| **CitySampleVehicles** | 13 vehicles + a trailer: vans 01 / 09, cars 02 / 03 / 05 / 06 / 07 / 12 / 13, trucks 04 / 08 (6.4 m tractor) / 11 (10.4 m), bus 10 (11.3 x 3.1 x 3.0), trailer 08 (11.2 m) | skeletal proxies + separate wheel meshes ("No_Wheel" bodies) | Nanite LOD meshes **1.33 M to 3.23 M**; traffic variants `SM_All_Trans_*` 22k-72k (5 LODs: car 05: 27,692 / 6,840 / 3,884); no-wheel bodies 22k-41k | European / US | Epic City Sample, UE only; ask Epic before distributing derived work (`TRAFFIC_SYSTEM.md`) | quarantined; test traffic only |
| Epic Vehicle template, Chaos Modular examples | sports car + off-road car | yes | not scanned | - | Epic | not in the project |

### 2.3 In the frozen Unity project (`Art\Traffic`, `Art\Trailers`), waiting for import batch 3
Every Unity type is rigged: separate `Tyre_xx` parts, 3 LODs, size in the rig report. Triangles LOD0 / LOD1 / LOD2:

| Type | Tris | Wheels | Size L x W x H m | Source pack | Status (Unity brand audit) |
|---|---|---|---|---|---|
| HillBus (A cream-maroon, B white-green) | 8,144 / 2,664 / 799 | 4 | 11.0 x 3.0 x 3.0 | Scania L94UB (Sketchfab), repainted | **accepted**, de-branded, UK plates |
| MediumTruck | 79,999 / 15,999 / 5,598 | 6 | 7.2 x 2.5 x 2.7 | CoolWorks PV3S (Asset Store) | **accepted** |
| GoodsTruck (+ GoodsTruck_Detailed) | 1,018 (low placeholder); detailed 39,359 / 11,018 / 2,754 | 4; 6 | 8.0 x 2.4 x 3.2; detailed tractor + freight trailer | SingleDetailedTruck + Dekogon (Fab) | **accepted** |
| ArmyTruck | 36,329 / 10,170 / 2,540 | 4 | 6.6 x 2.6 x 2.6 | ZIL-130 (real brand) | accepted |
| ArmyJeep | 31,999 / 8,958 / 2,237 | 4 | 4.8 x 3.7 x 1.9 (as exported) | F-series military (Sketchfab) | accepted |
| Ambulance | 2,482 / 2,410 / 799 | 4 | 4.2 x 1.8 x 1.9 | M725 (Sketchfab), green crosses | accepted |
| RoadRoller | 16,693 / 4,673 / 1,167 | 2 | 4.5 x 2.3 x 3.4 | Sketchfab, lettering removed | accepted |
| Lorry_Garuda1613 | 13,762 / 5,700 / 1,640 | yes | - | own geometry-nodes kit | **rejected on look** (weight 0) |
| OldBus_Marcopolo / OldBus | 45,000 / 338 | 4 | 11.5 x 3.1 x 3.7 | Marcopolo coach / low poly | rejected (brands) |
| Pickup | 32,000 / 8,959 / 2,237 | 4 | 5.2 x 2.0 x 1.9 | RetroStyleGames | rejected (post-apocalyptic) |
| TouristCar, Sedan, HillTaxi, Tempo, MiniTruck, Van, Hatchback, Suv | 5,426; 4,339; 4,782; 3,987; 1,526; 600; 570; 344 | 4 | 3.7 to 5.8 long | Asset Store low poly | parked (plain, emblems) |
| Motorbike (IZ49 sidecar) | 24,916 / 6,976 / 1,743 | 2 | 2.5 x 1.8 x 1.2 | Sketchfab | parked (foreign plate) |
| Trailers: Box136 (13.6 m box), CarCarrier, DryVan32, Pup28, Tanker11 (fuel) | 118,000; 70,182; 7,626; 83,999; 125,995 (LOD1 41k / 24k / 2.7k / 29k / 44k) | 4 tyres (tanker 6) | - | `D:\assetseuro\Trailer\*` | waiting; licence unrecorded |

### 2.4 On disk, not in Unreal, not scanned for triangles
`D:\HimalayanTruckSim_UE\assets\indian` (the 15 raw sources of 2.1, same files), Unity `ThirdParty\Vehicles` (source packs of 2.3 plus TruckLevo2 4x4, Marcopolo, IZ49), and the producer's `D:\assetseuro\truck`, `\Trailer`, `\_sketchfab`, `\3d\NPC*` (outside the folders named for this task, only listed): NPC fuel truck FBX (1.5 MB), NPC01 `truck_01.obj` (19 MB), army truck, `tata-signa-cargo-truck-low-poly-game-ready-pbr` (25 MB FBX; the Unity-era note calls the supplied Tata Signa "unusable: 914 triangles, AI textures"), Saia freight truck + half trailer, Scania truck + trailer, tactical transport truck (licence.txt present). Unity-era rule: a folder named NPC* holds trucks without interior = traffic only.

## 3. Traffic role -> best asset today
Best = highest look + weight fit available now; runner-up in brackets; gap = what to get.

| Role | Best now | Runner-up | Gap / action |
|---|---|---|---|
| Hatchback | `Car_Hatch_B` (Indian look, 20k) | VVP Vol. 1 Hatchback (3.9 m, 5 LODs, Western); `Car_Hatch_A/C` (600k, need LODs) | give `Hatch_B` LODs and a second paint; check plate |
| Sedan | **VV2 Sedan** (4.9 m, 130k, no LOD, Western, scale 0.85) | Unity Sedan (4.3k tris, emblems) | an Indian sedan (Dzire type) is missing; LODs for the pack mesh |
| SUV | `Car_SUV_C` / `_B` (Indian look, 500k+, need LODs) | **VVP Vol. 1 SUV** (4.2 m, 5 LODs); VV2 SUV (66k, 1 LOD) | `Car_SUV_A` broken: drop it; Vol. 1 SUV for volume, Indian ones near the player |
| MPV | `Car_MPV_A` (Carens, 520k) | `Car_MPV_B` (Carnival, 537k) | LODs / decimation |
| Panel van | `Van_Panel_A` (274k) | `Van_Cargo_A` (158k) | two look Western; LODs |
| Minibus / Tempo Traveller | none good: `Van_Mini_A` (942k) | Unity Tempo (4k, low poly, parked) | **gap**: a Traveller-type minibus |
| Goods truck (light / box) | Unity **MediumTruck** (80k, rigged, batch 3) | VV2 Box truck (113k, Western) or VVP Box truck (99k with LODs) | Indian cab missing; Unity GoodsTruck_Detailed for freight |
| Lorry (Indian heavy) | **none approved** | Unity Lorry_Garuda1613 (rejected), assetseuro Tata Signa (rejected) | **biggest gap**: Fab "Indian lorry" $19.99 / "Indian Cargo Truck" $26.99 are listed in `ASSET_GAPS.md` |
| Hill bus | Unity **HillBus** (8k, rigged, 2 liveries, batch 3) | CitySample bus 10 (3.1 M, European) | import batch 3; destination boards |
| Tipper | Yak 6x4 Tipper / Markhor (player trucks, 120-264k) | - | a light traffic tipper missing (riverbed tippers matter around Haldwani) |
| Tanker | Trailer_Tanker11 (126k, fuel, batch 3) | Yak Water Tanker (player truck) | a rigid tanker / LPG truck missing |
| Army truck | Unity **ArmyTruck** (36k) | - | batch 3 |
| Jeep (shared / army) | Unity **ArmyJeep** (32k, batch 3) | Unity HillTaxi (parked) | the Bolero-type shared jeep (commonest hill vehicle) is missing |
| Scooter | none | - | **gap** (Fab "Retro Indian Scooter" in `ASSET_GAPS.md`) |
| Commuter bike | none | `Bike_Sport_A` (wrong class), Unity Motorbike (sidecar, plate) | **gap**; riders missing |
| Auto-rickshaw | `AutoRickshaw_A` (8k) | Unity Tempo (3-wheel look, low poly) | split wheels / LODs |
| E-rickshaw | none | - | gap |
| Tractor-trolley | none | - | gap (plains / Terai) |
| Tourist campervan | **VV2 Campervan** (6.0 m, 125k) | - | new role; needs LODs, plates |
| Ambulance / road roller | Unity Ambulance (2.5k) / RoadRoller (17k) | - | batch 3 |

## 4. What the new pack replaces
- **Replaces:** `Car_SUV_A` (broken, 688k): remove it from the catalogue or point it at the VV2 / Vol. 1 SUV.
- **Fills a role we lacked:** sedan (VV2), tourist campervan (VV2), box truck with a Chaos setup (VV2 / Vol. 1).
- **Does not replace** the Indian hatchbacks, MPVs, SUV B / C and vans: they look right for the market; the new meshes are lighter only for `Car_SUV_B/C` (66k to 106k against 500k) and `Van_Mini_A` / `Van_Panel_C`, but a decimated or Nanite copy of the Indian meshes does the same without the Western look.
- **Better light base than Vol. 2:** the quarantined Vol. 1 (5 LODs, 7k to 14k triangles at LOD4). Restoring `VehicleVarietyPack` for traffic cars is a two-minute disk move plus a registry rescan (`PROJECT_STRUCTURE.md`): proposed, not done.
- The 15 traffic meshes are one mesh each with the wheels not separate; neither new pack changes that for the Indian cars: separate wheels need a Blender pass (`Tools/blender/prepare_assets.py`) or the bone-skinned wheels of the packs.

## 5. Open
- A showroom look at Vol. 2 (needs the editor and a map: not done, "no map load"); brand / plate check; mirror / left-hand-drive check.
- Licence of Vol. 2: confirm the library entry (Fab / Epic launcher) with the producer.
- LODs: generate for Vol. 2 (Sedan, SUV, Box truck, Campervan) and for the heavy Indian cars (traffic LOD standard in `TRAFFIC_SYSTEM.md` section 10).
- Halve the 73 body textures of Vol. 2 (2048) before spawning; unused colour variants stay out of builds.
- The Unity batch-3 vehicles (7 types + 5 trailers): editor window 2.

## 6. Vehicle pass of 2026-10-26: every vehicle found in `assets` (source, licence, before, fixed, after)
Search: `assets\indian` and subfolders (15 vehicle sources, `_ready` outputs), `assets` (unity_import: 8 traffic rigs + 5 trailers + their source packs; animation / famous spot / roads / texture / Content hold no vehicles), `VehicleVarietyPackVolume2` (looked at only: it is in the project since 2026-10-23, section 1). Licences: Sketchfab downloads without a kept licence line (`CREDITS.md`), Unity Asset Store packs under the store licence, Epic pack for Unreal only; none has an author watermark (checked in the renders), so none had to be replaced for that. Details: `VEHICLE_RIGGING.md`; pictures: `claude_temp\out\vehicles\before` (Unity rigs as delivered) and `after` (side, 3/4, rear, steered and spun), per car `assets\indian\_ready\<Name>\qa`.

| name | source file | licence / author note | status before | what was done | status after |
|---|---|---|---|---|---|
| Car_Hatch_A / B / C | k10.zip / `2017 Suzuki Alto Works/01.fbx` / alto.zip | Sketchfab, not kept | rigged 2026-10-24, imported | re-checked numerically (check command), traffic kind car, weight 3 each | works |
| Car_SUV_A | `2026kiasportage_obj/01.fbx` | Sketchfab, not kept | rigged (catalogue still said BROKEN: old note) | broken flag removed (4.66 x 2.16 x 1.73 m, rig report 2026-10-24), weight 1.5 | works |
| Car_SUV_B / C | Seltos / Sonet glb | Sketchfab, not kept | rigged, imported | weights 2.0 / 2.5 | works |
| Car_MPV_A / B | Carens / Carnival glb | Sketchfab, not kept | rigged, imported | kind car, weights 1.5 / 0.7 | works |
| Van_Cargo_A / Van_Mini_A / Van_Panel_A / B / C | sucock / eeco / transit / savana / crafter glb | Sketchfab, not kept | rigged, imported | kinds tempo / van / van / van / minibus, weights 2.0 / 2.5 / 0.6 / 0.4 / 1.0 | works; Panel A / B look Western |
| AutoRickshaw_A | `Autorikshaw FBX.fbx` | Sketchfab, not kept | rigged, imported | auto_rickshaw, weight 3.5 | works |
| Bike_Sport_A | `hayab.fbx` | Sketchfab, not kept | rigged, imported | **maker name in the textures** (tank, fairing, tail): weight set to 0; a UV flood of the decals failed (black patches), not applied | in the catalogue, never spawns until replaced or the decals are painted out |
| **Bus_Hill_A** | Unity HillBus rig (Sketchfab bus, de-branded) | Sketchfab, not kept | rigged in Unity, not imported, grey, body beside the wheels, yawed | adopted: textures, yaw, body onto the axles, 11.0 m, hubs; imported | works in Blender and the import log; bus weight 3 |
| **Van_Ambulance_A** | Unity Ambulance rig | Sketchfab, not kept; green cross | not imported, grey, 4.2 m | adopted, 5.0 m, textured | as above, weight 0.3 |
| **Truck_Army_A** | Unity ArmyTruck rig (ZIL130 pack) | Asset Store; real maker mark not found in the renders | not imported, grey | adopted, 6.7 m, textured | weight 0.8 |
| **Truck_Medium_A** | Unity MediumTruck rig (CoolWorks PV3S pack) | Asset Store | not imported, grey, 6 wheels | adopted, 6.9 m, 3 axles named FL..RR | weight 1.5 |
| **Truck_Goods_A** | Unity GoodsTruck rig (1k triangles) | Asset Store low-poly pack | not imported | adopted, flat blue, 8.0 m | placeholder filler, weight 2.0 |
| **Truck_Goods_B** | Unity GoodsTruck_Detailed rig | Asset Store (SingleDetailedTruck) | not imported, grey | adopted, 6 wheels, BMP textures to PNG | weight 1.5 |
| **Roller_Road_A** | Unity RoadRoller rig | Sketchfab, lettering removed in Unity | not imported, grey | adopted, 2 drums (drum + yoke are one part) | weight 0.1 |
| Jeep_Army_A | Unity ArmyJeep rig (F-series military) | Sketchfab, not kept | not imported | looked at, **rejected**: armoured fantasy vehicle with turret and dozer blade, a part 1 m beside it | not delivered |
| Trailers (5) | Unity Trailer_* rigs | `D:\assetseuro\Trailer`, licence not recorded | not imported (batch B02) | looked at: European / US semi-trailers with the Unity coupling convention | left to the artic / coupling work (not Indian traffic) |
| VehicleVarietyVol2 (4) | Epic pack | Epic, Unreal only | in the project, 1 LOD each | not touched | as section 1 |
| Prop_Handcart_A (ice-cream thela) | `ice-cream-thela` dae | Sketchfab | a prop, not a vehicle | not touched | prop |
| **Truck_Lorry_Open_A / Truck_Lorry_Box_A / Bus_City_A / Van_Traveller_A / Truck_Tempo_A** | none existed (no Indian lorry, bus, minibus or tempo in `assets`) | own work (modelled in Blender, `Tools/blender/model_indian_vehicles.py`) | missing (a gap in section 3) | modelled to class size, rigged, imported (5 / 5 ok) | traffic weights 3.0 / 2.0 / 2.5 / 2.0 / 3.0 |
