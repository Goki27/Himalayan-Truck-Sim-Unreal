# Asset inventory (Unreal project)

Every pack in `Content/` and where it goes. Fab packs stay exactly as installed (see ARTIST_GUIDE.md); we use them
through our own materials, instances, Blueprints and PCG graphs under `/Game/HimalayanTruckSim/`. Rule from the
Unity project: a technical pass is not approval; each asset is judged on the look next to the best asset and the
reference photos before it goes in front of the player, and a rejected one is not used.

**Update 2026-10-23:** the table below is the 2026-10-18 snapshot. Since then packs were added (Desktop_Trees_60, PN_*, STF, AsphaltMat,
Modular_Rural_Cabin, Fab) and the Content root was cleaned: CitySampleVehicles, VehicleVarietyPack, StylizedBridge, Street_Props_Pack_V1,
TrafficSignPackVOL1, IndustrialPropsPack, JVAD3D_SimpleWaterPuddles, GranularToolkit (and 4 more) sit in `D:\HimalayanTruckSim_UE\_quarantine\2026-10-23\Content`
because nothing referenced them; Desktop_Trees_60, PN_interactiveSpruceForest, Iceland_Environment and STF live in `Content/ThirdParty` (AsphaltMat and
TileableForestRoad stay at the root: their paths are hard-coded in the plugin C++). Which pack is used by what, and how to put one
back: `PROJECT_STRUCTURE.md`.

Checked 2026-10-18 evening (asset registry counts; the producer added these from his Fab account).

| Pack | What is in it | Use in the game | Status |
|---|---|---|---|
| Iceland_Environment | realistic textures (grass, forest ground, dirt, 2 mountain rocks, eroded, plateau, snow, mossy creek stones), 14 mountain / crest meshes, 5 landscape grass types, auto landscape material, RVT setup | **in use:** textures drive the Kumaon landscape material `M_HTS_LandscapeAuto` (grass / forest floor / triplanar rock / snow by real altitude and slope). Next: its grass types for near-camera grass; mountain meshes as far backdrop past the map edge | in use |
| StylizedBridge | 470 meshes: road and rail bridges (concrete, iron trusses, modular), rocks and river stones, birch, eucalyptus, locust trees, bushes, grass fields; road material; water/river materials; 125 Blueprints | bridges over the Kosi, Gaula, Saryu, Ramganga, Kali (where road fill > 8 m); river stones and verge rocks; eucalyptus for the Terai plains, birch (bhojpatra) near the tree line. **Look check needed:** the pack is stylised; only pieces that pass next to real photos are used | road material in use (v1); rest pending look check |
| TileableForestRoad | one tileable forest dirt path mesh + PBR material | road shoulders (in use), village and forest tracks, mud patches | in use |
| Street_Props_Pack_V1 | barriers (several styles), fences, bus stops, benches, signs, pylons, lanterns, pallets, piers | crash barriers on valley sides where there is no BRO parapet, bus stops in towns and villages, fences around depots, roadside clutter | planned (road dressing pass) |
| TrafficSignPackVOL1 | cones, drums, stop / no entry / speed limit / road work signs, traffic lights, hydrant | road works and landslide-clearing sites, police checkposts, traffic lights in Haldwani and Rudrapur. Indian sign faces come later as our own textures on these meshes | planned |
| IndustrialPropsPack | Nanite + low-poly barrels, LPG / gas cylinders, jerry cans, pallets, tyres, cones, road barrier, oil lamp | dhabas (LPG cylinders, tyres), fuel stations, freight depots, breakdown scenes | planned |
| JVAD3D_SimpleWaterPuddles | puddle material instances (8 variants) | wet roads in the monsoon and after rain (The Bus look), puddles at dhabas and on broken stretches | planned (weather pass) |
| CitySampleVehicles | 6 Chaos vehicles (van, cars, truck) with skeletal meshes, LODs, physics assets | traffic cars and vans in the plains towns until Indian vehicles arrive; reference for Chaos vehicle setup | planned (traffic pass) |
| VehicleVarietyPack | hatchback, pickup, SUV, sports car, box truck + chassis (Chaos, skeletal) | traffic (hatchback, pickup, SUV are close to what drives in Kumaon); the box truck as a light goods vehicle | planned (traffic pass) |
| GranularToolkit | MetaSound granular synth sources incl. `MSS_GranularVehicle` | base for the live engine sound (rpm / load driven) | planned (audio pass) |

## Producer-supplied Indian assets (assets/indian -> Data/Assets/Indian -> /Game/HimalayanTruckSim/Indian)
Prepared by `Tools/blender/prepare_assets.py` (scale to real size, Z up / -Y forward, ground-shadow planes and brand
marks removed, one mesh, textures renamed) and imported by `Tools/kumaon/ue_import_indian.py` (Nanite over 50 k tris).
**Naming rule (producer, 2026-10-18): no brand or source names in the game.** Every asset gets a generic name from
`Docs/Research/AssetOriginals/names.json` (Car_Hatch_A, Car_SUV_B, Van_Panel_A, AutoRickshaw_A, House_Village_A, Shop_TeaStall_A,
...). Materials are M_IN_<Name>_NN, textures T_IN_<Name>_NN. The original folder name and licence text are kept only in
`manifest.json` (credits). New drops get New_<Category>_NN until they are named. Folder re-scanned every 30-40 min.
Real-car shapes stay recognisable even without badges: they are traffic only, never the player's or a store vehicle,
and every logo / plate / badge is removed.
Contact sheet: `Data/Assets/Indian/contact_sheet.png` (each model next to a 1.8 m red reference block).

## Producer-downloaded trees (assets/tree, outside the project; 2026-10-26, licence verdict)
Raw downloads stay in `D:\HimalayanTruckSim_UE\assets\tree` (482 MB, not in git). Neither zip holds a licence or readme file (and no executable: model, texture and metadata files only); the origin was found from the file metadata and the web pages.

| Folder | What it is | Author, source, licence | Verdict |
|---|---|---|---|
| `cedar-tree` (`Cedar.zip`: `SM_Cedar.fbx` 20.7k triangles LOD0, `SM_Cedar_.fbx` LOD1, `SM_Cedar__.fbx` impostor plane, `T_Impostor_Cedar(_N).png` 2048 octahedral atlas, bark 512 x 2048, branches 2048 x 2048 with 4 branch clusters) | Siberian cedar pine, Pinus sibirica (long five-needle bundles); NOT Cedrus deodara | "Cedar tree" by Georgeous (@intice184), Sketchfab, published 2025-08-21, CC BY 4.0; the FBX carries the maker's project path (`Water&Fire content\Vegetation\Trees`), no watermark in the textures | **Usable commercially with credit** (line in `CREDITS.md`). Botany: a visual stand-in for the deodar and the Himalayan blue pine (Pinus wallichiana has the same drooping five-needle bundles), tinted and shaped for that; to be named "cedar pine" in the notes, not "deodar" |
| `ja19-tsuga-diversifolia-japanese-hemlock` (`primary upload.zip`: `TsugaDiversifolia-Master.fbx` 200 MB, 447,622 polygons, bark 1024 x 4096, leaf cards 1024) | Japanese hemlock, Tsuga diversifolia (XfrogPlants library Japan, JA19) | publisher xfrog (XfrogPlants), CGTrader free model "2021 Japanese Hemlock - Tsuga Diversifolia", 2021-01-15, Royalty Free License (no AI); the FBX points at an Xfrog staff Dropbox folder | **Usable as is in the game** (incorporated product; the raw model never ships or goes into git; no AI training). Botany: a stand-in for Tsuga dumosa (Himalayan hemlock); the real tree has longer drooping branchlets; leaf textures at most 1024 so no resizing needed |

The two downloads are the ones the Fab "Cedar and Tsuga" plants the producer cannot buy would have replaced; our deodar (Cedrus deodara) is still a stand-in. Game meshes: `Content/HimalayanTruckSim/Vegetation/Trees/CO_Deodar_01..04`, `CO_Hemlock_01..03` (see `HTS_WORLDGEN_PLUGIN.md`, row I129).

## Gaps (nothing in the project covers these yet)
- Himalayan conifers: chir pine, spruce and (since 2026-10-27, stand-ins: Siberian cedar pine for the deodar, Japanese hemlock for Tsuga dumosa, `HTS_WORLDGEN_PLUGIN.md` I129) deodar and hemlock are in the forest; still missing: a real Cedrus deodara with drooping branch tips, oak / rhododendron forest.
- Indian vehicles and lorries for traffic (the Unity project's Monal / Yak / Markhor player trucks come over as FBX).
- Indian road furniture: BRO yellow-black parapets, km stones (NH yellow, SH green), Indian sign faces.
- Village and town buildings (Kumaoni stone-and-slate houses, bazaars, temples, dhabas).
