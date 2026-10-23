# Acceptance tests of the region runs, side by side

Columns are the regions (see REGIONS.md); the number is what the test counts, bold = the test fails (the limit is 0 for most).

| id | test | himachal | nepal_west | ladakh | ladakh_zoji | uttarakhand |
|---|---|---|---|---|---|---|
| N05 | junction arms end within 30 m of the junction | **38 arms** | **44 arms** | **5 arms** | 0 arms | **50 arms** |
| N06 | no main road (class 0-2) ends in the open | **3 ends** | **2 ends** | **6 ends** | **2 ends** | **3 ends** |
| N07 | no bridge or tunnel ends in the open | **10 ends** | **1 ends** | **1 ends** | **2 ends** | **6 ends** |
| N21 | no road of any class leads nowhere (an end in the open, away from every place of the map) | **196 ends** | **600 ends** | **105 ends** | **71 ends** | **268 ends** |
| N29 | every main road (class 0-2) belongs to the one connected network (pieces at the border of the landscape apart) | **2 pieces** | 0 pieces | **1 pieces** | **4 pieces** | 0 pieces |
| N30 | every place of the must-reach list lies on the main network (a road within 150 m) | **2 places** | **4 places** | 0 places | 0 places | **11 places** |
| N31 | the restoration of the main roads finds nothing left to take back (a dry run on the finished network) | 0 stretches | **1 stretches** | 0 stretches | 0 stretches | 0 stretches |
| N23 | every lane and every junction path is free of solid objects (samples every 2 m, a 2.5 m x 3 m box up to 3.4 m) | **632 samples** | **341 samples** | **82 samples** | **173 samples** | **567 samples** |
| N22 | the two road ends of every joint are joined by road surface (no hole between a deck end and the road) | 0 joints | **1 joints** | 0 joints | **1 joints** | **2 joints** |
| N26 | no bare wedge (under 5.5 m wide) beside a deck at a fork lies 1.2 m or more below the road | **264 wedges** | **191 wedges** | **38 wedges** | **52 wedges** | **261 wedges** |
| N27 | (note) no bare wedge (under 5.5 m wide) at any other fork lies 1.2 m or more below the road | **60 wedges** | **49 wedges** | **18 wedges** | **23 wedges** | **72 wedges** |
| N08 | no road end is a tapered tip or cap (every end has a turning area) | **123 ends** | **177 ends** | **9 ends** | **6 ends** | **133 ends** |
| N19 | no stretch of road is squeezed under two truck widths by a tight bend (metres) | **64.52 m** | **85.96 m** | **4.8 m** | **7.9 m** | **74.2 m** |
| N10 | road length steeper than 1.3 x the class grade (share of all road length) | 0.92 % of length | 0.69 % of length | 0.93 % of length | **1.23 % of length** | 0.88 % of length |
| N11 | no step in a road's height profile (2 m + 30 % of the segment) | **33 steps** | **30 steps** | **8 steps** | **18 steps** | **24 steps** |
| N12 | no bend tighter than the half width of its road | **728 bends** | **594 bends** | **86 bends** | **121 bends** | **743 bends** |
| N13 | no two roads cross at the same height without a junction | 0 crossings | 0 crossings | 0 crossings | 0 crossings | **1 crossings** |
| N14 | no road leg lies over another one without a deck | **5 stretches** | **2 stretches** | **2 stretches** | **1 stretches** | **5 stretches** |
| N28 | a truck fits under every deck that runs over a road (surface 4.7 m above the road under it) | **122 decks** | **44 decks** | **23 decks** | **28 decks** | **83 decks** |
| N40 | no road of the data is missing from the result (every 6 m of every input road lies within 24 m of a road of th | **1122 m** | **1752 m** | **114 m** | **216 m** | **1236 m** |
| N15 | no road runs through a lake (metres of road at or below the water level) | **45 m** | **5 m** | 0 m | 0 m | **5 m** |
| N16 | no road crosses a river without a bridge deck | **2 crossings** | **1 crossings** | 0 crossings | 0 crossings | 0 crossings |
| N17 | every road lies inside the landscape | 0 roads | **1 roads** | 0 roads | 0 roads | 0 roads |
| N20 | every OSM bridge of 20 real metres or more that lies on a road is a deck, at least as long as its class minimu | **38 bridges** | **17 bridges** | **3 bridges** | **9 bridges** | **28 bridges** |
| G01 | road edge buried under the ground (share of the measured edge) | **0.2 %** | 0.08 % | **0.13 %** | **0.18 %** | **0.15 %** |
| G02 | road edge floating over 3 m (share of the measured edge) | **0.02 %** | 0.01 % | 0.01 % | **0.03 %** | **0.03 %** |
| G03 | no spot where the road is buried or floating by more than 3 m | **100 spots** | **67 spots** | **17 spots** | **26 spots** | **127 spots** |
| G06 | junction surface under the ground by more than 15 cm (share of all junction surface) | **0.16 %** | **0.1 %** | **0.27 %** | **0.53 %** | **0.11 %** |
| G04 | the carve moves no ground vertex by more than 60 m | **61.38 m** | **66.11 m** | 50.66 m | **64.48 m** | **66.16 m** |
| G07 | the span under a bridge deck is open (clearance under the middle, the river bed where a river crosses) | **66 spans** | **96 spans** | **18 spans** | **30 spans** | **52 spans** |
| M01 | hairline cracks between surfaces | **803 findings** | **1070 findings** | 103 findings | 119 findings | **962 findings** |
| M02 | gaps of 0.5 m or more between pieces that should meet | **176 findings** | **215 findings** | **17 findings** | **21 findings** | **223 findings** |
| M03 | height steps of 12 cm or more at a seam | **396 findings** | **357 findings** | **66 findings** | **61 findings** | **356 findings** |
| M04 | ground covered twice over 4 m2 or more (z-fighting) | **1701 findings** | **2046 findings** | **96 findings** | **99 findings** | **2132 findings** |
| M05 | bare slits (under 3 m wide) of 1 m2 or more enclosed by road surface (wider enclosed ground is an island betwe | **39 findings** | **67 findings** | **8 findings** | **9 findings** | **68 findings** |
| M06 | triangles turned upside down (a folded strip) | **362 findings** | **420 findings** | **35 findings** | **30 findings** | **418 findings** |
| M07 | edges shared by three triangles or more | **824 findings** | **975 findings** | **87 findings** | **103 findings** | **943 findings** |
| M08 | road surface steeper than 50 degrees (share of the whole road surface) | **0.05 %** | **0.04 %** | **0.04 %** | **0.07 %** | **0.04 %** |
| M12 | wing walls of tunnel portals keep out of every road | 0 wing walls | 0 wing walls | **1 wing walls** | **1 wing walls** | 0 wing walls |
| S01 | the hill stays over every tunnel (no tube pokes out of the slope) | **5 tunnels** | 0 tunnels | 0 tunnels | **1 tunnels** | 0 tunnels |
| T01h | every connector follows the pad's heights (30 cm and 12 % of the height range of the surface under it) | **108 connectors** | **77 connectors** | **17 connectors** | **26 connectors** | **39 connectors** |
| T06 | every free end is a dead end with a turning area or a border exit | **185 ends** | **245 ends** | **19 ends** | **15 ends** | **181 ends** |
| T08 | sight distance is computed on the carved heights, never longer than the visible road (it goes on past a road's | 0 stations | **267 stations** | 0 stations | 0 stations | 0 stations |
| T15 | no two connectors run along each other the same way for more than 2 m unless they share a start or an end | **3900 pairs** | **5526 pairs** | **228 pairs** | **141 pairs** | **5491 pairs** |
| T14 | no road segment under 6 m next to a junction unless it is a structure joint | **580 roads** | **946 roads** | **39 roads** | **43 roads** | **669 roads** |
| T16 | every give-way and stop control has a stop line station on its approach | **20 arms** | **20 arms** | 0 arms | **2 arms** | **26 arms** |
| T17 | (extra) a road narrower than 5.6 m has a passing place at least every 500 m (the road is flagged otherwise) | **35 roads** | **13 roads** | **12 roads** | **22 roads** | **55 roads** |
| T22 | (note) no road has both ends at one junction (a vehicle on such a loop is its own rival at the junction) | **253 roads** | **279 roads** | **19 roads** | **22 roads** | **276 roads** |

himachal: 82 tests, 41 failed, 0 critical; nepal_west: 82 tests, 41 failed, 1 critical; ladakh: 82 tests, 34 failed, 0 critical; ladakh_zoji: 82 tests, 39 failed, 0 critical; uttarakhand: 82 tests, 40 failed, 0 critical
