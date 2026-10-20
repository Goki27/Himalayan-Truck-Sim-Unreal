"""Downloads whole-region OpenStreetMap extracts (.osm.pbf) from Geofabrik into Data/Raw/osm/geofabrik. Resumable (HTTP Range), checksum-verified, D: drive only.

    python -u Tools/osm/fetch_geofabrik.py [--files northern-zone,nepal] [--dry-run]

Why not the Overpass API: on 2026-10-20 the public Overpass servers answered a 2 km x 2 km query in 47 s or with 502/504, so a state-sized download tile by tile was not possible. Geofabrik serves one static file per region,
refreshed daily, with ALL of OpenStreetMap in it: every road type (tracks, trails, paths, service roads), water, places, boundaries - the "full dataset" the producer asked for (2026-10-21) - and it covers the regions
that come later: central-zone = Uttarakhand + Uttar Pradesh + ...; northern-zone = Himachal Pradesh, Jammu and Kashmir / Ladakh, ...; nepal = all of Nepal.
Tools/osm/pbf_extract.py cuts the region of a game map out of these files.
"""
import argparse, hashlib, os, ssl, sys, time, urllib.error, urllib.request

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, 'Data', 'Raw', 'osm', 'geofabrik')
UA = 'HimalayanTruckSimMapTool/1.0 (Cargo Craft Games; offline game map build)'
BASE = 'https://download.geofabrik.de/asia/'
FILES = {
    'central-zone': BASE + 'india/central-zone-latest.osm.pbf',            # Uttarakhand, Uttar Pradesh, Madhya Pradesh, Chhattisgarh
    'northern-zone': BASE + 'india/northern-zone-latest.osm.pbf',          # Himachal Pradesh, Jammu and Kashmir, Ladakh, Punjab, Haryana, Delhi, Rajasthan (for the regions that come later)
    'nepal': BASE + 'nepal-latest.osm.pbf',
}
CTX = ssl.create_default_context()


def log(*a):
    print(time.strftime('%H:%M:%S'), *a, flush=True)


def md5_of(path):
    h = hashlib.md5()
    with open(path, 'rb') as f:
        while True:
            c = f.read(1 << 22)
            if not c:
                break
            h.update(c)
    return h.hexdigest()


def fetch(name, url, dry):
    os.makedirs(OUT, exist_ok=True)
    dst = os.path.join(OUT, name + '.osm.pbf')
    part = dst + '.part'
    req = urllib.request.Request(url, method='HEAD', headers={'User-Agent': UA})
    with urllib.request.urlopen(req, timeout=60, context=CTX) as r:
        size = int(r.headers.get('Content-Length', '0'))
        stamp = r.headers.get('Last-Modified', '')
    log(name, '%.0f MB, last modified %s' % (size / 1e6, stamp))
    if dry:
        return True
    if os.path.exists(dst) and os.path.getsize(dst) == size:
        log('  already complete:', dst)
        return True
    have = os.path.getsize(part) if os.path.exists(part) else 0
    for attempt in range(8):
        try:
            hdr = {'User-Agent': UA}
            if have:
                hdr['Range'] = 'bytes=%d-' % have
            with urllib.request.urlopen(urllib.request.Request(url, headers=hdr), timeout=120, context=CTX) as r, open(part, 'ab' if have else 'wb') as f:
                if have and r.status != 206:
                    f.seek(0); f.truncate(); have = 0
                t0 = time.time(); got = 0; tp = t0
                while True:
                    c = r.read(1 << 20)
                    if not c:
                        break
                    f.write(c); got += len(c)
                    if time.time() - tp > 20:
                        tp = time.time()
                        log('  %s %.0f of %.0f MB (%.1f MB/s)' % (name, (have + got) / 1e6, size / 1e6, got / 1e6 / max(time.time() - t0, 1e-6)))
            if os.path.getsize(part) == size:
                break
            have = os.path.getsize(part)
            log('  incomplete (%d of %d bytes), resuming' % (have, size))
        except Exception as e:
            have = os.path.getsize(part) if os.path.exists(part) else 0
            log('  interrupted (%s: %s), resuming from %.0f MB' % (type(e).__name__, str(e)[:80], have / 1e6))
            time.sleep(15 * (attempt + 1))
    if not os.path.exists(part) or os.path.getsize(part) != size:
        log('  FAILED:', name)
        return False
    # the checksum Geofabrik publishes next to the file
    try:
        with urllib.request.urlopen(urllib.request.Request(url + '.md5', headers={'User-Agent': UA}), timeout=60, context=CTX) as r:
            want = r.read().decode().split()[0]
        got = md5_of(part)
        if want != got:
            log('  checksum differs (%s / %s): the file is kept as .part, not used' % (want, got))
            return False
        log('  checksum ok', got)
    except Exception as e:
        log('  no checksum to compare (%s): file size matches, accepted' % e)
    os.replace(part, dst)
    with open(os.path.join(OUT, name + '.txt'), 'w') as f:
        f.write('%s\nlast modified at the server: %s\ndownloaded %s\nsize %d bytes\n' % (url, stamp, time.strftime('%Y-%m-%d %H:%M:%S'), size))
    log('  done:', dst)
    return True


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--files', default='central-zone,northern-zone,nepal')
    ap.add_argument('--dry-run', action='store_true')
    a = ap.parse_args()
    ok = True
    for n in a.files.split(','):
        ok = fetch(n, FILES[n], a.dry_run) and ok
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
