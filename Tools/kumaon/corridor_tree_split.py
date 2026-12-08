"""Which corridor trees stand beside a road (they get a solid trunk) and which do not, and the new pine's names. Plain Python, tested by test_corridor_tree_split.py."""
import collections, math, zlib

CELL = 40.0
RENAME = {'CO_Pine_%02d' % i: 'CHIR_%02d' % i for i in range(1, 6)}          # the placer still writes the old pine names


class Roads:
    def __init__(self, graph):
        """graph = Data/Map/<map>/graph_v2.json: samples [s, x, y_north, z, half width, camber, left, right]; game y = -north."""
        self.grid = collections.defaultdict(list)
        for road in graph['roads']:
            s = road['samples']
            for a, b in zip(s, s[1:]):
                seg = (a[1], -a[2], b[1], -b[2], max(a[4], a[6], a[7]), max(b[4], b[6], b[7]))
                for i in range(int(min(seg[0], seg[2]) // CELL) - 1, int(max(seg[0], seg[2]) // CELL) + 2):
                    for j in range(int(min(seg[1], seg[3]) // CELL) - 1, int(max(seg[1], seg[3]) // CELL) + 2):
                        self.grid[(i, j)].append(seg)

    def edge(self, x, y):
        """Distance in metres from the nearest carriageway edge; infinite when none is within a grid cell."""
        best = math.inf
        for x0, y0, x1, y1, h0, h1 in self.grid.get((int(x // CELL), int(y // CELL)), ()):
            dx, dy = x1 - x0, y1 - y0
            t = max(0.0, min(1.0, ((x - x0) * dx + (y - y0) * dy) / (dx * dx + dy * dy or 1.0)))
            best = min(best, math.hypot(x - x0 - t * dx, y - y0 - t * dy) - (h0 + t * (h1 - h0)))
        return best


def split(instances, roads, near_m):
    """{mesh: [[x, y, z, yaw, sx, sy, sz]]} -> (near, far), pines renamed. near_m must stay below the grid cell."""
    near, far = {}, {}
    for mesh, rows in instances.items():
        for row in rows:
            if len(row) != 7:
                raise ValueError('bad instance row of %s: %r' % (mesh, row))
            (near if roads.edge(row[0], row[1]) <= near_m else far).setdefault(RENAME.get(mesh, mesh), []).append(row)
    return near, far


class Bands:
    """Which distance band from a road a position is in, on a coarse grid (good to about 25 m): 8.6 million trees cannot all be placed, and far ones are seen as a mass."""
    STEP = 25.0

    def __init__(self, graph, full_m, mid_m):
        cells = {(int(p[1] // self.STEP), int(-p[2] // self.STEP)) for road in graph['roads'] for a, b in zip(road['samples'], road['samples'][1:])
                 for p in _along(a, b, self.STEP)}
        self.full, self.mid = self._grow(cells, full_m), self._grow(cells, mid_m)

    def _grow(self, cells, radius):
        k = int(radius // self.STEP)
        reach = [(i, int(math.sqrt(max(0.0, (radius / self.STEP) ** 2 - i * i)))) for i in range(-k, k + 1)]
        return {(a + i, b + j) for a, b in cells for i, h in reach for j in range(-h, h + 1)}

    def every(self, x, y):
        """1 = every tree stays, 4 = one in four, 8 = one in eight."""
        c = (int(x // self.STEP), int(y // self.STEP))
        return 1 if c in self.full else 4 if c in self.mid else 8


def _along(a, b, step):
    n = max(1, int(math.hypot(b[1] - a[1], b[2] - a[2]) // step) + 1)
    return [[0, a[1] + (b[1] - a[1]) * i / n, a[2] + (b[2] - a[2]) * i / n] for i in range(n + 1)]


def plaza_keep_out(pieces, radius_m):
    """A circle round every placed piece of the toll plaza ({mesh: [[x, y, ...]]}): the aprons are wider than the carriageway the placer keeps clear of."""
    return [(r[0], r[1], radius_m) for rows in pieces.values() for r in rows]


def thin(instances, bands, keep_out):
    """Drops trees inside a keep-out circle (radius below CELL) and thins the far bands, by the position itself so every run keeps the same trees."""
    circles = collections.defaultdict(list)
    for x, y, r in keep_out:
        for i in (-1, 0, 1):
            for j in (-1, 0, 1):
                circles[(int(x // CELL) + i, int(y // CELL) + j)].append((x, y, r * r))
    out = {}
    for mesh, rows in instances.items():
        for row in rows:
            x, y = row[0], row[1]
            if any((x - a) ** 2 + (y - b) ** 2 < r2 for a, b, r2 in circles.get((int(x // CELL), int(y // CELL)), ())):
                continue
            n = bands.every(x, y)
            if n > 1 and (zlib.crc32(b'%d %d' % (round(x * 100), round(y * 100)))) % n:
                continue
            out.setdefault(mesh, []).append(row)
    return out
