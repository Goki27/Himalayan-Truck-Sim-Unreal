"""Small Geometry Nodes builder for the bridge kit (Blender 5.2): write node trees as arithmetic instead of node-by-node calls.
    g = GN('GN_HTS_Bridge_X'); span = g.inp('SpanM', 20.0, 1.0, 400.0); n = g.floor(span / 2)
    g.row(obj, count=n, pos=lambda i: g.vec(i * 2, 0, 0)); g.done()
Every value is an S (a node socket) or a plain number; + - * / ** and unary - make Math nodes. Fields work: g.index() inside row() is the point index."""
import bpy, math


class S:
    """A node output socket with arithmetic."""
    def __init__(self, g, sock): self.g = g; self.s = sock
    def _bin(self, op, o, rev=False): return self.g.math(op, o, self) if rev else self.g.math(op, self, o)
    def __add__(self, o): return self._bin('ADD', o)
    def __radd__(self, o): return self._bin('ADD', o, True)
    def __sub__(self, o): return self._bin('SUBTRACT', o)
    def __rsub__(self, o): return self._bin('SUBTRACT', o, True)
    def __mul__(self, o): return self._bin('MULTIPLY', o)
    def __rmul__(self, o): return self._bin('MULTIPLY', o, True)
    def __truediv__(self, o): return self._bin('DIVIDE', o)
    def __rtruediv__(self, o): return self._bin('DIVIDE', o, True)
    def __pow__(self, o): return self._bin('POWER', o)
    def __neg__(self): return self.g.math('MULTIPLY', self, -1.0)


class GN:
    def __init__(self, name):
        old = bpy.data.node_groups.get(name)
        if old is not None: bpy.data.node_groups.remove(old)
        self.t = bpy.data.node_groups.new(name, 'GeometryNodeTree'); self.t.use_fake_user = True
        self.t.interface.new_socket('Geometry', in_out='OUTPUT', socket_type='NodeSocketGeometry')
        self.gi = self.t.nodes.new('NodeGroupInput'); self.go = self.t.nodes.new('NodeGroupOutput')
        self.rows = []; self._x = 0; self._idx = None

    # ---------------------------------------------------------------- plumbing
    def node(self, typ, **props):
        nd = self.t.nodes.new(typ)
        for k, v in props.items(): setattr(nd, k, v)
        nd.location = (self._x, -60 * len(self.t.nodes)); self._x += 6
        return nd

    def _set(self, sock, v):
        if isinstance(v, S): self.t.links.new(v.s, sock)
        elif v is not None: sock.default_value = v

    def inp(self, name, default, lo=None, hi=None, kind='NodeSocketFloat', desc=''):
        """A group input (a bridge parameter). lo / hi are the UI limits only; the real limits are checked by bridge_params.validate()."""
        it = self.t.interface.new_socket(name, in_out='INPUT', socket_type=kind)
        it.description = desc
        if default is not None: it.default_value = default
        if lo is not None: it.min_value = lo
        if hi is not None: it.max_value = hi
        return S(self, self.gi.outputs[name])

    def math(self, op, a, b=None, c=None):
        nd = self.node('ShaderNodeMath', operation=op)
        for k, v in enumerate((a, b, c)): self._set(nd.inputs[k], v)
        return S(self, nd.outputs[0])

    def vec(self, x, y, z):
        nd = self.node('ShaderNodeCombineXYZ')
        for k, v in enumerate((x, y, z)): self._set(nd.inputs[k], v)
        return S(self, nd.outputs[0])

    def obj(self, name, default=None):
        """An Object input (which piece variant to place: chosen by the Python driver from bridge_params.derive())."""
        s = self.inp(name, None, kind='NodeSocketObject')
        if default is not None: self.t.interface.items_tree[name].default_value = default
        return s

    def index(self): return S(self, self.node('GeometryNodeInputIndex').outputs[0])

    def deck_to_world(self, x, z, th):
        """A point (x, z) of the deck frame (X along the slope) in the bridge frame: the deck is turned up by th = atan(gradient) about Y."""
        c, s = self.cos(th), self.sin(th)
        return x * c - z * s, x * s + z * c

    def stack(self, obj, n_units, top_fn, height_fn, rot=None, nmax=40, extra_keep=None, scale_xy=None, pick=None):
        """Stacks of 1 m modules: n_units stacks, stack j has its top at top_fn(j) -> (x, y, z) and height height_fn(j) (<= 0: none).
        count = ceil(h), every module scaled z = h / count (uniform per stack, so the courses stay even). nmax caps the modules per stack."""
        g = self
        def parts(i):
            j = g.floor(i / nmax); m = g.mod(i, nmax)
            h = g.max(height_fn(j), 0.0); cnt = g.ceil(h - 1e-4); sz = h / g.max(cnt, 1.0)
            return j, m, h, cnt, sz
        def pos(i):
            j, m, h, cnt, sz = parts(i); x, y, z = top_fn(j)
            return g.vec(x, y, z - m * sz)
        def scale(i):
            j, m, h, cnt, sz = parts(i); sx, sy = scale_xy(j) if scale_xy else (1.0, 1.0)
            return g.vec(sx, sy, sz)
        def keep(i):
            j, m, h, cnt, sz = parts(i); k = g.lt(m, cnt - 0.5)
            return k * extra_keep(j) if extra_keep else k
        return g.row(obj, g.count(n_units * nmax, cap=400000), pos, rot=(lambda i: rot(g.floor(i / nmax))) if rot else None, scale=scale, keep=keep,
                     pick=(lambda i: pick(g.floor(i / nmax))) if pick else None)

    def floor(self, a): return self.math('FLOOR', a)
    def ceil(self, a): return self.math('CEIL', a)
    def round(self, a): return self.math('ROUND', a)
    def max(self, a, b): return self.math('MAXIMUM', a, b)
    def min(self, a, b): return self.math('MINIMUM', a, b)
    def mod(self, a, b): return self.math('FLOORED_MODULO', a, b)
    def sqrt(self, a): return self.math('SQRT', a)
    def sin(self, a): return self.math('SINE', a)
    def cos(self, a): return self.math('COSINE', a)
    def atan(self, a): return self.math('ARCTANGENT', a)
    def atan2(self, y, x): return self.math('ARCTAN2', y, x)
    def asin(self, a): return self.math('ARCSINE', a)
    def abs(self, a): return self.math('ABSOLUTE', a)
    def clamp(self, a, lo, hi): return self.max(self.min(a, hi), lo)
    def gt(self, a, b): return self.math('GREATER_THAN', a, b)          # 1.0 / 0.0
    def lt(self, a, b): return self.math('LESS_THAN', a, b)
    def sel(self, c, a, b): return c * a + (1 - c) * b                  # c in {0, 1}: a if c else b (numbers only)
    def fit(self, length, module):
        """Module count for a length, as bridge_params.fit_count: floor or floor + 1, whichever scale is nearer 1 in ratio (worst case sqrt 2 at 1.41 modules)."""
        n1 = self.max(self.floor(length / module), 1.0); s1 = length / (n1 * module); s2 = length / ((n1 + 1) * module)
        return n1 + self.gt(s1 * s2, 1.0)

    def count(self, a, cap=4000): return self.clamp(self.floor(a + 1e-6), 0, cap)      # instance counts never negative, never unbounded

    # ---------------------------------------------------------------- instance rows
    def row(self, obj, count, pos, rot=None, scale=None, keep=None, frame=None, pick=None):
        """count points; per point index i: pos(i) -> vector, rot(i) -> euler xyz (radians) vector, scale(i) -> vector; keep(i) -> 1 keeps the point.
        frame = (translation vector, euler vector): a rigid transform applied after (the deck frame on a gradient). Returns the instances socket."""
        line = self.node('GeometryNodeMeshLine'); self._set(line.inputs['Count'], count)
        line.inputs['Offset'].default_value = (0, 0, 0)
        i = S(self, self.node('GeometryNodeInputIndex').outputs[0])
        sp = self.node('GeometryNodeSetPosition'); self.t.links.new(line.outputs[0], sp.inputs['Geometry']); self._set(sp.inputs['Position'], pos(i))
        geo = sp.outputs[0]
        ip = self.node('GeometryNodeInstanceOnPoints'); self.t.links.new(geo, ip.inputs['Points'])
        if isinstance(obj, bpy.types.Collection):       # UV-offset variants: pick(i) chooses the child (children in name order)
            ci = self.node('GeometryNodeCollectionInfo', transform_space='ORIGINAL'); ci.inputs['Collection'].default_value = obj
            ci.inputs['Separate Children'].default_value = True; ci.inputs['Reset Children'].default_value = True
            self.t.links.new(ci.outputs[0], ip.inputs['Instance']); ip.inputs['Pick Instance'].default_value = True
            self._set(ip.inputs['Instance Index'], pick(i))
        else:
            oi = self.node('GeometryNodeObjectInfo', transform_space='ORIGINAL'); self._set(oi.inputs['Object'], obj); oi.inputs['As Instance'].default_value = True
            self.t.links.new(oi.outputs['Geometry'], ip.inputs['Instance'])
        if keep is not None:      # the Selection input, not Delete Geometry: deleting renumbers the points and the rot / scale fields would read shifted indices
            self._set(ip.inputs['Selection'], keep(i))
        if rot is not None:
            er = self.node('FunctionNodeEulerToRotation'); self._set(er.inputs[0], rot(i)); self.t.links.new(er.outputs[0], ip.inputs['Rotation'])
        if scale is not None: self._set(ip.inputs['Scale'], scale(i))
        out = ip.outputs[0]
        if frame is not None:
            tr = self.node('GeometryNodeTransform'); self.t.links.new(out, tr.inputs['Geometry'])
            self._set(tr.inputs['Translation'], frame[0])
            er = self.node('FunctionNodeEulerToRotation'); self._set(er.inputs[0], frame[1]); self.t.links.new(er.outputs[0], tr.inputs['Rotation'])
            out = tr.outputs[0]
        self.rows.append(out)
        return out

    def done(self):
        j = self.node('GeometryNodeJoinGeometry')
        for r in reversed(self.rows): self.t.links.new(r, j.inputs[0])       # the multi-input socket stacks the newest link first
        self.t.links.new(j.outputs[0], self.go.inputs[0])
        return self.t


def set_input(mod, name, value):
    """Blender 5.2: a GN modifier's inputs live in mod.properties.inputs.<identifier>.value (mod['Socket_1'] is gone)."""
    for it in mod.node_group.interface.items_tree:
        if getattr(it, 'in_out', None) == 'INPUT' and it.name == name:
            getattr(mod.properties.inputs, it.identifier).value = value
            return
    raise KeyError('no input %r on %s' % (name, mod.node_group.name))


def instances_of(ob, depsgraph=None):
    """Evaluated instances of a GN object: [(piece name, 4x4 matrix in the object's space)], for the golden lists and the tests."""
    dg = depsgraph or bpy.context.evaluated_depsgraph_get()
    dg.update()
    inv = ob.matrix_world.inverted(); out = []
    for inst in dg.object_instances:
        if inst.is_instance and inst.parent is not None and inst.parent.original == ob:
            out.append((inst.object.original.name, inv @ inst.matrix_world.copy()))
    return out
