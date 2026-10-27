# Vehicle provenance: the real trucks behind the game's fictional ones (does not ship)

The producer's rule (2026-10-27): nothing real ships. The shipped data (`Data/`, `Content/`) names no maker or model; this file keeps what was there, so that the licence, the source pack and the real truck of every model stay on record. The traffic vehicles' originals are in `Docs/Research/AssetOriginals/` (the Indian-vehicles session); the engine sounds' are in `Docs/Research/VEHICLE_AUDIO_REFERENCE.md` section 10; the physics numbers' in `Docs/Research/TRUCK_PHYSICS_REFERENCE.md` sections 6 and 7. The id map is decision D-BRAND1 in `Docs/DECISIONS.md`.

| Game id (fictional) | Old id | Real truck (physics source) | Model source as it stood in the catalogue (2026-10-27) | Unity rig report | Notes |
|---|---|---|---|---|---|
| `heavy_yak` (Yak 6x4 Flatbed) | `heavy_kraz250` | KrAZ-250 | KrAZ-250 flatbed with tarp (purchased pack, D:/assetseuro/truck/kraz-250) | Kraz250_report.json, export 2026-10-17 12:51 | LHD as modelled |
| `heavy_yak_dump` (Yak 6x4 Tipper) | `heavy_kraz250_dump` | KrAZ-256B1 dump truck (the masses), the KrAZ-250 driveline | KrAZ-250 dump truck (purchased pack, D:/assetseuro/truck/kraz-250-dump-truck) | Kraz250Dump_report.json, 2026-10-17 12:57 | LHD as modelled |
| `heavy_yak_tanker` (Yak 6x4 Water Tanker) | `heavy_kraz250_tanker` | KrAZ-250 chassis with an AutoKrAZ-range tank | KrAZ-250 water tanker (purchased pack, D:/assetseuro/truck/kraz-250-water-tanker) | Kraz250Tanker_report.json, 2026-10-17 12:58 | LHD as modelled |
| `heavy_yak_cement` (Yak 6x4 Cement Bulker) | `heavy_kraz250_cement` | KrAZ-250 chassis (the body is a design vehicle) | KrAZ-250 cement bulker (purchased pack, D:/assetseuro/truck/kraz-250-cement-carrier) | Kraz250Cement_report.json, 2026-10-17 12:58 | LHD as modelled |
| `heavy_yak_mixer` (Yak 6x4 Mixer) | `heavy_kraz250_mixer` | KrAZ-250 chassis with an AutoKrAZ-range mixer | KrAZ-250 concrete mixer (purchased pack, D:/assetseuro/truck/kraz-250-mixer) | Kraz250Mixer_report.json, 2026-10-17 12:57 | LHD as modelled |
| `heavy_markhor` (Markhor V10 Tipper) | `heavy_magirus290` | Magirus-Deutz 290 D 26 K | Magirus-Deutz 290 D 26 tipper (purchased pack, D:/assetseuro/truck/magirus-290-dump-truck) | Magirus290_report.json, 2026-10-17 12:56 | LHD as modelled |
| `artic_monal` (Monal 6x4 Day Cab) | `artic_ct680` | Caterpillar CT680 (CT13 engine) | Caterpillar CT680 6x4 tractor (Sketchfab, geyges, Sketchfab Standard licence) (purchased pack, D:/assetseuro/truck/) | CT680_report.json, 2026-10-17 12:45 | **Licence: Sketchfab Standard, author geyges.** OPEN: the chrome maker badge on the grille of the FBX body is still there (the Unity game swapped in `CT680_Body*_NoBadge` meshes, 171/42/13 triangles cut): cut it before any public shot |

**Content still under the old names** (renamed by the editor step of D-BRAND1, once the main chat says the editor is free):
- the art folders `/Game/HimalayanTruckSim/Vehicles/Kraz250`, `Kraz250Dump`, `Kraz250Tanker`, `Kraz250Cement`, `Kraz250Mixer`, `Magirus290` and `CT680`;
- the material `M_Kraz_Accessories`;
- the old `DS_` / `DA_` assets of the old ids.

The pending lines of `Tests/VehicleCore/data/brand_words.txt` list them.
