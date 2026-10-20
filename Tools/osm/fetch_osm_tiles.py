"""Downloads the OpenStreetMap data of a region tile by tile (Overpass API) into Data/Raw/osm/tiles. Resumable, polite, D: drive only.

    python -u Tools/osm/fetch_osm_tiles.py --region uttarakhand [--what roads,water,places,admin] [--tile 0.5] [--only S,W] [--max-gb 6] [--dry-run]

Producer, 2026-10-21: "download everything: all roads, unclassified roads, tracks, trails, mountain roads, remote routes, the largest practical area; later Himachal, Leh Ladakh, Nepal".
What is fetched, per 0.5 degree tile (files tiles/<kind>_N<lat>_E<lon>.json.gz, a JSON of the Overpass answer each):
  roads   every way with highway = motorway ... unclassified, residential, living_street, service, track, road (+ links), path, bridleway and footway (not sidewalks / crossings), cycleway
  water   rivers and canals (ways), lakes and reservoirs (ways and multipolygon relations), glaciers
  places  place nodes (city .. isolated_dwelling), peaks, saddles, passes
  admin   one file for the whole region: administrative boundaries level 4-6 (state, district)
Tiles are 0.25 x 0.25 degree squares (0.5 for the files already written) on a global grid (tile id = south-west corner), so every region cuts the same tiles; ways that cross a tile border are in both tiles (merge by way id).
A tile that the server refuses (too big, timeout) is split into four and retried. manifest.json in the tile folder says what is done; run the script again to continue. Nothing but the tile folder is written.
Be a good guest of the public Overpass servers: one query at a time, wait for a free slot, pause between queries, three official servers in turn.
"""
import argparse, gzip, json, math, os, shutil, sys, time, urllib.error, urllib.parse, urllib.request, ssl

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, 'Data', 'Raw', 'osm', 'tiles')
REGIONS = os.path.join(ROOT, 'Data', 'Regions', 'regions.json')
UA = 'HimalayanTruckSimMapTool/1.0 (Cargo Craft Games; offline game map build; one query at a time)'
ENDPOINTS = ['https://overpass-api.de/api/', 'https://lz4.overpass-api.de/api/', 'https://z.overpass-api.de/api/']
CTX = ssl.create_default_context()                     # certificate checks stay on (the corporate proxy's root is in the Windows store)

ROAD_CLAUSES = [
    'way["highway"~"^(motorway|trunk|primary|secondary|tertiary|unclassified|residential|living_street|service|track|road|motorway_link|trunk_link|primary_link|secondary_link|tertiary_link|path|bridleway|cycleway)$"]({b});',
    'way["highway"="footway"]["footway"!~"^(sidewalk|crossing|traffic_island|link)$"]({b});',
]
WATER_CLAUSES = [
    'way["waterway"~"^(river|canal)$"]({b});',
    'way["natural"="water"]({b});',
    'relation["natural"="water"]({b});',
    'way["natural"="glacier"]({b});',
    'relation["natural"="glacier"]({b});',
]
PLACE_CLAUSES = [
    'node["place"~"^(city|town|village|hamlet|suburb|locality|isolated_dwelling)$"]({b});',
    'node["natural"~"^(peak|saddle)$"]({b});',
    'node["mountain_pass"="yes"]({b});',
]
KINDS = {'roads': (ROAD_CLAUSES, 'out tags geom qt;'), 'water': (WATER_CLAUSES, 'out geom qt;'), 'places': (PLACE_CLAUSES, 'out qt;')}


def log(*a):
    print(time.strftime('%H:%M:%S'), *a, flush=True)


def tile_id(s, w):
    return 'N%05.1f_E%05.1f' % (s, w)


def tiles_of(bbox, step):
    s0, w0, n0, e0 = bbox
    out = []
    lat = math.floor(s0 / step + 1e-9) * step
    while lat < n0 - 1e-9:
        lon = math.floor(w0 / step + 1e-9) * step
        while lon < e0 - 1e-9:
            out.append((round(lat, 4), round(lon, 4)))
            lon += step
        lat += step
    return out


def load_manifest():
    p = os.path.join(OUT, 'manifest.json')
    if os.path.exists(p):
        try:
            return json.load(open(p, encoding='utf-8'))
        except Exception:
            shutil.copyfile(p, p + '.bad')
    return {'tiles': {}}


def save_manifest(m):
    p = os.path.join(OUT, 'manifest.json')
    tmp = p + '.tmp'
    json.dump(m, open(tmp, 'w', encoding='utf-8'), indent=1)
    os.replace(tmp, p)


class Server:
    def __init__(self):
        self.i = 0

    def base(self):
        return ENDPOINTS[self.i % len(ENDPOINTS)]

    def next(self):
        self.i += 1

    def wait_slot(self, max_wait=900):
        t0 = time.time()
        while time.time() - t0 < max_wait:
            try:
                req = urllib.request.Request(self.base() + 'status', headers={'User-Agent': UA})
                with urllib.request.urlopen(req, timeout=90, context=CTX) as r:
                    txt = r.read().decode('utf-8', 'replace')
                import re
                m0 = re.search(r'(\d+) slots? available now', txt)
                if (m0 and int(m0.group(1)) > 0) or 'Rate limit: 0' in txt:
                    return True
                m = re.search(r'in (\d+) seconds', txt)
                wait = int(m.group(1)) + 2 if m else 20
                log('no free slot on', self.base(), 'wait', wait, 's')
                time.sleep(min(wait, 120))
            except Exception as e:
                fails = getattr(self, 'status_fails', 0) + 1
                self.status_fails = fails
                log('status failed on', self.base(), type(e).__name__, str(e)[:100], '(%d in a row)' % fails)
                self.next()
                if fails >= 2:
                    self.status_fails = 0
                    return True                                  # the status page is not needed: try the query itself
                time.sleep(15)
        return False


def query(bbox, kind, srv, dst):
    """Runs one query, streams the answer into dst (.json.gz). Returns (ok, info)."""
    clauses, outl = KINDS[kind]
    b = '%.4f,%.4f,%.4f,%.4f' % tuple(bbox)
    q = '[out:json][timeout:900][maxsize:2147483648];\n(\n' + '\n'.join('  ' + c.format(b=b) for c in clauses) + '\n);\n' + outl + '\n'
    return post(q, srv, dst)


def post(q, srv, dst):
    data = urllib.parse.urlencode({'data': q}).encode()
    for attempt in range(6):
        if not srv.wait_slot():
            return False, 'no slot'
        t0 = time.time()
        tmp = dst + '.part'
        try:
            req = urllib.request.Request(srv.base() + 'interpreter', data=data, headers={'User-Agent': UA, 'Content-Type': 'application/x-www-form-urlencoded'})
            with urllib.request.urlopen(req, timeout=1500, context=CTX) as r, gzip.open(tmp, 'wb', compresslevel=6) as gz:
                n = 0
                while True:
                    chunk = r.read(1 << 20)
                    if not chunk:
                        break
                    gz.write(chunk)
                    n += len(chunk)
            ok, info = check(tmp)
            if ok:
                os.replace(tmp, dst)
                info['seconds'] = round(time.time() - t0, 1); info['raw_bytes'] = n; info['gz_bytes'] = os.path.getsize(dst); info['server'] = srv.base()
                return True, info
            log('answer not usable:', info)
            if 'runtime' in str(info) or 'memory' in str(info) or 'timeout' in str(info):
                return False, 'too big: ' + str(info)
        except urllib.error.HTTPError as e:
            log('HTTP', e.code, srv.base())
            if e.code in (400,):
                return False, 'bad query'
            if e.code in (413, 504):
                return False, 'too big: HTTP %d' % e.code
        except Exception as e:
            log('request failed', type(e).__name__, str(e)[:120], 'after %.0f s' % (time.time() - t0))
            if isinstance(e, TimeoutError) or 'timed out' in str(e):
                if time.time() - t0 > 1000:
                    return False, 'too big: timeout'
        finally:
            if os.path.exists(tmp):
                try: os.remove(tmp)
                except OSError: pass
        srv.next()
        time.sleep(min(30 * (attempt + 1), 180))
    return False, 'gave up'


def check(path):
    """A usable Overpass answer is a JSON that ends properly and carries no 'remark' about a runtime error."""
    try:
        with gzip.open(path, 'rb') as f:
            head = f.read(2000).decode('utf-8', 'replace')
            f.seek(0, 2)
            size = f.tell()
            f.seek(max(0, size - 400))
            tail = f.read().decode('utf-8', 'replace')
        if '"elements"' not in head:
            return False, 'no elements in the answer: ' + head[:200].replace('\n', ' ')
        if '"remark"' in tail or '"remark"' in head:
            return False, 'remark: ' + (tail if '"remark"' in tail else head)[-300:].replace('\n', ' ')
        if not tail.rstrip().endswith('}'):
            return False, 'answer cut off'
        ways = nodes = rels = 0
        with gzip.open(path, 'rt', encoding='utf-8', errors='replace') as f:
            for line in f:
                s = line.strip()
                if s == '"type": "way",':
                    ways += 1
                elif s == '"type": "node",':
                    nodes += 1
                elif s == '"type": "relation",':
                    rels += 1
        return True, {'ways': ways, 'nodes': nodes, 'relations': rels}
    except Exception as e:
        return False, 'check failed: %s' % e


def fetch_tile(s, w, size, kind, srv, man, depth=0):
    """One tile of one kind; split into four when the server refuses it."""
    tid = tile_id(s, w)
    key = '%s|%s|%g' % (kind, tid, size)
    if man['tiles'].get(key, {}).get('status') == 'done':
        return True
    dst = os.path.join(OUT, '%s_%s_%gdeg.json.gz' % (kind, tid, size))
    bbox = (s, w, s + size, w + size)
    log('fetch', kind, tid, 'size %g' % size)
    ok, info = query(bbox, kind, srv, dst)
    if ok:
        man['tiles'][key] = dict(status='done', bbox=bbox, **info)
        save_manifest(man)
        log('  done', kind, tid, info)
        return True
    if isinstance(info, str) and info.startswith('too big') and size > 0.1251:
        half = size / 2.0
        log('  split', tid, 'into four of', half)
        good = True
        for ds in (0.0, half):
            for dw in (0.0, half):
                good = fetch_tile(round(s + ds, 4), round(w + dw, 4), half, kind, srv, man, depth + 1) and good
        man['tiles'][key] = dict(status='split' if good else 'failed', bbox=bbox, info=str(info))
        save_manifest(man)
        return good
    man['tiles'][key] = dict(status='failed', bbox=bbox, info=str(info))
    save_manifest(man)
    log('  FAILED', kind, tid, info)
    return False


def fetch_admin(bbox, region, srv, man):
    key = 'admin|%s' % region
    if man['tiles'].get(key, {}).get('status') == 'done':
        return True
    dst = os.path.join(OUT, 'admin_%s.json.gz' % region)
    b = '%.4f,%.4f,%.4f,%.4f' % tuple(bbox)
    q = '[out:json][timeout:900][maxsize:2147483648];\n(\n  relation["boundary"="administrative"]["admin_level"~"^(4|5|6)$"](%s);\n);\nout geom;\n' % b
    log('fetch admin', region)
    ok, info = post(q, srv, dst)
    man['tiles'][key] = dict(status='done', **info) if ok else dict(status='failed', info=str(info))
    save_manifest(man)
    log('  admin', man['tiles'][key])
    return ok


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--region', required=True)
    ap.add_argument('--what', default='roads,water,places,admin')
    ap.add_argument('--tile', type=float, default=0.25)
    ap.add_argument('--only', default='', help='S,W of one tile: fetch just that tile (a test)')
    ap.add_argument('--max-gb', type=float, default=6.0)
    ap.add_argument('--dry-run', action='store_true')
    a = ap.parse_args()
    reg = json.load(open(REGIONS, encoding='utf-8'))['regions'][a.region]
    os.makedirs(OUT, exist_ok=True)
    tiles = tiles_of(reg['download_bbox'], a.tile)
    if a.only:
        s, w = [float(v) for v in a.only.split(',')]
        tiles = [t for t in tiles if abs(t[0] - s) < 1e-6 and abs(t[1] - w) < 1e-6]
    # the middle of the region first: if the night is cut short, the heart of the map is there
    cy, cx = reg['center']
    tiles.sort(key=lambda t: (t[0] + a.tile / 2 - cy) ** 2 + (t[1] + a.tile / 2 - cx) ** 2)
    kinds = [k for k in a.what.split(',') if k in KINDS]
    log('region', a.region, '%d tiles of %g degrees, kinds %s, into %s' % (len(tiles), a.tile, kinds, OUT))
    if a.dry_run:
        for t in tiles: print(tile_id(*t))
        return
    man = load_manifest()
    srv = Server()
    t0 = time.time()
    failed = []
    if 'admin' in a.what.split(','):
        fetch_admin(reg['download_bbox'], a.region, srv, man)
    for kind in kinds:
        for s, w in tiles:
            total = sum(os.path.getsize(os.path.join(OUT, f)) for f in os.listdir(OUT) if f.endswith('.json.gz')) / 1e9
            if total > a.max_gb:
                log('stopping: %.1f GB on disk, limit %.1f GB' % (total, a.max_gb))
                return
            if shutil.disk_usage(OUT).free < 50e9:
                log('stopping: less than 50 GB free on the drive')
                return
            if not fetch_tile(s, w, a.tile, kind, srv, man):
                failed.append((kind, tile_id(s, w)))
            time.sleep(6)                                       # a pause between queries
    log('finished in %.0f min; failed: %s' % ((time.time() - t0) / 60.0, failed))


if __name__ == '__main__':
    main()
