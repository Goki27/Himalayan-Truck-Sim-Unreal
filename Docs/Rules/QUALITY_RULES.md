# Quality rules: realism, performance, assets, shipping

## Real, not fake
- The world is real Kumaon at 1:1, horizontal and vertical. Real road widths: a narrow road stays narrow. Never propose compression or widening as a fix.
- Keep ALL roads of the data: repair a bad road, never delete it. Nothing solid in any drivable lane.
- Every real feature visible from the road belongs in scope (rivers, forests by species, terraces, houses, walls, power lines).
- Every number has a source or a measurement (primary sources first). No source = labelled design value, listed as a risk.
- Research before a new system: engine built-ins, GitHub, Fab, the producer's folders; say what was chosen and why.
- Props break by hit energy as in real life; fixed things (concrete, trees, boulders) never break.

## A model is "done" only when (producer, 7 Dec)
Say which of these are missing whenever a model is shown.
- Real size, standing on the ground.
- Solid or soft as in real life; nothing solid in a lane.
- Destruction decided: fixed (never breaks) or breakable (`Data/Destruct/props.json` entry + pre-cut pieces).
- Far versions (LOD) or Nanite; triangles and frame cost written down.
- Night and rain: its lamps and glass work, its surfaces go wet.
- No brand or fake text; licence in `CREDITS.md`.
- Seen and hit in the game, not only in Blender.

## Proof before "ready"
- Verify in numbers and in pictures, and look at every picture yourself.
- Anything that MOVES (water, traffic, wipers, smoke, animation) is checked moving: film it, measure its direction and speed against the real thing. Still pictures are no proof (producer, 24 Dec: the rivers were called finished from stills while the water ran sideways at 13 m/s). Tool: `claude_temp/r1to1/tmp/film.ps1` + `flowblk.py`.
- One thing is finished and double-checked before the next one starts (producer, 24 Dec).
- A visual result goes next to a real photo of the same thing (open licence, kept outside the project). Compare tool: `claude_temp/sky_p5/sidebyside.ps1`.
- Before handing a build to the producer, play it as a player does: start engine, release brake, cockpit view, drive, steer, horn, views, brake. Script: `claude_temp/scripts/player_journey.sh`. Targets: `REFERENCE_BENCHMARK.md`.
- Headlights are not final (they still look like a spotlight).

## Performance and the freeze (full text: `MASTER_DIRECTIVE_2026-10-28.md`, read it for any rendering or speed work)
- Feature freeze: do not invent new features. Fix, complete, optimise, plus what the producer asks for.
- Never switch off or lower Lumen, ray tracing, Virtual Shadow Maps, Nanite, MegaLights, shadows or upscaling to gain fps.
- Measure first (same scene, same camera), one change at a time, before/after frames; revert what looks worse. Record in `PERFORMANCE.md`.
- Never claim measured or tested unless it was.

## Assets and licences
- No pirated or cracked assets, ever. Paid packs only through the producer's Fab account.
- Never run an .exe or load a DLL from `D:\HimalayanTruckSim_UE\assets` (it once held trojans); open only model and texture files.
- Player-visible truck names are fictional; no real brand or logo in anything shipped or public. Never remove an author's watermark.
- Never edit a third-party pack in place. Credits in `CREDITS.md` (OSM, DEM, packs, AI use).
- Order of looking for an asset: project, the producer's folders, ask, then model it.
- New models (producer, 7 Dec): the producer has Leonardo (image and 3D). Give a prompt row in `HimalayanTruckSim 5.9/AssetDrop/LEONARDO_SHEET.md`, then check what arrives; model it yourself only if they say so.

## Shipping (policy: `SECURITY_POLICY.md`)
- Every test and debug feature is inside `#if !UE_BUILD_SHIPPING` or an editor-only module.
- The game has everything by default: no editor tool, console command or argument file needed to play.
- No player build unless asked; run `Tools/ship/ship_audit.sh` on every package.
