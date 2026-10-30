"""Integration test (after ue_bridge_frames.py ran in the private copy): every example bridge placed in UE from its golden list has the same world bounds
as the same bridge assembled by the Geometry Nodes generator in Blender (UE = Blender x, -y, z; 2 cm), every instance was placed, and every kit mesh
used in UE has Nanite on and its UCX collision. Blender headless:
  blender -b --factory-startup --python-exit-code 1 --python check_ue_bridges.py -- <ue_report.json>"""
import bpy, json, os, sys
from mathutils import Vector
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import make_bridge_kit as K
import hts_gn
R = []


def check(name, ok, detail=''):
    R.append(bool(ok)); print(('PASS  ' if ok else 'FAIL  ') + name + (('   ' + str(detail)) if detail != '' else ''))


rep = json.load(open(sys.argv[sys.argv.index('--') + 1], encoding='utf-8'))
man = K.build_all(None, export=False)
check('no mesh missing in UE', not rep['missing'], rep['missing'][:5])
check('no script error in UE', not rep['notes'], [n[:200] for n in rep['notes']])
kit_names = [n for n in man['kit'].pieces]
check('every kit mesh is in the UE report (%d)' % len(kit_names), all(n in rep['meshes'] for n in kit_names), [n for n in kit_names if n not in rep['meshes']][:5])
for n, m in rep['meshes'].items():
    if n.startswith('SM_HTS_Br_'):
        check('UE %s Nanite on' % n, m['nanite'])
        p = man['kit'].pieces.get(n)
        if p and 'bounds_finite' in m:      # head 31 Oct: headless builds can write NaN bounds: finite and equal to the Blender piece (1 cm)
            check('UE %s bounds finite and = Blender size (1 cm)' % n, m['bounds_finite'] and all(abs(a - b) <= 0.011 for a, b in zip(m['size_m'], p['size'])), (m['size_m'], p['size']))
        check('UE %s every slot bound to an M_HTS_Infra_* material (else the grey default: colour lost)' % n, m['materials'] and all(x and x.startswith('M_HTS_Infra_') for x in m['materials']), m['materials'])
        if p and 'nanite_tris' in m:
            check('UE %s Nanite data built: triangles = Blender (%d)' % (n, p['tris']), m['nanite_tris'] == p['tris'], m['nanite_tris'])
        if p and 'convex_collision' in m and m['convex_collision'] < 0:
            pass       # unavailable in a commandlet (-1); the collision count is checked from the engine by check_ue_import.ps1 (AggGeom)
        elif p and 'convex_collision' in m:      # UCX boxes import as convex hulls (simple = sphere / box / capsule only); the import log's AggGeom count is checked by check_ue_import.ps1
            check('UE %s collision hulls = UCX boxes' % n, m['simple_collision'] + m['convex_collision'] == len(p['cols']), (m['simple_collision'], m['convex_collision'], len(p['cols'])))
for fp in K.example_files():
    p = json.load(open(fp, encoding='utf-8')); b = rep['bridges'].get(p['id'])
    if b is None: check('UE placed %s' % p['id'], False); continue
    check('UE %s: every golden instance placed' % p['id'], b['instances'] == b['golden_count'], (b['instances'], b['golden_count']))
    ob = K.assemble(p); lo = Vector((1e9,) * 3); hi = -lo
    for nm, M in hts_gn.instances_of(ob):
        for c in bpy.data.objects[nm].bound_box:
            w = M @ Vector(c); lo = Vector(map(min, lo, w)); hi = Vector(map(max, hi, w))
    oy = b['y_offset_m']; ub = b['ue_bounds_m']
    want = [lo.x, -hi.y + oy, lo.z, hi.x, -lo.y + oy, hi.z]               # mirror Y: Blender max y -> UE min y
    err = max(abs(a - c) for a, c in zip(ub, want))
    check('UE %s: world bounds = Blender bounds (2 cm, Y mirrored)' % p['id'], err < 0.02, ('err %.3f m' % err, [round(v, 2) for v in ub], [round(v, 2) for v in want]))
print('RESULT %d passed, %d failed' % (sum(R), len(R) - sum(R)))
sys.exit(0 if all(R) else 1)
