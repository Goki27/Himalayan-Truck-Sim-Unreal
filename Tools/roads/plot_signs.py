"""Top-down plan pictures of the planned signs (numpy + the PNG writer only, no editor).
    python -I plot_signs.py [--signs F] [--out DIR] [--junctions 1026,1014,...] [--window 360]
For each junction: a hill-shaded crop of the carved ground, the roads (NH orange, SH yellow, MDR white, ODR / village grey; bridges blue, tunnels dark), the junction pads, and the signs:
a board is drawn as a bar across its width, with the face direction as an arrow and the post positions as dots, numbered (the numbers are listed in <out>/plan_legend.txt).
Also one overview of the whole corridor."""
import json, math, os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, 'D:/HimalayanTruckSim_UE/HimalayanTruckSim/Tools/kumaon')
from pngio import write_png
import place_signs as ps

DIGITS = {
    '0': ('111', '101', '101', '101', '111'), '1': ('010', '110', '010', '010', '111'), '2': ('111', '001', '111', '100', '111'), '3': ('111', '001', '111', '001', '111'),
    '4': ('101', '101', '111', '001', '001'), '5': ('111', '100', '111', '001', '111'), '6': ('111', '100', '111', '101', '111'), '7': ('111', '001', '010', '010', '010'),
    '8': ('111', '101', '111', '101', '111'), '9': ('111', '101', '111', '001', '111'), 'J': ('001', '001', '001', '101', '111'), 'S': ('111', '100', '111', '001', '111'),
    'R': ('110', '101', '110', '101', '101'), 'T': ('111', '010', '010', '010', '010'), 'D': ('110', '101', '101', '101', '110'),
}
COL = {0: (232, 135, 46), 1: (240, 205, 60), 2: (255, 255, 255), 3: (190, 190, 190), 4: (150, 150, 150), 5: (120, 120, 120)}


class Canvas:
    def __init__(self, cx, cy, window, scale):
        self.cx, self.cy, self.window, self.scale = cx, cy, window, scale
        self.W = int(window * scale)
        self.img = np.zeros((self.W, self.W, 3), np.uint8)

    def px(self, x, y):
        return (x - (self.cx - self.window / 2)) * self.scale, (y - (self.cy - self.window / 2)) * self.scale

    def hillshade(self, ground):
        n = self.W
        xs = self.cx - self.window / 2 + (np.arange(n) + 0.5) / self.scale
        ys = self.cy - self.window / 2 + (np.arange(n) + 0.5) / self.scale
        X, Y = np.meshgrid(xs, ys)
        z = ground.at(X, Y)
        gy, gx = np.gradient(z, 1.0 / self.scale)
        # light from the north-west
        sh = np.clip(0.5 + 0.9 * (-gx * 0.7 - gy * 0.7) / np.sqrt(1 + gx ** 2 + gy ** 2), 0, 1)
        zn = (z - z.min()) / max(z.max() - z.min(), 1.0)
        base = np.stack([90 + 60 * zn, 120 + 40 * zn, 80 + 40 * zn], -1)
        self.img[:] = np.clip(base * (0.55 + 0.7 * sh[..., None]), 0, 255).astype(np.uint8)
        # contours every 5 m
        k = np.floor(z / 5.0)
        edge = (k[:-1, :-1] != k[1:, :-1]) | (k[:-1, :-1] != k[:-1, 1:])
        m = np.zeros((n, n), bool); m[:-1, :-1] = edge
        self.img[m] = (self.img[m] * 0.8).astype(np.uint8)
        self.z = z

    def road(self, P, half, color, bridge=False):
        """filled thick polyline: every pixel within `half` m of the centre line."""
        for k in range(len(P) - 1):
            a = np.array(self.px(P[k, 0], P[k, 1])); b = np.array(self.px(P[k + 1, 0], P[k + 1, 1]))
            hw = half * self.scale
            x0 = int(max(min(a[0], b[0]) - hw - 1, 0)); x1 = int(min(max(a[0], b[0]) + hw + 2, self.W))
            y0 = int(max(min(a[1], b[1]) - hw - 1, 0)); y1 = int(min(max(a[1], b[1]) + hw + 2, self.W))
            if x0 >= x1 or y0 >= y1: continue
            X, Y = np.meshgrid(np.arange(x0, x1) + 0.5, np.arange(y0, y1) + 0.5)
            ab = b - a; L2 = max(float(ab @ ab), 1e-9)
            t = np.clip(((X - a[0]) * ab[0] + (Y - a[1]) * ab[1]) / L2, 0, 1)
            d = np.hypot(X - (a[0] + t * ab[0]), Y - (a[1] + t * ab[1]))
            m = d <= hw
            self.img[y0:y1, x0:x1][m] = color

    def line(self, p0, p1, color, width=1.0):
        a = np.array(self.px(*p0)); b = np.array(self.px(*p1))
        n = int(max(abs(b[0] - a[0]), abs(b[1] - a[1]), 1) * 2)
        for t in np.linspace(0, 1, n + 1):
            x, y = a + (b - a) * t
            r = width / 2
            for yy in range(int(y - r), int(y + r) + 1):
                for xx in range(int(x - r), int(x + r) + 1):
                    if 0 <= xx < self.W and 0 <= yy < self.W: self.img[yy, xx] = color

    def disc(self, p, r_m, color, ring=False):
        c = np.array(self.px(*p)); r = r_m * self.scale
        x0, x1 = int(max(c[0] - r - 2, 0)), int(min(c[0] + r + 3, self.W)); y0, y1 = int(max(c[1] - r - 2, 0)), int(min(c[1] + r + 3, self.W))
        if x0 >= x1 or y0 >= y1: return
        X, Y = np.meshgrid(np.arange(x0, x1) + 0.5, np.arange(y0, y1) + 0.5)
        d = np.hypot(X - c[0], Y - c[1])
        m = (np.abs(d - r) <= 1.0) if ring else (d <= r)
        self.img[y0:y1, x0:x1][m] = color

    def text(self, p, s, color=(255, 255, 255), size=2):
        x, y = self.px(*p)
        x = int(x); y = int(y)
        for ch in s:
            g = DIGITS.get(ch)
            if g is None: x += 4 * size; continue
            for r, row in enumerate(g):
                for c, v in enumerate(row):
                    if v == '1':
                        for dy in range(size):
                            for dx in range(size):
                                xx, yy = x + c * size + dx, y + r * size + dy
                                if 0 <= xx < self.W and 0 <= yy < self.W: self.img[yy, xx] = color
            x += 4 * size


def draw_signs(cv, signs, ids, centre_only=False, num=True):
    for s, i in zip(signs, ids):
        f = np.array([math.cos(math.radians(s['yaw_deg'])), math.sin(math.radians(s['yaw_deg']))])
        rt = np.array([f[1], -f[0]])
        c = np.array([s['x'], s['y']])
        col = {'dir': (30, 220, 90), 'town': (70, 150, 255), 'route': (255, 60, 60)}[s['type']]
        w = s['w']
        if not centre_only:
            cv.line(c - rt * w / 2, c + rt * w / 2, (0, 0, 0), 7.0)
            cv.line(c - rt * w / 2, c + rt * w / 2, col, 5.0)
            tip = c + f * 16.0
            cv.line(c, tip, (255, 255, 255), 2.0)
            cv.line(tip, tip - f * 4.0 + rt * 3.0, (255, 255, 255), 2.0); cv.line(tip, tip - f * 4.0 - rt * 3.0, (255, 255, 255), 2.0)
            for u in ((-(w / 2 - 0.5), (w / 2 - 0.5)) if s['type'] != 'route' else (0.0,)):
                cv.disc(c + rt * u, 0.7, (0, 0, 0))
            if num: cv.text(c + np.array([-7.0, 7.0]), str(i), (255, 255, 255), 2)
        else:
            cv.disc(c, 11.0, col)


def main(argv):
    out = 'D:/HimalayanTruckSim_UE/scratch/signs/plans'
    signs_path = ps.GEN + '/kumaon_signs.json'
    junctions = None; window = 380.0
    it = iter(argv)
    for a in it:
        if a == '--out': out = next(it)
        elif a == '--signs': signs_path = next(it)
        elif a == '--junctions': junctions = [int(v) for v in next(it).split(',')]
        elif a == '--window': window = float(next(it))
    os.makedirs(out, exist_ok=True)
    ps.load_metrics(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'sign_font_metrics.json'))
    net = ps.Net(ps.ROOT + '/scratch/dev_out/net_prepared_r18.json', ps.GEN + '/kumaon_roads.json')
    ground = ps.Ground(ps.ROOT + '/scratch/dev_out/carved_r18.r16')
    signs = json.load(open(signs_path))
    legend = []
    if junctions is None:
        c = {}
        for i, s in enumerate(signs):
            if s['type'] == 'dir': c.setdefault(s['junction'], []).append(i)
        junctions = sorted(c, key=lambda j: -len(c[j]))[:5]
    for J in junctions:
        jn = net.J[J]
        cv = Canvas(jn['x'], jn['y'], window, 3.0)
        cv.hillshade(ground)
        x0, x1 = jn['x'] - window / 2 - 30, jn['x'] + window / 2 + 30
        y0, y1 = jn['y'] - window / 2 - 30, jn['y'] + window / 2 + 30
        for u, r in net.roads.items():
            P = r['P']
            if P[:, 0].max() < x0 or P[:, 0].min() > x1 or P[:, 1].max() < y0 or P[:, 1].min() > y1: continue
            half = r['width'] * 0.5 + ps.SHOULDER.get(r['cls'], 0.6)
            col = COL.get(r['cls'], (150, 150, 150))
            if r['struct']: col = (80, 160, 255)
            cv.road(P, half, tuple(int(v * 0.55) for v in col))
            cv.road(P, r['width'] * 0.5, col)
        for j in net.J:
            if abs(j['x'] - jn['x']) < window / 2 + 20 and abs(j['y'] - jn['y']) < window / 2 + 20 and len(j['arms']) >= 3:
                cv.disc((j['x'], j['y']), max(j['r'], 3.0), (255, 0, 255), ring=True)
        near = [(s, i) for i, s in enumerate(signs) if abs(s['x'] - jn['x']) < window / 2 and abs(s['y'] - jn['y']) < window / 2]
        draw_signs(cv, [n[0] for n in near], [n[1] for n in near])
        # the junction centre
        cv.disc((jn['x'], jn['y']), 2.0, (255, 0, 0))
        write_png(os.path.join(out, 'plan_J%d.png' % J), cv.img)
        legend.append('plan_J%d.png  junction %d at (%.0f, %.0f), window %.0f m' % (J, J, jn['x'], jn['y'], window))
        for s, i in near:
            legend.append('   #%d %-5s yaw %6.1f  %s' % (i, s['type'], s['yaw_deg'], ' | '.join(s['lines'])))
    # overview of the corridor Haldwani - Almora
    cv = Canvas(-1550, 1100, 2600.0, 0.6)
    cv.hillshade(ground)
    for u, r in net.roads.items():
        if r['cls'] > 2: continue
        P = r['P']
        cv.road(P, max(r['width'] * 0.5, 4.0), COL[r['cls']])
    near = [(s, i) for i, s in enumerate(signs) if abs(s['x'] + 1550) < 1300 and abs(s['y'] - 1100) < 1300]
    draw_signs(cv, [n[0] for n in near], [n[1] for n in near], centre_only=True)
    write_png(os.path.join(out, 'plan_overview_corridor.png'), cv.img)
    legend.append('plan_overview_corridor.png: Almora - Haldwani corridor, 2600 m window around (-1550, 1100), %d signs shown (green dir, blue town, red route)' % len(near))
    open(os.path.join(out, 'plan_legend.txt'), 'w').write('\n'.join(legend))
    print('\n'.join(legend))


if __name__ == '__main__':
    main(sys.argv[1:])
