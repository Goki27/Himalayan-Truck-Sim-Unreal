"""Level clearance between roads that are not joined.

The terrain carve stamps a flat shelf (carriageway + shoulders + verge, `half + DRAIN`) at the height of every road, trunk roads last. Two roads
whose shelves overlap but whose heights differ cannot both be right: the later stamp buries or undercuts the other (a dead-end lane that stops
8 m from a highway and 4.5 m above it lost half its width to the highway's shelf: a road end hanging in the air). Roads that are joined at a pad
agree in height there and are exempt (pad discs); everything else must keep its shelf off the shelf of a road at another level.

For every conflict the lower-priority road (higher class number, then shorter) gives way: a conflict in the last 30 m of a road trims that
end back until its shelf clears (or drops the road when less than MIN_KEEP_M is left); a conflict in the middle of a minor road drops the road;
a conflict in the middle of a main road is only reported (cutting it needs a bridge or a re-profile).
Used by finalize_roads.py; usage for a report on the final network: python -I Tools/roads/clearance.py"""
import collections, json, math, os, sys
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(HERE, '..', 'kumaon'))
import geo, mapspec as ms
from roadspec import CLASSES

RES = 3.0
DRAIN_M = 2.2                  # carve.py verge: the flat shelf reaches half + this from the centre line
CLEAR_DZ = 0.6                 # shelves that overlap with heights this close agree and are fine
SLOPE_MAX = 0.8                # steepest earth slope between two roads' edges (rise per metre of room): beyond it the ground cannot join them
END_ZONE_M = 30.0
MIN_KEEP_M = 8.0
PAD_EXTRA_M = 3.0


def _prio(r):
    return (r['cls'], -len(r['pts']))


def _length(p):
    return float(np.hypot(*np.diff(np.asarray(p)[:, :2], axis=0).T).sum())


def find_conflicts(roads, junctions):
    """-> dict loser index -> list of (s along the loser, other index). Roads on structures are ignored."""
    n_cells = int(math.ceil((ms.LS_SIZE - 1) * ms.LS_QUAD_M / RES)) + 2
    lo = np.full((n_cells, n_cells), np.iinfo(np.int32).max, np.int32); hi = np.full((n_cells, n_cells), -1, np.int32)
    zlo = np.zeros((n_cells, n_cells), np.float32); zhi = np.zeros((n_cells, n_cells), np.float32)
    xs, ys, zs, ids, ss, rads = [], [], [], [], [], []
    for ri, r in enumerate(roads):
        if r.get('bridge') or r.get('tunnel') or r.get('structure'): continue
        p = np.asarray(r['pts'], np.float64)
        d = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(p[:, :2], axis=0).T))])
        t = np.arange(0.0, d[-1] + 1e-6, 1.5)
        xs.append(np.interp(t, d, p[:, 0])); ys.append(np.interp(t, d, p[:, 1])); zs.append(np.interp(t, d, p[:, 2]))
        ids.append(np.full(len(t), ri, np.int32)); ss.append(t)
        rads.append(np.full(len(t), r['width'] * 0.5 + CLASSES[r['cls']]['shoulder'] + DRAIN_M, np.float32))
    if not xs: return {}
    xs = np.concatenate(xs); ys = np.concatenate(ys); zs = np.concatenate(zs).astype(np.float32); ids = np.concatenate(ids); ss = np.concatenate(ss); rads = np.concatenate(rads)
    rmax = int(math.ceil(float(rads.max()) / RES))
    offs = [(dj, di) for dj in range(-rmax, rmax + 1) for di in range(-rmax, rmax + 1)]
    cj = ((ys - ms.LS_CORNER) / RES).astype(np.int64); ci = ((xs - ms.LS_CORNER) / RES).astype(np.int64)
    for dj, di in offs:
        sel = (math.hypot(dj, di) * RES <= rads)
        if not sel.any(): continue
        j = cj[sel] + dj; i = ci[sel] + di
        ok = (i >= 0) & (i < n_cells) & (j >= 0) & (j < n_cells)
        np.minimum.at(lo, (j[ok], i[ok]), ids[sel][ok]); np.maximum.at(hi, (j[ok], i[ok]), ids[sel][ok])
    for dj, di in offs:
        sel = (math.hypot(dj, di) * RES <= rads)
        if not sel.any(): continue
        j = cj[sel] + dj; i = ci[sel] + di
        ok = (i >= 0) & (i < n_cells) & (j >= 0) & (j < n_cells)
        jj, ii, idd, zz = j[ok], i[ok], ids[sel][ok], zs[sel][ok]
        m = lo[jj, ii] == idd; zlo[jj[m], ii[m]] = zz[m]
        m = hi[jj, ii] == idd; zhi[jj[m], ii[m]] = zz[m]
    conflict = (hi >= 0) & (lo != hi) & (np.abs(zlo - zhi) > CLEAR_DZ)
    for jn in junctions:                                           # pads: the roads that meet there agree in height by construction
        rr = jn['r'] + PAD_EXTRA_M + 4.0
        i0 = max(0, int((jn['x'] - rr - ms.LS_CORNER) / RES)); i1 = min(n_cells, int((jn['x'] + rr - ms.LS_CORNER) / RES) + 2)
        j0 = max(0, int((jn['y'] - rr - ms.LS_CORNER) / RES)); j1 = min(n_cells, int((jn['y'] + rr - ms.LS_CORNER) / RES) + 2)
        X = ms.LS_CORNER + (np.arange(i0, i1) + 0.5) * RES; Y = ms.LS_CORNER + (np.arange(j0, j1) + 0.5) * RES
        conflict[j0:j1, i0:i1] &= ~(np.hypot(X[None, :] - jn['x'], Y[:, None] - jn['y']) <= rr)
    jj, ii = np.nonzero(conflict)
    pairs = collections.defaultdict(list)
    for j, i in zip(jj.tolist(), ii.tolist()):
        pairs[(int(lo[j, i]), int(hi[j, i]))].append((ms.LS_CORNER + (i + 0.5) * RES, ms.LS_CORNER + (j + 0.5) * RES))
    order = np.argsort(ids, kind='stable'); sid = ids[order]
    def samples(ri):
        a = int(np.searchsorted(sid, ri, 'left')); b = int(np.searchsorted(sid, ri, 'right')); k = order[a:b]
        return xs[k], ys[k], zs[k], ss[k]
    half = lambda r: r['width'] * 0.5 + CLASSES[r['cls']]['shoulder']
    by_road = collections.defaultdict(list)
    for (a, b), cells in pairs.items():
        loser, other = (a, b) if _prio(roads[a]) > _prio(roads[b]) or (_prio(roads[a]) == _prio(roads[b]) and a > b) else (b, a)
        lx, ly, lz, lS = samples(loser); ox, oy, oz, oS = samples(other)
        if len(lx) == 0 or len(ox) == 0: continue
        h2 = half(roads[loser]) + half(roads[other])
        for (cx, cy) in cells:
            k = int(np.argmin(np.hypot(lx - cx, ly - cy)))
            k2 = int(np.argmin(np.hypot(ox - lx[k], oy - ly[k])))
            d = float(math.hypot(ox[k2] - lx[k], oy[k2] - ly[k])); dz = abs(float(lz[k]) - float(oz[k2]))
            free = d - h2                                           # ground between the two road edges (negative: the road surfaces overlap)
            if dz > CLEAR_DZ and dz > SLOPE_MAX * max(free, 0.0) + CLEAR_DZ:        # the ground cannot climb dz in the room between the roads
                by_road[loser].append((float(lS[k]), other))
    return by_road


def apply(roads, junctions, loss=None, verbose=True):
    """Trims / drops the losers. Returns (roads, report of main-road conflicts that are left)."""
    conf = find_conflicts(roads, junctions)
    arm_ends = {(u, sd) for j in junctions for u, sd in j['arms']}
    deg = collections.Counter()
    for r in roads:
        deg[tuple(r['a'])] += 1; deg[tuple(r['b'])] += 1
    for r in roads:                                         # an end that is joined to another road is as fixed as a pad arm: trimming it would cut the road in two
        if deg[tuple(r['a'])] >= 2: arm_ends.add((r['uid'], 0))
        if deg[tuple(r['b'])] >= 2: arm_ends.add((r['uid'], 1))
    drop = set(); trimmed = 0; left = []
    new_pts = {}
    for ri, lst in conf.items():
        r = roads[ri]
        L = _length(r['pts'])
        s = np.array(sorted(x[0] for x in lst))
        rad = r['width'] * 0.5 + CLASSES[r['cls']]['shoulder'] + DRAIN_M
        a = 0.0; b = L
        at_start = s[s <= END_ZONE_M]; at_end = s[s >= L - END_ZONE_M]
        mid = s[(s > END_ZONE_M) & (s < L - END_ZONE_M)]
        if len(at_start) and (r['uid'], 0) not in arm_ends: a = float(at_start.max()) + rad + 1.0
        if len(at_end) and (r['uid'], 1) not in arm_ends: b = float(at_end.min()) - rad - 1.0
        if len(mid):
            if r['cls'] >= 3:
                drop.add(ri)
                if loss is not None:
                    loss['level clearance'][r['cls']] += 1
                    getattr(loss, 'note', lambda *a: None)('level clearance', r)
                continue
            left.append(dict(uid=r['uid'], cls=r['cls'], x=round(float(np.interp(mid[0], np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(np.asarray(r['pts'])[:, :2], axis=0).T))]), np.asarray(r['pts'])[:, 0])), 1), n=int(len(mid))))
        if (len(at_start) or len(at_end)) and (a > 0.0 or b < L):
            if b - a < MIN_KEEP_M:
                if r['cls'] >= 3 or L < 60.0:
                    drop.add(ri)
                    if loss is not None:
                        loss['level clearance'][r['cls']] += 1
                        getattr(loss, 'note', lambda *a: None)('level clearance', r)
                continue
            new_pts[ri] = (a, b); trimmed += 1
    dbg = os.environ.get('HTS_DEBUG_PT')
    if dbg:
        dx, dy = (float(v) for v in dbg.split(','))
        for ri, lst in conf.items():
            pr = np.asarray(roads[ri]['pts'])
            if np.hypot(pr[:, 0] - dx, pr[:, 1] - dy).min() < 60.0:
                L_ = _length(roads[ri]['pts'])
                print('  CLEARANCE road uid %s cls %d len %.0f: conflicts at s=%s vs roads %s -> %s' % (roads[ri].get('uid'), roads[ri]['cls'], L_, [round(x[0]) for x in lst][:8], sorted({roads[x[1]].get('uid') for x in lst})[:6],
                      'DROP' if ri in drop else ('trim to %s' % (new_pts[ri],) if ri in new_pts else 'left')))
    out = []
    for ri, r in enumerate(roads):
        if ri in drop: continue
        if ri in new_pts:
            a, b = new_pts[ri]
            p = np.asarray(r['pts'], np.float64)
            d = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(p[:, :2], axis=0).T))])
            keep = np.flatnonzero((d > a + 0.01) & (d < b - 0.01))
            pts = [[float(np.interp(a, d, p[:, k])) for k in range(3)]] + [p[i].tolist() for i in keep] + [[float(np.interp(b, d, p[:, k])) for k in range(3)]]
            r = dict(r); r['pts'] = [[round(x, 2), round(y, 2), round(z, 2)] for x, y, z in pts]
            if a > 0.0: r['a'] = [-6.0e6 - ri, 0.0]                 # a trimmed end is a new loose end: its own node
            if b < d[-1]: r['b'] = [-6.5e6 - ri, 0.0]
        out.append(r)
    if verbose:
        print('level clearance: %d conflicts between roads at different heights; %d road ends trimmed, %d roads dropped, %d main-road conflicts in mid-road left' % (
            len(conf), trimmed, len(drop), len(left)), flush=True)
    return out, left


def main():
    d = json.load(open(os.path.join(geo.GEN, 'kumaon_roads.json')))
    conf = find_conflicts(d['roads'], d['junctions'])
    by = collections.Counter(d['roads'][i]['cls'] for i in conf)
    print('%d roads give way to another level: %s' % (len(conf), dict(sorted(by.items()))))


if __name__ == '__main__':
    main()
