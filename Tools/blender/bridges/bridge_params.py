"""Bridge parameter files (hts_bridge/1): the numbers of the kit with their sources, the validator and the derived values the assemblers use.
Pure Python (no bpy): the Blender kit, its tests and the doc generator import it; road-real-scale's C++ reads the same JSON (schema: data/bridge_params.schema.json).

Every number of the kit is in DIMS as (value, tag, source). Tags: read = primary text read (clause given); snippet = search snippet / secondary page;
ocr = a scanned primary drawing read through its OCR layer (the number is real, its label uncertain); photo = measured from a CC reference photo; mem = from memory, to verify; design = no source found, our value (listed as a risk in Docs/BRIDGE_KIT.md);
derived = arithmetic of other entries. Research notes: claude_temp/bridges/research/standards.md (S-numbers there)."""
import json, math, os

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = next((d for d in (os.path.join(HERE, 'data'), os.path.normpath(os.path.join(HERE, '..', '..', '..', 'Data', 'Bridges'))) if os.path.isdir(d)), os.path.join(HERE, 'data'))   # assets/bridges/data, or the repo's Data/Bridges from Tools/blender/bridges
SCHEMA_FILE = os.path.join(DATA, 'bridge_params.schema.json')
KOSI_FILE = os.path.join(DATA, 'kosi_357309432.json')
SCHEMA_ID = 'hts_bridge/1'
TAGS = ('read', 'ocr', 'snippet', 'photo', 'mem', 'design', 'derived')

DIMS = {
    # ---- general (IRC:5-2015 = S1, IRC:5-1998 = S2, MoST standard plans S3 / S4)
    'gen.lane_single_m':       (4.25, 'read', 'S1 IRC:5-2015 cl.104.3.1: single-lane carriageway >= 4.25 m'),
    'gen.lane_two_m':          (7.5, 'read', 'IRC:5-2015 cl.104.3.1; IRC:52-2019 cl.6.2.4: two-lane bridge >= 7.5 m between kerbs (warning below)'),
    'gen.std_deck_m':          (12.0, 'ocr', 'S3 MoST T-beam plans 1991 SD/210: 12.0 m overall, 10.9 m kerb to kerb'),
    'gen.rail_kerb_w_m':       (0.55, 'ocr', 'S3 MoST SD/210, 215: 550 kerb + railing each side of the 12 m deck'),
    'gen.kerb_h_m':            (0.225, 'ocr', 'S2 IRC:5-1998 Fig.2: kerb 225 (min) high'),
    'gen.crash_barrier_w_m':   (0.45, 'read', 'IRC:5-2015 Fig.2 (cl.109.6.3), figure read from the PDF image: base 450 = 50 back batter + 175 top + 225 front'),
    'gen.crash_barrier_h_m':   (1.10, 'read', 'IRC:5-2015 Fig.2, bridges without footpath: 1100 = 100 kerb + 250 slope + 750 (Fig.1 with footpath: 900)'),
    'gen.crash_barrier_top_m': (0.175, 'read', 'IRC:5-2015 Figs.1-3: top width 175; New Jersey type (IRC:SP:73-2018 cl.9.7.3, cl.7.17)'),
    'gen.railing_h_m':         (1.10, 'read', 'S1 IRC:5-2015 cl.109.7.2.3: railing / parapet >= 1.1 m above the roadway or kerb'),
    'gen.rail_gap_max_m':      (0.15, 'read', 'S1 IRC:5-2015 cl.109.7.2.5: bottom gap and infill gaps <= 150 mm'),
    'gen.wearing_coat_m':      (0.056, 'ocr', 'S3 MoST SD/200: 6 mm mastic + 50 mm asphaltic concrete, drawn "56 THICK"'),
    'gen.crossfall':           (0.025, 'ocr', 'S3 MoST SD/200 section: 2.5 %'),
    'gen.min_clearance_m':     (0.15, 'read', 'S1 IRC:5-2015 cl.106.8.2: soffit above HFL >= 150 mm (smallest discharge)'),
    'gen.bearing_above_hfl_m': (0.50, 'read', 'S1 IRC:5-2015 cl.106.8.4'),
    'gen.bridge_min_len_m':    (6.0, 'read', 'S1 IRC:5-2015 cl.101.6 / 101.13: bridge > 6 m total length, else culvert'),
    'gen.skew_pref_deg':       (30.0, 'read', 'S1 IRC:5-2015 cl.105.3.3: skew preferably <= 30 deg (warning above)'),
    'gen.max_skew_deg':        (45.0, 'design', 'hard limit of the kit (MoST skew slab plans stop at 30-45 deg [mem])'),
    'gen.max_gradient':        (0.05, 'mem', 'max gradient on bridges ~5 % (warning above); not read in a code'),
    'gen.joint_gap_m':         (0.04, 'ocr', 'S3 MoST SD/200 note: expansion joint 40 mm gap between concrete faces'),
    # ---- RCC slab / T-beam (S3, S4, S7 IRC:SP:13-2004, S9 IRC:78-2014)
    'rcc.slab_span_min_m':     (3.0, 'read', 'S7 SP:13 Plate 9: solid slab 3-10 m'),
    'rcc.slab_span_max_m':     (10.0, 'read', 'S7 SP:13 Plate 9'),
    'rcc.slab_depth_3_m':      (0.45, 'ocr', 'S7 SP:13 Plate 9 D1 at 3 m'),
    'rcc.slab_depth_6_m':      (0.60, 'ocr', 'S7 SP:13 Plate 9 D1 at 6 m'),
    'rcc.slab_depth_10_m':     (0.90, 'ocr', 'S7 SP:13 Plate 9 D1 at 10 m'),
    'rcc.girder_span_min_m':   (10.0, 'read', 'S3 MoST 1991 preface: T-beam 10-24 m'),
    'rcc.girder_span_max_m':   (24.0, 'read', 'S3 MoST 1991 preface'),
    'rcc.girder_depth_per_span': (1 / 11.5, 'ocr', 'S3 MoST SD/214: 2080 mm at 24 m (one data point, low confidence) = L / 11.5'),
    'rcc.girder_depth_min_m':  (1.0, 'design', 'floor of the depth rule at 10 m'),
    'rcc.deck_slab_t_m':       (0.22, 'mem', 'deck slab thickness not extracted from S3 (gap); 200-250 mm'),
    'rcc.girder_web_m':        (0.30, 'ocr', 'S3 SD/214: "300" and "380" appear on the girder sheet (web / bulb?), low confidence'),
    'rcc.girder_bulb_m':       (0.60, 'design', 'bottom bulb width not read'),
    'rcc.girder_spacing_m':    (2.65, 'ocr', 'S3 MoST SD/210, 211, 215: 4 girders at 2650 c/c on the 12 m deck'),
    'rcc.cantilever_m':        (2.025, 'ocr', 'S3 MoST: outer girder centre 2025 from the deck edge (2 x 2025 + 3 x 2650 = 12000)'),
    'rcc.cross_girder_pitch_m': (6.0, 'ocr', 'S3 MoST SD/211: cross girders at 6000 c/c (24 m: ends + 3)'),
    'rcc.diaphragm_t_m':       (0.25, 'mem', 'cross girder width not read'),
    'rcc.bearing_h_m':         (0.10, 'mem', 'elastomeric bearing + pedestal visible height'),
    'rcc.pier_top_3_m':        (0.50, 'read', 'S9 IRC:78 cl.710.8.5 / S8 IRC:40 cl.403.11.2: pier top width at 3 m span'),
    'rcc.pier_top_6_m':        (1.00, 'read', 'same, 6 m'),
    'rcc.pier_top_12_m':       (1.20, 'read', 'same, 12 m'),
    'rcc.pier_top_24_m':       (1.60, 'read', 'same, 24 m'),
    'rcc.abut_top_3_m':        (0.40, 'read', 'S9 IRC:78 cl.710.8.5: abutment top width at 3 m span'),
    'rcc.abut_top_6_m':        (0.75, 'read', 'same, 6 m'),
    'rcc.abut_top_12_m':       (1.00, 'read', 'same, 12 m'),
    'rcc.abut_top_24_m':       (1.30, 'read', 'same, 24 m'),
    'rcc.pier_wall_t_m':       (1.2, 'derived', 'pier piece modelled at the 12 m top width; scaled X to the span rule'),
    'rcc.pier_cap_h_m':        (1.0, 'design', 'cap depth: code minimum 0.2 m (S9 cl.710.8.2), 1.0 m from photos of river piers'),
    'rcc.abut_seat_m':         (0.75, 'design', 'bearing shelf from the deck end to the front face'),
    'rcc.abut_wall_t_m':       (1.2, 'design', 'stem thickness (the code gives the top width only)'),
    'rcc.dirt_wall_t_m':       (0.28, 'read', 'S9 IRC:78 cl.710.6.4: dirt wall >= 0.20 m (0.28 modelled)'),
    'rcc.wing_len_m':          (4.0, 'read', 'S9 IRC:78 cl.710.6.8: cantilever returns <= 4 m'),
    'rcc.wing_splay_deg':      (45.0, 'read', 'S9 IRC:78 cl.710.6.9: wing walls splayed 45 deg on river bridges'),
    'rcc.wing_t_m':            (0.45, 'read', 'IRC:SP:13-2004 cl.13.5.9 and IRC:40 cl.403.11.2.3: wing / return wall top width >= 450 mm'),
    'rcc.wing_len_per_h':      (1.5, 'read', 'IRC:SP:13-2004 cl.13.5.9: straight return 1.5 x the embankment height (so the wing top follows a 1:1.5 slope)'),
    'rcc.wing_len_cap_m':      (6.0, 'design', 'cap on the wing length: in hill gorges the abutment sits on rock, the bridge height is not an embankment height'),
    'rcc.wing_above_fill_m':   (0.10, 'read', 'IRC:78-2014 cl.710.6.6 (research S9): wing top >= 100 mm above the embankment'),
    'rcc.module_m':            (2.0, 'design', 'kit module length (tiles are placed, not stretched)'),
    # ---- masonry arch (S7 SP:13 Plate 6, S8 IRC:40)
    'arch.span_max_m':         (45.0, 'design', 'kit limit; the real Kosi arch is 30.80 m (PWD register, env-gap A3). IRC:40 cl.403.13 bans NEW arches > 6 m in zones IV-V'),
    'arch.rise_per_span':      (0.25, 'read', 'IRC:SP:13-2004 Table 14.2 / Fig.14.1: rise of arch one quarter of span; Plate 6 rise 1500 / 2250 mm'),
    'arch.ring_6m_m':          (0.535, 'ocr', 'S7 SP:13 Plate 6: ring ~535 mm at 6 m span, R 3.75 m'),
    'arch.ring_r_ref_m':       (3.75, 'read', 'IRC:SP:13-2004 Plate 6: radius of centre line 3750 mm (6 m), 5625 mm (9 m)'),
    'arch.cushion_min_m':      (0.50, 'read', 'S8 IRC:40 cl.403.3.2: cushion over the crown >= 0.5 m'),
    'arch.parapet_t_m':        (0.45, 'read', 'IRC:SP:13-2004 cl.13.5.1: parapet 450 mm top width; on hill roads pipe culverts also get parapets'),
    'arch.coping_t_m':         (0.15, 'read', 'S8 IRC:40 cl.403.15: coping >= 150 mm'),
    'arch.voussoir_len_m':     (0.45, 'design', 'voussoir length along the intrados (not found)'),
    'arch.spandrel_t_m':       (0.75, 'design', 'spandrel wall thickness (not found)'),
    'arch.spandrel_strip_m':   (0.25, 'design', 'kit module width of the spandrel stacks (0.25: the step below the extrados stays inside the ring)'),
    # ---- steel truss / Bailey (S10 IRC:24, S14 TM 5-277 1943, S15 FM 5-277 1986)
    'truss.span_min_m':        (25.0, 'design', 'kit range (no code range)'),
    'truss.span_max_m':        (100.0, 'design', 'kit range'),
    'truss.clear_h_m':         (5.0, 'read', 'S1 IRC:5-2015 cl.104.4.2.1: 5.0 m vertical clearance (non-urban), applies between end posts (S2 Fig.3)'),
    'truss.depth_per_span':    (1 / 8.0, 'design', 'span / 8, inside the code minimum below'),
    'truss.depth_min_per_span': (0.1, 'read', 'IRC:24-2010 cl.504.4(a): truss depth preferably >= 1/10 of the effective span'),
    'truss.depth_max_per_spacing': (3.0, 'read', 'IRC:24-2010 cl.504.4: effective depth <= 3 x the distance between girder centres'),
    'truss.spacing_min_per_span': (1 / 20.0, 'read', 'IRC:24-2010 cl.504.3: girder centres >= 1/20 of the span'),
    'truss.depth_min_m':       (6.7, 'derived', 'clearance 5.0 (truss.clear_h_m) + the 1.2 m deep portal piece (SM_HTS_Br_TrussPortal) + road 0.5 m above the bottom chord centre (TRUSS_ZB); 6.5 gave 4.8 m under the portals (31 Oct, headroom check)'),
    'truss.panel_m':           (5.5, 'mem', 'panel ~ depth, 5-8 m typical: design value, risk'),
    'bailey.panel_m':          (3.048, 'read', 'S14 TM 5-277 par.7: panel 10 ft pin centres'),
    'bailey.panel_h_m':        (1.549, 'read', 'S14 TM 5-277 par.7: 5 ft 1 in'),
    'bailey.panel_t_m':        (0.178, 'read', 'S14 TM 5-277 par.7: 7 in'),
    'bailey.roadway_m':        (3.277, 'read', 'S14 TM 5-277 par.2a: 10 ft 9 in clear roadway (M1)'),
    'bailey.footwalk_m':       (0.762, 'read', 'S14 par.2a: 2 ft 6 in footwalk outside each truss'),
    'bailey.transom_pitch_m':  (1.524, 'read', 'S14 / S15: transoms every 5 ft'),
    'bailey.transom_len_m':    (5.486, 'read', 'S14 par.9: 10 in I-beam, 18 ft'),
    'bailey.transom_d_m':      (0.254, 'read', 'S14 par.9: 10 in deep, 4.5 in flange'),
    'bailey.stringers':        (5, 'read', 'S14 par.17: 5 per bay (3 plain + 2 button), 3 x 4 in I-beams'),
    'bailey.chess_w_m':        (0.222, 'read', 'S14 par.18: chess 8 3/4 x 2 in x 11 ft 11 in, 13 per bay'),
    'bailey.chess_t_m':        (0.051, 'read', 'S14 par.18'),
    'bailey.chess_len_m':      (3.632, 'read', 'S14 par.18'),
    'bailey.span_max_m':       (54.9, 'read', 'S14 TM 5-277 par.1: up to 180 ft'),
    # ---- jhula pul (S18 Helvetas 2007 Annex II, S19 ERA trail bridge manual = Nepal SSTB)
    'jhula.span_max_m':        (350.0, 'read', 'S18: longest Nepal suspended bridge 350 m'),
    'jhula.sag_ratio_min':     (0.045, 'read', 'S19 F2.5: suspended type sag L/22 (spans > 80 m)'),
    'jhula.sag_ratio_max':     (0.14, 'read', 'S19 F3: suspension type main cable sag 0.075-0.14 L'),
    'jhula.walkway_m':         (1.06, 'read', 'S18 Annex II: SSTB suspension type walkway 1.06 m (LSTB 1.2 m)'),
    'jhula.hanger_pitch_m':    (1.2, 'read', 'S18 Annex II: suspenders at 1.20 m'),
    'jhula.cable_d_m':         (0.032, 'read', 'S19 F2.3.2: ropes 26 / 32 mm (7 x 19)'),
    'jhula.tower_h_ref_m':     (5.5, 'ocr', 'S19 Table F.3.1: 5.50 m steel tower for ~60 m spans'),
    'jhula.handrail_h_m':      (1.10, 'design', 'not found in S18 / S19 (gap): IRC:5 railing height used'),
    'jhula.freeboard_m':       (5.0, 'read', 'S18 / S19: freeboard over HFL >= 5 m'),
    # ---- causeway / culverts (S7 SP:13, S11 SP:82, S12 SP:20)
    'culv.pipe_d_min_m':       (0.9, 'read', 'IRC:SP:48-2023 cl.2.10.5.2(a): pipes not less than 90 cm, preferably 100-120 cm'),
    'culv.pipe_fall_min':      (1 / 30.0, 'read', 'IRC:SP:48-2023 cl.2.10.5.2(a): pipe gradient not flatter than 1 in 30'),
    'culv.pipe_d_np3_m':       (1.0, 'read', 'IRC:SP:13-2004 cl.1.3.2, 13.3.3: NP3 / NP4 pipes, standard drawings for 1000 mm'),
    'culv.pipe_d_np4_m':       (1.2, 'read', 'S7 SP:13 cl.13.3.3 (NP4 1200 mm)'),
    'culv.pipe_len_m':         (2.5, 'mem', 'IS 458 pipe length 2.5 m'),
    'culv.pipe_wall_m':        (0.125, 'mem', 'NP4 1200 pipe wall; the value of env-gap\'s SM_HTS_Rd_Culvert_Head_D1200 opening (OD 1.45), so pipe and headwall meet'),
    'culv.cushion_min_m':      (0.6, 'read', 'IRC:SP:13-2004 cl.13.3.3: top of pipe to road >= 600 mm; IRC:SP:48-2023 cl.2.10.5.2(a): 60 cm'),
    'culv.box_span_max_m':     (8.0, 'read', 'IRC:SP:13-2004 cl.14.5: single cell box up to 8 m opening'),
    'culv.box_wall_2_m':       (0.36, 'ocr', 'S6 MoST 1992 SD/107: 2 x 2 members ~350-380 mm (column order unconfirmed)'),
    'culv.box_wall_3_m':       (0.42, 'ocr', 'S6 SD/107: 3 x 3 420 / 420 / 420'),
    'cause.vented_low_max_m':  (1.2, 'read', 'S11 SP:82 cl.3.2.2: low vented causeway < 1.2 m above the bed (max 1.5)'),
    'cause.vented_high_max_m': (3.0, 'read', 'S11 SP:82 cl.3.2.2: high vented 1.5-3.0 m'),
    'cause.cutoff_up_m':       (1.0, 'read', 'IRC:SP:48-1998 Fig 8.15 (env-gap standards S10): cut-off >= 1 m upstream'),
    'cause.cutoff_down_m':     (2.0, 'read', 'IRC:SP:48-1998 Fig 8.15: >= 2 m downstream; SP:48-2023 cl.2.10.4 ford trench 1-1.2 m; (bridges with rigid flooring: SP:13-2004 cl.20.1.2.3 curtain walls 2 / 2.5 m)'),
    'cause.kerb_l_m':          (0.5, 'read', 'S12 SP:20 cl.7.8.1: kerb block 500 x 250 x 300, 1.5 m runs with 0.3 m gaps'),
    'cause.post_d_m':          (0.30, 'read', 'IRC:SP:48 Fig 8.15 (env-gap standards S10): guard post 0.30 dia'),
}


def V(key): return DIMS[key][0]


TYPES = ('rcc_slab', 'rcc_girder', 'steel_truss', 'bailey', 'masonry_arch', 'jhula', 'causeway', 'box_culvert', 'pipe_culvert')
RAILINGS = ('crash_barrier_rcc', 'rcc_post', 'masonry_parapet', 'steel_rail', 'cable', 'guard_posts', 'none')
PIERS = ('wall', 'circular', 'twin_circular', 'cutwater_masonry', 'trestle', 'none')
ABUTMENTS = ('rcc_wall', 'masonry', 'anchor', 'none')
# span range per type (m): beyond it the type is wrong, not the bridge
SPAN = dict(rcc_slab=(V('rcc.slab_span_min_m'), V('rcc.slab_span_max_m')), rcc_girder=(V('rcc.girder_span_min_m') - 1.0, V('rcc.girder_span_max_m') + 1.0),
            steel_truss=(V('truss.span_min_m'), V('truss.span_max_m')), bailey=(V('bailey.panel_m'), V('bailey.span_max_m')),
            masonry_arch=(2.0, V('arch.span_max_m')), jhula=(10.0, V('jhula.span_max_m')), causeway=(1.0, 40.0),
            box_culvert=(1.0, V('culv.box_span_max_m')), pipe_culvert=(V('culv.pipe_d_min_m'), 3.0))
MAX_SPANS = 60


def _num(x): return isinstance(x, (int, float)) and not isinstance(x, bool) and math.isfinite(x)


def validate(p):
    """-> list of error strings (empty = good). Never raises on bad input: every bad file is reported, not crashed on."""
    e = []
    if not isinstance(p, dict): return ['file: not a JSON object']
    if p.get('schema') != SCHEMA_ID: e.append('schema: expected %r, got %r' % (SCHEMA_ID, p.get('schema')))
    t = p.get('type')
    if t not in TYPES: e.append('type: %r not one of %s' % (t, ', '.join(TYPES))); t = None
    sp = p.get('spans_m')
    if not isinstance(sp, list) or not sp: e.append('spans_m: need a non-empty list of span lengths'); sp = []
    elif len(sp) > MAX_SPANS: e.append('spans_m: %d spans, more than %d (split the bridge)' % (len(sp), MAX_SPANS)); sp = []
    for k, s in enumerate(sp):
        if not _num(s) or s <= 0: e.append('spans_m[%d]: span must be a finite number > 0, got %r' % (k, s))
        elif t and not (SPAN[t][0] <= s <= SPAN[t][1]):
            e.append('spans_m[%d]: span %.2f m outside %s range %.1f-%.1f m (use another type)' % (k, s, t, SPAN[t][0], SPAN[t][1]))
    w, cw = p.get('deck_width_m'), p.get('carriageway_m')
    if not _num(w) or not _num(cw): e.append('width: deck_width_m and carriageway_m must be numbers, got %r / %r' % (w, cw))
    else:
        lo = 0.6 if t == 'jhula' else 2.5
        if cw < lo: e.append('width: carriageway %.2f m below %.2f m' % (cw, lo))
        if w < cw: e.append('width: deck %.2f m narrower than the carriageway %.2f m' % (w, cw))
        if w > 40.0: e.append('width: deck %.2f m above 40 m' % w)
    h = p.get('deck_top_above_bed_m')
    if not _num(h): e.append('height: deck_top_above_bed_m must be a finite number, got %r' % (h,))
    elif h < min_height(p) - 1e-9: e.append('height: %.2f m below the minimum %.2f m for %s (structure depth + clearance)' % (h, min_height(p), t))
    elif h > 150.0: e.append('height: %.2f m above 150 m' % h)
    sk = p.get('skew_deg', 0.0)
    if not _num(sk) or abs(sk) > V('gen.max_skew_deg'): e.append('skew: %r beyond +-%.0f deg' % (sk, V('gen.max_skew_deg')))
    g = p.get('gradient', 0.0)
    if not _num(g) or abs(g) > 0.12: e.append('gradient: %r beyond 12 %% (a bridge deck is near level; check the profile)' % (g,))
    if p.get('railing', 'none') not in RAILINGS: e.append('railing: %r not one of %s' % (p.get('railing'), ', '.join(RAILINGS)))
    if (p.get('pier') or {}).get('type', 'none') not in PIERS: e.append('pier: %r not one of %s' % ((p.get('pier') or {}).get('type'), ', '.join(PIERS)))
    if (p.get('abutment') or {}).get('type', 'none') not in ABUTMENTS: e.append('abutment: %r not one of %s' % ((p.get('abutment') or {}).get('type'), ', '.join(ABUTMENTS)))
    wt = (p.get('age') or {}).get('weathering', 0.0)
    if not _num(wt) or not 0.0 <= wt <= 1.0: e.append('weathering: %r not in 0..1' % (wt,))
    if t == 'masonry_arch':
        a = p.get('arch') or {}; r = a.get('rise_m'); d = a.get('ring_depth_m')
        s0 = sp[0] if sp and _num(sp[0]) else 0
        if r is not None and (not _num(r) or r <= 0 or r > s0 / 2 + 1e-9): e.append('arch rise: %r must be > 0 and <= half the span (%.2f) (leave it out to fit it)' % (r, s0 / 2))
        if d is not None and (not _num(d) or not 0.2 <= d <= 3.0): e.append('arch ring_depth_m: %r not in 0.2..3.0 (leave it out for the SP:13 rule)' % (d,))
    if t == 'masonry_arch' and not e:
        d = derive(p)
        if d['springing_above_bed_m'] < -1e-6:
            e.append('height: arch rise %.2f + ring %.2f + cushion %.2f = %.2f m does not fit under the deck %.2f m above the bed (lower the rise or check the height)'
                     % (d['rise_m'], d['ring_m'], d['cushion_m'], d['rise_m'] + d['ring_m'] + d['cushion_m'], h))
        if d['abut_len_m'] < 0.5: e.append('length_m: %.2f m leaves %.2f m for each abutment (< 0.5 m)' % (d['length_m'], d['abut_len_m']))
    if t == 'masonry_arch' and not e and _num(p.get('hfl_above_bed_m')):
        d = derive(p); hfl = float(p['hfl_above_bed_m'])
        need = hfl + hfl / 10.0 + d['rise_m'] / 3.0; crown = d['springing_above_bed_m'] + d['rise_m']
        if crown < need - 1e-9: e.append('HFL: arch crown %.2f m above the bed is below HFL %.2f + depth/10 + rise/3 = %.2f m (IRC:5-2015 cl.106.8.3)' % (crown, hfl, need))
    if t == 'steel_truss' and not e:
        d = derive(p); S = d['span_max']; sp_ = 2 * d['truss_half_m']
        if sp_ < S * V('truss.spacing_min_per_span') - 1e-9: e.append('spacing: trusses %.2f m apart, below span / 20 = %.2f m (IRC:24-2010 cl.504.3)' % (sp_, S / 20))
        if d['depth_m'] > V('truss.depth_max_per_spacing') * sp_ + 1e-9: e.append('depth: %.2f m above 3 x the truss spacing (IRC:24-2010 cl.504.4)' % d['depth_m'])
    if t == 'jhula':
        j = p.get('jhula') or {}; sr = j.get('sag_ratio'); th = j.get('tower_h_m')
        if not _num(sr) or not V('jhula.sag_ratio_min') <= sr <= V('jhula.sag_ratio_max'):
            e.append('jhula sag_ratio: %r not in %.3f..%.3f' % (sr, V('jhula.sag_ratio_min'), V('jhula.sag_ratio_max')))
        if th is not None and (not _num(th) or not 2.0 <= th <= 60.0): e.append('jhula tower_h_m: %r not in 2..60 (leave it out to fit it)' % (th,))
        elif not e:
            d = derive(p)
            if d['mid_clear_m'] < 1.2: e.append('jhula tower_h_m: %.2f m too low: the cable at mid span is %.2f m above the walkway (< 1.2 m handrail + hanger)' % (d['tower_h_m'], d['mid_clear_m']))
    return e


def min_height(p):
    """Smallest deck-top-above-bed the type can stand on: structure depth + the smallest IRC:5 clearance (0 for a causeway on the bed)."""
    t = p.get('type'); sp = [s for s in (p.get('spans_m') or []) if _num(s) and s > 0] if isinstance(p.get('spans_m'), list) else []
    smax = max(sp) if sp else 0.0
    if t == 'causeway': return 0.0
    if t == 'pipe_culvert': return smax + V('culv.pipe_wall_m') + V('culv.cushion_min_m')   # road above the invert = D + wall + SP:13 cushion (env-gap headwall: 1.925 m)
    if t == 'box_culvert': c = p.get('culvert') or {}; return float(c.get('cell_h_m', smax)) + 2 * box_wall(smax)
    if t == 'masonry_arch': return 1.0
    if t == 'jhula': return 1.0
    return structure_depth(t, smax) + V('gen.min_clearance_m')


def structure_depth(t, span):
    if t == 'rcc_slab': return slab_depth(span) + V('gen.wearing_coat_m')
    if t == 'rcc_girder': return girder_depth(span) + V('rcc.deck_slab_t_m') + V('gen.wearing_coat_m') + V('rcc.bearing_h_m')
    if t in ('steel_truss', 'bailey'): return 1.2
    return 0.5


def girder_depth(span): return max(V('rcc.girder_depth_min_m'), round(span * V('rcc.girder_depth_per_span') / 0.05) * 0.05)


def interp(x, xs, ys):
    if x <= xs[0]: return ys[0]
    for k in range(1, len(xs)):
        if x <= xs[k]: return ys[k - 1] + (ys[k] - ys[k - 1]) * (x - xs[k - 1]) / (xs[k] - xs[k - 1])
    return ys[-1]


def slab_depth(span): return interp(span, [3.0, 6.0, 10.0], [V('rcc.slab_depth_3_m'), V('rcc.slab_depth_6_m'), V('rcc.slab_depth_10_m')])
def pier_top(span): return interp(span, [3.0, 6.0, 12.0, 24.0], [V('rcc.pier_top_%d_m' % k) for k in (3, 6, 12, 24)])
def abut_top(span): return interp(span, [3.0, 6.0, 12.0, 24.0], [V('rcc.abut_top_%d_m' % k) for k in (3, 6, 12, 24)])


def derive(p):
    """Values the assemblers use (the GN groups and road-real-scale's C++ share these rules; Docs/BRIDGE_KIT.md 'Assembly rules')."""
    t = p['type']; sp = [float(s) for s in p['spans_m']]; W = float(p['deck_width_m'])
    d = dict(type=t, length_m=sum(sp), spans=len(sp), span_max=max(sp), pier_x=[sum(sp[:k + 1]) for k in range(len(sp) - 1)], deck_width_m=W, warnings=[])
    d['girders'] = 0; d['girder_y'] = []; d['girder_depth_m'] = 0.0
    if t == 'rcc_girder':
        inner = max(0.0, W - 2 * V('rcc.cantilever_m'))
        n = max(3, int(math.ceil(inner / V('rcc.girder_spacing_m') - 1e-9)) + 1)
        s = inner / (n - 1)
        d.update(girders=n, girder_spacing_m=s, girder_y=[-inner / 2 + k * s for k in range(n)], girder_depth_m=girder_depth(max(sp)),
                 cross_girder_lines=int(round(max(sp) / V('rcc.cross_girder_pitch_m'))) + 1)
    if t in ('rcc_girder', 'rcc_slab'):
        d.update(pier_t_m=pier_top(max(sp)), abut_top_m=abut_top(max(sp)))
    if t == 'rcc_slab': d['slab_depth_m'] = slab_depth(max(sp))
    if abs(p.get('skew_deg', 0.0)) > V('gen.skew_pref_deg'): d['warnings'].append('skew %.0f deg above the preferred %.0f deg (IRC:5 cl.105.3.3)' % (p['skew_deg'], V('gen.skew_pref_deg')))
    if t == 'masonry_arch':
        a = p.get('arch') or {}; S = sp[0]; cush = float(a.get('cushion_m', 0.6))
        r = float(a['rise_m']) if a.get('rise_m') else fit_rise(S, float(p['deck_top_above_bed_m']), cush, a.get('ring_depth_m'))
        R = (S * S / 4 + r * r) / (2 * r); ring = float(a.get('ring_depth_m') or ring_depth(R))
        pt = float((p.get('pier') or {}).get('thickness_m', max(1.0, S / 5.0)))
        clear = sum(sp) + pt * (len(sp) - 1)
        total = float(p.get('length_m') or clear + 2 * 3.0)
        abut = (total - clear) / 2
        H = float(p['deck_top_above_bed_m'])
        d.update(rise_m=r, radius_m=R, ring_m=ring, cushion_m=cush, pier_t_m=pt, abut_len_m=abut, length_m=total, clear_len_m=clear,
                 half_angle=math.asin(min(1.0, S / 2 / R)), springing_above_bed_m=H - cush - ring - r,
                 arch_cx=abut + S / 2, arch_cz=-(cush + ring) - R, pier_x=[abut + (k + 1) * S + k * pt + pt / 2 for k in range(len(sp) - 1)])
        n = max(3, int(round(2 * d['half_angle'] * R / V('arch.voussoir_len_m'))))
        d['voussoirs'] = n
    if t == 'steel_truss':
        S = max(sp); n = 2 * max(1, int(round(S / (2 * V('truss.panel_m')))))
        d.update(panels=n, depth_m=max(V('truss.depth_min_m'), S * V('truss.depth_per_span'), S * V('truss.depth_min_per_span')), truss_half_m=W / 2 + 0.25,
                 form={'warren': 'warren', 'lattice': 'lattice'}.get((p.get('truss') or {}).get('form'), 'pratt'))
    if t == 'bailey':
        form = (p.get('truss') or {}).get('form', 'bailey_ds')
        d.update(bays=int(math.ceil(sum(sp) / V('bailey.panel_m') - 1e-9)), trusses={'bailey_ss': 1, 'bailey_ds': 2, 'bailey_ts': 3}.get(form, 2),
                 inner_truss_y=float(p['carriageway_m']) / 2 + 0.30)
        d['length_m'] = d['bays'] * V('bailey.panel_m'); d['pier_x'] = []
    if t == 'jhula':
        j = p.get('jhula') or {}; S = sum(sp)
        d['sag_m'] = S * float(j.get('sag_ratio', 0.09)); d['camber_m'] = 0.02 * S
        d['tower_h_m'] = float(j.get('tower_h_m') or round(d['sag_m'] + d['camber_m'] + 1.3, 2))
        d['bays'] = 2 * int(math.ceil(S / (2 * V('jhula.hanger_pitch_m')))); d['hangers'] = d['bays'] - 1
        d['backstay_m'] = max(6.0, 2.0 * d['tower_h_m']); d['walk_scale_y'] = float(p['carriageway_m']) / V('jhula.walkway_m'); d['pier_x'] = []
        d['mid_clear_m'] = d['tower_h_m'] + 0.18 - d['sag_m'] - d['camber_m']
    if t in ('causeway', 'box_culvert', 'pipe_culvert'):
        c = p.get('culvert') or {}
        d.update(kind={'causeway': 0, 'box_culvert': 1, 'pipe_culvert': 2}[t], cell_w_m=max(sp), cell_wall_m=box_wall(max(sp)) if t == 'box_culvert' else 0.1,
                 barrel_m=float(c.get('barrel_len_m') or W + (2.0 if t == 'pipe_culvert' else 1.0)), pier_x=[])
        d['down_sign'] = 1.0 if c.get('downstream_side', 'left') == 'left' else -1.0          # downstream (valley, the graph's 'drop' edge) side: left = +Y
        if t == 'pipe_culvert': d['pipe_fall'] = V('culv.pipe_fall_min')
        if t == 'causeway': d.update(cutoff_up_m=V('cause.cutoff_up_m'), cutoff_down_m=V('cause.cutoff_down_m'))
    if t in ('rcc_slab', 'rcc_girder', 'steel_truss', 'masonry_arch') and V('gen.lane_single_m') < float(p['carriageway_m']) < V('gen.lane_two_m') - 1e-9:
        d['warnings'].append('carriageway %.2f m: wider than one lane but under the 7.5 m two-lane minimum (IRC:5-2015 cl.104.3.1, IRC:52-2019 cl.6.2.4); old or 1.5-lane bridge' % float(p['carriageway_m']))
    d['gradient'] = 0.0 if t == 'masonry_arch' else float(p.get('gradient', 0.0))      # the deck frame's rise / run: a masonry arch is level by design (bridge_gn.gn_arch)
    if t == 'masonry_arch' and abs(p.get('gradient', 0.0)) > 1e-9:
        d['warnings'].append('masonry arch: level by design, the file gradient %.1f %% is ignored; the road profile over the arch must be level (31 Oct, road look17)' % (100 * p['gradient']))
    if abs(p.get('gradient', 0.0)) > V('gen.max_gradient'): d['warnings'].append('gradient %.1f %% above the %.0f %% bridge limit' % (100 * p['gradient'], 100 * V('gen.max_gradient')))
    return d


def box_wall(span):
    """Box culvert member thickness: MoST 1992 SD/107 (OCR): 0.36 m at 2 x 2, 0.42 m at 3 x 3, ~0.70 m at 6 m; linear between."""
    return round(interp(span, [2.0, 3.0, 6.0], [V('culv.box_wall_2_m'), V('culv.box_wall_3_m'), 0.70]), 3)


def ring_depth(R):
    """Arch ring depth: SP:13 Plate 6 (0.535 m at R 3.75 m, OCR) scaled by Rankine's sqrt(R) law [mem]: derived value, risk."""
    return round(V('arch.ring_6m_m') * math.sqrt(R / V('arch.ring_r_ref_m')), 3)


def fit_count(length, module):
    """Modules along a length: floor or floor + 1, whichever scale is nearer 1 in ratio. Same rule in the GN groups (hts_gn.GN.fit) and the C++."""
    n1 = max(math.floor(length / module), 1); s1 = length / (n1 * module); s2 = length / ((n1 + 1) * module)
    return n1 + (1 if s1 * s2 > 1.0 else 0)


def fit_rise(S, H, cush, ring=None):
    """Rise of an arch with no surveyed rise: SP:13's span / 4 when it fits under the deck, else the largest rise with springing on the bed
    (rise + ring(R) + cushion = H; fixed point, the ring grows with R as the rise falls). A fitted rise is a design value: flag it."""
    r = S * V('arch.rise_per_span')
    for _ in range(100):
        R = (S * S / 4 + r * r) / (2 * r); d = float(ring or ring_depth(R))
        if r + d + cush <= H + 1e-9 and r >= S * V('arch.rise_per_span') - 1e-9: return r
        r2 = max(0.05 * S, min(S * V('arch.rise_per_span'), H - cush - d))
        if abs(r2 - r) < 1e-5: return r2
        r = r2
    return r


def load(path):
    p = json.load(open(path, encoding='utf-8'))
    e = validate(p)
    if e: raise ValueError('%s: %s' % (os.path.basename(path), '; '.join(e)))
    return p
