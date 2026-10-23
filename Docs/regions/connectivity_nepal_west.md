# Connectivity of the road network: nepal_west

30558 roads, 20180 junctions, **73 components**; the main one holds 26895 of 28283 road km (95.1 %) and 4897 of 4992 km of numbered roads (class NH / SH / MDR, 98.1 %).

## Places that must be one network (anchor = the lowland start)

| place | role | altitude (m) | snapped to | road | component (km) | in the anchor's network | gap to it |
|---|---|---|---|---|---|---|---|
| Nepalgunj (Terai lowland start, 150 m) | anchor | 153 | 6 m | SH  | 72 (26895 km) | yes |  |
| Kohalpur | target | 172 | 4 m | NH NH58 | 72 (26895 km) | yes |  |
| Gulariya | target | 149 | 6 m | SH NH05 | 72 (26895 km) | yes |  |
| Tikapur | target | 159 | 5 m | SH NH62 | 72 (26895 km) | yes |  |
| Dhangadhi | target | 182 | 7 m | NH NH66 | 72 (26895 km) | yes |  |
| Tulsipur | target | 683 | 6 m | SH NH55 | 72 (26895 km) | yes |  |
| Ghorahi | target | 682 | 12 m | ODR 56A018 | 72 (26895 km) | yes |  |
| Butwal | target | 198 | 3 m | NH NH47 | 72 (26895 km) | yes |  |
| Tansen | target | 1113 | 46 m | NH NH47 | 72 (26895 km) | yes |  |
| Beni (lower Kali Gandaki, east edge of the map) | target | 862 | 23 m | ODR F42 | 60 (54 km) | **NO** | 454 game m (8.6 real km) |
| Salyan Khalanga | target | 1365 | 6 m | MDR NH27 | 72 (26895 km) | yes |  |
| Birendranagar (Surkhet, start of the Karnali highway) | target | 708 | 7 m | ODR  | 72 (26895 km) | yes |  |
| Musikot | target | 1452 | 14 m | SH NH55 | 72 (26895 km) | yes |  |
| Rukumkot | target | 1241 | 4 m | VIL 54DR010 | 72 (26895 km) | yes |  |
| Jajarkot | target | 1105 | 9 m | MDR NH57 | 72 (26895 km) | yes |  |
| Dunai (Dolpo) | target | 2124 | 6 m | ODR NH57 | 72 (26895 km) | yes |  |
| Manma (Kalikot, Karnali highway) | target | 1734 | 8 m | SH NH61 | 72 (26895 km) | yes |  |
| Chandannath (Jumla, Karnali highway) | target | 2343 | 7 m | VIL  | 72 (26895 km) | yes |  |
| Gamgadhi (Mugu) | target | 1982 | 15 m | VIL 65DR003 | 56 (13 km) | **NO** | 18 game m (0.3 real km) |
| Simikot (Humla, far north) | target | 2149 | 320 m | TRK  | 43 (39 km) | **NO** | 1803 game m (34.3 real km) |
| Krarang pass (5,340 m, north edge) | target | | no road within the snap distance | | | **NO** | |
| Mangalsen (Achham) | target | 1201 | 13 m | SH NH03 | 72 (26895 km) | yes |  |
| Dipayal | target | 608 | 9 m | ODR NH65 | 72 (26895 km) | yes |  |
| Chainpur (Bajhang) | target | 1268 | 14 m | VIL  | 72 (26895 km) | yes |  |
| Martadi (Bajura) | target | 1571 | 5 m | SH NH63 | 72 (26895 km) | yes |  |

## Numbered roads cut into pieces (every piece with its nearest other piece of the same road, biggest first)

| road | piece km | piece's component km | neighbour piece km | gap (game m) | gap (real km) | at (x, y) | at (lat, lon) | in the OSM data | main-road pieces the chain dropped near the gap (stage: pieces, real km) | why the join pass left it |
|---|---|---|---|---|---|---|---|---|---|---|
| NH66 | 39.3 | 109 | 133.7 | 408 | 7.7 | (-7828, -6971) | (29.798, 80.478) | gap in the data | inside a pad: 16, 0.95 km; trimmed away: 1, 0.33 km; stub under 30 m: 1, 0.16 km; stub (cascade): 2, 0.12 km; loop at one pad: 1, 0.02 km; collapsed to a point: 1, 0.00 km |  |
| NH48 | 5.8 | 9 | 33.5 | 326 | 6.2 | (8036, 3286) | (28.035, 83.562) | joined (our pipeline cut it) | island: 3, 0.70 km; inside a pad: 4, 0.24 km | the link to road 261577 (390 m) would run 152 m off the lie of the land (through a ridge or over a valley); the link to road 261579 (323 m) would run 116 m off the lie of the land (through a ridge or over a valley) |

## Components of 2 km and more (the main one is first)

| component | km | roads | classes (km) | top refs (km) | centre | highest (m) | nearest other road from a free end |
|---|---|---|---|---|---|---|---|
| MAIN 72 | 26895 | 29662 | {'NH': 1168.4, 'SH': 1891.5, 'MDR': 1837.4, 'ODR': 5762.4, 'VIL': 13055.9, 'TRK': 3179.7} | [('NH03', 500.6), ('NH01', 360.9), ('NH09', 344.4)] | (28.03, 81.77) | 3204 | 15 m (0.3 real km) at (-7315, -4074) to component 16 |
| 58 | 109 | 86 | {'NH': 29.5, 'SH': 24.0, 'MDR': 35.4, 'ODR': 4.7, 'VIL': 13.4, 'TRK': 1.6} | [('NH9', 42.8), ('NH66', 39.3), ('75DR009', 4.7)] | (29.89, 80.57) | 1937 | 16 m (0.3 real km) at (-7372, -8124) to component 32 |
| 26 | 74 | 53 | {'VIL': 68.8, 'TRK': 4.8} | [('63DR010', 10.9), ('63DR009', 6.5), ('63DR012', 4.4)] | (29.26, 82.34) | 3908 | 210 m (4.0 real km) at (2702, -3314) to component 37 |
| 52 | 66 | 30 | {'ODR': 3.8, 'VIL': 9.5, 'TRK': 52.3} | [('69DR008', 8.5), ('67DR011', 5.0), ('69DR013', 4.9)] | (29.25, 81.32) | 2367 | 58 m (1.1 real km) at (-3579, -3482) to component 72 |
| 29 | 57 | 32 | {'ODR': 35.5, 'VIL': 13.2, 'TRK': 8.5} | [('F149', 35.5), ('NH09', 0.7)] | (29.12, 81.01) | 1676 | 58 m (1.1 real km) at (-5200, -3490) to component 72 |
| 33 | 55 | 19 | {'VIL': 34.0, 'TRK': 21.2} | [('54DR018', 23.2), ('54DR010', 18.8), ('54DR025', 10.4)] | (28.62, 82.78) | 2434 | 390 m (7.4 real km) at (3895, -125) to component 72 |
| 60 | 54 | 53 | {'ODR': 42.1, 'VIL': 4.0, 'TRK': 7.5} | [('43DR001', 16.8), ('43DR013', 12.8), ('43DR011', 8.3)] | (28.38, 83.50) | 1930 | 87 m (1.7 real km) at (7126, 932) to component 7 |
| 43 | 39 | 43 | {'VIL': 36.7, 'TRK': 2.1} | [('NH58', 26.1)] | (29.82, 81.92) | 2314 | 673 m (12.8 real km) at (298, -6695) to component 72 |
| 16 | 36 | 32 | {'ODR': 24.6, 'VIL': 8.5, 'TRK': 2.5} | [('73DR001', 10.1), ('73DR014', 7.8), ('F176', 6.6)] | (29.32, 80.53) | 1772 | 50 m (1.0 real km) at (-7356, -4045) to component 72 |
| 49 | 34 | 17 | {'ODR': 14.8, 'VIL': 14.2, 'TRK': 5.4} | [('55A011', 12.2), ('55A015', 12.1)] | (28.34, 82.11) | 1729 | 76 m (1.4 real km) at (540, 1254) to component 72 |
| 46 | 34 | 25 | {'ODR': 13.6, 'VIL': 11.6, 'TRK': 8.3} | [('47DR013', 10.2)] | (27.76, 83.41) | 883 | 136 m (2.6 real km) at (7395, 5006) to component 72 |
| 68 | 33 | 29 | {'ODR': 1.4, 'VIL': 22.4, 'TRK': 9.0} | [('46A021', 4.6), ('45A010R', 3.5), ('46A014', 2.5)] | (28.13, 83.39) | 2102 | 45 m (0.9 real km) at (7235, 2846) to component 66 |
| 28 | 32 | 28 | {'TRK': 31.8} | [] | (29.15, 83.16) | 5112 | 738 m (14.0 real km) at (5730, -3751) to component 15 |
| 45 | 30 | 14 | {'TRK': 30.5} | [] | (29.90, 82.54) | 4985 | 2273 m (43.2 real km) at (2706, -6857) to component 56 |
| 1 | 27 | 1 | {'VIL': 27.1} | [] | (29.44, 83.51) | 5180 | 657 m (12.5 real km) at (7693, -5494) to component 42 |
| 44 | 26 | 26 | {'VIL': 11.6, 'TRK': 14.8} | [] | (27.71, 82.40) | 262 | 33 m (0.6 real km) at (1693, 4829) to component 72 |
| 25 | 25 | 20 | {'ODR': 1.3, 'VIL': 23.7, 'TRK': 0.2} | [('53DR025', 24.6), ('53DR030', 0.3)] | (28.34, 82.78) | 1762 | 15 m (0.3 real km) at (3755, 2051) to component 72 |
| 41 | 24 | 14 | {'VIL': 6.4, 'TRK': 17.2} | [('67DR001', 12.3)] | (29.37, 81.24) | 2080 | 134 m (2.5 real km) at (-3695, -4349) to component 72 |
| 3 | 22 | 8 | {'VIL': 21.6, 'TRK': 0.7} | [] | (28.74, 81.86) | 2528 | 106 m (2.0 real km) at (-843, -983) to component 72 |
| 67 | 20 | 12 | {'VIL': 12.7, 'TRK': 7.5} | [('59DR024', 9.2)] | (28.60, 81.95) | 1423 | 38 m (0.7 real km) at (9, -108) to component 72 |
| 66 | 20 | 8 | {'ODR': 6.4, 'VIL': 13.7} | [('46A001', 5.3)] | (28.12, 83.44) | 1674 | 56 m (1.1 real km) at (7125, 3064) to component 72 |
| 65 | 19 | 14 | {'ODR': 12.0, 'VIL': 6.0, 'TRK': 1.3} | [('45A014R', 12.0), ('45A008R', 2.0)] | (28.29, 83.51) | 2271 | 146 m (2.8 real km) at (7601, 1853) to component 72 |
| 48 | 19 | 11 | {'ODR': 3.7, 'VIL': 15.6} | [] | (27.33, 81.49) | 116 | 197 m (3.7 real km) at (-2803, 7200) to component 72 |
| 70 | 19 | 10 | {'ODR': 9.6, 'VIL': 5.3, 'TRK': 4.4} | [] | (28.48, 82.19) | 1973 | 137 m (2.6 real km) at (1113, 716) to component 72 |
| 42 | 18 | 3 | {'VIL': 18.5} | [] | (29.61, 83.35) | 5328 | 657 m (12.5 real km) at (7285, -6010) to component 1 |
| 2 | 18 | 1 | {'VIL': 18.4} | [] | (29.41, 83.33) | 5492 | 771 m (14.6 real km) at (6959, -4976) to component 42 |
| 47 | 15 | 4 | {'VIL': 7.7, 'TRK': 6.9} | [('60DR001', 14.7)] | (29.05, 81.52) | 1938 | 148 m (2.8 real km) at (-2372, -2774) to component 72 |
| 7 | 14 | 4 | {'ODR': 11.6, 'VIL': 1.9, 'TRK': 0.3} | [('43DR001', 11.6)] | (28.48, 83.35) | 1840 | 172 m (3.3 real km) at (6924, 503) to component 20 |
| 54 | 14 | 10 | {'TRK': 13.6} | [] | (28.46, 81.51) | 410 | 354 m (6.7 real km) at (-2361, 956) to component 72 |
| 6 | 13 | 9 | {'VIL': 13.3} | [] | (28.70, 81.97) | 1789 | 119 m (2.3 real km) at (-245, -528) to component 72 |
| 56 | 13 | 9 | {'VIL': 12.4, 'TRK': 0.7} | [('65DR003', 11.8), ('65DR011', 0.5)] | (29.58, 82.12) | 2154 | 84 m (1.6 real km) at (860, -5519) to component 72 |
| 50 | 13 | 8 | {'VIL': 5.8, 'TRK': 6.8} | [] | (28.51, 83.01) | 3071 | 325 m (6.2 real km) at (4939, 544) to component 72 |
| 64 | 12 | 4 | {'ODR': 7.7, 'VIL': 4.5} | [] | (28.39, 82.31) | 1792 | 35 m (0.7 real km) at (1548, 1200) to component 72 |
| 19 | 12 | 10 | {'VIL': 5.4, 'TRK': 6.7} | [] | (27.77, 83.33) | 941 | 160 m (3.0 real km) at (6868, 4786) to component 46 |
| 18 | 12 | 9 | {'TRK': 11.8} | [] | (29.64, 81.09) | 2438 | 347 m (6.6 real km) at (-4757, -5910) to component 72 |
| 20 | 12 | 13 | {'TRK': 11.8} | [] | (28.57, 83.38) | 2479 | 712 m (13.5 real km) at (7165, -167) to component 7 |
| 69 | 12 | 18 | {'TRK': 11.8} | [] | (27.83, 83.43) | 1715 | 134 m (2.6 real km) at (7245, 4450) to component 72 |
| 14 | 12 | 8 | {'ODR': 3.5, 'VIL': 6.5, 'TRK': 1.7} | [] | (28.25, 82.32) | 1719 | 37 m (0.7 real km) at (1718, 2027) to component 72 |
| 57 | 12 | 5 | {'VIL': 11.5} | [] | (29.15, 82.24) | 4464 | 363 m (6.9 real km) at (1255, -3268) to component 26 |
| 38 | 11 | 4 | {'ODR': 3.2, 'VIL': 8.3} | [] | (28.51, 81.99) | 1187 |  |
| 34 | 11 | 3 | {'VIL': 11.3} | [('52DR005', 5.9), ('52A015R', 5.4)] | (28.23, 82.90) | 1614 | 146 m (2.8 real km) at (4711, 2054) to component 72 |
| 61 | 11 | 3 | {'VIL': 11.3} | [] | (29.70, 80.46) | 1692 | 157 m (3.0 real km) at (-7797, -6221) to component 72 |
| 31 | 11 | 3 | {'VIL': 10.0, 'TRK': 1.3} | [('60DR031', 10.0)] | (28.72, 81.72) | 1387 | 321 m (6.1 real km) at (-1280, -606) to component 3 |
| 37 | 11 | 7 | {'VIL': 8.3, 'TRK': 3.0} | [] | (29.12, 82.56) | 2993 | 207 m (3.9 real km) at (2690, -3102) to component 26 |
| 11 | 11 | 9 | {'VIL': 3.6, 'TRK': 7.7} | [('68DR011', 7.7)] | (29.44, 81.23) | 2172 | 27 m (0.5 real km) at (-3798, -4795) to component 62 |
| 21 | 11 | 4 | {'VIL': 9.0, 'TRK': 1.6} | [] | (29.54, 81.01) | 2392 | 223 m (4.2 real km) at (-5108, -5359) to component 72 |
| 17 | 10 | 5 | {'VIL': 2.8, 'TRK': 7.7} | [] | (28.57, 81.44) | 1249 | 122 m (2.3 real km) at (-2707, 217) to component 72 |
| 4 | 10 | 6 | {'ODR': 4.1, 'VIL': 5.7, 'TRK': 0.6} | [('70DR001', 4.1), ('70DR011', 2.5)] | (29.23, 80.85) | 1561 | 53 m (1.0 real km) at (-5823, -3672) to component 72 |
| 39 | 10 | 5 | {'VIL': 10.2} | [('53DR027', 7.7)] | (28.27, 82.78) | 1217 | 34 m (0.6 real km) at (3839, 1977) to component 25 |
| 5 | 10 | 3 | {'VIL': 10.2} | [] | (28.71, 82.16) | 2175 | 65 m (1.2 real km) at (762, -465) to component 72 |
| 71 | 10 | 9 | {'VIL': 8.2, 'TRK': 2.0} | [] | (29.37, 80.47) | 1645 | 292 m (5.5 real km) at (-7924, -4484) to component 72 |
| 22 | 10 | 16 | {'ODR': 8.3, 'VIL': 0.8, 'TRK': 1.0} | [] | (27.72, 83.56) | 910 | 243 m (4.6 real km) at (8013, 5118) to component 72 |
| 27 | 10 | 11 | {'VIL': 9.9} | [('70DR001', 5.2)] | (29.10, 80.68) | 1610 | 185 m (3.5 real km) at (-6703, -2805) to component 72 |
| 40 | 10 | 6 | {'VIL': 4.8, 'TRK': 4.7} | [('52A006R', 1.8)] | (28.13, 82.76) | 1153 | 135 m (2.6 real km) at (4010, 2714) to component 72 |
| 62 | 10 | 10 | {'VIL': 6.7, 'TRK': 2.8} | [('67DR010', 5.9)] | (29.41, 81.29) | 2042 | 27 m (0.5 real km) at (-3772, -4785) to component 11 |
| 12 | 10 | 3 | {'ODR': 2.2, 'VIL': 3.1, 'TRK': 4.2} | [('53DR007', 2.2)] | (28.22, 82.47) | 1624 | 52 m (1.0 real km) at (2559, 2308) to component 72 |
| 55 | 9 | 3 | {'VIL': 7.8, 'TRK': 1.5} | [('52A018R', 7.8)] | (28.15, 83.00) | 1544 | 137 m (2.6 real km) at (5133, 2652) to component 72 |
| 13 | 9 | 9 | {'ODR': 5.8, 'VIL': 2.7, 'TRK': 0.7} | [('46A012R', 2.8)] | (28.34, 83.37) | 2236 | 335 m (6.4 real km) at (6975, 1388) to component 60 |
| 59 | 9 | 11 | {'MDR': 5.8, 'ODR': 1.4, 'VIL': 2.0} | [('NH48', 5.8), ('F131', 1.4)] | (28.05, 83.56) | 724 | 57 m (1.1 real km) at (8116, 3226) to component 30 |
| 36 | 9 | 6 | {'VIL': 8.7, 'TRK': 0.4} | [('52A021R', 6.3)] | (28.08, 82.70) | 1795 | 165 m (3.1 real km) at (3524, 3002) to component 24 |
| 32 | 9 | 7 | {'ODR': 8.7} | [] | (29.98, 80.60) | 2127 | 19 m (0.4 real km) at (-7360, -8139) to component 58 |
| 53 | 9 | 5 | {'VIL': 7.1, 'TRK': 1.4} | [] | (27.90, 82.70) | 1070 | 104 m (2.0 real km) at (3616, 3940) to component 72 |
| 15 | 8 | 5 | {'TRK': 8.4} | [] | (29.40, 83.09) | 4034 | 738 m (14.0 real km) at (5741, -4489) to component 28 |
| 24 | 8 | 3 | {'VIL': 8.3} | [('52A013R', 8.3)] | (28.05, 82.70) | 726 | 78 m (1.5 real km) at (3389, 3136) to component 72 |
| 9 | 8 | 2 | {'VIL': 2.7, 'TRK': 5.5} | [('NH65', 5.5)] | (29.46, 81.01) | 1829 | 22 m (0.4 real km) at (-4971, -5099) to component 72 |
| 51 | 8 | 10 | {'VIL': 6.6, 'TRK': 1.6} | [('61DR015', 2.3)] | (28.85, 82.29) | 1653 | 229 m (4.3 real km) at (1453, -1345) to component 72 |
| 35 | 8 | 4 | {'VIL': 7.6, 'TRK': 0.5} | [('52DR019', 7.6)] | (28.03, 82.83) | 1593 | 36 m (0.7 real km) at (4174, 3196) to component 72 |
| 23 | 8 | 7 | {'VIL': 8.0} | [('53DR001', 8.0)] | (28.43, 82.44) | 1720 | 80 m (1.5 real km) at (2138, 973) to component 72 |
| 0 | 8 | 3 | {'ODR': 7.9} | [] | (28.54, 81.87) | 2022 | 278 m (5.3 real km) at (-684, 255) to component 67 |
| 10 | 8 | 1 | {'TRK': 7.9} | [] | (29.42, 81.31) | 2142 | 50 m (0.9 real km) at (-3549, -4667) to component 62 |
| 63 | 8 | 11 | {'VIL': 7.5, 'TRK': 0.2} | [] | (28.07, 82.61) | 1290 | 117 m (2.2 real km) at (3206, 3184) to component 72 |
| 8 | 8 | 1 | {'VIL': 7.7} | [] | (29.35, 82.04) | 3548 | 128 m (2.4 real km) at (172, -4372) to component 72 |

1 smaller components (under 2 km) hold 0 km together.

## Highest roads

| altitude (m) | road | component | in the main network | at (lat, lon) |
|---|---|---|---|---|
| 5492 | VIL  Falgaun to Nepal China Border | 2 (18 km) | **NO** | (29.455, 83.353) |
| 5328 | VIL   | 42 (18 km) | **NO** | (29.576, 83.274) |
| 5242 | VIL   | 42 (18 km) | **NO** | (29.581, 83.289) |
| 5227 | VIL   | 42 (18 km) | **NO** | (29.581, 83.291) |
| 5180 | VIL   | 1 (27 km) | **NO** | (29.329, 83.471) |
| 5112 | TRK   | 28 (32 km) | **NO** | (29.245, 83.114) |
| 4985 | TRK   | 45 (30 km) | **NO** | (29.972, 82.539) |
| 4984 | TRK   | 45 (30 km) | **NO** | (29.972, 82.539) |
| 4971 | TRK   | 45 (30 km) | **NO** | (29.975, 82.543) |
| 4909 | TRK   | 45 (30 km) | **NO** | (29.961, 82.534) |
| 4909 | TRK   | 45 (30 km) | **NO** | (29.961, 82.534) |
| 4888 | TRK   | 45 (30 km) | **NO** | (29.957, 82.533) |
| 4638 | TRK   | 28 (32 km) | **NO** | (29.206, 83.138) |
| 4601 | TRK   | 28 (32 km) | **NO** | (29.203, 83.139) |
| 4531 | TRK   | 28 (32 km) | **NO** | (29.198, 83.144) |
