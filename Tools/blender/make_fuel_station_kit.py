"""Indian fuel station kit (own work, procedural): canopies, island, dispenser, price board, kiosk, toilet, air / water stand, tank cover plates, vent pipe, bollard, lamp post, fire stand, slabs, kerb, arrow.

  blender -b --factory-startup --python Tools/blender/make_fuel_station_kit.py -- [--out D:/HimalayanTruckSim_UE/assets/fuel_station] [--only Name ...] [--no-render]

Needs the sign textures first: powershell -File Tools/fuel/fuel_signs.ps1 (Hindi + English: Blender cannot shape Devanagari).
Kit frame (metres, Blender axes): x along the island row (and the road), +Y = the FRONT (toward the road / the customer), Z up, every piece stands on z = 0 (slabs: top at 0). After the FBX
import in Unreal the front is -Y (the importer mirrors Y like for the vehicles: left = +Y in Blender is -Y in the engine). Real sizes: Docs/Research/FUEL_STATION_REFERENCE.md (tags S / E / D).
Writes per piece <out>/_ready/<Piece>/<Piece>.fbx with the object <Piece> and UCX_<Piece>_nn collision boxes (the LODs come from the engine's LOD group, set by the importer kind fbxkit), textures in <out>/textures,
<out>/fuel_kit_pieces.json (size, triangles) and QA renders in <out>/_ready/<Piece>/qa. The layout of the variants: Data/Fuel/fuel_kit.json (written by this script, read by the C++ placement).
The brand is fictional (deep teal, off-white, charcoal, a violet line); no real company name, logo, colour scheme or number; no plate text. Blender's scripting is the one place Python is accepted.
"""
import bpy, bmesh, json, math, os, sys, time
import numpy as np
from mathutils import Vector, Matrix

ARGV = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
OUT = ARGV[ARGV.index('--out') + 1] if '--out' in ARGV else 'D:/HimalayanTruckSim_UE/assets/fuel_station'
ONLY = [a for i, a in enumerate(ARGV) if i > ARGV.index('--only') and not a.startswith('--')] if '--only' in ARGV else []
RENDER = '--no-render' not in ARGV
TEX = os.path.join(OUT, 'textures')
T0 = time.time()


def log(*a): print('[fuel %5.1fs]' % (time.time() - T0), *a, flush=True)


# ------------------------------------------------------------------------------------------------ procedural textures (numpy)
def tile_noise(n, cells, rng):
    """Periodic value noise n x n with `cells` lattice cells (tiles seamlessly)."""
    g = rng.random((cells, cells))
    x = np.arange(n) * cells / n; i0 = np.floor(x).astype(int); f = x - i0; i1 = (i0 + 1) % cells
    f = f * f * (3 - 2 * f)
    top = g[i0][:, i0] * (1 - f)[None, :] + g[i0][:, i1] * f[None, :]
    bot = g[i1][:, i0] * (1 - f)[None, :] + g[i1][:, i1] * f[None, :]
    return top * (1 - f)[:, None] + bot * f[:, None]


def fbm(n, rng, base=4, octaves=5):
    v = np.zeros((n, n)); a = 1.0; tot = 0.0
    for o in range(octaves):
        v += a * tile_noise(n, base * 2 ** o, rng); tot += a; a *= 0.5
    return v / tot


def normal_from_height(h, strength):
    gx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * strength; gy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * strength
    nx, ny, nz = -gx, gy, np.ones_like(h)
    L = np.sqrt(nx * nx + ny * ny + nz * nz)
    return np.dstack([nx / L * 0.5 + 0.5, ny / L * 0.5 + 0.5, nz / L * 0.5 + 0.5])


def save_png(arr, path, nonc=False):
    h, w = arr.shape[:2]
    rgba = np.ones((h, w, 4), np.float32); rgba[:, :, :3] = np.clip(arr[:, :, :3], 0, 1)
    img = bpy.data.images.new(os.path.basename(path), w, h, alpha=False, float_buffer=False)
    img.pixels.foreach_set(rgba[::-1].reshape(-1)); img.filepath_raw = path; img.file_format = 'PNG'; img.save()
    if nonc: img.colorspace_settings.name = 'Non-Color'
    return img


TRIM = [  # 4 x 4 tiles: colour (sRGB-ish), roughness, metallic
    ((0.00, 0.42, 0.47), .45, 0), ((0.90, 0.89, 0.84), .5, 0), ((0.10, 0.10, 0.11), .6, 0), ((0.42, 0.26, 0.68), .45, 0),
    ((0.56, 0.58, 0.61), .35, .9), ((0.94, 0.75, 0.08), .5, 0), ((0.72, 0.10, 0.08), .5, 0), ((0.03, 0.03, 0.035), .9, 0),
    ((0.80, 0.74, 0.60), .85, 0), ((0.86, 0.87, 0.85), .3, 0), ((0.36, 0.41, 0.46), .55, .3), ((0.12, 0.11, 0.10), .6, .7),
    ((0.36, 0.21, 0.11), .75, 0), ((0.10, 0.26, 0.56), .5, 0), ((0.10, 0.46, 0.26), .5, 0), ((0.93, 0.75, 0.08), .5, 0)]


def make_textures():
    os.makedirs(TEX, exist_ok=True)
    rng = np.random.default_rng(26102026)
    S = 2048; T = 512
    bc = np.zeros((S, S, 3), np.float32); orm = np.zeros((S, S, 3), np.float32); hgt = np.zeros((S, S), np.float32)
    nz = fbm(S, rng, 8, 4); fine = rng.random((S, S))
    yy, xx = np.mgrid[0:T, 0:T]
    edge = np.minimum(np.minimum(xx, T - 1 - xx), np.minimum(yy, T - 1 - yy)) / 24.0
    edge = np.clip(edge, 0, 1)
    for k, (col, rough, metal) in enumerate(TRIM):
        r, c = divmod(k, 4); sl = (slice(r * T, (r + 1) * T), slice(c * T, (c + 1) * T))
        shade = 0.93 + 0.14 * nz[sl] + 0.03 * (fine[sl] - 0.5)
        tile = np.array(col)[None, None, :] * shade[:, :, None]
        tile *= (0.82 + 0.18 * edge)[:, :, None]                                 # darker toward the tile border: baked edge occlusion
        if k == 15:                                                            # hazard stripes yellow / black
            stripe = (((xx + yy) // 48) % 2).astype(np.float32)
            tile = np.where(stripe[:, :, None] > 0, np.array([0.93, 0.75, 0.08])[None, None, :], np.array([0.04, 0.04, 0.04])[None, None, :]) * shade[:, :, None]
        if k == 4: tile *= (0.94 + 0.06 * np.sin(yy * 0.9))[:, :, None]            # brushed steel
        if k == 10: tile *= (0.85 + 0.15 * np.sin(xx * 0.35))[:, :, None]          # roof sheet corrugation
        bc[sl] = tile
        ov = orm[sl]; ov[:, :, 0] = 0.9 + 0.1 * edge; ov[:, :, 1] = np.clip(rough + 0.08 * (nz[sl] - 0.5), 0, 1); ov[:, :, 2] = metal
        hgt[sl] = 0.5 + 0.04 * (nz[sl] - 0.5) + (0.0 if k != 10 else 0.05 * np.sin(xx * 0.35)) + (0.0 if k != 15 else 0.0)
    save_png(bc, os.path.join(TEX, 'T_FuelKit_Trim_BC.png'))
    save_png(normal_from_height(hgt, 6.0), os.path.join(TEX, 'T_FuelKit_Trim_N.png'), True)
    save_png(orm, os.path.join(TEX, 'T_FuelKit_Trim_ORM.png'), True)
    # concrete: 1024, tileable, 4 m per repeat, joints at the border
    n = 1024
    big = fbm(n, rng, 3, 5); fine = rng.random((n, n)); stain = fbm(n, rng, 2, 3)
    col = np.array([0.60, 0.585, 0.56])[None, None, :] * (0.88 + 0.22 * big + 0.05 * (fine - 0.5))[:, :, None] * (1.0 - 0.08 * np.clip(stain - 0.6, 0, 1) * 2)[:, :, None]
    ax = np.minimum(np.arange(n), n - 1 - np.arange(n)); joint = (np.minimum(ax[None, :], ax[:, None]) < 3)
    h = big * 0.5 + fine * 0.15; h[joint] -= 0.5
    col[joint] *= 0.45
    save_png(col, os.path.join(TEX, 'T_FuelKit_Concrete_BC.png'))
    save_png(normal_from_height(h, 5.0), os.path.join(TEX, 'T_FuelKit_Concrete_N.png'), True)
    o2 = np.dstack([np.where(joint, 0.4, 0.9 + 0.1 * big), 0.82 + 0.1 * fine, np.zeros((n, n))])
    save_png(o2, os.path.join(TEX, 'T_FuelKit_Concrete_ORM.png'), True)
    log('textures written')


# ------------------------------------------------------------------------------------------------ materials
IMG = {}


def img(name, nonc=False):
    p = os.path.join(TEX, name)
    if name not in IMG:
        im = bpy.data.images.load(p); IMG[name] = im
        if nonc: im.colorspace_settings.name = 'Non-Color'
    return IMG[name]


MATS = {}


def mat(key):
    if key in MATS: return MATS[key]
    spec = {'Trim': ('FuelKit_Trim', 'T_FuelKit_Trim_BC.png', 'T_FuelKit_Trim_N.png', 0.5, 0.0), 'Concrete': ('FuelKit_Concrete', 'T_FuelKit_Concrete_BC.png', 'T_FuelKit_Concrete_N.png', 0.85, 0.0),
            'Sign': ('FuelKit_Sign', 'T_FuelKit_Signs_BC.png', None, 0.45, 0.0), 'Fascia': ('FuelKit_Fascia', 'T_FuelKit_Fascia_BC.png', None, 0.45, 0.0),
            'Display': ('FuelKit_Display', 'T_FuelKit_Display_BC.png', None, 0.2, 0.0)}
    if key in spec:
        name, bc, nm, rough, metal = spec[key]
        m = bpy.data.materials.new(name); m.use_nodes = True; nt = m.node_tree; b = nt.nodes['Principled BSDF']
        t = nt.nodes.new('ShaderNodeTexImage'); t.image = img(bc); nt.links.new(t.outputs['Color'], b.inputs['Base Color'])
        if nm:
            n = nt.nodes.new('ShaderNodeTexImage'); n.image = img(nm, True); nn = nt.nodes.new('ShaderNodeNormalMap'); nt.links.new(n.outputs['Color'], nn.inputs['Color']); nt.links.new(nn.outputs['Normal'], b.inputs['Normal'])
        b.inputs['Roughness'].default_value = rough; b.inputs['Metallic'].default_value = metal
    else:
        m = bpy.data.materials.new('FuelKit_Glass_01' if key == 'Glass' else 'FuelKit_Lamp'); m.use_nodes = True; b = m.node_tree.nodes['Principled BSDF']
        if key == 'Glass': b.inputs['Base Color'].default_value = (0.05, 0.08, 0.09, 1); b.inputs['Roughness'].default_value = 0.05; b.inputs['Alpha'].default_value = 0.3; m.diffuse_color = (0.05, 0.08, 0.09, 1)
        else: b.inputs['Base Color'].default_value = (0.98, 0.95, 0.85, 1); b.inputs['Roughness'].default_value = 0.3
    MATS[key] = m
    return m


# ------------------------------------------------------------------------------------------------ geometry builder
class KMesh:
    def __init__(self, name, q=0):
        self.name = name; self.q = q; self.bm = bmesh.new(); self.mats = []; self.uv = self.bm.loops.layers.uv.verify(); self.cols = []     # q: extra detail (bevel segments, round parts), for the hero pieces

    def mi(self, key):
        if key not in self.mats: self.mats.append(key)
        return self.mats.index(key)

    def _uv(self, faces, key, how, lo, hi):
        mi = self.mi(key)
        for f in faces:
            f.material_index = mi
            n = [abs(c) for c in f.normal]; a = n.index(max(n))
            u, v = ((1, 2) if a == 0 else (0, 2) if a == 1 else (0, 1))
            flip = (a == 1 and f.normal[1] > 0) or (a == 0 and f.normal[0] < 0)                        # seen from outside, +y and -x faces run right to left
            for l in f.loops:
                co = l.vert.co
                if how[0] == 'trim':                                            # a flat colour: the middle of the tile
                    r, c = divmod(how[1], 4); l[self.uv].uv = ((c + 0.5 + 0.1 * ((co[u] - lo[u]) / max(hi[u] - lo[u], 1e-6) - 0.5)) / 4, 1 - (r + 0.5 + 0.1 * ((co[v] - lo[v]) / max(hi[v] - lo[v], 1e-6) - 0.5)) / 4)
                elif how[0] == 'cell':                                          # the face fills one cell of the sign atlas (4 x 4 cells of 512 x 256)
                    r, c = divmod(how[1], 4); fu = (co[u] - lo[u]) / max(hi[u] - lo[u], 1e-6); fu = 1 - fu if flip else fu; fv = (co[v] - lo[v]) / max(hi[v] - lo[v], 1e-6)
                    l[self.uv].uv = ((c + fu) / 4, 1 - (r + 1 - fv) / 4)
                elif how[0] == 'fascia':                                        # the strip repeats every 12 m along x
                    l[self.uv].uv = ((-co[0] if flip else co[0]) / 12.0, (co[2] - lo[2]) / max(hi[2] - lo[2], 1e-6));
                elif how[0] == 'world':                                         # metres / scale
                    l[self.uv].uv = (co[u] / how[1], co[v] / how[1])
                else:
                    l[self.uv].uv = ((co[u] - lo[u]) / max(hi[u] - lo[u], 1e-6), (co[v] - lo[v]) / max(hi[v] - lo[v], 1e-6))

    def box(self, c, s, key, how=None, bev=None, bseg=2):
        """A box; bev = bevel width (default: 18 % of the thinnest side, at most 12 mm, none below 5 cm and none on sign / display / glass plates)."""
        how = how or ('trim', 0)
        r = bmesh.ops.create_cube(self.bm, size=1.0); bmesh.ops.scale(self.bm, vec=s, verts=r['verts']); bmesh.ops.translate(self.bm, vec=c, verts=r['verts'])
        faces = list({f for v in r['verts'] for f in v.link_faces})
        if bev is None: bev = min(0.012, 0.18 * min(s)) if (min(s) >= 0.05 and key not in ('Sign', 'Display', 'Glass', 'Fascia')) else 0.0
        if bev > 1e-4:
            edges = list({e for v in r['verts'] for e in v.link_edges})
            rb = bmesh.ops.bevel(self.bm, geom=edges, offset=bev, offset_type='OFFSET', segments=bseg + self.q, profile=0.5, affect='EDGES')
            new = set(rb['faces'])                                                                   # the bevel returns only its new strips: the cube faces they border are the old ones, rebuilt
            faces = list(new | {g for f in new for e in f.edges for g in e.link_faces})
        self._uv(faces, key, how, (c[0] - s[0] / 2, c[1] - s[1] / 2, c[2] - s[2] / 2), (c[0] + s[0] / 2, c[1] + s[1] / 2, c[2] + s[2] / 2))

    def cyl(self, c, r, h, key, how=None, axis='z', seg=12, r2=None):
        how = how or ('trim', 0)
        res = bmesh.ops.create_cone(self.bm, cap_ends=True, segments=seg * (1 + self.q) if seg >= 10 else seg, radius1=r, radius2=r if r2 is None else r2, depth=h)
        rot = {'z': Matrix.Identity(4), 'y': Matrix.Rotation(math.pi / 2, 4, 'X'), 'x': Matrix.Rotation(math.pi / 2, 4, 'Y')}[axis]
        bmesh.ops.transform(self.bm, matrix=Matrix.Translation(c) @ rot, verts=res['verts'])
        self._uv(list({f for v in res['verts'] for f in v.link_faces}), key, how, (c[0] - r, c[1] - r, c[2] - h / 2), (c[0] + r, c[1] + r, c[2] + h / 2))

    def dome(self, c, r, key, how=None, seg=14):
        """The upper half of a sphere (a camera dome, a lamp lens)."""
        how = how or ('trim', 0)
        res = bmesh.ops.create_uvsphere(self.bm, u_segments=seg, v_segments=seg // 2, radius=r)
        bmesh.ops.translate(self.bm, vec=c, verts=res['verts'])
        low = [v for v in res['verts'] if v.co.z < c[2] - 1e-6]
        bmesh.ops.delete(self.bm, geom=low, context='VERTS')
        vs = [v for v in res['verts'] if v.is_valid]
        self._uv(list({f for v in vs for f in v.link_faces}), key, how, (c[0] - r, c[1] - r, c[2]), (c[0] + r, c[1] + r, c[2] + r))

    def seg(self, p0, p1, r, key, how=None, seg=6):
        """A round bar from p0 to p1."""
        p0 = Vector(p0); p1 = Vector(p1); d = p1 - p0; L = d.length
        res = bmesh.ops.create_cone(self.bm, cap_ends=True, segments=seg, radius1=r, radius2=r, depth=L)
        q = Vector((0, 0, 1)).rotation_difference(d.normalized()).to_matrix().to_4x4()
        bmesh.ops.transform(self.bm, matrix=Matrix.Translation((p0 + p1) / 2) @ q, verts=res['verts'])
        self._uv(list({f for v in res['verts'] for f in v.link_faces}), key, how or ('trim', 7), (-1, -1, -1), (1, 1, 1))

    def prism(self, pts, y0, y1, key, how=None):
        how = how or ('trim', 0)
        vs = [self.bm.verts.new((x, y0, z)) for x, z in pts]; f = self.bm.faces.new(vs)
        r = bmesh.ops.extrude_face_region(self.bm, geom=[f]); top = [e for e in r['geom'] if isinstance(e, bmesh.types.BMVert)]
        bmesh.ops.translate(self.bm, vec=(0, y1 - y0, 0), verts=top)
        faces = [e for e in r['geom'] if isinstance(e, bmesh.types.BMFace)] + [f]
        bmesh.ops.recalc_face_normals(self.bm, faces=faces)
        xs = [p[0] for p in pts]; zs = [p[1] for p in pts]
        self._uv(faces, key, how, (min(xs), y0, min(zs)), (max(xs), y1, max(zs)))

    def flat(self, pts, z0, z1, key, how=None):
        """Polygon in the XY plane extruded from z0 to z1 (road marks)."""
        how = how or ('trim', 1)
        vs = [self.bm.verts.new((x, y, z0)) for x, y in pts]; f = self.bm.faces.new(vs)
        r = bmesh.ops.extrude_face_region(self.bm, geom=[f]); top = [e for e in r['geom'] if isinstance(e, bmesh.types.BMVert)]
        bmesh.ops.translate(self.bm, vec=(0, 0, z1 - z0), verts=top)
        faces = [e for e in r['geom'] if isinstance(e, bmesh.types.BMFace)] + [f]
        bmesh.ops.recalc_face_normals(self.bm, faces=faces)
        xs = [p[0] for p in pts]; ys = [p[1] for p in pts]
        self._uv(faces, key, how, (min(xs), min(ys), z0), (max(xs), max(ys), z1))

    def wave(self, x0, x1, y0, y1, z, pitch, amp, thick, key, how=None):
        """A corrugated sheet: the profile (sine along x) runs the whole length of y."""
        how = how or ('trim', 10)
        n = max(8, int(round((x1 - x0) / pitch * 6)))
        xs = np.linspace(x0, x1, n + 1); zt = z + amp * np.sin((xs - x0) / pitch * 2 * math.pi)
        top0 = [self.bm.verts.new((x, y0, zz)) for x, zz in zip(xs, zt)]; top1 = [self.bm.verts.new((x, y1, zz)) for x, zz in zip(xs, zt)]
        bot0 = [self.bm.verts.new((x, y0, zz - thick)) for x, zz in zip(xs, zt)]; bot1 = [self.bm.verts.new((x, y1, zz - thick)) for x, zz in zip(xs, zt)]
        fs = []
        for i in range(n):
            fs.append(self.bm.faces.new((top0[i], top0[i + 1], top1[i + 1], top1[i])))
            fs.append(self.bm.faces.new((bot0[i + 1], bot0[i], bot1[i], bot1[i + 1])))
            fs.append(self.bm.faces.new((bot0[i], bot0[i + 1], top0[i + 1], top0[i])))
            fs.append(self.bm.faces.new((bot1[i + 1], bot1[i], top1[i], top1[i + 1])))
        fs.append(self.bm.faces.new((bot0[0], top0[0], top1[0], bot1[0]))); fs.append(self.bm.faces.new((top0[n], bot0[n], bot1[n], top1[n])))
        bmesh.ops.recalc_face_normals(self.bm, faces=fs)
        self._uv(fs, key, how, (x0, y0, z - amp), (x1, y1, z + amp))

    def col(self, c, s): self.cols.append((tuple(c), tuple(s)))

    def to_object(self, name):
        bmesh.ops.recalc_face_normals(self.bm, faces=self.bm.faces)
        bmesh.ops.triangulate(self.bm, faces=self.bm.faces)
        me = bpy.data.meshes.new(name); self.bm.to_mesh(me); self.bm.free()
        for k in self.mats: me.materials.append(mat(k))
        o = bpy.data.objects.new(name, me); bpy.context.scene.collection.objects.link(o)
        return o


def tri_count(o): return sum(len(p.vertices) - 2 for p in o.data.polygons)


def decimate_copy(o, name, ratio, floor=24):
    c = o.copy(); c.data = o.data.copy(); c.name = name; c.data.name = name
    bpy.context.scene.collection.objects.link(c)
    n = tri_count(c)
    if n <= floor: return c
    bm = bmesh.new(); bm.from_mesh(c.data); bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.0005); bm.to_mesh(c.data); bm.free()
    bpy.context.view_layer.objects.active = c
    md = c.modifiers.new('d', 'DECIMATE'); md.decimate_type = 'COLLAPSE'; md.ratio = max(min(ratio, 1.0), 0.02); md.use_collapse_triangulate = True
    bpy.ops.object.modifier_apply(modifier=md.name)
    return c


# ------------------------------------------------------------------------------------------------ detail helpers (hardware that makes a piece read as built, not blocked out)
AXES = {'z': (0, 0, 1), 'y': (0, 1, 0), 'x': (1, 0, 0), '-z': (0, 0, -1), '-y': (0, -1, 0), '-x': (-1, 0, 0)}


def hexbolt(m, c, axis='z', r=0.011, h=0.008, col=4, washer=True):
    """A hex head bolt with a washer lying on the surface at c; the head points along axis ('x', 'y', 'z', or '-x' ... for a face looking the other way)."""
    off = AXES[axis]; ax = axis.lstrip('-')
    if washer: m.cyl(tuple(c[i] + off[i] * 0.0015 for i in range(3)), r * 1.55, 0.003, 'Trim', ('trim', 4), ax, 14)
    m.cyl(tuple(c[i] + off[i] * (0.003 + h / 2) for i in range(3)), r, h, 'Trim', ('trim', col), ax, 6)


def bolt_row(m, p0, p1, n, axis='y', r=0.011, col=4):
    for k in range(n):
        t = k / max(n - 1, 1); hexbolt(m, tuple(p0[i] + (p1[i] - p0[i]) * t for i in range(3)), axis, r, 0.008, col)


def rivet_row(m, p0, p1, n, axis='y', r=0.008):
    for k in range(n):
        t = k / max(n - 1, 1); c = tuple(p0[i] + (p1[i] - p0[i]) * t for i in range(3)); off = AXES[axis]
        m.cyl(tuple(c[i] + off[i] * 0.003 for i in range(3)), r, 0.006, 'Trim', ('trim', 4), axis.lstrip('-'), 8)


def louvres(m, c, w, h, n, key=('trim', 2), axis_y=1):
    """A vent grille on a +y / -y face: n slats between a frame."""
    x, y, z = c
    m.box((x, y, z), (w, 0.02, h), 'Trim', ('trim', 2), 0.0)
    for k in range(n):
        zz = z - h / 2 + (k + 0.5) * h / n
        m.box((x, y + axis_y * 0.012, zz), (w - 0.04, 0.03, h / n * 0.45), 'Trim', key, 0.003, 1)


def anchor_plate(m, c, w, d, nb=4, t=0.03, thread=0.04):
    """A steel base plate with an anchor bolt (stud, washer, nut, thread) in each corner."""
    x, y, z = c
    m.box((x, y, z + t / 2), (w, d, t), 'Trim', ('trim', 4), 0.004, 2)
    for sx in (-1, 1):
        for sy in (-1, 1):
            px, py = x + sx * (w / 2 - 0.045), y + sy * (d / 2 - 0.045)
            m.cyl((px, py, z + t + thread / 2), 0.009, thread, 'Trim', ('trim', 4), 'z', 8)
            hexbolt(m, (px, py, z + t), 'z', 0.017, 0.016, 4)


def bricks(m, a, b, z0, z1, y, sy, tile=12, depth=0.025, skip=()):
    """Brickwork relief on a wall along x (from a to b) standing at y, facing sy (+1 / -1): courses of 7.5 cm in a running bond."""
    q, m.q = m.q, 0                                                                                         # a brick is a plain bevelled box: no extra segments (a kiosk has about 700)
    for k in range(int((z1 - z0) / 0.075)):
        z = z0 + 0.0375 + k * 0.075
        x = a + (0.12 if k % 2 else 0.0)
        while x + 0.2 <= b + 1e-6:
            if not any(s0 - 0.1 < x + 0.11 < s1 + 0.1 for s0, s1 in skip): m.box((x + 0.11, y + sy * depth / 2, z), (0.22, depth, 0.065), 'Trim', ('trim', tile), 0.004, 1)
            x += 0.24
    m.q = q


def bricks_x(m, a, b, z0, z1, x, sx, tile=12, depth=0.025):
    """The same on a wall along y at x, facing sx."""
    q, m.q = m.q, 0
    for k in range(int((z1 - z0) / 0.075)):
        z = z0 + 0.0375 + k * 0.075
        y = a + (0.12 if k % 2 else 0.0)
        while y + 0.2 <= b + 1e-6:
            m.box((x + sx * depth / 2, y + 0.11, z), (depth, 0.22, 0.065), 'Trim', ('trim', tile), 0.004, 1)
            y += 0.24
    m.q = q


def gusset(m, x, y, z0, h, d, axis='x', key=('trim', 4)):
    """A triangular stiffener rib on a column foot: leg h up the column, d along the plate."""
    if axis == 'x': m.prism([(x, z0), (x + d, z0), (x, z0 + h)], y - 0.012, y + 0.012, 'Trim', key)
    else: m.box((x, y, z0 + h / 2), (0.025, d, h), 'Trim', key, 0.003, 1)


def piece_canopy(nbays, span, clear, hwy=False, hill=False):
    L = nbays * 6.0
    m = KMesh('c', 1)
    # structure above the soffit: slab, corrugated roof sheet with its drip edge, ridge cover
    m.box((0, 0, clear + 0.17), (L, span, 0.18), 'Trim', ('trim', 11), 0.01, 2)
    m.box((0, 0, clear + 0.55), (L + 0.1, span + 0.1, 0.06), 'Trim', ('trim', 10), 0.006, 1)
    m.wave(-L / 2 - 0.05, L / 2 + 0.05, -span / 2 - 0.05, span / 2 + 0.05, clear + 0.63, 0.14, 0.022, 0.01, 'Trim', ('trim', 10))
    for k in range(int(L / 0.7) + 1):                                                       # standing seams every 0.7 m along y
        x = -L / 2 + 0.35 + k * 0.7
        if x < L / 2: m.box((x, 0, clear + 0.69), (0.045, span + 0.02, 0.05), 'Trim', ('trim', 4), 0.008, 2)
    m.box((0, 0, clear + 0.74), (L, 0.5, 0.14), 'Trim', ('trim', 4), 0.02, 3)                # ridge cover
    for k in range(int(L / 2.0) + 1):                                                       # purlin hangers on the ridge cover
        x = -L / 2 + k * 2.0
        if x <= L / 2: m.box((x, 0, clear + 0.82), (0.16, 0.56, 0.03), 'Trim', ('trim', 11), 0.006, 1); hexbolt(m, (x - 0.05, 0.0, clear + 0.835), 'z', 0.012, 0.01); hexbolt(m, (x + 0.05, 0.0, clear + 0.835), 'z', 0.012, 0.01)
    # soffit: ceiling panels 1.5 m with a 2 cm gap, a recessed lamp every 3 m in two rows
    rows = 3 if span > 10 else 2
    pw = (span - 0.2) / rows
    for k in range(int(round(L / 1.5))):
        x = -L / 2 + 0.75 + k * 1.5
        for r in range(rows):
            y = -span / 2 + 0.1 + pw * (r + 0.5)
            m.box((x, y, clear + 0.012), (1.47, pw - 0.02, 0.03), 'Trim', ('trim', 1), 0.005, 1)
    for k in range(nbays * 2):                                                              # lamps: housing, lens, frame bolts, a gasket line
        x = -L / 2 + 1.5 + 3.0 * k
        for s in (-1, 1):
            y = s * span / 4
            m.box((x, y, clear - 0.03), (1.5, 0.3, 0.07), 'Trim', ('trim', 11), 0.01, 2)
            m.box((x, y, clear - 0.071), (1.38, 0.2, 0.012), 'Lamp', ('trim', 9), 0.0)
            for t in range(6):
                m.box((x - 0.6 + 0.24 * t, y, clear - 0.076), (0.012, 0.2, 0.006), 'Trim', ('trim', 4), 0.0)
            for sx in (-1, 1):
                for sy in (-1, 1): m.cyl((x + sx * 0.7, y + sy * 0.12, clear - 0.07), 0.009, 0.006, 'Trim', ('trim', 4), 'z', 8)
    # fascia: brand skin on both long sides, lips top and bottom with a rivet row, ribs behind, a lit strip under the lower lip
    for s in (-1, 1):
        y = s * (span / 2 + 0.1)
        m.box((0, y, clear + 0.40), (L + 0.4, 0.05, 0.9), 'Fascia', ('fascia',))
        m.box((0, y + s * 0.03, clear + 0.865), (L + 0.46, 0.14, 0.06), 'Trim', ('trim', 0), 0.012, 2)
        m.box((0, y + s * 0.02, clear - 0.045), (L + 0.44, 0.12, 0.05), 'Trim', ('trim', 4), 0.01, 2)
        m.box((0, y - s * 0.07, clear - 0.01), (L + 0.1, 0.04, 0.05), 'Lamp', ('trim', 9), 0.0)
        for k in range(int(L / 2.0) + 1):
            x = -L / 2 + k * 2.0
            if x <= L / 2: m.box((x, y - s * 0.075, clear + 0.4), (0.05, 0.1, 0.85), 'Trim', ('trim', 11), 0.006, 1)
        nr = int(L / 0.45)
        rivet_row(m, (-L / 2 + 0.1, y + s * 0.03, clear - 0.07), (L / 2 - 0.1, y + s * 0.03, clear - 0.07), nr, '-z', 0.008)
        rivet_row(m, (-L / 2 + 0.1, y + s * 0.03, clear + 0.895), (L / 2 - 0.1, y + s * 0.03, clear + 0.895), nr, 'z', 0.008)
    for s in (-1, 1):
        m.box((s * (L / 2 + 0.2), 0, clear + 0.40), (0.05, span + 0.25, 0.9), 'Trim', ('trim', 1), 0.008, 2)
        m.box((s * (L / 2 + 0.22), 0, clear + 0.865), (0.1, span + 0.3, 0.06), 'Trim', ('trim', 0), 0.012, 2)
        m.box((s * (L / 2 + 0.22), 0, clear - 0.045), (0.1, span + 0.3, 0.05), 'Trim', ('trim', 4), 0.01, 2)
        m.box((s * (L / 2 + 0.205), 0, clear + 0.4), (0.012, span * 0.6, 0.5), 'Sign', ('cell', 0))              # the brand on the end fascia
    # gutters inside the fascia, a downpipe with brackets at one end of each side
    for s in (-1, 1):
        y = s * (span / 2 - 0.12)
        m.box((0, y, clear + 0.6), (L, 0.2, 0.02), 'Trim', ('trim', 4), 0.004, 1)
        m.box((0, y + s * 0.1, clear + 0.66), (L, 0.02, 0.12), 'Trim', ('trim', 4), 0.004, 1)
        m.box((0, y - s * 0.1, clear + 0.64), (L, 0.02, 0.08), 'Trim', ('trim', 4), 0.004, 1)
    # columns: hollow section, base plate with four anchor bolts, ribs, hazard sleeve, cap plate, conduit, junction box, a camera on some
    ncol = int(math.ceil((L - 3.0) / 12.0)) + 1
    xs = [-(L / 2 - 1.5) + k * (L - 3.0) / (ncol - 1) for k in range(ncol)] if ncol > 1 else [0.0]
    for ci, x in enumerate(xs):
        m.box((x, 0, clear / 2 - 0.02), (0.46, 0.46, clear - 0.06), 'Trim', ('trim', 1), 0.02, 3)
        m.box((x, 0, 1.4), (0.475, 0.475, 0.02), 'Trim', ('trim', 4), 0.004, 1); m.box((x, 0, 2.2), (0.475, 0.475, 0.02), 'Trim', ('trim', 4), 0.004, 1)       # welded joint rings
        anchor_plate(m, (x, 0, 0.0), 0.78, 0.78, 4, 0.035, 0.045)
        for sx in (-1, 1):
            gusset(m, x + sx * 0.23, 0, 0.035, 0.32, sx * 0.14, 'x', ('trim', 4))
            gusset(m, x, sx * 0.23, 0.035, 0.32, sx * 0.14, 'y', ('trim', 4))
        m.box((x, 0, 0.62), (0.5, 0.5, 1.2), 'Trim', ('trim', 15), 0.015, 3)                     # hazard sleeve
        m.box((x, 0, 1.26), (0.52, 0.52, 0.06), 'Trim', ('trim', 6), 0.01, 2)                   # red band
        m.box((x, 0, clear - 0.04), (0.64, 0.64, 0.035), 'Trim', ('trim', 4), 0.006, 2)
        for sx in (-1, 1):
            for sy in (-1, 1): hexbolt(m, (x + sx * 0.26, sy * 0.26, clear - 0.022), 'z', 0.014, 0.011)
        m.seg((x + 0.3, 0.0, 0.3), (x + 0.3, 0.0, clear - 0.2), 0.022, 'Trim', ('trim', 11), 10)                 # conduit up the side of the column
        for zb in (0.9, 2.1, 3.3, 4.5): m.box((x + 0.275, 0, zb), (0.05, 0.07, 0.035), 'Trim', ('trim', 4), 0.004, 1)
        m.box((x + 0.31, 0, 1.55), (0.14, 0.2, 0.26), 'Trim', ('trim', 11), 0.008, 2)                           # junction box
        for sy in (-1, 1):
            for sz in (-1, 1): m.cyl((x + 0.386, sy * 0.075, 1.55 + sz * 0.1), 0.008, 0.006, 'Trim', ('trim', 4), 'x', 8)
        if ci % 2 == 0:                                                                        # a dome camera on a bracket
            m.seg((x, 0.0, clear - 0.8), (x, 0.5, clear - 0.8), 0.02, 'Trim', ('trim', 4), 8)
            m.cyl((x, 0.5, clear - 0.84), 0.05, 0.03, 'Trim', ('trim', 2), 'z', 14); m.dome((x, 0.5, clear - 0.82), 0.08, 'Trim', ('trim', 2), 16)
        m.col((x, 0, clear / 2), (0.5, 0.5, clear))
    m.col((0, 0, clear + 0.45), (L + 0.4, span + 0.4, 0.9))
    return m


def piece_island(length=6.0):
    m = KMesh('i', 1)
    m.box((0, 0, 0.085), (length - 0.5, 1.2, 0.17), 'Concrete', ('world', 2.0), 0.03, 3)
    m.box((0, 0, 0.176), (length - 0.56, 1.14, 0.012), 'Trim', ('trim', 9), 0.004, 1)                    # a smoother trowelled top
    for s in (-1, 1):
        m.box((s * (length / 2 - 0.25), 0, 0.09), (0.5, 1.2, 0.18), 'Trim', ('trim', 15), 0.03, 3)            # hazard-striped round ends
    for k in range(int(length) + 1):                                                                       # kerb joints, one every metre
        x = -length / 2 + 0.5 + k
        if abs(x) < length / 2 - 0.45: m.box((x, 0, 0.17), (0.012, 1.2, 0.012), 'Trim', ('trim', 2), 0.0)
    for s in (-1, 1):                                                                                      # reflective kerb strips and studs
        m.box((0, s * 0.585, 0.172), (length - 0.55, 0.03, 0.012), 'Trim', ('trim', 5), 0.003, 1)
        for k in range(6): m.cyl((-length / 2 + 0.8 + k * (length - 1.6) / 5, s * 0.54, 0.178), 0.025, 0.012, 'Trim', ('trim', 5), 'z', 10)
    anchor_plate(m, (0, 0, 0.176), 1.0, 0.66, 4, 0.02, 0.03)                                                # the plate the dispenser stands on
    for sx in (-1, 1): m.seg((sx * 0.2, 0.28, 0.176), (sx * 0.2, 0.28, 0.24), 0.02, 'Trim', ('trim', 11), 10)  # conduit stubs
    m.col((0, 0, 0.09), (length, 1.2, 0.18))
    return m


def piece_dispenser():
    m = KMesh('d', 3)
    m.box((0, 0, 0.1), (0.98, 0.64, 0.2), 'Trim', ('trim', 4), 0.015, 3)                                  # base plinth
    for k in range(2):
        for s in (-1, 1): m.box((0, s * 0.322, 0.06 + k * 0.08), (0.9, 0.006, 0.012), 'Trim', ('trim', 2), 0.0)
    m.box((0, 0, 0.45), (0.80, 0.46, 0.42), 'Trim', ('trim', 0), 0.02, 4)                                # teal skirt (the hydraulics cabinet)
    m.box((0, 0, 0.98), (0.76, 0.43, 0.76), 'Trim', ('trim', 1), 0.02, 4)                                 # white cabinet
    for s in (-1, 1):                                                                                      # panel gaps and fastenings of the service panels
        for sx in (-0.19, 0.19): m.box((sx, s * 0.218, 0.45), (0.37, 0.006, 0.37), 'Trim', ('trim', 11), 0.002, 1)
        m.box((0, s * 0.216, 0.45), (0.012, 0.012, 0.38), 'Trim', ('trim', 11), 0.0)
        for sx in (-0.34, 0.34):
            for sz in (0.3, 0.6): hexbolt(m, (sx, s * 0.221, sz), 'y' if s > 0 else '-y', 0.009, 0.006)
        louvres(m, (0.0, s * 0.221, 0.12), 0.5, 0.1, 5, ('trim', 11), s)                                       # vent louvres in the skirt plinth
    m.box((0, 0, 1.46), (0.76, 0.44, 0.34), 'Trim', ('trim', 2), 0.02, 4)                                 # display housing
    m.box((0, 0, 1.69), (0.82, 0.52, 0.14), 'Trim', ('trim', 0), 0.025, 4)                                # header
    m.box((0, 0, 1.775), (0.74, 0.42, 0.03), 'Trim', ('trim', 3), 0.008, 2)                               # violet line
    m.box((0, 0, 1.76), (0.30, 0.30, 0.02), 'Trim', ('trim', 4), 0.004, 1)                                # roof of the header: a cap
    for s in (-1, 1):
        m.box((0, s * 0.223, 1.46), (0.66, 0.012, 0.27), 'Trim', ('trim', 11), 0.003, 1)                      # display bezel
        m.box((0, s * 0.230, 1.46), (0.58, 0.008, 0.20), 'Display', ('uv',))                                # the display slot (the UI writes amount / volume / price)
        m.box((0, s * 0.265, 1.69), (0.5, 0.012, 0.1), 'Sign', ('cell', 0))                                 # the (fictional) brand plate
        # grade buttons below the display: three big squares (petrol / premium / diesel) with their colour tabs
        for k, col in enumerate((14, 6, 12)):
            m.box((-0.2 + 0.2 * k, s * 0.232, 1.255), (0.15, 0.022, 0.07), 'Trim', ('trim', 2), 0.006, 2)
            m.box((-0.2 + 0.2 * k, s * 0.246, 1.255), (0.12, 0.006, 0.04), 'Trim', ('trim', col), 0.0)
        # nozzle holster: a recess, the cradle and the interlock lever
        m.box((-0.18, s * 0.224, 0.95), (0.34, 0.03, 0.40), 'Trim', ('trim', 11), 0.008, 2)
        m.box((-0.18, s * 0.245, 0.80), (0.28, 0.07, 0.05), 'Trim', ('trim', 4), 0.008, 2)
        m.box((-0.18, s * 0.258, 0.93), (0.07, 0.025, 0.2), 'Trim', ('trim', 2), 0.006, 2)
        m.box((-0.12, s * 0.255, 0.99), (0.03, 0.04, 0.12), 'Trim', ('trim', 6), 0.006, 2)
        # the nozzle: body, the guard loop, the hand grip, the spout with a boot, the swivel
        m.box((-0.18, s * 0.27, 0.93), (0.06, 0.07, 0.17), 'Trim', ('trim', 2), 0.012, 3)
        m.box((-0.18, s * 0.27, 1.045), (0.044, 0.06, 0.07), 'Trim', ('trim', 4), 0.008, 2)
        m.seg((-0.18, s * 0.27, 0.86), (-0.18, s * 0.33, 0.86), 0.011, 'Trim', ('trim', 2), 10)
        m.seg((-0.18, s * 0.33, 0.86), (-0.18, s * 0.33, 0.93), 0.011, 'Trim', ('trim', 2), 10)
        m.seg((-0.18, s * 0.30, 0.96), (-0.18, s * 0.42, 0.96), 0.011, 'Trim', ('trim', 4), 12)
        m.cyl((-0.18, s * 0.425, 0.96), 0.014, 0.05, 'Trim', ('trim', 7), 'y', 12)
        m.cyl((-0.18, s * 0.27, 1.095), 0.02, 0.03, 'Trim', ('trim', 4), 'z', 12)
        # the hose: a catenary from the cabinet side to the swivel, a spring guard at both ends, a breakaway coupling
        p0 = Vector((0.37, s * 0.15, 1.12)); p2 = Vector((-0.18, s * 0.27, 1.13)); sag = 0.55
        pts = [p0.lerp(p2, t) + Vector((0, s * 0.27 * math.sin(math.pi * t), -sag * math.sin(math.pi * t) ** 1.2)) for t in np.linspace(0, 1, 28)]
        for a, b in zip(pts[:-1], pts[1:]): m.seg(a, b, 0.0225, 'Trim', ('trim', 7), 12)
        for q in (3, 24):
            m.cyl(tuple(pts[q]), 0.028, 0.07, 'Trim', ('trim', 11), 'z', 12)
        m.cyl(tuple(pts[14]), 0.03, 0.06, 'Trim', ('trim', 6), 'z', 12)
        m.box((0.30, s * 0.223, 0.9), (0.15, 0.012, 0.15), 'Trim', ('trim', 6), 0.004, 1)                    # emergency stop plate
        m.cyl((0.30, s * 0.236, 0.9), 0.04, 0.02, 'Trim', ('trim', 6), 'y', 20)
        m.cyl((0.30, s * 0.248, 0.9), 0.03, 0.012, 'Trim', ('trim', 6), 'y', 20)
        m.box((0.30, s * 0.223, 1.075), (0.11, 0.006, 0.05), 'Sign', ('cell', 12))                            # a small rating plate (fictional)
        for sx in (-0.32, 0.32): hexbolt(m, (sx, s * 0.224, 1.33), 'y' if s > 0 else '-y', 0.008, 0.006)
    for sx in (-1, 1):
        m.box((sx * 0.378, 0, 0.98), (0.012, 0.3, 0.6), 'Trim', ('trim', 11), 0.003, 1)                      # the side service door
        m.cyl((sx * 0.386, 0.1, 1.0), 0.012, 0.01, 'Trim', ('trim', 4), 'x', 10)
        m.box((sx * 0.384, -0.09, 1.02), (0.012, 0.06, 0.12), 'Trim', ('trim', 4), 0.004, 2)
    m.col((0, 0, 0.9), (0.98, 0.64, 1.8))
    return m


def piece_price_board():
    m = KMesh('p', 3)
    anchor_plate(m, (0, 0, 0.0), 0.9, 0.7, 4, 0.04, 0.05)
    m.box((0, 0, 0.12), (0.7, 0.5, 0.24), 'Concrete', ('world', 2.0), 0.02, 2)
    m.box((0, 0, 2.7), (0.38, 0.30, 5.1), 'Trim', ('trim', 2), 0.02, 3)                                    # the pylon section
    m.box((0, 0, 0.75), (0.42, 0.34, 1.0), 'Trim', ('trim', 15), 0.015, 3)
    for z in (1.5, 2.9, 4.3): m.box((0, 0, z), (0.4, 0.32, 0.02), 'Trim', ('trim', 4), 0.004, 1)
    m.box((0.0, 0.158, 0.9), (0.2, 0.008, 0.3), 'Trim', ('trim', 11), 0.003, 1)                              # access hatch with hinges
    for sz in (0.78, 1.02): m.cyl((-0.11, 0.164, sz), 0.01, 0.06, 'Trim', ('trim', 4), 'z', 8)
    m.box((0, 0, 4.72), (1.84, 0.34, 3.2), 'Trim', ('trim', 0), 0.03, 3)                                   # the sign cabinet
    m.box((0, 0, 4.72), (1.9, 0.12, 3.26), 'Trim', ('trim', 4), 0.012, 2)                                  # trim frame
    for i, (cell, z) in enumerate(((0, 5.75), (1, 4.95), (2, 4.15), (3, 3.35))):
        for s in (-1, 1):
            m.box((0, s * 0.171, z), (1.62, 0.014, 0.76), 'Sign', ('cell', cell))
            m.box((0, s * 0.166, z), (1.7, 0.012, 0.8), 'Trim', ('trim', 11), 0.004, 1)                      # a black surround for each panel
            if cell in (1, 2):
                m.box((-0.5 * s, s * 0.178, z), (0.5, 0.01, 0.53), 'Display', ('uv',))                         # the price slots, on the viewer's right of each face
                for sx in (-1, 1): m.box((-0.5 * s + sx * 0.28, s * 0.172, z), (0.015, 0.014, 0.58), 'Trim', ('trim', 4), 0.0)
    for s in (-1, 1):                                                                                      # bolts round every sign panel, a frame rib between the panels, drain holes under the cabinet
        ax = 'y' if s > 0 else '-y'
        for cz in (5.75, 4.95, 4.15, 3.35):
            for k in range(11):
                hexbolt(m, (-0.84 + k * 0.168, s * 0.178, cz + 0.41), ax, 0.009, 0.006); hexbolt(m, (-0.84 + k * 0.168, s * 0.178, cz - 0.41), ax, 0.009, 0.006)
            for sz in (-0.2, 0.2): hexbolt(m, (-0.88, s * 0.178, cz + sz), ax, 0.009, 0.006); hexbolt(m, (0.88, s * 0.178, cz + sz), ax, 0.009, 0.006)
        for z in (5.35, 4.55, 3.75): m.box((0, s * 0.18, z), (1.9, 0.02, 0.04), 'Trim', ('trim', 4), 0.006, 2)
        for k in range(7): m.cyl((-0.72 + 0.24 * k, s * 0.0, 3.04), 0.025, 0.04, 'Trim', ('trim', 11), 'z', 12)
    for sx in (-1, 1):
        for k in range(8): m.box((sx * 0.955, 0, 3.4 + k * 0.38), (0.012, 0.2, 0.22), 'Trim', ('trim', 11), 0.003, 1)       # side vent slots
    m.box((0, 0, 6.42), (1.96, 0.42, 0.14), 'Trim', ('trim', 3), 0.02, 3)                                  # violet cap and a rain lip
    m.box((0, 0, 6.5), (1.7, 0.3, 0.04), 'Trim', ('trim', 4), 0.006, 1)
    for sx in (-1, 1): m.seg((sx * 0.6, 0.0, 6.5), (sx * 0.6, 0.0, 6.7), 0.012, 'Trim', ('trim', 4), 8)        # lightning rod stubs
    m.col((0, 0, 2.6), (0.5, 0.4, 5.2)); m.col((0, 0, 4.7), (1.9, 0.4, 3.2))
    return m


def piece_kiosk(small=False):
    W, D, H = (4.0, 3.0, 3.0) if small else (6.0, 4.0, 3.2)
    m = KMesh('k', 2)
    m.box((0, 0, H / 2), (W, D, H), 'Trim', ('trim', 8), 0.0)                                              # plaster walls
    for s in (-1, 1):                                                                                     # wall panel grooves and a painted band
        for z in (1.0, 2.2): m.box((0, s * (D / 2 + 0.004), z), (W, 0.008, 0.012), 'Trim', ('trim', 11), 0.0)
        for sx in (-1, 1): m.box((sx * (W / 2 + 0.004), 0, 1.0), (0.008, D, 0.012), 'Trim', ('trim', 11), 0.0)
    m.box((0, 0, 0.35), (W + 0.06, D + 0.06, 0.7), 'Trim', ('trim', 9), 0.015, 2)                            # plinth (the mortar), faced with brick
    door_x = W / 2 - 0.7
    bricks(m, -W / 2 - 0.03, W / 2 + 0.03, 0.0, 0.7, D / 2 + 0.03, 1, 12, skip=[(door_x - 0.6, door_x + 0.6)]); bricks(m, -W / 2 - 0.03, W / 2 + 0.03, 0.0, 0.7, -D / 2 - 0.03, -1, 12)
    bricks_x(m, -D / 2 - 0.03, D / 2 + 0.03, 0.0, 0.7, -W / 2 - 0.03, -1, 12); bricks_x(m, -D / 2 - 0.03, D / 2 + 0.03, 0.0, 0.7, W / 2 + 0.03, 1, 12)
    m.box((0, 0, 0.74), (W + 0.1, D + 0.1, 0.05), 'Trim', ('trim', 4), 0.01, 2)                              # plinth cap
    m.box((0, 0, H + 0.12), (W + 0.8, D + 0.8, 0.24), 'Trim', ('trim', 1), 0.02, 3)                          # roof slab with an overhang
    for s in (-1, 1):
        m.box((0, s * (D / 2 + 0.4), H + 0.38), (W + 0.8, 0.14, 0.4), 'Trim', ('trim', 0), 0.015, 2)
        m.box((s * (W / 2 + 0.4), 0, H + 0.38), (0.14, D + 0.8, 0.4), 'Trim', ('trim', 0), 0.015, 2)
        m.box((0, s * (D / 2 + 0.4), H + 0.6), (W + 0.9, 0.2, 0.05), 'Trim', ('trim', 4), 0.008, 2)           # coping
        m.box((s * (W / 2 + 0.4), 0, H + 0.6), (0.2, D + 0.9, 0.05), 'Trim', ('trim', 4), 0.008, 2)
    # shop front: the window in a frame with mullions and a transom, the roller shutter slats, the door with frame, panel, hinges and handle
    gw = W - 2.2 if not small else W - 1.6
    wx = -(W / 2 - gw / 2 - 0.4)
    m.box((wx, D / 2 + 0.012, 1.7), (gw, 0.03, 1.3), 'Glass')
    for dx in np.linspace(-gw / 2, gw / 2, 4 if not small else 3): m.box((wx + dx, D / 2 + 0.04, 1.7), (0.05, 0.05, 1.36), 'Trim', ('trim', 4), 0.006, 2)
    for z in (1.05, 1.7, 2.35): m.box((wx, D / 2 + 0.04, z), (gw + 0.05, 0.05, 0.05), 'Trim', ('trim', 4), 0.006, 2)
    m.box((wx, D / 2 + 0.05, 1.0), (gw + 0.1, 0.08, 0.05), 'Trim', ('trim', 4), 0.01, 2)                       # sill
    dx0 = W / 2 - 0.7
    m.box((dx0, D / 2 + 0.03, 1.05), (1.0, 0.08, 2.15), 'Trim', ('trim', 4), 0.01, 2)                         # door frame
    m.box((dx0, D / 2 + 0.065, 1.03), (0.84, 0.03, 2.05), 'Trim', ('trim', 12), 0.006, 2)                    # door leaf
    m.box((dx0, D / 2 + 0.085, 1.48), (0.6, 0.012, 1.0), 'Glass')
    m.box((dx0, D / 2 + 0.085, 0.45), (0.62, 0.014, 0.5), 'Trim', ('trim', 12), 0.006, 2)
    for z in (0.35, 1.0, 1.7): m.cyl((dx0 - 0.43, D / 2 + 0.05, z), 0.014, 0.1, 'Trim', ('trim', 4), 'z', 10)
    m.box((dx0 + 0.34, D / 2 + 0.1, 1.0), (0.025, 0.035, 0.25), 'Trim', ('trim', 4), 0.006, 2)
    m.box((0, D / 2 + 0.07, H - 0.2), (min(W - 0.6, 3.0), 0.04, 0.55), 'Sign', ('cell', 10))               # SHOP sign
    m.box((0, D / 2 + 0.06, H - 0.2), (min(W - 0.6, 3.0) + 0.08, 0.05, 0.63), 'Trim', ('trim', 11), 0.006, 2)
    m.box((0, D / 2 + 0.5, H - 0.55), (W - 0.4, 1.0, 0.07), 'Trim', ('trim', 0), 0.012, 2)                    # awning
    for k in range(int((W - 0.4) / 0.2)): m.box((-(W - 0.4) / 2 + 0.1 + k * 0.2, D / 2 + 0.5, H - 0.585), (0.012, 0.98, 0.012), 'Trim', ('trim', 1), 0.0)
    for x in (-(W / 2 - 0.3), W / 2 - 0.3):
        m.box((x, D / 2 + 0.95, (H - 0.55) / 2), (0.12, 0.12, H - 0.55), 'Trim', ('trim', 4), 0.01, 2)
        anchor_plate(m, (x, D / 2 + 0.95, 0.0), 0.3, 0.3, 4, 0.02, 0.025)
    # roof: the water tank on its stand with ladder, the air conditioner with fan grille and pipes, an electrical box, a vent stack
    tx, ty = -W / 2 + 1.0, -D / 2 + 1.0
    m.cyl((tx, ty, H + 1.0), 0.5, 1.1, 'Trim', ('trim', 2), 'z', 28)
    for z in (H + 0.7, H + 1.0, H + 1.3): m.cyl((tx, ty, z), 0.512, 0.04, 'Trim', ('trim', 11), 'z', 28)         # ribs of the black PVC tank
    m.cyl((tx, ty, H + 1.57), 0.3, 0.07, 'Trim', ('trim', 2), 'z', 20); m.cyl((tx, ty, H + 1.62), 0.2, 0.04, 'Trim', ('trim', 4), 'z', 20)
    for x in (-0.35, 0.35):
        for y in (-0.35, 0.35):
            m.box((tx + x, ty + y, H + 0.34), (0.07, 0.07, 0.2), 'Trim', ('trim', 4), 0.008, 2)
    m.box((tx, ty, H + 0.26), (0.9, 0.9, 0.05), 'Trim', ('trim', 4), 0.008, 2)
    m.seg((tx + 0.5, ty, H + 0.35), (tx + 0.8, ty, H + 0.35), 0.022, 'Trim', ('trim', 4), 10)              # feed pipe
    m.seg((tx + 0.8, ty, H + 0.35), (tx + 0.8, ty, H + 0.12), 0.022, 'Trim', ('trim', 4), 10)
    acx = W / 2 - 1.0; acy = -D / 2 + 0.8
    m.box((acx, acy, H + 0.5), (0.9, 0.35, 0.5), 'Trim', ('trim', 1), 0.02, 3)
    m.box((acx, acy + 0.185, H + 0.5), (0.7, 0.02, 0.4), 'Trim', ('trim', 11), 0.004, 1)
    for k in range(8): m.box((acx, acy + 0.2, H + 0.34 + k * 0.045), (0.64, 0.012, 0.012), 'Trim', ('trim', 4), 0.0)
    m.cyl((acx + 0.25, acy + 0.19, H + 0.5), 0.14, 0.015, 'Trim', ('trim', 2), 'y', 20)
    for k in range(3): m.seg((acx + 0.25 - 0.14, acy + 0.2, H + 0.5), (acx + 0.25 + 0.14, acy + 0.2, H + 0.5), 0.004, 'Trim', ('trim', 4), 4)
    m.box((acx, acy, H + 0.26), (0.95, 0.4, 0.04), 'Trim', ('trim', 4), 0.006, 2)
    m.seg((acx - 0.3, acy, H + 0.6), (acx - 0.3, acy - 0.5, H + 0.6), 0.015, 'Trim', ('trim', 2), 8)
    m.box((0.2, -D / 2 + 0.5, H + 0.45), (0.45, 0.2, 0.55), 'Trim', ('trim', 9), 0.01, 2)                    # electrical meter box
    m.cyl((-0.5, 0.2, H + 0.45), 0.05, 0.6, 'Trim', ('trim', 4), 'z', 12); m.cyl((-0.5, 0.2, H + 0.78), 0.075, 0.07, 'Trim', ('trim', 4), 'z', 12)   # vent stack
    m.box((0, 0, 0.12), (W + 0.4, D + 0.4, 0.24), 'Concrete', ('world', 2.0), 0.02, 2)                       # the kerb step round the building
    # wall lights beside the door and a downpipe
    m.box((W / 2 - 1.6, D / 2 + 0.1, 2.5), (0.2, 0.18, 0.12), 'Trim', ('trim', 2), 0.012, 2); m.box((W / 2 - 1.6, D / 2 + 0.16, 2.45), (0.14, 0.06, 0.03), 'Lamp', ('trim', 9), 0.0)
    m.seg((-W / 2 - 0.02, D / 2 - 0.1, 0.8), (-W / 2 - 0.02, D / 2 - 0.1, H - 0.1), 0.04, 'Trim', ('trim', 4), 12)
    for z in (1.0, 1.8, 2.6): m.box((-W / 2 - 0.02, D / 2 - 0.1, z), (0.1, 0.1, 0.03), 'Trim', ('trim', 4), 0.004, 1)
    m.col((0, 0, (H + 0.24) / 2), (W + 0.8, D + 0.8, H + 0.24))
    return m


def piece_toilet():
    m = KMesh('t', 2)
    m.box((0, 0, 1.4), (6.0, 3.0, 2.8), 'Trim', ('trim', 9), 0.0); m.box((0, 0, 0.3), (6.06, 3.06, 0.6), 'Trim', ('trim', 9), 0.015, 2)
    skip = [(s * 1.5 - 0.7, s * 1.5 + 0.7) for s in (-1, 1)]
    bricks(m, -3.03, 3.03, 0.0, 0.6, 1.53, 1, 12, skip=skip); bricks(m, -3.03, 3.03, 0.0, 0.6, -1.53, -1, 12)
    bricks_x(m, -1.53, 1.53, 0.0, 0.6, -3.03, -1, 12); bricks_x(m, -1.53, 1.53, 0.0, 0.6, 3.03, 1, 12)
    m.box((0, 0, 0.64), (6.1, 3.1, 0.05), 'Trim', ('trim', 4), 0.01, 2)
    m.box((0, 0, 2.9), (6.4, 3.4, 0.2), 'Trim', ('trim', 1), 0.02, 3)
    for s in (-1, 1):
        m.box((0, s * 1.62, 3.08), (6.4, 0.12, 0.16), 'Trim', ('trim', 0), 0.015, 2); m.box((s * 3.14, 0, 3.08), (0.12, 3.4, 0.16), 'Trim', ('trim', 0), 0.015, 2)
    m.box((0, 1.5 + 0.01, 2.78), (6.0, 0.03, 0.04), 'Trim', ('trim', 0), 0.0)
    for s, cell, col in ((-1, 7, 13), (1, 8, 6)):
        x = s * 1.5
        m.box((x, 1.53, 1.05), (1.14, 0.1, 2.2), 'Trim', ('trim', 4), 0.012, 2)                             # frame
        m.box((x, 1.575, 1.03), (0.98, 0.03, 2.08), 'Trim', ('trim', col), 0.008, 2)                       # door leaf
        for z in (0.25, 1.05, 1.85): m.cyl((x - 0.5, 1.57, z), 0.016, 0.12, 'Trim', ('trim', 4), 'z', 10)
        m.box((x + 0.36, 1.61, 1.0), (0.1, 0.03, 0.16), 'Trim', ('trim', 4), 0.006, 2)
        for k in range(7): m.box((x, 1.6, 0.18 + k * 0.025), (0.7, 0.012, 0.012), 'Trim', ('trim', 11), 0.0)    # kick louvres
        m.box((x, 1.605, 1.75), (0.8, 0.012, 0.3), 'Trim', ('trim', 11), 0.003, 1)
        m.box((x, 1.58, 2.45), (1.1, 0.03, 0.55), 'Sign', ('cell', cell))
    m.box((0, 1.56, 2.5), (1.4, 0.03, 0.4), 'Sign', ('cell', 6))
    for x in (-2.6, 0.0, 2.6): louvres(m, (x, 1.51, 2.25), 0.5, 0.3, 6, ('trim', 4), 1)                       # vent grills
    for x in (-2.7, 2.7): m.box((x, 1.52, 1.5), (0.5, 0.012, 0.5), 'Trim', ('trim', 11), 0.003, 1)             # wash-hand basin panels
    for x in (-2.7, 2.7): m.seg((x, 1.55, 1.2), (x, 1.62, 1.2), 0.012, 'Trim', ('trim', 4), 8)
    m.cyl((2.0, -0.8, 3.4), 0.45, 1.0, 'Trim', ('trim', 2), 'z', 28)
    for z in (3.2, 3.5, 3.8): m.cyl((2.0, -0.8, z), 0.462, 0.035, 'Trim', ('trim', 11), 'z', 28)
    for sx in (-0.3, 0.3):
        for sy in (-0.3, 0.3): m.box((2.0 + sx, -0.8 + sy, 3.05), (0.06, 0.06, 0.2), 'Trim', ('trim', 4), 0.008, 2)
    for x in (-3.0, 3.0): m.seg((x, -1.4, 0.7), (x, -1.4, 2.9), 0.045, 'Trim', ('trim', 4), 12)             # soil stacks
    m.col((0, 0, 1.5), (6.4, 3.4, 3.0))
    return m


def piece_air_water():
    m = KMesh('a', 2)
    m.box((0, 0, 0.1), (1.4, 0.7, 0.2), 'Concrete', ('world', 2.0), 0.02, 2)
    m.box((-0.3, 0, 0.7), (0.16, 0.16, 1.0), 'Trim', ('trim', 4), 0.012, 3); m.box((-0.3, 0.1, 1.05), (0.34, 0.14, 0.34), 'Trim', ('trim', 0), 0.02, 3)
    m.cyl((-0.3, 0.18, 1.05), 0.22, 0.12, 'Trim', ('trim', 7), 'y', 28)
    m.cyl((-0.3, 0.25, 1.05), 0.15, 0.04, 'Trim', ('trim', 5), 'y', 24)
    m.box((-0.3, 0.272, 1.05), (0.20, 0.008, 0.20), 'Display', ('uv',))
    for a in range(0, 360, 30): m.box((-0.3 + 0.13 * math.cos(math.radians(a)), 0.28, 1.05 + 0.13 * math.sin(math.radians(a))), (0.008, 0.006, 0.02), 'Trim', ('trim', 2), 0.0)
    m.box((-0.3, 0.1, 1.3), (0.30, 0.04, 0.20), 'Display', ('uv',))
    m.box((-0.3, 0.09, 1.52), (0.5, 0.03, 0.26), 'Sign', ('cell', 4))
    m.box((-0.3, 0.09, 1.52), (0.54, 0.02, 0.3), 'Trim', ('trim', 11), 0.004, 1)
    for k in range(3): m.seg((-0.18 + 0.0, 0.21, 0.92 - 0.1 * k), (-0.1, 0.35 - 0.05 * k, 0.88 - 0.1 * k), 0.012, 'Trim', ('trim', 7), 8)     # the air hose reel and hose
    for a in np.linspace(0, 2 * math.pi, 18): m.seg((-0.02 + 0.07 * math.cos(a), 0.2, 0.7 + 0.07 * math.sin(a)), (-0.02 + 0.07 * math.cos(a + 0.35), 0.2, 0.7 + 0.07 * math.sin(a + 0.35)), 0.012, 'Trim', ('trim', 7), 8)
    m.cyl((-0.02, 0.18, 0.7), 0.11, 0.1, 'Trim', ('trim', 11), 'y', 24)
    m.box((0.35, 0, 0.5), (0.22, 0.22, 0.8), 'Trim', ('trim', 4), 0.012, 3); m.box((0.35, 0.16, 0.76), (0.05, 0.2, 0.05), 'Trim', ('trim', 4), 0.008, 2)
    m.cyl((0.35, 0.26, 0.76), 0.03, 0.06, 'Trim', ('trim', 4), 'y', 12); m.box((0.35, 0, 0.93), (0.28, 0.28, 0.06), 'Trim', ('trim', 13), 0.01, 2)
    m.cyl((0.35, 0.16, 0.7), 0.025, 0.08, 'Trim', ('trim', 6), 'z', 12); m.box((0.35, 0.24, 0.62), (0.2, 0.1, 0.03), 'Trim', ('trim', 4), 0.006, 2)       # tap, drain grate
    m.box((0.35, 0.1, 1.3), (0.5, 0.03, 0.26), 'Sign', ('cell', 5)); m.seg((0.35, 0.09, 0.93), (0.35, 0.09, 1.17), 0.02, 'Trim', ('trim', 4), 10)
    for sx in (-1, 1):
        for sz in (0.1, 0.55): hexbolt(m, (-0.3 + sx * 0.06, 0.081, sz + 0.4), 'y', 0.009, 0.006)
    anchor_plate(m, (0, 0, 0.2), 1.1, 0.5, 4, 0.015, 0.02)
    m.col((0, 0, 0.9), (1.4, 0.7, 1.8))
    return m


def piece_tank_plate():
    m = KMesh('tp', 1)
    m.box((0, 0, 0.012), (4.0, 1.9, 0.024), 'Trim', ('trim', 4), 0.004, 1)
    for x in (-1.3, 0, 1.3):
        m.box((x, 0, 0.03), (0.92, 0.92, 0.014), 'Trim', ('trim', 11), 0.004, 1); m.cyl((x, 0, 0.05), 0.31, 0.03, 'Trim', ('trim', 11), 'z', 36)
        m.cyl((x, 0, 0.068), 0.25, 0.012, 'Trim', ('trim', 4), 'z', 36)
        for a in range(0, 360, 30): m.cyl((x + 0.28 * math.cos(math.radians(a)), 0.28 * math.sin(math.radians(a)), 0.07), 0.011, 0.014, 'Trim', ('trim', 4), 'z', 6)
        for a in range(0, 360, 60):
            m.box((x + 0.15 * math.cos(math.radians(a)), 0.15 * math.sin(math.radians(a)), 0.078), (0.1, 0.02, 0.012), 'Trim', ('trim', 2), 0.003, 1)
        m.cyl((x, 0, 0.082), 0.05, 0.012, 'Trim', ('trim', 6), 'z', 16)
    for sx in (-1, 1):
        for sy in (-1, 1): hexbolt(m, (sx * 1.9, sy * 0.9, 0.024), 'z', 0.012, 0.01)
    m.box((0, 0.9, 0.03), (3.9, 0.04, 0.012), 'Trim', ('trim', 5), 0.002, 1)
    return m


def piece_vent_pipe():
    m = KMesh('v', 1)
    m.box((0, 0, 0.1), (0.4, 0.4, 0.2), 'Concrete', ('world', 2.0), 0.02, 2); m.cyl((0, 0, 1.9), 0.045, 3.6, 'Trim', ('trim', 4), 'z', 20)
    m.cyl((0, 0, 3.75), 0.07, 0.15, 'Trim', ('trim', 6), 'z', 20); m.cyl((0, 0, 3.835), 0.08, 0.03, 'Trim', ('trim', 6), 'z', 20); m.cyl((0, 0, 3.87), 0.04, 0.05, 'Trim', ('trim', 4), 'z', 12)
    m.cyl((0, 0, 0.7), 0.06, 0.4, 'Trim', ('trim', 15), 'z', 20)
    for z in (0.3, 1.2, 2.1, 3.0): m.cyl((0, 0, z), 0.055, 0.03, 'Trim', ('trim', 11), 'z', 20)
    for z in (0.5, 1.9, 3.2): m.box((0.05, 0, z), (0.05, 0.1, 0.04), 'Trim', ('trim', 4), 0.004, 1)
    anchor_plate(m, (0, 0, 0.2), 0.3, 0.3, 4, 0.012, 0.02)
    m.col((0, 0, 1.9), (0.4, 0.4, 3.8))
    return m


def piece_bollard():
    m = KMesh('b', 2)
    m.cyl((0, 0, 0.45), 0.075, 0.9, 'Trim', ('trim', 5), 'z', 24); m.cyl((0, 0, 0.12), 0.078, 0.2, 'Trim', ('trim', 2), 'z', 24); m.cyl((0, 0, 0.7), 0.078, 0.2, 'Trim', ('trim', 2), 'z', 24)
    m.cyl((0, 0, 0.91), 0.08, 0.04, 'Trim', ('trim', 2), 'z', 24); m.cyl((0, 0, 0.95), 0.055, 0.04, 'Trim', ('trim', 2), 'z', 24); m.dome((0, 0, 0.95), 0.055, 'Trim', ('trim', 2), 16)
    m.cyl((0, 0, 0.5), 0.0775, 0.06, 'Trim', ('trim', 9), 'z', 24)
    anchor_plate(m, (0, 0, 0.0), 0.3, 0.3, 4, 0.012, 0.02)
    m.col((0, 0, 0.45), (0.16, 0.16, 0.9))
    return m


def piece_lamp_post():
    m = KMesh('l', 2)
    m.cyl((0, 0, 0.15), 0.18, 0.3, 'Concrete', ('world', 2.0), 'z', 24); m.cyl((0, 0, 0.32), 0.14, 0.04, 'Trim', ('trim', 4), 'z', 24)
    m.cyl((0, 0, 3.7), 0.075, 7.0, 'Trim', ('trim', 4), 'z', 24, 0.045)
    for z in (1.5, 3.0, 4.5, 6.0): m.cyl((0, 0, z), 0.07 - 0.003 * z / 1.5 + 0.006, 0.03, 'Trim', ('trim', 11), 'z', 24)
    anchor_plate(m, (0, 0, 0.3), 0.4, 0.4, 4, 0.02, 0.03)
    m.box((0.0, 0.07, 0.8), (0.15, 0.01, 0.4), 'Trim', ('trim', 11), 0.003, 1)                                    # hand-hole door
    for sz in (0.65, 0.95): m.cyl((0.0, 0.08, sz), 0.01, 0.01, 'Trim', ('trim', 4), 'y', 8)
    pts = [(0.0, 7.0 + 0.3 * math.sin(t * math.pi / 2), 0.0) for t in np.linspace(0, 1, 2)]
    m.seg((0, 0, 6.95), (0, 0.45, 7.3), 0.04, 'Trim', ('trim', 4), 12); m.seg((0, 0.45, 7.3), (0, 0.9, 7.33), 0.035, 'Trim', ('trim', 4), 12)
    m.box((0, 1.0, 7.3), (0.9, 0.4, 0.1), 'Trim', ('trim', 2), 0.02, 3); m.box((0, 1.0, 7.23), (0.8, 0.34, 0.04), 'Lamp', ('trim', 9), 0.0)
    for k in range(9): m.box((-0.36 + 0.09 * k, 1.0, 7.37), (0.02, 0.36, 0.05), 'Trim', ('trim', 11), 0.003, 1)          # cooling fins
    for sx in (-1, 1):
        m.box((sx * 0.44, 1.0, 7.27), (0.04, 0.4, 0.14), 'Trim', ('trim', 4), 0.006, 2)
        hexbolt(m, (sx * 0.3, 0.8, 7.35), 'z', 0.012, 0.01)
    m.col((0, 0, 3.7), (0.25, 0.25, 7.4))
    return m


def piece_fire_stand():
    m = KMesh('f', 2)
    for s in (-1, 1): m.box((s * 0.55, 0, 0.7), (0.07, 0.07, 1.4), 'Trim', ('trim', 6), 0.01, 3)
    m.box((0, 0, 1.4), (1.2, 0.1, 0.07), 'Trim', ('trim', 6), 0.012, 3); m.box((0, 0, 0.72), (1.2, 0.1, 0.05), 'Trim', ('trim', 6), 0.01, 3)
    for k, x in enumerate((-0.4, -0.13, 0.13, 0.4)):
        m.cyl((x, 0.05, 1.12), 0.1, 0.26, 'Trim', ('trim', 6 if k % 2 == 0 else 1), 'z', 24); m.cyl((x, 0.05, 0.86), 0.1, 0.20, 'Trim', ('trim', 6), 'z', 24)
        m.cyl((x, 0.05, 1.27), 0.11, 0.025, 'Trim', ('trim', 11), 'z', 24); m.cyl((x, 0.05, 0.96), 0.104, 0.02, 'Trim', ('trim', 11), 'z', 24)
        m.seg((x - 0.1, 0.05, 1.22), (x + 0.1, 0.05, 1.22), 0.008, 'Trim', ('trim', 4), 8)
    m.box((0, 0.06, 1.7), (0.9, 0.03, 0.45), 'Sign', ('cell', 11)); m.box((0, 0.05, 1.7), (0.96, 0.02, 0.5), 'Trim', ('trim', 11), 0.004, 1)
    m.box((0, 0, 0.12), (1.3, 0.5, 0.24), 'Trim', ('trim', 8), 0.02, 2)
    for k in range(6): m.cyl((-0.55 + 0.22 * k, 0.0, 0.245), 0.016, 0.012, 'Trim', ('trim', 4), 'z', 8)
    m.seg((-0.55, 0, 1.4), (-0.55, 0.0, 1.55), 0.012, 'Trim', ('trim', 4), 8)
    m.col((0, 0, 0.9), (1.3, 0.5, 1.8))
    return m


def piece_slab(w, d, marks=False):
    m = KMesh('s')
    nx, ny = int(w // 6), int(d // 6) if d % 6 == 0 else 2
    ty = d / ny
    for i in range(nx):                                                                                  # 6 m panels with 12 mm joints and bevelled edges
        for j in range(ny):
            m.box((-w / 2 + 3 + 6 * i, -d / 2 + ty / 2 + ty * j, -0.1), (5.988, ty - 0.012, 0.2), 'Concrete', ('world', 4.0), 0.012, 2)
    for i in range(nx):
        for j in range(ny):                                                                              # dowel stubs at the joints
            for k in range(3): m.box((-w / 2 + 6 * i + 0.4 + k * 2.6, -d / 2 + ty * j + 0.0, 0.0), (0.06, 0.012, 0.004), 'Trim', ('trim', 11), 0.0)
    if marks:
        for x in (-5.25, -1.75, 1.75, 5.25): m.box((x, 0, 0.004), (0.12, d - 0.4, 0.008), 'Trim', ('trim', 1), 0.0)
    return m


def piece_kerb(length=6.0):
    m = KMesh('kb', 1)
    n = int(length / 1.0)
    for k in range(n): m.box((-length / 2 + 0.5 + k, 0, 0.075), (0.988, 0.2, 0.15), 'Concrete', ('world', 1.0), 0.015, 2)
    m.box((0, 0, 0.153), (length, 0.1, 0.008), 'Trim', ('trim', 5), 0.002, 1)
    m.col((0, 0, 0.075), (length, 0.2, 0.15))
    return m


def piece_arrow():
    m = KMesh('ar')
    m.flat([(-2.5, -0.25), (0.9, -0.25), (0.9, -0.7), (2.5, 0), (0.9, 0.7), (0.9, 0.25), (-2.5, 0.25)], 0.0, 0.012, 'Trim', ('trim', 1))
    return m


PIECES = {
    'FS_Canopy_2': lambda: piece_canopy(2, 12.0, 5.2), 'FS_Canopy_4': lambda: piece_canopy(4, 12.0, 5.2), 'FS_Canopy_6': lambda: piece_canopy(6, 12.0, 5.2),
    'FS_CanopyHwy_4': lambda: piece_canopy(4, 15.0, 6.0, hwy=True), 'FS_CanopyHwy_6': lambda: piece_canopy(6, 15.0, 6.0, hwy=True), 'FS_CanopyHill_2': lambda: piece_canopy(2, 8.0, 5.0, hill=True),
    'FS_Island_6m': piece_island, 'FS_Dispenser': piece_dispenser, 'FS_PriceBoard': piece_price_board, 'FS_Kiosk': piece_kiosk, 'FS_KioskSmall': lambda: piece_kiosk(True),
    'FS_Toilet': piece_toilet, 'FS_AirWater': piece_air_water, 'FS_TankPlate': piece_tank_plate, 'FS_VentPipe': piece_vent_pipe, 'FS_Bollard': piece_bollard, 'FS_LampPost': piece_lamp_post,
    'FS_FireStand': piece_fire_stand, 'FS_Slab_12x12': lambda: piece_slab(12.0, 12.0), 'FS_Slab_Bays_12x14': lambda: piece_slab(12.0, 14.0, True), 'FS_Kerb_6m': piece_kerb, 'FS_Arrow': piece_arrow,
}


# ------------------------------------------------------------------------------------------------ the variants (layout in the kit frame; the C++ placement reads Data/Fuel/fuel_kit.json)
def build_variant(name, bays, span, canopy, hwy=False, hill=False):
    L = bays * 6.0
    W = 12.0 * math.ceil((L + 12.0) / 12.0) if not hill else 24.0
    rows = (-12.0, 0.0, 12.0) if hwy else (-6.0, 6.0)
    front = rows[-1] + 6.0; rear = rows[0] - 6.0
    E = []

    def add(p, x, y, yaw=0.0, z=0.0): E.append(dict(piece=p, x=round(x, 3), y=round(y, 3), z=z, yaw=yaw))
    for yc in rows:
        for k in range(int(W // 12)): add('FS_Slab_12x12', -W / 2 + 6 + 12 * k, yc)
    if hwy:                                                                       # the truck apron beside the forecourt: 2 tiles of 3 bays
        for k in range(2): add('FS_Slab_Bays_12x14', W / 2 + 6 + 12 * k, rear + 7.0)
    add(canopy, 0, 0)
    for k in range(bays):
        x = -L / 2 + 3 + 6 * k
        add('FS_Island_6m', x, 0); add('FS_Dispenser', x, 0, 0.0, 0.19)
    for sx in (-1, 1): add('FS_Bollard', sx * (L / 2 + 0.5), 0)
    lane = 5.5 if hwy else 4.5 if not hill else 3.5
    add('FS_TankPlate', 0, lane + 0.6 + 2.0 + (1.0 if hwy else 0.0))               # the tanks lie under the lane in front of the islands
    yb = rear + (4.0 if hwy else 3.2)
    add('FS_KioskSmall' if hill else 'FS_Kiosk', -W / 2 + (3.5 if hill else 5.0), yb + 1.0)
    if not hill: add('FS_Toilet', W / 2 - 5.0, yb + 0.8)
    add('FS_AirWater', -W / 2 + 1.0, front - 8.0, 0.0)
    add('FS_FireStand', L / 2 + 2.0, -span / 2 - 0.6)
    add('FS_VentPipe', W / 2 - 1.0, rear + 1.0); add('FS_VentPipe', W / 2 - 2.0, rear + 1.0)
    add('FS_PriceBoard', W / 2 - 1.0, front - 0.8)
    for sx in (-1, 1):
        add('FS_LampPost', sx * (W / 2 - 0.3), front - (4.0 if sx > 0 else 0.3), 180.0 if sx > 0 else 0.0); add('FS_LampPost', sx * (W / 2 - 1.5), rear + 2.0, 0.0)
    gap = 9.0
    x = -W / 2 + gap
    while x + 6.0 <= W / 2 - gap + 1e-6:
        add('FS_Kerb_6m', x + 3.0, front + 0.1); x += 6.0
    add('FS_Arrow', -W / 2 + 5.0, front - 9.0, 0.0); add('FS_Arrow', W / 2 - 5.0, front - 9.0, 0.0)
    return dict(bays=bays, canopy=canopy, kind='hill' if hill else 'highway' if hwy else 'town', half_width_m=W / 2, x_min=-W / 2, x_max=W / 2 + (24.0 if hwy else 0.0), front_m=front, rear_m=rear, canopy_span_m=span, lane_m=lane, pieces=E)


VARIANTS = {
    'hill_2': lambda: build_variant('hill_2', 2, 8.0, 'FS_CanopyHill_2', hill=True),
    'town_2': lambda: build_variant('town_2', 2, 12.0, 'FS_Canopy_2'),
    'town_4': lambda: build_variant('town_4', 4, 12.0, 'FS_Canopy_4'),
    'town_6': lambda: build_variant('town_6', 6, 12.0, 'FS_Canopy_6'),
    'highway_4': lambda: build_variant('highway_4', 4, 15.0, 'FS_CanopyHwy_4', hwy=True),
    'highway_6': lambda: build_variant('highway_6', 6, 15.0, 'FS_CanopyHwy_6', hwy=True),
}


# ------------------------------------------------------------------------------------------------ export and QA
def clear_scene():
    for o in list(bpy.data.objects): bpy.data.objects.remove(o, do_unlink=True)
    for me in list(bpy.data.meshes): bpy.data.meshes.remove(me)


def lod_ratio(n): return 0.55 if n < 200 else 0.4 if n < 1500 else 0.3


def export_piece(name, builder, report):
    clear_scene()
    m = builder()
    cols = list(m.cols)
    o0 = m.to_object(name)
    bpy.context.view_layer.objects.active = o0
    n0 = tri_count(o0)
    o1 = decimate_copy(o0, name + '_LOD1', lod_ratio(n0))
    objs = [o0]                                                            # LOD1 is made by the engine's LOD group at import (Unreal's FBX import has no _LODn name rule); o1 is kept for the report and the QA render
    for i, (c, s) in enumerate(cols):
        cm = KMesh('col'); cm.box(c, s, 'Trim', ('trim', 0)); co = cm.to_object('UCX_%s_%02d' % (name, i)); co.data.materials.clear(); objs.append(co)
    v = np.array([(o0.matrix_world @ Vector(p))[:] for p in o0.bound_box]); lo, hi = v.min(0), v.max(0)
    d = os.path.join(OUT, '_ready', name); os.makedirs(os.path.join(d, 'qa'), exist_ok=True)
    for o in bpy.context.scene.objects: o.select_set(o in objs)
    bpy.context.view_layer.objects.active = o0
    bpy.ops.export_scene.fbx(filepath=os.path.join(d, name + '.fbx'), use_selection=True, object_types={'MESH'}, apply_scale_options='FBX_SCALE_NONE', axis_forward='-Y', axis_up='Z',
                             mesh_smooth_type='FACE', path_mode='RELATIVE', embed_textures=False, bake_space_transform=False)     # coordinates in cm, unit cm: the kit goes through the legacy FBX importer (UCX collision), which takes the raw numbers as cm
    report[name] = dict(size_m=[round(float(x), 3) for x in hi - lo], lo=[round(float(x), 3) for x in lo], hi=[round(float(x), 3) for x in hi], tris_lod0=n0, tris_lod1=tri_count(o1), collision_boxes=len(cols),
                        materials=list(m.mats))
    log(name, 'size', report[name]['size_m'], 'tris', n0, tri_count(o1), 'collision', len(cols))
    if RENDER: qa(name, d, o0, o1, lo, hi)


def qa(name, d, o0, o1, lo, hi):
    scn = bpy.context.scene
    scn.render.engine = 'BLENDER_WORKBENCH'; scn.render.resolution_x, scn.render.resolution_y = 1024, 576
    scn.display.shading.light = 'STUDIO'; scn.display.shading.color_type = 'TEXTURE'; scn.display.render_aa = '8'
    w = bpy.data.worlds.new('W'); scn.world = w; w.color = (0.72, 0.76, 0.82)
    cam = bpy.data.objects.new('C', bpy.data.cameras.new('C')); scn.collection.objects.link(cam); scn.camera = cam
    ctr = (lo + hi) / 2; ext = float(np.linalg.norm(hi - lo))
    for o in scn.objects: o.hide_render = not (o is o0 or o is cam)
    for tag, off in (('front34', Vector((0.8, 1.0, 0.55))), ('back34', Vector((-0.8, -1.0, 0.55)))):
        cam.location = Vector(ctr) + off.normalized() * ext * 1.9; cam.rotation_euler = (Vector(ctr) - cam.location).to_track_quat('-Z', 'Y').to_euler(); cam.data.lens = 40
        scn.render.filepath = os.path.join(d, 'qa', tag + '.png'); bpy.ops.render.render(write_still=True)
    for o in scn.objects: o.hide_render = not (o is o1 or o is cam)
    cam.location = Vector(ctr) + Vector((0.8, 1.0, 0.55)).normalized() * ext * 1.9; cam.rotation_euler = (Vector(ctr) - cam.location).to_track_quat('-Z', 'Y').to_euler()
    scn.render.filepath = os.path.join(d, 'qa', 'lod1.png'); bpy.ops.render.render(write_still=True)


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    if not os.path.exists(os.path.join(TEX, 'T_FuelKit_Signs_BC.png')): raise RuntimeError('run Tools/fuel/fuel_signs.ps1 first')
    make_textures()
    if '--textures-only' in ARGV: return
    report = {}
    for name, b in PIECES.items():
        if ONLY and name not in ONLY: continue
        export_piece(name, b, report)
    if not ONLY:
        root = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim/Data/Fuel'
        os.makedirs(root, exist_ok=True)
        lay = dict(version=1, frame='kit', note='metres in the kit frame: x along the island row, +y toward the road (front), z up; Unreal mirrors y on import: engine local = (x, -y, z), yaw = -yaw. Written by Tools/blender/make_fuel_station_kit.py',
                   pieces=report, variants={k: v() for k, v in VARIANTS.items()})
        json.dump(lay, open(os.path.join(root, 'fuel_kit.json'), 'w'), indent=1)
        json.dump(report, open(os.path.join(OUT, 'fuel_kit_pieces.json'), 'w'), indent=1)
        log('layout written', root)
    lineup(report)





# ------------------------------------------------------------------------------------------------ the viewable .blend (the producer opens this one: every piece in a lineup, then every variant assembled behind it)
VIEW_DIR = 'D:/HimalayanTruckSim_UE/claude_temp/out/fuel_station'


def lineup(report, path=None):
    """One scene: a row of pieces (a collection per piece, with its UCX collision boxes as wire cubes, a label) and, behind it, one collection per variant built from linked copies of the pieces.
    The images are packed and the viewport shows the textures, so a double click on the file shows the kit."""
    clear_scene()
    for c in list(bpy.data.collections): bpy.data.collections.remove(c)
    scn = bpy.context.scene
    objs, x, row_y, row_h = {}, 0.0, 0.0, 0.0
    for name, b in PIECES.items():
        if ONLY and name not in ONLY: continue
        m = b(); cols = list(m.cols); o = m.to_object(name)
        scn.collection.objects.unlink(o)
        coll = bpy.data.collections.new(name); scn.collection.children.link(coll); coll.objects.link(o)
        v = np.array([(o.matrix_world @ Vector(p))[:] for p in o.bound_box]); lo, hi = v.min(0), v.max(0)
        if x + (hi[0] - lo[0]) > 130.0: x, row_y, row_h = 0.0, row_y - row_h - 8.0, 0.0
        o.location = (x - lo[0], row_y - lo[1], 0.0)
        for i, (c, s) in enumerate(cols):
            cb = bpy.data.objects.new('UCX_%s_%02d' % (name, i), bpy.data.meshes.new('UCX_%s_%02d' % (name, i)))
            bm = bmesh.new(); bmesh.ops.create_cube(bm, size=1.0); bmesh.ops.scale(bm, vec=s, verts=bm.verts); bmesh.ops.translate(bm, vec=c, verts=bm.verts); bm.to_mesh(cb.data); bm.free()
            cb.display_type = 'WIRE'; cb.location = o.location; coll.objects.link(cb)
        t = bpy.data.objects.new('label_' + name, bpy.data.curves.new('label_' + name, 'FONT')); t.data.body = '%s  %s tris  %.1f x %.1f x %.1f m' % ((name, '{:,}'.format(report[name]['tris_lod0'])) + tuple(report[name]['size_m']))
        t.data.size = 0.5; t.location = (o.location.x + lo[0], o.location.y + lo[1] - 1.2, 0.01); coll.objects.link(t)
        objs[name] = o; x += hi[0] - lo[0] + 4.0; row_h = max(row_h, hi[1] - lo[1])
    y0 = row_y - row_h - 40.0
    for k, (vn, vf) in enumerate(VARIANTS.items()):
        if any(e['piece'] not in objs for e in vf()['pieces']): continue                                                       # a partial run (--only) has no complete variant
        v = vf(); coll = bpy.data.collections.new('Variant_' + vn); scn.collection.children.link(coll)
        oy = y0 - k * 90.0
        for e in v['pieces']:
            src = objs[e['piece']]; c = bpy.data.objects.new('%s' % e['piece'], src.data)                                              # the same mesh data: a linked copy
            c.location = (e['x'], e['y'] + oy, e['z']); c.rotation_euler = (0, 0, math.radians(e['yaw'])); coll.objects.link(c)
    bpy.ops.file.pack_all()
    for scr in bpy.data.screens:
        for area in scr.areas:
            if area.type == 'VIEW_3D':
                sp = area.spaces[0]; sp.shading.type = 'SOLID'; sp.shading.light = 'STUDIO'; sp.shading.color_type = 'TEXTURE'; sp.clip_end = 500.0     # textured solid view: material preview needs a GPU
    path = path or os.path.join(VIEW_DIR, 'fuel_kit_lineup_partial.blend' if ONLY else 'fuel_kit_lineup.blend')
    os.makedirs(os.path.dirname(path), exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=path, compress=True)
    log('lineup saved', path)

# ------------------------------------------------------------------------------------------------ assembled QA: a variant with trucks for scale (--assemble <variant> [<variant> ...])
def append_truck(name, x, y, yaw_deg, parent_empty=None):
    blend = 'D:/HimalayanTruckSim_UE/assets/indian/_ready/%s/%s.blend' % (name, name)
    with bpy.data.libraries.load(blend, link=False) as (src, dst):
        dst.objects = [n for n in src.objects if '__Lv' not in n]
    root = bpy.data.objects.new('truck_' + name, None); bpy.context.scene.collection.objects.link(root)
    root.location = (x, y, 0); root.rotation_euler = (0, 0, math.radians(yaw_deg))
    for o in dst.objects:
        if o is None: continue
        bpy.context.scene.collection.objects.link(o); o.parent = root


def assemble(vname):
    clear_scene()
    v = VARIANTS[vname]()
    for e in v['pieces']:
        o = PIECES[e['piece']]().to_object(e['piece'])
        o.location = (e['x'], e['y'], e['z']); o.rotation_euler = (0, 0, math.radians(e['yaw']))
    lane = v['lane_m'] / 2 + 0.6
    append_truck('Truck_Lorry_Box_A', -4.0, lane, 0.0)
    append_truck('Car_Hatch_B', 7.0, -lane, 0.0)
    if v['kind'] == 'highway': append_truck('Truck_Lorry_Open_A', v['half_width_m'] + 6.0, v['rear_m'] + 7.0, 90.0)
    scn = bpy.context.scene
    scn.render.engine = 'BLENDER_WORKBENCH'; scn.render.resolution_x, scn.render.resolution_y = 1600, 900
    scn.display.shading.light = 'STUDIO'; scn.display.shading.color_type = 'TEXTURE'; scn.display.render_aa = '8'
    w = bpy.data.worlds.new('W'); scn.world = w; w.color = (0.62, 0.70, 0.80)
    ground = bpy.data.objects.new('ground', bpy.data.meshes.new('ground')); scn.collection.objects.link(ground)
    bm = bmesh.new(); bmesh.ops.create_grid(bm, x_segments=1, y_segments=1, size=90.0); bm.to_mesh(ground.data); bm.free(); ground.location = (0, 0, -0.25)
    gm = bpy.data.materials.new('g'); gm.use_nodes = True; gm.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value = (0.25, 0.27, 0.2, 1); gm.diffuse_color = (0.25, 0.27, 0.2, 1); ground.data.materials.append(gm)
    road = bpy.data.objects.new('road', bpy.data.meshes.new('road')); scn.collection.objects.link(road)
    bm = bmesh.new(); bmesh.ops.create_grid(bm, x_segments=1, y_segments=1, size=45.0); bmesh.ops.scale(bm, vec=(1, 0.14, 1), verts=bm.verts); bm.to_mesh(road.data); bm.free()
    road.location = (0, v['front_m'] + 3.0 + 3.2, -0.2); rm = bpy.data.materials.new('r'); rm.use_nodes = True; rm.diffuse_color = (0.12, 0.12, 0.13, 1); rm.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value = (0.12, 0.12, 0.13, 1); road.data.materials.append(rm)
    cam = bpy.data.objects.new('C', bpy.data.cameras.new('C')); scn.collection.objects.link(cam); scn.camera = cam
    d = os.path.join(OUT, '_ready', '_assembled'); os.makedirs(d, exist_ok=True)
    cx, cy = 0.0, (v['front_m'] + v['rear_m']) / 2
    shots = {'top': ((cx, cy, 70.0), (cx, cy, 0), 'ORTHO', 62.0), 'aerial': ((cx - 38, cy + 52, 30), (cx, cy, 2), 'PERSP', 0), 'road_eye': ((cx - 14, v['front_m'] + 14.0, 1.7), (cx, cy - 4, 2.5), 'PERSP', 0),
             'rear34': ((cx + 36, cy - 40, 18), (cx, cy, 2), 'PERSP', 0)}
    for tag, (loc, look, kind, sc) in shots.items():
        cam.location = loc; cam.rotation_euler = (Vector(look) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler(); cam.data.type = kind; cam.data.lens = 28
        if kind == 'ORTHO': cam.data.ortho_scale = sc
        cam.data.clip_end = 400
        scn.render.filepath = os.path.join(d, '%s_%s.png' % (vname, tag)); bpy.ops.render.render(write_still=True)
    log('assembled', vname, len(v['pieces']), 'pieces')


if '--assemble' in ARGV:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    make_textures()
    for vn in [a for i, a in enumerate(ARGV) if i > ARGV.index('--assemble') and not a.startswith('--')]: assemble(vn)
else:
    main()
