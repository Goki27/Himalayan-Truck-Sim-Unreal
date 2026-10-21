"""Exports what the Blender context renders (Tools/blender/gantry_context.py) need around some gantries: the carved ground as a height grid, the road ribbons (centre line, width, shoulder), the junction pads,
the gantry record and a driver camera (left lane, 60 m before the gantry, eye 2.3 m above the road surface, looking at the boards). One file per gantry: <out>/context_<n>.json. Game axes (x east, y south, z up).
    python -I export_gantry_context.py [--gantries F] [--out DIR] [--which 1,6,0] [--half 250] [--step 3]"""
import json, math, os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import place_signs as ps
import place_gantries as pg


def main(argv):
    gpath = ps.GEN + '/kumaon_signs_gantry.json'; out = ps.ROOT + '/scratch/gantry/context'
    which = None; half = 250.0; step = 3.0
    it = iter(argv)
    for a in it:
        if a == '--gantries': gpath = next(it)
        elif a == '--out': out = next(it)
        elif a == '--which': which = [int(v) for v in next(it).split(',')]
        elif a == '--half': half = float(next(it))
        elif a == '--step': step = float(next(it))
    os.makedirs(out, exist_ok=True)
    net = ps.Net(ps.ROOT + '/scratch/dev_out/net_prepared_r18.json', ps.GEN + '/kumaon_roads.json')
    ground = ps.Ground(ps.ROOT + '/scratch/dev_out/carved_r18.r16')
    G = json.load(open(gpath))
    for gi in (which if which is not None else range(len(G))):
        g = G[gi]
        c = np.array([g['x'], g['y']])
        xs = np.arange(c[0] - half, c[0] + half + 1e-6, step); ys = np.arange(c[1] - half, c[1] + half + 1e-6, step)
        X, Y = np.meshgrid(xs, ys)
        Z = ground.at(X, Y)
        roads = []
        for u, r in net.roads.items():
            P = r['P']
            if P[:, 0].max() < c[0] - half - 30 or P[:, 0].min() > c[0] + half + 30 or P[:, 1].max() < c[1] - half - 30 or P[:, 1].min() > c[1] + half + 30: continue
            roads.append(dict(uid=u, cls=r['cls'], width=r['width'], shoulder=ps.SHOULDER.get(r['cls'], 0.6), struct=bool(r['struct']), pts=np.round(P, 2).tolist()))
        pads = [dict(x=j['x'], y=j['y'], z=j['z'], r=max(j['r'], j.get('core_r', 0.0))) for j in net.J if abs(j['x'] - c[0]) < half + 30 and abs(j['y'] - c[1]) < half + 30 and len(j['arms']) >= 2]
        # driver camera: walk the chain from the junction (approach road, touching ends joined), the gantry pivot is on it
        jn = net.J[g['junction']]
        best = None
        for A in [tuple(a) for a in jn['arms'] if a[0] == g['approach_road']]:
            ch = pg.build_chain(net, g['junction'], A, 420.0)
            d = np.hypot(*(ch.P[:, :2] - c[None]).T); i = int(d.argmin())
            if best is None or d[i] < best[0]: best = (float(d[i]), i, ch)
        d, i, ch = best
        ui = float(ch.u[i])
        t = -np.array([math.cos(math.radians(g['yaw_deg'])), math.sin(math.radians(g['yaw_deg']))])
        left = np.array([t[1], -t[0]])
        lane = (0.375 if g['dual'] else 0.25) * g['road_width']
        cams = {}
        for name, back in (('driver60', 60.0), ('driver25', 25.0), ('driver120', 120.0)):
            p = pg.chain_pt(ch, ui - back)
            pos = p + left * lane
            zc = float(np.interp(ui - back, ch.u, ch.P[:, 2]))
            cams[name] = dict(eye=[float(pos[0]), float(pos[1]), zc + 2.3])
        rt = -left
        tgt = c + rt * g['board_centre']
        data = dict(index=gi, gantry=g, cx=float(c[0]), cy=float(c[1]), step=step, nx=len(xs), ny=len(ys), x0=float(xs[0]), y0=float(ys[0]), z=np.round(Z, 2).tolist(),
                    roads=roads, pads=pads, cams=cams, target=[float(tgt[0]), float(tgt[1]), g['z'] + 7.6], station=ui)
        json.dump(data, open(os.path.join(out, 'context_%d.json' % gi), 'w'))
        print('context_%d.json: %d roads, %d pads, grid %d x %d, camera %s' % (gi, len(roads), len(pads), len(xs), len(ys), cams['driver60']['eye']))


if __name__ == '__main__':
    main(sys.argv[1:])
