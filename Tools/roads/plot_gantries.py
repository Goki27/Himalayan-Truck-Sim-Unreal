"""Top-down plan pictures of the planned gantries (numpy + the PNG writer only, no editor).
    python -I plot_gantries.py [--gantries F] [--out DIR] [--junctions 346,595,...] [--window 600] [--zoom 0,3,7] [--zoom-window 100]
Plan (one per junction): hill-shaded crop of the carved ground, the roads (NH orange, SH yellow, MDR white, ODR / village grey; bridges blue), junction pads (magenta rings), the roadside boards (green bars,
the ones a gantry replaces are red), and every gantry: the SPAN as a thick white line, the two LEGS (red squares, drawn 4 x too big in the plan), the boards as dark green bars along the span (their real position
and width), an arrow from the pivot along the face direction (toward the approaching traffic, 25 m) and its number. The junction centre is a red disc.
Zoom (one per gantry, true scale): legs as 0.6 m squares, a 3.0 m ring around each leg (nothing of a road edge may enter it), the 15 m zone around the span (dotted yellow), road edges (carriageway + shoulder) in a darker band."""
import json, math, os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, 'D:/HimalayanTruckSim_UE/HimalayanTruckSim/Tools/kumaon')
from pngio import write_png
import place_signs as ps
from plot_signs import Canvas, COL


def quad(cv, pts, color):
    """filled convex polygon (world metres)"""
    P = np.array([cv.px(*p) for p in pts])
    x0 = int(max(P[:, 0].min() - 1, 0)); x1 = int(min(P[:, 0].max() + 2, cv.W)); y0 = int(max(P[:, 1].min() - 1, 0)); y1 = int(min(P[:, 1].max() + 2, cv.W))
    if x0 >= x1 or y0 >= y1: return
    X, Y = np.meshgrid(np.arange(x0, x1) + 0.5, np.arange(y0, y1) + 0.5)
    m = np.ones(X.shape, bool)
    sgn = 1.0 if ((P[1, 0] - P[0, 0]) * (P[2, 1] - P[1, 1]) - (P[1, 1] - P[0, 1]) * (P[2, 0] - P[1, 0])) > 0 else -1.0
    for k in range(len(P)):
        a = P[k]; b = P[(k + 1) % len(P)]
        m &= sgn * ((b[0] - a[0]) * (Y - a[1]) - (b[1] - a[1]) * (X - a[0])) >= 0
    cv.img[y0:y1, x0:x1][m] = color


def ring(cv, c, r_m, color, n=120, width=1.0):
    pts = [(c[0] + r_m * math.cos(2 * math.pi * k / n), c[1] + r_m * math.sin(2 * math.pi * k / n)) for k in range(n + 1)]
    for a, b in zip(pts[:-1], pts[1:]): cv.line(a, b, color, width)


def stadium(cv, P, Q, r, color, step=0.9):
    """dotted outline of all points within r of the segment P-Q"""
    d = (Q - P); L = float(np.hypot(*d)); u = d / L; n = np.array([-u[1], u[0]])
    pts = []
    for s in np.arange(0, L, step): pts.append(P + u * s + n * r)
    for a in np.linspace(-math.pi / 2, math.pi / 2, 24): pts.append(Q + r * (u * math.cos(a) + n * math.sin(a)))
    for s in np.arange(L, 0, -step): pts.append(P + u * s - n * r)
    for a in np.linspace(math.pi / 2, 3 * math.pi / 2, 24): pts.append(P + r * (u * math.cos(a) + n * math.sin(a)))
    for k, p in enumerate(pts):
        if (k // 2) % 2 == 0: cv.disc(tuple(p), 0.25 if cv.scale > 6 else 0.8, color)


def draw_roads(cv, net, window_pad=30.0):
    x0, x1 = cv.cx - cv.window / 2 - window_pad, cv.cx + cv.window / 2 + window_pad
    y0, y1 = cv.cy - cv.window / 2 - window_pad, cv.cy + cv.window / 2 + window_pad
    for u, r in net.roads.items():
        P = r['P']
        if P[:, 0].max() < x0 or P[:, 0].min() > x1 or P[:, 1].max() < y0 or P[:, 1].min() > y1: continue
        half = r['width'] * 0.5 + ps.SHOULDER.get(r['cls'], 0.6)
        col = COL.get(r['cls'], (150, 150, 150))
        if r['struct']: col = (80, 160, 255)
        cv.road(P, half, tuple(int(v * 0.55) for v in col))
        cv.road(P, r['width'] * 0.5, col)
    for j in net.J:
        if abs(j['x'] - cv.cx) < cv.window / 2 + 20 and abs(j['y'] - cv.cy) < cv.window / 2 + 20 and len(j['arms']) >= 2:
            ring(cv, (j['x'], j['y']), max(j['r'], 1.5), (255, 0, 255), width=1.0)


def gantry_geom(g):
    th = math.radians(g['yaw_deg']); f = np.array([math.cos(th), math.sin(th)]); rt = np.array([f[1], -f[0]])
    c = np.array([g['x'], g['y']]); S = g['w']
    PL = c - rt * S / 2; PR = c + rt * S / 2            # rt = the driver's right: the left leg is at -rt
    return f, rt, c, PL, PR


def draw_gantry(cv, g, num, big_legs=True, signs=None):
    f, rt, c, PL, PR = gantry_geom(g)
    cv.line(PL, PR, (0, 0, 0), 7.0 if cv.scale < 6 else 12.0)
    cv.line(PL, PR, (255, 255, 255), 4.0 if cv.scale < 6 else 8.0)
    for b in g['boards']:                                # the boards, real width and position along the span
        a = c + rt * (b['cu'] - b['w'] / 2); e = c + rt * (b['cu'] + b['w'] / 2)
        n = f * 0.25
        quad(cv, [a - n, e - n, e + n, a + n], (10, 90, 40))
    rl = 2.0 if big_legs else 0.3
    for P in (PL, PR):
        quad(cv, [P + (f + rt) * rl, P + (f - rt) * rl, P + (-f - rt) * rl, P + (-f + rt) * rl], (0, 0, 0))
        k = rl * 0.7
        quad(cv, [P + (f + rt) * k, P + (f - rt) * k, P + (-f - rt) * k, P + (-f + rt) * k], (255, 40, 40))
    tip = c + f * 25.0
    cv.line(c, tip, (255, 255, 255), 2.0)
    cv.line(tip, tip - f * 5.0 + rt * 3.5, (255, 255, 255), 2.0); cv.line(tip, tip - f * 5.0 - rt * 3.5, (255, 255, 255), 2.0)
    cv.text(c + f * 8.0 + rt * (g['w'] / 2 + 4.0), str(num), (255, 255, 255), 3 if cv.scale < 6 else 4)


def main(argv):
    out = 'D:/HimalayanTruckSim_UE/scratch/gantry/plans'
    gpath = ps.GEN + '/kumaon_signs_gantry.json'
    junctions = None; window = 600.0; zoom = None; zwin = 100.0
    it = iter(argv)
    for a in it:
        if a == '--out': out = next(it)
        elif a == '--gantries': gpath = next(it)
        elif a == '--junctions': junctions = [int(v) for v in next(it).split(',')]
        elif a == '--window': window = float(next(it))
        elif a == '--zoom': zoom = [int(v) for v in next(it).split(',')]
        elif a == '--zoom-window': zwin = float(next(it))
    os.makedirs(out, exist_ok=True)
    net = ps.Net(ps.ROOT + '/scratch/dev_out/net_prepared_r18.json', ps.GEN + '/kumaon_roads.json')
    ground = ps.Ground(ps.ROOT + '/scratch/dev_out/carved_r18.r16')
    G = json.load(open(gpath))
    signs = json.load(open(ps.GEN + '/kumaon_signs.json'))
    replaced = {g['replaces']['index'] for g in G}
    legend = []
    if junctions is None: junctions = sorted({g['junction'] for g in G})[:3]
    for J in junctions:
        jn = net.J[J]
        mine = [(i, g) for i, g in enumerate(G) if g['junction'] == J]
        # centre the picture between the junction and its gantries
        pts = np.array([[jn['x'], jn['y']]] + [[g['x'], g['y']] for i, g in mine])
        cx, cy = pts.mean(axis=0)
        scale = 1500.0 / window
        cv = Canvas(cx, cy, window, scale)
        cv.hillshade(ground)
        draw_roads(cv, net)
        for si, s in enumerate(signs):
            if abs(s['x'] - cx) < window / 2 and abs(s['y'] - cy) < window / 2:
                f = np.array([math.cos(math.radians(s['yaw_deg'])), math.sin(math.radians(s['yaw_deg']))]); rt = np.array([f[1], -f[0]]); c = np.array([s['x'], s['y']])
                col = (255, 60, 60) if si in replaced else {'dir': (30, 220, 90), 'town': (70, 150, 255), 'route': (200, 200, 60)}[s['type']]
                cv.line(c - rt * s['w'] / 2, c + rt * s['w'] / 2, (0, 0, 0), 6.0); cv.line(c - rt * s['w'] / 2, c + rt * s['w'] / 2, col, 4.0)
        for i, g in enumerate(G):
            if abs(g['x'] - cx) < window / 2 and abs(g['y'] - cy) < window / 2: draw_gantry(cv, g, i)
        cv.disc((jn['x'], jn['y']), 3.0, (255, 0, 0))
        write_png(os.path.join(out, 'plan_gantry_J%d.png' % J), cv.img)
        legend.append('plan_gantry_J%d.png  junction %d at (%.0f, %.0f), window %.0f m, centre (%.0f, %.0f)' % (J, J, jn['x'], jn['y'], window, cx, cy))
        for i, g in enumerate(G):
            if abs(g['x'] - cx) < window / 2 and abs(g['y'] - cy) < window / 2:
                legend.append('   #%d  %s  span %.1f  yaw %.1f  %.0f m before J%d  turn %.1f deg  replaces roadside board %s' % (i, ' | '.join(g['lines']), g['w'], g['yaw_deg'], g['before_m'], g['junction'], g['turn_deg'], g['replaces']['mesh']))
    for gi in (zoom if zoom is not None else []):
        g = G[gi]
        f, rt, c, PL, PR = gantry_geom(g)
        scale = 1000.0 / zwin
        cv = Canvas(g['x'], g['y'], zwin, scale)
        cv.hillshade(ground)
        draw_roads(cv, net, 10.0)
        for si, s in enumerate(signs):
            if abs(s['x'] - g['x']) < zwin / 2 and abs(s['y'] - g['y']) < zwin / 2:
                ff = np.array([math.cos(math.radians(s['yaw_deg'])), math.sin(math.radians(s['yaw_deg']))]); rr = np.array([ff[1], -ff[0]]); cc = np.array([s['x'], s['y']])
                col = (255, 60, 60) if si in replaced else (30, 220, 90)
                cv.line(cc - rr * s['w'] / 2, cc + rr * s['w'] / 2, col, 5.0)
        stadium(cv, PL, PR, 15.0, (255, 230, 0))
        for P in (PL, PR): ring(cv, P, 3.0 + 0.42, (0, 255, 255), width=2.0)
        draw_gantry(cv, g, gi, big_legs=False)
        write_png(os.path.join(out, 'zoom_gantry_%d.png' % gi), cv.img)
        legend.append('zoom_gantry_%d.png  gantry %d at (%.1f, %.1f), window %.0f m (%.0f px/m): legs true size, cyan ring = 3 m around a leg, dotted yellow = 15 m zone around the span' % (gi, gi, g['x'], g['y'], zwin, scale))
    open(os.path.join(out, 'plan_legend.txt'), 'w').write('\n'.join(legend))
    print('\n'.join(legend))


if __name__ == '__main__':
    main(sys.argv[1:])
