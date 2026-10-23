# Next steps after the review of 2026-10-23 (17:00)

Order set by the producer: roads, bridges, tunnels first; **tough roads are the top priority inside that** (they bring the players: `Docs/Research/TOUGH_ROADS.md`); then the driving system. Plugin rules that stay: nothing of the road data is removed (test N40), every fix is a plugin feature with a detector and a bench scenario, new work is C++.

## A. Tough roads (roads plugin, first)
1. **Real hairpins back.** The prepared roads are about 6 times straighter than OpenStreetMap (80-118 degrees of turning per km against 529-772; 90 hairpin bends against 7,388). Add the real curvature to the T3+ stretches (the density field of `tough_osm_curve.py` shows where), as a plugin stage with a test; the bend opener and the stack stage must keep up.
2. **Natural cliffs beside the hard roads.** The carve flattens the ground beside every road (median side slope 1.7 degrees against 22.5 natural). For T3+ stretches keep the natural ground, narrow the bench, let the apron (now down to the lowest ground within 3 m) be the retaining wall.
3. **Hero-route gaps closed** (road-connectivity session): NH7 Helang - Joshimath (16 km), Bhowali - Nainital, Lohaghat - Pithoragarh, Kapkot - Song, Sankri, Niti road; the 353 m NH tunnel way 484398044 at game -4395 / -4552 has no road in our network. Lipulekh / Kalapani lie beyond the east edge of the square: extend it or add a small Kailash region.
4. **Narrow roads with passing places** on T4+ (single lane, uphill priority) - needs the traffic and the driving system.
5. **Himachal next** (Kinnaur - Spiti - Lahaul - Pangi, Sach Pass): the regions session has the data; the plugin must carry 1 and 2 first.

## B. Roads, bridges, tunnels still open
- Fork opening in plan: legs of a fork that leave at a small angle but at opposite grades are pushed 15 m apart near the node, so the steep wedge (152 forks, the slab at game 4826 / -845) and the low overpasses (N23 / N28, 85 % of the blocked lanes) become real hairpin pairs. The wall rule `PadWallDeg` stays off until then.
- Roads that lead nowhere (308 ends, 34.6 km): give each a reason (a farm or work site by the buildings stage, a road-closed barrier for highways) instead of only a turning area.
- N40: 1,446 m (0.09 %) of the data still trimmed (tails of stacked legs, bend fillets): keep them as short pieces.
- N07: 18 deck ends blocked by another road: a landing that turns away. Lane that ends in a lake (35 m): shore turning area / boat ramp.
- OSM tunnels: none usable on this map (293 ways: 261 under 60 real m, 14 without a road, 12 without a hill); terrain tunnels 15 -> 42 (3.1 km); a cut-and-cover gallery for tunnels without a hill is the next structure.
- Python still in the pipeline (data step stages after 3b part 4, `gen_sign_manifest.py`, the forest / rock / biome builders): port to C++ in that order.

## C. Driving system (starts after the review, tough roads first)
The driving session writes its ordered list into `Docs/DRIVING.md` ("Plan after the review"). The order the roads need: hill descent with engine brake and brake fade, hairpin swing and trailer off-tracking, thin-air power loss, single-lane meeting and reversing with the traffic core, slides and closures by calendar, surface and traction, fords. The traffic core (`Docs/TRAFFIC_SYSTEM.md`) already has the spawn planner; it must cope with islands and dead ends now that no road is removed.

## D. Unreal automation in C++ (producer 2026-10-23 20:25: "for unreal always use c++ that is the rule")
No exception for editor automation any more. Today: 56 editor-side scripts in `Tools/kumaon`, `Tools/roads`, `Tools/region`, `Tools/vehicles` plus about 46 throwaway ones in the scratch folder, run through `Tools/uemcp.py` / `ue_run.py` / `retry_ue.sh` (the editor MCP at 127.0.0.1:8000). Findings of 2026-10-23: (1) the MCP can be called from the shell without Python: initialize, `notifications/initialized`, then `tools/call` `call_tool` with `curl` (session id in the `Mcp-Session-Id` header); (2) the engine's ToolsetRegistry has a C++ route: a `UFunctionLibrary` of our own with `UFUNCTION`s becomes a toolset (see `FunctionLibraryToolsetTest` in `Engine/Plugins/Experimental/ToolsetRegistry`), and `LiveCodingToolset` compiles C++ in the running editor, so a port can be built and tried without an editor restart. Plan: a `HtsEditorTools` function library in `HtsWorldGenEditor` with the steps of the refresh chain first (clean env actors, import cells, landscape + furniture + rivers, houses, walls, forest, rocks, show region, camera, viewport refresh, screenshot), then the importers (assets, audio, UI), then the one-off builders; the Python files are deleted as each C++ command reproduces its result (compare actor counts and the picture). Data-step Python (structures, validation, sign manifest, forest / rock / biome builders) follows the order in section B. Until a command is ported, the old script stays in use; no new Python is written by any session.

### D.1 Python still in the repo that the sessions named (2026-10-23 evening): port to C++ or delete
- Driving: `Tools/vehicles/export_lane_samples.py`, `cross_check_lane_drive.py` (and `compare_runs.py`, `route_between.py`, `route_to_hln.py`, the patch helpers in the scratch folder): need a JSON reader in the lane-drive test program, about half a day.
- Editor automation: the 56 `ue_*.py` of section D; data step: structures, validation, sign manifest, forest / rock / biome builders; `Tools/roads/*.py` of the old generator (gen_roads.py and others) are reference only and go to an archive folder once nothing calls them.
- `scratch/main_rebuild2.sh` and `hmain_manual_build.py` are replaced by `scratch/rebuild_main.sh` (shell, curl and the editor's own tools, no Python).
