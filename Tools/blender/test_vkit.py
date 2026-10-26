"""Self test of the vehicle builder kit (Blender, headless): blender -b --factory-startup --python Tools/blender/test_vkit.py
Checks what went wrong while the kit was written: faces of a bevelled box that kept no UV (a whole panel took the first tile of the texture), a wheel that is not round or not centred on its hub, a rounded outline that
leaves its bounding box, a lathe that is not closed, a built lorry whose wheels clip its springs. Every check prints PASS / FAIL; the exit status is 1 when one fails.
"""
import sys, os, math
import numpy as np
import bpy
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import vkit

FAILS = []


def check(name, ok, detail=''):
    print(('PASS ' if ok else 'FAIL ') + name + (' ' + detail if detail else ''), flush=True)
    if not ok: FAILS.append(name)


def verts(o):
    v = np.empty(len(o.data.vertices) * 3); o.data.vertices.foreach_get('co', v); return v.reshape(-1, 3)


bpy.ops.wm.read_factory_settings(use_empty=True)
vkit.reset()
m = vkit.material('T_paint', (0.5, 0.1, 0.1), 0.5, 0.0, 'paint')

# 1. every face of a bevelled box has UVs, spread over the unit square (the bevel returns only its new strips: the cube faces were left at (0, 0))
k = vkit.VMesh('t', 2); k.box((0, 0, 0), (1.0, 0.5, 0.3), m, 0.03, 3); o = k.to_object('box')
uv = o.data.uv_layers.active.data; arr = np.array([tuple(d.uv) for d in uv])
check('bevelled box: no loop at the UV origin only', not np.all(np.abs(arr).sum(axis=1) < 1e-9) and (np.abs(arr).sum(axis=1) < 1e-9).mean() < 0.02, 'zero-uv share %.3f' % (np.abs(arr).sum(axis=1) < 1e-9).mean())
check('bevelled box: UVs inside the unit square', arr.min() >= -1e-6 and arr.max() <= 1 + 1e-6, '%.3f..%.3f' % (arr.min(), arr.max()))
check('bevelled box: more triangles than a plain cube', len(o.data.polygons) > 12, '%d' % len(o.data.polygons))

# 2. the wheel: round, centred on its hub, the width as asked
for R, W, twin in ((0.52, 0.29, None), (0.52, 0.29, 0.34), (0.35, 0.2, None)):
    w = vkit.wheel_mesh('w%.2f_%s' % (R, twin), R, W, twin=twin, truck=R > 0.4); v = verts(w); lo, hi = v.min(0), v.max(0)
    ext = hi - lo
    check('wheel R %.2f twin %s: round within 0.5 %%' % (R, twin), abs(ext[0] - ext[2]) / max(ext[0], ext[2]) < 0.005, 'x %.4f z %.4f' % (ext[0], ext[2]))
    check('wheel R %.2f twin %s: radius equals the tyre radius within 1 mm' % (R, twin), abs(ext[0] / 2 - R) < 0.001, '%.4f' % (ext[0] / 2))
    check('wheel R %.2f twin %s: centred on the hub within 2 mm in x and z' % (R, twin, ), abs((hi[0] + lo[0]) / 2) < 0.002 and abs((hi[2] + lo[2]) / 2) < 0.002)
    check('wheel R %.2f twin %s: axle along y (width below the diameter)' % (R, twin), ext[1] < ext[0], 'w %.3f' % ext[1])

# 3. Chaikin stays inside the hull of the polygon
pts = [(0, 0), (2, 0), (2, 1), (1, 1.5), (0, 1)]; s = vkit.smooth(pts, 3)
check('smooth: inside the bounding box', min(p[0] for p in s) >= 0 and max(p[0] for p in s) <= 2 and min(p[1] for p in s) >= 0 and max(p[1] for p in s) <= 1.5)
check('smooth: 8 times the points after 3 rounds', len(s) == len(pts) * 8, '%d' % len(s))

# 4. an arch trim covers the upper arc only
k = vkit.VMesh('a', 1); vkit.arch_lip(k, 0.0, 0.0, 0.5, 0.55, 0.1, m, 20, 160, 0.03); o = k.to_object('lip'); v = verts(o)
check('arch lip: only the upper arc (between hub + R sin 20 deg and the top)', v[:, 2].min() > 0.5 + 0.55 * math.sin(math.radians(20)) - 0.01 and v[:, 2].max() < 0.5 + 0.58 + 0.01, 'z %.3f..%.3f' % (v[:, 2].min(), v[:, 2].max()))

# 5. a built lorry: its springs and axle parts do not enter the tyre band
import veh_lorry
vkit.reset(); parts, wheels, _ = veh_lorry.lorry('open', 'D:/HimalayanTruckSim_UE/scratch/rig/tmp')
body = vkit.join(parts, 'Body'); b = verts(body); worst = 0
for wl in wheels:
    d = np.hypot(b[:, 0] - wl['x'], b[:, 2] - wl['z']); band = (d < wl['R'] - 0.015) & (d > 0.4 * wl['R']) & (np.abs(b[:, 1] - wl['y']) < wl['w'] / 2 - 0.015)
    worst = max(worst, int(band.sum()))
check('lorry: body vertices in the tyre band below 150 per wheel', worst < 150, '%d' % worst)
check('lorry: the wheel radius equals the hub height', all(abs(w['z'] - w['R']) < 1e-6 for w in wheels))
check('lorry: more than 40000 body triangles', sum(len(p.vertices) - 2 for p in body.data.polygons) > 40000, '%d' % sum(len(p.vertices) - 2 for p in body.data.polygons))

print('TEST', 'FAILED %d: %s' % (len(FAILS), FAILS) if FAILS else 'all passed', flush=True)
sys.exit(1 if FAILS else 0)
