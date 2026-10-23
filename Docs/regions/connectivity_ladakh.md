# Connectivity of the road network: ladakh

3552 roads, 2792 junctions, **46 components**; the main one holds 4103 of 5820 road km (70.5 %) and 1679 of 2182 km of numbered roads (class NH / SH / MDR, 76.9 %).

## Places that must be one network (anchor = the lowland start)

| place | role | altitude (m) | snapped to | road | component (km) | in the anchor's network | gap to it |
|---|---|---|---|---|---|---|---|
| Sonamarg (west edge of the map, 2,700 m) | anchor | 2694 | 10 m | NH NH1 | 43 (4103 km) | yes |  |
| Zoji La (3,528 m) | target | 3520 | 3 m | NH NH1 | 43 (4103 km) | yes |  |
| Dras | target | 3091 | 1 m | NH NH1 | 43 (4103 km) | yes |  |
| Kargil (hub of the west, 2,676 m) | target | 2689 | 5 m | NH NH1 | 43 (4103 km) | yes |  |
| Mulbekh | target | 3312 | 4 m | VIL  | 43 (4103 km) | yes |  |
| Lamayuru | target | 3452 | 3 m | NH NH1 | 43 (4103 km) | yes |  |
| Khaltse | target | 3004 | 10 m | NH NH1 | 43 (4103 km) | yes |  |
| Alchi | target | 3089 | 5 m | MDR  | 43 (4103 km) | yes |  |
| Leh (3,500 m) | target | 3484 | 4 m | MDR  | 43 (4103 km) | yes |  |
| Khardung La (5,359 m) | target | 5244 | 0 m | SH  | 43 (4103 km) | yes |  |
| Diskit (Nubra) | target | 3133 | 3 m | VIL  | 43 (4103 km) | yes |  |
| Hunder (Nubra) | target | 3801 | 133 m | TRK  | 43 (4103 km) | yes |  |
| Turtuk (north end of Nubra) | target | 2801 | 14 m | ODR  | 43 (4103 km) | yes |  |
| Chang La (5,383 m) | target | 5287 | 1 m | MDR  | 43 (4103 km) | yes |  |
| Tangtse | target | 3936 | 4 m | MDR  | 43 (4103 km) | yes |  |
| Spangmik (Pangong Lake) | target | 4287 | 9 m | MDR  | 43 (4103 km) | yes |  |
| Merak (Pangong Lake, south shore) | target | 4264 | 8 m | TRK  | 43 (4103 km) | yes |  |
| Upshi | target | 3404 | 5 m | NH NH3 | 43 (4103 km) | yes |  |
| Tanglang La (5,328 m) | target | 5254 | 4 m | NH NH3 | 43 (4103 km) | yes |  |
| Sarchu (Manali-Leh road, south end in this map) | target | 4291 | 5 m | NH NH3 | 43 (4103 km) | yes |  |
| Padum (Zanskar) | target | 3568 | 3 m | NH NH301 | 43 (4103 km) | yes |  |

## Numbered roads cut into pieces (every piece with its nearest other piece of the same road, biggest first)

| road | piece km | piece's component km | neighbour piece km | gap (game m) | gap (real km) | at (x, y) | at (lat, lon) | in the OSM data | main-road pieces the chain dropped near the gap (stage: pieces, real km) | why the join pass left it |
|---|---|---|---|---|---|---|---|---|---|---|
| NH244 | 165.1 | 565 | 16.0 | 26 | 0.5 | (-7335, 3422) | (33.612, 75.436) | joined (our pipeline cut it) | trimmed away: 1, 0.14 km; inside a pad: 3, 0.06 km | the link to road 10830 (312 m) would lie 8 m from road 8766 in plan and 72 m above or under it: the carve cannot hold both; the link to road 132 (337 m) would lie 8 m from road 8766 in plan and 72 m above or under it: the carve cannot hold both |

## Components of 2 km and more (the main one is first)

| component | km | roads | classes (km) | top refs (km) | centre | highest (m) | nearest other road from a free end |
|---|---|---|---|---|---|---|---|
| MAIN 43 | 4103 | 2470 | {'NH': 718.9, 'SH': 142.7, 'MDR': 817.1, 'ODR': 1078.7, 'VIL': 835.0, 'TRK': 510.3} | [('NH1', 275.5), ('NH301', 229.6), ('NH3', 221.6)] | (34.14, 77.37) | 5580 | 18 m (0.3 real km) at (915, -2807) to component 35 |
| 10 | 565 | 309 | {'NH': 165.1, 'MDR': 119.0, 'ODR': 88.7, 'VIL': 150.9, 'TRK': 41.2} | [('NH244', 165.1), ('NH44', 17.9), ('10', 1.1)] | (33.15, 75.56) | 3689 | 9 m (0.2 real km) at (-7335, 3422) to component 30 |
| 30 | 267 | 250 | {'NH': 44.1, 'MDR': 16.2, 'ODR': 72.2, 'VIL': 74.2, 'TRK': 59.9} | [('NH501', 28.1), ('NH244', 16.0)] | (33.75, 75.33) | 2821 | 9 m (0.2 real km) at (-7339, 3430) to component 10 |
| 40 | 126 | 83 | {'SH': 119.8, 'VIL': 2.4, 'TRK': 3.8} | [('SH33', 82.6), ('SH 26', 37.2)] | (32.96, 76.30) | 4279 | 40 m (0.8 real km) at (-2633, 6511) to component 23 |
| 37 | 94 | 69 | {'MDR': 0.3, 'ODR': 1.2, 'VIL': 68.8, 'TRK': 23.4} | [] | (32.84, 75.34) | 1802 | 297 m (5.6 real km) at (-7466, 7891) to component 10 |
| 12 | 59 | 21 | {'VIL': 38.5, 'TRK': 21.0} | [] | (34.77, 76.47) | 5070 | 175 m (3.3 real km) at (-2138, -3098) to component 26 |
| 21 | 58 | 42 | {'ODR': 22.3, 'VIL': 30.3, 'TRK': 5.3} | [] | (33.04, 75.65) | 1986 | 49 m (0.9 real km) at (-6580, 6470) to component 7 |
| 3 | 41 | 3 | {'ODR': 37.5, 'VIL': 3.9} | [] | (33.40, 78.54) | 5393 | 79 m (1.5 real km) at (7528, 5195) to component 43 |
| 22 | 31 | 10 | {'VIL': 31.2, 'TRK': 0.2} | [] | (33.08, 75.48) | 2009 | 95 m (1.8 real km) at (-6936, 6304) to component 10 |
| 33 | 28 | 33 | {'ODR': 11.8, 'VIL': 16.0} | [] | (33.29, 76.20) | 2430 | 868 m (16.5 real km) at (-3523, 5736) to component 13 |
| 27 | 27 | 10 | {'ODR': 10.6, 'VIL': 16.1} | [] | (34.99, 77.59) | 5183 | 121 m (2.3 real km) at (2686, -4134) to component 43 |
| 9 | 20 | 4 | {'VIL': 16.8, 'TRK': 3.3} | [] | (34.60, 75.46) | 4585 | 402 m (7.6 real km) at (-7298, -2022) to component 43 |
| 44 | 20 | 14 | {'MDR': 16.0, 'ODR': 2.6, 'TRK': 0.9} | [] | (32.86, 77.17) | 5027 | 80 m (1.5 real km) at (1305, 7408) to component 43 |
| 20 | 19 | 20 | {'ODR': 10.7, 'TRK': 8.2} | [] | (32.86, 75.87) | 2772 | 238 m (4.5 real km) at (-5535, 7554) to component 36 |
| 39 | 19 | 21 | {'MDR': 4.8, 'ODR': 3.8, 'VIL': 6.9, 'TRK': 3.0} | [] | (33.48, 75.34) | 2326 | 209 m (4.0 real km) at (-7724, 4182) to component 30 |
| 25 | 18 | 11 | {'ODR': 1.9, 'VIL': 16.6} | [] | (34.91, 77.10) | 4667 | 44 m (0.8 real km) at (1009, -3734) to component 43 |
| 42 | 17 | 13 | {'VIL': 16.8} | [] | (34.63, 76.63) | 4149 | 45 m (0.9 real km) at (-1745, -2143) to component 43 |
| 38 | 15 | 6 | {'VIL': 7.4, 'TRK': 7.2} | [] | (33.10, 75.70) | 2038 | 28 m (0.5 real km) at (-5742, 6505) to component 1 |
| 28 | 14 | 10 | {'VIL': 14.2} | [] | (32.84, 76.78) | 3483 | 1277 m (24.3 real km) at (-483, 7741) to component 44 |
| 0 | 13 | 1 | {'VIL': 13.5} | [] | (35.46, 78.21) | 5359 | 563 m (10.7 real km) at (6220, -7080) to component 43 |
| 24 | 13 | 7 | {'ODR': 5.4, 'VIL': 8.0} | [] | (32.84, 76.12) | 2032 | 20 m (0.4 real km) at (-3901, 7894) to component 40 |
| 5 | 13 | 12 | {'SH': 6.9, 'ODR': 5.2, 'VIL': 0.4, 'TRK': 0.3} | [] | (32.99, 75.71) | 1757 | 14 m (0.3 real km) at (-6004, 7096) to component 21 |
| 26 | 12 | 6 | {'VIL': 7.5, 'TRK': 4.6} | [] | (34.74, 76.57) | 5163 | 141 m (2.7 real km) at (-1998, -3206) to component 19 |
| 29 | 12 | 3 | {'VIL': 12.1} | [] | (34.27, 77.82) | 4144 | 159 m (3.0 real km) at (4148, -552) to component 43 |
| 13 | 12 | 4 | {'VIL': 4.2, 'TRK': 7.8} | [] | (33.14, 76.41) | 3368 | 136 m (2.6 real km) at (-2846, 6278) to component 23 |
| 4 | 12 | 4 | {'VIL': 12.0} | [] | (33.64, 75.71) | 2233 | 202 m (3.8 real km) at (-6083, 2999) to component 34 |
| 41 | 12 | 6 | {'VIL': 10.8, 'TRK': 0.9} | [] | (33.14, 75.95) | 2435 | 311 m (5.9 real km) at (-4935, 6105) to component 10 |
| 36 | 12 | 9 | {'MDR': 0.8, 'ODR': 6.1, 'VIL': 3.0, 'TRK': 1.5} | [] | (32.94, 75.74) | 2183 | 239 m (4.5 real km) at (-5747, 7443) to component 20 |
| 15 | 11 | 9 | {'ODR': 11.4} | [] | (32.84, 75.76) | 2875 | 302 m (5.7 real km) at (-5902, 7703) to component 36 |
| 31 | 11 | 8 | {'VIL': 4.3, 'TRK': 6.9} | [] | (32.97, 75.93) | 2257 | 42 m (0.8 real km) at (-4994, 7089) to component 10 |
| 19 | 11 | 8 | {'VIL': 7.5, 'TRK': 3.7} | [] | (34.81, 76.57) | 4788 | 141 m (2.7 real km) at (-1976, -3345) to component 26 |
| 2 | 11 | 1 | {'VIL': 11.0} | [] | (33.85, 75.54) | 2634 | 311 m (5.9 real km) at (-6735, 2275) to component 34 |
| 1 | 11 | 1 | {'VIL': 10.8} | [] | (33.10, 75.74) | 2309 | 32 m (0.6 real km) at (-5711, 6515) to component 38 |
| 6 | 10 | 4 | {'VIL': 7.2, 'TRK': 3.1} | [] | (33.45, 75.57) | 2155 | 100 m (1.9 real km) at (-6684, 4337) to component 10 |
| 17 | 10 | 3 | {'VIL': 10.1} | [] | (33.00, 76.57) | 2971 | 427 m (8.1 real km) at (-2050, 7064) to component 40 |
| 35 | 10 | 3 | {'VIL': 10.0} | [] | (34.65, 77.14) | 4095 | 57 m (1.1 real km) at (921, -2750) to component 43 |
| 34 | 10 | 3 | {'VIL': 9.6} | [] | (33.73, 75.63) | 2484 | 202 m (3.8 real km) at (-6274, 2934) to component 4 |
| 7 | 9 | 2 | {'VIL': 8.1, 'TRK': 1.4} | [] | (33.11, 75.60) | 1682 | 71 m (1.3 real km) at (-6462, 6492) to component 21 |
| 14 | 9 | 7 | {'ODR': 9.4} | [] | (35.53, 77.84) | 5516 | 25 m (0.5 real km) at (4232, -7643) to component 43 |
| 16 | 9 | 13 | {'ODR': 8.8, 'VIL': 0.5} | [] | (34.60, 78.61) | 5177 | 1228 m (23.3 real km) at (8090, -2523) to component 43 |
| 18 | 9 | 6 | {'VIL': 8.9} | [] | (33.86, 77.47) | 3959 | 314 m (6.0 real km) at (2300, 1825) to component 43 |
| 8 | 9 | 2 | {'TRK': 8.6} | [] | (35.40, 76.96) | 5502 | 1729 m (32.9 real km) at (183, -7171) to component 43 |
| 11 | 9 | 9 | {'VIL': 8.2, 'TRK': 0.4} | [] | (33.32, 75.32) | 2202 | 564 m (10.7 real km) at (-7706, 5151) to component 10 |
| 23 | 8 | 9 | {'VIL': 7.1, 'TRK': 1.3} | [] | (33.09, 76.39) | 3003 | 12 m (0.2 real km) at (-2678, 6496) to component 40 |
| 32 | 6 | 8 | {'MDR': 5.5, 'VIL': 0.5} | [] | (34.63, 75.93) | 2866 | 146 m (2.8 real km) at (-4792, -2441) to component 43 |
| 45 | 5 | 5 | {'MDR': 4.9} | [] | (34.64, 76.34) | 3108 | 16 m (0.3 real km) at (-2845, -2542) to component 43 |

0 smaller components (under 2 km) hold 0 km together.

## Highest roads

| altitude (m) | road | component | in the main network | at (lat, lon) |
|---|---|---|---|---|
| 5580 | ODR   | 43 (4103 km) | yes | (34.093, 78.621) |
| 5523 | TRK   | 43 (4103 km) | yes | (35.494, 77.981) |
| 5516 | TRK   | 43 (4103 km) | yes | (35.301, 77.952) |
| 5516 | ODR  Hashen Highwhay | 14 (9 km) | **NO** | (35.513, 77.823) |
| 5505 | ODR  Gapshan Road | 43 (4103 km) | yes | (35.264, 77.893) |
| 5504 | ODR  Gapshan Road | 43 (4103 km) | yes | (35.265, 77.891) |
| 5504 | VIL   | 43 (4103 km) | yes | (35.487, 77.979) |
| 5502 | TRK   | 8 (9 km) | **NO** | (35.397, 76.940) |
| 5500 | ODR  Gapshan Road | 43 (4103 km) | yes | (35.267, 77.887) |
| 5477 | TRK   | 43 (4103 km) | yes | (35.503, 77.982) |
| 5467 | TRK   | 43 (4103 km) | yes | (35.505, 77.985) |
| 5461 | TRK   | 43 (4103 km) | yes | (35.504, 77.993) |
| 5456 | TRK   | 43 (4103 km) | yes | (35.505, 78.003) |
| 5456 | TRK   | 43 (4103 km) | yes | (35.505, 78.003) |
| 5448 | TRK   | 43 (4103 km) | yes | (35.506, 78.008) |
