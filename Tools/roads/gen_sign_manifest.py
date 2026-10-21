"""Region sign manifest generator (offline, numpy only). One region = one game map. Everything is data driven: a new region needs only its OSM data, its prepared road network and its carved ground.

    python -I Tools/roads/gen_sign_manifest.py --region uttarakhand (--tag r23 | --net F --ground F) [--osm DIR|FILE] [--out DIR] [--kit DIR] [--hindi auto|off] [--overrides F] [--bbox x0,y0,x1,y1]

INPUT   Data/Regions/regions.json                     region centre (lat, lon), h_scale (game metres = real metres / h_scale; game axes x east, y south, z up)
        OSM (Overpass JSON, tiles or one file)        place nodes (city / town / village ..., name, name:hi, population, wikidata, ele), road ways (ref, name), admin relations (district HQ = admin_centre)
        prepared network  scratch/dev_out/net_prepared_*.json   roads {uid, cls, width, bridge, tunnel, pts, [ref], [name]}, junctions {x, y, z, r, arms [[uid, side]]}
        carved ground     scratch/dev_out/carved_*.r16          8129 x 8129 uint16, 2 m, vertex (0,0) at x = y = -8128 (game z = 400 + (v - 32768) * 160 / 12800)
        sign kit          Data/Furniture/SignKit/kit_manifest.json   (Tools/blender/make_sign_kit.py)
        optional          rivers / lakes (Data/Generated/<region>_rivers.json ...), Data/Regions/<id>/signs_overrides.json
OUTPUT  <out>/signs_manifest.json     every sign: type (dir | town | route), x, y, z, yaw_deg, lines, dests (name, name_hi, km, arrow ...), frame mesh, w, h, junction, road, ref
        <out>/signs_instances.json    {kit mesh: [[x, y, z, yaw, sx, sy, sz], ...]} game metres / degrees: frames + letters + arrows + words of every sign (HtsMapBuildLibrary.SpawnInstancedFromJson format)
        <out>/signs_cells.json        the same instances grouped per cell {cell_m, cells: [{cx, cy, x, y, z, signs, instances, meshes: {mesh: [rows]}}]}: one actor per cell, one HISM component per mesh
        <out>/hindi_words.json        outlines of the Hindi words used (input of make_sign_kit.build_words); <out>/signs_report.json  counts, failures, warnings
RULES   left verge of the direction of travel, face toward the approaching traffic; direction boards 80-150 m before a junction of NH / SH (and big MDR); town boards at the town limits; route shields after
        junctions where two numbered routes meet + reassurance markers along NH / SH; >= 3 m from every road edge, not on bridges / tunnels, posts on the carved ground (no cut face), not in water.
KM      real km = game metres x h_scale / 1000 x km_scale (km_scale 1.0 = the odometer / job rule, producer decision 2026-10-21)."""
import argparse, collections, glob, gzip, hashlib, json, math, os, re, subprocess, sys, time, unicodedata
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import signlib as sl
import signlayout as lay

ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))                 # .../HimalayanTruckSim
WORK = os.path.abspath(os.path.join(ROOT, '..'))                       # D:/HimalayanTruckSim_UE
log = sl.log


# ================================================================================ region + projection
class Region:
    """Equirectangular projection around the region centre (the same maths as Tools/kumaon/geo.py, centre per region): < 0.3 % scale error over a 309 km map."""
    def __init__(self, rid, lat0, lon0, h_scale=19.0, km_scale=1.0, v_scale=10.0):
        self.id = rid; self.lat0 = lat0; self.lon0 = lon0; self.h = h_scale; self.km_scale = km_scale; self.v = v_scale; self.districts = set()
        self.m_lat = 110574.0; self.m_lon = 111320.0 * math.cos(math.radians(lat0))

    def to_game(self, lat, lon):
        lat = np.asarray(lat, np.float64); lon = np.asarray(lon, np.float64)
        return (lon - self.lon0) * self.m_lon / self.h, -(lat - self.lat0) * self.m_lat / self.h

    def inside(self, x, y, margin=0.0):
        return abs(x) <= 8128.0 - margin and abs(y) <= 8128.0 - margin


def load_region(regions_path, rid, center=None, h_scale=None):
    h = h_scale; v = 10.0
    lat0, lon0 = center if center else (None, None)
    if os.path.exists(regions_path):
        d = json.load(open(regions_path, encoding='utf-8'))
        h = h or d.get('h_scale', 19.0)
        v = d.get('v_scale', 10.0)
        r = d.get('regions', {}).get(rid)
        if r and not center: lat0, lon0 = r['center']
    if lat0 is None: raise SystemExit('region %r not found in %s and no --center given' % (rid, regions_path))
    reg = Region(rid, lat0, lon0, h or 19.0, 1.0, v)
    if os.path.exists(regions_path):
        reg.districts = {fold(n.replace(' district', '')) for n in (json.load(open(regions_path, encoding='utf-8')).get('regions', {}).get(rid, {}).get('districts') or [])}
    return reg


# ================================================================================ OSM readers (Overpass JSON, tiles or one file)
def _open_json(path):
    op = gzip.open if path.endswith('.gz') else open
    with op(path, 'rt', encoding='utf-8') as f:
        return json.load(f)


def osm_files(src, prefixes):
    """Files of a tile directory whose name starts with one of the prefixes (roads_*, places_*, water_*, admin*), or the single file given."""
    if os.path.isfile(src): return [src]
    out = []
    for fn in sorted(os.listdir(src)):
        low = fn.lower()
        if any(low.startswith(p) for p in prefixes) and (low.endswith('.json') or low.endswith('.json.gz') or low.endswith('.geojson')): out.append(os.path.join(src, fn))
    return out


def _one_per_line(path):
    """True for the layout of Tools/osm/pbf_extract.py: a header, then ONE element per line ('{"type":...},'), then the closing brackets."""
    op = gzip.open if path.endswith('.gz') else open
    with op(path, 'rt', encoding='utf-8') as fh:
        head = [fh.readline() for _ in range(6)]
    if not any('"elements"' in h for h in head): return False
    for h in head:
        if h.startswith('{"type"'):
            try: json.loads(h.rstrip().rstrip(',')); return True
            except ValueError: return False
    return False


def osm_elements(files):
    """Yields Overpass-style elements {type, id, lat, lon, tags, geometry, members}; GeoJSON features are converted. Files of the pbf_extract layout (the 200 MB roads.json of a region) are read line by line."""
    for f in files:
        if _one_per_line(f):
            op = gzip.open if f.endswith('.gz') else open
            with op(f, 'rt', encoding='utf-8') as fh:
                for ln in fh:
                    if ln.startswith('{"type"'): yield json.loads(ln.rstrip().rstrip(','))
            continue
        d = _open_json(f)
        if isinstance(d, dict) and 'elements' in d:
            for e in d['elements']: yield e
        elif isinstance(d, dict) and d.get('type') == 'FeatureCollection':
            for i, ft in enumerate(d['features']):
                g = ft.get('geometry') or {}; tags = ft.get('properties') or {}
                if g.get('type') == 'Point':
                    yield dict(type='node', id=ft.get('id', i), lat=g['coordinates'][1], lon=g['coordinates'][0], tags=tags)
                elif g.get('type') == 'LineString':
                    yield dict(type='way', id=ft.get('id', i), tags=tags, geometry=[dict(lat=c[1], lon=c[0]) for c in g['coordinates']])
        else:
            raise SystemExit('unknown OSM file format: ' + f)


def is_latin(s):
    return bool(s) and sum(1 for c in s if c.isalpha() and ord(c) < 0x250) >= 0.8 * max(1, sum(1 for c in s if c.isalpha()))


def latin_name(tags):
    for k in ('name:en', 'name', 'int_name', 'alt_name', 'name:en-Latn'):
        v = (tags.get(k) or '').split(';')[0].strip()
        if v and is_latin(v): return v
    return None


def slug(s):
    return re.sub(r'[^A-Za-z0-9]', '', s)


def fold(s):
    """Match key of a place name: diacritics stripped, lower case, letters and digits only (an a with a macron matches a plain a)."""
    t = ''.join(c for c in unicodedata.normalize('NFKD', s or '') if not unicodedata.combining(c)).lower()
    return re.sub(r'[^a-z0-9]+', ' ', t).strip()


def find_generated(region_id, suffix):
    """Data/Generated/<region>/*<suffix> (the old Kumaon map keeps its files directly in Data/Generated)."""
    base = os.path.join(ROOT, 'Data', 'Generated')
    for d in [os.path.join(base, region_id)] + ([base] if region_id.startswith('kumaon') else []):
        c = sorted(glob.glob(os.path.join(d, '*' + suffix)))
        if c: return c[0]
    return None


def osm_water(region, src):
    """Rivers (waterway = river / canal, width from the tag or 12 m, game width = real / 3 clamped to 5-24 m like the map pipeline) and lakes (closed natural = water ways) from the OSM water file(s)."""
    files = osm_files(src, ('water',)) if os.path.isdir(src) else []
    rivers = []; lakes = []
    for e in osm_elements(files):
        if e.get('type') != 'way': continue
        t = e.get('tags') or {}
        gm = e.get('geometry')
        if not gm or len(gm) < 3: continue
        x, y = region.to_game([q['lat'] for q in gm], [q['lon'] for q in gm])
        if t.get('waterway') in ('river', 'canal'):
            try: real = float(re.sub(r'[^0-9.]', '', (t.get('width') or '').split(';')[0]) or 0) or (30.0 if t['waterway'] == 'river' else 12.0)
            except ValueError: real = 30.0
            wd = min(24.0, max(5.0, real / 3.0))
            rivers.append(dict(pts=[[float(a), float(b), 0.0, wd] for a, b in zip(x, y)]))
        elif t.get('natural') == 'water' and gm[0] == gm[-1] and len(gm) >= 4:
            xs = np.asarray(x); ys = np.asarray(y)
            area = 0.5 * abs(float(np.sum(xs[:-1] * ys[1:] - xs[1:] * ys[:-1])))
            if area > 2000.0: lakes.append(dict(pts=[[float(a), float(b)] for a, b in zip(x, y)]))
    log('water from OSM: %d river ways, %d lakes' % (len(rivers), len(lakes)))
    return rivers, lakes


class Places:
    """Place nodes of the region with an importance (1 = district HQ / big city ... 4 = not a destination).
    overrides (Data/Regions/<region>/signs_overrides.json): {"importance": {"Srinagar": 1, ...}, "hindi": {"Gopeshwar": "<devanagari>"}, "skip": ["Name", ...]}, names matched without diacritics / case."""
    TYPES = ('city', 'town', 'village', 'hamlet', 'suburb')

    def __init__(self, region, osm_src, admin_src=None, overrides=None):
        t0 = time.time()
        ov = overrides or {}
        imp_ov = {fold(k): int(v) for k, v in (ov.get('importance') or {}).items()}
        hi_ov = {fold(k): v for k, v in (ov.get('hindi') or {}).items()}
        skip = {fold(k) for k in (ov.get('skip') or [])}
        files = osm_files(osm_src, ('places',)) if os.path.isdir(osm_src) else [osm_src]
        hq = set()
        if admin_src:
            for f in osm_files(admin_src, ('admin',)):
                for e in osm_elements([f]):
                    if e.get('type') == 'relation' and e.get('tags', {}).get('admin_level') in ('4', '5', '6'):
                        for m in e.get('members', []):
                            if m.get('role') == 'admin_centre' and m.get('type') == 'node': hq.add(m['ref'])
        raw = []
        for e in osm_elements(files):
            if e.get('type') != 'node': continue
            t = e.get('tags') or {}
            pt = t.get('place')
            if pt not in self.TYPES: continue
            nm = latin_name(t)
            if not nm: continue
            nm = lay.Kit.clean(nm)                                  # the board alphabet: no diacritics
            if nm.isupper() and len(nm) > 3: nm = nm.title()
            if not nm or fold(nm) in skip: continue
            x, y = region.to_game(e['lat'], e['lon'])
            if not region.inside(float(x), float(y), 40.0): continue
            try: pop = int(re.sub(r'[^0-9]', '', (t.get('population') or '0').split(';')[0]) or 0)
            except ValueError: pop = 0
            if pop > 3000000: pop = 0                               # typing errors in the tag (a village of ten million)
            hi = (t.get('name:hi') or t.get('name:ne') or '').split(';')[0].strip() or None          # Devanagari: Hindi, in Nepal the Nepali name
            raw.append(dict(id=e['id'], name=nm, hi=hi, type=pt, population=pop, wikidata=t.get('wikidata'), ele=t.get('ele'),
                            hq=(e['id'] in hq) or (pt in ('city', 'town') and fold(nm) in region.districts), x=float(x), y=float(y), lat=e['lat'], lon=e['lon']))
        # an override applies to THE place of that name (the most important one), not to every hamlet that carries the same name
        rank = {'city': 0, 'town': 1, 'suburb': 2, 'village': 3, 'hamlet': 4}
        keys = set(imp_ov) | set(hi_ov); best = {}
        for p in raw:
            p['importance'] = self.importance(p)
            k = fold(p['name'])
            if k in keys:
                sk = (p['importance'], rank.get(p['type'], 9), -p['population'])
                if k not in best or sk < best[k][0]: best[k] = (sk, p)
        for k, (sk, p) in best.items():
            if k in imp_ov: p['importance'] = imp_ov[k]
            if k in hi_ov: p['hi'] = hi_ov[k]
        # one place per name within 3 km: the most important one
        raw.sort(key=lambda p: (p['importance'], -p['population']))
        keep = []; seen = collections.defaultdict(list)
        for p in raw:
            k = fold(p['name'])
            if any(math.hypot(p['x'] - q[0], p['y'] - q[1]) < 3000.0 / region.h for q in seen[k]): continue          # the same name within 3 real km: one place
            seen[k].append((p['x'], p['y'])); keep.append(p)
        self.all = keep
        log('places: %d with a Latin name inside the map (%s), importance %s, %d overrides (%.1f s)' % (len(keep), dict(collections.Counter(p['type'] for p in keep)),
                                                                                                         dict(sorted(collections.Counter(p['importance'] for p in keep).items())), len(imp_ov), time.time() - t0))

    @staticmethod
    def importance(p):
        """1 = district HQ / city of 30 000+ (or a city without a population tag), 2 = other cities and every town, 3 = village of 5 000+, 4 = not a destination. The OSM extract of this project keeps
        no wikidata tag, the admin relations carry no admin_centre node (the HQ is the city / town named like its district) and most towns have no population tag, so the type decides;
        Data/Regions/<region>/signs_overrides.json corrects single places."""
        t, pop = p['type'], p['population']
        if p['hq']: return 1
        if t == 'city': return 1 if (pop >= 30000 or pop == 0) else 2
        if t == 'town': return 2
        if t == 'village': return 3 if pop >= 5000 else 4
        return 4


def hindi_key(latin, hindi):
    return slug(latin)[:20] + '_' + hashlib.sha1(unicodedata.normalize('NFC', hindi).encode('utf-8')).hexdigest()[:4]


def shape_hindi(texts, cache_path):
    """texts {key: hindi string} -> outlines {key: {script, width, height, baseline, loops}} (px at em 100, y down) with Windows' own shaping (Tools/blender/hindi_outlines.ps1).
    Cached in cache_path; returns what it could shape ({} when PowerShell / WPF is not available)."""
    cache = json.load(open(cache_path, encoding='utf-8')) if os.path.exists(cache_path) else {}
    need = {k: t for k, t in texts.items() if k not in cache}
    if need:
        ps1 = next((c for c in (os.path.join(HERE, 'hindi_outlines.ps1'), os.path.join(ROOT, 'Tools', 'blender', 'hindi_outlines.ps1'), os.path.join(HERE, '..', 'blender', 'hindi_outlines.ps1'))
                    if os.path.exists(c)), None)
        if ps1 is None:
            log('WARNING: hindi_outlines.ps1 not found: Latin only'); return {}
        tmp_in = cache_path + '.in.json'; tmp_out = cache_path + '.out.json'
        json.dump([dict(key=k, text=t) for k, t in need.items()], open(tmp_in, 'w', encoding='utf-8'), ensure_ascii=False)
        try:
            r = subprocess.run(['powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', ps1, tmp_in, tmp_out], capture_output=True, text=True, timeout=900)
            if r.returncode == 0 and os.path.exists(tmp_out):
                cache.update(json.load(open(tmp_out, encoding='utf-8')))
            else:
                log('WARNING: Hindi shaping failed (%s): Latin only' % (r.stderr or r.stdout)[:200])
        except Exception as ex:
            log('WARNING: Hindi shaping not available (%r): Latin only' % ex)
        for f in (tmp_in, tmp_out):
            if os.path.exists(f): os.remove(f)
        os.makedirs(os.path.dirname(cache_path), exist_ok=True)
        json.dump(cache, open(cache_path, 'w', encoding='utf-8'), ensure_ascii=False)
    return {k: cache[k] for k in texts if k in cache}


def word_entry(key, w):
    xs = [p[0] for L in w['loops'] for p in L]; ys = [p[1] for L in w['loops'] for p in L]
    base = w['baseline']
    ink = [min(xs) / 100.0, max(xs) / 100.0, (base - max(ys)) / 100.0, (base - min(ys)) / 100.0] if xs else [0, 0, 0, 0]
    return dict(mesh='SM_HTS_SignWord_hi_' + key, width=round(w['width'] / 100.0, 4), ink=[round(v, 4) for v in ink])


# ================================================================================ OSM road refs -> prepared roads
class RefMatcher:
    """Gives every prepared road its OSM ref / name by sampling points along it and voting for the nearest OSM way (<= max_d m) that has a ref."""
    def __init__(self, region, osm_src):
        t0 = time.time()
        files = osm_files(osm_src, ('roads',)) if os.path.isdir(osm_src) else [osm_src]
        A = []; B = []; W = []; self.ways = []
        for e in osm_elements(files):
            if e.get('type') != 'way': continue
            t = e.get('tags') or {}
            if 'highway' not in t or not (t.get('ref') or t.get('name')): continue
            g = e.get('geometry')
            if not g or len(g) < 2: continue
            x, y = region.to_game([p['lat'] for p in g], [p['lon'] for p in g])
            wi = len(self.ways); self.ways.append((sl.norm_ref(t.get('ref')), (t.get('name') or '').strip(), t['highway']))
            for k in range(len(x) - 1):
                A.append((x[k], y[k])); B.append((x[k + 1], y[k + 1])); W.append(wi)
        self.A = np.asarray(A).reshape(-1, 2); self.B = np.asarray(B).reshape(-1, 2); self.W = np.asarray(W)
        CELL = 64.0; self.CELL = CELL
        cells = collections.defaultdict(list)
        for k in range(len(self.A)):
            x0, x1 = sorted((self.A[k, 0], self.B[k, 0])); y0, y1 = sorted((self.A[k, 1], self.B[k, 1]))
            for gx in range(int((x0 - 12) // CELL), int((x1 + 12) // CELL) + 1):
                for gy in range(int((y0 - 12) // CELL), int((y1 + 12) // CELL) + 1):
                    cells[(gx, gy)].append(k)
        self.cells = {k: np.asarray(v) for k, v in cells.items()}
        log('OSM ways with a ref or name: %d (%d segments) (%.1f s)' % (len(self.ways), len(self.A), time.time() - t0))

    def match(self, net, max_d=14.0):
        n_ref = 0
        for u, r in net.roads.items():
            if r['cls'] > 2 and not r['ref']: continue
            P = r['P'][:, :2]
            L = r['len']
            ss = np.arange(0.0, L + 1e-6, max(25.0, L / 20.0)) if L > 0 else np.array([0.0])
            pts = np.stack([np.interp(ss, r['cum'], P[:, 0]), np.interp(ss, r['cum'], P[:, 1])], 1)
            votes = collections.Counter(); nv = 0
            for p in pts:
                idx = self.cells.get((int(p[0] // self.CELL), int(p[1] // self.CELL)))
                if idx is None: continue
                a = self.A[idx]; b = self.B[idx]; ab = b - a; L2 = np.maximum((ab ** 2).sum(1), 1e-9)
                t = np.clip(((p - a) * ab).sum(1) / L2, 0, 1)
                d = np.hypot(*(p - (a + t[:, None] * ab)).T)
                k = int(np.argmin(d))
                if d[k] <= max_d:
                    ref, name, hw = self.ways[int(self.W[idx[k]])]
                    votes[(ref, name)] += 1; nv += 1
            if not nv: continue
            (ref, name), c = votes.most_common(1)[0]
            if c >= 0.4 * len(pts):
                if not r['ref'] and ref: r['ref'] = ref; n_ref += 1
                if not r['name'] and name: r['name'] = name
        log('refs set from OSM ways: %d roads' % n_ref)


# ================================================================================ planning
def arrow_of(theta):
    a = abs(theta)
    if a < 22: return 'U'
    if a < 62: return 'UR' if theta > 0 else 'UL'
    return 'R' if theta > 0 else 'L'


def top_reason(pl, f0):
    """The failure reason that stopped most candidate spots of the search that just failed (pl.fail before = f0)."""
    d = pl.fail - f0
    return d.most_common(1)[0][0] if d else 'no candidate spot'


def arm_ok(net, J, u, s):
    """False when the road end of arm (u, s) is not at its junction (more than 1.5 x the pad radius, at least 40 m, away): the prepared network has such arms (about 2 % in run uk1) and a chain
    built from the junction centre would jump over a gap that has no road, so no sign is planned on them."""
    jn = net.J[J]; p = net.roads[u]['P'][0 if s == 0 else -1]
    return math.hypot(p[0] - jn['x'], p[1] - jn['y']) <= max(1.5 * jn.get('r', 0.0), 40.0)


class Planner:
    def __init__(self, net, att, region):
        self.net = net; self.att = att; self.region = region
        self.P = len(att)
        self.Dmat = np.stack([a['D'] for a in att]).astype(np.float32) if att else np.zeros((0, net.nn), np.float32)
        self.imp = np.array([a['imp'] for a in att], np.int16)
        self.road_places = collections.defaultdict(list)
        for i, a in enumerate(att): self.road_places[a['uid']].append(i)
        self.armdir = {}
        self.min_main_exits = 1

    def arm_dir(self, u, s):
        k = (u, s)
        if k not in self.armdir: self.armdir[k] = self.net.arm_dir(u, s)
        return self.armdir[k]

    def junction_matrix(self, J):
        """via[a, p] = distance from junction J to place p leaving through arm a (game m); best arm per place."""
        net = self.net
        arms = [tuple(a) for a in net.J[J]['arms']]
        via = np.full((len(arms), self.P), np.inf, np.float32)
        for ai, (u, s) in enumerate(arms):
            r = net.roads[u]
            via[ai] = r['len'] + self.Dmat[:, net.node_of[(u, 1 - s)]]
            for pi in self.road_places.get(u, ()):
                a = self.att[pi]
                via[ai, pi] = (a['arc'] if s == 0 else r['len'] - a['arc']) + a['delta']
        return arms, via

    def plan_direction(self, J, ia, arms, via, dest_imp_max=3):
        """Lines for the approach arm ia of junction J, or None. Returns list of dict(name, imp, dist, exit, theta, arrow, pi)."""
        net = self.net
        self.why = None
        if self.P == 0: self.why = 'no destination place attached to the network'; return None
        best = np.argmin(via, axis=0); bd = via[best, np.arange(self.P)]
        ta = self.arm_dir(*arms[ia]); ta = (-ta[0], -ta[1])
        prim = []; far = []
        for ei in range(len(arms)):
            if ei == ia: continue
            idx = np.where((best == ei) & np.isfinite(bd) & (self.imp <= dest_imp_max))[0]
            if len(idx) == 0: continue
            idx = idx[np.argsort(bd[idx], kind='stable')]
            te = self.arm_dir(*arms[ei])
            theta = math.degrees(math.atan2(ta[0] * te[1] - ta[1] * te[0], ta[0] * te[0] + ta[1] * te[1]))
            p1 = next((i for i in idx if self.imp[i] <= 2), None)
            if p1 is None: p1 = next((i for i in idx if self.imp[i] == 3), None)
            if p1 is None: continue
            prim.append(dict(pi=int(p1), name=self.att[p1]['name'], imp=int(self.imp[p1]), dist=float(bd[p1]), exit=arms[ei], theta=theta))
            p2 = next((i for i in idx if self.imp[i] == 1 and bd[i] >= 1.35 * bd[p1] and self.att[i]['name'] != self.att[p1]['name']), None)
            if p2 is not None: far.append(dict(pi=int(p2), name=self.att[p2]['name'], imp=1, dist=float(bd[p2]), exit=arms[ei], theta=theta))
        if not prim: self.why = 'no exit reaches a destination place'; return None
        prim = [d for d in prim if net.roads[d['exit'][0]]['cls'] <= 2 or d['imp'] <= 2]
        if sum(1 for d in prim if net.roads[d['exit'][0]]['cls'] <= 2) < self.min_main_exits or len(prim) < 2:
            self.why = 'fewer than %d NH / SH / MDR exits (or fewer than two exits) reach a destination' % self.min_main_exits; return None
        prim.sort(key=lambda d: (d['imp'], d['dist']))
        chosen = prim[:3]
        ahead = [d for d in prim if abs(d['theta']) < 22]
        if ahead and ahead[0] not in chosen: chosen = [ahead[0]] + chosen[:2]
        if len(chosen) < 3:
            ex = [c['exit'] for c in chosen]
            far.sort(key=lambda d: (d['dist'] if d['exit'] in ex else 1e9))
            for d in far:
                if len(chosen) >= 3: break
                if d['name'] not in [c['name'] for c in chosen] and d['exit'] in ex: chosen.append(d)
        for d in chosen: d['arrow'] = arrow_of(d['theta'])
        chosen.sort(key=lambda d: (d['theta'], d['dist']))
        return chosen


# ================================================================================ main
def parse_args(argv):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--region', required=True)
    ap.add_argument('--regions', default=os.path.join(ROOT, 'Data', 'Regions', 'regions.json'))
    ap.add_argument('--center', nargs=2, type=float, default=None, help='lat lon (overrides regions.json; for old data)')
    ap.add_argument('--net', default=None, help='prepared network json (roads + junctions)')
    ap.add_argument('--ground', default=None, help='carved ground .r16')
    ap.add_argument('--tag', default=None, help='shortcut for --net / --ground: a pipeline run tag, e.g. t17 = scratch/uk_out/t17/net_prepared.json + carved.r16, or r23 = scratch/dev_out/net_prepared_r23.json + carved_r23.r16')
    ap.add_argument('--osm', default=None, help='OSM folder of the region (default Data/Raw/osm/<region>: places.json, roads.json, water.json, admin.json) or one Overpass json')
    ap.add_argument('--admin', default=None, help='OSM admin relations (district HQ); default: <osm>/admin*.json or admin.json next to --osm')
    ap.add_argument('--overrides', default=None, help='signs_overrides.json (importance / Hindi / skip per place name); default: <regions dir>/<region>/signs_overrides.json when it exists')
    ap.add_argument('--roads-meta', default=None, help='optional roads json with uid / ref / name (e.g. kumaon_roads.json); else refs come from the OSM ways')
    ap.add_argument('--rivers', default=None); ap.add_argument('--lakes', default=None)
    ap.add_argument('--kit', default=os.path.join(ROOT, 'Data', 'Furniture', 'SignKit'))
    ap.add_argument('--out', default=None)
    ap.add_argument('--hindi', default='auto', choices=['auto', 'off'])
    ap.add_argument('--km-scale', type=float, default=1.0)
    ap.add_argument('--bbox', default=None, help='x0,y0,x1,y1 game metres: only plan signs inside (development)')
    ap.add_argument('--no-route-markers', action='store_true')
    ap.add_argument('--cell-m', type=float, default=1000.0, help='cell size (game m) of signs_cells.json: the instances grouped per cell, one actor per cell with one HISM component per mesh')
    ap.add_argument('--min-main-exits', type=int, default=1, help='a direction board needs at least two exits that reach a destination, this many of them on NH / SH / MDR (1: an NH / SH meeting a side road to a town gets a board too; 2: only junctions of three numbered roads)')
    ap.add_argument('--marker-spacing', default='NH:1200,SH:2000')
    ap.add_argument('--parts', action='store_true', help='also write the kit parts of every sign into the manifest')
    return ap.parse_args(argv)


def run(argv):
    t0 = time.time()
    try: sys.stdout.reconfigure(encoding='utf-8', errors='replace')
    except Exception: pass
    a = parse_args(argv)
    if a.tag:                                       # a pipeline run: scratch/uk_out/<tag>/{net_prepared.json, carved.r16} (run_gen_region.sh) or scratch/dev_out/{net_prepared_<tag>.json, carved_<tag>.r16}
        sc = os.path.join(WORK, 'scratch')
        for n_, g_ in ((os.path.join(sc, 'uk_out', a.tag, 'net_prepared.json'), os.path.join(sc, 'uk_out', a.tag, 'carved.r16')),
                       (os.path.join(sc, 'dev_out', 'net_prepared_%s.json' % a.tag), os.path.join(sc, 'dev_out', 'carved_%s.r16' % a.tag))):
            if os.path.exists(n_) and os.path.exists(g_):
                a.net = a.net or n_; a.ground = a.ground or g_
                break
    a.osm = a.osm or os.path.join(ROOT, 'Data', 'Raw', 'osm', a.region)
    if not (a.net and a.ground): raise SystemExit('--net and --ground (or --tag) are required')
    for f in (a.net, a.ground, a.osm):
        if not os.path.exists(f): raise SystemExit('not found: ' + f)
    region = load_region(a.regions, a.region, a.center)
    region.km_scale = a.km_scale
    out = a.out or os.path.join(ROOT, 'Data', 'Regions', a.region)
    os.makedirs(out, exist_ok=True)
    kit = lay.Kit(a.kit)
    admin = a.admin
    if admin is None:
        base = a.osm if os.path.isdir(a.osm) else os.path.dirname(a.osm)
        admin = base if osm_files(base, ('admin',)) else None
    ovp = a.overrides or os.path.join(os.path.dirname(a.regions), a.region, 'signs_overrides.json')
    overrides = json.load(open(ovp, encoding='utf-8')) if os.path.exists(ovp) else {}
    if overrides: log('overrides: %s' % ovp)
    places = Places(region, a.osm, admin, overrides)
    net = sl.Net(a.net, a.roads_meta, defer_refs=True)
    missing = sum(1 for r in net.roads.values() if r['cls'] <= 1 and not r['ref'])
    if missing:
        RefMatcher(region, a.osm).match(net)
    net.inherit_refs()
    net.bridge_gaps()
    # places on the network; only importance <= 3 are destinations
    cand = [dict(p, importance=p['importance'], type=p['type']) for p in places.all if p['importance'] <= 3]
    att = sl.attach_places(net, cand)
    log('places attached to the network: %d of %d (importance <= 3)' % (len(att), len(cand)))
    near100 = sum(1 for x in att if x['delta'] <= 100.0)
    # Hindi words of every destination place
    words = {}
    hindi_all = {}
    if a.hindi != 'off':
        texts = {}
        for x in att:
            if x['p'].get('hi'): texts[hindi_key(x['name'], x['p']['hi'])] = unicodedata.normalize('NFC', x['p']['hi'])
        hindi_all = shape_hindi(texts, os.path.join(out, 'hindi_cache.json'))
        for k, w in hindi_all.items(): words[k] = word_entry(k, w)
        kit.words.update(words)
        log('Hindi words shaped: %d of %d' % (len(hindi_all), len(texts)))
    for x in att:
        hi = x['p'].get('hi')
        x['hi_key'] = hindi_key(x['name'], hi) if hi and hindi_key(x['name'], hi) in words else None
    ground = sl.Ground(a.ground)
    rivers = a.rivers or find_generated(a.region, '_rivers.json')                    # the map pipeline's own rivers / lakes when they exist (they are what the game water uses) ...
    lakes = a.lakes or find_generated(a.region, '_lakes.json')
    if (rivers is None or lakes is None) and os.path.isdir(a.osm):                    # ... else straight from the OSM water file
        rv, lk = osm_water(region, a.osm)
        rivers = rivers or rv; lakes = lakes or lk
    water = sl.Water(rivers, lakes)
    pl = sl.Placer(net, ground, water)
    planner = Planner(net, att, region)
    planner.min_main_exits = a.min_main_exits
    bbox = [float(v) for v in a.bbox.split(',')] if a.bbox else None
    def in_box(x, y): return bbox is None or (bbox[0] <= x <= bbox[2] and bbox[1] <= y <= bbox[3])
    km_f = region.h / 1000.0 * region.km_scale
    signs = []; stats = collections.Counter(); unplaced = []
    # ---------------------------------------------------------------- direction boards
    log('--- direction boards')
    jobs = []
    for J in range(len(net.J)):
        jn = net.J[J]
        if not in_box(jn['x'], jn['y']): continue
        arms_all = [tuple(x) for x in jn['arms']]
        if len(arms_all) < 3 or not any(net.roads[u]['cls'] <= 2 for u, s in arms_all): continue
        if not any(net.roads[u]['cls'] <= 1 for u, s in arms_all) and sum(1 for u, s in arms_all if net.roads[u]['cls'] <= 2) < 3: continue     # an MDR needs company
        arms, via = planner.junction_matrix(J)
        for ia, A in enumerate(arms):
            cls = net.roads[A[0]]['cls']
            if cls > 2 or (cls == 2 and not (any(net.roads[u]['cls'] <= 1 for u, s in arms) or sum(1 for u, s in arms if net.roads[u]['cls'] <= 2) >= 3)): continue
            if not arm_ok(net, J, A[0], A[1]): stats['dir: junction arm far from its road end'] += 1; continue
            lines = planner.plan_direction(J, ia, arms, via)
            stats['dir approaches considered'] += 1
            if lines: jobs.append((J, A, lines))
            else: stats['dir no plan: ' + str(planner.why)] += 1
    log('junction approaches with a usable board: %d' % len(jobs))
    jobs.sort(key=lambda t: (sum(d['imp'] for d in t[2]), -len(t[2])))
    dir_placed = []; cellcount = collections.Counter()

    def dir_ok(sp):
        if cellcount[(int(sp['x'] // 500), int(sp['y'] // 500))] >= sl.DIR_CELL_MAX: return False
        for (x, y, yaw) in dir_placed:
            if math.hypot(x - sp['x'], y - sp['y']) < sl.DIR_SPACING and abs((sp['yaw'] - yaw + 180.0) % 360.0 - 180.0) < 110.0: return False
        return True

    def hi_flag(lines):
        n_hi = sum(1 for d in lines if att[d['pi']].get('hi_key'))
        return a.hindi != 'off' and n_hi >= max(1, math.ceil(0.67 * len(lines)))

    for (J, A, lines) in jobs:
        jn = net.J[J]
        pieces = sl.walk(net, J, A[0], A[1], 320.0)
        if not pieces: stats['dir: no road'] += 1; continue
        ch = sl.reverse_chain(sl.make_chain(pieces, extra_first=(jn['x'], jn['y'], jn['z'])))
        bil = hi_flag(lines)
        probe = [dict(name=d['name'], km=999, arrow=d['arrow'], hi=att[d['pi']].get('hi_key')) for d in lines]
        rec0 = lay.layout_dir(kit, probe, bil)
        if rec0 is None: stats['dir: text does not fit a board'] += 1; continue
        f0 = collections.Counter(pl.fail)
        sp = pl.search(ch, ch.u[-1], -1, sl.DIR_RANGE, sl.DIR_RANGE2, sl.DIR_PREF, rec0['w'], accept=dir_ok)
        if sp is None:
            why = top_reason(pl, f0)
            stats['dir: no valid verge spot'] += 1; stats['unplaced dir: ' + why] += 1
            unplaced.append(dict(type='dir', junction=J, road=A[0], x=round(jn['x'], 1), y=round(jn['y'], 1), lines=[d['name'] for d in lines], chain_m=round(float(ch.u[-1]), 1), why=why))
            continue
        sdist = sp['s']
        ls = []
        for d in lines:
            gm = sdist + d['dist']
            straight = math.hypot(att[d['pi']]['p']['x'] - sp['x'], att[d['pi']]['p']['y'] - sp['y'])
            capped = gm > sl.DETOUR_CAP * straight and straight > 20.0
            if capped: gm = sl.DETOUR_CAP * straight
            km = gm * km_f
            if km < sl.MIN_LINE_KM: continue
            ls.append(dict(name=d['name'], name_hi=att[d['pi']]['p'].get('hi'), hi=att[d['pi']].get('hi_key'), km=max(1, int(round(km))), arrow=d['arrow'], imp=d['imp'],
                           km_route=round((sdist + d['dist']) * km_f, 1), capped=bool(capped), place=att[d['pi']]['p']['id'], exit=list(d['exit'])))
            stats['dir lines capped'] += int(capped); stats['dir lines'] += 1
        if len({tuple(l['exit']) for l in ls}) < 2: stats['dir: fewer than two lines after dropping tiny distances'] += 1; continue
        rec = lay.layout_dir(kit, [dict(name=l['name'], km=l['km'], arrow=l['arrow'], hi=l['hi']) for l in ls], bil, min_w=rec0['w'])
        if rec is None: stats['dir: text does not fit a board'] += 1; continue
        pl.add(sp['x'], sp['y']); dir_placed.append((sp['x'], sp['y'], sp['yaw'])); cellcount[(int(sp['x'] // 500), int(sp['y'] // 500))] += 1
        signs.append(dict(type='dir', x=round(sp['x'], 2), y=round(sp['y'], 2), z=round(sp['z'], 2), yaw_deg=round(sp['yaw'], 1), lines=rec['lines'], dests=ls, frame=rec['frame'], w=rec['w'], h=rec['h'],
                          bilingual=rec['bilingual'], junction=J, road=A[0], ref=net.roads[A[0]]['ref'], before_m=round(sdist, 1), lateral_m=round(sp['L'], 2),
                          score=sum(4 - d['imp'] for d in ls), _rec=rec))
        stats['dir placed'] += 1
    # ---------------------------------------------------------------- town entry boards
    log('--- town boards')
    for x in sorted(att, key=lambda q: (q['imp'], q['name'])):
        p = x['p']
        if p['type'] not in ('city', 'town') or x['imp'] > 3 or not in_box(p['x'], p['y']): continue
        hit = sl.nearest_on_roads(net, p['x'], p['y'], 120.0 if x['imp'] == 1 else 70.0, 2)
        if hit is None: hit = sl.nearest_on_roads(net, p['x'], p['y'], 50.0, 3)              # a town off the numbered roads: the district road through it
        if hit is None: stats['town: no road through the town'] += 1; continue
        dd, uid, arc = hit
        r = net.roads[uid]
        alt = None
        try: alt = float(p['ele']) if p.get('ele') else None
        except ValueError: alt = None
        if alt is None: alt = float(ground.at(p['x'], p['y'])) * region.v
        alt = round(alt / 5.0) * 5.0
        bil = a.hindi != 'off' and bool(x.get('hi_key'))
        rec0 = lay.layout_town(kit, x['name'], alt, x.get('hi_key'), bil)
        if rec0 is None: continue
        for side in (0, 1):
            cur_side = 1 - side
            pieces = sl.walk(net, None, uid, cur_side, 520.0, start_arc=(arc if cur_side == 0 else r['len'] - arc))
            if not pieces: continue
            ch = sl.reverse_chain(sl.make_chain(pieces))
            pref = sl.ENTRY_PREF[x['imp']]
            f0 = collections.Counter(pl.fail)
            sp = pl.search(ch, ch.u[-1], -1, (pref - 35, pref + 35), (45.0, 330.0), pref, rec0['w'])
            if sp is None:
                why = top_reason(pl, f0)
                stats['town: no valid verge spot'] += 1; stats['unplaced town: ' + why] += 1; unplaced.append(dict(type='town', place=x['name'], road=uid, side=side, why=why)); continue
            pl.add(sp['x'], sp['y'])
            signs.append(dict(type='town', x=round(sp['x'], 2), y=round(sp['y'], 2), z=round(sp['z'], 2), yaw_deg=round(sp['yaw'], 1), lines=rec0['lines'], place=p['id'], name=x['name'],
                              name_hi=p.get('hi'), alt_m=alt, frame=rec0['frame'], w=rec0['w'], h=rec0['h'], bilingual=rec0['bilingual'], road=uid, ref=r['ref'],
                              before_m=round(sp['s'], 1), lateral_m=round(sp['L'], 2), _rec=rec0))
            stats['town placed'] += 1
    # ---------------------------------------------------------------- route shields: after junctions where two numbered routes meet
    log('--- route shields')
    spacing = {k: float(v) for k, v in (kv.split(':') for kv in a.marker_spacing.split(','))}
    shield_cache = {}

    def shield(ref):
        if ref not in shield_cache: shield_cache[ref] = lay.layout_route(kit, ref)
        return shield_cache[ref]

    def place_shield(ch, u_ref, direction, rng, rng2, pref, ref, meta):
        rec = shield(ref)
        f0 = collections.Counter(pl.fail)
        sp = pl.search(ch, u_ref, direction, rng, rng2, pref, rec['w'], posts=1)
        if sp is None:
            stats['unplaced route: ' + top_reason(pl, f0)] += 1; return False
        pl.add(sp['x'], sp['y'])
        signs.append(dict(type='route', x=round(sp['x'], 2), y=round(sp['y'], 2), z=round(sp['z'], 2), yaw_deg=round(sp['yaw'], 1), lines=[ref], ref=ref, frame=rec['frame'], w=rec['w'], h=rec['h'],
                          lateral_m=round(sp['L'], 2), _rec=rec, **meta))
        return True

    for J in sorted({s['junction'] for s in signs if s['type'] == 'dir'}):
        jn = net.J[J]
        byref = collections.defaultdict(list)
        for (u, side) in [tuple(x) for x in jn['arms']]:
            r = net.roads[u]
            if r['cls'] <= 1 and r['ref']: byref[r['ref']].append((u, side))
        if len(byref) < 2: continue
        for ref, arms_ in sorted(byref.items()):
            arms_.sort(key=lambda t: -net.roads[t[0]]['len'])
            for (u, side) in arms_[:2]:
                if net.roads[u]['len'] < 90.0: continue
                if not arm_ok(net, J, u, side): stats['route: junction arm far from its road end'] += 1; continue
                pieces = sl.walk(net, J, u, side, 260.0)
                if not pieces: continue
                ch = sl.make_chain(pieces, extra_first=(jn['x'], jn['y'], jn['z']))
                if place_shield(ch, 0.0, +1, sl.ROUTE_RANGE, sl.ROUTE_RANGE2, sl.ROUTE_PREF, ref, dict(junction=J, road=u, after_m=None, marker='junction')):
                    stats['route placed (junction)'] += 1; break
                stats['route: no valid verge spot'] += 1
    if not a.no_route_markers:
        for u, r in net.roads.items():
            if r['cls'] > 1 or not r['ref'] or r['struct'] or r['len'] < 450.0 or not in_box(r['P'][0, 0], r['P'][0, 1]): continue
            sp_m = spacing.get(r['ref'][:2], 2000.0)
            for side in (0, 1):                                    # traffic leaving end `side`: markers every sp_m, the two directions staggered by half a spacing
                pieces = sl.walk(net, None, u, side, r['len'] + 5.0)
                if not pieces: continue
                ch = sl.make_chain(pieces)
                s_k = sp_m * (0.5 + 0.5 * side)
                while s_k < r['len'] - 60.0:
                    if place_shield(ch, 0.0, +1, (s_k - 30.0, s_k + 30.0), (s_k - 60.0, s_k + 60.0), s_k, r['ref'], dict(junction=None, road=u, after_m=None, marker='route')):
                        stats['route placed (marker)'] += 1
                    s_k += sp_m
    # ---------------------------------------------------------------- write
    signs.sort(key=lambda s: (s['type'], s['x'], s['y']))
    cnt = collections.Counter()
    for s in signs:
        cnt[s['type']] += 1; s['id'] = '%s%05d' % ({'dir': 'D', 'town': 'T', 'route': 'R'}[s['type']], cnt[s['type']])
    inst = collections.defaultdict(list)
    cellm = float(a.cell_m); cell_inst = collections.defaultdict(lambda: collections.defaultdict(list)); cell_signs = collections.Counter()
    for s in signs:
        ck = (int(math.floor(s['x'] / cellm)), int(math.floor(s['y'] / cellm)))               # all parts of a sign go to the cell of its pivot
        cell_signs[ck] += 1
        for mesh, row in lay.instances(s['_rec'], s['x'], s['y'], s['z'], s['yaw_deg'], kit.off):
            inst[mesh].append(row); cell_inst[ck][mesh].append(row)
    used_words = {m for m in inst if m.startswith('SM_HTS_SignWord_hi_')}
    words_used = {k: hindi_all[k] for k in hindi_all if 'SM_HTS_SignWord_hi_' + k in used_words}
    manifest_signs = []
    for s in signs:
        rec = s.pop('_rec')
        if a.parts: s['parts'] = rec['parts']
        manifest_signs.append(s)
    json.dump(dict(region=a.region, center=[region.lat0, region.lon0], h_scale=region.h, km_scale=region.km_scale, generated=time.strftime('%Y-%m-%d %H:%M'), kit=os.path.basename(os.path.normpath(a.kit)),
                   net=a.net, ground=a.ground, osm=a.osm, count=dict(cnt), signs=manifest_signs), open(os.path.join(out, 'signs_manifest.json'), 'w', encoding='utf-8'), ensure_ascii=False, indent=0)
    json.dump(inst, open(os.path.join(out, 'signs_instances.json'), 'w', encoding='utf-8'))
    cells_out = [dict(cx=k[0], cy=k[1], x=(k[0] + 0.5) * cellm, y=(k[1] + 0.5) * cellm, z=round(min(r[2] for rows in ms.values() for r in rows), 2), signs=cell_signs[k],
                      instances=sum(len(rows) for rows in ms.values()), meshes=ms) for k, ms in sorted(cell_inst.items())]
    json.dump(dict(region=a.region, cell_m=cellm, cells=cells_out), open(os.path.join(out, 'signs_cells.json'), 'w', encoding='utf-8'))
    json.dump(words_used, open(os.path.join(out, 'hindi_words.json'), 'w', encoding='utf-8'), ensure_ascii=False)
    report = dict(region=a.region, signs=len(signs), by_type=dict(cnt), kit_meshes_used=len(inst), instances=sum(len(v) for v in inst.values()), hindi_words_used=len(words_used),
                  stats=dict(stats), failures=dict(pl.fail), places_attached=len(att), places_within_100m_of_a_road=near100, free_ends_bridged=net.nvirt, unplaced=len(unplaced),
                  nh_sh_pieces_without_ref=sum(1 for r in net.roads.values() if r['cls'] <= 1 and not r['ref']), seconds=round(time.time() - t0),
                  used_places_without_hindi=sorted({x['name'] for x in att if not x.get('hi_key') and x['name'] in {d['name'] for s in signs for d in s.get('dests', [])}}))
    json.dump(report, open(os.path.join(out, 'signs_report.json'), 'w', encoding='utf-8'), indent=1)
    json.dump(unplaced, open(os.path.join(out, 'signs_unplaced.json'), 'w', encoding='utf-8'))
    log(json.dumps(report))
    return signs


if __name__ == '__main__':
    run(sys.argv[1:])
