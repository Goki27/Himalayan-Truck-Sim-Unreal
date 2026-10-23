# Bridges and road structures - what we build, what is missing, what players and real roads show, and the proposal

Research note for the producer, Cargo Craft Games. Project: Himalayan Truck Sim (Unreal Engine 5.8, PC only, real Uttarakhand roads).
Written 2026-10-21. Question (producer, 2026-10-21): "does our plugin handle bridges as of now because I don't see much of the bridges; if not add that and add bridges where they are".
Status: audit and proposal (sections 1 to 10), and the first slice built on 2026-10-21 and 22 (section 11): the span opening under every deck, OpenStreetMap bridges as decks, the water window. The style kit, culverts and streams, signs and landmarks (slices 2 and 3) are not started.

## 1. The answer in short

**Yes, the plugin handles bridges. No, you do not see them, and there are four measured reasons.** (All numbers are from the whole-map run `uk18c`: 27,483 roads, 2,678 cells.)

| # | Reason | Number |
|---|---|---|
| 1 | The places where real bridges are never reach the plugin | OpenStreetMap has 8,913 bridge ways of our six road classes inside the map. 618 (7 %) end as a deck, 4,297 (48 %) as a plain road, 3,998 (45 %) have no road within 12 m. The data stage drops an OSM bridge unless the piece is 12 game metres long (= 228 real metres at 1:19) and 3 m above the ground: in the last data run 2,226 bridge or tunnel flags were dropped and 7 bridges kept. The median OSM bridge of our classes is 15 real metres = 0.8 game metres, and 59 % are under 20 real metres. |
| 2 | The bridges that exist lie on the ground | 2,106 bridge pieces, 74.4 km, median 26 m long, 76 % under 40 m. Highest clearance anywhere under the deck: median 1.0 m, 66 % under 2.5 m. 87 % have no pier at all (a pier needs 2.5 m under the deck and the first one stands 14 m from the end). They read as "a road with two walls". |
| 3 | Under short decks the river channel is filled | At the crossing the carved ground is more than 0.8 m above the river bed under 97 % of the 958 river decks (median 2.7 m above it, 100 % of the 840 decks shorter than 40 m). Open issue I46 in the register is the cause: the 6 m abutment platform at each deck end is carved like a road with fill slopes that run into the span. |
| 4 | One style, one material | Flat slab, solid wall 0.95 m high, box piers, box abutments. The STRUCT material slot has no instance of its own and falls back to one concrete (`M_HTS_Concrete`). |

**Small crossings have no structure at all.** OpenStreetMap waterways (stream, river, canal, ditch, drain) cross our game roads at 6,149 places. 4,603 of them (75 %) have no deck: 2,775 streams, 887 rivers (OpenStreetMap river ways; see section 6.2 for why most have no deck), 661 canals, 195 ditches, 57 drains. In 1,915 of the 4,603 the road stands 1 m or more above the natural ground at the crossing (a road dam without a culvert); 2,239 are at ground level (ford-like). OpenStreetMap knows only part of the real streams: 2,641 more places have an embankment of at least 2 m across a natural depression of at least 2 m with no mapped waterway within 30 m.

**Rivers run into embankments.** Counting exact crossings with the 632 river splines, 73 ground roads cross a river 3 to 13 m above the water with no deck (NH 18, SH 11, MDR 8, ODR 11, VIL 15, TRK 10). Acceptance test N16 passes with 0 because its window stops at 3 m over the water.

**What works well:** tunnels (headwall, arch frame, wing walls), tall viaducts on piers and long decks over a real gap read clearly as structures (section 5, sites 2, 4, 5, 8, 9 and 10).

**Bridge ends:** acceptance test N07 (a bridge or tunnel ends in the open) fails with 29 ends: 15 viaduct pieces, 8 river decks, 4 water decks, 2 tunnels (section 6.4).

**Proposal (section 9):** (1) put bridges where OpenStreetMap has them: a new plugin stage that snaps every OSM bridge, culvert and ford to the road network and builds a deck of a readable length (a 15 m real bridge is 0.8 game metres, so decks get a minimum length by class) or, for the shortest ones, a culvert; (2) open the channel under every deck (finish I46); (3) structure styles by length and class (slab, girder, truss, culvert, causeway, wing walls, parapet styles, plates, material variants); (4) new checks (a bridge style audit, a stream crossing audit, a channel check, N07 to zero). Effort about 4 to 5 working weeks for everything, 9 to 11 working days for a first slice that already shows bridges where they are. Decisions needed from the producer: section 9.6.

## 2. How to read this

**Method.** Nothing was changed. The numbers come from scripts that read the output of run `uk18c` (`scratch/uk_out/uk18c`: prepared network, carved heights, cell meshes, defect register) and the raw OpenStreetMap files of the region. The pictures are offline renderings of the generator's own meshes on its carved ground (no editor, no GPU): road surfaces grey-brown by class, structure parts cream (rails dark grey), the 632 river splines as blue ribbons, a red box of a truck (2.65 m x 9 m x 3.3 m) for scale. They show geometry only: no materials, lights, trees, furniture, signs, and no water for streams (only the 632 river splines exist as water in the game). Editor screenshots were not taken: the editor was in use by another session and the plugin sources are shared with it.

**Words.** Same scale as the other research notes: many = about 8 or more independent mentions across at least three sources; some = 3 to 7; few = 1 or 2. Confidence: strong = several independent sources; moderate = fewer or one large source; anecdotal = one post; weak = only a secondary page or a search snippet; gap = searched and not found.

**Limits, said plainly.**
- "Bridge", "deck" and "structure" mean a road piece of the prepared network with a bridge or tunnel flag.
- The crossing counts depend on the waterway data of OpenStreetMap. It is sparse for hill streams (13,297 waterway ways in the whole box, 9,134 of them streams). The real number of crossings is higher; section 6.3 gives a count that does not depend on OpenStreetMap.
- 1:19 horizontal compression moves roads by up to a few game metres. A bridge that OpenStreetMap places on a road is matched to our road within 12 m of its middle; 20 % of the "no road within 12 m" bridges have a road 12 to 20 m away, 19 % 20 to 30 m, 24 % 30 to 50 m, 11 % 50 to 64 m, the rest (about 25 %) farther or none.
- Player evidence about bridge looks is thin (section 7): the most helpful Steam reviews of road sims almost never mention bridges. The evidence behind the proposal is therefore the audit and the real roads, with the players' complaints about bridge faults (collision, blocked routes, missing supports) as hard rules.
- Reproduce with the commands in appendix A.

### 2.1 Terms in plain words

- **Deck** the part of a bridge you drive on. **Abutment** the support at each end. **Pier** a support in the middle. **Parapet** the wall or rail along the edge. **Fascia** the visible side face of the deck. **Girder** the beams under a deck. **Wing wall** a wall that angles back from an abutment or tunnel portal and holds the earth. **Truss** a steel frame along the sides of a bridge (the Bailey bridge). **Viaduct** a long bridge on tall piers.
- **Culvert** a pipe or box under a road that lets a stream pass. **Causeway, Irish bridge, ford** the road crosses the stream at ground level, over pipes or through the water.
- **Clearance** the height of the underside of a deck over the ground below it.
- **Squeeze** the 1:19 compression of distances (real kilometres are 19 times shorter in the game), 1:10 vertically.
- **Prepared network** the cleaned road network the generator builds from. **Carve** the step that reshapes the terrain to the roads. **Span opening** a cut under a deck that leaves a gap. **Pad** a junction surface. **STRUCT slot** the material slot of bridge and tunnel parts.
- **Acceptance test** an automatic check of the whole map (N = network, G = ground, M = mesh, P = pad); **defect register** the list of places the checks found, with positions; **issue register** (rows I1, I2, ...) every problem we met, its cause, the rule against it and the check; **bench** the plugin's test bench of small made-up maps.

## 3. What the plugin builds today

### 3.1 Where a bridge comes from (run uk18c: 2,106 bridge pieces, 74.4 km, 26 tunnels, 5.4 km)

| Kind in the network | Pieces | Km | Made by | Rule |
|---|---|---|---|---|
| `river` | 958 | 24.7 | Python data stage `Tools/roads/structures.py` | a road crosses one of the 632 river splines (`waterway = river` ways of 150 game metres or more, width = real width / 3 clamped to 5 to 24 m): span = river width + 2 x 7 m, at least 14 m |
| `viaduct` | 806 | 39.4 | the same stage (fill over 12 m for 40 m or more and stacked legs: 87), plugin `MarkStackedLegs` (hairpin legs stacked on each other: 362 in this run), plugin `BridgeDeepFills` (ground road over 8 m above the natural ground for 12 m or more; 10 m for village roads and tracks: 363 in the run of the register row I45; the pieces merge, the sum is not exact) | embankment too high, or one road over another |
| `water` | 338 | 9.6 | plugin `MarkWaterCrossings` (`HtsNetworkOps.cpp:2007`) | a road crosses a river spline or a lake at about the water level: deck 12 m beyond the water edge on each side, lifted 1.5 m over the water |
| `osm` | 4 | 0.7 | `structures.py` | an OSM bridge piece of 12 m or more, with 3 m clearance over the natural ground |
| tunnel | 26 | 5.4 | `structures.py` (OSM tunnel of 60 m or more, or a cut deeper than 16 m for 40 m on a class 0 to 2 road) | |

The data stage cuts every OSM bridge flag that does not pass the `osm` rule (`structures.py:167`, constants at lines 24 to 33). The comment in the code says a bridge over a drain is an ordinary road. At 1:19 every OSM bridge is a drain: the median bridge way of our classes is 15 real metres (0.8 game metres).

### 3.2 What one deck consists of (`HtsStructures.cpp`, `AddBridge`, line 105 of the working copy)

- Deck surface: the road strip itself (carriageway 4.4 to 7.2 m by class, 14 m for dual carriageways, plus the class shoulder).
- Fascia: the strip skirt hangs 0.9 m under both edges (`BridgeFasciaM`, `HtsStrip.cpp:10`).
- Underside: three columns, left edge, centre, right edge, 0.9 m under the surface.
- Parapet: both sides, 0.95 m high, 0.28 m thick, a continuous solid wall (inner face, top, outer face). No posts, no kerb, no railing type.
- Piers: every 14 m along the deck where the underside is 2.5 m or more over the ground (`HtsStructures.cpp:165`), never where another road passes under (`PierBlocked`). A column of 1.4 m x up to 4.4 m, a cap beam under the deck. Nothing else: no bearings, no girders.
- Abutments: a box at each end, down to the ground.
- No wing walls, no approach slab, no plates, no guard posts. Tunnels have wing walls (`WingLenM` 7 m); bridges do not.
- Cost: 680,200 triangles in 1,035 of 2,678 cells (2.7 % of 24.87 million), about 319 triangles per structure.
- Material: one slot `STRUCT`; the importer resolves it to `MI_HTS_Road_STRUCT` (does not exist) and falls back to `M_HTS_Concrete` (`HtsCellImport.cpp:45`). Vertex colours separate rails from columns but nothing reads them as a style.
- Rails and posts on the approach roads come from the Python furniture stage and stop at the deck (`barriers.py`: none on bridges, their rails are built with the bridge).

### 3.3 Tunnels

Headwall with the arch opening, a frame ring that stands 0.35 m proud, thick enough to sit in the hill, wing walls that follow the cutting (`AddTunnel`, line 183). Sites 9 and 10 in section 5 show that they read well. The proposal leaves them alone except for material variants. Note: at the time of writing `HtsStructures.cpp` and `.h` (tunnel wing walls that keep out of every road, a tunnel statistics struct, the normals of bridges and tunnels), `HtsAcceptance.cpp` (new tests M12 and M13), `HtsRoadMesher.*` and `HtsSelfTestWorld.cpp` carry uncommitted changes from another stage; line numbers in this note are those of the working copy of 2026-10-21 about 13:30.

## 4. Audit: the numbers

### 4.1 The 2,106 bridge pieces (`scratch/bridges/deck_stats.py`)

| | All | NH | SH | MDR | ODR | VIL | TRK |
|---|---|---|---|---|---|---|---|
| Bridge pieces | 2,106 | 366 | 314 | 157 | 462 | 621 | 186 |
| Median length (m) | 26.0 | 29.2 | 30.5 | 30.7 | 28.0 | 21.0 | 24.1 |
| Under 40 m | 76 % | 69 % | 63 % | 64 % | 76 % | 85 % | 88 % |
| Median of the highest clearance under the deck (m) | 1.0 | 1.1 | 1.5 | 1.4 | 1.1 | 0.8 | 1.0 |
| With at least one pier | 13 % | 20 % | 23 % | 20 % | 11 % | 7 % | 5 % |

Length of all bridge pieces: p10 14.0 m, p25 20.7, p50 26.0, p75 38.5, p90 64.0, p99 173.9, longest 432.1 m. Clearance (deck surface minus the lowest carved ground under the centre or the two edges, highest value along the deck): p10 0.5 m, p50 1.0, p75 3.5, p90 9.0, p99 21.6; 50 % under 1.0 m, 66 % under 2.5 m, 78 % under 4 m, 72 decks of 15 m or more. Rise over the natural ground: median 2.0 m, p90 12.9 m. Piers: 1,826 decks (87 %) have none; decks under 20 m 100 % pier-less, 20 to 40 m 99 %, 40 to 80 m 58 %, 80 m and longer 10 %. Deck carriageway widths 4.4 / 5.4 / 5.6 / 6.0 / 6.6 / 7.2 m (14 m dual).

By kind: `river` 958 pieces (24.7 km, median 20.7 m, 6 % with piers); `water` 338 (9.6 km, median 30.6 m, 1 %); `viaduct` 806 (39.4 km, median 36 m, p90 88.5 m, 27 % with piers); `osm` 4; tunnels 26 (5.4 km, median 123 m).

### 4.2 What became of the bridges OpenStreetMap knows (`scratch/bridges/osm_bridge_fate.py`)

OpenStreetMap has 12,737 bridge ways in the box (589.5 km real; 12,728 of them `bridge = yes`; 1,362 are paths, footways and bridleways that are not game roads). 8,913 are road ways of our six classes inside the landscape. Each was placed in game space and looked up in the prepared network (12 m around its middle).

| Fate | Ways | Share |
|---|---|---|
| a deck of the network within 12 m (river 294, water 169, viaduct 103, osm 52) | 618 | 7 % |
| a road, no deck | 4,297 | 48 % |
| no road within 12 m | 3,998 | 45 % |

| Class | Ways | With a deck | Road, no deck | No road | Median real length |
|---|---|---|---|---|---|
| NH | 1,430 | 198 (14 %) | 858 | 374 | 37 m |
| SH | 399 | 60 (15 %) | 235 | 104 | 30 m |
| MDR | 340 | 44 (13 %) | 214 | 82 | 34 m |
| ODR | 1,367 | 155 (11 %) | 847 | 365 | 22 m |
| VIL | 4,441 | 144 (3 %) | 1,783 | 2,514 | 10 m |
| TRK | 936 | 17 (2 %) | 360 | 559 | 8 m |

By real length: under 20 m 5,246 ways (deck 2 %), 20 to 50 m 2,185 (10 %), 50 to 100 m 863 (15 %), 100 to 228 m 334 (21 %), 228 m and longer 285 (28 %). A bridge has to be 228 real metres long (12 game metres) to pass the data stage; only 285 of the 8,913 are.

59 % of the ways (5,223) cross an OpenStreetMap waterway (stream 2,367 crossings, canal 1,469, river 1,306, drain 207, ditch 178). The other 3,690 are flyovers, rail crossings, gullies and streams that nobody mapped. Bridges over water: median 21 real metres, 49 % under 20 m.

How many could be placed? A ground road of the same class (or one class apart) within 60 m of the bridge middle, no deck there yet:

| Real length | Ways | Deck exists | Road within 12 m | Road 12 to 60 m away (shifted by the squeeze) | No road within 60 m |
|---|---|---|---|---|---|
| 100 m and longer | 619 | 148 | 210 | 164 | 97 |
| 20 to 100 m | 3,048 | 361 | 1,525 | 706 | 456 |
| under 20 m | 5,246 | 109 | 2,034 | 1,806 | 1,297 |
| Total | 8,913 | 618 | 3,769 | 2,676 | 1,850 |

So 6,445 OpenStreetMap bridges can be put on a road of our network: 2,605 of 20 real metres or more (deck candidates) and 3,840 shorter ones (culvert or small slab candidates). Many OSM bridge ways come in pairs (one per carriageway of a dual road), so the number of structures is a little lower.

Named bridges of 100 real metres or more are mostly on the Delhi-Dehradun Expressway (NH307), the Ganga Expressway and the Dehradun flyovers (the plains edge of the map); the hill roads have few names (1,138 of the 12,737 ways carry a name or a bridge name).

### 4.3 Under the deck: the channel is filled (`channel_blocked.py`, `deck_over_water.py`, `deck_profile.py`)

All 958 river decks do lie over their river (100 % have a river centre line within the river half width of the deck centre line; the deck is median 3.2 m over the water surface at its highest point over the water). But the carved ground there is not lowered into the river bed:

| Deck kind | Decks with a crossing | Carved ground more than 0.8 m above the bed at the crossing | Median above the bed | Open (within 0.3 m of the bed) |
|---|---|---|---|---|
| `river` | 958 | 926 (97 %); under 40 m: 840 of 840 (100 %); 40 m and longer: 75 % of 118 | 2.68 m | 25 (3 %) |
| `water` | 314 | 223 (71 %); under 40 m: 76 % of 290; 40 m and longer: 12 % of 24 | 1.58 m | 61 (19 %) |

The same by class (`river`): NH 96 %, SH 96 %, MDR 98 %, ODR 95 %, VIL 99 %, TRK 94 % blocked.

Example, a village deck over the Sawaldeh Nala (uid 72763, 19.9 m, VIL): road 50.1 m, river water 49.5 m, river bed 48.3 m. The carved ground under the deck is 49.6 to 49.9 m along its whole length, flat at deck minus 0.45 m. 23 m upstream and 31 m downstream the bed is carved exactly as designed (49.6 and 46.9 m). The channel is carved 23 m upstream and 31 m downstream of the deck middle and is missing at the deck. The deck lies on a dam.

Cause (register row I46, open): the first and last 6 m of every structure are carved like a road (`SpanEndsM`, `HtsCarver.cpp:35`), with fill slopes that reach 14 m sideways and into the span; `SpanTile` (`HtsCarver.cpp:1253`) is the last stage and only cuts ground that stands higher than the deck minus 0.45 m. Nothing digs the opening. A deck shorter than about 40 m is covered completely. The river bed itself is shallow (`RiverDepthM` = 1.2 m under a water surface that is 0.4 m under the lowest natural ground; the flat bed of a 6.7 m river is 4 m wide), so even a perfect channel gives about 2 m under a deck.

## 5. Audit: fifteen sites, what is visible and what is missing

Pictures are in `Docs/Research/BRIDGES_pictures/`. Position = game metres (x east, y south) and latitude / longitude. "Clearance" = highest value of deck surface minus lowest carved ground under it.

| # | Site | Class, kind, length, width | Clearance, piers | Visible | Missing |
|---|---|---|---|---|---|
| 1 | Village road over the Sawaldeh Nala, uid 72763, (-1208, 2762), 29.4755 N 79.0621 E | VIL `river`, 19.9 m, 5.4 m | 0.6 m, 0 piers | Two dark walls on a curve between two junction pads (pictures 1a side, 1b low, 1c drive); the river ribbon is upstream and downstream, not under the deck | Gap under the deck, abutments, any sign that this is a bridge; the deck is a road on a dam |
| 2 | SH-12 over the Ramganga, uid 11542, (-210, 935), 29.7894 N 79.2587 E | SH `river`, 60.5 m, 6.6 m | 4.9 m, 2 piers | A real bridge: slab edge 0.9 m deep, two small piers in the 23 m wide river, water 3 to 4 m below (picture 2) | Girders, bearings, wing walls, anything on the abutments; piers are small cream boxes |
| 3 | NH109 in a gorge, uid 266627, (1128, 2490), 29.5222 N 79.5222 E | NH `river`, 162.3 m, 7.2 m | 6.0 m, 9 piers | The road runs 162 m on a deck along and over a river in a gorge, water on both sides (pictures 3a side, 3b low) | Reads as a long road with thin rails; piers hardly visible; nothing marks it as a structure |
| 4 | NH109K viaduct, uid 266501, (4002, -136), 29.9734 N 80.0883 E | NH `viaduct`, 294.5 m, 7.2 m | 60.9 m, 17 piers | A tall viaduct on slender piers over a gorge with a river (pictures 4a side, 4b low); reads very well | Piers are plain boxes every 14 m; deck is a thin slab; 61 m of clearance (610 real m) is a data question, see section 10 |
| 5 | SH 3 viaduct, uid 266826, (4454, 625), 29.8427 N 80.1774 E | SH `viaduct`, 333.4 m, 6.6 m | 34.6 m, 21 piers | A long hillside viaduct; piers of different height, evenly spaced (picture 5) | The same box piers; no variation in span or pier type |
| 6 | Delhi-Dehradun Expressway, uid 13, (-7013, -1500), 30.2077 N 77.9185 E | NH `osm`, 401.8 m, 14 m (dual) | 9.9 m, 22 piers | One of the four decks that kept the OSM kind (the others: 190 m and 69 m on the same expressway, and a 17 m ODR deck); pictures 6a side, 6b drive: a wide deck with rails, an abutment slab at the start | One 14 m deck for two carriageways, no median, no separate carriageways |
| 7 | Village road, 30 m water deck, uid 270445, (4169, 4605), 29.1587 N 80.1212 E | VIL `water`, 30.0 m, 5.4 m | 1.0 m, 0 piers | Two walls along a curve on a hillside (picture 7) | No water, no gap, no structure under the deck: the plugin lifted it 1.5 m over a water level that the carved ground hides |
| 8 | Track over a stream, uid 270592, (1765, 5119), 29.0704 N 79.6477 E | TRK `water`, 29.7 m, 4.4 m | 2.7 m, 0 piers | A deck with rails over a blue river channel (picture 8): the best short example | Piers, abutment detail; a 4.4 m deck with 0.95 m solid walls |
| 9 | NH534 tunnel, uid 266559, (-3196, 211), 29.9137 N 78.6704 E | NH tunnel, 104.5 m, 7.2 m | - | Two portals with headwall, arch frame, wing wall; the tube; reads very well (pictures 9a side, 9b drive) | Material variants, lining detail, portal lighting (not a structure problem) |
| 10 | NH9 tunnel, uid 266601, (4872, 1386), 29.7118 N 80.2597 E | NH tunnel, 136.4 m | - | The same kit in a different hill (picture 10) | Same |
| 11 | Open end, NH107 viaduct piece, uid 217, (-1093, -3274), 30.5125 N 79.0846 E | NH `viaduct`, 34.0 m | 1.1 m | A deck that ends on grass, abutment under it (picture 11) | A road behind it, or the deck cut back |
| 12 | Open end, SH-52 viaduct piece, uid 266855, (-918, -220), 29.9878 N 79.1192 E | SH `viaduct`, 26.0 m | 0.7 m | A deck end at a bench of a hillside road (picture 12) | A road behind it |
| 13 | Open end, village river deck, uid 267501, (3408, -591), 30.0516 N 79.9714 E | VIL `river`, 20.7 m | 1.1 m | A 20.7 m deck that ends beside a wide river ribbon (picture 13) | The road on the other bank (OpenStreetMap has none: a ford or ferry) |
| 14 | Open end, SH-32 viaduct piece, uid 270088, (-1034, 1484), 29.6949 N 79.0963 E | SH `viaduct`, 8.1 m | 0.7 m | An 8 m "viaduct" of two walls on a hillside (picture 14) | Everything: it should not be a deck |
| 15 | Open end, SH30 tunnel, uid 267057, (-5112, -3326), 30.5215 N 78.2931 E | MDR tunnel, 337.7 m | - | A portal and a 338 m tube that opens to nothing at one end (picture 15) | A road behind the portal |

Picture files (all `uk18c_<name>.png`): 1a `vil_river20_side`, 1b `vil_river20_low`, 1c `vil_river20_drive`, 2 `sh_river60_side`, 3a `nh_river162_side`, 3b `nh_river162_low`, 4a `nh_viaduct_tall_side`, 4b `nh_viaduct_tall_low`, 5 `sh_viaduct333_low`, 6a `nh_expressway_osm_side`, 6b `nh_expressway_osm_drive`, 7 `vil_water30_side`, 8 `trk_water30_side`, 9a `tunnel_nh534_side`, 9b `tunnel_nh534_drive`, 10 `tunnel_nh9_side`, 11 `n07_nh217_end0`, 12 `n07_sh266855_end0`, 13 `n07_vil267501_end1`, 14 `n07_sh270088_end1`, 15 `n07_mdr_tunnel_end0`.

### 5.1 The pictures

Offline renderings of run `uk18c` (geometry only; truck box 2.65 m x 9 m x 3.3 m; blue = the 632 river splines).

![1a](BRIDGES_pictures/uk18c_vil_river20_side.png)
**1a.** Site 1, village deck over the Sawaldeh Nala, three-quarter view: two walls on a curve between two junction pads; the river runs beside the deck.

![1b](BRIDGES_pictures/uk18c_vil_river20_low.png)
**1b.** Site 1 from the bank: the deck sits on a mound; the river is visible upstream and downstream but not under the deck.

![1c](BRIDGES_pictures/uk18c_vil_river20_drive.png)
**1c.** Site 1 from the road: a truck is half as long as the whole bridge.

![2](BRIDGES_pictures/uk18c_sh_river60_side.png)
**2.** Site 2, SH-12 over the Ramganga: slab edge, two small piers, water 3 to 4 m below. A bridge that reads, with nothing on it.

![3a](BRIDGES_pictures/uk18c_nh_river162_side.png)
**3a.** Site 3, NH109 deck in a gorge: 162 m of road on a deck beside and over the river.

![3b](BRIDGES_pictures/uk18c_nh_river162_low.png)
**3b.** Site 3 looking along the deck: a long road with thin rails; the piers are hardly visible.

![4a](BRIDGES_pictures/uk18c_nh_viaduct_tall_side.png)
**4a.** Site 4, NH109K viaduct, 294 m, 17 piers: reads very well, but the piers are identical boxes.

![4b](BRIDGES_pictures/uk18c_nh_viaduct_tall_low.png)
**4b.** Site 4 from the road at one end.

![5](BRIDGES_pictures/uk18c_sh_viaduct333_low.png)
**5.** Site 5, SH 3 viaduct, 333 m on a hillside: evenly spaced piers of different height.

![6a](BRIDGES_pictures/uk18c_nh_expressway_osm_side.png)
**6a.** Site 6, Delhi-Dehradun Expressway deck (14 m wide for two carriageways) seen from above.

![6b](BRIDGES_pictures/uk18c_nh_expressway_osm_drive.png)
**6b.** Site 6 from the road at the start: a plain abutment slab, solid rails.

![7](BRIDGES_pictures/uk18c_vil_water30_side.png)
**7.** Site 7, a 30 m village deck on a hillside: two walls and nothing under them.

![8](BRIDGES_pictures/uk18c_trk_water30_side.png)
**8.** Site 8, a track deck over a stream channel: the best short example, and it is a plain slab.

![9a](BRIDGES_pictures/uk18c_tunnel_nh534_side.png)
**9a.** Site 9, NH534 tunnel from above: two portals in the hill.

![9b](BRIDGES_pictures/uk18c_tunnel_nh534_drive.png)
**9b.** Site 9, the portal from the road: headwall, arch frame, wing wall. Reads very well.

![10](BRIDGES_pictures/uk18c_tunnel_nh9_side.png)
**10.** Site 10, NH9 tunnel.

![11](BRIDGES_pictures/uk18c_n07_nh217_end0.png)
**11.** Site 11, open end: an NH deck of 34 m ends on grass.

![12](BRIDGES_pictures/uk18c_n07_sh266855_end0.png)
**12.** Site 12, open end of a 26 m SH deck on a hillside bench.

![13](BRIDGES_pictures/uk18c_n07_vil267501_end1.png)
**13.** Site 13, open end of a 20.7 m village deck beside a wide river ribbon.

![14](BRIDGES_pictures/uk18c_n07_sh270088_end1.png)
**14.** Site 14, an 8 m "viaduct" that should not be a deck.

![15](BRIDGES_pictures/uk18c_n07_mdr_tunnel_end0.png)
**15.** Site 15, a portal and a 338 m tunnel that opens to nothing at one end.

![dam](BRIDGES_pictures/sec_dam_sh_kanchula.png)
**Section 1** (section 6.3): along SH road 11304 over the Kanchula Gad at (2412, 1691). Green = natural ground, tan = earth the road stands on, dark line = road, blue line = the stream crossing; ticks every 10 m (long every 50 m) and 5 m vertically, same scale on both axes. The road stands 9 m above the natural ground at the crossing, on a bank about 140 m long.

![ford](BRIDGES_pictures/sec_ford_odr_shangarhi.png)
**Section 2:** along ODR road 29330 over the Shangarhi Sot at (-1218, 2394): the road runs through the stream line at ground level (ford-like).

**What the pictures show, in one paragraph.** Four kinds of structure read as structures: tunnels, tall viaducts, long decks over a real gap (sites 2, 4, 5), and decks over a visible river (site 8). The other two thirds (sites 1, 7, 11 to 14 and 66 % of all decks) read as a road with two dark walls: no gap under them, nothing at the ends, no sign, one grey-cream colour. The viaducts show the second weakness: piers are identical boxes every 14 m, whatever the span, the deck is a thin slab, nothing is different between a motorway viaduct and a village bridge.

## 6. Crossings without a structure

### 6.1 The waterway data

`Tools/osm/pbf_extract.py` writes `water.json` with `waterway = river` and `canal` (and lakes) only. Rivers: `build_rivers.py` takes the named `waterway = river` ways of 150 game metres or more (632 splines, width = real width / 3 clamped to 5 to 24 m). Streams, drains, ditches and brooks are not extracted, and canals are extracted but not used. For this audit all waterways were read again from the three Geofabrik files on D: (`scratch/bridges/extract_waterways.py`, 75 to 160 s per file once the scan was optimised; local files only, nothing downloaded): 13,297 waterway ways in the box, 687,476 segments, 2,138 km game (40,613 km real). By type: stream 9,134, river 1,394, canal 1,283, ditch 920, drain 358, other 208; 1,443 carry a culvert, covered or tunnel tag. Also 2,797 ford or weir nodes and 329 road ways tagged `ford = yes`. OpenStreetMap coverage of hill streams in Uttarakhand is sparse: the number of crossings is a lower bound.

### 6.2 Counts (`scratch/bridges/count_crossings.py`)

(A) **What OpenStreetMap says**: our road classes against the waterways, original geometry (a uniform 1:19 scale keeps every crossing), 9,984 crossings.

| Waterway | Crossings | Bridge tag | Culvert or covered | Ford | Nothing tagged |
|---|---|---|---|---|---|
| stream | 4,883 | 2,367 (48 %) | 482 (10 %) | 958 (20 %) | 1,075 (22 %) |
| river | 1,888 | 1,306 (69 %) | 38 (2 %) | 368 (19 %) | 176 (9 %) |
| canal | 2,186 | 1,469 (67 %) | 545 (25 %) | 35 (2 %) | 136 (6 %) |
| drain | 462 | 207 (45 %) | 161 (35 %) | 9 (2 %) | 85 (18 %) |
| ditch | 513 | 178 (35 %) | 245 (48 %) | 14 (3 %) | 75 (15 %) |
| all | 9,984 | 5,534 (55 %) | 1,472 (15 %) | 1,384 (14 %) | 1,591 (16 %) |

By road class: NH 857 crossings (bridge 78 %), SH 488 (68 %), MDR 346 (75 %), ODR 1,630 (62 %), VIL 5,335 (51 %, culvert 18 %, ford 15 %), TRK 1,328 (39 %, ford 28 %). Roughly one crossing in seven is a ford in the data (a ford tag on the road way, or a ford node within 6 m); the Himalayan roads cross many small streams directly.

(B) **What our game roads do** (prepared network `uk18c`, 6,149 crossings):

| Waterway | Crossings | Deck | No structure |
|---|---|---|---|
| stream | 3,058 | 277 (9 %) | 2,775 (91 %) |
| river | 2,141 | 1,254 (59 %) | 887 (41 %) |
| canal | 663 | 2 | 661 |
| ditch | 199 | 4 | 195 |
| drain | 59 | 2 | 57 |
| other | 29 | 1 | 28 |
| all | 6,149 | 1,540 | **4,603 (75 %)** (6 more are tunnels) |

By road class, no structure: NH 624 of 962 (65 %), SH 495 of 759 (65 %), MDR 224 of 321 (70 %), ODR 1,139 of 1,447 (79 %), VIL 1,725 of 2,105 (82 %), TRK 396 of 555 (71 %).

The 4,603 without a structure, by the height of the road over the natural ground at the crossing (road minus natural ground): 2,239 (49 %) are at ground level (fill under 0.3 m: ford-like), 1,915 (42 %) stand 1 m or more above it (1,538 of them 2 m or more; 1,200 over 3 m: road dams without a culvert), the rest 0.3 to 1 m. Streams: median fill 1.2 m, 53 % at 1 m or more; rivers 1.0 m, 51 %; canals, ditches and drains are at ground level.

**The 887 river crossings without a deck** are crossings with OpenStreetMap river ways. 817 of them have one of the 632 river splines within 15 m: 5 % lie at the water level (fords), 42 % have the road 0.6 to 3 m over the water (the splines are snapped up to 12 m sideways to the valley floor, so the road does not cross the spline itself and the deck rule never fires), 53 % have the road 3 m or more over the water. Counting **exact crossings with the 632 splines** (`scratch/bridges/spline_crossings2.py`, same half-open test as N16): 73 ground roads cross a river spline and every one of them is 3 m or more over the water (51 at 3 to 8 m, 22 over 8 m; NH 18, SH 11, MDR 8, ODR 11, VIL 15, TRK 10). The deck rule (`MarkWaterCrossings`, `HtsNetworkOps.cpp:2057`) and the acceptance test N16 (`HtsAcceptance.cpp:372`) both look only at roads from 8 m under to 3 m over the water, on the assumption that a higher road is a viaduct; `BridgeDeepFills` needs 8 m of fill over the natural ground, and the water is already 1.6 m under the natural ground. In between the river runs into an embankment: 73 river dams, invisible to the tests.

### 6.3 Depressions the road crosses on an embankment (no OpenStreetMap needed; `scratch/bridges/fill_runs.py`)

On 1,505 km of ground road (no deck) there are 8,426 runs where the road stands 1 m or more above the natural ground along its centre line for 6 m or more. In 5,240 of them the natural ground falls by at least 1 m between the ends of the run (a depression); 3,556 at least 2 m (3,020 of them 40 m or shorter, 447 of 40 to 100 m, 89 longer), 2,187 at least 3 m, 694 at least 5 m, 104 at least 8 m. A mapped waterway lies within 30 m of 26 % of them: 74 % are depressions that OpenStreetMap does not know (2,641 of the 3,556 with a dip of 2 m or more; 3,873 of 5,240 with 1 m or more).

**Missing crossings, in one line:** 4,603 mapped crossings with no structure (1,915 with an embankment, 2,239 ford-like) plus about 2,600 unmapped depressions of 2 m or more: about 4,500 sites where a culvert or a short deck belongs, and 2,200 where a causeway belongs. Two drawn sections (in `Docs/Research/BRIDGES_pictures/`, section 5.1): `sec_dam_sh_kanchula.png`, SH road 11304 over the Kanchula Gad at (2412, 1691): natural ground 147.6 m, road 156.6 m, the road stands 9 m above the ground at the crossing, on a bank 140 m long; `sec_ford_odr_shangarhi.png`, ODR road 29330 over the Shangarhi Sot at (-1218, 2394): natural 63.2 m, road 63.4 m, the road runs through the stream line at ground level.

### 6.4 The 29 open bridge ends (acceptance N07)

`quality.json` lists them with latitude and longitude. 15 viaduct pieces (SH 6, ODR 3, VIL 3, NH 2, MDR 1), 8 river decks (VIL 5, MDR 1, ODR 1, TRK 1), 4 water decks (VIL 2, SH 1, TRK 1), 2 MDR tunnels (222 m and 338 m). Lengths: 8.1, 9.9, 10.9, 14.9, 15.4, five of 20.7, 21.4, 26.0 twice, 26.9, 30.7 twice, 34.0, 36.0, 36.4, 38.4, 40.0, 44.0, 48.0, 50.0, 67.5, 67.8, 70.9, 221.8, 337.7 m. Not traced one by one. The lengths suggest three groups: (a) short pieces of 8 to 15 m (four SH viaduct pieces of 8.1, 9.9, 10.9 and 14.9 m), most likely remnants of the stacked-leg pass, which makes decks down to 8 m (`HtsRoadMesher.cpp:293`); (b) decks of 20 to 70 m over a river or water that stop at the bank (the five 20.7 m village decks, the 67.8 m track deck, the water decks): site 13 shows one beside a wide river ribbon; probably a ford, a ferry or a missing road in the data; (c) the rest, viaduct pieces and the two tunnels, at the end of a chain whose continuation the data does not have or the plugin dropped. Today the end link (`LinkFreeEnds`) neither starts from a deck nor ends on one (`HtsNetworkOps.cpp:1086` and `:1140`), so nothing tries to join them.

## 7. What players say about bridges

**How it was collected (2026-10-21, public pages).** Steam review pages: the 100 most helpful English negative reviews of each game, and for the main games also the 100 most helpful positive ones; a script counted the words "bridge" and "bridges" (exact for those samples, nothing more). Reddit through a public archive (reddit.com itself could not be read): the 300 most recent r/trucksim posts that match "bridge" (2020-05 to 2026-09; 211 have it in the title) and a few other threads. Steam discussion search pages, the SCS blog, Steam threads of city builders. **Not possible:** the SCS forum could not be searched, so a thread there that says "bridges look the same" would not show up here. Several sources are listed in section 10.

### 7.1 Findings

| # | Finding | Strength | Source |
|---|---|---|---|
| P1 | In road sims bridges are almost never a review topic. Mentions in the 200 most helpful reviews (100 negative + 100 positive): ETS2 0, American Truck Simulator 3, OMSI 2 0, The Bus 1, Bus Simulator 21 8 (nearly all bugs); negative only: Fernbus 0 of 100, Bus Simulator 27 0 of 100, MudRunner 0 of 100 | strong (negative finding) | Steam review pages, `https://store.steampowered.com/appreviews/<app id>?json=1&filter=all&language=english&review_type=negative&num_per_page=100` (ETS2 227300, ATS 270880, OMSI 2 252530, The Bus 491540, Bus Simulator 21 976590) |
| P2 | What ETS2 and ATS players post about bridges: real landmark bridges (ten r/trucksim posts with 28 to 168 upvotes: the San Francisco bridges, Golden Gate, Perrine Memorial, Humber, a bridge in mist) and bridge faults. No post found that says bridges look alike or look low-poly | strong | https://redd.it/1c6pxdi (168 up), https://redd.it/kuo8dx (99), https://redd.it/o0irqt (96), https://redd.it/1m04urm (73); Steam thread "Fancy Bridge", https://steamcommunity.com/app/227300/discussions/0/4149455258731701306/ |
| P3 | Bridge faults annoy more than bridge looks: a guardrail with no collision (71 up), an invisible wall on a bridge (86 up), a traffic crash that spawns on a bridge with no way round (487 up, 80 comments; the top comment asks what the developers expect the player to do), shimmering girders from poor anti-aliasing (63 up), a missing bridge where the player falls through (Steam thread "Missing Bridges?") | strong | https://redd.it/1du07aa, https://redd.it/18efldb, https://redd.it/1ek2ph8, https://redd.it/1jvzi2d, https://steamcommunity.com/app/227300/discussions/0/4697909557440894252/ |
| P4 | Low and overheight bridges are valued as a real challenge but anger players when they block the only route with no sign and no detour (241 up and 72 comments; two more 2026 posts: a 3-hour trip turned into 8 hours) | moderate | https://redd.it/vgeivg, https://redd.it/1qu6jp0, https://redd.it/1wdrblf, https://redd.it/o8wjyl |
| P5 | The developer sells bridge variety itself: Iceland post (2026-07-14): narrow spans over glacial rivers, modern concrete next to older steel, single-lane bridges in remote areas where both directions share the crossing, alignment, barriers and signage decide how each crossing fits; Washington post (2019-05-22): over 20 landmark bridges with unique assets and mechanics | moderate (developer posts, not player counts) | https://blog.scssoft.com/2026/07/iceland-bridges.html, https://blog.scssoft.com/2019/05/washington-bridges.html |
| P6 | Where bridges are gameplay (SnowRunner 12 of 200 helpful reviews, RoadCraft 26 of 200, Expeditions 6 of 100 negative) players want bridges that change the world, that can be built where they are needed, and that are signposted ("the game should signal that bridges can be repaired"); RoadCraft: the computer-driven convoy ignores a bridge and drives into water; one reviewer wants curved bridges and adjustable bridge segments | strong | Steam review pages of app 1465360, 2104890, 2477340; Steam thread "SEASON 15 bridges", https://steamcommunity.com/app/1465360/discussions/0/600775554275267284/ |
| P7 | Bus Simulator 21: pedestrians walk off bridges and fall to the road below (four reviews, the top one 134 up), pathfinding under bridges is bad (39 up), a missing pillar under a ramp and bridge is reported (8 up) | moderate (one game) | Steam reviews of app 976590 |
| P8 | Road and city builders: players ask to choose a bridge style (cable-stayed, suspension, cantilever, arch) instead of one default (a wishlist thread with 392 replies, Cities: Skylines 2); in Transport Fever 2 the automatic bridge is "absurdly high" and players want the lowest bridge that clears the obstacle | moderate (design reference only) | https://steamcommunity.com/app/949230/discussions/0/3790380404156902485/, https://steamcommunity.com/app/1066780/discussions/0/1866119378820014259 |
| P9 | Indian games: no player feedback about bridges exists. Indian Truck Simulator (IronFort Studios, Steam app 5346150, planned 2027) covers Delhi-NCR (about 1,800 km, interchanges at true scale, speed breakers, Hindi boards); its store text has no bridge, ghat or hill word and its Steam forum had no topic on 2026-10-21. Indian mobile games list "rickety bridges" and cliffside lanes in Himachal as hazards, and dhabas, toll plazas, ghat sections and weighbridges as content | gap | https://store.steampowered.com/app/5346150/Indian_Truck_Simulator/, https://www.bluestacks.com/apps/strategy/indian-truck-driving-sim-game-on-pc.html, https://highbrowinteractive.com/games/truck-masters-india |

### 7.2 What this means for us

- **Variety of bridge looks is an atmosphere feature, not something players demand.** The evidence is a developer choosing to show it (P5) and city-builder players asking for styles (P8). The audit (section 5) and the real roads (section 8) are the stronger reason to build styles.
- **Correctness is a hard rule, because that is what players complain about:** every parapet and rail has full collision with no gap (P3); every raised deck shows its supports (P7); a narrow or low bridge has a sign and, where it can block the only route, a detour (P4); traffic never spawns a blocking incident on a bridge (P3, traffic design); a broken or closed crossing says how to get past it (P6).
- **Landmarks get the praise** (P2): the few big named bridges on the main routes should be hand-built; the generator does the rest.
- **Single-lane bridges are authentic and a selling point** (P5, section 8): 288 single-lane state-highway bridges are in an upgrade programme. A deck narrower than the road is a gameplay feature; a decision for the producer (section 9.6).
- **Nobody ships Himalayan bridges.** The Indian rival covers the plains (P9).

## 8. What real Himalayan roads have

All from public pages read on 2026-10-21; "secondary" means a summary page, not the IRC or MoRTH text, and numbers from such pages must be checked against the standard before they go into a specification.

| Type | Where | Typical size | Look | Source |
|---|---|---|---|---|
| Single-lane bridges on state highways (RCC or steel) | All hill districts of Uttarakhand | 288 single-lane bridges on state highways are to be upgraded to "one and a half lanes" and from loading category B to A (budget Rs 19.23 crore); the 2022 state audit covered 3,262 bridges, 36 unsafe | narrow decks | https://www.drishtiias.com/state-pcs-current-affairs/288-bridges-built-on-state-highways-in-uttarakhand-will-be-upgraded/print_manually |
| Culverts: Hume pipe, RCC slab or box, masonry arch | Every hill road at each nala and drain | pipe 300 to 900 mm for small drains; slab or box 300 x 300 mm to 2000 x 2000 mm (indicative); minimum opening about 3 ft; a catch pit at the upstream end; dry-stone scuppers or timber culverts only as temporary works | no look described | https://infralens.in/code/IRC-SP-48-1998 (secondary) and an old MoRTH hill-road circular (snippet only) |
| Vented causeway, Irish bridge, ford | No Uttarakhand source found; the hill-road guidance allows causeways on low-flow streams | a surfaced slab at stream level, concrete pipes underneath, marker poles along the submerged line | slab at ground level, poles | https://en.wikipedia.org/wiki/Low-water_crossing |
| Bailey bridges (Border Roads Organisation, Army) | Remote valleys: Milam (Johar valley, damaged Jun 2025), Tamak nala (Chamoli, a month-old bridge washed away Aug 2026), Jauljibi (180 ft, 2020) | single-lane roadway 3.32 m or 4.25 m; classes 30R / 40R / 70R (38 / 55 / 100 t wheeled); wartime panel 3.0 m long and 1.5 m high | steel truss panels along both sides that act as the barrier; plank deck, later steel plate; a temporary look; they wash out in floods | https://www.ddpmod.gov.in/hi/node/7460, https://en.wikipedia.org/wiki/Bailey_bridge, https://www.drishtiias.com/state-pcs-current-affairs/bailey-bridge-in-uttarakhand, https://www.freepressjournal.in/india/uttarakhand-flash-flood-video-shows-raging-waters-wash-away-month-old-bailey-bridge-in-chamolis-tamak-nala |
| Modular two-lane steel bridges, Class 70R | Border areas (first at Flaghill, Sikkim, 2021; 30 more ordered 2023) | carriageway 7.5 m, two-way, 100 t wheeled | prefabricated steel | https://www.aviation-defence-universe.com/grse-a-proud-partner-of-bro-secures-deal-for-30-more-double-lane-bridges/ |
| Permanent BRO bridges (Class 70) | Along the border (plan of 2017: 410 two-lane bridges; by 2022 over 450 permanent bridges, over 44,000 m in all, about 98 m each) | | not described | https://en.wikipedia.org/wiki/Border_Roads_Organisation |
| Road suspension bridge | Dobra-Chanti over the Tehri lake (opened 2020) | main span 440 m, towers 57.1 m, clear roadway 5.50 m, overall deck 7.95 m, footpath 0.75 m each side, design class 18R, 10 t axle limit, deck about 22.6 m over the highest flood level | steel orthotropic deck with a stiffening truss, two towers | https://www.slideshare.net/slideshow/dobra-chanthi-hmv-suspension-bridge-project/167422402 |
| Old "jeepable" suspension bridge | Lakshman Jhula, Rishikesh (1927 to 1929; pedestrians only since 2020) | span 450 ft, carriageway 6 ft, 59 ft over the mean summer water level; two plaques at the foot of the west side give the dimensions | not described | https://en.wikipedia.org/wiki/Lakshman_Jhula |
| Bridge widths and railings (IRC:5-2015, secondary) | Highways | two-lane carriageway 7.5 m kerb to kerb; footpath 1.5 m (1.0 m on minor bridges); pedestrian railing at least 1.1 m; rigid crash barrier at least 0.9 m; parapet at least 1.1 m above the road. The page warns that its clause numbers are inconsistent | concrete barrier and railings | https://infralens.in/code/IRC-5-2015 |
| Breast walls and valley parapets | Hill roads | breast wall 3 to 6 m high, top 0.5 to 1.0 m, weep holes every 1 to 2 m; valley-side parapet 0.6 to 0.9 m (secondary) | stepped or battered stone and concrete faces with weep holes | https://infralens.in/code/IRC-SP-48-1998 |
| Signs before bridges | India (IRC:67 list) | "Narrow Bridge Ahead" cautionary; height, width, load, axle-load and length limits regulatory | red-bordered triangle for cautionary; circles for regulatory | https://en.wikipedia.org/wiki/Road_signs_in_India |
| Nepal | Rasuwa to Chitwan, floods of 2026-08-26 | 41 motorable bridges destroyed; Bailey and Acrow steel used as replacements | | https://kathmandupost.com/national/2026/09/08/nepal-races-to-rebuild-roads-and-bridges-washed-away-by-floods |

**Gaps (searched, not found):** British-era masonry arch bridges in Kumaon or Garhwal (the closest, the Khairna bridge on the Kosi near NH109, is of unstated type); steel trusses other than Bailey; snow galleries in Uttarakhand (Himachal has 12 structures and galleries near the Atal Tunnel); Irish bridges and vented causeways on Uttarakhand roads; BRO bridge number plates and class boards (format, colours, wording); kerb paint, rust, moss, graffiti, shrines at bridge heads; the IRC:5 single-lane minimum width (4.25 m is widely remembered, but the 4.25 m found is the Bailey extra-wide roadway). The producer's own photographs of Kumaon bridges would fill the look gaps better than any page.

## 9. Proposal (waits for the producer's yes)

### 9.1 Principles

1. **A bridge must be seen.** A gap under the deck (3 m at the centre as the target for decks over water, roads or gullies), abutments with wing walls, guard posts at both ends, a plate. The audit shows that without the gap a deck reads as a road with two walls, whatever else is added.
2. **The squeeze is compensated for.** 1:19 makes a 15 m bridge 0.8 m long. Decks get a minimum length by class (suggestion: VIL and TRK 16 m, ODR and MDR 20 m, SH 24 m, NH 28 m); a long bridge keeps real length / 19 plus its approach. Real bridges under 20 m become culverts or causeways, not decks.
3. **Everything by a table, nothing by luck.** A style table keyed by kind, road class and length; the variant inside a style comes from the OSM way id, so the same input gives the same bridge (plugin need N13, repeatable).
4. **Artist-editable.** An overrides file (OSM id or position: force a style, skip a bridge, mark a landmark) in the same place as the other overrides planned in the generator vision.
5. **Checks first.** Every rule gets a register row, an acceptance test and bench scenarios that fail when the rule is switched off (the rule of the plugin document).
6. **Player rules from section 7:** full collision on every parapet and rail, supports under every raised deck, a sign before narrow or low bridges, no blocking incident on a bridge, a way past a closed crossing.

### 9.2 Structure kinds and styles by length and class

"Real" = real length of the OpenStreetMap bridge; "game" = what we build. Counts are the placeable ones from section 4.2 (6,445 OSM bridges) and 6.3.

| Kind | When | Game length | Parts | Notes |
|---|---|---|---|---|
| **K1 Culvert** (pipe, box, arch) | OSM bridge or culvert under 20 real m; a mapped waterway under a road on a fill of 1 m or more; a depression of 2 m or more under an embankment | none: the road does not change | headwalls on both slopes with one to three pipe openings or a box opening, wing walls at 30 degrees, a catch pit upstream, guard stones or low parapet stubs at the shoulder, dark opening; heights from the carved ground | about 3,840 + 1,915 + 2,641 sites, light meshes (about 150 triangles); the heightfield cannot hold a tunnel, so the opening is a mesh in the fill slope |
| **K2 Causeway, Irish bridge, ford** | a road crosses a stream at ground level (fill under 0.3 m: 2,239 crossings; 1,384 ford tags in OpenStreetMap) | 8 to 16 m of road | a concrete apron at stream level, pipes under it, marker posts (red and white) along both edges, no rails | evidence weak (Wikipedia, hill-road guidance); suits `intermittent` and wide shallow beds |
| **K3 Slab bridge** (RCC) | real 20 to 60 m, classes VIL, TRK, ODR, MDR | class minimum, up to 40 m | abutments with wing walls, kerbs, guard posts, parapet by class, no pier or one | the standard small bridge |
| **K4 Girder bridge** (PSC T-beam) | real 60 to 230 m, NH, SH, MDR | real / 19 + approach, at least 24 m | visible girders (4 to 5 beams under the deck), pier walls or columns every 20 to 30 m by span (not every 14 m), caps, bearing blocks, expansion joint lines, crash barrier 1.1 m, plates | |
| **K5 Viaduct** (tall) | fills over 8 m, stacked legs, real 230 m and longer | as now | round and hammer-head piers by height, span 20 to 40 m, deck depth about span / 18 | today's kind, varied |
| **K6 Truss** (Bailey type, steel) | TRK, VIL, ODR over rivers wider than about 15 game m; remote valleys | by river width | truss panels as sides, plank or steel-plate deck, olive or rust paint, 3.3 to 4.25 m roadway | strong evidence that they exist (section 8); build after the first slice |
| **K7 Arch** (stone, concrete) | optional, SH and MDR on old hill roads, gorge 15 to 40 m | | | no source found for Kumaon: only after photographs or a source |
| **K8 Suspension** | landmarks only: Dobra-Chanti, Lakshman Jhula | | hand-built from a kit | later |
| Tunnel | as now | | portal materials only | |

**Names of the structure kinds (the traffic road graph reads them).** The traffic stage N14 (`Docs/ROAD_GRAPH_SCHEMA.md`, `Docs/TRAFFIC_SYSTEM.md`) reads the structure value of every road (`none`, `bridge`, `tunnel`, `viaduct`, `river`, `ford`): it caps speed, forbids overtaking and stopping on decks and in tunnels, and turns a deck narrower than two vehicles into a give-way place. The existing `Structure` values (`river`, `viaduct`, `osm`, `water`, `tunnel`) stay exactly as they are. Decks made by `MarkOsmBridges` use the value `osm` (it exists), causeways use `ford` (already in the schema), culverts get a new value `culvert` that changes nothing for traffic, and the style (slab, girder, truss ...) goes into a new separate field `Style`, never into `Structure`. The traffic session is told before any name, flag or deck width changes.

**Parapet by class** (section 8): NH, SH concrete crash barrier 1.1 m (steel rail on top optional); MDR, ODR masonry or concrete parapet 0.9 m with stone end posts; VIL, TRK low stone parapet 0.6 to 0.9 m, none on causeways; truss sides on K6. Every parapet is a collision surface without gaps.
**Material variants:** the `STRUCT` slot becomes four (`STRUCT_CONCRETE`, `STRUCT_STONE`, `STRUCT_STEEL`, `STRUCT_PAINT` for painted kerbs), each with wear, moss and whitewash driven by the vertex colour the meshes already carry; the importer already assigns slots by name.
**Plates and signs:** a bridge number plate and a load-class plate at one end, a "narrow bridge" sign before single-lane decks, reusing the sign kit (letters and boards of the signs stage); evidence for the plate look is weak (section 8), so plates wait for photographs.

### 9.3 Change list, effort and order

Effort in working days of focused work for one developer. Everything new is C++ in the plugin, built and run in the dev copy `HtsDev`, so the editor can stay open; the range is the uncertainty.

| ID | Change | Where | Effort | Needs |
|---|---|---|---|---|
| C1 | Data: the extractor writes a `waterways.json` (stream, drain, ditch, canal, brook, culvert and intermittent tags, ford ways and nodes) next to `water.json`; bridge, culvert and ford tags are already in `roads.json` (the extractor keeps `bridge`, `tunnel`, `layer`; `ford` and `bridge:structure` are added to its tag list) | `Tools/osm/pbf_extract.py` (outputs only: the producer's rule allows adding tags to the Python extract) | 0.5 | the audit's reader (`scratch/bridges/extract_waterways.py`, about 8 minutes for the three files with three processes) is the starting point; moving the extract into the plugin (need N1) stays a separate decision |
| C2 | Plugin, all in C++: the reader for `waterways.json` and the bridge, culvert and ford ways of `roads.json` (`FHtsOsmReader` and `FHtsGeoRef` already do the file and the coordinates), `MarkOsmBridges` (snap to a road of the same class group within 40 m, prefer name or ref, split the road, deck of the class minimum length, lift clear of the ground) and `MarkStreamCrossings` (culvert, causeway or short deck by fill and waterway) | new `HtsStructureSites.cpp/.h`; call after `MarkWaterCrossings` in `PrepareNetwork` (`HtsRoadMesher.cpp:319`); inputs loaded next to rivers in `FHtsCarveInputs::LoadDirectory` | 5 to 6 | C1 |
| C2b | Water window: `MarkWaterCrossings` and N16 take roads up to 15 m over the water (today 3 m), and the river splines get a snap check against the OSM river ways | `HtsNetworkOps.cpp:2057` (window), `HtsAcceptance.cpp:372` | 0.5 | none |
| C3 | Carve: **span opening** (finishes I46): under every deck the ground is cut to deck minus the clearance (3 m default) over the deck width plus bank slopes 1:1.5, abutment platforms stay outside the opening, the river bed stays where a river is | `HtsCarver.cpp` (`BuildRoad` span flags, `SpanTile`) | 3 to 4 | none; can start at once |
| C4 | Meshes: the style kit (slab, girder, viaduct variants, wing walls, guard posts, parapet styles, culvert, causeway), a style table, deterministic variants | split `HtsStructures.cpp` into parts + new `HtsBridgeStyles.cpp/.h`; second mesh pass (needs the carved ground) | 6 to 8 (truss and arch +3) | C2, C3 |
| C5 | Materials and slots: four structure slots, material instances, importer and slot check | `HtsMeshCells.h`, `HtsCellImport.cpp`, `Content/.../Roads/Materials` | 2 | C4 |
| C6 | Plates and signs | sign kit generator | 2 to 3 | C4, signs stage |
| C7 | Checks: register rows I54 to I59, acceptance N20, N21, G07, bench scenarios | `HtsAcceptance.cpp`, `HtsSelfTestWorld.cpp`, plugin document | 3 | grows with C2 to C4 |
| C8 | Bridge ends: `LinkFreeEnds` may join deck ends (reach 60 m), otherwise cut the deck back to the bank and end it with a barrier or turning area | `HtsNetworkOps.cpp` (`LinkFreeEnds` skips decks at lines 1086 and 1140) | 1 to 2 | none |
| C9 | Landmark overrides file and the first landmarks | new overrides file, kit parts | 1 + the producer's list | producer |

**Order.** First slice (about 9 to 11 days, shows bridges where they are): C3, C1, the OSM-bridge half of C2, the slab and girder parts of C4 with wing walls and parapets, the matching checks of C7, C8. Second slice (about 6 days): streams and culverts and causeways (rest of C2 and C4), C5. Third slice (about 6 days): C6, trusses and arches, C9. All together about 4 to 5 working weeks. The carve change (C3) alone already turns 97 % of the river decks from "road on a dam" into "bridge over a channel".

**Status (2026-10-22).** Done in the first slice: C1, the OSM-bridge half of C2, C2b, C3, and the checks N20, G07 and 25 bench scenarios of C7 (section 11). C8 (deck ends) was done by the other stage (N07 29 -> 0). Not started: C4 (style kit; waits for the other stage's uncommitted work in `HtsStructures.*`), the stream half of C2, C5, C6, C9.

### 9.4 New checks

**Register rows.** The proposal as written before the work follows. The rows as built are I54 (OSM bridges as decks), I55 (span opening, finishes I46) and I56 (water window), see section 11 and `Docs/HTS_WORLDGEN_PLUGIN.md`; the numbers I57 to I62 belong to the road graph stage, so the proposed streams, styles and deck-end rows get new numbers when their work starts (the deck ends were done by the other stage):

| # | What was seen | Root cause found | Rule | Check |
|---|---|---|---|---|
| I54 | Bridges are not seen (producer, 2026-10-21) | the data stage drops every OSM bridge under 228 real metres (2,226 flags dropped, 7 kept): 7 % of the 8,913 OSM bridges of our classes end as a deck | `MarkOsmBridges`: every OSM bridge, culvert and ford that can be snapped to a road gets a structure of its tier (deck, culvert, causeway) | N20 |
| I55 | Decks lie on the ground: no gap under 97 % of the river decks | I46: abutment platforms carve fill into the span, the span cut only removes ground above the deck | span opening in the carve: the ground under a deck is at most deck minus the clearance | G07 |
| I56 | Roads cross small streams with no structure (4,603 mapped crossings, about 2,600 more depressions) | the water inputs hold only 632 river splines; the crossing rule needs a river spline | `MarkStreamCrossings` from the waterway data and from depressions | N21 |
| I57 | All bridges look alike: flat slab, box piers, one concrete | one hard-coded builder | style table by kind, class and length; material slots | N22 |
| I58 | 29 bridge or tunnel ends in the open | `LinkFreeEnds` skips decks | decks join like roads, or are cut back | N07 (29 to 0) |
| I59 | 73 roads cross a river 3 to 13 m above the water with no deck: the river runs into the embankment; N16 passes with 0 | the deck rule and N16 look only at roads up to 3 m over the water | window to 15 m over the water | N16 (extended window), 73 to 0 |

**Acceptance tests (proposed; the ids are placeholders, take the next free ones when the work starts: the working copy already holds a new M12 and M13 from another stage):** N20 bridge style audit (every deck has a style; length at least the class minimum or the structure is a culvert; parapet at least the style height; wing walls and guard posts at both ends; a pier wherever the underside is 3.4 m or more over the ground and the span exceeds the style maximum; no pier in a lane of another road); N21 stream crossing audit (no mapped waterway crosses a road without a deck, culvert or causeway; counts by kind); G07 channel open (under a deck over water the carved ground at the crossing is within 0.3 m of the river bed; under any other deck at least 2.5 m below the deck at the centre); N22 style spread (no style above 70 % of the decks of a class; every class has its parapet height); N07 stays and must reach 0.
**Bench scenarios (each fails with its rule off, each also runs turned and mirrored):** `structure_osm_bridge_snap` (an OSM bridge 25 m beside a road gets its deck on the road), `structure_osm_bridge_short_gets_class_minimum`, `structure_osm_bridge_tiny_is_culvert`, `structure_channel_open_short_deck` (16 m deck over a 4 m gully with a river: the I46 test), `structure_channel_open_long_deck`, `structure_stream_culvert_on_fill`, `structure_causeway_ground_level`, `structure_style_by_class`, `structure_wing_walls_clear_of_lane`, `structure_deck_end_links_road`; the fuzz scenarios get random streams, N21 must stay 0.

### 9.5 Budgets and risks

- **Triangles:** run uk18c has 24.87 million of a budget of 32.63 million (M11: 4 + 0.018 per km of road). STRUCT is 0.68 million. 2,605 new decks at about 600 triangles (styles with girders and wing walls) plus 3,840 culverts at about 150 add about 2.1 million; the kit of parts must be measured per style and a structure budget per kilometre added to the report.
- **Terrain change:** the span opening and the culverts change the ground next to roads. The ground tests (G01 to G06), the pad tests (M04, P03) and the whole-map run time (64 s) are measured before and after.
- **Wrong place:** a bridge matched to a road 40 m away may belong to another road. The snap is limited to the same class group, prefers name or ref, and caps the shift at 40 game metres; the register lists every snap with its distance and OSM id.
- **Decks near junction pads:** `IsStructureJoint` covers a deck and its road; a deck next to a pad of three or more arms needs the bench (fuzz) before the whole map.
- **Water:** streams have no water in the game. A culvert without water is still a culvert; small baked stream ribbons (a thin water mesh in the cell) are an option for later.
- **Shared files:** other stages work in the same plugin at the same time (the Buildings stage; the working copy of `HtsStructures.cpp` and `.h` already holds uncommitted work on tunnel wing walls and on the normals of bridges and tunnels, with the new acceptance tests M12 and M13; bridge wing walls should reuse that code, so the bridge style work starts after it is committed). The changes touch structure files only (`HtsStructures.*`, new `HtsBridgeStyles.*` and `HtsStructureSites.*`, the `SpanTile` part of the carver, additions at the end of `HtsNetworkOps.cpp`, one call site in `HtsRoadMesher.cpp`, the slot list). No editing while the other stage rebuilds; the dev copy (`HtsDev`) is used for building and running, the editor can stay open, and nothing is imported into it until the producer has said yes.
- **Other readers of the structure flags:** the traffic road graph (stage N14, session `local_2341585a`) uses the `Structure` value, the bridge and tunnel flags and the deck width of every road (its check T10 compares them with the structure meshes). Names stay stable and are only added to (section 9.2); the deck width and the single-lane decision (9.6, item 3) change its give-way places, so that session is told first.
- **Evidence:** variety of styles rests on the audit and on real roads, not on player demand (section 7): the first slice builds only what the audit proves (gap, wing walls, parapets, deck length), the arch and truss kinds wait.

### 9.6 Decisions needed from the producer

1. **Which bridges:** every OSM bridge, culvert and ford that can be put on a road (6,445: 2,605 decks of 20 real m or more, 3,840 culverts) or only the 2,605 decks first.
2. **Minimum deck lengths** by class (suggested 16 / 20 / 24 / 28 m): a 15 real-metre bridge becomes a 16 game-metre deck, about 20 times its true scale; the alternative is a culvert look for everything under 40 real metres.
3. **Deck width:** keep the truck-safe road width (4.4 to 7.2 m), or real single-lane bridges (3.75 to 4.25 m) on village roads as a gameplay feature (288 single-lane highway bridges are real; the traffic stage already turns a deck narrower than two vehicles into a give-way place, so its meeting rules would follow).
4. **Stream water:** culvert meshes only, or small water ribbons for mapped streams.
5. **Landmarks:** which bridges by name are hand-built (Dobra-Chanti, Lakshman Jhula, the Delhi-Dehradun Expressway viaducts, others) and whether photographs are available for the look.
6. **Data stage:** may the Python extractor (`Tools/osm/pbf_extract.py`) write the extra file `waterways.json` (outputs only, local files, nothing downloaded), with the `structures.py` rule left as it is and bypassed by the new C++ stage?
7. **Order:** first slice, then the rest, as in 9.3.

## 10. Not done, not verified

- No editor pictures: the editor was in use by another session (an `UnrealEditor-Cmd` run and the open editor were seen) and no confirmation was available. The pictures are offline renderings of the generator output of run `uk18c`.
- The tall viaduct NH109K (site 4) stands 60.9 m over the carved ground in the data (610 real metres at 1:10): not checked against the real gorge; the audit only reports it.
- The waterway data is OpenStreetMap's: sparse for hill streams. The crossing counts are lower bounds; section 6.3 is the estimate that does not depend on it.
- The clearance numbers use the carved ground at the deck centre line and its two edges; a river bed beside the deck line is not counted.
- "Channel blocked" compares the carved ground at the river centre line with the river bed (water level minus 1.2 m, `RiverDepthM`); decks over rivers that cross at a skew are counted at the crossing points only.
- Source gaps: the SCS forum could not be searched; the IRC and MoRTH texts were not readable as text (secondary summaries used and marked weak); no Indian player feedback about bridges exists; British-era arches, snow galleries and Irish bridges in Uttarakhand, bridge plates, paint and finish: not found (section 8).
- Not covered by the player research: Forza Horizon, Farming Simulator, Indian bus simulators, RoadRunner, CityEngine and Unreal road tools.

## 11. First slice: what was built (2026-10-21 and 22)

The producer started the first slice on 2026-10-21 ("Bridges: first slice (open channel, OSM bridges)"). Everything is C++ in the plugin except one small data step, built and run offline in the private build copy; nothing is committed. Register rows I54, I55, I56, acceptance tests N20 and G07 and the status log entry are in `Docs/HTS_WORLDGEN_PLUGIN.md`.

In plain words: the **carve** is the stage that shapes the ground around the roads; a **deck** is the road piece that is a bridge; the **span opening** is the trench the carve digs under a deck; an **acceptance test** is a check that runs over the whole map after every build and lists where it fails.

> **Status 2026-10-23 (corrections to this part):** bridge and structure files are in the local commit 523da6e (2026-10-22 12:25, not pushed), so "nothing is committed" and "C4 waits for the other stage's work in `HtsStructures.*`" are out of date: only a few lines of `HtsStructures.*` are uncommitted today, the style kit C4 waits for the producer's go (like slices 2 and 3). The numbers of 11.2 are the 2026-10-21 snapshot `br10_all`; uk71 (2026-10-23, counted from `net_prepared.json` + `quality.tests.json`): 3,753 decks (osm 1,716, river 937, viaduct 684, water 416) + 39 tunnel roads, N20 42, G07 34, N07 0, N16 0, G02 0.0153, G03 57, G06 0.077, M04 1,344; the channel-blocked share was not re-measured (`audit_run.sh <tag>`). The producer never answered the question about the 15 % blocked channel (shorten junction surfaces over decks, extend decks past a junction or bend, or snap the river line to the middle of its bridge: the roads session meets the same three candidates in row I101). "barriers.py does not see C++ decks" is obsolete: since D30 the chain uses the plugin's `HtsFurniture`, which skips every bridge / tunnel / structure road, and every deck has its own 0.95 m parapets. `MarkOsmBridges` internals and design reasons (only code comments so far): the opening clearance is 3.5 m because `AddBridge` builds a pier only where deck - 0.9 - ground >= 2.5 (clearance >= 3.4 m); decks of 12 m or less got no span in the first whole-map run (span flags need two consecutive points) until the carve densified each deck at its abutment ends (before the fix G07 378, N20 171); without the shield the opening undercut roads beside a deck (G03 74 -> 247): reach `Half + 1.2` m, pads claimed only at their surface, junction surfaces `PolyDistance <= 0.6`; `MarkOsmBridges` calls `ReconcileStructureHeights` itself before building decks (skipping it gave an N11 3.9 m step); deck z = a straight grade between its ends, deck width = width of the piece it replaces; never a deck at a free road end, "free" decided by junction ARM records (the centre test gave 964 false free ends); defaults KnownDeckM 12, MergeGapM 8, MinPieceM 8, EndSnapM 5, SnapM <= 400, name / ref bonus 15 m, cut at a road vertex within 1.5 m outwards. 595 deck ends are two decks meeting end to end at a 2-arm node (`bOpeningJoin`: the carve treats them as one bridge, no abutment); the mesh still built an abutment at every such end until row I99 (`ContinuedEnds`). The 403 dead-end deck pieces (5.9 km) of D28 were measured while `MarkOsmBridges` still made decks at free road ends: an intermediate number. The `-Task=Carve` oracle command keeps span openings off unless `-Opening`. Settings Structures | Bridges: BridgeClearanceM, bOsmBridges, OsmBridgeMinRealM, OsmBridgeSnapM, OsmDeckMin{Nh,Sh,District,Village}M. The research gap of section 7 (SCS forum) can be closed with the title-only search method of `Research/RESEARCH_METHODS.md`.

### 11.1 What was built

| Change (section 9.3) | What it does | Where | Switch |
|---|---|---|---|
| C3 span opening | The last carve stage cuts the ground under every deck to 3.5 m under its surface, over the deck width plus 0.5 m, with banks of 1 : 1.5. The abutments (2 m, no round cap, no fill into the span) stay outside the opening, the opening grows from 1.5 m behind the abutment over 3 m, the river bed is cut again under it. Ground that another road or a junction surface holds is not cut (the shield). Two decks that meet end to end at a node of two arms are one bridge: no abutment at the node. | `HtsCarver.cpp` (`BuildRoad`, `BuildShields`, `SpanTile`), options in `HtsCarver.h` | `-NoOpening`, `-OpeningClear=`, `-NoOpeningShield`, `-NoOpeningJoin` |
| C2b water window | Roads up to 15 m over the water (was 3 m) become decks; acceptance N16 uses the same window. | `HtsNetworkOps.*` (`HtsWaterWindowUpM`), `HtsAcceptance.cpp` | none |
| C1 data step | Reads the bridge ways of the region's `roads.json` and writes `osm_bridges.json` (id, class, real length, name, ref, points; 8,898 bridges, 16 s). | `Tools/roads/osm_bridges.py`, test `Tools/roads/test_osm_bridges.py` | |
| C2 OSM half | `MarkOsmBridges`: an OSM bridge of 20 real metres or more snaps to the nearest road of its class group within 40 m (same direction within 55 degrees, name or ref preferred), the road is split and the piece becomes a deck of the class minimum (NH 28, SH 24, MDR and ODR 20, VIL and TRK 16 m), structure value `osm`. Every snap is in the log with its distance and OSM id. | `HtsNetworkOps.cpp`, reader in `HtsCarver.cpp` (`LoadOsmBridges`), call in `HtsRoadMesher.cpp` | `-NoOsmBridges`, `-OsmMinReal=`, `-OsmSnap=` |
| C7 part | Acceptance N20 (an OSM bridge on a road is a deck of at least the class minimum) and G07 (the span under a deck is open); 25 bench scenarios. | `HtsAcceptance.cpp`, `HtsSelfTestBridges.cpp` | |

Settings: Project Settings, category Structures / Bridges (clearance, switch for the OSM stage, minimum real length, snap distance, the four class minimum lengths).

### 11.2 The numbers (whole Uttarakhand map, same input)

`uk18c` is the run of the audit, `br10_off` is the new binary with both rules off (what the other stages changed meanwhile), `br10_all` is the final run.

| | uk18c | br10_off | br10_all |
|---|---|---|---|
| bridge decks | 2106 (74.4 km) | 2174 (75.6 km) | 3702 (108.5 km) |
| of which river | 958 (24.7 km) | 976 (24.8 km) | 976 (24.8 km) |
| of which water | 338 (9.6 km) | 421 (11.9 km) | 421 (11.9 km) |
| of which viaduct | 806 (39.4 km) | 773 (38.2 km) | 759 (37.2 km) |
| of which osm | 4 (0.7 km) | 4 (0.7 km) | 1546 (34.6 km) |
| tunnels | 26 (5.4 km) | 40 (6.6 km) | 40 (6.6 km) |
| median deck length (m) | 26.0 | 26.0 | 21.9 |
| decks with clearance under 2.5 m | 1394 (66 %) | 1467 (67 %) | 62 (2 %) |
| decks with a pier | 280 | 276 | 2529 |
| median clearance (m) | 1.0 | 1.0 | 3.5 |
| channel blocked, river decks | 926 of 958 (97 %) | 945 of 976 (97 %) | 138 of 976 (14 %) |
| channel blocked, water decks | 223 of 314 (71 %) | 311 of 398 (78 %) | 66 of 398 (17 %) |
| channel blocked, all | 1149 of 1272 (90 %) | 1256 of 1374 (91 %) | 204 of 1374 (15 %) |
| roads 3 to 15 m over a river, no deck | 73 | 0 | 0 |
| test N07 | 29 (fails) | 0 | 0 |
| test N13 | 1 (fails) | 1 (fails) | 1 (fails) |
| test N14 | 1 (fails) | 1 (fails) | 2 (fails) |
| test N15 | 5 (fails) | 5 (fails) | 5 (fails) |
| test N16 | 0 | 0 | 0 |
| test G01 | 0.188 (fails) | 0.179 (fails) | 0.121 (fails) |
| test G02 | 0.013 | 0.013 | 0.018 |
| test G03 | 76 (fails) | 72 (fails) | 77 (fails) |
| test G06 | 0.085 (fails) | 0.082 (fails) | 0.061 (fails) |
| test M04 | 1665 (fails) | 1655 (fails) | 1609 (fails) |
| test M11 | 24.868 | 24.881 | 24.783 |
| tests failed | 21 of 39 | 20 of 42 | 22 of 44 |
| generate time (s) | 89.9 | 140.6 | 75.0 |
| carve time (s) | 12.16 | 19.34 | 8.50 |
| structure triangles | 680,200 | 713,876 | 1,012,532 |
| test N20 | - | - | 35 (fails) |
| test G07 | - | - | 22 (fails) |

What the table says: 66 % of the decks had less than 2.5 m under them, now 2 %; the median clearance went from 1.0 to 3.5 m; piers from 280 to 2,529 (a pier needs 2.5 m under the deck); 73 river dams are decks; of the OSM bridges 1,543 became decks (33.9 km). The ground tests G01 and G06 and the double-covering test M04 improved; G02 and G03 are a little worse (G02 stays under its limit), and bends and road tips at deck ends are a little worse (N12 +78, N08 +22): the abutment is now 2 m instead of 6 m, so more road ends meet a deck. The three runs took 90, 141 and 75 s (carve 12.2, 19.3 and 8.5 s): the times follow the load of the machine and the age of the binary, the two rules add no run time that shows above that.

### 11.3 Pictures (before on the left, after on the right; `Docs/Research/BRIDGES_pictures/slice1/`)

| Picture | What to see |
|---|---|
| `slice1_vil_river20_side.png`, `slice1_vil_river20_low.png` | village road, 20 m river deck: the road lay on a dam, now the river runs under the deck and a pier stands in it |
| `slice1_vil_water30_low.png` | 30 m water deck: a long slab over the water with a pier, before a road on the ground |
| `slice1_nh_osm69_side.png`, `slice1_sh_osm50_side.png`, `slice1_mdr_osm61_low.png`, `slice1_vil_osm41_low.png`, `slice1_odr_osm36_side.png` | new decks for OpenStreetMap bridges (one per class): before a plain road on the ground, after a deck with girders and piers over a trench |
| `slice1_sh_viaduct333_side.png`, `slice1_nh_viaduct_tall_side.png` | control: the tall viaducts look the same as before |

### 11.4 Tests

- Bench: 173 scenarios, 26,644 checks, 3 failed. The three are M13 (normals of structures, 1.03 %) in `terrain_rolling_noise`, from the structure normals work of the other stage; the same three fail with both rules switched off.
- 25 new scenarios, each also run turned by 37 degrees and mirrored: `structure_channel_open_short_deck`, `_long_deck`, `_flat_ground`, `_beside_road`, `_two_decks_in_row`; `structure_osm_bridge_` `snap`, `short_gets_class_minimum`, `tiny_is_skipped`, `wrong_class_not_snapped`, `direction_filter`, `name_preference`, `two_in_row_merge`, `two_apart_stay_two`, `known_deck_not_doubled`, `no_road_in_reach`, `short_road_piece`, `over_gully`, `curved_road`, `at_dead_end`, `bad_records` (points that are not numbers, class 99, a way of length zero, the same way twice), and four fuzz seeds; `water_road_over_river_on_embankment`.
- Every one of them fails when its rule is switched off (`-NoOpening`, `-NoOpeningShield`, `-NoOpeningJoin`, `-NoOsmBridges`): checked by `scratch/bridges/dev/check_off.py`, result 0 scenarios that do not prove their rule.
- A Python model of the OSM stage (`scratch/bridges/osm_snap_sim.py`) agreed with the plugin within 1 % on the first whole-map run (1,636 decks in the model, 1,625 in the plugin); the stage was refined after that (decks that would end at a free road end are skipped, found by the junction arms) and the final run has 1,543 decks.
- Whole map: acceptance N20 fails with 35 bridges and G07 with 22 spans; both are data limits listed in the register (below).

### 11.5 What did not reach the target, and why

The target for "channel blocked" was under 10 %; it is 15 % (204 of 1,374 river and water decks; river decks 14 %, water decks 17 %; decks of 40 m or more: 0 %). All 204 are short decks (16 % of the decks under 40 m). Where the ground is still raised under them:

- 131 end at a junction of three or more roads. The junction surface is a flat plate at road height that holds the ground under it, and a junction is often within 10 m of a short deck (the 1:19 squeeze). A short deck at a junction is mostly plate.
- 73 end at a node of two arms. The approach road beside the deck holds the ground within its half width plus 1.2 m (the road edge must not hang over the trench), and the river polyline of the data often passes the deck near one end instead of under its middle.
- 173 of the 204 have the ground within 1 m of the deck surface at the river line (a real dam); 12 have 2.5 m or more under the deck (a narrow gorge floor that the 2 m grid cannot resolve, not a dam).

To bring the number under 10 % one of these is needed (producer's decision, not started): shorten junction surfaces where they lie over a deck; extend decks past the junction or the bend; or snap the river polyline to the middle of its bridge. Each changes a stage outside this slice.

Other open items:

- The furniture stage (`Tools/roads/barriers.py`) reads the Python roads and does not see the decks the plugin makes, so the 1,543 new decks have no guard rails from it.
- 487 decks (13 %) hold ground at their middle (another road or a junction surface lies in the footprint); they are reported by the carve and exempt in G07.
- The 15 m water window has no off switch.
- N20 and G07 stay red on the whole map with 35 and 22 offenders (data limits, see I54 and I55).

### 11.6 Defaults the producer accepted by starting the work

Please correct any of them: decks only for OpenStreetMap bridges of 20 real metres or more (shorter ones wait for the culvert work of slice 2); minimum deck lengths 16 / 20 / 24 / 28 m (VIL and TRK / ODR and MDR / SH / NH); deck width = road width; no stream water.

### 11.7 Next

The style kit (C4: wing walls, parapet styles, guard posts) waits until the other stage has committed its work in `HtsStructures.*`. Slice 2 is culverts, streams and causeways; slice 3 plates, truss and arch kinds, landmark overrides. None of them is started.


## Appendix A. Files and commands (all offline, D: only)

All scripts are in `D:\HimalayanTruckSim_UE\scratch\bridges\`; outputs next to them. Run with `python -X utf8 -I <script> uk18c ...`.

| Step | Script | Output |
|---|---|---|
| deck numbers | `deck_stats.py uk18c` | `decks_uk18c.json`, `deck_stats_uk18c.txt` |
| OSM bridge fate | `osm_bridge_fate.py uk18c`, `osm_bridge_near.py uk18c` | `osm_bridge_fate_uk18c.json` |
| channel under decks | `channel_blocked.py uk18c`, `deck_over_water.py uk18c`, `deck_profile.py uk18c <uid> [step]` | `channel_blocked_uk18c.json`, `deck_over_water_uk18c.json` |
| waterways from the .pbf files | `extract_waterways.py --pbf central-zone --out waterways_central-zone` (and `northern-zone`, `nepal`) | `waterways_*.json` (13,297 ways) |
| crossings | `count_crossings.py uk18c` | `crossings_osm.json`, `crossings_uk18c.json` |
| embankments over depressions | `fill_runs.py uk18c` | `fill_runs_uk18c.json` |
| pictures | `bridge_shots.py uk18c <name> <uid> side,drive,low[,end 0\|1]`, `crossing_shot.py`, `render_site.py` (offline renderer), `section_chart.py` | `shots/*.png`, `charts/*.png`; copies in `Docs/Research/BRIDGES_pictures/` |
| first slice (section 11) | `osm_bridges.py` (in `Tools/roads/`, data step), `compare_runs.py uk18c br10_off br10_all` (before / after table), `audit_run.sh <tag>`, `blocked_where.py <tag>` and `blocked_clearance.py <tag>` (where the blocked channels are), `debug_deck.py <tag> <uid>` (one deck in detail), `osm_snap_sim.py` (model of the OSM stage), `slice1_shots.sh <tag>` and `slice1_osm_shots.sh <tag>` (pictures), dev loop and switch check in `dev/` (`check_off.py`) | `compare_slice1.md`, `channel_blocked_<tag>.json`, `shots/cmp_*.png`; copies in `Docs/Research/BRIDGES_pictures/slice1/` |

Existing tools used: `scratch/uk_out/uk18c` (run output), `Tools/roads/structures.py` (read), `Tools/kumaon/pngio.py` (PNG writer), `Data/Generated/uttarakhand/kumaon_rivers.json` and `kumaon_base.r16`.
Code anchors: `HtsStructures.cpp:105` (AddBridge), `:165` (pier rule), `:183` (AddTunnel), all in the working copy; `HtsStrip.cpp:10` (fascia 0.9 m); `HtsNetworkOps.cpp:1086, 1140` (end link skips decks), `:2007` (MarkWaterCrossings), `:1490` (MarkStackedLegs), `:1666` (BridgeDeepFills); `HtsCarver.cpp:35` (SpanEndsM 6 m), `:40` (RiverDepthM 1.2 m), `:808` (river bed half width), `:1253` (SpanTile); `HtsRoadMesher.cpp:319` (water stage), `:657` (bridge and tunnel loop, `AddBridge` call at 666); `HtsCellImport.cpp:45` (STRUCT fallback); `Tools/roads/structures.py:24-33, 167` (constants, OSM drop rule).
