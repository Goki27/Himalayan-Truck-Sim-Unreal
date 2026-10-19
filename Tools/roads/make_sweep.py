"""Plans a visual sweep of the WHOLE map: region by region (the editor can only hold a few km of the world loaded at once), each region with shots
of the places the audit says are worst plus the places where artifacts hide (big junctions, hairpins, bridges, tunnels, dead ends).
Writes <out>/sweep.json = [{"region": {"cx", "cy", "r"}, "shots": [...]}] ; Tools/roads/sweep.py runs it against the open editor.
Usage: python -I Tools/roads/make_sweep.py OUT_DIR [--regions 12] [--per 5]"""
import collections, json, math, os, sys
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(HERE, '..', 'kumaon'))
import geo
GEN = os.path.join(geo.ROOT, 'Data', 'Generated')


def main():
    out = sys.argv[1]
    nreg = int(sys.argv[sys.argv.index('--regions') + 1]) if '--regions' in sys.argv else 12
    per = int(sys.argv[sys.argv.index('--per') + 1]) if '--per' in sys.argv else 5
    os.makedirs(out, exist_ok=True)
    d = json.load(open(os.path.join(GEN, 'kumaon_roads.json')))
    R = d['roads']; J = d['junctions']
    a = json.load(open(os.path.join(GEN, 'audit_mesh.json')))
    # road length per 600 m tile: regions go where the roads are
    T = 600.0
    dens = collections.Counter()
    for r in R:
        p = np.asarray(r['pts'])
        for i in range(0, len(p), 3): dens[(int(p[i, 0] // T), int(p[i, 1] // T))] += 1
    tiles = [t for t, c in dens.most_common(400)]
    chosen = []
    for t in tiles:                                                  # greedy: densest tiles first, at least 1.6 km apart
        c = ((t[0] + 0.5) * T, (t[1] + 0.5) * T)
        if all(math.hypot(c[0] - q[0], c[1] - q[1]) > 1600.0 for q in chosen): chosen.append(c)
        if len(chosen) >= nreg: break
    blobs = [b for b in a['blobs'] if not b.get('span') and abs(b['worst']) >= 1.0]
    plan = []
    for (cx, cy) in chosen:
        rr = 700.0
        near = lambda x, y: math.hypot(x - cx, y - cy) <= rr
        picks = []
        for b in sorted([b for b in blobs if near(b.get('wx', b['x']), b.get('wy', b['y']))], key=lambda b: -abs(b['worst']) * min(b['n'], 40))[:2]:
            picks.append(('blob_%s_%.1fm' % (b['kind'], abs(b['worst'])), b.get('wx', b['x']), b.get('wy', b['y']), 36.0))
        for j in sorted([j for j in J if near(j['x'], j['y'])], key=lambda j: -j['n'])[:2]:
            picks.append(('pad_n%d' % j['n'], j['x'], j['y'], 26.0))
        for r in R:
            if r.get('structure') in ('river', 'viaduct', 'tunnel') and near(*r['pts'][len(r['pts']) // 2][:2]):
                p = r['pts'][len(r['pts']) // 2]; picks.append(('struct_' + r['structure'], p[0], p[1], 30.0)); break
        picks = picks[:per]
        shots = []
        for k, (name, x, y, h) in enumerate(picks):
            yaw = [90.0, 0.0, 180.0, 270.0][k % 4]; back = h / math.tan(math.radians(40))
            shots.append(dict(name='r%d_%d_%s_obl' % (len(plan), k, name), cam=[round(x - math.cos(math.radians(yaw)) * back, 1), round(y - math.sin(math.radians(yaw)) * back, 1), h], target=[round(x, 1), round(y, 1), 0]))
            shots.append(dict(name='r%d_%d_%s_top' % (len(plan), k, name), cam=[round(x, 1), round(y, 1), round(h * 1.6, 1)], target=[round(x, 1), round(y + 2, 1), 0]))
        shots.insert(0, dict(name='r%d_overview' % len(plan), cam=[round(cx, 1), round(cy - 330.0, 1), 230.0], target=[round(cx, 1), round(cy, 1), 0]))
        plan.append(dict(region=dict(cx=round(cx, 1), cy=round(cy, 1), r=rr + 300.0), shots=shots))
    json.dump(plan, open(os.path.join(out, 'sweep.json'), 'w'), indent=1)
    print('%d regions, %d shots -> %s' % (len(plan), sum(len(p['shots']) for p in plan), os.path.join(out, 'sweep.json')))
    for i, p in enumerate(plan): print('  region %d: centre (%.0f, %.0f), %d shots' % (i, p['region']['cx'], p['region']['cy'], len(p['shots'])))


if __name__ == '__main__':
    main()
