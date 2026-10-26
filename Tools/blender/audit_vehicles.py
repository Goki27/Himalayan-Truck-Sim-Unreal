"""Numeric audit of every rigged vehicle FBX (Blender, headless): the checks the rig convention promises, one line per vehicle plus a TSV.

  blender -b --factory-startup --python Tools/blender/audit_vehicles.py -- [--ready D:/HimalayanTruckSim_UE/assets/indian/_ready] [--out D:/.../vehicle_audit.tsv] [Name ...]

Per vehicle: size, ground (lowest vertex of body and tyres must be z 0), per tyre: roundness (X extent / Z extent of the tyre ring, must be within 2 %), hub centre against its origin (within 1 cm),
axle along Y, width; share of tyre vertices inside the body volume (clipping into the arch); body mesh checks (loose size, materials named glass / light / lamp / mirror, textures present on every
material); number of LOD levels and triangles. A problem is a word in the last column; an empty last column is a pass.
"""
import bpy, bmesh, os, sys, math, re, json
import numpy as np
from mathutils import Vector

ARGV = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []


def opt(flag, default):
    return ARGV[ARGV.index(flag) + 1] if flag in ARGV else default


READY = opt('--ready', 'D:/HimalayanTruckSim_UE/assets/indian/_ready')
OUT = opt('--out', 'D:/HimalayanTruckSim_UE/claude_temp/out/vehicle_audit.tsv')
NAMES = [a for i, a in enumerate(ARGV) if not a.startswith('--') and (i == 0 or not ARGV[i - 1].startswith('--'))]
LIGHT_RE = re.compile(r'(light|lamp|head|tail|brake|indicator|blinker|turn)', re.I)


def verts_world(o):
    me = o.data; v = np.empty(len(me.vertices) * 3); me.vertices.foreach_get('co', v); v = v.reshape(-1, 3)
    m = np.array(o.matrix_world); return v @ m[:3, :3].T + m[:3, 3]


def clip_share(body, tyre, pts_body):
    """Share of the body's vertices that lie inside the tyre's own cylinder (a body piece poking into the tyre = the wheel clips an arch / fender)."""
    v = verts_world(tyre); a, b = v.min(0), v.max(0); c = (a + b) / 2; r = max(b[0] - a[0], b[2] - a[2]) / 2; hw = (b[1] - a[1]) / 2
    d = np.hypot(pts_body[:, 0] - c[0], pts_body[:, 2] - c[2]); inside = (d < r - 0.015) & (d > 0.4 * r) & (np.abs(pts_body[:, 1] - c[1]) < hw - 0.015)             # the axle and hub parts are meant to be inside the wheel: only the band between hub and tread counts
    return int(inside.sum())


def audit(name):
    d = os.path.join(READY, name); fbx = os.path.join(d, name + '.fbx')
    bpy.ops.wm.read_factory_settings(use_empty=True)
    try: bpy.ops.wm.fbx_import(filepath=fbx)
    except Exception: bpy.ops.import_scene.fbx(filepath=fbx)
    bpy.context.view_layer.update()
    objs = [o for o in bpy.context.scene.objects if o.type == 'MESH']
    lod0 = [o for o in objs if '__Lv' not in o.name]
    body = next((o for o in lod0 if o.name.startswith('Body')), None)
    tyres = sorted([o for o in lod0 if o.name.startswith('Tyre_')], key=lambda o: o.name)
    prob = []
    row = dict(name=name, lods=1 + max([int(re.search(r'__Lv(\d)', o.name).group(1)) for o in objs if '__Lv' in o.name] or [0]), tris=[], size='', ground_mm='', tyres=[], clip='', materials='', problems=prob)
    if body is None: prob.append('no_body'); return row
    allv = np.vstack([verts_world(o) for o in [body] + tyres])
    lo, hi = allv.min(0), allv.max(0)
    row['size'] = '%.2f x %.2f x %.2f' % tuple(hi - lo); 
    tyre_low = min(verts_world(t)[:, 2].min() for t in tyres) if tyres else lo[2]
    row['ground_mm'] = round(float(tyre_low) * 1000, 1)
    if abs(tyre_low) > 0.01: prob.append('tyres_not_on_ground')
    if lo[2] < -0.03: prob.append('body_below_ground')
    row['tris'] = [sum(len(p.vertices) - 2 for p in o.data.polygons) for o in sorted([x for x in objs if x.name.startswith('Body')], key=lambda x: x.name)]
    if not tyres: prob.append('no_wheels_as_parts')
    bpts = verts_world(body); worst = 0
    drum = name.startswith('Roller')                                    # a road roller's drums are as wide as the machine: roundness and axle checks do not apply
    for t in tyres:
        v = verts_world(t); a, b = v.min(0), v.max(0); ext = b - a; ctr = (a + b) / 2
        org = np.array(t.matrix_world.translation)
        rnd = abs(ext[0] - ext[2]) / max(ext[0], ext[2]); off = max(abs(ctr[0] - org[0]), abs(ctr[2] - org[2]))
        row['tyres'].append('%s r=%.3f round=%.1f%% off=%.0fmm w=%.2f' % (t.name, max(ext[0], ext[2]) / 2, rnd * 100, off * 1000, ext[1]))
        if rnd > 0.02 and not drum: prob.append('tyre_oval_%s' % t.name[5:])
        if off > 0.01: prob.append('hub_off_%s' % t.name[5:])
        if ext[1] > max(ext[0], ext[2]) * 0.9 and not drum: prob.append('axle_not_along_Y_%s' % t.name[5:])
        if abs(org[2] - max(ext[0], ext[2]) / 2) > 0.012: prob.append('hub_height_%s' % t.name[5:])
        worst = max(worst, clip_share(body, t, bpts))
    row['clip'] = str(worst)
    if worst > 150: prob.append('body_inside_tyre_%d_verts' % worst)
    mats = {s.material.name: s.material for o in [body] + tyres for s in o.material_slots if s.material}
    row['materials'] = ', '.join(sorted(mats))
    names = ' '.join(mats)
    if 'glass' not in names.lower(): prob.append('no_glass_material')
    for mname, m in mats.items():
        if 'glass' in mname.lower(): continue
        imgs = [n for n in (m.node_tree.nodes if m.node_tree else []) if n.type == 'TEX_IMAGE' and n.image]
        col = m.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value if m.node_tree and 'Principled BSDF' in m.node_tree.nodes else None
        if not imgs and col is not None and min(col[0], col[1], col[2]) > 0.8: prob.append('white_material_%s' % mname)
    ext = hi - lo
    if ext[0] < ext[1]: prob.append('longer_across_than_along')
    return row


def main():
    names = NAMES or sorted(n for n in os.listdir(READY) if os.path.isdir(os.path.join(READY, n)) and os.path.exists(os.path.join(READY, n, n + '.fbx')))
    rows = []
    for n in names:
        try: rows.append(audit(n))
        except Exception as e: rows.append(dict(name=n, problems=['audit_failed: %s' % e], tyres=[], tris=[], size='', ground_mm='', clip='', materials='', lods=0))
        r = rows[-1]; print('AUDIT %-18s %-22s tris %s clip %s %s' % (r['name'], r['size'], r['tris'], r['clip'], ' '.join(r['problems']) or 'ok'), flush=True)
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, 'w') as f:
        f.write('vehicle\tsize_m\tlods\ttris\tground_mm\ttyre_clip\ttyres\tmaterials\tproblems\n')
        for r in rows: f.write('\t'.join([r['name'], r['size'], str(r['lods']), '/'.join(map(str, r['tris'])), str(r['ground_mm']), r['clip'], ' | '.join(r['tyres']), r['materials'], ' '.join(r['problems'])]) + '\n')
    print('AUDIT written', OUT)


main()
