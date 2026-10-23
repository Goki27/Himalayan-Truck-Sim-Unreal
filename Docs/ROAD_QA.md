# Road QA - how the plugin proves that the roads are right (2026-10-22)

Producer, 2026-10-22: "why can't we solve this at once, why does the plugin not find it, why do I have to tell it again and again, I cannot keep checking the whole map; the pro road plugins on Fab are perfect, nothing like this happens".

## What the research says (read 2026-10-22)
No vendor publishes the rule list of its road tool (Road Creator Pro, Procedural Road Toolkit and the other Fab listings only state snapping, slope / curvature checks against design guidelines, terrain conforming and intersection libraries). What is documented, and what the professional map tools and the autonomous-driving map community do:

| principle | source | what it means for us |
|---|---|---|
| Validate the **end of the tool chain**, not each stage: a correct map picks up errors in conversions and extractions | [Maierhofer, Ballnath, Althoff, formal map verification and repair (CommonRoad)](https://pypi.org/project/commonroad-scenario-designer) | the checks run on the FINAL mesh, furniture and graph (tests M, F, N22-N25), never on the input of a stage |
| Check road, lane and **junction level** consistency and the **graph**: predecessor / successor links, adjacency, reachability, connected components; lane-level connectivity breaks are 56-61 % of the errors in production datasets | [ISPRS 2026, graph-based OpenDRIVE checker](https://isprs-archives.copernicus.org/articles/XLIX-B4-2026/417/2026/) | N06 / N07 / N21 / N22 (nothing ends in the open, every joint joined), the lane graph's components (T-tests) |
| **Geometric continuity at every contact point** of two roads, and lane **gaps**: about 20 % of the datasets examined had significant lane gaps | [ASAM QC-OpenDRIVE rule road.geometry.contact_point, as cited in a 2025 paper](https://link.springer.com/chapter/10.1007/978-3-032-07132-3_7); [TUM, Schwab / Kolbe lane connectivity](https://mediatum.ub.tum.de/doc/1751566/1751566.pdf) | N22 (two ends of a joint joined by surface), N24 (road under every lane sample), M02 / M03 (gaps, steps at seams) |
| Verification **and automatic repair** in one tool; a checker that only lists is not enough | CommonRoad scenario designer (above) | every check that can repair does (dead ends removed or linked, joints bridged, walls in a lane removed, furniture off the road) |
| Crossings need a **node or a layer**: a road crossing a road without either is an error, bridges and tunnels are the legitimate exception; a road ending on a road with a different layer is not | [JOSM validator tickets #9304, #9819, the JTS-based crossing check](https://av.tib.eu/media/59526) | N13 / N14 / N16 (crossings, stacked legs, rivers without a deck) |
| Guardrails are placed on **offset splines** and **trimmed where they meet other geometry**; the junction mouth is a computed shape; barrier installations at intersections are checked against sight distance, a barrier terminal needs a clear run-out of 18.5 m x 6 m, slopes of side roads are "transverse slopes" a driver meets head-on | [Fab listings](https://www.fab.com/listings/f205fd21-1428-4a4b-b067-a46d1a2fe86f); [Austroads ASBAP SBTA21-003](https://austroads.com.au/__data/assets/pdf_file/0034/615877/ASBAP_Technical_Advice_SBTA21-003_Run-out_Areas_for_Barrier_Terminals.pdf); [Kentucky Roadside Design](https://transportation.ky.gov/Highway-Design/Highway%20Design%20Manual/Roadside%20Design.pdf) | F01 (furniture never on a surface) and N23 (nothing solid in a lane or across a junction path, any height up to 3.4 m) |
| A drivability test by **driving** (the lane-validation patents use vehicles on routes) | [USPTO real-time lane validation](https://image-ppubs.uspto.gov/dirsearch-public/print/downloadPdf/11644846) | the plugin's own lane audit (below) and the truck autopilot (`Docs/DRIVING.md`) |

The lesson the research and our own week agree on: a list of tests that was written from the defects we had already seen cannot find the next kind. What can is (1) an **independent end-to-end audit that drives the final result** and (2) a **catalogue of edge cases with one regression scenario each**.

## The lane audit (`HtsDrivability.h`, tests N23 - N25)
After the final mesh, the heal, the furniture and the lane graph (`-RoadGraph`) exist, the plugin drives every lane centre of every road and every connector of every junction, one sample every 2 m (1.9 million samples on the Uttarakhand map), and tests a truck box (2.5 m wide, 3 m long, from 0.3 to 3.4 m over the lane) against the final geometry:
* **blocked** - a triangle of the structures (parapets, piers, end walls) or of the furniture (barriers, rails, stones, rocks) inside the box. Walls, barriers, rails and rocks that stand on the lane (lowest point within 1.2 m of it, not taller than 2.5 m) are **removed**; tall objects (piers) and things over the lane (a deck 2.8 m above it) are reported, never removed.
* **hole** - no road surface under the sample (a raster of all road surfaces, 1 m, two height layers).
* **step** - the mesh height jumps by 0.9 m or more within 2 m beyond what the design profile does.
Roads of one or two lanes are tested along their middle (a truck keeps to the road; the lane offsets of a narrow road put the box against the parapet).
Result on uk58: 0 holes and 0 steps on all road lanes; 308 samples on roads were blocked (7,424 structure triangles and 21 furniture triangles removed), 166 samples stay blocked (low-clearance decks of stacked legs, tall objects). The junction paths of the lane graph cross notches of the pad outlines in 46,065 samples: that is the traffic plugin's business (pad shape against its Bezier paths) and is only counted.

## Edge-case catalogue and where each is covered
| # | edge case | detector | repair | regression scenario (`Task=SelfTest`) |
|---|---|---|---|---|
| 1 | road ends in the open, away from any place | N06 N07 N21 | late link, removal (`DropDeadEndStubs`) | `lost_end_branch_removed`, `lost_end_late_link`, `lost_end_place_kept` |
| 2 | two road ends face each other with a hole between (deck and road, collapsed short road) | N22 | pad up to 20 m, road of its own 20-120 m (`BridgeJointGaps`), connector strip | `joint_gap_far_ends_joined` |
| 3 | posts, rails, walls on a road surface | F01 | `RemoveOnRoad`, offset from the real surface | `furniture_beside_road` |
| 4 | wall / barrier / rock in a lane or across a junction mouth, any level | N23 | `FHtsDrivability::Run` removes | `drivability_wall_in_lane` |
| 5 | bend tighter than a truck turns | N12 N19 | `OpenBends` (curvature-limited, crossing-safe) | `bend_opened_to_truck_radius` |
| 6 | climb a truck cannot make (30 %) | N10 | `RelaxGrades` (ends fixed) | `grade_limited_to_truck_climb` |
| 7 | grass / bare texture on the road | `audit_grass_mask.py` | masks measured from the surface edge | (data check) |
| 8 | hole in a junction pad, island between arms | M05 pockets | heal fills holes up to 260 m2 | `junction_*` scenarios |
| 9 | crossings without node or deck, rivers without deck | N13 N14 N16 | stacked legs, water decks, OSM bridges | `geometry_*`, `bridges_*` scenarios |
| 10 | steps / cracks / overlaps at seams | M01 - M07 | seal bridges, strip cover; the rest is open (below) | `junction_*` scenarios |
| 11 | road bands of two arms on top of each other beyond a pad (a fork whose arm bends away) | M04, `scratch/band_scan.py` | `ComputeTrims` fork bands (`-NoForkBands` shows the rule) | `junction_y_30deg`, `junction_tangent_branch`, `junction_hairpin_joint` |
| 12 | bare wedge 1-5 m wide between two arms of a fork, 1.2 m or more below the road (a pit with vertical walls) | N26 (beside a deck), N27 (elsewhere) | `FHtsPadBuilder` wedge paving (`-NoPadWedge`) | `link_same_ref_steep`, `water_river_under_junction`, `terrain_rolling_noise` allow N26 |
| 13 | a road runs under a deck with less room than a truck needs (the underside 0.7 to 3.3 m over the lane): a truck drives into the deck | N28 (network only), N23 (the lane audit) | `HtsNetworkOps::LiftDecksOverRoads`: the deck is lifted until its surface is 4.7 m over the road under it (`-NoClearance` shows the rule) | `clearance_low_overpass`, `clearance_high_overpass_untouched`, `clearance_viaduct_pieces_meet_over_road` |
| 14 | an abutment block stands in the lane of the road under a node where two decks of one viaduct meet | N23 | no abutment where another deck of the same height goes on (`ContinuedEnds`) | `clearance_viaduct_pieces_meet_over_road` |

## Open, stated honestly (uk58)
N05 25 arms ending 30-42 m from their junction centre, N08 105 tapered ends, N12 637 bends (hairpins the 12 m shift cannot open: legs too close), N15 5 m of road in a lake, N20 / G07 OSM bridges (bridges session), G01 / G03 / G04 / G06 ground against roads, M01 - M07 mesh seams (hairline cracks, 0.5 m gaps, z-fighting overlaps of equal surfaces, folded triangles), N23 166 samples (low-clearance decks of stacked legs: the 1:19 squeeze puts the legs 2.8 - 3.7 m apart, a truck needs 4.5 m).
