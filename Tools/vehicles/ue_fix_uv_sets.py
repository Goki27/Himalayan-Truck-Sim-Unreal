"""Editor script: merges the UV sets of the Unity-export truck meshes into UV set 0.
The meshes carry up to three UV sets and each material's islands live in ONE of them (the other sets hold a single default point (0, 1) for those faces);
Unreal's material reads set 0 only, so the cab, planks, tarp ... sampled the dark margin of their atlas (a charcoal cab; the Unity game shows it cream).
Per material slot the set with the most real (non-collapsed) triangles is taken; every triangle of the slot gets that set's UVs written into set 0.
Arguments: D:/HimalayanTruckSim_UE/scratch/ue_fix_uv_args.json  {"meshes": ["/Game/.../Body", ...], "dry_run": false, "dest_suffix": ""}
(dest_suffix "_UVTEST" duplicates the mesh first and fixes the copy). Prints the chosen set per slot."""
import json, unreal

A = json.load(open('D:/HimalayanTruckSim_UE/scratch/ue_fix_uv_args.json'))
Q = unreal.GeometryScript_MeshQueries
UV = unreal.GeometryScript_UVs
eal = unreal.EditorAssetLibrary


def real(uvs):
    return len({(round(u.x, 4), round(u.y, 4)) for u in uvs}) > 1


for path in A['meshes']:
    target = path + A.get('dest_suffix', '')
    if A.get('dest_suffix'):
        if eal.does_asset_exist(target): eal.delete_asset(target)
        eal.duplicate_asset(path, target)
    sm = unreal.load_asset(target)
    dm = unreal.DynamicMesh()
    unreal.GeometryScript_AssetUtils.copy_mesh_from_static_mesh(sm, dm, unreal.GeometryScriptCopyMeshFromAssetOptions(), unreal.GeometryScriptMeshReadLOD(unreal.GeometryScriptLODType.MAX_AVAILABLE, 0))
    nsets = Q.get_num_uv_sets(dm)
    r = unreal.GeometryScript_Materials.get_all_triangle_material_i_ds(dm)
    mids = list(unreal.GeometryScript_List.convert_index_list_to_array([x for x in r if not isinstance(x, (bool, unreal.DynamicMesh))][0]))
    slots = sorted(set(mids))
    by_slot = {s: [i for i, m in enumerate(mids) if m == s] for s in slots}
    choice = {}
    for s in slots:
        tris = by_slot[s]
        sample = tris[::max(1, len(tris) // 400)]
        score = []
        for ch in range(nsets):
            score.append(sum(1 for t in sample if real(Q.get_triangle_u_vs(dm, ch, t)[:3])) / max(1, len(sample)))
        best = max(range(nsets), key=lambda c: (score[c], -c))
        if score[0] >= 0.5 * max(score) and score[0] > 0.05: best = 0           # set 0 already holds the data: leave it
        choice[s] = best
        print('%s slot %2d (%5d tris): real fraction per set %s -> set %d' % (target.rsplit('/', 1)[1], s, len(tris), ['%.2f' % x for x in score], best))
    if A.get('dry_run'):
        continue
    changed = 0
    for s in slots:
        ch = choice[s]
        if ch == 0: continue
        for t in by_slot[s]:
            uvs = Q.get_triangle_u_vs(dm, ch, t)
            if real(uvs[:3]) or True:
                UV.set_mesh_triangle_u_vs(dm, 0, t, unreal.GeometryScriptUVTriangle(uvs[0], uvs[1], uvs[2]))
                changed += 1
    opts = unreal.GeometryScriptCopyMeshToAssetOptions()
    opts.set_editor_property('replace_materials', False)
    opts.set_editor_property('enable_recompute_normals', False)
    opts.set_editor_property('enable_recompute_tangents', False)
    opts.set_editor_property('apply_nanite_settings', False)
    res = unreal.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(dm, sm, opts, unreal.GeometryScriptMeshWriteLOD(False, 0))
    print('wrote', target, 'triangles changed', changed, 'outcome', res)
    eal.save_loaded_asset(sm)
print('DONE')
