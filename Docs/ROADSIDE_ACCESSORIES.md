# Roadside accessories kit (env gap, 30 Oct 2026)

**Producer order (30 Oct):**
- List every road and environment accessory we lack, compared against ETS2/ATS, other games, real Kumaon photos and the Indian codes.
- Build them in Blender at 1:1. Every number needs a primary source; anything without one is a labelled design value and a risk.

## Where things are

| What | Where |
|---|---|
| Gap list | `Docs/ROAD_ENV_GAP_LIST.md`: 110 items, status, frequency on Almora–Ranikhet, priority, source, effort, build status, design-value risk table, agreed placement rules |
| Research | `Docs/Research/ROADSIDE_STANDARDS.md` (IRC / MoRTH clauses read, S1–S28), `ROADSIDE_GAMES.md` (ETS2/ATS/SnowRunner/… checklist), `ROADSIDE_PHOTOS.md` (Kumaon photos, licences, frequencies) |
| Builder + tests (Blender) | `Tools/blender/roadside/` (uses `Tools/blender/hts_infra.py`) |
| Kit manifest | `Data/Furniture/RoadsideKit/roadside_kit_manifest.json`: sizes, bboxes, slots, collision, layout / spacing rules with sources, wire sockets |
| Import manifest | `Data/Furniture/RoadsideKit/import_manifest.tsv` |
| Decals manifest | `Data/Furniture/RoadsideKit/wear_decals_manifest.json` |
| Imported meshes | `Content/HimalayanTruckSim/Roads/Accessories/SM_HTS_Rd_*` (121) + the 14 `M_HTS_Infra_*` / `M_HTS_Sign_*` slot materials |
| Source FBX and in-engine frames (not in git) | `D:\HimalayanTruckSim_UE\assets\env_gap\road_accessories\<category>\` (FBX), `claude_temp\env_gap\frames\` (64 frames) |

## Pieces (121), by category folder

| Category | Pieces |
|---|---|
| stones | IRC:8 km stones NH / SH / MDR / NH 5th / ODR, 200 m stone, boundary stone |
| signs | IRC:67 600 mm warning triangles: hairpin L/R, curve L/R, bends, narrow road / bridge, steep up / down, falling rocks, men at work, gravel, slippery, speed breaker, school, cattle, blank |
| | 600 mm mandatory circles: horn, no overtaking, speed 20/30/40, no entry, no parking, no trucks, height 4.5 m |
| | banded GI post, chevrons (single 500 x 600, double 1550 x 600, triple 2300 x 600, IRC:67-2012 Fig 15.72 / 15.74 / 15.75), hazard markers, slogan boards (our own wording) |
| delineators | steel 1.0 m, concrete 0.9 m, parapet-top |
| parapets | SP:48 0.45 × 0.60 blocks L2/L3/L4 plain, L3 black/white, L3 yellow/black, L2/L3 whitewashed |
| barriers | W-beam L4 + end, NJ concrete L3/L6 + end, pipe railing, kerbs, barbed / bamboo fence |
| walls | retaining wall with weep holes, breast wall, gabion 2 × 1 × 1 |
| drainage | 60 × 60 drain, saucer drain, scupper outlet, NP4 1200 culvert headwall, catch pit, causeway post |
| utilities | PSC 8 m LT pole, PSC 9 m 11 kV pole, rail pole, stay set, LT wire span, double-pole transformer, mobile tower, water tank, HDPE pipe |
| shrines | small shrine, stone shrine, temple flag, bell frame, prayer flags, memorial |
| water | naula, standpost |
| traffic_calming | IRC:99 humps (3.0 m, 3.7 m chord), road studs W/R/Y |
| roadside_shops, shelters, props | chai stall, dhaba shed, fruit stall, brake-water point, tyre sign, bus shelter, tin waiting shed, chabutra, check-post hut, plastic chair, charpai, bench, gravel heap |
| buildings | Kumaoni houses A (stone, 2 storeys, balcony), B (limewashed with a gerua band), C (bazaar house, shops below), Ruin; RCC frame; cowshed |
| hazards, road_works, bridges, lights | landslide debris, fallen pine; tar boiler, labour tent; Bailey panel; tube light, bulb |

**Conventions** are those of `hts_infra`:
- 1 unit = 1 m, travel +X, the driver's left +Y, Z up, origin on the ground.
- Signs and stones face −X.
- Roadside fronts face −Y, toward the road.
- Sign plates are modelled in their post's frame.
- Colour is vertex colour × the shared tileable sets.
- Nanite on for every piece except glass companions.
- UCX collision.

## Runbook

1. **Build and test (Blender 5.2, headless, no render):** in `Tools/blender/roadside/`, run `bash run_tests.sh --export <out>`. The tests:
   - `check_env_gap_kit.py`: sizes against the IRC clauses, pictograms inside their field, paint rules, collision, FBX export.
   - `check_km_lettering.py`: IRC:8 margins, text heights, script cycle.
   - `check_wear_decals.py`: decal border alpha, coverage, normals.
   - `break_env_gap_kit.py`: missing textures, a bad output folder, stale files, odd paths.
   - Pass `--python-exit-code 1` to Blender, or a crash still exits 0.
2. **Import (headless commandlet, editor lock):**
   - First `-run=HtsWorldGen -Task=InfraMaterials -Dest=/Game/HimalayanTruckSim/Roads/Accessories`.
   - Then `-Task=ImportAssets -Manifest=Data/Furniture/RoadsideKit/import_manifest.tsv` (kind fbxkit: Nanite, UCX collision, vertex colour Replace).
   - From Git Bash, set `MSYS_NO_PATHCONV=1`, or `/Game/...` turns into a Windows path.
   - A changed mesh needs a FRESH import (delete its `.uasset` first). A `-Replace` re-import keeps the old options.
3. **Check:** `powershell -ExecutionPolicy Bypass -File Tools/blender/roadside/check_ue_import.ps1 -Log <import log> -Manifest <roadside_kit_manifest.json>` checks size (within 1 cm), collision, Nanite and vertex colour per mesh.
4. **Frames (private copy only):** `ue_frames.py`, started with `UnrealEditor.exe <copy> -ExecCmds="py …/ue_frames.py" -unattended`. Notes:
   - Not `-ExecutePythonScript`: it quits after running the script.
   - Not `new_level()` from a tick: it crashes the editor in GC.
   - Make and save assets before spawning.

## Status (claims)

| Claim | State |
|---|---|
| Kit sizes / rules / clean meshes | Tested: 1,212 checks with export, 55 lettering, 48 decals, 6 break |
| Lettering on Nanite (DX12) | In-engine validated in the private copy: "NH 109", रानीखेत, 42, RANIKHET read cleanly |
| Private-copy import (HtsDevInfra) | Tested: 708 / 708 |
| In-engine frames against the Sarna Garden road photo | Done; the head reviewed them on 30 Oct |
| Main import | Tested (30 Oct, headless under the editor lock "env-gap", about 2 min): 14 materials + 121 meshes, 0 failed; `check_ue_import.ps1` 726 / 726 |
| Placement on the corridor | Built: the roadside stage (`Docs/ROADSIDE_PLACEMENT.md`), tested (123 checks), corridor A in the private copy (59,845 pieces, audit 0, saved-map check 0); main map after road's R2 |
| In-game | Not tested |

## Fixes after the first main import (30 Oct evening): found in the in-engine frames

The first frames came from a private copy that rendered on DX11 / SM5, where Nanite is off and the engine draws the
256-triangle fallback mesh. That hid four defects; on DX12 / SM6 (as in main) they showed:

1. **Degenerate geometry: 39 pieces.** Zero-area faces and sub-millimetre edges came from cone tips, touching boxes
   and bevel corners, and n-gons triangulated badly. The house assemblies folded into spikes.
   - Fix in the shared build step (`make_env_gap_kit.py`): collapse degenerates (1.1 mm, two passes) and triangulate
     n-gons with beauty fill.
   - Houses get no bevel or edge cuts.
   - Tests: "clean mesh" and "no n-gons" on every piece.
2. **Decal colour stored linear in an 8-bit sRGB PNG** (near black). Fix: encode to sRGB. Test: "albedo stored
   sRGB-encoded".
3. **House C:** the gerua band covered the shop shutters. **Ruin:** the roof floated. Both are fixed, each with a test.
4. **The frame script re-entered its own tick** while an asset was saving (setup ran 1,476 times). Fix: a busy guard.
   - Decal material: set the blend mode before the domain, or it fails to compile.

5. **Kumaoni houses rebuilt** after the head's review: one builder (`parts_batch4.house`) for A / B / C / Ruin.
   - Dark plank doors with a three-layer stepped likhai frame, a carved lintel board with rosettes, and a cornice.
   - Small barred windows with projecting timber lintels.
   - Chhaj gallery: 0.15 m posts with capitals on carved brackets, carved board balustrade, eave beam.
   - The ruin's remaining roof sits on the surviving stone gable.
   - References: refs `wm_walls_that_remember.jpg` (Aghar) and `wm_traditional_kumaoni_house.jpg` (CC BY-SA 4.0).
   - New viewer-ray tests: posts solid, door leaf dark, frame stepped in 3 layers, lintel proud, ruin roof carried by stone.
6. **Decal materials in main:** `/Game/HimalayanTruckSim/Roads/Accessories/Decals/M_HTS_Decal_*` (6) with the 12 textures.
   - Made headless by `Tools/blender/roadside/ue_decal_materials.py` (`-run=pythonscript`), which checks domain, blend and inputs itself.
   - `Data/Furniture/RoadsideKit/import_decals_manifest.tsv`.
7. **Frames: a scene capture with a show-only actor list draws the Nanite fallback** (256 triangles), which shredded thin parts.
   - `ue_frames.py` no longer uses show-only; rows stand 40 m apart.
   - A shadowless fill light stands in for the GI the capture lacks, which had drawn shadow as pure black.

**Private copies:** for frames that match main, give the copy main's `[/Script/Engine.RendererSettings]` and the DX12 /
SM6 RHI lines (HtsDevInfra has them since 30 Oct).

## Risks

- About half the sizes are design values (shops, shrines, houses, pole fittings, plate sizes not in the code text). See the gap list's risk table.
- Hindi place names on km stones: fixed 30 Oct. The ink is 80 mm, IRC:8's height read as the whole Devanagari word with its matras [interpretation]; a word too wide for the 250 mm face still shrinks.
- The demo km numbers are corridor chainage, not NH 109 chainage.
- The palette is bright, the same finding as the toll kit.
- Placement: the strict codes give a busier road than the photos (W-beam on 48 % of the route, 8 curve signs per km against 1-3): the default becomes as-built (photo-estimated rates), the code profile a switch.
