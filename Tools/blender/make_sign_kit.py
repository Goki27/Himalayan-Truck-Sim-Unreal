"""HtsRoads sign KIT (Blender). Parametric, region independent: every board of the game is assembled from these few meshes by instancing, nothing is modelled per sign.
Run inside Blender (MCP or text editor):  exec(open(PATH).read());  build_kit(OUT_DIR)            # frames, plates, shields, glyphs, arrows -> FBX + kit_manifest.json
                                           build_words(WORDS_JSON, OUT_DIR)                     # Hindi (Devanagari) word meshes from shaped outlines (Tools/blender/hindi_outlines.ps1)
                                           assemble_sign(record, kit)                           # tests: builds one sign of a manifest record from linked duplicates

MESHES (all FBX, same export call as the other props: 1 unit = 1 m, Z up, axis_forward -Y, FBX_SCALE_ALL; the FACE of every part is +X, text runs along +Y seen from +X):
  SM_HTS_SignKit_Frame_W<w*10>_H<h*100>   (h 1.05 / 1.30 / 1.45 / 1.90 / 2.70)  board + two posts + two rails, pivot = foot of the posts on the ground, board bottom edge 2.2 m up. Slots: Green (face), White (border ring), Metal.
  SM_HTS_SignKit_Plate_W<w*10>_H<h*100>   the same board alone (for gantries), pivot = centre of the bottom edge. Same slots.
  SM_HTS_SignKit_Shield_<NH|SH>_W<w*100>  route shield on one post (NH Yellow / Black, SH Green / White, Metal), pivot = foot of the post
  SM_HTS_SignGlyph_<UC_A|LC_a|D_0|P_period>   one letter at cap height 1 m (already set narrow and bold), flat polygons in the plane x = 0, origin = baseline-left of its advance box. Slot White.
  SM_HTS_SignGlyphK_...                    black variants of N H 0-9 A-Z (NH shield lettering). Slot Black.
  SM_HTS_SignArrow_<U|UL|UR|L|R>           arrow of height 1 m, origin = its centre. Slot White.
  SM_HTS_SignWord_<script>_<key>           a whole word (Hindi), em 1 m, origin = baseline-left, flat polygons in x = 0. Slot White.
A sign = one Frame (or Plate) + instances of glyph / arrow / word meshes: offset x = face_x + raise (0.129 m) in front of the pivot, u along +Y (board right), v up, uniform scale = cap height.
kit_manifest.json lists every mesh with its size / advance widths and the layout numbers: the manifest generator (Tools/roads/gen_sign_manifest.py) reads only that file."""
import bpy, bmesh, contextlib, io, json, math, os, sys, time
from mathutils import Vector, geometry

FACE_X = 0.125           # board face plane, in front of the post axis
RAISE = 0.004            # lettering stands this far out of the face (instance offset)
XSCALE = 0.90            # lettering is set a little narrow
BOLD = 0.010             # outline offset as a fraction of the text size (semi-bold)
FONT_CAP = 0.50871       # Inter: cap height at Blender text size 1 (measured)
POST_R = 0.057
POST_INSET = 0.55
POST_SINK = 1.6
BOARD_BOTTOM = 2.2
SHIELD_BOTTOM = 2.0
GLYPH_TOL = 0.016        # outline tolerance as a fraction of the cap height (cap 0.27 m -> 4.3 mm)
WORD_TOL = 0.006         # Hindi words: outline tolerance as a fraction of the em (em 0.28 m -> 1.7 mm)
WIDTHS = [2.4, 2.8, 3.2, 3.6, 4.0, 4.4, 4.8]
HEIGHTS = [1.05, 1.30, 1.45, 1.90, 2.70]        # v2 2026-10-21: the big direction boards 15 % smaller (was 1.05 / 1.45 / 1.65 / 2.30 / 3.25)
SHIELD_W = [0.66, 0.78, 0.90]
UC = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ'; LC = 'abcdefghijklmnopqrstuvwxyz'; DG = '0123456789'
PUNCT = {'.': 'period', '-': 'hyphen', "'": 'apos', '/': 'slash', '(': 'lparen', ')': 'rparen', '&': 'amp', ',': 'comma'}
BLACK_CHARS = 'NH' + DG + UC           # letters needed in black (NH shield: "NH 109K")

FONT_DIR = bpy.utils.system_resource('DATAFILES', path='fonts')
FONT = None
KIT_SCN = None


def kit_scene():
    global KIT_SCN
    KIT_SCN = bpy.data.scenes.get('HTS_Kit') or bpy.data.scenes.new('HTS_Kit')
    return KIT_SCN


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


# ================================================================================ outlines
def _boundary_loops(me):
    nxt = {}; cnt = {}
    for p in me.polygons:
        vs = p.vertices
        for i in range(len(vs)):
            a, b = vs[i], vs[(i + 1) % len(vs)]
            k = (min(a, b), max(a, b)); cnt[k] = cnt.get(k, 0) + 1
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
            if not c: break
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
    c = False; n = len(L); j = n - 1
    for i in range(n):
        xi, yi = L[i]; xj, yj = L[j]
        if (yi > py) != (yj > py) and px < (xj - xi) * (py - yi) / (yj - yi) + xi: c = not c
        j = i
    return c


def group_loops(loops):
    """[[outer, hole, ...], ...]: counter-clockwise loops are outlines, clockwise loops are holes of the smallest outline containing them."""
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


_text_cache = {}


def char_loops(text, size, tol, res=4):
    """Contours of a short text in the (u, v) plane (baseline v = 0, left origin u = 0; Inter, bold by outline offset; NOT narrowed)."""
    key = (text, round(size, 5), round(tol, 6))
    if key in _text_cache: return _text_cache[key]
    scn = kit_scene()
    cu = bpy.data.curves.new('_t', 'FONT')
    cu.body = text; cu.font = get_font(); cu.size = size; cu.resolution_u = res; cu.offset = BOLD * size; cu.extrude = 0.0; cu.fill_mode = 'FRONT'; cu.align_x = 'LEFT'
    ob = bpy.data.objects.new('_t', cu); scn.collection.objects.link(ob)
    me = bpy.data.meshes.new_from_object(ob)
    loops = []
    if len(me.vertices):
        co = [(v.co.x, v.co.y) for v in me.vertices]
        for L in _boundary_loops(me):
            pts = simplify_loop([co[i] for i in L], tol)
            if abs(_area(pts)) > (tol * tol) * 0.5 and len(pts) >= 3: loops.append(pts)
    bpy.data.meshes.remove(me); bpy.data.objects.remove(ob, do_unlink=True); bpy.data.curves.remove(cu)
    _text_cache[key] = loops
    return loops


def measure_advances(chars):
    """Advance width of every character at Blender text size 1 (no kerning in the text engine): width('c' x 11) - width('c'), spaces by a bracket."""
    scn = kit_scene()
    cu = bpy.data.curves.new('_m', 'FONT'); cu.font = get_font(); cu.size = 1.0; cu.resolution_u = 1; cu.offset = 0.0; cu.extrude = 0.0; cu.fill_mode = 'FRONT'
    ob = bpy.data.objects.new('_m', cu); scn.collection.objects.link(ob)
    def xmax(body):
        cu.body = body
        me = bpy.data.meshes.new_from_object(ob)
        v = max((p.co.x for p in me.vertices), default=0.0)
        bpy.data.meshes.remove(me)
        return v
    adv = {}
    for c in chars:
        adv[c] = (xmax(c * 11) - xmax(c)) / 10.0
    adv[' '] = (xmax('x' + ' ' * 10 + 'x') - xmax('xx')) / 10.0
    bpy.data.objects.remove(ob, do_unlink=True); bpy.data.curves.remove(cu)
    return adv


# ================================================================================ mesh builder
class MB:
    def __init__(self, name, slots):
        self.name = name; self.bm = bmesh.new(); self.uv = self.bm.loops.layers.uv.new('UVMap'); self.slots = list(slots)
        self.bw = 1.0; self.bh = 1.0; self.b0 = 0.0

    def mi(self, slot): return self.slots.index(slot)

    def v(self, x, y, z): return self.bm.verts.new((x, y, z))

    def face(self, vs, slot, uvs=None):
        try:
            f = self.bm.faces.new(vs)
        except ValueError:
            return None
        f.material_index = self.mi(slot)
        if uvs is None: uvs = [self.board_uv(v.co.y, v.co.z) for v in vs]
        for l, uv in zip(f.loops, uvs): l[self.uv].uv = uv
        return f

    def board_uv(self, y, z): return ((y / self.bw) + 0.5, (z - self.b0) / self.bh)

    def poly(self, loops, x, slot):
        n = 0
        for group in group_loops(loops):
            polys = [[Vector((u, v, 0.0)) for (u, v) in L] for L in group]
            tris = geometry.tessellate_polygon(polys)
            flat = [p for L in group for p in L]
            for (a, b, c) in tris:
                pa, pb, pc = flat[a], flat[b], flat[c]
                cr = (pb[0] - pa[0]) * (pc[1] - pa[1]) - (pb[1] - pa[1]) * (pc[0] - pa[0])
                if abs(cr) < 1e-14: continue
                if cr < 0: b, c = c, b
                vs = [self.v(x, flat[i][0], flat[i][1]) for i in (a, b, c)]
                if self.face(vs, slot): n += 1
        return n

    def box(self, x0, x1, y0, y1, z0, z1, slot, uvscale=0.5):
        V = [[[self.v(x, y, z) for z in (z0, z1)] for y in (y0, y1)] for x in (x0, x1)]
        s = uvscale
        def q(a, b, c, d, uvs): self.face([a, b, c, d], slot, uvs)
        q(V[1][0][0], V[1][1][0], V[1][1][1], V[1][0][1], [(y0 * s, z0 * s), (y1 * s, z0 * s), (y1 * s, z1 * s), (y0 * s, z1 * s)])
        q(V[0][1][0], V[0][0][0], V[0][0][1], V[0][1][1], [(y1 * s, z0 * s), (y0 * s, z0 * s), (y0 * s, z1 * s), (y1 * s, z1 * s)])
        q(V[0][1][0], V[0][1][1], V[1][1][1], V[1][1][0], [(x0 * s, z0 * s), (x0 * s, z1 * s), (x1 * s, z1 * s), (x1 * s, z0 * s)])
        q(V[0][0][0], V[1][0][0], V[1][0][1], V[0][0][1], [(x0 * s, z0 * s), (x1 * s, z0 * s), (x1 * s, z1 * s), (x0 * s, z1 * s)])
        q(V[0][0][1], V[1][0][1], V[1][1][1], V[0][1][1], [(x0 * s, y0 * s), (x1 * s, y0 * s), (x1 * s, y1 * s), (x0 * s, y1 * s)])
        q(V[0][0][0], V[0][1][0], V[1][1][0], V[1][0][0], [(x0 * s, y0 * s), (x0 * s, y1 * s), (x1 * s, y1 * s), (x1 * s, y0 * s)])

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

    def finish(self, materials):
        old = bpy.data.meshes.get(self.name)                 # a rebuild replaces the mesh of that name (no .001 copies, no wrong file names)
        if old is not None: bpy.data.meshes.remove(old)
        me = bpy.data.meshes.new(self.name)
        self.bm.to_mesh(me); self.bm.free()
        for m in materials: me.materials.append(m)
        me.update()
        me.use_fake_user = True
        return me


def rrect(w, h, r, segs=3, cu=0.0, cv=0.0):
    pts = []
    for (sx, sy, a0) in ((1, 1, 0), (-1, 1, 90), (-1, -1, 180), (1, -1, 270)):
        cx = cu + sx * (w / 2 - r); cy = cv + sy * (h / 2 - r)
        for k in range(segs + 1):
            a = math.radians(a0 + 90.0 * k / segs)
            pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return pts


ARROW_BASE = [(-0.13, -0.5), (0.13, -0.5), (0.13, 0.08), (0.36, 0.08), (0.0, 0.5), (-0.36, 0.08), (-0.13, 0.08)]      # pointing +v, height 1
ARROW_ANGLE = {'U': 0.0, 'UL': 45.0, 'UR': -45.0, 'L': 90.0, 'R': -90.0}


def arrow_loop(kind):
    c, s = math.cos(math.radians(ARROW_ANGLE[kind])), math.sin(math.radians(ARROW_ANGLE[kind]))
    return [(u * c - v * s, u * s + v * c) for (u, v) in ARROW_BASE]


SHIELD = [(0.5, 1.0), (-0.5, 1.0), (-0.5, 0.52), (-0.47, 0.34), (-0.38, 0.19), (-0.22, 0.075), (0.0, 0.0), (0.22, 0.075), (0.38, 0.19), (0.47, 0.34), (0.5, 0.52)]


def shield_pts(w, h, scale, cu, cv):
    return [(cu + p[0] * w * scale, cv + (p[1] - 0.5) * h * scale) for p in SHIELD]


def ring_faces(mb, outer, inner, slot, x):
    r1 = [mb.v(x, p[0], p[1]) for p in outer]; r2 = [mb.v(x, p[0], p[1]) for p in inner]
    for k in range(len(outer)):
        k2 = (k + 1) % len(outer)
        mb.face([r1[k], r1[k2], r2[k2], r2[k]], slot)


# ================================================================================ kit parts
def add_plate(mb, w, h, z0, slot_face='M_HTS_Sign_Green', slot_ink='M_HTS_Sign_White', corner=0.10, border=(0.05, 0.095)):
    mb.bw = w; mb.bh = h; mb.b0 = z0
    cz = z0 + h / 2
    outer = rrect(w, h, corner, 2, 0.0, cz)
    x_back = FACE_X - 0.04
    fb = [mb.v(x_back, p[0], p[1]) for p in outer]; ff = [mb.v(FACE_X, p[0], p[1]) for p in outer]
    mb.face(ff, slot_face); mb.face(list(reversed(fb)), 'M_HTS_Sign_Metal')
    n = len(outer)
    fs0 = [mb.v(FACE_X, p[0], p[1]) for p in outer]; fs1 = [mb.v(x_back, p[0], p[1]) for p in outer]
    for k in range(n):
        k2 = (k + 1) % n
        mb.face([fs0[k], fs1[k], fs1[k2], fs0[k2]], 'M_HTS_Sign_Metal', [(0, 0)] * 4)
    o1 = rrect(w - 2 * border[0], h - 2 * border[0], corner - 0.02, 2, 0.0, cz)
    o2 = rrect(w - 2 * border[1], h - 2 * border[1], corner - 0.045, 2, 0.0, cz)
    ring_faces(mb, o1, o2, slot_ink, FACE_X + RAISE)


def add_posts(mb, w, h, z0):
    ztop = z0 + h + 0.02
    ys = [-(w / 2 - POST_INSET), (w / 2 - POST_INSET)]
    for y in ys: mb.pipe(y, 0.0, -POST_SINK, ztop, POST_R, 6, 'M_HTS_Sign_Metal')
    y0, y1 = ys[0] - 0.1, ys[1] + 0.1
    for zz in (z0 + 0.32, z0 + h - 0.38):
        mb.box(POST_R - 0.012, FACE_X - 0.04, y0, y1, zz - 0.035, zz + 0.035, 'M_HTS_Sign_Metal')


def tri_count(me):
    me.calc_loop_triangles()
    return len(me.loop_triangles)


SLOTS3 = ['M_HTS_Sign_Green', 'M_HTS_Sign_White', 'M_HTS_Sign_Metal']


def mesh_frame(w, h):
    name = 'SM_HTS_SignKit_Frame_W%d_H%d' % (round(w * 10), round(h * 100))
    mb = MB(name, SLOTS3); add_plate(mb, w, h, BOARD_BOTTOM); add_posts(mb, w, h, BOARD_BOTTOM)
    return mb.finish([get_mat(s) for s in SLOTS3])


def mesh_plate(w, h):
    name = 'SM_HTS_SignKit_Plate_W%d_H%d' % (round(w * 10), round(h * 100))
    mb = MB(name, SLOTS3); add_plate(mb, w, h, 0.0)
    return mb.finish([get_mat(s) for s in SLOTS3])


def mesh_shield(family, w):
    h = round(w * 1.18, 3)
    slots = ['M_HTS_Sign_Yellow', 'M_HTS_Sign_Black', 'M_HTS_Sign_Metal'] if family == 'NH' else SLOTS3
    name = 'SM_HTS_SignKit_Shield_%s_W%d' % (family, round(w * 100))
    mb = MB(name, slots)
    z0 = SHIELD_BOTTOM
    mb.bw = w; mb.bh = h; mb.b0 = z0
    ox = FACE_X - 0.04
    outer = shield_pts(w, h, 1.0, 0.0, z0 + h / 2)
    ff = [mb.v(FACE_X, p[0], p[1]) for p in outer]; fb = [mb.v(ox, p[0], p[1]) for p in outer]
    mb.face(ff, slots[0]); mb.face(list(reversed(fb)), slots[2])
    s0 = [mb.v(FACE_X, p[0], p[1]) for p in outer]; s1 = [mb.v(ox, p[0], p[1]) for p in outer]
    for k in range(len(outer)):
        k2 = (k + 1) % len(outer)
        mb.face([s0[k], s1[k], s1[k2], s0[k2]], slots[2], [(0, 0)] * 4)
    ring_faces(mb, shield_pts(w, h, 0.90, 0.0, z0 + h / 2), shield_pts(w, h, 0.84, 0.0, z0 + h / 2), slots[1], FACE_X + RAISE)
    mb.pipe(0.0, 0.0, -POST_SINK, z0 + h * 0.80, 0.038, 6, slots[2])
    mb.box(0.026, ox, -0.09, 0.09, z0 + h * 0.62 - 0.03, z0 + h * 0.62 + 0.03, slots[2])
    return mb.finish([get_mat(s) for s in slots]), h


def glyph_name(ch, black=False):
    base = 'SM_HTS_SignGlyphK_' if black else 'SM_HTS_SignGlyph_'
    if ch in UC: return base + 'UC_' + ch
    if ch in LC: return base + 'LC_' + ch
    if ch in DG: return base + 'D_' + ch
    return base + 'P_' + PUNCT[ch]


def mesh_glyph(ch, black=False):
    """One letter at cap height 1 m, narrowed by XSCALE, flat in the plane x = 0, origin at the baseline-left of its advance box."""
    size = 1.0 / FONT_CAP
    loops = char_loops(ch, size, GLYPH_TOL)
    loops = [[(p[0] * XSCALE, p[1]) for p in L] for L in loops]
    slot = 'M_HTS_Sign_Black' if black else 'M_HTS_Sign_White'
    mb = MB(glyph_name(ch, black), [slot])
    mb.poly(loops, 0.0, slot)
    return mb.finish([get_mat(slot)])


def mesh_arrow(kind):
    mb = MB('SM_HTS_SignArrow_' + kind, ['M_HTS_Sign_White'])
    mb.poly([arrow_loop(kind)], 0.0, 'M_HTS_Sign_White')
    return mb.finish([get_mat('M_HTS_Sign_White')])


def export_mesh(me, path):
    scn = kit_scene(); vl = scn.view_layers[0]
    ob = bpy.data.objects.new(me.name, me); scn.collection.objects.link(ob)
    for o in scn.objects: o.select_set(False, view_layer=vl)
    ob.select_set(True, view_layer=vl); vl.objects.active = ob
    with contextlib.redirect_stdout(io.StringIO()), bpy.context.temp_override(scene=scn, view_layer=vl, active_object=ob, selected_objects=[ob], selected_editable_objects=[ob]):
        bpy.ops.export_scene.fbx(filepath=path, use_selection=True, apply_scale_options='FBX_SCALE_ALL', axis_forward='-Y', axis_up='Z', mesh_smooth_type='FACE', path_mode='STRIP')
    bpy.data.objects.remove(ob, do_unlink=True)


def build_kit(out_dir, export=True, skip_existing=True):
    """Builds every kit mesh (kept in the session with a fake user) and exports <out_dir>/<name>.fbx + kit_manifest.json (skip_existing: a FBX that is already there is not written again)."""
    t0 = time.time()
    os.makedirs(out_dir, exist_ok=True)
    kit = dict(version=1, units='m', face_x=FACE_X, raise_=RAISE, xscale=XSCALE, bold=BOLD, cap_ref_size=FONT_CAP, post_inset=POST_INSET, post_sink=POST_SINK,
               board_bottom=BOARD_BOTTOM, shield_bottom=SHIELD_BOTTOM, frames=[], plates=[], shields=[], glyphs={}, arrows={}, words={})
    meshes = []
    for w in WIDTHS:
        for h in HEIGHTS:
            me = mesh_frame(w, h); meshes.append(me)
            kit['frames'].append(dict(mesh=me.name, w=w, h=h, bottom=BOARD_BOTTOM, tris=tri_count(me)))
            me = mesh_plate(w, h); meshes.append(me)
            kit['plates'].append(dict(mesh=me.name, w=w, h=h, tris=tri_count(me)))
    for fam in ('NH', 'SH'):
        for w in SHIELD_W:
            me, h = mesh_shield(fam, w); meshes.append(me)
            kit['shields'].append(dict(mesh=me.name, family=fam, w=w, h=h, bottom=SHIELD_BOTTOM, tris=tri_count(me)))
    chars = UC + LC + DG + ''.join(PUNCT)
    adv = measure_advances(chars)
    for ch in chars:
        me = mesh_glyph(ch); meshes.append(me)
        rec = dict(mesh=me.name, advance=round(adv[ch] / FONT_CAP * XSCALE, 5), tris=tri_count(me))
        us = [v.co.y for v in me.vertices]                                   # the glyph lies in the plane x = 0: u runs along y
        rec['ink'] = [round(min(us), 5), round(max(us), 5)] if us else [0.0, 0.0]
        if ch in BLACK_CHARS:
            mk = mesh_glyph(ch, True); meshes.append(mk); rec['mesh_black'] = mk.name
        kit['glyphs'][ch] = rec
    kit['space_advance'] = round(adv[' '] / FONT_CAP * XSCALE, 5)
    for kind in ARROW_ANGLE:
        me = mesh_arrow(kind); meshes.append(me)
        kit['arrows'][kind] = dict(mesh=me.name, tris=tri_count(me))
    if export:
        for me in meshes:
            path = os.path.join(out_dir, me.name + '.fbx')
            if skip_existing and os.path.exists(path): continue
            export_mesh(me, path)
    kit['mesh_count'] = len(meshes)
    kit['tris_total'] = sum(tri_count(m) for m in meshes)
    json.dump(kit, open(os.path.join(out_dir, 'kit_manifest.json'), 'w', encoding='utf-8'), indent=1)
    print('kit: %d meshes, %d triangles in all (%.0f s)' % (len(meshes), kit['tris_total'], time.time() - t0))
    return kit


# ================================================================================ Hindi word meshes
def word_mesh_name(script, key): return 'SM_HTS_SignWord_%s_%s' % (script, key)


def normalize_loops(loops):
    """Outlines counter-clockwise, holes clockwise, decided by NESTING depth (even = outline, odd = hole), not by the winding the source used (WPF outlines wind the other way)."""
    out = []
    for i, L in enumerate(loops):
        depth = 0
        # a point of the loop that is not a vertex of another loop: the midpoint of its first edge
        px, py = 0.5 * (L[0][0] + L[1][0]), 0.5 * (L[0][1] + L[1][1])
        for j, M in enumerate(loops):
            if j != i and _inside(px, py, M): depth += 1
        a = _area(L)
        want_ccw = (depth % 2 == 0)
        out.append(L if (a > 0) == want_ccw else list(reversed(L)))
    return out


def mesh_word(name, loops_px, em_px=100.0, baseline_px=None):
    """Loops from the shaping step (units: px at em 100, y DOWN, origin at the top-left of the line box): -> flat polygons, em 1 m, y up, origin = baseline-left."""
    if baseline_px is None: baseline_px = 0.0
    loops = []
    for L in loops_px:
        pts = [((x) / em_px, (baseline_px - y) / em_px) for (x, y) in L]
        pts = simplify_loop(pts, WORD_TOL)
        if abs(_area(pts)) > 1e-7 and len(pts) >= 3: loops.append(pts)
    mb = MB(name, ['M_HTS_Sign_White'])
    mb.poly(normalize_loops(loops), 0.0, 'M_HTS_Sign_White')
    return mb.finish([get_mat('M_HTS_Sign_White')])


def build_words(words_json, out_dir, export=True, merge=True):
    """words_json: {key: {script, width, baseline, loops: [[[x, y], ...], ...]}} written by Tools/blender/hindi_outlines.ps1 (px at em 100, y down) = <region>/hindi_words.json of the manifest generator.
    Writes <out_dir>/SM_HTS_SignWord_<script>_<key>.fbx and words_manifest.json (merge=True: the entries of earlier regions stay; a key is the place name + a hash of its Devanagari, so it is unique)."""
    data = json.load(open(words_json, encoding='utf-8'))
    os.makedirs(out_dir, exist_ok=True)
    mpath = os.path.join(out_dir, 'words_manifest.json')
    out = json.load(open(mpath, encoding='utf-8')) if (merge and os.path.exists(mpath)) else {}
    for key, w in data.items():
        name = word_mesh_name(w.get('script', 'hi'), key)
        old = bpy.data.meshes.get(name)
        if old is not None: bpy.data.meshes.remove(old)
        me = mesh_word(name, w['loops'], 100.0, w.get('baseline', 100.0))
        us = [v.co.y for v in me.vertices]; vs = [v.co.z for v in me.vertices]
        out[key] = dict(mesh=name, width=round(w['width'] / 100.0, 5), ink=[round(min(us), 4), round(max(us), 4), round(min(vs), 4), round(max(vs), 4)] if us else None, tris=tri_count(me))
        if export: export_mesh(me, os.path.join(out_dir, name + '.fbx'))
    json.dump(out, open(mpath, 'w', encoding='utf-8'), indent=1)
    print('words: %d meshes (%d built now)' % (len(out), len(data)))
    return out


# ================================================================================ test assembly (what Unreal does with the instance lists)
def assemble_sign(record, scene, origin=(0.0, 0.0, 0.0), ue_mirror=False, collection=None):
    """Builds one sign of a manifest record as linked duplicates of the kit meshes inside `scene`. record = {frame, parts: [{mesh, u, v, s}], yaw_deg}.
    Local frame: x = face, u along +y (board right), v up. ue_mirror=True places it the way the game world is seen through the FBX import (Blender y = -game y, rotation -yaw)."""
    made = []
    yaw = math.radians(record.get('yaw_deg', 0.0))
    sgn = -1.0 if ue_mirror else 1.0
    base = Vector(origin)
    def put(mesh_name, loc_local, scale):
        me = bpy.data.meshes[mesh_name]
        ob = bpy.data.objects.new(mesh_name, me)
        (collection or scene.collection).objects.link(ob)
        ob.rotation_euler = (0.0, 0.0, sgn * yaw)
        # local (x, y, z) rotated by sgn*yaw about z
        c, s = math.cos(sgn * yaw), math.sin(sgn * yaw)
        x, y, z = loc_local
        ob.location = (base.x + x * c - y * s, base.y + x * s + y * c, base.z + z)
        ob.scale = (scale, scale, scale)
        made.append(ob)
        return ob
    put(record['frame'], (0.0, 0.0, 0.0), 1.0)
    for p in record['parts']:
        put(p['mesh'], (FACE_X + RAISE, p['u'], p['v']), p['s'])
    return made
