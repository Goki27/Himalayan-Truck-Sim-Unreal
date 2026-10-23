# Connectivity of the road network: ladakh

3309 roads, 2627 junctions, **32 components**; the main one holds 5019 of 5679 road km (88.4 %) and 1813 of 1988 km of numbered roads (class NH / SH / MDR, 91.2 %).

## Places that must be one network (anchor = the lowland start)

| place | role | altitude (m) | snapped to | road | component (km) | in the anchor's network | gap to it |
|---|---|---|---|---|---|---|---|
| Kargil (hub of the west, 2,676 m) | anchor | 2718 | 23 m | ODR  | 31 (5019 km) | yes |  |
| Mulbekh | target | 3320 | 4 m | VIL  | 31 (5019 km) | yes |  |
| Lamayuru | target | 3435 | 7 m | NH NH1 | 31 (5019 km) | yes |  |
| Khaltse | target | 3008 | 10 m | NH NH1 | 31 (5019 km) | yes |  |
| Alchi | target | 3118 | 6 m | MDR  | 31 (5019 km) | yes |  |
| Leh (3,500 m) | target | 3492 | 4 m | MDR  | 31 (5019 km) | yes |  |
| Khardung La (5,359 m) | target | 5224 | 2 m | SH  | 31 (5019 km) | yes |  |
| Diskit (Nubra) | target | 3144 | 4 m | ODR  | 31 (5019 km) | yes |  |
| Hunder (Nubra) | target | 3823 | 133 m | TRK  | 31 (5019 km) | yes |  |
| Turtuk (north end of Nubra) | target | 2812 | 14 m | ODR  | 31 (5019 km) | yes |  |
| Chang La (5,383 m) | target | 5272 | 1 m | MDR  | 31 (5019 km) | yes |  |
| Tangtse | target | 3934 | 4 m | MDR  | 31 (5019 km) | yes |  |
| Spangmik (Pangong Lake) | target | 4282 | 9 m | MDR  | 31 (5019 km) | yes |  |
| Merak (Pangong Lake, south shore) | target | 4266 | 8 m | TRK  | 31 (5019 km) | yes |  |
| Upshi | target | 3378 | 5 m | NH NH3 | 31 (5019 km) | yes |  |
| Tanglang La (5,328 m) | target | 5303 | 10 m | NH NH3 | 31 (5019 km) | yes |  |
| Sarchu (Manali-Leh road, south end in this map) | target | 4288 | 5 m | NH NH3 | 31 (5019 km) | yes |  |
| Hanle (east end) | target | 4260 | 2 m | VIL  | 31 (5019 km) | yes |  |
| Padum (Zanskar) | target | 3568 | 3 m | NH NH301 | 31 (5019 km) | yes |  |

## Numbered roads cut into pieces (every piece with its nearest other piece of the same road, biggest first)

| road | piece km | piece's component km | neighbour piece km | gap (game m) | gap (real km) | at (x, y) | at (lat, lon) | in the OSM data | main-road pieces the chain dropped near the gap (stage: pieces, real km) | why the join pass left it |
|---|---|---|---|---|---|---|---|---|---|---|
| SH26 | 44.6 | 163 | 10.7 | 288 | 5.5 | (-5545, 8095) | (32.759, 76.456) | gap in the data |  |  |

## Components of 2 km and more (the main one is first)

| component | km | roads | classes (km) | top refs (km) | centre | highest (m) | nearest other road from a free end |
|---|---|---|---|---|---|---|---|
| MAIN 31 | 5019 | 2894 | {'NH': 697.8, 'SH': 242.4, 'MDR': 872.4, 'ODR': 1446.5, 'VIL': 1070.7, 'TRK': 689.1} | [('NH3', 255.4), ('NH301', 228.2), ('NH1', 199.3)] | (34.01, 77.73) | 5709 | 18 m (0.3 real km) at (-2236, -3098) to component 10 |
| 19 | 163 | 109 | {'SH': 131.6, 'ODR': 5.3, 'VIL': 21.2, 'TRK': 4.9} | [('SH33', 82.9), ('SH 26', 44.6)] | (32.93, 76.28) | 4226 | 118 m (2.2 real km) at (-5873, 6098) to component 5 |
| 8 | 41 | 37 | {'ODR': 35.8, 'VIL': 3.8, 'TRK': 1.6} | [] | (33.09, 77.21) | 4602 | 94 m (1.8 real km) at (-1752, 7105) to component 21 |
| 18 | 34 | 19 | {'VIL': 15.8, 'TRK': 18.5} | [] | (34.74, 76.48) | 5110 | 175 m (3.3 real km) at (-5291, -3389) to component 16 |
| 17 | 33 | 19 | {'VIL': 26.4, 'TRK': 6.8} | [] | (34.05, 78.76) | 5692 | 157 m (3.0 real km) at (6060, 806) to component 31 |
| 22 | 29 | 39 | {'ODR': 28.6} | [] | (33.31, 76.05) | 1845 | 1273 m (24.2 real km) at (-8123, 4697) to component 28 |
| 23 | 26 | 10 | {'ODR': 10.7, 'VIL': 15.7} | [] | (34.99, 77.59) | 5150 | 122 m (2.3 real km) at (-464, -4426) to component 31 |
| 21 | 25 | 21 | {'MDR': 21.2, 'ODR': 2.6, 'TRK': 1.4} | [] | (32.84, 77.16) | 5022 | 80 m (1.5 real km) at (-1846, 7117) to component 8 |
| 28 | 24 | 27 | {'ODR': 8.9, 'VIL': 15.5} | [] | (33.30, 76.21) | 2417 | 365 m (6.9 real km) at (-6677, 5444) to component 22 |
| 27 | 22 | 18 | {'MDR': 2.1, 'ODR': 0.4, 'VIL': 9.9, 'TRK': 9.9} | [] | (34.92, 76.76) | 2807 | 10 m (0.2 real km) at (-3782, -4177) to component 31 |
| 7 | 22 | 19 | {'ODR': 10.0, 'VIL': 10.4, 'TRK': 1.2} | [] | (34.57, 78.63) | 5354 | 213 m (4.1 real km) at (5249, -2061) to component 31 |
| 24 | 20 | 13 | {'VIL': 20.4} | [] | (32.82, 76.76) | 3468 | 395 m (7.5 real km) at (-4365, 8124) to component 20 |
| 12 | 19 | 10 | {'ODR': 1.9, 'VIL': 17.1} | [] | (34.91, 77.10) | 4636 | 44 m (0.8 real km) at (-2142, -4025) to component 31 |
| 2 | 15 | 1 | {'VIL': 15.4} | [] | (33.38, 79.10) | 5372 | 730 m (13.9 real km) at (7057, 4796) to component 31 |
| 4 | 13 | 6 | {'ODR': 4.5, 'VIL': 8.9} | [] | (33.66, 78.75) | 4497 | 90 m (1.7 real km) at (5416, 2830) to component 31 |
| 3 | 13 | 1 | {'VIL': 13.5} | [] | (35.46, 78.20) | 5347 | 563 m (10.7 real km) at (3072, -7371) to component 31 |
| 16 | 12 | 6 | {'VIL': 7.7, 'TRK': 4.6} | [] | (34.74, 76.57) | 5163 | 141 m (2.7 real km) at (-5151, -3497) to component 9 |
| 26 | 12 | 8 | {'ODR': 1.0, 'VIL': 11.2} | [] | (34.33, 77.03) | 3813 | 42 m (0.8 real km) at (-2537, -894) to component 31 |
| 30 | 12 | 6 | {'ODR': 9.5, 'VIL': 2.3} | [] | (34.04, 77.82) | 4730 | 234 m (4.5 real km) at (1131, 410) to component 31 |
| 15 | 11 | 4 | {'VIL': 11.1} | [] | (34.09, 78.46) | 4870 | 312 m (5.9 real km) at (4283, 95) to component 31 |
| 9 | 11 | 5 | {'VIL': 7.3, 'TRK': 3.7} | [] | (34.81, 76.57) | 4783 | 141 m (2.7 real km) at (-5129, -3636) to component 16 |
| 20 | 11 | 3 | {'SH': 10.7} | [('SH 26', 10.7)] | (32.76, 76.56) | 2642 | 288 m (5.5 real km) at (-5258, 8125) to component 19 |
| 25 | 10 | 3 | {'VIL': 10.4} | [] | (34.28, 77.82) | 4073 | 159 m (3.0 real km) at (999, -843) to component 31 |
| 10 | 10 | 4 | {'VIL': 10.1} | [] | (34.65, 77.14) | 4081 | 55 m (1.0 real km) at (-2232, -3043) to component 31 |
| 0 | 10 | 1 | {'ODR': 9.9} | [] | (32.78, 76.10) | 2038 | 89 m (1.7 real km) at (-7112, 7923) to component 19 |
| 5 | 10 | 2 | {'VIL': 3.5, 'TRK': 6.3} | [] | (33.13, 76.40) | 3315 | 126 m (2.4 real km) at (-5975, 5988) to component 19 |
| 14 | 10 | 5 | {'TRK': 9.5} | [] | (33.22, 78.24) | 5134 | 32 m (0.6 real km) at (3100, 5344) to component 31 |
| 29 | 9 | 4 | {'VIL': 4.0, 'TRK': 5.5} | [] | (32.77, 75.99) | 2143 | 36 m (0.7 real km) at (-7949, 7996) to component 1 |
| 13 | 9 | 7 | {'VIL': 8.8} | [] | (33.87, 77.46) | 4008 | 314 m (6.0 real km) at (-851, 1534) to component 31 |
| 6 | 9 | 2 | {'TRK': 8.6} | [] | (35.40, 76.96) | 5502 | 1730 m (32.9 real km) at (-2969, -7462) to component 31 |
| 1 | 8 | 2 | {'SH': 6.2, 'ODR': 2.2} | [('SH35', 6.2)] | (32.77, 75.96) | 1771 | 53 m (1.0 real km) at (-7805, 8123) to component 29 |
| 11 | 4 | 4 | {'MDR': 3.3, 'VIL': 0.5} | [] | (34.63, 75.94) | 2889 | 143 m (2.7 real km) at (-7947, -2732) to component 31 |

0 smaller components (under 2 km) hold 0 km together.

## Highest roads

| altitude (m) | road | component | in the main network | at (lat, lon) |
|---|---|---|---|---|
| 5709 | SH  Tiankong Xian | 31 (5019 km) | yes | (34.500, 79.099) |
| 5692 | VIL  Niu La pass highway | 17 (33 km) | **NO** | (34.051, 78.661) |
| 5597 | TRK   | 31 (5019 km) | yes | (34.094, 78.619) |
| 5597 | ODR  Marsimik La Road | 31 (5019 km) | yes | (34.093, 78.619) |
| 5591 | ODR  Marsimik La Road | 31 (5019 km) | yes | (34.091, 78.616) |
| 5579 | SH  Tiankong Xian | 31 (5019 km) | yes | (34.487, 79.084) |
| 5563 | MDR  Tiankong Xian | 31 (5019 km) | yes | (34.396, 78.991) |
| 5530 | MDR  Tiankong Xian | 31 (5019 km) | yes | (34.399, 78.996) |
| 5527 | ODR  Marsimik La Road | 31 (5019 km) | yes | (34.105, 78.644) |
| 5518 | SH  Wenjia road | 31 (5019 km) | yes | (34.570, 78.689) |
| 5511 | TRK   | 31 (5019 km) | yes | (35.494, 77.981) |
| 5510 | TRK   | 31 (5019 km) | yes | (35.301, 77.952) |
| 5506 | VIL   | 31 (5019 km) | yes | (32.782, 78.678) |
| 5502 | TRK   | 6 (9 km) | **NO** | (35.397, 76.940) |
| 5502 | ODR  Gapshan Road | 31 (5019 km) | yes | (35.266, 77.890) |
