"""Right-hand-drive cabs of the seven drivable trucks (Blender, headless). India drives on the left of the road and the driver sits on the RIGHT of the cab (producer order 2026-10-28); the three purchased
cabs (Kraz250 family = Yak, Magirus290 = Markhor, CT680 = Monal) are left-hand drive. This script reads the Unity exports (frozen, never changed), turns the INTERIOR into its mirror image and writes
a new FBX per truck, the same names, materials, LODs and axes (checked: the same file settings as the Unity export):

  blender -b --factory-startup --python Tools/blender/make_rhd_cabs.py -- [--out D:/HimalayanTruckSim_UE/assets/trucks_rhd] [--only Kraz250,CT680] [--report-only]

What is mirrored (rhd_cab.py): the faces of the interior materials inside the cab (dash with its dials, wipers, seats, console, floor with pedals and gear lever, the hanging props), picture kept (UV flipped
per island); what is moved without being mirrored: the steering wheel and every needle (they carry their own shape: a needle that rests at 7 o'clock still rests there) about the centre line, and the
eye / hood locators. Never touched: the exterior (shell, glass, lamps, mirrors, frame, wheels), so no lettering on the outside is turned round. The mirrors stay on both sides.
Output per truck: <out>/<Folder>/<Folder>.fbx, <Folder>_report.json (the Unity report with the gauge pivots / axes and the locators mirrored: Tests/VehicleCore/tools/VehicleDataMain.cpp and
Tools/blender/make_cab_gauges.py read it in place of the Unity one), textures/ (copies: the FBX points at them; the cleaned cab textures of claude_temp/out/truck_cab replace the Unity ones).
"""
import bpy, os, sys, json, shutil
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import rhd_cab

ARGV = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []


def opt(flag, default):
    return ARGV[ARGV.index(flag) + 1] if flag in ARGV else default


TRUCKS = 'D:/HimalayanTruckSim/Assets/_MAIN_DoNotDelete/HimalayanTruckSim/Art/Trucks'
OUT = opt('--out', 'D:/HimalayanTruckSim_UE/assets/trucks_rhd')
CLEAN = 'D:/HimalayanTruckSim_UE/claude_temp/out/truck_cab'            # cleaned cab textures (Tools/blender/truck_cab_clean.py): replace the Unity ones of the same name
ONLY = [s for s in opt('--only', '').split(',') if s]
REPORT_ONLY = '--report-only' in ARGV

# The interior of every cab: materials that are interior inside the box (x: the cab width; y: from FRONT m in front of the steering wheel to BACK m behind it; z above the floor),
# and the materials of which only the faces WITHOUT a mirror partner are taken (the wiper arms of the cab shell material: the shell itself is symmetric and stays).
CABS = {
    'kraz': dict(folders=('Kraz250', 'Kraz250Dump', 'Kraz250Tanker', 'Kraz250Cement', 'Kraz250Mixer'),
                 interior={'M_Kraz_Interior', 'M_Kraz_Dashboard', 'M_Kraz_Accessories', 'M_Kraz_Accessories2'}, asym={'M_Kraz_Cab', 'M_Kraz_CabOrange'},
                 front=0.95, back=1.1, zmin=1.0, halfwidth=1.25),
    'magirus': dict(folders=('Magirus290',), interior={'M_Magirus_Interior', 'M_Magirus_Seats', 'M_Magirus_Dashboard', 'M_Magirus_InteriorGlass'}, asym={'M_Magirus_Cab2'},
                    front=0.95, back=1.1, zmin=1.0, halfwidth=1.25),
    'ct680': dict(folders=('CT680',), interior={'M_CT680_Interior', 'M_CT680_InteriorDecals', 'M_CT680_Dashboard', 'M_CT680_GaugeGlass'}, asym=set(),
                  front=0.95, back=1.1, zmin=1.0, halfwidth=1.25),
}
FOLDER_CAB = {f: k for k, c in CABS.items() for f in c['folders']}


def vert_world(o):
    n = len(o.data.vertices); v = np.empty(n * 3); o.data.vertices.foreach_get('co', v); v = v.reshape(-1, 3)
    m = np.array(o.matrix_world); return v @ m[:3, :3].T + m[:3, 3]


def face_centres(o):
    me = o.data; w = vert_world(o)
    lv = np.empty(len(me.loops), dtype=np.int32); me.loops.foreach_get('vertex_index', lv)
    ls = np.empty(len(me.polygons), dtype=np.int32); me.polygons.foreach_get('loop_start', ls)
    lt = np.empty(len(me.polygons), dtype=np.int32); me.polygons.foreach_get('loop_total', lt)
    return np.array([w[lv[a:a + b]].mean(0) for a, b in zip(ls, lt)])


def asym_faces(o, box):
    """Indices of the faces of the box that have no mirror partner (centre at the mirrored place within 2.5 cm)."""
    fc = face_centres(o); grid = set(); idx = np.where(box(fc))[0]
    for i in idx: grid.add(tuple(np.round(fc[i] * 40).astype(int)))
    out = set()
    for i in idx:
        c = fc[i].copy(); c[0] = -c[0]; k = np.round(c * 40).astype(int)
        if not any((k[0] + a, k[1] + b, k[2] + d) in grid for a in (-1, 0, 1) for b in (-1, 0, 1) for d in (-1, 0, 1)): out.add(int(i))
    return out


def convert(folder, out_dir):
    cfg = CABS[FOLDER_CAB[folder]]
    src = '%s/%s/%s.fbx' % (TRUCKS, folder, folder)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.wm.fbx_import(filepath=src); bpy.context.view_layer.update()
    wheel = bpy.data.objects['Steering_Wheel']
    cx = float(np.mean(vert_world(wheel)[:, 0]))
    assert cx > 0.2, '%s: the wheel is not on the left (x %.3f): already converted?' % (folder, cx)
    wy = float(np.mean(vert_world(wheel)[:, 1]))
    box = lambda fc: (fc[:, 1] > wy - cfg['front']) & (fc[:, 1] < wy + cfg['back']) & (fc[:, 2] > cfg['zmin']) & (np.abs(fc[:, 0]) < cfg['halfwidth'])
    stats = {}
    uv_choice = {}
    for o in bpy.data.objects:                                          # the engine samples UV set 0: merge the Unity export's sets once, as the Content meshes were (Docs/VEHICLE_CATALOGUE.md)
        if o.type == 'MESH': uv_choice[o.name] = rhd_cab.merge_uv_sets(o)
    print('UVSETS', folder, uv_choice.get('Body'), flush=True)
    for name in ('Body', 'Body__Lv1', 'Body__Lv2'):
        o = bpy.data.objects[name]; mats = [s.material.name if s.material else '' for s in o.material_slots]
        asym = asym_faces(o, box) if name == 'Body' else set()          # the coarse LODs: no wipers (a decimated mesh has no clean mirror partners; far away)
        mo = o.data
        fc = face_centres(o); chosen = set()
        for i in range(len(mo.polygons)):
            m = mats[mo.polygons[i].material_index]
            if not box(fc[i:i + 1])[0]: continue
            if m in cfg['interior'] or (m in cfg['asym'] and i in asym): chosen.add(i)
        n = 0 if REPORT_ONLY else rhd_cab.mirror_faces(o, indices=chosen)
        assert REPORT_ONLY or n == len(chosen), '%s %s: %d faces chosen, %d mirrored' % (folder, name, len(chosen), n)
        stats[name] = (len(chosen), n)
    rep = json.load(open('%s/%s/%s_report.json' % (TRUCKS, folder, folder)))
    rep['rhd'] = {'about': 'interior mirrored by Tools/blender/make_rhd_cabs.py: the driver sits on the right; gauge pivots / axes and the locators are the mirrored numbers', 'faces': {k: v[0] for k, v in stats.items()}}
    for g in rep['gauges']:
        o = bpy.data.objects[g['name']]
        px = g['pivot_blender'][0]
        if not REPORT_ONLY: rhd_cab.move_part(o, pivot_x=px)
        g['pivot_blender'][0] = -px; g['normal_blender'][0] = -g['normal_blender'][0]
        for k in ('pivot_unity', 'axis_unity'):
            if k in g: g[k][0] = -g[k][0]
    if not REPORT_ONLY:
        rhd_cab.move_part(wheel)
        for e in bpy.data.objects:
            if e.type == 'EMPTY' and e.name in ('Loc_CamEye', 'Loc_CamHood'): rhd_cab.move_empty(e)
    for k in ('Loc_CamEye', 'Loc_CamHood'):
        if k in rep.get('lamps', {}):
            v = rep['lamps'][k]; v[0] = -v[0]                          # Unity space: x = -x_blender
    os.makedirs(out_dir, exist_ok=True)
    if not REPORT_ONLY:
        bpy.ops.export_scene.fbx(filepath='%s/%s.fbx' % (out_dir, folder), mesh_smooth_type='FACE', apply_scale_options='FBX_SCALE_ALL', path_mode='RELATIVE', embed_textures=False)
    json.dump(rep, open('%s/%s_report.json' % (out_dir, folder), 'w'), indent=1)
    tx = '%s/textures' % out_dir; os.makedirs(tx, exist_ok=True)
    for f in os.listdir('%s/%s/textures' % (TRUCKS, folder)):
        if not f.endswith('.meta'):
            clean = '%s/%s/%s' % (CLEAN, folder, f)
            shutil.copyfile(clean if os.path.exists(clean) else '%s/%s/textures/%s' % (TRUCKS, folder, f), '%s/%s' % (tx, f))
    print('RHD', folder, stats, flush=True)


for folder in FOLDER_CAB:
    if ONLY and folder not in ONLY: continue
    convert(folder, '%s/%s' % (OUT, folder))
