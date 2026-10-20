# HTS World Generator - our own Unreal plugin (needs, survey, architecture, phases)

Producer decision, 2026-10-20: stop patching the Python pipeline. Build our own C++ plugin that takes the OSM data and maps the roads onto the landscape wherever they are
needed, the way a good road-builder plugin does for its users, but made for this game. First the needs, then phase by phase, every phase proven in the editor.

## 1. What we need (in the order the pipeline runs)
Facts of this project: Kumaon at 1:19 horizontal / 1:10 vertical, landscape 16.26 km at 2 m, about 14,000 road pieces (610 km), 5,400 junctions, 486 bridges, World Partition,
PC target (RTX look), roads must be drivable by trucks and buses (real widths), baked static meshes per 256 m cell, input is 15,000 messy OSM ways (104 MB Overpass JSON).

| # | Need | Notes / why |
|---|---|---|
| N1 | Read OSM (Overpass JSON, .osm XML) inside the editor, no Python | ways with geometry, tags (highway, ref, bridge, tunnel, layer, lanes, surface, oneway, junction), rivers, lakes |
| N2 | Geo-reference | lat/lon -> game metres (1:19), height -> game z (1:10), landscape transform and size from a settings asset; one place, no copies |
| N3 | Road network model | graph of nodes / edges / junction clusters; classes NH / SH / MDR / ODR / VIL / track with width, lanes, speed, surface; every drop logged with its reason (loss book) |
| N4 | Squeeze-aware cleanup | at 1:19 roads that were far apart overlap: priority by class, dual carriageways merged, overlaps nudged apart or stacked as decks, tiny loops / stubs / zero-length pieces / islands / dead ends removed, hairpins kept drivable |
| N5 | Vertical design | profile that follows the ground within grade limits, smooth, continuous at every joint, levels solved at stacks and crossings, bridges where the ground falls away, tunnels where it rises |
| N6 | Landscape conform | cut / fill / daylight slopes, flat verge, junction shelves, spans under decks, in a separate edit layer so artist sculpting survives and a re-run replaces only our work; verge / road paint layers |
| N7 | Road meshes | cross-section per class, condition (wear, potholes), junction surfaces from engine geometry tools (union + offset), end tips / caps, aprons, vertex colours for the road material, world-metre UVs, collision, one static mesh per cell |
| N8 | Structures | bridge decks (+ piers, rails), tunnels (portals, lining), culverts, retaining walls |
| N9 | Furniture and markings | barriers by drop height and class, guard stones, signs, km stones, markings (IRC:35), bus stops, road-closed barriers at real ends |
| N10 | Authoring | per-road / per-junction overrides (data asset), region regenerate (box), lock hand-made areas, inspector (click a road: class, source way, notes), debug views |
| N11 | Built-in QA | the audits as code: buried / floating, deck poke-through, joint steps, slabs / spikes / notches, free ends, overlaps, loops; report + gallery shots; runs headless (commandlet) |
| N12 | Speed | full map in about 30 minutes, a region in seconds to minutes, progress and cancel in the editor, multi-threaded |
| N13 | Repeatable | settings asset + seeds: same input -> same meshes; version stamp in every generated asset |
| N14 | Road graph for gameplay (later) | lanes, speed limits, junction links for traffic / navigation, shipped as a small data asset (the meshes need no plugin at runtime) |

Not in scope for the plugin (stay as they are): terrain from SRTM (heightmap import), water, trees / biome, town props (separate tools), physics.

## 2. Survey - what exists, what we take
| Source | What it is | Use for us |
|---|---|---|
| Epic StreetMap plugin (ue4plugins/StreetMap, MIT, C++) | OSM XML -> street map asset + meshes (UE4-era, weekend project) | reference for OSM reading and asset flow; we write our own reader for Overpass JSON + XML |
| UE Landscape Splines (engine) | spline -> raise / lower landscape with falloff, edit layer, non-destructive | reference for the edit-layer approach; our carve is more specific (daylighting, spans), written into our own edit layer |
| UE Geometry Script / GeometryCore (engine) | polygon union / offset / close / difference, constrained Delaunay, dynamic mesh | junction surfaces (proven on build 33: 5,392 pads in 15 s, 0 failures), caps, aprons, later strips |
| RoadBuilder (MIT, in Plugins/, patched, D3 / D7) | spline road editor | evidence in D13: authoring tool, not an OSM pipeline (79 % of centre samples on mesh, junction patches, one actor per stream block) - reference for cross-section templates only |
| osm2streets (A/B Street, Apache-2.0, Rust) | OSM -> lanes + intersection polygons, topology simplification (merge short roads, collapse degenerate junctions, dual carriageways) | reference for N3 / N4 rules and test cases |
| StreetGen (paper, arXiv 1801.05741) | intersection surfaces by cutting buffered road axes with border lines (arcs approach reported fragile) | same as our polygon method: union of buffered axes, no hand-made arcs |
| Fab road tools (Road Creator Pro, MetaRoad, Road Constructor, GeoRoadLoader ...) | authoring / import tools (closed) | D12 / D15: none solves messy OSM + squeeze; not used |
| Our Python pipeline (Tools/kumaon, Tools/roads) | the working reference, builds 1-33 | the ORACLE: every C++ phase is compared with its output (counts, QA numbers, spot pictures) before it replaces it |

### The common method (RoadBuilder source read in full, MetaRoad / UnrealDrive docs, OpenDRIVE, osm2streets, StreetGen)
All of them split the job the same way, and so do we:
1. **Topology apart from geometry**: a road graph (roads, junctions with their gates / arms, links), exportable (OpenDRIVE .xodr in RoadBuilder and MetaRoad).
2. **A road = a reference line + a lane layout + a profile**: spline / spiral / arc reference line, lane sections (type, width, markings, material), elevation (+ superelevation);
   the mesh is the cross-section swept along the line at adaptive stations (RoadMesh / RoadLane in RoadBuilder).
3. **A junction = its gates (road ends with their lane edges) -> corner points where neighbouring roads' edges meet (kerb-return fillets) -> ONE outline polygon -> constrained
   Delaunay triangulation** (RoadBuilder bundles CDT; osm2streets builds the intersection polygon from trimmed road edges; StreetGen cuts buffered road axes with border lines).
   We do exactly step 3 with the engine's Geometry Script (buffered axes united + closed + triangulated) instead of hand-made corner code.
4. **Ground follows the road**: RoadBuilder generates a ground mesh by CDT from road boundaries (it ran out of memory, 210 GB, on mountain-sized areas - D7 patch 6); with a real
   landscape the right tool is the landscape itself: deform it to the road in an edit layer (Landscape Splines do this with a falloff; we add daylighting and spans).
5. **Non-destructive and regenerable**: a road changes -> only its neighbourhood is rebuilt; settings in assets; props placed by rules (PCG).
What none of them do (why a plain plugin was not enough in D12 / D13 / D15): clean up 15,000 messy OSM ways squeezed 1:19 - the network cleanup (N3 / N4) and the solve that keeps
carve, mesh and heights in agreement (I4 / I14) are ours to write, and that is the larger part of the plugin.

## 3. Architecture
Plugin `Plugins/HtsWorldGen` (editor-only, nothing ships; generated assets are plain static meshes + data assets).
- Module `HtsWorldGenCore`: no UI, no editor-only types where avoidable, unit-testable. `FHtsGeoRef`, `FHtsOsmReader`, `FHtsRoadClasses`, `FHtsNetwork` (+ passes, each a small
  class with a name, parameters, loss-book entries), `FHtsTerrain` (height sampling from the landscape or an R16), profile solver, carver, mesh builders (strips, junctions, ends,
  structures, furniture), audits.
- Module `HtsWorldGenEditor`: `UHtsWorldGenSettings` (data asset: OSM files, geo-reference, class table, scales, limits), menu + panel (phase buttons, progress, log, statistics),
  debug drawing of the network over the landscape, writing the landscape edit layer, creating the per-cell static meshes and actors, commandlet `HtsWorldGen` (headless).
- Data flow: OSM -> raw network -> cleaned network (data asset `UHtsRoadNetwork`, JSON export for diffing) -> profiles -> carved heights (edit layer) -> meshes per cell.
  Each arrow is a phase; every phase can run alone from the previous phase's saved result.
- Engine tools first (Geometry Script, GeometryCore, Landscape edit layers, Json / RapidJSON); our own C++ only where they cannot do it.

## 4. Phases (each ends with pictures in the editor and numbers against the oracle; a phase that fails its test is reported at once)
| Phase | Deliverable | Test (agreed now) |
|---|---|---|
| P1 | Plugin skeleton, settings asset, OSM Overpass JSON reader, geo-reference, raw network (nodes / ways -> edges split at shared nodes), class table, debug draw of the network over the landscape, statistics | counts match the Python raw network (ways, km per class); 5 spot overlays at the right place on the landscape; read time for the 104 MB file |
| P2 | Cleanup passes (N4): classes, overlaps, loops, stubs, islands, dual carriageways, junction clusters, level solving | network metrics vs Python build 33: roads, pads, km per class, free highway ends, zero-length / loop roads = 0, overlap pairs; diff view of both networks |
| P3 | Vertical design + landscape conform (edit layer) + spans | buried / floating blobs and deck audit equal or better than build 33 (445 / 19, 0 of 479); carve time |
| P4 | Meshes: strips, junction surfaces, ends, aprons, per-cell static meshes, collision | spot test set and 100-site gallery equal or better; QA shape audits; triangle budget |
| P5 | Structures, furniture, markings, materials | gallery of decks, tunnels, barriers, ends |
| P6 | Panel, overrides, inspector, region regenerate, headless commandlet, QA report | producer edits one junction and re-generates the region without touching the rest |
| P7 | Speed, hardening, documentation, retire the Python geometry | full regeneration from raw OSM + DEM in one click, timed |

## 5b. Issue register - every problem we hit, kept as a design rule AND an automated check (producer, 2026-10-20: "whatever issues we faced, keep in mind those")
Each phase's acceptance runs the checks of the rows that phase touches; a row that regresses blocks the phase. New problems the producer circles are added here first.
| # | What was seen | Root cause found | Rule in the plugin | Check (code) |
|---|---|---|---|---|
| I1 | Junction slabs, wedges, fans, notches, jagged / patched pads | hand-made fan polygons; arms trimmed far back; clusters; forks | junction surface = engine polygon union of the roads that run in + morphological close; no hand-made fans | pad shape audit: spikes, notches, slabs, holes, area per arm; overlap of pads |
| I2 | Square-cut bare road ends, half-disc caps | end not treated | every free end has a tip (lanes / tracks taper to a point) or a cap + barrier (highways); ends of zero-length neighbours do not suppress it | free-end audit: every free end has an end piece |
| I3 | Roads that go nowhere (dead-end tracks, lanes in fields) | OSM tracks end in fields; short dead lanes | dead-end removal by length / class; remaining dead ends taper; list for the environment phase (gate, field) | dead-end report |
| I4 | Buried / floating road parts | terrain and road disagree; carve planes; pads not carved | the ground under a road is made from the road (daylighting faces, flat verge, pad shelf, deck spans); one height solve shared by carve and mesh | mesh vs ground audit (buried / floating blobs by depth) |
| I5 | Highway cut in two, open highway ends, gaps between facing ends | overlap removal dropped link pieces; height conflicts; gate dropped pieces | main roads are never dropped, only regraded / bridged; loss book names every drop | free main end audit + gap report |
| I6 | Stair steps at tight bends, ragged cut faces, deep trenches | 2 m landscape grid under a 1:0.6 face; bend radius 1-2 m | face slopes the grid can show; bend opener for radius < ~9 m (legs apart); smooth carve | step audit on the carved heights; bend radius histogram |
| I7 | Multiple routes, roads on top of each other | 1:19 squeeze puts roads 40 m apart in real life 2 m apart | priority by class, nudge apart, stack as decks, merge dual carriageways | overlap pair count |
| I8 | Ground through bridge decks, decks on the road, stacked hairpin legs | carve before decks; legs 1-3 m apart in plan | decks cut the ground (span carve) last; piers never on another road | deck audit (ground above deck) |
| I9 | Height steps and diagonal seams at joints, lane lines cut at pad edges | independent end rows; pins late | one cross-section direction per joint; joints pinned to one height; seam rows exact | joint step audit |
| I10 | Pad paler / different from the road, material changes abruptly | vertex colours of the rim blended into the whole pad | pad colours from the arms' centre colours, edge tint only at the rim | colour continuity check at seams |
| I11 | Zero-length roads, 2 m loops at one pad, tiny connectors | repairs and merges leave pieces | tiny-piece sweep after every pass | tiny / loop road count = 0 |
| I12 | Floating fragments, islands | disconnected remnants | islands below a length are dropped | island report |
| I13 | Town centres: meshwork of lanes, 11-arm slabs | 1:19 squeeze | density thinning, arm limit per junction | arms histogram, road metres per cell |
| I14 | Pad, carve and height solve disagree | three separate calculations | one shared geometry description | pad vs ground audit |
| I15 | Slow builds, stale files, killed runs empty the output, editor shows the old build | scripts overwrite in place | atomic writes (temp then swap), content hash per cell, stamp (build id) shown in the editor | stamp check; cache invalidation test |
| I16 | Heavy editor: 10 M triangles, ray tracing budget, 30 GB when the whole map loads | one big load | per-cell static meshes, no ray tracing for road cells, region load tools | triangle / memory budget report |
| I17 | Nothing solid in a drivable lane (producer rule), clear lane | props on verges only | furniture placed on verges only, lane clearance check | clear-lane audit |
| I18 | Gaps and slits between road pieces, overlapping pads and strips, junction slabs 40 m wide | the network the mesher received is not a clean graph: micro roads of 1-3 m, class changes cut out of a highway, several road ends within a few metres with no junction record (286 of the 300 worst gaps lie next to a road shorter than 6 m); pads were built from arm stubs and cut with straight keep-out rectangles that do not follow a curved road | the mesher prepares the network first: duplicate roads dropped, road ends within 3.5 m become one node (node width capped), micro roads inside a tight node contracted, short connectors between two junctions collapsed, two-road nodes of one kind turned into one smooth through road (cubic Hermite bridge, no pad); pads are cut with the real strip footprints and reach every road within 0.9 m | audit (HtsRoadAudit): gaps, cracks, lips, overlaps, outline spikes, steep triangles, non-manifold / flipped triangles per map; healing bridges seams up to 0.8 m |
| I19 | A short road that stays inside two big pads is meshed on top of them | arm whose road runs past the junction node (228 arms) was cut back too little or not at all, its stub doubled back along the road | an arm whose node lies ahead along the road is cut back by that much more (signed distance in ComputeTrims) | inverted-arm count after preparation |
| I20 | Old cell actors survive a new import (duplicates stacked on each other) | World Partition actors outside the loaded region exist only as descriptors; iterating loaded actors missed them | the importer loads a reference to every actor of the folder, destroys them all, then spawns the new cells | import log: earlier cell actors removed vs spawned |
| I21 | Terrain teeth / beads / stair steps along every cut and fill, stair-shaped shadows on the road | cut / fill faces daylight against the natural ground: face slope = natural slope + 1.25 (51 deg), so faces are 55-70 deg; on a 2 m grid a face that steep is one or two vertices wide and an oblique road edge samples it as a chain of single steps; the shadow map shows each step | smoothing the face vertices (3 x 3 filter, `FHtsCarveOptions::SoftenPasses`) does not remove them; real fix = gentler faces (cap the face slope, wider scars) or retaining walls on steep natural slopes | step audit on the carved heights (open) |
| I22 | Carve and mesh disagree after the network changed | the carve ran on the old network and old junction records | one generator pass: prepare network, mesh once for the pad ground plans, carve, mesh again on the carved ground | buried / floating edge metres per run (0.10 % / 0.01 %) |
| I23 | Grey-white checkerboard patches on junction surfaces; geometry in the editor older than the generator output | the cell importer wrote new meshes over existing .uasset files but the saved files kept the previous content, so the render data had more sections than the static mesh had material slots (sections without a slot draw with the engine's default grid material) | the importer deletes the old asset file first, creates the mesh new, sets the slots with SetStaticMaterials, fixes every section's material index from the slot order and logs probe cells; `scratch/cell_slots_check.py` compares every asset with the generator manifest | slot check: 1040 of 1040 cells match (was 723) |
| I24 | Holes, bites and a missing wedge in junction surfaces; fill that leaks outside the pad (producer screenshots 2026-10-20) | the outline handed to the constrained triangulation had repeated points, zero-width spikes (the outline runs out and back along one line), points on edges and touching loops; with validation off the engine's fill leaked across a constraint it could not insert: 1 pad in 5 (934 of 4,851) would not pass the check below | outline cleaned before the triangulation (repeated points, spikes, loops split at a touching point, edges split at a point that lies on them); the triangulation is refused unless every outline edge is in it and the boundary of the filled triangles is exactly the outline (edges that occur an even number of times cancel); three tries (snapped + rounded, snapped, raw), ear clipping as the last resort | pad stats: retried / ear clipped (0 / 0 on the whole map); `HTS_PAD_NOCLEAN=1` shows the old failure rate |
| I25 | A lane or road ends squeezed at its junction: half the end row folded away, dark notch and lip at the seam | the station loop could leave a last segment of 2 cm (the step landed just short of the end); the tangent changes over no length, the fold guard (85 % of the radius of curvature) narrows the inner side to a few cm | a last piece shorter than half a step is taken up by the step before | end row width equals the cross-section width (J658 arm: 3.21 m -> 5.75 m); whole-map audit: cracks -63 %, lips -61 %, gaps -56 %, overlaps -50 %, non-manifold -77 %, flipped -85 % |
| I26 | Small bare lens between two lanes that meet at a pad | the pad polygon minus the strip footprints leaves ground enclosed by the pad and the two strips | holes of (pad union footprints) that lie against the pad outline and are smaller than 60 m2 are paved over (31 on the map); holes shared by several pads of a cluster are open (about 30 left, see audit kind `pocket`) | audit kind `pocket`: bare areas enclosed by road surface (0.3-400 m2) |

## 5. Status log
- 2026-10-20 10:30 Needs and survey written. Stage 1 of the earlier plan (junction outlines with Geometry Script) is in build 33 + GS in the editor and becomes part of P4.
- 2026-10-20 13:45 Network preparation (HtsNetworkOps: DropDuplicateRoads, RepairTopology, CollapseShortConnectors, MergeThroughNodes), pads cut with strip footprints, wedge fill between neighbouring arms, mesh audit + healing (HtsRoadAudit), importer purge of every earlier cell actor. Whole-map audit before / after: gaps 2,387 -> ~450, overlaps 31,889 m2 -> ~2,900 m2, flipped / non-manifold edges 568 / 428 -> ~330 / ~180 before healing. Commands: BuildMeshes -Audit -Heal -DumpNetwork=<file> (headless), Hts.WorldGen.BuildRoads (editor, now heals before the import).
- 2026-10-20 17:00 D20: network preparation incl. loose-end joining, generator pass (prepare -> mesh -> carve on the prepared network and the pad ground plans -> mesh -> heal), ground check (buried / floating metres), carve face softening option. Tasks: `Generate` (headless), `Hts.WorldGen.BuildRoads` (editor: generate + import, writes `Saved/HtsWorldGen/kumaon_carved_cpp.r16`; `Tools/kumaon/ue_replace_landscape.py` reads `Data/Generated/ue_landscape_args.json` {"r16": ...} to put it on the landscape).
- 2026-10-20 18:00 Anti-aliased carve (SuperSample x3, 2.5 s), pad tip rounding, hairpin fillets, dead-end spur removal, importer fix for stale cell assets (I23). Whole-map numbers after this pass: gaps ~390, overlaps ~2,450 m2, buried road edge 0.13 %, floating 0.01 %.
- 2026-10-20 19:30 Pad outline cleaning + checked triangulation (I24), no tiny last strip segment (I25), small pad holes paved over (I26), audit kind `pocket`, cell reader + `Hts.WorldGen.ImportCells <folder>` (import cells written by the headless generator without regenerating), dev build copy `D:/HimalayanTruckSim_UE/HtsDev` (builds and runs the generator while the editor stays open; `scratch/hdev_build.sh`, `hdev_cmd.sh`). Whole-map audit (before healing): cracks 371, lips 3,098, gaps 179, overlaps 520, non-manifold 21, flipped 16. Open: seams of pads and poor strips are T-junctions (12,256), road ends that lead nowhere (720 free ends: 235 can be joined, the rest need a turnaround or removal), stacked hairpin legs bury the lower road, hairpin tips.
