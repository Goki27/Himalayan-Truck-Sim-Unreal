"""Step 2d of the Kumaon map build: through roads ("strokes") for RoadBuilder.

RoadBuilder makes junctions itself where roads cross or where a side road is connected to a main road. It wants long
through roads, not pieces cut at every junction. Here, at every node, road ends are paired into continuations (same road
number preferred, then same class, smallest deflection, at most 50 deg), the pairs are chained into strokes, and every
end left over at a node becomes a branch connected to the stroke that runs through that node.
Reads Data/Generated/kumaon_roads_raw.json, writes kumaon_strokes.json:
  strokes: [{pts, cls, ref, name, width, real_m}], connections: [{child, child_end (0 start / 1 end), parent, at: [x, y]}]
Usage: python -I build_strokes.py
"""
import json, math, os, sys
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import geo

OUT = os.path.join(geo.ROOT, 'Data', 'Generated')
MAX_DEFLECT = math.radians(50)


def away(pts, end):
    """Unit vector pointing from the node into the road (over the first ~15 m)."""
    p = np.asarray(pts)[:, :2]
    if end == 1: p = p[::-1]
    d = 0.0; i = 1
    while i < len(p) - 1 and d < 15.0:
        d += float(np.hypot(*(p[i] - p[i - 1]))); i += 1
    v = p[i] - p[0]; n = float(np.hypot(*v))
    return v / n if n > 1e-6 else np.array([1.0, 0.0])


def main():
    data = json.load(open(os.path.join(OUT, 'kumaon_roads_raw.json')))
    roads = data['roads']
    node_ends = {}
    for ri, r in enumerate(roads):
        node_ends.setdefault(tuple(r['a']), []).append((ri, 0))
        node_ends.setdefault(tuple(r['b']), []).append((ri, 1))
    partner = {}                                  # (ri, end) -> (rj, end) continuation through the node
    for key, ends in node_ends.items():
        if len(ends) < 2: continue
        cand = []
        for i in range(len(ends)):
            for j in range(i + 1, len(ends)):
                (ra, ea), (rb, eb) = ends[i], ends[j]
                if ra == rb: continue
                va, vb = away(roads[ra]['pts'], ea), away(roads[rb]['pts'], eb)
                defl = math.pi - math.acos(max(-1.0, min(1.0, float(np.dot(va, vb)))))
                if defl > MAX_DEFLECT: continue
                same_ref = roads[ra]['ref'] and roads[ra]['ref'] == roads[rb]['ref']
                score = defl - (0.6 if same_ref else 0.0) - (0.2 if roads[ra]['cls'] == roads[rb]['cls'] else 0.0)
                cand.append((score, ends[i], ends[j]))
        cand.sort()
        used = set()
        for _, a, b in cand:
            if a in used or b in used: continue
            partner[a] = b; partner[b] = a; used |= {a, b}

    # chain into strokes
    visited = set(); strokes = []; road_to_stroke = {}
    for ri in range(len(roads)):
        if ri in visited: continue
        # walk to one end of the chain
        cur, end = ri, 0
        seen = {ri}
        while (cur, end) in partner:
            nr, ne = partner[(cur, end)]
            if nr in seen: break
            seen.add(nr); cur, end = nr, 1 - ne
        # now walk forward from (cur, end) collecting roads
        chain = []
        r_i, entry = cur, end
        while True:
            visited.add(r_i); chain.append((r_i, entry))
            exit_end = 1 - entry
            nxt = partner.get((r_i, exit_end))
            if nxt is None or nxt[0] in visited: break
            r_i, entry = nxt
        pts = []; real = 0.0; cls = 2; refs = {}
        for r_i, entry in chain:
            p = roads[r_i]['pts'] if entry == 0 else roads[r_i]['pts'][::-1]
            pts.extend(p if not pts else p[1:])
            real += roads[r_i]['real_m']; cls = min(cls, roads[r_i]['cls'])
            refs[roads[r_i]['ref']] = refs.get(roads[r_i]['ref'], 0) + len(p)
        si = len(strokes)
        for k, (r_i, entry) in enumerate(chain): road_to_stroke[r_i] = (si, k, entry, len(chain))
        main_ref = max(refs, key=refs.get) if refs else ''
        width = max(roads[r_i]['width'] for r_i, _ in chain)
        strokes.append(dict(pts=pts, cls=cls, ref=main_ref, name=roads[chain[0][0]]['name'], width=width, real_m=round(real, 1),
                            a=None, b=None))
    # stroke end nodes
    for ri, (si, k, entry, n) in road_to_stroke.items():
        r = roads[ri]
        start_key = tuple(r['a']) if entry == 0 else tuple(r['b'])
        end_key = tuple(r['b']) if entry == 0 else tuple(r['a'])
        if k == 0: strokes[si]['a'] = list(start_key)
        if k == n - 1: strokes[si]['b'] = list(end_key)
    # branches: a stroke end at a node where another stroke runs through (or ends with a higher class)
    through = {}                                   # node -> stroke passing through it
    for key, ends in node_ends.items():
        for e in ends:
            if e in partner: through[key] = road_to_stroke[e[0]][0]
    connections = []
    for si, s in enumerate(strokes):
        for end, key in ((0, s['a']), (1, s['b'])):
            if key is None: continue
            key = tuple(key)
            parent = through.get(key)
            if parent is None:
                # no through road here: attach to the best-class other stroke ending at this node
                others = [road_to_stroke[e[0]][0] for e in node_ends.get(key, []) if road_to_stroke[e[0]][0] != si]
                if not others: continue
                parent = min(others, key=lambda o: (strokes[o]['cls'], -len(strokes[o]['pts'])))
                if (strokes[parent]['cls'], -len(strokes[parent]['pts'])) > (s['cls'], -len(s['pts'])): continue
            if parent == si: continue
            at = s['pts'][0] if end == 0 else s['pts'][-1]
            connections.append(dict(child=si, child_end=end, parent=parent, at=[at[0], at[1]]))
    json.dump(dict(strokes=strokes, connections=connections, note='game metres; RoadBuilder through roads'),
              open(os.path.join(OUT, 'kumaon_strokes.json'), 'w'))
    lens = sorted(sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(s['pts'], s['pts'][1:])) for s in strokes)
    print(f'{len(roads)} roads -> {len(strokes)} strokes (longest {lens[-1] / 1000:.1f} km, median {lens[len(lens) // 2]:.0f} m); '
          f'{len(connections)} branch connections; {len(partner) // 2} continuations')


if __name__ == '__main__':
    main()
