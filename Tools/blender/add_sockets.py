"""Sockets for vehicles that were rigged before the socket step existed (Blender, headless): estimates from the body box, written like rig_vehicle.py does.

  blender -b --factory-startup --python Tools/blender/add_sockets.py -- [--ready D:/HimalayanTruckSim_UE/assets/indian/_ready] [--rigged D:/.../Docs/Research/AssetOriginals/Rigged] [Name ...]

Per vehicle: <ready>/<Name>/<Name>_sockets.json (cm, the engine's space for the Body) and the keys `sockets` / `sockets_estimated` of <rigged>/<Name>.json. A vehicle whose rig report already has `sockets`
that are not all estimates (a rebuild with markers) is skipped. The lamp positions of a scanned or purchased model are estimates until it is re-rigged with lamp materials.
"""
import bpy, json, os, sys
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import vsockets

ARGV = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []


def opt(flag, default):
    return ARGV[ARGV.index(flag) + 1] if flag in ARGV else default


READY = opt('--ready', 'D:/HimalayanTruckSim_UE/assets/indian/_ready')
RIGGED = opt('--rigged', 'D:/HimalayanTruckSim_UE/HimalayanTruckSim/Docs/Research/AssetOriginals/Rigged')
NAMES = [a for i, a in enumerate(ARGV) if not a.startswith('--') and (i == 0 or not ARGV[i - 1].startswith('--'))]


def body_vertices():
    o = bpy.data.objects['Body']; me = o.data
    v = np.empty(len(me.vertices) * 3); me.vertices.foreach_get('co', v); return v.reshape(-1, 3) + np.array(o.location)


def one(name):
    rp = os.path.join(RIGGED, name + '.json'); rig = json.load(open(rp))
    if rig.get('sockets') and not rig.get('sockets_estimated'): return 'has sockets'
    bpy.ops.wm.open_mainfile(filepath=os.path.join(READY, name, name + '.blend'))
    v = body_vertices(); lo, hi = v.min(0), v.max(0)
    sockets, est = vsockets.compute({}, {}, lo, hi, float(np.percentile(np.abs(v[:, 1]), 90)))
    json.dump(vsockets.to_engine_cm(sockets), open(os.path.join(READY, name, name + '_sockets.json'), 'w'), indent=1)
    rig['sockets'] = {k: [round(c, 3) for c in p] for k, p in sockets.items()}; rig['sockets_estimated'] = est
    json.dump(rig, open(rp, 'w'), indent=1)
    return 'estimated %d' % len(est)


names = NAMES or sorted(f[:-5] for f in os.listdir(RIGGED) if f.endswith('.json') and not f.endswith('_sockets.json'))
for n in names:
    try: print('SOCKETS', n, one(n), flush=True)
    except Exception as e: print('SOCKETS', n, 'FAILED', e, flush=True)
