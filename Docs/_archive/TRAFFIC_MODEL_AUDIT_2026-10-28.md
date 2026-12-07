# Traffic models vs the vehicle table, brand scan (2026-10-28, KNOWN_ISSUES D5)

## D5 was stale
`HtsTrafficSubsystem::MeshForCategory` (store-pack sedan / SUV / box truck / campervan) is only reached for a category with no catalogue model, and `ApplyModelAvailability` spawns none of those. Every category of the traffic table has at least one rigged model (computed from `Data/Vehicles/catalogue.json` with the picker's role to category map): Hatchback 3, Mpv 2, Suv 3, Pickup (SUVs + tempo + cargo van), MiniTruck 2, Van 6, Bus 2, Truck 4, Tanker (the 4 trucks), Motorbike / Scooter 2, ThreeWheeler 1, Tractor 1 (road roller). No pack mesh is drawn. The comments said otherwise: corrected.

## Wrong-looking stand-ins that remain (a rigged model of the wrong kind or size)
| Traffic type | Draws | Problem | Status |
|---|---|---|---|
| Hatchback | (was) hatch A/B/C and also MPV A/B (4.5 to 5.2 m) | a 3.5 m hatchback drawn as a 5 m people carrier | FIXED: role `mpv` for Car_MPV_A/B, `car` = hatchbacks only (picker + catalogue + tests) |
| People carrier (Mpv) | (was) hatchbacks too | 3.5 m body in a 4.8 m box | FIXED, same change |
| Fuel tanker (8.5 m) | lorry open / lorry box / medium / army truck | no tank body | OPEN: needs `Truck_Lorry_Tanker_A` (own kit on the lorry chassis, `veh_lorry.py`) |
| Pickup (5.2 m) | SUV A/B/C, tempo, cargo van | no pickup body | OPEN: needs a double-cab pickup kit |
| Motorbike / Scooter | commuter bike or scooter (both types share both) | a scooter type can show the bike and the other way round | cosmetic, open |
| Van / Panel van | includes the ambulance at 4 % | acceptable | none |

Not a stand-in: weights 0 (not drawn): Bike_Sport_A (lettering in its textures), Goods_A, Goods_B.

## Brand scan (`run_vehicle_data.bat audit`, 102 words)
Remaining hits: 742, ALL in the three drivable trucks: the Kraz250 folders and asset names (502; 5 folders), Magirus290 (108; the Defs text of `DA_heavy_magirus290` says "Magirus-Deutz ... purchased pack"), CT680 (109) and 22 CT680 textures named `cat_*` (Caterpillar), plus the folder strings in `catalogue.json` and `cab_gauges.json`. Also 14 stale old-id assets in Defs / Specs (`DA_/DS_ heavy_kraz250*`, `heavy_magirus290`, `artic_ct680`: the new `heavy_yak*`, `heavy_markhor`, `artic_monal` exist beside them). Everything else is clean: traffic vehicles, props, roads, signs, UI strings, jobs, story, audio data (the text scan found only real place names in the map data, `Data/Raw` and `Data/Generated`, e.g. a hamlet called Tata). Developer comments in source still name real trucks (KrAZ, YaMZ, Volvo, Tata) as physics references: not shipped.
Fix = the Content rename (step 2 of D-BRAND1): folders and assets of the three trucks to the fictional names, delete the 14 stale assets, regenerate with `CreateVehicleAssets Force`, then `cab_gauges.json --rename`. Needs an editor slot.
