"""Cuts the region of a game map out of OpenStreetMap .osm.pbf files (Geofabrik) into the JSON the map tools read. Pure Python + numpy (no osmium), D: drive only.

    python -u Tools/osm/pbf_extract.py --region uttarakhand [--pbf a.osm.pbf,b.osm.pbf] [--out Data/Raw/osm/uttarakhand]

For the bounding box of the region (Data/Regions/regions.json, 'download_bbox') it writes, in the layout of the Overpass 'out geom' answers the older tools read (a JSON with an "elements" list):
  roads.json   every way with highway = motorway ... unclassified, residential, living_street, service, track, road (+ links), path, bridleway, cycleway, footway (not sidewalk / crossing) with its tags and geometry
  water.json   ways with waterway = river / canal / stream(optional), natural = water / glacier (multipolygon relations of lakes are written as relations with member geometry)
  places.json  nodes with place = city .. isolated_dwelling, natural = peak / saddle, mountain_pass = yes
  landcover.json  closed ways and multipolygon relations (outer rings) with landuse = forest, farmland, meadow, orchard, residential ... or natural = wood, scrub, grassland, heath, bare_rock, scree, sand, wetland (environment phase)
  buildings.npz   one entry per building way: lat, lon, area (m2), kind (0 house / unknown, 1 apartments / commercial / industrial, 2 religious): the footprints themselves are not kept
  pois.json       nodes with highway = bus_stop, amenity (bus_station, fuel, hospital, school, marketplace, place_of_worship ...), tourism, railway = station, man_made = tower
  admin.json   boundary = administrative relations of admin level 4-6 whose name is listed for the region ('districts', 'states'), with the geometry of their member ways (no clipping: a district is whole)
Several .pbf files (northern-zone + nepal) are merged; a way that lies in two files (a border road) is written once.
Four scans of each file: (1) the relations (admin), (2) the ways of those relations, (3) the nodes (those inside the box and those the boundary ways need), (4) the ways (kept when a node of theirs is inside the box).
"""
import argparse, collections, gzip, json, os, struct, sys, time, zlib
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
REGIONS = os.path.join(ROOT, 'Data', 'Regions', 'regions.json')
RAW = os.path.join(ROOT, 'Data', 'Raw', 'osm')

HIGHWAYS = set('motorway trunk primary secondary tertiary unclassified residential living_street service track road motorway_link trunk_link primary_link secondary_link tertiary_link path bridleway cycleway footway'.split())
SKIP_FOOTWAY = set('sidewalk crossing traffic_island link'.split())
PLACES = set('city town village hamlet suburb locality isolated_dwelling'.split())
LANDUSE = set('forest farmland farmyard meadow grass orchard vineyard plant_nursery residential commercial industrial retail cemetery quarry landfill reservoir basin brownfield greenfield construction military religious recreation_ground village_green allotments flowerbed'.split())
NATURAL_LAND = set('wood scrub grassland heath bare_rock scree sand wetland fell shingle beach rock'.split())
LEISURE_LAND = set('park nature_reserve golf_course pitch stadium garden'.split())
POI_AMENITY = set('bus_station fuel hospital clinic school college university marketplace place_of_worship police fire_station townhall post_office bank restaurant cafe toilets drinking_water parking'.split())
POI_TOURISM = set('hotel guest_house hostel viewpoint attraction information museum camp_site'.split())
BUILDINGS = {'lat': [], 'lon': [], 'area': [], 'kind': []}
KEEP_TAGS = set('highway name name:en name:hi ref int_ref surface lanes width maxspeed oneway junction tunnel bridge layer tracktype smoothness access motor_vehicle vehicle service foot bicycle sac_scale trail_visibility mtb:scale '
                'waterway natural water place ele population admin_level boundary type official_name name:ne landuse leisure mountain_pass seasonal '
                'building amenity tourism shop railway man_made religion leaf_type leaf_cycle wood crop trees wetland protect_class'.split())


def log(*a):
    print(time.strftime('%H:%M:%S'), *a, flush=True)


# ---------------------------------------------------------------------------------------------------------------- protobuf
def varint(buf, pos):
    r = 0; s = 0
    while True:
        b = buf[pos]; pos += 1
        r |= (b & 0x7F) << s
        if b < 0x80:
            return r, pos
        s += 7


def fields(buf):
    """(field number, wire type, value) of a message; value is an int (varint / fixed) or a memoryview (length-delimited)."""
    mv = memoryview(buf)
    pos = 0; n = len(buf)
    while pos < n:
        key, pos = varint(buf, pos)
        fn, wt = key >> 3, key & 7
        if wt == 0:
            v, pos = varint(buf, pos)
        elif wt == 2:
            ln, pos = varint(buf, pos)
            v = mv[pos:pos + ln]; pos += ln
        elif wt == 1:
            v = int.from_bytes(buf[pos:pos + 8], 'little'); pos += 8
        elif wt == 5:
            v = int.from_bytes(buf[pos:pos + 4], 'little'); pos += 4
        else:
            raise ValueError('wire type %d' % wt)
        yield fn, wt, v


def unpack_u(b):
    """Packed varints -> uint64 array (vectorised)."""
    a = np.frombuffer(b, dtype=np.uint8)
    if a.size == 0:
        return np.zeros(0, np.uint64)
    ends = np.nonzero((a & 0x80) == 0)[0]
    starts = np.empty_like(ends)
    starts[0] = 0
    starts[1:] = ends[:-1] + 1
    k = np.arange(a.size) - np.repeat(starts, ends - starts + 1)
    contrib = (a & 0x7F).astype(np.uint64) << (np.uint64(7) * k.astype(np.uint64))
    return np.add.reduceat(contrib, starts)


def unpack_s(b):
    """Packed sint64 (zigzag) -> int64 array."""
    v = unpack_u(b)
    return (v >> np.uint64(1)).astype(np.int64) ^ -(v & np.uint64(1)).astype(np.int64)


def blocks(path):
    """Decompressed OSMData blobs of a .pbf as bytes."""
    with open(path, 'rb') as f:
        while True:
            h = f.read(4)
            if len(h) < 4:
                return
            hl = struct.unpack('>I', h)[0]
            hdr = f.read(hl)
            btype = ''; dsize = 0
            for fn, wt, v in fields(hdr):
                if fn == 1: btype = bytes(v).decode()
                elif fn == 3: dsize = v
            blob = f.read(dsize)
            if btype != 'OSMData':
                continue
            raw = None; zdata = None
            for fn, wt, v in fields(blob):
                if fn == 1: raw = bytes(v)
                elif fn == 3: zdata = bytes(v)
            yield raw if raw is not None else zlib.decompress(zdata)


class Block:
    def __init__(self, data):
        self.strings = []
        self.groups = []
        self.gran = 100; self.lat_off = 0; self.lon_off = 0
        for fn, wt, v in fields(data):
            if fn == 1:
                self.strings = [bytes(s) for f2, w2, s in fields(v) if f2 == 1]
            elif fn == 2:
                self.groups.append(v)
            elif fn == 17: self.gran = v
            elif fn == 19: self.lat_off = v if v < (1 << 63) else v - (1 << 64)
            elif fn == 20: self.lon_off = v if v < (1 << 63) else v - (1 << 64)
        self._cache = {}

    def s(self, i):
        c = self._cache.get(i)
        if c is None:
            c = self.strings[i].decode('utf-8', 'replace'); self._cache[i] = c
        return c

    def deg(self, lat, lon):
        return (1e-9 * (self.lat_off + self.gran * lat.astype(np.float64)), 1e-9 * (self.lon_off + self.gran * lon.astype(np.float64)))


def tags_of(blk, keys, vals, wanted=None):
    out = {}
    for k, v in zip(keys, vals):
        ks = blk.s(int(k))
        if wanted is None or ks in wanted:
            out[ks] = blk.s(int(v))
    return out


# ---------------------------------------------------------------------------------------------------------------- scans
def scan_relations(path, names):
    """Admin relations of the wanted names {id: (tags, [(member way id, role)])}, the water multipolygons (lakes, reservoirs) and the land cover multipolygons (forests, farmland ...) with the same layout."""
    out = {}
    water_rels = {}
    land_rels = {}
    for data in blocks(path):
        blk = Block(data)
        for g in blk.groups:
            for fn, wt, rel in fields(g):
                if fn != 4:
                    continue
                keys = vals = roles = mem = types = None; rid = 0
                for f2, w2, v in fields(rel):
                    if f2 == 1: rid = v
                    elif f2 == 2: keys = unpack_u(v)
                    elif f2 == 3: vals = unpack_u(v)
                    elif f2 == 8: roles = unpack_u(v)
                    elif f2 == 9: mem = np.cumsum(unpack_s(v))
                    elif f2 == 10: types = unpack_u(v)
                if keys is None or vals is None:
                    continue
                t = tags_of(blk, keys, vals, KEEP_TAGS)
                if t.get('natural') == 'water' and t.get('type') == 'multipolygon' and (t.get('name') or t.get('water') in ('lake', 'reservoir')):
                    wm = []
                    if mem is not None and types is not None and roles is not None:
                        for m, ty, ro in zip(mem, types, roles):
                            if int(ty) == 1:
                                wm.append((int(m), blk.s(int(ro))))
                    water_rels[rid] = (t, wm)
                    continue
                if t.get('type') == 'multipolygon' and t.get('natural') != 'water' and (t.get('landuse') in LANDUSE or t.get('natural') in NATURAL_LAND or t.get('leisure') in LEISURE_LAND):
                    lm = []
                    if mem is not None and types is not None and roles is not None:
                        for m, ty, ro in zip(mem, types, roles):
                            if int(ty) == 1 and blk.s(int(ro)) in ('outer', ''):
                                lm.append((int(m), 'outer'))
                    land_rels[rid] = (t, lm)
                    continue
                if t.get('boundary') != 'administrative' or t.get('admin_level') not in ('4', '5', '6'):
                    continue
                nm = t.get('name:en') or t.get('name', '')
                if nm.replace(' district', '') not in names and nm not in names:
                    continue
                members = []
                if mem is not None and types is not None and roles is not None:
                    for m, ty, ro in zip(mem, types, roles):
                        if int(ty) == 1:
                            members.append((int(m), blk.s(int(ro))))
                out[rid] = (t, members)
    return out, water_rels, land_rels


def scan_member_ways(path, want):
    """Node refs of the wanted way ids."""
    out = {}
    for data in blocks(path):
        blk = Block(data)
        for g in blk.groups:
            for fn, wt, w in fields(g):
                if fn != 3:
                    continue
                wid = 0; refs = None
                for f2, w2, v in fields(w):
                    if f2 == 1: wid = v
                    elif f2 == 8: refs = v
                if wid in want and refs is not None:
                    out[wid] = np.cumsum(unpack_s(refs))
    return out


def scan_nodes(path, bbox, extra_ids):
    """Coordinates of the nodes inside the box (and of extra_ids, wherever they are) + the place / peak nodes inside the box."""
    s0, w0, n0, e0 = bbox
    ids_l, lat_l, lon_l = [], [], []
    places = []
    extra = np.array(sorted(extra_ids), dtype=np.int64) if extra_ids else np.zeros(0, np.int64)
    for data in blocks(path):
        blk = Block(data)
        for g in blk.groups:
            for fn, wt, d in fields(g):
                if fn != 2:
                    continue
                ids = lat = lon = kv = None
                for f2, w2, v in fields(d):
                    if f2 == 1: ids = np.cumsum(unpack_s(v))
                    elif f2 == 8: lat = np.cumsum(unpack_s(v))
                    elif f2 == 9: lon = np.cumsum(unpack_s(v))
                    elif f2 == 10: kv = unpack_u(v)
                if ids is None or lat is None:
                    continue
                dlat, dlon = blk.deg(lat, lon)
                m = (dlat >= s0) & (dlat <= n0) & (dlon >= w0) & (dlon <= e0)
                if extra.size:
                    pos = np.searchsorted(extra, ids)
                    pos[pos >= extra.size] = extra.size - 1
                    m |= extra[pos] == ids
                if m.any():
                    ids_l.append(ids[m]); lat_l.append(dlat[m]); lon_l.append(dlon[m])
                if kv is not None and kv.size and (kv != 0).any():
                    # tagged nodes: the entries of node i are k, v, k, v ... 0
                    zero = np.nonzero(kv == 0)[0]
                    start = np.concatenate([[0], zero[:-1] + 1])
                    tagged = np.nonzero(zero > start)[0]
                    for ni in tagged:
                        if ni >= len(ids) or not (s0 <= dlat[ni] <= n0 and w0 <= dlon[ni] <= e0):
                            continue
                        seg = kv[start[ni]:zero[ni]]
                        t = {blk.s(int(seg[j])): blk.s(int(seg[j + 1])) for j in range(0, len(seg) - 1, 2)}
                        if (t.get('place') in PLACES or t.get('natural') in ('peak', 'saddle') or t.get('mountain_pass') == 'yes' or t.get('highway') == 'bus_stop' or t.get('amenity') in POI_AMENITY
                                or t.get('tourism') in POI_TOURISM or t.get('railway') in ('station', 'halt') or t.get('man_made') == 'tower'):
                            places.append({'type': 'node', 'id': int(ids[ni]), 'lat': round(float(dlat[ni]), 6), 'lon': round(float(dlon[ni]), 6), 'tags': {k: v for k, v in t.items() if k in KEEP_TAGS}})
    if not ids_l:
        return np.zeros(0, np.int64), np.zeros(0), np.zeros(0), places
    ids = np.concatenate(ids_l); lat = np.concatenate(lat_l); lon = np.concatenate(lon_l)
    order = np.argsort(ids, kind='stable')
    ids = ids[order]
    keep = np.concatenate([[True], ids[1:] != ids[:-1]])
    return ids[keep], lat[order][keep], lon[order][keep], places


def classify(t):
    hw = t.get('highway')
    if hw in HIGHWAYS and not (hw == 'footway' and t.get('footway') in SKIP_FOOTWAY):
        return 'roads'
    if t.get('waterway') in ('river', 'canal') or t.get('natural') in ('water', 'glacier') or t.get('water') in ('lake', 'reservoir', 'pond', 'river'):
        return 'water'
    if t.get('building') and t.get('building') != 'no':
        return 'building'
    if t.get('landuse') in LANDUSE or t.get('natural') in NATURAL_LAND or t.get('leisure') in LEISURE_LAND:
        return 'land'
    return None


def scan_ways(path, nid, nlat, nlon, writers, seen, boundary_ways):
    counts = collections.Counter()
    bgeom = {}
    for data in blocks(path):
        blk = Block(data)
        for g in blk.groups:
            for fn, wt, w in fields(g):
                if fn != 3:
                    continue
                wid = 0; keys = vals = refs = None
                for f2, w2, v in fields(w):
                    if f2 == 1: wid = v
                    elif f2 == 2: keys = v
                    elif f2 == 3: vals = v
                    elif f2 == 8: refs = v
                if refs is None:
                    continue
                kind = None; t = None
                if keys is not None and vals is not None:
                    t = tags_of(blk, unpack_u(keys), unpack_u(vals), KEEP_TAGS)
                    kind = classify(t)
                isb = wid in boundary_ways
                if kind is None and not isb:
                    continue
                r = np.cumsum(unpack_s(refs))
                if nid.size == 0:
                    continue
                pos = np.searchsorted(nid, r)
                pos[pos >= nid.size] = nid.size - 1
                hit = nid[pos] == r
                if isb:
                    bgeom[wid] = [{'lat': round(float(nlat[p]), 6), 'lon': round(float(nlon[p]), 6)} for p, h in zip(pos, hit) if h]
                if kind is None or not hit.any() or (kind, wid) in seen:
                    continue
                seen.add((kind, wid))
                if kind == 'building':
                    if hit.sum() >= 3:
                        la = nlat[pos[hit]]; lo = nlon[pos[hit]]
                        x = (lo - lo.mean()) * 111320.0 * np.cos(np.radians(la.mean())); y = (la - la.mean()) * 110574.0
                        area = abs(float(np.sum(x[:-1] * y[1:] - x[1:] * y[:-1]))) / 2.0
                        b = t.get('building', 'yes')
                        BUILDINGS['lat'].append(float(la.mean())); BUILDINGS['lon'].append(float(lo.mean())); BUILDINGS['area'].append(area)
                        BUILDINGS['kind'].append(2 if b in ('temple', 'church', 'mosque', 'shrine', 'religious', 'chapel', 'gurdwara') else 1 if b in ('apartments', 'commercial', 'industrial', 'retail', 'warehouse', 'hotel', 'school', 'hospital', 'civic', 'public') else 0)
                    counts['building'] += 1
                    continue
                if kind == 'land' and not (len(r) >= 4 and r[0] == r[-1]):
                    continue
                geom = [{'lat': round(float(nlat[p]), 6), 'lon': round(float(nlon[p]), 6)} for p, h in zip(pos, hit) if h]
                writers[kind].write({'type': 'way', 'id': wid, 'tags': t, 'geometry': geom})
                counts[kind] += 1
    return counts, bgeom


def stitch(ways):
    """Joins way coordinate lists (end to end, either direction) into rings."""
    ways = [list(w) for w in ways if len(w) >= 2]
    rings = []
    while ways:
        ring = ways.pop(0)
        changed = True
        while changed and ring[0] != ring[-1]:
            changed = False
            for i, w in enumerate(ways):
                if w[0] == ring[-1]: ring += w[1:]
                elif w[-1] == ring[-1]: ring += w[::-1][1:]
                elif w[-1] == ring[0]: ring = w[:-1] + ring
                elif w[0] == ring[0]: ring = w[::-1][:-1] + ring
                else: continue
                ways.pop(i); changed = True; break
        rings.append(ring)
    return rings


class Writer:
    """A JSON file written element by element: {"elements": [ ... ]}."""

    def __init__(self, path):
        self.f = open(path, 'w', encoding='utf-8')
        self.f.write('{\n "version": 0.6,\n "generator": "pbf_extract.py",\n "elements": [\n')
        self.n = 0

    def write(self, e):
        self.f.write(('' if self.n == 0 else ',\n') + json.dumps(e, ensure_ascii=False, separators=(',', ':')))
        self.n += 1

    def close(self):
        self.f.write('\n ]\n}\n')
        self.f.close()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--region', required=True)
    ap.add_argument('--pbf', default='')
    ap.add_argument('--out', default='')
    ap.add_argument('--bbox', default='', help='S,W,N,E: cut this box instead of the region box (a test)')
    ap.add_argument('--no-admin', action='store_true')
    ap.add_argument('--no-roads', action='store_true', help='do not rewrite roads.json (only water, places, admin)')
    a = ap.parse_args()
    reg = json.load(open(REGIONS, encoding='utf-8'))['regions'][a.region]
    bbox = [float(v) for v in a.bbox.split(',')] if a.bbox else reg['download_bbox']
    out = a.out or os.path.join(RAW, a.region)
    os.makedirs(out, exist_ok=True)
    pbfs = [p for p in a.pbf.split(',') if p] or [os.path.join(RAW, 'geofabrik', n + '.osm.pbf') for n in reg.get('pbf', ['northern-zone', 'nepal'])]
    names = set() if a.no_admin else set(reg.get('districts', [])) | set(reg.get('states', []))
    log('region', a.region, 'bbox', bbox, 'files', [os.path.basename(p) for p in pbfs], 'admin names', len(names))
    wr = {'roads': Writer(os.devnull if a.no_roads else os.path.join(out, 'roads.json')), 'water': Writer(os.path.join(out, 'water.json')), 'land': Writer(os.path.join(out, 'landcover.json'))}
    nland = 0
    seen = set()
    nlakes = 0
    places = []
    admin_rel = {}; admin_geom = {}
    t0 = time.time()
    for p in pbfs:
        log('==', os.path.basename(p))
        rels, water_rels, land_rels = scan_relations(p, names)
        log('  relations: %d admin relations of the wanted names, %d lakes and reservoirs, %d land cover multipolygons (%.0f s)' % (len(rels), len(water_rels), len(land_rels), time.time() - t0))
        want = {w for _, (t, mem) in rels.items() for w, role in mem} | {w for _, (t, mem) in water_rels.items() for w, role in mem} | {w for _, (t, mem) in land_rels.items() for w, role in mem}
        wrefs = scan_member_ways(p, want) if want else {}
        extra = set(int(x) for r in wrefs.values() for x in r)
        log('  boundary ways: %d with %d nodes (%.0f s)' % (len(wrefs), len(extra), time.time() - t0))
        nid, nlat, nlon, pl = scan_nodes(p, bbox, extra)
        log('  nodes kept: %d, places %d (%.0f s)' % (nid.size, len(pl), time.time() - t0))
        places.extend(pl)
        counts, bgeom = scan_ways(p, nid, nlat, nlon, wr, seen, want)
        log('  ways written: %s (%.0f s)' % (dict(counts), time.time() - t0))
        for rid, (t, mem) in rels.items():
            members = [{'type': 'way', 'ref': w, 'role': role, 'geometry': bgeom.get(w, [])} for w, role in mem if bgeom.get(w)]
            cur = admin_rel.get(rid)
            if cur is None:
                admin_rel[rid] = {'type': 'relation', 'id': rid, 'tags': t, 'members': members}
            else:                                     # a relation that lies in two files: the member ways of the earlier file stay (the later one used to replace them: five district rings came out open)
                have = {m['ref'] for m in cur['members']}
                cur['members'] += [m for m in members if m['ref'] not in have]
        # lakes and reservoirs that OpenStreetMap keeps as multipolygon relations: the outer rings become closed ways of their own (the lake builder reads closed ways)
        for rid, (t, mem) in water_rels.items():
            outer = [[(g['lat'], g['lon']) for g in bgeom[w]] for w, role in mem if role in ('outer', '') and bgeom.get(w)]
            for ring in stitch(outer):
                if len(ring) < 4 or ring[0] != ring[-1]:
                    continue
                if not any(bbox[0] <= la <= bbox[2] and bbox[1] <= lo <= bbox[3] for la, lo in ring):
                    continue
                key = ('water', -rid)
                if key in seen:
                    continue
                seen.add(key)
                tt = {k: v for k, v in t.items() if k in ('name', 'name:en', 'name:hi', 'natural', 'water')}
                tt.setdefault('water', 'reservoir')
                wr['water'].write({'type': 'way', 'id': -rid, 'tags': tt, 'geometry': [{'lat': la, 'lon': lo} for la, lo in ring]})
                nlakes += 1
        for rid, (t, mem) in land_rels.items():
            outer = [[(g['lat'], g['lon']) for g in bgeom[w]] for w, role in mem if bgeom.get(w)]
            for ring in stitch(outer):
                if len(ring) < 4 or ring[0] != ring[-1]:
                    continue
                if not any(bbox[0] <= la <= bbox[2] and bbox[1] <= lo <= bbox[3] for la, lo in ring):
                    continue
                key = ('land', -rid, len(ring), ring[0])
                if key in seen:
                    continue
                seen.add(key)
                tt = {k: v for k, v in t.items() if k in ('name', 'name:en', 'landuse', 'natural', 'leisure', 'wood', 'leaf_type', 'leaf_cycle', 'crop')}
                wr['land'].write({'type': 'way', 'id': -rid, 'tags': tt, 'geometry': [{'lat': la, 'lon': lo} for la, lo in ring]})
                nland += 1
        del nid, nlat, nlon
    for w in wr.values():
        w.close()
    pw = Writer(os.path.join(out, 'places.json'))
    ow = Writer(os.path.join(out, 'pois.json'))
    dedup = {}
    for e in places:
        dedup[e['id']] = e
    npoi = 0
    for e in dedup.values():
        t = e['tags']
        if t.get('place') in PLACES or t.get('natural') in ('peak', 'saddle') or t.get('mountain_pass') == 'yes': pw.write(e)
        else: ow.write(e); npoi += 1
    pw.close(); ow.close()
    nb = len(BUILDINGS['lat'])
    if nb:
        np.savez_compressed(os.path.join(out, 'buildings.npz'), lat=np.array(BUILDINGS['lat'], np.float64), lon=np.array(BUILDINGS['lon'], np.float64), area=np.array(BUILDINGS['area'], np.float32), kind=np.array(BUILDINGS['kind'], np.uint8))
    log('land cover polygons: %d from relations, %d ways; %d buildings; %d points of interest' % (nland, wr['land'].n - nland, nb, npoi))
    aw = Writer(os.path.join(out, 'admin.json'))
    for e in admin_rel.values():
        aw.write(e)
    aw.close()
    log('lakes from relations: %d' % nlakes)
    log('done in %.0f s: roads %d, water %d, places %d, admin relations %d -> %s' % (time.time() - t0, wr['roads'].n, wr['water'].n, len(dedup), len(admin_rel), out))


if __name__ == '__main__':
    main()
