# Connectivity of the road network: uttarakhand

29523 roads, 20152 junctions, **89 components**; the main one holds 30543 of 32072 road km (95.2 %) and 8023 of 8031 km of numbered roads (class NH / SH / MDR, 99.9 %).

## Numbered roads cut into pieces (every piece with its nearest other piece of the same road, biggest first)

| road | piece km | piece's component km | neighbour piece km | gap (game m) | gap (real km) | at (x, y) | at (lat, lon) | in the OSM data | main-road pieces the chain dropped near the gap (stage: pieces, real km) | why the join pass left it |
|---|---|---|---|---|---|---|---|---|---|---|
| NH707 | 60.8 | 30543 | 8.0 | 123 | 2.3 | (-8124, -4523) | (30.727, 77.700) | gap in the data | trimmed away: 1, 0.26 km; inside a pad: 1, 0.10 km; stub under 30 m: 1, 0.08 km |  |
| NH707 | 8.0 | 9 | 0.0 | - | - |  |  |  |  |  |

## Components of 2 km and more (the main one is first)

| component | km | roads | classes (km) | top refs (km) | centre | highest (m) | nearest other road from a free end |
|---|---|---|---|---|---|---|---|
| MAIN 87 | 30543 | 28708 | {'NH': 3224.8, 'SH': 2817.7, 'MDR': 1980.6, 'ODR': 7429.6, 'VIL': 12393.0, 'TRK': 2697.1} | [('NH9', 489.3), ('NH7', 333.0), ('NH34', 313.2)] | (29.46, 78.98) | 5583 | 11 m (0.2 real km) at (-7969, -6880) to component 39 |
| 9 | 162 | 86 | {'ODR': 109.8, 'VIL': 46.3, 'TRK': 6.2} | [] | (30.16, 79.05) | 2269 | 19 m (0.4 real km) at (-1897, -960) to component 87 |
| 38 | 49 | 25 | {'ODR': 11.0, 'VIL': 32.5, 'TRK': 5.4} | [] | (30.42, 78.94) | 1820 | 24 m (0.5 real km) at (-2038, -2559) to component 87 |
| 25 | 49 | 38 | {'ODR': 24.7, 'VIL': 22.0, 'TRK': 1.9} | [('73DR001', 11.7), ('F176', 8.7), ('73DR014', 4.3)] | (29.31, 80.52) | 1760 | 50 m (1.0 real km) at (6437, 3817) to component 87 |
| 48 | 46 | 23 | {'ODR': 17.5, 'VIL': 25.7, 'TRK': 2.5} | [] | (30.60, 78.05) | 1821 | 21 m (0.4 real km) at (-6527, -4033) to component 87 |
| 66 | 40 | 11 | {'VIL': 29.7, 'TRK': 10.2} | [] | (31.30, 78.62) | 5075 | 1112 m (21.1 real km) at (-3094, -7417) to component 87 |
| 20 | 36 | 16 | {'ODR': 19.9, 'VIL': 14.1, 'TRK': 2.4} | [] | (30.35, 78.21) | 1946 | 40 m (0.8 real km) at (-5729, -2111) to component 87 |
| 58 | 34 | 17 | {'ODR': 21.9, 'VIL': 10.8, 'TRK': 1.7} | [] | (30.44, 78.78) | 2030 | 139 m (2.6 real km) at (-2431, -2791) to component 87 |
| 21 | 33 | 27 | {'ODR': 20.9, 'VIL': 10.3, 'TRK': 2.1} | [] | (30.00, 79.94) | 1843 | 88 m (1.7 real km) at (3620, -168) to component 87 |
| 16 | 33 | 35 | {'VIL': 23.4, 'TRK': 9.2} | [] | (30.27, 79.50) | 2345 | 79 m (1.5 real km) at (451, -1929) to component 19 |
| 11 | 30 | 3 | {'VIL': 30.4} | [] | (30.72, 80.30) | 5070 | 686 m (13.0 real km) at (4819, -4236) to component 15 |
| 35 | 28 | 20 | {'TRK': 28.2} | [] | (30.17, 80.58) | 3269 | 147 m (2.8 real km) at (6643, -672) to component 87 |
| 67 | 27 | 22 | {'VIL': 19.0, 'TRK': 7.9} | [('68DR004', 12.2), ('68DR002', 9.5), ('68DR003', 0.8)] | (29.58, 80.85) | 1467 | 139 m (2.6 real km) at (8067, 2598) to component 87 |
| 41 | 25 | 16 | {'ODR': 4.2, 'VIL': 18.0, 'TRK': 2.6} | [] | (30.32, 78.94) | 1793 | 74 m (1.4 real km) at (-1767, -2150) to component 87 |
| 88 | 24 | 23 | {'VIL': 22.0, 'TRK': 1.5} | [] | (30.38, 79.47) | 1850 | 230 m (4.4 real km) at (658, -2466) to component 87 |
| 10 | 23 | 2 | {'ODR': 17.8, 'VIL': 5.6} | [] | (29.57, 79.48) | 2081 | 54 m (1.0 real km) at (985, 2555) to component 87 |
| 80 | 22 | 14 | {'ODR': 11.1, 'VIL': 9.5, 'TRK': 1.9} | [] | (30.27, 78.85) | 1303 | 27 m (0.5 real km) at (-2420, -2040) to component 85 |
| 69 | 21 | 14 | {'VIL': 15.6, 'TRK': 5.7} | [] | (30.48, 79.04) | 1669 | 111 m (2.1 real km) at (-1257, -2868) to component 87 |
| 79 | 20 | 4 | {'VIL': 20.5} | [] | (30.13, 78.56) | 1346 | 27 m (0.5 real km) at (-3706, -908) to component 87 |
| 85 | 20 | 13 | {'ODR': 8.5, 'VIL': 10.5, 'TRK': 1.4} | [] | (30.30, 78.85) | 1659 | 42 m (0.8 real km) at (-2502, -2209) to component 78 |
| 51 | 20 | 6 | {'ODR': 6.1, 'VIL': 11.8, 'TRK': 2.3} | [('70DR005', 6.1), ('70DR015', 2.6)] | (29.35, 80.88) | 1813 | 252 m (4.8 real km) at (7767, 3555) to component 87 |
| 5 | 19 | 1 | {'VIL': 19.4} | [] | (30.83, 79.83) | 4478 | 200 m (3.8 real km) at (2795, -4738) to component 87 |
| 0 | 19 | 1 | {'ODR': 19.3} | [] | (30.95, 79.97) | 4958 | 130 m (2.5 real km) at (3249, -6091) to component 8 |
| 59 | 19 | 15 | {'ODR': 8.8, 'VIL': 9.8, 'TRK': 0.3} | [] | (29.46, 79.36) | 2137 | 76 m (1.4 real km) at (467, 2910) to component 87 |
| 34 | 19 | 23 | {'ODR': 8.7, 'VIL': 6.4, 'TRK': 3.5} | [] | (30.23, 78.26) | 1291 | 238 m (4.5 real km) at (-5177, -1817) to component 20 |
| 28 | 18 | 6 | {'ODR': 17.3, 'VIL': 0.8, 'TRK': 0.3} | [] | (30.03, 80.04) | 2228 | 162 m (3.1 real km) at (3751, -362) to component 73 |
| 70 | 18 | 8 | {'VIL': 17.5} | [] | (30.57, 78.81) | 2586 | 355 m (6.7 real km) at (-2744, -3391) to component 58 |
| 18 | 17 | 2 | {'VIL': 10.1, 'TRK': 6.9} | [] | (30.55, 80.57) | 5091 | 454 m (8.6 real km) at (6676, -3138) to component 7 |
| 40 | 17 | 7 | {'ODR': 13.7, 'VIL': 3.0} | [] | (29.73, 78.86) | 1109 | 78 m (1.5 real km) at (-2264, 1167) to component 87 |
| 46 | 16 | 7 | {'VIL': 16.0} | [] | (31.26, 77.92) | 2722 | 81 m (1.5 real km) at (-7152, -7663) to component 87 |
| 54 | 16 | 9 | {'ODR': 8.9, 'VIL': 5.1, 'TRK': 1.6} | [('73DR001', 7.8)] | (29.34, 80.40) | 1048 | 173 m (3.3 real km) at (5820, 3612) to component 25 |
| 39 | 15 | 9 | {'ODR': 4.9, 'VIL': 10.1} | [] | (31.14, 77.72) | 2309 | 33 m (0.6 real km) at (-8091, -7035) to component 87 |
| 84 | 15 | 10 | {'VIL': 8.4, 'TRK': 6.3} | [] | (30.26, 79.07) | 1753 | 41 m (0.8 real km) at (-1089, -1966) to component 87 |
| 27 | 15 | 5 | {'VIL': 14.1, 'TRK': 0.4} | [] | (31.08, 78.26) | 2552 | 122 m (2.3 real km) at (-5572, -6467) to component 68 |
| 78 | 14 | 6 | {'VIL': 13.0, 'TRK': 1.2} | [] | (30.29, 78.80) | 1941 | 54 m (1.0 real km) at (-2521, -2259) to component 85 |
| 24 | 14 | 11 | {'ODR': 7.1, 'VIL': 6.9, 'TRK': 0.2} | [] | (30.43, 79.36) | 1885 | 31 m (0.6 real km) at (269, -2702) to component 87 |
| 47 | 14 | 8 | {'ODR': 2.8, 'VIL': 11.5} | [('74DR005', 1.9)] | (29.34, 80.33) | 1348 | 172 m (3.3 real km) at (5328, 3385) to component 87 |
| 30 | 14 | 11 | {'ODR': 4.7, 'VIL': 8.7, 'TRK': 0.4} | [('74DR013', 4.7)] | (29.53, 80.56) | 1844 | 184 m (3.5 real km) at (6569, 2493) to component 87 |
| 57 | 14 | 3 | {'ODR': 13.7} | [] | (30.67, 78.37) | 1525 | 236 m (4.5 real km) at (-4630, -4119) to component 87 |
| 63 | 14 | 13 | {'VIL': 12.3, 'TRK': 1.4} | [] | (30.92, 77.72) | 1836 | 35 m (0.7 real km) at (-8102, -5624) to component 87 |
| 1 | 13 | 1 | {'ODR': 13.4} | [] | (29.33, 80.24) | 1668 | 48 m (0.9 real km) at (4529, 3473) to component 87 |
| 55 | 13 | 8 | {'VIL': 13.4} | [] | (31.13, 78.23) | 2302 | 16 m (0.3 real km) at (-5655, -6628) to component 68 |
| 45 | 13 | 5 | {'VIL': 13.3} | [] | (29.81, 80.19) | 1850 | 105 m (2.0 real km) at (4444, 736) to component 87 |
| 60 | 13 | 6 | {'ODR': 12.3, 'TRK': 0.8} | [] | (31.27, 77.98) | 2753 | 58 m (1.1 real km) at (-6928, -7542) to component 46 |
| 53 | 13 | 9 | {'ODR': 11.9, 'VIL': 0.9} | [] | (30.74, 78.17) | 2104 | 48 m (0.9 real km) at (-5710, -4612) to component 74 |
| 4 | 13 | 1 | {'VIL': 12.7} | [] | (29.94, 79.77) | 1463 | 14 m (0.3 real km) at (2604, 243) to component 87 |
| 81 | 13 | 10 | {'VIL': 12.3, 'TRK': 0.2} | [] | (29.38, 80.48) | 1580 | 147 m (2.8 real km) at (6096, 3148) to component 87 |
| 49 | 12 | 10 | {'VIL': 12.2} | [] | (30.46, 79.09) | 1316 | 13 m (0.3 real km) at (-1128, -2870) to component 87 |
| 3 | 12 | 3 | {'ODR': 12.1} | [] | (29.75, 79.90) | 1582 | 121 m (2.3 real km) at (3222, 1153) to component 87 |
| 33 | 12 | 6 | {'VIL': 11.6} | [] | (29.73, 80.35) | 1085 | 13 m (0.3 real km) at (5459, 1444) to component 87 |
| 8 | 12 | 1 | {'VIL': 11.5} | [] | (30.97, 79.90) | 5117 | 146 m (2.8 real km) at (3079, -6041) to component 0 |
| 82 | 11 | 11 | {'VIL': 6.0, 'TRK': 5.2} | [] | (30.21, 79.47) | 2054 | 106 m (2.0 real km) at (760, -1663) to component 16 |
| 15 | 11 | 4 | {'VIL': 11.0} | [] | (30.75, 80.12) | 4692 | 20 m (0.4 real km) at (4074, -4576) to component 87 |
| 42 | 11 | 3 | {'VIL': 10.9} | [] | (30.36, 79.34) | 1770 | 40 m (0.8 real km) at (126, -2395) to component 87 |
| 12 | 11 | 6 | {'ODR': 4.1, 'VIL': 5.9, 'TRK': 0.6} | [('70DR001', 4.1), ('70DR011', 2.5)] | (29.24, 80.85) | 1592 | 61 m (1.2 real km) at (7960, 4185) to component 87 |
| 83 | 11 | 3 | {'VIL': 10.6} | [] | (30.79, 77.80) | 2002 | 25 m (0.5 real km) at (-7474, -4840) to component 87 |
| 43 | 10 | 3 | {'VIL': 10.4} | [] | (30.81, 77.94) | 2817 | 146 m (2.8 real km) at (-6851, -5106) to component 87 |
| 19 | 10 | 2 | {'VIL': 8.0, 'TRK': 2.2} | [] | (30.30, 79.41) | 2116 | 46 m (0.9 real km) at (558, -1941) to component 16 |
| 23 | 10 | 5 | {'VIL': 8.2, 'TRK': 1.9} | [] | (29.46, 80.32) | 1182 | 150 m (2.8 real km) at (5115, 2945) to component 87 |
| 14 | 10 | 3 | {'VIL': 10.1} | [] | (30.65, 78.06) | 1617 | 17 m (0.3 real km) at (-6418, -3972) to component 48 |
| 52 | 10 | 6 | {'VIL': 5.2, 'TRK': 4.7} | [] | (30.72, 77.93) | 2318 | 31 m (0.6 real km) at (-7082, -4491) to component 87 |
| 32 | 10 | 3 | {'ODR': 9.9} | [] | (30.17, 79.62) | 2435 | 135 m (2.6 real km) at (1620, -1047) to component 87 |
| 56 | 10 | 5 | {'VIL': 9.7} | [] | (29.17, 80.15) | 1386 | 86 m (1.6 real km) at (4135, 4602) to component 87 |
| 37 | 10 | 14 | {'VIL': 8.3, 'TRK': 1.2} | [] | (30.14, 78.11) | 452 | 132 m (2.5 real km) at (-6011, -990) to component 87 |
| 64 | 9 | 6 | {'VIL': 9.5} | [] | (30.78, 78.40) | 1938 | 20 m (0.4 real km) at (-4516, -4613) to component 87 |
| 72 | 9 | 5 | {'VIL': 4.1, 'TRK': 5.3} | [] | (30.57, 79.12) | 1940 | 29 m (0.6 real km) at (-1040, -3458) to component 87 |
| 22 | 9 | 9 | {'ODR': 5.4, 'VIL': 2.4, 'TRK': 1.6} | [('73DR009', 7.1)] | (29.28, 80.67) | 1544 | 191 m (3.6 real km) at (6989, 3936) to component 87 |
| 62 | 9 | 11 | {'VIL': 9.3} | [] | (29.31, 79.46) | 1090 | 40 m (0.8 real km) at (695, 3721) to component 87 |
| 36 | 9 | 3 | {'VIL': 8.2, 'TRK': 1.0} | [] | (29.99, 80.19) | 2297 | 115 m (2.2 real km) at (4471, -319) to component 87 |
| 44 | 9 | 3 | {'VIL': 9.1} | [] | (31.20, 77.80) | 2213 | 57 m (1.1 real km) at (-7751, -7219) to component 87 |
| 61 | 9 | 4 | {'VIL': 6.4, 'TRK': 2.7} | [] | (30.13, 79.35) | 1586 | 205 m (3.9 real km) at (185, -1059) to component 87 |
| 74 | 9 | 5 | {'ODR': 5.8, 'VIL': 3.2} | [] | (30.73, 78.15) | 1616 | 16 m (0.3 real km) at (-5941, -4596) to component 53 |
| 50 | 9 | 3 | {'VIL': 9.0} | [] | (29.43, 80.40) | 1490 | 52 m (1.0 real km) at (5637, 2986) to component 87 |
| 75 | 9 | 6 | {'ODR': 8.1, 'TRK': 0.9} | [] | (30.01, 79.89) | 1739 | 16 m (0.3 real km) at (3093, -253) to component 21 |
| 68 | 9 | 6 | {'VIL': 7.1, 'TRK': 1.8} | [] | (31.08, 78.17) | 2089 | 48 m (0.9 real km) at (-5632, -6586) to component 55 |
| 76 | 9 | 3 | {'ODR': 8.7} | [] | (29.72, 80.17) | 1323 | 22 m (0.4 real km) at (4520, 1332) to component 87 |
| 86 | 9 | 7 | {'NH': 8.0, 'VIL': 0.6} | [('NH707', 8.0)] | (30.69, 77.71) | 1791 | 330 m (6.3 real km) at (-8055, -4196) to component 87 |
| 73 | 9 | 5 | {'ODR': 8.6} | [] | (30.01, 80.08) | 1698 | 29 m (0.5 real km) at (3994, -207) to component 87 |
| 7 | 9 | 1 | {'VIL': 8.6} | [] | (30.49, 80.71) | 5064 | 455 m (8.6 real km) at (7081, -2931) to component 18 |
| 2 | 8 | 1 | {'ODR': 8.2} | [] | (31.12, 77.79) | 2408 | 45 m (0.9 real km) at (-7694, -6910) to component 87 |
| 31 | 8 | 5 | {'VIL': 8.2} | [] | (30.41, 79.15) | 2093 | 11 m (0.2 real km) at (-774, -2507) to component 87 |
| 13 | 8 | 3 | {'ODR': 1.6, 'VIL': 6.6} | [] | (30.16, 79.39) | 1610 | 141 m (2.7 real km) at (450, -1332) to component 71 |
| 71 | 8 | 4 | {'VIL': 8.1} | [] | (30.21, 79.36) | 1818 | 141 m (2.7 real km) at (351, -1433) to component 13 |
| 26 | 8 | 3 | {'VIL': 5.7, 'TRK': 2.3} | [] | (30.09, 79.54) | 2217 | 66 m (1.3 real km) at (1197, -667) to component 87 |
| 65 | 8 | 5 | {'VIL': 7.9} | [] | (30.09, 79.50) | 1660 | 18 m (0.3 real km) at (951, -798) to component 87 |
| 6 | 8 | 1 | {'VIL': 7.8} | [] | (29.46, 80.25) | 1034 | 98 m (1.9 real km) at (4893, 2885) to component 87 |
| 77 | 8 | 4 | {'VIL': 5.5, 'TRK': 2.2} | [] | (29.60, 80.51) | 1421 | 51 m (1.0 real km) at (6040, 2053) to component 87 |
| 29 | 7 | 13 | {'VIL': 6.1, 'TRK': 0.9} | [] | (29.35, 78.94) | 287 | 129 m (2.5 real km) at (-1818, 3541) to component 87 |

1 smaller components (under 2 km) hold 0 km together.

## Highest roads

| altitude (m) | road | component | in the main network | at (lat, lon) |
|---|---|---|---|---|
| 5583 | MDR  Mana Pass Road | 87 (30543 km) | yes | (31.069, 79.414) |
| 5495 | ODR  Mana Pass road | 87 (30543 km) | yes | (31.075, 79.421) |
| 5403 | MDR  Mana Pass Road | 87 (30543 km) | yes | (31.047, 79.399) |
| 5357 | MDR  Mana Pass Road | 87 (30543 km) | yes | (31.041, 79.394) |
| 5328 | MDR  Mana Pass Road | 87 (30543 km) | yes | (31.039, 79.391) |
| 5291 | MDR  Mana Pass Road | 87 (30543 km) | yes | (31.035, 79.386) |
| 5117 | VIL  Niti Highway | 8 (12 km) | **NO** | (30.945, 79.875) |
| 5100 | MDR  Mana Pass Road | 87 (30543 km) | yes | (31.010, 79.377) |
| 5091 | TRK   | 18 (17 km) | **NO** | (30.489, 80.615) |
| 5075 | TRK   | 66 (40 km) | **NO** | (31.341, 78.746) |
| 5070 | VIL   | 11 (30 km) | **NO** | (30.678, 80.249) |
| 5064 | VIL  Karnali valley road | 7 (9 km) | **NO** | (30.454, 80.695) |
| 5062 | TRK   | 87 (30543 km) | yes | (31.346, 79.207) |
| 5057 | MDR  Mana Pass Road | 87 (30543 km) | yes | (31.005, 79.377) |
| 5018 | MDR  Mana Pass Road | 87 (30543 km) | yes | (30.999, 79.379) |
