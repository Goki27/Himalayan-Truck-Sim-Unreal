# Regions: Himachal, Nepal-west, Ladakh (state 2026-10-23, built headless, nothing in the editor)

## In plain words
- The level today is one square of 309 km (Uttarakhand). The three other squares of `Data/Regions/regions.json` are built with the same pipeline, offline: height map from SRTM (the approved downloads only: 44 tiles, 658 MB), OpenStreetMap roads / water / places, the generated road cells with the acceptance tests, and a check whether the roads are ONE network from the lowlands up to the high roads. The editor was never touched, Kumaon is as it was.
- **Himachal is complete up to the editor step.** Chandigarh - Shimla - Kinnaur - Spiti, Kullu - Manali - Atal Tunnel - Keylong - Baralacha La - Sarchu, Dharamshala, Chamba, Dalhousie, Gangotri are one connected road network: 28 of 29 key places are in it (not: Komic, the highest village of Spiti, whose lane piece ends 1.5 real km from the network) and 98 % of the numbered-road km.
- **Ladakh is connected end to end** (Kargil, Mulbekh, Lamayuru, Leh, Khardung La, Nubra, Pangong, Chang La, Tanglang La, Upshi, Hanle; or Zoji La, Dras, Sonamarg in the moved-west variant: every key place is in one network). OpenStreetMap is thin there (38,000 ways in the box, Himachal 360,000): few lanes and villages.
- **Nepal-west**: 21 of 25 key places are connected, including the Karnali highway (Manma, Chandannath / Jumla) and Chainpur; not connected: Beni, Gamgadhi, Simikot and the Krarang pass (no road within reach). Mustang / Jomsom lie outside the square.
- Every run finishes with **0 critical** acceptance failures except Nepal-west (one, N17); 34-41 of the 82 tests fail per region, the same order and mostly the same tests as Uttarakhand (40). The details are in `Docs/regions/acceptance_tests.md`.
- **Not made** (they need the editor session, by order): the landscape import, the road cells in a level, water, forests, rocks, villages, buildings, signs and gantries. The generated data of every region waits in `Data/Generated/<id>/` and `scratch/uk_out/<run>/`.
- What the roads session's own work does here: its new stage `RestoreMainRoads` (numbered-road skeleton, `Tools/roads/numbered_roads.py`) is in the main tree and works for any region once `kumaon_roads_numbered.json` and `must_reach.json` exist; both are made for the four regions now. My join pass (seven patch scripts, not installed) closes what is left.

| | Himachal | Nepal-west | Ladakh (as registered) | Ladakh, centre moved west (proposed) | Uttarakhand (in the editor now, for comparison) |
|---|---|---|---|---|---|
| Centre | 31.85 N 77.35 E | 28.60 N 82.00 E | 34.15 N 77.60 E | 34.20 N 76.95 E | 29.95 N 79.30 E |
| Highest ground | 6,739 m | 8,096 m (25 vertices above are flat) | 7,682 m | 7,673 m | 7,793 m |
| Road km (real): all / numbered (NH, SH, MDR) | 27,964 / 7,302 | 28,283 / 4,992 | 5,679 / 1,988 | 5,822 / 2,184 | 32,078 / 8,037 |
| Generator run | 2,198 cells, 22.9 M triangles, 247 s | 2,477 cells, 22.9 M triangles, 189 s | 1,066 cells, 4.8 M triangles, 23 s | 1,042 cells, 4.9 M triangles, 28 s | 2,705 cells, 26.0 M triangles, 140 s |
| Acceptance tests | 41 of 82 fail, 0 critical | 41 of 82 fail, 1 critical | 34 of 82 fail, 0 critical | 39 of 82 fail, 0 critical | 40 of 82 fail, 0 critical |
| Join pass links | 476 | 515 | 47 | 69 | 526 |
| Biggest network, share of road km / of numbered-road km | 92.9 % / 98.4 % | 95.1 % / 98.1 % | 88.4 % / 91.2 % | 70.6 % / 77.2 % | 95.2 % / 99.9 % |
| Separate pieces (components) | 95 | 73 | 32 | 44 | 89 |
| Key places in the biggest network | 28 of 29 | 21 of 25 | 19 of 19 | 21 of 21 | (no list) |

Heights are real metres, road km are real km (game km x 19). "Key places" are the lists in `Data/Regions/<id>/waypoints.json` = `must_reach.json` (first anchor = the lowland start). All columns are runs of the main plugin tree of about 17:00 with the restore stage and the join patches.

## Decisions for you
1. **Ladakh centre**: keep the registered 34.15 N 77.6 E (Zoji La, Dras, Sonamarg outside) or take 34.2 N 76.95 E (`ladakh_zoji` in the registry, built: Zoji La, Dras, Kargil, Leh, Khardung La, Nubra, west Pangong, Sarchu, Padum inside, Hanle / Demchok outside). Recommendation: the second.
2. **nepal_west centre**: keep 28.6 N 82.0 E (Karnali highway inside, Mustang / Jomsom outside) or move to 28.6 N 82.5 E (Mustang and Pokhara inside; its west edge then meets the Uttarakhand map at 80.9 E). Recommendation: move; costs about two hours of machine time (the Python extraction of the Nepal files is the slow part).
3. **The join pass** (see "What connects the roads"): install it in the main plugin tree (`Tools/region/plugin_patches/`, seven scripts; they apply to today's main tree without a conflict, 78 files compile, the bench runs 228 scenarios with 0 failed) and decide `-CoincidentJoin` as default. With the restore stage alone Himachal has 95 % of its numbered roads in one network and 25 of 29 key places (Baralacha La and Sarchu are cut off), Ladakh as registered 82 % and 18 of 19; with the join 98 % / 28 of 29 and 91 % / 19 of 19. The roads session should decide; I did not touch the main tree.
4. **The squares overlap**: Himachal and Uttarakhand share about 100 x 120 km (Yamunotri, Gangotri, Harsil are in both), Himachal and Ladakh about 55 km (32.75-33.25 N). Two maps with the same road at two places: fine for a world with regions that load separately, a problem if the player drives from one into the other. Part of the world-map decision.
5. **The Python chain drops roads** (see "Known limits"): the producer's rule of today, keep all roads, is not applied to the regions (nor to Uttarakhand).

## What needs the editor (not done, by order)
Landscape import of `Data/Generated/<id>/kumaon_base.r16` (or the carved `carved.r16` of the run), the road cells of the run (`Hts.WorldGen.ImportCells`), water bodies (`kumaon_rivers.json`, `kumaon_lakes.json`), the landscape material masks (`kumaon_biome.png`, `kumaon_ground.png`, `kumaon_landcover.npy`: made for Himachal, Ladakh, Ladakh moved west and Nepal-west with the Uttarakhand thresholds, never looked at), a new map `Maps/<Region>` per region, then forest, rocks, villages, buildings, signs, gantries and the guard stage. Nothing of that was started.

## What connects the roads
Two stages make the numbered roads ONE network. The **restore stage** is the roads session's own (`RestoreMainRoads`, register row I112): it takes the numbered ways of the OpenStreetMap data back from the road itself, wherever the Python chain thinned them out. It is in the main tree and works for any region once two files exist, `Data/Generated/<id>/kumaon_roads_numbered.json` (`Tools/roads/numbered_roads.py`, 1-12 s) and `Data/Regions/<id>/must_reach.json` (here: a copy of `waypoints.json`); both are made for the four regions now. The **join pass** is mine (seven patch scripts, not installed): it joins what is still left, a free end or the end of a numbered road that meets only lanes, to the nearest road of another piece. Runs of the main plugin tree of about 17:00 (`-NoRestore -NoJoinPieces` = "plugin as it is", `-NoJoinPieces` = restore only, the patches with `-CoincidentJoin` = restore + join); N40 = road of the data missing in the result (m), N30 = key places without a road within 150 m, N06 = main-road ends in the open:

| run | pieces | biggest network, share of road km | share of numbered-road km | key places | N29 | N30 | N06 | N40 | N11 | G03 | M04 | T15 | tests failing of all (critical) |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Himachal, plugin as it is | 251 | 73.8 % | 62.1 % | 6 of 29 | 54 | - | 10 | 1,134 | 8 | 65 | 1,955 | 3,064 | 41 of 79 (1: N17) |
| Himachal, restore only | 185 | 87.9 % | 95.1 % | 25 of 29 | 4 | 5 | 4 | 1,116 | 35 | 100 | 2,302 | 3,578 | 42 of 81 (1: N17) |
| Himachal, restore + join | 95 | 92.9 % | 98.4 % | 28 of 29 | 2 | 2 | 3 | 1,122 | 33 | 100 | 1,701 | 3,900 | 41 of 82 (0) |
| Nepal-west, plugin as it is | 211 | 78.4 % | 69.3 % | 9 of 25 | 46 | 14 | 16 | 1,674 | 3 | 30 | 2,467 | 4,683 | 39 of 80 (1: N17) |
| Nepal-west, restore only | 126 | 92.7 % | 98.0 % | 20 of 25 | 1 | 5 | 5 | 1,686 | 28 | 68 | 2,592 | 4,873 | 42 of 81 (1: N17) |
| Nepal-west, restore + join | 73 | 95.1 % | 98.1 % | 21 of 25 | 0 | 4 | 2 | 1,752 | 30 | 67 | 2,046 | 5,526 | 41 of 82 (1: N17) |
| Ladakh, plugin as it is | 59 | 59.2 % | 46.7 % | 1 of 19 | 12 | 6 | 7 | 114 | 3 | 10 | 64 | 128 | 35 of 80 (0) |
| Ladakh, restore only | 47 | 82.3 % | 82.3 % | 18 of 19 | 2 | 0 | 6 | 114 | 8 | 15 | 78 | 164 | 35 of 81 (0) |
| Ladakh, restore + join | 32 | 88.4 % | 91.2 % | 19 of 19 | 1 | 0 | 6 | 114 | 8 | 17 | 96 | 228 | 34 of 82 (0) |
| Ladakh moved west, plugin as it is | 88 | 25.7 % | 16.7 % | 1 of 21 | 20 | 15 | 2 | 234 | 2 | 18 | 77 | 117 | 38 of 80 (0) |
| Ladakh moved west, restore only | 67 | 63.6 % | 66.9 % | 3 of 21 | 4 | 0 | 2 | 234 | 19 | 25 | 80 | 130 | 39 of 81 (0) |
| Ladakh moved west, restore + join | 44 | 70.6 % | 77.2 % | 21 of 21 | 4 | 0 | 2 | 216 | 18 | 26 | 99 | 141 | 39 of 82 (0) |
| Uttarakhand, restore only | 201 | 89.9 % | 99.9 % | - | 0 | 12 | 3 | 1,428 | 28 | 122 | 2,650 | 4,797 | 42 of 81 (0) |
| Uttarakhand, restore + join | 89 | 95.2 % | 99.9 % | - | 0 | 11 | 3 | 1,236 | 24 | 127 | 2,132 | 5,491 | 40 of 82 (0) |

- **Restore is the big step, join finishes it.** Numbered-road km in the biggest network: Himachal 62 % -> 95 % -> 98 %, Nepal-west 69 % -> 98 % -> 98 %, Ladakh 47 % -> 82 % -> 91 %, Ladakh moved west 17 % -> 67 % -> 77 %; Uttarakhand is at 99.9 % with restore alone. The join adds what restore leaves: Himachal 25 -> 28 key places (Kibber, Baralacha La and Sarchu were cut off, the Manali - Sarchu road at the Atal Tunnel north end: the steep-gap rule of the join), Ladakh moved west 3 -> 21 of 21 (the NH1 between Dras and Kargil), Ladakh as registered 18 -> 19 (Sarchu), Nepal-west 20 -> 21 (Dunai), and everywhere fewer pieces (Himachal 185 -> 95, Uttarakhand 201 -> 89).
- **What each costs.** Restore alone raises the height-step test N11 (Himachal 8 -> 35, Nepal-west 3 -> 28, Ladakh 3 -> 8) and G03 (road buried or floating by more than 3 m: Himachal 65 -> 100, Nepal-west 30 -> 68): restored stretches follow the OpenStreetMap line, not the carved profile of the chain's roads. The join on top leaves N11 and G03 about where they are, lowers the overlap test M04 in the big regions (Himachal 2,302 -> 1,701, Nepal-west 2,592 -> 2,046, Uttarakhand 2,650 -> 2,132; Ladakh 78 -> 96) and raises T15 (connectors on top of each other) by 8-14 % (Ladakh 164 -> 228). Nothing is critical except N17 ("every road lies inside the landscape": one road point 1-4 m outside at the border), which fails in Himachal and Nepal-west even with neither stage and with the join in Nepal-west (road 269283 at (-7357, -8129), class ODR, 11 m outside); that is the plugin's border handling, not the join.
- **Earlier versions of the join cost more and are fixed and covered by tests**: a link made two or three times (Himachal M04 5,267 instead of 1,427 and T15 18,291 instead of 3,563 with the 15:00 tree; scenario `join_terminal_link_once`), a link through a ridge (G04 at 122 m instead of 61 m; `patch_join_hill.py`) and a steep join of a short stub that left a 5 m step (the road of the end must now be 5 m long per metre of step). Bench: main tree plus the patches, 228 scenarios, 42,587 checks, 0 failed.
- The world-map session noted that the Almora start pin of the world map loses its road on every Uttarakhand run with the join pass of the 15:00 tree (nearest road 33 m); re-pick it before the pass is adopted. I did not check that on the new runs.

### Himachal

run `scratch/uk_out/him_s1`, folders `Data/Generated/himachal/`, `Data/Raw/osm/himachal/`, `Data/Regions/himachal/`; full connectivity report: [`regions/connectivity_himachal.md`](regions/connectivity_himachal.md)

- square: centre 31.85 N 77.35 E, 30.45-33.25 N, 75.72-78.98 E (309 km real, 16.256 km in the game)
- ground: SRTM 1 arcsec, N30-N33 E075-E079; game height 16-674 m = real 163-6739 m, 0 vertices clipped at the top of the landscape range
- OpenStreetMap (map files of Geofabrik, C++ extractor): 361965 ways with a node in the download box, 360754 written
- network builder (C++): 214247 ways kept (763 cut at the landscape border, 1999 carriageways against the main direction dropped), 451019 segments, 439798 roads between junctions, 439798 roads built, kept 431809 (962 cut), dropped 8537 whole
- water: 476 river splines, 581 lakes; places: 24281
- Python chain (finalize): 71577 roads (NH 142 km, SH 84 km, MDR 122 km, ODR 361 km, VIL 651 km, TRK 89 km), 16420 pads (arms: median 3, max 7) [km in game scale, x 19 = real]
- generator run: 2198 cells, 22.9 million triangles; 1509 furniture cells; 247 s
- join pass: 476 links in 2 calls (26.7 km game of new road, 236 highway ends)
- restore stage (numbered-road skeleton, first call): 6948 skeleton roads, 75 % covered; 10 stretches joined pieces (1.6 km game), 160 closed a long detour (14.8 km game)
- acceptance tests: 82 tests, 41 fail, 0 critical (N05, N06, N07, N21, N29, N30, N23, N26, N27, N08, N19, N11, N12, N14, N28, N40, N15, N16, N20, G01, G02, G03, G06, G04, G07, M01, M02, M03, M04, M05, M06, M07, M08, S01, T01h, T06, T15, T14, T16, T17, T22)
- connectivity: 95 components; the network of the lowland start holds 92.9 % of the road km and 98.4 % of the numbered-road km (NH / SH / MDR); key places connected to the start: 28 of 29; NOT connected: Komic

### Nepal-west

run `scratch/uk_out/npl_s1`, folders `Data/Generated/nepal_west/`, `Data/Raw/osm/nepal_west/`, `Data/Regions/nepal_west/`; full connectivity report: [`regions/connectivity_nepal_west.md`](regions/connectivity_nepal_west.md)

- square: centre 28.60 N 82.00 E, 27.20-30.00 N, 80.42-83.58 E (309 km real, 16.256 km in the game)
- ground: SRTM 1 arcsec, N27-N30 E080-E083; game height -1-813 m = real -5-8130 m, 25 vertices clipped at the top of the landscape range (peaks above 8,096 m are flat there)
- OpenStreetMap (map files of Geofabrik, C++ extractor): 385540 ways with a node in the download box, 378686 written
- network builder (C++): 193256 ways kept (646 cut at the landscape border, 205 carriageways against the main direction dropped), 405722 segments, 392227 roads between junctions, 392227 roads built, kept 379813 (472 cut), dropped 12637 whole
- water: 761 river splines, 835 lakes; places: 11928
- Python chain (finalize): 78241 roads (NH 54 km, SH 88 km, MDR 87 km, ODR 301 km, VIL 749 km, TRK 165 km), 21148 pads (arms: median 3, max 7) [km in game scale, x 19 = real]
- generator run: 2477 cells, 22.9 million triangles; 1027 furniture cells; 189 s
- join pass: 515 links in 2 calls (29.5 km game of new road, 297 highway ends)
- restore stage (numbered-road skeleton, first call): 3148 skeleton roads, 76 % covered; 20 stretches joined pieces (6.9 km game), 119 closed a long detour (15.0 km game)
- acceptance tests: 82 tests, 41 fail, 1 critical (N05, N06, N07, N21, N30, N31, N23, N22, N26, N27, N08, N19, N11, N12, N14, N28, N40, N15, N16, N17, N20, G03, G06, G04, G07, M01, M02, M03, M04, M05, M06, M07, M08, T01h, T06, T08, T15, T14, T16, T17, T22)
- connectivity: 73 components; the network of the lowland start holds 95.1 % of the road km and 98.1 % of the numbered-road km (NH / SH / MDR); key places connected to the start: 21 of 25; NOT connected: Beni, Gamgadhi, Simikot, Krarang pass

### Ladakh (as registered)

run `scratch/uk_out/lad_s1`, folders `Data/Generated/ladakh/`, `Data/Raw/osm/ladakh/`, `Data/Regions/ladakh/`; full connectivity report: [`regions/connectivity_ladakh.md`](regions/connectivity_ladakh.md)

- square: centre 34.15 N 77.60 E, 32.75-35.55 N, 75.92-79.28 E (309 km real, 16.256 km in the game)
- ground: SRTM 1 arcsec, N32-N36 E075-E080; game height 92-768 m = real 920-7682 m, 0 vertices clipped at the top of the landscape range
- OpenStreetMap (map files of Geofabrik, C++ extractor): 38036 ways with a node in the download box, 38036 written
- network builder (C++): 6987 ways kept (67 cut at the landscape border, 14 carriageways against the main direction dropped), 11488 segments, 10736 roads between junctions, 10736 roads built, kept 10143 (123 cut), dropped 669 whole
- water: 208 river splines, 435 lakes; places: 3543
- Python chain (finalize): 4398 roads (NH 35 km, SH 20 km, MDR 46 km, ODR 83 km, VIL 71 km, TRK 39 km), 1294 pads (arms: median 3, max 7) [km in game scale, x 19 = real]
- generator run: 1066 cells, 4.8 million triangles; 748 furniture cells; 23 s
- join pass: 47 links in 2 calls (2.7 km game of new road, 15 highway ends)
- restore stage (numbered-road skeleton, first call): 700 skeleton roads, 84 % covered; 2 stretches joined pieces (0.1 km game), 15 closed a long detour (1.4 km game)
- acceptance tests: 82 tests, 34 fail, 0 critical (N05, N06, N07, N21, N29, N23, N26, N27, N08, N19, N11, N12, N14, N28, N40, N20, G01, G03, G06, G07, M02, M03, M04, M05, M06, M07, M08, M12, T01h, T06, T15, T14, T17, T22)
- connectivity: 32 components; the network of the lowland start holds 88.4 % of the road km and 91.2 % of the numbered-road km (NH / SH / MDR); key places connected to the start: 19 of 19

### Ladakh, centre moved west (proposed)

run `scratch/uk_out/ladz_s1`, folders `Data/Generated/ladakh_zoji/`, `Data/Raw/osm/ladakh_zoji/`, `Data/Regions/ladakh_zoji/`; full connectivity report: [`regions/connectivity_ladakh_zoji.md`](regions/connectivity_ladakh_zoji.md)

- square: centre 34.20 N 76.95 E, 32.80-35.60 N, 75.27-78.63 E (309 km real, 16.256 km in the game)
- ground: SRTM 1 arcsec, N32-N36 E075-E080; game height 63-767 m = real 632-7673 m, 0 vertices clipped at the top of the landscape range
- OpenStreetMap (map files of Geofabrik, C++ extractor): 38036 ways with a node in the download box, 38036 written
- network builder (C++): 8275 ways kept (114 cut at the landscape border, 36 carriageways against the main direction dropped), 13295 segments, 12347 roads between junctions, 12347 roads built, kept 11689 (197 cut), dropped 791 whole
- water: 218 river splines, 502 lakes; places: 5638
- Python chain (finalize): 4802 roads (NH 47 km, SH 13 km, MDR 50 km, ODR 73 km, VIL 80 km, TRK 36 km), 1375 pads (arms: median 3, max 6) [km in game scale, x 19 = real]
- generator run: 1042 cells, 4.9 million triangles; 751 furniture cells; 28 s
- join pass: 69 links in 2 calls (4.0 km game of new road, 22 highway ends)
- restore stage (numbered-road skeleton, first call): 819 skeleton roads, 82 % covered; 6 stretches joined pieces (0.6 km game), 14 closed a long detour (1.3 km game)
- acceptance tests: 82 tests, 39 fail, 0 critical (N06, N07, N21, N29, N23, N22, N26, N27, N08, N19, N10, N11, N12, N14, N28, N40, N20, G01, G02, G03, G06, G04, G07, M02, M03, M04, M05, M06, M07, M08, M12, S01, T01h, T06, T15, T14, T16, T17, T22)
- connectivity: 44 components; the network of the lowland start holds 70.6 % of the road km and 77.2 % of the numbered-road km (NH / SH / MDR); key places connected to the start: 21 of 21

### Uttarakhand (in the editor now, for comparison)

run `scratch/uk_out/ukm_on`, folders `Data/Generated/uttarakhand/`, `Data/Raw/osm/uttarakhand/`, `Data/Regions/uttarakhand/`; full connectivity report: [`regions/connectivity_uttarakhand.md`](regions/connectivity_uttarakhand.md)

- square: centre 29.95 N 79.30 E, 28.55-31.35 N, 77.70-80.90 E (309 km real, 16.256 km in the game)
- ground: SRTM 1 arcsec, N28-N30 E078-E081; game height 11-779 m = real 111-7793 m, 0 vertices clipped at the top of the landscape range
- water: 632 river splines, 325 lakes; places: 19772
- generator run: 2705 cells, 26.0 million triangles; 1344 furniture cells; 140 s
- join pass: 526 links in 2 calls (33.2 km game of new road, 235 highway ends)
- restore stage (numbered-road skeleton, first call): 6983 skeleton roads, 69 % covered; 7 stretches joined pieces (1.2 km game), 205 closed a long detour (28.2 km game)
- acceptance tests: 82 tests, 40 fail, 0 critical (N05, N06, N07, N21, N30, N23, N22, N26, N27, N08, N19, N11, N12, N13, N14, N28, N40, N15, N20, G01, G02, G03, G06, G04, G07, M01, M02, M03, M04, M05, M06, M07, M08, T01h, T06, T15, T14, T16, T17, T22)
- connectivity: 89 components; the network of the lowland start holds 95.2 % of the road km and 0.0 % of the numbered-road km (NH / SH / MDR); key places connected to the start: 0 of 0


## What changed in the pipeline (and why)
All of it is committed locally (no push) except the plugin patches, which wait in `Tools/region/plugin_patches/` for the roads session.

- **Region-driven heightmap** (`Tools/kumaon/geo.py`, `build_heightmap.py`): a region without a district list works, the tile range of the source note follows the region, `HTS_GEN=<folder>` writes somewhere else. Proof for Uttarakhand: the rebuilt `kumaon_base.r16` and `kumaon_base_z.npy` are byte-identical to the files in `Data/Generated/uttarakhand` (sha256 starting `c473e9bec313` and `1a82a34d1204`, full values in `scratch/reg/uk_base_sha_before.txt`); the preview PNG differs only because its district borders now come from the corrected `admin.json`, the JSON differs only in the corrected tile range text (`N28-N31 E077-E081`). A heightmap takes 16-70 s.
- **C++ data step for the roads** (existing, `HtsWorldGen` tasks `ExtractOsm`, `BuildRoadNetwork`): Himachal 360,754 ways in 2.2 s and a network of 431,809 roads in 4 s; the water, places, land cover, buildings and points of interest still come from the Python extractor `pbf_extract.py --no-roads` (8 minutes for Himachal, 80 for Nepal-west when the machine is busy). New: `Tools/region/region_build.sh <region>` runs every stage of a region and stops at the first failure.
- **Stub rule of the finalize step** (`finalize_roads.py`, `HTS_STUB_CHAIN`, default on, `0` = old behaviour): a highway that the data cuts into 3 m pieces at every driveway node was judged piece by piece, and the cascade ate such chains from their loose end (the NH3 between Manali and the Atal Tunnel: 55 pieces; the NH5 above Shimla). The whole dangling chain is judged now. Himachal: main-road pieces lost to the cascade 3,254 -> 1,037 (401 -> 115 real km), `stub under 30 m` 1,273 -> 822, NH 134 -> 142 km, SH 80 -> 84 km, MDR 116 -> 122 km (game km).
- **Pads outside the landscape** (`netutil.conflicts`, `validate_network.py`): a pad whose centre lies beyond the border gave a negative slice end and stopped finalize and validate on Nepal-west; skipped now.
- **Join pass** (plugin, `LinkFreeEnds` in join mode, called early and late in `PrepareNetwork`; seven patch scripts in `Tools/region/plugin_patches/`, **not installed in the main plugin tree**): a free end, and the end of a numbered road that meets only lanes, joins the nearest road of ANOTHER piece of the network (its own ref first, up to 400 / 700 m at 32 %), three candidate roads per end, clearance to other roads halved, grade limits of the late links, every refusal written to the log (`join left: road N end S at (x, y): why`). Two ends of one highway within 60 m join end to end even over a steep step (up to 60 %; the Atal Tunnel north end of the NH3 was 12 m apart and 5.7 m higher, 47 %); a link that would run more than 45 m off the lie of the land (through a ridge) is refused (a first version without this limit cut the NH3 100 m under a ridge and the carve moved 120 m of ground). Bench: on the frozen private copy of 15:00 (216 scenarios, 4 new ones for the join) only N29 (new test of another session) and the pad-fork scenarios of the roads session fail, none from the join; on the main tree of about 17:00 plus the seven patch scripts: all apply, 78 files compile, 228 scenarios, 42,587 checks, 0 failed.
- **`-CoincidentJoin`** (existing switch, register row I63, off by default): a road end that lies exactly on the end of a junction joins it. Needed together with the join pass: Ladakh 31 components -> 28 with the biggest piece 66 % -> 89 % of the road km.
- **Tools** in `Tools/region/`: `connectivity.py` (components, cut numbered roads with the stage that dropped the pieces, the join pass's reason, waypoints, highest roads), `gap_probe.py` (picture of one place at every stage of the build), `tests_table.py`, `region_summary.py`, `env_masks.sh` (land cover, biome and ground masks of a region from a run).

## Build a region again
```
python -I Tools/osm/fetch_srtm.py --region <id>                          # the tiles (approved download of 2026-10-23, D: only)
bash Tools/region/region_build.sh <id> [first stage]                     # heightmap, C++ ExtractOsm + BuildRoadNetwork, Python route / finalize / water / places / structures / validate (SKIP="stage ...")
HTS_REGION=<id> python -I Tools/roads/numbered_roads.py                  # the numbered-road skeleton for the restore stage (1-12 s)
cp Data/Regions/<id>/waypoints.json Data/Regions/<id>/must_reach.json    # (done for the four regions)
bash scratch/run_gen_region.sh <tag> Data/Generated/<id>/kumaon_roads.json <id> "-RoadGraph -Places=Data/Regions/<id>/building_places.json -MaxExamples=100000 -Region=<id> -Lat0=<centre lat> -Lon0=<centre lon> -RunTag=<tag> -CoincidentJoin"
python -I Tools/region/connectivity.py <id> <run>/net_prepared.json --raw Data/Generated/<id>/kumaon_roads_raw.json --lost Data/Generated/<id>/kumaon_roads_lost.json --log <run>/log.txt --out report.md --json report.json
python -I Tools/region/tests_table.py a=<run> b=<run>                     # acceptance tests side by side
python -I Tools/region/gap_probe.py <id> <run>/net_prepared.json x y --half 300 --out gap.png   # one place at every stage of the build
bash Tools/region/env_masks.sh <id> <run tag>                             # land cover, biome and ground masks from a run
```
The generator of this document's runs was the private build copy `D:\HimalayanTruckSim_UE\HtsDevReg` (the main plugin tree of 2026-10-23 about 17:00 mirrored by `scratch/reg/dev/reg_sync_main.sh`, plus the seven join patches); `-NoJoinPieces` switches the join off. Logs and reports are in `scratch/reg/` and `scratch/uk_out/<tag>/`. A run of one region takes 2-7 minutes (Ladakh well under one), the whole chain from the SRTM tiles about 40 minutes (80 more for the Python extraction of Nepal-west).

## Known limits
**Roads that are not connected, with the cause** (full tables with every gap in `regions/connectivity_<id>.md`):
- Himachal: no numbered road is cut into pieces any more. Left over: Komic (a 28 km piece of lanes, 1.5 real km from the network); a patch of 537 km of tracks in the far north-east (32.93 N 78.61 E, the highest road of the map at 5,505 m) that lies 2.8 real km from the next road; small pieces at the edges of the square.
- Nepal-west: two numbered roads are still cut: NH66 (a gap of 7.7 real km in the OpenStreetMap data, 16 pieces lost "inside a pad" next to it) and NH48 (5.8 km piece, 6.2 real km from the rest: the link was refused, it would run 152 m off the lie of the land). Beni (8.6 real km from the network), Gamgadhi (a 13 km piece of lanes 0.3 real km from it) and Simikot (34 real km) are separate pieces; the Krarang pass has no road within reach.
- Ladakh: every key place is in the one network; what is left are remote tracks and SH26 (a gap of 5.5 real km in the data, in the overlap with Himachal). The moved-west variant has a separate 832 km network of NH244 / NH501 / NH44 in its south-west corner (Doda, Kishtwar region, 0.4 real km from the biggest piece at its nearest end).
- The join log writes the reason of every refused main-road end (`join left:` lines); lane ends are not logged.

**The Python chain does not keep every road.** Of the OpenStreetMap road km in the box the chain keeps (Himachal, real km): NH 3,419 -> 2,690, SH 2,000 -> 1,593, MDR 2,978 -> 2,315, ODR 11,636 -> 6,858, VIL 46,616 -> 12,368, TRK 9,681 -> 1,698. The rest is merged into junction pads, parallel carriageways, 7,134 isolated islands (38,745 small roads, 304 km in the game scale), lanes that join a main road too close to another junction, loops, stubs and roads that need more than 15 m of cut or fill. Nepal-west and Uttarakhand look the same (the chain is the same). The restore stage gives the numbered roads back (a few hundred km), not the lanes. The producer's rule of 2026-10-23 "keep all roads, remove nothing" is therefore not applied to the regions, nor to the Uttarakhand map in the editor; the main tree's road coverage test N40 (a road of the data missing in the result) only measures what the plugin removes (0.1-1.8 km per region), not what the Python chain removed before. Changing that is a change of the finalize stage, not of the region build. The main plugin tree now has a C++ port of that stage (`HtsFinalize*.cpp`, another session); I neither used nor checked it, the networks of the regions come from the Python chain.

**Data**
- Nepal-west: 25 landscape vertices are clipped at the top of the landscape range (8,096 m real): the ground of Dhaulagiri (8,167 m) is flat there.
- Ladakh: OpenStreetMap is thin (38,036 ways in the box, Himachal 360,754): 5,590 real km of road after the chain against 27,523 in Himachal, few villages.
- Heights: SRTM 1 arcsec, 1:10 vertical, 30 m cells on a 2 m grid (the same as Uttarakhand); SRTM voids in the new tiles were not checked.
- Zoji La (75.47 E) and Jomsom / Muktinath / Mustang (83.7-84.0 E) lie outside the registered squares (decisions 1 and 2); the squares overlap (decision 4).
- `ladakh_zoji` is a fifth entry in `regions.json` (status proposed). The world-map session predicts that its test `WorldData_RegionsAreTheSquaresOfRegionsJson` fails because `world_map.json` lacks the entry (not run): add the region there with playable false, or let the test skip status proposed.

**Quality**
- 34-41 of the 82 acceptance tests fail per region, mostly the same ones that fail on Uttarakhand (40). One is critical: N17 in Nepal-west (a road point 11 m outside the landscape at (-7357, -8129): the plugin's border handling; Himachal had the same failure without the join and with neither stage).
- The restore stage raises the height-step test N11 (Himachal 8 -> 33, Nepal-west 3 -> 30) and G03 (road buried or floating by more than 3 m): its stretches follow the OpenStreetMap line, not the chain's carved profile. Not looked at in a picture.
- The landscape masks (biome, ground, land cover) use the Uttarakhand thresholds (tree line, forest by land cover) and were never looked at in a picture; Ladakh is high desert, Nepal-west has the Terai and monsoon forest. Expect to tune them in the editor session. They were made from the final runs (`env_masks.sh <id> <run>`: carved heights, prepared roads).
- Nothing was looked at in the editor: the cells, the carved height maps and the masks were checked only by numbers and by pictures drawn by the tools (`gap_probe.py`).
