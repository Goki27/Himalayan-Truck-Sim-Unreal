# Connectivity of the road network: nepal_west

27744 roads, 18414 junctions, **77 components**; the main one holds 23361 of 25012 road km (93.4 %) and 4355 of 4579 km of numbered roads (class NH / SH / MDR, 95.1 %).

## Places that must be one network (anchor = the lowland start)

| place | role | altitude (m) | snapped to | road | component (km) | in the anchor's network | gap to it |
|---|---|---|---|---|---|---|---|
| Nepalgunj (Terai lowland start, 150 m) | anchor | 152 | 13 m | MDR  | 76 (23361 km) | yes |  |
| Kohalpur | target | 173 | 14 m | SH NH58 | 76 (23361 km) | yes |  |
| Gulariya | target | 147 | 6 m | VIL  | 76 (23361 km) | yes |  |
| Tikapur | target | 160 | 3 m | VIL  | 76 (23361 km) | yes |  |
| Tulsipur | target | 682 | 6 m | SH NH55 | 76 (23361 km) | yes |  |
| Ghorahi | target | 677 | 21 m | ODR 56A015 | 76 (23361 km) | yes |  |
| Butwal | target | 184 | 9 m | NH NH01 | 76 (23361 km) | yes |  |
| Tansen | target | 1264 | 8 m | MDR NH48 | 76 (23361 km) | yes |  |
| Beni (lower Kali Gandaki) | target | 847 | 6 m | VIL  | 76 (23361 km) | yes |  |
| Salyan Khalanga | target | 1383 | 7 m | VIL  | 76 (23361 km) | yes |  |
| Birendranagar (Surkhet, start of the Karnali highway) | target | 704 | 6 m | ODR  | 76 (23361 km) | yes |  |
| Musikot | target | 1412 | 17 m | SH  | 76 (23361 km) | yes |  |
| Rukumkot | target | 1272 | 4 m | VIL 54DR010 | 76 (23361 km) | yes |  |
| Jajarkot | target | 1106 | 9 m | MDR NH57 | 76 (23361 km) | yes |  |
| Dunai (Dolpo) | target | 2114 | 6 m | ODR NH57 | 59 (65 km) | **NO** | 2274 game m (43.2 real km) |
| Manma (Kalikot, Karnali highway) | target | 1585 | 9 m | SH NH61 | 76 (23361 km) | yes |  |
| Chandannath (Jumla, Karnali highway) | target | 2339 | 11 m | SH NH61 | 76 (23361 km) | yes |  |
| Gamgadhi (Mugu) | target | 1974 | 15 m | VIL 65DR003 | 58 (13 km) | **NO** | 18 game m (0.3 real km) |
| Simikot (Humla, far north) | target | | no road within the snap distance | | | **NO** | |
| Krarang pass (5,340 m, north edge) | target | | no road within the snap distance | | | **NO** | |
| Mangalsen (Achham) | target | 1222 | 10 m | SH NH03 | 66 (389 km) | **NO** | 42 game m (0.8 real km) |
| Dipayal | target | 556 | 9 m | ODR NH65 | 66 (389 km) | **NO** | 1719 game m (32.7 real km) |
| Chainpur (Bajhang) | target | 1304 | 2 m | ODR  | 68 (72 km) | **NO** | 2447 game m (46.5 real km) |
| Martadi (Bajura) | target | 1572 | 8 m | SH NH63 | 66 (389 km) | **NO** | 1474 game m (28.0 real km) |
| Pokhara (east edge of the map) | target | 844 | 5 m | NH NH47 | 76 (23361 km) | yes |  |
| Baglung | target | 1021 | 19 m | SH NH03 | 76 (23361 km) | yes |  |
| Tatopani (Kali Gandaki gorge) | target | 1283 | 22 m | SH NH48 | 76 (23361 km) | yes |  |
| Marpha (Kali Gandaki, Mustang road) | target | 2698 | 140 m | SH NH48 | 76 (23361 km) | yes |  |
| Jomsom (Mustang) | target | 2755 | 6 m | SH NH48 | 76 (23361 km) | yes |  |
| Kagbeni (Mustang) | target | 2974 | 28 m | TRK  | 76 (23361 km) | yes |  |
| Muktinath (Mustang, 3,800 m) | target | 3377 | 174 m | TRK  | 76 (23361 km) | yes |  |
| Lo Manthang (Upper Mustang) | target | 3831 | 15 m | SH NH48 | 76 (23361 km) | yes |  |

## Numbered roads cut into pieces (every piece with its nearest other piece of the same road, biggest first)

| road | piece km | piece's component km | neighbour piece km | gap (game m) | gap (real km) | at (x, y) | at (lat, lon) | in the OSM data | main-road pieces the chain dropped near the gap (stage: pieces, real km) | why the join pass left it |
|---|---|---|---|---|---|---|---|---|---|---|
| NH03 | 74.7 | 389 | 358.5 | 556 | 10.6 | (-6600, -3624) | (29.223, 81.217) | joined (our pipeline cut it) | stub (cascade): 8, 1.69 km; crowded pad: 3, 0.96 km; inside a pad: 11, 0.83 km; levels do not meet: 2, 0.76 km; stub under 30 m: 4, 0.72 km; trimmed away: 3, 0.43 km; level clearance: 1, 0.28 km; loop at one pad: 1, 0.14 km; collapsed to a point: 2, 0.00 km | the link to road 4741 (82 m) would lie 4 m from road 39839 in plan and 2 m above or under it: the carve cannot hold both; the link to road 5508 (128 m) would lie 9 m from road 4741 in plan and 16 m above or under it: the carve cannot hold both; the link to road 209680 (51 m) would lie 9 m from road 4741 in plan and 16 m above or under it: the carve cannot hold both |
| NH03 | 358.5 | 23361 | 6.8 | 19 | 0.4 | (5292, 1946) | (28.266, 83.529) | joined (our pipeline cut it) | trimmed away: 1, 0.14 km; inside a pad: 1, 0.06 km; collapsed to a point: 1, 0.00 km | the link to road 4941 (54 m) would lie 7 m from road 4870 in plan and 19 m above or under it: the carve cannot hold both; the link to road 4870 (99 m) would lie 3 m from road 4870 in plan and 4 m above or under it: the carve cannot hold both; the link to road 4947 (276 m) would lie 8 m from road 4870 in plan and 12 m above or under it: the carve cannot hold both |
| NH58 | 191.6 | 23361 | 42.7 | 2127 | 40.4 | (-4754, -3092) | (29.131, 81.576) | joined (our pipeline cut it) | island: 1, 1.06 km; crowded pad: 1, 0.69 km; trimmed away: 1, 0.17 km; inside a pad: 1, 0.07 km |  |

## Components of 2 km and more (the main one is first)

| component | km | roads | classes (km) | top refs (km) | centre | highest (m) | nearest other road from a free end |
|---|---|---|---|---|---|---|---|
| MAIN 76 | 23361 | 26587 | {'NH': 1147.3, 'SH': 1410.7, 'MDR': 1797.3, 'ODR': 5337.1, 'VIL': 10626.4, 'TRK': 3041.7} | [('NH03', 381.8), ('NH01', 370.0), ('NH09', 347.5)] | (27.94, 82.34) | 5007 | 19 m (0.4 real km) at (5292, 1946) to component 71 |
| 66 | 389 | 282 | {'SH': 188.2, 'MDR': 23.5, 'ODR': 8.2, 'VIL': 119.8, 'TRK': 49.6} | [('NH03', 74.7), ('NH63', 70.8), ('NH58', 52.2)] | (29.31, 81.31) | 2325 | 77 m (1.5 real km) at (-6226, -3407) to component 49 |
| 68 | 72 | 80 | {'ODR': 29.9, 'VIL': 33.0, 'TRK': 9.3} | [('NH64', 29.5), ('NH65', 21.6), ('68DR010', 7.7)] | (29.53, 81.14) | 1732 | 224 m (4.2 real km) at (-6990, -5837) to component 67 |
| 59 | 65 | 65 | {'ODR': 51.0, 'VIL': 1.7, 'TRK': 12.2} | [('NH57', 51.8), ('62DR007', 9.0), ('F47', 0.1)] | (28.97, 82.71) | 2298 | 266 m (5.1 real km) at (3, -1628) to component 76 |
| 49 | 65 | 31 | {'ODR': 3.8, 'VIL': 6.3, 'TRK': 54.5} | [('69DR008', 6.3), ('69DR013', 5.9), ('67DR011', 5.0)] | (29.25, 81.33) | 2346 | 58 m (1.1 real km) at (-6305, -4045) to component 66 |
| 18 | 59 | 34 | {'ODR': 34.2, 'VIL': 18.3, 'TRK': 6.8} | [('F149', 34.2), ('NH09', 1.9)] | (29.12, 81.01) | 1677 | 108 m (2.1 real km) at (-7981, -3417) to component 66 |
| 32 | 32 | 23 | {'TRK': 31.6} | [] | (29.15, 83.16) | 5104 | 738 m (14.0 real km) at (3158, -3751) to component 21 |
| 43 | 29 | 23 | {'TRK': 28.7} | [] | (29.89, 82.54) | 4997 | 2273 m (43.2 real km) at (134, -6857) to component 58 |
| 45 | 28 | 35 | {'VIL': 26.3, 'TRK': 1.7} | [('NH58', 17.1)] | (29.79, 81.94) | 1996 | 673 m (12.8 real km) at (-2274, -6695) to component 66 |
| 35 | 27 | 4 | {'VIL': 22.5, 'TRK': 4.9} | [('54DR010', 15.0), ('54DR018', 12.4)] | (28.63, 82.79) | 2237 | 366 m (7.0 real km) at (1642, 78) to component 76 |
| 0 | 27 | 1 | {'VIL': 27.1} | [] | (29.44, 83.51) | 5171 | 657 m (12.5 real km) at (5121, -5494) to component 41 |
| 42 | 26 | 23 | {'VIL': 11.6, 'TRK': 14.8} | [] | (27.71, 82.40) | 281 | 19 m (0.4 real km) at (-879, 4829) to component 76 |
| 11 | 26 | 40 | {'ODR': 3.4, 'VIL': 20.0, 'TRK': 2.1} | [('48DR024', 3.4)] | (27.57, 84.03) | 154 | 246 m (4.7 real km) at (8124, 6037) to component 76 |
| 33 | 25 | 29 | {'ODR': 19.5, 'VIL': 1.7, 'TRK': 3.8} | [('43DR001', 11.3), ('43DR011', 8.2), ('43DR008', 1.7)] | (28.37, 83.49) | 1328 | 130 m (2.5 real km) at (5376, 1545) to component 76 |
| 52 | 25 | 34 | {'ODR': 1.4, 'VIL': 23.1, 'TRK': 0.2} | [('53DR025', 24.5)] | (28.34, 82.78) | 1826 | 95 m (1.8 real km) at (1165, 2058) to component 76 |
| 69 | 22 | 11 | {'TRK': 22.3} | [] | (29.09, 84.02) | 4422 | 18 m (0.3 real km) at (7583, -2895) to component 76 |
| 47 | 22 | 13 | {'ODR': 4.9, 'VIL': 17.2} | [] | (27.34, 81.48) | 116 | 178 m (3.4 real km) at (-5460, 7051) to component 76 |
| 73 | 22 | 18 | {'ODR': 7.0, 'VIL': 3.2, 'TRK': 11.3} | [('47DR038', 7.0)] | (27.81, 84.02) | 1332 | 80 m (1.5 real km) at (7674, 4480) to component 76 |
| 64 | 20 | 11 | {'VIL': 12.7, 'TRK': 7.5} | [('59DR024', 9.2)] | (28.60, 81.95) | 1397 | 34 m (0.6 real km) at (-2563, -108) to component 76 |
| 65 | 20 | 9 | {'ODR': 6.5, 'VIL': 13.4} | [('46A001', 6.7)] | (28.12, 83.44) | 1660 | 56 m (1.1 real km) at (4553, 3064) to component 76 |
| 70 | 19 | 10 | {'ODR': 9.3, 'VIL': 5.5, 'TRK': 4.0} | [] | (28.48, 82.19) | 1913 | 153 m (2.9 real km) at (-1627, 812) to component 76 |
| 50 | 19 | 27 | {'NH': 5.1, 'VIL': 5.9, 'TRK': 7.8} | [('NH727', 5.1)] | (27.22, 83.97) | 109 | 242 m (4.6 real km) at (7540, 7864) to component 76 |
| 41 | 18 | 3 | {'VIL': 18.4} | [] | (29.61, 83.35) | 5314 | 541 m (10.3 real km) at (3980, -5679) to component 36 |
| 72 | 17 | 17 | {'VIL': 15.1, 'TRK': 2.1} | [('56A002', 4.4)] | (27.96, 82.60) | 870 | 174 m (3.3 real km) at (394, 3706) to component 10 |
| 34 | 17 | 17 | {'VIL': 10.7, 'TRK': 6.2} | [('46A014', 5.0), ('46A021', 1.5)] | (28.13, 83.38) | 1716 | 127 m (2.4 real km) at (4583, 2802) to component 65 |
| 40 | 17 | 8 | {'VIL': 8.6, 'TRK': 8.1} | [('63DR004', 4.1)] | (29.32, 82.03) | 3448 | 12 m (0.2 real km) at (-2652, -4163) to component 76 |
| 23 | 16 | 11 | {'VIL': 4.5, 'TRK': 11.4} | [('59DR006', 4.5)] | (28.79, 81.49) | 1337 | 34 m (0.7 real km) at (-5143, -839) to component 76 |
| 46 | 15 | 4 | {'VIL': 7.7, 'TRK': 7.7} | [('60DR001', 15.4)] | (29.05, 81.52) | 2086 | 147 m (2.8 real km) at (-4944, -2774) to component 76 |
| 38 | 15 | 11 | {'VIL': 2.0, 'TRK': 13.2} | [('67DR001', 10.0)] | (29.38, 81.24) | 2079 | 250 m (4.7 real km) at (-6439, -4533) to component 61 |
| 44 | 15 | 18 | {'VIL': 5.1, 'TRK': 10.1} | [('41DR001', 4.0), ('Besishahar - Manang Sadak (Jeep Road)', 3.3), ('41DR002', 2.7)] | (28.66, 84.03) | 3750 | 1130 m (21.5 real km) at (7585, -405) to component 76 |
| 60 | 15 | 3 | {'VIL': 14.7} | [] | (29.41, 83.33) | 5437 | 770 m (14.6 real km) at (4387, -4976) to component 41 |
| 54 | 14 | 10 | {'TRK': 13.6} | [] | (28.46, 81.51) | 436 | 350 m (6.7 real km) at (-4933, 956) to component 76 |
| 55 | 13 | 4 | {'VIL': 13.4} | [] | (29.15, 82.24) | 4476 | 329 m (6.3 real km) at (-1252, -3248) to component 76 |
| 25 | 13 | 5 | {'VIL': 7.9, 'TRK': 5.3} | [('47DR035', 7.6)] | (27.77, 83.93) | 1395 | 72 m (1.4 real km) at (7139, 4730) to component 76 |
| 2 | 13 | 1 | {'VIL': 13.1} | [('40DR018', 13.1)] | (28.32, 84.06) | 2039 | 359 m (6.8 real km) at (8078, 1820) to component 76 |
| 58 | 13 | 9 | {'VIL': 12.3, 'TRK': 0.7} | [('65DR003', 11.8), ('65DR011', 0.5)] | (29.58, 82.12) | 2129 | 84 m (1.6 real km) at (-1712, -5519) to component 76 |
| 48 | 13 | 8 | {'VIL': 5.8, 'TRK': 6.8} | [] | (28.51, 83.01) | 3085 | 261 m (5.0 real km) at (2864, 626) to component 76 |
| 12 | 12 | 1 | {'TRK': 12.5} | [('69DR035', 12.5)] | (28.89, 81.48) | 1329 | 65 m (1.2 real km) at (-5431, -1914) to component 76 |
| 71 | 12 | 11 | {'SH': 6.8, 'ODR': 1.9, 'VIL': 0.9, 'TRK': 2.8} | [('NH03', 6.8)] | (28.27, 83.51) | 1730 | 14 m (0.3 real km) at (5223, 1800) to component 76 |
| 51 | 12 | 12 | {'TRK': 12.0} | [] | (28.58, 83.38) | 2461 | 177 m (3.4 real km) at (4454, 360) to component 26 |
| 74 | 12 | 7 | {'ODR': 4.0, 'VIL': 8.0} | [] | (28.51, 81.99) | 1198 |  |
| 10 | 12 | 17 | {'VIL': 12.0} | [('56A002', 0.5)] | (27.98, 82.53) | 714 | 132 m (2.5 real km) at (227, 3506) to component 76 |
| 24 | 12 | 5 | {'VIL': 2.8, 'TRK': 9.2} | [] | (28.57, 81.45) | 1261 | 356 m (6.8 real km) at (-5614, 16) to component 76 |
| 7 | 12 | 7 | {'VIL': 11.7} | [] | (28.70, 81.97) | 1816 | 119 m (2.3 real km) at (-2817, -528) to component 31 |
| 13 | 12 | 1 | {'TRK': 11.6} | [] | (28.78, 81.57) | 1224 | 32 m (0.6 real km) at (-4892, -1171) to component 76 |
| 15 | 11 | 5 | {'VIL': 3.0, 'TRK': 8.4} | [] | (28.35, 83.82) | 1955 | 146 m (2.8 real km) at (6834, 1640) to component 76 |
| 28 | 11 | 6 | {'TRK': 11.3} | [] | (27.73, 84.01) | 1177 | 24 m (0.5 real km) at (7743, 5108) to component 76 |
| 37 | 11 | 7 | {'VIL': 8.2, 'TRK': 3.0} | [] | (29.12, 82.56) | 3023 | 206 m (3.9 real km) at (117, -3103) to component 76 |
| 14 | 11 | 6 | {'VIL': 6.4, 'TRK': 4.7} | [] | (28.82, 83.75) | 3235 | 77 m (1.5 real km) at (6399, -1164) to component 76 |
| 20 | 11 | 10 | {'VIL': 3.7, 'TRK': 7.4} | [('68DR011', 7.4)] | (29.44, 81.23) | 2160 | 27 m (0.5 real km) at (-6370, -4795) to component 61 |
| 67 | 11 | 12 | {'TRK': 11.0} | [] | (29.63, 81.09) | 2421 | 224 m (4.2 real km) at (-7149, -5995) to component 68 |
| 75 | 11 | 9 | {'ODR': 8.9, 'VIL': 0.3, 'TRK': 1.5} | [('43DR013', 8.9)] | (28.42, 83.52) | 1900 | 87 m (1.6 real km) at (5402, 1306) to component 76 |
| 1 | 10 | 1 | {'VIL': 10.3} | [('60DR031', 10.3)] | (28.72, 81.72) | 1372 | 82 m (1.6 real km) at (-4158, -869) to component 76 |
| 6 | 10 | 3 | {'VIL': 10.2} | [] | (28.71, 82.16) | 2170 | 35 m (0.7 real km) at (-1810, -465) to component 76 |
| 56 | 10 | 5 | {'ODR': 6.7, 'VIL': 2.8, 'TRK': 0.4} | [('43DR006', 1.7)] | (28.42, 83.28) | 2525 | 335 m (6.4 real km) at (4108, 924) to component 26 |
| 3 | 10 | 1 | {'VIL': 9.7} | [('53DR026', 9.7)] | (28.30, 82.80) | 1965 | 73 m (1.4 real km) at (1486, 1647) to component 52 |
| 53 | 9 | 6 | {'VIL': 9.4} | [('60DR020', 6.4)] | (28.77, 81.83) | 1639 | 27 m (0.5 real km) at (-3522, -1052) to component 76 |
| 29 | 9 | 7 | {'TRK': 9.4} | [] | (28.39, 81.96) | 1873 | 94 m (1.8 real km) at (-2801, 1310) to component 76 |
| 5 | 9 | 5 | {'VIL': 8.9, 'TRK': 0.4} | [('52A021R', 6.6)] | (28.08, 82.70) | 1801 | 165 m (3.1 real km) at (952, 3002) to component 63 |
| 61 | 9 | 8 | {'VIL': 6.6, 'TRK': 2.8} | [('67DR010', 5.7)] | (29.41, 81.29) | 2057 | 27 m (0.5 real km) at (-6344, -4785) to component 20 |
| 39 | 9 | 6 | {'VIL': 4.8, 'TRK': 4.5} | [('52A006R', 1.8)] | (28.13, 82.77) | 1153 | 135 m (2.6 real km) at (1438, 2714) to component 76 |
| 19 | 9 | 12 | {'ODR': 4.7, 'VIL': 1.5, 'TRK': 2.6} | [('39DR011', 0.6)] | (28.04, 83.76) | 1073 | 93 m (1.8 real km) at (6542, 3223) to component 76 |
| 62 | 9 | 5 | {'VIL': 8.7} | [('F183', 8.7)] | (28.64, 81.92) | 1683 | 160 m (3.0 real km) at (-2804, -224) to component 31 |
| 63 | 8 | 3 | {'VIL': 8.3} | [('52A013R', 8.3)] | (28.05, 82.70) | 732 | 78 m (1.5 real km) at (817, 3136) to component 76 |
| 4 | 8 | 1 | {'VIL': 8.3} | [] | (28.54, 82.48) | 2297 | 98 m (1.9 real km) at (-170, 254) to component 76 |
| 17 | 8 | 2 | {'VIL': 2.7, 'TRK': 5.5} | [('NH65', 5.5)] | (29.46, 81.01) | 1774 | 22 m (0.4 real km) at (-7543, -5099) to component 68 |
| 21 | 8 | 3 | {'TRK': 8.3} | [] | (29.40, 83.09) | 4096 | 738 m (14.0 real km) at (3169, -4489) to component 32 |
| 26 | 8 | 3 | {'ODR': 7.8, 'TRK': 0.3} | [('43DR001', 7.8)] | (28.50, 83.34) | 1879 | 169 m (3.2 real km) at (4352, 503) to component 51 |
| 22 | 8 | 2 | {'VIL': 7.6, 'TRK': 0.5} | [('52DR019', 7.6)] | (28.03, 82.83) | 1612 | 57 m (1.1 real km) at (1602, 3195) to component 76 |
| 36 | 8 | 3 | {'TRK': 8.0} | [] | (29.63, 83.17) | 5327 | 618 m (11.7 real km) at (3424, -5948) to component 41 |
| 8 | 8 | 2 | {'VIL': 7.9} | [] | (27.94, 83.99) | 946 | 19 m (0.4 real km) at (7696, 3915) to component 76 |
| 27 | 8 | 3 | {'VIL': 7.5, 'TRK': 0.3} | [] | (28.41, 83.69) | 2782 | 364 m (6.9 real km) at (6116, 1007) to component 76 |
| 30 | 8 | 5 | {'VIL': 7.8} | [('53DR001', 7.8)] | (28.43, 82.44) | 1713 | 76 m (1.4 real km) at (-434, 973) to component 76 |
| 9 | 8 | 1 | {'VIL': 7.8} | [] | (29.35, 82.04) | 3542 | 128 m (2.4 real km) at (-2400, -4372) to component 76 |
| 57 | 8 | 14 | {'ODR': 5.5, 'VIL': 0.8, 'TRK': 1.4} | [('40DR011', 3.0), ('F41', 1.7)] | (28.25, 83.94) | 1647 | 49 m (0.9 real km) at (7252, 1926) to component 76 |
| 16 | 8 | 1 | {'TRK': 7.6} | [('67DR003', 7.6)] | (29.36, 81.35) | 1445 | 17 m (0.3 real km) at (-5785, -4542) to component 66 |
| 31 | 7 | 7 | {'VIL': 6.8} | [('61DR005', 6.8)] | (28.67, 81.98) | 893 | 133 m (2.5 real km) at (-2852, -400) to component 7 |

0 smaller components (under 2 km) hold 0 km together.

## Highest roads

| altitude (m) | road | component | in the main network | at (lat, lon) |
|---|---|---|---|---|
| 5437 | VIL  Falgaun to Nepal China Border | 60 (15 km) | **NO** | (29.455, 83.353) |
| 5327 | TRK   | 36 (8 km) | **NO** | (29.622, 83.166) |
| 5319 | TRK   | 36 (8 km) | **NO** | (29.621, 83.169) |
| 5314 | VIL   | 41 (18 km) | **NO** | (29.576, 83.274) |
| 5307 | TRK   | 36 (8 km) | **NO** | (29.617, 83.172) |
| 5247 | VIL   | 41 (18 km) | **NO** | (29.580, 83.284) |
| 5225 | VIL   | 41 (18 km) | **NO** | (29.580, 83.291) |
| 5171 | VIL   | 0 (27 km) | **NO** | (29.329, 83.471) |
| 5104 | TRK   | 32 (32 km) | **NO** | (29.245, 83.114) |
| 5007 | VIL   | 76 (23361 km) | yes | (29.284, 84.078) |
| 4997 | TRK   | 43 (29 km) | **NO** | (29.971, 82.539) |
| 4993 | TRK   | 43 (29 km) | **NO** | (29.972, 82.539) |
| 4960 | TRK   | 43 (29 km) | **NO** | (29.975, 82.543) |
| 4931 | TRK   | 43 (29 km) | **NO** | (29.961, 82.534) |
| 4931 | TRK   | 43 (29 km) | **NO** | (29.961, 82.534) |
