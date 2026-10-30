# Road furniture placement rules, 1:1 corridor (R4, 30 Oct 2026)

Producer's scope (30 Oct): everything on and near the road. Split: this document and the data files are the road session's; the env-gap session places the kit pieces from them. Every number is sourced, or labelled a design value (a risk). Frame: grid metres, x east, y north, z EGM96 m (the frame of `graph_v2.json`).

## Data the rules run on (build `claude_temp/r1to1/out/ar_square`, the template; `-Task=CorridorBuild ... -SquareM=32512 -Roads`)

| File | What | Fields used here |
|---|---|---|
| `graph_v2.json` roads[] | every road of the square (641) | `way`, `tags.highway`, `width.final_m`, `lanes`, `bridge`, `tunnel`, `samples [s, x, y, z, hw, curv, ml, mr, gl, gr]`, `edge_l` / `edge_r` runs `[s0, s1, kind, slope]`, `hairpins [s, radius_m, turn_deg]` |
| | samples | `curv` = 1/R (+ left); `gl` / `gr` = natural ground at the left / right carriageway edge minus the road surface, m (+ the ground rises above the road: a cut; − it drops: a fill) |
| | edge runs | `kind`: `open` (ground within ±0.35 m/m over 10 m), `wall` (rises steeper), `drop` (falls steeper), `structure` (deck / bore), `unknown`; `slope` = mean rise per m outward. 0.35 m/m ≈ 19°: design value (a vehicle leaves the road over a gentler slope and comes back) |
| `graph_v2.json` junctions[] | shared OSM nodes | `node`, `x`, `y`, `roads [{road, s}]` |
| `roads/surfaces.json` | junction surfaces and bridge decks | `junctions[].outline [x, y, z]`, `ways`; `decks[].outline`, `way`, `width_m` |
| `roads/crossings.json` | where roads meet water courses | `culverts[]` (course, kind, width_m, at, road, highway, s), `bridges[]` (+ clearance_m), `bridges_without_course[]` |
| `corridor.json` features[] | tagged OSM nodes with grid positions | bus stops, barriers, places, places of worship, power towers, lamps |
| `almora_osm_power.json` | the OSM snapshot (every tag) | power lines (ways `power=line`), tagged nodes |

Counts in the Almora-Ranikhet box: 6 power lines (`power=line`) with 289 towers (`power=tower`; no `power=pole` mapped), 3 bus stops, 1 shelter, 24 places of worship, 23 barriers, 2 street lamps, 4 towns, 449 villages, 1,456 hamlets; no `traffic_calming`, no `passing_place`, no `wayside_shrine`.

## Rules

Side convention: "left" / "right" are the sides of the road's sample order (`gl` / `edge_l` go with the left). Valley side = the side whose edge run is `drop` or whose `gl`/`gr` is negative.

| # | Piece | Where (trigger) | Height / spacing | Source |
|---|---|---|---|---|
| F1 | Masonry parapet, guard stones | **built by the road session** (the generator's `HtsFurniture` on the corridor's real surface, in the road cells: valley side where the ground 4.5-7 m beyond the formation edge lies 2.0 m or more below the road; the kind by class and drop; none inside a junction surface or on a structure) | per the generator | the 2.0 m is the edge-kind `drop` threshold at the probe distance (design); SP:48 600 mm parapets |
| F2 | W-beam, concrete barrier | **built by the road session** with F1 (the generator picks W-beam / concrete / parapet / guard stones / none by class and drop: NH 45 / 22 / 25 / 0 / 8 %, SH 27 / 7 / 38 / 18 / 10 %, minor roads mostly guard stones or none; a drop over 8 m never none); breast walls on the hill side where the cut rises 3 m or more at the probe distance, on 65 % of NH cuts (dice) | IRC:119 700 mm | the shares are the generator's **design values** (producer feedback 2026-10-19: nothing regular); the kit places nothing of F1 / F2 |
| F3 | Delineators | outside of every curve with radius ≤ 150 m (`curv` ≥ 1/150); both sides on `trunk` / `primary` | spacing by radius: R ≤ 30 m: 5 m; 30-60: 10 m; 60-150: 20 m; straights on NH every 50 m; 0.9-1.0 m high | IRC:79 (height, env-gap); the spacing table is a **design value** shaped like IRC:79's table (**to verify**) |
| F4 | Chevron signs | outside of every hairpin (`hairpins[]`) and of curves with radius ≤ 30 m, from 10 m before the apex to 10 m after | every 5 m, 1.0 m to the sign's centre | IRC:67 chevron sign; spacing **design value** |
| F5 | Hairpin bend warning sign | left side, 60 m before each hairpin on each approach (`s − 60` and `s + 60` on the road) | post 2.0 m to the sign's bottom edge (IRC:67 rural mounting) | IRC:67 (hill roads: warning signs 40-60 m ahead; **to verify**) |
| F6 | Steep gradient signs (ascent / descent) | where the grade over 100 m of `z` along `s` is ≥ 8 % (IRC:52 exceptional gradient on NH in hills); sign 60 m before the stretch, each direction | as F5 | IRC:52 gradients 5 % ruling, 6 % limiting, 7-8 % exceptional (**to verify**); the 8 % trigger is a **design value** |
| F7 | Falling rocks sign | hill side where `gl`/`gr` ≥ 6 m (a cut 6 m or higher) for 30 m or more; 60 m before | as F5 | the 'Danger Zone' photo (Nainital road); 6 m is a **design value** |
| F8 | Narrow bridge sign | 60 m before every deck whose `width_m` is narrower than the approach road's `width.final_m` by 0.5 m or more (`surfaces.json` decks vs the road) | as F5 | IRC:67 narrow bridge sign |
| F9 | Km stones, 200 m stones | every 1,000 m of route chainage on the left in the direction of increasing chainage; 200 m stones between (4 per km) | 660 mm (km), smaller (200 m) | IRC:8 (660 mm, env-gap; left side in the direction of increasing kilometrage). Chainage origin: route `s = 0` at the Almora end, a **design value** (the NH's real chainage is not in the data). Face: the next town and its distance (`route` places in corridor.json: Almora, Kosi, Majkhali, Ranikhet) |
| F10 | Direction boards at junctions | junctions with 3 or more arms where at least one arm is `tertiary` or better: one board per arm with the next village and the next town along that arm, with distances | IRC:67 informatory signs; names and distances are real (OSM places, network distance) | `roads/signs.json` is NOT written yet (follow-up: a shortest-path from each arm to the places); until then env-gap places the posts only |
| F11 | Side drain | hill side: along every `wall` run and wherever `gl`/`gr` ≥ 0.3 m; a lined drain 0.6 × 0.6 m in the formation band (the 1.5 m band at road level beyond the carriageway edge holds it) | continuous | IRC:52 lined side drain 0.6 × 0.6 m (secondary summary, **to verify**) |
| F12 | Culverts | at every `crossings.json` culvert site (76 on the square: a course passes under a road that is not a bridge): pipe culvert for a course width ≤ 2 m, box culvert 2-6 m; wider = a bridge (the road session's); and, where a side drain runs more than 125 m without a crossing, a cross-drainage pipe every 100-125 m on the hill side | the course's width | the head's 100-125 m spacing (IRC:SP:42 / SP:48 cross drainage, **to verify**); the 2 m / 6 m type bands are **design values** |
| F13 | Bus stops, shelters | at the 3 `highway=bus_stop` nodes, on the verge; a shelter only at the 1 `amenity=shelter` node | kit | OSM; no invention: villages without a mapped stop get none |
| F14 | Speed humps, lay-bys, passing places | none mapped in the box | | OSM has none here; listed as a gap, not invented |
| F15 | Power towers and wires | towers at the 289 `power=tower` nodes; wires along the 6 `power=line` ways between consecutive towers (sag per span: design) | tower height per the kit (HT lines) | OSM |
| F16 | Wayside shrines | at the 24 `amenity=place_of_worship` nodes (the small ones within 30 m of a road as roadside shrines); at hairpins only where such a node exists within 50 m | kit | OSM; a shrine at every hairpin would be invented: not placed |
| F17 | Barriers, gates | at the 23 `barrier=*` nodes by their value (gate, bollard, toll ...) | kit | OSM |
| F18 | Street lamps | at the 2 `highway=street_lamp` nodes; bazaar streets (`living_street`, `residential` through a `place=town`) get the kit's village lamp every 30 m: **design value** | | OSM + design |

## What the road session builds (not the kit)
- R5 parapets, guard stones, W-beam, concrete barriers and breast walls: done through the generator's `HtsFurniture` (F1 / F2 above). Retaining walls on fills, gabions and rock netting on cuts ≥ 4 m: still open; thresholds to be sourced from IRC:SP:48 / IRC:52 (the texts on hand are scans).
- R6 bridges (41 decks over a course, 33 OSM bridges over no mapped course: causeways or unmapped streams, to be checked against imagery), culverts as structures at the 76 sites, tunnels (none in the box).
- R3 markings (IRC:35, env-gap's `road_markings_spec.json`).

## Gaps (not invented)
- Passing places, lay-bys, speed humps: none in OSM here.
- `roads/signs.json` (direction boards with real names and distances): follow-up.
- The NH's real km chainage.
