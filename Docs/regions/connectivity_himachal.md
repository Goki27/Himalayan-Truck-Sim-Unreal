# Connectivity of the road network: himachal

26380 roads, 18264 junctions, **95 components**; the main one holds 25967 of 27964 road km (92.9 %) and 7187 of 7302 km of numbered roads (class NH / SH / MDR, 98.4 %).

## Places that must be one network (anchor = the lowland start)

| place | role | altitude (m) | snapped to | road | component (km) | in the anchor's network | gap to it |
|---|---|---|---|---|---|---|---|
| Chandigarh (lowland start) | anchor | 347 | 10 m | MDR  | 93 (25967 km) | yes |  |
| Kalka | target | 695 | 2 m | ODR  | 93 (25967 km) | yes |  |
| Shimla | target | 2123 | 3 m | VIL  | 93 (25967 km) | yes |  |
| Rampur Bushahr | target | 1025 | 13 m | NH NH5 | 93 (25967 km) | yes |  |
| Sangla (Kinnaur) | target | 2621 | 9 m | TRK  | 93 (25967 km) | yes |  |
| Kalpa (Kinnaur) | target | 2744 | 10 m | ODR  | 93 (25967 km) | yes |  |
| Chitkul (last village of Baspa valley) | target | 3398 | 7 m | MDR  | 93 (25967 km) | yes |  |
| Nako | target | 3526 | 14 m | NH NH505 | 93 (25967 km) | yes |  |
| Tabo (Spiti) | target | 3293 | 4 m | VIL  | 93 (25967 km) | yes |  |
| Kaza (Spiti) | target | 3650 | 9 m | VIL  | 93 (25967 km) | yes |  |
| Komic (highest village, Spiti) | target | 4502 | 18 m | VIL  | 87 (39 km) | **NO** | 183 game m (3.5 real km) |
| Kibber (Spiti) | target | 4111 | 9 m | TRK  | 93 (25967 km) | yes |  |
| Kunzum La (4,551 m) | target | 4455 | 10 m | NH NH505 | 93 (25967 km) | yes |  |
| Losar (Spiti, north of Kunzum La) | target | 4076 | 1 m | NH NH505 | 93 (25967 km) | yes |  |
| Mandi | target | 783 | 5 m | NH NH3 | 93 (25967 km) | yes |  |
| Kullu | target | 1233 | 10 m | MDR MDR 29 | 93 (25967 km) | yes |  |
| Manali | target | 1909 | 16 m | ODR  | 93 (25967 km) | yes |  |
| Rohtang Pass (3,977 m) | target | 3252 | 131 m | NH NH505 | 93 (25967 km) | yes |  |
| Atal Tunnel south portal | target | 2984 | 0 m | NH NH3 | 93 (25967 km) | yes |  |
| Keylong (Lahaul) | target | 3127 | 4 m | NH NH3 | 93 (25967 km) | yes |  |
| Baralacha La (4,928 m) | target | 4803 | 2 m | NH NH3 | 93 (25967 km) | yes |  |
| Sarchu (end of the Manali-Leh road in this map) | target | 4302 | 2 m | NH NH3 | 93 (25967 km) | yes |  |
| Dharamshala | target | 1317 | 3 m | SH NH503 | 93 (25967 km) | yes |  |
| Chamba | target | 931 | 7 m | ODR  | 93 (25967 km) | yes |  |
| Dalhousie | target | 2113 | 7 m | MDR MDR49 | 93 (25967 km) | yes |  |
| Uttarkashi | target | 1190 | 4 m | VIL  | 93 (25967 km) | yes |  |
| Harsil | target | 2557 | 14 m | NH NH34 | 93 (25967 km) | yes |  |
| Gangotri (3,300 m) | target | 3095 | 2 m | VIL  | 93 (25967 km) | yes |  |
| Yamunotri (3,291 m) | target | 2402 | 262 m | NH NH134 | 93 (25967 km) | yes |  |

## Numbered roads cut into pieces (every piece with its nearest other piece of the same road, biggest first)

| road | piece km | piece's component km | neighbour piece km | gap (game m) | gap (real km) | at (x, y) | at (lat, lon) | in the OSM data | main-road pieces the chain dropped near the gap (stage: pieces, real km) | why the join pass left it |
|---|---|---|---|---|---|---|---|---|---|---|

## Components of 2 km and more (the main one is first)

| component | km | roads | classes (km) | top refs (km) | centre | highest (m) | nearest other road from a free end |
|---|---|---|---|---|---|---|---|
| MAIN 93 | 25967 | 25398 | {'NH': 2976.8, 'SH': 1772.0, 'MDR': 2438.5, 'ODR': 6350.4, 'VIL': 10682.2, 'TRK': 1747.0} | [('NH3', 471.3), ('NH5', 403.9), ('NH505', 226.7)] | (31.32, 76.64) | 5080 | 12 m (0.2 real km) at (337, 3991) to component 20 |
| 68 | 537 | 164 | {'MDR': 64.9, 'ODR': 281.7, 'VIL': 118.0, 'TRK': 72.4} | [] | (32.93, 78.61) | 5505 | 148 m (2.8 real km) at (5007, -5281) to component 53 |
| 66 | 77 | 47 | {'VIL': 55.6, 'TRK': 21.6} | [] | (33.06, 75.88) | 2351 | 242 m (4.6 real km) at (-8125, -7333) to component 54 |
| 94 | 54 | 38 | {'ODR': 44.2, 'VIL': 7.3, 'TRK': 2.6} | [] | (33.12, 77.19) | 4582 | 186 m (3.5 real km) at (-554, -6280) to component 93 |
| 56 | 39 | 27 | {'ODR': 22.5, 'VIL': 16.8} | [('Ghatasani Barot Road', 8.4)] | (32.05, 76.82) | 2663 | 263 m (5.0 real km) at (-2211, -774) to component 93 |
| 87 | 39 | 20 | {'ODR': 10.0, 'VIL': 19.2, 'TRK': 9.5} | [] | (32.25, 78.09) | 4697 | 81 m (1.5 real km) at (3704, -2121) to component 93 |
| 82 | 37 | 19 | {'VIL': 32.6, 'TRK': 4.6} | [] | (30.63, 77.59) | 1726 | 70 m (1.3 real km) at (1193, 7380) to component 93 |
| 53 | 31 | 13 | {'TRK': 31.1} | [] | (32.81, 78.31) | 4602 | 207 m (3.9 real km) at (4602, -6290) to component 68 |
| 75 | 28 | 23 | {'ODR': 27.6} | [] | (31.29, 77.34) | 1532 | 15 m (0.3 real km) at (113, 3022) to component 93 |
| 83 | 27 | 10 | {'VIL': 27.3, 'TRK': 0.2} | [] | (32.64, 76.11) | 1821 | 31 m (0.6 real km) at (-6146, -4318) to component 93 |
| 41 | 27 | 20 | {'ODR': 7.1, 'VIL': 19.8} | [] | (30.64, 77.83) | 1667 | 36 m (0.7 real km) at (2483, 7035) to component 93 |
| 25 | 27 | 9 | {'VIL': 24.7, 'TRK': 2.2} | [] | (32.71, 75.99) | 2203 | 26 m (0.5 real km) at (-6544, -5096) to component 93 |
| 73 | 26 | 24 | {'ODR': 6.3, 'VIL': 12.9, 'TRK': 6.4} | [] | (30.95, 77.35) | 1868 | 40 m (0.8 real km) at (-88, 5107) to component 93 |
| 13 | 25 | 7 | {'ODR': 23.8, 'VIL': 0.6, 'TRK': 0.5} | [] | (31.48, 77.78) | 2115 | 42 m (0.8 real km) at (2126, 1933) to component 93 |
| 59 | 25 | 19 | {'ODR': 10.1, 'VIL': 14.6} | [] | (30.80, 77.64) | 1806 | 13 m (0.2 real km) at (971, 5888) to component 77 |
| 89 | 25 | 17 | {'ODR': 15.0, 'VIL': 9.6} | [] | (30.69, 77.74) | 1545 | 12 m (0.2 real km) at (1774, 6342) to component 93 |
| 5 | 24 | 4 | {'VIL': 23.7} | [] | (30.79, 77.56) | 2408 | 69 m (1.3 real km) at (1281, 6094) to component 59 |
| 2 | 24 | 1 | {'VIL': 23.6} | [] | (32.63, 75.96) | 1799 | 113 m (2.1 real km) at (-6813, -4504) to component 93 |
| 54 | 23 | 12 | {'NH': 19.8, 'VIL': 2.8, 'TRK': 0.8} | [('NH244', 19.8)] | (33.17, 75.78) | 1219 | 242 m (4.6 real km) at (-8083, -7571) to component 66 |
| 91 | 23 | 22 | {'ODR': 1.2, 'VIL': 16.3, 'TRK': 5.8} | [] | (31.89, 76.95) | 1909 | 177 m (3.4 real km) at (-1921, -73) to component 93 |
| 88 | 21 | 10 | {'VIL': 19.3, 'TRK': 1.2} | [] | (30.72, 77.55) | 2220 | 22 m (0.4 real km) at (802, 6615) to component 93 |
| 81 | 20 | 15 | {'VIL': 20.4} | [] | (32.46, 76.62) | 2577 | 51 m (1.0 real km) at (-3994, -3442) to component 93 |
| 42 | 20 | 21 | {'ODR': 16.8, 'VIL': 2.8, 'TRK': 0.6} | [] | (31.77, 77.33) | 1920 | 233 m (4.4 real km) at (-468, 542) to component 93 |
| 84 | 20 | 15 | {'VIL': 15.9, 'TRK': 4.4} | [] | (31.16, 77.60) | 2796 | 11 m (0.2 real km) at (1403, 4200) to component 93 |
| 76 | 20 | 11 | {'VIL': 19.8} | [] | (32.48, 76.49) | 2547 | 18 m (0.4 real km) at (-4095, -3496) to component 93 |
| 60 | 19 | 13 | {'VIL': 15.8, 'TRK': 2.8} | [] | (31.07, 78.19) | 2122 | 23 m (0.4 real km) at (4458, 4491) to component 58 |
| 65 | 19 | 20 | {'SH': 13.2, 'VIL': 4.8, 'TRK': 0.6} | [('S302', 13.2)] | (31.80, 78.80) | 3232 | 124 m (2.4 real km) at (6933, 220) to component 93 |
| 45 | 18 | 12 | {'ODR': 12.6, 'VIL': 5.4} | [] | (30.86, 78.21) | 1940 | 11 m (0.2 real km) at (4402, 5985) to component 93 |
| 51 | 17 | 17 | {'VIL': 13.3, 'TRK': 3.6} | [] | (30.98, 77.69) | 2306 | 127 m (2.4 real km) at (1601, 5243) to component 27 |
| 90 | 16 | 5 | {'MDR': 16.3} | [] | (32.37, 78.86) | 5419 |  |
| 1 | 16 | 3 | {'ODR': 16.0} | [] | (32.55, 78.96) | 5015 | 531 m (10.1 real km) at (8123, -4333) to component 68 |
| 36 | 16 | 12 | {'VIL': 15.8} | [] | (31.62, 78.41) | 2710 | 43 m (0.8 real km) at (5157, 1517) to component 93 |
| 31 | 16 | 5 | {'VIL': 15.7} | [] | (31.37, 78.81) | 5243 | 147 m (2.8 real km) at (7097, 2975) to component 93 |
| 39 | 16 | 4 | {'VIL': 11.3, 'TRK': 4.3} | [] | (31.32, 77.30) | 2062 | 49 m (0.9 real km) at (-399, 2943) to component 93 |
| 46 | 15 | 9 | {'VIL': 15.5} | [] | (31.26, 77.92) | 2728 | 59 m (1.1 real km) at (2694, 3394) to component 93 |
| 50 | 15 | 6 | {'ODR': 10.3, 'VIL': 5.0} | [] | (31.59, 78.03) | 2570 | 24 m (0.4 real km) at (3308, 1745) to component 93 |
| 47 | 14 | 7 | {'VIL': 14.4} | [] | (31.46, 77.60) | 2272 | 79 m (1.5 real km) at (1265, 2433) to component 93 |
| 71 | 14 | 7 | {'ODR': 6.0, 'VIL': 8.3} | [] | (30.58, 77.88) | 1340 | 20 m (0.4 real km) at (2633, 7224) to component 93 |
| 10 | 14 | 3 | {'VIL': 14.0} | [] | (30.63, 77.50) | 1657 | 30 m (0.6 real km) at (595, 7179) to component 93 |
| 19 | 14 | 9 | {'VIL': 11.8, 'TRK': 2.0} | [] | (31.64, 77.29) | 2107 | 24 m (0.5 real km) at (-307, 1440) to component 49 |
| 86 | 13 | 9 | {'VIL': 8.8, 'TRK': 4.4} | [] | (31.63, 77.18) | 2545 | 115 m (2.2 real km) at (-1052, 1247) to component 93 |
| 30 | 13 | 6 | {'VIL': 13.2} | [] | (31.12, 78.23) | 2277 | 17 m (0.3 real km) at (4161, 4429) to component 60 |
| 12 | 13 | 19 | {'VIL': 9.2, 'TRK': 3.7} | [] | (31.48, 78.54) | 3576 | 235 m (4.5 real km) at (5697, 1903) to component 93 |
| 33 | 13 | 7 | {'VIL': 12.0, 'TRK': 0.8} | [] | (31.20, 77.34) | 2385 | 13 m (0.2 real km) at (-7, 3676) to component 93 |
| 14 | 13 | 1 | {'TRK': 12.7} | [] | (33.21, 78.06) | 5058 | 514 m (9.8 real km) at (3729, -8123) to component 68 |
| 64 | 13 | 10 | {'VIL': 12.3, 'TRK': 0.4} | [] | (31.90, 76.69) | 734 | 37 m (0.7 real km) at (-3340, -225) to component 93 |
| 55 | 13 | 3 | {'ODR': 12.6} | [] | (30.67, 78.37) | 1480 | 178 m (3.4 real km) at (5127, 6894) to component 93 |
| 78 | 13 | 4 | {'ODR': 10.8, 'VIL': 1.8} | [] | (32.07, 78.64) | 3733 | 93 m (1.8 real km) at (6339, -1249) to component 93 |
| 8 | 12 | 2 | {'ODR': 7.8, 'VIL': 4.6} | [] | (30.90, 77.91) | 2186 | 54 m (1.0 real km) at (2581, 5446) to component 93 |
| 48 | 12 | 4 | {'VIL': 12.0} | [] | (30.65, 78.07) | 1600 | 18 m (0.3 real km) at (3414, 7085) to component 93 |
| 62 | 12 | 6 | {'VIL': 11.9} | [] | (31.57, 77.79) | 2101 | 144 m (2.7 real km) at (2035, 1724) to component 93 |
| 70 | 12 | 9 | {'MDR': 0.7, 'ODR': 6.3, 'VIL': 3.1, 'TRK': 1.6} | [] | (32.94, 75.74) | 2192 | 304 m (5.8 real km) at (-7893, -6233) to component 29 |
| 4 | 11 | 1 | {'VIL': 11.0} | [] | (32.70, 76.81) | 3387 | 33 m (0.6 real km) at (-2766, -4717) to component 93 |
| 79 | 11 | 6 | {'VIL': 9.2, 'TRK': 1.7} | [] | (33.14, 75.95) | 2354 | 425 m (8.1 real km) at (-6805, -7406) to component 66 |
| 80 | 11 | 9 | {'VIL': 10.8} | [] | (32.75, 76.26) | 2119 | 54 m (1.0 real km) at (-5634, -5323) to component 93 |
| 21 | 11 | 3 | {'VIL': 10.2, 'TRK': 0.5} | [] | (31.74, 77.17) | 2317 | 72 m (1.4 real km) at (-782, 672) to component 93 |
| 72 | 11 | 6 | {'VIL': 10.7} | [] | (30.55, 78.79) | 2003 | 435 m (8.3 real km) at (7333, 7358) to component 93 |
| 7 | 10 | 5 | {'VIL': 10.4} | [] | (32.72, 76.29) | 2256 | 7 m (0.1 real km) at (-5437, -5214) to component 80 |
| 18 | 10 | 6 | {'ODR': 6.9, 'TRK': 3.4} | [] | (31.44, 77.39) | 2008 | 64 m (1.2 real km) at (333, 2295) to component 93 |
| 85 | 10 | 3 | {'VIL': 10.3} | [] | (30.79, 77.80) | 2003 | 24 m (0.5 real km) at (2377, 6217) to component 93 |
| 44 | 10 | 5 | {'VIL': 10.3} | [] | (31.42, 77.68) | 2188 | 87 m (1.6 real km) at (1461, 2424) to component 93 |
| 15 | 10 | 1 | {'TRK': 10.2} | [] | (31.97, 77.16) | 2667 | 108 m (2.1 real km) at (-995, -451) to component 22 |
| 37 | 10 | 3 | {'VIL': 10.1} | [] | (30.81, 77.94) | 2802 | 143 m (2.7 real km) at (2988, 5952) to component 93 |
| 28 | 10 | 3 | {'VIL': 3.6, 'TRK': 6.5} | [] | (33.13, 76.40) | 3309 | 379 m (7.2 real km) at (-4482, -7562) to component 93 |
| 9 | 10 | 2 | {'VIL': 10.0} | [] | (30.73, 77.65) | 1909 | 156 m (3.0 real km) at (1576, 6411) to component 93 |
| 29 | 10 | 8 | {'ODR': 9.8} | [] | (32.85, 75.76) | 2891 | 304 m (5.8 real km) at (-8052, -5974) to component 70 |
| 69 | 10 | 4 | {'VIL': 4.2, 'TRK': 5.6} | [] | (32.77, 75.99) | 2085 | 36 m (0.7 real km) at (-6915, -5389) to component 93 |
| 6 | 9 | 2 | {'ODR': 5.4, 'VIL': 4.1} | [] | (31.21, 78.08) | 2335 | 393 m (7.5 real km) at (3687, 3708) to component 93 |
| 92 | 9 | 8 | {'VIL': 8.9, 'TRK': 0.6} | [] | (32.56, 76.25) | 1994 | 226 m (4.3 real km) at (-5587, -4295) to component 93 |
| 0 | 9 | 1 | {'ODR': 9.3} | [] | (31.86, 78.59) | 3296 | 143 m (2.7 real km) at (6128, -199) to component 93 |
| 24 | 9 | 3 | {'VIL': 7.9, 'TRK': 1.3} | [] | (31.06, 77.45) | 1895 | 12 m (0.2 real km) at (313, 4573) to component 93 |
| 74 | 9 | 8 | {'VIL': 9.1} | [] | (32.52, 76.12) | 1993 | 142 m (2.7 real km) at (-6050, -3764) to component 93 |
| 27 | 9 | 7 | {'VIL': 7.1, 'TRK': 1.9} | [] | (30.93, 77.70) | 1654 | 31 m (0.6 real km) at (1755, 5439) to component 93 |
| 34 | 9 | 5 | {'ODR': 6.9, 'VIL': 1.7, 'TRK': 0.3} | [] | (31.37, 77.41) | 1470 | 7 m (0.1 real km) at (321, 2708) to component 93 |
| 61 | 9 | 3 | {'VIL': 8.8} | [] | (31.66, 77.00) | 1584 | 63 m (1.2 real km) at (-1746, 1219) to component 93 |
| 43 | 9 | 3 | {'VIL': 8.7} | [] | (31.20, 77.80) | 2170 | 50 m (0.9 real km) at (2106, 3832) to component 93 |
| 63 | 9 | 3 | {'VIL': 8.7} | [] | (32.16, 77.12) | 2540 | 170 m (3.2 real km) at (-1079, -1842) to component 93 |
| 49 | 9 | 6 | {'VIL': 5.7, 'TRK': 2.9} | [] | (31.61, 77.27) | 2618 | 24 m (0.5 real km) at (-331, 1435) to component 19 |
| 58 | 9 | 3 | {'VIL': 8.7} | [] | (31.09, 78.28) | 2602 | 23 m (0.4 real km) at (4481, 4497) to component 60 |
| 3 | 8 | 1 | {'VIL': 8.5} | [] | (30.89, 77.62) | 2234 | 79 m (1.5 real km) at (1386, 5482) to component 93 |
| 23 | 8 | 12 | {'VIL': 4.3, 'TRK': 4.1} | [] | (31.02, 77.44) | 2089 | 37 m (0.7 real km) at (399, 4882) to component 93 |
| 52 | 8 | 11 | {'ODR': 4.2, 'VIL': 1.8, 'TRK': 2.4} | [] | (32.00, 77.02) | 2041 | 263 m (5.0 real km) at (-1568, -755) to component 93 |
| 22 | 8 | 5 | {'VIL': 8.0, 'TRK': 0.4} | [] | (31.96, 77.14) | 2158 | 28 m (0.5 real km) at (-980, -710) to component 15 |
| 67 | 8 | 5 | {'VIL': 6.1, 'TRK': 2.1} | [] | (30.87, 78.25) | 1772 | 18 m (0.3 real km) at (4531, 5880) to component 93 |
| 11 | 8 | 4 | {'VIL': 8.2} | [] | (30.99, 77.62) | 2021 | 8 m (0.2 real km) at (1270, 5109) to component 93 |
| 38 | 8 | 5 | {'VIL': 8.2} | [] | (33.19, 75.82) | 1862 | 91 m (1.7 real km) at (-7575, -7733) to component 54 |
| 32 | 8 | 3 | {'VIL': 7.1, 'TRK': 0.8} | [] | (32.82, 76.11) | 1556 | 17 m (0.3 real km) at (-6014, -5598) to component 93 |
| 17 | 8 | 2 | {'VIL': 5.1, 'TRK': 2.8} | [] | (31.10, 77.72) | 2456 | 88 m (1.7 real km) at (1957, 4315) to component 93 |
| 16 | 8 | 2 | {'VIL': 2.9, 'TRK': 4.9} | [] | (31.35, 77.26) | 1815 | 27 m (0.5 real km) at (-404, 3066) to component 39 |
| 26 | 8 | 5 | {'ODR': 1.8, 'VIL': 5.2, 'TRK': 0.9} | [] | (30.90, 77.34) | 2014 | 99 m (1.9 real km) at (-140, 5480) to component 93 |
| 20 | 8 | 9 | {'VIL': 3.6, 'TRK': 3.9} | [] | (31.17, 77.41) | 2236 | 16 m (0.3 real km) at (326, 4025) to component 93 |
| 40 | 8 | 8 | {'ODR': 1.6, 'VIL': 6.0} | [] | (31.50, 77.79) | 2245 | 12 m (0.2 real km) at (2202, 2193) to component 13 |
| 57 | 7 | 7 | {'ODR': 1.7, 'VIL': 5.7} | [] | (32.04, 76.09) | 470 | 128 m (2.4 real km) at (-6223, -1014) to component 93 |
| 77 | 7 | 4 | {'VIL': 7.2} | [] | (30.84, 77.55) | 2183 | 77 m (1.5 real km) at (929, 5823) to component 59 |
| 35 | 6 | 2 | {'ODR': 6.1} | [] | (30.89, 77.89) | 2201 | 33 m (0.6 real km) at (2683, 5458) to component 8 |

0 smaller components (under 2 km) hold 0 km together.

## Highest roads

| altitude (m) | road | component | in the main network | at (lat, lon) |
|---|---|---|---|---|
| 5505 | VIL   | 68 (537 km) | **NO** | (32.782, 78.678) |
| 5419 | MDR   | 90 (16 km) | **NO** | (32.335, 78.874) |
| 5419 | MDR   | 90 (16 km) | **NO** | (32.335, 78.874) |
| 5306 | MDR   | 90 (16 km) | **NO** | (32.344, 78.862) |
| 5253 | MDR   | 90 (16 km) | **NO** | (32.351, 78.861) |
| 5243 | VIL   | 31 (16 km) | **NO** | (31.339, 78.776) |
| 5192 | MDR   | 90 (16 km) | **NO** | (32.382, 78.829) |
| 5187 | ODR   | 68 (537 km) | **NO** | (32.871, 78.608) |
| 5123 | TRK   | 68 (537 km) | **NO** | (33.137, 78.245) |
| 5119 | ODR   | 68 (537 km) | **NO** | (33.018, 78.557) |
| 5080 | TRK   | 93 (25967 km) | yes | (32.914, 77.197) |
| 5076 | TRK   | 93 (25967 km) | yes | (31.341, 78.746) |
| 5058 | TRK   | 14 (13 km) | **NO** | (33.209, 78.053) |
| 5041 | ODR  Padum-Darcha road | 93 (25967 km) | yes | (32.910, 77.200) |
| 5041 | MDR  Padum Darcha Road | 93 (25967 km) | yes | (32.909, 77.200) |
