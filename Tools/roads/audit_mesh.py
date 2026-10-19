"""Audit of ALL generated road mesh against the terrain the landscape is built from (no editor needed).

Reads every cell in Data/Generated/roads_cells (.hrc) and the carved heightmap (kumaon_carved_z.npy), and reports where the road
would look or drive wrong:
  buried    road-surface vertices with the terrain ABOVE them (the road disappears under the ground: ragged ends, missing patches)
  floating  road-surface vertices more than FLOAT_M above the terrain (a road hanging in the air: a skirt would show)
  steps     neighbouring road-surface vertices of different cells / strips more than STEP_M apart in height at the same place
and clusters the bad vertices into patches (8 m grid) with their position, worst depth and the road / pad that produced them (nearest
road end or pad centre from kumaon_roads.json), written to Data/Generated/audit_mesh.json for the fixers and the proof frames.
Usage: python -I Tools/roads/audit_mesh.py [--cells DIR] [--top 25]"""
import collections, json, math, os, struct, sys, time
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(HERE, '..', 'kumaon'))
import geo, mapspec as ms
GEN = os.path.join(geo.ROOT, 'Data', 'Generated')
FLOAT_M = 1.2
BURY_M = -0.02


def read_hrc(path):
    with open(path, 'rb') as f:
        magic, nv, ns, _ = struct.unpack('<4sIII', f.read(16))
        assert magic == b'HRC1'
        secs = [struct.unpack('<II', f.read(8)) for _ in range(ns)]
        P = np.frombuffer(f.read(nv * 12), np.float32).reshape(nv, 3)
        f.read(nv * 12); f.read(nv * 8); f.read(nv * 4)
        idx = []
        for slot, nt in secs:
            idx.append((slot, np.frombuffer(f.read(nt * 12), np.uint32).reshape(nt, 3)))
    return P, idx


def audit_network(roads_json):
    """Checks that do not need the meshes: heights at joints and pads, loose ends, odd pads."""
    R = roads_json['roads']; J = roads_json['junctions']
    uid = {r['uid']: r for r in R}
    # --- 1. joint steps: two road ends at the same place must be at the same height
    G = 4.0
    eg = collections.defaultdict(list)
    for r in R:
        for side, e in ((0, r['pts'][0]), (1, r['pts'][-1])): eg[(int(e[0] // G), int(e[1] // G))].append((r['uid'], side, e))
    arm_set = {(u, sd) for j in J for u, sd in j['arms']}
    steps = []; joints = 0
    for cell, items in eg.items():
        for a in items:
            for di in (-1, 0, 1):
                for dj in (-1, 0, 1):
                    for b in eg.get((cell[0] + di, cell[1] + dj), ()):
                        if b[0] <= a[0] or (a[0], a[1]) in arm_set or (b[0], b[1]) in arm_set: continue
                        if math.hypot(a[2][0] - b[2][0], a[2][1] - b[2][1]) <= 1.5:
                            joints += 1
                            dz = abs(a[2][2] - b[2][2])
                            if dz > 0.06: steps.append((dz, a[2][0], a[2][1]))
    print('joints: %d, with a height step over 6 cm: %d (worst %.2f m)' % (joints, len(steps), max((x[0] for x in steps), default=0.0)))
    # --- 2. pad arms: the road end must be at the pad's height
    bad_arm = []
    far = []
    for j in J:
        for u, sd in j['arms']:
            r = uid.get(u)
            if r is None: continue
            e = r['pts'][0] if sd == 0 else r['pts'][-1]
            if abs(e[2] - j['z']) > 0.12: bad_arm.append((abs(e[2] - j['z']), j['x'], j['y']))
            dd = math.hypot(e[0] - j['x'], e[1] - j['y'])
            if dd > 45.0: far.append((dd, j['x'], j['y']))
    print('pad arms: %d end more than 12 cm from the pad height (worst %.2f m), %d end farther than 45 m from the pad centre' % (
        len(bad_arm), max((x[0] for x in bad_arm), default=0.0), len(far)))
    # --- 3. loose ends: not at a pad, not at a joint, not a dead end that gets a bulb (roads under 25 m do not)
    loose = []
    for r in R:
        for side, e in ((0, r['pts'][0]), (1, r['pts'][-1])):
            if (r['uid'], side) in arm_set: continue
            cell = (int(e[0] // G), int(e[1] // G))
            partner = any(b[0] != r['uid'] and math.hypot(e[0] - b[2][0], e[1] - b[2][1]) <= 1.5 for di in (-1, 0, 1) for dj in (-1, 0, 1) for b in eg.get((cell[0] + di, cell[1] + dj), ()))
            if partner: continue
            near_pad = any(math.hypot(e[0] - j['x'], e[1] - j['y']) <= j['r'] + 4.0 for j in J if abs(j['x'] - e[0]) < 40 and abs(j['y'] - e[1]) < 40)
            if near_pad: continue
            L = float(np.hypot(*np.diff(np.asarray(r['pts'])[:, :2], axis=0).T).sum())
            if L < 6.0 and not r.get('bridge'): loose.append((L, e[0], e[1], r['cls']))                # roads from 6 m up get a turning bulb (gen_roads.add_cap)
    print('short roads (< 6 m) with a bare end (no pad, no joint, no bulb): %d' % len(loose))
    return dict(joint_steps=steps[:50], bad_arm=bad_arm[:50], far=far[:50], loose=loose[:100])


def main():
    t0 = time.time()
    cells_dir = sys.argv[sys.argv.index('--cells') + 1] if '--cells' in sys.argv else os.path.join(GEN, 'roads_cells')
    top = int(sys.argv[sys.argv.index('--top') + 1]) if '--top' in sys.argv else 25
    man = json.load(open(os.path.join(cells_dir, 'manifest.json')))
    slots = man['slots']
    surface_slots = {i for i, n in enumerate(slots) if n != 'SKIRT'}
    z = np.load(os.path.join(GEN, 'kumaon_carved_z.npy'), mmap_mode='r')
    q = ms.LS_QUAD_M

    def terrain(x, y):
        fi = np.clip((x - ms.LS_CORNER) / q, 0, ms.LS_SIZE - 1.001); fj = np.clip((y - ms.LS_CORNER) / q, 0, ms.LS_SIZE - 1.001)
        i = fi.astype(int); j = fj.astype(int); a = fi - i; b = fj - j
        return (z[j, i] * (1 - a) + z[j, i + 1] * a) * (1 - b) + (z[j + 1, i] * (1 - a) + z[j + 1, i + 1] * a) * b

    bad = []                                                  # (x, y, dz, kind, slot)
    total = collections.Counter(); badc = collections.Counter()
    for c in man['cells']:
        P, idx = read_hrc(os.path.join(cells_dir, c['file']))
        ox, oy = c['origin_m']
        used = collections.defaultdict(set)
        for slot, tri in idx:
            if slot in surface_slots: used[slot].update(np.unique(tri).tolist())
        # aprons (SKIRT): a road edge whose apron reaches the ground is not floating, it stands on a wall. key = position in cm, value = lowest apron vertex there
        apron = {}
        for slot, tri in idx:
            if slot in surface_slots: continue
            for v_ in np.unique(tri):
                k_ = (int(round(P[v_, 0])), int(round(P[v_, 1])))
                if k_ not in apron or P[v_, 2] < apron[k_]: apron[k_] = float(P[v_, 2])
        for slot, vs in used.items():
            v = np.array(sorted(vs))
            x = ox + P[v, 0] / 100.0; y = oy + P[v, 1] / 100.0; zz = P[v, 2] / 100.0
            tz = terrain(x, y)
            dz = zz - tz
            name = slots[slot]
            total[name] += len(v)
            b = dz < BURY_M
            f = dz > FLOAT_M
            if f.any() and apron:
                for k_ in np.flatnonzero(f):
                    a_ = apron.get((int(round(P[v[k_], 0])), int(round(P[v[k_], 1]))))
                    if a_ is not None and a_ / 100.0 <= tz[k_] + 0.5: f[k_] = False          # the apron reaches the ground here
            for m, kind in ((b, 'buried'), (f, 'floating')):
                if m.any():
                    badc[(name, kind)] += int(m.sum())
                    for xi, yi, di in zip(x[m], y[m], dz[m]): bad.append((float(xi), float(yi), float(di), kind, name))
    print('%d cells, %d surface vertices checked (%s) in %.0f s' % (len(man['cells']), sum(total.values()), dict(total), time.time() - t0))
    print('bad vertices:', {'%s %s' % k: v for k, v in sorted(badc.items())})
    # cluster into 8 m patches
    G = 8.0
    patches = collections.defaultdict(list)
    for x, y, d, kind, name in bad: patches[(kind, int(x // G), int(y // G))].append((x, y, d, name))
    rows = []
    for (kind, gi, gj), lst in patches.items():
        a = np.array([(x, y, d) for x, y, d, n in lst])
        kw = int(a[:, 2].argmin() if kind == 'buried' else a[:, 2].argmax())
        rows.append(dict(kind=kind, x=float(a[:, 0].mean()), y=float(a[:, 1].mean()), n=len(lst), worst=float(a[kw, 2]), wx=float(a[kw, 0]), wy=float(a[kw, 1]),
                         slot=collections.Counter(n for _, _, _, n in lst).most_common(1)[0][0]))
    # merge neighbouring patches of the same kind into blobs
    rows.sort(key=lambda r: -r['n'])
    blobs = []
    for r in rows:
        for b in blobs:
            if b['kind'] == r['kind'] and math.hypot(b['x'] - r['x'], b['y'] - r['y']) < 20.0:
                tot = b['n'] + r['n']; b['x'] = (b['x'] * b['n'] + r['x'] * r['n']) / tot; b['y'] = (b['y'] * b['n'] + r['y'] * r['n']) / tot
                if (r['worst'] < b['worst']) if r['kind'] == 'buried' else (r['worst'] > b['worst']): b['wx'] = r['wx']; b['wy'] = r['wy']
                b['n'] = tot; b['worst'] = min(b['worst'], r['worst']) if r['kind'] == 'buried' else max(b['worst'], r['worst']); break
        else:
            blobs.append(dict(r))
    blobs.sort(key=lambda r: -r['n'])
    roads = json.load(open(os.path.join(GEN, 'kumaon_roads.json')))
    pads = roads['junctions']
    span_pts = np.array([[q[0], q[1]] for r in roads['roads'] if r.get('bridge') or r.get('tunnel') for q in r['pts']]) if any(r.get('bridge') or r.get('tunnel') for r in roads['roads']) else np.zeros((0, 2))
    for b in blobs:
        b['span'] = bool(len(span_pts) and float(np.min(np.hypot(span_pts[:, 0] - b['x'], span_pts[:, 1] - b['y']))) < 14.0)
    for b in blobs:
        dp = min(pads, key=lambda j: math.hypot(j['x'] - b['x'], j['y'] - b['y'])) if pads else None
        b['pad_dist'] = round(math.hypot(dp['x'] - b['x'], dp['y'] - b['y']), 1) if dp else None
        b['pad'] = (round(dp['x']), round(dp['y']), dp['n'], round(dp['r'], 1)) if dp else None
    for k in ('buried', 'floating'):
        kb = [b for b in blobs if b['kind'] == k and not b['span']]
        sp = [b for b in blobs if b['kind'] == k and b['span']]
        print('%s blobs on bridge / tunnel roads (expected, built separately): %d (%d vertices)' % (k, len(sp), sum(b['n'] for b in sp)))
        print('%s blobs on ordinary roads: %d (%d vertices); by depth: >5 m %d, 1-5 m %d, 0.2-1 m %d, under 0.2 m %d; biggest:' % (
            k, len(kb), sum(b['n'] for b in kb), sum(1 for b in kb if abs(b['worst']) > 5), sum(1 for b in kb if 1 < abs(b['worst']) <= 5),
            sum(1 for b in kb if 0.2 < abs(b['worst']) <= 1), sum(1 for b in kb if abs(b['worst']) <= 0.2)))
        for b in sorted(kb, key=lambda b: -abs(b['worst']) * min(b['n'], 60))[:top // 2]:
            print('   (%.0f, %.0f) %d vertices, worst %.2f m, slot %s, nearest pad %s at %.0f m' % (b['x'], b['y'], b['n'], b['worst'], b['slot'], b['pad'], b['pad_dist'] or -1))
    net = audit_network(roads)
    json.dump(dict(blobs=blobs, network=net), open(os.path.join(GEN, 'audit_mesh.json'), 'w'), indent=0)
    near_pad = sum(b['n'] for b in blobs if b['pad_dist'] is not None and b['pad_dist'] < 30)
    print('vertices in blobs within 30 m of a pad: %d of %d' % (near_pad, sum(b['n'] for b in blobs)))


if __name__ == '__main__':
    main()
