# Bridge kit (bridge builder)

**Status (31 Oct 2026, verified against the IRC texts on disk):**
- Built and tested in Blender. Six Geometry Nodes generators cover 9 bridge types.
- 71 modular pieces, each in two finishes (clean and `_Old`). 142 FBX in total, 39,632 triangles, 3.6 MB.
- A JSON parameter schema, plus the real Kosi bridge (OSM way 357309432) and 9 test bridges.
- Golden instance lists for road-real-scale's C++ assembler.
- **Not imported into UE yet:** the head does main imports; a private-copy import is the next step.

**Owner:** bridge-builder session.
**Users:**
- road-real-scale (R6, C++ assembly in UE);
- env-gap (the culvert headwall and causeway post are theirs; this kit reuses them).

**Producer rules applied:**
- Real data only: 88 of the kit's 113 numbers come from a primary code or manual (70 read, 18 from scanned drawings via their OCR layer). Every other number is labelled. On 31 Oct every value was checked against the IRC texts in `claude_temp/irc` (§0).
- Every type is shown beside a CC photo of the same type.
- Small modular instanced pieces.
- Tests, including red-first tests and break tests.

## 0. Verification against the IRC texts (31 Oct 2026)

**What this checked:**
- Source: the head's request, using the official texts in `D:\HimalayanTruckSim_UE\claude_temp\irc\` (`SOURCE.txt`: archive.org Public.Resource.Org scans; `.txt` made with pdftotext).
- Figures that exist only as images were pulled out of the PDF (`claude_temp/bridges/scripts/pdf_images.py`; the images are in `claude_temp/bridges/pdfimg/irc5`) and read.

**Confirmed (value and clause):**

| Value | Clause |
|---|---|
| bridge > 6 m, culvert ≤ 6 m | IRC:5-2015 cl.101.6 / 101.13; IRC:SP:48-2023 cl.2.10.5.1 |
| carriageway 4.25 / 7.5 m | IRC:5 cl.104.3.1; IRC:52-2019 cl.6.2.4 |
| footpath 1.5 m | IRC:5 cl.104.3.6 |
| vertical clearance over a road 5.0 m | IRC:5 cl.104.4.2.1 |
| lateral 600 mm | IRC:5 cl.104.4.2.2 |
| skew preferably ≤ 30° | IRC:5 cl.105.3.3 |
| soffit clearance table 150 to 1500 mm | IRC:5 cl.106.8.2 |
| bearings ≥ 500 mm above HFL | IRC:5 cl.106.8.4 |
| railing ≥ 1.1 m | IRC:5 cl.109.7.2.3 |
| rail gaps ≤ 150 mm | IRC:5 cl.109.7.2.5 |
| safety kerb ≥ 750 mm | IRC:5 cl.109.8.3 |
| concrete crash barriers on all new bridges without footpaths, IRC:5 type | IRC:SP:73-2018 cl.7.17 |
| New Jersey type | IRC:SP:73-2018 cl.9.7.3 |
| pipe cushion 60 cm | IRC:SP:48-2023 cl.2.10.5.2(a) |
| 8-10 culverts per km | IRC:SP:48-2023 cl.2.10.5.1 |
| culvert slab 215 mm under a 75 mm bituminous coat | IRC:SP:48-2023 Fig 2.16 |
| arch culvert cushion ≥ 0.6 m | IRC:SP:48-2023 Fig 2.15 |
| minor bridges 6-60 m, major bridges > 60 m; single spans preferred in hills | IRC:SP:48-2023 cl.2.10.6 |

**Changed, each with a test written first and seen failing:**

| Item | Was | Now | Source |
|---|---|---|---|
| RCC crash barrier | 0.45 x 0.90 m [mem] | 0.45 base, 0.175 top, **1.10 m** high (100 kerb + 250 slope + 750), back batter 50, front batter 50 | IRC:5-2015 Fig.2 (bridges without footpath; Fig.1 with footpath = 0.90 m), figure image read |
| Truss limits | none | depth ≥ span/10, depth ≤ 3 x truss spacing, trusses ≥ span/20 apart (validator refuses) | IRC:24-2010 cl.504.3, 504.4 |
| Pipe culvert minimum | 0.6 m | 0.9 m (validator) | IRC:SP:48-2023 cl.2.10.5.2(a) |
| Pipe barrel gradient | flat | falls 1 in 30 to the outlet on the downstream side; headwalls follow | IRC:SP:48-2023 cl.2.10.5.2(a) |
| Causeway cut-offs | 1.0 m both edges | 1.0 m upstream, **2.0 m downstream** (new piece `CauseCutoff_D2_L2`) | IRC:SP:48-1998 Fig 8.15 (env-gap read); SP:48-2023 cl.2.10.4 (ford: downstream trench 1-1.2 m) |
| Arch clearance | none | crown ≥ HFL + depth/10 + rise/3 when `hfl_above_bed_m` is given (validator) | IRC:5-2015 cl.106.8.3 |
| Two-lane bridge width | none | warning when the carriageway is between 4.25 and 7.5 m (Kosi gets it: 7.0 m, old bridge) | IRC:5 cl.104.3.1, IRC:52-2019 cl.6.2.4 |

**Not verifiable from these files:**
- **IRC:21-2000:** the PDF is image only (no text, no extractable figure). Deck slab, web and bulb sizes stay R5.
- **IRC:SP:13-2022:** the file `irc.gov.in.sp.013.2022.pdf` is actually **IRC:SP:104-2024** (steel bridge fabrication). The archive.org item is mislabelled.

**IRC:SP:13-2004 (`claude_temp/irc/irc.sp.013.2004.txt`, the head's download, 31 Oct):**

Confirmed, and the tags upgraded from `ocr` to `read`:
- arch rise = span / 4 (Table 14.2 / Fig. 14.1);
- Plate 6: clear spans 5.572 / 8.512 m, rise 1500 / 2250 mm, centre-line radius 3750 / 5625 mm, cushion 610 / 760 mm.

Confirmed (already `read`):

| Value | Clause |
|---|---|
| NP3 / NP4 pipes, 1000 mm drawings | cl.1.3.2 |
| pipe cushion ≥ 600 mm | cl.13.3.3 |
| parapet 450 mm top width; parapets also on hill-road pipe culverts (env-gap's headwall has one) | cl.13.5.1 |
| guard stones 200 x 200 x 600 | cl.13.5.1 |
| boxes up to 8 m | cl.14.5 |
| wing top ≥ 450 mm, wings at 45° | cl.13.5.9 |
| arch clearance (same rule as IRC:5 cl.106.8.3) | §11 |

New from SP:13, built test first:
- **Wing walls** (cl.13.5.9): a straight return is 1.5 x the embankment height, and the sections drop from a high end to a low end.
  - Wings are now 0.5 m columns stacked to the bed, each with a 1:1.5 wedge cap, so the top follows the embankment smoothly 0.1 m above it (IRC:78 cl.710.6.6).
  - Length = min(1.5 H, 6 m). The 6 m cap is a design value: in a gorge the bridge height is not an embankment height.
  - Seen against the box culvert photo B20.
- **Curtain walls** (cl.20.1.2.3): 2 / 2.5 m under rigid bridge flooring. Recorded; the kit has no flooring piece yet.

Still OCR: the Plate 9 slab depths and the arch ring thickness (the plate tables are scans).

## 1. Files

| What | Where |
|---|---|
| Builder: pieces | `Tools/blender/bridges/bridge_pieces.py` (hts_infra `Part`, the same conventions as the roadside and toll kits) |
| Builder: Geometry Nodes generators | `Tools/blender/bridges/bridge_gn.py`, helper `hts_gn.py` (node trees written as arithmetic) |
| Driver | `Tools/blender/bridges/make_bridge_kit.py`: build, export, `.blend`, golden lists |
| Numbers + validator + derived rules | `Tools/blender/bridges/bridge_params.py`: `DIMS` (value, tag, source), `validate()`, `derive()`, `fit_count()`, `fit_rise()` |
| Tests | `check_bridge_params.py`, `check_bridge_kit.py`, `break_bridge_kit.py`, `run_tests.sh` (same folder) |
| Photo sheets | `make_bridge_sheets.py` writes to `claude_temp/bridges/sheets/` (photos stay in `claude_temp/bridges/refs/`, reference only) |
| Parameter schema | `Data/Bridges/bridge_params.schema.json` (`hts_bridge/1`) |
| Real bridge: Kosi | `Data/Bridges/kosi_357309432.json` |
| Test bridges | `Data/Bridges/examples/*.json` (9) |
| Golden instance lists | `Data/Bridges/golden/*.instances.json` (10) |
| Exported kit (outside git, LFS-sized) | `D:\HimalayanTruckSim_UE\assets\bridges\fbx\` (136 FBX + `bridge_kit_manifest.json`), `assets\bridges\hts_bridge_kit.blend` (generators + one demo per example) |
| Research | `claude_temp/bridges/research/standards.md` (S1-S23 sources), `claude_temp/bridges/refs/INDEX.md` (21 CC photos B01-B21) |

The working copy is `D:\HimalayanTruckSim_UE\assets\bridges\`. The repo copy under `Tools/blender/bridges` + `Data/Bridges` is the same code. When the kit runs from the repo, `make_bridge_kit.py` finds `hts_infra.py` one folder up.

## 2. How to run

```bash
B="/c/Program Files/Blender Foundation/Blender 5.2/blender.exe"
"$B" -b --factory-startup --python make_bridge_kit.py -- D:/HimalayanTruckSim_UE/assets/bridges        # FBX + manifest + .blend
"$B" -b --factory-startup --python make_bridge_kit.py -- --no-export --golden <dir>                     # golden instance lists
"$B" -b --factory-startup --python make_bridge_sheets.py                                               # kit frame | real photo sheets
bash run_tests.sh                                                                                        # all tests, exit 1 on a failure
```

- **Textures:** the shared infra textures (`Data/Furniture/InfraTextures`) must exist. The kit refuses to run rather than generate them into the tree.
- **Python in Git Bash:** `python` works for the pure-Python tests (`python check_bridge_params.py`). `python3` hangs on this laptop.

## 3. Types, generators, pieces

| Type (`type`) | Generator (+ `_Old`) | Main pieces | Real reference |
|---|---|---|---|
| `rcc_girder` T-beam, `rcc_slab` solid slab | `GN_HTS_Bridge_RCC` | DeckSlab / SolidSlab tiles, Girder_D1p2/1p6/2p0, Diaphragm_D0p9/1p5, Bearing, CrashBarrier / RccRailing, PierCap, PierWall, PierBase, AbutShelf / Ballast / Stem, WingWall | B09 Bhoothnath bridge, Kullu |
| `masonry_arch` | `GN_HTS_Bridge_Arch` | Voussoir_D0p6/0p9/1p2 (wedges), Spandrel_0p25_U0..U7 (UV-offset strips), MasonryBlock, ArchPier, MasonryParapet, MasonryWing | B18 Old Chambi bridge (Kosi bridge: no photo found) |
| `steel_truss` (pratt / warren / lattice) | `GN_HTS_Bridge_Truss` | TrussPanel_Pratt/Warren/Lattice, TrussEnd, TrussEndPost, TrussVertical, FloorBeam, TopBracing, Portal, SteelRailing | B11 Tandi (lattice), B12 Khairna (Kosi) |
| `bailey` (ss / ds / ts) | `GN_HTS_Bridge_Bailey` | BaileyPanel (TM 5-277 3.048 x 1.549 x 0.178), Transom, Stringers, Chess, EndPost, Ramp | B14 Darcha, B15-B17 |
| `jhula` (suspension footbridge) | `GN_HTS_Bridge_Jhula` | JhulaTower_H6/H10 (Kumaon whitewashed portal), Cable_1m, Hanger_1m, WalkDeck_Steel_1p2, JhulaAnchor | B01 New Basti bridge over the Kosi, Hawalbagh |
| `causeway`, `box_culvert`, `pipe_culvert` | `GN_HTS_Bridge_Culvert` (Kind 0/1/2) | CauseSlab, CauseVent_D1p0 (boolean-cut vent), CauseCutoff, CauseKerb, BoxCell_2x2/3x3, PipeBarrel_D1p0/1p2; **env-gap's** `SM_HTS_Rd_CausewayPost`, `SM_HTS_Rd_Culvert_Head_D1200` | B21 ford (Goa), B20 box culvert (Rajasthan) |

The full piece table is in section 9.

**Conventions (hts_infra):**
- 1 unit = 1 m. Travel is +X, left is +Y, Z is up.
- FBX goes through the legacy importer, with UCX_ collision.
- Materials are `M_HTS_Infra_*`: Concrete, Paint, Metal, Stone, Rubber.
- Colour, dirt and wear live in the vertex colour (`Col`). UVs are world metres (`TILE_M` = 2 m).
- n-gons are triangulated and sub-mm slivers dissolved (Nanite).

**Frames per kind:**
- **deck / edge modules:** origin at the module start on the axis; z = 0 is the road surface. Edge pieces have the body on -Y; the right side is the same piece turned 180° and starting at x + module.
- **stacks:** origin at the TOP centre; 1 m modules going down.
- **free-scale members:** cables, hangers, bracing.

## 4. Parameter file (`hts_bridge/1`)

- **Schema:** `Data/Bridges/bridge_params.schema.json` gives the shape.
- **Limits:** `bridge_params.validate()` gives the limits with their sources, and never crashes on bad input. Every refusal names the field and the limit.
- **Main fields:**
  - `type`, `spans_m[]` (clear spans; pipe diameter for pipe culverts), `length_m` (OSM, arches);
  - `deck_width_m` (out to out), `carriageway_m` (the road's real width), `deck_top_above_bed_m`;
  - `skew_deg`, `gradient`;
  - `pier`, `abutment`, `railing`;
  - per type `arch` / `truss` / `jhula` / `culvert`;
  - `age.year` / `age.weathering` (> 0.5 selects the `_Old` pieces);
  - `provenance{field: source}`.
- **Derived values:** `bridge_params.derive()` computes everything else, the SAME numbers the GN groups receive, so the C++ must call the same rules:
  - girder count and depth by span;
  - cross-girder lines;
  - pier top width by span (IRC:78);
  - slab depth by span (SP:13);
  - arch radius, ring and fitted rise;
  - truss panels and depth;
  - Bailey bays;
  - jhula sag, camber, tower height and bays;
  - culvert barrel length.

### The Kosi bridge (`Data/Bridges/kosi_357309432.json`)

- **Register (read):** PWD Uttarakhand register, NH 109 Ch 79.615: "Kosi Bridge, arch, 1923, span 30.80 m". OSM way 357309432 is 39.94 m long.
- **Model:** one 30.80 m segmental stone arch with 4.57 m abutments.
- **Arch:** the rise is fitted under the 5.9 m deck height: rise 3.69 m (span/8.3), R 33.98 m, ring 1.61 m (SP:13 √R rule), cushion 0.6 m.
- **Finish:** weathered, built 1923.

**Risks (all in `provenance`):**
1. **No photo of this bridge was found:**
   - CC search: none found.
   - Commons geosearch at 3 km: none found.
   - Street View: the panoramas stop at the west-end junction.
   - Mapillary: does not render here.

   So "stone" is inferred from 1923 + PWD hill practice. A steel or RCC arch is possible.
2. **Deck height:** the 5.9 m above the water is from corridor data, and the 30 m DEM cannot resolve the narrow gorge (satellite view), so the real height is probably larger. With a larger height the rise goes back towards SP:13's span/4.
3. **Width:** carriageway 7.0 m is a class estimate (low confidence); a 1923 arch may be narrower.
4. **Corridor profile:** it drops 7.52 m over this bridge (18.8 %). That is not a real arch deck; reported to road-real-scale. The file sets the gradient to 0.

## 5. Assembly rules (for the C++ assembler; the GN groups are the reference)

**Shared rules:**
- **Bridge frame:** origin = road surface on the centre line at the bridge start, +X to the end, bed level at z = -`deck_top_above_bed_m`.
- **Gradient:** the deck pieces sit in a deck frame turned by atan(gradient) about Y. Piers, abutments and towers stay vertical.
- **Skew:** piers and abutment lines turn by `skew_deg` about Z. Deck tiles and girders stay square to the road (no shear in FTransform); their ends run into the abutment seat.
- **Module count:** `fit_count(L, m)` = floor or floor + 1 modules, whichever puts the scale nearer 1 in ratio. Then scale = L / (n m). Worst case is √2 at 1.41 modules; tests allow 0.70-1.42.
- **Stacks** (piers, stems, walls, spandrels, wings): count = ceil(h), each module scaled z = h / count (uniform per stack, so the courses stay even). Stack Z is a free-scale axis.
- **Tiles across the width:** `fit_count(W, 2)`, centred.

**Per type:**
- **RCC:**
  - Girders at y = -(G-1)s/2 + k s, G = max(3, ceil((W - 2 x 2.025) / 2.65) + 1).
  - Girder modules per span from x = span start + 0.02 to span end - 0.02 (40 mm joints).
  - Cross girders on `round(span/6)+1` lines per span in every girder gap.
  - Bearings 0.4 m in from each span end.
  - Pier cap top = girder soffit - 0.10. The wall pier is stacked down to the well cap, whose top is 0.3 m above the bed. Pier X scale = IRC:78 top width / 1.2.
  - Abutments: shelf tiles on the skewed line, ballast wall stacked up to the road, stem stacked to the bed.
  - Wing walls: 4, splayed 45° (IRC:78 cl.710.6.9).
- **Arch:**
  - Per span k: springing at x = abut + k(S + pier_t); intrados crown at z = -(cushion + ring); centre z = crown - R.
  - Voussoir courses: n = round(2φR / 0.45), each at angle a with pitch a, scale x = arc / (n x 0.45), scale z = ring / ring of the piece.
  - Spandrel strips (0.25 m) stacked from the road down to max(extrados at the outer edge, intrados at the inner edge + 0.02). Over a pier, the strips go down to the springing.
  - Strip UV variant = strip index mod 8, mirrored on the right face.
  - Masonry blocks from the road to the bed over the abutment lengths.
- **Truss:**
  - Panels per span = even round(S / 5.5); depth = max(6.7, S/8); trusses at ±(W/2 + 0.25).
  - The whole frame (panels, end posts, verticals, floor beams, bracing, portals) rides the deck frame, as the deck; pier caps sit on the deck-frame seat line (as the RCC group). Bailey: every superstructure piece on the deck frame too.
  - Pratt: second-half panels turned 180°. Warren: every other panel turned. Lattice: every panel crossed, with vertical end posts and portals at the ends.
  - Floor beams at every panel point; top bracing on the inner bays.
- **Bailey:**
  - Bays = ceil(span / 3.048).
  - Panels at y = ±(inner + t x 0.25) for t < trusses. Panel bottom = -(chess + stringer + transom + chord).
  - Transoms every 1.524 m; stringers and chess per bay; end posts and ramps at both ends.
- **Jhula:**
  - Bays = even ceil(span / 1.2).
  - Cable z(x) = tower + 0.18 - 4 f x (S - x) / S² at y = ±0.9 x walkway scale.
  - Deck camber 4 c x (S - x) / S² with c = 0.02 S.
  - Suspenders at the inner bay points, deck to cable.
  - Towers scaled z to the fitted height (sag + camber + 1.3).
  - Backstays to anchor blocks 2 x tower height behind.
- **Culverts:**
  - Causeway: slab tiles, or vent cells when the height is above 0.3 m (vent cell z scale = height / 1.35).
  - Cut-off walls on both edges.
  - SP:20 kerb runs of 1.5 m with 0.3 m gaps, skipped where a guide post stands.
  - Env-gap posts at every second tile joint (between the vents).
  - Box: cells at pitch w + 2t, barrel in 1 m modules, 4 wings splayed 45°.
  - Pipe: NP4 barrels of 2.5 m with env-gap headwalls (interim row pitch 3.6 m, see risks).

**Golden lists:**
- Every example's instances are in `Data/Bridges/golden/` as `{piece, loc, rot_xyz_deg, scale}` in the bridge frame.
- UE mapping (FBX import): Y is flipped. Roll = X, Pitch = -Y, Yaw = -Z.
- The C++ test should match the multiset within 1 cm.

## 6. Tests (all green, 31 Oct 09:00; collision tests in section 13)

**`check_bridge_params.py`, 67 tests:**
- **Validator refusals:** zero / negative / NaN / 500 m / no / 10,000 spans, inf and negative height, height below clearance, deck narrower than the carriageway, skew 80°, gradient 40 %, unknown type / railing / pier, a string or bool where a number belongs, weathering 7, wrong schema; arch rise above half the span, a negative rise, an arch taller than its deck, an arch length that leaves no abutment; a 1.5 km jhula, a jhula with zero sag.
- **`derive()` rules:** they check the numbers the assemblers use.
- **`fit_count`.**
- **Kosi file:** valid.
- **DIMS:** every entry has a tag.

**`check_bridge_kit.py`, 805 tests:** (incl. the budget: triangles <= 120 k per 40 m, distinct meshes <= 40)
- **Every piece:** closed shells (no open edges), no degenerate faces, no n-gons, outward normals (signed volume > 0), materials of the infra set, `Col` + `UVMap`, triangles ≤ 6,000, UCX collision.
- **Sizes against the codes:** a restated SPEC table, independent of DIMS.
- **Every example bridge:**
  - instance count ≤ 6,000;
  - textured pieces scaled within 0.70-1.42;
  - nothing below bed - 1.35 m;
  - deck tiles span 0..L and the width;
  - deck top = road - wearing coat;
  - one pier per joint, on its joint;
  - footings reach the bed; shafts close the gap from cap to footing; abutment stems reach the bed;
  - girder module count;
  - voussoirs on the intrados circle (1 cm) and the crown at springing + rise; cushion ≥ 0.5 m;
  - jhula cable sag = span x ratio (3 cm) and the suspender count.
- **Golden lists:** unchanged (1 cm).

**`break_bridge_kit.py`, 45 tests:**
- **Refused or caught:**
  - missing textures (nothing written);
  - 12 hostile parameter files through the driver (all `ValueError`);
  - an unreachable output drive;
  - a read-only FBX (fails loudly);
  - a golden list with one piece moved 5 cm (the comparison catches it).
- **Bounded:** 6 hostile numbers typed straight into the GN modifier (zero length, negative height, zero spans, a 2 km length, zero girders, NaN height) stay bounded with no crash. The GN counts are clamped and the stacks cap the points.
- **Works:** export to a path with spaces and Devanagari characters, over a stale file (the stale file is kept).
- **FBX round trip:** keeps the size of 3 pieces.

**What the tests broke along the way (each kept as a regression):**
1. Deleting points in GN renumbered them, so the scale fields read the wrong index: holes in the spandrel walls. Fixed by using the Selection input.
2. Voussoirs and the vent cell had inverted normals.
3. The tower had 120 open edges where the gateway wall shared faces with the pylons.
4. A girder size spec was wrong.
5. Cross girders were stretched 1.38x; depth variants were added.
6. Short abutments got 1.5x tiles; the nearest-count rule was added.
7. The arch test assumed a single span.
8. The env-gap guide posts' buried feet showed inside the causeway vents.
9. A 30.8 m arch at span/4 does not fit under an 8 m deck: the validator now refuses it, and `fit_rise` exists for surveyed heights.

## 7. Photo comparison (sheets in `claude_temp/bridges/sheets/sheet_*.png`, left kit | right CC photo)

| Sheet | Photo | Same | Different (open) |
|---|---|---|---|
| rcc_girder | B09 Bhoothnath, Kullu | long girder deck, wall piers with caps, abutments | photo has a thin post railing (use `railing: rcc_post`), slimmer piers; no terrain / water in the render |
| arch_multi | B18 Old Chambi | three segmental arches, voussoir ring, spandrel, parapet, cutwater piers | photo masonry is red-brown and the piers lower; our stone set reads as regular courses |
| arch_kosi | B18 (type only) | flat segmental arch | no photo of the real Kosi bridge (risk 1) |
| truss_tandi | B11 Tandi | lattice panels, vertical end posts, green paint, floor beams under the deck | photo diagonals span 2 panels (double intersection); its deck is narrower |
| truss_khairna | B12 Khairna (Kosi) | through truss over the Kosi | photo taken from far; form only |
| bailey_darcha | B14 Darcha | DS green panels, white end posts, timber chess, ribbands | photo bank seats are low at ground level (ours are full abutments for a 4 m high test bridge) |
| jhula_deck | B01 New Basti bridge, Kosi, Hawalbagh | walkway view: suspenders, rusty plate deck, handrail posts, whitewashed portal tower with an arched gate | **no wire mesh netting** (needs a masked material), no plate joints, the photo's tower is ~4 m (ours 10 m for an 80 m span), no water pipe |
| jhula_side | B03 Lakshman Jhula, Rishikesh (from the river bank) | parabolic cables, suspenders, deck seen from below | photo towers are red steel portals and much taller (137 m span); ours are the Kumaon masonry portal |
| jhula_walkway_nepal | B08 Shikha Kindu trail bridge (Nepal, suspended type) | walkway view down the span | **wire mesh netting** missing (R11); photo is the suspended type without towers |
| causeway | B21 ford, Goa | slab at stream level | photo is a FLUSH ford, ours a low vented causeway; **no CC hill-road causeway photo found** |
| box_culvert | B20 box culvert, Rajasthan | 2 x 2 box, parapet, wings sloping down with the embankment (SP:13 cl.13.5.9) | photo is in the plains; its wings carry a red coping |

## 8. Risks and design values (no primary source; producer rule: listed)

| # | Item | Value used | Why / next step |
|---|---|---|---|
| R1 | Kosi bridge type and material | stone masonry arch | no photo; a site photo or Mapillary on a GPU machine settles it |
| R2 | Kosi deck height | 5.9 m (from the corridor data) | the DEM cannot see the gorge; the rise is fitted to it |
| R3 | Crash barrier profile | RESOLVED 31 Oct: IRC:5-2015 Fig.2 read from the PDF image (0.45 base, 0.175 top, 1.10 high) | the R250 / R50 fillets are drawn as straight segments |
| R4 | T-beam depth | span / 11.5 from ONE OCR value (2.08 m at 24 m) | read MoST SD/214 drawing images |
| R5 | Deck slab 0.22, web 0.30, bulb 0.60 | [mem / ocr] | IRC:21 mirror has no text layer |
| R6 | Arch ring | SP:13 0.535 m at R 3.75 scaled by √R (Rankine) | only one plate value |
| R7 | Voussoir length 0.45, spandrel 0.75 m | design | not in the codes read |
| R8 | Truss depth span/8 (min 6.7 = 5.0 clearance + 1.2 portal + 0.5 floor), panel 5.5 m | design inside IRC:24-2010 cl.504.3 / 504.4 (read: depth >= span/10, <= 3 x spacing, spacing >= span/20) | panel length still design; get the Ramganga / Khairna drawings |
| R9 | Bailey truss spacing 0.25 m, panel member layout | design (sizes read) | FM 5-277 figures |
| R10 | Jhula handrail 1.1 m, camber 0.02 L, tower 3.2 m wide portal | design / read range / photo | S18 / S19 give no handrail number |
| R11 | Jhula wire-mesh netting | 3 mm wires at 50 mm as geometry (31 Oct) | a masked material would be cheaper; mesh size from photos only |
| R12 | Pipe rows 3.6 m apart | interim | env-gap headwall is single-pipe; asked env-gap for a multi-pipe headwall. Pipe wall 0.125 m = env-gap headwall opening (OD 1.45 m, road 1.925 m above the invert) |
| R13 | Guide post spacing ~4 m, kerb skip | design | SP:48 Fig 8.15 shows posts, the spacing was not read. Downstream side = `culvert.downstream_side` (default left = +Y; road-real-scale: use the graph's 'drop' edge) |
| R14 | Short stacks compress the 1 m courses (down to 0.5x) | free-scale Z | acceptable on concrete; visible on stone below 2 m |
| R15 | Seismic | IRC:40 cl.403.13 bans NEW masonry arches > 6 m in zones IV-V | the kit models existing old arches; flag new ones |
| R16 | `_Old` = baked vertex dirt only | - | per-instance weathering needs a material parameter (UE side) |

## 8b. Open items

1. Private-copy UE import and in-engine frames beside the photos (the head does main imports).
2. C++ assembler in road-real-scale (R6) against the golden lists.
3. Multi-pipe headwall from env-gap (R12).
4. Wire-mesh material for the jhula (R11).
5. A real Kosi photo (R1 / R2).
6. More real bridges as parameter files from the PWD register (segment 12 lists 20+ on NH 109).

## 11. In engine (private copy HtsDevInfra, 31 Oct)

Run with `Tools/blender/bridges/run_ue_bridges.sh [import|frames|all]` (launcher `launch.ps1`). It takes the editor lock as `bridges` for one step at a time.

**The runs:**
1. **Materials, then import.** `-Task=InfraMaterials -Dest=/Game/HimalayanTruckSim/Bridges/Kit` runs first. Then `-Task=ImportAssets -Manifest=import_manifest.tsv` (kind `fbxkit`) on a FRESH folder: a `-Replace` re-import keeps the old empty material slots.
2. **Frames.** `ue_bridge_frames.py` runs in the GUI editor, DX12 / SM6, Nanite and Lumen, via `-ExecCmds="py ..."`.
   - It places all 10 example bridges from their golden lists as static mesh actors, 200 m apart. The conversion is Blender to UE: x, -y, z in cm, rotation S M S with S = diag(1, -1, 1).
   - It shoots the sheet cameras with SceneCapture: full scene, a fill light from the camera side.
   - It dumps `stat dumpframe` with only Kosi in view, then with nothing in view.

**Checks (all pass):**
- `check_ue_import.ps1`: **852 / 852**. Every one of the 142 meshes imported, sizes within 1 cm, UCX hulls = Blender boxes, Nanite on, vertex colour present.
- `check_ue_bridges.py` (Blender, against `ue_report.json`): **232 / 232**.
  - Every mesh is Nanite.
  - Every slot is bound to an `M_HTS_Infra_*` material.
  - Collision hulls = UCX boxes.
  - Every golden instance is placed.
  - Each bridge's UE world bounds equal the Blender generator's bounds, Y mirrored, error < 1 cm on all 10 bridges.

**Found and fixed on the way (each now has a test):**
1. **All 142 pieces came in with 0 collision.** The kit created its Blender piece objects before the FBX export, so the exporter's object was named `X.001` and UE no longer paired the `UCX_X_NN` boxes. The export now moves same-named objects aside (`export_clean`), and a failed export cleans up. Tests: break_bridge_kit "FBX keeps the mesh name", "FBX UCX boxes named for the mesh".
2. **The meshes rendered grey.** They were imported without the infra materials, so every slot was empty. Materials now come first and the import is fresh. Test: check_ue_bridges "every slot bound".
3. **Faces away from the sun rendered black.** The frames now have a fill light from the camera side.

**Measured (Kosi assembly, 1,226 instances as separate static mesh actors = the worst case; one editor frame, same camera, Kosi in view vs nothing):**

| Counter | Kosi in view | Nothing | Note |
|---|---|---|---|
| Nanite source triangles | 65.6 k | - | all 13 meshes Nanite (sum of instance triangles) |
| Mesh draw calls (non-Nanite) | 5 | 10 | the bridge adds none: all its pieces are Nanite |
| Processed primitives | 1,260 | 34 | one per actor; ISM / HISM in the C++ assembler makes this 13 |
| Visible ray-tracing primitives | 682 | 4 | Lumen HW RT instances |
| GPU Nanite BasePass | 0.1 ms | 0.0 ms | 0.1 ms resolution |
| CPU NaniteMeshPass | 0.20 ms | - | |
| CPU InitViews | 0.12 ms | 0.13 ms | no change |

Laptop RTX PRO 4000, editor viewport, vsync 16.7 ms, single frame. These are first numbers for R6, not a benchmark: road-real-scale will measure on the corridor.

**In-engine sheets:** `claude_temp/bridges/sheets_ue/sheet_ue_*.png` (UE frame | CC photo).

**Differences from the photos still open:**
- The truss green reads paler than Tandi's dark green: vertex-colour tint through the shared infra pipeline. To check under main's lighting before changing the tint.
- The arch soffits are black: no GI in a SceneCapture.
- The jhula mesh netting (R11).
- No terrain or water around the bridges.

## 12. Main import (31 Oct, head order)

**Done in main:** `/Game/HimalayanTruckSim/Bridges/Kit` holds 144 meshes (72 pieces x clean / `_Old`) and 14 `M_HTS_Infra_*` materials, all LFS.

**How it ran:** headless commandlets under the editor lock as `bridges`, after the head's rebuild and road's look13 run (`Tools/blender/bridges/run_main_bridges.sh`), in this order:
1. `-Task=InfraMaterials`;
2. a fresh `-Task=ImportAssets`;
3. road's `-Task=MeshBounds -Repair` (head warning: `-nullrhi` builds can leave NaN bounds or no Nanite data in the DDC);
4. `ue_check_main.py` (`-run=pythonscript`, no spawning).

**Checks on main (all pass):**
- `check_ue_import.ps1`: **864 / 864**. Size, UCX hulls as counted by the engine (`AggGeom`), Nanite on, vertex colour.
- `MeshBounds`: **144 meshes, 0 bad**, 0 repaired.
- `check_ue_bridges.py` against `ue_report_main.json`: **599 / 599**.
  - Every kit mesh is present.
  - Nanite triangles (`get_num_nanite_triangles`) = Blender triangles, so the Nanite data was built.
  - Bounds are finite and equal the Blender size (1 cm).
  - Every slot has an `M_HTS_Infra_*` material.
  - All 10 bridges' bounds equal the Blender generator's (1 cm).
  - In a commandlet the Python collision counts return -1; collision is covered by the engine count in the import check.

**Lessons:**
- A stopped background runner kept running: the app stopped the wrapper, not the bash loop. Kill leftover runners by PID before re-queuing.
- In a `-run=pythonscript` commandlet, `get_editor_subsystem(StaticMeshEditorSubsystem)` is None.

**31 Oct also:**
- **Truss / Bailey paint** measured against the Tandi photo: sRGB (0.165, 0.222, 0.198), the sunlit-member to sunlit-concrete ratio. The old tint was ~1.8x too bright.
- **Jhula wire-mesh netting:** 3 mm wires at 50 mm on both sides (photos B01, B08). R11 is closed as geometry; a masked material would be cheaper.

## 13. Collision: a truck stands on every bridge (31 Oct, head P1)

**Report:** the deck trace in road's level check hit the ground 1.7-4.8 m under 58 of 74 bridges.

**Findings, measured in the private copy HtsDevInfra and in main:**

1. **The kit meshes in main have collision.**
   - A read-only probe of `/Game/HimalayanTruckSim/Bridges/Kit` found 126 of 144 meshes carrying their UCX hulls as convex elements (1-3 each, the count of the FBX), profile `BlockAll`, query and physics.
   - The 18 without hulls are cables, hangers, bearings, rail posts, Bailey stringers and transoms, and the truss floor beams, portals and top bracing: nothing a wheel stands on.
2. **The trace misses because the physics is not ready yet.**
   - The engine cooks a kit mesh's collision asynchronously on first use.
   - A trace right after spawning missed every kit piece (simple and complex) while an engine cube was hit. The same traces 5 s later, with the editor ticking, hit every piece at its walk surface: deck slab -0.056 m, causeway slab 0, masonry block 0, Bailey chess 0, jhula walkway 0.
   - A commandlet never ticks. Road's check builds the physics of the road actors itself (`CreatePhysicsMeshes` + `RecreatePhysicsState`) but not of the bridge ISMs. That part is the check, not the kit (sent to road-real-scale).
   - Probes: `claude_temp/bridges/scripts/trace_probe.py`, `probe_collision.py`.
3. **Real kit gaps:**
   - **Masonry arch:** nothing walkable between the spandrels. The design had the road mesh crossing (`DrawWear` 0), so a wheel met the voussoirs 2-3.7 m down. `GN_HTS_Bridge_Arch` now places the 56 mm asphalt tiles (`SM_HTS_Br_DeckWear_2x2`, its hull at the road) over the whole length by default. The three arch golden lists changed (Kosi: 1,226 to 1,306 instances, +80 tiles), and road's C++ arch assembler needs the same row:
     - count `fit(L, 2) x ny`;
     - at x = `(i mod fit(L, 2)) x L / fit(L, 2)`, y = `-W/2 + (floor(i / fit(L, 2)) + 0.5) x 2 sy`, z = 0;
     - scale `(L / fit(L, 2) / 2, sy, 1)`.
   - **Bailey ramp:** a flat box hull over a 0.45 m fall left the low end 0.32 m under the hull top. It is now a wedge hull: `hts_infra.Part.col(..., z1_at_x0)`, exported as an 8-vertex UCX.
4. **Complex traces vs simple.**
   - The truck's wheel, ground and contact queries are simple (`bTraceComplex` false, `HtsTruckPawn.cpp`).
   - Complex traces meet the render mesh: on the Bailey chess they fall between planks at 4 of 90 samples.
   - The gate should trace simple, as the truck does.

**Tests (red first, then green):**
- `check_bridge_kit.py`, 709 tests:
  - every walkable piece's hull top is within 0.3 m of the render top at 5 points;
  - along every example bridge a wheel meets a kit hull within 0.3 m of the road profile every 1 m on 3 lines (jhula: on the walkway camber).
- `break_bridge_kit.py`, 41 tests: deck slabs without hulls, an arch with `DrawWear` 0 and a flat ramp hull are caught; a NaN gradient does not crash.
- In engine, `Tools/blender/bridges/ue_deck_trace.py` (GUI, private copy): every golden bridge placed, 8 s of ticks, then the same 3-line trace. Simple traces: **0 gaps on all 9 bridges** (1,002 samples); complex traces: 4 gaps, all on the Bailey chess.

**Physics cost:** 25,851 hulls (static convex boxes) over the 74 placed bridges and 26,602 instances, before the arch tiles:

| type | bridges | hulls (min / median / max) | sum |
|---|---|---|---|
| RCC girder | 54 | 83 / 190 / 1,302 | 15,399 |
| steel truss | 11 | 332 / 750 / 1,177 | 8,524 |
| RCC slab | 6 | 44 / 62 / 184 | 522 |
| box culvert | 2 | 81 / 99 / 99 | 180 |
| masonry arch (Kosi) | 1 | 1,226 (1,306 with the walk surface) | 1,226 |

Per bridge: `claude_temp/bridges/ue/hulls_per_bridge.tsv`. The largest share is the wing-wall columns, which sit below the road: a candidate to drop if the physics budget needs it.


**Asphalt on every deck (31 Oct, after road's first C20 run):**
- **Run:** 59 of 74 probes met a kit deck within 30 cm (worst 13.7 cm).
- **Box culvert 684387672:** the 1.5 m probe was on the embankment; the culvert cell is 3.6-5.6 m along the road.
- **The other 4 landscape hits** were RCC bridges where the ground near the abutment sits 2-9 cm under the road but above the bare slab. The slab top is 56 mm (the wearing coat, MoST SD/200) plus grade below the road.
- **The step:** with the road mesh stopping at the bridge, that is also a 56 mm step down at every joint.
- **Fix:** `GN_HTS_Bridge_RCC` (RCC girder and slab) and `GN_HTS_Bridge_Truss` now lay the asphalt tiles (`SM_HTS_Br_DeckWear_2x2`, hull at the road) by default, as the arch does. The masonry arch already had them. That is +1 instance and +1 hull per deck slab tile.
- **Tests:**
  - a new kit test: the drive surface is the road profile within 1 cm over the whole deck on RCC, slab, truss and arch (red first: 56 mm under on RCC and truss);
  - a break test: an RCC deck with `DrawWear` 0 is caught as a 56 mm step.
- **Totals:** params 64, kit 714, break 42.


**The saved .blend (31 Oct, producer review):**
- The `_Old` node groups are the weathered twins of each generator. A demo uses one when its parameter file says weathering > 0.5: Kosi (1923), the SP:13 arch, the 80 m jhula and the 45.7 m truss.
- **Real defects in the file saved at 08:46:**
  - it predated the asphalt change e4e37fb5b (RCC and truss demos off their golden lists);
  - env-gap's 2 FBX pieces brought duplicate materials (`M_HTS_Infra_Concrete.001` and others). `external_pieces()` now maps them onto the kit's own materials.
- `make_bridge_kit.py -- <dir> --no-export --blend` writes the .blend alone.
- `check_bridge_blend.py` tests a saved file:
  - no `Name.001` duplicates;
  - each generator and its `_Old` twin with the same inputs;
  - each demo on the group its weathering picks, and each demo making its golden list (1 cm);
  - asphalt on by default.
- `run_tests.sh` builds and checks a fresh .blend: 58 tests, and the old file fails 5 of them.
- The current file is `assets/bridges/hts_bridge_kit_2026-10-31.blend`.


**The masonry arch is level (31 Oct, road's look17):**
- **Found by look17:** on the corridor's -5 % at Kosi, the level arch asphalt stood +68 / +116 cm over the road profile at 50 / 75 %. The parapets alone tilted with the deck frame.
- **Decision:** a masonry arch is level by design (`gn_arch`; the Kosi file says gradient 0; no measured profile; risk R1/R2).
  - `derive()` gives an arch gradient 0 and warns when a file says otherwise; `apply_params` sends the derived gradient.
  - The road profile over an arch way is levelled on the corridor side (road's DeckProfile), and the approaches take the difference.
- **Tests:**
  - params: the arch is levelled and warned, RCC keeps its gradient;
  - kit: a -5 % Kosi file assembles identically to the level one.
- **Totals:** 67 / 715 / 42 / 58.
- **Not done:** a graded arch (level ring, deck and spandrels on the grade) would need per-span crown heights. It is open if a real graded arch needs it.

**Kosi in game: asphalt z-fighting over the abutments (31 Oct, look19 frame `t19_kosi_bridge.png`):**
- **Seen:** stone paving patches at both ends of the asphalt and mottled asphalt in the game frames.
- **Cause:** the abutment fill (`SM_HTS_Br_MasonryBlock_2x2_1m`) had its top at road level, the same plane as the asphalt tile top (`DeckWear`, -0.056..0). Two coplanar faces flicker.
- **Fix (piece only):** the block hangs one wearing coat lower (-1.056..-0.056 m), like the RCC deck slab under its asphalt. Instance transforms are unchanged, so the golden lists and the C++ mirror stay as they are; the level takes the new mesh on re-import, without a rebuild.
- **Tests:**
  - kit: no up-facing face of another piece in an asphalt tile's top plane (5 mm) inside its footprint, unless buried in a hull (`bridge_hulls.coplanar_under_wear`). Red first on the 3 arches (Kosi 224 faces), green after;
  - break: the fill raised back into the asphalt plane is caught (224 faces); spandrel tops at road level under the parapets are hidden, not reported.
- **Totals:** 67 / 725 / 45 / 58.
- **Not the kit (look19 frames, reported to road):** the kit renders one 7 m carriageway between two masonry parapets. The grey road deck with plain barriers beside it, the light strip down the asphalt's centre line, the exposed 10 m abutment end face (the approach fill does not reach the deck) and the red-brown sloped face at the near end (road ribbon skirt colour, also on the hairpins) are not kit pieces. Placed instances (look19 `bridge_instances.json`) are centred on the road's centre line (parapets at +-3.95 m).
- **Deck height in the corridor:** the level uses the corridor's height above the bed (10.13 m in look19, 11.11 m planned), not the file's 5.9 m. The rise then reaches SP:13 span/4 = 7.7 m. The file keeps 5.9 m as the golden reference.

**Graded trusses: frame level, deck sloped (31 Oct, road's look21 joint probe re-done in Blender):**
- **Seen:** road's seam probe read the kit 10 cm above the road cell at 4 joints. In Blender, with look21's own `bridge_instances.json`, the kit's asphalt meets every joint node within 0.5 cm, so that +10 cm comes from the UE side (road prints the hit component in look22). The same probe found a floor beam (`TrussFloorBeam` #26) 2.16 m above the asphalt at the end joint of truss 704741674 (-5 %).
- **Cause:** `gn_truss` and `gn_bailey` placed the frame (panels, end posts, verticals, floor beams, bracing, portals; Bailey panels, transoms, stringers, chess, end posts, ramps) and the truss pier caps level. Only the slab, the asphalt and the railings followed the gradient. All 11 corridor trusses are graded; the drive's Tandi truss (238411780, +5 %, 71.8 m) climbed 3.6 m into its portals. The hull checks never saw it: beams, bracing and portals carry no UCX, and no example was graded.
- **Fix:**
  - every truss and Bailey superstructure row on `deck_frame`; truss piers at `deck_to_world((j+1)S, seat, TH)`, as `gn_rcc`;
  - the abutment line on the deck plane: on a skewed, graded deck a point s along the line drops s sin(skew) x gradient (39 corridor bridges, up to 9 cm at the corners; shelf, ballast, stem and wing roots);
  - `truss.depth_min_m` 6.5 -> 6.7: the old derivation counted a ~1.0 m portal, the piece is 1.2 m, so the portals gave 4.8 m over the road against the 5.0 m of IRC:5 cl.104.4.2.1.
- **Tests:**
  - kit: `bridge_hulls.headroom_hits`, render triangles (not hulls) inside the 5.0 m clearance over 3 wheel lines, rays every 0.1 m across each piece, deck ends included; on every road example plus truss, Bailey and RCC at -5 %, +5 % and +5 % with 20 deg skew; pier caps and abutment seats on one line parallel to the deck (2 cm). Red first (5 fails: truss and Bailey graded), then the 4.8 m portal found by the 0.1 m sampling, green after;
  - break: the graded 2-span truss as built is clear; a portal dropped 2 m is caught. By hand (not kept): +-12 % trusses and Bailey, 3-span truss, skew 20 deg + 5 %: clear, seats on the deck plane (9.1 cm spread before the skew fix).
  - new examples and goldens for road's C++ mirror: `test_truss_2x45p7_gm5` (2 spans, -5 %, one pier) and `test_bailey_ds_30m_gp5` (+5 %, 15 deg skew). `test_truss_45p7` golden changed (depth 6.7); every other golden is unchanged.
- **Totals:** 67 / 787 / 47 / 64.
- **Road's mirror (`HtsBridgeAssembler.cpp` BaTruss / BaBailey, `HtsBridgeParams.cpp` truss.depth_min_m, the abutment line):** same rules; the game takes them on road's next bridge placement. No piece mesh changed, so no FBX re-import.

## 9. Source table (generated from `bridge_params.DIMS`)

Tags:
- **read:** primary text read.
- **ocr:** a scanned primary drawing read through its OCR layer.
- **mem:** from memory, to verify (risk).
- **design:** our value (risk).
- **derived:** arithmetic.

S-numbers are in `claude_temp/bridges/research/standards.md`. The main ones:

| No. | Source | Link |
|---|---|---|
| S1 | IRC:5-2015 | https://law.resource.org/pub/in/bis/irc/irc.gov.in.005.2015.pdf |
| S2 | IRC:5-1998 | — |
| S3 | MoST T-beam plans 1991 | — |
| S4 | MoST slab plans 2000 | — |
| S6 | MoST box culverts 1992 | — |
| S7 | IRC:SP:13-2004 | — |
| S8 | IRC:40-2002 | — |
| S9 | IRC:78-2014 | — |
| S10 | IRC:24-2010 | — |
| S11 | IRC:SP:82-2008 | — |
| S12 | IRC:SP:20-2002 | — |
| S13 | IRC:52-2019 | — |
| S14 | TM 5-277 (1943) | https://archive.org/details/TM5-277 |
| S15 | FM 5-277 (1986) | — |
| S18 | Helvetas, *Trail Bridge Building in the Himalayas*, 2007 | — |
| S19 | ERA trail bridge manual (Nepal SSTB) | — |

| Key | Value | Tag | Source |
|---|---|---|---|
| `gen.lane_single_m` | 4.25 | read | S1 IRC:5-2015 cl.104.3.1: single-lane carriageway >= 4.25 m |
| `gen.lane_two_m` | 7.5 | read | IRC:5-2015 cl.104.3.1; IRC:52-2019 cl.6.2.4: two-lane bridge >= 7.5 m between kerbs (warning below) |
| `gen.std_deck_m` | 12 | ocr | S3 MoST T-beam plans 1991 SD/210: 12.0 m overall, 10.9 m kerb to kerb |
| `gen.rail_kerb_w_m` | 0.55 | ocr | S3 MoST SD/210, 215: 550 kerb + railing each side of the 12 m deck |
| `gen.kerb_h_m` | 0.225 | ocr | S2 IRC:5-1998 Fig.2: kerb 225 (min) high |
| `gen.crash_barrier_w_m` | 0.45 | read | IRC:5-2015 Fig.2 (cl.109.6.3), figure read from the PDF image: base 450 = 50 back batter + 175 top + 225 front |
| `gen.crash_barrier_h_m` | 1.1 | read | IRC:5-2015 Fig.2, bridges without footpath: 1100 = 100 kerb + 250 slope + 750 (Fig.1 with footpath: 900) |
| `gen.crash_barrier_top_m` | 0.175 | read | IRC:5-2015 Figs.1-3: top width 175; New Jersey type (IRC:SP:73-2018 cl.9.7.3, cl.7.17) |
| `gen.railing_h_m` | 1.1 | read | S1 IRC:5-2015 cl.109.7.2.3: railing / parapet >= 1.1 m above the roadway or kerb |
| `gen.rail_gap_max_m` | 0.15 | read | S1 IRC:5-2015 cl.109.7.2.5: bottom gap and infill gaps <= 150 mm |
| `gen.wearing_coat_m` | 0.056 | ocr | S3 MoST SD/200: 6 mm mastic + 50 mm asphaltic concrete, drawn "56 THICK" |
| `gen.crossfall` | 0.025 | ocr | S3 MoST SD/200 section: 2.5 % |
| `gen.min_clearance_m` | 0.15 | read | S1 IRC:5-2015 cl.106.8.2: soffit above HFL >= 150 mm (smallest discharge) |
| `gen.bearing_above_hfl_m` | 0.5 | read | S1 IRC:5-2015 cl.106.8.4 |
| `gen.bridge_min_len_m` | 6 | read | S1 IRC:5-2015 cl.101.6 / 101.13: bridge > 6 m total length, else culvert |
| `gen.skew_pref_deg` | 30 | read | S1 IRC:5-2015 cl.105.3.3: skew preferably <= 30 deg (warning above) |
| `gen.max_skew_deg` | 45 | design | hard limit of the kit (MoST skew slab plans stop at 30-45 deg [mem]) |
| `gen.max_gradient` | 0.05 | mem | max gradient on bridges ~5 % (warning above); not read in a code |
| `gen.joint_gap_m` | 0.04 | ocr | S3 MoST SD/200 note: expansion joint 40 mm gap between concrete faces |
| `rcc.slab_span_min_m` | 3 | read | S7 SP:13 Plate 9: solid slab 3-10 m |
| `rcc.slab_span_max_m` | 10 | read | S7 SP:13 Plate 9 |
| `rcc.slab_depth_3_m` | 0.45 | ocr | S7 SP:13 Plate 9 D1 at 3 m |
| `rcc.slab_depth_6_m` | 0.6 | ocr | S7 SP:13 Plate 9 D1 at 6 m |
| `rcc.slab_depth_10_m` | 0.9 | ocr | S7 SP:13 Plate 9 D1 at 10 m |
| `rcc.girder_span_min_m` | 10 | read | S3 MoST 1991 preface: T-beam 10-24 m |
| `rcc.girder_span_max_m` | 24 | read | S3 MoST 1991 preface |
| `rcc.girder_depth_per_span` | 0.08696 | ocr | S3 MoST SD/214: 2080 mm at 24 m (one data point, low confidence) = L / 11.5 |
| `rcc.girder_depth_min_m` | 1 | design | floor of the depth rule at 10 m |
| `rcc.deck_slab_t_m` | 0.22 | mem | deck slab thickness not extracted from S3 (gap); 200-250 mm |
| `rcc.girder_web_m` | 0.3 | ocr | S3 SD/214: "300" and "380" appear on the girder sheet (web / bulb?), low confidence |
| `rcc.girder_bulb_m` | 0.6 | design | bottom bulb width not read |
| `rcc.girder_spacing_m` | 2.65 | ocr | S3 MoST SD/210, 211, 215: 4 girders at 2650 c/c on the 12 m deck |
| `rcc.cantilever_m` | 2.025 | ocr | S3 MoST: outer girder centre 2025 from the deck edge (2 x 2025 + 3 x 2650 = 12000) |
| `rcc.cross_girder_pitch_m` | 6 | ocr | S3 MoST SD/211: cross girders at 6000 c/c (24 m: ends + 3) |
| `rcc.diaphragm_t_m` | 0.25 | mem | cross girder width not read |
| `rcc.bearing_h_m` | 0.1 | mem | elastomeric bearing + pedestal visible height |
| `rcc.pier_top_3_m` | 0.5 | read | S9 IRC:78 cl.710.8.5 / S8 IRC:40 cl.403.11.2: pier top width at 3 m span |
| `rcc.pier_top_6_m` | 1 | read | same, 6 m |
| `rcc.pier_top_12_m` | 1.2 | read | same, 12 m |
| `rcc.pier_top_24_m` | 1.6 | read | same, 24 m |
| `rcc.abut_top_3_m` | 0.4 | read | S9 IRC:78 cl.710.8.5: abutment top width at 3 m span |
| `rcc.abut_top_6_m` | 0.75 | read | same, 6 m |
| `rcc.abut_top_12_m` | 1 | read | same, 12 m |
| `rcc.abut_top_24_m` | 1.3 | read | same, 24 m |
| `rcc.pier_wall_t_m` | 1.2 | derived | pier piece modelled at the 12 m top width; scaled X to the span rule |
| `rcc.pier_cap_h_m` | 1 | design | cap depth: code minimum 0.2 m (S9 cl.710.8.2), 1.0 m from photos of river piers |
| `rcc.abut_seat_m` | 0.75 | design | bearing shelf from the deck end to the front face |
| `rcc.abut_wall_t_m` | 1.2 | design | stem thickness (the code gives the top width only) |
| `rcc.dirt_wall_t_m` | 0.28 | read | S9 IRC:78 cl.710.6.4: dirt wall >= 0.20 m (0.28 modelled) |
| `rcc.wing_len_m` | 4 | read | S9 IRC:78 cl.710.6.8: cantilever returns <= 4 m |
| `rcc.wing_splay_deg` | 45 | read | S9 IRC:78 cl.710.6.9: wing walls splayed 45 deg on river bridges |
| `rcc.wing_t_m` | 0.45 | read | IRC:SP:13-2004 cl.13.5.9 and IRC:40 cl.403.11.2.3: wing / return wall top width >= 450 mm |
| `rcc.wing_len_per_h` | 1.5 | read | IRC:SP:13-2004 cl.13.5.9: straight return 1.5 x the embankment height (so the wing top follows a 1:1.5 slope) |
| `rcc.wing_len_cap_m` | 6 | design | cap on the wing length: in hill gorges the abutment sits on rock, the bridge height is not an embankment height |
| `rcc.wing_above_fill_m` | 0.1 | read | IRC:78-2014 cl.710.6.6 (research S9): wing top >= 100 mm above the embankment |
| `rcc.module_m` | 2 | design | kit module length (tiles are placed, not stretched) |
| `arch.span_max_m` | 45 | design | kit limit; the real Kosi arch is 30.80 m (PWD register, env-gap A3). IRC:40 cl.403.13 bans NEW arches > 6 m in zones IV-V |
| `arch.rise_per_span` | 0.25 | read | IRC:SP:13-2004 Table 14.2 / Fig.14.1: rise of arch one quarter of span; Plate 6 rise 1500 / 2250 mm |
| `arch.ring_6m_m` | 0.535 | ocr | S7 SP:13 Plate 6: ring ~535 mm at 6 m span, R 3.75 m |
| `arch.ring_r_ref_m` | 3.75 | read | IRC:SP:13-2004 Plate 6: radius of centre line 3750 mm (6 m), 5625 mm (9 m) |
| `arch.cushion_min_m` | 0.5 | read | S8 IRC:40 cl.403.3.2: cushion over the crown >= 0.5 m |
| `arch.parapet_t_m` | 0.45 | read | IRC:SP:13-2004 cl.13.5.1: parapet 450 mm top width; on hill roads pipe culverts also get parapets |
| `arch.coping_t_m` | 0.15 | read | S8 IRC:40 cl.403.15: coping >= 150 mm |
| `arch.voussoir_len_m` | 0.45 | design | voussoir length along the intrados (not found) |
| `arch.spandrel_t_m` | 0.75 | design | spandrel wall thickness (not found) |
| `arch.spandrel_strip_m` | 0.25 | design | kit module width of the spandrel stacks (0.25: the step below the extrados stays inside the ring) |
| `truss.span_min_m` | 25 | design | kit range (no code range) |
| `truss.span_max_m` | 100 | design | kit range |
| `truss.clear_h_m` | 5 | read | S1 IRC:5-2015 cl.104.4.2.1: 5.0 m vertical clearance (non-urban), applies between end posts (S2 Fig.3) |
| `truss.depth_per_span` | 0.125 | design | span / 8, inside the code minimum below |
| `truss.depth_min_per_span` | 0.1 | read | IRC:24-2010 cl.504.4(a): truss depth preferably >= 1/10 of the effective span |
| `truss.depth_max_per_spacing` | 3 | read | IRC:24-2010 cl.504.4: effective depth <= 3 x the distance between girder centres |
| `truss.spacing_min_per_span` | 0.05 | read | IRC:24-2010 cl.504.3: girder centres >= 1/20 of the span |
| `truss.depth_min_m` | 6.7 | derived | clearance 5.0 (truss.clear_h_m) + the 1.2 m portal piece + road 0.5 m above the bottom chord centre; 6.5 gave 4.8 m under the portals |
| `truss.panel_m` | 5.5 | mem | panel ~ depth, 5-8 m typical: design value, risk |
| `bailey.panel_m` | 3.048 | read | S14 TM 5-277 par.7: panel 10 ft pin centres |
| `bailey.panel_h_m` | 1.549 | read | S14 TM 5-277 par.7: 5 ft 1 in |
| `bailey.panel_t_m` | 0.178 | read | S14 TM 5-277 par.7: 7 in |
| `bailey.roadway_m` | 3.277 | read | S14 TM 5-277 par.2a: 10 ft 9 in clear roadway (M1) |
| `bailey.footwalk_m` | 0.762 | read | S14 par.2a: 2 ft 6 in footwalk outside each truss |
| `bailey.transom_pitch_m` | 1.524 | read | S14 / S15: transoms every 5 ft |
| `bailey.transom_len_m` | 5.486 | read | S14 par.9: 10 in I-beam, 18 ft |
| `bailey.transom_d_m` | 0.254 | read | S14 par.9: 10 in deep, 4.5 in flange |
| `bailey.stringers` | 5 | read | S14 par.17: 5 per bay (3 plain + 2 button), 3 x 4 in I-beams |
| `bailey.chess_w_m` | 0.222 | read | S14 par.18: chess 8 3/4 x 2 in x 11 ft 11 in, 13 per bay |
| `bailey.chess_t_m` | 0.051 | read | S14 par.18 |
| `bailey.chess_len_m` | 3.632 | read | S14 par.18 |
| `bailey.span_max_m` | 54.9 | read | S14 TM 5-277 par.1: up to 180 ft |
| `jhula.span_max_m` | 350 | read | S18: longest Nepal suspended bridge 350 m |
| `jhula.sag_ratio_min` | 0.045 | read | S19 F2.5: suspended type sag L/22 (spans > 80 m) |
| `jhula.sag_ratio_max` | 0.14 | read | S19 F3: suspension type main cable sag 0.075-0.14 L |
| `jhula.walkway_m` | 1.06 | read | S18 Annex II: SSTB suspension type walkway 1.06 m (LSTB 1.2 m) |
| `jhula.hanger_pitch_m` | 1.2 | read | S18 Annex II: suspenders at 1.20 m |
| `jhula.cable_d_m` | 0.032 | read | S19 F2.3.2: ropes 26 / 32 mm (7 x 19) |
| `jhula.tower_h_ref_m` | 5.5 | ocr | S19 Table F.3.1: 5.50 m steel tower for ~60 m spans |
| `jhula.handrail_h_m` | 1.1 | design | not found in S18 / S19 (gap): IRC:5 railing height used |
| `jhula.freeboard_m` | 5 | read | S18 / S19: freeboard over HFL >= 5 m |
| `culv.pipe_d_min_m` | 0.9 | read | IRC:SP:48-2023 cl.2.10.5.2(a): pipes not less than 90 cm, preferably 100-120 cm |
| `culv.pipe_fall_min` | 0.03333 | read | IRC:SP:48-2023 cl.2.10.5.2(a): pipe gradient not flatter than 1 in 30 |
| `culv.pipe_d_np3_m` | 1 | read | IRC:SP:13-2004 cl.1.3.2, 13.3.3: NP3 / NP4 pipes, standard drawings for 1000 mm |
| `culv.pipe_d_np4_m` | 1.2 | read | S7 SP:13 cl.13.3.3 (NP4 1200 mm) |
| `culv.pipe_len_m` | 2.5 | mem | IS 458 pipe length 2.5 m |
| `culv.pipe_wall_m` | 0.125 | mem | NP4 1200 pipe wall; the value of env-gap's SM_HTS_Rd_Culvert_Head_D1200 opening (OD 1.45), so pipe and headwall meet |
| `culv.cushion_min_m` | 0.6 | read | IRC:SP:13-2004 cl.13.3.3: top of pipe to road >= 600 mm; IRC:SP:48-2023 cl.2.10.5.2(a): 60 cm |
| `culv.box_span_max_m` | 8 | read | IRC:SP:13-2004 cl.14.5: single cell box up to 8 m opening |
| `culv.box_wall_2_m` | 0.36 | ocr | S6 MoST 1992 SD/107: 2 x 2 members ~350-380 mm (column order unconfirmed) |
| `culv.box_wall_3_m` | 0.42 | ocr | S6 SD/107: 3 x 3 420 / 420 / 420 |
| `cause.vented_low_max_m` | 1.2 | read | S11 SP:82 cl.3.2.2: low vented causeway < 1.2 m above the bed (max 1.5) |
| `cause.vented_high_max_m` | 3 | read | S11 SP:82 cl.3.2.2: high vented 1.5-3.0 m |
| `cause.cutoff_up_m` | 1 | read | IRC:SP:48-1998 Fig 8.15 (env-gap standards S10): cut-off >= 1 m upstream |
| `cause.cutoff_down_m` | 2 | read | IRC:SP:48-1998 Fig 8.15: >= 2 m downstream; SP:48-2023 cl.2.10.4 ford trench 1-1.2 m; (bridges with rigid flooring: SP:13-2004 cl.20.1.2.3 curtain walls 2 / 2.5 m) |
| `cause.kerb_l_m` | 0.5 | read | S12 SP:20 cl.7.8.1: kerb block 500 x 250 x 300, 1.5 m runs with 0.3 m gaps |
| `cause.post_d_m` | 0.3 | read | IRC:SP:48 Fig 8.15 (env-gap standards S10): guard post 0.30 dia |

## 10. Pieces (from bridge_kit_manifest.json; every piece also exists as <name>_Old)

| Piece | Group | Size x / y / z (m) | Tris | Free-scale axes | Note |
|---|---|---|---|---|---|
| SM_HTS_Br_AbutBallast_W2_1m | stack | 0.28 / 2 / 1 | 56 | z | ballast (dirt) wall above the shelf, behind the deck end: x -0.30..0, 1 m module, stack from the shelf up to the road |
| SM_HTS_Br_AbutShelf_W2 | stack | 1.5 / 2 / 1 | 116 | z | abutment bearing shelf 2 m wide (across Y), front face at x = +0.75, 1 m deep; origin at the deck end line on the shelf top; tile across the width |
| SM_HTS_Br_AbutStem_W2_1m | stack | 1.2 / 2 / 1 | 80 | z | abutment stem below the shelf: front face at x = +0.75, 1.2 m thick, 1 m module |
| SM_HTS_Br_ArchPier_1m | stack | 2 / 12.99 / 1 | 272 | x,y,z | masonry arch pier with pointed cutwaters, 1 m module, 2.0 m thick along X, 10 m across with 1.5 m cutwaters; origin top centre; X and Y scale to the bridge (risk: stretched texture on narrow decks) |
| SM_HTS_Br_BaileyChess | bailey | 3.048 / 3.632 / 0.191 | 2180 | - | Bailey chess (deck planks) of one bay: 13 timber planks 0.222 x 0.051 x 3.632 m (TM 5-277 par.18) + 2 ribbands (4 x 5.5 in); origin bay start, centre, deck top = 0 |
| SM_HTS_Br_BaileyEndPost | bailey | 0.5 / 0.4 / 1.837 | 104 | - | Bailey end post 1.727 m high (FM 5-277), at the bearing; origin bottom centre |
| SM_HTS_Br_BaileyPanel | bailey | 3.048 / 0.178 / 1.549 | 764 | - | Bailey panel 3.048 x 1.549 x 0.178 m (TM 5-277 par.7): chords of two channels, end and intermediate verticals, diagonals (member layout from photos, sizes read); origin = bottom of the bottom chord at the male end, centre of the thickness |
| SM_HTS_Br_BaileyRamp | bailey | 3.037 / 3.632 / 0.495 | 2028 | - | Bailey ramp bay: 3 x 5 in beams 3.048 m + chess, tapered (FM 5-277); origin at the bridge end, deck top, running down along -X to the ground |
| SM_HTS_Br_BaileyStringers | bailey | 3.048 / 3.053 / 0.102 | 380 | - | Bailey stringers of one bay: 5 x 4 in I-beams 3.048 m (TM 5-277 par.17), the outer two "button" stringers; origin bay start, centre, top |
| SM_HTS_Br_BaileyTransom | bailey | 0.114 / 5.486 / 0.254 | 312 | - | Bailey transom: 10 in (0.254 m) I-beam, 5.486 m long across the bridge (TM 5-277 par.9); origin centre top |
| SM_HTS_Br_Bearing | deck | 0.6 / 0.7 / 0.1 | 88 | - | elastomeric bearing on a pedestal; origin = top centre (girder soffit) |
| SM_HTS_Br_BoxCell_2x2_1m | culvert | 2.72 / 1 / 2.72 | 272 | - | RCC box culvert cell 2 x 2 m clear, members 0.36 m (MoST 1992 SD/107, OCR), 1 m along the barrel (Y); origin = top slab top, centre of the opening, module start |
| SM_HTS_Br_BoxCell_3x3_1m | culvert | 3.84 / 1 / 3.84 | 368 | - | RCC box culvert cell 3 x 3 m clear, members 0.42 m (MoST 1992 SD/107, OCR), 1 m along the barrel (Y); origin = top slab top, centre of the opening, module start |
| SM_HTS_Br_Cable_1m | jhula | 1 / 0.032 / 0.028 | 20 | x | main / handrail cable 1 m segment, 32 mm wire rope (S19), free scale X (segment length); origin at the segment start, along +X |
| SM_HTS_Br_CauseCutoff_D2_L2 | culvert | 2 / 0.3 / 2.3 | 136 | - | downstream causeway cut-off wall, 2 m module, 0.3 m thick, 2.0 m below the slab (IRC:SP:48 Fig 8.15: >= 2 m d/s); origin at the slab edge |
| SM_HTS_Br_CauseCutoff_L2 | culvert | 2 / 0.3 / 1.3 | 96 | - | causeway cut-off wall along the up / downstream edge, 2 m module, 0.3 m thick, 1.0 m below the slab (SP:48 Fig 8.15: cut-off >= 1 m u/s); origin at the slab edge |
| SM_HTS_Br_CauseKerb_L1p5 | culvert | 1.5 / 0.25 / 0.3 | 60 | - | submersible kerb run 1.5 m x 0.25 x 0.30 m (SP:20 cl.7.8.1: 1.5 m runs, 0.3 m gaps); origin run start at the slab edge |
| SM_HTS_Br_CauseSlab_2x2 | culvert | 2 / 2 / 0.3 | 96 | - | causeway slab tile 2 x 2 m, 0.3 m concrete (75 mm concrete wearing coat on top, SP:20 cl.7.4) on the bed; origin tile start, centre, top = road |
| SM_HTS_Br_CauseVent_D1p0_2x2 | culvert | 2 / 2 / 1.35 | 280 | - | vented causeway cell 2 m along the road: concrete body with one NP3 1.0 m pipe vent across the road (SP:82 cl.3.2.2, SP:13 cl.13.3.3), 1.35 m deep; 2 m across (tile across the road); origin top centre-start |
| SM_HTS_Br_CrashBarrier_L2 | edge | 2 / 0.45 / 1.176 | 136 | - | RCC crash barrier (New Jersey face) 2 m module; origin at the deck edge, body to -Y; right side = turn 180 deg about Z and start at x + 2 |
| SM_HTS_Br_DeckSlab_2x2 | deck | 2 / 2 / 0.22 | 96 | - | slab tile 2 x 2 m; tile along X and across Y; scale 0.8-1.25 to fit |
| SM_HTS_Br_DeckWear_2x2 | deck | 2 / 2 / 0.056 | 96 | - | asphalt wearing coat tile 2 x 2 m (only where the road mesh does not run over the bridge) |
| SM_HTS_Br_Diaphragm_D0p9 | deck | 0.25 / 2 / 0.9 | 76 | - | cross girder between two T-beams: 2.0 m nominal clear gap across Y, 0.9 m deep below the slab, origin at the gap centre on the slab soffit; scale Y to the gap |
| SM_HTS_Br_Diaphragm_D1p5 | deck | 0.25 / 2 / 1.5 | 96 | - | cross girder between two T-beams: 2.0 m nominal clear gap across Y, 1.5 m deep below the slab, origin at the gap centre on the slab soffit; scale Y to the gap |
| SM_HTS_Br_Girder_D1p2_L2 | deck | 2 / 0.6 / 1 | 156 | - | RCC T-beam web, overall depth 1.2 m (span / 12); 2 m module along X; scale Z 0.85-1.15 |
| SM_HTS_Br_Girder_D1p6_L2 | deck | 2 / 0.6 / 1.4 | 176 | - | RCC T-beam web, overall depth 1.6 m (span / 12); 2 m module along X; scale Z 0.85-1.15 |
| SM_HTS_Br_Girder_D2_L2 | deck | 2 / 0.6 / 1.8 | 176 | - | RCC T-beam web, overall depth 2.0 m (span / 12); 2 m module along X; scale Z 0.85-1.15 |
| SM_HTS_Br_Hanger_1m | jhula | 0.014 / 0.016 / 1 | 20 | z | suspender (hanger) rod 16 mm (S18), 1 m, free scale Z; origin at the bottom (deck crossbeam end), up +Z |
| SM_HTS_Br_JhulaAnchor | jhula | 2 / 3 / 1.5 | 216 | - | cable anchorage block (concrete + masonry, S18), 2.0 x 3.0 x 1.5 m; origin top front centre |
| SM_HTS_Br_JhulaTower_H10 | jhula | 1.72 / 3.4 / 11.18 | 1420 | - | masonry portal tower (Kumaon type, photo B01): whitewashed pylon with an arched gateway over the walkway, cable saddles on top; 10 m high, 3.2 m wide (photo, design); origin = walkway level at the tower centre; scale Z 0.8-1.25 |
| SM_HTS_Br_JhulaTower_H6 | jhula | 1.4 / 3.4 / 7.18 | 956 | - | masonry portal tower (Kumaon type, photo B01): whitewashed pylon with an arched gateway over the walkway, cable saddles on top; 6 m high, 3.2 m wide (photo, design); origin = walkway level at the tower centre; scale Z 0.8-1.25 |
| SM_HTS_Br_MasonryBlock_2x2_1m | stack | 2 / 2 / 1 | 128 | z | masonry block 2 x 2 m in plan, 1 m module: abutment and approach mass of arch bridges; origin = road level at centre-start (x 0..2), the block hangs one wearing coat below it |
| SM_HTS_Br_MasonryParapet_L2 | edge | 2 / 0.57 / 1.4 | 248 | - | masonry parapet 2 m (0.45 m thick, SP:13 cl.13.5.1) with a 0.15 m coping (IRC:40 cl.403.15) and a string course at road level; origin at the deck edge |
| SM_HTS_Br_MasonryWingCap_0p5 | stack | 0.5 / 0.6 / 0.333 | 20 | - | wing wall cap: wedge 0.5 m long rising 1 in 1.5 toward the abutment (the embankment slope), 0.60 m thick; sits on the wing column top; origin = the column top at its near (high) edge, x = 0; it covers x -0.5..0 |
| SM_HTS_Br_MasonryWingCol_0p5_1m | stack | 0.5 / 0.6 / 1 | 20 | z | wing wall column 0.5 m along -X, 0.60 m thick, 1 m module; origin top front centre; the generators stack one column per 0.5 m of the wing (length 1.5 x height, top on the 1:1.5 embankment + 0.1 m: IRC:SP:13-2004 cl.13.5.9, IRC:78 cl.710.6.6), splayed 45 deg |
| SM_HTS_Br_PierBase_L5 | stack | 2.4 / 6.2 / 1 | 344 | x,z | well cap / footing seen at the bed: pier plan + 0.6 m each way, 1 m module, origin top centre |
| SM_HTS_Br_PierBase_L8 | stack | 2.4 / 9.2 / 1 | 600 | x,z | well cap / footing seen at the bed: pier plan + 0.6 m each way, 1 m module, origin top centre |
| SM_HTS_Br_PierCap_L6 | stack | 1.8 / 6 / 1 | 260 | z | pier cap beam 6 m across the road, 1.8 m along it, 1.0 m deep with a chamfered soffit; origin top centre (bearing seat) |
| SM_HTS_Br_PierCap_L9 | stack | 1.8 / 9 / 1 | 452 | z | pier cap beam 9 m across the road, 1.8 m along it, 1.0 m deep with a chamfered soffit; origin top centre (bearing seat) |
| SM_HTS_Br_PierWall_L5_1m | stack | 1.2 / 5 / 1 | 192 | x,z | solid wall pier with round cutwaters, 1 m module; plan 5 m across the road x 1.2 m; origin top centre; stack down to the bed; X scales to the IRC:78 top width |
| SM_HTS_Br_PierWall_L8_1m | stack | 1.2 / 8 / 1 | 192 | x,z | solid wall pier with round cutwaters, 1 m module; plan 8 m across the road x 1.2 m; origin top centre; stack down to the bed; X scales to the IRC:78 top width |
| SM_HTS_Br_PipeBarrel_D1_L2p5 | culvert | 1.25 / 2.5 / 1.25 | 400 | - | RCC pipe NP3 (IS 458), D 1.0 m, wall 0.125 m (= env-gap headwall), 2.5 m long (IS 458 [mem]) along Y; origin = invert centre at the start |
| SM_HTS_Br_PipeBarrel_D1p2_L2p5 | culvert | 1.45 / 2.5 / 1.45 | 400 | - | RCC pipe NP4 (IS 458), D 1.2 m, wall 0.125 m (= env-gap headwall), 2.5 m long (IS 458 [mem]) along Y; origin = invert centre at the start |
| SM_HTS_Br_RailPost | edge | 0.1 / 0.2 / 0.875 | 44 | - | end post of the RCC railing (x = 0 .. 0.1) |
| SM_HTS_Br_RccRailing_L2 | edge | 2 / 0.55 / 1.176 | 228 | - | old-style RCC post-and-rail railing on a safety kerb, 2 m module (post at x = 0; add one SM_HTS_Br_RailPost at the far end) |
| SM_HTS_Br_SolidSlab_D0p5_2x2 | deck | 2 / 2 / 0.5 | 96 | - | solid RCC slab deck tile, depth 0.5 m (span / 12); scale Z 0.8-1.25 to the span |
| SM_HTS_Br_SolidSlab_D0p8_2x2 | deck | 2 / 2 / 0.8 | 96 | - | solid RCC slab deck tile, depth 0.8 m (span / 12); scale Z 0.8-1.25 to the span |
| SM_HTS_Br_Spandrel_0p25_1m_U0 | arch | 0.25 / 0.75 / 1 | 20 | z | spandrel wall strip 0.25 m along X (UV variant 0 of 8: place it at strip index mod 8), 0.75 m thick (body to -Y from the face), 1 m module; origin top front corner on the face; stack from the road down to the extrados |
| SM_HTS_Br_Spandrel_0p25_1m_U1 | arch | 0.25 / 0.75 / 1 | 20 | z | spandrel wall strip 0.25 m along X (UV variant 1 of 8: place it at strip index mod 8), 0.75 m thick (body to -Y from the face), 1 m module; origin top front corner on the face; stack from the road down to the extrados |
| SM_HTS_Br_Spandrel_0p25_1m_U2 | arch | 0.25 / 0.75 / 1 | 20 | z | spandrel wall strip 0.25 m along X (UV variant 2 of 8: place it at strip index mod 8), 0.75 m thick (body to -Y from the face), 1 m module; origin top front corner on the face; stack from the road down to the extrados |
| SM_HTS_Br_Spandrel_0p25_1m_U3 | arch | 0.25 / 0.75 / 1 | 20 | z | spandrel wall strip 0.25 m along X (UV variant 3 of 8: place it at strip index mod 8), 0.75 m thick (body to -Y from the face), 1 m module; origin top front corner on the face; stack from the road down to the extrados |
| SM_HTS_Br_Spandrel_0p25_1m_U4 | arch | 0.25 / 0.75 / 1 | 20 | z | spandrel wall strip 0.25 m along X (UV variant 4 of 8: place it at strip index mod 8), 0.75 m thick (body to -Y from the face), 1 m module; origin top front corner on the face; stack from the road down to the extrados |
| SM_HTS_Br_Spandrel_0p25_1m_U5 | arch | 0.25 / 0.75 / 1 | 20 | z | spandrel wall strip 0.25 m along X (UV variant 5 of 8: place it at strip index mod 8), 0.75 m thick (body to -Y from the face), 1 m module; origin top front corner on the face; stack from the road down to the extrados |
| SM_HTS_Br_Spandrel_0p25_1m_U6 | arch | 0.25 / 0.75 / 1 | 20 | z | spandrel wall strip 0.25 m along X (UV variant 6 of 8: place it at strip index mod 8), 0.75 m thick (body to -Y from the face), 1 m module; origin top front corner on the face; stack from the road down to the extrados |
| SM_HTS_Br_Spandrel_0p25_1m_U7 | arch | 0.25 / 0.75 / 1 | 20 | z | spandrel wall strip 0.25 m along X (UV variant 7 of 8: place it at strip index mod 8), 0.75 m thick (body to -Y from the face), 1 m module; origin top front corner on the face; stack from the road down to the extrados |
| SM_HTS_Br_SteelRailing_L2 | edge | 2 / 0.45 / 1.176 | 264 | - | steel pipe railing on a 0.225 m kerb inside a truss (IRC:5 1.1 m), 2 m module, posts at x = 0; origin at the kerb outer edge |
| SM_HTS_Br_TrussEnd | truss | 6.093 / 0.7 / 7.701 | 476 | - | truss end panel: inclined end post from the bearing to the first top panel point, bottom chord; origin as the panels |
| SM_HTS_Br_TrussEndPost | truss | 0.8 / 0.7 / 7.8 | 328 | - | vertical end post of a lattice truss (0.5 x 0.45 m box, full depth + bearing shoe); origin bottom chord centre |
| SM_HTS_Br_TrussFloorBeam | truss | 0.3 / 1 / 0.75 | 120 | y | floor beam (cross girder) between the trusses at a panel point, 1 m long across Y (free scale Y), 0.9 m deep under the deck; origin centre at the bottom chord level |
| SM_HTS_Br_TrussPanel_Lattice | truss | 5.5 / 0.44 / 7.5 | 848 | - | lattice truss panel (photo B11 Tandi: parallel chords, crossed diagonals in every panel, vertical end posts); 5.5 x 7.0 m, scale X / Z 0.8-1.25; origin as the other panels |
| SM_HTS_Br_TrussPanel_Pratt | truss | 5.65 / 0.44 / 7.5 | 720 | - | Pratt truss panel of one side truss: 5.5 m x 7.0 m between chord centres (scale X / Z 0.8-1.25), chords, vertical at x = 0 + diagonal; origin = bottom chord centre at the panel start, members symmetric about y = 0; second half of the span = turned 180 deg |
| SM_HTS_Br_TrussPanel_Warren | truss | 5.5 / 0.44 / 7.5 | 564 | - | Warren truss panel of one side truss: 5.5 m x 7.0 m between chord centres (scale X / Z 0.8-1.25), chords, diagonal only; origin = bottom chord centre at the panel start, members symmetric about y = 0; second half of the span = turned 180 deg |
| SM_HTS_Br_TrussPortal | truss | 0.36 / 1 / 1.35 | 140 | y | portal frame between the end posts: portal strut + knee braces, 1 m across (free scale Y), 1.2 m deep; origin at the top chord level, centre |
| SM_HTS_Br_TrussTopBracing | truss | 5.528 / 1.056 / 0.3 | 372 | y,x | top lateral bracing of one bay: strut at x = 0 + X diagonals in the top chord plane; 1 m across (free scale Y), panel long (scale X); origin top chord level, centre |
| SM_HTS_Br_TrussVertical | truss | 0.3 / 0.36 / 6.5 | 156 | - | truss vertical (the centre vertical of a Pratt span, and end-panel hangers) |
| SM_HTS_Br_Voussoir_D0p6_W2 | arch | 0.517 / 2 / 0.6 | 76 | - | voussoir course 2 m across the barrel, ring 0.6 m, wedge for R 4 m; origin intrados centre; X along the arc, Z radial; scale Z to the ring |
| SM_HTS_Br_Voussoir_D0p9_W2 | arch | 0.495 / 2 / 0.9 | 76 | - | voussoir course 2 m across the barrel, ring 0.9 m, wedge for R 9 m; origin intrados centre; X along the arc, Z radial; scale Z to the ring |
| SM_HTS_Br_Voussoir_D1p2_W2 | arch | 0.484 / 2 / 1.2 | 96 | - | voussoir course 2 m across the barrel, ring 1.2 m, wedge for R 16 m; origin intrados centre; X along the arc, Z radial; scale Z to the ring |
| SM_HTS_Br_WalkDeck_Steel_1p2 | jhula | 1.2 / 1.3 / 1.2 | 332 | - | walkway bay 1.2 m (suspender pitch, S18): steel crossbeam + steel deck plates 1.06 m wide (S18 SSTB) with toe angles, handrail posts and mesh frame 1.1 m (design); origin bay start, centre, deck top = 0; scale Y to the walkway width |
| SM_HTS_Br_WingCap_0p5 | stack | 0.5 / 0.45 / 0.333 | 20 | - | wing wall cap: wedge 0.5 m long rising 1 in 1.5 toward the abutment (the embankment slope), 0.45 m thick; sits on the wing column top; origin = the column top at its near (high) edge, x = 0; it covers x -0.5..0 |
| SM_HTS_Br_WingCol_0p5_1m | stack | 0.5 / 0.45 / 1 | 20 | z | wing wall column 0.5 m along -X, 0.45 m thick, 1 m module; origin top front centre; the generators stack one column per 0.5 m of the wing (length 1.5 x height, top on the 1:1.5 embankment + 0.1 m: IRC:SP:13-2004 cl.13.5.9, IRC:78 cl.710.6.6), splayed 45 deg |

## Readable generator graphs (producer 31 Oct; committed 1 Nov)

- **What changed:** each generator's top-level graph is now its parameters plus one group node per piece row. Each row sits inside a labelled frame that names its source as "<clause> | <part>". The formulas live inside the row groups, so no Math node is left at the top level. `hts_gn.py` folds constants (Math-node rules), keeps exact identities, shares nodes and lays out the frames.
- **Node counts** (before -> top level / total including the row groups): RCC 1,245 -> 22 / 800; Truss 1,347 -> 25 / 839; Arch 898 -> 17 / 507; Bailey 853 -> 17 / 480; Culvert 727 -> 18 / 615; Jhula 371 -> 13 / 246.
- **Same bridges:** every golden list regenerates byte-identical (12 / 12, including the graded truss and Bailey of 248deb539), so road's C++ assembler is untouched.
- **Tests:** readability checks in `check_bridge_kit.py` (at most 40 top-level nodes, no Math node at the top, every row in a frame that cites a source); they were red on the old generators (18 failures). `check_bridge_blend.py` gains an `HTS_BLEND_CLEAN=1` mode for the producer's review file, built by `make_review_blend.py`.
- **Pictures:** `Docs/Benchmarks/2026-10-31_bridge_graphs/rcc_top.png` (the RCC generator's top level) and `rcc_row_girders.png` (one row group opened).

## STATE AT HANDOVER (31 Oct 18:05, bridge-builder, spend 81 %):
- DONE (not pushed): bcf0ae8e7 (the Kosi abutment fill one wearing coat below the asphalt: z-fight fix); 248deb539 (truss / Bailey frames on the deck gradient, truss piers on the deck seat line, the skewed abutment line on the deck plane, truss.depth_min_m 6.7, the headroom check, graded goldens), mirrored by road in 2de68bc41 (goldens 774/774), in the level from level24. The +10 cm joints were road's 4 m kit offset (G14n 7ad3e75cc), not the kit. Tests 67 / 787 / 47 / 64.
- NEXT 1, packaged 3-bridge drive (#16), after road reports look24: regenerate the routes (`python claude_temp/bridges/drive/make_routes.py <look24 dir> claude_temp/bridges/drive/routes 357309432 238411780 304308412`), then `bash claude_temp/bridges/drive/chain_package_drive.sh --check`, then `--run` (one lock: the 2 MasonryBlock uasset re-import via claude_temp/bridges/kosi_fix/block_fix_main.sh, the corridor-only cook (Kumaon CLOSED, stop on /Maps/Kumaon or FurnCells), the 3 drives at 40 km/h with wheel heights). Report per bridge with wheel heights + one frame beside a real photo; commit the 2 MasonryBlock uassets (LFS, safe private-index pattern).
- NEXT 2, readable graphs (#18), only after the drive passes: copy the files listed in claude_temp/bridges/readable/STAGE.md (stage already carries 248deb539: golden_new2 12/12 identical, suite 67 / 805 / 47 / 64), run the suite, commit.
- NEXT 3, masonry stone finish (#22, Sun 1 Nov 14:00): irregular courses, stains, joint plants on about 20 stone meshes + M_HTS_Infra_Stone with env-gap; A/B in engine (visual review image 12 (a)).
- Tools: claude_temp/bridges/kosi_fix/probe_joints.py (road's joint probe in Blender), claude_temp/bridges/truss_grad/ (render_tandi.py before/after, try_break.py, sheets in frames/). Memory: bridge-kit-2026-10-31.md.
