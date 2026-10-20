"""Downloads the SRTM 1 arc-second height tiles (AWS Open Data 'elevation-tiles-prod', skadi layout) a region needs into Data/Raw/dem. Skips tiles that are there. D: drive only.

    python -u Tools/osm/fetch_srtm.py --region uttarakhand [--dry-run]

A tile is named by its south-west corner (N30E079.hgt.gz covers 30-31 N, 79-80 E). The region's box is Data/Regions/regions.json 'download_bbox'; tiles outside of it are not fetched.
"""
import argparse, gzip, json, math, os, ssl, sys, time, urllib.request

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
DEM = os.path.join(ROOT, 'Data', 'Raw', 'dem')
REGIONS = os.path.join(ROOT, 'Data', 'Regions', 'regions.json')
UA = 'HimalayanTruckSimMapTool/1.0 (Cargo Craft Games; offline game map build)'
CTX = ssl.create_default_context()


def name(lat, lon):
    return '%s%02d%s%03d' % ('N' if lat >= 0 else 'S', abs(lat), 'E' if lon >= 0 else 'W', abs(lon))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--region', required=True)
    ap.add_argument('--dry-run', action='store_true')
    a = ap.parse_args()
    s, w, n, e = json.load(open(REGIONS, encoding='utf-8'))['regions'][a.region]['download_bbox']
    os.makedirs(DEM, exist_ok=True)
    tiles = [(la, lo) for la in range(math.floor(s), math.ceil(n)) for lo in range(math.floor(w), math.ceil(e))]
    print('%d tiles for %s: %s' % (len(tiles), a.region, ' '.join(name(*t) for t in tiles)), flush=True)
    for la, lo in tiles:
        nm = name(la, lo)
        dst = os.path.join(DEM, nm + '.hgt.gz')
        if os.path.exists(dst) and os.path.getsize(dst) > 1000:
            continue
        if a.dry_run:
            print('would fetch', nm); continue
        url = 'https://s3.amazonaws.com/elevation-tiles-prod/skadi/%s%02d/%s.hgt.gz' % ('N' if la >= 0 else 'S', abs(la), nm)
        for attempt in range(5):
            t0 = time.time()
            try:
                with urllib.request.urlopen(urllib.request.Request(url, headers={'User-Agent': UA}), timeout=300, context=CTX) as r, open(dst + '.part', 'wb') as f:
                    n_ = 0
                    while True:
                        c = r.read(1 << 20)
                        if not c: break
                        f.write(c); n_ += len(c)
                with gzip.open(dst + '.part', 'rb') as g:                       # the file must be a complete gzip of a 3601 x 3601 tile
                    size = 0
                    while True:
                        c = g.read(1 << 22)
                        if not c: break
                        size += len(c)
                if size != 3601 * 3601 * 2:
                    raise ValueError('unexpected tile size %d' % size)
                os.replace(dst + '.part', dst)
                print('%s %.1f MB in %.0f s' % (nm, n_ / 1e6, time.time() - t0), flush=True)
                break
            except Exception as ex:
                print('%s failed (%s: %s), attempt %d' % (nm, type(ex).__name__, str(ex)[:80], attempt + 1), flush=True)
                time.sleep(10 * (attempt + 1))
        else:
            print('GAVE UP on', nm, flush=True)


if __name__ == '__main__':
    main()
