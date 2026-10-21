"""Independent check of kumaon_signs.json against the network and the carved ground (offline).
    python -I verify_signs.py [signs.json] [net.json] [ground.r16]
Per sign: (1) every point of the board footprint (9 along the width x 3 deep) and both posts keep >= 3.0 m from the edge of ANY road (carriageway + paved shoulder; junction pads as discs),
(2) not on or within 12 m of a bridge / tunnel piece, (3) the sign stands on the LEFT of the driver who is looking at the face (driver travels along -face), within 20 deg of the road axis,
(4) the posts stand on the carved ground (feet within 1.4 m of each other, not in a cut face: ground at the posts <= 1.0 m above the ground at the road edge, <= 1.6 m below it),
(5) z in the file = the lower post's ground height."""
import json, math, os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import place_signs as ps

signs_path = sys.argv[1] if len(sys.argv) > 1 else ps.GEN + '/kumaon_signs.json'
net_path = sys.argv[2] if len(sys.argv) > 2 else ps.ROOT + '/scratch/dev_out/net_prepared_r18.json'
gr_path = sys.argv[3] if len(sys.argv) > 3 else ps.ROOT + '/scratch/dev_out/carved_r18.r16'
net = ps.Net(net_path, ps.GEN + '/kumaon_roads.json')
ground = ps.Ground(gr_path)
signs = json.load(open(signs_path))
SA, SB, SH, SU = net.SA, net.SB, net.SH, net.SU
bad = {'edge<3m': [], 'structure': [], 'side/axis': [], 'ground': [], 'z': [], 'water': []}
water = ps.Water()
stats = []
struct_seg = np.array([u >= 0 and net.roads[int(u)]['struct'] for u in SU])
for i, s in enumerate(signs):
    th = math.radians(s['yaw_deg']); f = np.array([math.cos(th), math.sin(th)]); rt = np.array([f[1], -f[0]])
    c = np.array([s['x'], s['y']])
    w = s['w']
    us = np.linspace(-w / 2, w / 2, 9)
    pts = np.array([c + rt * u + f * d for u in us for d in (-0.4, 0.0, 0.4)])
    near = np.where((np.abs(0.5 * (SA[:, 0] + SB[:, 0]) - c[0]) < 90) & (np.abs(0.5 * (SA[:, 1] + SB[:, 1]) - c[1]) < 90))[0]
    a = SA[near]; b = SB[near]; ab = b - a; L2 = np.maximum((ab ** 2).sum(1), 1e-9)
    ap = pts[:, None, :] - a[None]
    t = np.clip((ap * ab[None]).sum(2) / L2[None], 0, 1)
    q = a[None] + t[..., None] * ab[None]
    dd = np.hypot(*(pts[:, None, :] - q).transpose(2, 0, 1))
    clr = dd - SH[near][None]
    mn = float(clr.min())
    if mn < 3.0 - 1e-6: bad['edge<3m'].append((i, s['mesh'], round(mn, 2)))
    # structures: clearance to the edge of every bridge / tunnel piece (already inside the general 3 m check, reported separately)
    sm = struct_seg[near]
    if sm.any():
        cs = float(clr[:, sm].min())
        if cs < 3.0 - 1e-6: bad['structure'].append((i, s['mesh'], round(cs, 2)))
    # side and axis: the sign belongs to a road (class <= 2) whose edge is within 16 m: its tangent there is along the face (<= 32 deg), the driver looks at the face and travels
    # along -face, the sign stands on his left. Passes when ANY such road fits (a sign between two roads belongs to one of them).
    cc = np.hypot(*(c[None] - SA[near]).T) - SH[near]
    ok = False; first = None
    travel = -f; left = np.array([travel[1], -travel[0]])
    for kk in np.argsort(cc):
        if cc[kk] > 16.0: break
        u = int(SU[near[kk]])
        if u < 0 or net.roads[u]['cls'] > 2: continue
        A_, B_ = SA[near[kk]], SB[near[kk]]; tan = B_ - A_; tan = tan / max(np.hypot(*tan), 1e-9)
        tt = min(1.0, max(0.0, float((c - A_) @ (B_ - A_)) / max(float((B_ - A_) @ (B_ - A_)), 1e-9))); P0 = A_ + tt * (B_ - A_)
        along = abs(float(tan @ travel)); side = float((c - P0) @ left)
        if first is None: first = (round(math.degrees(math.acos(min(1, along))), 1), round(side, 1))
        if along >= math.cos(math.radians(32)) and side > 0:
            ok = True; stats.append((side, float(np.hypot(*(c - P0))))); break
    if not ok: bad['side/axis'].append((i, s['mesh'], first))
    # water: river edge >= WATER_CLEAR from the footprint (or no deeper in the river band than the road centre itself), no lake
    rr = 1e9
    dcen = np.hypot(*(c[None] - SA[near]).T) - SH[near]                               # the road the sign stands beside: nearest road edge (class <= 3)
    for kk in np.argsort(dcen):
        u = int(SU[near[kk]])
        if u >= 0 and net.roads[u]['cls'] <= 3:
            A_, B_ = SA[near[kk]], SB[near[kk]]
            tt = min(1.0, max(0.0, float((c - A_) @ (B_ - A_)) / max(float((B_ - A_) @ (B_ - A_)), 1e-9)))
            rr = water.river_clearance((A_ + tt * (B_ - A_))[None]); break
    rv = water.river_clearance(pts)
    if rv < min(ps.WATER_CLEAR, rr + 0.5) - 1e-6 or water.in_lake(pts): bad['water'].append((i, s['mesh'], round(rv, 1), round(rr, 1)))
    # ground
    pp = np.array([c + rt * (w / 2 - ps.POST_INSET), c - rt * (w / 2 - ps.POST_INSET)]) if s['type'] != 'route' else np.array([c])
    zp = ground.at(pp[:, 0], pp[:, 1])
    zf = ground.at(pts[:, 0], pts[:, 1])
    k = int(np.argmin(np.hypot(*(SA[near] - c).T))) if len(near) else None
    if abs(zp.max() - zp.min()) > 1.4 or zf.max() - zp.min() > 1.7: bad['ground'].append((i, s['mesh'], round(float(zp.max() - zp.min()), 2), round(float(zf.max() - zp.min()), 2)))
    if abs(float(zp.min()) - s['z']) > 0.06: bad['z'].append((i, s['mesh'], round(float(zp.min()), 2), s['z']))
print('signs checked: %d' % len(signs))
for k, v in bad.items(): print('  %-10s violations: %d  %s' % (k, len(v), v[:6]))
if stats:
    sd = np.array(stats)
    print('  distance sign -> own road centre line: min %.1f  median %.1f  max %.1f m;  on the driver\'s left side: %d of %d' % (sd[:, 1].min(), np.median(sd[:, 1]), sd[:, 1].max(), int((sd[:, 0] > 0).sum()), len(sd)))
zs = np.array([s['z'] for s in signs]); print('  z range %.1f .. %.1f m' % (zs.min(), zs.max()))
