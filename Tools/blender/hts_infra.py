"""HtsInfra: shared helpers of the toll plaza kit and the train station kit (Blender 5.x, headless: blender -b --python make_toll_kit.py -- <out_dir>).
Blender's scripting is the one place Python is accepted (producer rule): nothing here ships or runs in the game.

Conventions (as the sign / gantry kits and the vehicles): 1 unit = 1 m, Z up, ground z = 0, FBX export axis_forward -Y / axis_up Z (Blender +X = Unreal +X, Blender +Y = Unreal -Y).
Travel direction of a road piece = +X, the LEFT of a driver is +Y (traffic drives on the left in India). Origin of a piece on the ground at its footprint centre.

Materials (names are the FBX slot names; the Unreal side makes them once with the shared texture sets, tools C++ HtsInfraMaterials):
  M_HTS_Infra_Concrete  plaster / concrete / paving      M_HTS_Infra_Paint   smooth painted surface     M_HTS_Infra_Metal  galvanised / bare steel
  M_HTS_Infra_Stone     Kumaon rubble / ashlar masonry   M_HTS_Infra_Roof    corrugated roof sheet      M_HTS_Infra_Rubber black rubber, asphalt, tyres
  M_HTS_Infra_Glass_Clear   glass (the importer makes *_Glass_* materials translucent)
  M_HTS_Infra_Lamp_Red / _Green / _Amber / _White   emissive lamp lenses (the game switches them)
  M_HTS_Infra_Display   blank slot: UV 0..1 over the display area (rate numbers, station name): the game puts a texture or dynamic material there
  M_HTS_Sign_White / M_HTS_Sign_Black   flat lettering of the sign kit (glyph and Hindi word meshes), made by the sign import already
Colour comes from the vertex colour (Col attribute) multiplied with the grey-ish tileable texture: cream, maroon, yellow ... without more textures. UV = world metres (1 UV unit = TILE_M metres).
"""
import bpy, bmesh, contextlib, io, json, math, os, sys, time
import numpy as np
from mathutils import Vector

TILE_M = 2.0            # one texture repeat in metres
TEX_PX = 1024           # texture size of every set (limit of the producer: 2048)

# ------------------------------------------------------------------------------------------------ colours (linear-ish sRGB triples; a tint is multiplied with the texture)
C = dict(
    white=(0.92, 0.92, 0.90), offwhite=(0.80, 0.79, 0.74), cream=(0.86, 0.78, 0.55), maroon=(0.36, 0.07, 0.06), red=(0.72, 0.06, 0.05), yellow=(0.95, 0.70, 0.04),
    black=(0.04, 0.04, 0.04), grey=(0.55, 0.55, 0.55), dgrey=(0.30, 0.30, 0.31), conc=(0.70, 0.69, 0.66), conc_d=(0.46, 0.45, 0.43), asphalt=(0.13, 0.13, 0.14),
    green=(0.05, 0.36, 0.14), dgreen=(0.04, 0.22, 0.09), blue=(0.05, 0.19, 0.60), dblue=(0.04, 0.10, 0.34), steel=(0.72, 0.74, 0.76), brown=(0.30, 0.17, 0.09),
    stone=(0.62, 0.55, 0.45), stone_d=(0.50, 0.45, 0.38), orange=(0.95, 0.38, 0.04), roof_red=(0.55, 0.16, 0.10), roof_grey=(0.55, 0.57, 0.58), roof_green=(0.12, 0.40, 0.22),
    glass=(0.55, 0.70, 0.75), tile=(0.78, 0.74, 0.66), wood=(0.45, 0.28, 0.14),
)
MATS = {                      # name: (texture set or None, rgb for the preview and emissive, emission strength)
    'M_HTS_Infra_Concrete': ('concrete', None, 0), 'M_HTS_Infra_Paint': ('paint', None, 0), 'M_HTS_Infra_Metal': ('metal', None, 0), 'M_HTS_Infra_Stone': ('stone', None, 0),
    'M_HTS_Infra_Roof': ('roof', None, 0), 'M_HTS_Infra_Rubber': ('rubber', None, 0), 'M_HTS_Infra_Glass_Clear': (None, (0.50, 0.65, 0.70), 0),
    'M_HTS_Infra_Lamp_Red': (None, (1.0, 0.05, 0.03), 4), 'M_HTS_Infra_Lamp_Green': (None, (0.05, 1.0, 0.15), 4), 'M_HTS_Infra_Lamp_Amber': (None, (1.0, 0.55, 0.05), 4),
    'M_HTS_Infra_Lamp_White': (None, (1.0, 0.95, 0.85), 3), 'M_HTS_Infra_Display': (None, (0.02, 0.02, 0.03), 0),
    'M_HTS_Sign_White': (None, (0.82, 0.82, 0.78), 0), 'M_HTS_Sign_Black': (None, (0.02, 0.02, 0.02), 0),
}
SHORT = {'conc': 'M_HTS_Infra_Concrete', 'paint': 'M_HTS_Infra_Paint', 'metal': 'M_HTS_Infra_Metal', 'stone': 'M_HTS_Infra_Stone', 'roof': 'M_HTS_Infra_Roof', 'rubber': 'M_HTS_Infra_Rubber',
         'glass': 'M_HTS_Infra_Glass_Clear', 'red': 'M_HTS_Infra_Lamp_Red', 'green': 'M_HTS_Infra_Lamp_Green', 'amber': 'M_HTS_Infra_Lamp_Amber', 'white': 'M_HTS_Infra_Lamp_White',
         'display': 'M_HTS_Infra_Display', 'ink': 'M_HTS_Sign_White', 'inkb': 'M_HTS_Sign_Black'}


# ================================================================================ procedural PBR sets (tileable: spectral noise is periodic by construction)
def _noise(n, beta, seed):
    rng = np.random.default_rng(seed)
    f = np.fft.fftfreq(n)[:, None] ** 2 + np.fft.fftfreq(n)[None, :] ** 2
    f[0, 0] = 1.0
    spec = (rng.standard_normal((n, n)) + 1j * rng.standard_normal((n, n))) / (f ** (beta / 2.0))
    spec[0, 0] = 0
    a = np.real(np.fft.ifft2(spec))
    a -= a.min(); a /= max(a.max(), 1e-9)
    return a


def _normal_from_height(h, strength):
    gx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * strength
    gy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * strength
    nx, ny, nz = -gx, gy, np.ones_like(h)                     # Unreal reads DirectX normals (green up = -y of the image)
    ln = np.sqrt(nx * nx + ny * ny + nz * nz)
    return np.stack([nx / ln, ny / ln, nz / ln], -1) * 0.5 + 0.5


def make_set(kind, n=TEX_PX):
    """-> (albedo n x n x 3, normal, orm) float arrays 0..1. Albedo is near-grey (the vertex colour tints it); ORM = occlusion, roughness, metallic."""
    y, x = np.mgrid[0:n, 0:n] / float(n)
    seed = {'concrete': 1, 'paint': 2, 'metal': 3, 'stone': 4, 'roof': 5, 'rubber': 6}[kind]
    base = _noise(n, 2.2, seed); fine = _noise(n, 1.0, seed + 10); mid = _noise(n, 3.0, seed + 20)
    if kind == 'concrete':                                           # plaster / concrete: grain, stains, a hairline joint every TILE/2
        h = 0.6 * fine + 0.4 * base
        alb = 0.78 + 0.10 * (base - 0.5) + 0.10 * (fine - 0.5) - 0.04 * np.clip(mid - 0.6, 0, 1)      # macro variation kept small: it repeats every TILE_M and shows at a distance
        rough = 0.86 - 0.1 * fine; metal = np.zeros_like(h)
        ao = np.ones_like(h)
    elif kind == 'paint':                                            # painted surface: smooth, faint orange peel and chips
        h = 0.2 * fine
        alb = 0.90 + 0.05 * (base - 0.5) + 0.03 * (fine - 0.5) - 0.05 * np.clip((mid - 0.80) * 5.0, 0, 1)
        rough = 0.42 + 0.12 * fine; metal = np.zeros_like(h); ao = np.ones_like(h)
    elif kind == 'metal':                                            # galvanised / steel: brushed streaks along u
        st = np.repeat(_noise(n, 0.0, seed + 30)[:, :1], n, 1) * 0.5 + 0.5 * fine
        h = 0.3 * st; alb = 0.62 + 0.14 * (st - 0.5) + 0.06 * (base - 0.5); rough = 0.40 + 0.2 * st; metal = np.full_like(h, 0.85); ao = np.ones_like(h)
    elif kind == 'stone':                                            # rubble masonry: irregular courses with dark mortar
        rows = 5
        cy = np.floor(y * rows).astype(int)
        rng = np.random.default_rng(seed)
        off = rng.random(rows)[cy]
        cols = 4 + (cy % 2)
        u = (x + off) % 1.0
        cell = np.floor(u * cols)
        fx = u * cols - cell; fy = y * rows - cy
        d = np.minimum(np.minimum(fx, 1 - fx) * (n / cols), np.minimum(fy, 1 - fy) * (n / rows))
        mortar = np.clip(1.0 - d / 5.0, 0, 1)
        shade = rng.random((rows, 8))[cy, cell.astype(int)]
        h = np.clip(d / 14.0, 0, 1) * (0.7 + 0.3 * fine) - 0.15 * mortar
        alb = (0.60 + 0.25 * shade[..., None][..., 0] + 0.1 * (fine - 0.5)) * (1 - 0.55 * mortar)
        rough = 0.9 - 0.1 * mortar; metal = np.zeros_like(h); ao = 1 - 0.6 * mortar
    elif kind == 'roof':                                             # corrugated sheet: sine ribs across v (rib pitch TILE/16 = 0.125 m)
        rib = np.sin(y * 2 * math.pi * 16)
        h = 0.5 + 0.5 * rib
        alb = 0.62 + 0.10 * (base - 0.5) + 0.10 * (fine - 0.5) - 0.05 * np.clip((mid - 0.78) * 5.0, 0, 1)
        rough = 0.55 + 0.2 * fine; metal = np.full_like(h, 0.35); ao = 0.8 + 0.2 * (0.5 + 0.5 * rib)
    else:                                                            # rubber / asphalt: coarse aggregate
        h = 0.7 * fine + 0.3 * base; alb = 0.45 + 0.35 * (fine - 0.5) + 0.1 * (base - 0.5); rough = 0.9 - 0.1 * fine; metal = np.zeros_like(h); ao = np.ones_like(h)
    albedo = np.clip(np.stack([alb] * 3, -1), 0, 1)
    nrm = _normal_from_height(h, 4.0 if kind in ('stone', 'roof') else 2.0)
    orm = np.stack([np.clip(ao, 0, 1), np.clip(rough, 0, 1), np.clip(metal, 0, 1)], -1)
    return albedo, nrm, orm


def _save_png(arr, path, srgb):
    h, w = arr.shape[:2]
    im = bpy.data.images.new(os.path.basename(path), w, h, alpha=False, float_buffer=False)
    im.colorspace_settings.name = 'sRGB' if srgb else 'Non-Color'          # before the pixels: changing it afterwards drops them
    px = np.ones((h, w, 4), np.float32); px[:, :, :3] = arr
    im.pixels.foreach_set(np.ascontiguousarray(px[::-1]).reshape(-1))
    im.filepath_raw = path; im.file_format = 'PNG'; im.save()
    return im


_images = {}


def build_textures(tex_dir):
    """Writes T_HTS_Infra_<Set>_<A|N|ORM>.png for every set (skipped when there) and loads them for the preview materials."""
    os.makedirs(tex_dir, exist_ok=True)
    for kind in ('concrete', 'paint', 'metal', 'stone', 'roof', 'rubber'):
        names = ['T_HTS_Infra_%s_%s.png' % (kind.capitalize(), s) for s in ('A', 'N', 'ORM')]
        paths = [os.path.join(tex_dir, n) for n in names]
        if not all(os.path.exists(p) for p in paths):
            a, n_, o = make_set(kind)
            for arr, p, srgb in zip((a, n_, o), paths, (True, False, False)):
                bpy.data.images.remove(_save_png(arr, p, srgb))
        _images[kind] = [bpy.data.images.load(p, check_existing=True) for p in paths]
        _images[kind][1].colorspace_settings.name = 'Non-Color'; _images[kind][2].colorspace_settings.name = 'Non-Color'
    return _images


def get_mat(name):
    """Preview material (Blender): albedo texture x vertex colour, roughness / metallic from the ORM set. The game's materials are made in C++ (same names)."""
    m = bpy.data.materials.get(name)
    if m is not None: return m
    kind, rgb, emit = MATS[name]
    m = bpy.data.materials.new(name); m.use_nodes = True
    nt = m.node_tree; b = nt.nodes['Principled BSDF']
    if kind and kind in _images:
        a, n_, o = _images[kind]
        ta = nt.nodes.new('ShaderNodeTexImage'); ta.image = a
        to = nt.nodes.new('ShaderNodeTexImage'); to.image = o
        vc = nt.nodes.new('ShaderNodeVertexColor'); vc.layer_name = 'Col'
        mix = nt.nodes.new('ShaderNodeMix'); mix.data_type = 'RGBA'; mix.blend_type = 'MULTIPLY'; mix.inputs[0].default_value = 1.0
        sep = nt.nodes.new('ShaderNodeSeparateColor')
        nt.links.new(ta.outputs['Color'], mix.inputs[6]); nt.links.new(vc.outputs['Color'], mix.inputs[7]); nt.links.new(mix.outputs[2], b.inputs['Base Color'])
        nt.links.new(to.outputs['Color'], sep.inputs[0]); nt.links.new(sep.outputs[1], b.inputs['Roughness']); nt.links.new(sep.outputs[2], b.inputs['Metallic'])
        m.diffuse_color = (0.6, 0.6, 0.6, 1)
    else:
        col = rgb or (0.8, 0.8, 0.8)
        b.inputs['Base Color'].default_value = (*col, 1.0); b.inputs['Roughness'].default_value = 0.4
        if 'Glass' in name:
            b.inputs['Alpha'].default_value = 0.25; b.inputs['Roughness'].default_value = 0.05; m.blend_method = 'BLEND' if hasattr(m, 'blend_method') else None
        if emit:
            b.inputs['Emission Color'].default_value = (*col, 1.0); b.inputs['Emission Strength'].default_value = emit
        m.diffuse_color = (*col, 1.0)
    return m


# ================================================================================ mesh builder
def _tint(c, k=1.0):
    return (min(1, c[0] * k), min(1, c[1] * k), min(1, c[2] * k), 1.0)


class Part:
    """One mesh of the kit. Faces carry a material key (SHORT), a tint (vertex colour) and world-metre UVs. Collision boxes are added with col()."""

    def __init__(self, name):
        self.name = name; self.bm = bmesh.new(); self.uv = self.bm.loops.layers.uv.new('UVMap'); self.col_l = self.bm.loops.layers.color.new('Col')
        self.slots = []; self.cols = []; self.lod_skip = False
        self.gpart = None; self.is_glass = False                      # glass faces go to a companion mesh (<name>_Glass): Nanite draws no translucency
        self.finish = dict(bevel=0.004, seg=1, subdiv=0.5, dirt=1.0)   # the detail pass of build(): real bevels, long edges cut so the dirt has resolution, dirt and wear in the vertex colour

    def slot(self, key):
        n = SHORT.get(key, key)
        if n not in self.slots: self.slots.append(n)
        return self.slots.index(n)

    def v(self, p): return self.bm.verts.new((p[0], p[1], p[2]))

    def face(self, pts, mat, tint=None, uvs=None, uvmode='world', uvscale=1.0):
        """pts: 3+ points (x, y, z) counter-clockwise seen from outside. uvs: explicit list of (u, v) (display / board faces), else world-metre projection."""
        if not self.is_glass and SHORT.get(mat, mat) == 'M_HTS_Infra_Glass_Clear':
            if self.gpart is None:
                self.gpart = Part(self.name + '_Glass'); self.gpart.is_glass = True; self.gpart.finish = None
            return self.gpart.face(pts, mat, tint, uvs, uvmode, uvscale)
        try:
            f = self.bm.faces.new([self.v(p) for p in pts])
        except ValueError:
            return None
        f.material_index = self.slot(mat)
        col = _tint(tint if tint is not None else C['white'])
        if uvs is None:
            P = [Vector(p) for p in pts]
            nrm = (P[1] - P[0]).cross(P[2] - P[0])
            if nrm.length < 1e-12: nrm = Vector((0, 0, 1))
            nrm.normalize()
            if abs(nrm.z) > 0.999: hd = Vector((1, 0, 0)); up = Vector((0, 1, 0))
            else:
                hd = nrm.cross(Vector((0, 0, 1))); hd.normalize(); up = nrm.cross(hd); up.normalize()
            s = uvscale / TILE_M
            uvs = [(p.dot(hd) * s, p.dot(up) * s) for p in P]
        for l, uv in zip(f.loops, uvs):
            l[self.uv].uv = uv; l[self.col_l] = col
        return f

    def box(self, x0, x1, y0, y1, z0, z1, mat, tint=None, skip=(), uvscale=1.0, mats=None):
        """Axis aligned box. skip: faces not made ('-x', '+x', '-y', '+y', '-z', '+z'); mats: {'+z': (mat, tint)} overrides per face."""
        mats = mats or {}
        def F(name, pts):
            if name in skip: return
            m, t = mats.get(name, (mat, tint))
            self.face(pts, m, t, uvscale=uvscale)
        P = lambda x, y, z: (x, y, z)
        F('+x', [P(x1, y0, z0), P(x1, y1, z0), P(x1, y1, z1), P(x1, y0, z1)])
        F('-x', [P(x0, y1, z0), P(x0, y0, z0), P(x0, y0, z1), P(x0, y1, z1)])
        F('+y', [P(x1, y1, z0), P(x0, y1, z0), P(x0, y1, z1), P(x1, y1, z1)])
        F('-y', [P(x0, y0, z0), P(x1, y0, z0), P(x1, y0, z1), P(x0, y0, z1)])
        F('+z', [P(x0, y0, z1), P(x1, y0, z1), P(x1, y1, z1), P(x0, y1, z1)])
        F('-z', [P(x0, y1, z0), P(x1, y1, z0), P(x1, y0, z0), P(x0, y0, z0)])

    def loft(self, lo, hi, mat, tint=None, cap_top=True, cap_bot=True, uvscale=1.0):
        """Two rings of equal length (counter-clockwise seen from above) joined by quads: tapered boxes, roofs, wedges."""
        n = len(lo)
        for k in range(n):
            k2 = (k + 1) % n
            self.face([lo[k], lo[k2], hi[k2], hi[k]], mat, tint, uvscale=uvscale)
        if cap_top: self.face(list(hi), mat, tint, uvscale=uvscale)
        if cap_bot: self.face(list(reversed(lo)), mat, tint, uvscale=uvscale)

    def prism(self, xy, z0, z1, mat, tint=None, cap_top=True, cap_bot=True, uvscale=1.0):
        """Extrusion of a counter-clockwise polygon [(x, y), ...] from z0 to z1 (convex or simple; caps are one n-gon)."""
        self.loft([(p[0], p[1], z0) for p in xy], [(p[0], p[1], z1) for p in xy], mat, tint, cap_top, cap_bot, uvscale)

    def cyl(self, cx, cy, z0, z1, r, segs, mat, tint=None, cap_top=True, cap_bot=False, r1=None):
        r1 = r if r1 is None else r1
        lo = [(cx + r * math.cos(2 * math.pi * k / segs), cy + r * math.sin(2 * math.pi * k / segs), z0) for k in range(segs)]
        hi = [(cx + r1 * math.cos(2 * math.pi * k / segs), cy + r1 * math.sin(2 * math.pi * k / segs), z1) for k in range(segs)]
        self.loft(lo, hi, mat, tint, cap_top, cap_bot)

    def obox(self, c, h, ax=(1, 0, 0), ay=(0, 1, 0), az=(0, 0, 1), mat='paint', tint=None, skip=(), mats=None, uvscale=1.0):
        """Oriented box: centre c, half sizes h along the orthonormal right-handed axes ax, ay, az (same face names as box(), in the box's own axes)."""
        mats = mats or {}
        c = Vector(c); ax = Vector(ax); ay = Vector(ay); az = Vector(az)
        P = lambda sx, sy, sz: tuple(c + ax * (sx * h[0]) + ay * (sy * h[1]) + az * (sz * h[2]))
        faces = {'+x': [P(1, -1, -1), P(1, 1, -1), P(1, 1, 1), P(1, -1, 1)], '-x': [P(-1, 1, -1), P(-1, -1, -1), P(-1, -1, 1), P(-1, 1, 1)],
                 '+y': [P(1, 1, -1), P(-1, 1, -1), P(-1, 1, 1), P(1, 1, 1)], '-y': [P(-1, -1, -1), P(1, -1, -1), P(1, -1, 1), P(-1, -1, 1)],
                 '+z': [P(-1, -1, 1), P(1, -1, 1), P(1, 1, 1), P(-1, 1, 1)], '-z': [P(-1, 1, -1), P(1, 1, -1), P(1, -1, -1), P(-1, -1, -1)]}
        for name, pts in faces.items():
            if name in skip: continue
            m, t = mats.get(name, (mat, tint))
            self.face(pts, m, t, uvscale=uvscale)

    def tube(self, a, b, r, segs, mat, tint=None, cap_a=True, cap_b=True, r1=None):
        """A round bar / pipe from a to b (radius r at a, r1 at b)."""
        a = Vector(a); b = Vector(b); d = (b - a); d.normalize()
        u = d.cross(Vector((0, 0, 1)))
        if u.length < 1e-6: u = d.cross(Vector((1, 0, 0)))
        u.normalize(); v = d.cross(u)
        r1 = r if r1 is None else r1
        lo = [tuple(a + (u * math.cos(2 * math.pi * k / segs) + v * math.sin(2 * math.pi * k / segs)) * r) for k in range(segs)]
        hi = [tuple(b + (u * math.cos(2 * math.pi * k / segs) + v * math.sin(2 * math.pi * k / segs)) * r1) for k in range(segs)]
        self.loft(lo, hi, mat, tint, cap_top=cap_b, cap_bot=cap_a)

    def sweep(self, prof, a, b, up=(0, 0, 1), mat='metal', tint=None, caps=True, uvscale=1.0):
        """A closed 2D profile [(pu, pv), ...] (counter-clockwise) pushed straight from a to b. pv runs along `up` (made perpendicular to the path), pu = pv x path: beams, angles, rails, gutters, kerbs."""
        a = Vector(a); b = Vector(b); d = b - a; d.normalize()
        v = Vector(up); v = v - d * v.dot(d)
        if v.length < 1e-6: v = Vector((0, 0, 1)) if abs(d.z) < 0.9 else Vector((1, 0, 0)); v = v - d * v.dot(d)
        v.normalize(); u = v.cross(d)
        lo = [tuple(a + u * pu + v * pv) for pu, pv in prof]; hi = [tuple(b + u * pu + v * pv) for pu, pv in prof]
        self.loft(lo, hi, mat, tint, cap_top=caps, cap_bot=caps, uvscale=uvscale)

    def bolt(self, pos, n=(0, 0, 1), r=0.012, h=0.008, mat='metal', tint=None, segs=6):
        """A hexagon bolt head standing on the surface at pos, pointing along the surface normal n."""
        n = Vector(n); n.normalize(); pos = Vector(pos)
        self.tube(pos, pos + n * h, r, segs, mat, tint if tint is not None else C['steel'], cap_a=False, cap_b=True)

    def bolt_row(self, a, b, n_bolts, n=(0, 0, 1), r=0.012, h=0.008, mat='metal', tint=None):
        a = Vector(a); b = Vector(b)
        for i in range(n_bolts):
            self.bolt(a + (b - a) * (i / max(1, n_bolts - 1)), n, r, h, mat, tint)

    def col(self, x0, x1, y0, y1, z0, z1, z1_at_x0=None):
        """A collision box (exported as UCX_<name>_NN: Unreal turns it into the simple collision of the mesh). z1_at_x0: the top slopes
        along X from z1_at_x0 (at x0) to z1 (at x1), a wedge for ramps (bridges 31 Oct: a flat box floated a wheel 0.45 m over a ramp)."""
        self.cols.append((x0, x1, y0, y1, z0, z1) if z1_at_x0 is None else (x0, x1, y0, y1, z0, z1, z1_at_x0))

    def mirror_y(self):
        """Mirror of the whole part across y = 0 (faces re-wound)."""
        for v in self.bm.verts: v.co.y = -v.co.y
        bmesh.ops.reverse_faces(self.bm, faces=self.bm.faces[:])

    def build(self):
        old = bpy.data.meshes.get(self.name)
        if old is not None: bpy.data.meshes.remove(old)
        if self.finish: _finish(self)
        me = bpy.data.meshes.new(self.name)
        self.bm.to_mesh(me); self.bm.free()
        for s in self.slots: me.materials.append(get_mat(s))
        me.update(); me.use_fake_user = True
        return me


# ================================================================================ the detail pass (bevels, subdivided long edges, dirt and wear in the vertex colour)
DIRTY = {'M_HTS_Infra_Concrete', 'M_HTS_Infra_Paint', 'M_HTS_Infra_Metal', 'M_HTS_Infra_Stone', 'M_HTS_Infra_Roof', 'M_HTS_Infra_Rubber'}
DIRT_COL = (0.34, 0.29, 0.22)            # road dust and soot: a face is multiplied by 1 - d * (1 - DIRT_COL)


def _hash3(ix, iy, iz):
    n = (ix * 73856093) ^ (iy * 19349663) ^ (iz * 83492791)
    n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
    return (n & 0xFFFF) / 65535.0


def vnoise(P, f):
    """Value noise 0..1 at the points P (N x 3) with frequency f (per metre); f may be a 3-vector (stretched noise: rain streaks)."""
    q = P * np.asarray(f, dtype=float)
    i = np.floor(q).astype(np.int64); fr = q - i; s = fr * fr * (3 - 2 * fr)
    out = 0.0
    for dx in (0, 1):
        for dy in (0, 1):
            for dz in (0, 1):
                w = (s[:, 0] if dx else 1 - s[:, 0]) * (s[:, 1] if dy else 1 - s[:, 1]) * (s[:, 2] if dz else 1 - s[:, 2])
                out = out + w * _hash3(i[:, 0] + dx, i[:, 1] + dy, i[:, 2] + dz)
    return out


def _finish(part):
    """Merges the corner points, bevels the sharp edges (real rounded edges catch the light), cuts long edges, marks sharp / smooth, writes dirt and wear into the vertex colour."""
    from mathutils.bvhtree import BVHTree
    f = part.finish; bm = part.bm
    if not bm.faces: return
    bmesh.ops.remove_doubles(bm, verts=bm.verts[:], dist=1e-5)
    bm.normal_update()
    w = f.get('bevel', 0.0)
    if w > 0:
        edges = [e for e in bm.edges if len(e.link_faces) == 2 and e.calc_length() > 3.0 * w and e.calc_face_angle(0.0) > math.radians(25.0)
                 and all(part.slots[fc.material_index] not in ('M_HTS_Sign_White', 'M_HTS_Sign_Black') for fc in e.link_faces)]
        if edges:
            try: bmesh.ops.bevel(bm, geom=edges, offset=w, segments=f.get('seg', 1), profile=0.5, affect='EDGES', clamp_overlap=True)
            except Exception as ex: print('bevel failed on', part.name, ex)
    S = f.get('subdiv', 0.0)
    for _ in range(7 if S else 0):
        long_edges = [e for e in bm.edges if e.calc_length() > S * 1.5 and len(e.link_faces) >= 1
                      and all(part.slots[fc.material_index] not in ('M_HTS_Sign_White', 'M_HTS_Sign_Black', 'M_HTS_Infra_Display') for fc in e.link_faces)]
        if not long_edges: break
        bmesh.ops.subdivide_edges(bm, edges=long_edges, cuts=1, use_grid_fill=True)
    bm.normal_update(); bm.verts.ensure_lookup_table()
    d = f.get('dirt', 0.0)
    if d > 0 and len(bm.verts) < 400000:
        co = np.array([v.co[:] for v in bm.verts]); nr = np.array([v.normal[:] for v in bm.verts])
        bvh = BVHTree.FromBMesh(bm)
        # ambient occlusion: six rays over the hemisphere, 0.6 m long (crevices and under overhangs collect dirt)
        dirs = [(0, 0, 1)] + [(math.cos(a) * 0.80, math.sin(a) * 0.80, 0.60) for a in (0.0, 1.2566, 2.5133, 3.7699, 5.0265)]
        occ = np.zeros(len(co))
        helper = np.where(np.abs(nr[:, 2:3]) < 0.9, np.array([[0, 0, 1.0]]), np.array([[1.0, 0, 0]]))
        tu = np.cross(helper, nr); tu /= np.maximum(np.linalg.norm(tu, axis=1, keepdims=True), 1e-9); tv = np.cross(nr, tu)
        for i in range(len(co)):
            o = Vector(co[i] + nr[i] * 0.003); hits = 0
            for dx, dy, dz in dirs:
                dv = tu[i] * dx + tv[i] * dy + nr[i] * dz
                if bvh.ray_cast(o, Vector(dv), 0.6)[0] is not None: hits += 1
            occ[i] = hits / len(dirs)
        splash = np.clip(1.0 - co[:, 2] / 0.9, 0, 1) ** 2 * (0.55 + 0.45 * vnoise(co, 3.0))                  # mud splash on the lower 0.9 m
        streak = np.clip((vnoise(co, (3.0, 3.0, 0.6)) - 0.45) * 1.5, 0, 1) * 0.28                            # rain streaks: stretched along z
        patch = np.clip((vnoise(co, 0.9) - 0.5) * 1.6, 0, 1) * 0.08                                           # large grimy patches
        dirt = np.clip((0.55 * occ + splash * 0.7 + streak + patch) * d, 0, 0.85)
        col = part.col_l
        dc = np.array(DIRT_COL)
        for fc in bm.faces:
            if part.slots[fc.material_index] not in DIRTY: continue
            for lp in fc.loops:
                dv = dirt[lp.vert.index]
                c = lp[col]
                lp[col] = (c[0] * (1 - dv * (1 - dc[0])), c[1] * (1 - dv * (1 - dc[1])), c[2] * (1 - dv * (1 - dc[2])), c[3])
    for e in bm.edges: e.smooth = not (len(e.link_faces) != 2 or e.calc_face_angle(0.0) > math.radians(40.0))
    for fc in bm.faces: fc.smooth = True


def tris(me):
    me.calc_loop_triangles(); return len(me.loop_triangles)


def bounds(me):
    xs = [v.co.x for v in me.vertices]; ys = [v.co.y for v in me.vertices]; zs = [v.co.z for v in me.vertices]
    return (min(xs), max(xs), min(ys), max(ys), min(zs), max(zs)) if xs else (0,) * 6


# ================================================================================ export + reports
_scene = None


def work_scene():
    global _scene
    _scene = bpy.data.scenes.get('HTS_Infra') or bpy.data.scenes.new('HTS_Infra')
    return _scene


def export_part(part_me, cols, path):
    """FBX of one piece: the mesh object plus UCX_ boxes. Same export call as the other kits."""
    scn = work_scene(); vl = scn.view_layers[0]
    objs = []
    ob = bpy.data.objects.new(part_me.name, part_me); scn.collection.objects.link(ob); objs.append(ob)
    for i, c in enumerate(cols, 1):
        x0, x1, y0, y1, z0, z1 = c[:6]; zt0 = c[6] if len(c) > 6 else z1
        me = bpy.data.meshes.new('UCX_%s_%02d' % (part_me.name, i))
        bm = bmesh.new()
        V = [bm.verts.new((x, y, z)) for x in (x0, x1) for y in (y0, y1) for z in (z0, zt0 if x == x0 else z1)]
        bmesh.ops.convex_hull(bm, input=V)
        bm.to_mesh(me); bm.free()
        o = bpy.data.objects.new(me.name, me); scn.collection.objects.link(o); objs.append(o)
    for o in scn.objects: o.select_set(False, view_layer=vl)
    for o in objs: o.select_set(True, view_layer=vl)
    vl.objects.active = objs[0]
    with contextlib.redirect_stdout(io.StringIO()), bpy.context.temp_override(scene=scn, view_layer=vl, active_object=objs[0], selected_objects=objs, selected_editable_objects=objs):
        bpy.ops.export_scene.fbx(filepath=path, use_selection=True, apply_scale_options='FBX_SCALE_NONE', axis_forward='-Y', axis_up='Z', mesh_smooth_type='EDGE', path_mode='STRIP', colors_type='SRGB')     # FBX_SCALE_NONE: the numbers in the file are centimetres, which the legacy FBX importer (kind fbxkit, UCX_ collision) reads as centimetres; FBX_SCALE_ALL came in 100 times too small
    for o in objs:
        m = o.data
        bpy.data.objects.remove(o, do_unlink=True)
        if m.name.startswith('UCX_'): bpy.data.meshes.remove(m)


class Kit:
    """Collects the pieces of a kit, writes FBX + manifest json."""

    def __init__(self, kit_name, out_dir):
        self.name = kit_name; self.out = out_dir; self.pieces = {}; os.makedirs(out_dir, exist_ok=True)

    def add(self, part, group, note='', variant_of=None):
        cols = list(part.cols); slots = list(part.slots)
        gpart = part.gpart
        me = part.build()
        b = bounds(me)
        self.pieces[me.name] = dict(group=group, tris=tris(me), size=[round(b[1] - b[0], 3), round(b[3] - b[2], 3), round(b[5] - b[4], 3)],
                                    bbox=[round(v, 3) for v in b], slots=slots, collision_boxes=len(cols), note=note, me=me, cols=cols)
        if gpart is not None:                                  # the glass of the piece: a mesh of its own, placed with the same transform (the C++ placer adds the row)
            gme = self.add(gpart, 'glass', 'glass of %s: placed with the same transform' % me.name)
            self.pieces[me.name]['glass_companion'] = gme.name
        return me

    def export(self, skip_existing=False):
        for name, p in self.pieces.items():
            path = os.path.join(self.out, name + '.fbx')
            if skip_existing and os.path.exists(path): continue
            export_part(p['me'], p['cols'], path)

    def manifest(self, extra=None):
        man = dict(kit=self.name, version=1, units='m', convention='Z up, travel / front +X, left +Y, origin on the ground', generated=time.strftime('%Y-%m-%d %H:%M'), pieces={})
        for n, p in self.pieces.items():
            man['pieces'][n] = {k: v for k, v in p.items() if k not in ('me', 'cols')}
        man['piece_count'] = len(self.pieces); man['tris_total'] = sum(p['tris'] for p in self.pieces.values())
        if extra: man.update(extra)
        json.dump(man, open(os.path.join(self.out, '%s_manifest.json' % self.name), 'w', encoding='utf-8'), indent=1)
        return man


# ================================================================================ lettering (the sign kit's glyph and Hindi word builders, called in-session)
TOOLS_DIR = os.path.dirname(os.path.abspath(__file__)) if '__file__' in globals() else os.getcwd()
_SK = None
_glyphs = {}
_adv = {}
_words = {}


def signkit():
    global _SK
    if _SK is None:
        g = {'__name__': 'sign_kit_infra'}
        exec(compile(open(os.path.join(TOOLS_DIR, 'make_sign_kit.py'), encoding='utf-8').read(), 'make_sign_kit.py', 'exec'), g)
        _SK = g
    return _SK


def load_words(path):
    """Hindi outlines of hindi_outlines.ps1 (px at em 100, y down) -> {key: (polys [[(u, v), ...]] at em 1 m, width_em)}."""
    sk = signkit()
    data = json.load(open(path, encoding='utf-8'))
    for key, w in data.items():
        me = sk['mesh_word']('HTSI_word_' + key, w['loops'], 100.0, w.get('baseline', 100.0))
        polys = [[(v.co.y, v.co.z) for v in (me.vertices[i] for i in p.vertices)] for p in me.polygons]
        _words[key] = (polys, w['width'] / 100.0)
        bpy.data.meshes.remove(me)
    return _words


def _glyph(ch):
    if ch not in _glyphs:
        sk = signkit()
        me = sk['mesh_glyph'](ch)
        _glyphs[ch] = [[(me.vertices[i].co.y, me.vertices[i].co.z) for i in p.vertices] for p in me.polygons]
        bpy.data.meshes.remove(me)
    return _glyphs[ch]


def latin_width(s, cap):
    sk = signkit()
    need = [c for c in set(s) if c not in _adv and c != ' ']
    if need: _adv.update(sk['measure_advances'](need))
    if ' ' not in _adv: _adv[' '] = sk['measure_advances'](['x'])[' ']
    return sum(_adv[c] for c in s) / sk['FONT_CAP'] * sk['XSCALE'] * cap


def add_text(part, s, origin, right, size, mat='ink', align='center', hindi=None, raise_m=0.006):
    """Flat lettering on a board. origin = (x, y, z) of the baseline point (centre / left / right by `align`), right = unit horizontal direction in which the text reads (the board faces right x Z).
    s: Latin text (cap height `size` m); hindi: key of a loaded Hindi word (em `size` m). Returns the text width in metres."""
    rx, ry = right
    nx, ny = ry, -rx                                              # n = right x up(Z)  (x, y) of the normal
    if hindi:
        polys, wem = _words[hindi]; width = wem * size; sc = size
    else:
        sk = signkit(); _ = latin_width(s, size)
        width = latin_width(s, size); sc = size
    off = {'center': -width / 2, 'left': 0.0, 'right': -width}[align]
    ox, oy, oz = origin
    def put(polys_, u0, scale):
        for pl in polys_:
            pts = [(ox + nx * raise_m + rx * (u0 + u * scale + off), oy + ny * raise_m + ry * (u0 + u * scale + off), oz + v * scale) for (u, v) in pl]
            part.face(pts, mat, None, uvs=[(0, 0)] * len(pts))
    if hindi:
        put(polys, 0.0, sc)
    else:
        sk = signkit(); u0 = 0.0
        for ch in s:
            if ch != ' ': put(_glyph(ch), u0, sc)
            u0 += _adv[ch] / sk['FONT_CAP'] * sk['XSCALE'] * cap_scale(size)
    return width


def cap_scale(size): return size
