"""Step 3 of the Kumaon map build: cut and fill the terrain along every road.

Inside the carriageway + shoulders the ground is set just under the road surface; beyond that it meets the natural
slope through a cut face (steep, 1 : 0.6 - rock cuttings like the real hill roads) or a fill embankment (1 : 1.5).
Minor roads are carved first and major roads last, so a highway wins at a junction. Writes:
  Data/Generated/kumaon_carved.r16 / kumaon_carved_z.npy   heightmap for the Unreal landscape
  Data/Generated/kumaon_roads_preview.png                  hillshade + roads, 4096 px, for review
Usage: python -I carve.py
"""
import json, math, os, sys, time
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import geo, mapspec as ms
from pngio import write_png
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'roads'))
from roadspec import CLASSES as _CLASSES
CLASS_SHOULDER = {k: v['shoulder'] for k, v in _CLASSES.items()}      # one table for the carve and the road meshes

OUT = geo.GEN
SHOULDER_M = 1.5          # gravel shoulder beyond the carriageway each side (game metres); per class from Tools/roads/roadspec.py
DRAIN_M = 2.2             # flat verge / ditch beyond the shoulder before the face starts: the heightmap has a vertex every 2 m, so with a narrower
                          # strip the first vertex outside it can sit right at the road edge and a lip there lifted the surface edge (buried edges)
CUT_SLOPE = 1.0 / 0.8     # metres up per metre out (51 deg; was 1 : 0.6 = 59 deg, which read as vertical walls at 1 : 10 vertical scale)
FILL_SLOPE = 1.0 / 1.8    # metres down per metre out (29 deg)
JUNCTION_EXTRA_M = 1.0    # junction pads are polygons through the road ends: flatten a disc this much larger than the cluster radius
SINK_M = 0.45             # ground sits this far under the road surface (the road mesh has skirts down to it); deeper than the lowest damaged edge vertex (crown + shoulder fall 0.13 + damage 0.20)
SPAN_ENDS_M = 6.0          # bridge / tunnel ends carved like a road (abutment platform, portal cutting)
SPAN_SLOPE = 3.0          # the cut beside a bridge deck rises this steeply (m per m): a gorge crossing at river level has valley walls far above the deck, and the road's own 1 : 0.8 face
                          # widened every one of them into a 50 m scar (3.0 M m3 over the map; at 3.0 it is 47 000 m3)
CARVE_CHUNK = 24          # segments per carve chunk
CARVE_MARGIN = 8          # extra segments measured each side of a chunk (>= flat band / segment length)
MAX_BAND_M = 50.0         # the cut/fill face never reaches further than this from the road edge
RIVER_DEPTH_M = 1.2       # river bed under the water surface
BANK_SLOPE = 1.0 / 1.5    # river banks, metres up per metre out


def sample_z(zarr, x, y):
    """Bilinear height of a heightmap at game metres (arrays)."""
    q = ms.LS_QUAD_M
    fi = np.clip((x - ms.LS_CORNER) / q, 0, ms.LS_SIZE - 1.001); fj = np.clip((y - ms.LS_CORNER) / q, 0, ms.LS_SIZE - 1.001)
    i = fi.astype(np.int64); j = fj.astype(np.int64); a = fi - i; b = fj - j
    return (zarr[j, i] * (1 - a) + zarr[j, i + 1] * a) * (1 - b) + (zarr[j + 1, i] * (1 - a) + zarr[j + 1, i + 1] * a) * b


def face_bounds(base, nat, X, Y, px, py, d, flat, road):
    """Cut / fill faces that DAYLIGHT: the earthwork thickness at the edge of the flat band (road surface against the natural ground there, measured
    on the ray from the road to this point) shrinks linearly with the run beyond the band: a fill by FILL_SLOPE per metre, a cut by CUT_SLOPE per
    metre, and is added to / taken from the natural ground. A plane from the road edge (the old way) never meets a hillside that is steeper than
    the plane: on a 50 degree slope a 1 : 1.8 fill is a plateau that runs 40 m downhill and ends in a cliff, burying every road below it.
    -> (lower, upper) bounds for np.clip of the current ground."""
    k = flat / np.maximum(d, 1e-6)
    ex = px + (X - px) * k; ey = py + (Y - py) * k
    h_edge = road - sample_z(base, ex, ey)                          # > 0: the road is on fill at this side, < 0: in cut
    out = np.maximum(d - flat, 0.0)
    fill_t = np.maximum(h_edge - out * FILL_SLOPE, 0.0)
    cut_t = np.maximum(-h_edge - out * CUT_SLOPE, 0.0)
    lower = np.where(fill_t > 0.0, nat + fill_t, -np.inf)
    upper = np.where(cut_t > 0.0, nat - cut_t, np.inf)
    return lower, upper


def carve(z, roads, stage, base=None):
    """stage 'slopes': the cut / fill faces outside every road's flat band (the ground is only clipped into the faces' bounds);
    stages 'verge' then 'surface': the flat bands themselves, set hard, minor classes first and trunk roads last: first every road's verge
    (the strip beyond the shoulder), then every road's carriageway + shoulders. Everything is stamped AFTER every road's slopes, and no verge or slope
    of one road (a hairpin leg above, a road on the hillside above) can bury or undercut the SURFACE of another: the road surface always sits
    exactly SINK_M above the ground it was cut for. Where two legs of a hairpin are closer than their verges the upper leg simply has no verge on
    that side and a drop to the lower leg's level (the mesh skirt becomes a retaining wall there).
    base: the natural ground the faces daylight against (default: a copy of z as it is now)."""
    q = ms.LS_QUAD_M
    if base is None: base = z.copy()
    for r in sorted(roads, key=lambda r: -r['cls']):              # secondary first, trunk last
        p = np.asarray(r['pts'], np.float64)
        half = r['width'] * 0.5 + CLASS_SHOULDER.get(r['cls'], SHOULDER_M)
        flat = half + DRAIN_M
        # bridge / tunnel decks (flag per road from network.py, per sample from the RoadBuilder bridge list): the ground stays
        span = r.get('bridge')
        if span is None or (isinstance(span, (bool, np.bool_)) and not span): span = r.get('tunnel')
        if isinstance(span, (bool, np.bool_)): span = np.ones(len(p), bool) if span else None
        elif span is not None: span = np.asarray(span, bool)
        if span is not None and r.get('structure'):
            # the first / last SPAN_ENDS_M of a bridge or tunnel are carved like a road: the abutment platform, the portal cutting
            dcum = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(p[:, :2], axis=0).T))])
            span = span & (dcum > SPAN_ENDS_M) & (dcum < dcum[-1] - SPAN_ENDS_M)
        # process the road in chunks of segments; each chunk touches a window of the heightmap. Terrain points are decided by the chunk that
        # owns their NEAREST segment: the window reaches CARVE_MARGIN segments past the chunk on each side so that nearest segment is
        # always among the ones measured (a chunk that only knew its own segments pinned the ground behind its end to the end point's
        # height: a 0.4 m ridge across the road at every chunk boundary on a 10 % grade)
        nseg = len(p) - 1
        for c0 in range(0, max(nseg, 1), CARVE_CHUNK):
            s0 = max(0, c0 - CARVE_MARGIN); s1 = min(nseg, c0 + CARVE_CHUNK + CARVE_MARGIN)
            c = p[s0:s1 + 1]
            if len(c) < 2: continue
            band = flat + MAX_BAND_M
            x0, y0 = c[:, 0].min() - band, c[:, 1].min() - band
            x1, y1 = c[:, 0].max() + band, c[:, 1].max() + band
            i0 = max(0, int((x0 - ms.LS_CORNER) / q)); i1 = min(ms.LS_SIZE - 1, int((x1 - ms.LS_CORNER) / q) + 1)
            j0 = max(0, int((y0 - ms.LS_CORNER) / q)); j1 = min(ms.LS_SIZE - 1, int((y1 - ms.LS_CORNER) / q) + 1)
            if i1 <= i0 or j1 <= j0: continue
            vx = ms.LS_CORNER + np.arange(i0, i1 + 1) * q
            vy = ms.LS_CORNER + np.arange(j0, j1 + 1) * q
            X, Y = np.meshgrid(vx, vy)
            # distance to the window's centre polyline, the road height at the closest point and which segment that was
            best_d = np.full(X.shape, np.inf); best_z = np.zeros(X.shape); best_k = np.full(X.shape, -1, np.int32)
            best_px = np.zeros(X.shape); best_py = np.zeros(X.shape)
            for k, (a, b) in enumerate(zip(c[:-1], c[1:])):
                gk = s0 + k
                if span is not None and span[gk] and span[gk + 1]: continue      # bridge span: the valley stays
                abx, aby = b[0] - a[0], b[1] - a[1]
                L2 = abx * abx + aby * aby
                if L2 < 1e-9: continue
                t = np.clip(((X - a[0]) * abx + (Y - a[1]) * aby) / L2, 0, 1)
                px, py = a[0] + t * abx, a[1] + t * aby
                d = np.hypot(X - px, Y - py)
                closer = d < best_d
                best_d = np.where(closer, d, best_d)
                best_z = np.where(closer, a[2] + t * (b[2] - a[2]), best_z)
                best_k = np.where(closer, gk, best_k)
                best_px = np.where(closer, px, best_px); best_py = np.where(closer, py, best_py)
            win = z[j0:j1 + 1, i0:i1 + 1]
            road = best_z - SINK_M
            own = (best_k >= c0) & (best_k < c0 + CARVE_CHUNK)
            if stage == 'slopes':
                near = (best_d <= band) & (best_d > flat) & own
                if not near.any(): continue
                lower, upper = face_bounds(base, base[j0:j1 + 1, i0:i1 + 1], X, Y, best_px, best_py, best_d, flat, road)
                new = np.clip(win, lower, upper)
                win[near] = new[near]
            elif stage == 'verge':
                near = (best_d <= flat) & (best_d > half) & own
                win[near] = road[near]
            else:                                              # 'surface': the carriageway and shoulders are stamped after EVERY road's verge
                near = (best_d <= half) & own
                win[near] = road[near]
    return z


def carve_spans(z, roads):
    """Bridge decks: the ground inside the corridor of a deck is never above it. A bridge piece keeps its valley (carve() skips its segments), but where the natural
    ground stands above the deck - a ridge across a river crossing, the far end of a stack over a hairpin leg, an OSM bridge along a hillside: 77 of 492 decks in
    build 29, up to 13 m deep in the hill - it came out through the road surface. It is cut away here to SINK_M under the deck over the same band as a road's
    (carriageway + shoulders + verge: the heightmap has a vertex every 2 m, a narrower strip leaves a lip at the deck edge), with the cut slope beyond. Cut only.
    It runs AFTER the road stages (build 30 ran it before them and 73 of 495 decks still had ground above them: the slopes, verges and pads of the neighbouring roads
    put it back) and only ALONG the deck (no round cap beyond its two ends: an approach road that climbs away from the deck keeps its ground).
    Returns the number of vertices lowered."""
    q = ms.LS_QUAD_M
    moved = 0
    for r in roads:
        if r.get('bridge') is not True or r.get('tunnel'): continue
        p = np.asarray(r['pts'], np.float64)
        if len(p) < 2: continue
        flat = r['width'] * 0.5 + CLASS_SHOULDER.get(r['cls'], SHOULDER_M) + DRAIN_M
        band = flat + MAX_BAND_M
        nseg = len(p) - 1
        for c0 in range(0, nseg, CARVE_CHUNK):
            s0 = max(0, c0 - CARVE_MARGIN); s1 = min(nseg, c0 + CARVE_CHUNK + CARVE_MARGIN)
            c = p[s0:s1 + 1]
            if len(c) < 2: continue
            x0, y0 = c[:, 0].min() - band, c[:, 1].min() - band
            x1, y1 = c[:, 0].max() + band, c[:, 1].max() + band
            i0 = max(0, int((x0 - ms.LS_CORNER) / q)); i1 = min(ms.LS_SIZE - 1, int((x1 - ms.LS_CORNER) / q) + 1)
            j0 = max(0, int((y0 - ms.LS_CORNER) / q)); j1 = min(ms.LS_SIZE - 1, int((y1 - ms.LS_CORNER) / q) + 1)
            if i1 <= i0 or j1 <= j0: continue
            X, Y = np.meshgrid(ms.LS_CORNER + np.arange(i0, i1 + 1) * q, ms.LS_CORNER + np.arange(j0, j1 + 1) * q)
            best_d = np.full(X.shape, np.inf); best_z = np.zeros(X.shape); best_k = np.full(X.shape, -1, np.int32)
            for k, (a, b) in enumerate(zip(c[:-1], c[1:])):
                abx, aby = b[0] - a[0], b[1] - a[1]
                L2 = abx * abx + aby * aby
                if L2 < 1e-9: continue
                t_raw = ((X - a[0]) * abx + (Y - a[1]) * aby) / L2
                t = np.clip(t_raw, 0, 1)
                d = np.hypot(X - (a[0] + t * abx), Y - (a[1] + t * aby))
                if s0 + k == 0: d = np.where(t_raw < 0.0, np.inf, d)                            # no round cap beyond the deck's two ends
                if s0 + k == nseg - 1: d = np.where(t_raw > 1.0, np.inf, d)
                closer = d < best_d
                best_d = np.where(closer, d, best_d)
                best_z = np.where(closer, a[2] + t * (b[2] - a[2]), best_z)
                best_k = np.where(closer, s0 + k, best_k)
            win = z[j0:j1 + 1, i0:i1 + 1]
            own = (best_k >= c0) & (best_k < c0 + CARVE_CHUNK) & (best_d <= band)
            bound = best_z - SINK_M + np.maximum(best_d - flat, 0.0) * SPAN_SLOPE
            low = own & (win > bound)
            moved += int(low.sum())
            win[low] = bound[low]
    return moved


def carve_junctions(z, junctions, stage='both', base=None):
    """A flat disc at each junction (the shared height), meeting the slope like the roads do. Runs after the roads."""
    q = ms.LS_QUAD_M
    if base is None: base = z.copy()
    for jn in junctions:
        flat = jn['r'] + JUNCTION_EXTRA_M + DRAIN_M
        band = flat + MAX_BAND_M
        i0 = max(0, int((jn['x'] - band - ms.LS_CORNER) / q)); i1 = min(ms.LS_SIZE - 1, int((jn['x'] + band - ms.LS_CORNER) / q) + 1)
        j0 = max(0, int((jn['y'] - band - ms.LS_CORNER) / q)); j1 = min(ms.LS_SIZE - 1, int((jn['y'] + band - ms.LS_CORNER) / q) + 1)
        if i1 <= i0 or j1 <= j0: continue
        X, Y = np.meshgrid(ms.LS_CORNER + np.arange(i0, i1 + 1) * q, ms.LS_CORNER + np.arange(j0, j1 + 1) * q)
        d = np.hypot(X - jn['x'], Y - jn['y'])
        win = z[j0:j1 + 1, i0:i1 + 1]
        road = jn['z'] - SINK_M
        lower, upper = face_bounds(base, base[j0:j1 + 1, i0:i1 + 1], X, Y, np.full(X.shape, jn['x']), np.full(X.shape, jn['y']), d, flat, road)
        if stage == 'slopes':
            near = (d <= band) & (d > flat); win[near] = np.clip(win, lower, upper)[near]
        elif stage == 'flats':
            near = d <= flat; win[near] = road
        else:
            near = d <= band; win[near] = np.clip(win, lower, upper)[near]
    return z


PAD_MAX_ARM_M = 30.0      # same limit as gen_roads.add_pad_v4: arms whose end row is farther from the centre are not part of the pad polygon


def _hull2(P):
    """Convex hull (counter-clockwise) of 2D points."""
    pts = sorted(set((round(float(x), 3), round(float(y), 3)) for x, y in P))
    if len(pts) < 3: return np.array(pts)
    def cross(o, a, b): return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])
    lo = []
    for q in pts:
        while len(lo) >= 2 and cross(lo[-2], lo[-1], q) <= 0: lo.pop()
        lo.append(q)
    up = []
    for q in reversed(pts):
        while len(up) >= 2 and cross(up[-2], up[-1], q) <= 0: up.pop()
        up.append(q)
    return np.array(lo[:-1] + up[:-1])


def pad_polygons(data):
    """The ground a junction polygon needs: the convex hull of the pad core circle and the end rows (corners at +- half width) of every arm (what
    gen_roads.add_pad_v4 builds the junction surface from, plus the notches between the arms). One flat shelf at the pad height, then the faces."""
    by_uid = {r['uid']: r for r in data['roads']}
    polys = []
    for jn in data.get('junctions', []):
        c0 = np.array([jn['x'], jn['y']], np.float64)
        R = float(jn.get('core_r', 3.0))
        pts = [c0 + R * np.array([math.cos(a), math.sin(a)]) for a in np.linspace(0.0, 2.0 * math.pi, 13)[:-1]]
        n_arms = 0
        for (u, sd), end in zip(jn['arms'], jn.get('ends', [])):
            r = by_uid.get(u)
            if r is None: continue
            pp = np.asarray(r['pts'], np.float64)[:, :2]
            E = pp[0] if sd == 0 else pp[-1]
            if float(np.hypot(*(E - c0))) > PAD_MAX_ARM_M: continue
            q = pp[min(3, len(pp) - 1)] if sd == 0 else pp[max(len(pp) - 4, 0)]
            h = E - q; hn = float(np.hypot(*h))
            if hn < 1e-6: continue
            h = h / hn; nrm = np.array([-h[1], h[0]])
            half = float(end[2]) * 0.5 + CLASS_SHOULDER.get(int(end[3]), SHOULDER_M)
            pts += [E + nrm * half, E - nrm * half, E]
            n_arms += 1
        if n_arms < 2: continue
        hull = _hull2(np.array(pts))
        if len(hull) >= 3: polys.append(dict(poly=hull, z=float(jn['z'])))
    return polys


def _poly_distance(X, Y, poly):
    """Distance of grid points to a convex polygon (0 inside) and the nearest boundary point."""
    n = len(poly)
    best = np.full(X.shape, np.inf); bx = np.zeros(X.shape); by = np.zeros(X.shape)
    inside = np.ones(X.shape, bool)
    for i in range(n):
        a = poly[i]; b = poly[(i + 1) % n]
        ab = b - a; L2 = float(ab @ ab)
        if L2 < 1e-9: continue
        t = np.clip(((X - a[0]) * ab[0] + (Y - a[1]) * ab[1]) / L2, 0.0, 1.0)
        px = a[0] + t * ab[0]; py = a[1] + t * ab[1]
        d = np.hypot(X - px, Y - py)
        closer = d < best
        best = np.where(closer, d, best); bx = np.where(closer, px, bx); by = np.where(closer, py, by)
        inside &= (ab[0] * (Y - a[1]) - ab[1] * (X - a[0])) >= 0.0                 # counter-clockwise polygon: inside is on the left of every edge
    return np.where(inside, 0.0, best), bx, by


def carve_pad_polys(z, polys, stage, base):
    """Flat shelf under every junction polygon (+ DRAIN_M verge), then daylighted cut / fill faces, like a road."""
    q = ms.LS_QUAD_M
    for pg in polys:
        poly = pg['poly']
        band = DRAIN_M + MAX_BAND_M
        x0, y0 = poly[:, 0].min() - band, poly[:, 1].min() - band
        x1, y1 = poly[:, 0].max() + band, poly[:, 1].max() + band
        i0 = max(0, int((x0 - ms.LS_CORNER) / q)); i1 = min(ms.LS_SIZE - 1, int((x1 - ms.LS_CORNER) / q) + 1)
        j0 = max(0, int((y0 - ms.LS_CORNER) / q)); j1 = min(ms.LS_SIZE - 1, int((y1 - ms.LS_CORNER) / q) + 1)
        if i1 <= i0 or j1 <= j0: continue
        X, Y = np.meshgrid(ms.LS_CORNER + np.arange(i0, i1 + 1) * q, ms.LS_CORNER + np.arange(j0, j1 + 1) * q)
        d, bx, by = _poly_distance(X, Y, poly)
        win = z[j0:j1 + 1, i0:i1 + 1]
        road = pg['z'] - SINK_M
        if stage == 'slopes':
            near = (d > DRAIN_M) & (d <= band)
            if not near.any(): continue
            lower, upper = face_bounds(base, base[j0:j1 + 1, i0:i1 + 1], X, Y, bx, by, d, DRAIN_M, road)
            win[near] = np.clip(win, lower, upper)[near]
        elif stage == 'verge':
            near = (d > 1e-6) & (d <= DRAIN_M)
            win[near] = road
        else:                                                  # 'surface': inside the polygon
            near = d <= 1e-6
            win[near] = road
    return z


def carve_rivers(z, rivers):
    """River beds: a flat bed RIVER_DEPTH_M under the water surface across the river width, banks rising 1 : 1.5 to the
    natural ground. Cut only, never fill. Runs before the roads, so a road embankment crossing a stream wins (culvert
    look) except under a bridge span (carve() skips those segments)."""
    q = ms.LS_QUAD_M
    for rv in rivers:
        p = np.asarray(rv['pts'], np.float64)[:, :3]
        hb = max(1.0, rv['width'] * 0.5 - 1.5)
        band = hb + RIVER_DEPTH_M / BANK_SLOPE + 8.0
        for c0 in range(0, len(p), 24):
            c = p[c0:c0 + 25]
            x0, y0 = c[:, 0].min() - band, c[:, 1].min() - band
            x1, y1 = c[:, 0].max() + band, c[:, 1].max() + band
            i0 = max(0, int((x0 - ms.LS_CORNER) / q)); i1 = min(ms.LS_SIZE - 1, int((x1 - ms.LS_CORNER) / q) + 1)
            j0 = max(0, int((y0 - ms.LS_CORNER) / q)); j1 = min(ms.LS_SIZE - 1, int((y1 - ms.LS_CORNER) / q) + 1)
            if i1 <= i0 or j1 <= j0: continue
            X, Y = np.meshgrid(ms.LS_CORNER + np.arange(i0, i1 + 1) * q, ms.LS_CORNER + np.arange(j0, j1 + 1) * q)
            best_d = np.full(X.shape, np.inf); best_z = np.zeros(X.shape)
            for a, b in zip(c[:-1], c[1:]):
                abx, aby = b[0] - a[0], b[1] - a[1]
                L2 = abx * abx + aby * aby
                if L2 < 1e-9: continue
                t = np.clip(((X - a[0]) * abx + (Y - a[1]) * aby) / L2, 0, 1)
                d = np.hypot(X - (a[0] + t * abx), Y - (a[1] + t * aby))
                closer = d < best_d
                best_d = np.where(closer, d, best_d)
                best_z = np.where(closer, a[2] + t * (b[2] - a[2]), best_z)
            win = z[j0:j1 + 1, i0:i1 + 1]
            upper = best_z - RIVER_DEPTH_M + np.maximum(best_d - hb, 0.0) * BANK_SLOPE
            near = best_d <= band
            win[near] = np.minimum(win, upper)[near]
    return z


def inside_poly(X, Y, poly):
    """Even-odd point-in-polygon for grids; poly is an open ring (n x 2)."""
    ins = np.zeros(X.shape, bool)
    ring = np.vstack([poly, poly[:1]])
    for (a, b), (c, d) in zip(ring[:-1], ring[1:]):
        if b == d: continue
        cond = (b > Y) != (d > Y)
        xint = a + (Y - b) * (c - a) / (d - b)
        ins ^= cond & (X < xint)
    return ins


def carve_lakes(z, lakes):
    """Lake beds: inside the shore polygon the ground drops from the water level at the shore with a 1 : 2 underwater
    slope down to the lake depth. Cut only. Runs first (rivers and roads come after)."""
    q = ms.LS_QUAD_M
    for lk in lakes:
        poly = np.asarray(lk['pts'], np.float64)
        band = 4.0
        x0, y0 = poly[:, 0].min() - band, poly[:, 1].min() - band
        x1, y1 = poly[:, 0].max() + band, poly[:, 1].max() + band
        i0 = max(0, int((x0 - ms.LS_CORNER) / q)); i1 = min(ms.LS_SIZE - 1, int((x1 - ms.LS_CORNER) / q) + 1)
        j0 = max(0, int((y0 - ms.LS_CORNER) / q)); j1 = min(ms.LS_SIZE - 1, int((y1 - ms.LS_CORNER) / q) + 1)
        if i1 <= i0 or j1 <= j0: continue
        X, Y = np.meshgrid(ms.LS_CORNER + np.arange(i0, i1 + 1) * q, ms.LS_CORNER + np.arange(j0, j1 + 1) * q)
        ins = inside_poly(X, Y, poly)
        if not ins.any(): continue
        best_d = np.full(X.shape, np.inf)
        ring = np.vstack([poly, poly[:1]])
        for a, b in zip(ring[:-1], ring[1:]):
            abx, aby = b[0] - a[0], b[1] - a[1]
            L2 = abx * abx + aby * aby
            if L2 < 1e-9: continue
            t = np.clip(((X - a[0]) * abx + (Y - a[1]) * aby) / L2, 0, 1)
            best_d = np.minimum(best_d, np.hypot(X - (a[0] + t * abx), Y - (a[1] + t * aby)))
        win = z[j0:j1 + 1, i0:i1 + 1]
        bed = lk['z'] - np.minimum(lk['depth'], best_d * 0.5)
        win[ins] = np.minimum(win, bed)[ins]
    return z


def main():
    t0 = time.time()
    z = np.load(os.path.join(OUT, 'kumaon_base_z.npy')).astype(np.float32)
    data = json.load(open(os.path.join(OUT, 'kumaon_roads.json')))
    roads = data['roads']
    # RoadBuilder areas: where RoadBuilder has built the roads, carve to its exported geometry (the road defines the
    # terrain) and drop our own roads / pads there
    rb_path = os.path.join(OUT, 'kumaon_rb_geometry.json'); area_path = os.path.join(OUT, 'ue_rb_area_args.json')
    if '--legacy-rb' in sys.argv and os.path.exists(rb_path) and os.path.exists(area_path):
        area = json.load(open(area_path))
        def outside(p, pad=300.0): return np.hypot(p[0] - area['x'], p[1] - area['y']) > area['r'] + pad
        roads = [r for r in roads if outside(r['pts'][len(r['pts']) // 2])]
        data['junctions'] = [j for j in data.get('junctions', []) if outside((j['x'], j['y']))]
        for i, rb in enumerate(json.load(open(rb_path))['roads']):
            c = np.asarray(rb['c']); l = np.asarray(rb['l']); r_ = np.asarray(rb['r'])
            if len(c) < 2 or len(l) < 1 or len(r_) < 1: continue
            hw = []
            for p in c[::max(1, len(c) // 20)]:
                hw.append(0.5 * (np.min(np.hypot(l[:, 0] - p[0], l[:, 1] - p[1])) + np.min(np.hypot(r_[:, 0] - p[0], r_[:, 1] - p[1]))))
            width = float(2 * np.median(hw))
            roads.append(dict(cls=0, ref='RB', rb=i, width=max(2.0, width - 2 * SHOULDER_M), pts=c.tolist()))
        print(f"RoadBuilder area ({area['x']:.0f}, {area['y']:.0f}) r {area['r']:.0f} m: carving to its geometry")
    z0 = z.copy()
    lk_path = os.path.join(OUT, 'kumaon_lakes.json')
    if os.path.exists(lk_path):
        lakes = json.load(open(lk_path))['lakes']
        carve_lakes(z, lakes)
        print(f'carved {len(lakes)} lake beds in {time.time() - t0:.0f} s')
    rivers = []
    rv_path = os.path.join(OUT, 'kumaon_rivers.json')
    if os.path.exists(rv_path):
        rivers = json.load(open(rv_path))['rivers']
        carve_rivers(z, rivers)
        print(f'carved {len(rivers)} river beds in {time.time() - t0:.0f} s')
    br_path = os.path.join(OUT, 'kumaon_bridges.json')
    if os.path.exists(br_path):
        by_rb = {r['rb']: r for r in roads if 'rb' in r}
        n = 0
        for b in json.load(open(br_path)):
            r = by_rb.get(b['road'])
            if r is None: continue
            p = np.asarray(r['pts'])
            if 'bridge' not in r: r['bridge'] = np.zeros(len(p), bool)
            r['bridge'] |= np.hypot(p[:, 0] - b['x'], p[:, 1] - b['y']) <= b['span'] * 0.5
            n += 1
        print(f'{n} bridge spans left uncarved')
    # junction connectors: the exact curve every arm takes from its road end to the junction core (stored with the junction by finalize_roads.py,
    # the same curve the mesh generator builds the pad on), flattened like a road of the arm's width
    # a junction is one polygon fanned from its centre to the end rows of its roads (gen_roads.add_pad_v4): the ground under it is a flat core disc
    # plus one flat band from the centre to every arm's end row, all at the pad height (a disc reaching the farthest row corner flattened 15-26 m
    # circles at the bigger pads and buried or undercut every road that passed through them)
    allr = roads
    rb_path2 = os.path.join(OUT, 'pad_ribbons.json')                  # the ribbon pads of the last mesh run: roads of their own for the carve (only those whose two roads still exist)
    if os.path.exists(rb_path2):
        alive_u = {r.get('uid') for r in roads}
        rbs = [dict(cls=rb['cls'], width=rb['width'], pts=rb['pts'], uid=-1) for rb in json.load(open(rb_path2)) if all(u in alive_u for u in rb.get('uids', ()))]
        allr = roads + rbs
        print(f'{len(rbs)} ribbon pads carved as roads of their own')
    pad_polys = pad_polygons(data)
    lp = os.path.join(OUT, 'landmark_placements.json')
    lms = [dict(x=m['x'], y=m['y'], z=m['z'], r=m['r']) for m in json.load(open(lp))] if os.path.exists(lp) else []
    # the pad core: a small flat disc around the centre (the connectors reach it; the gaps between them are paved by the core polygon)
    def pad_flat_r(jn):
        R = float(jn.get('core_r', 3.0))
        for (ex, ey, w, cls) in jn.get('ends', []):
            half = w * 0.5 + CLASS_SHOULDER.get(int(cls), SHOULDER_M)
            R = max(R, math.hypot(math.hypot(ex - jn['x'], ey - jn['y']), half))
        return R + 0.3
    carve(z, allr, 'slopes', z0)
    carve_pad_polys(z, pad_polys, 'slopes', z0)
    carve_junctions(z, lms, 'slopes', z0)
    # a pad's verge and flat come BEFORE the roads' own: a road that passes through the hull of a pad it is not an arm of (another leg of a hairpin, a road
    # at another level) keeps its level instead of being buried or lifted by the pad (the 'near pad' blobs of the audit)
    carve_pad_polys(z, pad_polys, 'verge', z0)
    carve(z, allr, 'verge', z0)
    carve_pad_polys(z, pad_polys, 'surface', z0)
    carve(z, allr, 'surface', z0)
    carve_junctions(z, lms, 'flats', z0)                                              # landmark terraces: flat discs at road level
    n_span = carve_spans(z, roads)                                                    # LAST: what the road stages left standing above a bridge deck is cut away (cut only)
    print(f'{n_span} ground vertices cut away at bridge decks (ground above the deck), {time.time() - t0:.0f} s')
    moved = np.abs(z - z0)
    print(f'carved {len(roads)} roads in {time.time() - t0:.0f} s; vertices moved > 0.5 m: {(moved > 0.5).sum()}, max {moved.max():.1f} m')
    np.save(os.path.join(OUT, 'kumaon_carved_z.npy'), z)
    ms.z_to_u16(z).astype('<u2').tofile(os.path.join(OUT, 'kumaon_carved.r16'))

    # preview: 2 px per 8 m (4064 px), roads drawn by class
    step = 4
    zp = z[::step, ::step]
    gy, gx = np.gradient(zp, ms.LS_QUAD_M * step)
    n = np.sqrt(gx * gx + gy * gy + 1)
    hs = np.clip((gx * 0.5 - gy * 0.5 + 0.707) / n, 0, 1)
    t = np.clip(zp / 500.0, 0, 1)
    rgb = (np.stack([0.35 + 0.5 * t, 0.45 + 0.35 * t, 0.25 + 0.6 * t], -1) * (0.35 + 0.65 * hs[..., None]) * 255).astype(np.uint8)
    col = {0: (230, 60, 40), 1: (250, 200, 40), 2: (250, 250, 250), 3: (210, 210, 255), 4: (190, 150, 110), 5: (150, 110, 70)}
    P = zp.shape[0]
    for r in sorted(roads, key=lambda r: -r['cls']):
        p = np.asarray(r['pts'])
        px = ((p[:, 0] - ms.LS_CORNER) / (ms.LS_QUAD_M * step)).astype(int)
        py = ((p[:, 1] - ms.LS_CORNER) / (ms.LS_QUAD_M * step)).astype(int)
        ok = (px >= 0) & (px < P) & (py >= 0) & (py < P)
        rgb[py[ok], px[ok]] = col[r['cls']]
    for rv in rivers:
        p = np.asarray(rv['pts'])
        px = ((p[:, 0] - ms.LS_CORNER) / (ms.LS_QUAD_M * step)).astype(int)
        py = ((p[:, 1] - ms.LS_CORNER) / (ms.LS_QUAD_M * step)).astype(int)
        ok = (px >= 0) & (px < P) & (py >= 0) & (py < P)
        rgb[py[ok], px[ok]] = (60, 130, 235)
    write_png(os.path.join(OUT, 'kumaon_roads_preview.png'), rgb)
    print(f'done in {time.time() - t0:.0f} s')


if __name__ == '__main__':
    main()
