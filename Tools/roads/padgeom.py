"""HtsRoads junction geometry shared by the network step (finalize_roads.py: it stores every arm's connector curve with its junction, so the
terrain carve can flatten the ground under the real curve) and the mesh generator (gen_roads.add_pad_v3). One definition, so the road surface
and the ground under it can never disagree.

Every arm of a junction is carried from the road's end row to a small core around the junction centre by a quadratic curve that leaves the
road end in the road's own direction (the connector)."""
import math
import numpy as np


def end_heading(pts, atstart, reach=4.0):
    """Unit direction of travel INTO the junction at a road end, measured over the last ~`reach` metres of the polyline (xy)."""
    p = np.asarray(pts, np.float64)[:, :2]
    if not atstart: p = p[::-1]
    s = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(p, axis=0).T))])
    k = int(min(max(np.searchsorted(s, min(reach, 0.5 * s[-1])), 1), len(p) - 1))
    v = p[0] - p[k]                                   # from the road's inside toward its end = into the junction
    return v / max(float(np.hypot(*v)), 1e-9)


def core_radius(half_max):
    return float(np.clip(0.9 * half_max, 2.5, 7.0))


def connector(E, d, c0, core_r):
    """Centre line of the connector from the road end E (xy, heading d into the junction) to the core around c0.
    Returns (C (n, 2), tau (n, 2) unit tangents, t (n,) 0..1), or None when the road already ends at the core."""
    E = np.asarray(E, np.float64); d = np.asarray(d, np.float64); c0 = np.asarray(c0, np.float64)
    v = c0 - E
    D = float(np.hypot(*v))
    if D <= core_r + 0.8:
        return None
    u_hat = v / D
    T = c0 - u_hat * core_r
    L = float(np.hypot(*(T - E)))
    reach = 0.5 * L if float(np.dot(d, u_hat)) > 0.3 else 0.3 * L          # an arm that points away from the centre turns round quickly
    P1 = E + d * reach
    n = max(3, int(math.ceil(L / 2.0)) + 1)
    t = np.linspace(0.0, 1.0, n)[:, None]
    C = (1 - t) ** 2 * E + 2 * t * (1 - t) * P1 + t ** 2 * T
    dC = 2 * (1 - t) * (P1 - E) + 2 * t * (T - P1)
    tau = dC / np.maximum(np.hypot(dC[:, 0], dC[:, 1])[:, None], 1e-9)
    return C, tau, t[:, 0]


def ease(t):
    return t * t * (3.0 - 2.0 * t)
