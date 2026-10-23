# Acceptance tests of the region runs, side by side

Columns are the regions (see REGIONS.md); the number is what the test counts, bold = the test fails (the limit is 0 for most).

| id | test | himachal | nepal_west | ladakh | uttarakhand |
|---|---|---|---|---|---|
| N05 | junction arms end within 30 m of the junction | **38 arms** | **38 arms** | 0 arms | **50 arms** |
| N06 | no main road (class 0-2) ends in the open | **3 ends** | **5 ends** | **2 ends** | **3 ends** |
| N07 | no bridge or tunnel ends in the open | **11 ends** | **2 ends** | **3 ends** | **8 ends** |
| N21 | no road of any class leads nowhere (an end in the open, away from every place of the map) | **196 ends** | **564 ends** | **71 ends** | **268 ends** |
| N29 | every main road (class 0-2) belongs to the one connected network (pieces at the border of the landscape apart) | **4 pieces** | **1 pieces** | **5 pieces** | 0 pieces |
| N30 | every place of the must-reach list lies on the main network (a road within 150 m) | **2 places** | **9 places** | 0 places | 0 places |
| N31 | the restoration of the main roads finds nothing left to take back (a dry run on the finished network) | 0 stretches | **1 stretches** | 0 stretches | 0 stretches |
| N23 | every lane and every junction path is free of solid objects (samples every 2 m, a 2.5 m x 3 m box up to 3.4 m) | **606 samples** | **466 samples** | **145 samples** | **534 samples** |
| N25 | no step in the road surface along a lane of a road (a jump of 0.9 m or more over 2 m beyond the design profile | 0 samples | **2 samples** | 0 samples | 0 samples |
| N22 | the two road ends of every joint are joined by road surface (no hole between a deck end and the road) | 0 joints | **5 joints** | **1 joints** | **2 joints** |
| N26 | no bare wedge (under 5.5 m wide) beside a deck at a fork lies 1.2 m or more below the road | **253 wedges** | **198 wedges** | **47 wedges** | **254 wedges** |
| N27 | (note) no bare wedge (under 5.5 m wide) at any other fork lies 1.2 m or more below the road | **58 wedges** | **54 wedges** | **22 wedges** | **67 wedges** |
| N08 | no road end is a tapered tip or cap (every end has a turning area) | **123 ends** | **136 ends** | **6 ends** | **133 ends** |
| N19 | no stretch of road is squeezed under two truck widths by a tight bend (metres) | **64.86 m** | **76.06 m** | **9.9 m** | **73.04 m** |
| N10 | road length steeper than 1.3 x the class grade (share of all road length) | 0.91 % of length | 0.92 % of length | **1.3 % of length** | 0.88 % of length |
| N11 | no step in a road's height profile (2 m + 30 % of the segment) | **10 steps** | **12 steps** | **2 steps** | 0 steps |
| N12 | no bend tighter than the half width of its road | **730 bends** | **510 bends** | **121 bends** | **742 bends** |
| N13 | no two roads cross at the same height without a junction | 0 crossings | 0 crossings | 0 crossings | **1 crossings** |
| N14 | no road leg lies over another one without a deck | **4 stretches** | 0 stretches | **1 stretches** | **6 stretches** |
| N28 | a truck fits under every deck that runs over a road (surface 4.7 m above the road under it) | **113 decks** | **57 decks** | **29 decks** | **77 decks** |
| N40 | no road of the data is missing from the result (every 6 m of every input road lies within 24 m of a road of th | **1122 m** | **1584 m** | **216 m** | **1236 m** |
| N15 | no road runs through a lake (metres of road at or below the water level) | **45 m** | **10 m** | 0 m | **5 m** |
| N16 | no road crosses a river without a bridge deck | **2 crossings** | 0 crossings | 0 crossings | 0 crossings |
| N20 | every OSM bridge of 20 real metres or more that lies on a road is a deck, at least as long as its class minimu | **37 bridges** | **11 bridges** | **8 bridges** | **28 bridges** |
| G01 | road edge buried under the ground (share of the measured edge) | **0.2 %** | **0.12 %** | **0.19 %** | **0.15 %** |
| G02 | road edge floating over 3 m (share of the measured edge) | **0.02 %** | 0.01 % | **0.03 %** | **0.02 %** |
| G03 | no spot where the road is buried or floating by more than 3 m | **95 spots** | **35 spots** | **23 spots** | **113 spots** |
| G06 | junction surface under the ground by more than 15 cm (share of all junction surface) | **0.14 %** | **0.09 %** | **0.42 %** | **0.1 %** |
| G04 | the carve moves no ground vertex by more than 60 m | **61.38 m** | **178.09 m** | **62.62 m** | **66.16 m** |
| G07 | the span under a bridge deck is open (clearance under the middle, the river bed where a river crosses) | **65 spans** | **108 spans** | **30 spans** | **52 spans** |
| M01 | hairline cracks between surfaces | **799 findings** | **1006 findings** | 122 findings | **958 findings** |
| M02 | gaps of 0.5 m or more between pieces that should meet | **176 findings** | **200 findings** | **19 findings** | **221 findings** |
| M03 | height steps of 12 cm or more at a seam | **389 findings** | **315 findings** | **58 findings** | **343 findings** |
| M04 | ground covered twice over 4 m2 or more (z-fighting) | **1697 findings** | **1728 findings** | **116 findings** | **2126 findings** |
| M05 | bare slits (under 3 m wide) of 1 m2 or more enclosed by road surface (wider enclosed ground is an island betwe | **38 findings** | **72 findings** | **8 findings** | **65 findings** |
| M06 | triangles turned upside down (a folded strip) | **362 findings** | **379 findings** | **31 findings** | **424 findings** |
| M07 | edges shared by three triangles or more | **820 findings** | **974 findings** | **104 findings** | **940 findings** |
| M08 | road surface steeper than 50 degrees (share of the whole road surface) | **0.04 %** | **0.03 %** | **0.04 %** | **0.03 %** |
| M12 | wing walls of tunnel portals keep out of every road | 0 wing walls | 0 wing walls | **1 wing walls** | 0 wing walls |
| S01 | the hill stays over every tunnel (no tube pokes out of the slope) | **5 tunnels** | 0 tunnels | **1 tunnels** | 0 tunnels |
| P03 | junction outlines that needed a fallback to be triangulated | 0 pads | **1 pads** | 0 pads | 0 pads |
| T01h | every connector follows the pad's heights (30 cm and 12 % of the height range of the surface under it) | **78 connectors** | **55 connectors** | **19 connectors** | **30 connectors** |
| T06 | every free end is a dead end with a turning area or a border exit | **185 ends** | **203 ends** | **16 ends** | **183 ends** |
| T07 | station spacing and curvature agree with the strip | 0 roads | **1 roads** | 0 roads | 0 roads |
| T08 | sight distance is computed on the carved heights, never longer than the visible road (it goes on past a road's | 0 stations | **143 stations** | 0 stations | 0 stations |
| T10 | bridge and tunnel flags and speeds agree with the structure meshes | 0 faults | **1 faults** | 0 faults | 0 faults |
| T15 | no two connectors run along each other the same way for more than 2 m unless they share a start or an end | **3888 pairs** | **5196 pairs** | **139 pairs** | **5482 pairs** |
| T14 | no road segment under 6 m next to a junction unless it is a structure joint | **576 roads** | **893 roads** | **41 roads** | **668 roads** |
| T16 | every give-way and stop control has a stop line station on its approach | **20 arms** | **22 arms** | **2 arms** | **26 arms** |
| T17 | (extra) a road narrower than 5.6 m has a passing place at least every 500 m (the road is flagged otherwise) | **35 roads** | **21 roads** | **22 roads** | **55 roads** |
| T22 | (note) no road has both ends at one junction (a vehicle on such a loop is its own rival at the junction) | **253 roads** | **243 roads** | **22 roads** | **276 roads** |

himachal: 82 tests, 41 failed, 0 critical; nepal_west: 82 tests, 44 failed, 0 critical; ladakh: 82 tests, 39 failed, 0 critical; uttarakhand: 82 tests, 38 failed, 0 critical
