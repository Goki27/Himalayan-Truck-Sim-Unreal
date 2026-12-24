# Timeline tracker

The producer's order (31 Oct 14:3x): every task has a priority and a deadline. Every update ends with each task's status, its progress (0-100 %) and its deadline. The head keeps this file current. The progress figures are the head's estimates.

Big order: corridor roads → full map (Uttarakhand → Himachal → Ladakh → Nepal, 1:1) → rivers → ground/forest/villages → trailer.

Last update: Mon 16 Nov 16:30 (traffic P0 playtest gate: case 1 + followers fixed and tested; case 2 has no headless repro; case 3 open; build 67)

| # | Task | Owner | Priority | Progress | Deadline | Status |
|---|------|-------|----------|----------|----------|--------|
| 1 | look20-24 test runs + famous-spots tour | road | P0 | 100 % | Sun 1 Nov 12:30 | DONE 10:57: look24 (15 t24 sheets); corridor-only order |
| 2 | Main rebuild #53 (sky wet ground, gantry, test fix) | head | P0 | 100 % | Sat 31 Oct 15:20 | DONE 15:02 (Result: Succeeded) |
| 3 | Sky check: night headlights + wet ground not white | sky | P0 | 100 % | Sat 31 Oct 17:15 | DONE ~16:30: beam proven with the lamp check on every frame (road in beam 0.15 cd/m², a real 5 lux dipped beam gives ~0.13) |
| 4 | Producer review fixes: walls → real blocks with gaps, Majkhali hill wall out, fewer concrete walls, rock cut slopes, flat hairpin, brown road | road | P0 | 100 % | Sat 31 Oct 22:00 | DONE except hairpin-apex blocks + apex ground (moved to #27): walls removed, P2 valley blocks in, brown road fixed, hairpin grade K33c in look23 |
| 5 | Kosi arch: road joint + arch shape | road + bridge-builder | P0 | 100 % | Sun 1 Nov 12:30 | DONE: deck on the road (look25); stone look = #22; look23: seams 2 of 143 >2 cm (worst 8.4 cm), kit on the centreline; FOUND: the whole bridge kit stood 4 m sideways since look18 (G14n 7ad3e75cc fixes); earlier seam/C20 numbers measured the kit edge; look23 re-measures |
| 6 | Kakrighat gantry + all big boards on the route | env-gap | P1 | 100 % | Sat 31 Oct 20:00 | DONE: in game, same-place frame = visual review 38; open: drains in the rock face (env-gap) |
| 7 | Traffic: 20 of 76 hairpin stand-offs → 0 | traffic | P1 | 100 % | Sat 31 Oct 21:00 | DONE aad243c60: 74/76 through, 0 contacts; hairpin 0 covered by the entry rule (head decision) |
| 8 | Packaged 3-bridge drive | bridge-builder | P1 | 60 % | Sun 1 Nov 14:30 | waits for the truss gradient fix (#24) + road mirror + look22 |
| 9 | Kumaon trial (old map restored) | road | P1 | 100 % | Sat 31 Oct 21:00 | DONE 16:25: 126/126 repaired, -4.3 % memory, committed; full FurnCells repair (1353) after look22 |
| 10 | Visual review desk (numbered pictures + feedback) | visual-review | P0 | ongoing | every look run | 11 images posted |
| 11 | CORRIDOR ACCEPTED (roads + everything on and near the road) | all | P0 | 100 % | Sun 1 Nov 18:00 (was 12:00) | ACCEPTED 11:40 on look25 (8134c6f53): C20 216/216, roads 12086 traces 0 missed; open: 4 seams 2.2-8.4 cm, kit_no_collision 4, overlap 152.8 cm, Kosi abutment dark wedge |
| 12 | Region button: 4-tile test | road | P0 | 40 % | Sun 1 Nov 18:00 | R1-R2b in main |
| 13 | Full map roads: Uttarakhand | road + env-gap | P0 | 5 % | Fri 6 Nov (was Wed 4 Nov) | after 12 + 27 |
| 14 | Full map roads: Himachal, Ladakh, Nepal | road + env-gap | P1 | 0 % | Sun 8 Nov | sign data being collected |
| 15 | Rivers 1:1 (water, beds, bridges over them) | road | P1 | 95 % | Wed 11 Nov (passed) | in the real map since 24 Dec, flow fixed and filmed; open: four side roads near water, small streams at crossings, deep cuts (D-RIV5) |
| 16 | Ground: forest, villages, fields | road + env-gap | P1 | 5 % | Sun 15 Nov | ground colour only so far |
| 17 | Trailer | head | P1 | 0 % | Fri 20 Nov | after 16 |
| 18 | Bridge generator node cleanup (readable graphs) | bridge-builder | P2 | 90 % | Sun 1 Nov 10:00 (was Sat 21:00) | graph files change with the truss fix |
| 22 | Bridge stone finish: irregular courses + stains instead of a tile grid (image 12) | bridge-builder + env-gap | P1 | 0 % | Sun 1 Nov 14:00 | starts after the packaged drive |
| 23 | Light balance: overcast ground too bright vs the sky (0.37 vs ~0.06 linear), night ground lighter than the photo | sky | P1 | 88 % | Sun 1 Nov 18:00 | LIGHTING.md item 9 |
| 24 | Truss + Bailey bridges built level while the road climbs (Tandi +5 %: asphalt 3.6 m into the portals) | bridge-builder + road | P0 | 60 % | Sat 31 Oct 17:30 | kit fixed 248deb539 (5.0 m portal headroom); road mirrors it + look22 |
| 25 | Traffic: reverse through a junction onto a side road (forced hairpin-0 scene) | traffic | P2 | 0 % | Mon 2 Nov 18:00 | after the in-game corridor check |
| 29 | Traffic: vehicles beside the road, on parapets and slopes around the parked truck (producer 1 Nov) | traffic | P0 | 100 % | Sun 1 Nov 18:00 | DONE: 1a7a08dad (the traffic drove 4 m beside every corridor road: game frame used as level metres) + 2299f4db9 (a brush past the standing truck launched wrecks); Play 16:16 at start + RCC deck: 0 wrecks, every vehicle inside its edge (D-TRF1) |
| 31 | Roadside: no sign / post inside the ground or a cut face; delineators only on edges that drop away (producer 1 Nov, look27 at the start) | env-gap | P0 | 80 % | Sun 1 Nov 21:00 | D-RSIDE1 in code + tests (RoadsideCore 373 / 373); corridor A/B: terrain check 74,448 / 57,747 -> 0 / 0, audit 0 failed; OPEN: level rebuild in main (needs the editor lock) + before/after frames at the start |
| 30 | Cockpit view: the road over the bonnet, look into bends, head tilt (D-COCK1; producer 1 Nov "ETS / SnowRunner give a better idea of the road") | cockpit | P0 | 75 % | Sun 1 Nov 21:00 | core + pawn glue + tests green (VehicleCore 759/759, UiCore 201/201), research Docs/Research/COCKPIT_VIEW.md; waits for an editor build + the before/after cab frames (claude_temp/cockpit_view/cab_frames.ps1, editor lock) |
| 26 | Far-terrain horizon ring (no blue map edge at the Kosi gorge; 30 m DEM, 40 km) | road | P1 | 0 % | Sun 1 Nov 18:00 | region button R2g |
| 27 | Canopy-corrected DEM (SRTM reads tree tops: Majkhali box cuts, pale flat ridges); ETH canopy height 10 m CC BY 4.0 | road | P0 | 0 % | Tue 3 Nov 18:00 | starts Sun after #11; then R2i junction smoothing; includes the hairpin-apex ground (outer side 4 m above the road on 23 of 39) + apex blocks |
| 28 | Road edge: no brown vertical wall (D-EDGE1, K40: verge band + bank to the ground in the landscape's soil; producer 1 Nov "road too above the ground") + start spots on their lanes (D-START2) | head (road) | P0 | 95 % | Sun 1 Nov 17:00 | level look27 on build #64: raised edge 781 km -> 1.6 km, check 12086 traces 0 missed, decks 216 ok, seams as look25; tests 784/784 + 49,834/49,834 + UiCore 201/201; waits for the producer's drive (after traffic's Play check) |
| 19 | Steering lag fix (cab wheel 0.7 s behind) | head → physics | P0 | 90 % | Sun 1 Nov 18:00 (was Mon 2 Nov) | cab wheel fixed 9c2315086 (30 Oct); 1 Nov producer: "turning is not moving": a held key stopped at the comfort bend (55 m at 40 km/h) = D-STEER3 (held key widens to 0.35 g, 36 m), build #62; producer: "spins too fast, at speed too little" = D-STEER4 (steady hand 390 deg/s at the cab wheel, at speed straight to 0.35 g in 0.7 s), 754/754 tests, editor build #63; waits for the producer's drive |
| 20 | Optimization picks (Nanite→LODs, AO half) | perf | P2 | 0 % | Mon 2 Nov | head decides (standing yes) |
| 21 | People + animals (Mass AI) | traffic | P3 | 10 % | after the full map | research done |
| 32 | Traffic: P0 playtest gate (parked truck, downhill SUV, Backspace respawn) | traffic | P0 | 35 % | no date (P0, producer tests when ready) | case 1 + followers fixed, 573/573 green (827,111 checks), commit f35da36c4; case 2 does not reproduce headlessly, no code change; case 3 not started; build 67 for the producer's test |
