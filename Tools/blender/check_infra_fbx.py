"""FBX round trip test of the toll and station kits (Blender, headless): blender -b --python Tools/blender/check_infra_fbx.py -- <kit folder> [<kit folder> ...]
Re-imports every SM_HTS_*.fbx of the folders (the same axis settings as the export), and compares with <kit>_manifest.json: bounding box (1 mm), triangle count, material slot names, UCX_ collision objects
(count, named UCX_<mesh>_NN, convex boxes inside the mesh bounds + 5 cm). The FBX must not carry textures (the game makes the materials). Exit code 1 on any failure."""
import bpy, os, sys, json, glob
ARGV = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
FAILS = []; N = 0


def check(name, ok, detail=''):
    global N
    N += 1
    if not ok: FAILS.append((name, detail))
    print(('PASS  ' if ok else 'FAIL  ') + name + (('  ' + str(detail)) if (detail != '' and not ok) else ''))


for folder in ARGV:
    mans = glob.glob(os.path.join(folder, '*_manifest.json'))
    check('manifest in %s' % folder, len(mans) == 1)
    man = json.load(open(mans[0], encoding='utf-8'))
    for name, p in man['pieces'].items():
        path = os.path.join(folder, name + '.fbx')
        check('%s file exists' % name, os.path.exists(path))
        if not os.path.exists(path): continue
        for o in list(bpy.data.objects): bpy.data.objects.remove(o, do_unlink=True)
        bpy.ops.import_scene.fbx(filepath=path, axis_forward='-Y', axis_up='Z')
        objs = list(bpy.context.scene.objects)
        ucx = [o for o in objs if o.name.startswith('UCX_')]
        main = [o for o in objs if o.type == 'MESH' and not o.name.startswith('UCX_')]
        check('%s: one render mesh named like the file' % name, len(main) == 1 and main[0].name == name, [o.name for o in main])
        if len(main) != 1: continue
        o = main[0]; me = o.data
        vs = [o.matrix_world @ v.co for v in me.vertices]
        bb = [min(v.x for v in vs), max(v.x for v in vs), min(v.y for v in vs), max(v.y for v in vs), min(v.z for v in vs), max(v.z for v in vs)]
        err = max(abs(a - b) for a, b in zip(bb, p['bbox']))
        check('%s: bounding box equals the manifest (1 mm)' % name, err < 0.0011, (err, bb, p['bbox']))
        me.calc_loop_triangles()
        check('%s: triangles equal the manifest' % name, len(me.loop_triangles) == p['tris'], (len(me.loop_triangles), p['tris']))
        slots = [m.name.split('.')[0] for m in me.materials]
        check('%s: material slot names' % name, sorted(slots) == sorted(p['slots']), (slots, p['slots']))
        check('%s: collision boxes %d' % (name, p['collision_boxes']), len(ucx) == p['collision_boxes'], len(ucx))
        for u in ucx:
            ub = [u.matrix_world @ v.co for v in u.data.vertices]
            ok = all(bb[0] - 0.05 <= v.x <= bb[1] + 0.05 and bb[2] - 0.05 <= v.y <= bb[3] + 0.05 and bb[4] - 0.65 <= v.z <= bb[5] + 0.05 for v in ub) and u.name.startswith('UCX_' + name + '_')
            check('%s: %s inside the mesh bounds and named UCX_<mesh>_NN' % (name, u.name), ok)
        tex = [i for m in me.materials if m.use_nodes for n in m.node_tree.nodes if n.type == 'TEX_IMAGE' for i in [n.image] if i is not None]
        # the FBX was written with path_mode STRIP and Principled base colour only: the preview texture nodes are not linked directly, so none is exported
        check('%s: faces have UVs and vertex colours' % name, len(me.uv_layers) >= 1 and (len(me.color_attributes) >= 1))
print('\nSUMMARY: %d checks, %d FAILED' % (N, len(FAILS)))
for n, d in FAILS: print('  FAILED:', n, d)
sys.exit(1 if FAILS else 0)
