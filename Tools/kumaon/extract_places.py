"""Places (district HQs, towns, junctions) from the Unity research sheet -> Data/Generated/kumaon_places.json in game
coordinates. Source: D:/HimalayanTruckSim/Docs/Research/ROAD_NETWORK_UTTARAKHAND.md, section 1 (Nodes)."""
import json, os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np, geo, mapspec as ms

SHEET = r'D:\HimalayanTruckSim\Docs\Research\ROAD_NETWORK_UTTARAKHAND.md'
OUT = os.path.join(geo.ROOT, 'Data', 'Generated', 'kumaon_places.json')
# district headquarters (Rudrapur is typed 'city' in the sheet; it is Udham Singh Nagar's HQ)
HQ = {'Nainital', 'Almora', 'Bageshwar', 'Pithoragarh', 'Champawat', 'Rudrapur', 'Chamoli', 'Rudraprayag'}


def main():
    z = np.load(os.path.join(geo.ROOT, 'Data', 'Generated', 'kumaon_carved_z.npy'), mmap_mode='r')
    places = []
    for line in open(SHEET, encoding='utf-8'):
        if not line.startswith('| N_'): continue
        c = [x.strip() for x in line.strip().strip('|').split('|')]
        if len(c) < 9: continue
        pid, name, district, typ, imp, lat, lon, dem = c[:8]
        try: lat, lon, imp = float(lat), float(lon), int(imp)
        except ValueError: continue
        gx, gy = ms.latlon_to_game(lat, lon)
        i = int(round((gx - ms.LS_CORNER) / ms.LS_QUAD_M)); j = int(round((gy - ms.LS_CORNER) / ms.LS_QUAD_M))
        if not (0 <= i < ms.LS_SIZE and 0 <= j < ms.LS_SIZE): continue
        places.append(dict(id=pid, name=name, district=district, type=typ, importance=imp, lat=lat, lon=lon,
                           alt_m=float(dem) if re.match(r'^-?\d+(\.\d+)?$', dem) else None,
                           x=round(float(gx), 1), y=round(float(gy), 1), z=round(float(z[j, i]), 2),
                           hq=name in HQ))
    json.dump(dict(places=places, note='game metres; x east, y south, z ground'), open(OUT, 'w'), indent=1)
    hq = [p['name'] for p in places if p['hq']]
    print(len(places), 'places;', len(hq), 'HQ:', hq)


if __name__ == '__main__':
    main()
