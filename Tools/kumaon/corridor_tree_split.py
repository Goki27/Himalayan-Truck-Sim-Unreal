"""Which corridor trees stand beside a road (they get a solid trunk) and which do not, and the new pine's names. Plain Python, tested by test_corridor_tree_split.py."""
import collections, math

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
