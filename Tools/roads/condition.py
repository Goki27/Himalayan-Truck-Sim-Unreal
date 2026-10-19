"""HtsRoads: how broken a road is, stretch by stretch.

Real hill roads are not uniformly good: asphalt is patched, cracked and worn, edges crumble into the valley, culverts
wash out, landslides leave debris on the verge, and the minor roads turn to gravel and mud. This module gives every road a
deterministic condition profile c(s) in [0, 1] along its length (0 = fresh asphalt, 1 = broken / off-road) plus discrete
events, and turns it into
  - vertex data for the road material (wear, edge dirt, gravel / dirt blend), and
  - REAL geometry in the poor stretches (potholes, wheel ruts, loose stones, sunken patches, crumbled edges, debris on the
    verge), so the truck feels it: the wheel rays hit the same mesh that is drawn.
Fine detail (cracks, pebbles, corrugation) belongs to the material's normal map; geometry here stays at wavelengths the
cross-section grid can carry (class table `grid` in roadspec.py). Rule R8 (nothing solid in the drivable lane) is kept: debris
sits on the verge and at most intrudes into the outer third of the lane, low enough to drive over; stones are a few cm high.
"""
import numpy as np

# base condition range per road class (see roadspec.py). Producer 2026-10-19: roads here are broken, potholed, stony - even the
# trunk roads have bad stretches - so every class reaches into the poor range and the minor roads live there.
BASE = {0: (0.14, 0.64), 1: (0.24, 0.74), 2: (0.34, 0.80), 3: (0.42, 0.88), 4: (0.52, 0.96), 5: (0.80, 1.00)}
EVENTS_PER_KM = {0: 0.8, 1: 1.2, 2: 1.8, 3: 2.2, 4: 2.6, 5: 3.2}
UNPAVED = {'unpaved', 'ground', 'gravel', 'dirt', 'sand', 'compacted', 'earth', 'mud', 'grass', 'fine_gravel', 'pebblestone', 'rock'}
GOOD_SMOOTHNESS = {'excellent': -0.30, 'good': -0.18, 'intermediate': 0.0, 'bad': 0.15, 'very_bad': 0.28, 'horrible': 0.40,
                   'very_horrible': 0.50, 'impassable': 0.60}


def smoothstep(a, b, x):
    t = np.clip((np.asarray(x, np.float64) - a) / max(b - a, 1e-9), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def bump(s, s0, s1, edge=6.0):
    """1 inside [s0, s1], easing to 0 over `edge` metres outside."""
    return smoothstep(s0 - edge, s0 + edge * 0.2, s) * (1.0 - smoothstep(s1 - edge * 0.2, s1 + edge, s))


class Condition:
    def __init__(self, length, cls, hw, seed, surface='', smoothness='', grid=(1.0, 0.4), min_step=1.0):
        rng = np.random.default_rng(seed)
        self.rng = rng
        self.cls, self.hw, self.L = cls, hw, float(length)
        self.grid = grid                                  # (station spacing, column spacing) of the poor cross-section: sets the smallest pothole
        self.min_step = min_step
        self.unpaved = (surface in UNPAVED and cls >= 2) or cls == 5          # an OSM 'unpaved' tag on a national / state highway is a data quirk (works, mapping error): it stays tarmac, just poor
        lo, hi = BASE[cls]
        if self.unpaved:
            lo, hi = max(lo, 0.80), 1.0
        shift = GOOD_SMOOTHNESS.get(smoothness, 0.0)
        lo, hi = float(np.clip(lo + shift, 0.0, 0.95)), float(np.clip(hi + shift, 0.05, 1.0))
        knots = [0.0]
        while knots[-1] < self.L:
            knots.append(knots[-1] + float(rng.uniform(60.0, 380.0)))
        self.knots = np.array(knots)
        self.vals = lo + (hi - lo) * rng.beta(0.9, 1.1, len(knots))
        self.road_off = float(rng.normal(0.0, 0.05))
        self.events = []
        for _ in range(int(rng.poisson(EVENTS_PER_KM[cls] * self.L / 1000.0))):
            kind = str(rng.choice(['bite', 'washout', 'debris'], p=[0.45, 0.30, 0.25]))
            s0 = float(rng.uniform(0.0, self.L))
            ln = float(rng.uniform(6.0, 38.0))
            self.events.append(dict(kind=kind, s0=s0, s1=min(self.L, s0 + ln), side=int(rng.choice([-1, 1])), depth=float(rng.uniform(0.10, 0.40))))
        self.potholes = None

    def at(self, s):
        s = np.asarray(s, np.float64)
        c = np.interp(s, self.knots, self.vals) + self.road_off
        for e in self.events:
            c = np.maximum(c, 0.88 * bump(s, e['s0'], e['s1'], 10.0))
        return np.clip(c, 0.0, 1.0)

    def make_potholes(self):
        """Poisson potholes, denser where the road is worse; clusters of 1-3 around a seed hole. The smallest hole is about as
        wide as the cross-section grid can show (a hole between two stations would vanish)."""
        rng, hw = self.rng, self.hw
        ds = 0.5
        grid = np.arange(0.0, self.L, ds)
        c = self.at(grid)
        lam = 0.11 * np.power(c, 2.2) * ds
        count = rng.poisson(lam)
        rmin = max(0.3, 0.55 * max(self.grid))
        out = []
        for s, n in zip(grid[count > 0], count[count > 0]):
            for _ in range(int(n)):
                m = 1 + (rng.random() < 0.35) * int(rng.integers(1, 4))
                lat0 = float(rng.uniform(-hw + 0.25, hw - 0.25))
                for k in range(m):
                    r = float(np.clip(rng.lognormal(np.log(0.55), 0.3), rmin, max(1.1, rmin)))
                    cc = float(self.at(s))
                    out.append((float(s + rng.normal(0.0, 1.2) * (k > 0)), float(np.clip(lat0 + rng.normal(0.0, 0.8) * (k > 0), -hw + 0.2, hw - 0.2)),
                                r, float(rng.uniform(0.04, 0.12) * (0.6 + 0.8 * cc))))
        self.potholes = np.array(out, np.float64).reshape(-1, 4)
        return self.potholes

    def station_step(self, s):
        """Station spacing along the road: 2.5 m on good road, down to the class's finest spacing where the surface is broken."""
        return 2.5 - (2.5 - self.min_step) * smoothstep(0.25, 0.60, self.at(s))

    def displace(self, s, lat, half, hw):
        """Vertical displacement (m) of the surface at stations s (n,) and lateral offsets lat (m,) -> (n, m)."""
        rng = self.rng
        n, m = len(s), len(lat)
        S = s[:, None]
        L = lat[None, :]
        c = self.at(s)[:, None]
        dz = np.zeros((n, m))
        inside = (np.abs(L) <= hw + 1e-6)
        # slow undulation of the surface, stronger on poor road (6-14 m wavelength)
        ph = float(rng.uniform(0, 6.28))
        dz += c ** 1.5 * 0.035 * np.sin(S / 9.0 + ph + L * 0.35) * (1.0 - 0.5 * np.abs(L) / half)
        # wheel ruts on gravel / dirt and on the worst asphalt: two grooves where the tyres run
        rut = smoothstep(0.55, 0.88, c) * (1.0 if (self.unpaved or self.cls >= 3) else 0.5)
        dz -= 0.05 * rut * np.exp(-(((np.abs(L) - 0.42 * hw) / (0.2 * hw + 0.05)) ** 2)) * inside
        # loose stones and washboard: random bumps a few cm high, only on poor road
        dz += 0.03 * c ** 2 * rng.standard_normal((n, m)) * inside * smoothstep(0.35, 0.7, c)
        # potholes
        if self.potholes is None:
            self.make_potholes()
        P = self.potholes
        if len(P):
            order = np.argsort(P[:, 0])
            P = P[order]
            for ps, pl, pr, pd in P:
                i0 = np.searchsorted(s, ps - pr, 'left'); i1 = np.searchsorted(s, ps + pr, 'right')
                if i1 <= i0:
                    continue
                j = np.flatnonzero(np.abs(lat - pl) < pr)
                if len(j) == 0:
                    continue
                rho = np.hypot(s[i0:i1, None] - ps, lat[None, j] - pl) / pr
                t = np.clip(1.0 - rho * rho, 0.0, 1.0)
                dz[i0:i1, j] -= pd * t * t
        # events
        for e in self.events:
            w = bump(S, e['s0'], e['s1'], 3.0)
            side = e['side']
            if e['kind'] == 'bite':                               # the outer edge crumbles into the valley
                edge = smoothstep(0.55 * hw, half, side * L)
                dz -= e['depth'] * 1.2 * w * edge
            elif e['kind'] == 'washout':                          # a sunken patch across the carriageway (failed culvert, subsidence)
                dz -= e['depth'] * 0.55 * w * (1.0 - 0.45 * (np.abs(L) / half) ** 2)
            else:                                                 # debris on the verge, intruding at most into the outer third of the lane
                edge = smoothstep(0.55 * hw, 1.1 * hw, -side * L) * (1.0 - smoothstep(1.2 * hw, half + 0.1, -side * L))
                dz += e['depth'] * 0.9 * w * edge * (0.6 + 0.4 * np.sin(S * 2.1 + L * 3.7))
        return dz

    def vertex_data(self, s, lat, half, hw):
        """RGBA8 vertex colour (n, m, 4): R wear, G edge dirt, B gravel / dirt blend, A reserved."""
        c = self.at(s)[:, None]
        L = np.abs(lat)[None, :]
        wear = np.clip(0.12 + 0.85 * c + 0.10 * np.sin(s[:, None] / 7.0 + 1.3 * L), 0.0, 1.0)
        edge = np.clip((L / half) ** 1.6, 0.0, 1.0) * (0.3 + 0.7 * c)
        dirt = smoothstep(0.70, 0.95, c) * np.ones_like(L)
        if self.unpaved:
            dirt = np.ones_like(dirt)
            wear = np.maximum(wear, 0.85)
        out = np.zeros((len(s), len(lat), 4), np.uint8)
        out[..., 0] = (wear * 255).astype(np.uint8)
        out[..., 1] = (np.clip(edge, 0, 1) * 255).astype(np.uint8)
        out[..., 2] = (np.clip(dirt, 0, 1) * 255).astype(np.uint8)
        out[..., 3] = 255
        return out
