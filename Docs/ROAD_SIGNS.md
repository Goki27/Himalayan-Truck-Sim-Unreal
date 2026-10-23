# Road signs (Indian direction boards) - state 2026-10-21

Producer request: "signs or boards like Almora 15, a big board where written Almora Haldwani ... and put them in the actual location".
Everything here was made OFFLINE (Blender + Python + files).

> **Status 2026-10-23 (corrects the lines of 2026-10-21 below that say "not imported" / "not done"):** the kit and the instances ARE in the level. The roads session imports them with `python Tools/kumaon/ue_run.py Tools/roads/ue_sign_kit_import.py` (not `ue_signs_import.py` of Phase 1): arguments `Data/Generated/ue_signs_args.json` {region, cell_m 1000, cull_start_m 500, cull_end_m 900, import_meshes (false while the kit is unchanged)}; plain `M_HTS_Sign_*` materials; FBX combined, collision off, no Nanite, no ray tracing, into `/Game/HimalayanTruckSim/Roads/Signs/Kit`; it deletes kit assets whose FBX is gone (the 42 obsolete H165 / H230 / H325 went that way); one actor per 1 km cell via `SpawnInstancedPerCell` into the folder Roads/Signs (emptied at each run). Chain: `refresh_signs.sh` after the houses; signs are regenerated after every network change (`gen_sign_manifest.py --region uttarakhand --tag <road>`, 7-9 min, Blender `build_words` for new Hindi words, then `gen_gantries.py`, Guard, the two imports; signs after villages, gantries after signs). Newest run uk71 (2026-10-23 11:17): 809 signs = 617 direction / 134 town / 58 route, 27,244 instances, 212 meshes used, 109 Hindi words used, 816 unplaced approaches, 177 NH / SH pieces without ref; the kit folder holds 304 FBX incl. 117 Hindi words. Run history: uk1 (dev net) 282 signs, uk13 749, uk16 749 (kit v2), uk17e 768, uk18c 791, uk71 809. Places without a Hindi form on uk71 (22): Agastmuni, Asmoli, Bahsuma, Balach, Bara Wara Khas, Barhapura, Bhensia, Dhampur, Fulbari 25 Ghar, Garja, Haldaur, Kalika Bajar, Khabri Avwal, Khalanga, Lohaghat, Mawana, Narendranagar, Sahanpur, Sahaspur, Sainj, Sherkot, Umri Kalan (fix = the spelling in `signs_overrides.json`, then rerun the generators). The "24 of 133" of `MAP_ACCURACY.md` is another count.

> **Design reasons and pitfalls (from the build, 2026-10-20 / 21):** why a Python generator with Blender exec and real mesh letters, not Geometry Nodes or letters baked into a texture: the producer left it to the builder ("u r the expert u decide"); the Python generator is faster and consistent for 180 and later 800+ signs and uses the exact FBX export call of the km stones; texture letters were dropped because he liked the real letters (direction boards first averaged 833 triangles, max 971, budget 800: met by a lettering tolerance ladder). Kit rebuild: re-running `build_kit` while kit meshes exist in the open Blender (fake users) exported 187 FBX `*.001` / `.002` into `Data/Furniture/SignKit`: check for `.00x` before any import (the builder now replaces instead of suffixing). Letter geometry: Blender scanfill mis-fills glyph islands (use `mathutils.geometry.tessellate_polygon` per outline with holes), `recalc_face_normals` flips isolated glyph triangles, ink extents must read the board-plane axes; the WPF outlines (Nirmala UI Bold, hi-IN, flatten 0.12) have the OPPOSITE winding and the holes of the Devanagari letters filled until hole detection used nesting depth; Blender text cannot shape Devanagari conjuncts (`Tools/blender/hindi_outlines.ps1`). Showing work in the producer's Blender: objects in another scene are invisible to him and MCP screenshots return black when the window is occluded: set `win.scene`, VIEW_3D shading MATERIAL, floor overlay off and the 3D view location / distance / rotation, send renders as files. Unverified: the statement "letters stay above the 200 mm that IRC:67 asks for hill roads" and the km spot check (18 town pairs, median ratio 1.0) were written from memory.
Two parts: **Region sign kit** (below, the one to use for every map) and **Phase 1, Kumaon** (one FBX per sign, still in `Data/Furniture`, older).

# C++ stage `Signs` (2026-10-24): the generator is now part of the plugin

`gen_sign_manifest.py` + `signlib.py` + `signlayout.py` are ported to C++ (`Plugins/HtsWorldGen/Source/HtsWorldGenCore/Private/HtsSigns*.cpp`, public entry `Public/HtsSigns.h`, plain C++ without engine types). The Python stays the reference
(no change to it). **Same inputs, same output**: on the old network uk71 and on the final network fin5 the C++ writes byte-identical `signs_instances.json`, `signs_cells.json`, `hindi_words.json` and `signs_unplaced.json`
(809 / 1,176 signs, same ids, same 27,244 / 41,935 instances) **with the rules of the reference: `-MouthClear=0 -MaxTurn=180`** (the C++ has two rules more by default, below); `signs_manifest.json` differs only in `generated`, `\` against `/` in the paths and CRLF against LF; `signs_report.json` is compact instead of indented. 25-55 s instead of 27-50 min.
```
-run=HtsWorldGen -Task=Signs -Network=<net_prepared.json> -Ground=<carved.r16> -OutDir=<folder> [-Region=uttarakhand] [-Lat0=29.95 -Lon0=79.3] [-Root=<project root with Data/>] [-Graph=<road_graph.json>] [-MouthClear=12.5] [-MaxTurn=150] [-Gate]
-run=HtsWorldGen -Task=Signs -Audit=<signs_manifest.json> -Network=.. -Ground=.. [-OutDir=<folder for signs_audit.json>]       the acceptance tests of an existing manifest on that network
-run=HtsWorldGen -Task=Signs -Compare=<a/signs_manifest.json> -With=<b/signs_manifest.json> [-Tol=0.05]                          same signs? (exit 0)
-run=HtsWorldGen -Task=Generate ... -DumpNetwork=<..> -OutR16=<..> -Signs [-SignsOut=<folder>]                                  the whole-map run then plans its signs (default <folder of -OutR16>/signs)
bash scratch/run_gen_region.sh <tag> <network> uttarakhand "-Lat0=29.95 -Lon0=79.3 -Signs"                                         the same through the run script (it adds -Root, -Region and -SignsOut=scratch/uk_out/<tag>/signs)
Tests/SignsCore/run_signs.bat --net .. --ground .. --out .. [--regions .. --osm .. --kit .. --generated ..] | --compare a b | --audit manifest ...   standalone build of the same files (cl, no Unreal)
```
Everything not named is looked for under `-Root` (default: the project folder): `Data/Regions/regions.json`, `Data/Regions/<region>/signs_overrides.json` and `hindi_cache.json`, `Data/Raw/osm/<region>` (places.json for the destinations, roads.json for the refs, admin*.json), `Data/Furniture/SignKit`,
`Data/Generated[/<region>]` (rivers, lakes), `Tools/blender/hindi_outlines.ps1` (shapes Hindi words the cache lacks, Windows PowerShell, offline). Output: `signs_manifest.json`, `signs_instances.json`, `signs_cells.json` (read by nothing now: the import groups the instances itself), `hindi_words.json`,
`signs_unplaced.json` (with `why`), `signs_report.json`, **`signs_audit.json`** (new). The paths and formats of the import are unchanged.

**Two rules more than the Python (defaults of the C++, 2026-10-24; `-MouthClear=0 -MaxTurn=180` give the Python's output):** no sign within 12.5 m of the end of ANY bridge or tunnel (the Python only keeps 12 m along the road it walks: 11 boards of fin5 stood closer to a mouth of a crossing road), and no line names an arm that leaves more than 150 degrees back along the approach (114 lines of fin6, 4 % of all lines: on a divided road the other carriageway is a separate road, and "Miranpur L" sent the driver into a U-turn; those exits are not announced, a board that keeps fewer than two exits is not made). With `-Graph=<road_graph.json>` (the lane graph of the run) a line whose arm the graph does not let a vehicle enter from the approach, or whose connector turns the other way than the arrow, is dropped as well (8 lines of fin6 before).

**Acceptance tests of the signs (SG01-SG12, `HtsSignsAudit.cpp`)** measure every board of a manifest against the network and ground that is there NOW (not what the planner believed), so a manifest planned on older roads fails before it reaches the map:
SG01 no board in a lane, on a shoulder or on a junction surface (critical) - SG02 the 3 m edge clearance it was planned with - SG03 no board on a bridge deck or in a tunnel (critical) - SG04 no board floats (posts end in the ground) (critical) -
SG05 the ground does not rise into a board - SG06 every board stands beside the road it belongs to, at the planned lateral distance, and that road still ends at a junction (critical) - SG07 a direction board faces its oncoming traffic -
SG08 every line names an arm of the junction along which its place is reached by the shortest way (critical) - SG09 every arrow is the turn onto the arm its line names (critical) - SG10 no board within 12 m of a bridge or tunnel mouth (critical) - SG11 (with `-Graph`) every line's arm is a movement of the lane graph and agrees with the arrow - SG12 no line names an arm that turns back more than 150 degrees (a U-turn; critical).
`signs_audit.json` lists every offender (`offenders`) and the metrics (boards within 25 / 50 m of a mouth, smallest edge clearance). A run audits its own result; `-Gate` makes a critical failure exit 5. Bench scenario `signs_audit_controls`
(`-Task=SelfTest -Only=signs_audit`): one right board that must pass and one control per detector that is wrong in exactly one way. **Old manifest on the final roads** (809 boards of uk71 against fin5, `scratch/signs/audit_old_on_fin5`):
14 boards in a lane or on a shoulder, 2 floating, 4 buried, 128 beside a road that is gone, 462 lines that name an arm that is no longer there or a longer way; the fin5 manifest made by the Python rules passes SG01-SG09 (SG10: 11 boards within 12 m of a mouth, SG12: 114-line class of U-turn lines on fin6); the C++ default output of fin6 passes all twelve, and so does the independent `verify_manifest.py` (0 violations on all 1,114 boards).

Differences from the Python and shortcuts (marked `shortcut:` in the code): the places come from the OSM `places.json` only (the Python takes the same file; `building_places.json` has no Hindi names or altitudes); the OSM-water fallback of the Python (no rivers file) is not ported; Unicode
normalisation (NFC / NFKD of the Hindi and Latin names) uses Windows' `NormalizeString`, other systems leave the text as it is; arrays of numbers in JSON lose "written 38 or 38.0" (integral values print as `38`, which is what the Hindi cache holds); `signs_report.json` is not indented.
Numbers: the file sets `float_control(precise)` and `fp_contract(off)` so that the float32 distances of the planner and the 3-decimal instance maths come out like numpy's.

## Tests of the C++ stage (engineering rules of 2026-10-24)
`Tests/SignsCore/run_sign_tests.bat` builds the stage with `SignsTests.cpp` (no Unreal) and runs 54 tests, 245 checks (the gantry tests are in Docs/ROAD_SIGNS_GANTRY.md), 0 failed: unit tests (floor division, interp, round, arrow thresholds, SHA-1 key, board alphabet, fold, ref, JSON), an integration test on a small synthetic map (T junction on an NH, three places, the real kit: boards exist, SG01-SG12 pass), and the break attempts, each kept as a regression test:
empty network, 0 junctions, tunnel-only network, a bridge deck where the best spot is, class change along the road, place without a Hindi name, same name twice (and a duplicate node), 100 % unplaced (saw-tooth ground), missing / garbage / truncated / wrong-type network, missing places file, no kit, kit folder without FBX, output folder that cannot be made, odd roads (one point, zero length, duplicate uid, dangling arm, loop road, 120-arm fan), hostile place names (quotes, backslash, newline, markup, 300 letters, emoji, Devanagari only), places at the map border, NH without a ref, broken overrides / Hindi cache, bounding boxes, audit on broken manifests, extreme rule settings, NaN / Infinity in the network, points that are not rows, invalid options, a centre that is not on Earth, absurd widths, 2-D points, 30,000 places and a 20 km road with a point every 0.5 m, Hindi word from the cache, a UTF-8 path with spaces and non-ASCII letters, four runs at once, the same run twice (byte-identical).
The editor bench has `signs_audit_controls` (`-Task=SelfTest -Only=signs_audit`: the audit sees each planted defect and passes the good board).
**What broke** (all fixed, each is a test now): the JSON parser overflowed the stack on 5,000 nested lists (limit 256 now) and refused a list that starts with a number and goes on with other values; the stage answered "done" and wrote nothing when the output folder could not be made or a file could not be written; `Compare` with no log function crashed; a road whose points were not clean `[x, y, z]` rows became a road without points, silently (now an error); a marker spacing of 0 ran for ever and a cell size of 0 divided by zero (options are validated); a road of width 1e9 or a coordinate of 1e9 filled the cell index of the whole plane (BuildIndex ran for hours; widths are clamped to 0-100 m, pad radii to 300 m, coordinates beyond 100 km are an error); UTF-8 file names of the Editor were read as the ANSI code page (all file access goes through UTF-8 paths); a kit mesh without an FBX (Pilibhit on fin6) was only a log line of the import (the stage now lists `meshes_without_fbx`).

## Final signs and gantries of a road run: exact commands (2026-10-24, run for fin7 / bfin7 / gfin7)

**The ground the signs are planned on is the FINAL ground of the level: `uk_out/<buildings tag>/carved_buildings.r16`** (roads + the terraces of the houses and landmarks; `env_after_roads3.sh` reads the same file), not `uk_out/<road tag>/carved.r16`: the fin6 signs had 2 boards buried 5 m deep in terraces (D00721, D00779). The network is the road run's `net_prepared.json`; the lane graph is the road run's `road_graph.json` (fin7 has the roads of fin6 byte for byte, so `uk_out/fin6/road_graph.json`).

One script does it all (38 s): `bash scratch/signs_final.sh <road tag> <buildings tag> <guard tag> [road tag of the lane graph]`, e.g. `bash scratch/signs_final.sh fin7 bfin7 gfin7 fin6`. It needs `scratch/signs_core/hts_signs.exe` (the standalone build of the plugin's sign stage: `Tests\SignsCoreun_signs.bat --help` builds it) and runs, in this order, stopping with exit 2 (a file is missing) or exit 3 (a critical acceptance test failed, or a kit mesh has no FBX: nothing is installed then):
```
S=D:/HimalayanTruckSim_UE/scratch; P=D:/HimalayanTruckSim_UE/HimalayanTruckSim; R=$P/Data/Regions/uttarakhand
COMMON="--region uttarakhand --regions $P/Data/Regions/regions.json --osm $P/Data/Raw/osm/uttarakhand --kit $P/Data/Furniture/SignKit --generated $P/Data/Generated --hindi-cache $R/hindi_cache.json --shape-script $P/Tools/blender/hindi_outlines.ps1"
# 1 signs (880 direction + 166 town + 69 route on fin7), SG01-SG12 in signs_audit.json
$S/signs_core/hts_signs.exe --net $S/uk_out/fin7/net_prepared.json --ground $S/uk_out/bfin7/carved_buildings.r16 --graph $S/uk_out/fin6/road_graph.json --out $S/signs/cpp_fin7 $COMMON
# 2 gantries against those signs and the final houses (27 on fin7), GT01-GT08 in gantry_audit.json
cp $R/hindi_cache.json $S/gantry/cpp_fin7/hindi_cache.json
$S/signs_core/hts_signs.exe --gantries --net $S/uk_out/fin7/net_prepared.json --ground $S/uk_out/bfin7/carved_buildings.r16 --graph $S/uk_out/fin6/road_graph.json --out $S/gantry/cpp_fin7 --manifest $S/signs/cpp_fin7/signs_manifest.json --gantry-kit $P/Data/Furniture/GantryKit --villages $S/uk_out/bfin7/villages_instances.json $COMMON
# 3 install (the old files are copied to scratch/signs/backup_installed_<time> first):  signs_manifest / signs_instances / signs_cells / hindi_words / signs_report / signs_unplaced / signs_audit and gantry_manifest / gantry_instances / gantry_hindi_words / gantry_kit_spec / gantry_report / gantry_audit  ->  $R
# 4 guard: houses, trees and rocks against the FINAL boards and gantry legs (1115 boards, none on a road; 82 houses go for a board or a gantry leg); the old gfin7 is kept as gfin7_before_final_signs
bash scratch/hdevsg_cmd.sh "-Task=Guard -Network=$S/uk_out/fin7/net_prepared.json -OutDir=$S/uk_out/gfin7 -Villages=$S/uk_out/bfin7/villages_instances.json -Kits=$R/building_kits.json -Signs=$R/signs_instances.json -Gantry=$R/gantry_instances.json -Forest=$P/Data/Generated/uttarakhand/forest -Rocks=$P/Data/Generated/uttarakhand/rocks -Report=$S/uk_out/gfin7/guard_report.json"
```
(`hdevsg_cmd.sh` is the private build copy of the signs session; `hdev_cmd.sh` runs the same Guard in HtsDev.) The same stages as editor tasks, when HtsDev has been rebuilt with commits 410ca95e .. 5a5e2abf: `-Task=Signs -Network=.. -Ground=.. -Graph=.. -OutDir=.. -Root=D:/HimalayanTruckSim_UE/HimalayanTruckSim -Region=uttarakhand -Lat0=29.95 -Lon0=79.3 -Gate` and `-Task=Gantries ... -Manifest=<signs_manifest.json> -Villages=<houses>`; or both after a whole-map run: `bash scratch/run_gen_region.sh <tag> <network> uttarakhand "-Lat0=29.95 -Lon0=79.3 -Signs -Gantries"` (ground = the run's `carved.r16`, i.e. before the house terraces: use signs_final.sh for the final ones).
After this the chain goes on as before: `scratch/env_after_roads3.sh <road> <bld> <guard>` (guard A, BuildEnv, guard B) reads the installed signs and gantries, then `refresh_signs.sh <guard>` copies `uk_out/<guard>/signs_instances.json` into `Data/Regions` and imports it (the guard's file holds the same 39,579 rows as the installed one when no board stands on a road).
Pitfalls found on the way: `verify_gantry_instances.py` reads the INSTALLED `signs_manifest.json` and `villages_instances.json` of `Data/Regions/uttarakhand` whatever `--out` says (false violations when they are not the files the gantries were planned with; a scratch copy that takes both from other files: `scratch/gantry/verify_gantry_instances_local.py`); the `Guard` output file format of `signs_instances.json` is not byte-equal to the stage's (same rows, other number format).

## Import of the signs into the level: the exact steps (state 2026-10-24, read from the scripts; the live editor was NOT touched to write this)

**Files the stage makes** (`-OutDir`, e.g. `scratch/signs/cpp_fin6`): `signs_instances.json` (what the level import reads), `signs_manifest.json` (records: Guard reads `signs_instances.json`, the gantry stage reads the manifest), `hindi_words.json` (outlines of the Hindi words, input of the Blender word builder), `signs_unplaced.json`, `signs_report.json`, `signs_audit.json`, `signs_cells.json` (**nothing reads it any more**; the import groups the instances itself).

**Order of the chain** (`scratch/signs_after_chain.sh <net tag> <road tag> <bld tag> <guard tag> <chain log>`):
1. Stage output -> `Data/Regions/uttarakhand/` (copy: `signs_manifest.json`, `signs_instances.json`, `signs_cells.json`, `hindi_words.json`, `signs_report.json`).
2. New Hindi words: the instance mesh names `SM_HTS_SignWord_hi_<key>` that have no `Data/Furniture/SignKit/<name>.fbx` (the stage lists them: `meshes_without_fbx` in `signs_report.json`, a WARNING in the log, exit 5 with `-Gate`) are built with Blender (`Tools/blender/make_sign_kit.py`: `build_words('<hindi_words.json holding only the missing keys>', 'Data/Furniture/SignKit')`; headless: `blender.exe -b --python <script calling build_words>`). Any new FBX needs `"import_meshes": true` once in step 7 (fin6: `SM_HTS_SignWord_hi_Pilibhit_8d75`).
3. Gantries (`Tools/roads/gen_gantries.py --region uttarakhand --tag <road tag>`; reads `signs_manifest.json`).
4. Guard: `-Task=Guard -Network=<road tag>/net_prepared.json -OutDir=<guard dir> -Villages=<bld tag>/villages_instances.json -Kits=Data/Regions/uttarakhand/building_kits.json -Signs=Data/Regions/uttarakhand/signs_instances.json -Gantry=Data/Regions/uttarakhand/gantry_instances.json -Forest=.. -Rocks=..` writes `<guard dir>/signs_instances.json` (boards on a road or junction surface removed; with `signs_audit.json` clean none are) and `villages_instances.json` (houses under boards removed).
5. After the overnight refresh chain: `scratch/refresh_signs.sh <guard dir name>`:
   1. `cp uk_out/<guard>/villages_instances.json` and `uk_out/<guard>/signs_instances.json` -> `Data/Regions/uttarakhand/` (the GUARD's signs file replaces the stage's);
   2. writes `Data/Generated/ue_region.json` `{"region": "uttarakhand"}`, `ue_gantry_args.json` `{"region": "uttarakhand", "import_meshes": false}`, `ue_clean_args.json` `{"folders": ["Villages", "Roads/Signs", "Roads/Gantries"]}`; `export HTS_REGION=uttarakhand`;
   3. `retry_ue.sh ../scratch/ue_clean_folders.py 3000`: loads every World Partition actor, destroys the actors whose outliner folder starts with one of the folders, saves;
   4. `retry_ue.sh Tools/kumaon/ue_villages_import_hts.py 1700`;
   5. **`retry_ue.sh Tools/roads/ue_sign_kit_import.py 1700`** = the sign import (below);
   6. `retry_ue.sh Tools/roads/ue_gantry_import.py 1700` (own folders `Roads/Gantries/*`, args `ue_gantry_args.json`);
   7. `ue_show_region.py` (args `Data/Generated/ue_show_args.json` `{"cx": 900, "cy": 3600, "r": 1500.0}`: keeps a 1.5 km window loaded) and `scratch/set_cam_user.py`.
   `retry_ue.sh <script> <timeout s>`: `python Tools/kumaon/ue_run.py <script> <timeout>` (the engine's `remote_execution.py`, multicast bound to 127.0.0.1) again every 20 s while the answer is "no Unreal editor answered" (the editor is busy saving); success = a line `RESULT True`.

**`Tools/roads/ue_sign_kit_import.py`** (editor Python; the Kumaon map `/Game/HimalayanTruckSim/Maps/Kumaon` must be open, else it raises "the map is not open"). Settings `Data/Generated/ue_signs_args.json` (defaults `region uttarakhand, cell_m 1000, cull_start_m 500, cull_end_m 900, import_meshes true`; the refresh writes `import_meshes false`):
1. Materials `M_HTS_Sign_Green / White / Yellow / Black / Metal` in `/Game/HimalayanTruckSim/Roads/Signs/Materials` (plain constant colours, created only if missing; the mesh slots are matched by NAME).
2. Only if `import_meshes`: every `Data/Furniture/SignKit/*.fbx` (305 files on 2026-10-24) -> `/Game/HimalayanTruckSim/Roads/Signs/Kit` with an `AssetImportTask` per file (`replace_existing`, `automated`, no save; static mesh, **combine meshes, no collision, no Nanite, import_uniform_scale 1, no materials / textures**), the slots get the plain materials by slot name, ray tracing off; assets whose FBX is gone are deleted; `save_directory(Kit)`.
3. **`UHtsMapBuildLibrary::SpawnInstancedPerCell(JsonFile = Data/Regions/<region>/signs_instances.json, MeshFolder = "/Game/HimalayanTruckSim/Roads/Signs/Kit", Folder = "Roads/Signs", CellSizeM = 1000, CullStartM = 500, CullEndM = 900)`** (`Source/HimalayanTruckSimEditor/HtsMapBuildLibrary.cpp:553`): reads the file, then destroys every actor whose outliner folder STARTS WITH `Folder`; groups the rows `[x, y, z, yaw, sx, sy, sz]` (game m, x100 to cm; rows with fewer than 4 numbers are skipped; scale 1 when fewer than 7) by the 1 km cell of the row's OWN x, y (not of its sign); one `AActor` per cell labelled `Cell_<cx>_<cy>` at the cell centre (root `Anchor` SceneComponent, static) with one `HierarchicalInstancedStaticMeshComponent` per mesh (`<mesh>_Instances`, static, cull distances cm); the mesh is `LoadObject(MeshFolder/<name>.<name>)`: a missing mesh is a LOG WARNING `SpawnInstancedPerCell: no mesh <name>` and that mesh is skipped; transform = `FTransform(FRotator(0, yaw, 0), P, scale)`; returns the instance count, **-1** when there is no editor world, the file cannot be read or the JSON is invalid (nothing is deleted then).
4. `save_dirty_packages(True, True)`.

**What breaks the import, read from the code (for the C++ port of step 12):** (a) the script never checks the return value: -1 is printed as a count and the run goes on; (b) a mesh with no FBX / no asset is only a log warning (the Pilibhit case: a board without its Hindi word): compare the mesh names of the instances with the folder and fail; (c) `import_meshes: false` plus a new FBX = (b); (d) the folder test is a prefix: a folder `Roads/SignsExtra` would be deleted too; (e) frames and letters share one cull distance (500 / 900 m): letters are unreadable beyond about 150 m; (f) all actors of the folder are destroyed before the new ones exist: a failure in the middle leaves no signs; (g) `retry_ue.sh` retries only on "no Unreal editor answered"; any other failure ends the chain.

# Region sign kit: data-driven signs for every map

Nothing is placed by hand. One script turns the OSM data + the prepared road network + the carved ground of a region into a sign manifest; the signs are assembled from ~190 shared kit meshes by
instancing (a board = 1 frame mesh + letter / arrow / Hindi-word instances), so there is no FBX per sign and any text of any region works.

## Files
| File | What |
|---|---|
| `Tools/roads/gen_sign_manifest.py` | the generator (numpy only, offline): OSM places / refs -> destinations + real km -> verge placement -> kit layout -> manifest + instance list. Helpers `signlib.py` (network, routing, verge search), `signlayout.py` (text -> kit parts, instance maths) |
| `Tools/roads/verify_manifest.py` | independent check of a manifest against network, ground and water; exit code 1 if anything fails |
| `Tools/blender/make_sign_kit.py` | Blender: `build_kit(dir)` (frames, plates, shields, letters, arrows), `build_words(json, dir)` (Hindi words), `assemble_sign(...)` (test assembly in a scene) |
| `Tools/blender/hindi_outlines.ps1` | Hindi shaping with Windows' own text engine (WPF, font Nirmala UI Bold), offline, called by the generator |
| `Data/Furniture/SignKit/` | the kit: 298 FBX (187 kit meshes + 111 Hindi words) + `kit_manifest.json` (sizes, letter advances, layout numbers) + `words_manifest.json`; 5.7 MB |
| `Data/Regions/<region>/signs_overrides.json` | optional, per region: importance / Hindi spelling / skip for single place names (exists for `uttarakhand`) |
| `Data/Regions/<region>/signs_manifest.json` ... | output of a run (see below) |

## Rebuild for a region (new map, or after the roads / ground changed)
```
python -I Tools/roads/gen_sign_manifest.py --region uttarakhand --tag <run>          # <run> = scratch/uk_out/<run>/{net_prepared.json, carved.r16} (run_gen_region.sh) or scratch/dev_out/..._<run>; or --net F --ground F; --osm defaults to Data/Raw/osm/<region>
     # writes Data/Regions/<region>/: signs_manifest.json, signs_instances.json, hindi_words.json, signs_report.json, signs_unplaced.json (--out DIR to put them elsewhere)
# Blender (MCP or text editor), only the Hindi words are new per region:
exec(open('Tools/blender/make_sign_kit.py').read()); build_words('Data/Regions/<region>/hindi_words.json', 'Data/Furniture/SignKit')
python -I Tools/roads/verify_manifest.py Data/Regions/<region>/signs_manifest.json --net <net_prepared.json> --ground <carved.r16>      # must end with 0 violations
```
The region centre comes from `Data/Regions/regions.json` (same projection as `Tools/kumaon/geo.py`). `build_kit(dir)` is only needed when the kit design changes (letter size, plate sizes ...).
The kit is the same for all maps; Himachal / Ladakh / Nepal need only their OSM folder (`Tools/osm/pbf_extract.py`), prepared network and carved ground. Nepali names (`name:ne`) are used where OSM has no Hindi name.
Needs Windows for the Hindi words (WPF); without it the generator prints a warning and writes Latin-only boards.

## What the generator does (rules)
- **Destinations**: OSM `place` nodes (city / town / village / hamlet) with a Latin name (diacritics stripped), importance 1 = district HQ or big city, 2 = town, 3 = village of 5 000+ people, 4 = never. The OSM extract has no wikidata,
  few population tags and no `admin_centre` nodes, so the type decides and a city / town named like its district is the HQ; `signs_overrides.json` corrects single places.
- **Direction board** at every junction approach on an NH / SH (and a big MDR with company): the nearest town of every exit + the nearest big city beyond it, at most 3 lines, at least 2 exits that reach a destination, at least one of them on
  NH / SH / MDR (`--min-main-exits 2`: only junctions of three numbered roads); arrows by the turn angle (U, UL, UR, L, R); 80-150 m before the junction. Junction arms whose road end is not at the junction are skipped (see limits). **km = path length over the prepared network x 19 / 1000** (odometer rule, producer 2026-10-21; `--km-scale` changes it), from the sign; a line is capped at 2.6 x the straight line, lines < 1.5 km are dropped.
- **Town entry board** for every city / town with an NH / SH / MDR within 70 game m (district HQ 120 m) of its centre, 100-170 m before the town, both directions, with altitude. **Route shield** (NH yellow, SH green) after every junction where two numbered routes meet and every 1.2 km (NH) / 2 km (SH).
  Refs come from the OSM ways (matched onto the prepared roads); a piece without a ref inherits the ref of its neighbours.
- **Board size** (v2, 2026-10-21: about 15 % smaller than the first version, which read large next to a 7 m carriageway): direction boards have English letters of cap height 0.25 m (v1 0.27) and Hindi of em 0.26 m (v1 0.28),
  3 bilingual lines = 2.70 m tall (v1 3.25), 2 bilingual lines 1.90 (v1 2.30), 3 / 2 English-only lines 1.90 / 1.30, 2.8-4.8 m wide (v1 3.6-4.8; typically 3.2-4.0); the letters stay above the 200 mm IRC:67 asks for hill roads. Town boards are unchanged.
- **Bilingual** (Hindi above English) when at least 2 / 3 of the lines have a Hindi name (`name:hi`), else English only.
- **Position**: left verge of the direction of travel (India and Nepal drive left), face toward the approaching traffic, >= 3 m from every road edge, not on / within 12 m of a bridge or tunnel, posts on the carved ground (not in a cut face or fill),
  not in a river or lake and >= 1.5 m from a river edge (also where the river band overlaps the road), >= 28 m from another sign, direction boards 140 m apart, at most 4 per 500 m cell. Where no verge spot exists the sign is dropped and listed in `signs_unplaced.json` (about half of the approaches in hills).
- **Overhead gantries**: not here (the gantry session). The kit has `SM_HTS_SignKit_Plate_*` (board alone, pivot = centre of the bottom edge) for them; the `dir` records (`dests`, `junction`) say where a gantry could repeat the board.

## Manifest (`signs_manifest.json`)
Top level: `region, center [lat, lon], h_scale, km_scale, generated, kit, net, ground, osm, count {dir, town, route}, signs: [...]`. Game metres / degrees, axes x east, y south, z up (= Unreal axes, metres x 100 = cm).
```
{"id": "D00001", "type": "dir" | "town" | "route",
 "x", "y", "z"      pivot = foot of the posts on the carved ground (z at the lower post);  "yaw_deg" = direction the face points to = Unreal yaw, FRotator(0, yaw_deg, 0); the face looks at the approaching traffic
 "frame"            kit mesh of the board with posts (SM_HTS_SignKit_Frame_W<w*10>_H<h*100>; route: ..._Shield_<NH|SH>_W<w*100>);  "w", "h" board size (m);  "bilingual"
 "lines"            text as printed, e.g. ["Almora 31 km", ...] / ["JASPUR", "ALT. 245 m"] / ["NH 734"]
 dir:   "dests" [{name, name_hi, hi (Hindi word key), km, arrow, imp, km_route (unrounded), capped, place (OSM node id), exit [road uid, end]}], "junction", "road", "ref", "before_m" (sign to junction), "lateral_m", "score"
 town:  "name", "name_hi", "alt_m", "place", "road", "ref", "before_m"          route: "ref", "marker": "junction" | "route", "junction", "road"}
```
`signs_instances.json` = `{kit mesh name: [[x, y, z, yaw_deg, sx, sy, sz], ...]}`, game metres (3 decimals: the letters stand only 4 mm out of the board, do not round to cm), the frames + every letter / arrow / Hindi word of every sign;
the format of `HtsMapBuildLibrary.SpawnInstancedFromJson` (meshes are looked up by name in one folder). `signs_cells.json` = the same instances grouped per cell (`--cell-m`, default 1 000 m), for ONE actor per cell with ONE HISM component per mesh:
`{region, cell_m, cells: [{cx, cy, x, y, z, signs, instances, meshes: {mesh name: [[x, y, z, yaw, sx, sy, sz], ...]}}]}`, instances in world game metres, all parts of a sign in the cell of its pivot, `x, y` = cell centre, `z` = lowest instance. `hindi_words.json` = outlines of the Hindi words used (input of `build_words`). `signs_report.json` = counts, failure reasons per rule, `used_places_without_hindi`. `--parts` also writes the kit parts of every sign into the manifest.

## Kit conventions (same FBX export call as the furniture props: 1 unit = 1 m, Z up, `axis_forward='-Y'`, `FBX_SCALE_ALL`)
| Mesh | What | Pivot |
|---|---|---|
| `SM_HTS_SignKit_Frame_W<w*10>_H<h*100>` (35: w 2.4-4.8 m, h 1.05 / 1.30 / 1.45 / 1.90 / 2.70 m) | green board, white border, 2 posts + rails, board bottom 2.2 m up | foot of the posts, board centre |
| `SM_HTS_SignKit_Plate_W.._H..` (35) | the same board alone (gantries) | centre of the bottom edge |
| `SM_HTS_SignKit_Shield_<NH\|SH>_W66 / 78 / 90` (6) | route shield on one post | foot of the post |
| `SM_HTS_SignGlyph_<UC_A\|LC_a\|D_0\|P_period ...>` (70), `SM_HTS_SignGlyphK_..` (36, black, for the NH shield) | one letter, cap height 1 m (Inter bold, set 90 % narrow), flat, 2-43 triangles | baseline-left of its advance box |
| `SM_HTS_SignArrow_<U\|UL\|UR\|L\|R>` (5) | arrow, 1 m high | its centre |
| `SM_HTS_SignWord_hi_<Name>_<hash>` (1 per Hindi place name) | a whole Devanagari word, em 1 m, 78-239 triangles | baseline-left |
The FACE of every mesh is +X, text runs along +Y seen from +X. Parts of a sign in world space: `p = pivot + 0.129 * f + u * r + v * z` with `f = (cos yaw, sin yaw)`, `r = (sin yaw, -cos yaw)`; `u` along the board, `v` height,
uniform scale = cap height (letters / words) or height (arrows). `signlayout.py` does this (`layout_dir`, `layout_town`, `layout_route`, `instances`); `kit_manifest.json` has the numbers. Slots: `M_HTS_Sign_Green` (board face),
`M_HTS_Sign_White` (border, letters, arrows), `M_HTS_Sign_Metal` (posts, rails), `M_HTS_Sign_Yellow` / `M_HTS_Sign_Black` (NH shield).

### Kit versions
- v1 (first build): frame heights 1.05 / 1.45 / 1.65 / 2.30 / 3.25 m.
- v2 (2026-10-21, after the review in the editor: the big boards read large next to a 7 m carriageway): frame heights 1.05 / 1.30 / 1.45 / 1.90 / 2.70 m, English cap 0.25 m, Hindi em 0.26 m. `Frame_` and `Plate_` ... `_H165`, `_H230`, `_H325`
  (7 widths each, 42 files) are replaced by `_H130`, `_H190`, `_H270` (42 new files); the old ones were moved out of the kit folder (`scratch/signs/kit_obsolete`). Letters, arrows, shields and Hindi words are unchanged.

## State and what is NOT done
- **Tested** (old Kumaon data: network r18, carved_r18, OSM roads.json; a corridor of the newer network r22 runs too): 289 signs (171 direction, 56 town, 62 route), 135 kit meshes, 8 559 instances, 47 Hindi words, 62 s; `verify_manifest.py`: 0 violations
  (>= 3 m from road edges, left side of the driver, posts on the carved ground, not in water, spacing). The kit (187 meshes, 9 270 triangles) and bilingual boards were assembled and looked at in Blender scene `HTS_Signs`, also placed the way Unreal
  places them (location x, -y, rotation -yaw; instance maths checked).
- **Uttarakhand, newest run** (road run `scratch/uk_out/uk18c`, 2026-10-21 08:35, started by the roads session while the signs session could not be reached; same commands, same output paths): **791 signs** = 587 direction, 141 town, 63 route shields; 215 kit meshes, 26,395 instances, 110 Hindi words used; 6 new Hindi words built in Blender (Chirgoan, Dakpathar, Dehradun, Gopeshwar, Moradabad, Uttarkashi: 117 word meshes and 304 FBX in the kit now); `verify_manifest.py`: 0 violations. The town roads of the new run (Docs/DECISIONS.md D26) gave Haldwani, Dehradun, Kathgodam and more places approaches. The uk17e outputs are in `scratch/signs/uk17e_out/`.
- **Uttarakhand** (run on road run `scratch/uk_out/uk17e`: 27 962 roads, 18 172 junctions, the whole landscape square; rivers / lakes of `Data/Generated/uttarakhand`; OSM `Data/Raw/osm/uttarakhand`): **768 signs** = 583 direction (441 bilingual,
  518 with an NH / SH ref), 123 town (101 places), 62 route shields (36 NH, 26 SH); 214 kit meshes, 25 998 instances, 111 Hindi words, 464 s on one core; `verify_manifest.py`: 0 violations. Output in `Data/Regions/uttarakhand/`.
  Re-run for a newer road run: `python -I Tools/roads/gen_sign_manifest.py --region uttarakhand --tag <run>`, then `build_words` for new words (compare the instance mesh names with the kit folder), then `verify_manifest.py`.
  179 of the 186 destination places have a road within 160 m. Funnel of the direction boards: 4 465 NH / SH approaches (+ 2 at a junction arm that is not at its junction, skipped), 623 reach no destination, 2 501 reach fewer than two
  (or none on an NH / SH / MDR), 1 341 get a plan, **583 are placed**; the other 758 have no verge spot, by the stop reason: chain too short 303 (the road to the junction is under 55 m), road edge < 3 m 254 (parallel road, junction cluster),
  posts differ in height 83, 4 boards already in the 500 m cell 78, river 18, bridge / tunnel 14, cut face 4, too close to another sign 4. Town boards: 135 of 258 sides unplaced (chain too short 114, posts differ in height 12, river 4,
  road edge 3, bridge 2; mostly the dead-end side of a town), 6 towns have no road. Route shields: 3 unplaced (bridge, river). 88 of 1 709 board lines are capped (detour cap), 142 NH / SH pieces have no ref.
  Against uk16 (749 signs; the plugin joined broken highways): 723 signs are identical (same place, same text), 21 differ only by 1-3 km in the text, 4 moved by 1-19 m, 1 route shield was removed, 20 were added (3 boards and 2 shields
  on the joined NH 109 above Kathgodam, 2 boards on NH 9 near Champawat, a Munsyari town board, boards around Narendranagar / Rishikesh / New Tehri / Pauri / Dhumakot).
  Earlier road run uk1 (a dev network): its junction arms were off their road ends (575 of 27 570 arms more than 40 m, up to 300 m); uk13 and later have 2 of 54 000 (the weld was fixed); `gen_sign_manifest.py` still skips such arms.
- **Unreal not done / not touched**: import the FBX of `Data/Furniture/SignKit` (one StaticMesh each, materials by slot name) and spawn `signs_instances.json`. NOTE `SpawnInstancedFromJson` makes one actor per mesh per cell: the 749 Uttarakhand signs
  give 9 405 actors with 500 m cells, 2 682 with 2 km cells. Use `signs_cells.json` instead: ONE actor per 1 km cell (149 cells) with one HISM component per mesh (5 646 components, at most 705 instances in a cell). Letters are unreadable beyond ~150 m: give
  glyph / arrow / word meshes a cull distance of about 250 m. The letters are 4 mm out of the board: if they flicker at a distance, raise `RAISE` in `make_sign_kit.py` (and `raise_` is read back from `kit_manifest.json`) and rebuild the kit.
- Hindi uses the Windows font Nirmala UI Bold through WPF. The outlines become geometry in our FBX; **check the font licence before shipping** (producer). Not Windows = Latin only.
- Limits of the data: the prepared network has holes (distances are capped, free road ends are bridged for routing only); NH / SH pieces without an ref get no shield (39 in the old test, 113 in uk1); about half of the junction approaches in the hills
  get no board (steep verge, river, another road, bridge: listed with reasons in `signs_unplaced.json` / `signs_report.json`); places without `name:hi` get an English-only line (the report lists them); the projection is the centre-based
  equirectangular one of `geo.py` (checked against `mapspec.py`); blue local-information boards do not exist.

# Phase 1 (Kumaon, one FBX per sign)

## What exists
| File | What |
|---|---|
| `Data/Furniture/SM_HTS_Sign_*.fbx` (178) | the signs: 125 direction boards `SM_HTS_Sign_Dir_<Place><km><arrow>_...`, 32 town entry boards `SM_HTS_Sign_Town_<Place>`, 21 route shields `SM_HTS_Sign_Route_<NH109K>` |
| `Data/Generated/kumaon_signs.json` | 216 placements: `{mesh, x, y, z, yaw_deg, lines, type, dests, w, h, junction, road, ref, before_m, lateral_m}` |
| `Data/Generated/kumaon_signs_instances.json` | the same as `{mesh: [[x, y, z, yaw], ...]}` (format of `HtsMapBuildLibrary.SpawnInstancedFromJson`) |
| `Data/Generated/kumaon_signs_spec.json` | one record per distinct mesh (text, arrows, board size): input of the Blender generator |
| `Tools/roads/place_signs.py` | placement: network -> junctions -> destinations -> verge search on the carved ground |
| `Tools/blender/make_road_signs.py` (+ `sign_preview.py`) | the Blender generator: builds and exports every sign of the spec |
| `Tools/roads/verify_signs.py`, `plot_signs.py` | independent offline check, top-down plan pictures |
| `Tools/roads/ue_signs_import.py` | editor import (NOT RUN, see below) |

## Conventions (same as the furniture props)
- Same FBX export call as `Tools/blender/make_road_furniture.py`: 1 unit = 1 m, Z up, `axis_forward='-Y'`, `FBX_SCALE_ALL`, one mesh named like the file.
- **Pivot** = foot of the post(s) on the ground, centre of the board. The posts reach 1.6 m below it (buried: one post may stand lower on a slope).
- **The board face is +X in the mesh.** Text reads left to right along +Y seen from +X. The FBX importer flips Y but not X, so in Unreal the face still points along +X:
  `yaw_deg` = the direction the face points to, `atan2(dy, dx)` in game axes (x east, y south) = the Unreal yaw (`FRotator(0, yaw_deg, 0)`).
  The face points back at the approaching traffic. `z` = ground height (carved ground) at the lower post. Metres x 100 = Unreal cm. Scale 1.
- Boards: direction board 3.7-4.4 m wide (3 lines 2.26 m tall, 2 lines 1.64 m), bottom edge 2.2 m above the foot; town board 2.4-3.7 m x 1.05 m; route shield 0.66-0.85 m x 0.78-1.00 m on one post.
- Lettering is REAL GEOMETRY (Blender text, Inter bold, set a little narrow, flat letters 4 mm out of the face). 3 material slots: `M_HTS_Sign_Green` (board face), `M_HTS_Sign_White`
  (border, arrows, letters), `M_HTS_Sign_Metal` (posts, rails, back); NH shield `M_HTS_Sign_Yellow` / `M_HTS_Sign_Black`. UV: one map, board face = the board rectangle (0..1).
- Triangles: direction boards 701-800, town boards 308-524, route shields 151-262 (the outline of the letters is simplified until it fits 800).
- Arrows: U ahead, UL / UR slight left / right, L / R left / right. Lines are ordered left to right as the driver sees the junction.

## Rules used for the positions
India drives on the LEFT: every board stands on the LEFT verge in the direction of travel and faces the approaching traffic.
Direction boards 80-150 m before a junction (fallback 55-230 m), town boards 100-170 m before the town centre, route shields 45-100 m after a junction where two numbered routes meet.
A sign is only placed where ALL of this holds (checked twice, `verify_signs.py`): every point of the board stays >= 3.0 m from the edge of any road (carriageway + paved shoulder, junction pads as discs),
not on / within 12 m of a bridge or tunnel, the posts stand within 1.3 m height of each other and not in a cut face or fill slope (carved ground `carved_r18.r16`), not in a river (river width from
`kumaon_rivers.json`) or lake, 28 m from any other sign, direction boards 140 m apart when facing the same way. Result: 216 of 216 pass all checks.

## Destinations and kilometres
Per junction approach on an NH / SH road: shortest path over the prepared network (`scratch/dev_out/net_prepared_r18.json`) from the junction to every place; each place belongs to the exit it is reached through;
per exit the nearest place of importance 1-2 (importance 3 only if nothing better), plus the nearest importance-1 city beyond it; at most 3 lines, at least 2 exits (NH / SH / MDR). 41 places appear.
**km = path length in game metres x 19 / 1000** (the odometer / job rule), from the sign, not from the junction. Lines shorter than 1.5 km are dropped.
Decision 2026-10-21 (producer): keep this scale (same as the odometer and job km), not the real-road scale.
Checks you should know: (1) `real_m` in the road data is the length of the whole OSM way, not of a piece; for NH / SH ways it is about 1.29 x (19 x game length) (median; 10-90 %: 0.71-1.81),
so the in-game roads are shorter than the real ones. My spot check of 18 town pairs against real road distances (from memory) gave a median ratio of 1.0 but a spread of 0.14-1.8.
Use `--km-scale 1.29` to show real-road kilometres instead (the boards must then be exported again). (2) The prepared network still has holes (e.g. no NH link Haldwani-Kathgodam):
a few routes came out absurdly long, so a line is capped at 2.6 x the straight-line distance (10 of 371 lines; flag `capped` in `dests`). 32 free road ends were bridged for routing only.

## What the Unreal import needs (later step)
1. Run `python Tools/kumaon/ue_run.py Tools/roads/ue_signs_import.py` in the open Kumaon map. First with `TEST_WINDOW = (-1700, 2200, 700)` (Haldwani-Kathgodam), look at it, then `None`.
   It imports the 178 FBX into `/Game/HimalayanTruckSim/Roads/Signs`, builds plain colour materials `M_HTS_Sign_*` in `.../Signs/Materials` and assigns them by slot name, and spawns one StaticMeshActor per sign
   in the outliner folder `Roads/Signs` (emptied on every run). NOT RUN: written without the editor. The old `Tools/kumaon/ue_import_furniture.py` would import these FBX too (it takes every FBX in `Data/Furniture`, into Roads/Furniture): do not use it for the signs.
2. Check once in the editor that a board faces the oncoming traffic (yaw rule above) and that the size is right (Almora 3-line board about 400 x 226 cm).
3. Artists can swap the materials (retro-reflective paint, night glow) without touching the meshes.

## Regenerate (after the roads or the places change)
```
python -I Tools/roads/place_signs.py --spec-copy          # --net, --ground, --km-scale K ; writes the three files in Data/Generated (+ scratch/signs/signs_spec.json)
# Blender (MCP or text editor): exec(open('Tools/blender/make_road_signs.py').read()); build_all('Data/Generated/kumaon_signs_spec.json', 'Data/Furniture')
python -I Tools/roads/verify_signs.py                      # must print 0 violations
python -I Tools/roads/plot_signs.py --junctions 1026,91 --window 340 --out <dir>
```
Delete old `SM_HTS_Sign_*.fbx` that are no longer in the spec first (a changed distance gives a new file name).

## Not done / limits
- No Hindi line in these phase-1 FBX (Blender text objects cannot form Devanagari conjuncts); the region kit above has it (shaped by Windows WPF).
- No overhead gantry, no blue local-information boards.
- 90 of 216 direction approaches and 25 of 70 town boards got no sign: steep verge (cut face or drop within the 5-9 m the board needs), another road or a river next to the road, a junction cluster (chain shorter than 55 m), a bridge.
  The list is `scratch/signs/signs_unplaced.json`. The rule "never closer than 3 m" is kept for the whole board, not only for the posts.
- 52 NH / SH road pieces have no ref (new generator roads that could not inherit one): no route shield there.
- Positions follow network r18. If the other session changes the roads or the carve, run the commands above again.
