"""Break tests of the bridge kit (Blender headless): blender -b --factory-startup --python-exit-code 1 --python break_bridge_kit.py
Each case tries to make the kit do the wrong thing quietly; it must refuse loudly or stay bounded instead."""
import bpy, json, math, os, shutil, stat, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import make_bridge_kit as K
import bridge_params as BP
import hts_gn
import bridge_hulls as BH
R = []


def check(name, ok, detail=''):
    R.append(bool(ok)); print(('PASS  ' if ok else 'FAIL  ') + name + (('   ' + str(detail)) if detail != '' else ''))


# 1 shared textures missing: refuse, write nothing into the folder
empty = tempfile.mkdtemp(prefix='hts_notex_'); real = K.TEX_DIR; K.TEX_DIR = empty
try:
    K.build_all(None, export=False); check('missing textures refused', False, 'built anyway')
except RuntimeError as ex:
    check('missing textures refused', True, str(ex)[:70])
check('nothing written into the texture folder', os.listdir(empty) == [], os.listdir(empty))
K.TEX_DIR = real; shutil.rmtree(empty, ignore_errors=True)

man = K.build_all(None, export=False)
base = json.load(open(os.path.join(K.EXAMPLES, 'test_rcc_girder_3x20.json'), encoding='utf-8'))

# 2 hostile parameter files through the driver: every one must raise ValueError before the generator sees it
for name, change in [('zero span', dict(spans_m=[0.0])), ('500 m RCC span', dict(spans_m=[500.0])), ('negative height', dict(deck_top_above_bed_m=-3.0)),
                     ('NaN width', dict(deck_width_m=float('nan'))), ('no spans', dict(spans_m=[])), ('skew 89 deg', dict(skew_deg=89.0)),
                     ('gradient 1.0', dict(gradient=1.0)), ('type missing', dict(type=None)), ('10000 spans', dict(spans_m=[20.0] * 10000)),
                     ('jhula 500 m with a 3 m tower', dict(type='jhula', spans_m=[500.0], carriageway_m=1.06, deck_width_m=1.3, jhula=dict(sag_ratio=0.09, tower_h_m=3.0))),
                     ('jhula with a tower too low for its sag', dict(type='jhula', spans_m=[100.0], carriageway_m=1.06, deck_width_m=1.3, jhula=dict(sag_ratio=0.12, tower_h_m=4.0))),
                     ('arch taller than the deck height', dict(type='masonry_arch', spans_m=[30.8], length_m=40.0, railing='masonry_parapet', deck_top_above_bed_m=4.0, arch=dict(rise_m=7.7)))]:
    p = dict(base, **change)
    try:
        K.assemble(p, 'BR_hostile'); check('driver refuses: ' + name, False, 'assembled')
    except ValueError as ex:
        check('driver refuses: ' + name, True, str(ex)[:90])
    except Exception as ex:
        check('driver refuses: ' + name, False, 'wrong error %s %s' % (type(ex).__name__, ex))

# 3 hostile numbers straight into the GN groups (an artist typing in the modifier, bypassing the validator): bounded, no crash, nothing below a sane floor
ob = K.assemble(base, 'BR_direct')
mod = ob.modifiers['HTS_Bridge']
for name, vals in [('zero length', dict(LengthM=0.0)), ('negative height', dict(HeightM=-5.0)), ('zero spans', dict(Spans=0.0)), ('huge length', dict(LengthM=2000.0, Spans=1.0)),
                   ('girders 0', dict(Girders=0.0)), ('NaN height', dict(HeightM=float('nan')))]:
    K.apply_params(ob, base)
    try:
        for k, v in vals.items(): hts_gn.set_input(mod, k, v)
        ob.update_tag(); n = len(hts_gn.instances_of(ob))
        check('GN stays bounded: ' + name, n <= 400000, n)
    except Exception as ex:
        check('GN stays bounded: ' + name, False, repr(ex)[:90])
bpy.data.objects.remove(ob, do_unlink=True)

# 4 export to a folder that cannot be made
try:
    K.build_all('Q:/no/such/drive/bridges', export=True); check('bad output folder refused', False, 'reported success')
except Exception as ex:
    check('bad output folder refused', True, type(ex).__name__)

# 5 export to a path with spaces and non-ASCII; over a stale file (kept, not deleted); every FBX re-imports at real size
out = os.path.join(tempfile.gettempdir(), 'hts bridge ä प')
shutil.rmtree(out, ignore_errors=True); os.makedirs(os.path.join(out, 'fbx'))
open(os.path.join(out, 'fbx', 'SM_HTS_Br_Stale.fbx'), 'w').write('x')
try:
    man = K.build_all(out, export=True, blend=True)
    fb = os.path.join(out, 'fbx')
    check('odd output path: every piece written', all(os.path.getsize(os.path.join(fb, n + '.fbx')) > 1000 for n in man['pieces']), len(man['pieces']))
    check('stale file not deleted', os.path.exists(os.path.join(fb, 'SM_HTS_Br_Stale.fbx')))
    check('blend saved', os.path.exists(os.path.join(out, K.BLEND_NAME)))
    check('manifest written', os.path.exists(os.path.join(fb, 'bridge_kit_manifest.json')))
    # round trip: 3 pieces back through the FBX importer keep their size (cm in the file, legacy importer convention)
    for n in ('SM_HTS_Br_DeckSlab_2x2', 'SM_HTS_Br_BaileyPanel', 'SM_HTS_Br_Voussoir_D1p2_W2'):
        clash = bpy.data.objects.get(n)
        if clash: clash.name = n + '_kit_tmp'                 # free the name, so the re-import shows the FBX's own node name
        before = set(bpy.data.objects); bpy.ops.import_scene.fbx(filepath=os.path.join(fb, n + '.fbx'))
        new = [o for o in set(bpy.data.objects) - before if o.type == 'MESH' and not o.name.startswith('UCX_')]
        ucx = [x for x in set(bpy.data.objects) - before if x.name.startswith('UCX_')]
        o = new[0]
        check('FBX keeps the mesh name (UE pairs UCX_<name>_NN by it): ' + n, o.name == n, o.name)
        check('FBX UCX boxes named for the mesh: ' + n, len(ucx) == man['pieces'][n]['collision_boxes'] and all(x.name.startswith('UCX_%s_' % o.name) for x in ucx), [x.name for x in ucx])
        dims = [round(v, 3) for v in o.dimensions]; want = man['pieces'][n]['size']
        check('FBX round trip keeps the size: ' + n, all(abs(a - b) < 0.01 for a, b in zip(sorted(dims), sorted(want))), (dims, want))
        for o in set(bpy.data.objects) - before: bpy.data.objects.remove(o, do_unlink=True)
        if clash: clash.name = n
except Exception as ex:
    check('odd output path works', False, repr(ex)[:120])

# 6 read-only target file: the export must fail loudly, not report success
ro = os.path.join(out, 'fbx', 'SM_HTS_Br_DeckSlab_2x2.fbx')
if os.path.exists(ro):
    os.chmod(ro, stat.S_IREAD)
    try:
        K.build_all(out, export=True, blend=False); check('read-only FBX refused', False, 'no error')
    except Exception as ex:
        check('read-only FBX refused', True, type(ex).__name__)
    os.chmod(ro, stat.S_IWRITE | stat.S_IREAD)
shutil.rmtree(out, ignore_errors=True)

# 7 the golden check catches a moved piece (tests the test)
man = K.build_all(None, export=False)          # a fresh build: the failed export above stops its build before the piece objects are made
gfile = os.path.join(BP.DATA, 'golden', 'test_rcc_girder_3x20.instances.json')
gold = json.load(open(gfile, encoding='utf-8')); ob = K.assemble(base, 'BR_gold'); now = K.golden(ob, base)
gold['instances'][5]['loc'][2] += 0.05
same = all(a['piece'] == b['piece'] and max(abs(x - y) for x, y in zip(a['loc'], b['loc'])) < 0.01 for a, b in zip(gold['instances'], now['instances']))
check('golden comparison catches a 5 cm move', not same)

# 8 a truck falls through (head 31 Oct): the collision checks must catch a missing deck hull, an arch without its walk surface, a flat ramp hull
pcs = man['kit'].pieces; cols = lambda nm: pcs[nm]['cols'] if nm in pcs else []
d = BP.derive(base); ob = K.assemble(base, 'BR_hull')
lines = (0.0, -(base['carriageway_m'] / 2 - 1.0), base['carriageway_m'] / 2 - 1.0)
check('drive check passes the RCC example as built', not BH.drive_gaps(hts_gn.instances_of(ob), cols, d['length_m'], base.get('gradient', 0.0), lines))
nodeck = lambda nm: [] if ('DeckSlab' in nm or 'DeckWear' in nm) else cols(nm)        # both deck layers (the asphalt tiles carry hulls too)
g = BH.drive_gaps(hts_gn.instances_of(ob), nodeck, d['length_m'], base.get('gradient', 0.0), lines)
check('drive check catches deck slab + asphalt without hulls (samples over a girder still meet its top 0.28 m down)', len(g) > 0, len(g))
ow = K.assemble(base, 'BR_hull_nowear'); hts_gn.set_input(ow.modifiers['HTS_Bridge'], 'DrawWear', 0.0); ow.update_tag()
g = BH.drive_gaps(hts_gn.instances_of(ow), cols, d['length_m'], base.get('gradient', 0.0), (0.0,), tol=0.01)
check('flush check catches the RCC deck without its asphalt (a 56 mm step at the joints)', len(g) > 0 and abs(g[0][3] + 0.056) < 0.002, g[:1])
arch = json.load(open(os.path.join(BP.DATA, 'examples', 'test_arch_3x12.json'), encoding='utf-8')); da = BP.derive(arch)
oa = K.assemble(arch, 'BR_hull_arch'); hts_gn.set_input(oa.modifiers['HTS_Bridge'], 'DrawWear', 0.0); oa.update_tag()
g = BH.drive_gaps(hts_gn.instances_of(oa), cols, da['length_m'], 0.0, (0.0,))
check('drive check catches an arch without its walk surface (DrawWear 0)', len(g) > 10, len(g))
ramp = pcs['SM_HTS_Br_BaileyRamp']
flat = [tuple(c[:6]) for c in ramp['cols']]
check('piece check catches a flat box hull over the 0.45 m ramp', BH.piece_top_gaps(ramp['me'], flat) and not BH.piece_top_gaps(ramp['me'], ramp['cols']))
check('drive check: a wheel under a NaN gradient finds nothing, not a crash', isinstance(BH.drive_gaps(hts_gn.instances_of(ob), cols, d['length_m'], float('nan'), (0.0,)), list))

# 9 z-fighting (31 Oct, Kosi in game): the masonry fill's top back in the asphalt plane must be caught; under a parapet it is hidden, not reported
mesh_of = lambda nm: bpy.data.objects[nm].data
ok = K.assemble(json.load(open(os.path.join(BP.DATA, 'kosi_357309432.json'), encoding='utf-8')), 'BR_zf')
check('z-fight check passes the Kosi arch as built', not BH.coplanar_under_wear(hts_gn.instances_of(ok), cols, mesh_of))
blk = bpy.data.objects['SM_HTS_Br_MasonryBlock_2x2_1m_Old'].data; wc = BP.V('gen.wearing_coat_m')
for v in blk.vertices: v.co.z += wc
blk.update(); ok.update_tag()
zf = BH.coplanar_under_wear(hts_gn.instances_of(ok), cols, mesh_of)
check('z-fight check catches the abutment fill raised into the asphalt plane', len(zf) > 50 and all('MasonryBlock' in z[0] for z in zf), (len(zf), zf[:1]))
for v in blk.vertices: v.co.z -= wc
blk.update()
spd = [nm for nm, M in hts_gn.instances_of(ok) if 'Spandrel' in nm]
check('z-fight check: spandrel tops at road level under the parapets are hidden, not reported', spd and not [z for z in zf if 'Spandrel' in z[0]], len(spd))

# 10 headroom (31 Oct, road's look21 probe): a level truss frame on a graded deck put floor beams and portals across the road; the hull checks never saw
# them (no UCX on beams / bracing / portals). The graded 2-span truss as built is clear; a portal dropped 2 m into the clearance must be caught.
pg = json.load(open(os.path.join(BP.DATA, 'examples', 'test_truss_2x45p7_gm5.json'), encoding='utf-8')); dg = BP.derive(pg)
tg = K.assemble(pg, 'BR_head'); hw = pg['carriageway_m'] / 2 - 1.0; CL = BP.V('truss.clear_h_m')
check('headroom check passes the graded 2-span truss as built', not BH.headroom_hits(hts_gn.instances_of(tg), mesh_of, dg['length_m'], pg['gradient'], (0.0, -hw, hw), CL))
pm = [o.data for o in bpy.data.objects if o.name.startswith('SM_HTS_Br_TrussPortal') and o.type == 'MESH']
for me in pm:
    for v in me.vertices: v.co.z -= 2.0
    me.update()
tg.update_tag()
hh = BH.headroom_hits(hts_gn.instances_of(tg), mesh_of, dg['length_m'], pg['gradient'], (0.0, -hw, hw), CL)
check('headroom check catches a portal dropped 2 m into the clearance', hh and all('Portal' in h[4] for h in hh), (len(hh), hh[:1]))
for me in pm:
    for v in me.vertices: v.co.z += 2.0
    me.update()

print('RESULT %d passed, %d failed' % (sum(R), len(R) - sum(R)))
sys.exit(0 if all(R) else 1)
