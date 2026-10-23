"""One region in numbers (markdown block for Docs/REGIONS.md): square, heightmap, data of the build, the generator run, the acceptance tests, the connectivity.
Usage: python -I Tools/region/region_summary.py <region> <generator run folder> [--conn <connectivity json>]
The run folder is scratch/uk_out/<tag> (log.txt, quality.tests.json, cells/); the connectivity json comes from Tools/region/connectivity.py --json."""
import argparse, json, math, os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def jload(p):
    return json.load(open(p, encoding='utf-8')) if os.path.exists(p) else None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('region'); ap.add_argument('run'); ap.add_argument('--conn', default='')
    a = ap.parse_args()
    reg = jload(os.path.join(ROOT, 'Data', 'Regions', 'regions.json'))['regions'][a.region]
    lat0, lon0 = reg['center']
    half = 8128.0 * 19.0
    dlat = half / 110574.0; dlon = half / (111320.0 * math.cos(math.radians(lat0)))
    gen = os.path.join(ROOT, 'Data', 'Generated', a.region); raw = os.path.join(ROOT, 'Data', 'Raw', 'osm', a.region)
    L = []
    L.append('- square: centre %.2f N %.2f E, %.2f-%.2f N, %.2f-%.2f E (309 km real, 16.256 km in the game)' % (lat0, lon0, lat0 - dlat, lat0 + dlat, lon0 - dlon, lon0 + dlon))
    b = jload(os.path.join(gen, 'kumaon_base.json'))
    if b: L.append('- ground: SRTM 1 arcsec, %s; game height %.0f-%.0f m = real %.0f-%.0f m, %d vertices clipped at the top of the landscape range%s' % (b['source'].split(', ')[-1], b['z_min'], b['z_max'], b['z_min'] * 10, b['z_max'] * 10, b['clipped_vertices'], ' (peaks above 8,096 m are flat there)' if b['clipped_vertices'] else ''))
    st = os.path.join(raw, 'extract_stats.txt')
    if os.path.exists(st):
        m = re.search(r'roads: (\d+) ways with a node in the box, (\d+) written', open(st, encoding='utf-8').read())
        if m: L.append('- OpenStreetMap (map files of Geofabrik, C++ extractor): %s ways with a node in the download box, %s written' % (m.group(1), m.group(2)))
    rb = os.path.join(gen, 'road_build_stats.txt')
    if os.path.exists(rb):
        t = open(rb, encoding='utf-8').read().splitlines()
        L.append('- network builder (C++): ' + t[0].split(' (')[0] + '; ' + re.sub(r'\s+', ' ', t[0].split('), ')[-1]) if False else '- network builder (C++): ' + re.sub(r'^\d+ elements, ', '', t[0]))
    rv, lk, pl = jload(os.path.join(gen, 'kumaon_rivers.json')), jload(os.path.join(gen, 'kumaon_lakes.json')), jload(os.path.join(gen, 'kumaon_places.json'))
    if rv and lk: L.append('- water: %d river splines, %d lakes; places: %d' % (len(rv['rivers']), len(lk['lakes']), len(pl['places']) if isinstance(pl, dict) and 'places' in pl else (len(pl) if pl else 0)))
    fin = os.path.join(ROOT, '..', 'scratch', 'reg', a.region, 'finalize.log')
    if os.path.exists(fin):
        m = [l for l in open(fin, encoding='utf-8', errors='replace') if l.startswith(('%s' % '')) and ' roads (NH ' in l]
        if m: L.append('- Python chain (finalize): ' + re.sub(r' \(\d+ s\)$', '', m[-1].strip()).replace(', written to kumaon_roads_pre.json (structures.py makes kumaon_roads.json)', '') + ' [km in game scale, x 19 = real]')
    lg = os.path.join(a.run, 'log.txt')
    if os.path.exists(lg):
        txt = open(lg, encoding='utf-8', errors='replace').read()
        m = re.search(r'generate: (\d+) cells, (\d+) triangles written', txt)
        f = re.search(r'generate: (\d+) furniture cells, (\d+) triangles', txt)
        d = re.search(r'generate: done in ([\d.]+) s: strips (\d+).*?pads (\d+) of (\d+)', txt)
        j = re.findall(r'network ops: join components: (\d+) free ends, (\d+) linked to a road \((\d+) m.*?highway ends that meet only lanes linked (\d+)', txt)
        if m: L.append('- generator run: %s cells, %.1f million triangles%s%s' % (m.group(1), int(m.group(2)) / 1e6, ('; %s furniture cells' % f.group(1)) if f else '', ('; %.0f s' % float(d.group(1))) if d else ''))
        if j: L.append('- join pass: %d links in %d calls (%.1f km game of new road, %d highway ends)' % (sum(int(x[1]) for x in j), len(j), sum(int(x[2]) for x in j) / 1000.0, sum(int(x[3]) for x in j)))
        r = re.search(r'restore main roads: (\d+) skeleton roads, (\d+) % covered.*?connect: \d+ candidates, (\d+) stretches joined components \((\d+) m\), (\d+) closed a long detour \((\d+) m\)', txt)
        if r: L.append('- restore stage (numbered-road skeleton, first call): %s skeleton roads, %s %% covered; %s stretches joined pieces (%.1f km game), %s closed a long detour (%.1f km game)' % (r.group(1), r.group(2), r.group(3), int(r.group(4)) / 1000.0, r.group(5), int(r.group(6)) / 1000.0))
    q = jload(os.path.join(a.run, 'quality.tests.json'))
    if q:
        fails = [t for t in q['tests'] if not t['pass']]
        L.append('- acceptance tests: %d tests, %d fail, %d critical (%s)' % (len(q['tests']), q['failed'], q['critical_failed'], ', '.join(t['id'] for t in fails)))
    if a.conn:
        c = jload(a.conn)
        wp = c['waypoints']; ok = [w for w in wp if w['connected']]
        L.append('- connectivity: %d components; the network of the lowland start holds %.1f %% of the road km and %.1f %% of the numbered-road km (NH / SH / MDR); key places connected to the start: %d of %d%s' % (
            c['components'], 100 * c['info'][str(c['anchor_comp'])]['km'] / c['total_km'] if c.get('anchor_comp') is not None else 100 * c['main_km'] / c['total_km'],
            100 * c['info'][str(c['anchor_comp'])]['main_km'] / max(1e-9, c['numbered_km']) if c.get('anchor_comp') is not None else 0, len(ok), len(wp), ('; NOT connected: ' + ', '.join(w['name'].split(' (')[0] for w in wp if not w['connected'])) if len(ok) < len(wp) else ''))
    print('\n'.join(L))


if __name__ == '__main__':
    main()
