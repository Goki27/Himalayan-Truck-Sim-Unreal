"""Indian highway sign kit, modelled in Blender (HtsRoads signs). Reads signs_spec.json (written by Tools/roads/place_signs.py), builds one mesh per distinct
sign with its text as REAL GEOMETRY (flat glyph polygons on the board) and exports one FBX each:
    SM_HTS_Sign_Dir_<Place><km><arrow>_...   direction board, 2-3 lines "Place  km", two posts, 3.0-4.6 m wide, bottom edge 2.2 m above the foot
    SM_HTS_Sign_Town_<Place>                 town entry board "ALMORA" + altitude, two posts
    SM_HTS_Sign_Route_<NH109K>               route shield on one post (NH yellow / black, SH green / white)
Conventions = Tools/blender/make_road_furniture.py (same FBX export call): 1 Blender unit = 1 m, Z up, one joined mesh named like the file, pivot at the foot of the
post(s) on the ground (the posts reach POST_SINK m below it, buried), the board FACE points +X, text reads left to right along +Y when seen from +X.
In Unreal (FBX import: Blender y -> -y) the face still points along +X, so the placement yaw = direction the face points to, atan2(dy, dx) in game axes.
Slots: M_HTS_Sign_Green (board face), M_HTS_Sign_White (lettering, border, arrows), M_HTS_Sign_Metal (posts, rails, back and edge of the board), shield: M_HTS_Sign_Yellow / M_HTS_Sign_Black.
UV: one map; board face, lettering and border use the board rectangle (0..1) so a retro-reflective sheeting texture can be dropped on the board later.
Run inside Blender (MCP or the text editor):  exec(open(PATH).read()); build_all(spec_path, out_dir, preview_dir=None)
or headless:  blender -b --python make_road_signs.py -- <signs_spec.json> <out_dir> [--only NAME ...]"""
import bpy, bmesh, json, math, os, sys, time
from mathutils import Vector, geometry

POST_SINK = 1.6          # posts continue this far below the pivot (buried) so a sign can stand on a slope
BOARD_BOTTOM = 2.2       # board bottom edge above the pivot
POST_R = 0.057           # 114 mm pipe
TRI_BUDGET = 800
XSCALE = 0.90            # the lettering is set a little narrow
BOLD = 0.010             # outline offset as a fraction of the text size (font weight: semi-bold)
FACE_X = 0.125           # the board face plane (the board sits in front of the posts)
RAISE = 0.004            # lettering / border stand this far out of the face

FONT_DIR = bpy.utils.system_resource('DATAFILES', path='fonts')
FONT = None
SCN = None


# ================================================================================ scene + materials
def get_scene():
    global SCN
    SCN = bpy.data.scenes.get('HTS_Signs') or bpy.data.scenes.new('HTS_Signs')
    SCN.unit_settings.system = 'METRIC'; SCN.unit_settings.scale_length = 1.0
    return SCN


def get_font():
    global FONT
    if FONT is None:
        FONT = bpy.data.fonts.load(os.path.join(FONT_DIR, 'Inter.woff2'))
    return FONT


MAT_DEF = {
    'M_HTS_Sign_Green':  ((0.00, 0.145, 0.055), 0.0, 0.55),
    'M_HTS_Sign_White':  ((0.82, 0.82, 0.78), 0.0, 0.45),
    'M_HTS_Sign_Metal':  ((0.42, 0.43, 0.45), 0.85, 0.42),
    'M_HTS_Sign_Yellow': ((0.85, 0.60, 0.02), 0.0, 0.5),
    'M_HTS_Sign_Black':  ((0.02, 0.02, 0.02), 0.0, 0.6),
}


def get_mat(name):
    m = bpy.data.materials.get(name)
    if m is None:
        rgb, metal, rough = MAT_DEF[name]
        m = bpy.data.materials.new(name)
        m.use_nodes = True
        b = m.node_tree.nodes.get('Principled BSDF')
        b.inputs['Base Color'].default_value = (*rgb, 1.0)
        b.inputs['Metallic'].default_value = metal
        b.inputs['Roughness'].default_value = rough
        m.diffuse_color = (*rgb, 1.0)
    return m


# ================================================================================ text -> polygons
_text_cache = {}


def _boundary_loops(me):
    nxt = {}
    cnt = {}
    for p in me.polygons:
        vs = p.vertices
        for i in range(len(vs)):
            a, b = vs[i], vs[(i + 1) % len(vs)]
            cnt[(min(a, b), max(a, b))] = cnt.get((min(a, b), max(a, b)), 0) + 1
    for p in me.polygons:
        vs = p.vertices
        for i in range(len(vs)):
            a, b = vs[i], vs[(i + 1) % len(vs)]
            if cnt[(min(a, b), max(a, b))] == 1: nxt.setdefault(a, []).append(b)
    loops = []; used = set()
    for s in list(nxt):
        if s in used: continue
        loop = [s]; used.add(s); cur = s
        while True:
            c = [n for n in nxt.get(cur, []) if n not in used]
            if not c:
                break
            cur = c[0]; loop.append(cur); used.add(cur)
        if len(loop) >= 3: loops.append(loop)
    return loops


def _dp(pts, tol):
    if len(pts) < 3: return pts
    (x0, y0), (x1, y1) = pts[0], pts[-1]
    dx, dy = x1 - x0, y1 - y0
    L = math.hypot(dx, dy)
    best = -1.0; bi = 0
    for i in range(1, len(pts) - 1):
        x, y = pts[i]
        d = abs((x - x0) * dy - (y - y0) * dx) / L if L > 1e-12 else math.hypot(x - x0, y - y0)
        if d > best: best = d; bi = i
    if best <= tol: return [pts[0], pts[-1]]
    a = _dp(pts[:bi + 1], tol); b = _dp(pts[bi:], tol)
    return a[:-1] + b


def simplify_loop(pts, tol):
    n = len(pts)
    if n <= 4: return pts
    i1 = max(range(n), key=lambda i: (pts[i][0] - pts[0][0]) ** 2 + (pts[i][1] - pts[0][1]) ** 2)
    a = _dp(pts[:i1 + 1], tol); b = _dp(pts[i1:] + [pts[0]], tol)
    out = a[:-1] + b[:-1]
    return out if len(out) >= 3 else pts


def _area(L):
    return 0.5 * sum(L[i][0] * L[(i + 1) % len(L)][1] - L[(i + 1) % len(L)][0] * L[i][1] for i in range(len(L)))


def _inside(px, py, L):
    c = False
    n = len(L)
    j = n - 1
    for i in range(n):
        xi, yi = L[i]; xj, yj = L[j]
        if (yi > py) != (yj > py) and px < (xj - xi) * (py - yi) / (yj - yi) + xi: c = not c
        j = i
    return c


def group_loops(loops):
    """[[outer, hole, hole], [outer], ...]: counter-clockwise loops are outlines, clockwise loops are holes of the smallest outline containing them."""
    outers = [(i, L) for i, L in enumerate(loops) if _area(L) > 0]
    groups = {i: [L] for i, L in outers}
    extra = []
    for L in loops:
        if _area(L) > 0: continue
        px, py = L[0]
        c = [(abs(_area(O)), i) for i, O in outers if _inside(px, py, O)]
        if c: groups[min(c)[1]].append(L)
        else: extra.append([list(reversed(L))])
    return list(groups.values()) + extra


def text_loops(text, size, tol, res=4):
    """Contours of `text` (Inter, bold by outline offset) in the (u, v) plane, baseline v = 0, left origin u = 0, cap height = size * FONT_CAP, before XSCALE.
    Returns list of loops [(u, v)], simplified with tolerance tol (m)."""
    key = (text, round(size, 5), round(tol, 6))
    if key in _text_cache: return _text_cache[key]
    scn = get_scene()
    cu = bpy.data.curves.new('_t', 'FONT')
    cu.body = text; cu.font = get_font(); cu.size = size; cu.resolution_u = res; cu.offset = BOLD * size; cu.extrude = 0.0; cu.fill_mode = 'FRONT'
    cu.align_x = 'LEFT'
    ob = bpy.data.objects.new('_t', cu); scn.collection.objects.link(ob)
    me = bpy.data.meshes.new_from_object(ob)
    loops = []
    if len(me.vertices):
        co = [(v.co.x, v.co.y) for v in me.vertices]
        for L in _boundary_loops(me):
            pts = [co[i] for i in L]
            pts = simplify_loop(pts, tol)
            if abs(_area(pts)) > (tol * tol) * 0.5 and len(pts) >= 3: loops.append(pts)
    bpy.data.meshes.remove(me); bpy.data.objects.remove(ob, do_unlink=True); bpy.data.curves.remove(cu)
    _text_cache[key] = loops
    return loops


def loops_bounds(loops):
    xs = [p[0] for L in loops for p in L]; ys = [p[1] for L in loops for p in L]
    return (min(xs), max(xs), min(ys), max(ys)) if xs else (0, 0, 0, 0)


# ================================================================================ mesh builder
class MB:
    """One mesh, built with bmesh. Board plane = x; (u, v) = (y, z). Materials by slot name."""
    def __init__(self, name, slots):
        self.name = name; self.bm = bmesh.new(); self.uv = self.bm.loops.layers.uv.new('UVMap'); self.slots = list(slots)
        self.bw = 1.0; self.bh = 1.0; self.b0 = 0.0         # board rectangle (for the board UV)

    def mi(self, slot): return self.slots.index(slot)

    def v(self, x, y, z): return self.bm.verts.new((x, y, z))

    def face(self, vs, slot, uvs=None):
        try:
            f = self.bm.faces.new(vs)
        except ValueError:
            return None
        f.material_index = self.mi(slot)
        if uvs is None:
            uvs = [self.board_uv(v.co.y, v.co.z) for v in vs]
        for l, uv in zip(f.loops, uvs): l[self.uv].uv = uv
        return f

    def board_uv(self, y, z):
        return ((y / self.bw) + 0.5, (z - self.b0) / self.bh)

    # ---- flat polygons with holes, facing +X. Every outer contour is tessellated together with the holes inside it (scanfill mis-fills several islands at once)
    def poly(self, loops, x, slot):
        n = 0
        if not loops: return 0
        for group in group_loops(loops):
            polys = [[Vector((u, v, 0.0)) for (u, v) in L] for L in group]
            tris = geometry.tessellate_polygon(polys)
            flat = [p for L in group for p in L]
            for (a, b, c) in tris:
                pa, pb, pc = flat[a], flat[b], flat[c]
                cr = (pb[0] - pa[0]) * (pc[1] - pa[1]) - (pb[1] - pa[1]) * (pc[0] - pa[0])
                if abs(cr) < 1e-12: continue
                if cr < 0: b, c = c, b
                vs = [self.v(x, flat[i][0], flat[i][1]) for i in (a, b, c)]
                if self.face(vs, slot): n += 1
        return n

    def box(self, x0, x1, y0, y1, z0, z1, slot, uvscale=0.5):
        V = [[[self.v(x, y, z) for z in (z0, z1)] for y in (y0, y1)] for x in (x0, x1)]
        def q(a, b, c, d, uvs): self.face([a, b, c, d], slot, uvs)
        s = uvscale
        q(V[1][0][0], V[1][1][0], V[1][1][1], V[1][0][1], [(y0 * s, z0 * s), (y1 * s, z0 * s), (y1 * s, z1 * s), (y0 * s, z1 * s)])     # +X
        q(V[0][1][0], V[0][0][0], V[0][0][1], V[0][1][1], [(y1 * s, z0 * s), (y0 * s, z0 * s), (y0 * s, z1 * s), (y1 * s, z1 * s)])     # -X
        q(V[0][1][0], V[0][1][1], V[1][1][1], V[1][1][0], [(x0 * s, z0 * s), (x0 * s, z1 * s), (x1 * s, z1 * s), (x1 * s, z0 * s)])     # +Y
        q(V[0][0][0], V[1][0][0], V[1][0][1], V[0][0][1], [(x0 * s, z0 * s), (x1 * s, z0 * s), (x1 * s, z1 * s), (x0 * s, z1 * s)])     # -Y
        q(V[0][0][1], V[1][0][1], V[1][1][1], V[0][1][1], [(x0 * s, y0 * s), (x1 * s, y0 * s), (x1 * s, y1 * s), (x0 * s, y1 * s)])     # +Z
        q(V[0][0][0], V[0][1][0], V[1][1][0], V[1][0][0], [(x0 * s, y0 * s), (x0 * s, y1 * s), (x1 * s, y1 * s), (x1 * s, y0 * s)])     # -Z

    def pipe(self, y, x, z0, z1, r, segs, slot):
        ring0 = []; ring1 = []
        for k in range(segs):
            a = 2 * math.pi * k / segs
            ring0.append(self.v(x + r * math.cos(a), y + r * math.sin(a), z0)); ring1.append(self.v(x + r * math.cos(a), y + r * math.sin(a), z1))
        for k in range(segs):
            k2 = (k + 1) % segs
            self.face([ring0[k], ring0[k2], ring1[k2], ring1[k]], slot, [(k / segs, z0 * 0.3), ((k + 1) / segs, z0 * 0.3), ((k + 1) / segs, z1 * 0.3), (k / segs, z1 * 0.3)])
        top = self.bm.verts.new((x, y, z1 + 0.012))
        for k in range(segs):
            k2 = (k + 1) % segs
            self.face([ring1[k], ring1[k2], top], slot, [(0.5, 0.5)] * 3)

    def finish(self):
        me = bpy.data.meshes.new(self.name)
        self.bm.to_mesh(me); self.bm.free()
        for s in self.slots: me.materials.append(get_mat(s))
        me.update()
        return me


def rrect(w, h, r, segs=3, cu=0.0, cv=0.0):
    """Rounded rectangle outline (u, v), counter-clockwise seen from +X, centred at (cu, cv)."""
    pts = []
    for (sx, sy, a0) in ((1, 1, 0), (-1, 1, 90), (-1, -1, 180), (1, -1, 270)):
        cx = cu + sx * (w / 2 - r); cy = cv + sy * (h / 2 - r)
        for k in range(segs + 1):
            a = math.radians(a0 + 90.0 * k / segs)
            pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return pts


def arrow_loop(kind, size, cu, cv):
    """Direction arrow polygon (u, v) centred at (cu, cv): U up, L left, R right, UL / UR diagonals."""
    s = size
    base = [(-0.13, -0.5), (0.13, -0.5), (0.13, 0.08), (0.36, 0.08), (0.0, 0.5), (-0.36, 0.08), (-0.13, 0.08)]      # pointing +v
    ang = {'U': 0.0, 'UL': 45.0, 'UR': -45.0, 'L': 90.0, 'R': -90.0}[kind]
    c, sn = math.cos(math.radians(ang)), math.sin(math.radians(ang))
    out = []
    for (u, v) in base:
        out.append((cu + s * (u * c - v * sn), cv + s * (u * sn + v * c)))
    return out


# ================================================================================ the boards
def build_board_frame(mb, w, h, z0, slots_face='M_HTS_Sign_Green', slots_ink='M_HTS_Sign_White', corner=0.10, border=(0.05, 0.095)):
    """Slab (face green, edge + back metal) + border ring. Board spans u in [-w/2, w/2], v in [z0, z0 + h]."""
    mb.bw = w; mb.bh = h; mb.b0 = z0
    cz = z0 + h / 2
    outer = rrect(w, h, corner, 2, 0.0, cz)
    x_back = FACE_X - 0.04
    fb = [mb.v(x_back, p[0], p[1]) for p in outer]
    ff = [mb.v(FACE_X, p[0], p[1]) for p in outer]
    mb.face(ff, slots_face)                                              # front (fan as one n-gon, triangulated later by the exporter)
    mb.face(list(reversed(fb)), 'M_HTS_Sign_Metal')                      # back
    n = len(outer)
    fs0 = [mb.v(FACE_X, p[0], p[1]) for p in outer]; fs1 = [mb.v(x_back, p[0], p[1]) for p in outer]
    for k in range(n):
        k2 = (k + 1) % n
        mb.face([fs0[k], fs1[k], fs1[k2], fs0[k2]], 'M_HTS_Sign_Metal', [(0, 0)] * 4)
    # border ring (white), raised
    o1 = rrect(w - 2 * border[0], h - 2 * border[0], corner - 0.02, 2, 0.0, cz)
    o2 = rrect(w - 2 * border[1], h - 2 * border[1], corner - 0.045, 2, 0.0, cz)
    r1 = [mb.v(FACE_X + RAISE, p[0], p[1]) for p in o1]; r2 = [mb.v(FACE_X + RAISE, p[0], p[1]) for p in o2]
    for k in range(len(o1)):
        k2 = (k + 1) % len(o1)
        mb.face([r1[k], r1[k2], r2[k2], r2[k]], slots_ink)


def build_posts(mb, w, h, z0, posts=2, inset=0.55, pipe_r=POST_R):
    ztop = z0 + h + 0.02
    ys = [-(w / 2 - inset), (w / 2 - inset)] if posts == 2 else [0.0]
    for y in ys:
        mb.pipe(y, 0.0, -POST_SINK, ztop, pipe_r, 6, 'M_HTS_Sign_Metal')
    if posts == 2:
        y0, y1 = ys[0] - 0.1, ys[1] + 0.1
        for zz in (z0 + 0.32, z0 + h - 0.38):                            # two horizontal rails behind the board
            mb.box(pipe_r - 0.012, FACE_X - 0.04, y0, y1, zz - 0.035, zz + 0.035, 'M_HTS_Sign_Metal')
    else:
        for zz in (z0 + 0.12, z0 + h - 0.12):
            mb.box(pipe_r - 0.012, FACE_X - 0.04, -0.12, 0.12, zz - 0.03, zz + 0.03, 'M_HTS_Sign_Metal')


def place_text(mb, text, cap, scale, u_anchor, v_base, align, tol_rel, slot='M_HTS_Sign_White', maxw=None):
    """Lettering as flat polygons raised RAISE out of the face. align: 'l' (ink starts at u_anchor), 'r' (ink ends there), 'c' (centred). Returns (ink_w)."""
    size = cap / 0.50871 * scale
    loops = text_loops(text, size, tol_rel * cap)
    b = loops_bounds(loops)
    xs = XSCALE
    wid = (b[1] - b[0]) * xs
    if maxw is not None and wid > maxw:
        xs *= maxw / wid; wid = maxw
    if align == 'l': u0 = u_anchor
    elif align == 'r': u0 = u_anchor - wid
    else: u0 = u_anchor - wid / 2
    out = [[(u0 + (p[0] - b[0]) * xs, v_base + p[1]) for p in L] for L in loops]
    return mb.poly(out, FACE_X + RAISE, slot), wid


def build_dir(spec, tol_rel):
    w, h, cap = spec['w'], spec['h'], spec['cap']
    mb = MB(spec['name'], ['M_HTS_Sign_Green', 'M_HTS_Sign_White', 'M_HTS_Sign_Metal'])
    z0 = BOARD_BOTTOM
    build_board_frame(mb, w, h, z0)
    build_posts(mb, w, h, z0)
    dests = spec['dests']; n = len(dests)
    pitch = 0.62 if n > 1 else 0.0
    mid = z0 + h / 2
    for k, d in enumerate(dests):
        vc = z0 + h - 0.20 - pitch * (k + 0.5) if n > 1 else mid
        base = vc - cap / 2
        ua = -w / 2 + 0.22 + 0.29
        mb.poly([arrow_loop(d['arrow'], 0.42, ua, vc)], FACE_X + RAISE, 'M_HTS_Sign_White')
        # km (small) right, the number to its left, the name on the left
        kmw = place_text(mb, 'km', cap, 0.62, w / 2 - 0.22, base, 'r', tol_rel)[1]
        numw = place_text(mb, str(d['km']), cap, 1.0, w / 2 - 0.22 - kmw - 0.07, base, 'r', tol_rel)[1]
        left = -w / 2 + 0.22 + 0.58
        avail = (w / 2 - 0.22 - kmw - 0.07 - numw - 0.30) - left
        place_text(mb, d['name'], cap, 1.0, left, base, 'l', tol_rel, maxw=avail)
    return mb


def build_town(spec, tol_rel):
    w, h, cap = spec['w'], spec['h'], spec['cap']
    mb = MB(spec['name'], ['M_HTS_Sign_Green', 'M_HTS_Sign_White', 'M_HTS_Sign_Metal'])
    z0 = BOARD_BOTTOM
    build_board_frame(mb, w, h, z0)
    build_posts(mb, w, h, z0)
    name = spec['lines'][0]; alt = spec['lines'][1] if len(spec['lines']) > 1 else None
    if alt:
        place_text(mb, name, cap, 1.0, 0.0, z0 + h - 0.20 - cap - 0.06, 'c', tol_rel, maxw=w - 0.6)
        place_text(mb, alt, 0.12, 1.0, 0.0, z0 + 0.19, 'c', tol_rel)
    else:
        place_text(mb, name, cap, 1.0, 0.0, z0 + h / 2 - cap / 2, 'c', tol_rel, maxw=w - 0.6)
    return mb


SHIELD = [(0.5, 1.0), (-0.5, 1.0), (-0.5, 0.52), (-0.47, 0.34), (-0.38, 0.19), (-0.22, 0.075), (0.0, 0.0), (0.22, 0.075), (0.38, 0.19), (0.47, 0.34), (0.5, 0.52)]


def build_route(spec, tol_rel):
    w, h, cap = spec['w'], spec['h'], spec['cap']
    fam, num = spec['ref'].split(' ', 1)
    if fam == 'NH':
        slots = ['M_HTS_Sign_Yellow', 'M_HTS_Sign_Black', 'M_HTS_Sign_Metal']
    else:
        slots = ['M_HTS_Sign_Green', 'M_HTS_Sign_White', 'M_HTS_Sign_Metal']
    mb = MB(spec['name'], slots)
    z0 = 2.0
    mb.bw = w; mb.bh = h; mb.b0 = z0
    ox = FACE_X - 0.04
    def pts(scale, cu, cv): return [(cu + (p[0]) * w * scale, cv + (p[1] - 0.5) * h * scale) for p in SHIELD]
    outer = pts(1.0, 0.0, z0 + h / 2)
    ring_o = pts(0.90, 0.0, z0 + h / 2); ring_i = pts(0.84, 0.0, z0 + h / 2)
    # slab: front face coloured, edge + back metal
    ff = [mb.v(FACE_X, p[0], p[1]) for p in outer]; fb = [mb.v(ox, p[0], p[1]) for p in outer]
    mb.face(ff, slots[0]); mb.face(list(reversed(fb)), slots[2])
    s0 = [mb.v(FACE_X, p[0], p[1]) for p in outer]; s1 = [mb.v(ox, p[0], p[1]) for p in outer]
    for k in range(len(outer)):
        k2 = (k + 1) % len(outer)
        mb.face([s0[k], s1[k], s1[k2], s0[k2]], slots[2], [(0, 0)] * 4)
    r1 = [mb.v(FACE_X + RAISE, p[0], p[1]) for p in ring_o]; r2 = [mb.v(FACE_X + RAISE, p[0], p[1]) for p in ring_i]
    for k in range(len(ring_o)):
        k2 = (k + 1) % len(ring_o)
        mb.face([r1[k], r1[k2], r2[k2], r2[k]], slots[1])
    # one post
    mb.pipe(0.0, 0.0, -POST_SINK, z0 + h * 0.80, 0.038, 8, 'M_HTS_Sign_Metal')
    mb.box(0.026, ox, -0.09, 0.09, z0 + h * 0.62 - 0.03, z0 + h * 0.62 + 0.03, 'M_HTS_Sign_Metal')
    # lettering: family small on top, number below
    place_text(mb, fam, 0.115, 1.0, 0.0, z0 + h * 0.66, 'c', tol_rel, slot=slots[1])
    place_text(mb, num, cap, 1.0, 0.0, z0 + h * 0.34, 'c', tol_rel, slot=slots[1], maxw=w * 0.72)
    return mb


BUILD = {'dir': build_dir, 'town': build_town, 'route': build_route}


# ================================================================================ build + export
def tri_count(me):
    me.calc_loop_triangles()
    return len(me.loop_triangles)


TOL_LADDER = (0.010, 0.0125, 0.0155, 0.0185, 0.022, 0.026, 0.030, 0.034)    # outline tolerance as a fraction of the cap height (cap 0.27 m -> 2.7 ... 9 mm); the first that fits TRI_BUDGET is used


def clear_signs():
    """Removes every sign mesh left in the work scene (the preview set - ground, road, sun, camera - stays)."""
    scn = get_scene()
    for o in list(scn.objects):
        if o.name.startswith('SM_HTS_') or o.name.startswith('_t') or o.name.startswith('t_'):
            me = o.data
            bpy.data.objects.remove(o, do_unlink=True)
            if me is not None and getattr(me, 'users', 1) == 0 and isinstance(me, bpy.types.Mesh): bpy.data.meshes.remove(me)


def make_object(spec):
    """Builds the sign mesh object (linked into scene HTS_Signs). Coarsens the lettering outline step by step until the triangle budget fits.
    Returns (obj, info)."""
    scn = get_scene()
    old = bpy.data.objects.get(spec['name'])
    if old is not None: remove_object(old)
    for tol in TOL_LADDER:
        mb = BUILD[spec['type']](spec, tol)
        me = mb.finish()
        tris = tri_count(me)
        if tris <= TRI_BUDGET or tol == TOL_LADDER[-1]:
            break
        bpy.data.meshes.remove(me)
    ob = bpy.data.objects.new(spec['name'], me)
    scn.collection.objects.link(ob)
    xs = [v.co.x for v in me.vertices]; ys = [v.co.y for v in me.vertices]; zs = [v.co.z for v in me.vertices]
    info = dict(name=spec['name'], tris=tris, verts=len(me.vertices), tol=round(tol, 4), bbox=[round(min(xs), 3), round(max(xs), 3), round(min(ys), 3), round(max(ys), 3), round(min(zs), 3), round(max(zs), 3)],
                materials=[m.name for m in me.materials])
    return ob, info


def export_fbx(ob, path):
    scn = get_scene(); vl = scn.view_layers[0]
    for o in scn.objects: o.select_set(False, view_layer=vl)
    ob.select_set(True, view_layer=vl); vl.objects.active = ob
    with bpy.context.temp_override(scene=scn, view_layer=vl, active_object=ob, selected_objects=[ob], selected_editable_objects=[ob]):
        bpy.ops.export_scene.fbx(filepath=path, use_selection=True, apply_scale_options='FBX_SCALE_ALL', axis_forward='-Y', axis_up='Z', mesh_smooth_type='FACE')


def remove_object(ob):
    me = ob.data
    bpy.data.objects.remove(ob, do_unlink=True)
    if me.users == 0: bpy.data.meshes.remove(me)


def build_all(spec_path, out_dir, only=None, preview=None, limit=None):
    """Builds every sign of the spec and exports <out_dir>/<name>.fbx. preview(ob, spec) is called before the object is removed."""
    specs = json.load(open(spec_path))
    os.makedirs(out_dir, exist_ok=True)
    clear_signs()
    infos = []
    t0 = time.time()
    for i, spec in enumerate(specs):
        if only and spec['name'] not in only: continue
        if limit and len(infos) >= limit: break
        ob, info = make_object(spec)
        export_fbx(ob, os.path.join(out_dir, spec['name'] + '.fbx'))
        info['type'] = spec['type']; info['w'] = spec['w']; info['h'] = spec['h']
        infos.append(info)
        if preview: preview(ob, spec)
        remove_object(ob)
    json.dump(infos, open(os.path.join(out_dir, '_manifest.json'), 'w'), indent=0)
    tot = sum(i['tris'] for i in infos)
    over = [i for i in infos if i['tris'] > TRI_BUDGET]
    print('exported %d signs (%.0f s), triangles min/mean/max %d / %.0f / %d, over budget: %d' % (len(infos), time.time() - t0, min(i['tris'] for i in infos), tot / max(1, len(infos)), max(i['tris'] for i in infos), len(over)))
    return infos


if __name__ == '__main__' and '--' in sys.argv:
    a = sys.argv[sys.argv.index('--') + 1:]
    only = a[a.index('--only') + 1:] if '--only' in a else None
    build_all(a[0], a[1], only=only)
