# Regions: Himachal, Nepal-west, Ladakh (state 2026-10-23 evening, built headless, nothing in the editor)

## In plain words
- The level today is one square of 309 km (Uttarakhand). The three other squares of `Data/Regions/regions.json` are built with the same pipeline, offline: height map from SRTM (the approved downloads only: 48 tiles, 717 MB), OpenStreetMap roads / water / places, the generated road cells with the acceptance tests, and a check whether the roads are ONE network from the lowlands up to the high roads. The editor was never touched, Kumaon is as it was.
- **Centres decided** (main session, 2026-10-23, option b): **Ladakh 34.2 N 76.95 E** (Zoji La, Dras, Kargil, Leh, Khardung La, Nubra, west Pangong inside; Hanle, Demchok, Umling La, east Pangong outside) and **Nepal-west 28.6 N 82.5 E** (Kali Gandaki, Jomsom, Muktinath, Lo Manthang, Pokhara, Karnali highway inside; its west edge 80.92 E meets the Uttarakhand square at 80.89 E). The ids stay `ladakh` and `nepal_west`; the old centres are in each region's note in `regions.json`; the data of the old centres are in the folders `*_old_centre`.
- **Himachal is complete up to the editor step.** Chandigarh - Shimla - Kinnaur - Spiti, Kullu - Manali - Atal Tunnel - Keylong - Baralacha La - Sarchu, Dharamshala, Chamba, Dalhousie, Gangotri are one connected road network: 28 of 29 key places are in it (not: Komic, the highest village of Spiti) and 98 % of the numbered-road km.
- **Ladakh is connected end to end**: Sonamarg, Zoji La, Dras, Kargil, Mulbekh, Lamayuru, Leh, Khardung La, Nubra, Pangong, Chang La, Tanglang La, Upshi, Sarchu, Padum, all 21 key places in one network. OpenStreetMap is thin there (38,000 ways in the box, Himachal 360,000): few lanes and villages.
- **Nepal-west**: 24 of 32 key places are connected, among them Pokhara, Baglung, the whole Kali Gandaki road to Jomsom, Kagbeni, Muktinath and Lo Manthang, Butwal, Nepalgunj, Surkhet and the Karnali highway (Manma, Chandannath / Jumla). Not connected: the far-west hills (Mangalsen, Martadi, Dipayal: a 389 km piece cut from the rest at one NH03 gap of 10.6 real km) and Chainpur, Dunai, Gamgadhi, Simikot, Krarang pass in the north.
- Every run finishes with **0 critical** acceptance failures; 38-44 of the 82 tests fail per region, the same order and mostly the same tests as Uttarakhand (38). The details are in `Docs/regions/acceptance_tests.md`.
- **Not made** (they need the editor session, by order): the landscape import, the road cells in a level, water, forests, rocks, villages, buildings, signs and gantries. The generated data of every region waits in `Data/Generated/<id>/` and `scratch/uk_out/<run>/`.
- The roads session's own stage `RestoreMainRoads` (numbered-road skeleton, `Tools/roads/numbered_roads.py`) is in the main tree and works for any region once `kumaon_roads_numbered.json` and `must_reach.json` exist; both are made for the three regions. My join pass (seven patch scripts, off by default, switch `-JoinPieces`, not installed) closes what is left.

| | Himachal | Nepal-west | Ladakh | Uttarakhand (in the editor now, for comparison) |
|---|---|---|---|---|
| Centre | 31.85 N 77.35 E | 28.60 N 82.50 E | 34.20 N 76.95 E | 29.95 N 79.30 E |
| Highest ground | 6,739 m | 8,096 m (36 vertices above are flat) | 7,673 m | 7,793 m |
| Road km (real): all / numbered (NH, SH, MDR) | 27,957 / 7,294 | 25,012 / 4,579 | 5,820 / 2,182 | 32,072 / 8,031 |
| Generator run | 2,198 cells, 22.9 M triangles, 167 s | 2,235 cells, 20.4 M triangles, 162 s | 1,042 cells, 4.9 M triangles, 27 s | 2,704 cells, 26.1 M triangles, 288 s |
| Acceptance tests | 41 of 82 fail, 0 critical | 44 of 82 fail, 0 critical | 39 of 82 fail, 0 critical | 38 of 82 fail, 0 critical |
| Join pass links | 475 | 573 | 69 | 528 |
| Biggest network, share of road km / of numbered-road km | 92.8 % / 98.1 % | 93.4 % / 95.1 % | 70.5 % / 76.9 % | 95.2 % / 99.9 % |
| Separate pieces (components) | 96 | 77 | 46 | 89 |
| Key places in the biggest network | 28 of 29 | 24 of 32 | 21 of 21 | (no list) |

Heights are real metres, road km are real km (game km x 19). "Key places" are the lists in `Data/Regions/<id>/waypoints.json` = `must_reach.json` (first anchor = the lowland start). All columns are runs of the main plugin tree of 2026-10-23 evening (restore stage on) with the join patches and `-JoinPieces -CoincidentJoin`.

## Decisions
**Decided:** the two centres above. **Later maps** (famous roads the squares leave outside): Ladakh east (Hanle, Demchok, Umling La, east Pangong) around 33.3 N 79.9 E; Nepal east (Kathmandu, Everest, Langtang) `nepal_east` around 27.9 N 85.5 E; the west Terai of Nepal (Dhangadhi, Mahendranagar, 80.2-80.9 E) is a sliver west of the Nepal-west square.
**Open, for you or the roads session:**
1. **The join pass**: install it in the main plugin tree (`Tools/region/plugin_patches/`, seven scripts; they apply to today's main tree without a conflict, the bench runs 232 scenarios with 0 failed) behind the switch `-JoinPieces` (off by default, as the main session asked) and decide `-CoincidentJoin` as default. With the restore stage alone Himachal has 94 % of its numbered roads in one network and 24 of 29 key places, Ladakh 67 % and 3 of 21; with the join 98 % / 28 of 29 and 77 % / 21 of 21. Uttarakhand: 201 -> 89 pieces, 89.9 % -> 95.2 % of the road km. I did not touch the main tree.
2. **The squares overlap**: Himachal and Uttarakhand share about 100 x 120 km (Yamunotri, Gangotri, Harsil are in both), Himachal and Ladakh about 50 km (32.8-33.25 N). Nepal-west and Uttarakhand now only touch (80.89 / 80.92 E). Two maps with the same road at two places: fine for a world with regions that load separately, a problem if the player drives from one into the other. Part of the world-map decision.
3. **The Python chain drops roads** (see "Known limits"): the producer's rule of today, keep all roads, is not applied to the regions (nor to Uttarakhand).
4. **World-map data**: `Data/World/world_map.json` and its test `WorldData_RegionsAreTheSquaresOfRegionsJson` know the old centres of Ladakh and Nepal-west; the world-map session has to follow `regions.json` (the fifth entry `ladakh_zoji` I added earlier is gone).

## What needs the editor (not done, by order)
Landscape import of `Data/Generated/<id>/kumaon_base.r16` (or the carved `carved.r16` of the run), the road cells of the run (`Hts.WorldGen.ImportCells`), water bodies (`kumaon_rivers.json`, `kumaon_lakes.json`), the landscape material masks (`kumaon_biome.png`, `kumaon_ground.png`, `kumaon_landcover.npy`: made for all three with the Uttarakhand thresholds, never looked at), a new map `Maps/<Region>` per region, then forest, rocks, villages, buildings, signs, gantries and the guard stage. Nothing of that was started.

## What connects the roads
Two stages make the numbered roads ONE network. The **restore stage** is the roads session's own (`RestoreMainRoads`, register row I112): it takes the numbered ways of the OpenStreetMap data back from the road itself, wherever the Python chain thinned them out. It is in the main tree and works for any region once two files exist, `Data/Generated/<id>/kumaon_roads_numbered.json` (`Tools/roads/numbered_roads.py`, 1-12 s) and `Data/Regions/<id>/must_reach.json` (here: a copy of `waypoints.json`); both are made for the three regions. The **join pass** is mine (seven patch scripts, off by default, switch `-JoinPieces`, not installed): it joins what is still left, a free end or the end of a numbered road that meets only lanes, to the nearest road of another piece. Runs of the main plugin tree of the evening of 2026-10-23 (`-NoRestore` = "plugin as it is", nothing = restore only, `-JoinPieces -CoincidentJoin` = restore + join); N40 = road of the data missing in the result (m), N30 = key places without a road within 150 m, N06 = main-road ends in the open:

| run | pieces | biggest network, share of road km | share of numbered-road km | key places | N29 | N30 | N06 | N40 | N11 | G03 | M04 | T15 | tests failing of all (critical) |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Himachal, plugin as it is | 251 | 73.8 % | 62.1 % | 6 of 29 | 54 | 23 | 10 | 1,134 | 8 | 65 | 1,955 | 3,064 | 42 of 80 (1: N17) |
| Himachal, restore only | 191 | 87.3 % | 93.8 % | 24 of 29 | 10 | 5 | 4 | 1,116 | 8 | 93 | 2,301 | 3,580 | 43 of 81 (1: N17) |
| Himachal, restore + join | 96 | 92.8 % | 98.1 % | 28 of 29 | 4 | 2 | 3 | 1,122 | 10 | 95 | 1,697 | 3,888 | 41 of 82 (0) |
| Nepal-west, plugin as it is | 232 | 72.4 % | 59.1 % | 10 of 32 | 60 | 22 | 16 | 1,776 | 12 | 22 | 2,286 | 4,421 | 42 of 80 (0) |
| Nepal-west, restore only | 143 | 89.4 % | 94.5 % | 24 of 32 | 6 | 9 | 7 | 1,680 | 14 | 45 | 2,262 | 4,571 | 42 of 81 (0) |
| Nepal-west, restore + join | 77 | 93.4 % | 95.1 % | 24 of 32 | 1 | 9 | 5 | 1,584 | 12 | 35 | 1,728 | 5,196 | 44 of 82 (0) |
| Ladakh, plugin as it is | 88 | 25.7 % | 16.7 % | 1 of 21 | 20 | 15 | 2 | 234 | 2 | 18 | 77 | 117 | 38 of 80 (0) |
| Ladakh, restore only | 69 | 63.5 % | 66.6 % | 3 of 21 | 5 | 0 | 2 | 234 | 3 | 19 | 99 | 130 | 39 of 81 (0) |
| Ladakh, restore + join | 46 | 70.5 % | 76.9 % | 21 of 21 | 5 | 0 | 2 | 216 | 2 | 23 | 116 | 139 | 39 of 82 (0) |
| Uttarakhand, restore only | 201 | 89.9 % | 99.9 % | - | 0 | 0 | 3 | 1,428 | 1 | 106 | 2,644 | 4,790 | 39 of 81 (0) |
| Uttarakhand, restore + join | 89 | 95.2 % | 99.9 % | - | 0 | 0 | 3 | 1,236 | 0 | 113 | 2,126 | 5,482 | 38 of 82 (0) |

- **Restore is the big step, join finishes it.** Numbered-road km in the biggest network: Himachal 62 % -> 94 % -> 98 %, Nepal-west 59 % -> 95 % -> 95 %, Ladakh 17 % -> 67 % -> 77 %; Uttarakhand is at 99.9 % with restore alone. The join adds what restore leaves: Himachal 24 -> 28 key places (Kibber, Baralacha La, Sarchu and Yamunotri were cut off; the Manali - Sarchu road at the Atal Tunnel north end is the steep-gap rule of the join), Ladakh 3 -> 21 of 21 (the NH1 between Dras and Kargil), Nepal-west pieces 143 -> 77 and 89 % -> 93 % of the road km (the key places stay at 24 of 32), Uttarakhand pieces 201 -> 89 and 89.9 % -> 95.2 % of the road km.
- **What each costs.** Restore alone raises G03 (road buried or floating by more than 3 m: Himachal 65 -> 93, Nepal-west 22 -> 45) and leaves the height-step test N11 where it was (2-14 steps). The join on top lowers the overlap test M04 in the big regions (Himachal 2,301 -> 1,697, Nepal-west 2,262 -> 1,728, Uttarakhand 2,644 -> 2,126; Ladakh 99 -> 116) and raises T15 (connectors on top of each other) by 7-14 %; N11 and G03 stay about where they are. Nothing is critical; N17 (a road point outside the landscape) fails in Himachal without the join.
- **Earlier versions of the join cost more and are fixed and covered by tests**: a link made two or three times (Himachal M04 5,267 instead of 1,427 and T15 18,291 instead of 3,563 on the 15:00 tree; scenario `join_terminal_link_once`), a link through a ridge (G04 at 122 m instead of 61 m; `patch_join_hill.py`) and a steep join of a short stub that left a 5 m step (the road of the end must now be 5 m long per metre of step). Bench: main tree of the evening plus the patches, 232 scenarios, 42,906 checks, 0 failed.
- The world-map session noted that the Almora start pin of the world map loses its road on every Uttarakhand run with the join pass of the 15:00 tree (nearest road 33 m); re-pick it before the pass is adopted. I did not check that on the new runs.

### Himachal

run `scratch/uk_out/him_t1`, folders `Data/Generated/himachal/`, `Data/Raw/osm/himachal/`, `Data/Regions/himachal/`; full connectivity report: [`regions/connectivity_himachal.md`](regions/connectivity_himachal.md)

- square: centre 31.85 N 77.35 E, 30.45-33.25 N, 75.72-78.98 E (309 km real, 16.256 km in the game)
- ground: SRTM 1 arcsec, N30-N33 E075-E079; game height 16-674 m = real 163-6739 m, 0 vertices clipped at the top of the landscape range
- OpenStreetMap (map files of Geofabrik, C++ extractor): 361965 ways with a node in the download box, 360754 written
- network builder (C++): 214247 ways kept (763 cut at the landscape border, 1999 carriageways against the main direction dropped), 451019 segments, 439798 roads between junctions, 439798 roads built, kept 431809 (962 cut), dropped 8537 whole
- water: 476 river splines, 581 lakes; places: 24281
- Python chain (finalize): 71577 roads (NH 142 km, SH 84 km, MDR 122 km, ODR 361 km, VIL 651 km, TRK 89 km), 16420 pads (arms: median 3, max 7) [km in game scale, x 19 = real]
- generator run: 2198 cells, 22.9 million triangles; 1507 furniture cells; 167 s
- join pass: 475 links in 2 calls (26.8 km game of new road, 235 highway ends)
- restore stage (numbered-road skeleton, first call): 6948 skeleton roads, 75 % covered; 8 stretches joined pieces (2.1 km game), 146 closed a long detour (13.6 km game)
- acceptance tests: 82 tests, 41 fail, 0 critical (N05, N06, N07, N21, N29, N30, N23, N26, N27, N08, N19, N11, N12, N14, N28, N40, N15, N16, N20, G01, G02, G03, G06, G04, G07, M01, M02, M03, M04, M05, M06, M07, M08, S01, T01h, T06, T15, T14, T16, T17, T22)
- connectivity: 96 components; the network of the lowland start holds 92.8 % of the road km and 98.1 % of the numbered-road km (NH / SH / MDR); key places connected to the start: 28 of 29; NOT connected: Komic

### Nepal-west

run `scratch/uk_out/npl_t1`, folders `Data/Generated/nepal_west/`, `Data/Raw/osm/nepal_west/`, `Data/Regions/nepal_west/`; full connectivity report: [`regions/connectivity_nepal_west.md`](regions/connectivity_nepal_west.md)

- square: centre 28.60 N 82.50 E, 27.20-30.00 N, 80.92-84.08 E (309 km real, 16.256 km in the game)
- ground: SRTM 1 arcsec, N27-N30 E080-E084; game height 0-813 m = real 3-8134 m, 36 vertices clipped at the top of the landscape range (peaks above 8,096 m are flat there)
- OpenStreetMap (map files of Geofabrik, C++ extractor): 330217 ways with a node in the download box, 326298 written
- network builder (C++): 159209 ways kept (650 cut at the landscape border, 167 carriageways against the main direction dropped), 318456 segments, 303651 roads between junctions, 303651 roads built, kept 291927 (476 cut), dropped 11920 whole
- water: 803 river splines, 860 lakes; places: 11597
- Python chain (finalize): 62188 roads (NH 54 km, SH 74 km, MDR 83 km, ODR 277 km, VIL 613 km, TRK 165 km), 18818 pads (arms: median 3, max 8) [km in game scale, x 19 = real]
- generator run: 2235 cells, 20.4 million triangles; 1021 furniture cells; 162 s
- join pass: 573 links in 2 calls (32.5 km game of new road, 329 highway ends)
- restore stage (numbered-road skeleton, first call): 3357 skeleton roads, 74 % covered; 19 stretches joined pieces (6.5 km game), 79 closed a long detour (13.0 km game)
- acceptance tests: 82 tests, 44 fail, 0 critical (N05, N06, N07, N21, N29, N30, N31, N23, N25, N22, N26, N27, N08, N19, N11, N12, N28, N40, N15, N20, G01, G03, G06, G04, G07, M01, M02, M03, M04, M05, M06, M07, M08, P03, T01h, T06, T07, T08, T10, T15, T14, T16, T17, T22)
- connectivity: 77 components; the network of the lowland start holds 93.4 % of the road km and 95.1 % of the numbered-road km (NH / SH / MDR); key places connected to the start: 24 of 32; NOT connected: Dunai, Gamgadhi, Simikot, Krarang pass, Mangalsen, Dipayal, Chainpur, Martadi

### Ladakh

run `scratch/uk_out/lad_t1`, folders `Data/Generated/ladakh/`, `Data/Raw/osm/ladakh/`, `Data/Regions/ladakh/`; full connectivity report: [`regions/connectivity_ladakh.md`](regions/connectivity_ladakh.md)

- square: centre 34.20 N 76.95 E, 32.80-35.60 N, 75.27-78.63 E (309 km real, 16.256 km in the game)
- ground: SRTM 1 arcsec, N32-N35 E075-E078; game height 63-767 m = real 632-7673 m, 0 vertices clipped at the top of the landscape range
- OpenStreetMap (map files of Geofabrik, C++ extractor): 38036 ways with a node in the download box, 38036 written
- network builder (C++): 8275 ways kept (114 cut at the landscape border, 36 carriageways against the main direction dropped), 13295 segments, 12347 roads between junctions, 12347 roads built, kept 11689 (197 cut), dropped 791 whole
- water: 218 river splines, 502 lakes; places: 5638
- Python chain (finalize): 4802 roads (NH 47 km, SH 13 km, MDR 50 km, ODR 73 km, VIL 80 km, TRK 36 km), 1375 pads (arms: median 3, max 6) [km in game scale, x 19 = real]
- generator run: 1042 cells, 4.9 million triangles; 768 furniture cells; 27 s
- join pass: 69 links in 2 calls (4.0 km game of new road, 22 highway ends)
- restore stage (numbered-road skeleton, first call): 819 skeleton roads, 82 % covered; 4 stretches joined pieces (0.5 km game), 11 closed a long detour (1.2 km game)
- acceptance tests: 82 tests, 39 fail, 0 critical (N06, N07, N21, N29, N23, N22, N26, N27, N08, N19, N10, N11, N12, N14, N28, N40, N20, G01, G02, G03, G06, G04, G07, M02, M03, M04, M05, M06, M07, M08, M12, S01, T01h, T06, T15, T14, T16, T17, T22)
- connectivity: 46 components; the network of the lowland start holds 70.5 % of the road km and 76.9 % of the numbered-road km (NH / SH / MDR); key places connected to the start: 21 of 21

### Uttarakhand (in the editor now, for comparison)

run `scratch/uk_out/ukm_t1`, folders `Data/Generated/uttarakhand/`, `Data/Raw/osm/uttarakhand/`, `Data/Regions/uttarakhand/`; full connectivity report: [`regions/connectivity_uttarakhand.md`](regions/connectivity_uttarakhand.md)

- square: centre 29.95 N 79.30 E, 28.55-31.35 N, 77.70-80.90 E (309 km real, 16.256 km in the game)
- ground: SRTM 1 arcsec, N28-N30 E078-E081; game height 11-779 m = real 111-7793 m, 0 vertices clipped at the top of the landscape range
- water: 632 river splines, 325 lakes; places: 19772
- generator run: 2704 cells, 26.1 million triangles; 1354 furniture cells; 288 s
- join pass: 528 links in 2 calls (33.2 km game of new road, 236 highway ends)
- restore stage (numbered-road skeleton, first call): 6983 skeleton roads, 69 % covered; 7 stretches joined pieces (1.2 km game), 189 closed a long detour (27.6 km game)
- acceptance tests: 82 tests, 38 fail, 0 critical (N05, N06, N07, N21, N23, N22, N26, N27, N08, N19, N12, N13, N14, N28, N40, N15, N20, G01, G02, G03, G06, G04, G07, M01, M02, M03, M04, M05, M06, M07, M08, T01h, T06, T15, T14, T16, T17, T22)
- connectivity: 89 components; the network of the lowland start holds 95.2 % of the road km and 0.0 % of the numbered-road km (NH / SH / MDR); key places connected to the start: 0 of 0


## What changed in the pipeline (and why)
All of it is committed locally (no push) except the plugin patches, which wait in `Tools/region/plugin_patches/` for the roads session.

- **Region-driven heightmap** (`Tools/kumaon/geo.py`, `build_heightmap.py`): a region without a district list works, the tile range of the source note follows the region, `HTS_GEN=<folder>` writes somewhere else. Proof for Uttarakhand: the rebuilt `kumaon_base.r16` and `kumaon_base_z.npy` are byte-identical to the files in `Data/Generated/uttarakhand` (sha256 starting `c473e9bec313` and `1a82a34d1204`, full values in `scratch/reg/uk_base_sha_before.txt`); the preview PNG differs only because its district borders now come from the corrected `admin.json`, the JSON differs only in the corrected tile range text (`N28-N31 E077-E081`). A heightmap takes 16-70 s.
- **C++ data step for the roads** (existing, `HtsWorldGen` tasks `ExtractOsm`, `BuildRoadNetwork`): Himachal 360,754 ways in 2.2 s and a network of 431,809 roads in 4 s; the water, places, land cover, buildings and points of interest still come from the Python extractor `pbf_extract.py --no-roads` (8 minutes for Himachal, 80 for Nepal-west when the machine is busy). New: `Tools/region/region_build.sh <region>` runs every stage of a region and stops at the first failure.
- **Stub rule of the finalize step** (`finalize_roads.py`, `HTS_STUB_CHAIN`, default on, `0` = old behaviour): a highway that the data cuts into 3 m pieces at every driveway node was judged piece by piece, and the cascade ate such chains from their loose end (the NH3 between Manali and the Atal Tunnel: 55 pieces; the NH5 above Shimla). The whole dangling chain is judged now. Himachal: main-road pieces lost to the cascade 3,254 -> 1,037 (401 -> 115 real km), `stub under 30 m` 1,273 -> 822, NH 134 -> 142 km, SH 80 -> 84 km, MDR 116 -> 122 km (game km).
- **Pads outside the landscape** (`netutil.conflicts`, `validate_network.py`): a pad whose centre lies beyond the border gave a negative slice end and stopped finalize and validate on Nepal-west; skipped now.
- **Join pass** (plugin, `LinkFreeEnds` in join mode, called early and late in `PrepareNetwork`; seven patch scripts in `Tools/region/plugin_patches/`, **not installed in the main plugin tree**): a free end, and the end of a numbered road that meets only lanes, joins the nearest road of ANOTHER piece of the network (its own ref first, up to 400 / 700 m at 32 %), three candidate roads per end, clearance to other roads halved, grade limits of the late links, every refusal written to the log (`join left: road N end S at (x, y): why`). Two ends of one highway within 60 m join end to end even over a steep step (up to 60 %; the Atal Tunnel north end of the NH3 was 12 m apart and 5.7 m higher, 47 %); a link that would run more than 45 m off the lie of the land (through a ridge) is refused (a first version without this limit cut the NH3 100 m under a ridge and the carve moved 120 m of ground). Bench: on the main tree of the evening of 2026-10-23 plus the seven patch scripts (all apply, the join is off by default and switched on by `-JoinPieces`): 232 scenarios, 42,906 checks, 0 failed (the join scenarios switch it on themselves).
- **`-CoincidentJoin`** (existing switch, register row I63, off by default): a road end that lies exactly on the end of a junction joins it. Needed together with the join pass: Ladakh 31 components -> 28 with the biggest piece 66 % -> 89 % of the road km.
- **Tools** in `Tools/region/`: `connectivity.py` (components, cut numbered roads with the stage that dropped the pieces, the join pass's reason, waypoints, highest roads), `gap_probe.py` (picture of one place at every stage of the build), `tests_table.py`, `region_summary.py`, `env_masks.sh` (land cover, biome and ground masks of a region from a run).
- **Centres moved** (`Data/Regions/regions.json`, 2026-10-23, main session option b): Ladakh 34.2 N 76.95 E (the data built as `ladakh_zoji` became `ladakh`; the height map rebuilt with the new tile range N32-N35 E075-E078 is byte-identical, sha256 `0c9204d68d84`), nepal_west 28.6 N 82.5 E (rebuilt from the SRTM tiles up: four new E084 tiles, 58 MB, `fetch_srtm.py`, the anonymous AWS host); `download_bbox` recomputed from the squares (Ladakh 32.6-35.8 N 75.1-78.8 E, Nepal-west 27.0-30.2 N 80.7-84.3 E); the old centres in each region's `note` and as `*_old_centre` data folders; the proposed id `ladakh_zoji` is gone.
- **Generator runs need the centre**: `-Task=Generate` takes the geo centre from the project settings (Uttarakhand) unless `-Lat0=` `-Lon0=` are given; `-Region=` only names the graph region. The run scripts pass the centre from `regions.json`.

## Build a region again
```
python -I Tools/osm/fetch_srtm.py --region <id>                          # the tiles (approved download of 2026-10-23, anonymous AWS elevation-tiles-prod only, D: only)
bash Tools/region/region_build.sh <id> [first stage]                     # heightmap, C++ ExtractOsm + BuildRoadNetwork, Python route / finalize / water / places / structures / validate (SKIP="stage ..."); the Python extraction (extract_other, 20-80 min) can run beside the other stages
-Task=BuildRoadNetwork -Numbered -Roads=Data/Raw/osm/<id>/roads.json -Terrain=Data/Generated/<id>/kumaon_base_z.npy -Out=Data/Generated/<id> -Regions=Data/Regions/regions.json -Region=<id>     # the numbered-road skeleton for the restore stage (C++ since 2026-10-24, I126)
cp Data/Regions/<id>/waypoints.json Data/Regions/<id>/must_reach.json    # (done for the three regions)
bash scratch/run_gen_region.sh <tag> Data/Generated/<id>/kumaon_roads.json <id> "-RoadGraph -Places=Data/Regions/<id>/building_places.json -MaxExamples=100000 -Region=<id> -Lat0=<centre lat> -Lon0=<centre lon> -RunTag=<tag> -JoinPieces -CoincidentJoin"
python -I Tools/region/connectivity.py <id> <run>/net_prepared.json --raw Data/Generated/<id>/kumaon_roads_raw.json --lost Data/Generated/<id>/kumaon_roads_lost.json --log <run>/log.txt --out report.md --json report.json
python -I Tools/region/tests_table.py a=<run> b=<run>                     # acceptance tests side by side
python -I Tools/region/gap_probe.py <id> <run>/net_prepared.json x y --half 300 --out gap.png   # one place at every stage of the build
bash Tools/region/env_masks.sh <id> <run tag>                             # land cover, biome and ground masks from a run
```
The generator of this document's runs was the private build copy `D:\HimalayanTruckSim_UE\HtsDevReg` (the main plugin tree of 2026-10-23 evening mirrored by `scratch/reg/dev/reg_sync_main.sh`, plus the seven join patches); without `-JoinPieces` the join is off. Logs and reports are in `scratch/reg/` and `scratch/uk_out/<tag>/`. A run of one region takes 2-7 minutes (Ladakh well under one), the whole chain from the SRTM tiles about 45 minutes with the Python extraction beside it (Nepal-west: 20 minutes of extraction, 2 of height map and C++, 5 of route, 9 of finalize).

## Known limits
**Roads that are not connected, with the cause** (full tables with every gap in `regions/connectivity_<id>.md`):
- Himachal: one numbered road is still cut (NH305, 20 km piece, gap 0.2 real km). Left over: Komic (a 39 km piece of lanes, 1.5 real km from the network); a patch of 537 km of tracks in the far north-east (32.93 N 78.61 E, the highest road of the map at 5,505 m) that lies 2.8 real km from the next road; small pieces at the edges of the square.
- Nepal-west: the far-west hills (Mangalsen, Martadi, Dipayal) are one 389 km piece (NH03, NH63, NH58) that the main network does not reach: NH03 is cut at 29.223 N 81.217 E, a gap of 10.6 real km in the pieces although OpenStreetMap has the way continuous; the restore stage did not take it back and the join pass refuses the link ("the carve cannot hold both": 4 m from a lane at 2 m height difference). A second cut, NH58 at 29.131 N 81.576 E (40 real km, an island piece lost). Chainpur (46 real km), Dunai (43) and Gamgadhi (a 13 km piece of lanes 0.3 real km from the network) are separate pieces; Simikot and the Krarang pass have no road within reach. The case was sent to the road-connectivity session (restore stage).
- Ladakh: every key place is in the one network; what is left are remote tracks and, along the west edge (75.3-75.6 E), two touching pieces of 565 km (NH244, Anantnag - Kishtwar side) and 267 km (NH501) that the main network does not reach; NH244 is cut once (0.5 real km).
- The join log writes the reason of every refused main-road end (`join left:` lines); lane ends are not logged.

**The Python chain does not keep every road.** Of the OpenStreetMap road km in the box the chain keeps (Himachal, real km): NH 3,419 -> 2,690, SH 2,000 -> 1,593, MDR 2,978 -> 2,315, ODR 11,636 -> 6,858, VIL 46,616 -> 12,368, TRK 9,681 -> 1,698. The rest is merged into junction pads, parallel carriageways, 7,134 isolated islands (38,745 small roads, 304 km in the game scale), lanes that join a main road too close to another junction, loops, stubs and roads that need more than 15 m of cut or fill. Nepal-west and Uttarakhand look the same (the chain is the same). The restore stage gives the numbered roads back (a few hundred km), not the lanes. The producer's rule of 2026-10-23 "keep all roads, remove nothing" is therefore not applied to the regions, nor to the Uttarakhand map in the editor; the main tree's road coverage test N40 (a road of the data missing in the result) only measures what the plugin removes (0.1-1.8 km per region), not what the Python chain removed before. Changing that is a change of the finalize stage, not of the region build. The main plugin tree now has a C++ port of that stage (`HtsFinalize*.cpp`, another session); I neither used nor checked it, the networks of the regions come from the Python chain.

**Data**
- Nepal-west: 36 landscape vertices are clipped at the top of the landscape range (8,096 m real): the ground of Dhaulagiri (8,167 m) is flat there.
- Ladakh: OpenStreetMap is thin (38,036 ways in the box, Himachal 360,754): 5,590 real km of road after the chain against 27,523 in Himachal, few villages.
- Heights: SRTM 1 arcsec, 1:10 vertical, 30 m cells on a 2 m grid (the same as Uttarakhand); the map-accuracy session found no voids in the tiles. Their note: 110,574 m per degree is the equator value (0.25-0.3 % short at 30-34 N) and the east-west drift of the equirectangular projection is up to 1.7 % over a square at 34 N (Docs/MAP_ACCURACY.md 3.1, decision D5); the regions use the same projection as Uttarakhand.
- Places: `pbf_extract.py` keeps place nodes only, so famous places mapped as areas are missing from the place lists (map-accuracy note); the key places of `waypoints.json` are checked against roads, not against that list.
- Zoji La, Mustang and Pokhara are inside the squares now; Hanle / Demchok / Umling La and Kathmandu / Everest are not (later maps, see "Decisions").

**Quality**
- 38-44 of the 82 acceptance tests fail per region, mostly the same ones that fail on Uttarakhand (38); none is critical in the final runs.
- The landscape masks (biome, ground, land cover) use the Uttarakhand thresholds (tree line, forest by land cover) and were never looked at in a picture; Ladakh is high desert, Nepal-west has the Terai and monsoon forest. Expect to tune them in the editor session. They were made from the final runs (`env_masks.sh <id> <run>`: carved heights, prepared roads).
- Nothing was looked at in the editor: the cells, the carved height maps and the masks were checked only by numbers and by pictures drawn by the tools (`gap_probe.py`).
- Two older squares exist only as data: `*_old_centre` folders in `Data/Raw/osm`, `Data/Generated`, `Data/Regions` (Ladakh 34.15 N 77.6 E, Nepal-west 28.6 N 82.0 E); their last numbers are in the first version of this document (commit `0de9b9c`).
