"""The producer's review file (31 Oct): every demo bridge in its CLEAN finish on the readable generators, no weathered (_Old) datablocks at all.
blender -b --factory-startup --python make_review_blend.py -- <out.blend>   (a new file: never over a file someone has open)"""
import bpy, json, os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import make_bridge_kit as K

out = sys.argv[sys.argv.index('--') + 1]
if os.path.exists(out): raise SystemExit('refused: %s exists (write a new file)' % out)
K.build_all(None, export=False)
coll = bpy.data.collections.new('HTS_Bridge_Demos'); bpy.context.scene.collection.children.link(coll)
for k, fp in enumerate(K.example_files()):
    p = json.load(open(fp, encoding='utf-8')); p['age'] = dict(p.get('age') or {}, weathering=0.0)
    ob = K.assemble(p)
    for c in list(ob.users_collection): c.objects.unlink(ob)
    coll.objects.link(ob); ob.location = (0.0, 80.0 * k, 0.0)
for bag in (bpy.data.objects, bpy.data.node_groups, bpy.data.collections):
    for d in [d for d in bag if '_Old' in d.name]: bag.remove(d)
bpy.data.orphans_purge(do_local_ids=True, do_linked_ids=True, do_recursive=True)
for d in [d for d in bpy.data.meshes if '_Old' in d.name]: bpy.data.meshes.remove(d)
bpy.ops.wm.save_as_mainfile(filepath=out, check_existing=False, compress=True)
print('REVIEW saved', out, 'groups', len(bpy.data.node_groups), 'objects', len(bpy.data.objects))
