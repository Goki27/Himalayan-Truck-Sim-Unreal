# Credits

One line per asset that needs attribution, and the licence texts that must ship with the game. Created 2026-10-23 by the asset-migration pass (`ASSET_MIGRATION.md`); the Unity project had the same file (`D:\HimalayanTruckSim\Docs\CREDITS.md`). Code and plugin licences stay in `THIRD_PARTY.md`.
Entries are valid from the moment the asset is in a shipped build; an asset that is imported and then removed on look loses its line here.

## Credit required
- Gear shift sound (`gear_shift_qubodup_157451.wav`), qubodup, https://freesound.org/people/qubodup/sounds/157451/, CC BY 4.0 (https://creativecommons.org/licenses/by/4.0/). Credit on the in-game credits screen and on the store page.
- Caterpillar CT680 truck model (player tractor "Monal 6x4 Day Cab"), geyges, https://sketchfab.com/3d-models/caterpillar-ct680-67cba8df57094b34ab83d4c67680f926, Sketchfab Standard licence (licence text kept next to the Unity copy: `ThirdParty/Vehicles/Caterpillar_CT680/LICENSE.txt`). Real maker badge: cut or replace before any public shot.
- Material Icons font (HUD icon font), Google, https://github.com/google/material-design-icons, Apache License 2.0: ship the licence text with the font (`Fonts/MaterialIcons/LICENSE.txt` of the Unity project).

## Licence text must ship with the file
- Rajdhani (Indian Type Foundry), Teko, Noto Sans Devanagari, Noto Sans: SIL Open Font License 1.1 (OFL.txt next to each font in the Unity project).

## Cleared by the producer
- Producer's audio drop (`D:\HimalayanTruckSim_UE\audio`, 10 MP3 truck sounds, 2026-10-23): cleared by the producer 2026-10-23; source / plan details not recorded. The names `freesound_community-...-NNNN`, `audley_fergine-truck-horn-2-280800` and `universfield-truck-horn-153263` look like Pixabay uploads (source page not confirmed); the two `ElevenLabs_*` files are AI-generated (plan not stated: the producer's own responsibility).

## Not required, listed for traceability
- Poly Haven textures, rock models and HDRIs (asphalt, gravel road, road damaged, rock face, rocky terrain, snow, mud, forest ground, boulders; 6 HDRIs), https://polyhaven.com, CC0.
- ambientCG `Asphalt024A` road material, https://ambientcg.com, CC0 (source taken from the file naming; no licence file was kept).
- Kenney Impact Sounds, Interface Sounds, Game Icons, Input Prompts, UI Pack, https://kenney.nl, CC0.
- Freesound clips (air horn 131930 mcpable, air-brake coupling 165167 goose278, truck idle loops 187564 qubodup, Delhi street 336468 SoundEnsemble, crash + squeal 426021 hobotrails, mountain storm 615440 inchristalone, creek + birds 634516 soundsandrebounds, diesel idle 637514 kyles), CC0 (verified on each Freesound page 2026-10-13).
- Natural Earth (map outline): see `THIRD_PARTY.md`.
- Vehicle audio v3 (2026-10-26, `Docs/DRIVING.md` "Vehicle audio v3"): the synthesised engine, turbo, gear whine, tyres, wind, rain drops, rattle, creaks, thumps, air hiss, thunder and the reversing tune are made by our own code (`Vehicle/Core/HtsAudSynth.cpp`), no samples; the reversing tune is our own eight notes (no film song). No new audio file was added: the recordings it plays on top are the ones above (Unity loops and starter, the producer's drop, qubodup's gear shift click with its credit line). Not used: the quarantined `GranularToolkit` (licence not recorded, `Research/VEHICLE_AUDIO_REFERENCE.md` section 5) and the experimental engine plugins MotoSynth / AudioMotorSim. Candidate Indian street ambiences found by the research (Freesound kyles 451524 and 451502 CC0, kevp888 466271 CC BY 4.0, CouleurCasquette 248231 CC BY 3.0) were NOT downloaded; a CC BY one needs its credit line here when it is.

## Used under a store licence (no credit line, but not freely redistributable)
- Unity Asset Store packs: NatureSoundFX (lumino), CoolWorks PV3S truck sounds and model, SingleDetailedTruck, ZNS3D free vegetation, Mud and Dirt Material, Countryside Gas Station, Hill Rock Mountain, FoliageFree, Conifers [BOTD] (Forst). Engine use outside Unity is not stated in the packs: verify each store page before the Steam build (`ASSET_MIGRATION.md`, section 7).
- Fab Standard licence (producer's library): Dekogon Construction Site Vol 1, Simple Street Props, Pole Barrier, Concrete Bridges, Rocks High Poly, plus the Unreal packs listed in `ASSET_INVENTORY.md`.
- Epic marketplace content: **Vehicle Variety Pack Volume 2** (Sedan, SUV, Box Truck, Campervan; `Content/VehicleVarietyVol2`, added 2026-10-23, no licence file in the folder; the marketplace listing says free, UE 4.26-5.3) and, in quarantine, Vehicle Variety Pack Vol. 1 and the City Sample vehicles: Epic Content licence, **for use in Unreal Engine products only**; confirm the library entry with the producer. Not for any other engine, not for redistribution as assets.
- Vehicles added 2026-10-26 (`Docs/VEHICLE_RIGGING.md`): hill bus `Bus_Hill_A` (Sketchfab bus model, repainted / de-branded in the Unity project, plate texture made for the game), field ambulance `Van_Ambulance_A` (Sketchfab, green-cross texture), road roller `Roller_Road_A` (Sketchfab, lettering removed), army lorry `Truck_Army_A` (Unity Asset Store pack ZIL130_MilitaryTruck), medium lorry `Truck_Medium_A` (Unity Asset Store pack CoolWorks PV3S), cab-over lorry `Truck_Goods_B` (Unity Asset Store pack SingleDetailedTruck; the freight container is the Unity project's Dekogon container model in flat colours), box lorry `Truck_Goods_A` (Unity Asset Store low-poly pack, flat colour). Author names and Sketchfab licence lines were not kept with the files: record them from the Sketchfab pages before release.
- Sketchfab downloads (Indian cars, vans, shops, houses, trailers, army / ambulance / bus models): licence text was not kept for most of them; re-open each page and record the licence line before release (`ASSET_MIGRATION.md`, section 7).
