"""Step 2c of the Kumaon map build: junctions, crossings, heights, overlaps.

Squeezed 1:19, OSM junction clusters (slip roads, short links, dual-carriageway ends, a village's street grid) collapse into a few
metres and the road ribbons pile up on each other. This step turns the raw network into one that can be built and driven:
  1. crossings: two roads that cross without sharing a node (bridge / underpass in reality, distortion at 1:19) are split at the
     crossing and become a real junction,
  2. junction nodes (3+ roads, or a width change between two roads) are clustered with a merge distance that follows the road
     width, then clusters whose pads would overlap are merged, so no two pads ever overlap,
  3. a pad holds at most MAX_ARMS arms and arms must be far enough apart in angle that the roads do not overlap just outside the
     pad; the lowest-priority roads (class, then length) give way and are dropped,
  4. every road is trimmed back to the edge of the pad it touches (the pad mesh paves the middle); roads inside a pad vanish,
  5. heights: every pad / joint gets one height, solved over the whole network so that every road can reach its neighbours within its
     class's design grade (lower classes adapt to higher ones), then each road's profile is fitted again with those end heights,
  6. a second overlap pass drops roads that still lie on top of a higher-priority road (class, then length) outside the pads.
Reads Data/Generated/kumaon_roads_raw.json (network.py + route_roads.py), writes kumaon_roads.json (carve.py, the mesh generator
and the validator read that). Usage: python -I finalize_roads.py
"""
import collections, json, math, os, sys, time
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', 'roads'))
import geo
from roadspec import CLASSES
from build_roads import Terrain, resample
import netutil
import padgeom
import islands
import clearance
import bridge_gaps
import tjoin

OUT = geo.GEN
GRADE = {c: s['grade'] for c, s in CLASSES.items()}
MERGE_BASE_M = 4.0
MERGE_PER_WIDTH = 1.0          # merge distance = base + this x the widest road at the node (3 m lane -> 7 m, 7 m trunk -> 11 m)
MERGE_MAX_M = 18.0
PAD_CAP_M = 14.0               # pad radius never exceeds half the widest road + this
MAX_ARMS = int(os.environ.get('HTS_MAX_ARMS', '6'))                   # a junction with more arms than this was a 50 m slab fanned from one point (11 arms in the Terai towns)
Z_MERGE_BASE = 2.5            # two nodes join one pad only when their heights agree: this plus Z_MERGE_SLOPE x the distance (stacked hairpin legs are close in plan, 40 m apart in height)
Z_MERGE_SLOPE = 0.2
SPREAD_CAP_M = float(os.environ.get('HTS_SPREAD_CAP', '10.0'))           # member nodes of one pad lie within this of its centre (merging chains along a road made 300 m pads)
MERGE_RADIUS_CAP_M = float(os.environ.get('HTS_MERGE_CAP', '12.0'))     # a merged pad never grows beyond this radius
MERGE_GAP_M = float(os.environ.get('HTS_MERGE_GAP', '1.5'))            # pads whose discs come closer than this merge (the sliver of road between them would be trimmed away and cut the network)
DUP_SHARE = 0.7               # an arm whose road lies this much inside another arm's corridor is a duplicate (dual carriageway piece) and gives way
ARM_OVERLAP = 0.5            # two arms conflict when their footprints overlap by more than this share at the pad edge (a Y junction legitimately overlaps a little)
MAX_NODE_SHIFT_M = {0: 8.0, 1: 10.0, 2: 12.0, 3: 12.0, 4: 12.0}    # a junction never moves further than this from the natural ground height
WIDTH_STEP_M = 0.4             # two roads of different width meet in a transition pad
MIN_STUB_M = 6.0               # a road shorter than this with a loose end is a stub, not a road (a bulb would be bigger than the road)
STUB_CHAIN = os.environ.get('HTS_STUB_CHAIN', '1') == '1'     # a stub is judged by the whole chain of pieces that hangs on its loose end (0: piece by piece, the old behaviour)
MIN_STUB_MAIN_M = 30.0         # ... and a national / state / district road piece with a loose end shorter than this is a spur: a highway does not end after 12 m
STEEP_RAMP_MAX = 0.30          # a main road whose ends need more grade than its class allows keeps a ramp up to this steep; beyond it the link is dropped
DEAD_LANE_MAX_M = 80.0         # a lane or track branch that runs this short a way from a junction and stops in the open is removed (1 350 dead ends in build 29)
STEEP_RAMP_MAIN = 0.45         # ... national / state / district roads up to this steep, whatever their length: a dropped piece is a highway that ends (69 of them in build 29)
EARTHWORK_MAX_M = 15.0         # minor roads (class 3+) needing more cut or fill than this are dropped
OVERLAP_DROP_M = 4.0           # pass 2 drops a road that overlaps a higher-priority one over at least this length (or 12 % of its own)
FAKE_KEY0 = -1.0e4
DEBUG_PT = tuple(float(v) for v in os.environ['HTS_DEBUG_PT'].split(',')) if os.environ.get('HTS_DEBUG_PT') else None
TRACE_UIDS = {int(v) for v in os.environ['HTS_TRACE_UIDS'].split(',')} if os.environ.get('HTS_TRACE_UIDS') else set()
WINDOW = tuple(float(v) for v in os.environ['HTS_WINDOW'].split(',')) if os.environ.get('HTS_WINDOW') else None       # cx, cy, r (game m): debug run on the roads of one spot (10 s), outputs get the suffix _win
OUT_SUFFIX = '_win' if WINDOW else ''


def _trace(out, label):
    """Debug (env HTS_TRACE_UIDS=4189,2095): after each stage print which of these road uids are still alive; (env HTS_DEBUG_PT=x,y): the highway pieces within 70 m of the spot with their ends.
    Together with HTS_WINDOW=cx,cy,r this answers 'why does this highway end here?' in seconds instead of a 12 minute run."""
    if TRACE_UIDS:
        alive = sorted(r['uid'] for r in out if r['uid'] in TRACE_UIDS)
        print('  [trace] %-34s alive: %s' % (label, alive), flush=True)
    if DEBUG_PT:
        rows = []
        for r in out:
            if r['cls'] > 2: continue
            p = r['pts']
            if min(math.hypot(q[0] - DEBUG_PT[0], q[1] - DEBUG_PT[1]) for q in p) < float(os.environ.get('HTS_DEBUG_R', '70')):
                rows.append((r.get('uid', -1), round(seg_len(p)), tuple(round(v) for v in p[0][:2]), tuple(round(v) for v in p[-1][:2]), r['cls']))
        print('  [trace] %-26s %s' % (label, sorted(rows, key=lambda t: t[2])), flush=True)


def seg_len(p):
    return float(np.hypot(*np.diff(np.asarray(p)[:, :2], axis=0).T).sum())


class LossBook(collections.defaultdict):
    """stage -> class -> roads lost, and (note) the main-road pieces (class 0-2) with their ends, written to kumaon_roads_lost.json: why does this highway end?"""
    def __init__(self):
        super().__init__(collections.Counter)
        self.lost = []

    def note(self, stage, r):
        if r['cls'] > 2 or len(r['pts']) < 2: return
        p = r['pts']
        self.lost.append(dict(stage=stage, cls=int(r['cls']), uid=int(r.get('uid', -1)), ref=r.get('ref') or '', len=round(seg_len(p), 1),
                              a=[round(float(v), 1) for v in p[0][:3]], b=[round(float(v), 1) for v in p[-1][:3]]))


def _note(loss, stage, r):
    f = getattr(loss, 'note', None)
    if f is not None: f(stage, r)


LOOP_FIRST = os.environ.get('HTS_LOOP_FIRST', '1') == '1'
PAD_LOOP_MAX_M = 25.0               # a road whose two ends are both arms of ONE pad and which is shorter than this is a loop of a few metres: it paves a stub that sticks out of the junction
PAD_LOOP_MAIN_MAX_M = 8.0


def drop_pad_loops(out, junctions, loss):
    """Drops the short roads that start and end at the same pad (a 2 m loop road of the data: both its arms lie in one junction, the mesh gets a blunt stub). Returns the surviving roads."""
    side_pad = {}
    for ji, j in enumerate(junctions):
        for u, sd in j['arms']:
            side_pad[(u, sd)] = ji
    keep = []; n = 0
    for r in out:
        a = side_pad.get((r['uid'], 0)); b_ = side_pad.get((r['uid'], 1))
        lim = PAD_LOOP_MAIN_MAX_M if r['cls'] <= 2 else PAD_LOOP_MAX_M
        if a is not None and a == b_ and seg_len(r['pts']) < lim:
            loss['loop at one pad'][r['cls']] += 1; n += 1; _note(loss, 'loop at one pad', r)
        else:
            keep.append(r)
    print(f'{n} short loop roads (both ends at one pad) dropped', flush=True)
    return keep


def dangling_m(r, loose_side, deg, by_end, by_uid, arms):
    """Length of the chain of road pieces that hangs on a loose end: the piece and, through the nodes where exactly two pieces meet (no pad), the pieces behind it. A highway that the data cuts into 3 m pieces
    at every driveway is one road of 600 m, not 200 stubs of 3 m: the cascade of drop_stubs ate such chains piece by piece (the NH3 between Manali and the Atal Tunnel, the NH5 above Shimla: 3,254 main-road
    pieces of Himachal)."""
    total = seg_len(r['pts']); cur = r; side = 1 - loose_side; seen = {r['uid']}
    for _ in range(100000):
        key = tuple(cur['a'] if side == 0 else cur['b'])
        ends = by_end[key]
        if deg[key] != 2 or len(ends) != 2 or any(e in arms for e in ends): break
        nxt = [e for e in ends if e[0] != cur['uid']]
        if len(nxt) != 1 or nxt[0][0] in seen: break
        cur = by_uid[nxt[0][0]]; seen.add(cur['uid']); total += seg_len(cur['pts']); side = 1 - nxt[0][1]
    return total


def drop_stubs(out, junctions, loss):
    """Drops the road pieces that became stubs because their neighbour was dropped later in the same loop (the first stub test saw the neighbour still alive):
    a piece shorter than MIN_STUB_M (MIN_STUB_MAIN_M on class 0-2) with a loose end (an end shared with no other road and not an arm of a pad that still has two arms).
    Repeats until nothing changes (removing a stub can expose the next one). Returns the surviving roads."""
    n_dropped = 0
    while True:
        alive = {r['uid'] for r in out}
        arms = set()
        for j in junctions:
            a_ = [x for x in j['arms'] if x[0] in alive]
            if len(a_) >= 2: arms |= {(x[0], x[1]) for x in a_}
        deg = collections.Counter()
        by_end = collections.defaultdict(list)
        for r in out:
            deg[tuple(r['a'])] += 1; deg[tuple(r['b'])] += 1
            by_end[tuple(r['a'])].append((r['uid'], 0)); by_end[tuple(r['b'])].append((r['uid'], 1))
        by_uid = {r['uid']: r for r in out}
        keep = []
        for r in out:
            lim = MIN_STUB_MAIN_M if r['cls'] <= 2 else MIN_STUB_M
            ls0 = deg[tuple(r['a'])] == 1 and (r['uid'], 0) not in arms
            ls1 = deg[tuple(r['b'])] == 1 and (r['uid'], 1) not in arms
            loose = ls0 or ls1
            if loose and seg_len(r['pts']) < lim and (not STUB_CHAIN or dangling_m(r, 0 if ls0 else 1, deg, by_end, by_uid, arms) < lim):
                loss['stub (cascade)'][r['cls']] += 1; n_dropped += 1; _note(loss, 'stub (cascade)', r)
            else:
                keep.append(r)
        if len(keep) == len(out): break
        out = keep
    print(f'{n_dropped} stubs dropped after their neighbour was dropped', flush=True)
    return out


DENSE_M = 600.0              # road metres in one 100 x 100 m cell above which the lowest-class lanes are thinned: at 1:19 a town centre is a meshwork of
                             # lanes 3-5 m apart, with giant junction slabs (cells of 1900 m in the Terai; the hills never exceed 400 m)


def thin_dense(roads, loss):
    """Drops village / district lanes (class 3+) in over-dense cells, worst class first, until the cell is within DENSE_M. Returns the kept roads."""
    T = 100.0
    per_road = []                                                  # road -> {cell: metres}
    dens = collections.Counter()
    for r in roads:
        p = np.asarray(r['pts'], np.float64)
        d = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(p[:, :2], axis=0).T))])
        t = np.arange(0.0, d[-1] + 1e-6, 5.0)
        q = np.stack([np.interp(t, d, p[:, 0]), np.interp(t, d, p[:, 1])], 1)
        cm = collections.Counter((int(x // T), int(y // T)) for x, y in q)
        cm = {c: 5.0 * n for c, n in cm.items()}
        per_road.append(cm)
        for c, m in cm.items(): dens[c] += m
    members = collections.defaultdict(list)
    for ri, cm in enumerate(per_road):
        if roads[ri]['cls'] < 3: continue
        for c in cm: members[c].append(ri)
    drop = set()
    for c, m in sorted(dens.items(), key=lambda kv: -kv[1]):
        if dens[c] <= DENSE_M: break
        elig = sorted([ri for ri in members[c] if ri not in drop], key=lambda ri: (-roads[ri]['cls'], -per_road[ri][c] / max(sum(per_road[ri].values()), 1.0)))
        for ri in elig:
            if dens[c] <= DENSE_M: break
            drop.add(ri); loss['dense town centre'][roads[ri]['cls']] += 1
            for c2, m2 in per_road[ri].items(): dens[c2] -= m2
    print(f'{len(drop)} lanes thinned out of cells with more than {DENSE_M:.0f} m of road ({sum(seg_len(roads[i]["pts"]) for i in drop) / 1000:.1f} km)', flush=True)
    return [r for i, r in enumerate(roads) if i not in drop]


SIDE_SPACING_M = {0: float(os.environ.get('HTS_SIDE_NH', '32')), 1: float(os.environ.get('HTS_SIDE_SH', '28')), 2: float(os.environ.get('HTS_SIDE_MDR', '24'))}
                             # along a national / state / district road the lanes (class 3+) that join it keep at least this distance apart: the data of a town has a
                             # lane, a sidewalk or a service road every 1-2 m along its highway, every one of them a junction, and the pads of all of them swallowed the highway
                             # (the NH109 through Haldwani, 742 m in the data, was gone: 189 pieces 'inside a pad', 69 stub cascade, 58 islands)


def thin_side_roads(roads, loss):
    """Lanes (class 3+) that join a main road (class 0-2) closer than SIDE_SPACING_M to a junction that is already there are dropped, the more important first (the class of the lane, then the
    class of the main road). A junction between two main roads is never dropped and keeps its neighbours away. Returns the kept roads."""
    ends = collections.defaultdict(list)
    for ri, r in enumerate(roads):
        ends[tuple(r['a'])].append((ri, 0)); ends[tuple(r['b'])].append((ri, 1))
    protect, cand = [], []
    for k, lst in ends.items():
        if len(lst) < 3: continue
        cls = [roads[ri]['cls'] for ri, _ in lst]
        host = min(cls)
        if host > 2: continue
        side = [(ri, sd) for ri, sd in lst if roads[ri]['cls'] > host]
        if not side: continue
        ri0, sd0 = lst[0]
        p = roads[ri0]['pts'][0 if sd0 == 0 else -1]
        minor = [(ri, sd) for ri, sd in side if roads[ri]['cls'] >= 3]
        if len(minor) < len(side) or not minor:
            protect.append((p[0], p[1], host))                    # a main road meets another main road here (or nothing minor): it stays and blocks its neighbourhood
        else:
            cand.append((host, min(roads[ri]['cls'] for ri, _ in minor), p[0], p[1], minor))
    grid = collections.defaultdict(list)
    G = 40.0
    def blocked(x, y, host):
        sp = SIDE_SPACING_M[host]
        for di in (-1, 0, 1):
            for dj in (-1, 0, 1):
                for ax, ay, ah in grid.get((int(x // G) + di, int(y // G) + dj), ()):
                    if math.hypot(ax - x, ay - y) < max(sp, SIDE_SPACING_M[ah]): return True
        return False
    for x, y, h in protect: grid[(int(x // G), int(y // G))].append((x, y, h))
    drop = set()
    cand.sort(key=lambda t: (t[0], t[1]))
    for host, sc, x, y, minor in cand:
        if blocked(x, y, host):
            for ri, _ in minor: drop.add(ri)
        else:
            grid[(int(x // G), int(y // G))].append((x, y, host))
    for ri in drop: loss['side road spacing'][roads[ri]['cls']] += 1
    print(f'{len(drop)} lanes dropped where they joined a main road closer than {SIDE_SPACING_M[0]:.0f} / {SIDE_SPACING_M[1]:.0f} / {SIDE_SPACING_M[2]:.0f} m (NH / SH / MDR) to another junction ({sum(seg_len(roads[i]["pts"]) for i in drop) / 1000:.1f} km)', flush=True)
    return [r for i, r in enumerate(roads) if i not in drop]


MICRO_STUB_M = float(os.environ.get('HTS_MICRO_STUB', '4.0'))
                             # a road piece this short with a loose end is the remnant of a carriageway pair / a footway tie (the merge of the two carriageways of a divided highway leaves a 0.4 m
                             # stub at EVERY vertex of the merged centre line: 74 of them within 28 m of the NH109 in Haldwani): every stub made a junction node of three arms, a pad of 14 m,
                             # and the pads of the chain swallowed the highway. They go before the nodes are collected.


def drop_micro_stubs(roads, loss):
    """Drops pieces shorter than MICRO_STUB_M that end in the open (an end shared with no other road), repeated until none is left. Returns the kept roads."""
    n_total = 0
    for it in range(6):
        deg = collections.Counter()
        for r in roads:
            deg[tuple(r['a'])] += 1; deg[tuple(r['b'])] += 1
        keep = []; n = 0
        for r in roads:
            if (deg[tuple(r['a'])] == 1 or deg[tuple(r['b'])] == 1) and seg_len(r['pts']) < MICRO_STUB_M:
                loss['micro stub'][r['cls']] += 1; n += 1
            else:
                keep.append(r)
        n_total += n
        roads = keep
        if not n: break
    print(f'{n_total} micro stubs (under {MICRO_STUB_M:.0f} m, loose end) dropped before the junction nodes are collected', flush=True)
    return roads


RMIN = {0: 9.0, 1: 8.0, 2: 7.0, 3: 7.0, 4: 6.0, 5: 6.0}      # tightest centre-line radius we ask of a road (m); the sweep folds over below ~half its width


def limit_curvature(q, rmin, iters=60):
    """Pulls kinks out of a polyline (ends stay): points whose 3-point radius is below rmin move halfway to the midpoint of their
    neighbours, repeated until none is left. Squeezing 1:19 leaves right-angle corners and 2-3 m wiggles that a 7 m road cannot follow."""
    q = np.array(q, np.float64)
    if len(q) < 3: return q
    for _ in range(iters):
        a, b, c = q[:-2, :2], q[1:-1, :2], q[2:, :2]
        ab, bc, ac = b - a, c - b, c - a
        cross = np.abs(ab[:, 0] * bc[:, 1] - ab[:, 1] * bc[:, 0])
        den = np.hypot(*ab.T) * np.hypot(*bc.T) * np.hypot(*ac.T)
        R = 1.0 / np.maximum(2.0 * cross / np.maximum(den, 1e-9), 1e-4)
        bad = R < rmin
        if not bad.any(): break
        mid = 0.5 * (q[:-2] + q[2:])
        inner = q[1:-1]
        inner[bad] = 0.5 * inner[bad] + 0.5 * mid[bad]
    return q


def fit_pinned(zt, ds, g, za, zb):
    """Road heights close to the terrain with slope <= g on every segment and the end heights pinned (None = free). `ds` are the real
    segment lengths. The terrain is smoothed over ~30 m first; each pin's reach cone bounds the result, then slope clamps repeat until
    they hold (build_roads.fit_profile does three passes and leaves violations when the ends are far apart in height)."""
    n = len(zt)
    z = np.asarray(zt, np.float64).copy()
    step = max(float(np.mean(ds)), 0.5)
    k = max(1, int(30.0 / step))
    if n > 2 * k + 1:
        z = np.convolve(np.pad(z, k, mode='edge'), np.ones(2 * k + 1) / (2 * k + 1), 'valid')
    s = np.concatenate([[0.0], np.cumsum(ds)])
    L = s[-1]
    lo = np.full(n, -np.inf); hi = np.full(n, np.inf)
    if za is not None:
        lo = np.maximum(lo, za - g * s); hi = np.minimum(hi, za + g * s); z[0] = za
    if zb is not None:
        lo = np.maximum(lo, zb - g * (L - s)); hi = np.minimum(hi, zb + g * (L - s)); z[-1] = zb
    hi = np.where(lo > hi, lo, hi)                               # infeasible pair of pins: keep the lower bound, the check reports it
    z = np.clip(z, lo, hi)
    dz = g * np.asarray(ds) * 0.995
    for _ in range(80):
        for i in range(1, n - 1): z[i] = min(max(z[i], z[i - 1] - dz[i - 1]), z[i - 1] + dz[i - 1])
        for i in range(n - 2, 0, -1): z[i] = min(max(z[i], z[i + 1] - dz[i]), z[i + 1] + dz[i])
        z = np.clip(z, lo, hi)
        if n < 2 or np.all(np.abs(np.diff(z)) <= dz * 1.002 + 1e-9): break
    return z



def key_components(roads, label, nodes_of=None, max_cls=9):
    """Connectivity report: roads are joined where they share a node key (or, with nodes_of, a node id); prints components and the share
    of the biggest by road count and km."""
    parent = {}
    def find(a):
        while parent.setdefault(a, a) != a: parent[a] = parent[parent[a]]; a = parent[a]
        return a
    ids = [i for i, r in enumerate(roads) if r['cls'] <= max_cls and (nodes_of is None or i in nodes_of)]
    for i in ids:
        for na in (nodes_of[i] if nodes_of else (('k', tuple(roads[i]['a'])), ('k', tuple(roads[i]['b'])))):
            ra, rb = find(('r', i)), find(na)
            if ra != rb: parent[rb] = ra
    comp = collections.defaultdict(float); cnt = collections.Counter()
    for i in ids:
        c = find(('r', i)); comp[c] += seg_len(roads[i]['pts']) / 1000.0; cnt[c] += 1
    sizes = sorted(comp.values(), reverse=True)
    tot = sum(sizes)
    print(f'  [connectivity] {label}: classes<={max_cls}: {len(ids)} roads, {tot:.0f} km, {len(sizes)} components, biggest {sizes[0] / max(tot, 1e-9) * 100:.0f} % ({sizes[0]:.0f} km), '
          f'{sum(1 for v in sizes if v < 1.0)} under 1 km', flush=True)



def run_along(p, q, tol):
    """Share (0..1) of polyline p's points that lie within tol of polyline q: ~1 means p is a duplicate of (runs on top of) q."""
    p = np.asarray(p, np.float64)[:, :2]; q = np.asarray(q, np.float64)[:, :2]
    if len(q) < 2 or len(p) == 0: return 0.0
    a, b = q[:-1], q[1:]
    ab = b - a
    L2 = np.maximum((ab * ab).sum(1), 1e-9)
    inside = 0
    for pt in p:
        t = np.clip(((pt[0] - a[:, 0]) * ab[:, 0] + (pt[1] - a[:, 1]) * ab[:, 1]) / L2, 0.0, 1.0)
        d = np.hypot(a[:, 0] + ab[:, 0] * t - pt[0], a[:, 1] + ab[:, 1] * t - pt[1])
        if d.min() <= tol: inside += 1
    return inside / len(p)



def smooth_joints(roads, trimmed, arm_of):
    """Two roads that meet end to end at a bend (no pad) were each smoothed alone with the end pinned, so the corner between them stayed
    sharp: at 1:19 a hairpin is a 150 degree corner at the joint, which no road can drive and no ribbon can follow. The two polylines are
    joined, the kinks pulled out of the whole (only the far ends stay), and split again at the joint. Returns the number smoothed."""
    at = collections.defaultdict(list)
    for ri, q in trimmed.items():
        for side in (0, 1):
            if (ri, side) in arm_of: continue
            at[tuple(roads[ri]['a' if side == 0 else 'b'])].append((ri, side))
    done = 0
    for key, lst in at.items():
        if len(lst) != 2 or lst[0][0] == lst[1][0]: continue
        (ra, sa), (rb, sb) = lst
        A = trimmed[ra]; B = trimmed[rb]
        if len(A) < 2 or len(B) < 2: continue
        Ao = A if sa == 1 else A[::-1]                         # A oriented so that it ends at the joint
        Bo = B if sb == 0 else B[::-1]                         # B oriented so that it starts at the joint
        ta = Ao[-1] - Ao[-2]; tb = Bo[1] - Bo[0]
        na_, nb_ = float(np.hypot(*ta)), float(np.hypot(*tb))
        if na_ < 1e-6 or nb_ < 1e-6: continue
        cosang = float(ta @ tb) / (na_ * nb_)
        if cosang > 0.87: continue                             # less than ~30 degrees: the joint squaring in the mesh generator handles it
        C = np.vstack([Ao, Bo[1:]])
        rmin = max(RMIN[roads[ra]['cls']], RMIN[roads[rb]['cls']])
        C2 = limit_curvature(C, rmin, iters=120)
        k = len(Ao) - 1
        Ao2 = C2[:k + 1]; Bo2 = C2[k:]
        trimmed[ra] = Ao2 if sa == 1 else Ao2[::-1]
        trimmed[rb] = Bo2 if sb == 0 else Bo2[::-1]
        done += 1
    return done



def clean_polyline(q, gap=1.5):
    """Drops points closer than `gap` to the previous kept one (healing and corner smoothing leave near-duplicates, which give a ribbon
    a zero-length tangent); the first and last point stay."""
    q = np.asarray(q, np.float64)
    if len(q) < 3: return q
    keep = [0]
    for i in range(1, len(q) - 1):
        if float(np.hypot(*(q[i, :2] - q[keep[-1], :2]))) >= gap: keep.append(i)
    if len(keep) >= 2 and float(np.hypot(*(q[-1, :2] - q[keep[-1], :2]))) < gap: keep.pop()
    keep.append(len(q) - 1)
    return q[keep]


def prio(r):
    return (r['cls'], -len(r['pts']))


# ------------------------------------------------------------------------------------------------ 1. crossings and free ends
SNAP_M = {0: 60.0, 1: 60.0, 2: 40.0, 3: 25.0, 4: 15.0, 5: 15.0}     # a free road end reaches for another road this far (game m) ...
SNAP_DZ_BASE = 1.5                                                   # a joined end may differ in height by this plus SNAP_DZ_SLOPE x the distance
SNAP_DZ_SLOPE = 0.25
SNAP_ANGLE = math.radians(75.0)                                      # ... when the target lies within this angle of the way the road was heading
SHORT_SNAP_M = 10.0                                                  # ... except that a gap this short is closed whatever the angle (a trunk road cut 5 m short
                                                                     # of its other half at a sharp bend stayed two roads with a 4.5 m step between them)
FREE_END_JOIN_M = 3.0                                                # a loose road end this close to a pad's disc belongs to the pad


def _cum(p):
    return np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(p[:, :2], axis=0).T))])


def _project_s(p, S, x, y):
    """Path distance along polyline p (cumulative S) of the point closest to (x, y)."""
    a, b = p[:-1, :2], p[1:, :2]
    ab = b - a
    L2 = np.maximum((ab * ab).sum(1), 1e-9)
    t = np.clip(((x - a[:, 0]) * ab[:, 0] + (y - a[:, 1]) * ab[:, 1]) / L2, 0.0, 1.0)
    q = a + ab * t[:, None]
    k = int(np.argmin(np.hypot(q[:, 0] - x, q[:, 1] - y)))
    return float(S[k] + t[k] * (S[k + 1] - S[k]))


def repair_network(roads):
    """Gives the network the junctions it lost on the way: (1) two roads that cross without sharing a node are cut at the crossing;
    (2) a road end that touches nothing reaches for the nearest road ahead of it (an end, or the side of a road, which is then cut
    there) and joins it. Roads dropped or cut by the overlap removal leave exactly such loose ends, and a truck must be able to
    drive from one end of a road to the other. Returns (roads, crossings, snapped by class)."""
    P = [np.asarray(r['pts'], np.float64) for r in roads]
    S = [_cum(p) for p in P]
    G = 32.0
    grid = collections.defaultdict(list)
    for ri, p in enumerate(P):
        for k in range(len(p) - 1):
            x0, x1 = sorted((p[k, 0], p[k + 1, 0])); y0, y1 = sorted((p[k, 1], p[k + 1, 1]))
            for gi in range(int(x0 // G), int(x1 // G) + 1):
                for gj in range(int(y0 // G), int(y1 // G) + 1):
                    grid[(gi, gj)].append((ri, k))
    deg = collections.Counter()
    for r in roads:
        deg[tuple(r['a'])] += 1; deg[tuple(r['b'])] += 1
    nkey = [0]
    def new_key():
        nkey[0] += 1
        return (-2.0e6 - nkey[0], 0.0)                              # key blocks: network.py cuts -1e6.., repair -2e6.., heal cuts -3e6.., joins -4e6..
    cuts = collections.defaultdict(list)                          # road -> [(x, y, key)]
    for (ri, si, rj, sj, x, y) in netutil.find_crossings(roads):
        if abs(float(np.interp(si, S[ri], P[ri][:, 2])) - float(np.interp(sj, S[rj], P[rj][:, 2]))) > 3.0:
            continue                                              # one road passes over / under the other: no junction
        key = new_key()
        cuts[ri].append((x, y, key)); cuts[rj].append((x, y, key))
    ncross = len(cuts) // 2 + len(cuts) % 2
    snapped = collections.Counter()
    ext = {}                                                      # (road, side) -> (key, x, y, z): the end moves / grows to this point
    free = [(ri, side) for ri, r in enumerate(roads) for side in (0, 1) if deg[tuple(r['a'] if side == 0 else r['b'])] == 1 and len(P[ri]) >= 2]
    free.sort(key=lambda t: roads[t[0]]['cls'])
    cosA = math.cos(SNAP_ANGLE)
    for ri, side in free:
        r = roads[ri]
        key0 = tuple(r['a'] if side == 0 else r['b'])
        if deg[key0] != 1:
            continue
        p = P[ri]
        end = p[0] if side == 0 else p[-1]
        nxt = p[min(3, len(p) - 1)] if side == 0 else p[max(len(p) - 4, 0)]
        u = end[:2] - nxt[:2]
        nu = float(np.hypot(*u))
        if nu < 1e-6:
            continue
        u = u / nu
        R = SNAP_M[r['cls']]
        best = None
        for di in range(-int(R // G) - 1, int(R // G) + 2):
            for dj in range(-int(R // G) - 1, int(R // G) + 2):
                for rj, k in grid.get((int(end[0] // G) + di, int(end[1] // G) + dj), ()):
                    if rj == ri: continue
                    a, b = P[rj][k], P[rj][k + 1]
                    ab = b[:2] - a[:2]
                    L2 = float(ab @ ab)
                    if L2 < 1e-9: continue
                    t = float(np.clip(((end[0] - a[0]) * ab[0] + (end[1] - a[1]) * ab[1]) / L2, 0.0, 1.0))
                    q = a[:2] + ab * t
                    v = q - end[:2]
                    d = float(np.hypot(*v))
                    if d > R: continue
                    if d > SHORT_SNAP_M and float(u @ v) / d < cosA: continue
                    zt_ = a[2] + t * (b[2] - a[2])
                    if abs(zt_ - end[2]) > SNAP_DZ_BASE + SNAP_DZ_SLOPE * d: continue      # stacked hairpins are close in plan but a cliff apart
                    score = d * (1.0 + 2.0 * max(0, roads[rj]['cls'] - r['cls']))       # a highway's end continues onto the highway ahead, not onto a lane beside it
                    if best is None or score < best[0]:
                        best = (score, d, rj, k, t, q, zt_)
        if best is None:
            continue
        _, d, rj, k, t, q, zq = best
        sj = float(S[rj][k] + t * (S[rj][k + 1] - S[rj][k]))
        Lj = float(S[rj][-1])
        if sj < 3.0:
            key = tuple(roads[rj]['a']); q = P[rj][0][:2]; zq = P[rj][0][2]
        elif Lj - sj < 3.0:
            key = tuple(roads[rj]['b']); q = P[rj][-1][:2]; zq = P[rj][-1][2]
        else:
            key = new_key()
            cuts[rj].append((float(q[0]), float(q[1]), key))
        ext[(ri, side)] = (key, float(q[0]), float(q[1]), float(zq), d)
        deg[key0] -= 1; deg[key] += 1
        snapped[r['cls']] += 1
    out = []
    for ri, r in enumerate(roads):
        r = dict(r)
        p = P[ri].copy()
        for side in (0, 1):
            e = ext.get((ri, side))
            if e is None: continue
            key, x, y, z, d = e
            row = np.array([[x, y, z]])
            if d < 0.8:
                if side == 0: p[0] = row[0]
                else: p[-1] = row[0]
            else:
                p = np.vstack([row, p]) if side == 0 else np.vstack([p, row])
            r['a' if side == 0 else 'b'] = list(key)
        r['pts'] = [[round(float(a), 2), round(float(b), 2), round(float(c), 2)] for a, b, c in p]
        if ri not in cuts:
            out.append(r); continue
        d = _cum(p)
        L = float(d[-1])
        cs = sorted((_project_s(p, d, x, y), x, y, key) for x, y, key in cuts[ri])
        keep = []
        for c in cs:                                           # a road is not cut twice within 5 m, nor within 3 m of its ends
            if c[0] < 3.0 or L - c[0] < 3.0: continue
            if not keep or c[0] - keep[-1][0] >= 5.0: keep.append(c)
        if not keep:
            out.append(r); continue
        bounds = [(0.0, tuple(r['a']))] + [(c[0], c[3]) for c in keep] + [(L, tuple(r['b']))]
        def at(s_): return [float(np.interp(s_, d, p[:, k])) for k in range(3)]
        for (s0, k0), (s1, k1) in zip(bounds[:-1], bounds[1:]):
            mid = np.flatnonzero((d > s0 + 0.5) & (d < s1 - 0.5))
            pts = [at(s0)] + [p[i].tolist() for i in mid] + [at(s1)]
            r2 = dict(r); r2['a'] = list(k0); r2['b'] = list(k1)
            r2['pts'] = [[round(a, 2), round(b, 2), round(c, 2)] for a, b, c in pts]
            out.append(r2)
    return out, ncross, snapped

# ------------------------------------------------------------------------------------------------ 4b. loose ends left by the pads
def trim_end(q, side, c, rad):
    """q without the run of points at its `side` end that lies inside the disc (c, rad)."""
    d = np.hypot(q[:, 0] - c[0], q[:, 1] - c[1])
    inside = d < rad - 0.5
    keep = np.ones(len(q), bool)
    for i in (range(len(q)) if side == 0 else range(len(q) - 1, -1, -1)):
        if inside[i]: keep[i] = False
        else: break
    return q[keep]


def heal_trimmed(roads, trimmed, clusters, arm_of, terrain):
    """After the pads were cut, roads were dropped and trimmed. Every road end that now touches nothing (no pad, no other road) reaches
    for what lies ahead of it: a pad (it becomes another arm, trimmed to the pad edge) or the side of another road (that road is cut
    there and a small three-way pad is made). A truck must be able to drive from one end of a road to the other.
    Mutates roads / trimmed / clusters / arm_of; returns the number of ends joined, by class."""
    G = 32.0
    cosA = math.cos(SNAP_ANGLE)
    keydeg = collections.Counter()
    for ri in trimmed:
        r = roads[ri]
        for side, k in ((0, 'a'), (1, 'b')):
            if (ri, side) not in arm_of: keydeg[tuple(r[k])] += 1
    pgrid = collections.defaultdict(list)
    for ci, cl in enumerate(clusters): pgrid[(int(cl.c[0] // G), int(cl.c[1] // G))].append(ci)
    def pad_near(x, y, extra):
        gi, gj = int(x // G), int(y // G)
        return [ci for di in (-1, 0, 1) for dj in (-1, 0, 1) for ci in pgrid.get((gi + di, gj + dj), ())
                if math.hypot(clusters[ci].c[0] - x, clusters[ci].c[1] - y) <= clusters[ci].r + extra]
    grid = collections.defaultdict(list)
    for ri, q in trimmed.items():
        for k in range(len(q) - 1):
            x0, x1 = sorted((q[k, 0], q[k + 1, 0])); y0, y1 = sorted((q[k, 1], q[k + 1, 1]))
            for gi in range(int(x0 // G), int(x1 // G) + 1):
                for gj in range(int(y0 // G), int(y1 // G) + 1):
                    grid[(gi, gj)].append((ri, k))
    free = []
    for ri, q in trimmed.items():
        for side in (0, 1):
            if (ri, side) in arm_of: continue
            if keydeg[tuple(roads[ri]['a' if side == 0 else 'b'])] >= 2: continue
            e = q[0] if side == 0 else q[-1]
            if pad_near(e[0], e[1], 8.0): continue
            free.append((ri, side))
    free.sort(key=lambda t: roads[t[0]]['cls'])
    Zpts = {}
    def road_z(ri, x, y):
        """The road's own design height nearest (x, y): roads on different levels are close in plan but must never be joined."""
        a = Zpts.get(ri)
        if a is None: a = Zpts[ri] = np.asarray(roads[ri]['pts'], np.float64)
        k = int(np.argmin(np.hypot(a[:, 0] - x, a[:, 1] - y)))
        return float(a[k, 2])
    def ang_ok(cosv, d):
        return d <= 3.0 or cosv >= (-1.0 if d <= 12.0 else (math.cos(math.radians(110.0)) if d <= 30.0 else cosA))
    free_pos = {}
    for ri, side in free:
        qf = trimmed[ri]
        ef = qf[0] if side == 0 else qf[-1]
        nf = qf[min(3, len(qf) - 1)] if side == 0 else qf[max(len(qf) - 4, 0)]
        uf = ef - nf; nuf = float(np.hypot(*uf))
        if nuf > 1e-6: free_pos[(ri, side)] = (ef, uf / nuf)
    fgrid = collections.defaultdict(list)
    for key_, (ef, uf) in free_pos.items(): fgrid[(int(ef[0] // G), int(ef[1] // G))].append(key_)
    joins = []
    used_ends = set()
    pad_snaps = []; side_snaps = collections.defaultdict(list)       # road -> [(s, x, y, free road, side)]
    S = {ri: _cum(q) for ri, q in trimmed.items()}
    taken = collections.defaultdict(list)                            # road -> s already used by a snap
    healed = collections.Counter()
    sources = set(); targets = set()
    for ri, side in free:
        r = roads[ri]
        if ri in targets or (ri, side) in used_ends or (ri, side) not in free_pos: continue
        q = trimmed[ri]
        e, u = free_pos[(ri, side)]
        R = SNAP_M[r['cls']]
        ze = float(roads[ri]['pts'][0 if side == 0 else -1][2])
        best = None
        # another loose end ahead: the two roads meet half way
        for di in range(-int(R // G) - 1, int(R // G) + 2):
            for dj in range(-int(R // G) - 1, int(R // G) + 2):
                for key_ in fgrid.get((int(e[0] // G) + di, int(e[1] // G) + dj), ()):
                    rj, sj_ = key_
                    if rj == ri or key_ in used_ends or rj in sources or rj in targets: continue
                    ef, uf = free_pos[key_]
                    v = ef - e; d = float(np.hypot(*v))
                    if d > R or d < 1e-6: continue
                    if not ang_ok(float(u @ v) / d, d) or not ang_ok(float(uf @ (-v)) / d, d): continue
                    if abs(float(roads[rj]['pts'][0 if sj_ == 0 else -1][2]) - ze) > SNAP_DZ_BASE + SNAP_DZ_SLOPE * d: continue
                    score = d * 0.7
                    if best is None or score < best[0]: best = (score, 'end', key_, 0.0, 0.5 * (e + ef), d)
        for di in range(-int(R // G) - 1, int(R // G) + 2):
            for dj in range(-int(R // G) - 1, int(R // G) + 2):
                for rj, k in grid.get((int(e[0] // G) + di, int(e[1] // G) + dj), ()):
                    if rj == ri or rj not in trimmed or rj in sources: continue
                    a, b = trimmed[rj][k], trimmed[rj][k + 1]
                    ab = b - a; L2 = float(ab @ ab)
                    if L2 < 1e-9: continue
                    t = float(np.clip(((e[0] - a[0]) * ab[0] + (e[1] - a[1]) * ab[1]) / L2, 0.0, 1.0))
                    qq = a + ab * t
                    v = qq - e; d = float(np.hypot(*v))
                    if d > R or not ang_ok(float(u @ v) / max(d, 1e-9), d): continue
                    sj = float(S[rj][k] + t * (S[rj][k + 1] - S[rj][k]))
                    Lj = float(S[rj][-1])
                    if Lj < 9.0: continue
                    sj = min(max(sj, 4.0), Lj - 4.0)             # never right at an end: a cut needs room on both sides
                    kk = int(np.searchsorted(S[rj], sj, side='right') - 1); kk = min(max(kk, 0), len(S[rj]) - 2)
                    tt = (sj - S[rj][kk]) / max(S[rj][kk + 1] - S[rj][kk], 1e-9)
                    qq = trimmed[rj][kk] + (trimmed[rj][kk + 1] - trimmed[rj][kk]) * tt
                    d = float(np.hypot(*(qq - e)))
                    if d > R or abs(road_z(rj, qq[0], qq[1]) - ze) > SNAP_DZ_BASE + SNAP_DZ_SLOPE * d: continue
                    if any(abs(sj - s0) < 8.0 for s0 in taken[rj]): continue
                    score = d * (1.0 + 2.0 * max(0, roads[rj]['cls'] - r['cls']))       # a highway's end continues onto the highway ahead, not onto a lane beside it
                    if best is None or score < best[0]: best = (score, 'side', rj, sj, qq, d)
        gi, gj = int(e[0] // G), int(e[1] // G)
        for ci in pad_near(e[0], e[1], R + 1.0):
            cl = clusters[ci]
            if len(cl.arms) >= MAX_ARMS + 2: continue
            v = cl.c[:2] - e; D = float(np.hypot(*v))
            if not ang_ok(float(u @ v) / max(D, 1e-9), D): continue
            if abs((cl.z0 if cl.z0 is not None else float(cl.c[2])) - ze) > SNAP_DZ_BASE + SNAP_DZ_SLOPE * D: continue
            score = max(D - cl.r, 0.0) * 0.8
            if best is None or score < best[0]: best = (score, 'pad', ci, 0.0, cl.c[:2], D)
        if best is None: continue
        _, kind, tgt, sj, qq, d = best
        if kind == 'end':
            joins.append(((ri, side), tgt, qq)); used_ends.add((ri, side)); used_ends.add(tgt); sources.add(ri); sources.add(tgt[0])
            healed[r['cls']] += 1
            continue
        if kind == 'pad':
            pad_snaps.append((ri, side, tgt))
        else:
            taken[tgt].append(sj); targets.add(tgt)
            side_snaps[tgt].append((sj, float(qq[0]), float(qq[1]), ri, side))
        sources.add(ri)
        healed[r['cls']] += 1
    # --- two loose ends: both roads are carried to the middle point and share a key
    for (ra, sa), (rb, sb), m in joins:
        for rr_, ss_ in ((ra, sa), (rb, sb)):
            q = trimmed[rr_]
            trimmed[rr_] = np.vstack([m[None, :], q]) if ss_ == 0 else np.vstack([q, m[None, :]])
        jk = [-4.0e6 - ra * 3.0 - sa, 0.0]
        roads[ra]['a' if sa == 0 else 'b'] = jk; roads[rb]['a' if sb == 0 else 'b'] = list(jk)
    # --- pads: the road end walks to the pad edge and becomes an arm
    for ri, side, ci in pad_snaps:
        cl = clusters[ci]
        q = trimmed[ri]
        e = q[0] if side == 0 else q[-1]
        v = cl.c[:2] - e; D = float(np.hypot(*v))
        stop = e + v / max(D, 1e-9) * max(D - cl.r, 0.0)
        q2 = np.vstack([stop[None, :], q]) if side == 0 else np.vstack([q, stop[None, :]])
        trimmed[ri] = q2
        cl.arms.append((ri, side)); arm_of[(ri, side)] = ci
    # --- road sides: cut the target road, new three-way pad
    for rj, lst in side_snaps.items():
        q = trimmed[rj]
        S_j = _cum(q)
        lst.sort()
        pieces = []                                              # (polyline, arm-end info)
        cuts = [0.0] + [t[0] for t in lst] + [float(S_j[-1])]
        new_ids = []
        for n in range(len(cuts) - 1):
            s0, s1 = cuts[n], cuts[n + 1]
            mid = np.flatnonzero((S_j > s0 + 0.01) & (S_j < s1 - 0.01))
            a_pt = np.array([np.interp(s0, S_j, q[:, 0]), np.interp(s0, S_j, q[:, 1])])
            b_pt = np.array([np.interp(s1, S_j, q[:, 0]), np.interp(s1, S_j, q[:, 1])])
            pieces.append(np.vstack([a_pt[None, :], q[mid], b_pt[None, :]]))
        base = roads[rj]
        old_arm = {side: arm_of.pop((rj, side), None) for side in (0, 1)}
        copies = [dict(base) for _ in pieces]
        idxs = [rj] + [len(roads) + n for n in range(len(pieces) - 1)]
        roads[rj] = copies[0]
        for n in range(1, len(pieces)): roads.append(copies[n])
        for n, pi in enumerate(idxs):
            xy = pieces[n]
            trimmed[pi] = xy
            zz = terrain.sample(xy[:, 0], xy[:, 1])
            roads[pi]['pts'] = [[float(x), float(y), float(z)] for x, y, z in zip(xy[:, 0], xy[:, 1], zz)]
            roads[pi]['a'] = list(base['a']) if n == 0 else [-3.0e6 - pi * 2.0, 0.0]
            roads[pi]['b'] = list(base['b']) if n == len(idxs) - 1 else [-3.0e6 - pi * 2.0 - 1.0, 0.0]
        if old_arm[0] is not None:
            ci = old_arm[0]; clusters[ci].arms = [(idxs[0], 0) if t == (rj, 0) else t for t in clusters[ci].arms]; arm_of[(idxs[0], 0)] = ci
        if old_arm[1] is not None:
            ci = old_arm[1]; clusters[ci].arms = [(idxs[-1], 1) if t == (rj, 1) else t for t in clusters[ci].arms]; arm_of[(idxs[-1], 1)] = ci
        for n, (sj, qx, qy, ri, side) in enumerate(lst):
            c = np.array([qx, qy])
            wmax = max(roads[rj]['width'], roads[ri]['width'])
            rr = max(netutil.footprint_radius(roads[rj]), netutil.footprint_radius(roads[ri])) + 0.8
            cl = Cluster([]); cl.c = np.array([qx, qy, float(terrain.sample(qx, qy))]); cl.r = rr; cl.w = wmax; cl.z0 = float(cl.c[2])
            ci = len(clusters); clusters.append(cl)
            left, right = idxs[n], idxs[n + 1]
            cl.arms = [(left, 1), (right, 0), (ri, side)]
            for t in cl.arms: arm_of[t] = ci
            trimmed[left] = trim_end(trimmed[left], 1, c, rr)
            trimmed[right] = trim_end(trimmed[right], 0, c, rr)
            q_i = trimmed[ri]
            if len(q_i) == 0: continue
            q_i = np.vstack([c[None, :], q_i]) if side == 0 else np.vstack([q_i, c[None, :]])
            trimmed[ri] = trim_end(q_i, side, c, rr)
    for ri in [ri for ri, q in trimmed.items() if len(q) < 2]:
        for side in (0, 1):
            ci = arm_of.pop((ri, side), None)
            if ci is not None: clusters[ci].arms = [t for t in clusters[ci].arms if t != (ri, side)]
        del trimmed[ri]
    return healed


# ------------------------------------------------------------------------------------------------ 2-3. clusters and arms
class Cluster:
    def __init__(self, members):
        self.members = members
        self.arms = []                                         # accepted (road, side)
        self.c = None; self.r = 0.0; self.w = 0.0; self.z = 0.0; self.z0 = None


def main():
    t0 = time.time()
    data = json.load(open(os.path.join(OUT, 'kumaon_roads_raw.json')))
    roads = data['roads']
    if WINDOW:
        roads = [r for r in roads if any(math.hypot(q[0] - WINDOW[0], q[1] - WINDOW[1]) <= WINDOW[2] for q in r['pts'])]
        data['roads'] = roads
        print(f'window run: {len(roads)} roads within {WINDOW[2]:.0f} m of ({WINDOW[0]:.0f}, {WINDOW[1]:.0f})', flush=True)
    n0 = len(roads)
    key_components(roads, 'raw input', max_cls=2); key_components(roads, 'raw input', max_cls=4)
    thin_loss = collections.defaultdict(collections.Counter)
    roads = thin_dense(roads, thin_loss)
    # ---- gaps: two road ends that face each other across a short gap (a highway cut by the overlap removal, a dropped link) are joined by a connector BEFORE
    # the loose-end snapping, which would otherwise hook a main road's end onto the side of the nearest minor road and leave the highway cut in two
    roads, n_bridged = bridge_gaps.bridge(roads, GRADE, max_cls=3)
    print(f'{n_bridged} gaps between facing road ends closed with a connector', flush=True)
    roads, ncross, snapped = repair_network(roads)
    key_components(roads, 'after repair', max_cls=2); key_components(roads, 'after repair', max_cls=4)
    print(f'{ncross} crossings without a junction; {sum(snapped.values())} loose road ends joined to a road ahead ({dict(snapped)}); {n0} -> {len(roads)} road pieces ({time.time() - t0:.0f} s)', flush=True)
    if os.environ.get('HTS_MICRO_STUB', '4.0') != '0':
        roads = drop_micro_stubs(roads, thin_loss)
    if os.environ.get('HTS_SIDE_SPACING', '1') == '1':
        roads = thin_side_roads(roads, thin_loss)
    _trace(roads, 'after repair and side thinning')
    terrain = Terrain()

    ends = collections.defaultdict(list)
    for ri, r in enumerate(roads):
        ends[tuple(r['a'])].append((ri, 0)); ends[tuple(r['b'])].append((ri, 1))
    nodes = []
    for k, v in ends.items():
        if len(v) >= 3:
            nodes.append(k)
        elif len(v) == 2 and v[0][0] != v[1][0] and abs(roads[v[0][0]]['width'] - roads[v[1][0]]['width']) >= WIDTH_STEP_M:
            nodes.append(k)
    pos = {k: np.mean([roads[ri]['pts'][0 if side == 0 else -1][:3] for ri, side in ends[k]], axis=0) for k in nodes}
    wnode = {k: max(roads[ri]['width'] for ri, _ in ends[k]) for k in nodes}

    # greedy bounded clustering on a hash grid: a node joins a cluster only if it lies within its merge distance of that cluster's
    # centre (no chaining)
    order = sorted(nodes, key=lambda k: (-len(ends[k]), -wnode[k]))
    G = MERGE_MAX_M
    grid = collections.defaultdict(list)
    centres, members_of = [], []
    def gcell(c): return int(c[0] // G), int(c[1] // G)
    for k in order:
        px, py = pos[k][0], pos[k][1]
        gi, gj = int(px // G), int(py // G)
        reach = min(MERGE_MAX_M, MERGE_BASE_M + MERGE_PER_WIDTH * wnode[k])
        best, bd = -1, reach
        for di in (-1, 0, 1):
            for dj in (-1, 0, 1):
                for ci in grid.get((gi + di, gj + dj), ()):
                    d = math.hypot(px - centres[ci][0], py - centres[ci][1])
                    if d < bd and abs(pos[k][2] - centres[ci][2]) <= Z_MERGE_BASE + Z_MERGE_SLOPE * d:      # roads on different levels never share a pad
                        best, bd = ci, d
        if best < 0:
            centres.append(pos[k].copy()); members_of.append([k]); grid[(gi, gj)].append(len(centres) - 1)
        else:
            old = gcell(centres[best])
            members_of[best].append(k)
            centres[best] = np.mean([pos[m] for m in members_of[best]], axis=0)
            new = gcell(centres[best])
            if new != old:
                grid[old].remove(best); grid[new].append(best)

    def geom(members):
        P = np.array([pos[k] for k in members]); c = P.mean(axis=0)
        touching = [e for k in members for e in ends[k]]
        wmax = max(roads[ri]['width'] for ri, _ in touching)
        spread = float(np.max(np.hypot(P[:, 0] - c[0], P[:, 1] - c[1]))) if len(P) > 1 else 0.0
        return c, min(wmax * 0.5 + spread + 1.0, wmax * 0.5 + PAD_CAP_M), wmax
    # merge clusters whose pad discs overlap (repeat: merging grows the discs)
    for it in range(10):
        gm = [geom(m) for m in members_of]
        cg = collections.defaultdict(list)
        for i, (c, r, w) in enumerate(gm): cg[(int(c[0] // 64), int(c[1] // 64))].append(i)
        parent = list(range(len(members_of)))
        def find(a):
            while parent[a] != a: parent[a] = parent[parent[a]]; a = parent[a]
            return a
        gmem = {i: list(m) for i, m in enumerate(members_of)}
        merged = 0
        for i, (c, r, w) in enumerate(gm):
            for di in (-1, 0, 1):
                for dj in (-1, 0, 1):
                    for j in cg.get((int(c[0] // 64) + di, int(c[1] // 64) + dj), ()):
                        if j <= i: continue
                        if math.hypot(c[0] - gm[j][0][0], c[1] - gm[j][0][1]) < r + gm[j][1] + MERGE_GAP_M and abs(c[2] - gm[j][0][2]) <= Z_MERGE_BASE + Z_MERGE_SLOPE * math.hypot(c[0] - gm[j][0][0], c[1] - gm[j][0][1]):
                            a, b = find(i), find(j)
                            if a == b: continue
                            mem = gmem[a] + gmem[b]
                            Pm = np.array([pos[k] for k in mem]); cm = Pm.mean(axis=0)
                            if float(np.max(np.hypot(Pm[:, 0] - cm[0], Pm[:, 1] - cm[1]))) > SPREAD_CAP_M:
                                continue                                # a chain of pads along a road must not become one giant pad
                            parent[b] = a; gmem[a] = mem; merged += 1
        if not merged: break
        groups = collections.defaultdict(list)
        for i, m in enumerate(members_of): groups[find(i)].extend(m)
        members_of = list(groups.values())
    clusters = []
    for m in members_of:
        cl = Cluster(m); cl.c, cl.r, cl.w = geom(m); cl.z0 = float(cl.c[2])
        clusters.append(cl)
    print(f'{len(nodes)} junction nodes -> {len(clusters)} pads, none overlapping ({time.time() - t0:.0f} s)', flush=True)

    # ---- loose ends inside a pad: a road end of degree 1 is its own node and never a pad seed. Left alone it kept the height its own profile gave
    # it while the pad's height was solved for the roads that ARE arms, which put the end metres above or below the pad: a road deck hanging in
    # the air or buried (1355 such ends sat in pads on the full map, 163 of them off by more than 0.3 m, 27 by more than 3 m)
    cgrid = collections.defaultdict(list)
    for ci_, cl_ in enumerate(clusters): cgrid[(int(cl_.c[0] // 32), int(cl_.c[1] // 32))].append(ci_)
    node_set = set(nodes)
    n_free_joined = 0
    for k, lst in ends.items():
        if DEBUG_PT:
            for ri_x, sd_x in lst:
                ex_ = roads[ri_x]['pts'][0 if sd_x == 0 else -1]
                if math.hypot(ex_[0] - DEBUG_PT[0], ex_[1] - DEBUG_PT[1]) < 6.0:
                    print('  END KEY %s: %d roads %s, in nodes: %s' % (str(k)[:40], len(lst), [(a_, b_) for a_, b_ in lst], k in node_set))
        if k in node_set or len(lst) != 1: continue
        ri_, side_ = lst[0]
        e_ = np.asarray(roads[ri_]['pts'][0 if side_ == 0 else -1][:3], np.float64)
        best_, bd_ = None, None
        for di in (-1, 0, 1):
            for dj in (-1, 0, 1):
                for ci_ in cgrid.get((int(e_[0] // 32) + di, int(e_[1] // 32) + dj), ()):
                    cl_ = clusters[ci_]
                    d_ = math.hypot(e_[0] - cl_.c[0], e_[1] - cl_.c[1])
                    if d_ <= cl_.r + FREE_END_JOIN_M and abs(e_[2] - cl_.c[2]) <= Z_MERGE_BASE + Z_MERGE_SLOPE * d_ and (bd_ is None or d_ < bd_):
                        best_, bd_ = cl_, d_
        if DEBUG_PT and math.hypot(e_[0] - DEBUG_PT[0], e_[1] - DEBUG_PT[1]) < 6.0:
            print('  FREE END road %d side %d at (%.1f, %.1f, z %.2f): %s' % (ri_, side_, e_[0], e_[1], e_[2], 'joins cluster at (%.1f, %.1f) z %.2f r %.1f' % (best_.c[0], best_.c[1], best_.c[2], best_.r) if best_ is not None else 'no cluster within reach'))
        if best_ is not None:
            pos[k] = e_; wnode[k] = roads[ri_]['width']; best_.members.append(k); n_free_joined += 1
    print(f'{n_free_joined} loose road ends inside a pad joined to it', flush=True)
    # ... and the far end of a short link that lies inside a pad: the link is dropped later ("the pad replaces it"), which used to orphan the road
    # on its other side (its end node has degree 2, so it was no pad seed): that road then hung 1-2 m from the pad at the height of its own profile,
    # metres off the pad's (a national highway cut in two with a 4.5 m step at Baleshwar)
    n_link_joined = 0
    for cl_ in clusters:
        grew = True
        while grew:
            grew = False
            for k in list(cl_.members):
                for ri_, side_ in ends[k]:
                    k2 = tuple(roads[ri_]['b'] if side_ == 0 else roads[ri_]['a'])
                    if k2 in cl_.members or k2 in node_set: continue
                    e2 = roads[ri_]['pts'][-1 if side_ == 0 else 0]
                    d2 = math.hypot(e2[0] - cl_.c[0], e2[1] - cl_.c[1])
                    if d2 <= cl_.r + FREE_END_JOIN_M and abs(e2[2] - cl_.c[2]) <= Z_MERGE_BASE + Z_MERGE_SLOPE * d2:
                        pos[k2] = np.asarray(e2[:3], np.float64); wnode[k2] = roads[ri_]['width']; cl_.members.append(k2); n_link_joined += 1; grew = True
    print(f'{n_link_joined} nodes behind short links inside a pad joined to it', flush=True)

    # ---- arms: direction of every road leaving a pad; too many / too close arms: the lower-priority roads give way
    dropped = set()
    def arm_angle(ri, side, cl):
        """Direction (angle) in which a road leaves a pad, measured where it clears the pad by 5 m; a road shorter than that is measured
        at its far end. None = the road lies inside the pad (nothing sticks out beyond its edge): the pad replaces it."""
        p = np.asarray(roads[ri]['pts'], np.float64)[:, :2]
        if side == 1: p = p[::-1]
        d = np.hypot(p[:, 0] - cl.c[0], p[:, 1] - cl.c[1])
        out = np.flatnonzero(d >= cl.r + 5.0)
        if len(out):
            v = p[out[0]] - cl.c[:2]
        else:
            k = int(np.argmax(d))
            if d[k] <= cl.r + 0.5: return None
            v = p[k] - cl.c[:2]
        return math.atan2(v[1], v[0])
    n_pruned = 0; n_inside = 0
    rej = collections.Counter()                                 # why an arm was rejected, by class: 'cap' = more than MAX_ARMS accepted already, 'dup' = lies on top of an accepted arm
    drop_why = {}
    inside_of = collections.defaultdict(list)
    loss = LossBook()                                           # stage -> class -> roads lost (and the main-road pieces themselves)
    for cl in sorted(clusters, key=lambda c: -sum(len(ends[k]) for k in c.members)):
        cand = []
        members_set = set(cl.members)
        for k in cl.members:
            for ri, side in ends[k]:
                if ri in dropped: continue
                if LOOP_FIRST:
                    # a short piece with BOTH ends at this pad is a loop (a 2 m tie between two vertices of the pad): it lay at the same angle as the real continuation of the road, won the
                    # arm race (more points first) and was dropped as a loop later, which cut the road at the pad (1,015 main-road pieces on the full map were the only link of their ends)
                    r_loop = roads[ri]
                    if tuple(r_loop['a']) in members_set and tuple(r_loop['b']) in members_set and tuple(r_loop['a']) != tuple(r_loop['b']) and seg_len(r_loop['pts']) < (PAD_LOOP_MAIN_MAX_M if r_loop['cls'] <= 2 else PAD_LOOP_MAX_M):
                        dropped.add(ri); n_inside += 1; loss['inside a pad'][r_loop['cls']] += 1; loss.note('inside a pad', r_loop); inside_of[id(cl)].append(ri); drop_why[ri] = 'loop'
                        continue
                a = arm_angle(ri, side, cl)
                if a is None:                                   # a link that lies inside the pad: the pad replaces it ...
                    dropped.add(ri); n_inside += 1; loss['inside a pad'][roads[ri]['cls']] += 1; loss.note('inside a pad', roads[ri]); inside_of[id(cl)].append(ri); drop_why[ri] = 'inside'
                else: cand.append((prio(roads[ri]), ri, side, a))
        cand.sort(key=lambda t: t[0])
        rho = cl.r + 5.0
        acc = []
        for _, ri, side, a in cand:
            r = roads[ri]
            fp = netutil.footprint_radius(r)
            ok = len(acc) < MAX_ARMS
            why = 'cap' if not ok else 'dup'
            if ok:
                for _, rj, sj, aj in acc:
                    if rj == ri: continue                       # both ends of one road may touch the same pad
                    gap = ARM_OVERLAP * (fp + netutil.footprint_radius(roads[rj])) + 0.3
                    dth = abs(math.atan2(math.sin(a - aj), math.cos(a - aj)))
                    if dth < 2.0 * math.asin(min(1.0, gap / (2.0 * rho))):
                        # a fork that parts company further out keeps its place; only a road that lies on top of the winner is a duplicate
                        if run_along(roads[ri]['pts'], roads[rj]['pts'], 0.8 * (fp + netutil.footprint_radius(roads[rj]))) >= DUP_SHARE:
                            ok = False; break
            if ok: acc.append((None, ri, side, a))
            else:
                dropped.add(ri); n_pruned += 1; loss['crowded pad'][r['cls']] += 1; loss.note('crowded pad', r); rej[(why, r['cls'])] += 1; drop_why[ri] = 'crowded-' + why
        cl.arms = [(ri, side) for _, ri, side, _ in acc]
        if DEBUG_PT and math.hypot(cl.c[0] - DEBUG_PT[0], cl.c[1] - DEBUG_PT[1]) < 40:
            print('  cluster at (%.0f, %.0f) r %.1f members %d: %d candidates, %d accepted' % (cl.c[0], cl.c[1], cl.r, len(cl.members), len(cand), len(acc)))
            for pr, ri, side, a in cand:
                print('     road %5d cls %d side %d len %3d pts angle %6.1f %s' % (ri, roads[ri]['cls'], side, len(roads[ri]['pts']), math.degrees(a), 'ACCEPTED' if any(x[1] == ri and x[2] == side for x in acc) else 'rejected'))
    all_clusters = clusters
    clusters = [cl for cl in clusters if len([1 for ri, _ in cl.arms if ri not in dropped]) >= 2]
    for cl in clusters:
        cl.arms = [(ri, side) for ri, side in cl.arms if ri not in dropped]
        ws = [roads[ri]['width'] for ri, _ in cl.arms]
        if len(cl.arms) == 2 and abs(ws[0] - ws[1]) < WIDTH_STEP_M and len({ri for ri, _ in cl.arms}) == 2:
            cl.arms = []                                        # an ordinary joint, no pad
    clusters = [cl for cl in clusters if cl.arms]
    # ... but a link inside a pad that is NOT built (too few arms, or an ordinary joint) must stay: it is what joined the roads on either side
    kept_ids = {id(cl) for cl in clusters}
    needed = {ri for cid, lst in inside_of.items() if cid in kept_ids for ri in lst}
    restored = 0
    for cid, lst in inside_of.items():
        if cid in kept_ids: continue
        for ri in lst:
            if ri not in needed and ri in dropped:
                dropped.discard(ri); restored += 1
    if restored: print(f'{restored} links inside pads that were not built are kept')
    print(f'{n_inside} links inside pads and {n_pruned} roads that gave way at crowded pads; {len(clusters)} pads kept ({time.time() - t0:.0f} s)', flush=True)
    print('  arms rejected (reason, class): ' + ', '.join('%s %d: %d' % (k[0], k[1], v) for k, v in sorted(rej.items())), flush=True)

    # ---- trim every road at the pad edge
    arm_of = {}                                                 # (road, side) -> cluster index
    for ci, cl in enumerate(clusters):
        for ri, side in cl.arms: arm_of[(ri, side)] = ci
    alive_ = {ri: [('c', arm_of[(ri, sd)]) if (ri, sd) in arm_of else ('k', tuple(roads[ri]['a' if sd == 0 else 'b'])) for sd in (0, 1)] for ri in range(len(roads)) if ri not in dropped}
    key_components(roads, 'after arm pruning (before trim)', alive_, 2); key_components(roads, 'after arm pruning (before trim)', alive_, 4)
    _trace([r for ri_, r in enumerate(roads) if ri_ not in dropped], 'after arm pruning')
    if os.environ.get('HTS_DEBUG_BRIDGES') == '1':
        # which dropped main-road pieces were the only link between their two ends (the ends lie in different components of what is kept)?
        parent = {}
        def find_(a):
            while parent.setdefault(a, a) != a: parent[a] = parent[parent[a]]; a = parent[a]
            return a
        for i_, nodes_ in alive_.items():
            if roads[i_]['cls'] > 2: continue
            for na in nodes_:
                ra, rb = find_(('r', i_)), find_(na)
                if ra != rb: parent[rb] = ra
        node_cl = {}
        for ci_, cl_ in enumerate(clusters):
            for k_ in cl_.members: node_cl[k_] = ('c', ci_)
        cas = collections.Counter(); ex = collections.defaultdict(list)
        for ri_, why_ in drop_why.items():
            r_ = roads[ri_]
            if r_['cls'] > 2: continue
            na = node_cl.get(tuple(r_['a']), ('k', tuple(r_['a']))); nb = node_cl.get(tuple(r_['b']), ('k', tuple(r_['b'])))
            if find_(na) != find_(nb):
                cas[(why_, r_['cls'])] += 1
                if len(ex[why_]) < 12: ex[why_].append((r_['cls'], r_.get('ref', ''), round(seg_len(r_['pts']), 1), tuple(round(v) for v in r_['pts'][0][:2]), tuple(round(v) for v in r_['pts'][-1][:2])))
        print('  [bridges] dropped main pieces that were the only link between their ends: ' + ', '.join('%s cls %d: %d' % (k[0], k[1], v) for k, v in sorted(cas.items())), flush=True)
        for why_, lst in ex.items():
            for e_ in lst: print('     [bridge example] %s: cls %d %-8s len %5.1f  %s -> %s' % ((why_,) + e_), flush=True)
    if os.environ.get('HTS_STOP_AFTER_ARMS') == '1': raise SystemExit('stopped after the arm pruning (experiment)')
    # which dropped roads (class 3+) mattered: a road whose two ends were in different components before it was dropped
    trimmed = {}
    swallowed = 0
    swallowed_ris = []
    merge_pairs = []
    for ri, r in enumerate(roads):
        if ri in dropped: continue
        p = np.asarray(r['pts'], np.float64)
        keep = np.ones(len(p), bool)
        for side in (0, 1):
            ci = arm_of.get((ri, side))
            if ci is None: continue
            cl = clusters[ci]
            d = np.hypot(p[:, 0] - cl.c[0], p[:, 1] - cl.c[1])
            inside = d < cl.r - 0.5
            idx = range(len(p)) if side == 0 else range(len(p) - 1, -1, -1)
            for i in idx:
                if inside[i]: keep[i] = False
                else: break
        q = p[keep]
        if len(q) < 2:
            swallowed += 1; swallowed_ris.append(ri); loss['trimmed away'][r['cls']] += 1; loss.note('trimmed away', r)
            ca, cb = arm_of.get((ri, 0)), arm_of.get((ri, 1))
            if ca is not None and cb is not None and ca != cb: merge_pairs.append((ri, ca, cb))     # two pads with nothing between them: one pad
            continue
        xy, _ = resample(limit_curvature(q, RMIN[r['cls']])[:, :2], 4.0)       # the limiter bunches points up: even them out again
        trimmed[ri] = xy
    keep_full = set()
    if merge_pairs:
        par = list(range(len(clusters)))
        def fnd(a):
            while par[a] != a: par[a] = par[par[a]]; a = par[a]
            return a
        circ = {ci: (np.array(cl.c[:2], float), float(cl.r)) for ci, cl in enumerate(clusters)}      # enclosing circle per merged group
        for ri_, a_, b_ in merge_pairs:
            ra_, rb_ = fnd(a_), fnd(b_)
            if ra_ == rb_: continue
            (c1, r1), (c2, r2) = circ[ra_], circ[rb_]
            dd = float(np.hypot(*(c2 - c1)))
            rn = 0.5 * (dd + r1 + r2)
            if rn > MERGE_RADIUS_CAP_M:
                keep_full.add(ri_); continue                        # too big a pad: the road stays as a short link instead
            cn = c1 + (c2 - c1) * ((rn - r1) / max(dd, 1e-9)) if dd > 1e-9 else c1
            par[rb_] = ra_; circ[ra_] = (cn, rn)
        groups = collections.defaultdict(list)
        for ci in range(len(clusters)): groups[fnd(ci)].append(ci)
        for root, members in groups.items():
            if len(members) < 2: continue
            cs = [clusters[m] for m in members]
            cn, rn = circ[root]
            big = clusters[root]
            big.arms = [t for c in cs for t in c.arms]
            z_ = np.mean([c.c[2] for c in cs]) if len(cs[0].c) > 2 else 0.0
            big.c = np.array([cn[0], cn[1], z_]); big.r = rn
            big.w = max(c.w for c in cs); big.members = [k for c in cs for k in c.members]
            if big.z0 is None: big.z0 = float(z_)
            for m in members:
                if m != root: clusters[m].arms = []
            for t in big.arms: arm_of[t] = root
        merged_n = sum(len(m) - 1 for m in groups.values())
        print(f'{merged_n} pads merged because the road between them was trimmed away; {len(keep_full)} such roads kept as short links')
        for ri_ in keep_full:                                       # keep the link between two pads that cannot merge
            r_ = roads[ri_]; p_ = np.asarray(r_['pts'], np.float64)
            xy_, _ = resample(p_[:, :2], 4.0)
            trimmed[ri_] = xy_
    print(f'{swallowed} short links swallowed by pads; {len(trimmed)} roads kept ({time.time() - t0:.0f} s)', flush=True)
    if os.environ.get('HTS_DEBUG_BRIDGES') == '1':
        # roads swallowed by the trim that were the only link between their two ends
        nodes_after = {ri: [('c', arm_of[(ri, sd)]) if (ri, sd) in arm_of else ('k', tuple(roads[ri]['a' if sd == 0 else 'b'])) for sd in (0, 1)] for ri in trimmed}
        parent_t = {}
        def find_t(a):
            while parent_t.setdefault(a, a) != a: parent_t[a] = parent_t[parent_t[a]]; a = parent_t[a]
            return a
        for i_, nodes_ in nodes_after.items():
            if roads[i_]['cls'] > 2: continue
            for na in nodes_:
                ra, rb = find_t(('r', i_)), find_t(na)
                if ra != rb: parent_t[rb] = ra
        cas_t = collections.Counter(); ex_t = []
        for ri_ in swallowed_ris:
            r_ = roads[ri_]
            if r_['cls'] > 2: continue
            na = ('c', arm_of[(ri_, 0)]) if (ri_, 0) in arm_of else ('k', tuple(r_['a'])); nb = ('c', arm_of[(ri_, 1)]) if (ri_, 1) in arm_of else ('k', tuple(r_['b']))
            if find_t(na) != find_t(nb):
                kind = ('arm-arm' if na[0] == 'c' and nb[0] == 'c' else 'arm-node' if na[0] == 'c' or nb[0] == 'c' else 'node-node')
                cas_t[(kind, r_['cls'])] += 1
                if len(ex_t) < 14: ex_t.append((kind, r_['cls'], r_.get('ref', ''), round(seg_len(r_['pts']), 1), tuple(round(v) for v in r_['pts'][0][:2]), tuple(round(v) for v in r_['pts'][-1][:2])))
        print('  [bridges] swallowed by the trim, the only link of their ends: ' + ', '.join('%s cls %d: %d' % (k[0], k[1], v) for k, v in sorted(cas_t.items())), flush=True)
        for e_ in ex_t: print('     [trim example] %s: cls %d %-8s len %5.1f  %s -> %s' % e_, flush=True)
        if os.environ.get('HTS_STOP_AFTER_TRIM') == '1': raise SystemExit('stopped after the trim (experiment)')
    key_components(roads, 'after pads/trim (before heal)', {ri: [('c', arm_of[(ri, sd)]) if (ri, sd) in arm_of else ('k', tuple(roads[ri]['a' if sd == 0 else 'b'])) for sd in (0, 1)] for ri in trimmed}, 2)
    key_components(roads, 'after pads/trim (before heal)', {ri: [('c', arm_of[(ri, sd)]) if (ri, sd) in arm_of else ('k', tuple(roads[ri]['a' if sd == 0 else 'b'])) for sd in (0, 1)] for ri in trimmed}, 4)
    healed = heal_trimmed(roads, trimmed, clusters, arm_of, terrain)
    n_smooth = smooth_joints(roads, trimmed, arm_of)
    print(f'{n_smooth} sharp corners between two roads smoothed across the joint')
    for ri in list(trimmed): trimmed[ri] = clean_polyline(trimmed[ri])
    # sanity: every arm of a pad must end near that pad
    far_arms = 0
    for ci, cl in enumerate(clusters):
        for ri_, sd_ in cl.arms:
            q_ = trimmed.get(ri_)
            if q_ is None or len(q_) == 0: continue
            e_ = q_[0] if sd_ == 0 else q_[-1]
            if math.hypot(e_[0] - cl.c[0], e_[1] - cl.c[1]) > cl.r + 40.0:
                far_arms += 1
                if far_arms <= 4: print('  FAR ARM: pad %d at (%.0f, %.0f) r %.1f members %d arms %d; road %d side %d ends at (%.0f, %.0f); road cls %d keys %s %s; arm_of says %s' % (ci, cl.c[0], cl.c[1], cl.r, len(cl.members), len(cl.arms), ri_, sd_, e_[0], e_[1], roads[ri_]['cls'], roads[ri_]['a'], roads[ri_]['b'], arm_of.get((ri_, sd_))))
    print(f'  far arms after heal: {far_arms}')
    key_components(roads, 'after heal', {ri: [('c', arm_of[(ri, sd)]) if (ri, sd) in arm_of else ('k', tuple(roads[ri]['a' if sd == 0 else 'b'])) for sd in (0, 1)] for ri in trimmed}, 2)
    key_components(roads, 'after heal', {ri: [('c', arm_of[(ri, sd)]) if (ri, sd) in arm_of else ('k', tuple(roads[ri]['a' if sd == 0 else 'b'])) for sd in (0, 1)] for ri in trimmed}, 4)
    print(f'{sum(healed.values())} loose ends left by the pads joined to a pad or a road ({dict(sorted(healed.items()))}); {len(clusters)} pads, {len(trimmed)} roads ({time.time() - t0:.0f} s)', flush=True)

    # ---- heights: one z per pad / joint, solved over the network so every road can reach its neighbours within its grade
    node_of = {}                                                # (road, side) -> node id
    nz, nrank = {}, {}
    for ci, cl in enumerate(clusters):
        zs = [pos[k][2] for k in cl.members] or [cl.z0]
        nz[('c', ci)] = float(np.mean(zs)); nrank[('c', ci)] = 9
    for ri, q in trimmed.items():
        r = roads[ri]
        for side, key in ((0, tuple(r['a'])), (1, tuple(r['b']))):
            nid = ('c', arm_of[(ri, side)]) if (ri, side) in arm_of else ('k', key)
            node_of[(ri, side)] = nid
            if nid[0] == 'k':
                nz.setdefault(nid, [])
                nz[nid].append(r['pts'][0 if side == 0 else -1][2])
            nrank[nid] = min(nrank.get(nid, 9), r['cls'])
    for nid, v in list(nz.items()):
        if isinstance(v, list): nz[nid] = float(np.mean(v))
    deg = collections.Counter(nid for nid in node_of.values())
    if DEBUG_PT:
        for ri, q in trimmed.items():
            for sd in (0, 1):
                e_ = q[0] if sd == 0 else q[-1]
                if math.hypot(e_[0] - DEBUG_PT[0], e_[1] - DEBUG_PT[1]) < 8.0:
                    nid_ = node_of[(ri, sd)]
                    print('  NODE ri %d (uid %d) cls %d side %d at (%.1f, %.1f): node %s z %.2f (arm_of %s, node degree %d, cluster arms %s)' % (
                        ri, ri, roads[ri]['cls'], sd, e_[0], e_[1], nid_, nz[nid_], arm_of.get((ri, sd)), deg[nid_], clusters[nid_[1]].arms if nid_[0] == 'c' else '-'))
    rl = {ri: seg_len(q) for ri, q in trimmed.items()}
    by_node = collections.defaultdict(list)
    for (ri_, sd_), nid_ in node_of.items(): by_node[nid_].append((ri_, sd_))

    def dangling_chain_m(ri, loose_side):
        """The same as dangling_m for the trimmed roads (nodes: ('k', key) = a plain node, ('c', n) = a pad)."""
        total = rl[ri]; cur = ri; side = 1 - loose_side; seen = {ri}
        for _ in range(100000):
            n = node_of[(cur, side)]
            ends = by_node[n]
            if n[0] != 'k' or deg[n] != 2 or len(ends) != 2: break
            nxt = [e for e in ends if e[0] != cur]
            if len(nxt) != 1 or nxt[0][0] in seen or nxt[0][0] not in rl: break
            cur = nxt[0][0]; seen.add(cur); total += rl[cur]; side = 1 - nxt[0][1]
        return total
    z0 = dict(nz)
    for sweep in range(300):
        worst = 0.0
        for ri in trimmed:
            na, nb = node_of[(ri, 0)], node_of[(ri, 1)]
            if na == nb: continue
            lim = GRADE[roads[ri]['cls']] * 0.97 * max(rl[ri], 1.0)
            dz = nz[nb] - nz[na]
            ex = abs(dz) - lim
            if ex <= 1e-3: continue
            worst = max(worst, ex)
            sgn = 1.0 if dz > 0 else -1.0
            ra, rb = nrank[na], nrank[nb]
            if ra < rb: nz[nb] -= sgn * ex                      # the major road keeps its height, the minor one adapts
            elif rb < ra: nz[na] += sgn * ex
            else: nz[na] += sgn * ex * 0.5; nz[nb] -= sgn * ex * 0.5
            for nid in (na, nb):                                # but never far from the ground it stands on
                lim_ = MAX_NODE_SHIFT_M[min(nrank[nid], 4)]
                nz[nid] = min(max(nz[nid], z0[nid] - lim_), z0[nid] + lim_)
        if worst < 0.01: break
    moved = np.array([abs(nz[k] - z0[k]) for k in nz])
    print(f'height solve: {sweep + 1} sweeps, {len(nz)} nodes, moved > 0.5 m: {(moved > 0.5).sum()}, max {moved.max():.1f} m ({time.time() - t0:.0f} s)', flush=True)

    # ---- profiles again with the solved end heights
    out = []
    steep = 0
    too_deep = 0
    steep_ramps = 0
    for ri, q in trimmed.items():
        r = dict(roads[ri]); r['uid'] = int(ri)
        na, nb = node_of[(ri, 0)], node_of[(ri, 1)]
        free_a = deg[na] < 2 and na[0] == 'k'; free_b = deg[nb] < 2 and nb[0] == 'k'
        za = None if free_a else nz[na]; zb = None if free_b else nz[nb]
        dsq = np.maximum(np.hypot(*np.diff(q[:, :2], axis=0).T), 0.3)
        zt = terrain.sample(q[:, 0], q[:, 1])
        g_use = GRADE[r['cls']]
        if za is not None and zb is not None:
            need = abs(zb - za) / max(float(dsq.sum()), 1.0)
            if need > g_use * 1.10:
                # the two ends cannot be reached within the class's grade: they are on different levels (stacked hairpin legs, a link between a
                # bridge and the ground below). Short links and minor roads go; a long trunk / state road keeps a steeper ramp.
                if r['cls'] >= 3 or need > STEEP_RAMP_MAIN or (r['cls'] > 2 and float(dsq.sum()) < 40.0) or (r['cls'] > 2 and need > STEEP_RAMP_MAX):
                    loss['levels do not meet'][r['cls']] += 1; loss.note('levels do not meet', r); continue
                g_use = need * 1.05
                steep_ramps += 1
        if r.get('bridge') or r.get('tunnel'):
            a_, b_ = (za if za is not None else zt[0]), (zb if zb is not None else zt[-1])
            zr = np.linspace(a_, b_, len(q))
        else:
            zr = fit_pinned(zt, dsq, g_use, za, zb)
        diff = zr - zt
        sl = np.abs(np.diff(zr)) / dsq if len(zr) > 1 else np.zeros(1)
        if sl.max() > GRADE[r['cls']] * 1.10: steep += 1
        r['pts'] = [[round(float(x), 2), round(float(y), 2), round(float(z), 2)] for x, y, z in zip(q[:, 0], q[:, 1], zr)]
        r['max_cut'] = round(float(-diff.min()), 2); r['max_fill'] = round(float(diff.max()), 2)
        r.pop('routed', None); r.pop('needs_switchbacks', None)
        if seg_len(r['pts']) < (MIN_STUB_MAIN_M if r['cls'] <= 2 else MIN_STUB_M) and (deg[na] < 2 or deg[nb] < 2) and (not STUB_CHAIN or dangling_chain_m(ri, 0 if deg[na] < 2 else 1) < (MIN_STUB_MAIN_M if r['cls'] <= 2 else MIN_STUB_M)):
            loss['stub under %.0f m' % (MIN_STUB_MAIN_M if r['cls'] <= 2 else MIN_STUB_M)][r['cls']] += 1; loss.note('stub under %.0f m' % (MIN_STUB_MAIN_M if r['cls'] <= 2 else MIN_STUB_M), r); continue
        if r['cls'] >= 3 and max(r['max_cut'], r['max_fill']) > EARTHWORK_MAX_M:
            too_deep += 1; loss['earthwork'][r['cls']] += 1; continue                              # a village lane is not worth a 15 m cutting
        out.append(r)
    cut = np.array([r['max_cut'] for r in out]); fill = np.array([r['max_fill'] for r in out])
    print(f'{too_deep} minor roads dropped for needing more than {EARTHWORK_MAX_M:.0f} m of cut or fill; {steep_ramps} long main roads keep a steeper ramp')
    print(f'{len(out)} profiles refitted: grade still > 10 % over the limit on {steep}; cut p95 {np.percentile(cut, 95):.1f} max {cut.max():.1f}, '
          f'fill p95 {np.percentile(fill, 95):.1f} max {fill.max():.1f} ({time.time() - t0:.0f} s)', flush=True)

    junctions = []
    for ci, cl in enumerate(clusters):
        if len(cl.arms) < 2: continue
        junctions.append(dict(x=round(float(cl.c[0]), 2), y=round(float(cl.c[1]), 2), z=round(nz[('c', ci)], 2), r=round(cl.r, 2),
                              n=len(cl.arms), w=round(cl.w, 2), cls=int(min(roads[ri]['cls'] for ri, _ in cl.arms)),
                              arms=[[int(ri), int(side)] for ri, side in cl.arms]))

    # ---- level clearance: a road whose flat shelf overlaps the shelf of a road at another level (and the ground cannot climb the difference in the room
    # between them) gives way: its end is trimmed back, or the minor road dropped. Without this the later carve stamp buried / undercut it (a lane stopping
    # 8 m from a highway and 4.5 m above it lost half its width to the highway's shelf and hung in the air)
    _trace(out, 'before clearance')
    out, clr_left = clearance.apply(out, junctions, loss)
    _trace(out, 'after clearance')

    # ---- pass 2: nothing lies on top of a higher-priority road outside the pads
    pad_arr_ = np.array([[j_['x'], j_['y'], j_['r']] for j_ in junctions], np.float64) if junctions else np.zeros((0, 3))
    n_stack_kept = 0
    for it in range(5):
        pairs, cells = netutil.conflicts(out, junctions)
        kill = set()
        for (a, b), c in pairs.items():
            la = prio(out[a]) > prio(out[b]) or (prio(out[a]) == prio(out[b]) and a > b)
            loser, win = (a, b) if la else (b, a)
            if loser in kill or win in kill: continue
            lr = out[loser]
            ov = c * 4.0 / (2.0 * netutil.footprint_radius(lr))
            if ov >= max(OVERLAP_DROP_M, 0.06 * seg_len(lr['pts'])):
                if lr['cls'] <= 2 and netutil.stack_overlap(out[a], out[b], pad_arr_):             # two highway legs on top of each other at different heights: structures.py makes the upper a deck, neither is dropped
                    n_stack_kept += 1; continue
                kill.add(loser)
        print(f'overlap pass {it + 1}: {cells} conflict cells, {len(pairs)} pairs, {len(kill)} roads dropped, {n_stack_kept} stacks of highway legs spared ({time.time() - t0:.0f} s)', flush=True)
        if not kill: break
        for i in kill: loss['overlap pass'][out[i]['cls']] += 1; loss.note('overlap pass', out[i])
        out = [r for i, r in enumerate(out) if i not in kill]

    _trace(out, 'after overlap passes')
    out = drop_stubs(out, junctions, loss)
    _trace(out, 'after stubs 1')

    # ---- late gaps: the stages above (pad trimming, clearance, overlap, stubs) can leave two road ends facing each other across a gap that was not there
    # at the start. Close them now, before the islands are judged. Arms of pads are not loose ends. The dead branches removed below can open new ones: the
    # same repair runs once more after them (the NH66 ends of build 29 faced each other 17 m apart at one height, an island of their own cut off after the first repair).
    def late_repair(out, junctions, label):
        alive_u_ = {r_['uid'] for r_ in out}
        arm_set_ = set()
        for j_ in junctions:                                       # only pads that still have two surviving arms count: the other arms are loose ends now
            arms_ = [a_ for a_ in j_['arms'] if a_[0] in alive_u_]
            if len(arms_) >= 2: arm_set_ |= {(a_[0], a_[1]) for a_ in arms_}
        out, n_late = bridge_gaps.bridge(out, GRADE, max_cls=3, skip=arm_set_, uid_base=max(r_['uid'] for r_ in out) + 1, main_any=True, regrade=True)
        out, n_short = bridge_gaps.short_links(out, GRADE, max_cls=3, skip=arm_set_, uid_base=max(r_['uid'] for r_ in out) + 1, regrade=True)
        out, n_pad = bridge_gaps.join_to_pads(out, junctions, GRADE, max_cls=3, skip=arm_set_, uid_base=max(r_['uid'] for r_ in out) + 1, regrade=True)
        print(f'{label}: {n_late} late gaps closed with a connector, {n_short} short links, {n_pad} loose ends joined to a pad as a new arm', flush=True)
        # T-joins: a loose end that stops a few metres short of the side of another road becomes a junction (the road is cut in two there, a pad with three arms)
        n_t = 0
        for _pass in range(2):
            alive_t_ = {r_['uid'] for r_ in out}
            skip_t_ = set()
            for j_ in junctions:
                arms_t_ = [a_ for a_ in j_['arms'] if a_[0] in alive_t_]
                if len(arms_t_) >= 2: skip_t_ |= {(a_[0], a_[1]) for a_ in arms_t_}
            out, junctions, n_ = tjoin.t_joins(out, junctions, GRADE, skip=skip_t_, uid_base=max(r_['uid'] for r_ in out) + 1)
            n_t += n_
            if not n_: break
        out, n_ext = tjoin.extend_arms(out, junctions)
        print(f'{label}: {n_t} loose ends joined to the side of a road with a new junction, {n_ext} pad arms that stopped short of their pad carried on to its edge', flush=True)
        return out, junctions, n_late + n_short + n_pad + n_t + n_ext

    out, junctions, _n1 = late_repair(out, junctions, 'late repair 1')
    _trace(out, 'after late repair 1')
    n_br = 0
    for _it in range(3):
        out, nb_ = tjoin.drop_dead_branches(out, junctions)
        n_br += nb_
        if not nb_: break
    print(f'{n_br} short dead-end highway branches (under 170 m, ending in the open) removed back to their junction', flush=True)
    _trace(out, 'after dead highway branches')
    n_dl = 0
    for _it in range(3):                                                       # the same for lanes and tracks: a short branch that stops in a field leads nowhere (the producer: "roads which don't go anywhere")
        out, nb_ = tjoin.drop_dead_branches(out, junctions, max_len=DEAD_LANE_MAX_M, max_cls=4)
        n_dl += nb_
        if not nb_: break
    print(f'{n_dl} short dead-end lanes and tracks (under {DEAD_LANE_MAX_M:.0f} m, ending in the open) removed back to their junction', flush=True)
    _trace(out, 'after dead lanes')
    out, junctions, _n2 = late_repair(out, junctions, 'late repair 2')
    _trace(out, 'after late repair 2')
    out, n_merge = tjoin.merge_heights(out, junctions)
    print(f'{n_merge} pairs of highway pieces that overlap at nearly the same height brought to one height there', flush=True)
    out, n_nudge = tjoin.nudge_apart(out, junctions)
    print(f'{n_nudge} roads moved sideways until their footprint cleared the road they overlapped', flush=True)
    out, n_pin = tjoin.pin_joints(out, junctions)
    print(f'{n_pin} joints with a height step brought to one height', flush=True)
    out = drop_pad_loops(out, junctions, loss)
    out = drop_stubs(out, junctions, loss)                                     # the repairs and drops above can leave a stub of a few metres: it goes
    _trace(out, 'after stubs 2')

    # ---- islands: a few hundred metres of road that nothing else reaches is a floating strip, not a road
    drop_i, info_i = islands.island_roads(out, junctions)
    if drop_i:
        dropset = set(drop_i)
        for i in dropset: loss['island'][out[i]['cls']] += 1; loss.note('island', out[i])
        print(f'{len(info_i)} isolated road islands dropped ({len(dropset)} roads, {sum(x[0] for x in info_i) / 1000:.1f} km)', flush=True)
        out = [r for i, r in enumerate(out) if i not in dropset]

    # a small loop inside a pad collapsed to one point (both ends at one node): a road without a course, the mesher would only drop it (1,982 on the Uttarakhand map)
    arm_uids = {a[0] for j in junctions for a in j['arms']}
    flat = {i for i, r in enumerate(out) if r['uid'] not in arm_uids and len({(round(p[0], 3), round(p[1], 3)) for p in r['pts']}) < 2}
    if flat:
        for i in flat: loss['collapsed to a point'][out[i]['cls']] += 1; loss.note('collapsed to a point', out[i])
        out = [r for i, r in enumerate(out) if i not in flat]
        print(f'{len(flat)} roads that collapsed to a single point dropped', flush=True)

    for stage, cnt in loss.items(): print('  lost at %-14s: %s' % (stage, dict(sorted(cnt.items()))))
    json.dump(loss.lost, open(os.path.join(OUT, 'kumaon_roads_lost%s.json' % OUT_SUFFIX), 'w'))
    alive = {r['uid']: r for r in out}
    for j in junctions:
        j['arms'] = [a for a in j['arms'] if a[0] in alive]; j['n'] = len(j['arms'])
        if len(j['arms']) < 2:                                                  # every road of this pad was dropped: the pad goes with them
            j['ends'] = []; j['curves'] = []; j['core_r'] = 0.0
            continue
        j['ends'] = [[round(float((alive[u]['pts'][0] if sd == 0 else alive[u]['pts'][-1])[0]), 2), round(float((alive[u]['pts'][0] if sd == 0 else alive[u]['pts'][-1])[1]), 2),
                      alive[u]['width'], alive[u]['cls']] for u, sd in j['arms']]
        # the connector curve of every arm (padgeom: shared with the mesh generator): the terrain carve flattens the ground under these
        halfmax = max(alive[u]['width'] * 0.5 + CLASSES[alive[u]['cls']]['shoulder'] for u, sd in j['arms'])
        j['core_r'] = round(padgeom.core_radius(halfmax), 2)
        curves = []
        for u, sd in j['arms']:
            pts_ = alive[u]['pts']
            E_ = np.array(pts_[0][:2] if sd == 0 else pts_[-1][:2]); zE = float((pts_[0] if sd == 0 else pts_[-1])[2])
            cv = padgeom.connector(E_, padgeom.end_heading(pts_, sd == 0), np.array([j['x'], j['y']]), j['core_r'])
            if cv is None: curves.append([]); continue
            C_, tau_, t_ = cv
            z_ = zE + (j['z'] - zE) * padgeom.ease(t_)
            curves.append([[round(float(x), 2), round(float(y), 2), round(float(zz), 2)] for (x, y), zz in zip(C_, z_)])
        j['curves'] = curves
    junctions = [j for j in junctions if len(j['arms']) >= 2]
    data2 = dict(data); data2['roads'] = out; data2['junctions'] = junctions
    json.dump(data2, open(os.path.join(OUT, 'kumaon_roads_pre%s.json' % OUT_SUFFIX), 'w'))
    arms = np.array([j['n'] for j in junctions])
    km = collections.Counter()
    for r in out: km[CLASSES[r['cls']]['name']] += seg_len(r['pts']) / 1000
    print(f'{len(out)} roads ({", ".join(f"{k} {v:.0f} km" for k, v in km.items())}), {len(junctions)} pads (arms: median {np.median(arms):.0f}, '
          f'max {arms.max()}), written to kumaon_roads_pre.json (structures.py makes kumaon_roads.json) ({time.time() - t0:.0f} s)')


if __name__ == '__main__':
    main()
