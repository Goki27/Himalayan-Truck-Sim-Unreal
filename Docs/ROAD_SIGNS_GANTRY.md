# Overhead gantry boards (Indian highway style) - state 2026-10-21

Optional item (d) of the road-sign kit (`Docs/ROAD_SIGNS.md`): big green boards with white border and lettering on a truss over the road, at the biggest junction approaches.
Made OFFLINE (Blender + Python + files).

> **Status 2026-10-23 (corrects the "NOT RUN" lines below):** `Tools/roads/ue_gantry_import.py` HAS run: first on uk17e (984 instances, 20 gantries, "first run worked"), then uk18c (1,035 of 1,035); `refresh_signs.sh` calls it after `ue_sign_kit_import.py`. The kit has SIX FBX: `SM_HTS_GantryTruss_S21` was built on 2026-10-21 by the roads session in the open Blender (`build_gantry_kit`) when uk18c needed a 21 m span (the gantry session had S17 / S17p5 / S24); a new span in `gantry_kit_spec.json` needs Blender open + `build_gantry_kit` + `check_gantry_kit`. Current files (uk71, 2026-10-23 11:30): 21 gantries in 11 cities (Kotdwar 3, Kashipur 3, Roorkee 3, Rudrapur 3, Haldwani 2, Haridwar 2, Bageshwar, Champawat, New Tehri, Pithoragarh, Almora 1), spans 17 / 17.5 / 21 / 24 m, 1,006 instances of 97 meshes, 1,637 approaches considered, 81 with a spot; Dehradun still has none (the result block below is the uk18c one because `gantry_table.py --check --doc` was not re-run). The uk17e gantry outputs were not saved (uk18c overwrote them): a gantry regression exists only against uk16 (`scratch/gantry/uk16_final`). Design reasons: a board is bilingual when at least half of its lines have a Hindi word (`ceil(0.5 n)`, because `ceil(0.67 * 3) = 3` made 3-line boards English-only); candidates are ALL approaches near a city, planned with the sign planner, not only the approaches that have a roadside board (that list gave nothing for Dehradun and Kashipur); the board is the kit layout scaled as a whole by K = 1.5 (keeps the Kumaon cap height 0.405 m while the kit direction boards are 15 % smaller); roadside boards are KEPT beside region gantries (`repeats`); legs at least 7 m from village building centres; at most 3 per core city and 1 per other, at least 400 m apart; no other big junction (3+ arms, pad radius 8 m or more) between a gantry and the junction it announces.

# C++ stage `Gantries` (2026-10-24): the gantry generator is part of the plugin

`gen_gantries.py` + `gantry_core.py` are ported to C++ (`Plugins/HtsWorldGen/Source/HtsWorldGenCore/Private/HtsSignsGantry.cpp` placement rules and road chain, `HtsSignsGantryGen.cpp` candidates, boards, instances and files, `HtsSignsGantryAudit.cpp` the acceptance tests; public entry `RunGantries` / `AuditGantries` in `Public/HtsSigns.h`). `place_gantries.py` (the Kumaon one-FBX-per-gantry version) is not ported. The Python stays the reference. **Same inputs, same output**: on uk71 (21 gantries, 1,006 instances) and on fin6 with the C++ sign manifest (27 gantries, 1,374 instances) `gantry_instances.json`, `gantry_hindi_words.json` and `gantry_kit_spec.json` are byte-identical to the Python and `gantry_manifest.json` is equal apart from `generated`, the paths and CRLF (rules of the reference: `-MaxTurn=180`); 2-3 s instead of minutes.
```
-run=HtsWorldGen -Task=Gantries -Network=<net_prepared.json> -Ground=<carved.r16> -OutDir=<folder> -Manifest=<signs_manifest.json of the SAME network> [-Villages=<villages_instances.json>] [-GantryKit=..] [-Max=30 -PerCity=3 -PerJunction=1 -Radius=2000 -RadiusOther=1200 -Spacing=400 -BetweenR=8 -K=1.5 -NoBuildings] [-Graph=<road_graph.json>] [-MaxTurn=150] [-Gate]
-run=HtsWorldGen -Task=Gantries -Audit=<gantry_manifest.json> -Network=.. -Ground=.. -Manifest=<signs_manifest.json> [-OutDir=<folder for gantry_audit.json>]       GT01-GT08 of existing gantries on that network
-run=HtsWorldGen -Task=Generate ... -DumpNetwork=<..> -OutR16=<..> -Signs -Gantries [-GantriesOut=<folder>]                    signs, then gantries against those signs (default <folder of -OutR16>/gantries)
Tests/SignsCore/run_signs.bat --gantries --net .. --ground .. --out .. --manifest .. --gantry-kit .. --villages .. | --audit-gantries <gantry_manifest.json> --manifest <signs_manifest.json> ...
```
Rules that differ from the Python (defaults of the C++, `-MaxTurn=180` gives the Python's lines): the lines of a gantry come from the same planner as the roadside boards, so a line whose arm turns back more than 150 degrees (a U-turn: on uk71 and fin6 two and five gantries of the Python version name one, e.g. "Bageshwar" 173 degrees back) is not announced, and with `-Graph` a line the lane graph does not allow is dropped. The refs of the network are NOT matched against OSM here (as in the Python): the gantry stage reads the refs of `net_prepared.json` and inherits them, so give it the same network as the sign stage.
**Acceptance tests of the gantries (GT01-GT08, `gantry_audit.json`, run by every run, `-Gate` makes a critical failure exit 5)**, measured on the network, ground, water and roadside signs of NOW: GT01 no leg footprint closer than 3 m to a road edge or pad - GT02 the span 12 m from every bridge / tunnel - GT03 the lowest board edge 5.5 m over the road surface - GT04 legs and pivot on the ground - GT05 no leg in a river or lake - GT06 every rule of the placer still holds for the spot (it names the rule that fails: other road / pad / sign within 15 m, bend, sight, buildings ...; this is what finds gantries made for roads that moved) - GT07 every line names an arm along which its place is reached by the shortest way, right arrow, no U-turn - GT08 the spacing. The independent Python check `Tools/roads/verify_gantry_instances.py` gives 0 violations on the C++ gantries of uk71 and fin6. **Pitfall:** that script always reads the roadside signs from `Data/Regions/<region>/signs_manifest.json`, the INSTALLED manifest, whatever `--out` says: it reports false "sign within 15 m" violations when the gantries were made against another signs manifest (4 on fin6 until the manifest was the same).
**Tests:** `Tests/SignsCore/run_sign_tests.bat` (54 tests, 245 checks): unit (numpy's pairwise sum, mod, linspace, span, segment distances, turn, chain with touching ends, junction size), integration (small map with the three cities), and break attempts kept as regression tests: empty network, missing / garbage / list-less signs manifest, signs every 10 m along the verge, tunnel and deck, saw-tooth ground, invalid options, missing gantry kit, a garbage villages file, a house at every leg, the same run twice and three at once (byte-identical), gantries audited on roads moved 30 m and on a network without the junction, a UTF-8 output folder. Two rule mutations (a plain-loop sum, the sign rule switched off) are caught by the unit test and by the signs-everywhere test. Found while writing them: a number of a manifest that no integer holds (1e30 as a road) was cast blindly (now `ToInt64` / `ToInt`).

## What exists
| File | What |
|---|---|
| `Data/Furniture/SM_HTS_Sign_Gantry_<lines>_S<span>.fbx` (10) | one FBX per distinct text and span, e.g. `SM_HTS_Sign_Gantry_Haldwani33L_Rudrapur6U_Kathgodam50U_S24` (lines = `Place<km><arrow>`, S24 = 24 m span) |
| `Data/Generated/kumaon_signs_gantry.json` | 10 placements, record format of `kumaon_signs.json` with `type: 'gantry'` (`mesh, x, y, z, yaw_deg, lines, dests, w = span, h = height, junction, road, ref, before_m, lateral_m = leg axis from the centre line`) plus `boards, legs, replaces, road_width, dual, turn_deg, clear_m` |
| `Data/Generated/kumaon_signs_gantry_instances.json` | `{mesh: [[x, y, z, yaw], ...]}` (format of `HtsMapBuildLibrary.SpawnInstancedFromJson`) |
| `Data/Generated/kumaon_signs_gantry_spec.json` | input of the Blender generator (span, boards, lines per distinct mesh) |
| `Data/Generated/kumaon_signs_gantry_meshes.json` | what the exported FBX really contain (re-imported and measured: triangles, bounding box, leg axes, lowest board edge, face normal, UV range) |
| `Tools/roads/place_gantries.py` | placement (uses `place_signs.py`: Net, Ground, Water, walk / make_chain, plan_direction) |
| `Tools/blender/make_road_gantry.py` | Blender generator (uses the sign kit builder `make_road_signs.py` in a private copy: MB, lettering as real geometry, same FBX export call) |
| `Tools/roads/verify_gantries.py` | independent offline check, must print 0 violations |
| `Tools/roads/plot_gantries.py`, `export_gantry_context.py`, `Tools/blender/gantry_preview.py`, `gantry_context.py` | plan pictures and Blender renders (flat preview road, and real carved ground + road ribbons) |
| `scratch/gantry/prev_final`, `plans` (outside the project) | the renders (front, angle, back, driver 60 m, aerial) and plan / zoom pictures that were looked at |

## The mesh (same conventions as the signs)
- 1 unit = 1 m, Z up, one mesh named like the file, 3 slots `M_HTS_Sign_Green` (board face), `M_HTS_Sign_White` (border, arrows, letters), `M_HTS_Sign_Metal` (legs, truss, clamps, board back). FBX export call = the sign kit.
- **Pivot on the road centre line on the ground** (x = y = z = 0). **Board face = +X.** +Y is the right hand of the driver who looks at the face, so the left board is at -Y. Text reads left to right along +Y. Legs reach 2 m below the pivot.
- Two octagonal legs (0.42 m) at y = +-span/2, a triangular truss (3 tubes + Warren web) over the road, boards hang from its lower chord. Span = 2 x (road half width + 3.5 m), half width = width / 2 + shoulder:
  NH 7 m -> 17 m, SH 6 m -> 16 m, dual NH 14 m -> 24 m. The leg footprint (0.6 m) is then 3.2 m clear of the road edge.
- Boards = the roadside layout x 1.5 (letters 0.405 m high). Left board = L / UL lines, right board = U / UR / R lines, one board only if all lines are on one side. On a dual road (one 14 m road in the network)
  the boards hang over the approaching carriageway (centre -width/4). All boards hang from one top line; UV of every board face = the board rectangle (0..1).
- Lowest board edge 6.1 m above the pivot. The carved ground lies 0.45 m under the road surface (carve.py SINK_M), so that is 5.65 m over the road; the truss is higher (bottom chord axis 7.8 - 9.6 m, it sits above the tallest board). Overall height 8.7 - 10.5 m.
- **Triangles per gantry: 1084 - 1471 (mean 1308)**, limit 1500. The lettering outline is the finest of the kit (4 mm), nothing had to be coarsened.

## Rules for the positions (producer, 2026-10-21) and the checks
Both legs: >= 3.0 m from the edge of any road (width / 2 + shoulder, junction pads as discs), on the carved ground, not in a cut face (<= 1.0 m above the road-edge ground), not on a drop (<= 1.6 m below), buried >= 0.4 m,
the two legs within 1.3 m of each other, no river / lake, span >= 12 m from any bridge / tunnel. Road turns < 15 deg over 40 m (the placer keeps 13). No other road edge, junction pad (also 2-arm) or sign (board edge) within 15 m of the span.
150 - 260 m before the junction, face = back along the road, z = carved ground at the road centre. Extra rules I added (otherwise 3 of the first 10 were silly): the approach road goes on >= 150 m behind the gantry
(a stub that ends in the open is no approach; road ends that only touch without a junction in the prepared network are joined for this check), the road 40 - 120 m before it is within 40 deg of the gantry axis, and the terrain does not hide the
lower boards from a driver 80 m before (eye 2.3 m). Two gantries >= 250 m apart, at most 2 per junction.
Selection: of the 125 roadside direction boards 41 approaches (31 junctions) have a valid gantry spot (`scratch/gantry/gantry_candidates.json`; main blockers: bends 48, network chain too short 19, bridges 9).
Ranked by importance-1 destinations (more first), then total importance, then junction size; the first 10 are built (`--max N` for more).

## The 10 gantries (every one replaces the roadside board of the same approach: do NOT spawn that board; `replaces` in the record, index into `kumaon_signs.json`)
| # | junction, road | span | m before J | lines (km counted from the gantry) | replaces roadside board |
|---|---|---|---|---|---|
| 0 | J253 SH 9 (-4395, -744) | 16 | 160 | Chaukhutia 71, Ramnagar 55, Haldwani 99 | `Dir_Chaukhutia69UL_Ramnagar53UR_Haldwani97UR` |
| 1 | J346 NH 309 dual (-2912, 3475) | 24 | 170 | Haldwani 33, Rudrapur 6, Kathgodam 50 | `Dir_Haldwani32L_Rudrapur5U_Kathgodam48U` |
| 2 | J1053 SH 5 (-3051, 3214) | 16 | 208 | Haldwani 33, Rudrapur 12, Kathgodam 55 | `Dir_Haldwani31U_Rudrapur10R_Kathgodam53R` |
| 3 | J346 NH 309 dual, other arm (-2561, 3625) | 24 | 212 | Kaladhungi 42, Nainital 62, Haldwani 34 | `Dir_Kaladhungi40U_Nainital60U_Haldwani32R` |
| 4 | J185 NH 109D (1200, 3521) | 17 | 238 | Khatima 16, Tanakpur 13, Champawat 62 | `Dir_Khatima14L_Tanakpur10R_Champawat59R` |
| 5 | J365 NH 9 (1125, 1633) | 17 | 166 | Lohaghat 15, Almora 97, Tanakpur 53 | `Dir_Lohaghat15U_Almora96U_Tanakpur53R` |
| 6 | J1209 SH 41 (-2675, 2007) | 16 | 250 | Ramnagar 28, Rudrapur 44, Nainital 26 | `Dir_Ramnagar27U_Rudrapur43U_Nainital25R` |
| 7 | J403 SH 40 (-687, 4106) | 16 | 246 | Rudrapur 36, Sitarganj 6, Kathgodam 41 | `Dir_Rudrapur33L_Sitarganj3R_Kathgodam38R` |
| 8 | J808 SH 40 (-3270, 1747) | 16 | 214 | Rudrapur 43, Ramnagar 15 | `Dir_Rudrapur41UL_Ramnagar13U` |
| 9 | J115 NH 9 (433, 3771) | 17 | 204 | Tanakpur 19, Champawat 68, Khatima 9 | `Dir_Tanakpur17UL_Champawat66UL_Khatima7R` |
Verified (`verify_gantries.py`): 0 violations; leg footprint to road edge >= 3.19 m, bridge / tunnel >= 20 m, other road / pad / sign >= 15.2 m, turn <= 11.4 deg, 160 - 250 m before the junction, face within 0.1 deg of the road axis,
lowest point over the carriageway 5.64 - 5.69 m above the road surface, FBX re-import: legs at +-span/2, 3 slots, face normal +X, UV 0..1.

## Regenerate
```
python -I Tools/roads/place_gantries.py [--max 10] [--candidates]   # writes kumaon_signs_gantry.json, _instances.json, _spec.json (Data/Generated); needs the same inputs as place_signs.py
# Blender (MCP or text editor):
g = {'__name__': 'gantry_build'}; exec(open('Tools/blender/make_road_gantry.py').read(), g)
g['build_and_check']('Data/Generated/kumaon_signs_gantry_spec.json', 'Data/Furniture', 'Data/Generated/kumaon_signs_gantry_meshes.json')   # FBX + re-import check + report
python -I Tools/roads/verify_gantries.py                                  # must print 0 violations
python -I Tools/roads/plot_gantries.py --junctions 346,1209 --zoom 1,6    # plan pictures (scratch/gantry/plans)
python -I Tools/roads/export_gantry_context.py --which 1,6                # terrain + roads for the Blender context renders (scratch/gantry/context)
```
Delete old `SM_HTS_Sign_Gantry_*.fbx` that are no longer in the spec first (a changed km gives a new name). Use `exec` into a private dict as above: the module loads the sign kit builder into its own namespace and works in its own scene `HTS_Gantry`
(the sign gallery scene is left alone). The gantry builder was run inside the open Blender (5.2); a headless run (`blender -b --python make_road_gantry.py -- <spec> <out_dir>`) is written but was not tried.

## What the Unreal import needs (later step, NOT done)
1. Same FBX import as the signs, but **auto-generated collision OFF**: the automatic convex hull of a gantry is a solid block over the whole road. Use "complex as simple" or two box colliders at the legs (0.6 x 0.6 m at y = +-span/2).
2. Spawn from `kumaon_signs_gantry_instances.json` / `kumaon_signs_gantry.json`: location (x, y, z) x 100 cm, rotation `FRotator(0, yaw_deg, 0)`, scale 1 (same rule as the signs). Draw distance >= 800 m.
3. **Skip the 10 replaced roadside boards** (`replaces.mesh/x/y/index`; index = position in `kumaon_signs.json`).
4. `Tools/roads/ue_signs_import.py` takes only the meshes named in `kumaon_signs.json` (the gantries are not imported by it) but it EMPTIES the outliner folder `Roads/Signs` on every run: put the gantry actors in another folder (`Roads/Gantries`).
   `Tools/kumaon/ue_import_furniture.py` would import every FBX of `Data/Furniture`, the gantries too: do not use it for them.
5. Check once that the boards face the oncoming traffic (yaw rule) and that the road runs through the span.

## Not done / limits
- No Hindi line (same reason as the signs). km is counted from the gantry (the roadside boards count from their own spot, so the numbers differ by about 2 km).
- 10 of 41 possible approaches are used (`--max N` takes more). Hill approaches are rare (bends: 48 of the 84 approaches without a spot). In the producer's corridor circle (r 1.5 km around (-1700, 1100)) only J1209 is built;
  6 more approaches there have a valid spot but rank lower (J952 SH 10 `Almora 31 / Ranikhet 64 / Lohaghat 56`, J952 SH 37, J997 x2, J924, J802): see `scratch/gantry/gantry_candidates.json`.
- The prepared network (r18) has road ends that touch without a junction (e.g. NH 309 west of J346: road 519 ends at node 475, road 26093 starts there). Chains for this job join them; the road session may want to know.
- The plan pictures draw pads as discs (the real pad polygon is not used); positions follow net r18 and `carved_r18.r16`: run the commands above again if the roads or the carve change.
- Blender: the sign gallery scene was not touched; scene `HTS_Gantry` and its preview objects were removed at the end.
- The signs session later added a region sign kit (`Data/Furniture/SignKit`, `Tools/roads/signlayout.py`, `Docs/ROAD_SIGNS.md` part "Region sign kit"): a board = one plate + letter / arrow / word instances (it has Hindi words). The gantries do not use it:
  they still have one FBX per text and span with the boards as geometry, built by `make_road_gantry.py` on top of `make_road_signs.py` (unchanged since). If the kit becomes the standard, a gantry could shrink to a truss + legs mesh
  per span plus kit plates and glyph instances. (Done for the region maps, see the next part; the Kumaon gantries above are unchanged.)

---

# Region gantries (kit based): Uttarakhand - state 2026-10-21
Task from the top session: overhead boards for the biggest junctions of the new map (`Data/Regions/uttarakhand`), the way it was done for Kumaon, but built from the REGION SIGN KIT (`Data/Furniture/SignKit`, `Docs/ROAD_SIGNS.md`).
Made OFFLINE (Blender + Python + files). Nothing was run in Unreal, no git. The numbers below between the markers are WRITTEN BY `Tools/roads/gantry_table.py` after every run (do not type them by hand).

<!-- GANTRY_RESULT_START -->
**Last run:** road run `uk18c` (`scratch/uk_out/uk18c/net_prepared.json`), generator run 2026-10-21 08:38, roadside signs of 2026-10-21 08:37 (791 signs).
- **21 gantries in 10 cities** (Kotdwar 3, Roorkee 3, Rudrapur 3, Kashipur 3, Haldwani 3, Haridwar 2, Champawat 1, New Tehri 1, Bageshwar 1, Almora 1); 15 on NH and 6 on SH; 5 on dual roads; spans 17 m x8, 17.5 m x8, 21 m x1, 24 m x4.
- 62 board lines (60 with a Hindi word), 36 plates (15 gantries with 2 boards, 6 gantries with 1 board); names without a Hindi word: Lohaghat, Sherkot.
- `gantry_instances.json`: 1035 instances of 98 meshes (149 structure, 36 plates, 850 letters / arrows / Hindi words); 1416 - 1862 triangles per gantry (mean 1627), 41 - 56 instances (mean 49).
- 20 gantries repeat the lines of the roadside board of the same approach (`repeats` in the manifest); km numbers on the boards: 4 - 147.
- Selection: 1731 approaches considered, 522 near a city with a plan, 85 with a valid spot; the main reasons for no spot: chain too short 205; road bends (>= 13 deg over 40 m) 122; another big junction between the gantry and its junction 49; bridge / tunnel 36.
- **Checker** (`verify_gantry_instances.py`, run 2026-10-21 08:41): `TOTAL: 0 violations`. Measured:

```
smallest leg footprint to a road edge 3.20 .. 3.40 m (>= 3.0); structure 33 .. 999 m (>= 12); other road / pad / sign to the span 15.1 .. 104.7 m (>= 15); legs to a building 7.4 .. 391.0 m (>= 7)
turn over 40 m 0.1 .. 12.9 deg (< 15); station before the junction 152 .. 246 m (150-260); toe-in 0.0 .. 0.0 deg; road heading vs face axis 0.0 .. 4.7 deg (<= 8); sight angle 0 .. 39 deg (<= 40); lowest board edge over the road surface 5.64 .. 6.33 m, truss 7.90 .. 9.79 m (>= 5.5); leg ground vs road centre -0.85 .. 0.63 m; leg scale 0.63 .. 0.84
```
<!-- GANTRY_RESULT_END -->

## What exists
| File | What |
|---|---|
| `Data/Furniture/GantryKit/` (5 FBX + `gantry_kit_manifest.json`) | `SM_HTS_GantryLeg` (22 tris), `SM_HTS_GantryClamp` (12), `SM_HTS_GantryTruss_S17`, `_S17p5`, `_S24` (244 / 244 / 292 tris; 814 in all). One mesh each, 1 unit = 1 m, Z up, same FBX export call as the sign kit, one slot `M_HTS_Sign_Metal`. Re-imported and measured. |
| `Data/Regions/uttarakhand/gantry_instances.json` | `{meshName: [[x, y, z, yaw, sx, sy, sz], ...]}` like `signs_instances.json`. **z = ground at the leg** for the leg instances (the leg mesh reaches 2 m below its pivot, `sz` stretches the 14 m template up to the truss); the truss, clamps, plates and lettering carry their own world z. yaw = direction the board face points to (Unreal yaw). |
| `Data/Regions/uttarakhand/gantry_manifest.json` | one record per gantry (`id G0001...`, position, yaw, span, road, ref, junction, `before_m`, `dual`, `boards`, `dests` = name / Hindi / km / arrow, `bilingual`, `repeats` = the roadside board it repeats, `instances`) |
| `gantry_kit_spec.json`, `gantry_report.json`, `gantry_hindi_words.json` (same folder) | the numbers the kit builder needs (spans, truss height, hang, leg height), the run report (counts, failure reasons, inputs used), outlines of Hindi words the sign kit lacks (`{}` = none needed) |
| `Tools/roads/gantry_core.py` | the placement rules and search, shared by Kumaon (`place_gantries.py`, now a thin wrapper, its three output files are byte-identical to before) and the region generator |
| `Tools/roads/gen_gantries.py` | the region generator (candidates, plan of the lines with the sign planner of `gen_sign_manifest.py`, kit layout of the boards, instances) |
| `Tools/roads/verify_gantry_instances.py` | independent check: reads the INSTANCE FILE (what Unreal gets) and rebuilds every gantry from it; must print `TOTAL: 0 violations` |
| `Tools/roads/test_verify_gantry_instances.py` | negative tests: 13 damaged copies (leg too near the road, board too low, letter outside its board, Hindi word missing, wrong arrow, gantry moved along / across the road, no FBX ...) must all be found (14 of 14 with the undamaged copy that must pass) |
| `Tools/roads/gantry_table.py` | writes the result block and the table of this document from the manifest, the report and (with `--check`) the checker |
| `Tools/blender/make_gantry_kit.py` | builds the 5 FBX (+ optional Hindi words with the sign kit's word builder) |
| `Tools/roads/ue_gantry_import.py` | Unreal editor import, modelled on `ue_sign_kit_import.py`. **NOT RUN** (see below) |
| `Tools/roads/export_gantry_region_context.py`, `Tools/blender/gantry_region_preview.py` | terrain + roads + the instance rows of one gantry for the Blender preview (`scratch/gantry/region_renders`: driver view 60 m, aerial, board close-up per gantry; looked at one by one) |

## The gantry
- Leg x2 + truss + 2 - 3 clamps per board + the boards of the sign kit: **plate** (`SM_HTS_SignKit_Plate_W..._H...`) + letters / digits / arrow / Hindi word instances. **Lettering = the Kumaon gantry lettering (cap 0.405 m) = the kit's roadside layout x K = 1.5**
  (the kit's direction boards are ~15 % smaller than the Kumaon ones, so the boards are the kit layout scaled 1.5 as a whole: plate, letters, arrows, Hindi words, same proportions).
- Span = 2 x (road half width + 3.5 m): 17 m, 17.5 m, 24 m (dual roads). Lowest board edge 6.1 m above the pivot = **5.65 m over the road surface** (the carved ground lies 0.45 m under it); the truss sits above the tallest board.
- Boards: left board = L / UL lines, right board = U / UR / R lines (one board if all on one side), on a dual road over the approaching carriageway. Up to 3 lines per gantry (the planner's nearest town of every exit + the big city beyond); km counted from the
  gantry along the route (x 19 / 1000 game m, detour cap 2.6, lines under 1.5 km dropped). A board is bilingual (Hindi word above the English name) when at least half of its lines have a Hindi word in the kit.

## Rules (as for Kumaon) and the selection
Legs >= 3.0 m from the edge of any road (junction pads as discs), on the carved ground, not in a cut face (<= 1.0 m above the road-edge ground), not on a drop (<= 1.6 m), buried >= 0.4 m, the two legs within 1.3 m, no river / lake, span >= 12 m from
any bridge / tunnel, road turns < 15 deg over 40 m, no other road edge / junction pad / sign within 15 m of the span, lowest board >= 5.5 m over the road surface, 150 - 260 m before the junction, face back along the road, the approach road goes on >= 150 m behind it,
the road 40 - 120 m before it is within 40 deg of the axis, the terrain does not hide the lower boards from a driver 80 m before, >= 250 m between gantries (>= 400 m in the selection), legs >= 7 m from every village building centre (`villages_instances.json`).
**New for the region: no other big junction (>= 3 arms, pad radius >= 8 m) on the road between the gantry and the junction it announces** (the junction complex within 45 m of that junction excepted; `--between-r 0` switches it off). Small side-road junctions
(pad radius 2 - 8 m) are allowed. On uk16 without this rule 9 of the first 21 gantries had a big junction in between; with it 11 of the 21 still have a small one on that stretch, the nearest 26 - 152 m ahead of the gantry.
Selection: junctions with >= 3 arms and an NH / SH arm within 2000 game m (38 real km) of the 8 core cities (Dehradun, Haridwar, Haldwani, Roorkee, Rudrapur, Kotdwar, Kashipur, Rishikesh) or 1200 m of the 11 other importance-1 cities; every NH / SH approach with a plan;
score = importance-1 destinations, number of lines, junction size (NH 3 / SH 2 / other 1 per arm), pad radius, dual road, core city, nearness to the city; best first, at most 3 per core city, 1 per other city, 1 per junction.

## The gantries (id, city, junction, road, span, m before the junction, lines: name km arrow)
<!-- GANTRY_TABLE_START -->
| id | city | J | road | span | before | lines (name km arrow) |
|---|---|---|---|---|---|---|
| G0001 | Kotdwar | 391 | NH 534 | 17.5 | 188 | Haridwar 52 L, Kotdwar 5 U, Pauri 74 U |
| G0002 | Roorkee | 1023 | NH 344 dual | 24 | 190 | Chhutmalpur 26 U, Roorkee 7 UR, Haridwar 41 UR |
| G0003 | Roorkee | 2161 | SH 68 | 17 | 194 | Haridwar 33 UL, Kotdwar 81 UL, Roorkee 11 R |
| G0004 | Kotdwar | 723 | NH 34 dual | 24 | 192 | Kiratpur 19 UL, Bijnor 33 UL, Haridwar 58 R |
| G0005 | Rudrapur | 950 | NH 9 dual | 24 | 196 | Baheri 17 L, Rudrapur 38 L, Shaktigarh 20 U |
| G0006 | Kashipur | 940 | NH 734 dual | 24 | 196 | Sherkot 14 U, Bijnor 58 U, Afzalgarh 7 R |
| G0007 | Kotdwar | 310 | NH 534 | 17.5 | 234 | Kotdwar 13 UR, Haridwar 59 UR, Nagina 32 R |
| G0008 | Kashipur | 1552 | NH 309 | 17.5 | 210 | Sultanpur 22 L, Shaktigarh 108 L, Kashipur 12 U |
| G0009 | Champawat | 588 | NH 9 | 17.5 | 236 | Bhowali 91 U, Haldwani 147 U, Gangolihat 52 UR |
| G0010 | Roorkee | 1436 | NH 334A | 17.5 | 152 | Laksar 4 L, Manglaur 18 R, Roorkee 29 R |
| G0011 | New Tehri | 676 | NH 34 | 17.5 | 166 | Chinyalisaur 46 L, New Tehri 9 R |
| G0012 | Kashipur | 1546 | NH 309 | 17.5 | 194 | Bajpur 28 L, Kashipur 21 U, Jaspur 40 R |
| G0013 | Haldwani | 2343 | SH 5 | 17 | 154 | Dineshpur 21 L, Kashipur 61 L, Haldwani 14 U |
| G0014 | Rudrapur | 2261 | SH 37 | 17 | 170 | Baheri 4 L, Rudrapur 25 UR, Haldwani 55 UR |
| G0015 | Rudrapur | 1363 | NH 9 dual | 21 | 162 | Rampur 8 L, Gadarpur 30 U, Haldwani 62 U |
| G0016 | Haldwani | 2181 | SH 10 | 17 | 246 | Bhowali 24 UL, Haldwani 66 UL, Almora 35 R |
| G0017 | Haldwani | 2793 | SH 40 | 17 | 236 | Sitarganj 14 U, Shaktigarh 9 R, Rudrapur 58 R |
| G0018 | Bageshwar | 1876 | SH 60 | 17 | 186 | Bageshwar 18 L, Berinag 45 UR, Pithoragarh 94 UR |
| G0019 | Almora | 651 | NH 309B | 17.5 | 246 | Gangolihat 53 UL, Lohaghat 55 UR, Bhimdatta 126 UR |
| G0020 | Haridwar | 2210 | NH 34 | 17 | 188 | Kiratpur 21 UL, Bijnor 34 UL, Haridwar 56 R |
| G0021 | Haridwar | 1949 | NH 34 | 17 | 174 | Haridwar 62 U, Kiratpur 15 R, Bijnor 29 R |
<!-- GANTRY_TABLE_END -->

## Regenerate (after every new road run: `--tag <run>`, e.g. `uk16`, `uk17`)
```
python -I -X utf8 Tools/roads/gen_gantries.py --region uttarakhand --tag <run> [--max 30] [--per-city 3] [--between-r 8] [--dry | --explore --top 40 --diag Dehradun]   # writes the gantry_* files of the region
python -I -X utf8 Tools/roads/verify_gantry_instances.py --region uttarakhand --tag <run>          # must print TOTAL: 0 violations
python -I -X utf8 Tools/roads/test_verify_gantry_instances.py --region uttarakhand --tag <run>     # the checker finds 13 damaged copies
python -I -X utf8 Tools/roads/gantry_table.py --region uttarakhand --tag <run> --check --doc Docs/ROAD_SIGNS_GANTRY.md      # result block + table of this document
# only if gantry_kit_spec.json (spans, Hindi words) changed: Blender
g = {'__name__': 'gantry_kit'}; exec(open('Tools/blender/make_gantry_kit.py', encoding='utf-8').read(), g)
g['build_gantry_kit']('Data/Regions/uttarakhand/gantry_kit_spec.json', 'Data/Furniture/GantryKit', 'Data/Regions/uttarakhand/gantry_hindi_words.json'); g['check_gantry_kit']('Data/Furniture/GantryKit')
python -I -X utf8 Tools/roads/export_gantry_region_context.py --region uttarakhand --tag <run>    # pictures: Blender, Tools/blender/gantry_region_preview.py (build, render, cleanup)
```
Inputs: `scratch/uk_out/<run>/{net_prepared.json, carved.r16}`, `Data/Regions/uttarakhand/{signs_manifest.json, villages_instances.json, hindi_cache.json}`, `Data/Raw/osm/uttarakhand`, the sign kit. The gantries depend on the roadside signs (15 m clearance, `repeats`) and the village
buildings (7 m): rerun them AFTER a new `signs_manifest.json` / `villages_instances.json`, not before (`gantry_report.json` says which signs manifest a run used).

## Unreal import (`Tools/roads/ue_gantry_import.py`, NOT RUN)
`python Tools/kumaon/ue_run.py Tools/roads/ue_gantry_import.py` with the map open: materials `M_HTS_Sign_*` (created if missing), the 5 gantry FBX -> `/Game/HimalayanTruckSim/Roads/Signs/GantryKit` (collision off, no Nanite), the used sign kit meshes that are not in `.../Signs/Kit` yet are imported from
`Data/Furniture/SignKit`, then `HtsMapBuildLibrary.SpawnInstancedPerCell` once per group (one mesh folder per call, and every call empties the actors whose outliner folder STARTS WITH its folder): `Roads/Gantries/Structure` (cull 1500 / 2000 m),
`Roads/Gantries/Plates` (1500 / 2000), `Roads/Gantries/Lettering_Kit` (600 / 900), `Roads/Gantries/Lettering_Gantry` (only if Hindi words were made for the gantries). None is a prefix of another or under `Roads/Signs`, so the sign import and this one do not delete each other's actors.
Dry-run against a stub of the `unreal` module: every instance routed to its group, the folders do not collide. Look at one gantry first, check that the board faces the traffic and the road runs through the span. It can be run again after a new run of the generator (it empties its own four folders first).

## Not done / limits
- **Dehradun has no gantry** (uk16 and uk17e): the road pieces around the city are not connected (on uk16 the Dehradun place attached to an isolated 75 m piece), so no junction near it gets a plan; none of the junction approaches within 2000 m of the city is assigned to it. Check `gen_gantries.py --explore --diag Dehradun` after a new road run.
- Names without a Hindi word in the places data show English only (the result block names them; a board is bilingual when at least half of its lines have a word, so a board of such lines only is English only). Fix: add the spelling to `signs_overrides.json`, rerun `gen_sign_manifest.py` and `gen_gantries.py`
  (new words are built into `GantryKit` by `make_gantry_kit.py` from `gantry_hindi_words.json`).
- The roadside boards are **kept**: some gantries have the same lines as the roadside board of that approach (`repeats` = its id; >= 15 m apart, no overlap; the result block counts them). Drop those signs from `signs_instances.json` if the gantry should replace them.
- Collision off (like the sign kit); simple boxes 0.6 x 0.6 m at the legs could be added. The Blender pictures use plain road ribbons and discs for the pads, not the real road meshes.
- Blender: only my own scene and datablocks were used and removed at the end (`gantry_region_preview.cleanup()`); the world `HTS_Sign_World` of the sign scene is not touched (own world `HTSG_World`).
