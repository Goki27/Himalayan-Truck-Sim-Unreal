"""HtsRoads structures: where a road must be a bridge or a tunnel instead of an earth embankment or a canyon.

Reads kumaon_roads_pre.json (finalize_roads.py: profiles are final), writes kumaon_roads.json (carve.py, gen_roads.py read that). For every road it compares the design height with the natural
ground (kumaon_base_z.npy):
  viaduct   the road stands more than FILL_M above the ground for MIN_RUN_M or more: an embankment that high would bury the valley, so the
            valley stays and the road becomes a bridge on piers
  river     the road crosses a river (Data/Generated/kumaon_rivers.json): a bridge over the water, so the carved river bed stays open
            (a road embankment across it would dam the river)
  tunnel    the road runs more than CUT_M below the ground for MIN_RUN_M or more (trunk, state and district roads only): a cutting that
            deep would be a canyon scar, so the hill stays and the road goes through it with a portal at each end
  osm       OSM bridge / tunnel ways: kept as such only where the clearance is real (a 'bridge' over a drain is an ordinary road)
The road is cut into pieces at the structure's ends (plus PAD_M on each side for the approach ramp); the structure piece gets
bridge=True or tunnel=True and structure='viaduct' | 'river' | 'osm' | 'tunnel'. Junction arms follow their road's end piece.
Usage: python -I Tools/roads/structures.py"""
import collections, json, math, os, sys, time
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(HERE, '..', 'kumaon'))
import geo, mapspec as ms
from build_roads import Terrain

GEN = geo.GEN
FILL_M = 12.0
CUT_M = 16.0
MIN_RUN_M = 40.0
MERGE_GAP_M = 30.0
PAD_M = 8.0
OSM_MIN_CLEARANCE_M = 3.0
RIVER_MARGIN_M = 7.0
MIN_RIVER_SPAN_M = 14.0
MIN_OSM_SPAN_M = 12.0         # an OSM bridge flag on a road shorter than this is a remnant (235 of 239 were under 6 m): an ordinary road, not a stub of a bridge
MIN_RIVER_PIECE_M = 10.0      # a river crossing that ends up shorter than this at the end of a road is a culvert, not a bridge
RIVER_MERGE_GAP_M = 6.0        # two crossings of one meandering river are two bridges, not one long viaduct


from netutil import STACK_DZ_M, STACK_MIN_M, STACK_MAX_M, STACK_NEAR_PAD_M, STACK_MAX_CLS      # the stack rules (shared with the overlap pass of finalize_roads.py)
STACK_GAP_M = 10.0


def find_stacks(roads, juncs):
    """Hairpin legs squeezed 1:19 lie on top of each other in plan at different heights (48 of the 66 buried or floating highway parts of the audit): the carve
    can give only one of them its level, the other is buried or hangs in the air. The UPPER road, where its footprint overlaps another road (or another leg of
    itself) that is at least STACK_DZ_M lower, becomes a bridge deck over it: the ground stays, both roads exist. Returns {road uid: [(s0, s1), ...]}."""
    from roadspec import CLASSES
    G = 32.0
    smp = []                                                                    # per road: (s, x, y, z, half)
    for r in roads:
        p = np.asarray(r['pts'], np.float64); s = cum(p)
        t = np.arange(0.0, s[-1] + 1e-6, 2.0)
        half = r['width'] * 0.5 + CLASSES[r['cls']]['shoulder']
        smp.append((t, np.interp(t, s, p[:, 0]), np.interp(t, s, p[:, 1]), np.interp(t, s, p[:, 2]), half))
    cells = collections.defaultdict(list)
    for ri, (t, x, y, z, half) in enumerate(smp):
        gx = (x // G).astype(int); gy = (y // G).astype(int)
        for k in range(len(t)): cells[(gx[k], gy[k])].append((ri, k))
    carr = {}
    for key, lst in cells.items():
        ri_a = np.array([a for a, _ in lst]); k_a = np.array([b for _, b in lst])
        carr[key] = (ri_a, np.array([smp[a][0][b] for a, b in lst]), np.array([smp[a][1][b] for a, b in lst]), np.array([smp[a][2][b] for a, b in lst]),
                     np.array([smp[a][3][b] for a, b in lst]), np.array([smp[a][4] for a, b in lst]))
    pads = np.array([[j['x'], j['y'], j['r']] for j in juncs]) if juncs else np.zeros((0, 3))
    out = {}
    for ri, r in enumerate(roads):
        if r['cls'] > STACK_MAX_CLS or r.get('bridge') or r.get('tunnel'): continue
        t, x, y, z, half = smp[ri]
        if len(t) < 3: continue
        want = set()
        for gi in range(int(x.min() // G) - 1, int(x.max() // G) + 2):
            for gj in range(int(y.min() // G) - 1, int(y.max() // G) + 2):
                if (gi, gj) in carr: want.add((gi, gj))
        if not want: continue
        parts = [carr[c] for c in want]
        cr = np.concatenate([q[0] for q in parts]); cs = np.concatenate([q[1] for q in parts]); cx = np.concatenate([q[2] for q in parts])
        cy = np.concatenate([q[3] for q in parts]); cz = np.concatenate([q[4] for q in parts]); ch = np.concatenate([q[5] for q in parts])
        over = np.zeros(len(t), bool)
        for a in range(0, len(t), 160):
            sl = slice(a, min(a + 160, len(t)))
            dx = x[sl, None] - cx[None, :]; dy = y[sl, None] - cy[None, :]
            ok = (dx * dx + dy * dy) < (half + ch[None, :] + 1.0) ** 2
            ok &= (z[sl, None] - cz[None, :]) >= STACK_DZ_M
            ok &= ~((cr[None, :] == ri) & (np.abs(t[sl, None] - cs[None, :]) < 40.0))          # a road's own neighbouring stretch is no other leg
            over[sl] = ok.any(axis=1)
        if len(pads):                                                           # not at the approach to a junction
            near = np.zeros(len(t), bool)
            for px, py, pr in pads[np.hypot(pads[:, 0] - x.mean(), pads[:, 1] - y.mean()) < 0.5 * float(t[-1]) + 80.0]:
                near |= np.hypot(x - px, y - py) < pr + STACK_NEAR_PAD_M
            over &= ~near
        ivs = []
        i = 0
        while i < len(t):
            if not over[i]: i += 1; continue
            j = i
            while j + 1 < len(t) and over[j + 1]: j += 1
            ivs.append((float(t[i]) - 1.0, float(t[j]) + 1.0)); i = j + 1
        merged = []
        for a, b in ivs:
            if merged and a - merged[-1][1] <= STACK_GAP_M: merged[-1] = (merged[-1][0], b)
            else: merged.append((a, b))
        keep = [(max(a, 0.0), min(b, float(t[-1]))) for a, b in merged if STACK_MIN_M <= b - a <= STACK_MAX_M]
        if keep: out[r['uid']] = keep
    return out


def cum(p):
    return np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(p[:, :2], axis=0).T))])


def runs_of(mask, s):
    """[(s0, s1)] path-distance intervals of consecutive True samples."""
    out = []
    i = 0
    n = len(mask)
    while i < n:
        if not mask[i]: i += 1; continue
        j = i
        while j + 1 < n and mask[j + 1]: j += 1
        out.append((float(s[max(i - 1, 0)] if i > 0 else s[i]), float(s[min(j + 1, n - 1)] if j < n - 1 else s[j])))
        i = j + 1
    return out


def merge(iv, gap):
    iv = sorted(iv)
    out = []
    for a, b in iv:
        if out and a - out[-1][1] <= gap: out[-1] = (out[-1][0], max(out[-1][1], b))
        else: out.append((a, b))
    return out


def main():
    t0 = time.time()
    data = json.load(open(os.path.join(GEN, 'kumaon_roads_pre.json')))
    roads = data['roads']
    juncs = data['junctions']
    terrain = Terrain()
    rivers = json.load(open(os.path.join(GEN, 'kumaon_rivers.json')))['rivers']
    # river segments in a hash grid
    G = 64.0
    rg = collections.defaultdict(list)
    for ri, rv in enumerate(rivers):
        q = np.asarray(rv['pts'], np.float64)
        for k in range(len(q) - 1):
            x0, x1 = sorted((q[k, 0], q[k + 1, 0])); y0, y1 = sorted((q[k, 1], q[k + 1, 1]))
            for gi in range(int((x0 - rv['width']) // G), int((x1 + rv['width']) // G) + 1):
                for gj in range(int((y0 - rv['width']) // G), int((y1 + rv['width']) // G) + 1):
                    rg[(gi, gj)].append((ri, k))
    stacks = find_stacks(roads, juncs)
    print('stacked roads: %d road stretches (%.1f km) lie over another road and become bridge decks' % (sum(len(v) for v in stacks.values()), sum(b - a for v in stacks.values() for a, b in v) / 1000.0), flush=True)
    next_uid = max(r['uid'] for r in roads) + 1
    nkey = [0]
    def new_key():
        nkey[0] += 1
        return [-5.0e6 - nkey[0], 0.0]
    out = []
    remap_last = {}                                           # old uid -> uid of the piece that now holds the road's END
    stats = collections.Counter(); km = collections.Counter(); unflagged = 0
    for r in roads:
        p = np.asarray(r['pts'], np.float64)
        s = cum(p)
        L = float(s[-1])
        zt = terrain.sample(p[:, 0], p[:, 1])
        dz = p[:, 2] - zt
        ivs = []                                              # (s0, s1, kind)
        # --- OSM flags: real clearance only
        if r.get('bridge') and (float(dz.max()) < OSM_MIN_CLEARANCE_M or L < MIN_OSM_SPAN_M):
            r = dict(r); r['bridge'] = False; unflagged += 1
        if r.get('tunnel') and L < 60.0:
            r = dict(r); r['tunnel'] = False; unflagged += 1
        whole = 'osm' if r.get('bridge') else ('tunnel' if r.get('tunnel') else None)
        if whole is None:
            # --- viaducts and tunnels from the profile
            for a, b in merge(runs_of(dz > FILL_M, s), MERGE_GAP_M):
                if b - a >= MIN_RUN_M: ivs.append((a, b, 'viaduct'))
            if r['cls'] <= 2:
                for a, b in merge(runs_of(-dz > CUT_M, s), MERGE_GAP_M):
                    if b - a >= MIN_RUN_M: ivs.append((a, b, 'tunnel'))
            # --- river crossings
            seen = set()
            for k in range(len(p) - 1):
                a_, b_ = p[k], p[k + 1]
                cells = {(int(a_[0] // G), int(a_[1] // G)), (int(b_[0] // G), int(b_[1] // G))}
                for cell in cells:
                    for ri, kk in rg.get(cell, ()):
                        if (ri, kk, k) in seen: continue
                        seen.add((ri, kk, k))
                        q = np.asarray(rivers[ri]['pts'], np.float64)
                        c, d = q[kk, :2], q[kk + 1, :2]
                        r1 = b_[:2] - a_[:2]; r2 = d - c
                        den = r1[0] * r2[1] - r1[1] * r2[0]
                        if abs(den) < 1e-9: continue
                        t = ((c[0] - a_[0]) * r2[1] - (c[1] - a_[1]) * r2[0]) / den
                        u = ((c[0] - a_[0]) * r1[1] - (c[1] - a_[1]) * r1[0]) / den
                        if not (0.0 <= t <= 1.0 and 0.0 <= u <= 1.0): continue
                        zr = q[kk, 2] + u * (q[kk + 1, 2] - q[kk, 2])
                        zroad = a_[2] + t * (b_[2] - a_[2])
                        if zroad - zr < 0.6: continue          # the road lies in the water: leave it to the carve (a ford)
                        sq = s[k] + t * (s[k + 1] - s[k])
                        half = rivers[ri]['width'] * 0.5 + RIVER_MARGIN_M
                        ivs.append((max(0.0, sq - half), min(L, sq + half), 'river'))
        if whole is None:
            for a, b in stacks.get(r['uid'], ()): ivs.append((a, b, 'viaduct'))
        # merge, extend by the approach ramp, drop the ones too short
        ivs.sort()
        merged = []
        for a, b, kind in ivs:
            if merged and a - merged[-1][1] <= (RIVER_MERGE_GAP_M if kind == 'river' else MERGE_GAP_M) and merged[-1][2] == kind: merged[-1] = (merged[-1][0], max(merged[-1][1], b), kind)
            else: merged.append((a, b, kind))
        final = []
        for a, b, kind in merged:
            if kind == 'river' and b - a < MIN_RIVER_SPAN_M: b = a + MIN_RIVER_SPAN_M
            if kind == 'river' and min(L, b) - max(0.0, a) < MIN_RIVER_PIECE_M: continue
            a = max(0.0, a - (PAD_M if kind != 'river' else 0.0)); b = min(L, b + (PAD_M if kind != 'river' else 0.0))
            if final and a <= final[-1][1] + 1.0:
                if final[-1][2] == kind or kind == 'river' or final[-1][2] == 'river':
                    final[-1] = (final[-1][0], max(final[-1][1], b), final[-1][2] if final[-1][2] != 'river' else kind); continue
                a = final[-1][1]
            final.append((a, b, kind))
        if whole:
            final = [(0.0, L, whole)]
        if not final:
            out.append(r); continue
        # cut the road into pieces
        cuts = [0.0]
        for a, b, kind in final:
            for v in (a, b):
                if 3.0 < v < L - 3.0 and v - cuts[-1] > 3.0: cuts.append(v)
        cuts.append(L)
        def kind_of(s0, s1):
            mid = 0.5 * (s0 + s1)
            for a, b, kind in final:
                if a - 1e-6 <= mid <= b + 1e-6: return kind
            return None
        pieces = []
        for n in range(len(cuts) - 1):
            s0, s1 = cuts[n], cuts[n + 1]
            idx = np.flatnonzero((s > s0 + 0.01) & (s < s1 - 0.01))
            pts = [[float(np.interp(s0, s, p[:, k])) for k in range(3)]] + [p[i].tolist() for i in idx] + [[float(np.interp(s1, s, p[:, k])) for k in range(3)]]
            pieces.append((s0, s1, kind_of(s0, s1), [[round(a, 2), round(b, 2), round(c, 2)] for a, b, c in pts]))
        # merge neighbouring pieces of the same kind (a cut that did not need to be)
        merged_p = []
        for pc in pieces:
            if merged_p and merged_p[-1][2] == pc[2]:
                prev = merged_p[-1]
                merged_p[-1] = (prev[0], pc[1], pc[2], prev[3] + pc[3][1:])
            else: merged_p.append(pc)
        pieces = merged_p
        uids = [r['uid']] + [next_uid + n for n in range(len(pieces) - 1)]
        next_uid += len(pieces) - 1
        for n, (s0, s1, kind, pts) in enumerate(pieces):
            r2 = dict(r); r2['uid'] = uids[n]; r2['pts'] = pts
            r2['a'] = list(r['a']) if n == 0 else new_key()
            r2['b'] = list(r['b']) if n == len(pieces) - 1 else None
            r2['bridge'] = kind in ('viaduct', 'river', 'osm'); r2['tunnel'] = kind == 'tunnel'
            r2['structure'] = kind or ''
            out.append(r2)
        for n in range(len(pieces) - 1):                      # the end key of piece n is the start key of piece n+1
            out[-len(pieces) + n]['b'] = list(out[-len(pieces) + n + 1]['a'])
        remap_last[r['uid']] = uids[-1]
        for n, (s0, s1, kind, pts) in enumerate(pieces):
            if kind:
                stats[kind] += 1; km[kind] += (s1 - s0) / 1000.0
    # junction arms: the road's end now belongs to its last piece
    for j in juncs:
        j['arms'] = [[remap_last.get(u, u), sd] if sd == 1 else [u, sd] for u, sd in j['arms']]
    data['roads'] = out
    json.dump(data, open(os.path.join(GEN, 'kumaon_roads.json'), 'w'))
    print('%d roads -> %d pieces. structures: %s, length %s km; %d OSM bridge / tunnel flags dropped (no real clearance) (%.0f s)' % (
        len(roads), len(out), dict(stats), {k: round(v, 1) for k, v in km.items()}, unflagged, time.time() - t0))


if __name__ == '__main__':
    main()
