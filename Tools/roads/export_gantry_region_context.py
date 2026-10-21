"""Exports what the Blender renders of the REGION gantries (Tools/blender/gantry_region_preview.py) need around some gantries: the carved ground as a height grid, the road ribbons, the junction pads, the instance rows of
the gantry (every row of gantry_instances.json within 40 m of its pivot) and driver cameras (left lane, 60 / 25 / 120 m before the gantry, eye 2.3 m above the road surface). One file per gantry: <out>/context_<id>.json.
Game axes (x east, y south, z up).
    python -I export_gantry_region_context.py --region uttarakhand --tag uk16 [--which G0001,G0005] [--half 250] [--step 3] [--out DIR]"""
import argparse, json, math, os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import signlib as sl
import gantry_core as gc
import gen_sign_manifest as gsm

ROOT = gsm.ROOT; WORK = gsm.WORK


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument('--region', default='uttarakhand'); ap.add_argument('--tag', default=None); ap.add_argument('--net', default=None); ap.add_argument('--ground', default=None)
    ap.add_argument('--which', default=None, help='gantry ids, e.g. G0001,G0005 (default all)')
    ap.add_argument('--half', type=float, default=250.0); ap.add_argument('--step', type=float, default=3.0)
    ap.add_argument('--out', default=os.path.join(WORK, 'scratch', 'gantry', 'region_context'))
    a = ap.parse_args(argv)
    if a.tag:
        a.net = a.net or os.path.join(WORK, 'scratch', 'uk_out', a.tag, 'net_prepared.json'); a.ground = a.ground or os.path.join(WORK, 'scratch', 'uk_out', a.tag, 'carved.r16')
    base = os.path.join(ROOT, 'Data', 'Regions', a.region)
    man = json.load(open(os.path.join(base, 'gantry_manifest.json'), encoding='utf-8'))
    inst = json.load(open(os.path.join(base, 'gantry_instances.json'), encoding='utf-8'))
    net = sl.Net(a.net, None, defer_refs=True)
    net.inherit_refs()
    net.bridge_gaps()                                    # the same network as the generator (an approach road can run on over a bridged gap)
    ground = sl.Ground(a.ground)
    os.makedirs(a.out, exist_ok=True)
    want = set(a.which.split(',')) if a.which else None
    for g in man['gantries']:
        if want and g['id'] not in want: continue
        c = np.array([g['x'], g['y']])
        xs = np.arange(c[0] - a.half, c[0] + a.half + 1e-6, a.step); ys = np.arange(c[1] - a.half, c[1] + a.half + 1e-6, a.step)
        X, Y = np.meshgrid(xs, ys)
        Z = ground.at(X, Y)
        roads = []
        for u, r in net.roads.items():
            P = r['P']
            if P[:, 0].max() < c[0] - a.half - 30 or P[:, 0].min() > c[0] + a.half + 30 or P[:, 1].max() < c[1] - a.half - 30 or P[:, 1].min() > c[1] + a.half + 30: continue
            roads.append(dict(uid=u, cls=r['cls'], width=r['width'], shoulder=sl.SHOULDER.get(r['cls'], 0.6), struct=bool(r['struct']), pts=np.round(P, 2).tolist()))
        pads = [dict(x=j['x'], y=j['y'], z=j['z'], r=max(j['r'], j.get('core_r', 0.0))) for j in net.J if abs(j['x'] - c[0]) < a.half + 30 and abs(j['y'] - c[1]) < a.half + 30 and len(j['arms']) >= 2]
        jn = net.J[g['junction']]
        best = None
        for A in [tuple(x) for x in jn['arms'] if x[0] == g['approach_road']]:
            ch = gc.build_chain(sl, net, g['junction'], A, 420.0)
            d = np.hypot(*(ch.P[:, :2] - c[None]).T); i = int(d.argmin())
            if best is None or d[i] < best[0]: best = (float(d[i]), i, ch)
        d0, i, ch = best
        ui = float(ch.u[i])
        t = -np.array([math.cos(math.radians(g['yaw_deg'])), math.sin(math.radians(g['yaw_deg']))])
        left = np.array([t[1], -t[0]])
        lane = (0.375 if g['dual'] else 0.25) * g['road_width']
        cams = {}
        for name, back in (('driver60', 60.0), ('driver25', 25.0), ('driver120', 120.0)):
            p = gc.chain_pt(ch, ui - back); pos = p + left * lane
            cams[name] = dict(eye=[float(pos[0]), float(pos[1]), float(np.interp(ui - back, ch.u, ch.P[:, 2])) + gc.H_CAR_EYE])
        rt = -left
        tgt = c + rt * g['board_centre']
        rows = {m: [r for r in rs if math.hypot(r[0] - c[0], r[1] - c[1]) <= 40.0] for m, rs in inst.items()}
        rows = {m: rs for m, rs in rows.items() if rs}
        data = dict(id=g['id'], gantry=g, cx=float(c[0]), cy=float(c[1]), step=a.step, nx=len(xs), ny=len(ys), x0=float(xs[0]), y0=float(ys[0]), z=np.round(Z, 2).tolist(),
                    roads=roads, pads=pads, cams=cams, target=[float(tgt[0]), float(tgt[1]), g['z'] + 7.6], station=ui, rows=rows)
        json.dump(data, open(os.path.join(a.out, 'context_%s.json' % g['id']), 'w'))
        print('context_%s.json: %d roads, %d pads, %d instance rows in %d meshes, camera %s' % (g['id'], len(roads), len(pads), sum(len(v) for v in rows.values()), len(rows), [round(v, 1) for v in cams['driver60']['eye']]))


if __name__ == '__main__':
    main(sys.argv[1:])
