"""Landmark sites of a region map: Data/Regions/<region>/landmarks.json (lat / lon) -> Data/Generated/<region>/landmark_sites.json {name: [x, y]} in game metres (the file place_landmarks.py reads).
Sites outside the landscape are skipped. Usage: HTS_REGION=uttarakhand python -I Tools/kumaon/build_landmark_sites.py"""
import json, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import geo, mapspec as ms

src = os.path.join(geo.ROOT, 'Data', 'Regions', geo.REGION, 'landmarks.json')
sites = json.load(open(src, encoding='utf-8'))['sites']
out = {}
models = {}
for s in sites:
    gx, gy = ms.latlon_to_game(s['lat'], s['lon'])
    lim = (ms.LS_SIZE - 1) * ms.LS_QUAD_M * 0.5 - 60.0
    if abs(gx) > lim or abs(gy) > lim:
        print('outside the landscape:', s['name']); continue
    out[s['name']] = [round(float(gx), 2), round(float(gy), 2)]
    if s.get('model'): models[s['name']] = s['model']
json.dump(out, open(os.path.join(geo.GEN, 'landmark_sites.json'), 'w'), indent=1)
json.dump(models, open(os.path.join(geo.GEN, 'landmark_models.json'), 'w'), indent=1)
print(len(out), 'landmark sites ->', os.path.join(geo.GEN, 'landmark_sites.json'))
