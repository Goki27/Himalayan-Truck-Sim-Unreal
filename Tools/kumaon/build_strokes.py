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


OVERLAP_M = 4.0          # two strokes closer than this are the same physical road (compressed dual carriageways, double refs)
OVERLAP_MIN_PTS = 3      # ... for at least this many consecutive points (~10 m)
LOOP_MAX_M = 60.0        # a stroke crossing itself within this distance along it is digitising noise: the loop is cut out


def seg_crossings(p):
    """(i, j, t) for segments i < j - 1 of polyline p that cross."""
    a0, a1 = p[:-1], p[1:]; d = a1 - a0
    den = d[:, None, 0] * d[None, :, 1] - d[:, None, 1] * d[None, :, 0]
    w = a0[None, :, :] - a0[:, None, :]
    with np.errstate(all='ignore'):
        t = (w[..., 0] * d[None, :, 1] - w[..., 1] * d[None, :, 0]) / den
        u = (w[..., 0] * d[:, None, 1] - w[..., 1] * d[:, None, 0]) / den
    hit = (np.abs(den) > 1e-9) & (t > 0) & (t < 1) & (u > 0) & (u < 1)
    i, j = np.nonzero(np.triu(hit, 2))
    return [(int(a), int(b), float(t[a, b])) for a, b in zip(i, j)]


def remove_small_loops(pts):
    p = np.asarray(pts, np.float64)
    for _ in range(10):
        if len(p) < 4: break
        s = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(p[:, :2], axis=0).T))])
        loops = [(i, j, t) for i, j, t in seg_crossings(p[:, :2]) if s[j] - s[i] < LOOP_MAX_M]
        if not loops: break
        i, j, t = loops[0]
        x = p[i] + t * (p[i + 1] - p[i])
        p = np.vstack([p[:i + 1], x[None], p[j + 1:]])
    return p.tolist()


def dedupe_overlaps(strokes, connections):
    """Where a lower-priority stroke runs on top of a higher one, cut the shared stretch out of the lower stroke; its
    remaining pieces become strokes that are connected (as branches) to the higher stroke at the cut ends."""
    order = sorted(range(len(strokes)), key=lambda i: (strokes[i]['cls'], -len(strokes[i]['pts'])))
    rank = {si: k for k, si in enumerate(order)}
    P = [np.asarray(s['pts'], np.float64) for s in strokes]
    bb = [(p[:, :2].min(0) - OVERLAP_M, p[:, :2].max(0) + OVERLAP_M) for p in P]
    pieces_of = {}                                 # stroke -> [(start_idx, end_idx, parent at start cut, parent at end cut)]
    dup_of = {}                                    # stroke removed entirely -> the stroke it duplicates
    cut = 0
    for b in range(len(strokes)):
        if len(P[b]) < 2: continue
        mask = np.zeros(len(P[b]), bool); parent_at = np.full(len(P[b]), -1)
        for a in range(len(strokes)):
            if a == b or rank[a] > rank[b] or len(P[a]) < 2: continue
            if (bb[a][1] < bb[b][0]).any() or (bb[b][1] < bb[a][0]).any(): continue
            A = P[a][:, :2]
            a0, a1 = A[:-1], A[1:]; d = a1 - a0; L2 = np.maximum((d * d).sum(1), 1e-9)
            for k, q in enumerate(P[b][:, :2]):
                t = np.clip(((q - a0) * d).sum(1) / L2, 0, 1)
                if np.min(np.hypot(*(a0 + t[:, None] * d - q).T)) < OVERLAP_M: mask[k] = True; parent_at[k] = a
        if not mask.any(): continue
        runs, k = [], 0
        while k < len(mask):
            if mask[k]:
                e = k
                while e + 1 < len(mask) and mask[e + 1]: e += 1
                if e - k + 1 >= OVERLAP_MIN_PTS: runs.append((k, e, int(parent_at[k])))
                k = e + 1
            else: k += 1
        if not runs: continue
        cut += len(runs)
        segs, start, start_cut = [], 0, None
        for (r0, r1, par) in runs:
            if r0 - start >= 1: segs.append((start, r0, start_cut, par))   # piece [start, r0] ends where the shared stretch begins
            start, start_cut = r1, par
        if len(P[b]) - 1 - start >= 1: segs.append((start, len(P[b]) - 1, start_cut, None))
        pieces_of[b] = segs
        if not segs:                               # the whole stroke duplicates higher roads: it goes, references move
            vals, cnt = np.unique(parent_at[parent_at >= 0], return_counts=True)
            dup_of[b] = int(vals[np.argmax(cnt)])
    if not pieces_of: return strokes, connections, 0
    new_strokes, remap = [], {}                    # old index -> [(new index, start_idx, end_idx)]
    for si, s in enumerate(strokes):
        if si not in pieces_of:
            remap[si] = [(len(new_strokes), 0, len(s['pts']) - 1)]; new_strokes.append(s); continue
        remap[si] = []
        for (i0, i1, _, _) in pieces_of[si]:
            remap[si].append((len(new_strokes), i0, i1))
            new_strokes.append(dict(s, pts=s['pts'][i0:i1 + 1]))
    def nearest_piece(si, at):
        for _ in range(8):
            if si in dup_of: si = dup_of[si]
        best = None
        for ni, i0, i1 in remap[si]:
            p = np.asarray(new_strokes[ni]['pts'])[:, :2]
            dd = float(np.min(np.hypot(p[:, 0] - at[0], p[:, 1] - at[1])))
            if best is None or dd < best[0]: best = (dd, ni)
        return best[1]
    new_conn = []
    for c in connections:
        ch = c['child']
        if ch in dup_of: continue
        if ch in pieces_of:
            segs = pieces_of[ch]
            if (c['child_end'] == 0 and segs[0][0] != 0) or (c['child_end'] == 1 and segs[-1][1] != len(strokes[ch]['pts']) - 1): continue
            c = dict(c, child=remap[ch][0][0] if c['child_end'] == 0 else remap[ch][-1][0])
        else: c = dict(c, child=remap[ch][0][0])
        c = dict(c, parent=nearest_piece(c['parent'], c['at']) if (c['parent'] in pieces_of or c['parent'] in dup_of) else remap[c['parent']][0][0])
        if c['parent'] != c['child']: new_conn.append(c)
    for si, segs in pieces_of.items():
        for (i0, i1, cut_start, cut_end), (ni, _, _) in zip(segs, remap[si]):
            for end, par, idx in ((0, cut_start, i0), (1, cut_end, i1)):
                if par is None: continue
                at = strokes[si]['pts'][idx]
                new_conn.append(dict(child=ni, child_end=end, parent=nearest_piece(par, at) if (par in pieces_of or par in dup_of) else remap[par][0][0], at=[at[0], at[1]]))
    print(f'  {len(dup_of)} strokes removed as full duplicates')
    return new_strokes, new_conn, cut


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
    strokes = [dict(s, pts=remove_small_loops(s['pts'])) for s in strokes]
    strokes, connections, cut = dedupe_overlaps(strokes, connections)
    print(f'overlaps: {cut} shared stretches cut out of the lower road (it joins the higher road there instead)')
    json.dump(dict(strokes=strokes, connections=connections, note='game metres; RoadBuilder through roads'),
              open(os.path.join(OUT, 'kumaon_strokes.json'), 'w'))
    lens = sorted(sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(s['pts'], s['pts'][1:])) for s in strokes)
    print(f'{len(roads)} roads -> {len(strokes)} strokes (longest {lens[-1] / 1000:.1f} km, median {lens[len(lens) // 2]:.0f} m); '
          f'{len(connections)} branch connections; {len(partner) // 2} continuations')


if __name__ == '__main__':
    main()
