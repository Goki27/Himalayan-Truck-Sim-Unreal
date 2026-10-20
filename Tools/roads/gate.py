"""Quality gate: nothing that fails the mesh audit ships. Reads Data/Generated/audit_mesh.json (Tools/roads/audit_mesh.py), finds the road under
every buried / floating blob on an ordinary road (not a bridge or tunnel) that is worse than GATE_M, and
  * drops minor roads (class ODR / VIL / TRK) outright - a village lane that cannot be laid cleanly on its hillside is not worth a defect,
  * lists main roads (NH / SH / MDR) in Data/Generated/gate_report.json for a hand fix (they are never dropped automatically).
Then it removes the dropped roads from kumaon_roads.json (the previous file is kept as kumaon_roads_pregate.json), takes them out of the junction
arms (a pad with fewer than two arms goes too), and drops the islands that leaves behind. Run carve.py and gen_roads.py afterwards.
Usage: python -I Tools/roads/gate.py [--min 0.8]"""
import collections, json, math, os, shutil, sys
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(HERE, '..', 'kumaon'))
import geo
import islands
import bridge_gaps
from roadspec import CLASSES
GEN = geo.GEN


def seg_len(p):
    return float(np.hypot(*np.diff(np.asarray(p)[:, :2], axis=0).T).sum())


def main():
    gate_m = float(sys.argv[sys.argv.index('--min') + 1]) if '--min' in sys.argv else 0.8
    path = os.path.join(GEN, 'kumaon_roads.json')
    d = json.load(open(path))
    R = d['roads']
    a = json.load(open(os.path.join(GEN, 'audit_mesh.json')))
    blobs = [b for b in a['blobs'] if not b.get('span') and abs(b['worst']) >= gate_m and b['slot'] in ('NH', 'SH', 'MDR', 'ODR', 'VIL', 'TRK')]
    G = 32.0
    grid = collections.defaultdict(list)
    for i, r in enumerate(R):
        if r.get('structure'): continue
        p = np.asarray(r['pts'])
        dd = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(p[:, :2], axis=0).T))])
        s = np.arange(0.0, dd[-1] + 1e-6, 3.0)
        q = np.stack([np.interp(s, dd, p[:, 0]), np.interp(s, dd, p[:, 1])], 1)
        for row in q: grid[(int(row[0] // G), int(row[1] // G))].append((i, row[0], row[1]))
    drop = set(); main_bad = []; culprits = 0
    zat = lambda r, px, py: None
    for b in blobs:
        x, y = b.get('wx', b['x']), b.get('wy', b['y'])
        best = None
        for di in (-1, 0, 1):
            for dj in (-1, 0, 1):
                for i, px, py in grid.get((int(x // G) + di, int(y // G) + dj), ()):
                    dist = math.hypot(px - x, py - y)
                    if best is None or dist < best[0]: best = (dist, i)
        if best is None or best[0] > 10.0: continue
        r = R[best[1]]
        if r['cls'] >= 3:
            drop.add(best[1])
            continue
        # a main road is never dropped: the minor road beside it that wrecked its ground goes instead (its fill buried the highway, or its cut
        # undercut it): the nearest minor road within 25 m whose height differs from the highway's by more than a metre
        pv = np.asarray(r['pts']); kv = int(np.argmin(np.hypot(pv[:, 0] - x, pv[:, 1] - y))); zv = float(pv[kv, 2])
        cand = None
        for di in range(-1, 2):
            for dj in range(-1, 2):
                for i, px, py in grid.get((int(x // G) + di, int(y // G) + dj), ()):
                    rc = R[i]
                    if rc['cls'] < 3 or i in drop: continue
                    dist = math.hypot(px - x, py - y)
                    if dist > 25.0: continue
                    pc = np.asarray(rc['pts']); kc = int(np.argmin(np.hypot(pc[:, 0] - px, pc[:, 1] - py)))
                    if abs(float(pc[kc, 2]) - zv) >= 1.0 and (cand is None or dist < cand[0]): cand = (dist, i)
        if cand is not None:
            drop.add(cand[1]); culprits += 1
        else:
            main_bad.append(dict(uid=r['uid'], cls=r['cls'], kind=b['kind'], depth=round(abs(b['worst']), 2), x=round(x, 1), y=round(y, 1)))
    # a road end that lies in a pad (within its radius + 3 m) without being one of its arms and hangs more than 3 m off the pad's height is the loose end
    # of a stacked hairpin leg (the lower leg's pad is 20 m below it): short ones (< 100 m) go, longer ones are listed
    arm_set = {(u, sd) for j in d['junctions'] for u, sd in j['arms']}
    pg = collections.defaultdict(list)
    for j in d['junctions']: pg[(int(j['x'] // G), int(j['y'] // G))].append(j)
    stacked = 0
    for i, r in enumerate(R):
        if r.get('structure') or i in drop: continue
        for sd, e in ((0, r['pts'][0]), (1, r['pts'][-1])):
            if (r['uid'], sd) in arm_set: continue
            for di in (-1, 0, 1):
                for dj in (-1, 0, 1):
                    for j in pg.get((int(e[0] // G) + di, int(e[1] // G) + dj), ()):
                        if math.hypot(j['x'] - e[0], j['y'] - e[1]) <= j['r'] + 3.0 and abs(e[2] - j['z']) > 3.0:
                            if r['cls'] >= 3: drop.add(i); stacked += 1                                  # a main road piece is never dropped here (that cut a highway in two 11 times): it is listed
                            else: main_bad.append(dict(uid=r['uid'], cls=r['cls'], kind='stacked end', depth=round(abs(e[2] - j['z']), 2), x=round(e[0], 1), y=round(e[1], 1)))
    if stacked: print('%d roads end loose above / below a pad on another level (stacked hairpin legs) and go' % stacked)
    by = collections.Counter(R[i]['cls'] for i in drop)
    km = sum(seg_len(R[i]['pts']) for i in drop) / 1000.0
    print('%d blobs worse than %.1f m; %d minor roads dropped %s (%.1f km, %d of them the neighbour that wrecked a main road); %d blobs on main roads left for a hand fix' % (len(blobs), gate_m, len(drop), dict(sorted(by.items())), km, culprits, len(main_bad)))
    json.dump(main_bad, open(os.path.join(GEN, 'gate_report.json'), 'w'), indent=0)
    if not drop:
        return
    shutil.copy(path, os.path.join(GEN, 'kumaon_roads_pregate.json'))
    keep = [r for i, r in enumerate(R) if i not in drop]
    alive = {r['uid'] for r in keep}
    J = []
    for j in d['junctions']:
        j['arms'] = [x for x in j['arms'] if x[0] in alive]; j['n'] = len(j['arms'])
        if j['n'] >= 2: J.append(j)
    by_uid = {r['uid']: r for r in keep}
    for j in J:
        ends = []
        for u, sd in j['arms']:
            r = by_uid[u]; e = r['pts'][0] if sd == 0 else r['pts'][-1]
            ends.append([round(float(e[0]), 2), round(float(e[1]), 2), r['width'], r['cls']])
        j['ends'] = ends; j['curves'] = [[] for _ in ends]
    # a village-lane link between two highway pieces that is dropped here opens a highway gap (build 30: the NH66 pair, 17 m apart, had a 12 m lane between them):
    # the highway ends are bridged again with a connector of the highway's own class, exactly as finalize_roads.py does it
    GRADE = {c: s['grade'] for c, s in CLASSES.items()}
    arm_set2 = {(x[0], x[1]) for j in J for x in j['arms']}
    if drop:
        keep, n_br = bridge_gaps.bridge(keep, GRADE, max_cls=3, skip=arm_set2, uid_base=max(r['uid'] for r in keep) + 1, main_any=True, regrade=True, main_only=True)
        keep, n_sh = bridge_gaps.short_links(keep, GRADE, max_cls=3, skip=arm_set2, uid_base=max(r['uid'] for r in keep) + 1, regrade=True)
        print('%d highway gaps bridged again, %d short links, after the drops' % (n_br, n_sh))
    drop_i, info = islands.island_roads(keep, J)
    if drop_i:
        di = set(drop_i)
        print('%d islands (%d roads) left behind by the gate dropped too' % (len(info), len(di)))
        keep = [r for i, r in enumerate(keep) if i not in di]
        alive = {r['uid'] for r in keep}
        J2 = []
        for j in J:
            j['arms'] = [x for x in j['arms'] if x[0] in alive]; j['n'] = len(j['arms'])
            if j['n'] >= 2:
                j['ends'] = [[e[0], e[1], e[2], e[3]] for (u, sd), e in zip(j['arms'], [[(by_uid[u]['pts'][0] if sd == 0 else by_uid[u]['pts'][-1])[0], (by_uid[u]['pts'][0] if sd == 0 else by_uid[u]['pts'][-1])[1], by_uid[u]['width'], by_uid[u]['cls']] for u, sd in j['arms']])]
                j['curves'] = [[] for _ in j['arms']]
                J2.append(j)
        J = J2
    d['roads'] = keep; d['junctions'] = J
    json.dump(d, open(path, 'w'))
    print('kept %d roads, %d pads' % (len(keep), len(J)))


if __name__ == '__main__':
    main()
