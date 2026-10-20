"""Bridge decks against the ground: is the carved terrain ever above a deck surface?

audit_mesh.py leaves bridge and tunnel roads out ('built separately'), so ground that stood above a deck - a ridge across a river crossing, the far end of a stack
over a hairpin leg - was never measured, and it came out through the road surface (build 29: 77 of 492 decks). carve.carve_spans cuts it away; this check proves it.
Reads Data/Generated/kumaon_roads.json and kumaon_carved_z.npy. For every bridge piece (not tunnels) the ground is sampled across the carriageway (1 m steps) every 1.5 m
along the deck; a sample is bad where the ground is more than EXCEED_M above the deck surface.
Usage: python -I Tools/roads/audit_decks.py [--top N]"""
import json, os, sys
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(HERE, '..', 'kumaon'))
import geo, mapspec as ms

GEN = geo.GEN
EXCEED_M = 0.15
STEP_M = 1.5


def sample(z, x, y):
    q = ms.LS_QUAD_M
    fi = np.clip((x - ms.LS_CORNER) / q, 0, ms.LS_SIZE - 1.001); fj = np.clip((y - ms.LS_CORNER) / q, 0, ms.LS_SIZE - 1.001)
    i = fi.astype(np.int64); j = fj.astype(np.int64); a = fi - i; b = fj - j
    return (z[j, i] * (1 - a) + z[j, i + 1] * a) * (1 - b) + (z[j + 1, i] * (1 - a) + z[j + 1, i + 1] * a) * b


def measure(z, roads):
    """-> (pieces, km, rows) with rows = (max exceed m, uid, kind, length m, metres affected, x, y of the first bad sample), worst first."""
    rows = []; n = 0; length = 0.0
    for r in roads:
        if r.get('bridge') is not True or r.get('tunnel'): continue
        p = np.asarray(r['pts'], np.float64)
        if len(p) < 2: continue
        s = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(p[:, :2], axis=0).T))]); L = float(s[-1])
        n += 1; length += L
        if L < 3.0: continue
        half = r['width'] * 0.5
        ss = np.arange(0.0, L + 0.01, STEP_M)
        X = np.interp(ss, s, p[:, 0]); Y = np.interp(ss, s, p[:, 1]); Z = np.interp(ss, s, p[:, 2])
        dx = np.gradient(X); dy = np.gradient(Y); nn = np.maximum(np.hypot(dx, dy), 1e-9); dx /= nn; dy /= nn
        ex = np.full(len(ss), -1e9)
        for off in np.arange(-half, half + 0.01, 1.0):
            ex = np.maximum(ex, sample(z, X - dy * off, Y + dx * off) - Z)
        bad = ex > EXCEED_M
        if bad.any():
            k = int(np.argmax(bad))
            rows.append((float(ex.max()), r.get('uid'), r.get('structure') or '?', L, STEP_M * float(bad.sum()), float(X[k]), float(Y[k])))
    rows.sort(reverse=True)
    return n, length / 1000.0, rows


def main():
    top = int(sys.argv[sys.argv.index('--top') + 1]) if '--top' in sys.argv else 0
    data = json.load(open(os.path.join(GEN, 'kumaon_roads.json')))
    z = np.load(os.path.join(GEN, 'kumaon_carved_z.npy'), mmap_mode='r')
    n, km, rows = measure(z, data['roads'])
    print('bridge decks: %d pieces (%.1f km), ground above the deck surface on %d of them (%.0f m affected, worst %.1f m)' % (
        n, km, len(rows), sum(r[4] for r in rows), rows[0][0] if rows else 0.0))
    for r in rows[:top]:
        print('  %5.1f m  uid %s %-8s len %5.0f m  affected %5.1f m  at (%.0f, %.0f)' % r)


if __name__ == '__main__':
    main()
