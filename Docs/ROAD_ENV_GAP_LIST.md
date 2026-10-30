# Road and environment accessories: gap list (Almora–Ranikhet corridor first)

30 Oct 2026, env-gap session. Compared against: ETS2 / ATS, SnowRunner, Alaskan Road Truckers, The Bus / OMSI, BeamNG, the Indian codes, and real photos.

**Research files** (in `claude_temp/env_gap/research/`):
- `inventory.md`: what we have.
- `standards.md`: IRC / MoRTH numbers with the clauses read, sources S1–S28.
- `games.md`: reference-game checklist, sources G-S1..S41.
- `photos.md`: real photos and frequency estimates, still being written; summarised in appendix R.

**Corridor facts:**
- 44.1 km long, 45 hairpins.
- Roads: NH 109 / NH 309A plus secondary roads.
- Villages: Kathpuriya, Kosi, Bisra, Lamtari, Simkukri, Sunaula, Kwerali, Baburkhol, and the Ranikhet cantonment ("army road").
- OSM marks almost nothing roadside: 0 street lamps, 1 bus stop, 2 fuel stations. Frequencies below therefore come from the codes and photos, not from OSM.

**Legend:**
- **Status:** HAVE / PARTIAL / MISSING. "→ KIT1" means built today in Blender as the env-gap batch 1 kit (`assets/env_gap/kit/`, 36 FBX). That kit is Tested (320 + 6 break checks green) but not imported and not in-game validated.
- **P1:** visible on every km of the corridor. **P2:** many times on the corridor, or in every village. **P3:** a few times, or later regions.
- **Effort:** S < 2 h, M ≈ half a day, L 1–2 days, XL more.
- **Source pipeline:** project asset → producer folders → free licensed source (licence named) → model in Blender. "Blender (own)" means we model it ourselves.
- **Placement:** every placement rule goes through road-real-scale before anything is placed. Lamps belong to sky-lighting.

## Summary

| Status | Count |
|---|---|
| HAVE (usable as is) | 5 |
| PARTIAL (exists but wrong size, wrong look or not placed) | 27 |
| MISSING | 78 (8 of them added from the real photos, #103–110) |
| **Total items** | **110** (35 of them P1) |
| Status column = state BEFORE today's builds. Now built (Tested, not in UE) | **68 items, 115 meshes** (see "Build status") |

(Counted from the table by script.)

### Top 15 P1 gaps
| # | Item | Was | Now |
|---|---|---|---|
| 1 | Valley-side parapet blocks at the SP:48 size: 0.45 × 0.60 m, 2–6 m blocks, 0.6–1.0 m gaps. Plain stone, black/white and yellow/black versions | PARTIAL: the generator builds 0.78–0.98 m tall blocks and uses a 1 m BRO block mesh | KIT1 L2/L3/L4 + BW + YB |
| 2 | Kilometre stones to IRC:8 (350 × 250, 660 tall; 5th km 1075 tall; ODR flat 485) with lettering | PARTIAL: ours are 0.55 × 0.18 × 0.98 m with no letters | KIT1 (5 types); lettering still open |
| 3 | Cautionary signs on 600 mm triangles, 2.0 m to the lower edge, banded GI post: hairpin L/R, curve L/R, series of bends, narrow road, steep descent, falling rocks | MISSING: we only have green direction boards | KIT1 (8 + blank) |
| 4 | Chevron boards on every hairpin and sharp curve (IRC:67 Table 15.3: 15 m spacing at R50) | MISSING | KIT1 L/R |
| 5 | Delineators / roadway indicators: 1.0 m steel, 0.9 m concrete, parapet-top stub. IRC:79: 6 m spacing at R30, 50–70 m on straights | MISSING | KIT1 (3) |
| 6 | Cross-drainage every 100–125 m (SP:48: 8–10 per km): scuppers, NP4 1200 pipe culverts with striped headwalls | MISSING | KIT1 D1200 headwall; scupper still open |
| 7 | Hill-side drain, 60 × 60 cm, stone-lined, along most of the cut length | MISSING | KIT1 L4; the cross-section must leave room (road-real-scale) |
| 8 | Road markings to IRC:35: edge lines 100 mm; centre 3 + 6 m; no-overtaking double lines on curves; studs every 6 m on curves | PARTIAL: centre line only, 0.6 m off on SH | — |
| 9 | Electric poles: PSC 8 / 9 m and old rail poles, LT/11 kV wires with sag, double-pole transformers, black/white bands to 1.25 m | MISSING | — |
| 10 | Roadside shrines: small masonry temple with a bell, red/white flags and a trident, at hairpins and springs | MISSING (only big landmark temples) | — |
| 11 | Village roadside strip: chai stall, dhaba (tin roof, tarp, plastic chairs, bench), kirana shutter shop, puncture shop | PARTIAL: 7 plains-style meshes | — |
| 12 | Kumaoni stone-and-slate houses facing the road | PARTIAL: plains / village houses only | — |
| 13 | Retaining walls with weep holes on the valley side; breast walls 1.5 m with weep holes; fresh rock-cut faces | PARTIAL: the generator has breast walls only, no weep holes and no valley retaining walls | — |
| 14 | Road wear: tar patches, potholes, broken edges, gravel / earth shoulder, pine-needle mats, oil stains | PARTIAL: textures only, no decals | — |
| 15 | Vegetation edge: chir pine and banj oak (true species), lantana / shrub strip on the verge, ferns and moss on cut faces | PARTIAL: deodar, hemlock, stand-in pine | — |

Next P1-adjacent items, ranked just after the top 15:
- W-beam on NH curves of R ≤ 450 m, plus 20 m each side. **Done in KIT1.**
- Mandatory signs: horn, no overtaking. **Done in KIT1.**
- Painted tree trunks.
- Speed breakers in villages.

## The list

| # | Category | Item | Status | Where (game / standard / photo) | Real dimensions (source) | Corridor frequency | P | How to get | Effort |
|---|---|---|---|---|---|---|---|---|---|
| 1 | Stones | Km stone NH / SH / MDR (half-round dome) | PARTIAL → KIT1 | ETS2/ATS km markers (K); IRC:8 | 350×250 body, 370×270 plinth, 660 above road; dome yellow NH, green SH, white MDR (IRC:8 pl.1, S4) | 1 per km, left side from the start station: ~44 | P1 | Blender (own), done | S (done) |
| 2 | Stones | Km stone 5th km | PARTIAL → KIT1 | IRC:8 | 500×250, 1075 (pl.2) | every 5th km: ~9 | P1 | Blender, done | S |
| 3 | Stones | Km stone ODR / village (flat top) | PARTIAL → KIT1 | IRC:8 | 350×180, 485 (pl.3) | link roads at junctions | P2 | Blender, done | S |
| 4 | Stones | Lettering on km stones (place, NH 109, km), script cycle | MISSING | IRC:8 cl.5–7 | text 80 / 100 / 130 mm, margins 50 / 75 | every stone | P1 | sign-kit glyphs and Hindi words, placed per instance (like station boards) | M |
| 5 | Stones | 200 m stone | PARTIAL → KIT1 | IRC:26 | slab ≥50 (100) mm thick; outline is a design value (0.30 × 0.55) | 4 per km: ~176 | P1 | Blender, done; numerals by the placer | S |
| 6 | Stones | Boundary stone "RB" | MISSING → KIT1 | IRC:25 | 150 sq × 300 above ground | dozens, not noticed | P3 | Blender, done | S |
| 7 | Stones | Guard / edge stones, whitewashed | HAVE (box) | SP:48 9.4.3 | ~0.3 m above the road | where there is no parapet | P2 | rebuild with the detail pass | S |
| 8 | Signs | Direction / town / route boards (Hindi + English) | HAVE | ETS2 nav-sign templates; IRC:67 | in the sign kit | junctions: Kosi, Kathpuria, Ranikhet | P1 | project (sign stage); re-plan on the 1:1 corridor | M (re-run) |
| 9 | Signs | Warning: hairpin L/R | MISSING → KIT1 | IRC:67 Fig 15.03/04; ETS2 warning signs | 600 triangle, 45 border, lower edge 2.0–2.5 m, 0.6–3 m out, 45 m ahead (≤50 km/h) | 2 per hairpin: ~90 | P1 | Blender, done | S |
| 10 | Signs | Warning: curve L/R, series of bends | MISSING → KIT1 | Fig 15.01/02, 15.07 | same | every curve with R ≤ 450 (SP:73): ~100+ | P1 | Blender, done | S |
| 11 | Signs | Warning: narrow road / narrow bridge | MISSING → KIT1 (road) | Fig 15.23 / 15.25 | same | Kosi bridges, narrow links | P2 | Blender (bridge variant missing) | S |
| 12 | Signs | Warning: steep descent / ascent | MISSING → KIT1 (descent) | Fig 15.26/27 | same | long grades | P2 | Blender (ascent variant missing) | S |
| 13 | Signs | Warning: falling rocks | MISSING → KIT1 | Fig 15.65 | same | slide-prone cuts | P2 | Blender, done | S |
| 14 | Signs | Warning: men at work, loose gravel, slippery road, speed breaker, school, cattle | MISSING | Fig 15.42 / 15.53 / 15.54; ETS2 roadworks layer | same | works zones, villages | P2 | Blender (more pictograms) | M |
| 15 | Signs | Mandatory: compulsory horn, overtaking prohibited | MISSING → KIT1 | Fig 14.57 / 14.23; SP:48 16.8.2.1 (both sides of sharp curves) | 600 circle, 50 border | at sharp curves / hairpins: ~90 | P1 | Blender, done | S |
| 16 | Signs | Mandatory: speed limit (20 / 30 / 40), no entry, no parking, heavy vehicles prohibited, height limit | MISSING | Fig 14.x; ETS2 regulatory | 600 circle | town entries, cantonment | P2 | Blender + digits from the sign kit | M |
| 17 | Signs | Chevron boards L/R | MISSING → KIT1 | IRC:67 15.63, Table 15.3; ETS2/ATS chevrons | plate 450 × 600 (design, not in the code text); spacing 15 m at R50, 20 m at R100 | ~5 per hairpin + sharp curves: ~300 | P1 | Blender, done | S |
| 18 | Signs | Object hazard markers L/R (culvert ends, poles) | MISSING → KIT1 | IRC:79 cl.5; IRC:67 15.76–78 | 300 × 900 (design), 45° stripes | every culvert end, rock: ~200 | P2 | Blender, done | S |
| 19 | Signs | Sign post GI, 250 mm black/white bands | MISSING → KIT1 | IRC:67 cl.8.2, 7.1 | 65 NB pipe (mem), lowest band black | every sign | P1 | Blender, done | S |
| 20 | Signs | BRO / PWD slogan boards ("Be gentle on my curves") | MISSING | photos; ETS2 India mods; Sketchfab CC BY base meshes (hotfrost) | yellow board on 2 posts, ~1.2 × 0.8 (photo, to be read) | BRO roads; a few on NH 109 (PWD/NH) | P2 | Blender (own text in English + Hindi, no real logo) | M |
| 21 | Signs | Village name boards, "Welcome to Ranikhet / Cantonment Board" arch, district boundary | PARTIAL (town signs exist) | ATS welcome signs; photos | — | 10 villages + 2 towns | P2 | sign stage + arch mesh | M |
| 22 | Signs | Painted signs on rock faces / walls (chevrons, slogans) | MISSING | none of the games; photos | — | hairpins on cut faces | P2 | decals (UE), own textures | M |
| 23 | Signs | Hoardings and painted wall ads (generic, no brands) | MISSING | ATS/ETS2 billboards | — | bazaars, village walls | P3 | own textures; no real brands | M |
| 24 | Signs | Sign wear: faded, bent, stickers, rust | MISSING | ATS/BeamNG | — | a share of all signs | P2 | material variants (vertex colour + mask) | M |
| 25 | Markings | Centre line 3 + 6 m, 100/150 wide; warning 6 + 3 | PARTIAL (centre on the road material) | IRC:35 4.6.1; all games | as stated | NH 109 2-lane parts (none under 5.5 m wide) | P1 | road material (road-real-scale / road look) | M |
| 26 | Markings | Edge lines 100 mm, 150 mm in from the edge | MISSING | IRC:35 4.5.2 | — | all marked roads | P1 | road material | S |
| 27 | Markings | No-overtaking double lines on curves, ladder hatch at hairpin apex | MISSING | IRC:35 4.3.2–4.3.3 | ≥600 apart, 200 diagonals every 4 m | all sharp curves | P1 | road material / decal | M |
| 28 | Markings | Road studs (cat's eyes) W / R / Y | MISSING | IRC:35 5.4; SP:73 Table 9.1 | 6 m on curves R ≤ 450, 18 m normal | NH curves | P2 | Blender (tiny mesh) + instancing | S |
| 29 | Markings | Transverse bar / rumble markings, SLOW, STOP, zebra | MISSING | IRC:35 11.2, IRC:99 | 6 bars 300 wide, 600 apart; zebra 2–4 m | before hairpins (black spots), schools | P2 | decals | S |
| 30 | Markings | Worn / faded / patched markings | MISSING | BeamNG decal roads | — | everywhere | P2 | road material masks | M |
| 31 | Barriers | Dry-stone parapet blocks (0.45 × 0.60, gaps) | PARTIAL → KIT1 | SP:48 9.4.1; ETS2 railing slots | 0.45 thick, 0.60 high, 2–6 m, gaps 0.6–1.0 | most of the valley side: ~20–30 km of 44 (photos to confirm) | P1 | KIT1 + generator size fix (road-real-scale) | M |
| 32 | Barriers | Painted parapets (black/white, yellow/black) | PARTIAL → KIT1 | IRC:35 14.3.5; BRO practice; photos | 500 mm vertical stripes | a share of parapets | P1 | KIT1 | S |
| 33 | Barriers | W-beam crash barrier, posts 2 m, end piece | PARTIAL (procedural in the generator) → KIT1 | IRC:119 4.6; SP:73 9.7.1; ETS2 guardrails | 3 mm rail, 75×150×5 posts, 700 high, min 50 m, curves R ≤ 450 + 20 m | NH 109 widened stretches | P1 | KIT1; owned CC BY "Guard Rail" (Evan Hiltz) as reference only | S (done) |
| 34 | Barriers | Concrete crash barrier (valley side, SP:73 9.7.6b), New Jersey 900/450/175 | PARTIAL (toll jersey L2, generator concrete) | SP:73; IRC:5 | 0.9 high, precast ≤6 m | new NH works | P2 | Blender (L3, L6 + end ramp) | S |
| 35 | Barriers | Bridge railing / parapet ≥1.1 m | HAVE (box, generator) | IRC:5 109.7 | ≥1.1 m | Kosi bridges | P2 | upgrade with the detail pass | M |
| 36 | Barriers | Pipe / angle-iron railings, RCC posts with pipes | MISSING | SP:48 9.4.2 | — | narrow spots, town edges | P2 | Blender | S |
| 37 | Barriers | Kerbs (barrier 150 / mountable 100), footpaths in bazaars | MISSING | SP:73 9.8 | 150 kerb, 300–500 blocks | Almora / Ranikhet bazaars, Kosi | P2 | Blender + road edge profile | M |
| 38 | Barriers | Road-closed / temporary barriers (drums, painted stones, rope) | PARTIAL (generator end barriers, toll drum) | ETS2 roadworks; photos | — | slide zones, check posts | P2 | owned Dekogon / Simple Street Props (Fab Std) | S |
| 39 | Barriers | Barbed-wire / farm fences, bamboo fences | MISSING | ETS2/ATS fences | — | fields, cantonment | P2 | Blender | S |
| 40 | Walls | Retaining wall, valley side (dry rubble ≤4 m, banded 4–8 m), weep holes 150×100 at 1 m | PARTIAL (generator: breast walls only) | SP:48 9.2 | top 0.6, batter 1:3–1:4, base 0.4H + 0.3 | every fill section | P1 | generator stage + stone material with weep holes (road-real-scale) | L |
| 41 | Walls | Breast wall, hill side, 1.5 m, weep holes, 0.3 filter | PARTIAL (generator, no weep holes) | SP:48 9.3.4 | 1.5 (1.5–3) m, batter 1:3 | high cuts | P1 | generator + KIT weep-hole decal or mesh | M |
| 42 | Walls | Gabion walls 2×1×1 boxes | MISSING | SP:48 9.3.3; MoRTH 2500 (snippet); SnowRunner | box 2×1×1, mesh 100×120, wire 2.7 mm | every slide repair | P2 | Blender (mesh via alpha card) | M |
| 43 | Walls | Rock-cut faces with drill marks, shotcrete patches | MISSING | ETS2 Balkans (K); photos | — | widened NH cuts | P2 | landscape material + rock meshes | L |
| 44 | Walls | Rockfall netting draped on cuts | MISSING | ETS2 Alps / ATS Colorado (K) | — | a few cuts (photos) | P3 | Blender (mesh card + anchors) | M |
| 45 | Walls | Dry-stone terrace walls (fields) | MISSING | photos | 0.5–2 m | every village slope | P2 | PCG / generator + stone mesh | L |
| 46 | Drainage | Hill-side drain, 60 × 60, stone / cement | MISSING → KIT1 | SP:48 8.4.2.2; ETS2 ditches | 0.6 × 0.6, 1:20–1:25 | hill side of most cut length | P1 | KIT1; carve room in the cross-section | M |
| 47 | Drainage | Saucer / V cement drain (town) | MISSING | SP:48 8.4.2.1 | — | bazaars | P2 | Blender | S |
| 48 | Drainage | Scupper (slab-top cross drain) | MISSING | SP:48 8.10.5.12 | ~1 m abutments, 0.5–0.6 gap, slab | 8–10 per km with culverts: ~350–440 on 44 km | P1 | Blender | S |
| 49 | Drainage | Pipe culvert NP4 1200, headwall, apron, striped parapet, number panel | MISSING → KIT1 | SP:73 7.7; IRC:35 14.3.1 | ≥1200 dia, cushion ≥600 | 5–6 per km (SP:48) | P1 | KIT1 (inlet side + catch pit missing) | S |
| 50 | Drainage | Catch pit / inlet chamber on the hill side | MISSING | SP:48 8.4 | — | at every culvert | P1 | Blender | S |
| 51 | Drainage | Catch-water drain above the cut, stepped chutes | MISSING | SP:48 8.5, 8.6 | trapezoidal, stone | some cuts | P3 | Blender | S |
| 52 | Drainage | Causeway / Irish bridge, ford | MISSING | SP:48 8.10.4; SnowRunner fords | flush 12 m example; guard posts 0.3 dia | nala crossings: few on the corridor | P2 | Blender + generator | M |
| 53 | Drainage | Town drain covers / gullies | MISSING | The Bus / OMSI | — | bazaars | P3 | Blender | S |
| 54 | Lighting | Street lamps on PCC poles (town), solar street lights (villages) | MISSING (J-01) | ETS2 repeat models; photos | octagonal 7–9 m (vendor); LED on poles (mem) | Almora / Ranikhet bazaars, some villages (OSM: 0) | P2 | **sky-lighting owns lamps**; we model the fixtures if they ask | M |
| 55 | Lighting | Shop / dhaba tube lights, bulbs, temple string lights | MISSING | BeamNG; photos | — | every stall | P2 | Blender fixtures + emissive | S |
| 56 | Utilities | PSC electric pole 8 m (LT) / 9 m (11 kV), cross-arms, insulators | MISSING | ETS2 power lines (K); PSC rate lists (S25) | 8 m 140/200 kg, 9 m; spans ~60 m; planted 1.8 m; bands to 1.25 m (IRC:35 14.3.2) | along most village stretches: ~15 per km there | P1 | Blender | M |
| 57 | Utilities | Rail-section / steel tubular poles (old hill-town poles) | MISSING | photos; mem | ~8–9 m | Almora, Ranikhet | P2 | Blender | S |
| 58 | Utilities | Wires with sag (LT 4-wire, 11 kV 3-wire), service drops to houses | MISSING | ETS2 curve items | catenary | with the poles | P1 | runtime cable mesh between pole sockets (generator) | M |
| 59 | Utilities | Double-pole transformer structure, fuse box, earthing | MISSING | photos; REC std (not read) | 2 poles ~3 m apart, platform 3.5–4.5 m (mem) | ~1 per village | P2 | Blender | M |
| 60 | Utilities | Mobile towers (ground-based lattice on ridges, rooftop poles) | MISSING | ETS2 telecom towers (K) | 30–40 m lattice (mem) | a few on visible ridges | P2 | Blender | M |
| 61 | Utilities | Water pipes along the road edge (black HDPE, GI on supports) | MISSING | SnowRunner pipes; photos | 25–90 mm | many stretches | P2 | spline mesh (cheap) | S |
| 62 | Utilities | Overhead water tanks (Sintex-style black tanks, no brand) on houses | MISSING | ATS water towers (K); photos | 500–1000 L | every house | P2 | Blender | S |
| 63 | Utilities | Telephone / fibre poles, junction boxes | MISSING | photos | — | some | P3 | Blender | S |
| 64 | Traffic ctrl | Police / forest check post (boom, hut, drums, rope) | PARTIAL (owned PoleBarrier Fab Std, toll boom) | ATS/ETS2 checkpoints; photos | — | cantonment gate(s), district checks | P2 | owned PoleBarrier + Blender hut | M |
| 65 | Traffic ctrl | Speed breakers (IRC:99 circular, 100 mm rise), painted | PARTIAL (toll hump W4; Simple Street Props owned) | IRC:99 Table 3.1; ETS2/BeamNG | chord 3.0 m (20 km/h) … 9.5 m (50); legacy 3.7 m | every village / school | P1 | Blender (3.7 m legacy + 3.0 m), markings | S |
| 66 | Traffic ctrl | Rumble strips (20–30 mm, 1 m c/c, 6 per set) | PARTIAL (toll) | IRC:99 2.3.3.3 | — | before black-spot hairpins | P2 | toll kit piece re-used | S |
| 67 | Traffic ctrl | Traffic police box / umbrella stand, rope + drums at bazaars | MISSING | photos | — | Almora, Ranikhet | P3 | Blender | S |
| 68 | Services | Fuel station (hill canopy) | HAVE | ETS2/ATS/AR | own kit | 2 on the corridor (OSM) | P2 | project | — |
| 69 | Services | Dhaba with parking (tin roof, tarp, charpai, plastic chairs, tandoor smoke) | MISSING | Truck Masters India; ETS2 truck stops | — | 3–6 on the corridor (photos) | P1 | Blender kit (pieces) | L |
| 70 | Services | Chai stall / kiosk / paan / recharge booth | PARTIAL (TeaStall_A, TinShed_A) | The Bus kiosks; photos | — | every village | P1 | Blender (Kumaon version) | M |
| 71 | Services | Puncture / tyre / mechanic shop (painted tyre sign, tyre stack, compressor) | MISSING | ETS2/ATS service; SnowRunner garages | — | 2–4 on the corridor | P2 | Blender + owned IndustrialPropsPack tyres | M |
| 72 | Services | Fruit / vegetable stalls (apple, orange, malta crates) | MISSING | photos | — | seasonal, villages | P2 | Blender | S |
| 73 | Services | Brake-cooling water point (hose from a spring) | MISSING | none of the games | — | a few on long descents | P2 | Blender + water FX | S |
| 74 | Services | View-point lay-by with parapet + bench | MISSING | ATS rest areas; SP:48 15.2 | — | 2–4 (Ranikhet ridge) | P2 | road geometry (road-real-scale) + KIT pieces | M |
| 75 | Services | Taxi / jeep stand, parked Max / Bolero-type jeeps (no brands) | MISSING | ETS2 hookups | — | Kosi, Ranikhet, Almora | P2 | traffic vehicles as parked props (traffic-narrow) | S |
| 76 | Services | Passing places (single-lane links) | MISSING | SP:48 / IRC:52 6.11 | 3.75 × 30 / 20 m, 2–3 per km | links under 5.5 m | P2 | **road-real-scale** (geometry) | — |
| 77 | Shelters | Bus shelter (yatri pratikshalaya), painted, MLA board, bench | MISSING | The Bus / OMSI; IRC:80; producer folder models have **no licence** | bay 15 m per bus; shelter ≥0.25 back | ~1 per village: ~10 | P2 | Blender (own) | M |
| 78 | Shelters | Tin waiting sheds, tree platforms (chabutra) with a bench | MISSING | photos | — | junctions | P2 | Blender | S |
| 79 | Shelters | Benches, dustbins ("use me", Swachh-style without logo) | PARTIAL (station bench, bin) | The Bus | — | towns, viewpoints | P3 | station kit pieces | S |
| 80 | Buildings | Kumaoni stone-and-slate houses, carved wood (likhai) | PARTIAL (plains houses) | photos | 2 floors, slate roof | every village along the road | P1 | Blender kit (L, but the biggest look win) | XL |
| 81 | Buildings | RCC house with flat roof, rebar stubs, water tank (very common) | PARTIAL (House_Plains_A) | photos; SnowRunner derelicts | — | every village | P1 | Blender | L |
| 82 | Buildings | Half-built RCC frames with rebar | MISSING | photos | — | common | P2 | Blender | M |
| 83 | Buildings | Bazaar row: shutter shops with upper floors (Almora, Ranikhet, Kosi) | PARTIAL (Shop_A, Kirana) | ETS2 building rows | — | towns | P2 | Blender kit | L |
| 84 | Buildings | Cantonment items (Ranikhet): stone boundary walls, whitewashed stones, army boards, gate | MISSING | photos | — | Ranikhet end | P2 | Blender + sign kit | M |
| 85 | Buildings | Cowshed (goth), hay stacks on trees | MISSING | photos | — | villages | P3 | Blender | S |
| 86 | Religious | Small roadside shrine (masonry, bell, trident, red / white flags, coins) | MISSING | BeamNG / FH shrines (K); photos | ~1 × 1 × 1.5 m (photo, to be read) | ~1 per 2–5 km + at springs | P1 | Blender | M |
| 87 | Religious | Village temple near the road, temple gate arch over the road | PARTIAL (big temple kit) | photos | — | a few | P2 | Blender | L |
| 88 | Religious | Red / saffron flags on poles, bells strung (Golu Devta style) | MISSING | photos | — | at shrines | P2 | Blender + cloth | S |
| 89 | Religious | Prayer flags | MISSING | photos (sparse in Kumaon) | — | few on this corridor | P3 | Blender (card strings) | S |
| 90 | Religious | Memorial stones / accident markers | MISSING | none of the games | — | a few at bends | P3 | Blender | S |
| 91 | Water | Naula / dhara (stone spring, spout, steps) | MISSING | photos (Kumaon-specific) | — | a few by the road | P2 | Blender | M |
| 92 | Water | Public water tap / standpost with a concrete platform | MISSING | photos | — | villages | P2 | Blender | S |
| 93 | Hazards | Landslide debris zone (mud, boulders, broken tar, half-lane) | PARTIAL (rocks RK_) | SnowRunner rockslides; ETS2 random events | — | several slide-prone spots | P2 | rocks + debris meshes + event (P2, feature freeze: assets only) | L |
| 94 | Hazards | Gravel / sand / stone heaps on the shoulder | MISSING | SnowRunner / ETS2 material heaps | — | very common | P2 | Blender (cheap) | S |
| 95 | Hazards | Fallen pine, broken branches | MISSING | Alaskan Road Truckers | — | after storms | P3 | trees as props | S |
| 96 | Works | Construction zone: men-at-work signs, drums, cones, tar boiler, JCB, roller, labour tents | PARTIAL (Dekogon owned Fab Std, road roller vehicle) | ETS2 random road events | IRC:67: "Men at work" 200 m before, "end" 200 m after | 1–2 active zones | P2 | owned Dekogon + Simple Street Props + Blender tar boiler | M |
| 97 | Bridges | RCC slab bridges, Kosi river bridges, Bailey bridge | HAVE (generator) / Bailey MISSING | ETS2 bridges; IRC:5 | Bailey panel 3.048 × 1.448 | Kosi crossings | P2 / P3 | project / Blender Bailey | L |
| 98 | Bridges | Jhula pul (wire-rope footbridge) | MISSING | none of the games | — | river crossings off-road | P3 | Blender | M |
| 99 | Vegetation | Chir pine (true species), banj oak, rhododendron (buransh) | PARTIAL | photos | — | the whole corridor | P1 | trees session; licensed scans only | L |
| 100 | Vegetation | Verge strip: lantana / bushes, dry grass, ferns and moss on cuts | PARTIAL (grass types) | ETS2 vegetation bands | — | the whole corridor | P1 | grass types + PCG | M |
| 101 | Vegetation | Painted tree trunks (white to 1.25 m with a black band; red/white) | MISSING | IRC:35 14.3.3; photos | white to 1.25 m, 300 mm black band | near curves, cantonment | P1 | tree material variant (cheap) | S |
| 102 | Wear | Decals: tar patches, potholes, cracks, broken edges, oil stains, skid marks, pine-needle mats, litter, puddles | PARTIAL (damaged-road textures) | BeamNG decal roads; ETS2 condition | — | everywhere | P1 | UE decals from our own / CC0 textures | L |

**Not in this list** (owned by other sessions, linked only):
- Animals and people: cows, goats, dogs, monkeys and langurs, walkers. Assets need rigs and animation. That is traffic-narrow's scope and is subject to the feature freeze.
- Parked vehicles: these go to traffic-narrow.
- Streetlight placement: sky-lighting.
- Passing places and the road cross-section: road-real-scale.
- Far peaks: owned by the sky / terrain sessions.

## What KIT1 contains (built 30 Oct)

**Location.** `D:\HimalayanTruckSim_UE\assets\env_gap\`:
- `make_env_gap_kit.py`: the builder, on the project's `hts_infra` library.
- `check_env_gap_kit.py` and `run_tests.sh`: 320 checks.
- `break_env_gap_kit.py`: 6 break checks.
- `kit/`: 36 FBX files plus `roadside_kit_manifest.json`, which carries the layout numbers for a placer.

**Contents:**
- km stones NH / SH / MDR / NH 5th / ODR
- 200 m stone and boundary stone
- delineators: steel, concrete and parapet-top
- the banded sign post
- 9 warning triangles (blank plus 8 pictograms) and 3 mandatory circles
- chevrons L/R and hazard markers L/R
- parapets L2 / L3 / L4, plus BW and YB versions
- W-beam L4 and its end piece
- the 60 × 60 drain
- the NP4 1200 culvert headwall

**Claims:**

| Claim | State |
|---|---|
| Sizes, against 24 IRC-sourced specs | Tested |
| Pictograms inside the field | Tested |
| Paint rules | Tested |
| Collision present | Tested |
| FBX written | Tested |
| Visual look | **Not tested**: no viewport or render allowed during the performance run |
| UE import, Nanite, in-game | **Not tested**: needs a private copy, then the head |

## Build status (30 Oct, batches 1–3)

**Folder:** `D:\HimalayanTruckSim_UE\assets\env_gap\road_accessories\`. It holds 116 FBX (115 pieces plus 1 glass companion), 86,785 source triangles in total, and `roadside_kit_manifest.json` (sizes, layout rules, wire sockets).

**Category folders:** barriers 10, bridges 1, buildings 3, delineators 3, drainage 6, hazards 2, lights 2, parapets 5, props 4, road_works 2, roadside_shops 6, shelters 5, shrines 6, signs 35, stones 7, traffic_calming 5, utilities 9, walls 3, water 2.

**Tests:**

| Suite | Result |
|---|---|
| `run_tests.sh` | 924 passed, 0 failed |
| `check_km_lettering.py` | 52 passed, 0 failed |
| `break_env_gap_kit.py` | 6 passed, 0 failed |

Each suite was red first, then fixed. Bugs the tests caught:
- the curve and falling-rocks pictograms crossed the red border
- the delineator anchor stuck out of the ground
- km lettering crossed the IRC:8 margins by 2–4 mm
- humps came out short
- the charpai was over size
- gabion stones and its top wire row sat outside the crate
- the builder would have generated textures into the main tree if the shared set was missing
- Blender returned exit 0 on an import crash

**State:**

| Check | Status |
|---|---|
| Sizes, collision, FBX export | Tested |
| Visual check | Not tested: no renders during the perf run |
| UE import | **Tested in the private copy HtsDevInfra** (30 Oct, after the all-clear): 116 of 116 imported (`-Task=InfraMaterials` + `-Task=ImportAssets` kind fbxkit into `/Game/HimalayanTruckSim/Roads/Accessories`). `check_ue_import.ps1`: **696 of 696** checks (size within 1 cm of Blender, collision = UCX boxes, Nanite on / off for glass, vertex colour present). Main untouched. Gotcha: run Git Bash with `MSYS_NO_PATHCONV=1`, otherwise `/Game/...` becomes a Windows path. |
| In-engine frames | **Done in the private copy**: 64 frames plus a report in `claude_temp/env_gap/frames/`, made by `assets/env_gap/ue_frames.py` (editor Python, SceneCapture, show-only actors per chunk). Every piece stands beside a 1.8 m figure, 19 category overviews include the Kraz 250 truck, and `group_roadside.png` is the comparison scene against `refs/wm_sarna_garden_road_ranikhet.jpg` (CC BY-SA 3.0, Mrneutrino). |
| Fixed after looking | Kumaoni house balcony (it was a ground-to-roof fence); memorial plaque size; whitewashed parapet `_WW` added, because the photo shows plastered, whitewashed blocks with a dark foot. Kit now 944 / 944, UE import 708 / 708 (118 meshes). |
| In-game | Not tested (no placement on the corridor yet) |

**68 of the 102 items now have a mesh.** Some have only one variant.

| Gap # | Pieces (`SM_HTS_Rd_…`) |
|---|---|
| 1–3, 5, 6 | KmStone_NH / SH / MDR / NH_5th / ODR, HmStone, BoundaryStone |
| 4 | lettered km stones per row of a stone list (`build_km_set`); the list must come from road-real-scale |
| 9–16 | SignW_ (16 pictograms + blank); SignM_ Horn, NoOvertake, Speed20/30/40, NoEntry, NoParking, NoTrucks, Height4p5, blank; SignPost_H2p6 |
| 17–19 | Chevron L/R, HazardMarker L/R |
| 20 | SafetyBoard 1–3 (our own wording, no organisation name) |
| 28 | RoadStud W / R / Y |
| 31–34, 36–39 | Parapet L2/L3/L4/BW/YB, WBeam_L4 + End, ConcBarrier_L3/L6/End, PipeRailing_L3, Kerb_L0p5 (+Black), Fence_Barbed / Bamboo |
| 40–42 | RetainingWall_L3_H2 (weep holes), BreastWall_L3_H1p5, Gabion_2x1x1. These are wall sections for hand use; the generator still builds the long walls |
| 46–50, 52 | Drain_L4, SaucerDrain_L4, Scupper_Outlet, Culvert_Head_D1200, CatchPit, CausewayPost |
| 55 | Lamp_TubeLight, Lamp_Bulb (fixtures only; sky-lighting owns lighting) |
| 56–62 | Pole_PSC8_LT, Pole_PSC9_11kV, Pole_Rail9, Pole_Stay, Wire_LT_Span40, Transformer_DP, MobileTower_30, WaterPipe_L6, WaterTank_1000L |
| 64, 65 | CheckPost_Hut (boom: re-use the toll boom or the owned PoleBarrier), Hump_C3p0 / C3p7 |
| 69–73 | Dhaba_Shed, PlasticChair, Charpai, Bench_Wood, ChaiStall, TyreSign, FruitStall, BrakeWaterPoint |
| 77–79 | BusShelter, WaitingShed_Tin, Chabutra |
| 80–82, 85 | KumaoniHouse_A, RccFrame_2F, Cowshed |
| 86, 88–92 | Shrine_Small / Stone / Flag / BellFrame, PrayerFlags_L10, MemorialStone, Naula, Standpost |
| 93–97 | Debris_Landslide, Heap_Gravel, Log_Pine, TarBoiler, LabourTent, BaileyPanel |

**Still to do**, by gap #:
- 7: guard stone rebuild.
- 21: village boards and arch.
- 22–24: rock paint, hoardings, sign wear (decals and materials).
- 25–27, 29–30: markings. The data went to road-real-scale (`road_markings_spec.json`).
- 35: bridge rail upgrade.
- 43–45: rock cuts, netting, terrace walls.
- 51, 53: catch-water drain, drain covers.
- 63: telephone.
- 67: traffic police box.
- 74–76: viewpoint, taxi stand, passing places. These belong to the road and traffic sessions.
- 83, 84, 87: bazaar row, cantonment, village temple.
- 98: jhula pul.
- 99–102: vegetation and wear decals.

## Design values in the kit (no primary source found yet = RISK)

Producer standing order (30 Oct): every number needs a primary source or a measurement. Anything without one is a design value and is listed here.

| Piece | Design value | Why there is no source | How to close it |
|---|---|---|---|
| Chevron plate | 450 × 600 mm, lower edge 1.2 m | IRC:67-2012 text gives no plate size (shown in figures only) | IRC:67-2022 tables; measured photo with a known-size object |
| Object hazard marker | 300 × 900 mm, lower edge 0.3 m | not in the IRC:79 / IRC:67 text | same |
| 200 m stone outline | 0.30 wide × 0.55 above ground (100 mm thickness IS sourced, IRC:26) | IRC:26 drawing not machine-readable | read the IRC:26 plate image by hand |
| Sign post | 76.1 mm OD (65 NB GI) | IRC:67 names pipe standards, not diameters | MoRTH 800 / tender BOQ |
| Delineator steel post | 100 mm diameter | IRC:79 gives the height only | IRC:79 Fig.1 image |
| Concrete delineator | 150 mm square, 0.9 m | IRC:79 allows concrete, no section given | PWD drawing / photo |
| Parapet-top delineator | 80 mm square stub, 0.30 m | IRC:79 cl.3.8 places it, no size given | photo with scale |
| W-beam profile | 310 deep, 83 mm projection, 4.32 m panel | from memory of AASHTO M180, not read | read MoRTH 800 / IS 5986 or the AASHTO M180 sheet |
| W-beam end piece | ramped down over 4 m | the code asks for a MELT terminal (IRC:119 4.10), not modelled | model a MELT once its drawing is read |
| Drain shape | trapezoid 0.6 top, 0.3 bottom, 0.6 deep | SP:48 says "60 × 60 cm typical" without the shape | SP:48 figure / PWD drawing |
| Culvert headwall | 3.6 m long, 0.5 thick, apron 1.5 m | SP:48 / SP:73 give pipe and cushion only | MoRTH type drawing (MOST SD/103 series) |
| No-overtaking pictogram | left car black, right car red | from memory | IRC:67 Fig 14.23 image |
| Sign pictograms in general | shapes drawn from memory of the figures | figures are images | trace them against the IRC:67 figure images |
| PSC poles | section 0.25×0.15 → 0.13×0.10 (8 m), planting 1.5 m, LT shackle spacing 0.35 m, insulator sizes | only lengths and loads read (S25 snippet) | REC Construction Standard drawings (A-series), UPCL / UPPCL specs |
| Rail pole, DP transformer, stay set | rail ~90 lb; poles 3 m apart, platform 4.0 m, 63–100 kVA tank ~1.1 × 0.7 × 1.0 m | memory | REC standard; UPCL photos with scale |
| LT wire span | 40 m span, 0.8 m sag, 9 mm conductor | none read | CEA clearance regs / IRC:32 |
| Mobile tower | 30 m, 6 m → 1.5 m square, 10 panels, red/white bands | memory | DoT / tower-company drawings, photos |
| Hump markings | simplified 0.5 m bands | IRC:35 11.1.2 asks for checks + triangles | redraw as decal per cl.11.1.2 |
| Road stud | 100 × 100 × 20 mm | not read | IS / MoRTH 800 |
| Concrete barrier | NJ 900 / 450 / 175 | memory of IRC:5 Fig 2 | read the IRC:5 figure |
| Kerb | 150 high, 0.5 m block, 0.30 deep | memory (IS 5758 not read) | IS 5758 |
| Pipe railing, fences, saucer depth 0.15, catch pit, scupper opening height 0.6 | design | — | PWD type drawings |
| Breast wall top 0.5 | design (height and batter ARE read, SP:48 9.3.4) | — | SP:48 Fig 9.4 image |
| Shrines, naula, flags, bell frame, memorial | all sizes | photos.md pending | measure from CC photos with a known object |
| Chai stall, dhaba, fruit stall, brake water point, tyre sign, waiting shed, chabutra, bus shelter, check-post hut | all sizes | design; IRC:80 gives the bus bay only | photos with scale |
| Kumaoni house, RCC frame, cowshed | 8 × 5 m 2-storey, 0.45 walls, 2.4 m storeys, 30° slate roof; 6 × 5 RCC frame | design | Kumaon vernacular architecture papers; photos |
| Plastic chair, charpai, bench, tank 1000 L, pipe 63 mm, tar boiler (200 L drum 0.58 × 0.88), tent, debris, log, gravel heap | design / memory | — | manufacturer data (tank, drum), photos |
| Safety-board slogans | our own wording | deliberately not copied from an organisation | — |

## Placement rules agreed with road-real-scale (30 Oct; their doc: `Docs/ROAD_SOURCE_FORENSICS.md` §9.10, main 7d5a7568f)

- **Parapets:** IRC:SP:48 size (0.45 × 0.60, 2–6 m blocks, 0.6–1.0 m gaps) on the side where graph v2 says edge = "drop". The inner face is at hw; the base sits 0.45 m lower, on the verge. The corridor places no HtsFurniture, so the 0.78–0.98 m blocks never appear there.
- **Room:** the carriageway is never widened (hw = the record). Furniture goes on the carve's verge: flat, 2.2 m wide, 0.45 m below the road on both sides. That verge is a **design value from road-real-scale** and a RISK.
- **Drain:** the 0.6 m hill drain goes on the "wall" side, from hw out to hw + 0.6.
- **Cross-drains:** computed from `claude_temp/r1to1/out/almora_ranikhet/graph_v2.json` (samples [s, x, y, z, hw, curv]; hairpins [{s, radius_m, turn_deg}]):
  - one every 100–125 m of s;
  - plus one at s_apex ± 20 m for each hairpin;
  - each snapped to the local low point of z within ±20 m.
  Road-real-scale offers to write them into graph v2 as "cross_drains" (needs a build).
- **Km stones:** on the left of the route direction Almora → Ranikhet, with the side taken from the route legs in corridor.json (OSM point order is not chainage). Offset |lateral| = hw + 0.3 m. The **0.3 m is a design value = RISK**, because shoulders are unmapped.

## Open questions to other sessions

- **road-real-scale:**
  - Parapet size: the generator uses 0.78–0.98 m, SP:48 says 0.60 m.
  - Room for the 0.6 m drain and the 0.6 m parapet in the corridor cross-section (IRC:52 Table 6.2 treats both as extra to the roadway).
  - Culvert spacing of 8–10 per km.
  - Km stone side and offset.
- **sky-lighting:** street-lamp fixtures. OSM shows 0 lamps on the corridor, so lamps belong only where photos show them.

## Appendix R: real reference photos

**Files:**
- Full table: `research/photos.md` (278 lines: photo table, frequency table, Kumaon-specific items, licences).
- Images: `refs/` holds 44 images from Wikimedia Commons, 1280 px, each with a `.txt` sidecar giving source, author, licence and notes.
- Licences: CC BY-SA 4.0 ×32, CC BY-SA 3.0 ×6, CC BY 2.0 ×4, CC BY 3.0 ×1, CC0 ×1. About 40 further photos are linked only (ARR Flickr, GODL, watermarked, duplicates).
- Never copied into the project.

**Best references for this road:**
- Sarna Garden road, Ranikhet: block parapets on a hairpin.
- Ranikhet-1: an old "NH-87E" km stone, yellow cap with Hindi text, plus a red Forest Dept board and an earth ditch.
- Kosi Bazaar.
- NH 109 at Kakrighat: a gantry, concrete drain and markings on the rebuilt NH.
- The Kosi valley ledge.
- Jageshwar-road shrines, pine needles and banded posts.

**What the photos change in the list:**
- **Frequencies to use for placement.** These are estimates; every "[guess]" needs a drive video or Mapillary check.

  | Item | Rate on the Almora–Ranikhet road |
  |---|---|
  | Km stones | 1 per km (~46) |
  | 200 m stones | 4 per km (none seen in photos) |
  | Block parapets | 50–70 % of the valley side on old curves |
  | W-beam | 20–40 % of the valley side, rebuilt NH only |
  | Retaining walls | 20–30 % of the valley side |
  | Breast walls | 10–20 % of the hill side |
  | Delineators | 10–20 m on curves without a parapet |
  | Warning signs | 1–3 per km |
  | Chevrons | on the sharpest 20–30 % of curves, 3–5 each |
  | Hill-side drain | almost continuous |
  | Cross-drains | 1–3 per km (photo guess) against SP:48's 8–10: use SP:48 on new works and fewer on old sections |
  | Poles | every 40–60 m where the line follows the road (~60 % of the road); 1 transformer per village |
  | Mobile towers | ~1 per 5 km on ridges |
  | Shrines | 3–6 per 10 km |
  | Naula / dhara | 1 per 3–5 km |
  | Bus shelters | 6–10 on the road |
  | Dhabas | 1 per 5–10 km |
  | Chai stalls | 1–5 per village |
  | Street lamps | bazaars only (Kosi, Majkhali, Ranikhet) |

- **Item #20, BRO slogan boards:** 0 on this road. It is NH/PWD; BRO Project Hirak works the Pithoragarh–Dharchula side. #20 drops to P3 for the corridor; the SafetyBoard pieces stay for the border roads. Forest-department boards are the local equivalent and are added as #106.
- **Item #89, prayer flags:** rare on this road (seen in Nainital only). Red or saffron temple flags (`Shrine_Flag`) are the local item.
- **Item #4, lettering:** some stones still read "NH 87E". The stone list can carry `"route": "NH 87E"` for old stones; that mix is realistic.

**New items from the photos** (Kumaon-specific, none of them in any reference game):

| # | Category | Item | Status | Where | Real dimensions | Corridor frequency | P | How to get | Effort |
|---|---|---|---|---|---|---|---|---|---|
| 103 | Water | Dhara / spring spout from the cut slope (stone or pipe spout, jerry cans, small pool, moss); trucks stop to fill radiators | MISSING (BrakeWaterPoint is close) | photos K2; Down to Earth | design | every few km on the hill side | P2 | Blender | S |
| 104 | Vegetation | Chir pine resin tapping: blazed strip 1–2 m, rill grooves, tin cups | MISSING | photos K6; FRI trial PDF | 1–2 m blaze (photo) | many pine trunks in forest stretches | P2 | tree material variant + small cup mesh | S |
| 105 | Vegetation | Pine-needle mats on the shoulder; fire-blackened trunks and burnt slopes (spring) | MISSING | photos K7 | — | every chir stretch | P1 | decals + landscape layer | M |
| 106 | Signs | Forest-department board (red, white Hindi text) and "Danger zone" / landslide board | MISSING | photos K9, Danger Zone photo | design | a few on the road; 2–5 slide boards | P2 | Blender + sign kit text | S |
| 107 | Buildings | Ranikhet cantonment: whitewashed kerb stones, unit boards, sentry box, boundary wall | MISSING | photos K8 (Wikivoyage) | design | last 3–5 km into Ranikhet | P2 | Blender (kerb exists: paint variant) | M |
| 108 | Hazards | Spoil and scree fans below the road from widening | MISSING | photos K18 | — | Kosi valley | P2 | terrain / debris meshes | M |
| 109 | Paint | Yellow-black hazard paint on rock noses, pole bases, barrier ends | MISSING | photos K16; IRC:35 14.2 | stripes ≥ 0.30 at 45° | rock noses on curve insides | P2 | decal | S |
| 110 | Bridges | Steel truss / suspension footbridges over the Kosi and gads | MISSING (#98 jhula pul) | photos K17 | — | Khairna / Kosi crossings | P3 | Blender | M |

Not found in any CC photo, so these stay unverified: 200 m stones, chevrons, a chai stall on this road, monkeys, gabions, rock netting. Mapillary keys could not be listed (it needs a token); the report gives map links for 8 points.
