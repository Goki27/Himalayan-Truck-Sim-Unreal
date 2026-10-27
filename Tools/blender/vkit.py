"""Builder kit for our own vehicles (Blender, headless): bevelled primitives, a wheel with tread / rim / hub, lamps, mirrors, seats, springs, channels, and procedural PBR textures with wear.

Used by model_indian_vehicles.py (called by rig_vehicle.py modelled()). Metres, Blender axes: x forward, +y left, z up. No maker names, no plate text. Blender's scripting is the one place Python is accepted.
A material is a name + a base colour + roughness / metal + a texture kind ('paint', 'steel', 'rubber', 'wood', 'fabric', 'plain'): the kind makes a 512 px base colour texture with noise, dirt rising from
the lower edge of every face (the UV of every face fills 0..1 of its own bounding box), scratches or rust, so a flat colour never reaches the game.
"""
import bpy, bmesh, math, os
import numpy as np
from mathutils import Vector, Matrix

TMP = 'D:/HimalayanTruckSim_UE/scratch/rig/tmp'
_MATS = {}
_RNG = np.random.default_rng(27102026)


def _noise(n, cells, rng):
    g = rng.random((cells, cells)); x = np.arange(n) * cells / n; i0 = np.floor(x).astype(int); f = x - i0; i1 = (i0 + 1) % cells; f = f * f * (3 - 2 * f)
    top = g[i0][:, i0] * (1 - f)[None, :] + g[i0][:, i1] * f[None, :]; bot = g[i1][:, i0] * (1 - f)[None, :] + g[i1][:, i1] * f[None, :]
    return top * (1 - f)[:, None] + bot * f[:, None]


def _fbm(n, rng, base=4, octaves=5):
    v = np.zeros((n, n)); a = 1.0; t = 0.0
    for o in range(octaves): v += a * _noise(n, base * 2 ** o, rng); t += a; a *= 0.5
    return v / t


def _texture(name, rgb, kind, n=512):
    rng = np.random.default_rng(abs(hash(name)) % (2 ** 32))
    big = _fbm(n, rng, 3, 5); fine = rng.random((n, n)); yy = np.linspace(0, 1, n)[:, None] * np.ones((1, n))      # yy = 0 at the bottom of the face after the image flip below
    base = np.array(rgb)[None, None, :]
    if kind == 'paint':
        tex = base * (0.93 + 0.12 * big + 0.03 * (fine - 0.5))[:, :, None]
        dirt = np.clip(1.0 - yy / 0.3, 0, 1) * (0.5 + 0.5 * _fbm(n, rng, 6, 4))                                      # road dirt up to 30 % of the height
        tex = tex * (1 - 0.35 * dirt)[:, :, None] + np.array([0.20, 0.15, 0.10])[None, None, :] * (0.3 * dirt)[:, :, None]
        sc = (rng.random((n, n)) > 0.9985); sc = np.maximum(sc, np.roll(sc, 1, 1)); tex = np.where(sc[:, :, None], tex * 0.55 + 0.25, tex)    # chips and scratches
    elif kind == 'steel':
        streak = _noise(n, 2, rng)[:, :1] * np.ones((1, n)) * 0.5 + 0.5 * _fbm(n, rng, 2, 3)
        rust = np.clip((_fbm(n, rng, 5, 5) - 0.55) * 4, 0, 1) * np.clip(1.0 - yy / 0.5, 0.3, 1)
        tex = base * (0.85 + 0.2 * streak + 0.04 * (fine - 0.5))[:, :, None]
        tex = tex * (1 - rust[:, :, None]) + np.array([0.42, 0.20, 0.08])[None, None, :] * rust[:, :, None] * 0.8
    elif kind == 'rubber':
        tex = base * (0.8 + 0.4 * fine + 0.2 * big)[:, :, None]
    elif kind == 'wood':
        grain = np.sin((np.arange(n)[None, :] * 0.05 + 6 * _fbm(n, rng, 2, 3)) * 2.0) * 0.5 + 0.5
        plank = ((np.arange(n)[:, None] // 64) % 2) * 0.08
        tex = base * (0.7 + 0.35 * grain + 0.1 * big - plank)[:, :, None]
    elif kind == 'fabric':
        wv = 0.9 + 0.1 * (np.sin(np.arange(n)[None, :] * 1.6) * np.sin(np.arange(n)[:, None] * 1.6)); tex = base * (wv * (0.9 + 0.2 * big))[:, :, None]
    else:
        tex = base * (0.95 + 0.1 * big)[:, :, None]
    return np.clip(tex, 0, 1)


def material(name, rgb, rough=0.6, metal=0.0, kind='paint', image=None):
    """A Principled material with its own texture of the given kind; glass (name has 'glass') is a dark translucent colour without a texture; image = a ready image to use as the base colour."""
    if name in _MATS: return _MATS[name]
    m = bpy.data.materials.new(name); m.use_nodes = True; nt = m.node_tree; b = nt.nodes['Principled BSDF']
    b.inputs['Roughness'].default_value = rough; b.inputs['Metallic'].default_value = metal; b.inputs['Base Color'].default_value = (*rgb, 1)
    if 'glass' in name.lower():
        b.inputs['Base Color'].default_value = (0.04, 0.06, 0.07, 1); b.inputs['Roughness'].default_value = 0.08
    elif image is not None or kind != 'none':
        if image is None:
            os.makedirs(TMP, exist_ok=True)
            arr = _texture(name, rgb, kind)
            px = np.ones((arr.shape[0], arr.shape[1], 4), np.float32); px[:, :, :3] = arr
            image = bpy.data.images.new('tx_' + name, arr.shape[1], arr.shape[0], alpha=False)
            image.pixels.foreach_set(px[::-1].reshape(-1)); image.filepath_raw = os.path.join(TMP, 'tx_%s.png' % name); image.file_format = 'PNG'; image.save()
            image = bpy.data.images.load(image.filepath_raw)
        t = nt.nodes.new('ShaderNodeTexImage'); t.image = image; nt.links.new(t.outputs['Color'], b.inputs['Base Color'])
    m.diffuse_color = (*rgb, 1)
    _MATS[name] = m
    return m


def reset():
    _MATS.clear()


class VMesh:
    """bmesh collector: every primitive takes its material, a face of it maps to 0..1 of its own bounding box (so a texture fills the face)."""

    def __init__(self, name, q=1):
        self.name = name; self.q = q; self.bm = bmesh.new(); self.mats = []; self.uv = self.bm.loops.layers.uv.verify()

    def mi(self, m):
        if m not in self.mats: self.mats.append(m)
        return self.mats.index(m)

    def _finish(self, faces, mat, lo, hi):
        mi = self.mi(mat); size = np.maximum(np.array(hi) - np.array(lo), 1e-6)
        for f in faces:
            if not f.is_valid: continue
            f.material_index = mi
            n = [abs(c) for c in f.normal]; a = n.index(max(n))
            u, v = (1, 2) if a == 0 else (0, 2) if a == 1 else (0, 1)
            for l in f.loops:
                co = l.vert.co; l[self.uv].uv = ((co[u] - lo[u]) / size[u], (co[v] - lo[v]) / size[v])

    def box(self, c, s, mat, bev=None, seg=None):
        """A bevelled box; bev default = 22 % of the thinnest side, at most 6 cm, none below 1.5 cm."""
        r = bmesh.ops.create_cube(self.bm, size=1.0); bmesh.ops.scale(self.bm, vec=s, verts=r['verts']); bmesh.ops.translate(self.bm, vec=c, verts=r['verts'])
        faces = list({f for v in r['verts'] for f in v.link_faces})
        if bev is None: bev = min(0.06, 0.22 * min(s)) if min(s) >= 0.015 else 0.0
        if bev > 5e-4:
            edges = list({e for v in r['verts'] for e in v.link_edges})
            rb = bmesh.ops.bevel(self.bm, geom=edges, offset=bev, offset_type='OFFSET', segments=seg or (1 + self.q), profile=0.5, affect='EDGES')
            new = set(rb['faces']); faces = list(new | {g for f in new for e in f.edges for g in e.link_faces})
        self._finish(faces, mat, (c[0] - s[0] / 2, c[1] - s[1] / 2, c[2] - s[2] / 2), (c[0] + s[0] / 2, c[1] + s[1] / 2, c[2] + s[2] / 2))

    def prism(self, pts, y0, y1, mat, bev=0.0, seg=None):
        """Polygon in the XZ plane extruded from y0 to y1; bev > 0 rounds every edge sharper than 30 degrees."""
        vs = [self.bm.verts.new((x, y0, z)) for x, z in pts]; f = self.bm.faces.new(vs)
        r = bmesh.ops.extrude_face_region(self.bm, geom=[f]); top = [e for e in r['geom'] if isinstance(e, bmesh.types.BMVert)]
        bmesh.ops.translate(self.bm, vec=(0, y1 - y0, 0), verts=top)
        geom = [e for e in r['geom']] + [f]
        faces = [e for e in geom if isinstance(e, bmesh.types.BMFace)]
        bmesh.ops.recalc_face_normals(self.bm, faces=faces)
        if bev > 5e-4:
            edges = [e for e in {e for g in faces for e in g.edges} if len(e.link_faces) == 2 and e.calc_face_angle(0) > math.radians(30)]
            try:
                rb = bmesh.ops.bevel(self.bm, geom=edges, offset=bev, offset_type='OFFSET', segments=seg or (2 + self.q), profile=0.5, affect='EDGES')
                new = set(rb['faces']); faces = list(new | {g for ff in new for e in ff.edges for g in e.link_faces} | set(faces))
            except Exception:
                pass
        xs = [p[0] for p in pts]; zs = [p[1] for p in pts]
        self._finish([g for g in faces if g.is_valid], mat, (min(xs), y0, min(zs)), (max(xs), y1, max(zs)))

    def cyl(self, c, r, length, axis, mat, seg=16, r2=None, cap=True):
        res = bmesh.ops.create_cone(self.bm, cap_ends=cap, segments=seg * (1 + (self.q > 1)) if seg >= 12 else seg, radius1=r, radius2=r if r2 is None else r2, depth=length)
        rot = {'z': Matrix.Identity(4), 'y': Matrix.Rotation(math.pi / 2, 4, 'X'), 'x': Matrix.Rotation(math.pi / 2, 4, 'Y')}[axis]
        bmesh.ops.transform(self.bm, matrix=Matrix.Translation(c) @ rot, verts=res['verts'])
        self._finish(list({f for v in res['verts'] for f in v.link_faces}), mat, (c[0] - r, c[1] - r, c[2] - r), (c[0] + r, c[1] + r, c[2] + r))

    def tube(self, p0, p1, r, mat, seg=10):
        p0 = Vector(p0); p1 = Vector(p1); d = p1 - p0
        if d.length < 1e-6: return
        res = bmesh.ops.create_cone(self.bm, cap_ends=True, segments=seg, radius1=r, radius2=r, depth=d.length)
        q = Vector((0, 0, 1)).rotation_difference(d.normalized()).to_matrix().to_4x4()
        bmesh.ops.transform(self.bm, matrix=Matrix.Translation((p0 + p1) / 2) @ q, verts=res['verts'])
        self._finish(list({f for v in res['verts'] for f in v.link_faces}), mat, (-1, -1, -1), (1, 1, 1))

    def path(self, pts, r, mat, seg=10):
        for a, b in zip(pts[:-1], pts[1:]): self.tube(a, b, r, mat, seg)

    def dome(self, c, r, mat, seg=14, squash=1.0):
        res = bmesh.ops.create_uvsphere(self.bm, u_segments=seg, v_segments=seg // 2, radius=r)
        bmesh.ops.scale(self.bm, vec=(1, 1, squash), verts=res['verts']); bmesh.ops.translate(self.bm, vec=c, verts=res['verts'])
        bmesh.ops.delete(self.bm, geom=[v for v in res['verts'] if v.co.z < c[2] - 1e-6], context='VERTS')
        vs = [v for v in res['verts'] if v.is_valid]
        self._finish(list({f for v in vs for f in v.link_faces}), mat, (c[0] - r, c[1] - r, c[2]), (c[0] + r, c[1] + r, c[2] + r))

    def torus(self, c, R, r, axis, mat, seg=28, rseg=8):
        """A ring of tube radius r around the axis 'x' | 'y' | 'z' at c."""
        verts = [[None] * rseg for _ in range(seg)]
        for i in range(seg):
            a = 2 * math.pi * i / seg
            for j in range(rseg):
                b = 2 * math.pi * j / rseg; rad = R + r * math.cos(b)
                verts[i][j] = self.bm.verts.new((rad * math.cos(a), rad * math.sin(a), r * math.sin(b)))
        faces = [self.bm.faces.new((verts[i][j], verts[(i + 1) % seg][j], verts[(i + 1) % seg][(j + 1) % rseg], verts[i][(j + 1) % rseg])) for i in range(seg) for j in range(rseg)]
        rot = {'z': Matrix.Identity(4), 'y': Matrix.Rotation(math.pi / 2, 4, 'X'), 'x': Matrix.Rotation(math.pi / 2, 4, 'Y')}[axis]
        vs = [v for row in verts for v in row]
        bmesh.ops.transform(self.bm, matrix=Matrix.Translation(c) @ rot, verts=vs)
        self._finish(faces, mat, (c[0] - R - r, c[1] - R - r, c[2] - R - r), (c[0] + R + r, c[1] + R + r, c[2] + R + r))

    def lathe(self, profile, c, mat, seg=40):
        """A body of revolution around the Y axis through c: profile = [(radius, y)...] open polyline (tyres, rims, drums)."""
        rings = []
        for i in range(seg):
            a = 2 * math.pi * i / seg; ca, sa = math.cos(a), math.sin(a)
            rings.append([self.bm.verts.new((r * ca, t, r * sa)) for r, t in profile])
        faces = []
        for i in range(seg):
            A, B = rings[i], rings[(i + 1) % seg]
            for k in range(len(profile) - 1):
                if profile[k][0] == 0 and profile[k + 1][0] == 0: continue
                if profile[k][0] == 0: faces.append(self.bm.faces.new((A[k], B[k + 1], A[k + 1])))
                elif profile[k + 1][0] == 0: faces.append(self.bm.faces.new((A[k], B[k], A[k + 1])))
                else: faces.append(self.bm.faces.new((A[k], B[k], B[k + 1], A[k + 1])))
        vs = [v for ring in rings for v in ring]
        bmesh.ops.translate(self.bm, vec=c, verts=vs)
        rr = max(p[0] for p in profile)
        self._finish(faces, mat, (c[0] - rr, c[1] - rr, c[2] - rr), (c[0] + rr, c[1] + rr, c[2] + rr))

    def to_object(self, name=None):
        bmesh.ops.recalc_face_normals(self.bm, faces=self.bm.faces)
        bmesh.ops.triangulate(self.bm, faces=self.bm.faces)
        me = bpy.data.meshes.new(name or self.name); self.bm.to_mesh(me); self.bm.free()
        for m in self.mats: me.materials.append(m)
        o = bpy.data.objects.new(name or self.name, me); bpy.context.scene.collection.objects.link(o)
        return o


# ------------------------------------------------------------------------------------------------ parts
def wheel_mesh(name, R, W, twin=None, truck=True, q=2):
    """Tyre with real sidewall, circumferential grooves and lugs, steel disc rim with hand holes' bosses, hub, lug nuts and a brake drum; axle along Y, centred on the origin. twin = distance between
    the centres of the two tyres of a twin wheel (one mesh)."""
    m = VMesh(name, q)
    rub = material('Tyre_Rubber', (0.025, 0.025, 0.028), 0.92, 0.0, 'rubber'); rim = material('Rim_Steel', (0.62, 0.64, 0.66), 0.45, 0.8, 'steel'); paint = material('Rim_Paint', (0.9, 0.88, 0.8), 0.5, 0.2, 'paint')
    drum = material('Brake_Drum', (0.22, 0.2, 0.19), 0.7, 0.6, 'steel')
    offs = [0.0] if twin is None else [-twin / 2, twin / 2]
    seg = 72 if truck else 56
    for off in offs:
        h = W / 2
        prof = [(R * 0.60, off - h * 0.92), (R * 0.74, off - h * 0.99), (R * 0.90, off - h * 0.97), (R * 0.985, off - h * 0.78), (R, off - h * 0.5), (R, off + h * 0.5), (R * 0.985, off + h * 0.78),
                (R * 0.90, off + h * 0.97), (R * 0.74, off + h * 0.99), (R * 0.60, off + h * 0.92)]
        m.lathe(prof, (0, 0, 0), rub, seg)
        for g in (-0.28, 0.0, 0.28):                                                                  # circumferential grooves cut into the tread
            m.lathe([(R * 0.992, off + g * h - 0.012), (R * 0.965, off + g * h - 0.006), (R * 0.965, off + g * h + 0.006), (R * 0.992, off + g * h + 0.012)], (0, 0, 0), rub, seg)
        nl = 36 if truck else 30
        for i in range(nl):                                                                           # tread lugs on the shoulders (block pattern)
            a = 2 * math.pi * (i + 0.5) / nl; ca, sa = math.cos(a), math.sin(a)
            for sgn in (-1, 1):
                m.box(((R - (0.017 if truck else 0.0185)) * ca, off + sgn * h * 0.64, (R - (0.017 if truck else 0.0185)) * sa), (0.03, h * 0.5, 0.022 if truck else 0.015), rub, 0.004, 1)
        # rim: a well, a lip, a dished disc, hand holes (rings of bosses), hub, lug nuts
        m.lathe([(R * 0.62, off - h * 0.9), (R * 0.60, off - h * 0.9), (R * 0.58, off - h * 0.70), (R * 0.36, off - h * 0.55), (R * 0.31, off - h * 0.62), (R * 0.31, off + h * 0.6)], (0, 0, 0), paint, seg)
        m.lathe([(R * 0.6, off - h * 0.93), (R * 0.64, off - h * 0.93), (R * 0.64, off - h * 0.84), (R * 0.6, off - h * 0.84)], (0, 0, 0), rim, seg)
        for i in range(10):
            a = 2 * math.pi * i / 10; ca, sa = math.cos(a), math.sin(a)
            m.torus((R * 0.43 * ca, off - h * 0.60, R * 0.43 * sa), R * 0.045, R * 0.012, 'y', rim, 14, 5)        # hand hole rims
            m.cyl((R * 0.255 * ca, off - h * 0.70, R * 0.255 * sa), R * 0.032, 0.03, 'y', rim, 6)               # lug nuts
        m.cyl((0, off - h * 0.70, 0), R * 0.17, 0.05, 'y', rim, 24)
        m.cyl((0, off - h * 0.74, 0), R * 0.08, 0.04, 'y', paint, 18)
    d = (twin or 0) / 2 + W / 2
    m.cyl((0, d - 0.04, 0), R * 0.34, 0.12, 'y', drum, 28)                                           # the brake drum / hub behind
    return m.to_object(name)


def socket(m, name, c):
    """A socket marker: a tiny box in a material named Socket_<name>; rig_vehicle.py turns it into an entry of <Name>_sockets.json and removes it from the mesh."""
    m.box(c, (0.008, 0.008, 0.008), material('Socket_' + name, (1.0, 0.0, 1.0), 0.5, 0.0, 'none'), 0.0)


def lamp(m, c, size, face, lens, housing, reflector, rim=None, sock=True):
    """A lamp on a face looking along `face` ('x', '-x', 'y', '-y'): housing box, reflector bowl (cone), lens plate, a bezel ring. A head, tail or amber lens also marks the socket the traffic system lights
    (Light_Head_L / R, Light_Tail_L / R, Indicator_FL / FR / RL / RR: the side from the sign of y, F / R from the face); sock=False for lamps that are not those (roof markers)."""
    ax = face.lstrip('-'); sgn = -1 if face.startswith('-') else 1
    sx, sy, sz = size
    off = {'x': (sgn * 1, 0, 0), 'y': (0, sgn * 1, 0)}[ax]
    t = sx if ax == 'x' else sy
    m.box(c, size, housing, 0.012, 2)
    cc = tuple(c[i] + off[i] * t * 0.35 for i in range(3)); r = min(sy if ax == 'x' else sx, sz) * 0.42
    m.cyl(cc, r, t * 0.3, ax, reflector, 20, r * 0.55)
    cl = tuple(c[i] + off[i] * t * 0.52 for i in range(3))
    m.box(cl, ((0.004, sy * 0.88, sz * 0.88) if ax == 'x' else (sx * 0.88, 0.004, sz * 0.88)), lens, 0.0)
    if rim is not None:
        m.torus(tuple(c[i] + off[i] * t * 0.5 for i in range(3)), r * 1.15, r * 0.07, ax, rim, 24, 6)
    side = 'L' if c[1] > 0 else 'R'
    name = {'Lamp_Head': 'Light_Head_' + side, 'Lamp_Tail': 'Light_Tail_' + side, 'Lamp_Amber': 'Indicator_' + ('F' if sgn > 0 else 'R') + side}.get(lens.name)
    if sock and name and abs(c[1]) > 0.05: socket(m, name, cl)

def mirror(m, base, arm_to, head_size, steel, dark, glass):
    """A truck mirror: two arms from a bracket to a framed head with a glass face (x forward)."""
    m.tube(base, arm_to, 0.012, steel, 8); b2 = (base[0], base[1], base[2] - 0.3); m.tube(b2, (arm_to[0], arm_to[1], arm_to[2] - 0.12), 0.012, steel, 8)
    c = (arm_to[0], arm_to[1], arm_to[2] - 0.06); sx, sy, sz = head_size
    m.box(c, head_size, dark, 0.012, 2)
    m.box((c[0] - sx * 0.52, c[1], c[2]), (0.004, sy * 0.86, sz * 0.86), glass, 0.0)


def leaf_spring(m, x, y, z, L, leaves, steel, seg=10):
    """A leaf spring along x: stacked arched plates getting shorter, a centre U-bolt clamp and an eye at each end."""
    for k in range(leaves):
        ll = L * (1 - 0.13 * k); w = 0.075; th = 0.011
        pts = [(x + ll * (t - 0.5), y, z + 0.035 * (1 - (2 * t - 1) ** 2) + k * th) for t in np.linspace(0, 1, seg)]
        for a, b in zip(pts[:-1], pts[1:]): m.box(((a[0] + b[0]) / 2, y, (a[2] + b[2]) / 2), (abs(b[0] - a[0]) + 0.004, w, th), steel, 0.002, 1)
    m.box((x, y, z + leaves * 0.011 + 0.04), (0.16, 0.12, 0.05), steel, 0.01, 2)
    for s in (-1, 1): m.cyl((x + s * L / 2, y, z), 0.025, 0.09, 'y', steel, 10)


def c_channel(m, p0, p1, h, w, t, mat, y_axis_flange=1):
    """A C-section rail along x between p0 and p1 (web h high, flanges w wide, thickness t) with a row of holes marked by bolts."""
    L = abs(p1[0] - p0[0]); cx = (p0[0] + p1[0]) / 2; y = p0[1]; z = p0[2]
    m.box((cx, y, z), (L, t, h), mat, 0.004, 1)
    for s in (-1, 1): m.box((cx, y + y_axis_flange * w / 2, z + s * (h / 2 - t / 2)), (L, w, t), mat, 0.004, 1)


def seat(m, c, w, d, h, fabric, frame, back=True):
    """A bus / cab seat: cushion, backrest with a headrest, a frame."""
    x, y, z = c
    m.box((x, y, z + 0.22), (d, w, 0.1), fabric, 0.03, 3)
    if back: m.box((x - d * 0.42, y, z + 0.5), (0.1, w, h), fabric, 0.03, 3); m.box((x - d * 0.42, y, z + 0.5 + h / 2 + 0.06), (0.09, w * 0.5, 0.12), fabric, 0.03, 2)
    for s in (-1, 1): m.tube((x - d * 0.3, y + s * w * 0.4, z), (x - d * 0.3, y + s * w * 0.4, z + 0.2), 0.012, frame, 8)
    m.box((x, y, z + 0.02), (d * 0.8, w * 0.9, 0.02), frame, 0.004, 1)


def cut_arches(o, wheels, extra=0.07):
    """Wheel wells: a cylinder per wheel cut from the shell o (from the inside of the wheel outwards through the wall)."""
    bpy.context.view_layer.objects.active = o
    for w in wheels:
        side = 1 if w['y'] > 0 else -1
        y_in = abs(w['y']) - w['w'] / 2 - 0.1; length = 1.2
        cut = bpy.data.objects.new('cut', bpy.data.meshes.new('cut')); bpy.context.scene.collection.objects.link(cut)
        bm = bmesh.new(); r = bmesh.ops.create_cone(bm, cap_ends=True, segments=32, radius1=w['R'] + extra, radius2=w['R'] + extra, depth=length)
        bmesh.ops.transform(bm, matrix=Matrix.Translation((w['x'], side * (y_in + length / 2), w['z'])) @ Matrix.Rotation(math.pi / 2, 4, 'X'), verts=r['verts'])
        bm.to_mesh(cut.data); bm.free()
        md = o.modifiers.new('arch', 'BOOLEAN'); md.operation = 'DIFFERENCE'; md.object = cut; md.solver = 'EXACT'; md.use_self = True
        bpy.ops.object.modifier_apply(modifier=md.name)
        bpy.data.objects.remove(cut, do_unlink=True)


def hub_wheel(mesh, x, y, z, R, w, twin=None, truck=True):
    o = wheel_mesh(mesh, R, w, twin=twin, truck=truck)
    return dict(mesh=mesh, x=x, y=y, z=z, R=R, w=w if twin is None else w + twin, obj=o)


def join(objs, name):
    for ob in bpy.context.scene.objects: ob.select_set(False)
    for o in objs: o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    if len(objs) > 1: bpy.ops.object.join()
    o = bpy.context.view_layer.objects.active; o.name = name; o.data.name = name
    return o


def slanted_plate(m, a, b, y0, y1, th, mat, out=1):
    """A thin plate on the line from a to b (x, z) in the XZ plane, thickness th toward `out` (+1: the side the normal (dz, -dx) points to), spanning y0..y1 (a windscreen, a slanted panel)."""
    dx, dz = b[0] - a[0], b[1] - a[1]; L = math.hypot(dx, dz); nx, nz = dz / L * out, -dx / L * out
    m.prism([a, b, (b[0] + nx * th, b[1] + nz * th), (a[0] + nx * th, a[1] + nz * th)], y0, y1, mat)


def arch_lip(m, x, y, z, R, w, mat, a0=8, a1=172, th=0.035, n=18):
    """The trim round the upper part of a wheel arch: a ring sector (inner radius R, thickness th, from a0 to a1 degrees, 90 = straight up) across w in y at y."""
    outer = [(x + (R + th) * math.cos(math.radians(a)), z + (R + th) * math.sin(math.radians(a))) for a in np.linspace(a0, a1, n)]
    inner = [(x + R * math.cos(math.radians(a)), z + R * math.sin(math.radians(a))) for a in np.linspace(a1, a0, n)]
    m.prism(outer + inner, y - w / 2, y + w / 2, mat, 0.006, 1)


def side_window(m, x, y, z, w, h, sgn, frame, glass, bar=0.04, slider=True, depth=0.03):
    """A window on a vehicle side at y (facing sgn = +1 left / -1 right): glass pane, four frame bars, and a vertical mullion with a sliding sash bar when `slider`."""
    m.box((x, y, z), (w, 0.01, h), glass, 0.0)
    for dz in (-1, 1): m.box((x, y + sgn * depth * 0.3, z + dz * (h / 2 - bar / 2)), (w + bar, depth, bar), frame, 0.008, 2)
    for dx in (-1, 1): m.box((x + dx * (w / 2 - bar / 2 + 0.0), y + sgn * depth * 0.3, z), (bar, depth, h), frame, 0.008, 2)
    if slider:
        m.box((x + w * 0.12, y + sgn * depth * 0.6, z), (bar * 0.8, depth * 0.8, h), frame, 0.006, 1)
        m.box((x - w * 0.2, y + sgn * depth * 0.6, z + h * 0.1), (w * 0.5, depth * 0.6, bar * 0.6), frame, 0.004, 1)


def lorry_axle_group(m, x, R, track, steel, chas, rubber, twin=False):
    """Axle beam, springs, shocks and (for a drive axle) a differential at x."""
    m.box((x, 0, R), (0.14, track * 2 - 0.2, 0.14), chas, 0.02, 2)
    if twin: m.cyl((x, 0, R), 0.24, 0.4, 'x', chas, 20, 0.2); m.dome((x, 0, R - 0.12), 0.2, chas, 20, 0.7)
    for s in (-1, 1):
        leaf_spring(m, x, s * (track - 0.42), R + 0.14, 1.4, 7, chas)
        m.tube((x - 0.1, s * (track - 0.5), R + 0.05), (x - 0.1, s * (track - 0.5), R + 0.35), 0.022, steel, 10)


def smooth(pts, it=2):
    """Chaikin corner cutting on a closed polygon: a rough outline becomes a rounded one (tanks, seats, panels); the polygon stays inside the original."""
    pts = [tuple(p) for p in pts]
    for _ in range(it):
        out = []
        for i in range(len(pts)):
            a, b = pts[i], pts[(i + 1) % len(pts)]
            out += [(0.75 * a[0] + 0.25 * b[0], 0.75 * a[1] + 0.25 * b[1]), (0.25 * a[0] + 0.75 * b[0], 0.25 * a[1] + 0.75 * b[1])]
        pts = out
    return pts
