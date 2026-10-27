# Asset originals (not shipped)

The producer's source models have real maker and model names (folder names such as the Suzuki / Kia / Ford / Volkswagen cars). Nothing real may ship (producer, 2026-10-27), so the map from the original name to the generic in-game name lives here and not under `Data/`:

- `names.json`: original source folder / file -> generic name (`Car_Hatch_A`, ...), category and real size. Input of `Tools/blender/prepare_assets.py` and of `vehicle_data check`.
- `manifest.json`: output of `prepare_assets.py` (source, licence, notes, triangles per prepared model).
- `Rigged/<Name>.json`: the rig report of `Tools/blender/rig_vehicle.py` per vehicle (source file, removed brand parts, glass materials, hubs, sockets). `Tests/VehicleCore/run_vehicle_data.bat catalogue` reads them; the catalogue it writes (`Data/Vehicles/catalogue.json`) carries only generic names.

Pre-ship check: `Tests/VehicleCore/run_vehicle_data.bat audit` scans the names under `Content/HimalayanTruckSim` (file names and the names inside every .uasset / .umap) and `Data` (file names; text of `Data/Vehicles`, `Assets`, `Jobs`, `Audio`) for the words of `Tests/VehicleCore/data/brand_words.txt` (the one list: `Test_Brands` reads it too); `audit-selftest` is its own test. Exit code 1 while any hit is left. The git history before 2026-10-27 still holds the old files (local only, never pushed).
