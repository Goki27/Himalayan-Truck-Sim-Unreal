"""Cross section at a site: natural / carved ground along a line, and the roads near it (plan distance, design height).
usage: python -X utf8 -I xsec.py TAG X Y [angle_deg=0] [half=24] [step=1.0]"""
import json, math, os, sys
import numpy as np

S = r'D:\HimalayanTruckSim_UE\scratch'
R = r'D:\HimalayanTruckSim_UE\HimalayanTruckSim\Data\Generated\uttarakhand'
tag, x0, y0 = sys.argv[1], float(sys.argv[2]), float(sys.argv[3])
ang = math.radians(float(sys.argv[4])) if len(sys.argv) > 4 else 0.0
half = float(sys.argv[5]) if len(sys.argv) > 5 else 24.0
step = float(sys.argv[6]) if len(sys.argv) > 6 else 1.0
N = 8129; QUAD = 2.0; CORNER = -(N - 1) * QUAD * 0.5
car = np.memmap(os.path.join(S, 'uk_out', tag, 'carved.r16'), dtype='<u2', mode='r', shape=(N, N))
nat = np.memmap(os.path.join(R, 'kumaon_base.r16'), dtype='<u2', mode='r', shape=(N, N))
z_of = lambda v: 400.0 + (float(v) - 32768.0) * 160.0 / (100.0 * 128.0)


def sample(a, x, y):
    fx = (x - CORNER) / QUAD; fy = (y - CORNER) / QUAD
    i, j = int(math.floor(fx)), int(math.floor(fy)); tx, ty = fx - i, fy - j
    v = (a[j, i] * (1 - tx) * (1 - ty) + a[j, i + 1] * tx * (1 - ty) + a[j + 1, i] * (1 - tx) * ty + a[j + 1, i + 1] * tx * ty)
    return z_of(v)


net = json.load(open(os.path.join(S, 'uk_out', tag, 'net_prepared.json'), encoding='utf-8'))
near = []
for r in net['roads']:
    p = r['pts']
    best = None
    for k in range(len(p) - 1):
        ax, ay, az = p[k]; bx, by, bz = p[k + 1]
        ex, ey = bx - ax, by - ay; L2 = ex * ex + ey * ey
        t = 0.0 if L2 < 1e-9 else max(0.0, min(1.0, ((x0 - ax) * ex + (y0 - ay) * ey) / L2))
        d = math.hypot(x0 - (ax + t * ex), y0 - (ay + t * ey))
        if best is None or d < best[0]: best = (d, az + t * (bz - az))
    if best and best[0] < 30: near.append((best[0], r, best[1]))
near.sort(key=lambda t: t[0])
print('roads within 30 m of (%.1f, %.1f):' % (x0, y0))
for d, r, z in near[:9]:
    print('  uid %-7d cls %d w %.1f %-6s dist %5.1f m  road z %.2f' % (r['uid'], r['cls'], r['width'], ('deck' if (r['bridge'] or r['tunnel'] or r.get('structure')) else 'ground'), d, z))
print('section through (%.1f, %.1f) at %.0f deg:' % (x0, y0, math.degrees(ang)))
print('   off    natural   carved   delta')
t = -half
while t <= half + 1e-9:
    x = x0 + t * math.cos(ang); y = y0 + t * math.sin(ang)
    a = sample(nat, x, y); c = sample(car, x, y)
    print('%6.1f  %8.2f %8.2f %7.2f' % (t, a, c, c - a))
    t += step * 2
