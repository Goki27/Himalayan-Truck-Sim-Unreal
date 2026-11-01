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
        self.rows = []; self._x = 0; self._idx = {}; self._cse = {}; self._imp = None; self._frame = None; self._frames = []

    # ---------------------------------------------------------------- plumbing
    def node(self, typ, **props):
        nd = self.t.nodes.new(typ)
        for k, v in props.items(): setattr(nd, k, v)
        nd.location = (self._x, -60 * len(self.t.nodes)); self._x += 6
        return nd

    def _local(self, v):
        """v in the tree being built: a socket of the parent tree (a bridge parameter or a value computed from parameters) becomes an input of the
        row group, linked on the group node in the parent (one input per parent socket, named after the parameter where there is one)."""
        if not isinstance(v, S) or self._imp is None or v.s.id_data == self.t: return v
        k = v.s.as_pointer()
        if k in self._imp['map']: return self._imp['map'][k][0]
        node = v.s.node
        if node.bl_idname in ('ShaderNodeMath', 'ShaderNodeCombineXYZ'):         # math on parameters: rebuilt inside the row from the raw parameters (the
            def arg(sock):                                                        # generator's graph keeps only the parameters and the rows)
                return self._local(S(self, sock.links[0].from_socket)) if sock.is_linked else float(sock.default_value)
            if node.bl_idname == 'ShaderNodeCombineXYZ': loc = self.vec(*(arg(node.inputs[q]) for q in range(3)))
            elif node.operation in self._UNARY: loc = self.math(node.operation, arg(node.inputs[0]))
            else: loc = self.math(node.operation, arg(node.inputs[0]), arg(node.inputs[1]))
            self._imp['map'][k] = (loc, None, None)
            return loc
        if True:
            name = v.s.name if node.bl_idname == 'NodeGroupInput' else '%s %d' % (node.label or node.name.split('.')[0], len(self._imp['map']) + 1)
            kind = {'VALUE': 'NodeSocketFloat', 'INT': 'NodeSocketInt', 'VECTOR': 'NodeSocketVector', 'OBJECT': 'NodeSocketObject', 'ROTATION': 'NodeSocketRotation',
                    'BOOLEAN': 'NodeSocketBool', 'COLLECTION': 'NodeSocketCollection'}[v.s.type]
            it = self.t.interface.new_socket(name, in_out='INPUT', socket_type=kind)
            self._imp['map'][k] = (S(self, self.gi.outputs[it.identifier]), v, it.identifier)
        return self._imp['map'][k][0]

    def _set(self, sock, v):
        v = self._local(v)
        if isinstance(v, S): self.t.links.new(v.s, sock)
        elif v is not None and sock.type == 'INT': sock.default_value = int(round(v)) if abs(v - round(v)) < 1e-9 else int(v)   # a folded number on an integer socket (the socket's float -> int cast)
        elif v is not None: sock.default_value = v

    def inp(self, name, default, lo=None, hi=None, kind='NodeSocketFloat', desc=''):
        """A group input (a bridge parameter). lo / hi are the UI limits only; the real limits are checked by bridge_params.validate()."""
        it = self.t.interface.new_socket(name, in_out='INPUT', socket_type=kind)
        it.description = desc
        if default is not None: it.default_value = default
        if lo is not None: it.min_value = lo
        if hi is not None: it.max_value = hi
        return S(self, self.gi.outputs[name])

    # readable graphs (producer 31 Oct): a value that depends on no modifier input is computed here in Python (with the Math node's own rules),
    # exact identities (x + 0, x * 1 ...) make no node, and the same operation on the same inputs is ONE node (shared by every row that needs it)
    _COMM = {'ADD', 'MULTIPLY', 'MAXIMUM', 'MINIMUM'}
    _UNARY = {'FLOOR', 'CEIL', 'ROUND', 'SQRT', 'SINE', 'COSINE', 'ARCTANGENT', 'ARCSINE', 'ABSOLUTE'}

    def _key(self, v):
        v = self._local(v)
        return ('s', v.s.as_pointer(), v.s.identifier) if isinstance(v, S) else ('c', v)

    @staticmethod
    def fold(op, a, b):
        """Blender's ShaderNodeMath on numbers (source/blender/nodes/... node_math_*: safe divide, floored modulo, safe sqrt / asin / power)."""
        F = math.floor
        if op == 'ADD': return a + b
        if op == 'SUBTRACT': return a - b
        if op == 'MULTIPLY': return a * b
        if op == 'DIVIDE': return a / b if b != 0 else 0.0
        if op == 'POWER':
            if a >= 0: return a ** b
            return a ** b if float(b).is_integer() else 0.0
        if op == 'FLOOR': return float(F(a))
        if op == 'CEIL': return float(math.ceil(a))
        if op == 'ROUND': return float(F(a + 0.5))
        if op == 'FLOORED_MODULO': return a - F(a / b) * b if b != 0 else 0.0
        if op == 'SQRT': return math.sqrt(a) if a > 0 else 0.0
        if op == 'SINE': return math.sin(a)
        if op == 'COSINE': return math.cos(a)
        if op == 'ARCTANGENT': return math.atan(a)
        if op == 'ARCTAN2': return math.atan2(a, b)
        if op == 'ARCSINE': return math.asin(max(-1.0, min(1.0, a)))
        if op == 'ABSOLUTE': return abs(a)
        if op == 'MAXIMUM': return max(a, b)
        if op == 'MINIMUM': return min(a, b)
        if op == 'GREATER_THAN': return 1.0 if a > b else 0.0
        if op == 'LESS_THAN': return 1.0 if a < b else 0.0
        return None

    def math(self, op, a, b=None, c=None):
        num = lambda v: isinstance(v, (int, float)) and not isinstance(v, bool)
        if c is None and num(a) and (b is None or num(b)):
            r = self.fold(op, float(a), float(b) if b is not None else 0.0)
            if r is not None: return r
        if c is None:
            if op == 'ADD' and num(b) and b == 0: return a
            if op == 'ADD' and num(a) and a == 0: return b
            if op == 'SUBTRACT' and num(b) and b == 0: return a
            if op == 'MULTIPLY' and num(b) and b == 1: return a
            if op == 'MULTIPLY' and num(a) and a == 1: return b
            if op == 'MULTIPLY' and ((num(a) and a == 0) or (num(b) and b == 0)): return 0.0
            if op == 'DIVIDE' and num(b) and b == 1: return a
        a, b, c = (self._local(v) for v in (a, b, c))
        ks = [self._key(v) for v in (a, b, c)]
        if op in self._COMM: ks[:2] = sorted(ks[:2], key=repr)
        key = (self.t.as_pointer(), 'math', op, tuple(ks))
        if key in self._cse: return self._cse[key]
        nd = self.node('ShaderNodeMath', operation=op)
        for k, v in enumerate((a, b, c)): self._set(nd.inputs[k], v)
        self._cse[key] = S(self, nd.outputs[0])
        return self._cse[key]

    def vec(self, x, y, z):
        key = (self.t.as_pointer(), 'vec', tuple(self._key(v) for v in (x, y, z)))
        if key in self._cse: return self._cse[key]
        nd = self.node('ShaderNodeCombineXYZ')
        for k, v in enumerate((x, y, z)): self._set(nd.inputs[k], v)
        self._cse[key] = S(self, nd.outputs[0])
        return self._cse[key]

    def euler(self, v):
        key = (self.t.as_pointer(), 'euler', self._key(v))
        if key not in self._cse:
            er = self.node('FunctionNodeEulerToRotation'); self._set(er.inputs[0], v); self._cse[key] = er.outputs[0]
        return self._cse[key]

    def obj(self, name, default=None):
        """An Object input (which piece variant to place: chosen by the Python driver from bridge_params.derive())."""
        s = self.inp(name, None, kind='NodeSocketObject')
        if default is not None: self.t.interface.items_tree[name].default_value = default
        return s

    def index(self):
        k = self.t.as_pointer()
        if k not in self._idx: self._idx[k] = S(self, self.node('GeometryNodeInputIndex').outputs[0])       # one Index field per tree
        return self._idx[k]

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
    def part(self, label):
        """Start a labelled frame in the generator's graph (deck, girders, piers ... with the clause that sizes it): the next rows go in it."""
        if len(label) > 63: raise ValueError('frame label over 63 characters (Blender cuts it, the clause would be lost): %r' % label)
        fr = self.t.nodes.new('NodeFrame'); fr.label = label; fr.label_size = 18; fr.shrink = True
        self._frame = fr; self._frames.append(fr)

    def row(self, obj, count, pos, rot=None, scale=None, keep=None, frame=None, pick=None):
        """count points; per point index i: pos(i) -> vector, rot(i) -> euler xyz (radians) vector, scale(i) -> vector; keep(i) -> 1 keeps the point.
        frame = (translation vector, euler vector): a rigid transform applied after (the deck frame on a gradient). Returns the instances socket.
        Readable graphs (31 Oct): every row is its own node group (Mesh Line -> Set Position -> Instance on Points and its formula); the values it
        takes from the generator (parameters, counts) are the row group's inputs, linked on its group node in the generator's graph."""
        label = obj.name.replace('GNV_', '').replace('SM_HTS_Br_', '').replace('SM_HTS_Rd_', '') if isinstance(obj, (bpy.types.Object, bpy.types.Collection))             else (obj.s.name if isinstance(obj, S) else 'piece')
        gname = 'HTS Row %s %02d %s' % (self.t.name.replace('GN_HTS_Bridge_', ''), len(self.rows) + 1, label)
        old = bpy.data.node_groups.get(gname)
        if old is not None: bpy.data.node_groups.remove(old)
        sub = bpy.data.node_groups.new(gname, 'GeometryNodeTree'); sub.use_fake_user = False
        sub.interface.new_socket('Instances', in_out='OUTPUT', socket_type='NodeSocketGeometry')
        parent = (self.t, self.gi, self._imp)
        self.t = sub; self.gi = sub.nodes.new('NodeGroupInput'); go = sub.nodes.new('NodeGroupOutput'); self._imp = dict(map={})
        try:
            line = self.node('GeometryNodeMeshLine'); self._set(line.inputs['Count'], count)
            line.inputs['Offset'].default_value = (0, 0, 0)
            i = self.index()
            sp = self.node('GeometryNodeSetPosition'); self.t.links.new(line.outputs[0], sp.inputs['Geometry']); self._set(sp.inputs['Position'], pos(i))
            ip = self.node('GeometryNodeInstanceOnPoints'); self.t.links.new(sp.outputs[0], ip.inputs['Points'])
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
                self.t.links.new(self.euler(rot(i)), ip.inputs['Rotation'])
            if scale is not None: self._set(ip.inputs['Scale'], scale(i))
            out = ip.outputs[0]
            if frame is not None:
                tr = self.node('GeometryNodeTransform'); self.t.links.new(out, tr.inputs['Geometry'])
                self._set(tr.inputs['Translation'], frame[0])
                self.t.links.new(self.euler(frame[1]), tr.inputs['Rotation'])
                out = tr.outputs[0]
            self.t.links.new(out, go.inputs[0])
            imports = self._imp['map']
            layout(sub)
        finally:
            self.t, self.gi, self._imp = parent
        gn = self.t.nodes.new('GeometryNodeGroup'); gn.node_tree = sub; gn.label = '%02d %s' % (len(self.rows) + 1, label)
        if self._frame is not None: gn.parent = self._frame
        for k, (local, src, ident) in imports.items():
            if ident is not None: self._set(gn.inputs[ident], src)
        self.rows.append(gn.outputs[0])
        return gn.outputs[0]

    def done(self):
        j = self.node('GeometryNodeJoinGeometry')
        for r in reversed(self.rows): self.t.links.new(r, j.inputs[0])       # the multi-input socket stacks the newest link first
        self.t.links.new(j.outputs[0], self.go.inputs[0])
        while True:                       # the parameter math the rows rebuilt themselves: no longer used here
            dead = [n for n in self.t.nodes if n.bl_idname in ('ShaderNodeMath', 'ShaderNodeCombineXYZ', 'FunctionNodeEulerToRotation', 'GeometryNodeInputIndex')
                    and not any(o.is_linked for o in n.outputs)]
            if not dead: break
            for n in dead: self.t.nodes.remove(n)
        # the generator's graph: parameters on the left, one column per part frame (its rows stacked), the join and the output on the right
        self.gi.location = (0, 0); x = 420
        def column(kids, x):                       # rows stacked by their own height (a group node grows with its inputs); wide enough for the frame label
            y = 0
            for n in kids:
                n.width = 420; n.location = (x, y); y -= 60 + 24 * len(n.inputs)
        for fr in self._frames:
            kids = [n for n in self.t.nodes if n.parent == fr]
            if kids: column(kids, x); x += 640
        loose = [n for n in self.t.nodes if n.bl_idname == 'GeometryNodeGroup' and n.parent is None]
        if loose: column(loose, x); x += 640
        j.location = (x, 0); self.go.location = (x + 260, 0)
        return self.t


def layout(t, dx=260, dy=190):
    """Left-to-right columns by the longest path from the inputs; frames keep their children together (a readable graph, not a pile at one spot)."""
    nodes = [n for n in t.nodes if n.bl_idname != 'NodeFrame']
    depth = {n.name: 0 for n in nodes}
    for _ in range(len(nodes)):
        changed = False
        for l in t.links:
            a, b = l.from_node.name, l.to_node.name
            if a in depth and b in depth and depth[b] < depth[a] + 1: depth[b] = depth[a] + 1; changed = True
        if not changed: break
    cols = {}
    for n in sorted(nodes, key=lambda n: ((n.parent.label if n.parent else ''), n.name)):
        d = depth[n.name]; k = cols.get(d, 0); cols[d] = k + 1
        n.location = (d * dx, -k * dy)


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
