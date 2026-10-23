# Road connectivity: one drive from the lowlands to the snow

Producer, 2026-10-23: "i also want people to drive till the far end where snow is". The main roads of the Uttarakhand map have to be ONE network from the lowlands (Haridwar, Dehradun) to the high roads (Badrinath, Gangotri, Gaurikund for Kedarnath, Joshimath / Auli, Harsil, Chopta, Munsiyari, Dharchula - Gunji - the Adi Kailash road end, the highest road of the map).
Register row I112 in `Docs/HTS_WORLDGEN_PLUGIN.md`. Written by the connectivity side session of the roads session, 2026-10-23.

## Status, in plain language

**What was wrong.** The roads of the map were not one network. 277 pieces, the biggest holding three quarters of the road. **14 of the 23 places on the producer's list could not be reached from Haridwar by the main roads**: Rishikesh, Dehradun, Mussoorie, Nainital, Karnaprayag, Joshimath, Auli, Badrinath, Mana, Gangotri, Harsil, Gaurikund (the Kedarnath road end), Guptkashi, Chopta Chatti. 78 pieces of numbered road (2,150 real km, 30 % of all numbered road; 66 of them away from the border of the map) hung in the air, cut off from the main network, and even where everything was connected the highways had holes: from Haridwar to Rishikesh the shortest drive was 146 km (through Dehradun and round the Mussoorie road) instead of 24 km. 206 gaps in numbered roads (907 real km of numbered way in all) could only be driven round by a detour longer than three times the gap plus 2 km, 103 of them not at all.

**Why.** The OpenStreetMap data is fine: its trunk, primary and secondary ways form one connected piece that reaches every place. The breaks are made by our own data chain, almost all of them (202 of 214, 94 %) in `finalize_roads.py`: dead-end clean-up that eats a whole highway piece by piece ("stub cascade", 90 breaks, 395 real km of gap), junction pads that swallow the roads of a town ("inside a pad", 79 breaks, 465 km), short pieces under 30 m (16), and "trimmed away" (10). 11 are made before that (`network.py` overlap removal and router), 1 in the plugin (table below).

**What was done.** A new stage in the plugin takes the main roads back from the road itself: the numbered ways of the OpenStreetMap data, built by the same rules as the chain's network (the "skeleton", `Tools/roads/numbered_roads.py`), are laid next to the network the plugin has just prepared; wherever a numbered stretch is missing and the network needs it (it joins two pieces, or the drive round the gap is more than three times the gap plus 2 km), the stretch is added as a road, along the real line, and joins the roads at its two ends. A numbered road that ends in the open walks along the skeleton to the next numbered road and closes the gap. The same stage runs a second time after the steps that cut roads again (stacked hairpin legs, crossings, decks). It is a fixed point: a further run on the finished network finds nothing to add (test N31).

**Result (the whole map, the plugin's own run, `-NoRestore` against the stage):**

| | before | after |
|---|---:|---:|
| pieces of the road network (components) | 277 | 192 |
| main network, real km of road (share of all road) | 23,077 (74 %) | 28,790 (90 %) |
| numbered roads in the main network | 5,095 of 7,248 km (70 %) | 8,045 of 8,053 km (99.9 %) |
| places of the list not on the main network | **14 of 23** | **0 of 23** |
| numbered pieces cut off from the main network (the ones at the border of the map apart) | 66 (78 with them, 2,150 km) | 0 (one 8 km piece at the border) |
| breaks in the numbered ways (an uncovered stretch that touches two pieces) | 139 (111 over 30 m) | 0 |
| gaps whose drive round is longer than 3 x the gap + 100 game m | 206 regions (907 real km) | 1 (0.7 km) |
| gaps with a drive round over 20 / 50 / 100 real km | 160 / 122 / 115 | 0 / 0 / 0 |
| main road ends in the open outside every place (N06) | 3 | 3 |

Drive from Haridwar along the roads of the generated network, real km (the third column: the numbered roads alone, the road the data itself has):

| to | before | after | numbered roads only |
|---|---:|---:|---:|
| Rishikesh | not reachable | 25 | 27 |
| Dehradun | not reachable | 47 | 53 |
| Mussoorie | not reachable | 68 | 73 |
| Nainital | not reachable | 183 | 248 |
| Joshimath | not reachable | 221 | 235 |
| Badrinath (NH7 road end) | not reachable | 250 | 268 |
| Gangotri (NH34 road end) | not reachable | 214 | 235 |
| Harsil | not reachable | 193 | 214 |
| Gaurikund (Kedarnath road end) | not reachable | 188 | 201 |
| Chopta Chatti | not reachable | 203 | 197 |
| Munsiyari | 320 | 317 | 347 |
| Dharchula | 350 | 341 | 372 |
| Gunji | 411 | 402 | 435 |
| Adi Kailash road end (NH9, highest road) | 438 | 429 | 465 |

The routes follow the real corridors: within 3 % of the numbered roads alone (Chopta Chatti) or up to 25 % shorter (Nainital: the lanes give a shortcut).

**What it costs.** 438 stretches were added (96 join pieces, 306 close a long detour, 36 close road ends): 51 game km were inserted, a fifth of it is cut away again by the later steps, **724 roads stay in the finished network, 773 real km** (40.7 game km, 2.4 % of the road of the map); the generator needs 8 s more. The meshes around them are not clean: **about 4,000 more defect entries** in the register (33,332 -> 37,328, two whole-map runs of the same binaries with and without the stage), 4,300 entries that the run without the stage does not have lie within 25 m of a restored road, half of them around 25 of the 383 restored stretches (a 14 m wide dual carriageway through a village with a crossing every 30 m makes 11 junction surfaces that overlap; hairpins make stacked legs); 68 stretches have no new defect at all. Acceptance, with the stage against without: N29, N30, N31 pass (new); N11 (a step in a road's height profile) 0 -> 28 and G02 (road edge floating over 3 m) 0.01 -> 0.03 % (limit 0.02) are new failures; M04 2,124 -> 2,650, M07 1,209 -> 1,421, M03 297 -> 352, M06 435 -> 465, M05 48 -> 60, G03 63 -> 122, N28 47 -> 76, N26 221 -> 247 get worse; N07 18 -> 14, N20 38 -> 28, N21 308 -> 286, N22 3 -> 2 get better. **28 restored pieces (0.9 game km) climb more than 40 %**: hairpin legs where the two roads the piece joins lie 10 to 22 m apart in height.

**What is open.** (1) The 28 steep pieces and the mesh defects in the dense places above (the pad and mesh work of the other sessions: overlapping junction surfaces of wide roads 30 m apart; the right fix for the steep pieces is to restore the missing leg of the hairpin first). (2) Three main road ends in the open (N06) at (-5121, 8047), (-7761, -2724), (-8067, 1640): two of them within 90 m of the border strip, one 370 m inside the west border: ends of the data. (3) The chain itself still cuts the roads (finalize and `network.py`): the stage repairs what it cuts, it does not stop it; with `HTS_STUB_CHAIN=1` (the regions session's rule, now the default of `finalize_roads.py`) the cascade breaks are fewer, see "The chain and the stage" below. (4) Skeletons for the other regions: `numbered_roads.py` takes `HTS_REGION=<region>`; without the file the stage does nothing (as before).

**Independent check** (map-accuracy session, `scratch/accuracy/run_accuracy.py` on `scratch/conn/runs/p_cut/net_prepared.json`, 2026-10-23 17:10): against the uk71 baseline 0 gates worse, 18 better. 27 of 27 well known town pairs have a route (uk71: 12), NH7 / NH9 / NH34 / NH109 / NH309 / NH334 / NH707A are one piece each (OSM: 4 / 13 / 11 / 5 / 3 / 14 / 2), Haridwar - Rishikesh 26 km (signposted 24), Haldwani - Almora 65 km (353 on uk71), loose NH / SH / MDR ends 55 (133), none touching another piece. Not changed by the stage and not meant to be: hill roads stay 20-40 % shorter than the signposts (the 1:19 squeeze). Details: `Docs/MAP_ACCURACY.md` section 4.

## Where the breaks came from

Method: every numbered OpenStreetMap way (class 0-2) is sampled every 3 game m; a sample is covered when a numbered road of the stage's network lies within 8 m (a raster of 2 m cells). Uncovered samples are joined into regions over the way graph (`scratch/conn/cuts.py`); a region that touches roads of two or more pieces of the network is a CUT; a region inside one piece is a redundant gap (a missing parallel road or loop), a dead end, or a detour (`detour_gaps.py` measures the drive round the gap along the roads of the network). Each sample knows the first stage that lost it (the raw network of `network.py` + router, `finalize_roads.py`, the plugin) and the reason the loss book of `finalize_roads.py` gives. Whole map, network of 2026-10-23 without the stage, breaks of 30 game m (570 real m) or more: 111 cuts of two pieces and 103 detour regions with no way round:

| first lost at | reason (loss book) | breaks | gap, real km |
|---|---|---:|---:|
| finalize | stub (cascade): a dead-end piece is removed and the next one becomes a dead end | 90 | 395 |
| finalize | inside a pad: the junction pad of a town swallows the short roads | 79 | 465 |
| finalize | stub under 30 m | 16 | 32 |
| finalize | trimmed away | 9 | 25 |
| finalize | crowded pad / overlap pass / island / levels do not meet / no entry | 8 | 17 |
| network.py / router | inside a pad, no entry, levels do not meet, trimmed away, stub, level clearance, island | 11 | 16 |
| plugin | inside a pad | 1 | 1 |
| **all** | | **214** | **952** (the regions include side branches) |

After the stage one break is left (0.7 km, `inside a pad`). `scratch/conn/cause_table.py` makes the table for any run.

Other causes that were looked at and are NOT the reason of a break: the dual-carriageway rule of `network.py` (it keeps the carriageway that runs east or north and drops the other: 2,433 of 10,714 numbered ways) leaves the skeleton in 193 pieces instead of 32, but the pieces are joined by the skeleton's own graph (free ends join the nearest road within 60 m); at the NH34 north of Haridwar the two carriageways begin 35 m apart and that join was what closed the road.

## The stage

`HtsNetworkOps::RestoreMainRoads` (`HtsNetworkSimplify.cpp`, options `FHtsRestoreOptions` in `HtsNetworkOps.h`), called from `FHtsRoadMesher::PrepareNetwork` twice: after the links and the dead-end clean-up (`RestoreStep`), and a second time after the stacking, crossing, water, deck and late-link steps with a grade relaxation, crossing split and stacking run once more for the new roads.

1. **Skeleton** (`Tools/roads/numbered_roads.py`, file `Data/Generated/<region>/kumaon_roads_numbered.json`, found by the plugin next to the other inputs or with `-Skeleton=`): every way of class 0-2 and the lower ways whose ref is a highway number (`NH`, `SH`, `MDR`), built like `network.py` builds a road (the same dual-carriageway rule, border cut, chains, smoothing, resampling, terrain profile) but without the overlap removal and without the lower classes; slip roads carry `|link` at the end of the surface text so that they stay apart from the carriageway. Uttarakhand: 6,983 roads, 9,860 real km, one connected piece (13 with 60 m joins).
2. **Coverage**: a skeleton point is covered when a road of the network of class up to the skeleton road's class (at least 2) lies within `CoverM` 6 m in plan.
3. **Connect** (Dijkstra from all covered points that touch uncovered ones, over the uncovered skeleton points; slip roads cost 3 times): where two such paths meet they make a candidate stretch between two contacts on two different roads. A free end of the skeleton joins the nearest point of another skeleton road within `SkeletonJoinM` 60 m (by a short edge costing 1.5 times). Candidates are taken shortest first and a stretch is made when (a) its two contacts are in two different components (Kruskal: the shortest set that joins what the data can join), or (b) they are in one component and **the drive between the two contact roads is longer than `DetourFactor` 3 x the stretch + `DetourM` 100 game m** (a bounded Dijkstra over the junction graph of the network, `FDriveGraph`; a contact on a stretch of this round is judged in the next round). The stretch runs along the skeleton, its height from one road's height to the other's, and starts and ends exactly on the roads it joins (at a road end within 6 m, 18 m for a deck, it joins the junction of that end; a contact in the middle of a road cuts the road there, `HtsNetworkOps::SplitRoad`, so that the topology repair makes the node: two stretches that end at the same point, the two carriageways of a dual road, were no free ends for the snapping step and became an island). Up to five rounds, each ends when nothing was added.
4. **Ends**: a numbered road end in the open (no junction record) walks along the skeleton away from its road (at least `DeadM` 20 m) to the first numbered road it meets again, and takes the stretch when it is at most `LoopMaxM` 600 m. A walk that finds no road is a real dead end (the skeleton ends there too) and stays; an end within 40 m of the border of the landscape stays.
5. Everything the stage adds is a plain road of the skeleton's class, width, ref and name; the topology repair, the width step and the snapping that follow make the nodes.

Switches of `-Task=Generate` (and `-PrepareOnly`, the network alone in 30 s): `-NoRestore`, `-NoRestoreConnect`, `-NoRestoreDetours`, `-NoRestoreEnds`, `-RestoreDetour=<game m>`, `-RestoreCover=<m>`, `-RestoreLoop=<m>`, `-Skeleton=<file>`, `-MustReach=<file>` (default `must_reach.json` beside the places file), `-Lat0= -Lon0=` (the map centre, for a build copy whose project settings do not name the region: the must-reach places are given as latitude / longitude). Debugging: with the environment variable `HTS_DEBUG_RESTORE_DIR=<folder>` the network before every round is written there, every candidate and every end is logged, and the restored roads carry the name `RESTORED` (the pictures of `scratch/conn/cutplot.py` show them in magenta).

## Tests

- **N29** every main road (class 0-2) belongs to the one connected network (the piece with the most road), except pieces that touch the border of the landscape. Runs when the run has places (`-Places`) or a must-reach list.
- **N30** every place of `Data/Regions/<region>/must_reach.json` (name, lat, lon, role; the 22 places of the producer's list, written from `kumaon_places.json`) has a road of the main network within 150 m.
- **N31** the stage, run once more on a copy of the finished network, finds nothing to add (stretches that join, close a detour or close an end): a main road that a later step took away again shows here.
- Bench (`HtsSelfTestRestore.cpp`, group `restore`, 7 scenarios): `restore_joins_two_pieces` (a highway in two pieces with 300 m missing, a bowl in the skeleton: the road takes the bowl), `restore_detour_closed` (the pieces are joined by a lane that goes round 880 m for a 200 m gap: the gap is taken back), `restore_detour_short_kept` (a lane of 280 m: nothing), `restore_end_closes_loop` (an end 260 m before another numbered road: the ends step), `restore_real_dead_end_stays`, `restore_border_end_stays`, `restore_none_without_skeleton` (N29 and N30 must fire: the detectors see the break). With `-NoRestore` in the bench (new switch) the positive ones fail (11 checks), the negative ones pass. The whole bench: 219 scenarios, 40,678 checks, 0 failed (an earlier run the same day had 3 failed checks, `link_same_ref_close_leg` and `roadgraph_sight_through`; they failed the same way with `-NoRestore`: changes of other sessions, fixed since).
- Analysis tools (not part of the product, `scratch/conn/`): `cuts.py` (regions of uncovered OSM ways, their stage and reason), `detour_gaps.py` (drive round a gap), `transitions.py` (covered but not joined), `route_len.py`, `skel_route.py` (routes from Haridwar), `eval_run.py` (the numbers of one run), `cause_table.py`, `newdefects.py` (new defects next to restored roads), `cmp_tests.py` (two acceptance tables side by side), `probe_area.py` (one place: skeleton against network).

## The chain and the stage

The stage works on the chain's network as it is; whatever the chain does better, the stage has less to do. Two facts for the sessions that own the chain:
- `finalize_roads.py` is the cause of 94 % of the breaks (above): the cascade of dead-end stubs, the pads that swallow a town's roads, pieces under 30 m. Measured with the chain-aware stub rule (`HTS_STUB_CHAIN=1`, regions session, the default of `finalize_roads.py` now; finalize and structures run into a private folder, 34 min on the busy machine): 87,379 roads (82,034 with the old rule); roads of class 0 / 1 / 2 lost at "stub (cascade)" 1,677 / 1,554 / 2,556 -> 528 / 427 / 623, at "stub under 30 m" 633 / 368 / 462 -> 425 / 225 / 273; "inside a pad" is unchanged (4,410 / 2,565 / 2,571). Through the plugin WITHOUT the stage that network has 261 components (277), 76 % of the numbered km in the main network (70 %), 12 of the 23 places still off it (14: Rishikesh and Dehradun are in now); WITH the stage 192 components, 99.9 %, 0 places off, N29 / N30 / N31 pass. So the chain fix removes about a third of the problem, the pads ("inside a pad") and the rest need the stage.
- `network.py`'s dual-carriageway rule keeps one carriageway per direction pair by the direction of the way: where OpenStreetMap maps the two sides in pieces of different length (the NH34 north of Haridwar, 35 m) the kept side has a hole that the dropped side would have closed. The skeleton does not repeat the hole (free ends join within 60 m); the chain does.

## Known limits (shortcuts)

- The drive graph ignores one-way roads and turn bans (a detour is judged on lengths).
- The height of a restored stretch runs in a straight line between the heights of the two roads it joins; the contact is the road nearest in plan. At stacked hairpin legs it can be the other level: 28 pieces climb more than 40 %. Two tries did not help (coverage that also asks for the height within 12 m: 25 pieces, more metres, one numbered piece stays cut off; a contact chosen by height among the roads within 6 m: the same 28, the right level has no road there). The way to fix them is to restore the missing leg of the hairpin first.
- A numbered stretch is only restored where the network has no road within 6 m of the skeleton: a numbered road that exists but is not joined to its neighbours (two roads whose ends are 3.5 to 6 m apart) is not seen by the connect step; 21 such transitions of 4,453 along the skeleton were measured, the ends step catches the ones with a free end.
- Dead ends of the data stay (the skeleton ends there too): about 28 interior ends of the numbered roads (tails of 20 to 60 m, branches of 200 to 650 m, seven where the skeleton has no way at all).
- The cut of a road where a new end lands in its middle (two new ends at one point are no free ends for the snapping step; without the cut the pair was an island of 93 m, NH9 at (1035, 6040), found on the network of the chain-aware stub rule, N29 failed) is tested on the whole map only: no bench scenario reproduces it (two carriageways with their ends 3 m apart, or with one foot for both, pass without the cut too). N29 on a whole-map run is its test.
- The stage needs the skeleton file; a region without it is generated as before.
