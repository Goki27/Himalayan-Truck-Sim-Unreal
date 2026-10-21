"""Independent offline check of a sign manifest (Tools/roads/gen_sign_manifest.py) against the network, the carved ground and the water:
    python -I verify_manifest.py <signs_manifest.json> --net F --ground F [--rivers F] [--lakes F]     (without rivers / lakes: the region's own files, else the OSM water file named in the manifest)
Per sign: every point of the board footprint keeps >= 3.0 m from the edge of any road (carriageway + shoulder, junction pads as discs); the sign stands on the LEFT of the driver who looks at the face
(travels along -face) within 40 deg of the axis of a road section within 25 m (bends); the posts are on the carved ground (feet within 1.4 m, footprint not more than 1.7 m above the lowest foot); not in a river or lake;
z = ground at the lower post; no two signs closer than 20 m. Exit code 1 when anything fails."""
import argparse, json, math, os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import signlib as sl


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('manifest'); ap.add_argument('--net', required=True); ap.add_argument('--ground', required=True)
    ap.add_argument('--rivers', default=None); ap.add_argument('--lakes', default=None)
    ap.add_argument('--side-radius', type=float, default=25.0, help='road sections within this distance (m, from their edge) may be the road the sign belongs to (bends)')
    a = ap.parse_args()
    d = json.load(open(a.manifest, encoding='utf-8'))
    signs = d['signs'] if isinstance(d, dict) else d
    net = sl.Net(a.net, None, defer_refs=True)
    ground = sl.Ground(a.ground)
    rivers, lakes = a.rivers, a.lakes
    if isinstance(d, dict) and (rivers is None or lakes is None):                  # like the generator: the pipeline's own rivers / lakes, else the OSM water file of the manifest
        import gen_sign_manifest as gm
        rivers = rivers or gm.find_generated(d.get('region', ''), '_rivers.json'); lakes = lakes or gm.find_generated(d.get('region', ''), '_lakes.json')
        if (rivers is None or lakes is None) and os.path.isdir(d.get('osm') or ''):
            rv, lk = gm.osm_water(gm.Region(d['region'], d['center'][0], d['center'][1], d.get('h_scale', 19.0)), d['osm'])
            rivers = rivers or rv; lakes = lakes or lk
    water = sl.Water(rivers, lakes)
    SA, SB, SH, SU = net.SA, net.SB, net.SH, net.SU
    LO = np.minimum(SA, SB) - 90.0; HI = np.maximum(SA, SB) + 90.0                      # a segment is near a sign when its bounding box (+ 90 m) holds it: long segments count too
    bad = {'edge<3m': [], 'side/axis': [], 'ground': [], 'z': [], 'water': [], 'spacing': []}
    sides = 0
    for i, s in enumerate(signs):
        th = math.radians(s['yaw_deg']); f = np.array([math.cos(th), math.sin(th)]); rt = np.array([f[1], -f[0]])
        c = np.array([s['x'], s['y']]); w = s['w']
        pts = np.array([c + rt * u + f * dd for u in np.linspace(-w / 2, w / 2, 9) for dd in (-0.4, 0.0, 0.4)])
        near = np.where((LO[:, 0] <= c[0]) & (HI[:, 0] >= c[0]) & (LO[:, 1] <= c[1]) & (HI[:, 1] >= c[1]))[0]
        a_ = SA[near]; b_ = SB[near]; ab = b_ - a_; L2 = np.maximum((ab ** 2).sum(1), 1e-9)
        ap_ = pts[:, None, :] - a_[None]; t_ = np.clip((ap_ * ab[None]).sum(2) / L2[None], 0, 1)
        q = a_[None] + t_[..., None] * ab[None]
        dist = np.hypot(*(pts[:, None, :] - q).transpose(2, 0, 1))
        clr = dist - SH[near][None]
        if clr.min() < sl.CLEAR_EDGE - 1e-6: bad['edge<3m'].append((s['id'], round(float(clr.min()), 2)))
        tc = np.clip(((c[None] - a_) * ab).sum(1) / L2, 0.0, 1.0); P0s = a_ + tc[:, None] * ab                 # true point-to-segment distance of the sign centre
        cc = np.hypot(*(c[None] - P0s).T) - SH[near]
        ok = False; travel = -f; left = np.array([travel[1], -travel[0]])
        for kk in np.argsort(cc):
            if cc[kk] > a.side_radius: break                                                                  # a bend: the face looks 60 m back along the road, the local road may turn away from it
            u = int(SU[near[kk]])
            if u < 0 or net.roads[u]['cls'] > 3: continue
            tan = ab[kk] / math.sqrt(L2[kk])
            if abs(float(tan @ travel)) >= math.cos(math.radians(40)) and float((c - P0s[kk]) @ left) > 0: ok = True; break
        sides += ok
        if not ok: bad['side/axis'].append(s['id'])
        pp = np.array([c + rt * (w / 2 - sl.POST_INSET), c - rt * (w / 2 - sl.POST_INSET)]) if s['type'] != 'route' else np.array([c])
        zp = ground.at(pp[:, 0], pp[:, 1]); zf = ground.at(pts[:, 0], pts[:, 1])
        if abs(zp.max() - zp.min()) > 1.4 or zf.max() - zp.min() > 1.7: bad['ground'].append((s['id'], round(float(zp.max() - zp.min()), 2), round(float(zf.max() - zp.min()), 2)))
        if abs(float(zp.min()) - s['z']) > 0.06: bad['z'].append((s['id'], round(float(zp.min()), 2), s['z']))
        if water.river_clearance(pts) < sl.WATER_CLEAR - 1e-6 or water.in_lake(pts): bad['water'].append(s['id'])
    xy = np.array([[s['x'], s['y']] for s in signs])
    for i in range(len(signs)):
        dd = np.hypot(*(xy - xy[i]).T); dd[i] = 1e9
        if dd.min() < 20.0 and i < int(np.argmin(dd)): bad['spacing'].append((signs[i]['id'], round(float(dd.min()), 1)))
    print('signs checked: %d' % len(signs))
    for k, v in bad.items(): print('  %-9s violations: %d  %s' % (k, len(v), v[:12]))
    print('  on the driver\'s left side of a road: %d of %d' % (sides, len(signs)))
    sys.exit(1 if any(bad.values()) else 0)


if __name__ == '__main__':
    main()
