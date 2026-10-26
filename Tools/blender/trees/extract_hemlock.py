# Blender (headless): import the Xfrog master FBX once, keep trees 5, 9, 6 (and 4), world transform applied, base of the trunk at the origin, one .blend per tree.
import bpy, bmesh, sys, json, time, mathutils, statistics
argv = sys.argv[sys.argv.index('--')+1:]
fbx, outdir = argv[0], argv[1]
keep = [5, 9, 6, 4]
t0 = time.time()
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=fbx)
print('imported', time.time() - t0)
stats = {}
for k in keep:
    bark = bpy.data.objects['Bark01_%d' % k]; leaf = bpy.data.objects['Leaf01_%d' % k]
    for o in (bark, leaf):
        o.data.transform(o.matrix_world); o.parent = None; o.matrix_world = mathutils.Matrix.Identity(4)
    # trunk base = middle of the bark vertices in the lowest 1.5 m above the lowest point... use z in [0, 0.5]
    pts = [v.co for v in bark.data.vertices if 0.0 <= v.co.z <= 0.5]
    if len(pts) < 10: pts = [v.co for v in bark.data.vertices if v.co.z < 1.0]
    cx = statistics.median(p.x for p in pts); cy = statistics.median(p.y for p in pts)
    for o in (bark, leaf): o.data.transform(mathutils.Matrix.Translation((-cx, -cy, 0)))
    # leaf islands
    bm = bmesh.new(); bm.from_mesh(leaf.data)
    bm.faces.ensure_lookup_table()
    seen = set(); isl = []
    for f in bm.faces:
        if f.index in seen: continue
        stack = [f]; seen.add(f.index); n = 0
        while stack:
            c = stack.pop(); n += 1
            for e in c.edges:
                for g in e.link_faces:
                    if g.index not in seen: seen.add(g.index); stack.append(g)
        isl.append(n)
    bm.free()
    stats[k] = {'cx': cx, 'cy': cy, 'leaf_tris': len(leaf.data.polygons), 'islands': len(isl), 'island_tris_min': min(isl), 'island_tris_max': max(isl), 'island_tris_mean': sum(isl)/len(isl),
                'bark_tris': len(bark.data.polygons), 'height': max(v.co.z for v in leaf.data.vertices), 'lo_z': min(v.co.z for v in bark.data.vertices)}
    print(k, stats[k], time.time() - t0)
    # export a clean .blend with only these two objects
    bpy.data.libraries.write('%s/hemlock_src_%d.blend' % (outdir, k), {bark, leaf})
json.dump(stats, open(outdir + '/hemlock_src_stats.json', 'w'), indent=1)
