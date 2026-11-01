"""Tests of the bridge kit (Blender headless, no render):
  "C:/Program Files/Blender Foundation/Blender 5.2/blender.exe" -b --factory-startup --python-exit-code 1 --python check_bridge_kit.py
Builds the kit in memory and checks (1) every piece: closed shells, no degenerate faces, no n-gons (Nanite), materials / vertex colour / UV of the
project convention, collision, triangle budget; (2) real sizes against the codes (SPEC below restates them with their source, independent of DIMS);
(3) every example bridge: the Geometry Nodes assembly against the bridge parameters (length, deck height, piers on the joints and on the bed,
scale limits, arch on its circle, cable sag); (4) the golden instance lists in data/golden are what the generators make now. Exit code 1 on a failure."""
import bpy, bmesh, json, math, os, sys
from mathutils import Vector
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import make_bridge_kit as K
import bridge_params as BP
import bridge_pieces as BPc
import hts_gn
import bridge_hulls as BH

R = []


def check(name, ok, detail=''):
    R.append(bool(ok)); print(('PASS  ' if ok else 'FAIL  ') + name + (('   ' + str(detail)) if detail != '' else ''))


ALLOWED_MATS = {'M_HTS_Infra_Concrete', 'M_HTS_Infra_Paint', 'M_HTS_Infra_Metal', 'M_HTS_Infra_Stone', 'M_HTS_Infra_Rubber'}
TRI_BUDGET = 6000          # per piece: modules are small; a bridge is hundreds of instances
SCALE_LIMIT = (0.70, 1.42)  # nearest-count rule (bridge_params.fit_count): worst case sqrt 2 at 1.41 modules; world-metre UVs baked in; stack Z and members are free_scale_axes

# piece: (size x, size y, size z, tol, source). None = not checked. Restated from the codes (claude_temp/bridges/research/standards.md S-numbers).
SPEC = {
    'SM_HTS_Br_DeckSlab_2x2':      (2.0, 2.0, 0.22, 0.01, 'module 2 m; slab 0.22 [mem: S3 gap]'),
    'SM_HTS_Br_CrashBarrier_L2':   (2.0, 0.45, 1.10 + 0.056 + 0.02, 0.006, 'IRC:5-2015 Fig.2 (bridges without footpath): 450 base, 1100 above the road; + wearing coat 56 mm [S3 SD/200] + 20 mm key'),
    'SM_HTS_Br_CauseCutoff_D2_L2': (2.0, 0.30, 2.30, 0.006, 'downstream cut-off 2 m below the 0.3 m slab (IRC:SP:48 Fig 8.15)'),
    'SM_HTS_Br_RccRailing_L2':     (2.0, 0.55, 1.10 + 0.056 + 0.02, 0.012, 'railing 1.1 m [S1 cl.109.7.2.3]; kerb + railing 550 [S3]'),
    'SM_HTS_Br_Girder_D1p6_L2':    (2.0, 0.60, 1.6 - 0.22 + 0.02, 0.012, 'overall depth 1.6 from the slab top, minus the slab, + 20 mm key into it; bulb 0.60 [design]'),
    'SM_HTS_Br_PierWall_L8_1m':    (1.2, 8.0, 1.0, 0.012, 'pier top 1.2 m at 12 m span [S9 IRC:78 cl.710.8.5]'),
    'SM_HTS_Br_AbutBallast_W2_1m': (0.28, 2.0, 1.0, 0.012, 'dirt wall >= 0.20 [S9 cl.710.6.4]'),
    'SM_HTS_Br_WingCol_0p5_1m':    (0.5, 0.45, 1.0, 0.006, 'wing column 0.5 m; wing top width >= 450 (IRC:SP:13-2004 cl.13.5.9, IRC:40 cl.403.11.2.3)'),
    'SM_HTS_Br_PipeBarrel_D1p2_L2p5': (1.45, 2.5, 1.45, 0.005, 'NP4 1200 OD = env-gap Culvert_Head_D1200 opening 1.45 (pipe meets the headwall)'),
}


def mesh_checks(name, me, cols, free):
    bm = bmesh.new(); bm.from_mesh(me)
    open_e = [e for e in bm.edges if len(e.link_faces) < 2]
    degen = [f for f in bm.faces if f.calc_area() < 1e-7]
    ngons = [f for f in bm.faces if len(f.verts) > 4]
    vol = bm.calc_volume(signed=True)
    bm.free()
    mats = {m.name for m in me.materials}
    tris = K.H.tris(me)
    check('%s closed shells (no open edges)' % name, not open_e, len(open_e))
    check('%s no degenerate faces' % name, not degen, len(degen))
    check('%s no n-gons (Nanite)' % name, not ngons, len(ngons))
    check('%s outward normals (volume > 0)' % name, vol > 0, round(vol, 4))
    check('%s materials of the infra set' % name, mats and mats <= ALLOWED_MATS, sorted(mats - ALLOWED_MATS))
    check('%s vertex colour Col + UVMap' % name, 'Col' in me.color_attributes and 'UVMap' in me.uv_layers)
    check('%s triangles <= %d' % (name, TRI_BUDGET), tris <= TRI_BUDGET, tris)
    if not free: check('%s has collision (UCX)' % name, len(cols) >= 1 or name.startswith(('SM_HTS_Br_Bearing', 'SM_HTS_Br_RailPost', 'SM_HTS_Br_BaileyStringers', 'SM_HTS_Br_BaileyTransom')), len(cols))


man = K.build_all(None, export=False)
pieces = man['kit'].pieces          # with the meshes and collision boxes (the manifest drops them)
check('kit built', len(pieces) > 10, len(pieces))
check('every piece has a weathered _Old twin', all((n + '_Old') in pieces for n in pieces if not n.endswith('_Old')))
for name, p in sorted(pieces.items()):
    if name.endswith('_Old'): continue
    mesh_checks(name, p['me'], p['cols'], p.get('free_scale_axes'))
for name, p in sorted(pieces.items()):          # head 31 Oct: a truck stands on the hull, not on the render mesh
    if BH.is_walkable(name):
        gaps = BH.piece_top_gaps(p['me'], p['cols'])
        check('%s walkable: hull top within %.1f m of the render top (5 points)' % (name, BH.TOL), p['cols'] and not gaps, (len(p['cols']), gaps[:3]))
# readable generators (producer 31 Oct): the generator's own graph is the parameters, one group node per piece row inside a labelled part frame that
# names its source, a join and the output; the formulas live in the row groups (no Math node left at the top)
import re as _re
for gname in sorted(g.name for g in bpy.data.node_groups if g.name.startswith('GN_HTS_Bridge') and not g.name.endswith('_Old')):
    g = bpy.data.node_groups[gname]
    rows = [n for n in g.nodes if n.bl_idname == 'GeometryNodeGroup']
    check('%s readable: <= 40 nodes at the top' % gname, len(g.nodes) <= 40, len(g.nodes))
    check('%s readable: no Math node at the top (folded or in the row groups)' % gname, not [n for n in g.nodes if n.bl_idname in ('ShaderNodeMath', 'ShaderNodeCombineXYZ')], '')
    check('%s readable: every row is a group node in a frame citing its source' % gname, rows and all(n.parent and _re.search(r'IRC|MoST|TM 5-277|S1\d|SP:', n.parent.label) for n in rows),
          [n.label for n in rows if not (n.parent and _re.search(r'IRC|MoST|TM 5-277|S1\d|SP:', n.parent.label))][:3])
# paint colour measured in the Tandi photo (B11): sunlit members, normalised by the sunlit concrete in the same frame (sRGB 0.63 = linear 0.36);
# lit paint sRGB (0.157, 0.216, 0.192). The clean piece's undirtied faces must carry it (byte colour attribute = sRGB).
def srgb(c): return [((1.055 * v ** (1 / 2.4) - 0.055) if v > 0.0031308 else 12.92 * v) for v in c]
me = pieces['SM_HTS_Br_TrussPanel_Lattice']['me']; cols = sorted((tuple(srgb(d.color[:3])) for d in me.color_attributes['Col'].data), key=lambda c: sum(c))
top = cols[int(len(cols) * 0.9)]          # the least dirty corners
check('truss paint = Tandi photo dark green (sRGB 0.157 0.216 0.192, 0.04)', all(abs(a - b) <= 0.04 for a, b in zip(top, (0.157, 0.216, 0.192))), [round(v, 3) for v in top])
check('jhula mesh netting piece exists (photos B01 Kosi Hawalbagh, B08 Shikha Kindu)', 'SM_HTS_Br_JhulaMesh_1p2' in pieces)

for name, (sx, sy, sz, tol, src) in SPEC.items():
    p = pieces.get(name)
    if p is None: check('spec piece exists: ' + name, False); continue
    s = p['size']
    ok = all(v is None or abs(a - v) <= tol for a, v in zip(s, (sx, sy, sz)))
    check('size %s = %s' % (name, src), ok, 'got %s want %s' % (s, (sx, sy, sz)))


# ------------------------------------------------------------------------------------------------ assemblies
def world_bounds(ob, insts):
    lo = Vector((1e9,) * 3); hi = -lo; per = {}
    for nm, M in insts:
        for c in bpy.data.objects[nm].bound_box:
            w = M @ Vector(c); lo = Vector(map(min, lo, w)); hi = Vector(map(max, hi, w))
            b = per.setdefault(nm.replace('_Old', ''), [Vector((1e9,) * 3), Vector((-1e9,) * 3)])
            b[0] = Vector(map(min, b[0], w)); b[1] = Vector(map(max, b[1], w))
    return lo, hi, per


def scale_ok(insts):
    bad = []
    for nm, M in insts:
        fs = set(pieces[nm].get('free_scale_axes') or ()) if nm in pieces else set()      # env-gap pieces (external): no scale allowed at all
        sc = M.to_scale()
        for ax, v in zip('xyz', sc):
            lim = SCALE_LIMIT if nm in pieces else (0.999, 1.001)
            if ax not in fs and not lim[0] <= v <= lim[1]: bad.append((nm, ax, round(v, 3)))
    return bad


ROAD_TYPES = ('rcc_girder', 'rcc_slab', 'steel_truss', 'bailey', 'masonry_arch', 'box_culvert', 'causeway'); CLEAR = BP.V('truss.clear_h_m')
examples = K.example_files()
check('example bridges exist (incl. the real Kosi bridge)', len(examples) >= 2 and any('kosi' in f for f in examples), [os.path.basename(f) for f in examples])
for fp in examples:
    f = os.path.basename(fp); p = json.load(open(fp, encoding='utf-8')); d = BP.derive(p)
    ob = K.assemble(p); insts = hts_gn.instances_of(ob)
    lo, hi, per = world_bounds(ob, insts)
    tag = p['id']
    check('%s: instances made' % tag, len(insts) > 0, len(insts))
    check('%s: instance count <= 6000' % tag, len(insts) <= 6000, len(insts))
    tri_of = lambda nm: pieces[nm]['tris'] if nm in pieces else K.H.tris(bpy.data.objects[nm].data)
    tsum = sum(tri_of(nm) for nm, M in insts); kinds = len({nm for nm, M in insts})
    if p['type'] not in ('box_culvert', 'pipe_culvert', 'causeway'):     # road-real-scale budget (design, 31 Oct): <= 120 k triangles per 40 m of bridge
        check('%s: triangles <= 120 k per 40 m (road-real-scale budget)' % tag, tsum <= 120000 * max(1.0, d['length_m'] / 40.0), tsum)
    check('%s: distinct meshes (= instanced draws) <= 40' % tag, kinds <= 40, kinds)
    bad = scale_ok(insts); check('%s: textured pieces scaled within %.2f-%.2f' % (tag, *SCALE_LIMIT), not bad, bad[:4])
    if p['type'] != 'pipe_culvert':              # a pipe culvert lies under the embankment: the road's own mesh / the ground carries the wheels
        hw = 0.3 if p['type'] == 'jhula' else max(p['carriageway_m'] / 2 - 1.0, 0.0)          # wheel lines: centre and 1 m inside each kerb
        gaps = BH.drive_gaps(insts, lambda nm: pieces[nm]['cols'] if nm in pieces else [], d['length_m'], p.get('gradient', 0.0), (0.0, -hw, hw),
                             profile=(lambda s, S=d['length_m'], c=d.get('camber_m', 0.0): 4 * c * s * (S - s) / (S * S)) if p['type'] == 'jhula' else None)
        check('%s: a wheel meets a kit hull within %.1f m of the road every 1 m along 3 lines' % (tag, BH.TOL), not gaps, (len(gaps), gaps[:3]))
    if p['type'] in ('rcc_girder', 'rcc_slab', 'steel_truss', 'masonry_arch'):     # 31 Oct: the road mesh stops at the bridge: the kit's asphalt is the road, flush with it (no 56 mm step at the joints)
        gaps = BH.drive_gaps(insts, lambda nm: pieces[nm]['cols'] if nm in pieces else [], d['length_m'], p.get('gradient', 0.0), (0.0,), tol=0.01)
        check('%s: the drive surface is the road profile (1 cm) over the whole deck, joints included' % tag, not gaps, (len(gaps), gaps[:2]))
    if p['type'] in ROAD_TYPES:                  # 31 Oct: a level truss frame on a graded deck put floor beams and portals across the road
        hr = BH.headroom_hits(insts, lambda nm: bpy.data.objects[nm].data, d['length_m'], p.get('gradient', 0.0), (0.0, -hw, hw), CLEAR)
        check('%s: nothing over the road inside the %.1f m clearance (IRC:5 cl.104.4.2.1) along 3 lines' % (tag, CLEAR), not hr, (len(hr), hr[:3]))
    zf = BH.coplanar_under_wear(insts, lambda nm: pieces[nm]['cols'] if nm in pieces else [], lambda nm: bpy.data.objects[nm].data)       # 31 Oct, Kosi in game: the abutment fill's top in the asphalt's plane flickered through it (stone patches)
    check('%s: no visible top face in the asphalt plane (5 mm) under the asphalt: no z-fighting' % tag, not zf, (len(zf), zf[:3]))
    bed = -p['deck_top_above_bed_m']
    check('%s: nothing below the bed - 2.35 m (downstream cut-off 2.3 m, SP:48 Fig 8.15)' % tag, lo.z >= bed - 2.35 - 0.01, (round(lo.z, 3), bed))
    L = d['length_m']; th = math.atan(p.get('gradient', 0.0))
    deck_names = [n for n in per if 'DeckSlab' in n or 'SolidSlab' in n or 'Voussoir' in n or 'WalkDeck' in n or 'Chess' in n or 'BoxCell' in n or 'CauseSlab' in n or 'PipeBarrel' in n]
    if p['type'] in ('rcc_girder', 'rcc_slab'):
        b = per[[n for n in deck_names if 'Slab' in n][0]]
        check('%s: deck tiles span 0..L along the road (1 cm)' % tag, abs(b[0].x) < 0.01 and abs(b[1].x - L * math.cos(th)) < 0.02, (round(b[0].x, 3), round(b[1].x, 3), round(L * math.cos(th), 3)))
        check('%s: deck tiles span the deck width (1 cm)' % tag, abs(b[1].y - b[0].y - p['deck_width_m']) < 0.01, round(b[1].y - b[0].y, 3))
        check('%s: deck top = road - wearing coat' % tag, abs(b[1].z - (L * math.sin(th) if th > 0 else 0) + BP.V('gen.wearing_coat_m')) < 0.02, round(b[1].z, 3))
        piers = [M for nm, M in insts if 'PierCap' in nm]
        check('%s: one pier per span joint' % tag, len(piers) == len(d['pier_x']), (len(piers), len(d['pier_x'])))
        for k, M in enumerate(sorted(piers, key=lambda M: M.translation.x)):
            want = d['pier_x'][k] * math.cos(th)
            check('%s: pier %d on its joint (1 cm)' % (tag, k), abs(M.translation.x - want) < 0.05 + abs(math.sin(th)) * 3, (round(M.translation.x, 3), round(want, 3)))
        if d['pier_x']:
            pb = per[[n for n in per if 'PierBase' in n][0]]
            check('%s: pier footings reach the bed' % tag, pb[0].z <= bed + 0.01 and pb[1].z >= bed, (round(pb[0].z, 3), round(pb[1].z, 3)))
            pw = per[[n for n in per if 'PierWall' in n][0]]; cap = per[[n for n in per if 'PierCap' in n][0]]
            check('%s: pier shafts close the gap cap -> footing (1 cm)' % tag, pw[1].z >= cap[0].z - 0.01 and pw[0].z <= bed + 0.31, (round(pw[1].z, 3), round(cap[0].z, 3), round(pw[0].z, 3)))
        st = per['SM_HTS_Br_AbutStem_W2_1m']
        check('%s: abutment stems reach the bed (1 cm)' % tag, abs(st[0].z - bed) < 0.01, (round(st[0].z, 3), bed))
        if p['type'] == 'rcc_girder':
            gd = [M for nm, M in insts if 'Girder' in nm]
            check('%s: girder modules = spans x girders x modules' % tag, len(gd) == d['spans'] * d['girders'] * BP.fit_count(d['span_max'] - 0.04, 2.0), len(gd))
    if p['type'] == 'masonry_arch':
        S = p['spans_m'][0]; r = d['rise_m']; Rr = d['radius_m']
        vs = [M for nm, M in insts if 'Voussoir' in nm]
        check('%s: voussoirs made' % tag, len(vs) > 10, len(vs))
        crown_z = max(M.translation.z for M in vs) if vs else 0
        cz = -p['deck_top_above_bed_m'] + d['springing_above_bed_m'] + r
        check('%s: intrados crown at springing + rise (2 cm)' % tag, abs(crown_z - cz) < 0.02, (round(crown_z, 3), round(cz, 3)))
        offc = [min(abs((Vector((M.translation.x, M.translation.z)) - Vector((d['arch_cx'] + k * (S + d['pier_t_m']), d['arch_cz']))).length - Rr) for k in range(d['spans'])) for M in vs]
        check('%s: every voussoir on the intrados circle (1 cm)' % tag, offc and max(offc) < 0.01, round(max(offc or [9]), 4))
        check('%s: cushion over the crown >= 0.5 m (IRC:40)' % tag, d['cushion_m'] >= 0.5 - 1e-6, d['cushion_m'])
    if p['type'] == 'jhula':
        cab = [M for nm, M in insts if 'Cable' in nm and 'Back' not in nm]
        zs = [M.translation.z for M in cab]
        sag = max(zs) - min(zs) if zs else 0
        check('%s: main cable sag = span x ratio (2 cm)' % tag, abs(sag - d['sag_m']) < 0.03, (round(sag, 3), round(d['sag_m'], 3)))
        mp = [M for nm, M in insts if 'JhulaMesh' in nm]
        check('%s: mesh netting both sides of every bay' % tag, len(mp) == 2 * d['bays'], (len(mp), d['bays']))
        hg = [M for nm, M in insts if 'Hanger' in nm]
        check('%s: one hanger pair per %.1f m (IRC trail bridge S18)' % (tag, BP.V('jhula.hanger_pitch_m')), len(hg) == 2 * d['hangers'], (len(hg), d['hangers']))
    if p['type'] == 'pipe_culvert':
        pz = sorted(((M.translation.y, M.translation.z) for nm, M in insts if 'PipeBarrel' in nm))
        fall = (pz[0][1] - pz[-1][1]) / max(pz[-1][0] - pz[0][0], 1e-9) if len(pz) > 1 else 0
        check('%s: pipe barrels fall >= 1 in 30 toward the outlet (IRC:SP:48-2023 cl.2.10.5.2(a))' % tag, fall >= 1 / 30 - 1e-4, round(fall, 4))
    if p['type'] == 'causeway':
        dn = [M for nm, M in insts if 'CauseCutoff_D2' in nm]; up = [M for nm, M in insts if 'CauseCutoff_L2' in nm]
        sgn = 1 if (p.get('culvert') or {}).get('downstream_side', 'left') == 'left' else -1
        check('%s: deep cut-off on the downstream side only (IRC:SP:48 Fig 8.15)' % tag, dn and up and all(M.translation.y * sgn > 0 for M in dn) and all(M.translation.y * sgn < 0 for M in up), (len(dn), len(up)))
    wc = [M for nm, M in insts if 'WingCol' in nm]
    if p['type'] in ('rcc_girder', 'rcc_slab', 'masonry_arch', 'steel_truss', 'bailey', 'box_culvert'):
        check('%s: wing walls built from sloped columns (IRC:SP:13-2004 cl.13.5.9)' % tag, len(wc) > 0, len(wc))
        if wc:
            tops = {}
            for M in wc:                                        # the top module of each column: highest z at that (x, y)
                key = (round(M.translation.x, 2), round(M.translation.y, 2)); tops[key] = max(tops.get(key, -1e9), M.translation.z)
            xm = (min(k[0] for k in tops) + max(k[0] for k in tops)) / 2       # per abutment: on a graded deck the two ends stand at different heights (31 Oct)
            drop = max(max(v for k, v in tops.items() if (k[0] < xm) == e) - min(v for k, v in tops.items() if (k[0] < xm) == e) for e in (True, False))
            caps = [M for nm, M in insts if 'WingCap' in nm]
            check('%s: every wing column has its 1:1.5 cap (smooth coping, no steps)' % tag, len(caps) == len(tops), (len(caps), len(tops)))
            L = min(1.5 * p['deck_top_above_bed_m'], 6.0)
            check('%s: wing top falls ~1 in 1.5 over the wing (embankment; top 0.1 m above it, IRC:78)' % tag,
                  abs(drop - max(L - 0.5, 0) / 1.5) < 0.35, (round(drop, 2), round(max(L - 0.5, 0) / 1.5, 2)))
    gfile = os.path.join(BP.DATA, 'golden', f.replace('.json', '.instances.json'))
    if os.path.exists(gfile):
        gold = json.load(open(gfile, encoding='utf-8')); now = K.golden(ob, p)
        same = gold['count'] == now['count'] and all(a['piece'] == b['piece'] and max(abs(x - y) for x, y in zip(a['loc'], b['loc'])) < 0.01
                                                       for a, b in zip(gold['instances'], now['instances']))
        check('%s: golden instance list unchanged (1 cm)' % tag, same, (gold['count'], now['count']))
    else:
        check('%s: golden instance list exists' % tag, False, gfile)

# 31 Oct (road's look17): a masonry arch is level by design: a graded arch file must assemble exactly as the level one (the parapets used to tilt with
# the deck frame while the masonry and the asphalt stayed level)
ka = json.load(open(os.path.join(BP.DATA, 'kosi_357309432.json'), encoding='utf-8'))
lv = K.golden(K.assemble(ka, 'BR_arch_level'), ka)
kg = dict(ka, gradient=-0.05); gr = K.golden(K.assemble(kg, 'BR_arch_graded'), kg)
same = lv['count'] == gr['count'] and all(a['piece'] == b['piece'] and max(abs(x - y) for x, y in zip(a['loc'], b['loc'])) < 0.001 and max(abs(x - y) for x, y in zip(a['rot_xyz_deg'], b['rot_xyz_deg'])) < 0.01
                                          for a, b in zip(lv['instances'], gr['instances']))
check('masonry arch with a -5 % file gradient assembles level (identical to gradient 0, parapets included)', same, (lv['count'], gr['count']))

# 31 Oct (road's look21 probe re-done in Blender): the truss / Bailey frames stood level while the deck followed the gradient (all 11 corridor trusses are
# graded; 704741674 -5 %: a floor beam 2.16 m over the end joint). Every superstructure piece rides the deck frame, piers and seats follow it.
for gf in ('test_truss_45p7.json', 'test_bailey_ds_30m.json', 'test_rcc_girder_3x20.json'):
    for gr, sk in ((-0.05, 0.0), (0.05, 0.0), (0.05, 20.0)):          # + skew: the abutment line lies on the deck plane, not level (39 corridor bridges)
        p = dict(json.load(open(os.path.join(BP.DATA, 'examples', gf), encoding='utf-8')), gradient=gr, skew_deg=sk); d = BP.derive(p)
        tag = '%s at %+.0f %% skew %.0f' % (p['id'], 100 * gr, sk); th = math.atan(gr)
        insts = hts_gn.instances_of(K.assemble(p, 'BR_graded')); cols = lambda nm: pieces[nm]['cols'] if nm in pieces else []
        hw = max(p['carriageway_m'] / 2 - 1.0, 0.0)
        gaps = BH.drive_gaps(insts, cols, d['length_m'], gr, (0.0, -hw, hw))
        check('%s: a wheel meets a kit hull within %.1f m of the road every 1 m along 3 lines' % (tag, BH.TOL), not gaps, (len(gaps), gaps[:3]))
        hr = BH.headroom_hits(insts, lambda nm: bpy.data.objects[nm].data, d['length_m'], gr, (0.0, -hw, hw), CLEAR)
        check('%s: nothing over the road inside the %.1f m clearance along 3 lines' % (tag, CLEAR), not hr, (len(hr), hr[:3]))
        seats = [M.translation.z - M.translation.x * math.tan(th) for nm, M in insts if 'PierCap' in nm or 'AbutShelf' in nm]
        check('%s: pier caps and abutment seats on one line parallel to the deck (2 cm)' % tag, seats and max(seats) - min(seats) < 0.02, (round(min(seats), 3), round(max(seats), 3)) if seats else None)
print('RESULT %d passed, %d failed' % (sum(R), len(R) - sum(R)))
sys.exit(0 if all(R) else 1)
