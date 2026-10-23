"""Places of a region map from OpenStreetMap (place nodes of <region raw folder>/places.json) -> Data/Generated/<region>/kumaon_places.json in game coordinates.

Same layout as extract_places.py (the Kumaon research sheet): {places: [{id, name, district, type, importance, lat, lon, alt_m, x, y, z, hq, population}]}. Types: city, town, village, hamlet (+ peaks
and passes as type 'peak' / 'pass', importance 4). Importance 1 = city or population over 100,000, 2 = town or population over 5,000, 3 = village, 4 = hamlet / isolated dwelling / peak.
District headquarters (hq) are matched by name against the list below (spelling variants of OpenStreetMap included).
Usage: HTS_REGION=uttarakhand python -I Tools/kumaon/build_places.py   (needs kumaon_carved_z.npy or kumaon_base_z.npy of the region for the ground height)
"""
import json, os, re, sys, unicodedata
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np, geo, mapspec as ms

OUT = os.path.join(geo.GEN, 'kumaon_places.json')
HQ = {'dehradun', 'haridwar', 'new tehri', 'tehri', 'pauri', 'rudraprayag', 'gopeshwar', 'chamoli', 'uttarkashi', 'nainital', 'almora', 'bageshwar', 'champawat', 'pithoragarh', 'rudrapur', 'gairsain'}
TYPES = {'city': 1, 'town': 2, 'village': 3, 'hamlet': 4, 'isolated_dwelling': 4, 'suburb': 3, 'locality': 4}


def clean_name(nm):
    """OSM spelling noise out of a place name (Docs/MAP_ACCURACY.md, names audit): a census code at the end ('Kandikhal (002)', 'Pokhri(004)'), diacritics on a Latin name
    (a macron on the first a of 'Bageshwar': 483 names, 14 of them towns; the sign kit has no accented letters, the signs fold them already, and the district-HQ match below failed for Bageshwar) and an
    all-lower-case start ('naugaon' -> 'Naugaon', 'badri khot' -> 'Badri Khot'; 3,118 of 19,772 names). Names in Devanagari, Chinese, Arabic or Tibetan are left alone (folding would strip
    their virama and nukta); every other spelling stays exactly as mapped."""
    nm = re.sub(r'\s*\(\d{2,4}\)\s*$', '', nm).strip()
    if re.search('[A-Za-z]', nm) and not re.search('[\u0600-\u06FF\u0900-\u097F\u0F00-\u0FFF\u3400-\u9FFF]', nm):
        nm = ''.join(c for c in unicodedata.normalize('NFKD', nm) if not unicodedata.combining(c))
    if nm[:1].islower():
        nm = ' '.join(w[:1].upper() + w[1:] for w in nm.split(' '))
    return nm


def main():
    zp = os.path.join(geo.GEN, 'kumaon_carved_z.npy')
    z = np.load(zp if os.path.exists(zp) else os.path.join(geo.GEN, 'kumaon_base_z.npy'), mmap_mode='r')
    d = json.load(open(os.path.join(geo.RAWOSM, 'places.json'), encoding='utf-8'))
    out = []
    for e in d['elements']:
        t = e.get('tags', {})
        name = clean_name(t.get('name:en') or t.get('name') or '')
        if not name: continue
        kind = t.get('place')
        if kind in TYPES:
            typ, imp = kind, TYPES[kind]
        elif t.get('natural') == 'peak': typ, imp = 'peak', 4
        elif t.get('natural') == 'saddle' or t.get('mountain_pass') == 'yes': typ, imp = 'pass', 4
        else: continue
        pop = 0
        try: pop = int(re.sub(r'[^0-9]', '', t.get('population', '')) or 0)
        except ValueError: pass
        if typ in ('village', 'hamlet', 'town', 'city', 'suburb'):
            if pop >= 100000: imp = 1
            elif pop >= 5000: imp = min(imp, 2)
        gx, gy = ms.latlon_to_game(e['lat'], e['lon'])
        i = int(round((gx - ms.LS_CORNER) / ms.LS_QUAD_M)); j = int(round((gy - ms.LS_CORNER) / ms.LS_QUAD_M))
        if not (0 <= i < ms.LS_SIZE and 0 <= j < ms.LS_SIZE): continue
        ele = t.get('ele', '')
        out.append(dict(id=str(e['id']), name=name, district='', type=typ, importance=imp, lat=e['lat'], lon=e['lon'],
                        alt_m=float(ele) if re.match(r'^-?\d+(\.\d+)?$', ele) else None, population=pop,
                        x=round(float(gx), 1), y=round(float(gy), 1), z=round(float(z[j, i]), 2),
                        hq=(name.lower() in HQ and typ in ('city', 'town'))))
    json.dump(dict(places=out, note='game metres; x east, y south, z ground; from OpenStreetMap place nodes'), open(OUT, 'w'), indent=0)
    cnt = {}
    for p in out: cnt[p['type']] = cnt.get(p['type'], 0) + 1
    print(len(out), 'places', cnt, '; HQ:', [p['name'] for p in out if p['hq']])


if __name__ == '__main__':
    main()
