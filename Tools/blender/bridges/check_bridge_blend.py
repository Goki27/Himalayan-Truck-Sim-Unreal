"""Test of a SAVED bridge kit .blend (head 31 Oct: the producer opens it to look at the generators):
  "C:/Program Files/Blender Foundation/Blender 5.2/blender.exe" -b <file.blend> --python-exit-code 1 --python check_bridge_blend.py
(1) no numbered duplicates (Name.001) of node groups, objects, collections, meshes or materials; (2) one group per generator and its
weathered _Old twin with the same inputs (the _Old groups are the kit's weathered finish, not stale copies); (3) every demo host uses the
group its parameter file picks (weathering > 0.5 -> _Old); (4) every demo makes its golden instance list (1 cm): the file holds the
current generators; (5) the asphalt rows are on by default (RCC, truss, arch). Exit code 1 on a failure."""
import bpy, json, os, re, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import make_bridge_kit as K
import bridge_params as BP
import bridge_gn as BG
import hts_gn

R = []


def check(name, ok, detail=''):
    R.append(bool(ok)); print(('PASS  ' if ok else 'FAIL  ') + name + (('   ' + str(detail)) if detail != '' else ''))


check('a saved file is open', bool(bpy.data.filepath), bpy.data.filepath)
for label, coll in (('node groups', bpy.data.node_groups), ('objects', bpy.data.objects), ('collections', bpy.data.collections), ('meshes', bpy.data.meshes), ('materials', bpy.data.materials)):
    dup = [d.name for d in coll if re.search(r'\.\d{3}$', d.name)]
    check('no numbered duplicate %s' % label, not dup, dup[:6])
inputs = lambda g: [i.name for i in g.interface.items_tree if getattr(i, 'in_out', '') == 'INPUT']
CLEAN = os.environ.get('HTS_BLEND_CLEAN') == '1'          # the producer's review file (31 Oct): clean finish only, no weathered datablocks at all
if CLEAN:
    olds = [d.name for coll in (bpy.data.node_groups, bpy.data.objects, bpy.data.collections, bpy.data.meshes) for d in coll if '_Old' in d.name]
    check('review file: no _Old datablocks (groups, objects, collections, meshes)', not olds, olds[:6])
for t, (gname, fn) in sorted(BG.GENERATORS.items()):
    g, go = bpy.data.node_groups.get(gname), bpy.data.node_groups.get(gname + '_Old')
    if CLEAN: check('%s exists' % gname, g is not None); continue
    check('%s and its weathered twin %s_Old exist' % (gname, gname), g is not None and go is not None)
    if g and go: check('%s_Old has the same inputs as %s' % (gname, gname), inputs(g) == inputs(go))
extra = [g.name for g in bpy.data.node_groups if g.name.startswith('GN_HTS_Bridge') and g.name.replace('_Old', '') not in {v[0] for v in BG.GENERATORS.values()}]
check('no bridge group outside the generator list', not extra, extra)
for gname in ('GN_HTS_Bridge_RCC', 'GN_HTS_Bridge_Truss', 'GN_HTS_Bridge_Arch'):
    g = bpy.data.node_groups.get(gname)
    w = [i.default_value for i in g.interface.items_tree if getattr(i, 'name', '') == 'DrawWear'] if g else []
    check('%s lays the asphalt by default (DrawWear 1)' % gname, w == [1.0], w)
for fp in K.example_files():
    p = json.load(open(fp, encoding='utf-8')); ob = bpy.data.objects.get('BR_' + p['id'])
    check('demo BR_%s exists' % p['id'], ob is not None)
    if ob is None: continue
    if CLEAN: p = dict(p, age=dict(p.get('age') or {}, weathering=0.0))            # the review file shows every bridge in its clean finish
    m = ob.modifiers.get('HTS_Bridge'); want = K.group_for(p).name
    check('demo BR_%s uses %s (weathering %.2f)' % (p['id'], want, (p.get('age') or {}).get('weathering', 0.0)), m is not None and m.node_group and m.node_group.name == want, m.node_group.name if m and m.node_group else None)
    gfile = os.path.join(BP.DATA, 'golden', os.path.basename(fp).replace('.json', '.instances.json'))
    gold = json.load(open(gfile, encoding='utf-8')); now = K.golden(ob, p)
    same = gold['count'] == now['count'] and all((a['piece'].replace('_Old', '') if CLEAN else a['piece']) == b['piece'] and max(abs(x - y) for x, y in zip(a['loc'], b['loc'])) < 0.01 for a, b in zip(gold['instances'], now['instances']))
    check('demo BR_%s makes its golden instance list (current generator, 1 cm)' % p['id'], same, (gold['count'], now['count']))
print('RESULT %d passed, %d failed' % (sum(R), len(R) - sum(R)))
sys.exit(0 if all(R) else 1)
