# Roadside placement (the roadside stage), 30 Oct 2026

> **Handover state (31 Oct 18:15, account spend 81 %):** env-gap's state, running work (none), next command and open items are in `Docs/HANDOVER_NEXT_SESSION.md`, section "env-gap (roadside kit + placement, 31 Oct 2026, 18:15 IST)".

This stage places the roadside kit (`Content/HimalayanTruckSim/Roads/Accessories`, 121 pieces plus the lettered km stones) along the roads of a lane graph v2 (`graph_v2.json` of `-Task=CorridorBuild`).

- Every number comes from a standards profile, and every piece carries its rule id and the clause it follows.
- It is region-agnostic: the same code runs on any graph the road pipeline makes. The rules come from the profile of the road's country.
  - A rule whose values a profile does not source is switched off and reported.
  - Another country's code is never borrowed.

## Files

| What | Where |
|---|---|
| Core (plain C++, no engine types) | `Plugins/HtsWorldGen/Source/HtsWorldGenCore/Public/HtsRoadside.h`, `Private/HtsRoadside.cpp` (rules), `HtsRoadsideIo.cpp` (profile, kit), `HtsRoadsideData.cpp` (graph v2, route, ground, chainage, writers), `HtsRoadsideRun.cpp` (`RunFiles`) |
| Editor tasks | `Plugins/HtsWorldGen/Source/HtsWorldGenEditor/Private/HtsRoadsideCommand.cpp`: `-Task=Roadside`, `-Task=RoadsideLevel`, `-Task=CheckRoadsideLevel` |
| Standards profiles | `Data/Furniture/RoadsideKit/standards/IN-IRC.json` (India: IRC / MoRTH), `NP-DoR.json` (Nepal: DoR; sourced values only, every rule off, each with its reason) |
| Chainage sources | `Data/Furniture/RoadsideKit/chainage/<ref>.json`: an anchor (an OSM way with its sourced km), the status (sourced / anchored / estimated), the accuracy, and the places on the stone faces |
| Tests | `Tests/RoadsideCore/run_roadside_tests.bat` (123 checks: unit, break, regression from the corridor run), `run_roadside.bat --graph ...` (a run on real files without Unreal) |
| Lettered km stones | `Tools/blender/roadside/build_km_stones.py <km_stones.json> <out>` (`build_km_set`); check: `HTS_KM_LIST=<km_stones.json>` + `check_km_lettering.py` (765 checks on the 43 NH 109 stones). The Hindi place name is sized so its ink is IRC:8's 80 mm, read as the full height of the Devanagari word, matras included (the Ranikhet-1 stone fills its face that way) [interpretation]; the distance figure's 130 mm is its visible height |

### Profile format

Each value is written as `values: {key: {v, clause, design?}}`:
- `clause`: where the code states the value;
- `design`: present only when no code gives the value. These are the risk list.

Other fields:
- `rules: {id: clause}`: a rule runs only when it is listed here and every value it needs is present.
- `applies_to: {rule: [OSM highway classes]}`: the class lists are themselves a design value.

## Split with the road generator, and the road surface (road R5, 31 Oct)

**Who builds what:** since road R5 (`06d57b4ee`) the road generator (HtsFurniture, in the road cells) builds the parapets, guard stones, W-beam, concrete barriers and breast walls. So P1-P3 are left out by default:
- run tools: `--skip` / `-Skip=`, default `P1,P2,P3`; `none` places them again;
- core: `Options.SkipRules`.

The stage keeps the delineators, chevrons, signs, km and 200 m stones, drains and culverts, and the coming bus stops, power, shrines, gates and lamps (`Docs/ROAD_FURNITURE_RULES.md`).

**Road surface:** the graph's centre-line z sits a median 0.38 m (p5-p95 0.15-0.94 m) above the ground carved under the road. Measured on ar_square of 31 Oct 00:20.
- Across the formation the carved ground is level within millimetres at the median.
- So the built surface is the carved ground plus the seat, not the graph's z.
- With `--seat auto` / `-Seat=<m>` (`Input.SurfaceSeatM`), a piece's code height is measured from the carved surface at the lane edge on its own side, which follows crossfall and superelevation.
- `auto` reads "ground X m under the road" from roads/report.json and adds one height step of the terrain: 0.05 + 0.0219 = 0.0719 m.

**Square run:** 307,754 pieces, audit 0, about 22 s. Pieces short of code height:

| Height reference | Pieces short | Mean shortfall |
|---|---|---|
| Graph z | 48,840 | 0.33 m |
| Surface at the centre line | (not counted) | |
| Surface at the edge | 24,117 | 0.15 m |

The remaining pieces stand beyond the level formation, where the ground falls away.

## Shoulders and the band (road I1, 31 Oct)

Since road I1 (`ce213e6c4`) the formation beyond the carriageway edge is: the shoulder, then a 0.6 m band (the hill-side drain or the valley-side parapet), then the cut or the 2H:1V fill.

| Class | Shoulder | Source |
|---|---|---|
| trunk, primary, secondary (NH / SH) | 1.5 m | IRC:52-2019 Table 6.2 (verified) |
| tertiary, unclassified (MDR / ODR) | 1.0 m | road's design value (the table cell was lost in the extraction) |
| track, service, living_street | 0.5 m | road's design value |
| every other class (VR) | 0.75 m | road's design value |
| band beyond the shoulder | 0.6 m | IRC:52-2019 Table 6.2 note 5 (verified) |

- **Source of the numbers:** graph v2 `shoulder_l` / `shoulder_r` when the road generator writes them (null today), else the profile's `shoulder.*` values with their `applies_to` class lists (prefix match, as the road generator). The same table as `HtsCorridorRoads.cpp` `RdsShoulderM`.
- **Layout:**
  - Warning signs and single chevrons stand in the earthen shoulder, plate edge 0.6 m from the carriageway (IRC:67-2012 cl.4.2: 0.6-3 m).
  - A board too wide for the shoulder (double, triple) goes beyond the band and the drain. Behind a W-beam, everything goes behind the rail.
  - Delineators stand at the outer edge of the usable shoulder (IRC:79-2019 cl.3.8); they may touch the drain lip.
  - Km and 200 m stones stand beyond the shoulder and the band (IRC:8 cl.7.1; road F9).
  - The hill drain and the catch pits sit in the band.
  - Culvert headwalls sit at the valley formation edge, their parapet in line with the valley parapets. The headwall is committed before its catch pit, so a refused headwall leaves no orphan pit.
  - The W-beam (when P3 runs) stands at least 0.75 m out (SP:73 cl.9.7.1) and at the shoulder edge.
- **Audit:** nothing but drains, catch pits, culvert headwalls, barriers and parapet-top delineators may stand in the band (`in the shoulder band`).
- **Square run (I1 build, 31 Oct):** 327,477 pieces, audit 0 failed, as built and code (396,552).
  - Route culverts: 1.3 per km as built, 5.2 per km code.
  - 834 culvert spots were refused because the 2.4 m deep headwall finds no footing on a fill steeper than the formation allows.
  - Pieces short of code height: 51,865, mean 0.35 m. Pieces in the shoulder stand on the 4 m terrain grid, which cannot hold the level formation.
- **Coordination:** the road generator does not know my culvert sites. Its valley parapet may run through a headwall; it should leave a gap there (to tell road).

## Checked against the code texts (31 Oct 2026)

The code texts are in `claude_temp/irc`; tables that are images in the scans were read from rendered pages in `claude_temp/env_gap/research/irc_pages`. Every value of `IN-IRC.json` now says `verified: <file> <clause>` or `unverified: <why>`.

Result: of 69 values, 37 are verified, 4 unverified and 25 our own design values (7 of them as-built values, 3 road's shoulder values) (the 4 IRC:67 values were verified on 31 Oct against the real IRC:67-2012, `irc.gov.in.067.2012.txt`).

**Values fixed after the check:**

| Value | Before | After | Source |
|---|---|---|---|
| Warning signs ahead of a curve | 45 m (IRC:67-2012 Table 15.1, up to 50 km/h) | 50 m | SP:48-2023 cl.10.18.3: "at least 50 to 75 m in advance" on hill roads |
| Chevron spacing | R 500 -> 70 / 140 m | R 450 -> 70 / 140 m, plus the 451-750 and > 750 rows | SP:48-2023 Table 10.2 |
| Delineators | curves R <= 300 m | all curves to R 1000 m, table extended | SP:48-2023 cl.10.18.3 b and Table 10.3 |
| Parapet width | 0.45 m | 0.6 m (usual width); the kit block is 0.45 m and stands inside that band | IRC:52-2019 Table 6.2 note 5 |
| Long place names on km stones | shrunk to fit the face | keep their 80 mm height; the letters are narrowed instead | IRC:8 cl.5.2 |
| Culvert clause | SP:48-1998 cl.8.4.2.4 | SP:48-2023 cl.2.4.2 c (8 to 10 per km) | |
| Side-drain clause | SP:48-1998 cl.8.4 | SP:48-2023 cl.2.4.2 a (60 x 60 cm) | |

**Confirmed as they were:**
- IRC:119 Table 1 (0.6 m drop-off steeper than 1:1), cl.4.6 (700 mm rail, posts 2 m apart) and cl.4.9 (50 m minimum).
- SP:73 cl.9.7.1 (3 m embankments; W-beam on R <= 450 m plus 20 m; 0.75-1.0 m clear), cl.9.2.7, cl.9.4.3 (3 m) and cl.12.3.
- IRC:79 Table 1, cl.3.7, 3.8, 3.10 and 3.11.
- IRC:52 cl.6.10.5 (cross-drain 20 m before a hairpin).
- IRC:8:
  - cl.5.1: 80 / 130 / 100 mm;
  - margins 50 / 75 / 50 mm;
  - cl.5.3: round characters overshoot the line, which supports the digit handling;
  - cl.7.1-7.2;
  - Plate 1: 660 mm = 100 + 385 + 175, body 350 x 250;
  - Plate 2: 1075 mm, body 500 x 250.
- IRC:26 cl.3-4.
- IRC:67-2012:
  - cl.4.2: sign and chevron edge 600 mm to 3 m from the carriageway or paved shoulder edge (we use 0.6 m);
  - cl.4.8: signs at least 0.6 V m apart;
  - Table 15.1: up to 50 km/h a 600 mm triangle, 45 m from the hazard (our 50 m from SP:48-2023 meets both);
  - Table 15.3: chevron spacing equals SP:48-2023 Table 10.2 from R 50 to R 400. Above that the older IRC:67 rows (R 500 -> 70 m, > 500 -> 80 m) differ; we keep the newer hill-road SP:48-2023 table, and chevrons only go on R <= 450 m.

**Still unverified:**
- The parapet block sizes (2-6 m long, 0.6-1.0 m gaps, 0.6 m high). They are only in the superseded SP:48-1998; SP:48-2023 keeps only "parapets with intermittent gaps" (cl.2.7.4).

**Gaps the texts show:**
- IRC:8 Plate 2: the 5th-km stone faces carry four lines (starting or terminal station and its km, then the next important station and its km). Our 5th-km stones carry two.
- SP:48-2023 cl.10.18.3 asks for double chevrons where a curve turns more than 90 degrees and triple chevrons at hairpins. The kit has single chevrons only.
- SP:48-2023 cl.10.18.3 asks for at least three chevrons in view; the placer keeps two or more.

## Rules (IN-IRC)

| Id | What | Source |
|---|---|---|
| P1 | Valley-side barrier warrant: the carved ground falls > 0.6 m steeper than 1:1 beyond the verge, or the fill is 3 m high | IRC:119-2015 Table 1, IRC:SP:73-2018 cl.9.7.1 |
| P2 | Dry rubble parapet blocks 2 / 3 / 4 m, gaps 0.6-1.0 m, inner face at the lane limit | IRC:SP:48-1998 cl.9.4.1, 8.7.4 |
| P3 | W-beam on NH curves R ≤ 450 m + 20 m each side, min. 50 m, panels 4 m, a terminal at each end; culverts, signs and chevrons step behind it | SP:73 cl.9.7.1, IRC:119 cl.4.6 / 4.9 |
| K1 | Km stones every km, left of the direction of rising chainage, 5th-km stone every 5 km, faces with the next place each way | IRC:8-1980 cl.4-7, Plates 1-2; SP:73 cl.12.3 |
| K2 | 200 m stones at 200 / 400 / 600 / 800 m, face to the road | IRC:26-1967 |
| S1 / S2 | Hairpin / curve warning signs 50 m ahead (hill roads), plate edge 0.6 m from the carriageway in the earthen shoulder (beyond the band and the drain when it does not fit, behind the rail where there is one), 0.6 V apart | SP:48-2023 cl.10.18.3; IRC:67-2012 cl.4.2, cl.4.8, Table 15.1; SP:73 cl.9.2.7 |
| M1 | Compulsory sound horn 20 m and overtaking prohibited 80 m before each sharp curve (0.6 V either side of the 50 m warning sign), on the left of the approach. Code: every sharp curve; as built: hairpins only (design, no photo count: `asbuilt.mandatory_hairpins_only`). Route (as built): 33 horn, 35 no-overtaking plates; ar_square audit 0 | SP:48-2023 cl.10.9.3 e, cl.10.9.6; IRC:67-2012 cl.14.11.12, cl.14.7.20, cl.4.8 |
| M2 | Speed limit plate (OSM maxspeed; no tag, no plate) where the limit changes across a junction, on the limited road 25 m from it, facing the entering traffic; not a multiple of 5 km/h or no kit plate: skipped with the reason. 600 mm, numerals 225 mm (Fig 14.37; the kit numerals were 213 mm before). ar_square: 226 plates (30: 4, 40: 8, 50: 214), route 33; audit 0 | IRC:67-2012 cl.14.9.2, 14.9.8, 14.9.9, Fig 14.37 |
| B1 | Bus shelter at each OSM `highway=bus_stop` within 30 m of a road (data (c) OpenStreetMap contributors, ODbL), beyond the shoulder and the band, on the stop's side first, else across. As built also one per village or hamlet within 150 m of an NH / SH / MDR with no stop or shelter within 500 m (photo-estimated). Input: `-Pois=<pois.json>;<places.json>` (the OSM layers in claude_temp/out/osm_layers; never shipped). ar_square: 161 shelters, route 8 (photos 6-10); code density 1 (the only OSM stop); audit 0 | OSM; GAP_LIST item 77 (photos); IRC:80 bus bays are the road generator's |
| R1 | Roadside shrines (small masonry or stone shrine, red flag pole beside it), as built only: 4.5 per 10 km of road, hairpins first then the sharpest curves, at least 1 km apart (design), inside the bend first, beyond the shoulder and the band. OSM places of worship are real temples (the landmark stage builds them): not used here. ar_square: 447 shrines, route 20 (3.7 per 10 km); code density none; audit 0 | Photos: GAP_LIST item 86 / Appendix R (3-6 per 10 km), photo-estimated |
| H1 | Speed breaker on a village road (unclassified, residential) where it meets an NH / SH: the 20 km/h circular hump (R 11 m, 3.0 m chord, 100 mm) across its carriageway on the road surface, 15 m from the junction (stepped out beyond the junction surface). Not on the highway itself: IRC:99 cl.4.3 finds humps ineffective there (speed zones and rumble strips instead; the rumble strips are the road generator's). Bus routes (cl.3.1.1) are not marked in OSM here: not checked. The audit lets a hump stand in its own lane but checks it sits on the road surface and off junction surfaces. ar_square: 108 humps; audit 0 | IRC:99-2018 cl.4.4.1, cl.4.3, Table 3.1; Table 3.3 (15 m, unverified) |
| E1 | LT distribution line, as built only: along the road within 600 m of an OSM settlement (63 % of the route, against the photos' ~60 %), a PSC 8 m pole every 40 m (photos 40-60 m, kit 35-45 m) at the outer shoulder edge on the hill side (the side with more cut wall), stepped up to 6 m along when the spot is taken; one wire per span, pole to pole, stretched and pitched to the poles. OSM maps only 6 HV lines here (lattice towers: not in the kit). The audit lets wires hang and checks both ends sit on poles. ar_square: 27,710 poles, 27,005 wires, route 834 poles; code density none; audit 0. Not yet: transformers (1 per village), stays at angles | Photos: GAP_LIST Appendix R (photo-estimated); kit layout sockets |
| G1 | Direction boards, town entry boards and route shields: the sign stage (HtsSigns, Docs/ROAD_SIGNS.md) run on the corridor at 1:1 from the roadside run (`-SignsRoot=<project> -SignsOsm=<osm folder>`). Graph v2 becomes its network (SignsNetJson: y south, roads split at mid-road junction arms, junction radius from the surface outline); its region is written for the corridor (h_scale 1: km = metres / 1000; MapHalfM covers the square); the ground is the carved terrain; the Hindi word cache is a copy. The boards stand first: every roadside rule gives way to them (Input.Fixed); one instance file spawns both (RoadsideLevel `-MeshFolder=Accessories;Signs/Kit`). Shields every 22.8 / 38 km of NH / SH (the 1:19 maps' spacing in real metres, design). Destinations: OSM places with the region's overrides plus the corridor's (`Data/Furniture/RoadsideKit/signs/almora_ranikhet_overrides.json`, `-SignsOverrides=`): the five OSM place=village nodes within 150 m of the route (Baburkhol, Majkhali, Kosi, Ghinghari Khal, Kalika, each with its node id) at importance 2 and Ranikhet at 1 (the far destination), a judgment on the NH 109 gantry photo at Kakrighat that names a village-rank place (Kausani) beside the district HQs; kathpuriya (an OSM hamlet) left out. Lower-case OSM names get capitals on the board (formatting). The village lines have no Hindi (none sourced), so those boards are English only. Square: 6 direction boards, e.g. 'Kosi 12 km / Ranikhet 44 km / Almora 2 km'. ar_square_level: 5 direction, 4 town boards, stage audit 0; corridor A in the private copy: 1 direction + 2 town boards, 50,470 of 50,470 instances placed, check 0 failed; frames claude_temp/env_gap/place/ue/frames/g1_dir.png, g1_town.png | IRC:67-2012 (the stage's rules, Docs/ROAD_SIGNS.md); OSM places (ODbL) |
| G2 | Real overhead gantries, as photographed (one file per gantry in `Data/Furniture/RoadsideKit/gantries`: the photo and its licence, the EXIF camera point, the OSM way, the travel direction, how far ahead). Placed first, the other rules give way to its posts (never to the board, which is overhead). The board's lowest edge is 5.5 m over the highest point of the pavement and shoulders. The posts' road-facing surface is 0.6 m beyond the shoulder edge on each side, scaled from their ground to 5 cm under the board's top. A post on a junction surface, a deck or a lane, or no ground under it, drops the whole gantry. The code's preferred 7 m column offset, or W-beam, is not built: the real one has neither | IRC:67-2012 cl.4.7 (clearance), cl.4.2 (offset; 7 m / W-beam) |
| C1 | Chevrons on the outer edge, spacing and lead from SP:48-2023 Table 10.2, one set per direction (interleaved). Board by bend: triple at hairpins, double where the deflection is over 90 deg, single otherwise; a wide board with no room steps down to the narrower one. Plates from the IRC:67-2012 drawings: single 500 x 600 (yellow, black arrow), double 1550 x 600 and triple 2300 x 600 (black, yellow 90 deg chevrons). One board per spot of the single-chevron spacing (no spacing table for double / triple: design) | SP:48-2023 Table 10.2, cl.10.18.3, cl.10.9.3 g; IRC:67-2012 Fig 15.72, 15.74, 15.75 |
| D1 | Delineators: all curves to R 1000 m (SP:48-2023 Table 10.3 spacing, approaches 1.8 S / 3 S / 6 S ≤ 50 m), valley side of straights every 60 m with the partner post on the other side (pairs, cl.3.10; as built the valley edge only, photo-estimated), on a parapet the parapet-top piece, else at the outer edge of the shoulder (cl.3.8). Concrete post 0.9 m (cl.3.1: 800-900 mm) | SP:48-2023 cl.10.18.3 b; IRC:79-2019 cl.3.1, 3.10 |
| W1 | Cross-drains every 112.5 m (moved into a sag within 20 m), one 20 m before every hairpin; a catch pit on the hill side, an NP4 1200 headwall on the valley side, hazard markers before it | SP:48-2023 cl.2.4.2 c, IRC:52 cl.6.10.5, SP:73 cl.7.7 / 9.4.3 |
| W2 | Hill-side drain (0.6 m) along the cut-face ("wall") runs of graph v2 | SP:48-2023 cl.2.4.2 a |

**Height.** Pieces stand at their code height above the roadway wherever their buried part reaches the ground. Otherwise they are lowered onto the ground and the shortfall is reported. A piece deeper than `formation.max_drop_m` is left out ("no formation").

**Long pieces** follow the road's grade (pitch); drains follow the ground.

**Priority** (later pieces give way to earlier ones): real gantries → stones → rails → drainage → signs → chevrons → parapets → delineators.

## Km chainage (real, not invented)

NH 109 (`chainage/NH109.json`):
- **OSM:** holds no milestones on the corridor (Overpass, 0 hits).
- **Anchor:** the Uttarakhand PWD road inventory (mis.pwduk.in, road 12 "NH87E/109 Jyolikot Almora Karanprayag", Ch 0 = Jeolikot). Its bridge register puts the 1923 Kosi Bridge at Ch 79.615, which is OSM way 357309432; that identification is inferred.
- **Measurement:** chainage is measured along the route from the anchor. The chain starts at km 68.52, Almora is at km 69.19 and Ranikhet at km 111.78.
- **Checks:**
  - ADB 2014 IEE stone km (Lower Mall Road = 70, Karbala = 66) agrees within about 1 km.
  - The Ranikhet-1 photo shows "रानीखेत 5" five km before Ranikhet; our stone 107 reads "RANIKHET 5".
- **Places:** Khairna is km 35 (ADB), used as the place behind the start.
- **Dome text as built:** the chainage file's photo-sourced `stone_route` (`{text, source}`; a text without a source is refused) is what the stones show on their dome. NH 109: "87E", the old NH-87E number the Ranikhet-1 photo shows on the real stone (2010; risk: stones repainted since may read "109"). The mesh names still follow the ref. Sheet: `claude_temp/env_gap/place/ue/sheets/sheet_km107_close.png` (stone 107 beside the photo: 87E, रानीखेत 80 mm, 5).
- **Without a chainage file:** a numbered route gets no stones, and that is reported.

## Runs

1. **Placement**, offline:

   ```bash
   Tests/RoadsideCore/run_roadside.bat --graph <graph_v2.json> --corridor <corridor.json> --terrain <terrain.json> --kit Data/Furniture/RoadsideKit/roadside_kit_manifest.json --standards Data/Furniture/RoadsideKit/standards --chainage Data/Furniture/RoadsideKit/chainage --out <dir>
   ```

   Or in the editor: `-run=HtsWorldGen -Task=Roadside -Graph= -Corridor= -Terrain= -Kit= -Standards= -Chainage= -Out=`.

   It writes:
   - `roadside_instances.json`: game metres x, -y, z, yaw mirrored, then scale and pitch;
   - `roadside_manifest.json`: every piece with its rule, s, side and shortfall, plus the skips with their reasons, the chain sources and the audit;
   - `km_stones.json`.

   Exit code 0 means the independent audit found nothing.
2. **Lettered stones**: `build_km_set(km_stones.json)` in Blender, then import (`-Task=ImportAssets`, kind fbxkit, destination `/Game/HimalayanTruckSim/Roads/Accessories`, where the slot materials are).
3. **Spawn**: `-Task=RoadsideLevel -Map=/Game/HimalayanTruckSim/Maps/Corridor/<Name> -Instances=<roadside_instances.json>`.
   - One actor per 256 m cell (outliner folder `Roadside_Corridor`), holding one instanced component per piece, collision BlockAll.
   - Idempotent: the earlier cell actors, and their external actor files, go first.
   - Only maps in the corridor folder are accepted.
   With `-Surfaces=<roads/surfaces.json>` (`--surfaces`) the junction surfaces and decks of the road build are the no-go zones; without it, discs estimated from the graph.
4. **Check**: `-Task=CheckRoadsideLevel -Map= -Instances= -Kit=<roadside_kit_manifest.json>`. It checks:
   - the instance count per mesh, and every position (1 cm);
   - every component blocks;
   - every mesh has collision geometry unless the kit builds it without.

## Status (30 Oct)

| Claim | State |
|---|---|
| Rules, audit, break cases, as-built density, surfaces.json, dome text, verified values, seat, skipped rules | Tested: 160/160 |
| Road R2 square (`ar_square`: 641 roads, 1,450 km, roads/surfaces.json with 524 junction surfaces and decks) | Tested: 380,308 pieces in about 5 min, audit 0 failed; route: W-beam 24 %, parapets 18 % of one side |
| Corridor A (old route-only build `ar_roads`) | Tested: 59,845 pieces, audit 0 failed; the UE task's output is byte-identical to the standalone run |
| Private copy HtsDevInfra: level, spawn, check | Tested: 59,845 / 59,845 in place, 6,670 components block; live editor traces 43 / 43 km stones at 66 / 108 cm (IRC:8 660 / 1075 mm) |
| Frames next to the photos of the same stretches | Done in the private copy (`claude_temp/env_gap/place/ue/sheets`). The copy renders the ground as snow (no game module); the pieces render correctly |
| Main map | Done 31 Oct, see "Main run (31 Oct)" |
| Region tiles (tile mode, folders) | 31 Oct: tests 303/303; 4 x 4 real-data seam check 0 differ; editor folders, replace and offset proven in the private copy. Open: road's 4-tile test, the region's lettered km-stone set. See "Region tiles (31 Oct, the region button)" |

## Main run (31 Oct)

- **Run:** `BOARDS=1 bash claude_temp/env_gap/place/ue/run_main_roadside.sh` on road's frozen `ar_square_level`, main binaries 8471d33ff, under the editor lock as env-gap.
  Road's corridor rebuilds re-run it with `NOLOCK=1 NOIMPORT=1` (Docs/RUNBOOK_ROADS.md section K).
- **Imports:** 34 sign plates and chevrons (`-Replace`), 0 failed; the 43 lettered NH109 km stones, 0 failed.
- **Roadside:** 386,321 pieces, 17,913 skipped, audit 0 failed, 26.7 s. Boards of the sign stage: 6 direction, 4 town (259 board parts).
- **RoadsideLevel:** 386,580 instances of 119 meshes in 4,850 cell actors, saved.
- **CheckRoadsideLevel:** 386,535 of 386,580 matched, 3 failed. All 3 were false: a board's letters stack at one x, y (the "k" and "m" of "km" on each line, two arrows),
  and the check paired two lists sorted by x, y, so stacked letters swapped partners. Fixed in this commit: each file instance is matched in 3D to an unused map
  instance within 1 cm, searched in the 1 cm x window; "placed" counts matches only. Proven in the private copy: corridor A 50,470 / 50,470, 0 failed;
  the same file with one letter moved 2 cm: 1 failed. Main's check passes after the next editor rebuild.
- **In the main editor (frames run):** all 259 board parts matched in 3D within 1 cm; live traces hit all 43 km stones (top 66 / 108 cm, IRC:8 660 / 1075 mm).
- **Frames:** `claude_temp/env_gap/place/ue/frames_main`, sheets beside the CC photos in `.../sheets_main` (`frames_main.sh`).
  - g1_dir "Ranikhet 39 km / Baburkhol 28 km" beside the Kakrighat gantry (the photo the destinations were read from); g1_town bilingual "RANIKHET / ALT. 1800 m".
  - km107_close: 87E / Ranikhet 5, as the wm_ranikhet_1 stone.
  - Seen, not the kit: the editor capture renders the ground and the road surface white (snow-like) on main too; the yellow / black walls at the hairpin are not kit pieces (none within 40 m of that shot).
- **Cause of the white:** MPC_HTS_Weather's eight altitude-band vectors (Wet / Puddle / Snow / Ice Low / High) were saved as FLinearColor::Black, alpha 1 = 1 m of snow and full ice
  at the 1,500 m band, in every world without HtsSkyWeatherActor (the editor, commandlets). Sky fixed the saved defaults (b07bf3660); the frame runner also sets all 19 scalars
  to a clear day, the bands to 0 and CameraAltitudeM per shot (runtime only).
- **Re-run after road's look17 (11:11-11:14, inside road's lock, on ar_square_level17):** road's CreateCorridorLevel re-creates the map, so every corridor build of road's ends
  with `NOLOCK=1 NOIMPORT=1 BOARDS=1 bash run_main_roadside.sh <frozen dir>` (head's rule, 31 Oct). Roadside 386,321, audit 0; 386,580 instances;
  CheckRoadsideLevel 386,580 of 386,580, 0 failed (the 3D check in main).
- **Frames again (11:16, `frames_main.sh ar_square_level17`):** the white gate (`white_gate.py`: a frame fails when more than 25 % of its lower 40 % reads above 0.8 in all channels;
  the white set failed 14 of 15 at 53-88 %, seven CC photos pass at 0.1-17 %) passes all 15 at 0-2.3 %. Boards 259 / 259 in 3D, stones 43 / 43 traced. Grey asphalt, earth verges.
  Seen, not the kit: the far slopes render a flat yellow-green (the photos: pine forest, brown grass).

## Region tiles (31 Oct, the region button)

Road's design (`claude_temp/r1to1/REGION_BUTTON_DESIGN.md`): a region at 1:1 is built as 32,512 m tiles of one grid, each frozen as `out/<region>/t_<i>_<j>`. Road's square mode
cuts every way at the tile edge (each run keeps its OSM nodes inside the square). The roadside stage places a tile so that its pieces at a shared edge match the next tile's: none twice, none lost.

- **Tile mode** (`-Tile` / `--tile 1`; the graph's folder must be `t_<i>_<j>`), in `HtsRoadsideTiles.cpp`:
  - **Neighbours:** the own tile and its 8 neighbours that exist are read. Every way cut at an edge is one road again, joined end to start by OSM way id (the end within 3 km of its square's edge, the gap filled straight); `StitchTiles`.
  - **Whole ways:** every tile that holds a run of a kept way is read too, so a long way starts where it starts in every tile. Its spacing, budgets (warnings per km, W-beam share) and seed are the same from both sides.
  - **What is placed:** the neighbours' roads within 2 km of the own square (`-Halo=`, design value), sorted by way id (the rules give way to earlier pieces: one order in every tile). The seed key is the way's first point, not its index.
  - **Ownership:** the pieces in the tile's half-open square `[x0, x0 + size) x [y0, y0 + size)` are written (`KeepOwned`, `OwnedInstances` for the sign stage's board rows). A point on a shared edge has exactly one owner.
  - **Audit:** checks the own pieces against all placed ones (a wire's far pole, a plate's post across the edge).
  - **Ground:** read from the tile that owns the point; a neighbour's terrain is loaded only when a rule asks.
  - **Refused:** tiles of another grid (projection centre, size, off the lattice, two on one square); a missing or broken neighbour graph or terrain stops the run.
- **Km stones across tiles:** the region index (every tile's runs near its edge or carrying a ref, thinned to 50 m, cached as `<out>/../runs/t_<i>_<j>.json`, rebuilt when the graph is newer)
  gives the region's chains (`RegionChains`): the anchor can be many tiles away. Legs on other tiles' roads count their length (Road -2), their stones are those tiles'.
  In tile mode the chains come from the OSM refs, walked from the anchor's own piece (NH 109 is two pieces on the corridor square). The corridor's route legs are one map's numbering, not the region's.
  - Difference to the corridor map: Almora's town streets carry no `ref` in OSM, so they get no stones in tile mode until the chainage file lists those ways with a source.
    On the corridor square, 39 of the route's 43 stones stand on the same spot (1 cm) in tile mode; km 69-72 (Almora town) differ.
    Tile mode puts 81 stones on the square (km 36 near Khairna, km 35 in the ADB source, to km 129 beyond Ranikhet), so the region needs its own lettered stone set:
    the instance file names a lettered mesh per km, and RoadsideLevel refuses a file with a mesh that is not imported (nothing changes). Open: build and import the region's set once per
    region from its chain (Blender `build_km_set`, then `-Task=ImportAssets`) before its tiles' RoadsideLevel.
- **Level:** `-Folder=T_<i>_<j>/Roadside_Corridor` (road's per-tile folders) and `-Offset=<x>,<y>` (game metres, if the region map's origin is not the grid's). A tile run replaces and checks only its own folder. The corridor run leaves `T_` folders alone.
- **Script:** `MAP=<region map> NOLOCK=1 NOIMPORT=1 BOARDS=1 bash run_main_roadside.sh <region>/t_<i>_<j>` (tile mode from the folder name; `MAP` is required, a tile never goes into the corridor map; `TILE_OFFSET=x,y`).
- **Order:** a tile's pieces near an edge depend on the neighbour's roads. Place a tile after its neighbours' frozen folders exist (road's pass 1 builds all of them), or re-run the roadside chain of each built neighbour after a tile is added.
- **Tests:** RoadsideCore `tiles`, `ref_chain`, `region`, `tile_audit`:
  - one NH road cut at an edge in a straight and at a bend, code and as-built density: the two tiles' pieces equal the uncut road's exactly, including the km stones;
  - a 60 m gap filled alike from both sides; the halo; junction arms; open ends;
  - every grid error refused; a ring way;
  - a chain anchored two tiles away; the light index written and read back;
  - the tile audit.
- **Real data** (`claude_temp/env_gap/tiles`: `split_tiles.py` cuts the corridor square into 4 x 4 tiles of 8,128 m as road's square mode would; `run_tiles.sh`, `compare_tiles.py`, `analyse16.py`):
  - **Seam check** (`compare_seams.py`, the check for road's 4-tile test). In tile mode each tile also writes `seam_pieces.json`: what it made within 300 m beyond its square. It must equal what the neighbour wrote there.
    Result: 56 tile pairs, 48,429 pieces in the bands, 0 differ. Audit 0 failed in all 16 tiles.
  - **Against the uncut square** (the square as one tile): 386,564 pieces against 386,550 from the 16 tiles; 240 / 226 differ (0.06 %), mostly hill-drain panels and delineators moved a few metres.
    The cause is the fixture, not the seams: an edge-kind change that falls between the two samples of a cut is snapped to the middle of the gap.
    Before lone samples were kept the difference was 4,733. Road's square mode drops a run of one node, so a way can start one segment later than in the uncut graph, which moves its phase.
  - **Editor (private copy HtsDevInfra, its corridor map; `tiles/ue_tiles_test*.sh`):**
    - t_1_1 and t_2_1 spawned into `T_1_1/` and `T_2_1/Roadside_Corridor`; each checks 27,567 / 27,567 and 26,939 / 26,939 in its own folder;
    - t_1_1 spawned again replaces its own 309 actors only (t_2_1 still 26,939 / 26,939);
    - the corridor's own file checks 50,470 / 50,470 in corridor mode with both tile folders in the map;
    - `-Offset=1000,-500`: the check passes with the offset, fails without it; the wrong file in a folder fails;
    - `-Offset=abc` and `-Folder=../x` are refused before anything changes;
    - an empty file empties a folder (the test's clean-up);
    - first try: t_2_1 was refused whole because the copy has no lettered stones K059 / K061 / K063 (see the stone set above).
  - **Boards in tile mode (BOARDS=1, 31 Oct afternoon):**
    - First try, the sign stage per tile on the tile's own roads: 24 board parts differed at one edge. A "Kosi 15 / Baburkhol 26" board came from one tile only: a board's lines are shortest paths to places tens of km away, and the two tiles saw two networks.
    - The fix: tile mode runs the sign stage ONCE per region, on every tile's roads joined, with each tile's ground loaded only when asked and at most 9 at a time.
      - It is cached in `<out>/../signs_region` and made again when a tile's graph or terrain is newer.
      - Every tile takes its own square's board rows, uses every board as a fixed piece, and writes the rows just beyond its square into the seam file.
    - Result on the 4 x 4 test:
      - the region stage gives 6 direction and 4 town boards, as the uncut square;
      - the 16 tiles write the same 259 board parts and one gantry (a board, two posts) as the uncut square;
      - the seam check, boards included: 56 pairs, 48,531 pieces, 0 differ.
    - Not measured yet: the region stage's time and memory on a whole region of 32.5 km tiles.
  - **Break tries:**
    - stop with a message (exit 3): a folder that is not t_<i>_<j>, a neighbour off the lattice (3 m; also caught a broken fixture of 99-vertex tiles), a missing neighbour terrain, a broken neighbour graph;
    - survived: a corrupt or read-only cache (rebuilt or used without writing), odd folder names (ignored), halo 0;
    - fixed: a cache of another region under the same output folder is no longer taken (each cache names its source graph).

## Real gantries: NH 109 at Kakrighat (31 Oct, G2)

The producer noticed that the real overhead gantry at Kakrighat was missing. The photo is `File:NH_109_at_Kakrighat.jpg` (ArmouredCyborg, CC BY-SA 4.0, 6 Oct 2024; the reference copy is in claude_temp/env_gap/refs, never in the project).

- **Where:**
  - The EXIF GPS (Commons API) puts the camera at 29.545968 N, 79.532049 E. That is 12 m from NH 109 way 61909883, and OSM's hamlet "kakrighat" lies 259 m away.
  - The photo looks toward Almora, along the way's node order. The road there is straight for 140 m, then bends left, as in the photo.
  - The gantry stands 30 m ahead [design: 20-40 m from the photo's pixel ratios, the phone's field of view is not in the EXIF].
  - The yellow-topped stone at the left post reads "काकड़ीघाट 0".
- **What (the mesh, kit batch 5, `Tools/blender/roadside/parts_batch5.py`):**
  - The text is the photo's: a yellow header "राष्ट्रीय राजमार्ग आपकी सेवा में सदैव तत्पर" with an NH plaque at each end (the plaques' lettering cannot be read: built as NH 109).
  - Over a green panel with a white border sit three blocks: अल्मोड़ा Almora 23 ↑ | कौसानी Kausani 74 ↑ | बागेश्वर Bageshwar 101 ↑. The separators sit where the photo has them, at 30 % and 65 % of the width.
  - The Devanagari is shaped by the project's `hindi_outlines.ps1`; the outlines are in `gantries/hindi/`.
  - The board is 12.6 x 1.91 m (header 0.68 m), from the photo's ratios scaled to the posts' span on the 7 m NH. Its photo-check: the posts below the board are 2.97 board heights, i.e. 5.7 m, and the code's 5.5 m is used.
  - Two round light-grey columns 0.30 m (photo), base plate 0.36 m [design].
  - Kit tests (`check_env_gap_kit.py`), 1,343 checks with the export; the gantry part:
    - sizes, the overhead flag;
    - the yellow header 93 % and the green panel 94 % of their area, the white border 6.5 %;
    - 1,052 white and 834 black lettering faces, all in front of the face and inside the board;
    - rays from 40 m in front hit the face, from behind bare metal;
    - the post 0.30 m wide and 7.52 m tall.
- **Side by side with the photo:** `claude_temp/env_gap/gantry/compare_board.png` (Blender preview). Proportions, the three blocks, the separators and the header line up with the photo. Inter's digits are wider than the board's, so the km are narrowed to 0.8.
- **The chainage, checked against the board:**
  - The board's "Almora 23" puts it at NH 109 km 46.2 (Almora km 69.19 on the chain), while the roadside chain gives km 44.8 there: 1.4 km apart, more than the chainage file's +-1.0 km.
  - The board shows the photo's numbers. This is a new data point for the chainage (open).
- **Survey of other gantries and big boards on the corridor (31 Oct):**
  - OSM (Overpass, 29.49-29.80 N, 79.38-79.73 E) has 0 `man_made=gantry`, 0 `traffic_sign`, 0 milestones, 0 information boards and 0 road `destination` tags.
  - Commons (a search for NH 109 / Kakrighat / Khairna / Kosi, plus the 44 reference photos) has no other gantry or readable direction board. Ranikhet-1 shows a green board behind the km stone that cannot be read.
  - So Kakrighat is the only real gantry on file. The junction direction boards stay the sign stage's (G1).
- **Real data run** (level19, the standalone runner with `--gantries`):
  - 3 pieces: the board 32.3 m ahead of the camera, its posts 11.56 m apart (the right one on the cut side, its ground 1.4 m higher, as in the photo);
  - 386,307 pieces, audit 0 failed; the sign stage's boards unchanged.
- **Tests:** RoadsideCore `gantry` (24 checks):
  - the file refused without its photo, licence, camera source, travel or a sourced distance; the kit's overhead flag;
  - position, yaw, the 5.5 m clearance, post offsets and heights; the audit, which fails a board 0.5 m too low;
  - a piece right under the board stays (mutation: without the overhead exception it is refused, and the test fails);
  - travel backward; the camera 80 m off, a missing way, beyond the road's end, no kit piece, a post on a junction surface: no gantry at all, and the skip names it;
  - on a tile edge: one board, two posts from the two tiles.
- **Main:**
  - `run_main_roadside.sh` passes `-Gantries=<Data/Furniture/RoadsideKit/gantries>`. It imports the two meshes (`import_gantries.tsv`) once when main has them not yet, also under `NOIMPORT=1`, so road's next corridor build brings them in inside its lock.
  - Needs main binaries with G2: the head's editor rebuild after this commit. Older binaries ignore `-Gantries=`.
  - The proof frame is the shot `g2_kakrighat` of `frames_main.sh`: the camera at the photo's spot, 1 m left of the centre line, eye 1.6 m, 66 degrees, beside the photo.

## White-black parapets (31 Oct, visual review)

The producer (visual review images 6-8) saw too many concrete walls by the road. His rule: walls and parapets only on the valley (drop) side where the real road has them, as white-black blocks with gaps, none on the hill side, never a continuous wall. Road is to drop its own walls, which makes P2 the single owner.
- `Options.ParapetPaint` (`-ParapetPaint=BW` / `--parapet-paint BW`) lays P2 as the kit's white-black 3 m block `SM_HTS_Rd_Parapet_L3_BW` (IRC:35-2015 cl.14.3.5 object marking), the only length the kit paints. The gaps stay SP:48's 0.6-1.0 m. An unknown paint places no parapet and says so.
- `run_main_roadside.sh`: `PARAPETS=1` passes `-Skip=P3 -ParapetPaint=BW` (P2 and its P1 warrant on, W-beam off). It is turned on only after road drops its walls, and needs main binaries with this commit.
- On level19: 74,059 blocks, 222 km on the valley drops of 1,450 km of road (about 18 % of one side with the gaps, as the as-built rate from the photos); audit 0 failed.
- Test `parapet_paint` (5 checks: plain by default, BW blocks valley side only, gaps, nothing on the hill side, unknown paint refused); mutation (the BW name dropped) caught.
- The W2 hill-side drain stays (visual review: drains as in real life).
- **Drain tilt (31 Oct, the g2_kakrighat frame):** hill-drain pieces stood tilted out of the cut face. Their pitch followed the ground under their two ends, and one end reached up the face.
  - A drain now follows the ground only within 3 deg of the road's grade [design], and keeps the road's grade beyond that.
  - Level22: drains off the road's grade by more than 5 deg fell from 8.3 % to 0.34 % (1 in 5 sampled), those over 10 deg from 930 to 39. The rest follow the carved surface the placer reads, not the cut face.
  - Steep drains that remain are on steep roads: the graph's own grade over 10 deg (village roads).
  - Test `drain_tilt`: ground stepping 1.5 m every 4 m gave 20.6 deg before the fix, 0 after; a gently waving band is still followed.
- **Kakrighat proof frame** (main, level22, 31 Oct 17:40): `claude_temp/env_gap/place/ue/sheets_main/sheet_g2_kakrighat.png`. It shows the gantry 30 m ahead, with the straight road and the hill cut on the right as in the photo. White gate: 16 frames, 0 failed.
- **Hairpin apexes (visual review image 30):** 25 of 39 route hairpins have no parapet block within 25 m of the apex, on level22 to level24. At 23 of them the ground beside the outer edge rises above the road (median 4.07 m on level23), so the valley-only rule rightly places none there. The fix is road's apex platform (D-HP1). Tool: `claude_temp/env_gap/gantry/apex_ground.py`.
- **One owner per parapet (head's order 31 Oct, task #4, accepted in writing):** P2 is the only valley-side parapet, road removes its continuous and hill-side walls, the W2 drain stays.
  - **The audit check `road furniture check`** (`RoadFurnitureOverlaps`, run by RunFiles whenever P2 placed blocks and the graph's folder has road's `roads/manifest.json`) fails every P2 block that overlaps road's own PARAPET / STEEL / CONCRETE triangles in plan, with the block grown 1 m across the road each side (the same edge) [design].
    - Road's game frame is read from `roads/report.json` offset_m: grid (x, y) = (X + ox, -(Y + oy)). Measured on level20: the road surface lies within 3.56 m of the centre line in this frame, against a p90 of 7.25 m without the offset.
    - Rock faces do not count. The check takes 2 s on the square.
  - **Test `road_furniture`** (10 checks; mutation: the frame offset dropped, caught):
    - road's parapet on the block; a parapet 0.6 m beside it; a vertical wall face (a line in plan); concrete;
    - 1.8 m away passes, road surface triangles pass, rock passes, other rules are not measured;
    - a missing manifest or a broken cell is an error.
  - **Level20 today** (road's walls still built): 52,593 of 74,666 P2 blocks would double road's furniture (PARAPET 48,235, CONCRETE 3,825, W-beam 533); the audit fails and the chain stops. After road drops its walls it must read 0.
  - **The run that turns P2 on:** `PARAPETS=1 NOLOCK=1 NOIMPORT=1 BOARDS=1 bash claude_temp/env_gap/place/ue/run_main_roadside.sh <frozen dir>` (road's call at the end of each corridor build, with PARAPETS=1 added). It needs main binaries with 03fa0bef3 and this commit.

## Density: as built (default) or code

`Options.Density`: `-Density=as_built|code` / `--density`.

- **As built (the head's decision of 30 Oct, the default):** the code's warrants decide where an item may stand. Their number is thinned to the rates seen on the Kumaon photos, keeping the strongest warrants. The rates are the profile's `asbuilt.*` values, all photo-estimated (GAP_LIST Appendix R, 44 CC photos):
  - W-beam on 30 % of a side: the sharpest curves keep their rail, the others get the parapets their warrant gives.
  - At most 3 warning plates per km: hairpins first, then the sharpest curves.
  - Chevrons on the sharpest 25 % of the curves and on every hairpin, at most 5 per curve and direction.
  - Straight delineators on the valley edge only (the photos show no hill-side partner).
  - 2 cross-drains per km in the sags; the IRC:52 hairpin drains stay.
- **Labelling:** each thinned piece carries "as-built density: photo-estimated rate (AB)" in its clause.
- **Fallback:** a profile without the rates falls back to the code.
- **Corridor A route (54 km):**

  | Item | As built | Code | Photos |
  |---|---|---|---|
  | W-beam | 23 % | 48 % | 20-40 % |
  | Warning plates | 2.8 per km | 8 per km | 1-3 per km |
  | Cross-drains | 1.6 per km | 7 per km | 1-3 per km |

  The audit finds nothing in either mode.

  Chevron boards on the route (as built, 31 Oct): 185 single, 228 double, 308 triple; ar_square 307,754 pieces, audit 0 (code density 374,613, audit 0).

## Frames of M1-E1 (private copy, 31 Oct)

- **Run:** the 31 Oct rules on corridor A (ar_roads, the level of the private copy HtsDevInfra, built before road's I1 shoulders), with the OSM points.
  - 50,408 pieces, audit 0 failed; RoadsideLevel 50,408 of 50,408 placed, check 0 failed.
  - The private copy built clean, including the editor command's `-Pois=`.
- **Frames:** in `claude_temp/env_gap/place/ue/frames`, sheets beside CC photos in `.../sheets`.
  - m1_horn, m2_speed, h1_hump: alone (no photo of these on file).
  - b1_shelter and village_aerial: Chaukhutia bus stand and the aerial village road.
  - r1_shrine: the Jageshwar roadside shrine.
  - e1_line: the Nainital road.
  - The ground of the private copy still renders as snow (known, not the placement).
- **What the frames found, fixed (kit, `check_env_gap_kit.py`):**
  - The compulsory sound horn sign was a red-ring prohibitory plate with a black horn. IRC:67-2012 cl.14.11.1 / Fig 14.57: a blue disc, 2 mm white border, white horn, bell to the left. Rebuilt.
  - Every circular and triangular sign (28 plates) had its ring under the field, 0.5 mm apart: it z-fought in UE (the ring colour flooded the plate at road distance). The ring is now an annulus in the same plane as the field.
  - Re-rendered: the horn plate reads blue and white, the 50 plate red, white and black.
- **Seen, not fixed:**
  - The real Jageshwar-road shrine is a taller stacked-stone spire. The kit's Shrine_Stone (1.3 m) is lower: a kit follow-up.
  - No CC photo of a village bus shelter is on file.
- **Main import list:** the 28 sign plates, the 4 double / triple chevrons, the 500 mm single and Speed50 (`import_manifest.tsv`; FBX in assets/env_gap/road_accessories, the old ones in claude_temp/env_gap/backup_sign_fbx_20261031).

## Open (decided by the head on 30 Oct, in work)

- **Road's F-list (31 Oct, Docs/ROAD_FURNITURE_RULES.md):**
  - Done: F4 double / triple chevrons; F3 pairs on straights.
  - Kept: delineators on all curves to R 1000 (SP:48-2023 cl.10.18.3 b, the hill-road manual) against road's R <= 300 m (IRC:79 cl.3.7).
  - To do:
    - F7 `Rock Fall Area` sign at least 100 m before (SP:48-2023 cl.10.11.1): no rock-fall sites mapped yet;
    - F11 toe wall along the lined drain;
    - F19 rumble strips (IRC:99);
- **UE import:** the four new chevron boards and the 500 mm single need the import (Data/Furniture/RoadsideKit/import_manifest.tsv) before RoadsideLevel runs on the main map.

- **Earth V-drain** on the stone side (Ranikhet-1 photo): a photo-estimated rule.
- **Verge on R2:** the carved ground at the lane limit + 0.3 m lies 0.12 / 0.40 / 0.94 m (p5 / p50 / p95) under the road centre on ar_square (0.52 / 0.75 / 1.27 before). Told road: the 1.5 m formation band is narrower than the terrain's 4 m grid.
- **Country boundaries:** from admin.json, for regions that hold two countries.
- **Wider road scope** (producer: "roads" = everything on and near the road): direction and destination boards, mandatory signs, bus stops and shelters, shrines at hairpins, power poles and wires, village humps. See `claude_temp/env_gap/PLACEMENT_PLAN.md`.
