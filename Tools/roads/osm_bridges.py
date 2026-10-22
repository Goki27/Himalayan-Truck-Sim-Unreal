"""HtsRoads: the OpenStreetMap bridges of a map in game space, for the plugin's bridge stage (HtsNetworkOps::MarkOsmBridges).

structures.py keeps an OpenStreetMap bridge flag only where the bridge is 12 game metres or more long (228 real metres at 1:19) and stands 3 m over the natural ground: of the 8,913 bridge ways of the
six road classes in the Uttarakhand box 7 survive. The plugin puts a deck of its own on the road that lies nearest to each real bridge, so it needs to know where the bridges are: this file.
One entry per way with a bridge tag (any value but "no") and a road class of the game (a link counts as its road):
  id      OpenStreetMap way id                 cls    road class, 0 NH ... 5 TRK (roadspec.py)
  hw      highway tag                          real   real length in metres
  name    name:en or name                      ref    ref
  layer   layer tag (0 = none)                 kind   value of the bridge tag
  pts     the way in game metres [[x, y], ...] (x east, y south: the axes of the landscape)
Reads Data/Raw/osm/<region>/roads.json, writes Data/Generated/<region>/osm_bridges.json. A way whose middle lies outside the landscape is left out.
Usage: python -I Tools/roads/osm_bridges.py        (HTS_REGION=uttarakhand for the big map; without it Kumaon)"""
import collections, json, os, sys, time
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(HERE, '..', 'kumaon'))
import geo, mapspec as ms
from roadspec import CLASSES

OSM2CLS = {hw: cls for cls, spec in CLASSES.items() for hw in spec['osm']}
LIMIT_M = (ms.LS_SIZE - 1) * ms.LS_QUAD_M * 0.5 - 3.0        # the landscape square in game metres around the map centre, less a margin


def bridges_of(elements):
    """The bridge ways of the game classes in game space (the entries of the file) and why the others were left out."""
    seen = set()
    out = []
    skipped = collections.Counter()
    for e in elements:
        t = e.get('tags', {})
        kind = t.get('bridge', '')
        if e.get('type') != 'way' or not kind or kind == 'no':
            continue
        cls = OSM2CLS.get(t.get('highway', '').replace('_link', ''))
        if cls is None:
            skipped['not a road of the game'] += 1
            continue
        g = e.get('geometry')
        if not g or len(g) < 2 or e['id'] in seen:
            skipped['no geometry or a repeat'] += 1
            continue
        seen.add(e['id'])
        lat = np.array([p['lat'] for p in g]); lon = np.array([p['lon'] for p in g])
        x, y = geo.to_xy(lat, lon)
        real = float(np.hypot(np.diff(x), np.diff(y)).sum())
        if real < 1.0:
            skipped['shorter than 1 m'] += 1
            continue
        gx, gy = ms.real_xy_to_game(x, y)
        mid = len(gx) // 2
        if abs(gx[mid]) > LIMIT_M or abs(gy[mid]) > LIMIT_M:
            skipped['outside the landscape'] += 1
            continue
        try:
            layer = int(t.get('layer', 0) or 0)
        except ValueError:
            layer = 0
        out.append(dict(id=int(e['id']), cls=cls, hw=t['highway'], real=round(real, 1), name=t.get('name:en') or t.get('name', ''), ref=t.get('ref', ''), layer=layer, kind=kind,
                        pts=[[round(float(a), 2), round(float(b), 2)] for a, b in zip(gx, gy)]))
    out.sort(key=lambda b: b['id'])
    return out, skipped


def main():
    t0 = time.time()
    raw = json.load(open(os.path.join(geo.RAWOSM, 'roads.json'), encoding='utf-8'))
    out, skipped = bridges_of(raw['elements'])
    dst = os.path.join(geo.GEN, 'osm_bridges.json')
    json.dump(dict(region=geo.REGION, h_scale=ms.H_SCALE, count=len(out), bridges=out), open(dst, 'w', encoding='utf-8'), separators=(',', ':'))
    print('%d bridge ways of the game classes written to %s (%.0f s)' % (len(out), dst, time.time() - t0))
    for k, v in skipped.most_common():
        print('  left out, %s: %d' % (k, v))
    names = [c['name'] for _, c in sorted(CLASSES.items())]
    for ci, nm in enumerate(names):
        rr = [b['real'] for b in out if b['cls'] == ci]
        if rr:
            print('  %-3s %5d ways, median real length %.0f m, %d of 20 m or more' % (nm, len(rr), float(np.median(rr)), sum(1 for r in rr if r >= 20.0)))


if __name__ == '__main__':
    main()
