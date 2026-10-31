# Road plugin runbook: build, run, refresh, check (2026-10-23)

For a newcomer who has to run the road generator of the Uttarakhand map and put the result into the Unreal editor.
Everything runs on the producer's OFFICE laptop: write only under `D:\HimalayanTruckSim_UE`, no network use, no downloads,
no pushes (commits stay local), no system changes. Commands are for Git Bash, run from `/d/HimalayanTruckSim_UE` (so `scratch/x.sh` is a relative path) unless a block says otherwise. The run scripts live in
`D:\HimalayanTruckSim_UE\scratch` (outside the repo); `Tools/region/` holds OLDER reference copies of some of them
(its `hdev_cmd.sh` lacks `-Multiprocess`, its `editor_import_uk_part2.sh` has no retry): use the `scratch` versions.
Only the main road session touches the open editor and rebuilds the main binary; other sessions work offline in private
build copies (`HtsDevSl`, `HtsDevOsm`, `HtsDevReg`, `HtsDevAcc`, `HtsDevConn` ...): never touch those.
Why the plugin is built the way it is, and every defect ever found: `Docs/HTS_WORLDGEN_PLUGIN.md` (sec. 5b register,
rows I01..I103), `Docs/ROAD_QA.md`, `Docs/DECISIONS.md` D19, D20, D26-D30.

Words: game metre = 19 real metres along the ground and 10 real metres in height (the map is squeezed); tag = the name of one run (`uk71`);
cell = a 256 m tile of road mesh; pad = junction surface; deck = a bridge piece of road; acceptance test = a check that
runs over the whole map after every generate and lists where it fails (ids N, G, M, F, S, P, T); network = the road data as JSON.

Cheat sheet:
```
build the dev copy      python scratch/hdev_manual_build2.py 6
whole-map road run      bash scratch/run_gen_region.sh <tag> D:/HimalayanTruckSim_UE/scratch/uk_out/net_uk_v4.json uttarakhand "-NoDrive -MaxExamples=100000"
one site in 15 s        python scratch/crop_net.py ... ; bash scratch/run_gen_region.sh ... ; python scratch/hrc_site.py ...
whole refresh chain     bash scratch/chain4.sh <road tag> <bld tag> <guard tag> <guard tag after signs>
viewport back           bash scratch/viewport_refresh.sh
bench                   bash scratch/hdev_cmd.sh "-Task=SelfTest" 400
```

The picture in six steps (E runs steps 2-6 as one chain):
1. Data, once per region: OpenStreetMap + SRTM heights -> the raw network `scratch/uk_out/net_uk_v4.json`
   (Python chain `uk_chain2.sh`, 17 min; the C++ replacement is described in `Docs/OSM_DATA_STEP.md`).
2. Road run (headless, plugin dev copy `HtsDev`): network -> prepared network, carved ground, road cells, furniture, lane graph, QA tables.
3. Buildings run + Guard (headless): houses on terraces, walls, final ground; trees / rocks / boards that stand in the way are removed.
4. Environment data (Python): biome and ground masks, forest, rocks.
5. Editor refresh (open editor, remote Python): clean old actors, import houses, forest, rocks, road cells, landscape, furniture, water; then signs and gantries.
6. Viewport refresh: the camera and the loaded region go back to the producer's spot (rule F).

## A. Folder map

```
D:\HimalayanTruckSim_UE\
  HimalayanTruckSim\             Unreal project + git repo (a local handover file sits in the project root, not in git)
    Plugins\HtsWorldGen\Source\  HtsWorldGenCore (generator), HtsWorldGenEditor (commandlet tasks, importer, panel, bench)
    Docs\                        plugin doc + register, ROAD_QA, DECISIONS, UTTARAKHAND_MAP, OSM_DATA_STEP, Research\BRIDGES ...
    Tools\roads \kumaon \region \osm   Python: data chain, editor import scripts (ue_*.py), region tools
    Data\Raw\{osm,dem,world}     downloads (not in git)
    Data\Regions\<region>\       curated inputs: building_places / _kits / _pois.json, signs_*, gantry_*, landmarks.json,
                                 must_reach.json, places_population.json, villages_instances.json (the installed houses)
    Data\Regions\regions.json    the regions: uttarakhand, himachal, ladakh, ladakh_zoji, nepal_west
    Data\Generated\<region>\     Python-chain output + environment data: kumaon_base.r16 (SRTM ground),
                                 kumaon_roads.json (= net_uk_v4.json), kumaon_roads_prepared.json (copy of a run's net_prepared.json),
                                 kumaon_carved_z.npy, forest\, rocks\   (file names still say kumaon; they hold the whole Uttarakhand)
    Data\Generated\ue_*_args.json  arguments of the editor scripts (ue_show_args, ue_clean_args, ue_landscape_args, ue_region ...);
                                 they keep their last content until a script overwrites them
  HtsDev\                        build copy of the plugin (HtsDev.uproject); Saved\HtsWorldGen\kumaon_carved_buildings.r16 = buildings stage output
  scratch\                       every run script, log and output (about 1,900 files)
```
`scratch\uk_out\<tag>\` is one folder per run. Tags by habit: `ukNN` road run, `bldNN` buildings, `guardNN` (+ `_a`, `_b`), `himN` / `ladN` regions, `labX` site labs, `clrN`.
- Road run: `cells\` (`RoadCell_<x>_<y>.hrc` + `manifest.json`), `carved.r16` (ground after the carve, 132 MB), `net_prepared.json`,
  `quality.json` (defect register with lat / lon), `quality.tests.json` + `.md` (acceptance table), `audit*.json`, `log.txt`, `summary.txt`.
- Buildings run: `villages_instances.json`, `walls\`, `buildings_report.json`, `carved_buildings.r16` (ground with the terraces), `carved.r16` (the copy the landscape step reads).
- Guard run: `villages_instances.json`, `forest\`, `rocks\`, `signs_instances.json`, `guard_report.json`.
- `uk_out\net_uk_v4.json` beside the tags: the raw network every whole-map run reads since 2026-10-21 08:16 (made by `uk_chain4.sh`), so run numbers are comparable.

Other things in `scratch`: `furn_cells_<road tag>\` (furniture cells of a road run), `signs_test_<tag>\` (sign manifest), `uk_shots\` (pictures),
`patches\` (plugin patch scripts), `accuracy\` (map accuracy regression), `reg\` and `conn\` (regions), `bridges\`, `traffic_graph\`, and one log per chain step:
`pipe_<tag>.log`, `env_<tag>.log`, `clean_<tag>.log`, `refresh_<tag>.log`, `overnight_<tag>.log`, `signs_<tag>.log`, `signs_chain_<tag>.log`, `refresh_signs_<guard2>.log`, `chain4_<tag>.log`.
Plugin logs are in UTC; the laptop shows local time = UTC + 5:30.

## B. Build the plugin dev copy (1-3 minutes)

```
python D:\HimalayanTruckSim_UE\scratch\hdev_manual_build2.py 6      # argument = compile workers (side sessions: at most 3)
# in the background:  (python ...\hdev_manual_build2.py 6 > scratch/hdev_build2.log 2>&1; echo BUILD_FINISHED >> scratch/hdev_build2.log) &
```
What it does:
1. `hdev_sync.sh` copies `Plugins\HtsWorldGen` of the project into `HtsDev\Plugins\HtsWorldGen` with robocopy `/MIR`
   (Binaries and Intermediate are kept; a file deleted in the project is deleted in the copy; half-edited files of other sessions are copied as they are).
2. Asks UnrealBuildTool which actions are outdated (15-35 s): `dotnet UnrealBuildTool.dll HtsDevEditor Win64 Development -Project=...\HtsDev.uproject -NoMutex -NoHotReloadFromIDE -Log=scratch\ubt_hdev_log.txt -WriteOutdatedActions=scratch\outdated2.json`.
3. Compiles the outdated files in parallel (10-60 s per file), then links Core lib / dll and Editor lib / dll by hand (about 3 s each).
4. Success ends with `built in N s` (16-60 s when a few .cpp changed, 1-3 min after a header change). Exit codes: 1 sync failed, 2 outdated query failed, 3 compile error (nothing linked), 4 link error.

Full rebuild: `python scratch/hdev_full_build.py 6` (2026-10-23) is the same script but touches every header of the copy after the sync: robocopy keeps modification times, so a header edited
while an earlier build was running can leave stale objects (odd link errors or behaviour after a header change: do a full rebuild).

Why not `Build.bat`: it takes a machine-wide lock file and WAITS while any other session's Build.bat runs (30+ minutes on 2026-10-21),
and UnrealBuildTool's own executor once stalled on a hung `cl.exe` (10+ minutes, antivirus / commit charge 121 of 135 GB).
`hdev_build.sh` (Build.bat based), `hws_build.sh` (main project via Build.bat; the editor must be closed because Live Coding blocks command line builds) and `hws_cmd.sh` (a commandlet of the MAIN project) are legacy.

`-Multiprocess` (already in `hdev_cmd.sh` and `hdev_cmd3.sh`): without it every `UnrealEditor-Cmd` start launches `Build.bat -Mode=ValidatePlatforms`
(TargetPlatformManager) and waits for it at the TurnkeySupport module. That Build.bat sits in the same lock, so a headless run froze after
`InternalLoadLibrary: TurnkeySupport` for as long as another session built. With the switch the engine skips the launch. If a start still hangs there,
the only process to end is the ValidatePlatforms child of YOUR project (not re-verified since the switch).

Shared sources: other sessions edit the same plugin files, so the copy can be inconsistent for a moment (2026-10-21: one file called `MarkOsmBridges`
before the other defined it: LNK2019): build again. A running `UnrealEditor-Cmd` of `HtsDev` locks the plugin DLLs: no link while a headless run goes on.

## C. Run the generator headless

```
bash scratch/hdev_cmd.sh "<-Task=... args>" [lines]                  # one commandlet run of HtsDev; prints the last N plugin log lines (default 25)
bash scratch/run_gen_region.sh <tag> <network.json> [region=uttarakhand] ["extra args"]
```
`hdev_cmd.sh` starts `UnrealEditor-Cmd.exe HtsDev.uproject -run=HtsWorldGen <args> -unattended -nosplash -nullrhi -stdout -FullStdOutLogOutput -Multiprocess`
(no GPU, the open editor is not involved), writes `scratch/cmd_out_<pid>.txt`, then copies it to `scratch/cmd_dev_out.txt`.
Two runs at once garble that shared file: use `hdev_cmd3.sh <outfile> "<args>" [lines]` for a parallel run. One heavy job at a time.

`run_gen_region.sh` creates `scratch/uk_out/<tag>/` and runs `-Task=Generate -Network= -Base=<Data/Generated/<region>/kumaon_base.r16> -Inputs=<Data/Generated/<region>>
-OutR16= -OutDir=<tag>/cells -DumpNetwork=<tag>/net_prepared.json -QualityOut=<tag>/quality.json -Audit -AuditOut=<tag>/audit.json <extra>`, then copies the log to `<tag>/log.txt`. Usual extra arguments:
- fast check (2-3 min): `"-NoDrive -MaxExamples=100000"`
- production run, what the chain uses: `"-RoadGraph -Places=D:/HimalayanTruckSim_UE/HimalayanTruckSim/Data/Regions/uttarakhand/building_places.json -MaxExamples=100000 -FurnitureOut=D:/HimalayanTruckSim_UE/scratch/furn_cells_<tag>"`

Time on the whole Uttarakhand map (uk71, 2026-10-23): generate 130 s, commandlet 2 min 16 s, 8.1 GB peak, 2,580 cells, 77 acceptance tests.

Tasks (`-Task=`; registered in the `HtsCommandRegistrar` lines of `HtsWorldGenEditor`):
- `Generate` (prepare, mesh, carve, heal, audit, furniture, lane graph), `Buildings` (`run_buildings.sh`), `Guard`, `SelfTest` (the bench).
- `ExportRoadGraph`, `CheckRoadGraph` (`Docs/ROAD_GRAPH_EXPORT.md`); `AccuracyPlaces` (`Docs/MAP_ACCURACY.md`); `BuildMeshes`, `Carve`, `NetworkInfo`.
- The C++ data step: `ExtractOsm`, `BuildRoadNetwork`, `RouteRoads`, `FinalizeRepair`, `FinalizePads` (parts 2 to 4 with `-Dump4` / `-Out`), `FinalizeLate`, `DataStructures` and their `*SelfTest` (`Docs/OSM_DATA_STEP.md`).

Switches of `Generate` (the full list is the `FParse` block at the top of `HtsGenerate.cpp`):
- Rule off, to see what a rule does: `-NoStubLoops -NoGapCollapse -NoForkBands -NoPadWedge -NoPadWall -NoOpening -NoOpeningShield -NoOpeningJoin -NoOsmBridges -NoTerrainTunnels -NoOpenBends -NoRelaxGrades -NoJointGaps -NoLostEnds -NoRefLink -NoHeal -NoFurniture -NoWiden -NoStack`
- Rule on, off by default: `-Clearance` (lifts decks over low roads: an experiment that makes more defects than it fixes), `-HealOverlap`.
- Scope and output: `-Window=x,y,half` (crop the network first, game metres), `-NoDrive` (skip the lane audit), `-RoadGraph` (lane graph, T tests, lane audit N23-N25),
  `-MaxExamples=N` (list every offender of a test), `-FurnitureOut=<dir>`, `-Places=<json>`.
- Numbers: `-WidthScale= -WidthExtra= -TruckWidth= -PassGap= -TunnelEnterM= -TunnelExitM= -TunnelMinM= -GapClear= -GradeLimit= -BendMinRadius=`.

Reading a result: `log.txt` has one line per test, `LogHtsWorldGen: PASS|FAIL <id> <group> <text> <value> (limit ...) e.g. (x, y); ...` (groups N network, G ground, M mesh, F furniture, S structure, P pad, T lane graph).
- `python -X utf8 -I scratch/uk_report.py scratch/uk_out/<tag> [top]`: defects by stage / kind / severity and the worst 200 m squares.
- `python scratch/cmp_runs.py <tagA> <tagB>`: the tests whose value changed; `python scratch/cmp_tests.py <tag> <tag> ...`: runs side by side.
- Always compare a change with the SAME binary and the rule switched off, never with an older run (the prepared network moves under you).
- Caution: the `lat` / `lon` in `quality.json` of runs made with `HtsDev` are computed from the KUMAON centre (29.60 N, 79.88 E): `HtsDev` has no `Config/DefaultGame.ini` with `Region=uttarakhand`
  (the main project has). Locate offenders by `x` / `y` (game metres) only. (Derived from two uk71 entries and the config files, 2026-10-23.)

Another region or new data: `bash Tools/region/region_build.sh <region> [first stage]` (stages `heightmap extract_roads network route finalize extract_other water bridges places structures validate`;
needs the SRTM tiles and the Geofabrik files named in `Data/Regions/regions.json`; waits while another headless editor runs), then
`run_gen_region.sh <tag> Data/Generated/<region>/kumaon_roads.json <region> "-Places=..."`. Uttarakhand's Python chain:
`uk_chain2.sh` (rivers, lakes, network, route, finalize, structures, validate; 17 min), `uk_chain3.sh` (finalize + structures + validate),
`uk_chain4.sh <tag> <net copy name>` (structures, validate, copy `kumaon_roads.json` to `uk_out/<name>.json`, plugin run).

## D. Site lab: one defect in 15 seconds

```
cd /d/HimalayanTruckSim_UE/scratch                  # crop_net.py reads uk_out/net_uk_v4.json relative to this folder
python crop_net.py X Y HALF uk_out/net_crop_<name>.json     # game metres: roads with a point in the window + the arm roads of the junctions in it
bash run_gen_region.sh lab<name> D:/HimalayanTruckSim_UE/scratch/uk_out/net_crop_<name>.json uttarakhand "-NoDrive -MaxExamples=100000"
python hrc_site.py uk_out/lab<name>/cells X Y R out.png [furniture cells dir]     # plan view + slot / height summary
```
`hrc_site.py` colours: JUNCTION red, roads grey, STRUCT blue, SKIRT brown (no matplotlib on this machine: own PNG writer). `-Window=x,y,half` does the crop inside the plugin.
A site run gave the same triangle counts as the whole-map run (2026-10-23). The dev build contains other sessions' uncommitted work: compare lab with lab.

Debug switches (environment variables read by the headless run; set them in the shell before `bash hdev_cmd.sh`):
- `HTS_PAD_DEBUG=x,y`: arms, areas and ring vertices of the junction within 1.5 m. `HTS_DEBUG_HULLS=x,y,radius`: ground plans of the junction surfaces near a spot.
- `HTS_DEBUG_DRIVE=1`: lane audit: the first blocked samples before the removal and up to 80 `LEFT` samples after, with blocker slot and heights.
- `HTS_DEBUG_FURN=x,y,radius`: furniture line against the surface edge. `HTS_PAD_HOLES`: log pad holes. `HTS_PAD_NOCLEAN`: skip the pad outline cleaning.
- `HTS_DEBUG_FACING`: facing free-end pairs within 60 m. `HTS_CARVE_SKIP_UIDS=uid,uid`: carve without those roads. `HTS_GRAPH_DUMP=<dir>`: the bench writes lane graphs there.
- Python chain: `HTS_REGION`, `HTS_WINDOW=x,y,r`, `HTS_DEBUG_PT=x,y`, `HTS_DEBUG_BRIDGES=1`, `HTS_STOP_AFTER_TRIM=1` (`Docs/DECISIONS.md` D26).

Offline looking tools (no editor needed):
- `viz_cells.py <cells dir> x y radius out.png [px/m]` top view (`--net` draws centre lines); `montage_net.py` several sites in one picture (environment `NET=<prepared network>`); `pv_at.py <tag> x y` 3D view.
- `xsec.py <tag> x y [angle]` carved against natural ground; `site_info.py x y [r]` network pieces (environment `NETF`); `pick_sites.py <quality.json> <kind> [n]` sites worth a look.
- `band_scan.py`, `scan_hairpins.py <net_prepared.json>`, `net_connect.py <net.json>` and `ref_connect.py <net.json> <ref>` (is a highway connected).
Pictures from the open editor: `shots_sites.sh`, `tour_roads.py` (rule H).

## E. Whole-map pipeline and the full refresh chain

Use `chain4.sh` (generates a new sign manifest: use it when the network changed) or `chain5.sh` (reuses the sign manifest of an earlier run on the same network).
Start it in the background with a log. Announce it first: the editor is busy for 20-25 minutes and nobody may work in it.
```
bash scratch/chain4.sh <road tag> <bld tag> <guard tag> <guard tag after signs>  > scratch/chain4_<road tag>.log 2>&1 &
bash scratch/chain5.sh <road tag> <bld tag> <guard tag> <guard tag after signs> <net tag of the sign manifest>  > scratch/chain5_<road tag>.log 2>&1 &
# example: chain4.sh uk71 bld71 guard71 guard72   (2026-10-23: 11:07 -> 11:31, 25 minutes; the chain5 run of 2026-10-22 took 41 minutes, its pipeline 12)
```
Needs: the editor open on the Kumaon map with remote Python on, the laptop awake and plugged in, `HtsDev` built. What the chain does, in this order (times from `chain4_uk71.log` and its step logs):

1. `run_structs_pipeline.sh <road> <bld> <guard>` (3 min; log `pipe_<road>.log`):
   - road run `run_gen_region.sh <road> .../uk_out/net_uk_v4.json uttarakhand "-RoadGraph -Places=... -MaxExamples=100000 -FurnitureOut=scratch/furn_cells_<road>"` (2 min 16 s);
   - `run_buildings.sh <bld> <road>`: houses, `walls\`, the final ground (about 1 min);
   - `-Task=Guard` -> `uk_out/<guard>` (10-20 s).
2. `chain4.sh` only: `python -I Tools/roads/gen_sign_manifest.py --region uttarakhand --tag <road> --out scratch/signs_test_<road>` in the background (8-9 min idle, 40+ min while other jobs run; CPU bound).
3. A per-run copy `overnight_after_pipeline_<road>.sh` of `overnight_after_pipeline.sh` (the chain makes it with `sed`, which points its waiting line at a fake "done" log: run the chain scripts, not this file). It does:
   - Landmarks first (since 2026-10-24, I120): the temples' terraces are carved by the road run, so their placements must fit the FINAL roads: `-Task=BuildLandmarks -Landmarks=Data/Regions/<region>/landmarks.json -Roads=<net_prepared.json of a first run> -Base=kumaon_base_z.npy -Out=<inputs folder>` and `-Task=LandmarkAudit -Placements=... -Roads=...` (must read 0 too close), then the road run again with that inputs folder (`INPUTS=<folder> run_gen_region.sh ...`; it needs kumaon_roads_numbered.json, rivers, lakes, osm_bridges, osm_tunnels in it); the network does not depend on the placements (`scratch/chain_fin7.sh` is the example). A detail of the guard: it reads Data/Regions/<region>/signs_instances.json and gantry_instances.json, so install the final signs and gantries BEFORE the guard runs.
   - `env_after_roads3.sh <road> <bld> <guard>` (1 min, no Python since 2026-10-24; log `env_<road>.log`, ends `env after roads done`; `env_after_roads2.sh` is the old Python version): guard A (houses against boards / gantries, `uk_out/<guard>_a`)
     -> install the houses (`Data/Regions/uttarakhand/villages_instances.json`; first time a backup `villages_instances_old_python.json`) and the prepared network (`kumaon_roads_prepared.json`)
     -> `-Task=BuildEnv -R16=<final ground> -Base=kumaon_base_z.npy -Big=3.5 -Small=12` (biome, ground, forest and rocks in C++, 11 s; they keep clear of the houses; `-Task=EnvSelfTest` is its test, `-Task=EnvCompare` compares two runs)
     -> guard B (trees, rocks, `uk_out/<guard>_b`) -> install forest / rocks (the old ones stay as `*_prebuild`).
   - Editor clean: `retry_ue.sh ../scratch/ue_clean_env_actors.py 3000` (1 min; log `clean_<road>.log`). THE RULE: it loads EVERY World Partition actor and destroys all actors of the folders
     Villages, VillageWalls, Forest, Rocks, Roads_Furniture, Roads_Generated (so the road and furniture cells must be imported again: never run it alone).
     Why: the importers only remove actors that are LOADED when they run; unloaded cells kept old sets (2026-10-21 the level held three village sets, 2,005 actors for 669 cells, and doubled signs).
   - `refresh_editor.sh <road> <bld> 900 3600` (17 min; log `refresh_<road>.log`, ends `REFRESH DONE`), step by step: biome textures `ue_import_biome.py` (6 s), houses `ue_villages_import_hts.py` (12 s),
     village walls `ue_village_walls_import.py` (1 min), forest `ue_forest_bake.py` (30 s), rocks `ue_rocks_bake.py` (30 s), road cells (console `Hts.WorldGen.ImportCells <full path of uk_out/<road>/cells>` through a generated `hws_run_import_cells_<road>.py`, 3 min),
     then `editor_import_uk_part2.sh <bld> furn_cells_<road> 900 3600`: landscape from `uk_out/<bld>/carved.r16` (`ue_replace_landscape.py`, 5 min), furniture `ue_furn_import.py` (1 min),
     water `ue_build_rivers.py` + `ue_water_fix.py` (5 min), `ue_show_region.py` (1.5 km around 900 / 3600), camera.
4. `signs_after_chain.sh <net tag> <road> <bld> <guard2> <chain log>` (1.5 min once the manifest exists):
   - copies the sign manifest into `Data/Regions/uttarakhand`, runs `Tools/roads/gen_gantries.py --region uttarakhand --tag <road>`, then Guard again (`uk_out/<guard2>`: houses, trees, rocks, boards in the way);
   - waits until the chain log says `OVERNIGHT REFRESH DONE`, then `refresh_signs.sh <guard2>`: cleans Villages, Roads/Signs, Roads/Gantries; imports houses, `ue_sign_kit_import.py`, `ue_gantry_import.py`
     (`ue_signs_args.json` / `ue_gantry_args.json` have `import_meshes` false while the sign kit is unchanged), then region and camera.
5. `chain5.sh` ends with `viewport_refresh.sh` (rule F); `chain4.sh` ends with the camera step of `refresh_signs.sh`.

Only houses / trees / rocks changed, roads untouched: `villages_env_chain.sh <road> <bld> <guard>` (env data, clean of Villages / VillageWalls / Forest / Rocks with `ue_clean_folders.py` + `ue_clean_args.json`, village / wall / forest / rocks import, viewport).

`retry_ue.sh <script> <timeout s> [tries=30]` runs an editor script through `Tools/kumaon/ue_run.py` (the editor's remote execution on 127.0.0.1) and tries again every 20 s while the editor answers
`ERROR: no Unreal editor answered` (busy saving, or closed). Success = `RESULT True`; after 30 tries it prints `gave up`.

After EVERY refresh:
- `grep -n "ERROR\|RESULT False\|gave up" scratch/refresh_<road>.log scratch/clean_<road>.log scratch/refresh_signs_<guard2>.log scratch/overnight_<road>.log`.
  2026-10-22: the landscape step ran once, got `ERROR: no Unreal editor answered`, the refresh went on and the OLD ground stayed under the NEW roads (connectors buried);
  a part2 of 5-6 minutes instead of 11-19 is the tell (the landscape step was skipped; it failed silently in three refreshes on 2026-10-22: uk29, uk43, uk50).
- Check one place with a line trace: edit the points in `scratch/ue_trace_check.py` (game metres), run `bash scratch/retry_ue.sh ../scratch/ue_trace_check.py 120`; the road mesh z must lie on the landscape z.
- `scratch/cell_slots_check.py` (editor script; set the `manifest.json` path in its line 2 to `uk_out/<road>/cells/manifest.json`) must print `mismatch 0` (stale cell assets, register row I23).
  `ue_folder_counts.py` and `ue_count_villages.py` show actors per folder and duplicated labels.
- LOOK: a lake (Naini Lake 810 / 3286), and one object of every kind (temple, sign, gantry, house) from the front, not only from above.

Older chain scripts, do not use: `overnight_refresh.sh` (chain4 / chain5 call its second half, `overnight_after_pipeline.sh`), `editor_import_uk.sh`, `editor_refresh*.sh`, `editor_update*.sh`,
`pipelineNN.sh` (Python-era builds), `uk_env_rebuild.sh`, step 5b of `Docs/UTTARAKHAND_MAP.md` (the order of 2026-10-21). `refresh_editor.sh` still says "barriers.py" in its comments:
furniture now comes from the plugin run (`-FurnitureOut`); the script stops when `furn_cells_<road>` is missing.

## F. After any editor work: viewport refresh (producer rule, 2026-10-22)

```
bash scratch/viewport_refresh.sh          # prints VIEWPORT REFRESHED <time>
```
It writes `Data/Generated/ue_show_args.json` `{"cx": 900, "cy": 3600, "r": 1500.0}`, runs `Tools/roads/ue_show_region.py` (keeps the terrain loaded everywhere, loads and lights the 1.5 km region,
unloads the rest: the whole map loaded is 30 GB), then `set_cam_user.py` (camera 737 / 3790 m, pitch -10, yaw 355.8), both through `retry_ue.sh`.
Run it as the LAST step of every job that touched the editor (imports, play tests, traces, photo tours, one-off `ue_run.py` calls) and say so in the closing message.
A blank viewport reads as "the work is broken". `main_rebuild2.sh`, `run_route_test.sh`, `chain5.sh` and `villages_env_chain.sh` already end with it.
Never leave hidden actors, a moved camera or unloaded regions behind.

## G. Rebuild the MAIN binary (importers, panel, settings; the editor must be closed)

```
bash scratch/main_rebuild2.sh             # only when no import or script is running in the editor
```
It saves everything (`save_all.py`), quits the editor (`quit_editor.py`; waits up to 5 min for `UnrealEditor.exe` to end), builds with `python scratch/hmain_manual_build.py 5 > scratch/main_build.log`
(compiles the outdated files in parallel, links in the order the build tool lists them; UnrealBuildTool is called directly, no Build.bat lock), starts the editor with the project,
waits until `read_cam.py` gets an answer, then runs `viewport_refresh.sh`. If the build fails it prints `MAIN BUILD FAILED` and starts the editor with the OLD binary.
- The generator itself runs from `HtsDev`; the main binary is needed for `Hts.WorldGen.ImportCells` / `ImportBuildings`, the panel (`Hts.WorldGen.Panel`), the settings and the game module (`UHtsVillageTierHISM` ...).
- Last main build: 2026-10-22 23:15 (`scratch/main_build.log`). The build compiles everything in the tree, including other sessions' unfinished game-module work: check before you start.
- Compile check without linking (proves that changed code compiles, changes no binary): `python scratch/main_compile_check.py 5 check`.

## H. QA tools

- Bench: `bash scratch/hdev_cmd.sh "-Task=SelfTest" 400` (about 1 minute, 200+ scenarios; options `-Only=<name prefix>`, `-Group=`, `-List`, `-Dump=<scenario>`, `-NoTransforms`, `-Verbose`, `-Fuzz=N`).
  Rule-off switches (`-NoOpening -NoForkBands -NoStubLoops ...`) prove that a scenario fails without its rule; `selftest_structs.sh` runs the structure groups. A red bench blocks a change.
- What a wheel finds at a spot, from the files (no editor): `-Task=GroundProbe -Cells=<cells dir> -Carved=<landscape r16> -At=x,y[;x,y] [-R=24] [-Step=2] [-Graph=<road_graph.json>] [-ShowU] [-Dump=<csv>]`: per grid point the top mesh surface (slot letter, layers, height over the landscape in dm, or with -ShowU the u the material paints the lines from), and every junction path within R with the ground under its middle and its two wheel tracks; acceptance N45 is the same check over the whole map (2026-10-26, register I127).
- Regression sites (2026-10-26, register I128): `Data/Regions/<region>/regression_sites.json` (`{"sites": [{name, x, y, r, note}]}`, one entry per stop, fall or block a playtest found) is read beside the places file (or `-Sites=`); every whole-map run prints `SITE <name> (x, y, r): <defects within r by kind | clean>` and writes `<quality>.sites.txt`. An older run: `-Task=SiteReport -Quality=<run>/quality.json -Sites=<file>`. Add a site for every new stop; a fixed site reads clean.
- Grades (2026-10-27, register I131): `-Task=GradeReport -Network=<run>/net_prepared.json [-Window=30] [-Limit=0.14] [-Box=x0,y0,x1,y1] [-Worst=20]` prints the sustained grade per road class (km per bin) and the steepest stretches; `-Route=<leg json>[;<leg json>] [-RouteLimit=0.16] [-MinRadius=13.25]` measures a driven leg (the `route` array of a playtest leg) on that network: steepest sustained grade, metres over the limit, tightest bend, metres off the road, one line per stretch that breaks the bar; exit code 1 when one does. The hero road (Kathgodam -> Nainital): `Data/Regions/uttarakhand/hero_route_kathgodam_nainital.json`. Every whole-map run logs the histogram and acceptance N46; `-NoNetGrades` builds without the network grade solve.
- Closed links (2026-10-27, register I132, decision D-GRD2): every road run closes the roads the generator made that stay steeper than 25 % over 30 m after the grade solve; the log names each one (`network ops: closed link <uid> (class c) from ... to ..., <m> m, steepest <g> % at ...`) and counts the roads of the data that are as steep (report only). Refresh the list in `ROAD_CLOSED_LINKS.md` from the log after a run that goes into the level. `-NoCloseLinks` builds without the stage, `-CloseLinkGrade=0.25` sets the limit. GradeReport `-Route` fails a route that runs over a closed road.
- Whole-map tests: the table in `log.txt` / `quality.tests.md`; `uk_report.py`, `cmp_runs.py`, `cmp_tests.py` (rule C). Lane audit and edge cases: `Docs/ROAD_QA.md`.
- Map accuracy regression (3 minutes quiet, up to 20 while a refresh runs):
  `python -X utf8 -I scratch/accuracy/run_accuracy.py [--net <net_prepared.json>] [--write-baseline | --promote] [--skip roads,water,dem]`; it reads data, writes only `scratch/accuracy/out`
  (`accuracy_report.md`), exit code 1 when a gate is worse than `baseline.json`. Run it after every refresh (`Docs/MAP_ACCURACY.md`).
- Photos of random places (open editor; moves the camera and puts it back at the end):
  `python scratch/tour_roads.py <net_prepared.json> <ABSOLUTE out folder> <count> <seed> [max class=3] [any|junction|bend|bridge|file:<json>]`;
  also `tour_decks.py <run> <out name> <uid> ...`, `tour_places.py <out> name:x:y ...`, `shots_sites.sh OUT "name cx cy dist h" ...`. Look at your own pictures before the producer does and list every visible defect.
- Autopilot drive-through (the truck drives a route in Play and finds stuck spots; `Docs/DRIVING.md`):
  `bash scratch/run_route_test.sh <net tag> <x> <y> <length m> <max class> <speed> <name>` (ends with `viewport_refresh.sh`).
- Independent placement audit of trees / rocks / houses: `HTS_REGION=uttarakhand python Tools/kumaon/audit_placement.py --net <run>/net_prepared.json`; grass on roads: `Tools/kumaon/audit_grass_mask.py`.

## I. Pitfalls

- Python on Windows needs `D:\...` or `D:/...` paths, never Git Bash's `/d/...` (the scripts use `/d/` for bash and `D:/` for programs). Python tools need `HTS_REGION=uttarakhand` in the environment
  (without it they read the old Kumaon files: the placement audit reported 708 false "houses in water").
- A Python script with backslashes written through a bash heredoc loses them (`\n` becomes a real newline): write such scripts with the Write tool.
- Line endings: the repo has `* -text`, files keep their own endings (plugin sources are LF now, some game files CRLF). Patch with python that reads and writes bytes or `newline=''` (`scratch/patchlib.py`),
  assert the anchor occurs once, check `git ls-files --eol <file>` and `git diff --stat` afterwards. The Edit tool fails on a multi-line match in a CRLF file; `sed -i` flips CRLF files.
  Other sessions edit the same files: re-read right before editing.
- A NEW `.cpp` file was not picked up by the hand-run build on 2026-10-22 (cached makefile): put code into an existing file (not re-verified).
- In the tool shell a foreground `sleep` is blocked: wait with `until grep -q <marker> <log>; do sleep 20; done` inside a script, or a Monitor with ONE watcher per job; `pgrep` does not exist in Git Bash
  (use `tasklist | grep -i UnrealEditor`). A started chain could not be stopped from the session when the permission layer denied it (2026-10-22): let it finish and queue the next one behind it with a wait script.
- `tour_roads.py` with a RELATIVE output folder writes into the project folder (`HimalayanTruckSim/uk_shots`, a tracked repo): always give `D:/HimalayanTruckSim_UE/scratch/uk_shots/<name>`.
  `shots_sites.sh` leaves `ue_show_args.json` on its last site: run `viewport_refresh.sh`.
- The buildings stage writes `HtsDev\Saved\HtsWorldGen\kumaon_carved_buildings.r16`; the next buildings run overwrites it: copy it to `uk_out/<bld>/carved_buildings.r16` at once.
  The level's landscape must be that final ground; re-guard trees and rocks after every buildings change.
- `ue_replace_landscape.py` creates the landscape again, leaves `Artist_Sculpt` empty (artists' sculpting is lost) and must run in the GUI editor, never in a commandlet (with `-nullrhi` it writes a flat landscape).
- Never delete and recreate an asset that other assets reference (empty material slots appear without a message): check with `Tools/kumaon/ue_scan_empty_materials.py`.
  In editor Python give `unreal.Rotator(roll=, pitch=, yaw=)` by keyword (the positional order is roll, pitch, yaw).
- `ue_clean_folders.py` destroys whatever folders `Data/Generated/ue_clean_args.json` names (it keeps the last chain's content, now Villages, Roads/Signs, Roads/Gantries): write the file before every use.
- `Config/DefaultEngine.ini` is `skip-worktree` in git: local edits stay local. Register rows I63 and I87-I90 exist twice (two sessions): cite a row with its title.
- A long run dies when the laptop sleeps (Modern Standby ignores keep-awake requests; closing the lid sleeps it): before a long unattended run ask the producer to save and close the editor and keep the charger in;
  after a silent gap check `powercfg /requests` and the event log (Kernel-Power 506 / 507 / 42), not the background job.
- With everything loaded the editor is very slow (a rock bake took an hour at 57 GB on 2026-10-21): keep the 1.5 km window loaded (rule F) and never run two editor scripts at once.
- No road is ever deleted by a stage (acceptance test N40 is the check, as far as it is in your build): a fix that removes a bad road instead of repairing it is wrong.
- The ground's rain hook (2026-10-30): `M_HTS_LandscapeAuto` (parent of every map's ground: Kumaon and the corridor instance) calls `MF_HTS_WeatherSurface` (wet darkening, puddles, snow, ice; `Docs/WEATHER_SYSTEM.md`). `Tools/kumaon/ue_landscape_material.py` rebuilds that graph from nothing, which drops the hook: since 2026-10-30 the script hooks it again at its end (`unreal.HtsWeatherAssets.hook_weather_surface_by_path`) and raises `RuntimeError` when the base colour is not fed by the function or the hook reports an error, so the ground can never silently stay dry in rain. By hand: console `hts.wx.hooksurface /Game/HimalayanTruckSim/Materials/Landscape/M_HTS_LandscapeAuto save`. After `hts.wx.buildassets rebuild` check that `hts.wx.hooksurface` on `M_HTS_Road` and on `M_HTS_LandscapeAuto` still says "already hooked" (a "BROKEN hook" means the function was rebuilt under it: restore the material and hook again). Guard test: `claude_temp/r1to1/test_wet_guard.sh`.

## J. Added 2026-10-23 from the road session's day (measured, newest first)

- Main roads as ONE network (2026-10-23, `Docs/ROAD_CONNECTIVITY.md`, register row I112): the generator takes the main roads back that the data chain cut, from the numbered-road skeleton. Make the skeleton once per region: `HTS_REGION=uttarakhand python -X utf8 -I Tools/roads/numbered_roads.py` (1 minute, writes `Data/Generated/uttarakhand/kumaon_roads_numbered.json`, which is gitignored like the other generated inputs; without the file the stage does nothing). The run then restores by default (+8 s in the network step); `-NoRestore` switches it off (also in the bench), `-NoRestoreDetours` / `-NoRestoreEnds` / `-RestoreDetour=<game m>` tune it. Acceptance N29 (class 0-2 roads in one network), N30 (`Data/Regions/<region>/must_reach.json`, found beside the places file) and N31 (a dry run finds nothing left) run with `-Places`. A 30-second look at the network alone: `-Task=Generate -PrepareOnly -Network=... -Base=... -Inputs=... -Places=... -DumpNetwork=<json> -QualityOut=<json>`; a build copy has no project settings and takes the Kumaon map centre: add `-Lat0=29.95 -Lon0=79.3`. `HTS_DEBUG_RESTORE_DIR=<folder>` writes the network before every round and names the restored roads `RESTORED`.
- Measured refresh: `chain4.sh uk71 bld71 guard71 guard72` 11:07:00 -> 11:31:50 = 24 min 49 s on an idle machine: pipeline 3 min (11:07:01-11:10:09), editor refresh 20 min (11:10:09-11:30:13; landscape replace "saved 291 s"; the light-region step unloaded 11,198 and loaded 11,842 actors incl. 256 `LandscapeStreamingProxy`), signs 1.5 min. Start it detached and watch the `== ` lines: `(nohup bash scratch/chain4.sh uk71 bld71 guard71 guard72 > scratch/chain4_uk71.log 2>&1 &)`; the log keeps `== step`, `DONE`, `FAILED`, `gave up`, `Error` lines. A whole-map run takes 4-5.5 min idle (fast check `-NoDrive`: 2-3 min). When the CPU is crowded (editor + 3 private build copies + 4 headless runs) everything is about 5 times slower: the bench takes 235-279 s instead of 47-65 s, a dev build after a header edit 198-289 s (54-88 actions) instead of 6-60 s.
- Command lines used: fast run `(nohup bash scratch/run_gen_region.sh <tag> D:/HimalayanTruckSim_UE/scratch/uk_out/net_uk_v4.json uttarakhand "-NoDrive -MaxExamples=100000" > scratch/run_<tag>.log 2>&1 &)` (the log ends with `RUN <tag> DONE`); full run with lane audit, graph and furniture `HTS_DEBUG_DRIVE=1 bash scratch/run_gen_region.sh clr2 .../net_uk_v4.json uttarakhand "-RoadGraph -Places=D:/HimalayanTruckSim_UE/HimalayanTruckSim/Data/Regions/uttarakhand/building_places.json -MaxExamples=100000 -FurnitureOut=D:/HimalayanTruckSim_UE/scratch/furn_cells_clr2"`. `-Group=ends` is NOT a bench switch (it runs "0 scenarios, 0 failed", vacuously green): use `-Only=<name or prefix>`. A Generate run does NOT write `road_graph.json` (the graph is built in memory for N23-N25); the file comes from `-Task=ExportRoadGraph -Network=<net_prepared.json> -Base=... -Inputs=Data/Generated/<region> -Out=<dir>/road_graph.json -Region=<id> -RunTag=<tag>` (`ROAD_GRAPH_EXPORT.md`, `scratch/traffic_graph/export_graph2.sh`).
- The site lab is not faithful where non-local prepare stages matter: a crop of the vertical-fork slab (28 roads, 6 junctions) gave a pad of 82 triangles with 47 m2 steeper than 50 degrees, the whole-map run 166 / 103 m2 at the same place; the other site (a swallowed village deck) matched exactly. Use whole-map runs for such sites, the lab for local pad / strip questions.
- Shared-tree crashes: two whole-map runs and the bench died with ACCESS_VIOLATION (14:41-14:46) right after a build of the shared tree; probable cause stale objects: `hdev_sync.sh` uses robocopy /MIR, which keeps source mtimes, so a header edited while an earlier build ran leaves objects with an old struct layout. Cure: `python scratch/hdev_full_build.py 8` (= `hdev_manual_build2.py` plus touching every .h of the copy after the sync; 88 actions, 120 s). Not proven. A stage in progress of another session can be switched off (`-NoRestore`, `-NoRestoreConnect`, `-NoRestoreDetours`, `-NoRestoreEnds`, `-Skeleton=`).
- Patching a shared file: `scratch/patches/pp.py` (`import pp; pp.apply(path, [(old, new), ...], count=1)`) replaces exact text, keeps the file's own line ending and exits with code 2 when an anchor does not match exactly once; write the patch script with the Write tool, not a heredoc. Waiting: one watcher per job (7 identical Monitors for one run made about 20 notifications in one second).
- Pictures from the open editor: `python Tools/uecapture.py <out.png> x y z pitch yaw [roll]` (cm and degrees) MOVES the live editor camera first and then captures through the editor tool server; `python Tools/shot.py <out.png> camX camY camH targetX targetY targetH` (game metres, heights above ground) is the ground-safe variant; `python -u scratch/tour_roads.py <net_prepared.json> <ABSOLUTE out folder> <count> <seed> <max class> file:<spots.json>` with spots `[[name, x, y], ...]` (examples `spots_start.json`: haldwani_center 1081 / 4273, nainital_center 782 / 3258, almora_center 1822 / 2060) loads 800 m around each spot and takes 2 pictures (12 m up behind, 45 m above); 16 spots = 32 pictures took 3 min 54 s. Every capture moves the camera: run `viewport_refresh.sh` afterwards.
- After a sleep: a frozen whole-map run writes "generate: done in 37078.0 s" (the sleep time) and finishes its files at the wake second; its raw log is `scratch/cmd_out_<pid>.txt`: copy it to `uk_out/<tag>/log.txt` and treat the cells of that run as incomplete. Power plan of the laptop: Balanced, sleep after 300 s on AC (180 s on battery), not yet set to Never (2026-10-23 14:48): a 40 min refresh needs him to change it first.
- Snow line: `MI_HTS_Landscape_Kumaon` has `SnowLineAltM` / `SnowFullAltM` (real metres); lowered 2026-10-23 11:32 from 4300 / 4900 to 3700 / 4500 with `python Tools/kumaon/ue_run.py ../scratch/ue_snow_line.py 120`; the default in `Tools/kumaon/ue_landscape_material.py` (line ~171) is still the old value: re-run the script after a material rebuild. The viewport refresh keeps all 257 terrain actors loaded (otherwise the far snow mountains vanish).
- Chain traps: `refresh_signs.sh <guard dir>` copies houses and signs from the guard dir you pass (an old guard dir puts the old houses back); `chain5.sh` reuses a sign manifest only while the network did not move; `overnight_after_pipeline.sh` waits on a hard-coded log name that the chains patch with `sed`. Step times (2026-10-22, IST): headless pipeline 3-5 min (7-8 with the lane audit, 12 with `-RoadGraph` on a busy machine), `refresh_editor.sh` 10-24 min (landscape replace 234-323 s + save 257-391 s), `villages_env_chain.sh` 11 min, `gen_sign_manifest.py` 9 min idle (40+ while other jobs run).
- Tool environment: Python 3.14 with numpy only (no PIL, matplotlib, cv2): use `python -X utf8 -I` (the default cp1252 console fails on names like Dharchula). Probes before an editor job: `world_now.py` (which map is open), `dirty_now.py` (unsaved maps), `get_cam_now.py` / `read_cam.py`. The permission layer blocks Stop-Process of a running chain, `rm` with globs and `git checkout -- <shared files>` (use `git diff <files> > patch` and `git apply -R`); a commit sweeps other sessions' staged renames, so commit with a pathspec.
- Photo spot files: `python scratch/make_sweep_spots.py <net_prepared.json> <out.json> [seed] [nJunctions] [nBridges] [nBends] ["x,y;x,y"]` (junctions of class 0-3 with 3+ arms, bridge decks, deck-road joints, bends over 60 degrees, plus the producer's own places) -> `tour_roads.py ... file:<out.json>`.


## Resume of the fin7 refresh after the blocked dialog (2026-10-24)

The editor-side refresh is the C++ toolset `UHtsLevelTools` (`Docs/LEVEL_TOOLS.md`), driven by `scratch/refresh_level.sh <road> <buildings> <guard> [steps]`. Steps: `counts clean cells landscape furniture water villages walls forest rocks signs gantries landmarks region camera save counts`.
The first run of fin7 (`refresh_level.sh fin7 bfin7 gfin7`) stood at the water step: the first Water body of a freshly created landscape opens the engine's modal dialog "Insert New Landscape Edit Layer" (list Water / Artist_Sculpt / Layer, button Complete) and waits for a click; the editor was left locked and nobody was allowed to click. `counts clean cells landscape furniture` were done and saved. The code fix (dialog setting off during the landscape and water steps, commit e02aa67d) and the new `landmarks` step (e127c79e) need one editor rebuild.

Automatic: `nohup bash scratch/refresh_resume.sh > scratch/refresh_resume.out 2>&1 &` (holds the editor lock `assets`; reads only; log of every step in `scratch/refresh_state.txt`; any failure stops it and keeps the lock). It waits until the dialog is gone (the producer's click on Complete, or an editor restart), until the editor answers and the machine has been idle for 5 minutes, then does steps 2-6 below and releases the lock.

By hand, with the lock (`bash scratch/editor_lock.sh acquire assets 1800` first, `release assets` last, also after a failure):
1. The dialog is gone (click Complete; if the editor was killed instead, nothing else is needed: the water step is simply not saved).
2. `bash scratch/rebuild_main.sh` (closes the editor gracefully, builds the main editor target, starts it, puts the camera back; stop and look at `scratch/rebuild_main.log` when it says "refused" or the build failed).
3. `bash scratch/hlt_live.sh Hts.LevelTools` (live tests; no `Fail` in `scratch/hlt_live.log`; `Hts.LevelTools.Registered` proves the toolset is registered, `Live.Refusals` proves the refusals change nothing on the real map).
4. `bash scratch/refresh_level.sh fin7 bfin7 gfin7 water villages walls forest rocks signs gantries landmarks region camera save counts` (stops at the first failed step; the log is `scratch/refresh_level_fin7.log`, the counts of the first and last step show what changed). The water step must run WITHOUT the dialog: this is the live proof of the fix.
5. Lane graph swap, LAST (the old level and the new graph do not match): `cmp scratch/uk_out/fin6/net_prepared.json scratch/uk_out/fin7/net_prepared.json` (identical), keep the old graph (`cp -p Data/Generated/uttarakhand/road_graph.json Data/Generated/uttarakhand/road_graph_fin4.json` unless it exists), then `cp -p scratch/uk_out/fin6/road_graph.json Data/Generated/uttarakhand/road_graph.json`.
6. Play check: the MCP tools `EditorToolset.EditorAppToolset` `StartPIE` / `IsPIERunning` / `StopPIE` (arguments `{"Options": {}}`), one minute of Play, then read the editor log for `Hts.Traffic: auto-started` and the last `N tier-A actors now`.
Helpers: `scratch/mcp_call.sh <toolset|-> <tool> [json] [seconds]` (one MCP call), `scratch/dialog_open.ps1` (exit 0 = the dialog is open; read only), `scratch/idle_seconds.ps1`.

## K. The corridor's ground-use layer, the parent's data square, the grass audit (G1, 31 Oct 2026)

- `-Task=CorridorBuild ... -Roads` now writes `ground_use.rgba8` + `ground_use.json` beside `terrain.json` (the landscape material's road-distance field: R = (d + 4) / 32 m, A = bare faces; 8,192 texels a side). `-Task=CreateCorridorLevel` REFUSES a build folder without them ("a build older than the ground-use layer of 31 Oct"): rebuild the corridor first.
- `-Task=CorridorBuild ... -KeepOut=<file>` (G3, 31 Oct 2026): parapet / W-beam gaps from another session's file, `{"headwalls": [{way, s, x, y, along_m}]}` or a bare list (env-gap's cross-drain headwalls: `claude_temp/env_gap/place/out/square_level_dry/culvert_headwalls.json`, 2,358 on the square); one gap per entry on the way's 2D chainage, half width max(2.5, along_m / 2 + 0.7) m; an entry more than 5 m from its way at its s is dropped and named, more than 5 % dropped refuses the file (a chainage frame mismatch). The culvert gaps at the water crossings stay automatic. Check the log line `furniture keep-outs: N from <file> (M dropped ...)` and the audit `inside a culvert keep-out: 0`.
- **After every corridor level rebuild (look14 and later), while the lock is still held, ONCE env-gap's write to main is approved by the producer (head 31 Oct 06:55: until then env-gap runs it from its own session and this session leaves the step out):** env-gap's placement, `NOLOCK=1 NOIMPORT=1 bash D:/HimalayanTruckSim_UE/claude_temp/env_gap/place/ue/run_main_roadside.sh <frozen out folder name, e.g. ar_square_level14>` (about 3 min, headless: Roadside + RoadsideLevel + CheckRoadsideLevel; deterministic and idempotent: it removes its old actors in the Roadside_Corridor folder and spawns again; exit 2 + a STOP line = a step failed; logs in `claude_temp/env_gap/place/ue/logs/main_{roadside,level,check}.log`). `CreateCorridorLevel -Replace` recreates the map, so without this step their pieces are gone. The grass audit's spot list uses `x:y;x:y` (the editor's `-ExecCmds` splits on commas).
- `CreateCorridorLevel` makes `/Game/HimalayanTruckSim/Maps/Corridor/T_<map>_GroundUse` and sets `GroundTex`, `DataOffsetM`, `DataSizeM` on `MI_HTS_Landscape_Corridor`. It refuses when the parent `M_HTS_LandscapeAuto` has no `DataOffsetM` / `DataSizeM`: those are parameters of `Tools/kumaon/ue_landscape_material.py` since 31 Oct, so a parent made by an older script must be REGENERATED (GUI editor, unattended, on the engine's empty map so no Kumaon actor is touched):
  `UnrealEditor.exe <uproject> /Engine/Maps/Entry "-ExecCmds=py D:/HimalayanTruckSim_UE/HimalayanTruckSim/Tools/kumaon/ue_landscape_material.py, quit" -unattended -nosplash -log=landscape_regen.log` (main_look11.sh step 2), then Kumaon dry frames before / after + the pixel A/B (compare.ps1): the defaults are Kumaon's square, the Kumaon look must not move.
  Regenerate trap, the other way round: the script rebuilds the whole graph, so anything hooked into the parent by C++ at runtime must be in the script too (the weather hook is, with its guard; the two data-texture parameters are).
- `-Task=CorridorMaterial` must run after the regenerate and before the level (it sets the verge rule on: `VergeBareM 2.5`, `VergeGrassM 4.0`, and the albedo tints from the measured texture sources; the log lists the means).
- `-Task=CorridorMaterial -GroundRead=r,g,b` (G4, 31 Oct 2026): the ground as RENDERED (the BaseColor buffer read of a frame, linear: `measure_basecolor.ps1` on the third shot of `frames.ps1 -Wx`), every channel in (0, 1]; the two grass tints are multiplied per channel so the next read lands on the Kumaon target (Y 0.12, chromaticity r 0.41 g 0.375 b 0.22, forensics 9.29); without it the factors stay 1.0. One more pass with the new read if the measurement is off by > 0.02 in a fraction or > 0.015 in Y (`main_look16.sh`).
- `-GroundTarget=Y,r,g[,b]` (G5): the target the grass tints aim at (luminance, chromaticity fractions; b = 1 - r - g when left out), measured per season from CC Kumaon photographs with the asphalt-relative method (forensics 9.29, the seasonal table); 14 October = `-GroundTarget=0.094,0.41,0.41,0.17` (the lab-weighted USGS mix, forensics 9.29; the first photo-only value 0.085,0.34,0.41,0.25 carried too much blue). A read with a target applies the multiplier to the instance's CURRENT tints (passes converge); the check's C20 gate (deck pieces within 30 cm of the profile) fails the level check until the kit has collision.
- `-Season=<0..3>` (G6): the season the sim renders (0 pre-monsoon Apr-Jun, 1 monsoon Jul-Sep, 2 post-monsoon Oct-Nov = the default date 14 October, 3 winter Dec-Mar): the instance's Season scalar (the parent carries it unconnected after a regenerate with Tools/kumaon/ue_landscape_material.py; the per-season tints in the graph are the follow-up) and, without -GroundTarget, the season's measured ground target from the table of forensics 9.29.
- `-Task=CorridorGroundUse -Terrain=<terrain.json> -Map=<map> [-Material=<instance>]` (G7, 31 Oct 2026): the ground-use texture T_<map>_GroundUse and the instance's GroundTex / DataOffsetM / DataSizeM as CreateCorridorLevel sets them, without re-creating the level: run it after any material run that may have reset the instance (G5c keeps a real texture, but one already replaced by the no-data texture is gone), then CheckCorridorLevel must report the ground-use texture of this terrain.
- RULE (head, 31 Oct 2026 10:2x): every corridor level build (`CreateCorridorLevel -Replace` deletes the map's external actor folders, so every actor another session placed is gone) ENDS, inside the same lock hold, with env-gap's chain `NOLOCK=1 NOIMPORT=1 BOARDS=1 bash claude_temp/env_gap/place/ue/run_main_roadside.sh <frozen dir>` (Roadside recomputed from the frozen template, RoadsideLevel, CheckRoadsideLevel; non-zero on any failure) and the chain fails when it does. The placement is never replayed from a saved instances file: keep-outs and gaps change with the template.
- Game mode (G12, producer 31 Oct 2026): the corridor is the project's default map (bd583eeae); `CreateCorridorLevel` sets WorldSettings DefaultGameMode = HtsCareerGameMode on every build (the class loaded by path; the build fails without it) and `CheckCorridorLevel` reports `game_mode` and fails when it is another.
- Bridges in the road mesh (G14, the head's look18 decisions + the bridge-builder's `b1509329f`, 31 Oct 2026): (1) a deck the register types `masonry_arch` (`Data/Bridges/<file>`, the table in HtsBridgeGlue; today the Kosi, way 357309432) or a way tagged `bridge:structure=arch` is LEVEL at the MEAN of its chord ends (`HtsCorridor::LevelDeckHeight`: the higher, then the lower end only when a mean-height approach could not take its pin within IRC:52-2019 Table 6.12, ruling 5 % / exceptional 7 %, and cl. 6.9.1.6, exceptional at most 100 m; the rule and each approach's pin, own grade, cap and blend are logged per arch), and every approach ending at one of its nodes is pinned to that height BEFORE it is graded again (`PinEndGrade`: the cone of the cap from the pin, then the Lipschitz envelope: no step at the abutment, the self test checks < 1 cm) (`FSpec::LevelDeckWays`, filled by `CorridorBuild` from `HtsBridgeGlue::LevelDeckWays`; the log line `corridor <name> decks: N level by design (register arches: ...), N capped at 5 % (GL1), N join pins`). Design value: the deck keeps its clearance and each approach takes about half the DEM's step; risk: the real Kakrighat levels are unknown (the 30 m DEM smears the gorge under the east end by 7.5 m), BRIDGE_KIT.md R1 / R2. The glue takes a registered bridge's `deck_top_above_bed_m` from the corridor (the level deck minus the water bed; the Kosi 11.1 m, the file's 5.9 noted). (2) A bridge way whose start-to-end chord is 6 m or less (IRC:5-2015 cl. 101.6: a culvert is a cross-drainage work with a total length of 6 m or less between the inner faces of the dirt walls; `HtsBridgeGlue::IsCulvertSpan`, the glue's rule in one place) is a PLAIN road piece in `ToNetwork`: meshed, carved and seated like any road, so the road surface continues over the culvert (head 31 Oct) and the kit's box and headwalls sit under and beside it; `"culvert_ways":N` in the roads report; only span bridges leave the ground to the carve and the deck to the kit. (3) A plain road meets a deck on the deck's own start / end line (`FHtsMesherOptions::bDeckLineJoints`, set by the corridor only, bends under about 45 deg; Kumaon keeps the 19:1 bisector mitre, which put the approach's outer corner over the deck at every bend), so no road mesh lies over a deck's footprint where the kit's abutment stands: `HtsCorridorRoads::DeckOverruns` counts (strip or pad, deck) pairs with a vertex inside a deck's straight footprint, `"deck_overruns":N,"deck_overrun_worst_m":x` in the roads report. The rule turns the road's end by the whole bend, so it holds only while the road's own end blend can turn that far without folding (`FHtsRoadMesher::DeckLineMaxTurnDeg`: Hw x turn <= 0.8 x blend, never over 70 deg); at a sharper joint (the road turns onto the bridge at the abutment node, 13 of the square's 147 deck joints are over 70 deg) the bisector stays and the overrun is counted `deck_overruns_sharp` and named with its bend (a corner in the data for the corner fit, not a build fault); `template8.sh` refuses to freeze a corridor whose other overruns are not 0. (4) A junction surface within reach of a deck end (an arm of it, or an abutment a few metres from the junction) is cut on the deck's own line in the pad builder (`PadClipAtDeckLines`, the same option), and a two-arm deck / road joint too sharp for the deck-line rule becomes a junction with a deck-height pad (`FHtsJunction::bDeckPad`; the strips are cut back under it): no road or pad mesh over a deck anywhere. (5) Every deck / road joint goes to `roads/deck_joints.json` (node, bend, pad, the directions) and `CheckCorridorLevel` probes the seam at each one, 10 cm into the deck and 10 cm along the road: a step over 2 cm fails C20 (head 31 Oct: a seam, not a bump a truck feels); `deck_seams`, `deck_seams_over_2cm`, `deck_seam_worst_cm`, `deck_seam_pads` in the check. Self test K39, K40, B0-B6 (the square: 2 culvert ways, 1 arch level at the mean, the deck joints and seams in forensics 9.30).
- Region button (31 Oct 2026; design claude_temp/r1to1/REGION_BUTTON_DESIGN.md). R1 `2a259b57d`: the world is 1:1 from ONE source: `Data/Regions/regions.json` is the master (h_scale 1, v_scale 1, half_extent_m 154432 = the 1:19 maps' 8128 game metres x 19 so the 309 km squares stay where they are, tile_m 32512 = the corridor square, a tile_anchor per region: Uttarakhand = the corridor's grid origin), `Data/World/world_map.json` follows it (the WorldCore tests WorldData_RegionsAreTheSquaresOfRegionsJson and WorldData_OneToOne keep them equal; Debug_PrintRegions prints the map's lines), RegionFrame reads half_extent_m, the three Kumaon start areas carry their map's h_scale 19 / v_scale 10 (WorldMap::FrameOf reads a spot with it). (R2a) `-Task=CorridorBuild ... -SquareM=32512 -SquareCentre=lat,lon` builds the square centred on a given point (a tile of a region at its grid position) instead of the route's extent: the route then only sets the snapshot's extent and the DEM tiles (two waypoints on any road of the tile), the terrain square and the way selection move to the centre on the quad grid, the grid origin stays the route's (self test B6). R1c / R1d: the map view reads a start area's spot through `WorldMap::FrameOf` (the API and its caller together); a start area may carry `frame_lat` / `frame_lon` (its map's game origin) and `"pin": false` (a variant of a pinned town's start, listed and not pinned: the producer's three pins stay); the Almora start area on the 1:1 corridor (`almora_corridor`, network `ar_square`, the route's road through Almora OSM way 120106737 at the Jeep Stop node 5580558727, the pin the city node 245768522; game 10724.245 / 4605.336 / 1596.321, yaw -44.34) with the WorldCore test StartAreas_CorridorSpotLiesOnACorridorRoad (`--set corridor=<corridor.json>`, default scratch/corridor/ar_square/corridor.json: the spot within half the road's width of a centre point of a non-bridge corridor road). Next: -Task=AddCorridorTile (the tile's landscape, material instance, roads and bridges under T_<i>_<j>/ in one region map, -Replace=tile), CheckTileSeams, the 4-tile test around the corridor, then region_build.sh uttarakhand. R2c (31 Oct, with G14i in one commit): a tile is cut at its EDGE: a way's segment that crosses the square's boundary gets a synthetic node (id < 0; `ClipSegmentToSquare`; a corner clip with no node inside is a road of two synthetic nodes), the road's end there is pinned to the way's DEM heights smoothed along the WHOLE way at that point (`EdgeCutHeight`, the same number on the neighbour tile) and graded again from the pin (`PinEndGrade`), recorded as `FEdgeEnd` (corridor.json `edge_ends`, `square`). ONE frame per region: `-SquareCentre=<anchor> -Tile=i,j -GridHeight=<regions.json grid_height_m> -ZScale=<regions.json z_scale> -SquareMargin=0` (the grid at the anchor with the region's height, the square at the anchor + (i, j) x SquareM, one landscape height lattice so a shared vertex reads the same on both tiles; Uttarakhand's numbers are the corridor's: 1472.64 m, 280.239132). A tile may hold no part of the route or no road at all. `-Task=CheckTileSeams -A=<frozen tile> -B=<its neighbour>`: the shared terrain column in lattice steps, the edge ends on the line paired within 1 cm (dz 1 cm, bend 0.5 deg, width 1 mm), unmatched ends named, exit 5 on a fail. Scripts: `claude_temp/r1to1/region_tile.sh <region> <i> <j> freeze|level|all`, `region_build.sh <region> freeze|level|roadside [i,j ...]` (env-gap's order: every tile frozen before any roadside; TILE_OFFSET from tile 0,0's frame). Tests K22 (updated), E0-E9 (HtsCorridorRoadsTests.inc). Two-tile proof on real data: pending (the snapshot `out/uk_osm_t00_t10.json` box 29.45-29.85 N, 79.30-80.10 E).
- R2e (31 Oct, the producer's review of the frames; commit `Corridor R2e`): the corridor's OWN roadside furniture is OFF (`HtsCorridorRoads::Build(..., bFurniture = false)` from the command: env-gap's P2 owns the valley-side parapet blocks, W2 the hill-side drain; the road build places no wall or parapet; the generator keeps its furniture for the other maps, now parapet BLOCKS 2-4 m with 0.6-1.0 m gaps, 0.6 m high, white-black, no concrete kind on the hill classes: K28b). The carve cuts at the ROCK angle (1/4:1, `CutSlopeRock` 4.0) where the natural ground beyond the band rises 0.60 per metre or more (`RockCrossSlope`; IRC:SP:48-2023 cl. 1.4.1(b), IRC:52 cl. 2.1 as the geology proxy): K30b. An approach meets a bridge deck STRAIGHT: at a two-arm deck joint of 2-60 deg the last stretch of the plan is bent onto the deck's axis (`FRoad::EndTangent*`, `PlanOf`, a quintic blend within the OSM accuracy): B7; sharper joints keep the junction surface; R2e-2 (41579f89f): the blend spans mapped vertices (OSM maps a node 3-4 m before many abutments); template #13: 126 of 143 joints under 2 deg, 10 pads, the Kosi joint 0.1 deg. G14k: `PlaceBridges` gets the cells' frame offset (the kit stood 4 m beside the road on this square). G14j: the ground under a deck's first and last 2.5 m is seated like a road's (B8). Secondary / tertiary roads use the grey `MI_AsphaltMat_Inst2` (Inst3 was terracotta: the 'brown road'). R2d: comma values of `-SquareCentre` / `-Tile` / `-Offset` kept whole; a road cut at the square's edge takes the WHOLE way's graded profile (`ApplyWayProfile`), so two tiles meet exactly (the proof: 14 / 14 pairs, dz 0; the carved terrain still differs at crossings: R2f ghost continuations next); `Data/Regions/regions.json` z_scale 600. `Data/Regions/uttarakhand/chainage_anchors.json`: official km anchors for the km-stone stage (NH 109 km 46.2 at the Kakrighat gantry). The famous-spots tour: `claude_temp/r1to1/tmp/tour.sh` (matched cameras at the photos' geotags at eye height, SAME / DIFFERENT PLACE captions), run inside `main_look21.sh`.
- G14l + G14l-2 (31 Oct, look21's seams; commits `cea21c34f`, `22bd045d6`): at a DECK PAD joint (a deck / road joint sharper than the deck-line rule, over 60 deg) the deck arm keeps its length (its strip runs to the node; the pad is clipped exactly on the deck line, no 1 cm keep), both strips end square on their own tangents, and the road arm is cut back at least so far that its square end clears the deck footprint: c >= (Hd + Hr |cos phi|) / sin phi. look21 had 10 of 12 seams at padded joints (the landscape 18-71 cm above the road in the first metres of the deck with no strip, no pad, no seat); look22: all 10 padded joints flush (0.3-0.6 cm). The check's seam probe names the hit component and ISM instance (`Bridge_x / SM_HTS_Br_... #n`) and, from `7ba4e4ad7`, the landscape's height against the frozen R16 when a hit is the landscape.
- K33c (31 Oct, the desk's 'flat after the hairpin turn'; commit `7ba4e4ad7`): the 30 m DEM at a hairpin's apex holds the spur or the gully the bend sits on (the NH 109 hairpin above Kosi: +10 m above the chord of the approaches), and the cap-limited envelope kept 3.4 m of it and reversed the grade; `GradeProfile` now runs the heights straight between the ends of the bend's window (the arc, the 15 m transitions and the class's vertical curve on each side) before the caps shape the bend (1 in 40 inside, the class cap outside). The 2.5 % bend keeps its own S against the approaches ((cap - 2.5 %) x the bend's half length: 1.35 m on a 6 % trunk): that is the code, not a hump. Measure a hairpin with `claude_temp/r1to1/tmp/hairpin_profile.py <corridor.json> <way>`.
- Road materials (31 Oct, the producer's 'brown road beside the NH'; commits `3067b7d93`, `9024b21e4`): the project's own instances `MI_HTS_Road_<slot>` (Tools/roads/ue_road_material.py; the pack's MI_AsphaltMat fallbacks are unused where they exist) had the rusty 'road_damaged' scans as the ASPHALT layer of MDR, ODR and VIL (+ their junction pads); they take T_asphalt_02 like NH / SH now, the worn layer and the dirt / pebble masks unchanged (`FHtsCondition` reads the OSM surface tag into the vertex colour: lanes tagged unpaved keep their gravel; 162 of 500 km of the corridor's unclassified roads are tagged unpaved). Headless edit: `claude_temp/r1to1/tmp/road_mdr_grey.py` / `road_vil_grey.py` through `-run=pythonscript` under the editor lock (the commandlet crashes at EXIT after the save: cosmetic; `road_grey_check.py` reloads and verifies). Design value: Kumaon's MDR / ODR / village lanes are black-topped; risk: untagged unpaved lanes render as tar.
- Bridge assembler mirror of the kit's 31 Oct gradient fix (bridge-builder `248deb539`; commit `2de68bc41`): every truss / Bailey superstructure row on the deck frame, the truss piers on the deck-frame seat line, the skewed abutment line on the deck plane, `truss.depth_min_m` 6.7; the two graded goldens are tests A1g / A2g (`HtsBridgeAssemblerTests.inc`). Majkhali's 'box pits' are SRTM canopy bumps on a forested ridge (8 m within 40 m; measure with `tmp/crest_profile_at.py` and `tmp/cross_section_at.py`), not the rock-cut rule: the fix is a canopy-corrected DEM (the head's task 27, R2h).
- `-Task=CheckCorridorLevel` fails on a map whose instance does not read its own ground-use texture, whose saved texture differs from the file, or where a road surface point reads farther than `VergeBareM` from a road edge (grass possible).
- `hts.Corridor.GrassAudit <terrain.json> <map> <roads folder> <x,y;x,y game m> [quit]` (GUI editor only: the grass maps render from the material): spawns the grass at the spots and counts instances on the road surfaces; `grass audit: PASS` in the log. main_look11.sh runs it at the 5 photo spots (step 7).
- Order of a full corridor refresh (main_look11.sh): Kumaon dry before -> regenerate the parent -> CorridorMaterial -> CreateCorridorLevel -Replace -> hts.Corridor.MergeLayers -> CheckCorridorLevel -> hts.Corridor.GrassAudit -> Kumaon dry after + A/B -> frames -> sheets.
- A main run reads its template from a FROZEN copy (`main_look13.sh` copies `out/ar_square` to `out/ar_square_level` at its start): on 31 Oct the test chains rebuilt `out/ar_square` under a running `CreateCorridorLevel` (the ground from one build, the roads from another: 3,007 of 12,074 traces missed in the check). Never rebuild a folder a main run is reading.
