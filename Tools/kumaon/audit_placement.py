"""Exact placement audit of everything that stands on the ground of a region map: houses and shops (villages_instances.json), trees (forest blocks), road signs and gantries.

It is independent of the code that places things: it takes the finished instance files and measures them against the road network with oriented rectangles (true mesh footprints), not circles.
  - roads:     the prepared network of the plugin (roads with width / class, junction pads); the edge of a road is half the carriageway plus its paved shoulder (roadspec.py)
  - houses:    footprint = the mesh bounds (pivot at the bottom centre) times the instance scale, turned by the instance yaw
  - signs:     one frame / shield per board, footprint = board width x pole thickness; gantries: the two legs
  - trees:     trunk centre (a tree on the carriageway or a house is the visible fault; crowns over a road are fine)
Counts (violations) and the first offenders (x, y) are printed; --json writes every offender for a regression check.

Usage: HTS_REGION=uttarakhand python -X utf8 -I Tools/kumaon/audit_placement.py [--net F] [--what houses,trees,signs,gantries] [--json F] [--villages F]"""
import argparse, collections, glob, json, math, os, re, sys, time
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import geo, mapspec as ms

GEN = geo.GEN
REG = os.path.join(geo.ROOT, 'Data', 'Regions', geo.REGION)
SHOULDER = {0: 1.5, 1: 1.5, 2: 1.5, 3: 1.0, 4: 0.6, 5: 0.0}          # Tools/roads/roadspec.py: the paved shoulder beyond the carriageway
# half extents (m) of the footprint of every building mesh (pivot at the bottom centre; measured in the editor with StaticMesh.get_bounds)
KITS = {'SM_IN_House_Village_B': (4.18, 5.68), 'SM_IN_House_Village_C': (4.11, 4.08), 'SM_IN_House_Plains_A': (5.02, 6.03),
        'SM_IN_Shop_TinShed_A': (2.92, 2.98), 'SM_IN_Shop_Kirana_A': (3.83, 2.71), 'SM_IN_Shop_TeaStall_A': (1.24, 0.57)}
SIGN_THICK = 0.13                                                      # half thickness of a board frame along its facing axis (mesh bounds 0.09 + the pivot offset 0.04)
GANTRY_LEG_R = 0.30
ROCK_R = {'RK_Cliff_01': 3.2, 'RK_Cliff_02': 5.0, 'RK_Cliff_03': 3.5, 'RK_Large_01': 3.5, 'RK_Large_02': 4.5, 'RK_Large_03': 2.0, 'RK_Large_04': 3.5,
          'RK_Med_01': 0.7, 'RK_Med_02': 0.7, 'RK_Med_03': 0.8, 'RK_Med_04': 0.7, 'RK_Group_01': 0.4, 'RK_Group_02': 0.3}      # unscaled radius, tools/build_rocks.py


class Segs:
    """Line segments with a half width on a grid: clearance queries for points and oriented rectangles."""
    def __init__(self, G=16.0):
        self.G = G
        self.A = []; self.B = []; self.H = []; self.Id = []
        self.cells = None

    def add_polyline(self, pts, half, ident):
        for k in range(len(pts) - 1):
            self.A.append((pts[k][0], pts[k][1])); self.B.append((pts[k + 1][0], pts[k + 1][1])); self.H.append(half); self.Id.append(ident)

    def build(self):
        self.A = np.asarray(self.A, np.float64).reshape(-1, 2); self.B = np.asarray(self.B, np.float64).reshape(-1, 2)
        self.H = np.asarray(self.H, np.float64); self.Id = np.asarray(self.Id, np.int64)
        G = self.G
        x0 = np.floor(np.minimum(self.A[:, 0], self.B[:, 0]) / G).astype(np.int64); x1 = np.floor(np.maximum(self.A[:, 0], self.B[:, 0]) / G).astype(np.int64)
        y0 = np.floor(np.minimum(self.A[:, 1], self.B[:, 1]) / G).astype(np.int64); y1 = np.floor(np.maximum(self.A[:, 1], self.B[:, 1]) / G).astype(np.int64)
        cells = collections.defaultdict(list)
        for i in range(len(self.A)):
            for gx in range(x0[i], x1[i] + 1):
                for gy in range(y0[i], y1[i] + 1):
                    cells[(gx, gy)].append(i)
        self.cells = {k: np.asarray(v, np.int64) for k, v in cells.items()}

    def near(self, x0, y0, x1, y1):
        G = self.G; out = []
        for gx in range(int(math.floor(x0 / G)), int(math.floor(x1 / G)) + 1):
            for gy in range(int(math.floor(y0 / G)), int(math.floor(y1 / G)) + 1):
                c = self.cells.get((gx, gy))
                if c is not None: out.append(c)
        return np.unique(np.concatenate(out)) if out else np.zeros(0, np.int64)

    def point_clearance(self, x, y, reach=12.0):
        """Distance from the point to the nearest road edge (negative inside a road) and the index of that segment; reach caps the search."""
        idx = self.near(x - reach, y - reach, x + reach, y + reach)
        if len(idx) == 0: return 1e9, -1
        A = self.A[idx]; B = self.B[idx]
        d = B - A; L2 = np.maximum((d * d).sum(1), 1e-12)
        t = np.clip(((x - A[:, 0]) * d[:, 0] + (y - A[:, 1]) * d[:, 1]) / L2, 0.0, 1.0)
        dist = np.hypot(A[:, 0] + d[:, 0] * t - x, A[:, 1] + d[:, 1] * t - y) - self.H[idx]
        k = int(np.argmin(dist))
        return float(dist[k]), int(idx[k])

    def rect_clearance(self, cx, cy, ang, hu, hv, reach=0.0):
        """Smallest gap between the oriented rectangle (centre, angle in radians, half extents along the rectangle's u and v) and the road edges (negative: it overlaps a road)."""
        r = math.hypot(hu, hv) + reach
        idx = self.near(cx - r - 20.0, cy - r - 20.0, cx + r + 20.0, cy + r + 20.0)
        if len(idx) == 0: return 1e9, -1
        ca, sa = math.cos(ang), math.sin(ang)
        a = self.A[idx] - (cx, cy); b = self.B[idx] - (cx, cy)
        au = a[:, 0] * ca + a[:, 1] * sa; av = -a[:, 0] * sa + a[:, 1] * ca
        bu = b[:, 0] * ca + b[:, 1] * sa; bv = -b[:, 0] * sa + b[:, 1] * ca
        def boxd(pu, pv): return np.hypot(np.maximum(np.abs(pu) - hu, 0.0), np.maximum(np.abs(pv) - hv, 0.0))
        dist = np.minimum(boxd(au, av), boxd(bu, bv))
        du = bu - au; dv = bv - av; L2 = np.maximum(du * du + dv * dv, 1e-12)
        for (qu, qv) in ((-hu, -hv), (hu, -hv), (hu, hv), (-hu, hv)):
            t = np.clip(((qu - au) * du + (qv - av) * dv) / L2, 0.0, 1.0)
            dist = np.minimum(dist, np.hypot(au + du * t - qu, av + dv * t - qv))
        t0 = np.zeros(len(idx)); t1 = np.ones(len(idx)); ok = np.ones(len(idx), bool)
        for (p, d, h) in ((au, du, hu), (av, dv, hv)):
            par = np.abs(d) < 1e-12
            ok &= ~(par & (np.abs(p) > h))
            inv = 1.0 / np.where(par, 1.0, d)
            ta = (-h - p) * inv; tb = (h - p) * inv
            t0 = np.maximum(t0, np.where(par, -np.inf, np.minimum(ta, tb))); t1 = np.minimum(t1, np.where(par, np.inf, np.maximum(ta, tb)))
        dist = np.where(ok & (t0 <= t1), 0.0, dist) - self.H[idx]
        k = int(np.argmin(dist))
        return float(dist[k]), int(idx[k])


def corners(cx, cy, ang, hu, hv):
    ca, sa = math.cos(ang), math.sin(ang)
    return [(cx + ca * u - sa * v, cy + sa * u + ca * v) for (u, v) in ((-hu, -hv), (hu, -hv), (hu, hv), (-hu, hv))]


def obb_gap(a, b):
    """Separating-axis gap of two rectangles a, b = (cx, cy, ang, hu, hv): negative when they overlap (the depth along the best axis), positive = a lower bound of the distance."""
    best = -1e9
    d = (b[0] - a[0], b[1] - a[1])
    for (r, ang) in ((a, a[2]), (a, a[2] + math.pi / 2), (b, b[2]), (b, b[2] + math.pi / 2)):
        ax = (math.cos(ang), math.sin(ang))
        def ext(o):
            ca, sa = math.cos(o[2]), math.sin(o[2])
            return abs(ca * ax[0] + sa * ax[1]) * o[3] + abs(-sa * ax[0] + ca * ax[1]) * o[4]
        gap = abs(d[0] * ax[0] + d[1] * ax[1]) - ext(a) - ext(b)
        if gap > best: best = gap
    return best


def point_in_obb(px, py, o, grow=0.0):
    ca, sa = math.cos(o[2]), math.sin(o[2])
    u = (px - o[0]) * ca + (py - o[1]) * sa; v = -(px - o[0]) * sa + (py - o[1]) * ca
    return abs(u) <= o[3] + grow and abs(v) <= o[4] + grow


class Ground:
    def __init__(self, path):
        self.z = np.load(path, mmap_mode='r')
        self.N = ms.LS_SIZE
    def at(self, x, y):
        fx = (np.asarray(x, np.float64) - ms.LS_CORNER) / ms.LS_QUAD_M; fy = (np.asarray(y, np.float64) - ms.LS_CORNER) / ms.LS_QUAD_M
        i0 = np.clip(np.floor(fx).astype(int), 0, self.N - 2); j0 = np.clip(np.floor(fy).astype(int), 0, self.N - 2)
        tx = np.clip(fx - i0, 0, 1); ty = np.clip(fy - j0, 0, 1)
        z = self.z
        return (z[j0, i0] * (1 - tx) * (1 - ty) + z[j0, i0 + 1] * tx * (1 - ty) + z[j0 + 1, i0] * (1 - tx) * ty + z[j0 + 1, i0 + 1] * tx * ty).astype(np.float64)


def load_roads(path):
    net = json.load(open(path))
    roads = Segs(16.0)
    for ri, r in enumerate(net['roads']):
        p = r['pts']
        if len(p) < 2: continue
        roads.add_polyline(p, r['width'] * 0.5 + SHOULDER.get(r['cls'], 0.0), ri)
    roads.build()
    pads = [(j['x'], j['y'], j['r']) for j in net.get('junctions', []) if len(j.get('arms', [])) >= 2]
    return net, roads, pads


class Pads:
    def __init__(self, pads, G=32.0):
        self.G = G; self.p = pads; self.g = collections.defaultdict(list)
        for k, (x, y, r) in enumerate(pads): self.g[(int(x // G), int(y // G))].append(k)
    def rect_clearance(self, cx, cy, ang, hu, hv):
        best = (1e9, -1)
        r = math.hypot(hu, hv) + 40.0
        ca, sa = math.cos(ang), math.sin(ang)
        for gx in range(int((cx - r) // self.G), int((cx + r) // self.G) + 1):
            for gy in range(int((cy - r) // self.G), int((cy + r) // self.G) + 1):
                for k in self.g.get((gx, gy), ()):
                    x, y, rad = self.p[k]
                    u = (x - cx) * ca + (y - cy) * sa; v = -(x - cx) * sa + (y - cy) * ca
                    d = math.hypot(max(abs(u) - hu, 0.0), max(abs(v) - hv, 0.0)) - rad
                    if d < best[0]: best = (d, k)
        return best


def load_water():
    rivers = Segs(32.0)
    p = os.path.join(GEN, 'kumaon_rivers.json')
    if os.path.exists(p):
        for ri, rv in enumerate(json.load(open(p))['rivers']):
            pts = rv['pts']
            w = np.mean([(q[3] if len(q) > 3 else 10.0) for q in pts]) * 0.5
            rivers.add_polyline(pts, w, ri)
    rivers.build()
    lakes = []
    p = os.path.join(GEN, 'kumaon_lakes.json')
    if os.path.exists(p):
        for lk in json.load(open(p))['lakes']:
            q = np.asarray(lk['pts'])
            lakes.append((q[:, 0].min(), q[:, 1].min(), q[:, 0].max(), q[:, 1].max(), q))
    return rivers, lakes


def in_lake(lakes, x, y):
    for (x0, y0, x1, y1, q) in lakes:
        if x0 <= x <= x1 and y0 <= y <= y1:
            inside = False; px, py = q[:, 0], q[:, 1]; j = len(q) - 1
            for i in range(len(q)):
                if (py[i] > y) != (py[j] > y) and x < (px[j] - px[i]) * (y - py[i]) / (py[j] - py[i] + 1e-12) + px[i]: inside = not inside
                j = i
            if inside: return True
    return False


class Grid:
    """Rectangles on a grid for overlap queries."""
    def __init__(self, G=24.0):
        self.G = G; self.g = collections.defaultdict(list); self.items = []
    def add(self, o, tag=None):
        k = len(self.items); self.items.append((o, tag))
        r = math.hypot(o[3], o[4]); G = self.G
        for gx in range(int((o[0] - r) // G), int((o[0] + r) // G) + 1):
            for gy in range(int((o[1] - r) // G), int((o[1] + r) // G) + 1):
                self.g[(gx, gy)].append(k)
        return k
    def near(self, o, reach=0.0):
        r = math.hypot(o[3], o[4]) + reach; G = self.G; out = set()
        for gx in range(int((o[0] - r) // G), int((o[0] + r) // G) + 1):
            for gy in range(int((o[1] - r) // G), int((o[1] + r) // G) + 1):
                out.update(self.g.get((gx, gy), ()))
        return out


def house_obbs(vill):
    out = []
    for mesh, arr in vill.items():
        hx, hy = KITS.get(mesh, (4.0, 4.0))
        for k, a in enumerate(arr):
            s = a[4]
            out.append((a[0], a[1], math.radians(a[3]), hx * s, hy * s, mesh, a[2]))
    return out


def sign_obbs(sg):
    out = []
    for mesh, arr in sg.items():
        m = re.match(r'SM_HTS_SignKit_Frame_W(\d+)_H(\d+)$', mesh)
        if m: hw = int(m.group(1)) / 20.0
        else:
            m = re.match(r'SM_HTS_SignKit_Shield_[A-Z]+_W(\d+)$', mesh)
            if not m: continue
            hw = int(m.group(1)) / 200.0
        for a in arr:
            ang = math.radians(a[3])
            out.append((a[0] + 0.04 * math.cos(ang), a[1] + 0.04 * math.sin(ang), ang, SIGN_THICK, hw, mesh, a[2]))
    return out


def load_trees(forest_dir):
    X = []; Y = []; S = []; M = []
    for f in sorted(glob.glob(os.path.join(forest_dir, 'forest_*.json'))):
        d = json.load(open(f))
        for mesh, arr in d.items():
            a = np.asarray(arr, np.float64).reshape(-1, 7)
            X.append(a[:, 0]); Y.append(a[:, 1]); S.append(a[:, 4]); M += [mesh] * len(a)
    return np.concatenate(X), np.concatenate(Y), np.concatenate(S), np.asarray(M)


class PointGrid:
    def __init__(self, x, y, G=16.0):
        self.G = G; self.x = x; self.y = y
        key = (np.floor(x / G).astype(np.int64) + 4096) * 100003 + (np.floor(y / G).astype(np.int64) + 4096)
        order = np.argsort(key, kind='stable'); self.order = order; ks = key[order]
        u, st = np.unique(ks, return_index=True)
        en = np.append(st[1:], len(ks))
        self.slices = {int(k): (int(a), int(b)) for k, a, b in zip(u, st, en)}
    def query(self, x0, y0, x1, y1):
        G = self.G; out = []
        for gx in range(int(math.floor(x0 / G)), int(math.floor(x1 / G)) + 1):
            for gy in range(int(math.floor(y0 / G)), int(math.floor(y1 / G)) + 1):
                s = self.slices.get((gx + 4096) * 100003 + (gy + 4096))
                if s: out.append(self.order[s[0]:s[1]])
        return np.concatenate(out) if out else np.zeros(0, np.int64)


def first(lst, n=5):
    return ', '.join('(%.0f,%.0f)' % (x, y) for (x, y) in lst[:n])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--net', default=os.path.join(GEN, 'kumaon_roads_prepared.json'))
    ap.add_argument('--villages', default=os.path.join(REG, 'villages_instances.json'))
    ap.add_argument('--signs', default=os.path.join(REG, 'signs_instances.json'))
    ap.add_argument('--gantry', default=os.path.join(REG, 'gantry_instances.json'))
    ap.add_argument('--forest', default=os.path.join(GEN, 'forest'))
    ap.add_argument('--ground', default=os.path.join(GEN, 'kumaon_carved_z.npy'))
    ap.add_argument('--base', default=os.path.join(GEN, 'kumaon_base_z.npy'))
    ap.add_argument('--rocks', default=os.path.join(GEN, 'rocks'))
    ap.add_argument('--what', default='houses,signs,gantries,trees,rocks')
    ap.add_argument('--json', default='')
    ap.add_argument('--tight', type=float, default=1.0, help='a house closer than this to a road edge is "tight" (m)')
    a = ap.parse_args()
    what = set(a.what.split(','))
    t0 = time.time()
    net, roads, pads_l = load_roads(a.net)
    pads = Pads(pads_l)
    rivers, lakes = load_water()
    print('%d road segments, %d pads, %d river segments, %d lakes (%.0f s)' % (len(roads.A), len(pads_l), len(rivers.A), len(lakes), time.time() - t0), flush=True)
    rep = collections.OrderedDict(); off = collections.defaultdict(list)
    houses = signs = []
    hgrid = Grid(24.0)
    if 'houses' in what or 'trees' in what or 'signs' in what or 'gantries' in what:
        houses = house_obbs(json.load(open(a.villages)))
        for k, h in enumerate(houses): hgrid.add(h, k)
    if 'houses' in what:
        g = Ground(a.ground); gb = Ground(a.base) if os.path.exists(a.base) else None
        c = collections.Counter(); ex = collections.defaultdict(list)
        for k, h in enumerate(houses):
            cx, cy, ang, hu, hv, mesh, z = h
            d, _ = roads.rect_clearance(cx, cy, ang, hu, hv)
            dp, _ = pads.rect_clearance(cx, cy, ang, hu, hv)
            d = min(d, dp)
            if d < 0: c['on a road or pad'] += 1; ex['on a road or pad'].append((cx, cy)); off['house_on_road'].append(k)
            elif d < a.tight: c['within %.1f m of a road edge' % a.tight] += 1
            dr, _ = rivers.rect_clearance(cx, cy, ang, hu, hv)
            if dr < 0.5 or any(in_lake(lakes, px, py) for (px, py) in corners(cx, cy, ang, hu, hv)): c['in water'] += 1; ex['in water'].append((cx, cy)); off['house_in_water'].append(k)
            gap_min = 1e9
            for j in hgrid.near(h, 1.0):
                if j <= k: continue
                gp = obb_gap(h, houses[j])
                if gp < 0: c['overlaps another house'] += 1; ex['overlaps another house'].append((cx, cy)); off['house_overlap'].append((k, j)); gap_min = min(gap_min, gp)
                elif gp < 0.5: c['touching another house (< 0.5 m)'] += 1
            pts = corners(cx, cy, ang, hu, hv) + [(cx, cy)]
            zz = g.at([p[0] for p in pts], [p[1] for p in pts])
            rng = float(zz.max() - zz.min())
            for lim in (1.0, 1.5, 2.0):
                if rng > lim: c['ground range under the footprint > %.1f m' % lim] += 1
            if rng > 1.5: off['house_steep'].append(k)
            if gb is not None:
                dz = np.abs(zz - gb.at([p[0] for p in pts], [p[1] for p in pts]))
                if dz.max() > 0.5: c['on a carved cut / fill face (carve changes the ground > 0.5 m)'] += 1
            floor_err = float(h[6] - zz.min())
            if floor_err < -0.5: c['floor 0.5 m or more under its lowest corner'] += 1
        rep['houses (%d)' % len(houses)] = (c, ex)
        print('houses done (%.0f s)' % (time.time() - t0), flush=True)
    sg = sign_obbs(json.load(open(a.signs))) if 'signs' in what else []
    gl = []
    if 'gantries' in what:
        for mesh, arr in json.load(open(a.gantry)).items():
            if mesh == 'SM_HTS_GantryLeg':
                for q in arr: gl.append((q[0], q[1], 0.0, GANTRY_LEG_R, GANTRY_LEG_R, mesh, q[2]))
    if 'signs' in what:
        c = collections.Counter(); ex = collections.defaultdict(list)
        sgrid = Grid(24.0)
        for k, s in enumerate(sg): sgrid.add(s, k)
        for k, s in enumerate(sg):
            cx, cy, ang, hu, hv, mesh, z = s
            d, _ = roads.rect_clearance(cx, cy, ang, hu, hv); dp, _ = pads.rect_clearance(cx, cy, ang, hu, hv); d = min(d, dp)
            if d < 0: c['board on a road or pad'] += 1; ex['board on a road or pad'].append((cx, cy)); off['sign_on_road'].append(k)
            elif d < 3.0 - 0.05: c['board closer than 3 m to a road edge'] += 1
            for j in hgrid.near(s, 2.0):
                if obb_gap(s, houses[j]) < 0.3: c['board overlaps / touches a house'] += 1; ex['board overlaps / touches a house'].append((cx, cy)); off['sign_house'].append((k, j)); break
            for j in sgrid.near(s, 2.0):
                if j > k and obb_gap(s, sg[j]) < 0.3: c['board overlaps / touches another board'] += 1; ex['board overlaps / touches another board'].append((cx, cy)); off['sign_sign'].append((k, j))
            dr, _ = rivers.rect_clearance(cx, cy, ang, hu, hv)
            if dr < 0.0: c['board in a river'] += 1
        rep['signs (%d boards)' % len(sg)] = (c, ex)
        print('signs done (%.0f s)' % (time.time() - t0), flush=True)
    if 'gantries' in what:
        c = collections.Counter(); ex = collections.defaultdict(list)
        for k, l in enumerate(gl):
            d, _ = roads.rect_clearance(l[0], l[1], 0.0, l[3], l[4]); dp, _ = pads.rect_clearance(l[0], l[1], 0.0, l[3], l[4]); d = min(d, dp)
            if d < 0: c['leg on a road or pad'] += 1; ex['leg on a road or pad'].append((l[0], l[1])); off['gantry_on_road'].append(k)
            elif d < 0.8: c['leg closer than 0.8 m to a road edge'] += 1
            for j in hgrid.near(l, 1.0):
                if obb_gap(l, houses[j]) < 0.5: c['leg overlaps / touches a house'] += 1; ex['leg overlaps / touches a house'].append((l[0], l[1])); off['gantry_house'].append((k, j)); break
        rep['gantry legs (%d)' % len(gl)] = (c, ex)
    if 'trees' in what:
        X, Y, S, M = load_trees(a.forest)
        print('%d trees loaded (%.0f s)' % (len(X), time.time() - t0), flush=True)
        pg = PointGrid(X, Y, 16.0)
        c = collections.Counter(); ex = collections.defaultdict(list)
        # the trees near a road: cell by cell, vectorised over the trees of the cell
        bad = np.zeros(len(X), np.int8)
        cells = set()
        for (gx, gy) in roads.cells: cells.add((gx, gy))
        G = roads.G
        for (gx, gy) in cells:
            ids = pg.query(gx * G, gy * G, (gx + 1) * G, (gy + 1) * G)
            if len(ids) == 0: continue
            idx = roads.near(gx * G - 6, gy * G - 6, (gx + 1) * G + 6, (gy + 1) * G + 6)
            A = roads.A[idx]; B = roads.B[idx]; Hh = roads.H[idx]
            d = B - A; L2 = np.maximum((d * d).sum(1), 1e-12)
            px = X[ids][:, None]; py = Y[ids][:, None]
            t = np.clip(((px - A[None, :, 0]) * d[None, :, 0] + (py - A[None, :, 1]) * d[None, :, 1]) / L2[None, :], 0.0, 1.0)
            dist = np.hypot(A[None, :, 0] + d[None, :, 0] * t - px, A[None, :, 1] + d[None, :, 1] * t - py) - Hh[None, :]
            dm = dist.min(1)
            bad[ids] = np.where(dm < 0.0, 2, np.where(dm < 1.0, 1, 0)).astype(np.int8) | bad[ids]
        n_in = int((bad == 2).sum()); n_edge = int((bad == 1).sum())
        c['trunk on a road surface (carriageway + shoulder)'] = n_in; c['trunk within 1 m of a road edge'] = n_edge
        ex['trunk on a road surface (carriageway + shoulder)'] = list(zip(X[bad == 2][:5], Y[bad == 2][:5]))
        off['tree_on_road'] = [int(i) for i in np.nonzero(bad == 2)[0][:2000]]
        # trees inside houses and boards
        nh = 0; ns = 0; exh = []; exs = []
        for h in houses:
            ids = pg.query(h[0] - 12, h[1] - 12, h[0] + 12, h[1] + 12)
            for i in ids:
                if point_in_obb(X[i], Y[i], h, 0.4): nh += 1; exh.append((X[i], Y[i]))
        for s in sg:
            ids = pg.query(s[0] - 6, s[1] - 6, s[0] + 6, s[1] + 6)
            for i in ids:
                if point_in_obb(X[i], Y[i], s, 0.8): ns += 1; exs.append((X[i], Y[i]))
        c['trunk inside a house footprint (+0.4 m)'] = nh; ex['trunk inside a house footprint (+0.4 m)'] = exh
        c['trunk inside a board footprint (+0.8 m)'] = ns; ex['trunk inside a board footprint (+0.8 m)'] = exs
        rep['trees (%d)' % len(X)] = (c, ex)
    if 'rocks' in what:
        c = collections.Counter(); ex = collections.defaultdict(list); n = 0
        for f in sorted(glob.glob(os.path.join(a.rocks, 'rocks_*.json'))):
            for mesh, arr in json.load(open(f)).items():
                r0 = ROCK_R.get(mesh, 1.0)
                for q in arr:
                    n += 1; r = r0 * q[4] * 0.8
                    if r < 1.0 and mesh.startswith('RK_Group'): continue
                    d, _ = roads.point_clearance(q[0], q[1], 10.0)
                    if d < r - 0.01 * 0 and d < 8.0:
                        if d - r < 0.0 and d < r * 0.5: c['rock centre within half a radius of a road edge or on it'] += 1; ex['rock centre within half a radius of a road edge or on it'].append((q[0], q[1]))
                        if d < r: c['rock body (0.8 x radius) reaches the road edge'] += 1
                        if d < 0: c['rock centre on the road surface'] += 1; ex['rock centre on the road surface'].append((q[0], q[1]))
                    for j in hgrid.near((q[0], q[1], 0.0, 0.1, 0.1), r + 6.0):
                        h = houses[j]
                        ca, sa = math.cos(h[2]), math.sin(h[2]); u = (q[0] - h[0]) * ca + (q[1] - h[1]) * sa; v = -(q[0] - h[0]) * sa + (q[1] - h[1]) * ca
                        if math.hypot(max(abs(u) - h[3], 0.0), max(abs(v) - h[4], 0.0)) < r:
                            c['rock body reaches a house'] += 1; ex['rock body reaches a house'].append((q[0], q[1])); break
        rep['rocks (%d)' % n] = (c, ex)
    print()
    for title, (c, ex) in rep.items():
        print('== %s' % title)
        if not c: print('   nothing found')
        for k, v in c.items():
            print('   %-72s %7d   %s' % (k, v, first(ex.get(k, []))))
    if a.json:
        json.dump({k: v for k, v in off.items()}, open(a.json, 'w'))
    print('done in %.0f s' % (time.time() - t0))


if __name__ == '__main__':
    main()
