"""Is the road network of a region one drivable network from the lowlands to the highest roads?  Reads the network the plugin prepared (net_prepared.json of a generator run:
roads + junctions with their arms), joins the roads that share a junction into components, and writes a report:
  components    km and classes of every component, the main one, how much of the numbered roads (class 0-2) is in it
  cut roads     every numbered road (ref) whose pieces lie in more than one component: the gap between the pieces (game metres, real kilometres), where, and what the two ends are
  free ends     the nearest foreign road to the free end of every component (the likely missing link) with its distance
  waypoints     Data/Regions/<region>/waypoints.json (name, lat, lon, role anchor / target): each snapped to the nearest road, is it in the anchor's component?
  highest       the highest road points of the map and the component they belong to
Usage: python -I Tools/region/connectivity.py <region> <net_prepared.json> [--out <report.md>] [--json <report.json>] [--waypoints <file>] [--snap 600] [--min-km 2]
Game axes: x east, y south, metres; 1 game metre = h_scale real metres horizontally and v_scale vertically (Data/Regions/regions.json); a road point is [x, y, z]."""
import argparse, collections, json, math, os, sys
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
CLS = ['NH', 'SH', 'MDR', 'ODR', 'VIL', 'TRK']


class Geo:
    def __init__(self, region):
        reg = json.load(open(os.path.join(ROOT, 'Data', 'Regions', 'regions.json'), encoding='utf-8'))
        self.h = reg.get('h_scale', 19.0); self.v = reg.get('v_scale', 10.0)
        self.lat0, self.lon0 = reg['regions'][region]['center']
        self.m_lat = 110574.0; self.m_lon = 111320.0 * math.cos(math.radians(self.lat0))

    def to_game(self, lat, lon):
        return (lon - self.lon0) * self.m_lon / self.h, -(lat - self.lat0) * self.m_lat / self.h

    def to_latlon(self, x, y):
        return self.lat0 - y * self.h / self.m_lat, self.lon0 + x * self.h / self.m_lon


class Grid:
    """All road points in 100 m cells: nearest point of another component."""
    def __init__(self, xy, comp, cell=100.0):
        self.xy, self.comp, self.cell = xy, comp, cell
        cx = np.floor(xy[:, 0] / cell).astype(np.int64); cy = np.floor(xy[:, 1] / cell).astype(np.int64)
        key = (cx + 100000) * 200003 + (cy + 100000)
        self.order = np.argsort(key, kind='stable')
        ks = key[self.order]
        u, st = np.unique(ks, return_index=True)
        en = np.append(st[1:], len(ks))
        self.slices = {int(k): (int(a), int(b)) for k, a, b in zip(u, st, en)}

    def nearest(self, x, y, skip=None, only=None, rmax=3000.0):
        """(distance, point index) of the nearest point whose component is not `skip` (and is `only`, when given); (inf, -1) within rmax."""
        c = self.cell; gx0 = int(math.floor(x / c)); gy0 = int(math.floor(y / c))
        best = (math.inf, -1); r = 0
        while r * c <= min(rmax, best[0]) + c:
            cells = [(gx0, gy0)] if r == 0 else [(gx, gy) for gx in range(gx0 - r, gx0 + r + 1) for gy in ((gy0 - r, gy0 + r) if abs(gx - gx0) != r else range(gy0 - r, gy0 + r + 1))]
            for gx, gy in cells:
                s = self.slices.get((gx + 100000) * 200003 + (gy + 100000))
                if not s: continue
                idx = self.order[s[0]:s[1]]
                m = np.ones(len(idx), bool)
                if skip is not None: m &= self.comp[idx] != skip
                if only is not None: m &= self.comp[idx] == only
                if not m.any(): continue
                idx = idx[m]
                d = np.hypot(self.xy[idx, 0] - x, self.xy[idx, 1] - y)
                k = int(d.argmin())
                if d[k] < best[0]: best = (float(d[k]), int(idx[k]))
            r += 1
        return best if best[0] <= rmax else (math.inf, -1)


def lost_near(lost, at, gap_m, geo):
    """The main-road pieces (class 0-2) that the chain dropped (kumaon_roads_lost.json of finalize_roads.py: stage, ends in game metres) near the gap: {stage: [pieces, real km]}."""
    if lost is None or at is None: return None
    r = min(600.0, (0.0 if math.isinf(gap_m) else gap_m) + 120.0)
    near = (np.hypot(lost['a'][:, 0] - at[0], lost['a'][:, 1] - at[1]) < r) | (np.hypot(lost['b'][:, 0] - at[0], lost['b'][:, 1] - at[1]) < r)
    out = {}
    for i in np.flatnonzero(near):
        s = out.setdefault(lost['stage'][i], [0, 0.0]); s[0] += 1; s[1] += lost['len'][i] * geo.h / 1000.0
    return out


def load_join_notes(path):
    """The 'join left' lines of a generator log (the plugin's join pass says why a highway end stayed as it was): {road uid: [reasons]}."""
    import re
    out = collections.defaultdict(list)
    pat = re.compile(r'join left: class (\d) road (-?\d+) end (\d) at \((-?\d+), (-?\d+)\): (.*)')
    for line in open(path, encoding='utf-8', errors='replace'):
        m = pat.search(line)
        if m: out[int(m.group(2))].append(m.group(6).strip())
    return out


def load_lost(path):
    rows = json.load(open(path, encoding='utf-8'))
    return dict(stage=[r['stage'] for r in rows], len=[r['len'] for r in rows], a=np.array([r['a'][:2] for r in rows], float).reshape(-1, 2), b=np.array([r['b'][:2] for r in rows], float).reshape(-1, 2))


class RawOwner:
    """The raw network (the roads between junctions of the data step, before the chain thinned it): which connected piece of the OpenStreetMap data owns every 8 m cell of the map.
    Two roads of the raw data are joined when they share an end node, as ways do in OpenStreetMap. Tells a gap in the data from a gap that the chain or the plugin made."""
    CELL = 8.0

    def __init__(self, raw_path):
        raw = json.load(open(raw_path, encoding='utf-8'))['roads']
        par = list(range(len(raw)))
        def find(a):
            while par[a] != a:
                par[a] = par[par[a]]; a = par[a]
            return a
        first = {}
        for i, r in enumerate(raw):
            for k in (tuple(r['a']), tuple(r['b'])):
                j = first.setdefault(k, i)
                if j != i:
                    a, b = find(i), find(j)
                    if a != b: par[a] = b
        self.half = 8128.0 + 64.0
        self.n = int(2 * self.half / self.CELL) + 1
        self.owner = np.full((self.n, self.n), -1, np.int32)
        for i, r in enumerate(raw):
            p = np.asarray(r['pts'], float)
            ci = ((p[:, 0] + self.half) / self.CELL).astype(int).clip(0, self.n - 1); cj = ((p[:, 1] + self.half) / self.CELL).astype(int).clip(0, self.n - 1)
            self.owner[cj, ci] = find(i)
        print('raw network: %d roads, %d connected pieces' % (len(raw), len({find(i) for i in range(len(raw))})), file=sys.stderr)

    def owners(self, xy):
        """The raw pieces within one cell of the points."""
        ci = ((xy[:, 0] + self.half) / self.CELL).astype(int).clip(1, self.n - 2); cj = ((xy[:, 1] + self.half) / self.CELL).astype(int).clip(1, self.n - 2)
        out = set()
        for dj in (-1, 0, 1):
            for di in (-1, 0, 1):
                out |= set(np.unique(self.owner[cj + dj, ci + di]).tolist())
        out.discard(-1)
        return out


def analyse(net, geo, waypoints, snap_m, min_km, raw=None, lost=None):
    roads = {r['uid']: r for r in net['roads']}
    par = {u: u for u in roads}
    def find(a):
        while par[a] != a:
            par[a] = par[par[a]]; a = par[a]
        return a
    arms_at = {}                                     # (uid, side) -> arms of its junction
    for j in net['junctions']:
        arms = [(u, s) for u, s in j['arms'] if u in roads]
        for a in arms: arms_at[a] = len(arms)
        for u, _ in arms[1:]:
            a, b = find(arms[0][0]), find(u)
            if a != b: par[a] = b
    comp_of = {u: find(u) for u in roads}
    ids = {c: i for i, c in enumerate(sorted(set(comp_of.values())))}
    pts_xy, pts_z, pts_comp, pts_uid = [], [], [], []
    length = {}
    for u, r in roads.items():
        p = np.asarray(r['pts'], float)
        length[u] = float(np.hypot(np.diff(p[:, 0]), np.diff(p[:, 1])).sum()) * geo.h / 1000.0
        pts_xy.append(p[:, :2]); pts_z.append(p[:, 2]); pts_comp.append(np.full(len(p), ids[comp_of[u]])); pts_uid.append(np.full(len(p), u))
    xy = np.concatenate(pts_xy); z = np.concatenate(pts_z); pc = np.concatenate(pts_comp); pu = np.concatenate(pts_uid)
    grid = Grid(xy, pc)
    comps = collections.defaultdict(list)
    for u in roads: comps[ids[comp_of[u]]].append(u)
    info = {}
    for c, us in comps.items():
        refs = collections.Counter()
        cls = collections.Counter()
        for u in us:
            cls[roads[u]['cls']] += length[u]
            if roads[u].get('ref'): refs[roads[u]['ref']] += length[u]
        allp = np.concatenate([np.asarray(roads[u]['pts'], float)[:, :2] for u in us])
        zz = np.concatenate([np.asarray(roads[u]['pts'], float)[:, 2] for u in us])
        info[c] = dict(id=c, km=sum(length[u] for u in us), roads=len(us), cls={CLS[k]: round(v, 1) for k, v in sorted(cls.items())}, refs=[(k, round(v, 1)) for k, v in refs.most_common(4)],
                       centre=geo.to_latlon(float(allp[:, 0].mean()), float(allp[:, 1].mean())), z_max=float(zz.max()) * geo.v, z_min=float(zz.min()) * geo.v,
                       main_km=sum(length[u] for u in us if roads[u]['cls'] <= 2))
    main = max(info.values(), key=lambda d: d['km'])['id']
    if raw is not None:
        for c, d in info.items():
            d['raw'] = raw.owners(np.concatenate([np.asarray(roads[u]['pts'], float)[:, :2] for u in comps[c]]))
    out = dict(roads=len(roads), junctions=len(net['junctions']), components=len(info), main=main, main_km=info[main]['km'], total_km=sum(d['km'] for d in info.values()),
               numbered_km=sum(d['main_km'] for d in info.values()), numbered_km_main=info[main]['main_km'])
    # free ends of every component and the nearest foreign road
    for c, d in info.items():
        best = (math.inf, None, None)
        for u in comps[c]:
            r = roads[u]
            for side, p in ((0, r['pts'][0]), (1, r['pts'][-1])):
                if arms_at.get((u, side), 1) > 1: continue
                dist, k = grid.nearest(p[0], p[1], skip=c)
                if dist < best[0]: best = (dist, (p[0], p[1], u), (int(pu[k]), int(pc[k])))
        d['gap'] = best
    # numbered roads cut into several components: every piece of a numbered road and its nearest other piece of the same road (the gap), measured from the ends where the highway does not go on
    # (a free end, or an end that meets only lanes or other numbers: the plugin's join pass treats these ends the same way)
    junc_arms = {}
    for j in net['junctions']:
        arms = [(u, s) for u, s in j['arms'] if u in roads]
        for a in arms: junc_arms[a] = arms
    def refset(r):
        return {x.replace(' ', '').upper() for x in (r.get('ref') or '').split(';') if x.strip()}
    def terminal(u, side):
        arms = junc_arms.get((u, side))
        if not arms or len(arms) < 2: return True
        mine = refset(roads[u])
        return not any(v != u and roads[v]['cls'] <= 2 and (refset(roads[v]) & mine) for v, s in arms)
    byref = collections.defaultdict(lambda: collections.defaultdict(list))
    for u, r in roads.items():
        if r['cls'] > 2: continue
        for tok in refset(r): byref[tok][ids[comp_of[u]]].append(u)
    cuts_by = {}
    for ref, per in byref.items():
        if len(per) < 2: continue
        P = np.concatenate([np.asarray(roads[u]['pts'], float)[:, :2] for c in per for u in per[c]])
        PC = np.concatenate([np.full(len(roads[u]['pts']), c) for c in per for u in per[c]])
        PU = np.concatenate([np.full(len(roads[u]['pts']), u) for c in per for u in per[c]])
        g = Grid(P, PC)
        for c in per:
          for only in ((None,) if c == main or main not in per else (None, main)):
            best = (math.inf, None, None)
            for u in per[c]:
                for side, p in ((0, roads[u]['pts'][0]), (1, roads[u]['pts'][-1])):
                    if not terminal(u, side): continue
                    dist, k = g.nearest(p[0], p[1], skip=c, only=only, rmax=6000.0)
                    if dist < best[0]: best = (dist, (p[0], p[1], u, int(PU[k])), int(PC[k]))
            other = best[2]
            if only is not None and other is None: continue
            key = (ref, c, None) if other is None else (ref, min(c, other), max(c, other))
            row = dict(ref=ref, km=sum(length[u] for u in per[c]), comp=c, with_comp=other, with_km=0.0 if other is None else sum(length[u] for u in per[other]), gap_m=best[0], at=best[1], comp_km=info[c]['km'],
                       raw_linked=None if raw is None or other is None else bool(info[c]['raw'] & info[other]['raw']), lost=lost_near(lost, best[1], best[0], geo))
            if key not in cuts_by or best[0] < cuts_by[key]['gap_m']: cuts_by[key] = row
    cuts = sorted(cuts_by.values(), key=lambda d: -(d['km'] + d['with_km']))
    out['cuts'] = cuts
    # waypoints
    wp = []
    anchor = next((w for w in waypoints if w.get('role') == 'anchor'), None)
    anchor_comp = None
    for w in waypoints:
        gx, gy = geo.to_game(w['lat'], w['lon'])
        dist, k = grid.nearest(gx, gy, rmax=snap_m)
        row = dict(name=w['name'], role=w.get('role', 'target'), xy=(round(gx), round(gy)), snap_m=dist if k >= 0 else None)
        if k >= 0:
            u = int(pu[k]); r = roads[u]
            row.update(comp=int(pc[k]), road=u, cls=CLS[r['cls']], ref=r.get('ref', ''), alt=float(z[k]) * geo.v, comp_km=info[int(pc[k])]['km'])
            if w is anchor: anchor_comp = int(pc[k])
        wp.append(row)
    for row in wp:
        row['connected'] = anchor_comp is not None and row.get('comp') == anchor_comp
        if anchor_comp is not None and row.get('comp') is not None and row['comp'] != anchor_comp:
            dist, k = grid.nearest(row['xy'][0], row['xy'][1], only=anchor_comp, rmax=20000.0)
            row['gap_to_anchor_m'] = dist if k >= 0 else None
    out['waypoints'] = wp; out['anchor_comp'] = anchor_comp
    # highest roads
    top = []
    seen = set()
    for k in np.argsort(-z)[:4000]:
        u = int(pu[k])
        if u in seen: continue
        seen.add(u)
        top.append(dict(alt=float(z[k]) * geo.v, comp=int(pc[k]), road=u, cls=CLS[roads[u]['cls']], ref=roads[u].get('ref', ''), name=roads[u].get('name', ''), latlon=geo.to_latlon(float(xy[k, 0]), float(xy[k, 1])), km=info[int(pc[k])]['km']))
        if len(top) >= 15: break
    out['highest'] = top
    out['info'] = info
    return out, geo


def report(res, geo, min_km, region):
    L = []
    info = res['info']; main = res['main']
    L.append('# Connectivity of the road network: %s\n' % region)
    L.append('%d roads, %d junctions, **%d components**; the main one holds %.0f of %.0f road km (%.1f %%) and %.0f of %.0f km of numbered roads (class NH / SH / MDR, %.1f %%).\n' % (
        res['roads'], res['junctions'], res['components'], res['main_km'], res['total_km'], 100 * res['main_km'] / res['total_km'], res['numbered_km_main'], res['numbered_km'], 100 * res['numbered_km_main'] / max(1e-9, res['numbered_km'])))
    if res['waypoints']:
        L.append('## Places that must be one network (anchor = the lowland start)\n')
        L.append('| place | role | altitude (m) | snapped to | road | component (km) | in the anchor\'s network | gap to it |\n|---|---|---|---|---|---|---|---|')
        for w in res['waypoints']:
            if w.get('snap_m') is None:
                L.append('| %s | %s | | no road within the snap distance | | | **NO** | |' % (w['name'], w['role'])); continue
            L.append('| %s | %s | %.0f | %.0f m | %s %s | %d (%.0f km) | %s | %s |' % (w['name'], w['role'], w['alt'], w['snap_m'], w['cls'], w['ref'], w['comp'], w['comp_km'], 'yes' if w['connected'] else '**NO**',
                     '' if w['connected'] or w.get('gap_to_anchor_m') is None else '%.0f game m (%.1f real km)' % (w['gap_to_anchor_m'], w['gap_to_anchor_m'] * geo.h / 1000)))
        L.append('')
    L.append('## Numbered roads cut into pieces (every piece with its nearest other piece of the same road, biggest first)\n')
    L.append('| road | piece km | piece\'s component km | neighbour piece km | gap (game m) | gap (real km) | at (x, y) | at (lat, lon) | in the OSM data | main-road pieces the chain dropped near the gap (stage: pieces, real km) | why the join pass left it |\n|---|---|---|---|---|---|---|---|---|---|---|')
    for c in res['cuts']:
        if c['km'] < 0.05 and c['comp_km'] < min_km: continue
        at = c['at']
        pos = '' if at is None else '(%.0f, %.0f)' % (at[0], at[1])
        ll = '' if at is None else '(%.3f, %.3f)' % geo.to_latlon(at[0], at[1])
        L.append('| %s | %.1f | %.0f | %.1f | %s | %s | %s | %s | %s | %s | %s |' % (c['ref'], c['km'], c['comp_km'], c['with_km'], '-' if math.isinf(c['gap_m']) else '%.0f' % c['gap_m'], '-' if math.isinf(c['gap_m']) else '%.1f' % (c['gap_m'] * geo.h / 1000), pos, ll,
                 '' if c['raw_linked'] is None else ('joined (our pipeline cut it)' if c['raw_linked'] else 'gap in the data'),
                 '' if not c.get('lost') else '; '.join('%s: %d, %.2f km' % (k, v[0], v[1]) for k, v in sorted(c['lost'].items(), key=lambda kv: -kv[1][1])),
                 '; '.join(sorted(set(c.get('why') or [])))))
    L.append('')
    L.append('## Components of %.0f km and more (the main one is first)\n' % min_km)
    L.append('| component | km | roads | classes (km) | top refs (km) | centre | highest (m) | nearest other road from a free end |\n|---|---|---|---|---|---|---|---|')
    rows = sorted(info.values(), key=lambda d: -d['km'])
    small = [d for d in rows if d['km'] < min_km]
    for d in rows:
        if d['km'] < min_km: continue
        g = d['gap']
        gap = '' if g[1] is None or math.isinf(g[0]) else '%.0f m (%.1f real km) at (%.0f, %.0f) to component %d' % (g[0], g[0] * geo.h / 1000, g[1][0], g[1][1], g[2][1])
        L.append('| %s%d | %.0f | %d | %s | %s | (%.2f, %.2f) | %.0f | %s |' % ('MAIN ' if d['id'] == main else '', d['id'], d['km'], d['roads'], d['cls'], d['refs'][:3], d['centre'][0], d['centre'][1], d['z_max'], gap))
    L.append('\n%d smaller components (under %.0f km) hold %.0f km together.\n' % (len(small), min_km, sum(d['km'] for d in small)))
    L.append('## Highest roads\n')
    L.append('| altitude (m) | road | component | in the main network | at (lat, lon) |\n|---|---|---|---|---|')
    for t in res['highest']:
        L.append('| %.0f | %s %s %s | %d (%.0f km) | %s | (%.3f, %.3f) |' % (t['alt'], t['cls'], t['ref'], t['name'], t['comp'], t['km'], 'yes' if t['comp'] == main else '**NO**', t['latlon'][0], t['latlon'][1]))
    return '\n'.join(L) + '\n'


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('region'); ap.add_argument('net')
    ap.add_argument('--out', default=''); ap.add_argument('--json', default='')
    ap.add_argument('--waypoints', default='')
    ap.add_argument('--snap', type=float, default=600.0, help='game metres: how far from its place a waypoint may snap to a road')
    ap.add_argument('--min-km', type=float, default=2.0)
    ap.add_argument('--log', default='', help='the log of the generator run: the join pass says there why a highway end stayed as it was')
    ap.add_argument('--lost', default='', help='kumaon_roads_lost.json of finalize_roads.py: the main-road pieces it dropped, with the stage: names the likely cause next to every gap')
    ap.add_argument('--raw', default='', help='the raw network of the data step (Data/Generated/<region>/kumaon_roads_raw.json): tells a gap in the data from a gap the pipeline made')
    a = ap.parse_args()
    geo = Geo(a.region)
    wp_file = a.waypoints or os.path.join(ROOT, 'Data', 'Regions', a.region, 'waypoints.json')
    waypoints = json.load(open(wp_file, encoding='utf-8')) if os.path.exists(wp_file) else []
    net = json.load(open(a.net, encoding='utf-8'))
    res, geo = analyse(net, geo, waypoints, a.snap, a.min_km, RawOwner(a.raw) if a.raw else None, load_lost(a.lost) if a.lost else None)
    if a.log:
        notes = load_join_notes(a.log)
        for c in res['cuts']:
            if c['at'] is not None: c['why'] = notes.get(c['at'][2], [])
    text = report(res, geo, a.min_km, a.region)
    print(text)
    if a.out: open(a.out, 'w', encoding='utf-8').write(text)
    if a.json: json.dump(res, open(a.json, 'w'), default=lambda o: None if (isinstance(o, float) and math.isinf(o)) else str(o))


if __name__ == '__main__':
    main()
