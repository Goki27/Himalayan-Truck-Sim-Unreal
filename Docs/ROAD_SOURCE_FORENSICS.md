# Road source forensics (Phase 1 of the producer directive of 29 Oct 2026)

What the road network of the Kumaon level is made from, the stages that change it, and every place where the 19:1 / 10:1 compression and artificial widening enter. **No behaviour has been changed.** Phase 2 (the real-scale corridor) builds on these findings; it is a separate section at the end.

Status labels: **Verified** = read in the source or measured on disk by this session; **Agent** = found by a read-only search agent, with spot checks marked; **Inferred** = derived, not proven.

Session: road-1to1 side session, 29 Oct 2026. Sources: the main tree at `194a81996`, run folder `scratch/uk_out/rb13` (the network in the level since 29 Oct 10:45), `scratch/net_uk_v5`.

---

## 1. Datasets on disk

### 1.1 OpenStreetMap (Verified)

All three extracts sit in `Data/Raw/osm/geofabrik/`. Each `.txt` file next to it holds the download URL, the server date and the size.

| File | Geofabrik URL | Server Last-Modified | Downloaded (local) | Bytes | SHA-256 |
|---|---|---|---|---|---|
| `central-zone.osm.pbf` | `asia/india/central-zone-latest.osm.pbf` | Tue 20 Oct 2026 10:47:16 GMT | 2026-10-21 00:43:26 | 351,838,534 | `6243ab7d945cd66f52b3e9d4e1e40b1e75c6097d4c05ed8cd911c53eb93f1e44` |
| `northern-zone.osm.pbf` | `asia/india/northern-zone-latest.osm.pbf` | Tue 20 Oct 2026 10:53:50 GMT | 2026-10-21 00:39:30 | 224,063,634 | `c10267be450fde43d7de6e1c6d30abc737bd35184aa0f30299541a83a2e8b5ca` |
| `nepal.osm.pbf` | `asia/nepal-latest.osm.pbf` | Tue 20 Oct 2026 09:07:50 GMT | 2026-10-21 00:40:09 | 414,682,709 | `b2ad65670dfa5d7b20f032cfe13d9753fde127848a861a81a35ea67ee49f35c0` |

- **Date correction.** Earlier documents give 2026-10-19. The metadata on disk says the files were downloaded on 21 Oct 00:39-00:43 local time, from server copies dated 20 Oct.
- **OSM data date: 2026-10-19 20:21:11 UTC.** This is the replication timestamp in the `OSMHeader` blob of both Indian zone files (written by osmium 1.16.0), read by the Phase 2 extractor (§9). The 19:1 chain's extractor skips the header, which explains the "19 Oct" in earlier documents.
- **No other OSM data is on disk.** These are the only OSM extracts. The Python extractor and the C++ `ExtractOsm` both read them (`Docs/OSM_DATA_STEP.md`; `scratch/net_uk_v5/README.txt`).
- **v4 input: Inferred.** That `net_uk_v4.json` (written 21 Oct 08:16, after the download) came from these same files is an inference. The Python extract log of that run was not found.

### 1.2 Elevation (Verified)

- **Dataset:** SRTM GL1, 1 arc-second, about 30 m.
  - Fetched by `Tools/osm/fetch_srtm.py` from the AWS Open Data bucket `elevation-tiles-prod/skadi`.
  - Format: `.hgt.gz`, big-endian int16, 3601 × 3601 per tile.
- **What is on disk:** 68 tiles in `Data/Raw/dem/`, N27-N36 × E075-E084. They were fetched on 18, 21 and 23 Oct.
- **The corridor tile:** Almora, Ranikhet, Bhowali and Kainchi all lie in one tile, `N29E079.hgt.gz` (fetched 18 Oct 19:43).
  - SHA-256: `6e16aec11401c587f045f25a6a434aa76dacae73dcdedfa591e5bfe07c4b82e1`.
- **Datum:**
  - Horizontal: WGS 84.
  - Vertical: EGM96 orthometric heights (geoid).
  - Model type: a surface model (forest canopy and buildings included), not bare earth.
- **Accuracy.** The mission specification gives 16 m absolute vertical (LE90) and 20 m horizontal (CE90). The assessment §E.2 has the sources.
- **How the level uses it.** The level does not use SRTM directly. It uses `Data/Generated/uttarakhand/kumaon_base.r16`, made by `FHtsTerrainGen` (`HtsTerrainGen.cpp:147-162`):
  - SRTM is resampled bilinearly at 2 game-metre vertices, which is 38 m real;
  - heights are divided by `VScale` 10;
  - ridged noise up to 3 game metres is added on steep ground (`AddDetail`, `:168-212`).

### 1.3 Other inputs of a road run (Verified, from the rb13 command line, `scratch/uk_out/rb13/log.txt:32`)

```
-Task=Generate -Network=scratch/uk_out/net_uk_v4.json -Base=Data/Generated/uttarakhand/kumaon_base.r16 -Inputs=scratch/inputs_rb2
-Lat0=29.95 -Lon0=79.3 -RoadGraph -Places=Data/Regions/uttarakhand/building_places.json ...   (binary: HtsDevLook)
```

`scratch/inputs_rb2` holds:
- `kumaon_roads_numbered.json` (6,983 numbered roads used by the restore stage);
- rivers;
- lakes;
- OSM bridges and tunnels;
- landmark placements;
- infra pads.

## 2. Which network do the rb runs start from? Resolved: `net_uk_v4.json` (Python)

- **The deciding evidence.** The rb13 log reads `network file D:/.../scratch/uk_out/net_uk_v4.json: 83715 roads, 18342 junctions, 1646.5 km` (log line 1599). It loads `net_uk_v4.json` as `-Network=`.
- **What v4 is.** The `kumaon_roads.json` of the **Python chain** of 2026-10-21 (`Tools/roads/network.py` → `Tools/kumaon/route_roads.py` → `finalize_roads.py` → `structures.py`).
  - SHA-256: `ce30c2c28c506288e74313cfb04fd615f3b043be466d9729570123ba30c7092a`.
  - Size: 49,887,994 bytes.
- **What v5 is.** `scratch/net_uk_v5/net_uk_v5.json` (23 Oct) is the C++ port of that chain on the same map files. It is equal to the **current** Python code in every field except the tags.
  - v5 is not equal to v4: the Python code changed after 21 Oct (the chain-aware stub rule). v5 has 89,089 roads, 1,676.9 km; v4 has 83,715 roads, 1,646.5 km.
  - The switch to v5 was never made. It needs the producer's decision on register row I111.
- **Consequence.** The road geometry of every rb run so far (rb2 … rb14) depends on a Python snapshot that no current code reproduces. v4 carries no tags at all: no way id, no maxspeed, no oneway, no access.

## 3. Pipeline, OSM to the baked level (Verified for the stage list; numbers from rb13)

```
Geofabrik .osm.pbf (3 files, 20 Oct)            SRTM GL1 tiles (EGM96, 30 m, DSM)
        |                                                   |
 [1] ExtractOsm / pbf_extract.py                     [T] BuildHeightmap (FHtsTerrainGen)
     roads.json: ways + kept tags (KEEP list)           kumaon_base.r16 / _z.npy  (/VScale 10, +noise, 38 m real grid)
        |                                                   |
 [2] BuildRoadNetwork / network.py   <-- equirectangular /HScale 19, class table width,      |
     simplify 4 m (=76 m real), Chaikin x2, Gaussian sigma 3-6 m (=57-114 m real),            |
     resample 5 m, FitProfile (class grade cap), dual = 2 x class width                       |
        |                                                                                     |
 [3] RouteRoads / route_roads.py     bends tighter than RouteRmin 8-12 m re-laid by A* (4 m grid)
        |
 [4] FinalizeRepair, FinalizePads (parts 2-4), DataStructures / finalize_roads.py + structures.py
     thinning: 528,862 built pieces -> 87,429; islands 354 km dropped; LimitCurvature; joints smoothed;
     viaducts/tunnels/decks from the (compressed) profile
        |
     net_uk_v4.json  (Python, 21 Oct)   [ net_uk_v5.json = C++ port, unused ]
        |
 [5] Generate: PrepareNetwork (HtsRoadMesher.cpp:182-725)
     Sanitize -> WidenRoads (two-truck floor) -> WeldChains -> Duplicates -> Snap/Topology/Loops/Gaps ->
     LinkFreeEnds -> LinkSameRefEnds -> RestoreMainRoads (+WidenRoads again) -> MergeThroughNodes ->
     OpenBends -> RelaxGrades -> MarkStackedLegs -> SplitCrossings -> Water/OSM bridges/tunnels ->
     deck links -> late links / DropDeadEndStubs -> BridgeJointGaps -> Restore (2nd) ->
     Switchbacks::Lengthen -> OpenBends (late) -> LiftDecksOverRoads -> ReconcileStructureHeights ->
     DropMicroRoads -> Grades::SolveNetwork (taut string) -> CloseSteepLinks -> Hairpins::WidenApexes
        |                                       \
 [6] Carve (HtsCarver) into the landscape       [7] Strips + pads + cells (HtsStrip, HtsPadBuilder, HtsMeshCells)
     edit layer, Width/2+shoulder+2.2 m drain        fold guard narrows the inside of tight bends; apex extra
        |                                               |                      \
        |                                      [8] Collision = render tris     [9] Lane graph (HtsRoadGraph):
        |                                          (complex-as-simple)            width MEASURED from strip
        |                                               |                          vertices after the fold guard
 [10] Acceptance (HtsAcceptance, 91 tests) ------------ + -------------------------/
        |
 [11] Import into the Kumaon level: Hts.WorldGen.ImportCells, landscape replace, furniture, etc. (rebake_level.sh)
```

### 3.1 What each stage does to a road on rb13 (Verified, `rb13/log.txt`)

| Stage | Effect on rb13 |
|---|---|
| input | 83,715 roads, 1,646.1 km |
| **WidenRoads** | **81,548 roads widened to the class floor** (7.20 / 6.60 / 6.00 / 5.60 / 5.40 / 4.40 m); later calls widen another 613 + 40 + 32 |
| Duplicates | 5,734 roads dropped (they lie on a wider road) |
| stub loops, gaps, topology | 83,715 → 31,656 roads by merges and drops (km 1,646 → 1,527) |
| free-end links, restore | +125 km of invented links and restored main roads |
| MergeThroughNodes | 5,557 two-arm nodes redrawn as curves |
| **OpenBends** (twice) | 9,509 + 609 roads bent open, 83,457 + 2,641 points moved, by up to 15.3 m game (≈ 290 m real) |
| RelaxGrades | 87 roads re-profiled (by up to 7 m) |
| **Switchbacks** | 8 highways lengthened with invented hairpins (678 m game ≈ 12.9 km real); 4 had no room |
| **WidenApexes** | 262 apexes widened (up to 3 m, 9 m on numbered roads), 253 on the carved network |
| Lane graph | 29,328 roads, 1,555.5 km |
| Acceptance | N09 PASS, N18 PASS (trivial: every road was floored); N46 16,099 m too steep; N47 1,648 hairpins the truck cannot turn; N40 1,482 m "missing" |

## 4. Every place the compression enters (Agent report, spot-checked lines marked ✔)

### 4.1 Definition

- **`HtsGeoRef.h:12-23` ✔**
  - Scale: `HScale 19`, `VScale 10`.
  - Projection: equirectangular, `MetresPerDegLat 110574` (the equator value; 0.25 % short at 30 N), `MetresPerDegLon = 111320·cos(Lat0)`.
  - Landscape: 8129 vertices × 2 m = 16.256 km game.
  - U16 height range: ZScale 160 / ActorZ 400, so −9.6 … 809.6 game m. **At 1:1 vertical that is only 810 m of relief.**
  - Default origin: 29.60 / 79.88 (the old Kumaon centre). The active region is centred at 29.95 / 79.30.
- **Data files:** `Data/Regions/regions.json:3-4` (`h_scale 19`, `v_scale 10`), `Data/World/world_map.json:4-5`, `accuracy_places.json:7-8`, `signs_manifest.json:7`, `Data/Jobs/economy.json:4` (`clock_scale 19`).
- **Gap: nothing reads `h_scale` / `v_scale` from `regions.json` into `FHtsGeoRef`.** Only `-HScale=` exists on two commands (`HtsRoadBuildCommand.cpp:34`, `HtsOsmExtractCommand.cpp:129`). There is no VScale override anywhere.
- **Second copy:** `Source/HimalayanTruckSim/World/Core/HtsWorldGeo.h:57-68` (game module). **Third copy:** `HtsSignsInput.h:18-22`. **Python:** `Tools/kumaon/mapspec.py:8-17`, `geo.py`.

### 4.2 Hard-coded 19 or 10 that bypass the georef (bugs at any scale other than 19:1)

- **Hard-coded 19:**
  - `HtsNetworkOps.cpp:1019, 1186, 1576, 1587, 1762` ✔ (`RealMetres = L * 19.0`)
  - `HtsNetworkSimplify.cpp:809, 821` ✔
  - `Source/.../Vehicle/HtsDriveHud.cpp:520` (distance to destination × 19)
- **Hard-coded 10:**
  - `HtsBuildingPlacer.cpp:962` (`P.Z * 10.0`)
  - `World/HtsWeatherTestScene.cpp:60` (× 0.1)
- **Self tests with 19 built in:** `HtsSelfTest.cpp:71,79`, `HtsSelfTestBridges.cpp:198`, `HtsSelfTestEnds.cpp:46`, `HtsOsmBridgeFileTests.inc:41,49`, `HtsTerrainTests.inc:238`, `HtsEnvWaterTests.inc:125`, `HtsRoadBuildSelfTest.cpp:211`.
- **Python with 19 hard-coded:** `Tools/roads/place_signs.py:20`, `signlib.py:7`.

### 4.3 Game-module consumers of the scale (outside the generator)

- `Jobs/Core/HtsJobsTrip.h:17`: TripMeter(19, 10).
- `HtsJobsRoutes.cpp:194-197`: km, climb, and max grade × V/H.
- `HtsJobsData.h:64`: ClockScale 19.
- `Vehicle/HtsTruckPawn.h:73`: AltitudeScale 10 (altitude, wind).
- `World/HtsSkyWeatherActor.h:148`: AltitudeScale 10, cloud base.
- `World/HtsSkyWeatherActor.h:171`: AerialPerspectiveScale 8 ("1:19 distances").
- `UI/SHtsWorldMapView.cpp:521,555,920`: map legend "1:19 across, 1:10 up".
- **`Vehicle/Core/HtsVehTypes.h:76` ✔ `BrakeHeatScale`.** The comment says to set it to 10 because the map drops 10× less height. Physics compensating for geography.

### 4.4 Constants in game metres that were tuned for the compressed map (Agent; ✔ = spot-checked)

These must be re-derived, not divided by 19, when a 1:1 map uses the same code.

- **Road classes** (`HtsRoadClasses.cpp:20-25` ✔):
  - widths 7 / 5.5 / 3.75 / 3.75 / 3 / 2.6 m are real (IRC-like);
  - grades 0.10-0.18 are game grades (×0.526 real);
  - smoothing σ 3-6 m = 57-114 m real.
- **Road build:** simplify 4 m (76 m real), resample 5 m, Chaikin × 2 (`HtsRoadBuild.cpp:23-24, 594-598`).
- **Router:** the whole stage exists because of the squeeze (`HtsRouteRoads.h:9`): RouteRmin 8-12, corridor 120-150, comfort 0.07-0.14.
- **OpenBends:**
  - MaxShift 12 / 20 m (`HtsNetworkOps.h:214-222`);
  - the comment at `:207` says "squeezed 19 times";
  - MinRadius 6-9 m.
- **Switchbacks:** the whole stage is a squeeze artefact (`HtsSwitchbacks.h:8`); MaxGrade 0.13, radius 14 m.
- **Grades:**
  - `HtsGrades.h:47-55`: NH/SH 0.14 = 7.4 % real; comment at `:2-3`;
  - N46 limit 0.14 (`HtsAcceptance.cpp:623-664`);
  - many trigger and limit values in `HtsNetworkOps.h`.
- **Structures** (`HtsDataStructures.cpp:23`): fill 12 m, cut 16 m, run 40 m. These trigger decks and tunnels against relief that is 1.9× steeper than real.
  - `MinDeckM 28/24/20/16` exists because a 20 m bridge is 1 m at 1:19.
- **Carve:** MaxBandM 50 (`HtsCarver.cpp:30-44`); FinalizeClearance SlopeMax 0.8.
- **Distances:**
  - `HtsNetworkOps.h` reach, snap and detour (40-3000 m game);
  - `HtsBuildings.h:79` 100 m;
  - signs 1200/2000 m;
  - `HtsEconomySubsystem.cpp:18` arrival 60 m;
  - traffic plugin height-separation rules for squeeze-stacked legs (`HtsTrafficGround.h:4`, `HtsWorld.h:83`, `HtsRoad.cpp:130`).

### 4.5 Projection
- **The equirectangular projection is implemented four times:** `HtsGeoRef.h`, `geo.py`, `HtsWorldGeo.h`, `HtsSignsInput.h`.
- **Its error** (`Docs/MAP_ACCURACY.md` B1-B4): +1.37 % / −1.43 % east-west at the map edges, −0.25 % north-south.
- **No transverse Mercator or UTM code exists** in HtsWorldGen, Source or Tools.
  - The only UTM is in third-party RoadBuilder (`OSMActor.cpp:146`, EPSG:32651 Shanghai, unused).
  - A Lambert conic (Survey of India) is used only by the world-map UI.

## 5. Every width floor, widening or narrowing (Agent report; ✔ = spot-checked)

### 5.1 How width is set

**The OSM `width` tag is never used.**
- It is extracted (`HtsOsmExtract.cpp:80` ✔) and then never read.
- `lanes` only sets the graph's lane **count** (`HtsRoadGraph.cpp:126-145`).

The only source of width is the class table:
- `HtsRoadBuild.cpp:631` ✔ `R.Width = Spec.Width * (bDual ? 2 : 1)`;
- the Python equivalent: `Tools/roads/network.py:208`.

A missing width in the network JSON becomes 3.75 (`HtsRoadNetwork.cpp:124`). A non-finite width becomes the class width (`HtsNetworkOps.cpp:2900`).

### 5.2 Enlargements (each one raises a road above its data)

| # | Where | What | Default | Switch |
|---|---|---|---|---|
| W1 | `HtsNetworkOps.h:360-375` ✔, `HtsNetworkOps.cpp:1771-1783` ✔ | **`WidenRoads`**: every non-dual carriageway is raised to at least `MinM {7.2, 6.6, 6.0, 5.6, 5.4, 4.4}`. `TruckM 2.65`, `PassGapM 0.1` ("two trucks pass"). rb13: 81,548 of 83,715 roads. | on | `-NoWiden`, `-WidthScale=`, `-WidthExtra=`, `-TruckWidth=`, `-PassGap=` (`HtsGenerate.cpp:142-150`, `HtsMeshCommand.cpp:41-43`) |
| W2 | `HtsWorldGenSettings.h:42-77`, `.cpp:15-27` | The **same floor table again**, as Project Settings (`MinNhM..MinTrkM`, `RoadWidthScale`, `ExtraCarriagewayM`). They override the command line. **A hidden second copy of the floor.** | same values | editor settings |
| W3 | `HtsRoadMesher.cpp:364` region | `WidenRoads` re-applied to restored roads (rb13: 613 + 40 + 32) | on | as W1 |
| W4 | `HtsNetworkSimplify.cpp:442`, `HtsRoadMesher.cpp:1019` | Joint-gap and connector roads take `max(A.Width, B.Width)` | on | — |
| W5 | `HtsNetworkSimplify.cpp:814` | Restored skeleton roads copy the skeleton width | on | — |
| W6 | `HtsHairpins.cpp:297-350`, `HtsHairpins.h:13-45` ✔ | **`WidenApexes`** (D-HP1): the outer apex is widened by up to 3 m, or 9 m on classes 0-2, for an assumed truck (inner radius 11.5, width 2.5, front 6.2, margin 0.3). It runs twice (`HtsGenerate.cpp:398-406`). rb13: 262 + 253. | on | `-NoApexes` |
| W7 | `HtsRoadBuild.cpp:631` | A dual carriageway gets 2 × class width; the reverse way is dropped | on | — |
| W8 | `HtsStrip.cpp:153-154, 216-225` | Mesh half-width = `Width/2 + class Shoulder` (1.5 / 1.5 / 1.5 / 1.0 / 0.6 / 0). The shoulder is added to every road, even where no shoulder is mapped. | on | — |
| W9 | `HtsCarver.cpp:30-36, 680-682` | The carve adds `DrainM 2.2` of flat verge, plus a 50 m band, to Width/2 + Shoulder | on | — |
| W10 | `HtsStrip.cpp:301-323`, `HtsCarver.cpp:1128-1142` | The apex extra (W6) is added to the mesh's outer column and to the carve | on | `-NoApexes` |
| W11 | `HtsStrip.cpp:422-461` | Skirt / apron under the edges, 0.6 m (up to 8 m) | on | — |
| W12 | `HtsPadBuilder.cpp:872, 1003`, `HtsRoadMesher.cpp:990` | Junction pads: morphological close with `FilletM 5-2.6`; dead-end turning areas of radius 3.8-7 m | on | — |
| W13 | `HtsRoadGraph.cpp:1243-1360` | Passing places as graph metadata wherever (El − Hw) + verge ≥ 2.2 m. **They come from the shoulder and apex enlargements, not from evidence.** | on | — |

### 5.3 Narrowing (the other way: the mesh is narrower than its data)

- **Fold guard** (`HtsStrip.cpp:247-283, 274, 321`). The inside of tight bends is pulled in to `min(0.85 / mean curvature over 6 m, 1/κ)`. It is always on, with no switch.
  - The strip records narrowing below `TwoTrucksM` (`HtsStrip.cpp:286-296`).
- **Game runtime** (`HtsTraffic/.../HtsRoad.cpp:338-362`): the traffic core takes the **narrowest** hw / el / er in each 2 m cell.

### 5.4 Smoothing, simplifying and flattening (geometry)

| Stage | File | Effect |
|---|---|---|
| Douglas-Peucker 4 m, Chaikin × 2, Gaussian σ 3-6 m, resample 5 m | `HtsRoadBuild.cpp:594-598`, `HtsRoadBuildGeom.cpp:259-275` | bends smoothed over 57-114 m real |
| FitProfile (class grade cap) | `HtsRoadBuild.cpp:613` | vertical profile flattened to the game grade cap |
| A* re-lay of tight bends | `HtsRouteRoads.cpp:32, 236-238` | real hairpins replaced by routed curves |
| LimitCurvature, SmoothJoints | `HtsFinalizePads.cpp:29, 486-490`, `HtsFinalizeHeal.cpp:21, 110-160` | radius floors 6-9 m |
| MergeThroughNodes fillets | `HtsNetworkOps.cpp:299-410` | two-arm nodes redrawn |
| OpenBends × 2 | `HtsNetworkSimplify.cpp:213-400` | points moved up to 12 / 20 m game |
| RelaxGrades, Grades::SolveNetwork (taut string), CloseSteepLinks | `HtsNetworkOps.h:258-265`, `HtsGrades.h:44-56` | grades capped at 14 / 15.5 % game |
| Switchbacks | `HtsSwitchbacks.h:15-30` | invented hairpins |
| Duplicates, stub loops, dead-end stubs, islands (finalize) | `HtsNetworkOps.cpp:662`, `HtsFinalizeIslands.cpp` | real roads dropped (354 km of islands in finalize) |
| Strip Catmull-Rom resample | `HtsStrip.cpp:63-100, 149` | 0.9-2.5 m stations |

### 5.5 Mesh, collision and graph: one field, three different widths

- **Mesh:** `Width/2 + Shoulder`, minus the fold guard, plus the apex.
- **Collision:** the same triangles (`HtsCellImport.cpp:157, 200-203`, complex-as-simple).
- **Carve:** Width/2 + Shoulder + 2.2 m. It has no fold guard and follows the network polyline, not the strip's spline.
- **Lane graph:** does **not** read `Width`. It measures the strip's carriageway columns after the fold guard: `Hw = max(0.25, min(EdgeL, EdgeR))` (`HtsRoadGraph.cpp:400`). Lane width = 2·Hw / lanes.
- **Player autopilot:** ignores all of it. `HtsVehAutopilot.h:40` hard-codes `RoadHalfWidthM 3.6`.

### 5.6 Python, importers and tests

- **Python:** no Python stage widens roads. `roadspec.py:12-18` holds the same class table; the dual rule is at `network.py:208`. `gen_roads.py` (legacy mesh) has its own fold guard and fillets.
- **Importers:** they do not change width (`HtsCellImport.cpp` imports the triangles as they are).
- **Acceptance:** two tests enforce the floor.
  - N09 (`HtsAcceptance.cpp:583-586` ✔): width ≥ WantM.
  - N18 (`:589-596` ✔): Width + 2·Shoulder ≥ 5.4.

### 5.7 Do rb13 / rb14 inherit them? **Yes, all of them.**

- **rb13** ran with the defaults: W1-W13 on, no `-NoWiden`, no `-NoApexes` (command line above). Its log shows each stage firing (§3.1).
- **rb14 / rb14c** (road-fixes session) used the same binary defaults plus pad clip and miter trim. Nothing in those runs turns the widening off.

## 6. Source of every major road attribute (data flow)

| Attribute | Source today | Changed by | Final consumer |
|---|---|---|---|
| Plan position (centreline) | OSM node lat/lon | equirectangular /19; DP 4 m; Chaikin; σ 3-6 m; resample 5 m; A* re-lay; LimitCurvature; fillets; OpenBends; Switchbacks; strip spline | mesh, carve, graph |
| Height | SRTM (EGM96 DSM) at 38 m real, /10, + noise | FitProfile; RelaxGrades; taut string; decks/tunnels; carve | landscape, mesh, graph |
| Class | OSM `highway` | `_link` kept apart | width table, shoulder, grades, sigma |
| Carriageway width | **class table** (OSM `width` ignored) | ×2 dual; **WidenRoads floor**; restored/joint copies; apex extra; fold guard | mesh, carve, collision; graph measures the mesh |
| Shoulder | class table | — (always added) | mesh, carve |
| Lane count | OSM `lanes` / `lanes:*`, else 1+1 | graph rules | graph |
| Oneway | OSM `oneway` | dual merge drops the reverse way | graph (v5 only; **v4 has no tags**) |
| Speed limit | OSM `maxspeed` | parsed | graph (v5 only) |
| Access / hgv / maxheight / maxweight | OSM | parsed into bits and limits | graph (v5 only); unused in routing |
| Surface / smoothness / tracktype | OSM | stored | unused (condition from other rules) |
| Bridge / tunnel | OSM `bridge` / `tunnel` + profile rules (12 m fill, 16 m cut, rivers) | clearance filter drops 2,485 map flags | decks, carve openings |
| `incline`, `lit`, `highway=street_lamp`, bus stops | **ignored** | — | — |
| Passing places | **invented** from shoulder + apex room | — | graph metadata |

## 7. Answers to the directive's Part 2.1 questions

| Question | Answer |
|---|---|
| Exact source datasets and OSM versions | §1: Geofabrik central-zone / northern-zone / nepal, server 20 Oct 2026, hashes above; SRTM GL1 skadi tiles, hashes for N29E079 |
| Pipeline OSM → current network | §3 |
| v4 vs v5 | §2: rb13 starts from Python `net_uk_v4.json`; v5 is unused |
| Where compression happens | §4 |
| Every global minimum width | §5.2 W1 (and its hidden copy W2), W3; acceptance N09/N18 enforce it |
| Stages that enlarge, flatten, simplify or modify | §5.2-5.4 |
| Do rb13 and later inherit them? | §5.7: yes |

## 8. Consequences for the real-scale work (decisions taken in this session)

1. **The corridor does not start from v4, v5 or any cooked file.** It starts from the Geofabrik `.osm.pbf` and the SRTM tile, with hashes recorded.
2. **The current `Generate` cannot be run at 1:1 by changing `HScale`:**
   - 19 is hard-coded in 7 places;
   - VScale has no override;
   - the U16 landscape range is only 810 m;
   - the landscape is only 16 km;
   - about 60 constants are tuned to the squeeze, and whole stages exist only because of it (router, switchbacks, OpenBends, structures thresholds).

   The corridor therefore gets its own source-true data stage (projection, DEM, widths, tags), and every geometry stage it uses is listed with its tolerance. Re-using the mesher at 1:1 means re-deriving those constants, stage by stage, with tests. It is not a flag.
3. **Width is one record per road** (source value, unit, timestamp, method, confidence, final). Mesh, collision and graph read the same final value. No floor, no shoulder unless mapped or explicitly estimated, no fold-guard squeeze: a bend too tight for its width is reported, not hidden.
4. **N40** measures against the thinned input network (`HtsGenerate.cpp:372, 637` `AI.Source = &Net`). The corridor's coverage test measures against the OSM ways themselves.

---

## 9. Phase 2: real-scale corridor prototype (first acceptance run 30 Oct 2026)

Code lives in the private copy `HtsDevRoad1to1` (not in the main tree yet). Outputs are in `claude_temp/r1to1/out/`.

### 9.1 What was built

| Piece | Files (HtsWorldGenCore / Editor) | Status |
|---|---|---|
| Transverse Mercator (Krüger n⁶, Karney 2011), point scale factor, Vincenty geodesic, ground grid | `HtsGeodesy.h/.cpp` | Automated tests passed |
| Width record: source key/value/unit/timestamp, method, confidence, final, basis, note; length parser | `HtsRoadWidth.h/.cpp` | Automated tests passed |
| OSM source snapshot from the `.osm.pbf` | `HtsCorridorOsm.h/.cpp`, `-Task=CorridorExtract` | Automated tests passed; run on the real files |
| Corridor build, tag coverage, swept path, acceptance C01-C14 | `HtsCorridor.h/.cpp`, `-Task=CorridorBuild` | Automated tests passed; run on the real data |
| Self test | `-Task=CorridorSelfTest` (`HtsCorridorSelfTest.cpp`, `HtsCorridorOsmTests.inc`, `HtsCorridorBuildTests.inc`) | **147 checks, 0 failed** |

**The OSM snapshot.**
- Keeps every tag of every road way, plus each way's version and timestamp.
- Keeps every tagged node in the box: lamps, bus stops, barriers, places and the rest.
- Records each file's size, mtime, OSM replication timestamp and writer.
- Real run: box 29.30-29.80 N, 79.35-79.80 E; 2,461 road ways, 147,579 nodes (2,943 tagged); 2.6 s.
- **The OSM data date is 2026-10-19 20:21:11 UTC** (header `osmosis_replication_timestamp`, osmium 1.16.0), for both Indian zone files.

**Grid (1:1).**
- Projection: transverse Mercator on WGS 84.
- Origin and central meridian: the centre of the route's extent.
- Scale factor: k0 = 1 + h̄/R at the route's mean height h̄. Grid metres then equal ground metres there.
- Axes: x east, y north, z = SRTM GL1 height (EGM96 orthometric metres).
- Inputs are unchanged: the DEM is sampled bilinearly and nothing is scaled.

**Why not UTM 44N.** At Almora UTM 44N is 1.34° off its meridian, at k = 0.99981. Over a 1,640 m relief that adds 0.04 % (C01 test G6). A ground grid is 2 ppm from the projection.

**Processing.**
- The OSM polyline is densified to 5 m steps. Since 30 Oct (9.11) every free corner is first rounded by a circular arc, at most 6 m (OSM's positional accuracy) from the node; ends and shared nodes stay exactly. Before that: points only added on segments, no plan smoothing.
- Heights are the DEM's, smoothed with a Gaussian of σ 30 m along the road (heights only).
- Ways tagged as bridges or tunnels run straight between their end heights.

**The carriageway.**
- One width per road, from the record. The ribbon spans ±final/2 either side of the centreline.
- Collision uses the same vertices.
- The lane graph uses the same centreline and width: 2 lanes from 5.5 m when two-way, else 1.
- There is no floor, no shoulder and no fold-guard squeeze. A fold is reported (C13).

### 9.2 Corridor choice (measured, same snapshot and code)

| | **A: Almora → Ranikhet (chosen)** | B: Almora → Kainchi → Bhowali |
|---|---|---|
| Route (shortest drivable, OSM) | 44.13 km, 15 ways | 53.66 km, 17 ways |
| Heights / climb / descent | 1,139-1,798 m / 1,568 m / 1,391 m | 901-1,700 m / 2,110 m / 2,014 m |
| Hairpins (≥120° in 60 m) on the route | **45**; smallest radius 7.2 m | 30; smallest radius 6.5 m |
| Steepest grade over 500 m (DEM) | 12.0 % | 15.4 % |
| Bridge ways | 2 (Kosi) | 4 |
| Route widths | 3.00-7.00 m (narrow single-lane roads to the two-lane NH) | 3.00-7.00 m |
| Settlement streets | Almora (Lala Bazar), Kosi, Majkhali, Ranikhet | Khairna, Garampani, Kainchi, Bhowali |
| Acceptance | **16 / 16 pass** | 15 / 16 (C06: DEM cliff spikes at 2 points, 17.9 m) |

**Why A.**
- It has the most hairpins per km (1.0 per km against 0.56), so it gives the most swept-path cases.
- It has two towns with bazaar streets at both ends.
- It crosses the Kosi river.
- Its relief is smaller, so its height-factor distortion is smaller (61 ppm against 101 ppm).
- It is the corridor the producer named first.

B stays as a second test case: its larger relief and the C06 failures are useful.

### 9.3 Acceptance, corridor A (`out/almora_ranikhet/acceptance.md`)

| Test | Result | Value |
|---|---|---|
| C01 projection scale error at every vertex | PASS | 2.0 ppm (limit 10) |
| C01b grid/ground = projection × height factor, no other scale; within 1:1 tolerance | PASS | 61.4 ppm. Model residual 0.002 ppm; heights 1,088-1,859 m alone give 61 ppm (limit 200 ppm = 20 cm/km) |
| C02 every road's grid length = ground length | PASS | 52 ppm worst |
| C03 1:1 vertical (vertex z = DEM metres) | PASS | 0 m difference |
| C04 processed length = OSM length | PASS | 5e-9 ppm |
| C05 centreline offset processed vs OSM | PASS | 2e-12 m |
| C06 profile vs DEM (≤ LE90 16 m) | PASS | max 11.3 m, p50 0.90 m, p95 3.63 m |
| C07 width record on every road | PASS | 0 tagged, 6 from `lanes`, 77 class estimates |
| C07b no widening | PASS | 70 of 83 roads are below the old 5.4 m floor and stay there |
| C08 smallest centreline radius | info | 5.0 m |
| C09 hairpins vs the Tahr's real swept path | classified | 45: **43 fit** the carriageway; **2 leave it by 0.37 m and 0.59 m** (secondary roads, 3.75 m estimated, radii 16.9 m and 14.2 m); 0 need reversing. Full list in `hairpins.csv` |
| C10 collision box = mesh box, finite | PASS | 30.2 km diagonal |
| C11 coverage vs OSM (no way dropped) | PASS | 83 roads, 0 excluded |
| C12 no NaN / Inf | PASS | 0 |
| C13 ribbon folds | info | 0 stations |
| C14 route continuity | PASS | 15 legs, 0 gaps |

**The 2 hairpins that leave the carriageway** (way 120106737 at 575 m and way 684112193 at 518 m, both OSM `secondary`) are **real constraints, not widened**.

- **What the numbers say.** Both widths are a 3.75 m class estimate. Their real width is unknown: hill hairpins are often wider at the apex than the road either side.
- **In one sweep.** At full lock the Tahr's swept band (4.1 m and 4.3 m wide) crosses the carriageway edge by 0.37 m and 0.59 m. That is room the truck would take from a shoulder or verge, which is unmapped here (OSM `shoulder` 0 %).
- **If no such room exists,** the truck must shunt: stop short of the apex, reverse a few metres on the outer line, then go forward again on full lock. That is two or three sweeps, each with a smaller swept width than a single 180° sweep.
- **Who handles it.** Planning the shunt (feasibility, reverse path, clearance, no cliff-edge breach) belongs to the traffic session's reverse planner and to the physics drive. This stage only reports it.
- **Status.** Swept-path classification: automated tests passed. A shunt through these two bends: Not tested.

**The truck.** `heavy_tahr`, read from `Data/Vehicles/catalogue.json` (axles, body and cab boxes, size):
- wheelbase 5.65 m (steer axle to the tandem middle);
- front overhang 1.31 m;
- rear overhang 2.62 m;
- body width 2.81 m;
- max steer 44°.

**The swept-path model.** A low-speed steady turn in the bicycle model, with the front axle on the best path across the full carriageway and no oncoming vehicle.

**Envelope check against the traffic session** (`HtsDevTraffic`, `HtsEnvelope.cpp:212`, also read from `heavy_tahr`).
- Wheelbase 5.6453, width 2.812, rear overhang 2.6196 and steer 44° agree.
- **Front overhang: settled 30 Oct at 1.307 m in both readers.** The traffic session first centred the 9.572 m mesh length on the origin (1.40 m, parts summing to 9.66 m). Both readers now use one rule from `catalogue.json`: rear end = the deck box end, front end = rear end + `size_m`. Front 1.307 + wheelbase 5.645 + rear 2.620 = 9.572 m. Pinned by test K6 here (commit `2028b3509`) and by the traffic session's preset and tests.
- The swept-path model is the same in both: rear axle on √(R² − L²), outer front corner √((Rr + w/2)² + (L + front)²).

**Not yet compared with the physics core's turning circle.** `DRIVING.md` gives a 22.5 m outer-front diameter; this model gives 20.1 m at full lock. Reconciling the two is open.

### 9.4 Tag coverage (`out/almora_ranikhet/tag_coverage.md`)

**Region** (the snapshot box, 1,979 drivable ways, 3,346 km):
- `width`: 1 way (a 2.5 m track).
- `lanes`: 16 % of km (trunk 86 %).
- `surface`: 16 %.
- `maxspeed`: 12 %.
- `lit`: 1 way.
- `incline`, `hgv`, `maxheight`, `maxweight`, `shoulder`: 0.
- Nodes: **2 street lamps**, 3 bus stops, 6 bus stations, 4 fuel stations, 0 passing places, 0 traffic signals; 1,456 hamlets, 449 villages, 4 towns.

**Corridor A** (83 ways, 199.6 km of whole ways within 150 m of the route):
- `width` 0 %; `lanes` 16 %; `surface` 17 %; `maxspeed` 16 %; `lit` 1 way.
- Nodes: 0 street lamps, 1 bus stop, 4 bus stations, 2 fuel stations.

**Consequences.**
1. **Every carriageway width in the corridor is an estimate.** There are 6 from `lanes` and 77 class estimates, all labelled low confidence. Real widths need a source: a survey, photos with a measuring method, or OSM edits made under ODbL.
2. **OSM cannot place street lamps here.** The lighting classes of the directive (§6.3) will be "unknown" almost everywhere.

### 9.5 Reconciliation (OSM → processed → mesh → collision → graph)

| Pair | Measured on A |
|---|---|
| OSM centreline → processed centreline | offset ≤ 2e-12 m; length ratio 1 ± 5e-15 (C04 / C05) |
| processed → mesh ribbon | the centre is the processed line; half-width = final/2 at every station (by construction, guarded by C10 / C13) |
| mesh → collision | the same vertices (C10: same box) |
| processed → lane graph | same centreline, same final width, lanes from the width (2 lanes from 5.5 m when two-way) |
| profile → DEM | p50 0.90 m, p95 3.63 m, max 11.3 m |

The 19:1 chain cannot be reconciled the same way: its mesh, carve and graph read three different widths (§5.5).

### 9.6 DEM limits (known limitation)

- **SRTM GL1 is a 30 m surface model.** The steepest 100 m figure (37 % on A, 43 % on B) is canopy and cliff noise, not a road grade; the 500 m figures (12 %, 15.4 %) are plausible. A DEM is not an engineering survey.
- **What is still needed.** A road-profile fit with a stated grade bound, or a better DEM (assessment §E.2: Copernicus GLO-30 after legal review). Until then, grades from this corridor are labelled "DEM-derived".

### 9.7 What is not done yet (honest status)

| Item | Status |
|---|---|
| Corridor as its own region / level variant in the editor (landscape at 1:1, road meshes imported, collision in Chaos) | **Step 1 implemented, automated tests passed:** the 1:1 landscape heightmap on the corridor grid (`CorridorBuild -TerrainVerts=8129 -TerrainQuad=4`): `terrain.r16` + `terrain.json`. 8,129² vertices at 4 m = 32.5 km square around the route. DEM 776-2,191 m at 1:1. ZScale 280 (2.2 cm steps), actor z 1,483.5 m. The 19:1 encoding (ZScale 160, 819 m) could not hold this 1,415 m of relief. Tests K12-K13: every vertex = DEM within half a step, orientation, no clipping, file layout, refusals. **Step 2 implemented, automated tests passed, run in the private project (not yet in main):** `-Task=CreateCorridorLevel` makes a NEW World Partition map `/Game/HimalayanTruckSim/Maps/Corridor/<Name>` from `terrain.json` + `terrain.r16`: the landscape at 1:1 in the Kumaon layout (254-quad components, 2 × 2 per streaming proxy, edit layer Artist_Sculpt), the landscape material, a player start on the route (2 m above the higher of road and terrain, facing along the route). Kumaon is never loaded; an existing map, a path outside the corridor folder and a left-over actor folder are refused. `-Task=CheckCorridorLevel` reopens the saved map and checks it. Corridor A in HtsDevRoad1to1: 60 s, 1,024 components in 256 proxies, collision read-back worst 0.66 cm (0.85 cm after reload; tolerance 2.19 cm). Commits 17c4dd342, a25174e71. **Not done:** the run in main (needs the editor rebuild), a look in the editor, the road meshes at 1:1 (S5-S7 of §10), sky and lights in the level (none are placed), the landscape paint layers. The ribbons exist as `corridor.obj` only. |
| Lane-graph data, schema v2 (agreed with traffic-narrow 30 Oct) | **Implemented, automated tests passed (K14):** `CorridorBuild` writes `graph_v2.json`. Per road: geometric facts, the width record, limits as mapped (null when absent), shoulders null, edge kinds per side as runs [s0, s1, kind, slope] derived from the DEM (see 9.10), samples [s, x, y, z, hw, curv], hairpins, OSM vertices; passing places in a separate, empty list. Junctions are the shared OSM nodes. Corridor A: 83 roads, 84 junctions. **Not in game yet**: traffic reads it in its private copy. |
| Corridor road meshes, carved terrain, roads in the level | **Implemented, automated tests passed, run in the private project (not yet in main)**: see 9.10 |
| In-game drive of the Tahr through the 45 hairpins | Not tested |
| N40 of the 19:1 generator measured against OSM | **Implemented + automated tests passed** (private copy) — see §9.9 |
| Envelopes reconciled with the traffic session | Not done |
| Packaged build | Not tested |

### 9.9 N40 against OpenStreetMap (19:1 generator, register F-03)

**The change.**
- New `-OsmBaseline=<ExtractOsm roads.json>` on `Generate`.
- `FHtsAcceptanceInputs::OsmSource` and `HtsLoadOsmBaseline` (new file `HtsOsmBaseline.cpp`): the drivable ways, through the run's own georef.
- N40 walks the OSM ways instead of the input network and logs coverage per class.
- Without the switch, N40 is unchanged, and its name now says the baseline is the input network.

**Tests** (`HtsN40Tests.inc`, part of CorridorSelfTest; red seen first):
- A way dropped by the data step is invisible to the old baseline (0 m) and found by the new one (its length ± 12 m).
- Way ids above 2³¹ survive.
- A missing or non-extract file is refused.

**Run on the rb13 inputs** (`net_uk_v4.json`, `-PrepareOnly`, baseline `scratch/net_uk_v5/stage1_extract/roads.json`; `claude_temp/r1to1/out/n40`): **FAIL, 1,738.8 km** (game length) of drivable OSM ways lie more than 24 game m (456 m real) from the map.

| Class | Coverage |
|---|---|
| NH | 94.8 % |
| SH | 94.4 % |
| MDR | 93.8 % |
| ODR | 78.1 % |
| VIL | 72.4 % |
| TRK (track + service) | 66.7 % |

The old baseline reported 1.48 km for the same map. Listing which of these roads were dropped on purpose (islands, stubs, dead lanes, register I111) is still open.

### 9.8 How to run

```
bash claude_temp/r1to1/build.sh <tag>                         # builds HtsDevRoad1to1 under the editor lock
bash claude_temp/r1to1/run.sh st "-Task=CorridorSelfTest"      # 291 checks
bash claude_temp/r1to1/run.sh ex "-Task=CorridorExtract -Pbf=<central-zone.osm.pbf>;<northern-zone.osm.pbf> -Box=29.30,79.35,29.80,79.80 -Out=<snapshot.json>" 10 lock
bash claude_temp/r1to1/run.sh ca "-Task=CorridorBuild -Snapshot=<snapshot.json> -Dem=HimalayanTruckSim/Data/Raw/dem -Catalogue=HimalayanTruckSim/Data/Vehicles/catalogue.json -Truck=heavy_tahr -Buffer=150 -Name=almora_ranikhet -Waypoints=29.5971,79.6591;29.6434,79.4322 -OutDir=<folder>"
bash claude_temp/r1to1/run.sh lv "-Task=CreateCorridorLevel -Terrain=<OutDir>/terrain.json -Map=/Game/HimalayanTruckSim/Maps/Corridor/AlmoraRanikhet"   # new map, ~1 min, ~6 GB; -Material=<path> optional
bash claude_temp/r1to1/run.sh ck "-Task=CheckCorridorLevel -Terrain=<OutDir>/terrain.json -Map=/Game/HimalayanTruckSim/Maps/Corridor/AlmoraRanikhet"    # reopens the saved map, changes nothing
# roads (9.10): CorridorBuild ... -TerrainVerts=8129 -TerrainQuad=4 -Roads   -> <OutDir>/roads/ + terrain.r16 carved (terrain_dem.r16 = DEM only)
bash claude_temp/r1to1/run.sh lv "-Task=CreateCorridorLevel -Terrain=<OutDir>/terrain.json -Map=/Game/HimalayanTruckSim/Maps/Corridor/AlmoraRanikhet -Roads=<OutDir>/roads [-Replace]"   # -Replace deletes that one map, its actor folders, HLOD layers and road assets first
bash claude_temp/r1to1/run.sh ck "-Task=CheckCorridorLevel -Terrain=<OutDir>/terrain.json -Map=/Game/HimalayanTruckSim/Maps/Corridor/AlmoraRanikhet -Roads=<OutDir>/roads"   # + one actor per cell, line traces: collision = mesh
```

OSM data © OpenStreetMap contributors, ODbL 1.0. SRTM GL1: NASA / USGS.

### 9.10 Corridor roads at 1:1: edge kinds, junction heights, meshes, carve, level (30 Oct 2026)

**What was built** (HtsWorldGen; the 19:1 mesher and carve reused, not rewritten):

| Piece | Files | Status |
|---|---|---|
| Edge kinds per side in graph v2: runs `[s0, s1, kind, slope]`, kind from the DEM slope over 10 m beyond the carriageway edge: wall >= +0.35, drop <= -0.35 (design threshold), open between, structure = bridge / tunnel, unknown = no DEM; runs of 10 m or less join a neighbour | `HtsCorridor::EdgeKinds` | Automated tests passed (E1-E9, K14). Commit 2da1b4a3d |
| Junction heights: each road's heights are smoothed on their own, so two roads disagree at a shared node. Every road takes the best-ranked road's height there (bridges / tunnels, then class, then length); the correction fades over max(30 m, 1.5 dz / 5 %) so it adds at most 5 % grade (design value); bridges stay straight; a loop's two passes meet at their mean | `HtsCorridor::JoinHeights`, acceptance C15 | Automated tests passed (J1-J7, C15) |
| The corridor as a mesher network (ways cut at shared nodes, width = the record, shoulder 0, way id kept), meshes with the 19:1 mesher (no preparation, no tips / caps / turning areas, no paved paths or wedges, no condition model), carve, final mesh on the carved ground | `HtsCorridorRoads.h/.cpp`, `CorridorBuild -Roads` | Automated tests passed (R1-R8) |
| Seat: every landscape cell under a road or junction surface is brought under it (vertices at most surface - 0.45 m). A 4 m grid cannot hold a 3 m road: without it the ground stood up to 4.75 m over an edge | `RdsSeat` in `HtsCorridorRoads.cpp` | Automated tests passed (R4, R8) |
| Shared switches, defaults unchanged (bench 256 scenarios / 49,834 checks / 0 failed before and after): `FHtsRoad::ShoulderM`, `FHtsMesherOptions::bFreeEnds`, carve shoulder per road, `FHtsImportSettings::OriginOffsetM` | `HtsRoadNetwork.h`, `HtsRoadMesher.*`, `HtsStrip.cpp`, `HtsCarver.cpp`, `HtsCellImport.*` | Automated tests passed |
| Mesh edges per sample in graph v2: samples `[s, x, y, z, hw, curv, ml, mr]`, ml / mr = the mesh's left / right edge offset from the graph's centreline (names agreed with traffic: el / er are its drivable edges). Traffic's lane limit = min(hw, ml / mr) | `HtsCorridorRoads::MeshEdges`, `SaveGraphV2` | Automated tests passed (R9, K14) |
| The level: `CreateCorridorLevel -Roads=<dir> [-Replace]` imports the cells (own asset folder `/Game/HimalayanTruckSim/Roads/Corridor/<Name>`, actors in `Roads_Corridor`); `CheckCorridorLevel -Roads=` checks one actor per cell and line-traces road surface points | `HtsCorridorLevel.*`, L6 | Automated tests passed; run in HtsDevRoad1to1 |

**Corridor A, measured** (`out/ar_roads`, private project HtsDevRoad1to1):

| Measure | Value |
|---|---|
| Edge kinds, 83 roads both sides (399 km) | open 63 %, wall 18 %, drop 19 %, structure 0.1 km, unknown 0 |
| Junction heights | 91 passes moved, largest 11.82 m (way 684112193 at an NH junction); C15 0 m left |
| Network | 150 pieces, 72 junctions, 12 joints, 0 skipped |
| Mesh | 150 strips, 73 junction surfaces (all built), 2 bridge decks, 1.07 M triangles in 647 cells; 0 tips, 0 turning areas, 0 widened |
| Width, mesh against the record | 87,765 of 88,626 stations exact (1 mm); **861 narrowed** (worst 4.43 m of 7.00 m), see the limits |
| Mesh edges against the graph (43,650 samples) | inside hw by more than 5 cm at 2,315 samples, 10 cm at 714, 50 cm at 176, 1 m at 77, worst 2.50 m (the mesh's spline rounds the OSM polyline's corners; written as ml / mr, so traffic uses the mesh's room) |
| Ground over a road edge | none (worst -0.45 m); the seat lowered the vertices of the cells under the roads |
| Level (60 s, 5.8 GB) | 1,024 landscape components, 647 road meshes and actors; reopened: 1,662 traces, all on a road within 0.15 cm (collision = mesh) |
| Break runs | same map again refused; -Replace over an existing map rebuilt it (check PASS); a roads folder without its frame refused; cells of another square refused (unit test) |

**Known limitations (not hidden, numbers above):**
1. **Narrowed at under-resolved OSM corners.** OSM maps some hairpins with one vertex (the NH at (2490, -83) turns 115 degrees at a single point). A full-width band around such a corner folds on its inner side, so the mesh's inner edge is pulled in there: 861 stations (1 %), 59 strips. Since ml / mr (30 Oct) the graph carries the mesh's own edges, so traffic and the mesh agree (option a, done). Still open: (b) round under-resolved corners with the smallest radius the width allows (moves the centreline up to about 3 m at such corners: a change to the no-plan-smoothing rule, a producer decision). **Done 30 Oct (9.11):** corners rounded within the OSM accuracy; 861 stations / 59 strips became 4 / 4 (worst 0.41 m).
2. **C06 at 4 points.** Way 684112193 follows the NH's height at their junction (the two smoothed profiles disagree by 11.8 m there); 37 m from the node it lies 16.0-16.9 m under the DEM (limit 16 m, the DEM's LE90). Acceptance 16 of 17. **Checked 30 Oct (read-only, `out/ar_roads/corridor.json`, `graph_v2.json`): most likely a DEM error on a sidehill, not a profile error.** At the junction node (11037, -3047) the joined profile is 0.8 m under the DEM. Going north, the DEM along the road line rises from 1,532.6 m to 1,551.5 m in 45 m (42 %). The road stays at 1,532-1,535 m. The road's own smoothed profile before the join would have climbed about 14 m in 37 m (38 %). A secondary road cannot climb 38 %, far above any IRC:52 design grade, so the DEM, not the road, is what rises. Graph v2 gives both sides there as steep cross slopes (left -0.33, right +0.30 m/m): the road crosses a hillside. On such a slope, the 30 m DEM cell, or a horizontal shift of 1-2 cells, takes its height from the slope above the road, as it would for a bench or cutting. Whether it is a cutting cannot be confirmed without imagery or a survey (none on disk). C06 is not loosened: it stays FAIL at these 4 points, with this explanation.
3. **Height conflicts in the data.** Way 484273039 (service, 10 m) joins two roads whose heights differ by 8 m: 79 % between them (logged). Three more roads need 6-10 % from their junctions. Not drivable as data; traffic should treat such links as closed.
4. **Overlaps.** 5 of 1,662 traced points lie under another road surface 2-20 cm above (junction surfaces over strip ends): small steps.
5. **Design values kept from the 19:1 tools:** kerb returns at junctions, the carve's 0.45 m sink, 2.2 m verge, cut 1 : 0.8, fill 1 : 1.8. A 4 m landscape grid; the gap between road and ground (up to about 1 m on a grade) is covered by the road's apron.
6. **Not done:** the run in main, a look and a drive in the editor, road materials checked in the corridor, lighting.

**Numbers of 9.10 and their source (producer standing order 30 Oct: a primary source or a measurement, else a design value listed as a risk).**

| Number | Value | Source | Risk if wrong |
|---|---|---|---|
| Carriageway widths | 3.0-7.0 m | OSM `lanes` (6 roads) or IRC class estimates (77 roads), labelled low confidence (9.4) | Roads too wide / narrow for the meeting rules; needs a survey or photo measurement |
| DEM | SRTM GL1, 30 m, LE90 16 m | NASA / USGS product spec (9.6) | Grades over 100 m are noise; profiles within +-16 m only |
| Edge-kind slope threshold | 0.35 m/m over 10 m | **Design value** | A real cut wall or drop classed "open" (or the reverse) where the slope is near 0.35; a 30 m DEM cannot see parapets or retaining walls |
| Edge run merge length | 10 m | **Design value** (a third of a DEM cell) | Short real edges (a 6 m culvert wall) disappear |
| Junction blend | at least 30 m, and 1.5 dz / 0.05 | **Design value** (5 % added grade) | Profile near junctions off the DEM (C06 at 4 points) |
| Ground under the road | 0.45 m | 19:1 carve (`HtsCarver.cpp` SinkM), **design value** | Visible gap under the edge; covered by the 0.6-8 m apron |
| Verge beside the road | 2.2 m flat | 19:1 carve DrainM, **design value** (IRC:52 hill-side drain 0.6 m would fit inside, not checked against a drawing) | A flat drivable strip that the real road may not have |
| Cut / fill slopes | 1 : 0.8 / 1 : 1.8 | 19:1 carve, **design value** | Faces steeper / flatter than the real cuttings |
| Kerb returns at junctions | 2.6-5 m by class | 19:1 mesher FilletM, **design value** | Junction corners too tight for the Tahr's swept path |
| Landscape grid | 4 m | Chosen to hold 32.5 km in 8,129 vertices (9.7), **design value** | Terrain detail under 4 m lost; the seat lowers up to one cell beside a road |
| Truck | `heavy_tahr` catalogue | `Data/Vehicles/catalogue.json` (9.3) | As the catalogue |
| Corner fit: largest node move | 6 m | OSM vs Ordnance Survey mean offset about 6 m (Haklay 2010, Environment and Planning B 37(4) 682-703; London, not Kumaon) | Kumaon imagery may be worse (a real bend further off) or better (we move a node more than needed) |
| Corner fit: arc point spacing | 10 degrees, 5 m | **Design value** | A visible facet on a tight arc (none at 10 degrees from the cab) |
| IRC radius bands (C17, information only) | NH ruling 80 m, absolute 50 m; hairpin inner edge 14 m | IRC:SP:48-1998 as quoted by Arunachal PWD SK chapter 6 (secondary); IRC:52 hairpin 14 m from secondary sources only (the IRC PDF is a scan, not readable here) | The bands only label the route, nothing is changed to meet them |

### 9.11 Corner fit: the roads follow curves, not the OSM polyline (30 Oct 2026)

**Why.** Next to a real photo of the hairpin (head, 30 Oct), the NH read as straight pieces with sharp corners: OSM maps a curve by points on its centreline, and the corridor drew the chords between them.

**Method** (`HtsCorridor::CornerRadii`, `FitPlan`, `PlanOf`):
- At every free OSM vertex, a circular arc tangent to both neighbour segments. Its tangent points lie at the middle of the shorter neighbour segment, so an evenly mapped curve gives back its own circle: the one tangent to its chords (24 points on a 60 m circle give 59.49 m, test K15).
- The arc is shrunk until the node is at most 6 m from it (OSM's positional accuracy, table above). A hairpin mapped with one vertex (115 degrees) gets a 6.97 m arc, its node 6 m from the arc's middle.
- Kept exactly: the ends of a way, and every node another road (or the same road again) passes. Junctions, route legs and junction heights use those nodes.
- Nothing is widened. The width record, heights from the DEM, the height smoothing and the junction heights are unchanged; they run on the fitted line.
- Every reader of node positions on the centreline goes through `PlanOf`, so they all see the same line.

**Measured on Almora-Ranikhet (the same code with `-PlanTol=0` as "before"):**

| | Before (as mapped) | After (fitted) |
|---|---|---|
| Nodes rounded / kept | 0 / all | 7,083 / 283 (kept: worst 0.0000 m off) |
| Largest node move (C04), largest line offset (C05) | 0 / 0 | 6.00 m / 5.83 m (limit 6) |
| Corners over 10 degrees between two 5 m steps | 5,545 | 27, all at shared or end nodes (C16: 0 at free nodes) |
| Plan length, 83 roads | 199.603 km | 195.876 km (-1.87 %: chords cut) |
| Mesh narrower than the width record | 861 stations, 59 strips, worst 2.57 m | 4 stations, 4 strips, worst 0.41 m |
| Route length under 14 m radius / 14-30 / 30-50 / 50-80 / 80+ (C17) | 1.35 % / 9.60 / 10.38 / 10.13 / 68.5 | 0.93 % / 7.04 / 9.50 / 11.21 / 71.31 |
| Hairpins (120 degrees in 60 m), smallest radius (C08) | 45, 5.04 m | 39 (37 fit the Tahr), 4.69 m (at a kept junction corner) |
| C06 (profile vs DEM, limit 16 m) | FAIL 4 points, 16.86 m | FAIL 7 points, 16.19 m, the same sidehill spot on way 684112193 (9.10, limit 2), not loosened |
| Level (private copy, 651 road cells) | 1,662 traces, 5 overlaps up to 20.1 cm | 1,664 traces, 0 missed, worst 0.000 cm, 1 overlap of 18.8 cm |

The 14 m band: 0.93 % of the route (about 0.5 km) is still tighter than the IRC hairpin inner edge. These are real tight bends as mapped (nodes 2-5 m apart), or corners kept at junctions. They are labelled, not changed.

**Tests:** K15 (16 checks: circle, one-vertex hairpin, kept junction, tolerance 0 = Densify exactly, collinear, duplicate node, reversal spike, two nodes, empty, tight zigzag); C04 / C05 / C16 break tests (a plan moved 7 m fails C04 and C05, a corner put back fails C16). CorridorSelfTest 341 of 341.

### 9.12 Ground in rain, and the open follow-ups (30 Oct 2026)

**Rain on the ground.** The parent ground material `M_HTS_LandscapeAuto` calls the sky session's `MF_HTS_WeatherSurface` since 30 Oct (wet darkening, puddles, snow, ice; numbers and sources in `World/Core/HtsEnvWetLook.h`), so the verges and slopes of every map get wet with the road.

It is dry-neutral, measured in main on 30 Oct (ClearNoon, same spot, before and after the hook):
- Kumaon: mean pixel difference 2.80 and 2.78 of 255. The run-to-run noise floor is 2.5-3.0.
- Corridor 70 m view: 0.60.
- Corridor 22 m view: 5.49, from the truck standing a little further on; the ground's colour is unchanged.

Rain frames: `claude_temp/r1to1/out/compare/wet_*_ovc.png`. Regenerating the parent drops the hook; the regenerate script now hooks it again and fails loudly (`Docs/RUNBOOK_ROADS.md`, I). Guard test 6/6.

**Core work since the producer's order of 30 Oct ("dont ignore river or any such thing, they should be there"):** water (the Kosi and every OSM waterway, section 9.13), then land cover by visibility from the road: chir pine and banj oak forest (ESA WorldCover 10 m), terraced fields, villages, the roadside kit, far ridges. Plan: `claude_temp/r1to1/WATER_AND_LANDCOVER_PLAN.md`.

**Still open:**
- Terrain beyond the 32.5 km square (the horizon is blue).
- Roads read as raised strips in the far frames.
- The roadside kit placed along the corridor (env-gap).
- C06: the DEM sidehill spot on way 684112193.
- Hard-edged lime patches of the parent's Voronoi variation (a parent edit, which Kumaon shares).

### 9.13 Water at 1:1: the Kosi and every waterway (30 Oct 2026)

**Why.** The producer, 30 Oct: "dont ignore river or any such thing, they should be there". Before this, the route crossed the Kosi on 2 bridges over dry ground.

**Source.** The corridor snapshot now also keeps the box's water (`HtsCorridorOsm`): every `waterway=*` way, water areas (`natural=water`, `water=*`, `landuse=reservoir/basin`), and water multipolygons with their untagged member ways (read in a second pass). The Geofabrik files are those of the roads (replication 2026-10-19).

Box 29.3-29.8 N, 79.35-79.8 E:
- 212 streams, 24 river ways, 1 ditch, a dam, a weir, 2 waterfalls;
- 15 water areas and 1 multipolygon (Bhimtal Lake, outside the square);
- the Kosi carries `width=10` on 3 ways.

The road build on the new snapshot is byte-identical to before.

**Method** (`HtsCorridorWater`; numbers in the table below):
- **Course.** Densified at 10 m. Small courses (stream, brook, ditch, drain: hand-traced) move onto the DEM's valley bottom within 20 m, the moves smoothed over 3 points each way. Rivers and canals stay as mapped.
- **Width per point.** The OSM width tag; else measured across a mapped river area; else the class value, labelled.
- **Surface.** The lowest natural ground across the width, then its non-increasing least-squares fit (pool adjacent violators). A DEM pit is pooled, not held for the rest of the course.
- **Bank cap.** The surface is capped at the lower bank one terrain cell beyond each edge, then made non-increasing again.
- **Direction.** Downstream = the OSM way direction (the OSM rule), unless the DEM rises more than 5 m along it.
- **Bridges.** Under a corridor bridge the surface is at most the deck minus 2 m. The 30 m DEM puts a gorge floor about at the deck.
- **Covered.** Points under a road that is not a bridge (culverts, drains beside the road) get no water drawn.
- **Carve.** The carve cuts each bed by the class depth (the carver's depth and bed width per river; unset = the 19:1 maps' 1.2 m, so Kumaon is unchanged).
- **Settle.** The water settles on the carved ground and the carve runs again, 3 passes at most.
- **Level.** Ribbons are the width + one terrain cell each side, their edges buried in the banks (`water_rivers.json`, `water_lakes.json`). In the editor, `hts.Corridor.Water` spawns them as Water plugin bodies.

| Value | Number | Source / class |
|---|---|---|
| Snap of small courses | 20 m | OSM position error (about 6 m, Haklay 2010; hand-traced streams more) + SRTM horizontal error 9-13 m at 90 % (Rodriguez et al. 2006, JPL D-31639); design value from the two, a risk |
| River width / depth | 10 m / 0.8 m | width = the Kosi's own OSM tag (10 m on 3 ways); depth design |
| Stream, brook, canal, drain, ditch | 2 / 1 / 3 / 1.5 / 1 m wide; 0.3 / 0.2 / 1.0 / 0.4 / 0.3 m deep | design values (typical gadhera / gul sizes), labelled "class" in water.json |
| Lake depth | 2 m | design |
| Bridge clearance | 2 m over the water | design (IRC:5 asks 0.15-1.5 m over the high flood level by discharge: to be checked in the text) |
| Mapped-against-the-flow threshold | 5 m | design |
| Bank slope, bed | 1 : 1.5, at least half a terrain cell | the carver's own rule |

**Measured on Almora-Ranikhet** (`claude_temp/r1to1/out/ar_water`): 122 courses, 494 km, 1 lake, 127 ribbons.

| Check | Result |
|---|---|
| W01 valley bottom | PASS. Small courses: 7.6 % of 32,473 points in a DEM trough lie more than 1 m above its bottom, worst 10.6 m. 7,792 points lie on a plain DEM slope and are burnt in. Burn depth under the natural ground: p50 0.83 m, p90 7.16 m, max 42.0 m. Rivers as mapped: 29.5 % of 9,225 points are off the DEM bottom. |
| W02 no water over its banks | **FAIL**. 930 of 111,300 edge points (0.8 %) under the surface, worst 1.51 m (85 at confluences, 845 other). 40,481 points were lowered to their lip in 3 settle passes, and each pass still lowers points: the 4 m grid cannot draw a channel narrower than a cell. Kept as a failure, not loosened. |
| W03 downhill | PASS: 0 steps up. |
| W04 bridges over water | PASS: both bridges over water, lowest clearance 2.0 m after lowering the Kosi 1.9 m under one deck. |
| W05 widths | tag 14.5 %, area 0.0 %, class 85.5 %. |

**Risks and open items:**
- 85.5 % of the widths are class values. Sentinel-2 imagery (open data, approved 30 Oct) can measure the Kosi's real width.
- The burn depth reaches 42 m on way 684336175: a stream through a DEM spur.
- W02: the residual spills.
- The Water plugin's render depth is the 19:1 tools' 1.2 m for all ribbons.
- Seasonal streams are drawn wet.

**Bridge clearance, measured (`claude_temp/r1to1/scripts/bridge_probe.ps1`).**
- The Kosi bridge (way 357309432): deck 5.9 m over the Kosi's surface and 6.0 m over the DEM's lowest ground within 40 m.
- The second bridge (way 684387668) crosses an unnamed 2 m stream, not the Kosi. Its water was lowered to 2.0 m under the deck (design clearance); deck to DEM lowest is 4.3 m.
- Water work is paused by the producer's roads-first order (30 Oct).

**Tests.**
- Corridor self test 401/401: E9 (water extract, relations, break), K16-K21 (class values, width tag, the fit, the snap and its break, covered points, carve depth and the 1.2 m default, settle, level files), W0 / W01-W05 with breaks.
- Plugin self test 49,834/0, environment 511/0, PBF 60/0.

### 9.14 Road body in the terrain: a hill road's formation, not a raised strip (R1, 30 Oct 2026)

**Why.** In the frames the corridor roads read as raised strips with aprons. The cause was the 19:1 tools' cross-section that the corridor inherited:
- the ground 0.45 m under the road surface;
- a flat 2.2 m verge also 0.45 m down;
- the road mesh's apron hiding the step.

The kit placement found the same step: the codes give furniture heights above roadway level.

**Change.** The carver's cross-section became options (`FHtsCarveOptions::SinkM / VergeM / CutSlope / FillSlope`); the defaults are carve.py's, so the 19:1 maps are unchanged (plugin self test 49,834/0). The corridor's own values (`HtsCorridorRoads::CarveOptions`):

| Value | Corridor | 19:1 | Source |
|---|---|---|---|
| Ground under the road | 0.05 m | 0.45 m | the mesh lies on the ground; the seat keeps the 4 m grid under the surface |
| Formation beyond the carriageway edge, at road level | shoulder per road + 0.6 m drain: two-lane 0.9 + 0.6 = 1.5 m; single-lane 1.25 + 0.6; tracks, service and village streets 0.5 + 0.6 | the class shoulder + 2.2 m, all 0.45 m down | shoulders = half of (IRC:SP:48 formation − carriageway): 8.8 − 7.0 and 6.25 − 3.75 (secondary summaries, **to be checked in the texts**); the track shoulder is a design value; the 0.6 m lined drain from the IRC:52 summary. (R1 as first committed added a 1.5 m band to the class shoulder instead: corrected with R5) |
| Cut face | 1V : 0.75H | 1V : 0.8H | weathered rock 1V:0.5-0.75H (soil 1V:1-1.5H), same summaries; Kumaon cuts are mostly rock (design choice) |
| Fill face | 1V : 1.5H | 1V : 1.8H | fills steeper than 1V:2H need a wall (same summaries); walls are R5 |

**Measured on Almora-Ranikhet** (`out/ar_template`, roads only):
- The ground under the road edges is at most -0.05 m (was -0.45 m); no ground over any edge.
- Narrowed stations 4 (unchanged).
- Acceptance unchanged (C06 the only failure).

**Tests.**
- R4: the verge 1 m beyond each edge is on average 0.20 m under it (was 0.53 m). The 4 m grid blends the 1.5 m band with the face beyond it.
- R4 / R8 sink from the options.
- K17: a zero cut slope or a negative sink is refused.
- Corridor self test 403/403.

### 9.15 Every road of the square, junctions, C06 and the kit's outlines (R2, 30 Oct 2026)

**The whole network.** `-SquareM=32512 -SquareMargin=100`: every drivable OSM way with a node inside the terrain square (less 100 m) is a corridor road, cut at the square's edge; a way that leaves and comes back is two roads; paths, footways and steps are not roads. The route's buffer mode stays as the default. Almora-Ranikhet (`claude_temp/r1to1/out/ar_square`): 641 roads (route 15), 1,061 pieces, 448 junctions, 225 joints, 74 bridge ways, 5,012 mesh cells, 7.35 M triangles, build 14 s, acceptance 19 of 19. Widths: 0 tagged, 58 from lanes, 583 class estimates (C07).

**C06 read as the DEM's accuracy is stated.** The 16 m is SRTM's LE90, a 90 % bound; the check used it as a maximum over 408,502 points, which no DEM at specification can pass. Now:
- p90 of |profile − DEM| ≤ 16 m (passes at 3.60 m; p50 1.12, p95 4.68, max 22.8 m);
- every point within 3 × LE90 + 9 m × the DEM's own slope there (a horizontal error projected on the slope; a normal model puts 48 m at 4.9 σ, one point in 1.5 M; beyond it the processing is at fault, not the DEM). Design value.
- The 1 × envelope (16 m + 9 m × slope) is reported: 21 points outside it, all on two unclassified ways that cross gullies 18-23 m deep on 12-28° hillsides, where the σ 30 m smoothing bridges the ravine. A grade-limited profile instead of the blur is the follow-up.
- The DEM slope is measured per processed point (central differences over ±15 m, the SRTM post spacing).

**Junction surfaces.** The level check's "overlap" is a strip end hidden under its junction surface: by design the pad is the union of its roads plus the kerb returns. Measured in the build now (`MeasureMouths`: the first and last 3 stations of every strip against the surface of its own junctions): 5,604 mouth vertices under a pad, worst *below* 2.7 m (hidden), worst *above* **1.05 m** (a visible poke), 55 vertices more than 0.3 m above.
- The worst case before this was 4.6 m: the NH (way 238411816, 7 m) and a tertiary (3.75 m) mapped 3 m apart for 27 m past their shared node, 5-7 m apart in height, the pad following the low road. With centrelines 3 m apart and half widths of 5.4 m the carriageways overlap, so physically they share one surface. **Rule (in `JoinHeights`):** where a lower-ranked road's centreline lies inside the reference road's footprint, every such point is pinned to the reference's surface, not only the node; the walk stops at the next node where the road meets a better-ranked road. Tests J5 (merge, right angle, a crossing road's precedence).
- What remains: 9 roads whose two junctions, 5-12 m apart, ask for heights 30-160 % of grade apart (worst: a 10 m trunk piece between a +6.8 m and a −1.1 m reference: a bridge end against a ground road). These are conflicts between *reference* roads' profiles that no local blend can satisfy (8 of them were there before R2); C15 still passes at the nodes. A network-wide height solve with grade limits is the fix (follow-up). The merge rule raises the C15 "added grade" count (197 roads over 5 %, was 34) because the merged stretch now carries the reference's grade: a shared surface, not a cliff.

**For the kit placement (env-gap):** `roads/surfaces.json`: every junction surface as an outline of [x, y, z] (grid metres, z from the pad's height grid) with its arms as OSM way ids, every bridge deck as the outline of its strip with its way id. The report names the corridor's own cross-section (it still said 0.45 m) and the mouth numbers.

**Tests:** K22 (square mode: every drivable way, cut at the edge, out-and-back twice, no path, a negative square refused), K23 (pads kept, mouths measured and a lowered pad breaks it, surfaces.json parsed with arms 10/10/11 and a deck outline, the report), K24 (the envelope, the DEM slope on a flat tile, C06 passes, 52 m breaks at slope 0.3 and passes at slope 1.0, 20 m is reported only, p90 breaks), J5. Corridor self test 433/433; plugin self test 49,834/0.

Also fixed: `scratch/editor_lock.sh` aborted when the owner file vanished between its test and `stat` (another session's release); the stat is guarded now.

### 9.16 The data the kit and the structures run on (R4 / R6 data, 30 Oct 2026)

- **Ground at the carriageway edges:** every processed point carries the natural ground (DEM) at its left and right edge (`FRoad::DemEdgeL/R`); graph v2 samples gain `gl, gr` = that ground minus the road surface (+ cut, − fill). Parapets, W-beam, breast and retaining walls key on it. K23: on the roads test tile (3 m per arc second) the left edge of an eastbound 3.2 m road reads +0.16 m, the right −0.16 m; K14 updated to 10 fields.
- **Power lines:** `CorridorExtract` keeps `power=line / minor_line / cable` ways (the box: 6 lines, 289 towers as tagged nodes). E9.
- **Crossings:** the courses are now built on every run (the carve and the level files only with water); `roads/crossings.json` lists culvert sites (one per run of a course's points under a road that is not a bridge: 76 on the square, 95 of the covered runs under streams), bridges over a course with their clearance (41 roads), and OSM bridges over no mapped course (33: causeways or unmapped streams, to check against imagery). W04 reads from the same lists. K27.
- **The rules:** `Docs/ROAD_FURNITURE_RULES.md` (F1-F18 with their triggers, sources and design values; the gaps: no passing places, lay-bys or humps mapped; direction boards need `signs.json`, a follow-up).
- Tests: corridor self test 439/439, plugin 49,834/0, PBF 60/0. Honest note: K27 and the J5 crossing-road case were first run together with their code (their red runs were lost to an aborted shell command), so they were not seen failing.

### 9.17 Roadside furniture from the generator, the formation corrected, the seat against the height step (R5, 31 Oct 2026)

**Reuse.** The plugin's `FHtsFurniture` (the port of `barriers.py`: W-beam, concrete barriers, masonry parapets, guard stones on the valley side; rubble breast walls on the hill side; nothing regular; never on a road) runs on the corridor's final strips and carved ground. The pieces are merged into the road cells under their own slots (PARAPET, STEEL, CONCRETE, ROCK), the corridor level maps those slots to the furniture materials (`FHtsImportSettings::SlotMaterials`, default empty: the 1:19 import is untouched), and the on-road audit after `RemoveOnRoad` is a check (0 on the square).

**What the corridor sets** (`HtsCorridorRoads::FurnitureOptions`): valley side where the ground 4.5-7 m beyond the furniture line lies 2.0 m or more below the road (the edge-kind `drop` threshold, 0.35 m/m, at the probe distance; 1.0 m put a barrier on 1,226 of the square's 1,230 km of edges); a breast wall where the cut rises 3.0 m or more there (design); no road-closed barriers (the square's roads are cut at its edge, not dead ends: a new `bEndBarriers` option); the furniture line 1.45 m beyond the carriageway edge (0.55 m beyond a 0.9 m shoulder: the generator's strips carried the shoulder, the corridor's do not). The kinds and their shares by class are the generator's design values (NH: W-beam 45 %, concrete 22 %, parapet 25 %, none 8 %; breast walls on 65 % of NH cuts by dice).

**Two things it found.**
- The generator's "is this point on another road" test used the *class* shoulder: with the corridor's bare-carriageway strips every furniture point was "on the road" and nothing was built. It now uses a road's own shoulder when it has one. And the corridor's network carried no shoulder of its own, so the carve had been adding the class shoulder to my 1.5 m band (R1's documented cross-section was wrong by that). Now every piece gets a shoulder from the IRC formation widths (0.9 m two-lane, 1.25 m single-lane, 0.5 m tracks) and the verge is the 0.6 m drain.
- The whole-square level (main_look9, 641 roads, 5,012 cells) failed its check on one trace of 12,074: at a joint of two roads the landscape coincided with the road edge. The carved vertex there was 2.7 cm under the surface: the seat's 5 cm had lost a 16-bit height step (2.19 cm at the square's z scale) to rounding, and the edit-layer merge another 0.8 cm. The seat now sinks one height step more. K29 reproduces it with the square's z scale.

**Measured on the square:** W-beam 74.7 km, concrete 35.3 km, parapets 264.4 km, guard stones 426.5 km, none 233.1 km, breast walls 269.5 km on 978 of 1,061 pieces; 10.57 M furniture triangles into the road cells (17.9 M in all, 5,046 cells); 0 on a road after the removal. Acceptance 19 of 19; narrowed stations 31; ground under the edges at most −0.072 m.

**Tests:** K28 (a 31° sidehill: a barrier on the valley side and no wall; a 50° sidehill: breast walls on the hill side of at least one of three roads — the dice; flat ground: nothing; never on the road), K29 (the ground between stations stays 4 cm under every column of a crowned 7 m road at the square's z scale). Corridor self test 444/444, plugin 49,834/0. Honest note: K28 and K29 were built together with their code; K29's quantisation case was not seen red.

**Open:** retaining walls on high fills, gabions and rock netting on high cuts (no sourced thresholds yet); the furniture's share of the triangle budget (10.6 M: guard stones are many small pieces) against the producer's size target, to measure in the cook.

---
### 9.18 Grass through the road: the corridor's ground-use layer, the parent's data square, the ground's albedo (G1, 31 Oct 2026)

**The defect (head, t8_hairpin_near, 30 Oct).** Landscape grass and shrubs grew through the carriageway around the truck. Cause, read from `HtsCorridorMaterial.cpp` and `Tools/kumaon/ue_landscape_material.py`: the parent material keeps grass off the road with its *verge rule* (`verge = 1 - smoothstep(road_d, VergeBareM, VergeGrassM)` on the road-edge distance of the ground-use texture `GroundTex`, R = (d + 4) / 32 m; `ok_ground = 1 - bare` multiplies every grass weight). The corridor had no ground-use texture, so the instance set `GroundTex` to a zero texture and switched the rule off (`VergeBareM -100`): the grass weight was 1 on the carriageway. The parent's data textures were also mapped to Kumaon's fixed square (`(xy + 8128) / 16256`, constants in the graph): the corridor's 32.5 km square could not be addressed at all.

**The fix, three parts (robust choice: the material reads the same data layer Kumaon reads; no paint layer, no runtime virtual texture).**
1. `HtsCorridorRoads::BuildGroundUse` (core, `FGroundUse`): a signed distance field from the nearest carriageway edge or junction surface over the terrain square, 8,192 texels a side (3.97 m; the power of two at or above the quads a side), texel centres at `x0 + (c + 0.5) T`, row 0 = north. Capsules of the half width around every centreline segment (their union is the road's outline), the junction ground plans as polygons (negative inside). R = (d + 4) / 32 clamped to -4..28 m: a *distance field* read bilinearly stays exact between texels where a mask would blur (DECISIONS.md, `build_ground.py`'s reason). A = 255 where the carve moved the ground 0.5 m or more outside the carriageway (a cut or fill face: bare earth; 0.5 m is a design value). G farmland and B built-up stay 0 until the land-cover layer. Written by CorridorBuild as `ground_use.rgba8` + `ground_use.json` beside `terrain.json` (268 MB raw for the square).
2. The parent material: `DataOffsetM` (vector, default Kumaon's (8128, 8128)) and `DataSizeM` (scalar, default 16256) replace the two constants of the data textures' UV (`ue_landscape_material.py`); Kumaon's result is unchanged at the defaults (the dry A/B of main_look11 is the proof). `CreateCorridorLevel` makes `T_<map>_GroundUse` beside the map (BGRA8 source, linear, BC7 with mips, bilinear, never streamed: Kumaon's import settings) and sets `GroundTex`, `DataOffsetM = (-x0, y0)` (game y = -grid y: v = 0 at the north edge) and `DataSizeM` = the side on `MI_HTS_Landscape_Corridor`; it refuses a build without the layer, a layer of another square, a parent without the parameters and an instance whose verge rule is off. The instance: `VergeBareM 2.5 m` (the formation band is the shoulder 0.9 / 1.25 / 0.5 m + the 0.6 m drain = 1.5-1.85 m beyond the carriageway edge, plus 0.65 m for the bilinear read of a 4 m texel: a design value, grass stops at the drain), `VergeGrassM 4.0 m` (producer rule R8: nothing within 4 m of the road; the fade is a design value).
3. The albedo (head, sky's overcast sheet: the open ground read near white). `HtsCorridorMaterial::SetAlbedo` measures each ground texture's source in the editor (the linear mean of every 4th texel, sRGB decoded: sky's method, ALBEDO_REPORT.md), multiplies by the parent's tint and the brightness tint's mean (`lerp(MacroDark, MacroBright, mean of the Voronoi channel)`), and sets the instance's tints so that the Rec.709 luminance lands on sourced values: grass mix 0.21 (Oke 1987, *Boundary Layer Climates*, Table 1.1: grass long 0.16 - short 0.26), soil 0.20 (a dry light-brown hill soil: a design value inside Oke's 0.05-0.40; the head's 0.15-0.25), rock kept where it lies inside 0.10-0.30 (the head's range), pulled to 0.20 outside. The measured means and the tints are in the CorridorMaterial log of each run (main_material11.txt); the overcast NH-start sheet of main_look11 is the visual check.

**Checks.**
- K30 (core): the 7 m trunk's and the diagonal 3.75 m road's formation bands read under VergeBareM at every 0.25 m across and 2 m along, as the material reads (bilinear); open ground 6 m out reads grass, 60 m out the encoding's top; the junction surface reads negative at its centre and bare in its kerb return; flat ground has no face texel, a 31° sidehill has bare cut and fill faces and nothing on the far slope or the road; the files round-trip; a json whose size does not match the raw file is refused; a read outside the square clamps. Run of 31 Oct: 454 / 454 (the harness prints only failures; the check texts carry the worst reads: the first run with a stub failed all nine K30 checks, then one more fix: the bare flag is the largest move of the texel's 2 x 2 cell, a face is one or two vertices wide on the 4 m grid).
- CheckCorridorLevel: the saved instance reads this map's texture over the plan's square with the verge rule on, the saved texture's source equals the file (every 61st texel), and every vertex and centroid of every road surface triangle of the cells reads under VergeBareM (`grass_possible` = 0).
- `hts.Corridor.GrassAudit` (GUI editor, main_look11 step 7): renders the grass maps, spawns the landscape grass around each of the 5 photo spots as the game does (`UpdateGrass` forced synchronous) and counts the instances that stand inside a road surface triangle (0 is the pass) and inside the bare band — the count the head asked for.
- L7 updated: the verge rule must be on (VergeBareM at least the widest band + a margin, VergeGrassM above it and at most 4 m).

**The albedo run of 31 Oct 02:25 (main_look12, `CorridorMaterial`).** The source reads: Iceland grass mean Y 0.255, STF grass_01 0.039, STF dirt_01 0.039, STF rock_01 0.108 (sRGB decoded), the macro channel 0.495; with the parent's tints the effective albedos came out 0.148 / 0.052 / 0.035 / 0.037, so the run scaled the grass tints x 2.08, DirtTint x 5.8 and RockTint x 5.4. That contradicts the eye (the open ground read near white): either the sources are read wrongly (format, gamma) or the white came from elsewhere (the wet layer under the overcast preset, the macro tint). The run is left as the experiment; from the next run the factors are clamped to 1 / 1.5 .. 1.5 with a WARNING, and the surface is to be measured on a rendered frame (sky's method on the sheet) before the sources are trusted. The t11 sheets against t8 decide.

**Known limits.** The material's shared wrap sampler differs from the layer's clamp only in the outermost half texel of the square (a road leaving the square at its edge may grow grass on its last 2 m). The texture is 64 MB (BC7, 8192²) resident per 32.5 km square: a size to weigh for the region button (BC4 for R alone would halve it). Grass under a bridge deck is suppressed like under a road (the deck's strip stamps the field).
### 9.19 The IRC clause pass on the generator (I1, 31 Oct 2026)

**Order (head, 31 Oct):** the official IRC texts are on disk (`claude_temp/irc/`, pdftotext extracts; `SOURCE.txt`); replace every "verify" or secondary-summary value with the exact clause, quote the clause numbers here and in `ROAD_FURNITURE_RULES.md`, change any number that differs, with a test. A subagent extracted the clauses (items A-K: cross-section, slopes, gradients and hairpins, walls, markings, delineators, signs, barriers, km stones, culverts, calming) with file:line references; two files are not what their names say (`irc.gov.in.067.2022.txt` = IRC:136-2023, so IRC:67-2022's sign siting has no primary text; `irc.gov.in.sp.013.2022.txt` = IRC:SP:104-2024), and pdftotext scrambled several tables (IRC:52 Tables 6.2 / 6.10 / 6.12, SP:48 Tables 10.2-10.4: pairings reconstructed or unreadable; SP:48's §1.4.1 soil cut slope "1:1 to [OCR]").

**What changed in the generator (with K31 / K32 / K30):**
| Value | Was | Now | Clause |
|---|---|---|---|
| Shoulder beyond the carriageway edge (`RdsShoulderM`) | 0.9 m two-lane / 1.25 m single-lane / 0.5 m tracks (secondary summary) | NH / SH 1.5 m each side; MDR / ODR 1.0 m (design: SP:73 Table 2.3's earthen width as the proxy, the IRC:52 cells did not survive the extraction); VR 0.75 m (design); tracks 0.5 m (design) | IRC:52-2019 Table 6.2 (mountainous and steep terrain: hill side 1.5 m, valley side 1.5 m, "exclusive of parapets on valley side and side drains on hill side"), cl. 2.14, Table 6.2 Note 5 (parapet 0.6 m, drain 0.6 m) |
| Drain / parapet band (`CarveOptions::VergeM`) | 0.6 m (summary) | 0.6 m, now sourced | IRC:52-2019 Table 6.2 Note 5; IRC:SP:48-2023 cl. 2.4.2(a): drains 60 x 60 cm, gradient 1:20-1:25 |
| Fill face (`FillSlope`) | 1V : 1.5H | 1V : 2H | IRC:SP:73-2018 cl. 4.2.3.2: "side slopes shall not be steeper than 2H:1V unless soil is retained" |
| Cut face (`CutSlope`) | 1V : 0.75H called "the face" | unchanged number, re-read: the carve's cut is a thickness wedge thinning at that rate from the band edge (carve.py `face_bounds`), so the face is steeper than the hillside by it: 53° on flat ground, about 63° on a 31° sidehill | IRC:SP:48-2023 cl. 1.4.1: ordinary soil 1:1 (H:V) to a steeper figure the OCR lost, soft rock 1/4:1-1/8:1, hard rock 80-90°: the faces lie inside the range; one value for all materials is a design choice (risk: hard-rock stretches should stand steeper; no material map) |
| Valley barrier trigger (`FurnitureOptions`) | the ground 4.5-7 m beyond the line 2.0 m or more below the road (design, with a 0.3 m allowance on the far probe) | 3.0 m at the far probe, no allowance = a fill of 3 m at 2H:1V, or a drop that steep within 7 m | IRC:SP:73-2018 cl. 9.7.1(i) ("all embankments with height 3 m or more shall have safety barriers at the edge of formation"); IRC:119-2015 cl. 4.3.1 (warrant by height and slope, Fig. 4 is an image), Table 1 (a drop-off steeper than 1:1 and over 0.6 m: not resolvable on a 30 m DEM, a risk) |
| Curves | no curve rule | the outside of every curve of R ≤ 450 m on NH / SH + 20 m each way; of R ≤ 150 m on any road + 100 m each way; never against a cut face | IRC:SP:73-2018 cl. 9.7.1(i) (W-beam along all curves of R ≤ 450 m, 20 m before and after); IRC:SP:48-2023 cl. 10.9.3(c) (parapets, guard stones, crash barriers on the valley side at all sharp curves; "sharp" read as R < 150 m from cl. 11.5.4, a design reading); IRC:119-2015 cl. 4.3.7 (100 m beyond sharp curves) |
| Minimum barrier length | runs under 12 m dropped | a warranted run shorter than 50 m grows to 50 m at both ends | IRC:119-2015 cl. 4.9 |
| Gaps on NH / SH | 8-10 % of warranted runs "none" (nothing regular) | none on NH / SH; the kinds' mix (W-beam / concrete / parapet / guard stones) stays the generator's design value | the codes warrant a barrier; IRC:119-2015 cl. 5.11.2 (dry-stone parapets conventional, W-beam an option), IRC:SP:73-2018 cl. 9.7.6(b) (concrete on the valley side in mountainous terrain) |
| Furniture line | 1.45 m beyond the carriageway edge (0.9 + 0.55) | the road's own shoulder + 0.3 m: the middle of the 0.6 m parapet band | IRC:52-2019 Table 6.2 Note 5 |
| Culvert headwalls (31 Oct, from env-gap) | the runs went through the kit's headwalls | a keep-out disc at every crossings.json culvert site, diameter max(5 m, course width + 3 m), no furniture inside, audited (`furniture_in_keepout` = 0; K34) | a design value until the kit's headwall widths are given (SM_HTS_Rd_Culvert_Head_D1200, the box headwalls) |
| Breast walls | the cut rising 3 m or more at the probe | unchanged: no height trigger in the codes (a design value) | IRC:SP:73-2018 cl. 13.11.1 (warrants), IRC:SP:48-2023 Fig. 4.17 (the standard 1.5 m wall), A1 (RR masonry up to 6 m, top 0.6 m, batter 1 in 3, breaks every 9-10 m): the wall mesh's own numbers are a follow-up |
| C18 (new, INFO) | - | hairpins counted against IRC:52-2019 cl. 6.10.1-6.10.2: inner radius under 14 m, steeper than 1 in 40 through the bend, closer than 120 m apex to apex | the roads are OSM's and the DEM's: counts only, nothing moved |
| C19 (new, INFO) | - | km of road over 5 / 6 / 7 % by 100 m windows, the longest stretch over 6 % | IRC:52-2019 Table 6.12 (mountainous: ruling 5 %, limiting 6 %, exceptional 7 %), cl. 6.9.1.6 (exceptional at most 100 m) |
| Markings (R3, design now sourced) | from env-gap's spec | centre line 3 m + 6 m gap, 100 mm open country / 150 mm urban; warning 6 m + 3 m, at least 7 segments; edge line 150 mm from the edge, 100 mm wide under 7 m paved; none under 5.5 m; solid single / double where the sight distance is under the MVD (75 m at ≤ 50 km/h), with studs; studs / cat's eyes on hill curves of R < 150 m | IRC:35-2015 cl. 4.6.1, 4.6.9, 4.4.2, 4.5.2, 4.5.5, 4.6.4, 4.3.4, 4.3.8, Table 4.1; IRC:SP:48-2023 cl. 11.5.4, 10.9.3(a) |

The kit's rows (delineators, chevrons, signs, km stones, drains and the new toe wall, culverts, rumble strips) are in `ROAD_FURNITURE_RULES.md` with their clauses; the kit places them (env-gap).

**Not changed, and why:** the hill-road parapet height (not in the texts; 0.6 m wide is), the sign rows now follow IRC:67-2012 (Third Revision, typed text fetched by the head; the 2022 revision is not available): chevrons by radius (Table 15.3), cautionary signs 45 m before the hazard at up to 50 km/h (Table 15.1), steep ascent / descent 30 m before a grade of 10 % or more (cl. 15.21-15.22), bottom edge 2.0-2.5 m above the crown (cl. 4.3), 0.6-3 m from the carriageway edge (cl. 4.2): kit rows F4-F8, F10 of ROAD_FURNITURE_RULES.md, the km stone heights (plate drawings), the culvert type bands by course width (design), the breast-wall trigger (no clause), the shoulder cross fall (IRC:52-2019 cl. 6.4.4: camber + 0.5 %, at least 3 %: a 4.5 cm fall over 1.5 m, below the 4 m grid's reach; a follow-up with the band's own slope in the carve), passing places on single-lane roads (IRC:52-2019 cl. 6.11: 2-3 per km, 3.75 m wide, 30 m + 20 m: a road-body feature to build, none mapped).

**Measured on the square after I1** (`i1_square`, 641 roads, 1,061 pieces, 21 tests 0 failed, 77 s): furniture W-beam 111.7 km (was 74.7), concrete 58.6 (35.3), parapets 373.3 (264.4), guard stones 629.9 (426.5), nothing 474.1 (233.1: the curve warrant marks runs on minor roads whose kinds dice still says none, a design value kept), breast walls 234.7 (269.5: the furniture line moved out with the shoulder), 14.0 M furniture triangles (10.6 M), 21.4 M in all; ground use 0.55 % road, 1.70 % bare faces. C18: 2,171 hairpins (120 deg within 60 m, tracks included), 2,001 with an inner radius under 14 m, 1,667 steeper than 1 in 40 through the bend, 261 closer than 120 m apex to apex. C19: 749.8 km of road over 5 %, 637.8 km over 6 %, 535.5 km over 7 % by 100 m windows, the longest stretch over 6 % 901 m. Reading: the DEM-anchored profile (C06 keeps the road within the SRTM envelope) is far steeper than a built road (IRC:52 exceptional 7 %, the real NH109 under 7 %): the 30 m posts and the 16 m LE90 put hill-side noise into every 100 m window. The grade-limited profile (structure runs, then the whole network) is the open item this measures; until then C19 is the yardstick.

**Tests:** K30 updated to the new bands (bare to the drain on a 1.5 m shoulder); K31 (a 3.2 m fill gets a barrier and 2.5 m does not; the outside of a 300 m curve on a trunk with 20 m each way, nothing on a tertiary road; a 120 m curve on a tertiary road with 100 m before it; a 20 m pocket grows to 50 m; no gap on a trunk); K32 (C18 counts a 10 m hairpin on 8 % as under 14 m and over 1 in 40; C19 reports the km over 7 %; both are INFO lines). K28 / K29 / R4 unchanged. Honest note: K31 and K32 were built together with the code (not seen red); the private-copy run of 31 Oct 01:50: corridor 465 / 465, plugin self test 49,834 / 0, environment 511 / 0, PBF 60 / 0.
### 9.20 The grade-limited profile (GL1, 31 Oct 2026)

**What C19 showed after I1.** By 100 m windows, 535 km of the square's roads lie over 7 %; per class (`scripts/grade_stats.ps1` on `graph_v2.json`, the C19 method): trunk 180 km of which 60 km over 7 % and 30 km over 10 %, primary 74 / 28 / 15, secondary 87 / 26 / 13, tertiary 531 / 180 / 94, unclassified 500 / 210 / 124. The profile was the DEM at every processed point with a 30 m Gaussian (`SigmaZM`), kept near SRTM by C06 (16 m LE90, 30 m posts): the hill-side noise of the DEM became 10-15 % pitches that no built road has (IRC:52-2019 Table 6.12: ruling 5 %, limiting 6 %, exceptional 7 % in mountainous terrain, 6 / 7 / 8 % in steep terrain; the real NH109 stays under 7 %). For the player that is a truck crawling 12 % ramps every 100 m: a driving P1 (head, 31 Oct: part of "roads done and checked", not a follow-up). The bridge decks came from the same profile (the Kosi deck, 39.9 m, read 18.8 %: the bridge-builder's flag).

**The method (`HtsCorridor::GradeProfile`, per road after `SmoothHeights`, before `JoinHeights`).**
1. The cap. The terrain class from the DEM's slope at the road (the median magnitude of the along-road slope `DemSlope` and the lateral slope across the carriageway, the edges' DEM heights over the width): a cross slope over 60 % is steep terrain, 25-60 % mountainous (IRC:52-2019 cl. 2.1-2.2). The numbered classes (NH / SH / MDR) get the exceptional gradient of Table 6.12: 7 % mountainous, 8 % steep, 7 % above 3,000 m. ODR / VR 10 % and tracks / service ways 15 % are design values (no code text on disk; village tracks are that steep). Inside a hairpin bend on the numbered classes (120° within 60 m, `FindHairpins`) the cap is 1 in 40 over the bend's arc plus 15 m of transition each side (cl. 6.10.1(e), (d)); tracks' zigzags are OSM's node noise as often as bends and keep their class cap.
2. The envelope (`GradeLimit`, a cap per point): the largest cap-limited profile under the heights (min over j of z_j + the cap's run from j) and the smallest over them (max of z_j − that run), their middle: one forward and one backward pass each. The middle of the two Lipschitz envelopes is the cap-limited profile that minimises the largest deviation from the data. Where the heights already keep the grade nothing moves; a stretch steeper than the cap gets the cap and deviates by (grade − cap) × half its length at its ends (a 300 m 12 % stretch at 7 %: +7.5 m at its foot, −7.5 m at its top), the transitions run on at the cap beyond the stretch; the plan is not touched. The deviation may use the DEM's own uncertainty and no more: C06's 1 x envelope per point (LE90 16 m + 9 m x the DEM slope); a road the cap would move beyond it really is that steep (or the DEM is wrong by more than it states, which the profile cannot know), so its cap is relaxed by a quarter at a time until the profile fits (`FRoad::GradeRelax`, up to 1.25^7; C19 reports the count). The first run without this (an 8 % cap) left 206 points beyond C06's 3 x envelope, the worst 77 m, and moved junction pins by up to 58 m: two roads flattened independently met at a shared node tens of metres apart.
3. The vertical curves: a Gaussian of a third of the class's minimum vertical curve (Table 6.13 by the ruling design speed of Table 6.4: 30 m at 50 km/h on NH / SH, 20 m at 40 km/h on MDR, 15 m up to 35 km/h on ODR / VR, none on tracks) rounds the grade changes the cap left; a positive kernel cannot steepen a profile, so the cap holds.
4. Decks (`DeckProfile`): a deck or a bore runs straight between its ends as before; a deck steeper than 5 % (the ruling gradient) has its lower end raised to the cap — the DEM's posts average the gorge under that end — and `JoinHeights` then blends the approaches to it (its 5 % added-grade limit and 30 m blend); bores keep their portal heights; the count is `FCorridor::DecksCapped`.
C06 stays the gate: a stretch whose DEM mean grade exceeds the cap over a long run deviates from the DEM by (mean − cap) × half its length and fails C06 loudly if it leaves the envelope. The limiting gradient (6 %) and cl. 6.9.1.6's 100 m rule for exceptional stretches are reported by C19 (the km over 6 %, the longest stretch over 6 %), not enforced: a two-cap scheme did not fit the envelope cleanly (the head's option). C18 now also counts the hairpins on the numbered classes and on the route against the whole (the tracks' node noise).

**Measured on the square after GL1** (`gl2_square`, 641 roads, 21 tests 0 failed, 68 s; the chain of 31 Oct 02:42): C06 PASS (p50 1.92 m, p90 7.43 m, p95 9.77 m, max 39.1 m; 2,579 of 408,502 points over 16 m, 392 outside the 1 x envelope, 0 beyond 3 x). C19 all classes: over 5 % 770.5 km (was 749.8 before GL1: the vertical curves and the joins spread the grade changes), over 6 % 625.9 (637.8), over 7 % 429.2 km (535.5), the longest stretch over 6 % 1,429 m (901); on the numbered classes over 7 %: 176.0 km; 51 roads kept their grade above the cap to stay inside the DEM's envelope (cap x up to 4.77). Per class (`grade_stats.ps1`, over 7 % / over 10 %, before -> after): trunk 59.8 / 29.9 -> 35.1 / 8.8 km of 179.8; primary 27.7 / 15.2 -> 16.3 / 0.4 of 74.4; secondary 25.5 / 13.1 -> 12.5 / 3.1 of 86.6; tertiary 180.4 / 94.1 -> 112.0 / 31.3 of 530.6; unclassified (10 % cap) 209.6 / 123.8 -> 218.7 / 59.3 of 500.2; tracks (15 %) unchanged. What stays over the cap on the numbered classes is the relaxation (the DEM envelope), the junction joins (C15: 1,320 pins, the largest move 27.2 m, was 58.2 m unrelaxed and 17.0 m before GL1; the blend's added grade on the shortest roads is unbounded in practice: 358 %, a pre-existing join fault to fix with the network solve) and the 8 % of steep terrain. C18: 2,171 hairpins (120° within 60 m), 2,001 under 14 m inner radius, 1,508 steeper than 1 in 40 through the bend (1,793 unrelaxed, 1,667 before GL1), 261 closer than 120 m; 976 on the numbered classes (877 under 14 m), 39 on the route (the head's count of real NH switchbacks: about 45): the other 2,100 are tracks' and village roads' bends and OSM node noise. Decks: FCorridor::DecksCapped in the build log (the Kosi deck now 5 %). The final square of 03:40 (the same profile, the culvert gaps in the furniture): W-beam 116.1 km, concrete 47.3, parapets 358.5, guard stones 583.5, nothing 520.0, breast walls 251.2 km, 13.49 M furniture triangles; 76 culvert keep-outs (gaps of 5-13 m), 0 pieces inside them (the audit); 21 / 21. Without the relaxation (the first run, an 8 % cap): C06 FAILED (206 points beyond 3 x, the worst 77 m on way 1153091418; p90 8.1 m) and the pins moved 58 m: the hard caps need the network solve (the junction heights inside the optimisation) to go further; the head's call.

**Tests:** K33 (the caps by terrain and class; the vertical curves by class; a ±3 m sawtooth every 20 m keeps within 1 m of level and never over the cap — the envelopes' middle still carries the cap's slope, the Gaussian before it does the smoothing; a 300 m 12 % stretch at the mountainous cap: 7 %, +7.5 / −7.5 m, the line's ends unmoved; the same at the track cap untouched; a per-point cap of 2.5 % over a part; a trunk with a 15 m hairpin climbing 7 %: the bend's middle at 1 in 40 and no grade change over 2 % between 5 m segments; the Kosi deck's low end rises to 5 % and the deck stays straight, a bore keeps its ends; one point, two points, a zero cap, a cap array of the wrong length). Built with the code (not seen red). Corridor self test of 31 Oct 03:27: 481 / 481 (K33, K33b the relaxation, K34 the culvert keep-outs by way chainage — the first keep-out was a disc on the centre line that never met the furniture line 5 m beside it, 413 pieces counted inside on the square; the audit now works in the road frame, half the gap along the road and from the carriageway edge out to the furniture line; the first K33 run failed on its own expectation: a 200 m lead-in was inside the cap's 214 m transition, so the line's end had moved 0.5 m — the test now gives 300 m).
### 9.21 The cell importer's full build, and the bridge kit's rules in C++ (I2 + R6-1, 31 Oct 2026)

**The importer (head, from perf's STEP4_RESULTS.md 11.0).** `HtsCellImport` built every cell with `BuildFromMeshDescriptions(bFastBuild)`: the editor gets its render data at once, but the call leaves `UStaticMesh::bDoFastBuild` set, so any later full build (the cook, a `PostEditChange`) took the fast path again or — inside a -nullrhi commandlet — the asynchronous full build wrote garbage bounds and 0 Nanite clusters into the DDC: 138 of Kumaon's 2,836 cell meshes carry NaN bounds in every cook (288 warnings in perf's `pkg_r2.log`), the probable source of the renderer's NIL-matrix ensures and of one hang (unproven: neither happened with fully built cells). The fix, once, in the importer: after the fast build and the section fix-up the flag is cleared and `UStaticMesh::Build` runs synchronously; a cell whose bounds are not finite is counted and left out (`BadBounds` in the import summary). `CheckCorridorLevel` now fails on any road mesh with non-finite bounds or the flag still set (`nan_bounds`), and `-Task=MeshBounds -Paths=... [-Repair]` counts (and with `-Repair` rebuilds and saves) the bad meshes of any folder: the Kumaon check and repair are the head's call (rb13 is frozen; a repair touches up to 138 LFS assets). Cost: the synchronous build of 5,041 corridor cells adds minutes to `CreateCorridorLevel`.

**R6 step 1: `HtsBridgeParams`.** The bridge kit's `Tools/blender/bridges/bridge_params.py` (the bridge-builder session, `Docs/BRIDGE_KIT.md`) ported 1:1 to the core module by a sub-agent and verified here by the build and the tests: the 113 `DIMS` entries with their values, tags and source texts (`Dims()`, `V(key)`), the `hts_bridge/1` reader (`Parse`, `LoadFile`), `Validate` with the Python's messages, `Derive` with every value the assemblers use (girders, pier and abutment tops, the arch's rise / radius / ring / voussoirs / springing, truss panels and depth, Bailey bays, jhula sag / camber / towers, the culverts' cells and cut-offs), and the helpers (`MinHeight`, `StructureDepth`, `GirderDepth`, `Interp`, `SlabDepth`, `PierTop`, `AbutTop`, `BoxWall`, `RingDepth`, `FitCount`, `FitRise`). Tests B1-B64 are `check_bridge_params.py`'s 64 checks in order, B65 the nine example files, B66 the Kosi file's fields, B67-B68 a truncated text and a missing file. Differences from the Python, documented in the header: a JSON integer prints as a float in the messages; a numeric string where Python would crash gives NaN and one extra message; JSON NaN / Infinity literals are not read; no exceptions. Next: step 2, the assemblers against the golden instance lists (`R6_PLAN.md`).

**Tests:** corridor self test 549 / 549 (B1-B68 green at the first run after the data files were given to the private copy; the port compiled at the first build); the importer change is exercised by the level check of main_look13 (nan_bounds) and by the Kumaon `MeshBounds` count the head runs.

### 9.22 R6 step 2: the bridge kit's assemblers in C++, the jhula netting flag, the albedo summary line (31 Oct 2026)

**`HtsBridgeAssembler` (core).** The six Geometry Nodes generators of `Tools/blender/bridges/bridge_gn.py` (with `hts_gn.py`'s row / stack / fit rules and `make_bridge_kit.apply_params`' choice of piece variants), written in C++ by a sub-agent and verified here: `Assemble(P, Derive(P))` gives the kit-piece instances {piece, loc, rot, scale} of one bridge in the bridge frame (origin on the road surface at the bridge start, +X to the end, +Y left, Z up, metres; the deck pieces in the deck frame turned up by atan(gradient); piers, abutments, walls and towers vertical; Blender XYZ Euler degrees, so the UE mapping of `Docs/BRIDGE_KIT.md` §5 applies: loc (x, −y, z) cm, rotation S·M·S with S = diag(1, −1, 1)). Types: rcc_girder / rcc_slab, masonry_arch, steel_truss (pratt / warren / lattice), bailey, jhula, causeway / box_culvert / pipe_culvert. `Assemble` runs `Validate` first (the Python driver refuses a bad file before it touches a generator) and refuses derived values that are not `Derive(P)`. The GN's instance caps are kept (4,000 points per row, 400,000 per stack row: a 60-span arch loses voussoirs there, as in Blender); Blender's `ROUND` = floor(x + 0.5) in the kerb rule; the pipe barrel is always the D1p2 piece (as the GN); `_Old` names when the file's weathering is > 0.5 (env-gap's two SM_HTS_Rd_* pieces have one finish). `LoadGolden` reads the kit's golden lists, `MatchGolden` pairs two lists as multisets (same piece, locations within TolM, scales within TolScale, rotations within TolDeg as the angle of the relative rotation, so 180 = −180 and a flipped triple is one rotation).

**Tests (`HtsBridgeAssemblerTests.inc`).** A1-A10: the 9 example files and the Kosi against their golden lists (`Data/Bridges/golden/*.instances.json`, regenerated by the bridge-builder at ea9d8e69b with the jhula netting): every list matches exactly, 0 unmatched, equal counts, at 1 cm / 0.5° / 0.01 scale (the actual deviation is ~5·10⁻⁵, the golden rounding). A11-A16 pin the paths no golden list covers to a Python mirror of the generators that reproduced every golden list (`claude_temp/r1to1/r6/step2/_proto/proto_assembler.py`): a solid 8 m slab (232 instances), the 45.7 m truss as Pratt (564) and Warren (562), a 2 % graded deck (the last barriers, a bearing and the first pier cap within 1 mm), 60 × 20 m girder spans (7,200) and a 60 × 12 m arch (22,329, the voussoir row capped at 4,000). A17-A21 break tests (an invalid type, no spans, derived values of another file, a golden list that is not there, a JSON file without an instance list: each refused by name, the output emptied). A22-A27 `MatchGolden` itself (a list against itself, a 5 cm move, a 5 mm move, 180 written as −180, a 1° rotation, order and the `_Old` finish). Not pinned to a Blender output (no golden exists): the gradient and skew composition (every example has gradient 0; A14 pins the mirror's XYZ-Euler rule). Not ported: the DrawWear / wear tiles row (the GN row exists; the driver never enables it).

**The jhula netting flag (found by the port).** `bridge_params.schema.json` carries `jhula.netting` (R11, ea9d8e69b) and `apply_params` sets the GN's `Netting` input to 1.0 when the field is truthy or absent, else 0.0; the step-1 port had no such field, so the C++ placed the mesh panels always. Fixed test-first in the sub-agent's VS mock build of the two modules (`r6/step2/_proto/mock/build_and_run.bat`, cl /W4 /WX, seconds): B69 (`FJhula::bNetting` read as the Python's truthiness: absent / true / a non-empty text / a list / 2 on; false / 0 / null / "" / [] off; a null is read from the raw field, since `dict.get` gives None for it) and A28 (`test_jhula_80m` with netting off: 346 of the 482 instances, no mesh panel, the 68 deck plates kept) were red (2 of 97), then green (97 / 97), then the UE build and the corridor self test.

**The albedo summary line.** look13's `CorridorMaterial` report printed `albedo: grass mix 0.101 -> 0.210, dirt 0.035 -> 0.200` while the per-surface lines said x 1.500: the summary used the raw factors, not the clamped ones (`HtsCorridorMaterial::SetAlbedo`). Fixed to the clamped factors; the measured state of the corridor instance after look13 is grass mix 0.101 → 0.152, dirt 0.035 → 0.052, rock 0.037 → 0.056 (Rec.709 Y of the linear base colour, every 4th texel), i.e. still well under Oke (1987) Table 1.1's grass 0.16-0.26 and the head's soil 0.15-0.25 because the factors are clamped at 1.5 until a frame measurement (the sky session's method on the t13 overcast sheet) settles whether the source read or the eye is right.

**Tests:** corridor self test 578 / 578 (549 + A1-A28 + B69); mock 97 / 97; A28 and B69 seen red first; A1-A27 were written by the sub-agent against the golden lists and were not seen red in this session (their red is the mock build before the port existed).

### 9.23 look13 on main, the check's tie rule, the Kumaon flag count, graph shoulders (I2b + G2, 31 Oct 2026)

**look13 on main (ea9d8e69b, 04:13-04:28, under the editor lock).** The parent material regenerated with `DataOffsetM` / `DataSizeM`, `CorridorMaterial` with the albedo factors clamped at × 1.5 (grass mix 0.101 → 0.152, dirt 0.035 → 0.052, rock 0.037 → 0.056: the sources read dark, the frame decides, §9.18), the corridor level recreated from the frozen template `out/ar_square_level` (5,041 cells built synchronously, **0 left out for bounds that are not finite**, 11 min), the edit layers merged, the check run: **grass_possible 0** of 19,507,448 road surface points within 1.2 m of a road edge (G1 proven on main), texels_differ 0, rendered heightmap worst 0.77 cm, 12,074 collision traces 0 missed, worst 0.98 cm off the mesh, **nan_bounds 0**, overlaps 64 (junction surfaces over strip ends, worst 67 cm, informational) — and one trace that hit `LandscapeStreamingProxy_14_2_0` at exactly the sample's own z (game (13171.7, −11392.4) m, a bilinear landscape cell meeting the road plane), on which the check failed, so the grass audit, the Kumaon dry A/B, the frames and the t13 sheets did not run (`main_look13b.sh` runs them behind the bridge import's and env-gap's lock slots).

**The tie rule (I2b).** `HtsCorridorLevel::TraceVerdict(bHitRoad, HitZ, SampleZ, TolCm)`: a road mesh hit is Road (its height goes to `worst_cm` as before); another actor within the 2 cm mesh tolerance of the sample height is Tie, counted as `hit_other_tie` in the report and logged (the first six), not a failure; beyond it Other (the landscape poking through, or a hole in the road collision), the failure as before. Test L8 (red first: the function did not exist; three checks).

**The Kumaon count (the head's order of 04:12, read-only).** `-Task=MeshBounds -Paths=/Game/HimalayanTruckSim/Roads/Cells,...` on main at 04:29: **2,836 of 2,836 cell meshes carry `bDoFastBuild`** (their bounds are finite in the editor; the cook's NaN bounds came from the asynchronous full build on these, §9.21), 0 repaired (no `-Repair`): a repair touches every cell asset of the frozen rb13, the head's call. The second path was not read: `FParse::Value` stops at the first comma unless `bShouldStopOnSeparator` is false — fixed, pinned by L9; the corridor's 5,041 cells are covered by the level check's `nan_bounds` 0 anyway.

**Graph v2 shoulders (G2, env-gap's request of 04:30).** `shoulder_l` / `shoulder_r` were null ("unknown"); they now carry the class shoulder per side that the mesh, the carve and the furniture already use (`HtsCorridorRoads::ShoulderM`, exposed): IRC:52-2019 Table 6.2 NH / SH 1.5 m; MDR 1.0 m and ODR 0.75 m are design values (the cells did not survive the text extraction, §9.19); tracks 0.5 m a design value; the same value both sides (no asymmetric source; the real NH109 shoulders look narrower than 1.5 m in the photos: to measure). K14 expects the numbers (red first: null).

**Tests:** corridor self test 582 / 582 in the private copy (578 + L8 × 3 + L9; K14 changed); L8 and K14 seen red first, L9 pins engine behaviour (green at once). Not yet run on main: the check with the tie rule (after the head's next rebuild, 2 min) and look13's frames.

### 9.24 Furniture keep-outs from env-gap's headwall file (G3, 31 Oct 2026)

**The request (env-gap, 04:46).** The culvert gaps of §9.20 cover the 76 water crossings; env-gap's W1 cross-drain headwalls follow the sags and the spacing rule (1.3 per km as built: 2,358 on the square), most of them away from any mapped course, and a headwall is 3.6 m along the road (its kit bbox ± 1.80 m), so the parapet / W-beam runs must leave each one a gap of its length + 0.7 m each side. The positions come from env-gap's placement on the frozen template (`claude_temp/env_gap/place/out/square_level_dry/culvert_headwalls.json`: way, s, x, y, along_m; deterministic from the same inputs as the main run).

**The reader (`HtsCorridorRoads::LoadKeepOutFile`).** `{"headwalls": [{way, s, x, y, along_m}]}` or a bare list → one `FHtsFurnitureKeepOut` per entry on the way's chainage (2D, as graph v2's samples and the furniture stations measure it), `HalfM = max(2.5, along_m / 2 + 0.7)` (env-gap's rule; 2.5 m = the 5 m culvert gap). Entries without a numeric way or s are skipped and counted; a file that cannot be read, is not JSON or holds no list is refused with the reason. **The on-road check (`DropKeepOutsOffRoad`):** the file is another session's, so an entry whose (x, y) lies more than 5 m from its way's centreline at its s, or whose way is not in the corridor, is dropped and named: a wrong chainage would cut the parapet in the wrong place. **`CorridorBuild -KeepOut=<file>`** joins the entries to the culvert keep-outs before the furniture runs; more than 5 % dropped refuses the file (a chainage frame mismatch would otherwise lose the gaps silently); the audit of §9.20 (`furniture_in_keepout`) covers them.

**Tests:** K37 (red first): the counts and half widths (2.5 for a 3.6 m headwall, 3.7 for a 6 m one), two entries without way / s skipped, the drop of an entry 20 m off its way and of an unknown way, a bare list, a missing file, a file without the list, a truncated file. Corridor self test 588 / 588. Not yet applied to the template: the ar_square rebuild with the file and the level (look14) follow env-gap's main run; the gaps are then visible in the frames next to env-gap's headwalls.

**G3b, the first template run (05:00).** The run refused the file: 372 of 2,358 entries "not on their way at their s", because the entry's (x, y) is the headwall's own spot at the road EDGE (5-6 m from the centreline on a trunk road) and the check was a plain 5 m radius around the centreline point at s. The check now projects the spot onto the way's centreline and tests the CHAINAGE there (within 5 m of the entry's s: the frame check that matters) and the lateral distance (within 15 m); the messages say which failed (K37 changed first: a headwall 6 m beside the road at the right s stays). The same run of look13c found that the editor's `-ExecCmds` splits its commands on commas, so the grass audit's `x,y;x,y` spot list arrived as "no spots" and its `quit` never ran: the audit takes `x:y` pairs too, the look scripts use them, and the audit runs on main after the head's next rebuild.

**G3c, the second template run (05:25).** With the projection rule the file gave 2,322 gaps (36 entries dropped: their s and their spot disagree by more than 5 m, named in the log since G3c) and the furniture audit flagged 29 pieces inside a gap: guard stones and parapet posts at along 2.17-2.25 m of a 2.5 m half gap, whose samples sat just outside it (the removal cleared samples with |s − gap| ≤ HalfM) while the audit, projecting a piece 4.5 m out onto the strip's chord on a bend, measures it up to 0.25 m nearer. The removal now clears every sample within HalfM + StepM / 2 + 0.25 m (the samples are 1 m apart: 0.75 m more each side), so no piece stands inside the gap the file asked for and a parapet ends at most 1.25 m before the gap's edge; K34's bands pin it (red first). The template was rebuilt a third time with it for look14.

**G3d, the third template run (06:05).** Still 14 pieces inside gaps: the parapet posts of a SIDE ROAD at junctions where env-gap's spacing rule had placed a headwall (a gap was keyed to one way and its chainage, while the audit scans every road's pieces). The gap now carries its middle (`FHtsFurnitureKeepOut::At`, the furniture's game frame; CorridorBuild fills it from the crossing point or the headwall spot) and clears any road's samples within HalfM + StepM / 2 + 0.25 m of it; the audit counts other roads' pieces by the same disc (K34e, red first). The road-closed end barriers yield to a keep-out at their station too (K34d; they are off on the square). The 36 entries the file check dropped as "9,641 m beside the road" lay on way 658399443, which the square cuts into six corridor roads (803 m, 23 m, 371 m, 20 m, 111 m, 6,205 m: a way that leaves the square and comes back; 11 such ways, 28 roads): the check looked only at the first piece and now tries every piece (K37b, red first). Known limit: a keep-out is matched by (way, chainage) in the furniture of its own way, so on a split way it may also cut another piece at the same chainage.

**G3e, the fourth template run (06:37).** 239 pieces inside gaps, every one of a NEIGHBOURING road: the two legs of a hairpin run 5-6 m apart and the upper leg's W-beam or parapet faces the lower leg's headwall; G3d's spatial rule tested the neighbour's centre-line sample (4-5 m from the gap) and missed the piece standing 4-5 m out from it. The furniture line point per side (`PointAt(Sm, i, Side, OutsideM)`) is now tested against every gap's middle with the same reach (K34f, red first: two legs 6 m apart on a 4 m bench, a 5 m gap at the lower leg's uphill edge). The same run gave the first real bridge records (§9.26): 74 of 74 built, 26,602 instances, 0 refused.

**G3f, the fifth template run (07:08).** Every entry of the file taken (0 dropped), 14 pieces left inside gaps: parapet posts on the FAR side of their own road from the headwall. The file carries each headwall's side (a cross-drain's headwall stands on one side), while the keep-out cut the keyed way across its whole width by chainage, as a culvert's gap must. `FHtsFurnitureKeepOut::bFullWidth`: true for the 76 culvert gaps, false for the file's 2,358, which cut only by the disc around their spot (the furniture line point of either side); the audit counts them by the same disc (K34g, red first: a ridge road with runs on both sides, a one-sided gap at the left edge opens the left run and leaves the right one whole). The sixth template rebuild with it feeds look15.

### 9.27 R6 step 4: the kit's pieces in the corridor level, and the check that counts and traces them (31 Oct 2026)

**Placement.** `CreateCorridorLevel` reads `roads/bridge_instances.json` beside the road cells (§9.26) and spawns one actor per built bridge (folder `Bridges_Corridor`, label `Bridge_<way>`) with one instanced static mesh component per distinct piece; each instance's transform comes from `loc_cm` and the exact rows (the piece's local axes in the game frame; UE's `FMatrix` holds row vectors, so the matrix is the file's), the scale per local axis; `rot_deg` is used only without rows. The pieces are the bridge-builder's import `/Game/HimalayanTruckSim/Bridges/Kit` (f94b2f558: 144 meshes, `_Old` = the weathered finish); a piece missing from the kit is named in the report and fails the task. The bridge-builder's cost figure stands (the Kosi as 1,226 plain actors = +0.1 ms GPU Nanite base pass): the instancing is a nicety.

**The check (C20 of `R6_PLAN.md` step 5).** `CheckCorridorLevel` counts the bridge actors and their instances against the file and traces every built deck 5 m from its start (from 1 m above, down 20 m): the first hit must be the road mesh (the deck strip is asphalt drawn by the road, `DrawWear` 0), not a kit piece; `bridges {in_file, actors, instances, deck_traces, kit_first, deck_other}` in the report, a count mismatch or a kit piece before the road fails the check.

**Tests.** L10 (red first with stub functions): the reader on a hand-made file (two bridges; the rows (0 1 0), (−1 0 0), (0 0 1) give yaw 90; `rot_deg` gives pitch −1.145763 without rows; the scale (2, 1, 1); the origin in cm; the built flag), a missing file, another schema and a truncated file refused by name; L11 the asset path. The placement and the check themselves run on main after the head's next rebuild (look15, with the Kosi bridge frame beside the CC photo); the instances file of the frozen template (`out/ar_square_level14/roads/bridge_instances.json`) is their input.

### 9.28 The Kumaon cell repair, first run (31 Oct 2026, 06:54-07:10): the gate stopped it on 126 furniture cells

**The order (head, 05:00).** Every Kumaon road cell mesh (`Roads/Cells` 2,836, `Roads/FurnCells` 1,353, `Roads/WallCells` 1,351) carries `bDoFastBuild` from the fast import (§9.21), the root of the NaN bounds that perf's cook of 30 Oct warned about (288 `FStaticMeshRenderData::Serialize found NaN in Bounds` lines = 80 distinct meshes: Cells 36, FurnCells 25, WallCells 19; the 29 Oct sweep's 77 is the same population by another read). The controlled job (`claude_temp/r1to1/kumaon_repair.sh`): a backup of the three folders outside the project (`D:/HimalayanTruckSim_UE/backup_kumaon_cells_20261031`, 756 MB, `restore.sh`), the before counts per folder (`-Task=MeshBounds`: all 5,540 flagged, bounds finite in the editor), Kumaon dry frames at the usual spot twice (the second run is the noise control: two runs of the same state differ by 4.3 / 5.6 of 255 at this spot with the clock frozen), then `-Task=MeshBounds -Repair` per folder (the flag cleared, a synchronous `UStaticMesh::Build`, saved), the after counts, frames and a pixel A/B gated on the control (+ 1.0 of 255, + 5 points), a cook of the Kumaon map for the NaN count, the LFS size delta, and a commit through a private index with the LFS clean filter (`commits/cmt_lfs.sh`; `cmt.sh` hashes without the filter and must never see an LFS asset).

**What happened.** `Roads/Cells`: 2,836 of 2,836 repaired and saved. `Roads/FurnCells`: 1,227 repaired and saved; **126 came out of the synchronous build with garbage bounds** (extents such as 4·10¹⁵ or 3·10²⁴ beside zeros: uninitialised numbers, not NaN) although their saved bounds were finite before (e.g. `SM_RoadCell_0_11`: 51 × 131 × 6 m); the job stopped there by its own gate, those 126 were not saved (their files keep the previous day's time), `WallCells` was not touched, nothing was committed, the backup is intact. At that hour the reading was that these 126 carried something the build could not bound; the diagnosis below shows the read, not the cells, was at fault. The head's decision (07:20): keep what passed uncommitted, no cook or package of Kumaon by anyone until resolved, diagnose the 126 (`-Task=MeshBounds -Inspect`, 1978ff60b: per bad mesh the source vertices, not-finite and denormal positions, triangles, polygons and source extent, the render data's LODs, LOD0 vertices / triangles / sections, Nanite and material counts), fix the cause in the importer rather than per cell, delete empties with their actors (before / after frames) if that is what they are, and report the cause and the plan before the final run. A lesson on the way: `git status` is not a record of what a job wrote here (the index is stale for many LFS assets, §A of the project assessment), so the job's commit list is now the files newer than the backup's `restore.sh`.

**The diagnosis (07:19, `kumaon_inspect.sh` on rebuild #38, read-only).** All 126 are sound: source present, 0 not-finite and 0 denormal positions, 312-7,620 triangles each, 2-3 sections, 1 LOD, the source extent equal to the asset's (e.g. `SM_RoadCell_0_11`: 1,552 vertices, 1,272 triangles, 51 × 131 × 6 m). Nothing empty, nothing degenerate. The garbage extents were a read too early: the editor compiles static meshes asynchronously (`Editor.AsyncStaticMeshCompilation`), `UStaticMesh::Build()` returns before the render data is final, and `-Repair` read `GetBounds()` right after it; 1,227 of 1,353 had finished (or hit the DDC) by then, 126 had not. The same read sits in the importer's own fix of §9.21 (the corridor import passed by timing). **The fix, in both places:** after `Build()`, `FStaticMeshCompilingManager::Get().FinishCompilation()` when the mesh `IsCompiling()`, and only then the bounds. **The plan (the head's go):** the final run repairs FurnCells (the 1,227 already saved are no longer bad and are skipped; the 126 get a finished build) and WallCells, counts after (0 flagged, 0 not finite), frames against the before and control frames of 06:56, the Kumaon cook (0 NaN warnings against 288), the LFS delta, and commits exactly the files it wrote. Nothing is deleted. The 2,836 Cells and 1,227 FurnCells already saved are consistent: the engine finishes a mesh's compile before it saves the asset.

**The final run (07:34, rebuild #39 with I2c) and the lesson (08:00).** With `FinishCompilation` in place the 126 read the SAME garbage numbers as at 07:01 (e.g. `SM_RoadCell_0_11`: extent Z = 4161136115056640 again) and 524 of the 1,227 furniture cells the first run had "repaired and saved" read empty bounds (0, 0, 0): the first run had read the old, finite bounds while the build was pending, judged them repaired and saved them half-built. The job stopped by its gate, nothing was committed, and the three folders have to be restored from the 06:54 backup (this session's permission layer refused the restore twice; the producer decides who runs `restore.sh`). Perf's findings from its own copy (HtsDevR1Fix, the same night) settle the cause: with the flag cleared, the ASYNCHRONOUS build that `PostEditChange()` queues in a -nullrhi commandlet wrote 0 Nanite clusters and garbage bounds INTO THE DDC, while a synchronous `UStaticMesh::Build(FBuildParameters{bInSilent})` in the same commandlet produced correct data for all 5,540 cells, under a NEW DDC key (`bUseFullPrecisionUVs = true`). So the deterministic garbage and the empties here are poisoned DDC entries served back by the synchronous build; `HtsBuildStaticMeshNow` already builds synchronously and never calls `PostEditChange`, and the `FinishCompilation` of I2c was a no-op. **The lesson, for every cell job:** (1) a rebuild of the Kumaon cells must not use the poisoned keys: a fresh, private DDC (`UE-LocalDataCachePath` under claude_temp plus `-ddc=NoShared`) or a key change for those meshes (perf's full-precision UVs); (2) the verdict comes from a RELOADED saved asset in a second process, never from the in-memory read after the build; (3) perf's per-mesh metrics are the gate: LOD0 triangles at least half the old count, `NumClusters` > 0 where Nanite, bounds finite and radius < 1e7, plus the frames A/B against a noise control; (4) a job that writes to the shared DDC stays off until the trial on the 126 (`kumaon_trial.sh`: a real-RHI commandlet with the stall guard, `-List`, `-Repair`, the reload read, `-Repair -NoSave` as the probe of the main DDC's entries) has shown the method works.

### 9.29 look15 on the real square: the bridges stand but carry nothing, and the ground's hue (31 Oct 2026, 07:34-08:40)

**What look15 proved.** Template #6 (the 2,358 headwall gaps of §9.24, 0 pieces inside) made the level; the merge passed; the 74 built bridges were placed AND saved (74 actor files under `__ExternalActors__` with the `Bridge_<way>` label and an instanced static mesh component each, 2.6 MB; 5,369 files = 5,035 road cells + 256 landscape proxies + 74 bridges + 4). The corridor cells' reload-after-save read in a second real-RHI process (08:02, head's (c)): 5,035 static meshes under `/Game/HimalayanTruckSim/Roads/Corridor/AlmoraRanikhet`, 0 not finite, 0 with the fast-build flag.

**The check's own gap (I2e, `b3691cd43`).** The check reported "74 built in the file, 0 actors in the map": `FForEachActorWithLoadingParams::ActorClasses` listed only `ALandscapeStreamingProxy`, `APlayerStart` and `AStaticMeshActor`, so World Partition never loaded the bridge actors (plain `AActor`s) in the check's process. Now every actor class is loaded, as the game loads them; the re-run on the same saved map (08:08, rebuild #41) passed with 74 actors and 26,602 instances.

**The bridges carry nothing (the finding).** With all 74 loaded, the deck trace (5 m along the deck, from 1 m above the road profile 20 m down) still met the landscape 1.7-4.8 m below for 58 bridges and a kit piece for none. The trace points are exact: matched against `corridor.json` (the game frame is x east, y = 4 − y_grid: the landscape is centred; `centre` = [x, y, profile z, DEM z]), every origin of `roads/bridge_instances.json` lies 0.00 m off the road centreline at the profile height. Two halves: (1) bridge ways carry no road mesh since R6 (`HtsCorridorRoads.cpp:65` skips `bBridge` and `bTunnel` strips: the deck is the kit's job); (2) the kit meshes blocked nothing a trace could meet. The bridge-builder then showed (be456a062, `Docs/BRIDGE_KIT.md` 13) that the kit meshes DO carry UCX hulls (126 of 144; the 18 without are cables, hangers, bearings, posts, Bailey stringers and transoms, truss bracing) and that the engine cooks a mesh's collision asynchronously while a commandlet never ticks: a trace right after the load meets nothing, the same traces after a few editor ticks meet every piece. So the check (G8) creates the kit meshes' physics meshes and recreates the bridge components' physics state before the deck traces, as it already did for the road cells, and traces simple, as the truck's wheel, ground and contact queries do (a complex trace drops between the Bailey chess planks). The arch had a real gap, nothing walkable between the spandrels: the generator now lays asphalt tiles over the deck and the C++ assembler the same row (the Kosi from 1,226 to 1,306 instances). A truck would leave the road at 58 of 74 bridges; the 16 "road" hits are short spans where 5 m along is already the far approach. The check counts `kit_meshes` / `kit_no_collision` (G4) and, since G5, fails on C20 until every built bridge's deck trace (1.5 m along the deck) meets a kit piece within 30 cm of the road profile; the collision goes in at the source (the bridge-builder: UCX hulls in the Blender kit, a legacy FBX re-import, a test). Until then the corridor is not drivable across its bridges.

**The ground's hue (G4).** The albedo question of §9.25 closes with a measurement: the BaseColor buffer of the 22 m frame read linear ground (0.074, 0.083, 0.024), Y 0.077, chromaticity r 0.41 g 0.46 b 0.13; road 0.141 (overcast) / 0.180 (noon). A BaseColor buffer is visible-band only, and green vegetation reflects 5-10 % there (Oke 1987's broadband grass 0.16-0.26 includes the near-infrared the leaves reflect), so the level was in range for green grass; the fault was the hue, a lime cast with the blue fraction (0.13) below every real region measured. The target is measured in a CC photograph of a Kumaon road: `wm_bageshwar_kanda_road_01.jpg` (Wikimedia Commons, CC BY-SA 4.0, 24 Nov 2019; `measure_basecolor.ps1`, linear after the sRGB decode): the sunlit verge straw mix r 0.48 g 0.34 b 0.18, the pine canopy green r 0.34 g 0.41 b 0.26, the sunlit asphalt Y 0.109. The sim's default date is 14 October 12:00 (`HtsEnvState.cpp`), between the green and the straw season, so the target chromaticity is the midpoint r 0.41 g 0.375 b 0.22 (a labelled design value between two measured endpoints) and the luminance 0.12 is anchored on aged asphalt 0.12 (Oke 1987 Table 1.1: asphalt 0.05-0.20) = the verge at 1.0-1.8 x the asphalt as measured. `-Task=CorridorMaterial -GroundRead=r,g,b` (the ground as rendered) sets the two grass tints per channel by `HtsAlbedo::TintFor` (K38) so the next read lands on the target; the verification is look16: material, frames, the measurement against the target, the lit frame beside the measured photograph and beside look15's lime frame. Still unproven: the dirt and rock tints (their own regions not yet read), the grass audit in the unattended editor (no grass instance renders without a viewport: no proof either way).

**The seasonal ground table (head's correction, 31 Oct 08:4x: ground regions only, the pine canopy out; measured with `measure_basecolor.ps1`, linear after the sRGB decode, chromaticity = the channel's share of R+G+B; the luminance anchored on an in-frame reference where one exists: dry asphalt 0.12 and wet asphalt 0.07 inside Oke 1987 Table 1.1's asphalt 0.05-0.20, a white road sign 0.8 = a design value).**

| Season (the head's four) | Photograph (Wikimedia Commons, CC) | Ground region | Chromaticity r / g / b | Luminance, anchored | Note |
|---|---|---|---|---|---|
| Monsoon (Jul-Sep) | `wm_beautiful_danger_zone.jpg`, 9 Jul 2016, overcast | the green slope's ground cover | 0.30 / 0.43 / 0.27 | 0.06 (the sign's white at 0.8) | overcast light is bluer than D65: b may read high by ~0.02 |
| Post-monsoon, early (6 Oct) | `wm_nh_109_at_kakrighat.jpg`, 6 Oct 2024, low sun + flare | the verge grass by the kerb | 0.46 / 0.35 / 0.19 | none (the asphalt is flared, 0.37) | warm low sun and veiling glare: r high, level unusable |
| Post-monsoon, late (24 Nov) | `wm_bageshwar_kanda_road_01.jpg`, 24 Nov 2019, sun | the sunlit verge straw mix / the straw bank | 0.48 / 0.34 / 0.18 and 0.42 / 0.34 / 0.24 | 0.22 and 0.10 (asphalt 0.109 measured = 0.12) | the two together = the November ground, mean 0.45 / 0.34 / 0.21, Y 0.16 |
| Winter (3 Jan) | `wm_ranikhet_1.jpg`, 3 Jan 2010, sun | the sunlit straw verge / the straw mound | 0.41 / 0.33 / 0.26 and 0.38 / 0.35 / 0.26 | none (the road is clipped at 0.56) | chromaticity only |
| Pre-monsoon (26 May) | `wm_way_to_jageshwar_temple_almora.jpg`, 26 May 2017, fog | the pine-needle litter bank / the litter verge | 0.45 / 0.32 / 0.23 and 0.43 / 0.30 / 0.27 | 0.07-0.10 (wet asphalt 0.07-0.115 measured = 0.07) | flat fog light: the cleanest ratio; the litter, not grass |

**The 14 October target** (the sim's default date, `HtsEnvState.cpp`): the ground turns from the monsoon green to the November straw over October-November, so the target is the date-weighted mean of the two measured ends, 14 days into the 61 (weight 0.77 green, 0.23 straw; a labelled design value, the turn being neither measured nor linear): chromaticity r 0.34 g 0.41 b 0.25, luminance 0.085. Against look15's render (r 0.41 g 0.46 b 0.13, Y 0.077) that is a hue move, not a level move: blue x 2.1, red x 0.88, green x 0.96. It replaces the first target of G4 (r 0.41 g 0.375 b 0.22, Y 0.12), which had taken the pine canopy as a ground endpoint; `-GroundTarget=0.085,0.34,0.41,0.25` carries it without a rebuild (look16b), and the four seasons are wired as `-Season=<0..3>` (G6): the instance's Season scalar (the parent's parameter, unconnected until the per-season tints exist in the graph) and the season's measured target from this table. The visible-band statement of G4 (green vegetation 5-10 %) now rests on these measurements (monsoon ground 0.06, early-October grass dark against its asphalt); the spectral-library integration the head asked for (USGS splib07 green grass, dry grass, soil over the Rec.709 primaries) needs the library's ASCII archive (`ASCIIdata_splib07a.zip`, the per-sample files are not served singly), a download that waits for the producer's go.

**The visible band from the spectral library (head's point (1), 31 Oct 09:0x).** ScienceBase (the splib07 release, DOI 10.5066/F7RR1WDJ) answers a plain fetch with a Cloudflare challenge, which this session does not bypass; the same samples are served per file by the 2003 release on the USGS publications server (Clark et al. 2003, USGS Open-File Report 03-395, splib05a, public domain; splib07 carries them under the same sample IDs). Integrated over the CIE 1931 2-degree colour matching functions under D65 (CVRL tables) to linear Rec.709 RGB (`claude_temp/r1to1/tmp/spectra_to_rgb.py`; a flat reflectance of 1.0 gives the white 0.9999 / 1.0001 / 0.9998), the chromaticity in the form of the ground targets (each channel's share of R+G+B):

| Sample (splib05a / splib07 ID) | Y (visible) | linear Rec.709 RGB | r / g / b | 550 nm | 850 nm |
|---|---|---|---|---|---|
| Lawn_Grass GDS91 (Green) | 0.0725 | 0.061 / 0.081 / 0.029 | 0.358 / 0.473 / 0.169 | 0.10 | 0.71 |
| Dry_Long_Grass AV87-2 | 0.239 | 0.300 / 0.232 / 0.123 | 0.458 / 0.354 / 0.187 | 0.24 | 0.36 |
| Golden_Dry_Grass GDS480 | 0.167 | 0.223 / 0.158 / 0.082 | 0.482 / 0.341 / 0.177 | 0.16 | 0.31 |

So green grass reflects 7 % of the visible band and 71 % at 850 nm: Oke's broadband 0.16-0.26 is the near-infrared, and a BaseColor of 0.07-0.08 is right for green ground. The lab numbers meet the photographs where they overlap: the November verge straw mix measured in `wm_bageshwar_kanda_road_01.jpg` (r 0.48 g 0.34 b 0.18) is the golden dry grass to the second decimal. They correct one photograph: the monsoon slope under overcast read b 0.27 where the lab green grass gives 0.17 (the bluer overcast light), so the 14 October target of the table above carried too much blue. The lab-weighted 14 October mix with the same date weights (0.77 green lawn grass + 0.23 golden dry grass, a labelled design value) is Y 0.094, r 0.41 g 0.41 b 0.17, and that is the target of look16c (`-GroundTarget=0.094,0.41,0.41,0.17`); the lab's gap is the soil and litter endpoint (the 2003 release's S section holds minerals), so the dry grasses stand for the litter until a soil spectrum is in hand. The files live under `claude_temp/downloads/usgs_splib07` and `claude_temp/downloads/cie` with their SOURCE.txt (URL, date, licence); nothing of them ships.

**look16 (08:33, rebuild #42) measured the pipeline, not the tints.** The material task ran after the level and reset `GroundTex` to the no-data texture (its `Make` wrote the no-data textures unconditionally), so the ground-use layer of G1 vanished, the whole landscape rendered as bare ground (BaseColor 0.046 / 0.046 / 0.022, grey-brown, the sheet `t16_before_after_ovc.png`) and the two tint passes rendered identically; the level check on that state says "GroundTex is T_HTS_NoData_GroundTex, not this terrain". G5c keeps a real data texture already on the instance; the runbook's order (material before the level) was the only guard. look16b (08:51, rebuild #43 with G5c) still rendered the ground as bare with tints up to x 19: G5c had nothing to keep, the instance already held the no-data texture, so G7 adds `-Task=CorridorGroundUse`, the level step's ground-use texture and parameters on their own, and look16d measures the restored state. The same check (binary #42) counted 63 of 74 deck traces meeting a kit piece first and 4 kit meshes without collision, where the 08:08 check had met none: the kit changed under the bridge-builder's re-import between the two runs; G5's C20 gate reads that state as deck_kit_ok / off / road / other with the worst offset.

**look17 (10:02-10:29, rebuild #49, template #7 with the wearing coat).** The level from template #7 placed the 74 bridges with 28,965 kit-piece instances (2,363 wearing-coat tiles) and 0 pieces missing; the merge passed; the check read 5,035 road actors, 0 missed, the ground-use texture of this terrain with 0 of 1,100,146 texels differing, `grass_possible` 0. C20 with the probes that follow the road profile (G11) and span the drive surface (G11b): 216 probes, 188 met a kit piece and 20 a road cell within 30 cm, 6 off, 2 landscape, worst 116 cm; 4 of 41 kit meshes without hulls (Bearing, TrussFloorBeam, TrussPortal and one more: the bridge-builder's non-walkable list, no probe met them). The gate stays red by 8 probes on 4 bridges, each with its cause in the grid rows: the Kosi masonry arch 357309432, whose tiles sit +68 cm at 50 % and +116 cm at 75 % of the deck above the road profile across the whole width (the deck follows the bridge frame's straight gradient between its ends while the road profile between them dips: a deck / profile mismatch over the span, visible as a hump at the far end in `t17_kosi_bridge.png`; the fix is a straight profile for a bridge way between its ends in the corridor build, `HtsCorridor::DeckProfile`); way 636624370 (12 m girder), where a road cell runs +80 to +117 cm along the deck's centre line for 6 m while the road 2-4 m to the right sits at the profile, and way 1153375215 (8 m) with a road cell +76 cm at 75 %: the approach strip's end or a pad over the span, the family of look16d's +121 / +106 cm, for the road builder to cut at a bridge start; and the box culvert 1341661471, where the landscape lies +17 cm at 25 and 50 % of the cells: over a culvert the embankment is the road, since bridge ways carry no mesh, so the rule should take the landscape within 30 cm as drivable for culverts, or the road mesh should continue over them.

**The hue passes read wet ground.** OvercastWet is wet, and the weather surface darkens a wet base colour by design, so the three passes read Y 0.054, 0.068, 0.080 (r .423 g .433 b .144) against the dry target 0.094 and multiplied the tints up until the DRY ground (the clear-noon frame of the same instance) read Y 0.165, r .436 g .441 b .123, the far hills 0.286: a bright yellow hillside beside the Kakrighat photograph (`t17_noon_kakrighat.png`), worse than look15's lime. The BaseColor buffer is unlit but not dry; the read for a tint pass must come from a dry preset (ClearNoon; the preset list has no dry overcast), and the OvercastWet frames show the wet look only. From look18 on the passes read dry frames; the lab target (dry spectra) matches that regime.

**look16d / look16e (09:12-09:48, rebuilds #45 and #46) and what they corrected.** The ground-use restore (G7, `-Task=CorridorGroundUse`) put `T_almora_ranikhet_GroundUse` and the instance's `DataOffsetM` / `DataSizeM` back after look16's wipe: the check read 0 of 1,100,146 texels differing and `grass_possible` 0, and the material runs of look16e kept the texture ("GroundTex kept", G5c), so the pipeline of G1 is proven end to end. The hue pass converges on the lab-weighted 14 October target in two steps (the parent's tints read 0.062 / 0.068 / 0.022, then Y 0.076 and r .412 g .445 b .143, then Y 0.085 and r .421 g .431 b .148 against 0.094 and r .414 g .414 b .172): each pass closes about half the gap because the measured region holds grass and other layers, so look17 allows three. look16d's three material runs had failed on the missing Season parameter (G6 set the instance's scalar while the parent's regenerate is deferred): G9 tolerates it. C20 with the 25 / 50 / 75 % probes (G9) read 147 of 222 probes "off": the probe's own fault, its height was the bridge start's z at every chainage while the decks follow their gradient (way 238411780, a 76 m truss at 5 %: 90 / 185 / 281 cm, and the 5 x 5 grid showed a clean 5 % plane of kit hits); G11 takes the probe's height from the road profile along the way (`corridor.json` beside the template) and G11b spans the drive surface's own extent (a box culvert's cells, not its way: the bridge-builder's note). The bridge-builder explained look16d's five landscape hits (one culvert probed on its embankment, four RCC decks whose bare slab top sits 56 mm under the profile) and made the asphalt wearing coat the default on RCC and truss decks too (e4e37fb5b); G10 lays it in the C++ assembler and the mirror (their new golden lists red first, green after; the pins A11-A15 and the matcher's 816 become 248 / 633 / 631 / 966 / 9,600 and 936). Template #7 (the private build of G10) carries 2,363 wearing-coat tiles over the 74 bridges.

**The weather presets (sky, 10:0x).** Every "overcast" frame of look15 to look16e had asked for `hts.wx.preset Overcast`, which is no preset (the names are ClearNoon, GoldenHour, MonsoonDusk, ValleyFogDawn, SnowPass, NightHeadlights, StormInCloud, OvercastWet, StormBelowCloud), so the engine logged "unknown preset" and rendered the default clear day at 14 October 09:00: the lit sides of those sheets are a clear morning, mislabelled; the BaseColor measurements are the unlit buffer and stand. From look17 the overcast frames use OvercastWet, every frames run fails on "unknown preset" in its copied editor log, overcast frames pair with the overcast monsoon photograph and clear-noon frames with the sunny Kakrighat and Bageshwar ones. Sky is fixing an overcast ground-brightness bug on their side (a boost applied twice), which will change the lit overcast frames, not the base colour.

**The white ground of env-gap's frames (P1, 10:0x) and the level rebuild's reach.** env-gap's frames of main's corridor at 09:55 (an editor world driven by a Python runner, no game mode, no `HtsSkyWeatherActor`) showed the whole landscape, the road and the parapets white with a noise-mask camouflage, while signs, W-beams and stones exposed normally. It is not the corridor material: look16e's own frames at 09:40-09:46 (a -game world, the same instance with the same cumulative tints and the same ground-use texture) rendered a normal ground and grey asphalt, and the road cells never sample the landscape (no runtime virtual texture in the plugin; the cells carry their own road and furniture materials). The white covers exactly the surfaces that carry `MF_HTS_WeatherSurface`, and the parapet's camouflage is that function's noise mask: in an editor world nothing writes `MPC_HTS_Weather`, so the collection keeps the asset's saved defaults for every parameter the sky actor writes each tick (nineteen: Wetness Puddle SnowCover Ice Rain01 Snow01 Darkness StarVisibility PpDebug Lightning FogAmount WindSpeed MoonPhase CameraAltitudeM AltitudeScale RoadTemperatureC WindDirX WindDirY SnowLineAltM); the runner had set five. env-gap then found the exact input (10:2x): the nineteen scalars saved in the collection are all clear-day (Ice 0, RoadTemperatureC 15), but the eight band vectors (Wet / Puddle / Snow / Ice, Low and High) are saved as FLinearColor::Black, whose alpha of 1 reads as a metre of snow and full ice at the 1,500 m band, exactly the corridor's height; the game overwrites them every tick, an editor world never does. Sky fixes the saved collection (FillCollection in HtsWeatherAssets.cpp); env-gap's runner now zeroes the bands and sets every scalar and the camera altitude at run time; look17b shoots the same camera position in a -game world under ClearNoon and OvercastWet beside env-gap's frame. The same look found a second reach of the level rebuild: `CreateCorridorLevel -Replace` deletes the map's `__ExternalActors__` and `__ExternalObjects__` folders before it builds the level again, so every actor another session placed in the corridor map (env-gap's roadside kit of 09:48) is gone after look17; the roadside placement has to be the last step of a chain, or re-run after each level, until `CreateCorridorLevel` places the roadside instances file itself as it places the bridges. Also recorded: `M_HTS_LandscapeAuto.uasset` and `MI_HTS_Landscape_Kumaon.uasset` are modified on disk by the G1 regenerate of 01:xx (uncommitted, LFS) and `MI_HTS_Landscape_Corridor` with the two no-data textures are untracked.

## 10. Impact per generator stage: improve, do not rewrite (producer requirement of 29 Oct)

How to read this section:
- **Verdicts**: KEEP / SMALL CHANGE / SUBSTANTIAL CHANGE / ARCHITECTURAL CHANGE / REPLACE / OBSOLETE AT 1:1.
- **Effort**: engineering days as low / likely / high. **Every figure is an estimate**, made from reading the code, not measured.
- **"Corridor" vs "whole map"**: what the 1:1 corridor level variant needs, against what a 1:1 Kumaon map would need.
- **Line counts**: the main tree at `c7b747a95`.

### 10.1 Stage table

| # | Stage | Files (lines) | Verdict | Reason (from the code) | Effort L/Lk/H d (est.) | Tests: valid / to update | Data: reuse / regenerate |
|---|---|---|---|---|---|---|---|
| S1 | Extract | `HtsPbf.cpp` 204, `HtsOsmExtract.cpp` 562, `HtsOsm.cpp` 104, `HtsOsmControls.cpp` 42, `HtsOsmLayerExtract.cpp` 904 | **KEEP** (19:1 chain) + new corridor snapshot (done) | Keep list drops `lit`, `incline`, `est_width`, versions, timestamps and lamp / bus-stop nodes (`HtsOsmExtract.cpp:80`). The new `HtsCorridorOsm` keeps all of them | 0 / 0.5 / 1 (the snapshot itself is done) | PbfSelfTest valid; CorridorSelfTest E1-E8 new | reuse: `roads.json` is lat/lon |
| S2 | Network build | `HtsRoadBuild.cpp` 888, `HtsRoadBuildGeom.cpp` 384, `HtsRoadBuildIo.cpp` 502, `HtsRawNetwork.cpp` 185, `HtsRoadClasses.cpp` 51 | **SUBSTANTIAL** | Projection /HScale (`:593`, `Io:487`). Width from the class table only (`:631`). Line simplify 4 m and Gaussian sigma 3-6 m, both game m (`:23-24, 594-598`). `FitProfile` class grade caps (`:613`) | corridor 0 (replaced by the corridor stage) / whole map 3 / 5 / 8 | RoadBuildSelfTest is a gate against the 19:1 Python chain: invalid at 1:1, needs new references | regenerate: game-space |
| S3 | Routing (A* re-lay) | `HtsRouteRoads.cpp` 520 | **OBSOLETE AT 1:1** | The stage exists only because of the squeeze (`HtsRouteRoads.h:9`). At 1:1 the real hairpins survive | 0 / 0.5 / 1 (bypass) | RouteRoadsSelfTest stays for 19:1 only | none |
| S4 | Finalize + structures | `HtsFinalize*.cpp` 4,349, `HtsBridgeGaps.cpp` 540, `HtsDataStructures.cpp` 468 | **SUBSTANTIAL** (whole map); not used by the corridor | Fill 12 / cut 16 / run 40 m and MinDeck 28-16 m, all game m (`HtsDataStructures.cpp:23`). `LsSize 8129` (`HtsFinalizePart4.h:60`). Islands, stubs and dead lanes dropped (354 km, register I111). Radius floors 6-9 m | corridor 0 / whole map 5 / 8 / 13 | Finalize* self tests are Python gates: new references needed | regenerate |
| S5 | Prepare in Generate | `HtsRoadMesher.cpp` 1,106 (prepare `:182-725`), `HtsNetworkOps.cpp` 3,495, `HtsNetworkSimplify.cpp` 1,206, `HtsSwitchbacks.cpp` 211, `HtsGrades.cpp` 633, `HtsHairpins.cpp` 362 | **ARCHITECTURAL CHANGE** | Remove WidenRoads plus its hidden Settings copy (W1-W3). Switchbacks, OpenBends and WidenApexes are OBSOLETE AT 1:1: they move or enlarge real roads. Literal x19 at `HtsNetworkOps.cpp:1019, 1186, 1576, 1587, 1762` and `HtsNetworkSimplify.cpp:809, 821`. Grade caps 0.14 / 0.155 are game grades. About 40 reach / snap / detour thresholds in game m | corridor 4 / 7 / 12 / whole map 8 / 13 / 20 | **To update:** N09, N18 (they enforce the floor: replace with C07 / C07b); N46 (game grade); N47 (swept path from the catalogue truck); bench scenarios that assume the floor (to be counted when the floor goes; estimate 10-30). Valid: topology, junction and NaN tests | regenerate |
| S6 | Carve + terrain | `HtsCarver.cpp` 1,994, `HtsTerrainGen.cpp` 310, `HtsHeightmap.cpp` 47, `HtsHeightField.cpp` 30 | **SUBSTANTIAL** (corridor) / **ARCHITECTURAL** (whole map) | U16 heights: ZScale 160 holds +-409.6 m about ActorZ 400 game m, so only 819 m of relief at 1:1 (`HtsGeoRef.h:21-23`). One landscape is 8,129 x 2 m = 16.3 km; corridor A is 25 x 17 km (C10). `AddDetail` noise is map-tuned and must be off at 1:1. Shoulder and drain go on every road | corridor 4 / 6 / 10 / whole map 10 / 15 / 25 | G01-G07 valid in kind, limits to recheck | regenerate the landscape; SRTM is reused |
| S7 | Mesh (strips, pads, cells, structures, furniture) | `HtsStrip.cpp` 466, `HtsPadBuilder.cpp` 1,640, `HtsMeshCells.cpp` 153, `HtsStructures.cpp` 372, `HtsFurniture.cpp` 1,449 | **SMALL CHANGE** | Strips already read the network width. To change: shoulder from the record, not the class; fold guard reports instead of narrowing (`HtsStrip.cpp:247-283`); apex extra removed. Furniture spacing 5000/H | 2 / 4 / 7 | M01-M07, P01-P04 valid; pad and strip scenarios re-baselined | regenerate cells |
| S8 | Collision / import | `HtsCellImport.cpp` 276 | **KEEP** + small NaN gate | Complex-as-simple; uses the same triangles as the mesh | 0.5 / 1 / 2 | add a bounds test (F-09) | regenerate |
| S9 | Lane graph | `HtsRoadGraph*.cpp` 4,042 | **SUBSTANTIAL** | Width is measured from the strip after the fold guard (`:400`), not read from the record. Passing places are derived from shoulder and apex room (`:1243-1360`), not from evidence. Traffic's per-edge fields go in here | 3 / 5 / 8 | T01-T25 mostly valid; T09 / T17 (passing places) to replace | regenerate the graph; ids change |
| S10 | Acceptance | `HtsAcceptance.cpp` 1,480 | **SMALL** (N40 done) + SUBSTANTIAL retune | N09 / N18 obsolete; N46 / N47 retune; corridor tests C01-C14 exist | 2 / 3 / 5 | 91 tests: about 6 change | none |
| S11 | Level / import tools | `HtsLevelTools.cpp` 1,344, `HtsGenerate.cpp` 731, `scratch/rebake_level.sh` | **ARCHITECTURAL** (whole map) / SUBSTANTIAL (corridor) | Hard-coded 8128 half-extent (`HtsLevelTools.cpp:400, 945`). One landscape per level. World Partition grid. Large world coordinates are fine | corridor 3 / 5 / 8 / whole map 6 / 10 / 15 | none | new level |
| S12 | Signs, gantries, buildings, env, infra | `HtsSigns*`, `HtsBuild*`, `HtsEnv*` (19,810 lines in total with the self tests) | **SUBSTANTIAL** (whole map) / not needed for the first corridor | H 19 / V 10 copies (`HtsSignsInput.h:18-22`), `LS_N 8129` (`HtsSignsNet.h:34-35`), the x10 bug (`HtsBuildingPlacer.cpp:962`), radii 100-2000 m game | corridor 1 / 3 / 5 / whole map 8 / 12 / 18 | sign and env self tests carry 19 | regenerate |
| S13 | Game-module consumers (other owners) | `HtsJobsTrip.h:17`, `HtsJobsData.h:64`, `HtsTruckPawn.h:73`, `HtsSkyWeatherActor.h:148,171`, `HtsDriveHud.cpp:520`, `HtsVehTypes.h:76` (BrakeHeatScale), `SHtsWorldMapView.cpp`, `HtsWorldGeo.h:57-68` | **SMALL each** | The scale is read from `world_map.json`, or hard-coded 19 / 10 | 2 / 4 / 6 (owners: jobs, vehicle, sky, UI) | their own suites | per level |

### 10.2 Totals (estimates)

| Scope | Low | Likely | High |
|---|---|---|---|
| **Corridor level variant**: S5 subset, S6, S7, S8, S9, S10, S11 (plus S12 for signs) | **15 d** | **25 d** | **42 d** |
| **Whole Kumaon map at 1:1** (S1-S13) | **45 d** | **74 d** | **116 d** |

Done already, outside these totals:
- the corridor data stage;
- the projection;
- the width records;
- tag coverage;
- the swept-path classification;
- N40 against OSM (§9).

### 10.3 The head's scan, confirmed or corrected

| Claim | Verdict |
|---|---|
| U16 heights, ZScale 160, about +-409 m | **Confirmed**: -9.6 ... 809.6 game m about ActorZ 400. At 1:1 vertical that is 819 m of relief; Almora alone spans 1,088-1,859 m |
| int32 `TArray` caps one heightfield near 46k vertices per side (about 93 km at 2 m) | **Confirmed arithmetic**: 46,340^2 < 2^31 |
| 12 hard-coded 8129 / 8128 sites | **Corrected: 14 code sites** outside the tests, listed below. The self tests carry more |
| Literal `*19.0` in `HtsNetworkOps.cpp:1019, 1186, 1576, 1587, 1762` and `HtsNetworkSimplify.cpp:809, 821` | **Confirmed**: 7 sites. Also `HtsDriveHud.cpp:520` (x19) and `HtsBuildingPlacer.cpp:962` (x10) |

The 14 code sites:
- `HtsFinalizePart4.h:60`
- `HtsInfraStation.cpp:277`
- `HtsRouteRoads.cpp:320`
- `HtsSignsInput.h:27`
- `HtsSignsNet.cpp:408`, `HtsSignsNet.h:34-35`
- `HtsDataStructures.h:26`
- `HtsGeoRef.h:20`
- `HtsRawNetwork.h:27`
- `HtsRoadBuild.h:64`
- `HtsLevelTools.cpp:400, 945`
- `World/Core/HtsWorldGeo.h:58`

### 10.4 What 1:1 work could damage, and how it is protected

| At risk | How | Protection |
|---|---|---|
| Traffic graph ids (`road_graph.json`) | Any re-bake renumbers roads and junctions | The corridor writes its own files under its own region and level. The Kumaon graph, level and rb13 are frozen and untouched |
| Place and job coordinates, spawn points (game metres of the 19:1 map) | A 1:1 grid moves every position | Corridor places, jobs and spawns are generated from lat/lon on the corridor grid. Kumaon data is not edited |
| Minimap atlases, world-map legend (1:19 text) | They assume the 19:1 scale | Separate per level; the corridor gets its own atlas. The UI scale is read from data (S13) |
| Saves (positions) | A position in one frame is wrong in the other | A new level name. Whether the save system keys positions per level is **not verified**: to check with the save owner before the corridor level is playable |
| The 19:1 generator | Shared code paths | Every new behaviour sits behind a new task (`CorridorExtract` / `CorridorBuild`) or an opt-in switch (`-OsmBaseline`). Bench before and after: 256 scenarios, 49,834 checks, 0 failed |
| Old vs new comparison | none | Both stay runnable side by side: `net_uk_v4.json` + rb13 against `corridor.json` from the same `.osm.pbf` and SRTM. N40 can be run with or without the OSM baseline |

### 9.30 look18 (31 Oct 2026, template #8 = G14): the level arch, culvert ways as road, the deck-line joints, the dry hue read

- Template #8 (the private corridor build with G14, G14b-d): corridor almora_ranikhet decks: 1 level by design (register arches: 357309432), 52 capped at 5 % (GL1), 1320 join pins (largest 27.18 m). The Kosi: corridor almora_ranikhet deck 357309432 level at 1145.91 m (chord ends 1146.89 / 1144.93; rule: mean, ruling 5 % (IRC:52-2019 Table 6.12); design value until a photo or survey, BRIDGE_KIT.md R1 / R2); way 357309439 at node 3626175264: pin -3.11 m (own 1149.02, grade +1.2 % away), blend 81 m at 5 %; way 684387667 at node 3169052374: pin +2.06 m (own 1143.85, grade +2.8 % away), blend 26 m at 5 %. Roads report: culvert_ways 2, deck_overruns 2 (sharp 0), 143 deck / road joints of which 11 too sharp for the deck-line rule got a junction surface cut on the deck line; the overruns left: "way 684336209 over deck 684336218 by 1.71 m (bend 66 deg)","way 27283301 over deck 357309435 by 1.66 m (bend 62 deg)".
- C20 on main (CheckCorridorLevel): 216 probes, 194 kit + 19 road within 30 cm, 3 off, 0 other, worst 97.7 cm; game_mode "HtsCareerGameMode". Deck seams (10 cm each side of every abutment line): 143 measured, 12 over 2 cm, worst 104.9 cm, 11 at padded joints.
- The hue, read DRY (ClearNoon BaseColor): pass 0: Y 0.063 (r 0.062 g 0.068 b 0.022); pass 1: Y 0.076 (r 0.076 g 0.081 b 0.026); pass 2: Y 0.085 (r 0.087 g 0.090 b 0.031); pass 3: Y 0.090 (r 0.093 g 0.094 b 0.035) against the lab-weighted 14 October target 0.094 (.41 / .41 / .17).
- env-gap's chain inside the hold: roadside check: 10225 actors loaded, 4850 hold roadside pieces, folders: Roadside_Corridor
- Sheets: `claude_temp/r1to1/out/compare\t18_basecolor_noon.png`, `claude_temp/r1to1/out/compare\t18_before_after_noon.png`, `claude_temp/r1to1/out/compare\t18_kosi_bridge.png`, `claude_temp/r1to1/out/compare\t18_m1_before_after.png`, `claude_temp/r1to1/out/compare\t18_m1_clear_kakrighat.png`, `claude_temp/r1to1/out/compare\t18_m1_ovc_monsoon.png`, `claude_temp/r1to1/out/compare\t18_noon_bageshwar.png`, `claude_temp/r1to1/out/compare\t18_noon_kakrighat.png`, `claude_temp/r1to1/out/compare\t18_ovc_monsoon.png`, `claude_temp/r1to1/out/compare\t18_parent_vs_target_noon.png`
- Reading of 9.30 (13:2x). The arch, the culvert ways and the deck-line joints hold on the square (C20: 213 of 216 probes within 30 cm; the three misses are one short span, way 636624370, where a road surface runs 98 cm above the deck along its whole length: a second strip on that alignment, to find). The dry hue read converged from the parent's tints (Y 0.063) to Y 0.090 in three passes against the lab-weighted 14 October target 0.094 with the chromaticity on it (.42 / .42 / .16 against .41 / .41 / .17); the lit frame beside the Kakrighat photo still reads paler and yellower than the photo's hillsides, which are forested: the albedo is at the target, what remains is the exposure (the sky session) and the missing tree cover (the land-cover plan). The seam probe (the head's flush rule: a step over 2 cm at an abutment line is a bump) fails on 12 of 143 joints and names three causes: (1) at six of the eleven padded joints both probes hit the landscape: the deck strip is cut back under the pad and the pad is cut on the deck line, so the first metres of the deck have no surface where the kit does not start exactly at the node (a hole; the fix: no cut-back of the deck arm at a deck-pad junction); (2) at three unpadded joints both probes hit the landscape as well (1395046493, 685330010, 1341661475: the ground stands above the deck's first metres: the carve's bridge opening against the road's seat at the abutment); (3) at 1117803723 / 1117803726 (steel trusses over the Kosi) a kit piece on the road side of the line stands 105 / 49 cm above the road surface, and at 238411780 (a truss, bend 0) the road cell itself steps 56 cm within 20 cm of the line. look19 (level19: 12 pads, no overrun) measures the same lines next; the three fixes follow its numbers.

### 9.31 look20 (31 Oct 2026, template #11 = G14i): the seam probe measured at the level frame, the generic 19:1 bridge structures off

- 9.30's seam reading is withdrawn: the probe of look18 traced at the joints' network game coordinates without the level's frame offset (0, -4 m on this square), so every probe landed 4 m beside its node on the landscape; its "12 steps over 2 cm" and "flush" pads measured the hillside, not the abutment lines. The one C20 miss of look18 (way 636624370, "a road surface 98 cm above the deck") was the 19:1 mesher's own bridge structure: 95 cm rails along every deck edge, which meet at the centreline of a narrow deck. G14i: the corridor mesh has no generic structures (the kit builds the bridges) and the probe adds FrameOf(P)'s offset.
- Template #11 (G14i): 143 deck / road joints, 12 padded, deck_overruns 0. C20 on main: 216 probes, 194 kit + 22 road within 30 cm, 0 off, 0 other, worst 20.7 cm; game_mode "HtsCareerGameMode". Deck seams at the abutment lines (10 cm each side): 143 measured, 16 over 2 cm, worst 110.7 cm, 12 at padded joints. Verdict: Error: corridor level check: deck seams (C20): 16 of 143 deck / road joints step more than 2 cm at the abutment line (worst 110.7 cm): a bump a truck feels, not a seam.
- Seams named: deck 685432679 / road 685432677 (bend 42 deg): 110.7 cm step at the abutment line (RoadCell_113_77 159321 cm | Bridge_685432679 159431 cm); deck 685432678 / road 685432677 (bend 50 deg): 10.4 cm step at the abutment line (RoadCell_113_78 156279 cm | Bridge_685432678 156289 cm); deck 685432678 / road 685432660 (bend 43 deg): 9.5 cm step at the abutment line (RoadCell_113_78 156217 cm | Bridge_685432678 156226 cm); deck 1153365961 / road 218143490 (bend 75 deg, pad): 0.6 cm, flush; deck 704741674 / road 633868531 (bend 38 deg): 10.5 cm step at the abutment line (RoadCell_85_2 139655 cm | Bridge_704741674 139665 cm); deck 684336173 / road 684336172 (bend 48 deg, pad): 2.9 cm step at the abutment line (LandscapeStreamingProxy_6_12_0 98930 cm | LandscapeStreamingProxy_6_12_0 98932 cm); deck 357309433 / road 357309437 (bend 18 deg, pad): 14.1 cm step at the abutment line (LandscapeStreamingProxy_14_10_0 122251 cm | RoadCell_113_83 122265 cm); deck 1341661474 / road 1153091410 (bend 85 deg, pad): 9.3 cm step at the abutment line (LandscapeStreamingProxy_9_6_0 128241 cm | RoadCell_74_49 128250 cm); deck 684410131 / road 684410132 (bend 76 deg, pad): 0.0 cm, flush; deck 357309430 / road 357309438 (bend 54 deg): 93.2 cm step at the abutment line (Bridge_357309430 127507 cm | RoadCell_81_83 127414 cm); deck 357309432 / road 357309439 (bend 39 deg, pad): 37.1 cm step at the abutment line (LandscapeStreamingProxy_11_8_0 114554 cm | RoadCell_92_67 114591 cm); deck 685432679 / road 37830537 (bend 42 deg): 10.0 cm step at the abutment line (Bridge_685432679 159368 cm | RoadCell_113_77 159358 cm); deck 1341660517 / road 963442473 (bend 77 deg, pad): 31.6 cm step at the abutment line (LandscapeStreamingProxy_3_2_0 123592 cm | RoadCell_30_18 123624 cm); deck 1341660621 / road 1153365967 (bend 74 deg, pad): 54.8 cm step at the abutment line (LandscapeStreamingProxy_3_3_0 111392 cm | RoadCell_25_27 111447 cm); deck 1153375225 / road 1153375226 (bend 81 deg, pad): 14.9 cm step at the abutment line (LandscapeStreamingProxy_10_6_0 124313 cm | RoadCell_81_54 124328 cm); deck 1153620032 / road 1153620033 (bend 79 deg, pad): 47.1 cm step at the abutment line (LandscapeStreamingProxy_0_4_0 121920 cm | RoadCell_7_34 121967 cm)
- The hue, read dry: pass 0: Y 0.090 (r 0.093 g 0.094 b 0.035); pass 1: Y 0.092 (r 0.096 g 0.096 b 0.038) (target 0.094, .41 / .41 / .17).
- env-gap's chain inside the hold: ?
- Sheets: `claude_temp/r1to1/out/compare/t20_basecolor_noon.png`, `claude_temp/r1to1/out/compare/t20_kosi_bridge.png`, `claude_temp/r1to1/out/compare/t20_m1_clear_kakrighat.png`, `claude_temp/r1to1/out/compare/t20_m1_ovc_monsoon.png`, `claude_temp/r1to1/out/compare/t20_noon_kakrighat.png`, `claude_temp/r1to1/out/compare/t20_ovc_monsoon.png`, `claude_temp/r1to1/out/compare/t20_parent_vs_target_noon.png`

### 9.32 look21 and look22 (31 Oct 2026, templates #13 and #15 = R2e / G14l-2): the seams named, the hairpin's spur, Majkhali's canopy bumps

- look21 (binary #55, template #13, 15:33-16:11): deck seams 12 of 143 over 2 cm, worst 71 cm (look20: 16, 110.7 cm); the Kosi joint flush. Ten of the twelve at deck PAD joints: the probe 10 cm into the deck hit the landscape 18-71 cm above the road, because the mesher cut the deck arm back 3 m like any junction arm while the pad is clipped on the deck line (no strip, no pad, no seat in the first metres). G14l keeps the deck arm's length; G14l-2 clips the pad exactly on the line (the 1 cm keep of G14d counted as 5 overruns of 0.01 m at template #14). The two other seams (+9.5-10.5 cm) are the kit's.
- look22 (binary #57, template #15, 16:35-17:15): deck seams 6 of 143, worst 25.7 cm; all 10 padded joints flush (0.3-0.6 cm). The six, named by the probe: four `SM_HTS_Br_WingCap_0p5` instances 9.5-10.5 cm over the road cell at straight joints (685432678 x2, 704741674, 685432679: bridge-builder's); 684336173 / 684336172 8.4 cm (pad against deck strip, both RoadCell_55_101: the road arm is a 12 m two-node tertiary stub rising 7.8 m = 65 %, JoinHeights pins its junction heights from the neighbours' noisy DEM; a network-level smoothing across junctions is the fix, R2i); 684410131 / 684410132 25.7 cm (the probe hit LandscapeStreamingProxy_15_10_0 26 cm above the deck strip while both templates' R16 hold the ground 0.54 m BELOW the deck surface there, and look21 read the same spot flush: a stale landscape collision is suspected; from `7ba4e4ad7` the probe prints the landscape against the frozen R16). C20: 216 deck probes 194 kit + 22 road within 30 cm, 0 off; road traces 12086, 0 missed, 7 overlaps (worst 23.9 cm); ground use 0 texels differ; the rendered heightmap 25 samples worst 0.0 cm.
- The hairpin's 'flat after the turn' (way 311303148, the NH 109 hairpin above Kosi; `tmp/hairpin_profile.py`): the built profile read +2.4 % for 50 m before the apex on a 6-7 % descent. The SRTM along the road rises 10 m above the chord of the approaches at the apex (the spur the bend sits on); the cap-limited envelope (the midpoint of the largest profile under the heights and the smallest over them) kept 3.4 m of it. K33c runs the heights straight across the bend's window before the caps; test K33c (an 8 m hump at the apex of a 15 m trunk hairpin): 4.73 m kept before, 1.41 m after = the 2.5 % bend's own S against the 6 % approaches.
- Majkhali's 'box pits' (the desk: dark vertical sides): NOT the rock-cut rule. The SRTM cross slope at the spot is 0.23 (the rule fires at 0.60; Kakrighat reads 0.45 and its cut looks right). The NH 384646707 at Majkhali crosses SRTM bumps of 8 m within 40 m along a forested ridge (DEM grades +-17-28 % between posts): the smoothed road profile sits 3.1-4.6 m under the local crest (s -1..+10 m) and 2.3-2.9 m over the dips (s -51..-39 m); the carved faces are 57-62 deg, 7 m high, daylighting at 12 m (`tmp/crest_profile_at.py`, `tmp/cross_section_at.py` on level22). These are canopy bumps (chir pine on the ridge; SRTM C-band sits roughly half-way into the canopy: Carabajal & Harding 2006), so no carve rule makes them a 2 m bank: the fix is a canopy-corrected DEM for the region (the ETH global canopy height map, 10 m, CC BY 4.0, Lang et al. 2022; FABDEM is CC BY-NC and unusable) = the head's task 27 / R2h.
- The road look: the brown road beside the NH was `MI_HTS_Road_MDR`'s asphalt layer (the rusty 'road_damaged' scan in Tools/roads/ue_road_material.py SETS), not the pack's MI_AsphaltMat_Inst3; MDR / ODR / VIL and their junction pads take T_asphalt_02 now (`3067b7d93`, `9024b21e4`).
- Sheets: `claude_temp/r1to1/out/compare/t21_tour_*.png` (14), `t22_tour_*.png` (15 of 16: hairpin_oblique produced no frame; the two river-bed arch spots stood on the approach road and were moved to the arch way's centre for t23).
