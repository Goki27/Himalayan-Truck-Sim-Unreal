"""Where did the road go?  A top view of one place (game metres) with the road network at every stage of the build, and a list of what lies there:
  grey     the raw network of the data step (Data/Generated/<region>/kumaon_roads_raw.json, after the router)
  blue     the network of the Python chain (kumaon_roads.json: after finalize + structures)
  colour   the network the plugin prepared (net_prepared.json of a generator run), by class: NH grey-white, SH yellow, MDR green, ODR cyan, VIL pink, TRK brown; white dot = junction, red square = free end
  orange   main-road pieces (class 0-2) the chain dropped (kumaon_roads_lost.json), a line between their two ends
Usage: python -I Tools/region/gap_probe.py <region> <net_prepared.json> <x> <y> [--half 500] [--ppm 1.5] [--out file.png]
The picture goes to --out (default scratch/reg/probe_<region>_<x>_<y>.png); the roads of the plugin's network inside the window are listed on stdout (uid, class, ref, length, ends)."""
import argparse, json, math, os, sys
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, 'Tools', 'kumaon'))
from pngio import write_png

COL = {0: (215, 215, 225), 1: (235, 215, 90), 2: (110, 220, 110), 3: (90, 200, 235), 4: (240, 130, 190), 5: (170, 120, 70)}
CLS = ['NH', 'SH', 'MDR', 'ODR', 'VIL', 'TRK']


def draw_line(img, pts, x0, y0, ppm, color, width=1):
    """pts: N x 2 game metres; (x0, y0) = north-west corner of the window (y grows to the south = down in the picture)."""
    n = img.shape[0]
    for a, b in zip(pts[:-1], pts[1:]):
        L = math.hypot(b[0] - a[0], b[1] - a[1])
        k = max(2, int(L * ppm * 2))
        t = np.linspace(0.0, 1.0, k)
        px = ((a[0] + (b[0] - a[0]) * t - x0) * ppm).astype(int); py = ((a[1] + (b[1] - a[1]) * t - y0) * ppm).astype(int)
        for dx in range(-(width // 2), width // 2 + 1):
            for dy in range(-(width // 2), width // 2 + 1):
                qx, qy = px + dx, py + dy
                ok = (qx >= 0) & (qx < n) & (qy >= 0) & (qy < n)
                img[qy[ok], qx[ok]] = color


def dot(img, x, y, x0, y0, ppm, color, r=3):
    n = img.shape[0]
    cx = int((x - x0) * ppm); cy = int((y - y0) * ppm)
    img[max(0, cy - r):min(n, cy + r + 1), max(0, cx - r):min(n, cx + r + 1)] = color


def window_roads(roads, x, y, half):
    out = []
    for r in roads:
        p = np.asarray(r['pts'], float)
        if p[:, 0].max() < x - half or p[:, 0].min() > x + half or p[:, 1].max() < y - half or p[:, 1].min() > y + half: continue
        out.append((r, p[:, :2]))
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('region'); ap.add_argument('net'); ap.add_argument('x', type=float); ap.add_argument('y', type=float)
    ap.add_argument('--half', type=float, default=500.0); ap.add_argument('--ppm', type=float, default=1.5); ap.add_argument('--out', default='')
    ap.add_argument('--no-raw', action='store_true')
    a = ap.parse_args()
    gen = os.path.join(ROOT, 'Data', 'Generated', a.region)
    x0, y0 = a.x - a.half, a.y - a.half
    n = int(2 * a.half * a.ppm)
    img = np.full((n, n, 3), 18, np.uint8)
    if not a.no_raw:
        for r, p in window_roads(json.load(open(os.path.join(gen, 'kumaon_roads_raw.json')))['roads'], a.x, a.y, a.half):
            draw_line(img, p, x0, y0, a.ppm, (80, 80, 80))
    final = os.path.join(gen, 'kumaon_roads.json')
    if os.path.exists(final):
        for r, p in window_roads(json.load(open(final))['roads'], a.x, a.y, a.half):
            draw_line(img, p, x0, y0, a.ppm, (60, 90, 200))
    lost = os.path.join(gen, 'kumaon_roads_lost.json')
    if os.path.exists(lost):
        for l in json.load(open(lost)):
            if max(abs(l['a'][0] - a.x), abs(l['a'][1] - a.y)) < a.half or max(abs(l['b'][0] - a.x), abs(l['b'][1] - a.y)) < a.half:
                draw_line(img, np.array([l['a'][:2], l['b'][:2]]), x0, y0, a.ppm, (255, 140, 0))
    net = json.load(open(a.net))
    rows = window_roads(net['roads'], a.x, a.y, a.half)
    arms = {}
    for j in net['junctions']:
        for u, s in j['arms']: arms[(u, s)] = len(j['arms'])
    for r, p in rows:
        draw_line(img, p, x0, y0, a.ppm, COL.get(r['cls'], (255, 255, 255)), 3 if r['cls'] <= 2 else 2)
    for j in net['junctions']:
        if abs(j['x'] - a.x) < a.half and abs(j['y'] - a.y) < a.half: dot(img, j['x'], j['y'], x0, y0, a.ppm, (255, 255, 255), 2)
    print('uid  class ref  structure  length_m  start(x,y,z)  end(x,y,z)  start/end arms at the junction')
    for r, p in sorted(rows, key=lambda t: t[0]['cls']):
        q = r['pts']; L = float(np.hypot(*np.diff(p, axis=0).T).sum())
        sa, sb = arms.get((r['uid'], 0), 0), arms.get((r['uid'], 1), 0)
        for side, pt in ((0, q[0]), (1, q[-1])):
            if arms.get((r['uid'], side), 0) <= 1 and abs(pt[0] - a.x) < a.half and abs(pt[1] - a.y) < a.half: dot(img, pt[0], pt[1], x0, y0, a.ppm, (255, 0, 0), 4)
        print('%d  %s  %s  %s  %.0f  (%.0f, %.0f, %.1f)  (%.0f, %.0f, %.1f)  %d/%d' % (r['uid'], CLS[r['cls']], r.get('ref', ''), r.get('structure') or ('bridge' if r.get('bridge') else 'tunnel' if r.get('tunnel') else ''), L, q[0][0], q[0][1], q[0][2], q[-1][0], q[-1][1], q[-1][2], sa, sb))
    out = a.out or os.path.join(ROOT, '..', 'scratch', 'reg', 'probe_%s_%d_%d.png' % (a.region, a.x, a.y))
    write_png(out, img)
    print('picture:', os.path.abspath(out))


if __name__ == '__main__':
    main()
