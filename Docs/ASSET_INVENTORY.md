# Asset inventory (Unreal project)

Every pack in `Content/` and where it goes. Fab packs stay exactly as installed (see ARTIST_GUIDE.md); we use them
through our own materials, instances, Blueprints and PCG graphs under `/Game/HimalayanTruckSim/`. Rule from the
Unity project: a technical pass is not approval; each asset is judged on the look next to the best asset and the
reference photos before it goes in front of the player, and a rejected one is not used.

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

## Gaps (nothing in the project covers these yet)
- Himalayan conifers: chir pine, deodar, spruce, oak / rhododendron forest (the free Quixel Megaplants pines and the
  Unity project's owned Forst conifers are the candidates).
- Indian vehicles and lorries for traffic (the Unity project's Monal / Yak / Markhor player trucks come over as FBX).
- Indian road furniture: BRO yellow-black parapets, km stones (NH yellow, SH green), Indian sign faces.
- Village and town buildings (Kumaoni stone-and-slate houses, bazaars, temples, dhabas).
