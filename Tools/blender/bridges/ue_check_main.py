"""Headless placement check of the bridge kit in a project (main or a private copy), without spawning anything:
  UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<this file>" -unattended -nullrhi -stdout
For every golden instance list (Data/Bridges/golden) it loads each piece's mesh from /Game/HimalayanTruckSim/Bridges/Kit (or env-gap's folder),
transforms the mesh's own bounding box with the golden transform mapped to UE (x, -y, z cm; rotation S M S, S = diag(1, -1, 1): the same code as
ue_bridge_frames.py) and writes per bridge the world bounds, plus per mesh Nanite / materials / collision hulls, to the report file
($HTS_BRIDGE_REPORT, default claude_temp/bridges/ue/ue_report_main.json). check_ue_bridges.py compares it with the Blender generator."""
import unreal, json, math, os, sys

ROOT = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim'
sys.path.insert(0, ROOT + '/Tools/blender/bridges')
from ue_bridge_frames_core import ue_rotator, mesh_facts_of, find_mesh, KIT       # shared with the GUI frame script
GOLD = ROOT + '/Data/Bridges/golden'
OUT = os.environ.get('HTS_BRIDGE_REPORT', 'D:/HimalayanTruckSim_UE/claude_temp/bridges/ue/ue_report_main.json')
report = dict(meshes={}, bridges={}, frames=[], notes=[], missing=[])
try:
    for f in sorted(x for x in os.listdir(GOLD) if x.endswith('.instances.json')):
        g = json.load(open(os.path.join(GOLD, f), encoding='utf-8')); lo = [1e18] * 3; hi = [-1e18] * 3; n = 0; kinds = set()
        for r in g['instances']:
            m = find_mesh(r['piece'], report)
            if m is None: continue
            if r['piece'] not in report['meshes']:
                report['meshes'][r['piece']] = mesh_facts_of(m)
                bb = m.get_bounding_box(); vals = [bb.min.x, bb.min.y, bb.min.z, bb.max.x, bb.max.y, bb.max.z]
                report['meshes'][r['piece']]['bounds_finite'] = all(math.isfinite(v) and abs(v) < 1e7 for v in vals)
                if 'nanite_probe' not in report:                # what the Python API exposes about Nanite data (cluster counts are C++ only in 5.8)
                    pr = {}
                    for nm in dir(m):
                        if 'nanite' in nm.lower():
                            try:
                                v = getattr(m, nm); pr[nm] = str(v() if callable(v) else v)[:200]
                            except Exception as ex: pr[nm] = 'call failed: %s' % str(ex)[:80]
                    report['nanite_probe'] = pr
            kinds.add(r['piece']); n += 1
            t = unreal.Transform(unreal.Vector(r['loc'][0] * 100.0, -r['loc'][1] * 100.0, r['loc'][2] * 100.0), ue_rotator(r['rot_xyz_deg']), unreal.Vector(*r['scale']))
            b = m.get_bounding_box()
            for cx in (b.min.x, b.max.x):
                for cy in (b.min.y, b.max.y):
                    for cz in (b.min.z, b.max.z):
                        w = unreal.MathLibrary.transform_location(t, unreal.Vector(cx, cy, cz))
                        for i, v in enumerate((w.x, w.y, w.z)): lo[i] = min(lo[i], v); hi[i] = max(hi[i], v)
        report['bridges'][g['id']] = dict(file=f, instances=n, golden_count=g['count'], distinct_meshes=len(kinds), y_offset_m=0.0,
                                          ue_bounds_m=[round(v / 100.0, 3) for v in lo] + [round(v / 100.0, 3) for v in hi])
    for path in unreal.EditorAssetLibrary.list_assets(KIT, recursive=False):          # EVERY mesh of the kit, not only the ones the examples use (head 31 Oct)
        nm = path.split('.')[-1]
        if not nm.startswith('SM_HTS_Br_') or nm in report['meshes']: continue
        m = unreal.EditorAssetLibrary.load_asset(path)
        if not isinstance(m, unreal.StaticMesh): continue
        report['meshes'][nm] = mesh_facts_of(m); bb = m.get_bounding_box()
        report['meshes'][nm]['bounds_finite'] = all(math.isfinite(v) and abs(v) < 1e7 for v in (bb.min.x, bb.min.y, bb.min.z, bb.max.x, bb.max.y, bb.max.z))
except Exception as ex:
    import traceback
    report['notes'].append('error: %r\n%s' % (ex, traceback.format_exc()))
json.dump(report, open(OUT, 'w'), indent=1)
unreal.log('HTSBRIDGE main check written %s: %d bridges, %d meshes, %d missing, %d notes' % (OUT, len(report['bridges']), len(report['meshes']), len(report['missing']), len(report['notes'])))
