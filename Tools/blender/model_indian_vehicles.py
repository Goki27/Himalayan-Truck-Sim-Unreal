"""Indian road vehicles modelled from boxes and profiles (no model in the producer's folders is an Indian lorry, bus, minibus or tempo): called by rig_vehicle.py (modelled()).

build(name) -> dict(body=<Body object>, wheels=[dict(mesh, x, y, z, R, w, obj)], notes=[...]) in the rig convention: metres, Blender axes, nose +X, left = +Y, Z up, ground z 0, origin
at mid-wheelbase on the axle midline, hub height = tyre radius, wheel objects centred on their hub (the pivot is put there by rig_vehicle.emit). No maker name, no plate text.
Real sizes (approximate, class figures of the common models): lorry 9.0 x 2.5 m (6 wheels, twin rear), bus 10.5 x 2.5 m, minibus 5.7 x 1.95 m, tempo 3.8 x 1.5 m.
Blender's scripting is the one place Python is accepted (producer rule); nothing here runs in the game.
"""
import bpy, bmesh, math
import numpy as np
from mathutils import Vector, Matrix


# ------------------------------------------------------------------------------------------------ materials
def material(name, rgb, rough=0.6, metal=0.0, image=None):
    m = bpy.data.materials.new(name); m.use_nodes = True
    nt = m.node_tree; b = nt.nodes['Principled BSDF']
    b.inputs['Base Color'].default_value = (*rgb, 1); b.inputs['Roughness'].default_value = rough; b.inputs['Metallic'].default_value = metal
    if 'glass' in name.lower():
        b.inputs['Base Color'].default_value = (0.04, 0.06, 0.07, 1); b.inputs['Roughness'].default_value = 0.1
    if image is not None:
        t = nt.nodes.new('ShaderNodeTexImage'); t.image = image
        nt.links.new(t.outputs['Color'], b.inputs['Base Color'])
    m.diffuse_color = (*rgb, 1)
    return m


def truck_art(path):
    """A truck-art panel (1024 x 256): border bands, a row of diamonds and rosettes in red / yellow / green / blue on orange. Saved as PNG, returned as an image."""
    W, H = 1024, 256
    x, y = np.meshgrid(np.arange(W), np.arange(H))
    img = np.zeros((H, W, 3), np.float32)
    red, yel, grn, blu, org, wht, dk = (0.72, 0.08, 0.06), (0.95, 0.75, 0.08), (0.05, 0.45, 0.2), (0.08, 0.2, 0.6), (0.9, 0.45, 0.08), (0.92, 0.9, 0.8), (0.05, 0.05, 0.05)
    img[:] = org
    yy = np.minimum(y, H - 1 - y)                                   # distance from the nearer long edge
    for lo, hi, c in ((0, 14, yel), (14, 26, red), (26, 34, wht), (34, 46, grn), (46, 52, dk)): img[(yy >= lo) & (yy < hi)] = c
    cx = (x % 128) - 64; cy = y - H / 2
    d = np.abs(cx) + np.abs(cy)
    mid = yy > 52
    for r, c in ((60, red), (44, yel), (28, blu), (12, wht)): img[mid & (d < r)] = c
    ang = np.arctan2(cy, (x % 128) - 0.0 - 0); rr = np.hypot((x % 128) - 0.0, cy)
    rr0 = np.hypot(((x + 64) % 128) - 64, cy); an0 = np.arctan2(cy, ((x + 64) % 128) - 64)
    petal = rr0 < 34 * (0.72 + 0.28 * np.cos(8 * an0))
    sel = mid & petal & (np.abs(((x + 64) % 128) - 64) > 0)
    img[sel & (d >= 60) & ((x % 128) < 12) | sel & (d >= 60) & ((x % 128) > 116)] = grn
    img[mid & (rr0 < 14) & (d >= 60)] = yel
    px = np.ones((H, W, 4), np.float32); px[:, :, :3] = img
    im = bpy.data.images.new('truck_art', W, H, alpha=False)
    im.pixels.foreach_set(px[::-1].reshape(-1)); im.filepath_raw = path; im.file_format = 'PNG'; im.save()
    return bpy.data.images.load(path)


# ------------------------------------------------------------------------------------------------ geometry builder
class Mesh:
    def __init__(self, name):
        self.name = name; self.bm = bmesh.new(); self.mats = []; self.uv = self.bm.loops.layers.uv.verify()

    def mi(self, mat):
        if mat not in self.mats: self.mats.append(mat)
        return self.mats.index(mat)

    def _finish(self, faces, mat, lo, hi):
        mi = self.mi(mat); size = np.maximum(np.array(hi) - np.array(lo), 1e-6)
        for f in faces:
            f.material_index = mi
            n = [abs(c) for c in f.normal]; a = n.index(max(n)); u, v = [i for i in range(3) if i != a][:2]
            if a == 0: u, v = 1, 2                                      # side faces: along the car (y), up (z)
            elif a == 1: u, v = 0, 2                                    # front / rear faces
            for l in f.loops:
                co = l.vert.co; l[self.uv].uv = ((co[u] - lo[u]) / size[u], (co[v] - lo[v]) / size[v])

    def box(self, c, s, mat):
        r = bmesh.ops.create_cube(self.bm, size=1.0)
        bmesh.ops.scale(self.bm, vec=s, verts=r['verts']); bmesh.ops.translate(self.bm, vec=c, verts=r['verts'])
        faces = list({f for v in r['verts'] for f in v.link_faces})
        self._finish(faces, mat, (c[0] - s[0] / 2, c[1] - s[1] / 2, c[2] - s[2] / 2), (c[0] + s[0] / 2, c[1] + s[1] / 2, c[2] + s[2] / 2))

    def prism(self, pts, y0, y1, mat):
        """Polygon in the XZ plane (x forward, z up) extruded from y0 to y1."""
        vs = [self.bm.verts.new((x, y0, z)) for x, z in pts]
        f = self.bm.faces.new(vs)
        r = bmesh.ops.extrude_face_region(self.bm, geom=[f])
        top = [e for e in r['geom'] if isinstance(e, bmesh.types.BMVert)]
        bmesh.ops.translate(self.bm, vec=(0, y1 - y0, 0), verts=top)
        faces = [e for e in r['geom'] if isinstance(e, bmesh.types.BMFace)] + [f]
        bmesh.ops.recalc_face_normals(self.bm, faces=faces)
        xs = [p[0] for p in pts]; zs = [p[1] for p in pts]
        self._finish(faces, mat, (min(xs), y0, min(zs)), (max(xs), y1, max(zs)))

    def cyl(self, c, r, length, axis, mat, seg=12):
        """Cylinder around c, axis 'x' | 'y' | 'z'."""
        res = bmesh.ops.create_cone(self.bm, cap_ends=True, segments=seg, radius1=r, radius2=r, depth=length)
        rot = {'z': Matrix.Identity(4), 'y': Matrix.Rotation(math.pi / 2, 4, 'X'), 'x': Matrix.Rotation(math.pi / 2, 4, 'Y')}[axis]
        bmesh.ops.transform(self.bm, matrix=Matrix.Translation(c) @ rot, verts=res['verts'])
        self._finish(list({f for v in res['verts'] for f in v.link_faces}), mat, (c[0] - r, c[1] - r, c[2] - r), (c[0] + r, c[1] + r, c[2] + r))

    def to_object(self, name=None):
        bmesh.ops.recalc_face_normals(self.bm, faces=self.bm.faces)
        bmesh.ops.triangulate(self.bm, faces=self.bm.faces)
        me = bpy.data.meshes.new(name or self.name); self.bm.to_mesh(me); self.bm.free()
        for m in self.mats: me.materials.append(m)
        o = bpy.data.objects.new(name or self.name, me); bpy.context.scene.collection.objects.link(o)
        return o


def cut_arches(o, wheels, extra=0.07):
    """Wheel wells: a cylinder per wheel cut from the shell o (from the inside of the wheel outwards through the wall)."""
    bpy.context.view_layer.objects.active = o
    for w in wheels:
        side = 1 if w['y'] > 0 else -1
        y_in = abs(w['y']) - w['w'] / 2 - 0.1; length = 1.2
        cut = bpy.data.objects.new('cut', bpy.data.meshes.new('cut')); bpy.context.scene.collection.objects.link(cut)
        bm = bmesh.new(); r = bmesh.ops.create_cone(bm, cap_ends=True, segments=24, radius1=w['R'] + extra, radius2=w['R'] + extra, depth=length)
        bmesh.ops.transform(bm, matrix=Matrix.Translation((w['x'], side * (y_in + length / 2), w['z'])) @ Matrix.Rotation(math.pi / 2, 4, 'X'), verts=r['verts'])
        bm.to_mesh(cut.data); bm.free()
        md = o.modifiers.new('arch', 'BOOLEAN'); md.operation = 'DIFFERENCE'; md.object = cut; md.solver = 'EXACT'; md.use_self = True
        bpy.ops.object.modifier_apply(modifier=md.name)
        bpy.data.objects.remove(cut, do_unlink=True)


def wheel_object(name, R, width, twin_gap=None, seg=24):
    """Tyre (+ rim disc) around the origin, axle along Y; twin_gap: two tyres of `width` whose centres are twin_gap apart (one mesh)."""
    m = Mesh(name)
    tyre = material('Tyre', (0.03, 0.03, 0.035), 0.95); rim = material('Rim', (0.55, 0.57, 0.6), 0.4, 0.8)
    offs = [0.0] if twin_gap is None else [-twin_gap / 2, twin_gap / 2]
    prof = [(0.60, -0.50), (0.80, -0.50), (0.95, -0.42), (1.0, -0.26), (1.0, 0.26), (0.95, 0.42), (0.80, 0.50), (0.60, 0.50)]
    for off in offs:
        rings = []
        for i in range(seg):
            a = 2 * math.pi * i / seg; ca, sa = math.cos(a), math.sin(a)
            ring = []
            for (rf, yf) in prof:
                rr = R * rf * (0.985 if (rf == 1.0 and i % 2) else 1.0)            # tread blocks
                ring.append(m.bm.verts.new((rr * ca, off + yf * width, rr * sa)))
            rings.append(ring)
        faces = []
        for i in range(seg):
            a, b = rings[i], rings[(i + 1) % seg]
            for k in range(len(prof) - 1): faces.append(m.bm.faces.new((a[k], a[k + 1], b[k + 1], b[k])))
        m._finish(faces, tyre, (-R, off - width / 2, -R), (R, off + width / 2, R))
    # rim: a dished disc on the outer side of each tyre + a hub boss
    for off in offs:
        for sgn in (-1, 1):
            c = m.bm.verts.new((0, off + sgn * width * 0.46, 0)); ring = []
            for i in range(seg):
                a = 2 * math.pi * i / seg
                ring.append(m.bm.verts.new((R * 0.62 * math.cos(a), off + sgn * width * 0.46, R * 0.62 * math.sin(a))))
            faces = [m.bm.faces.new((c, ring[(i + 1) % seg], ring[i]) if sgn > 0 else (c, ring[i], ring[(i + 1) % seg])) for i in range(seg)]
            m._finish(faces, rim, (-R, off - width, -R), (R, off + width, R))
    o = m.to_object(name)
    return o


def hub_wheel(mesh, x, y, z, R, w, twin=None):
    o = wheel_object(mesh, R, w, twin_gap=twin)
    width = w if twin is None else w + twin
    return dict(mesh=mesh, x=x, y=y, z=z, R=R, w=width, obj=o)



def join(objs, name):
    for ob in bpy.context.scene.objects: ob.select_set(False)
    for o in objs: o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    if len(objs) > 1: bpy.ops.object.join()
    o = bpy.context.view_layer.objects.active; o.name = name; o.data.name = name
    return o


def bevel(o, width=0.025):
    bpy.context.view_layer.objects.active = o
    md = o.modifiers.new('bv', 'BEVEL'); md.width = width; md.segments = 1; md.limit_method = 'ANGLE'; md.angle_limit = math.radians(35)
    bpy.ops.object.modifier_apply(modifier=md.name)


# ------------------------------------------------------------------------------------------------ the vehicles
def lights(m, front_x, rear_x, y, z_head, z_tail, head=0.2, w=0.05, lamp=None):
    head_m = material('Lamp_Head', (0.95, 0.92, 0.75), 0.2); tail_m = material('Lamp_Tail', (0.75, 0.05, 0.04), 0.3); ind = material('Lamp_Indicator', (0.95, 0.55, 0.05), 0.3)
    for s in (-1, 1):
        m.box((front_x, s * y, z_head), (w, head, head * 0.7), head_m)
        m.box((rear_x, s * y, z_tail), (w, head * 0.7, head), tail_m)
        m.box((front_x, s * (y + head * 0.9), z_head), (w, head * 0.5, head * 0.5), ind)


def lorry(kind, tmp):
    """Indian 6-wheel lorry: forward-control cab, ladder chassis, open body (wooden boards, truck-art side panels) or closed box; front axle +2.7, rear (twin) -2.7; 9.0 m."""
    art = material('LorryArt', (0.9, 0.45, 0.08), 0.7, image=truck_art(tmp + '/truck_art.png'))
    cab_p = material('CabPaint', (0.62, 0.07, 0.05), 0.5); trim = material('Trim_Yellow', (0.93, 0.72, 0.08), 0.5); chassis = material('Chassis', (0.05, 0.05, 0.055), 0.8)
    wood = material('BodyWood', (0.42, 0.28, 0.14), 0.9); steel = material('Steel', (0.5, 0.52, 0.55), 0.5, 0.7); glass = material('Glass_Cab', (0, 0, 0), 0.1)
    box_p = material('BoxPaint', (0.85, 0.85, 0.82), 0.6); dark = material('Dark', (0.08, 0.08, 0.09), 0.8)
    R, ww = 0.52, 0.29
    wheels = [hub_wheel('Tyre_FL', 2.7, 0.98, R, R, ww), hub_wheel('Tyre_FR', 2.7, -0.98, R, R, ww),
              hub_wheel('Tyre_RL', -2.7, 0.88, R, R, ww, twin=0.34), hub_wheel('Tyre_RR', -2.7, -0.88, R, R, ww, twin=0.34)]
    cab = Mesh('cab'); ch = Mesh('chassis'); det = Mesh('details')
    # cab: side profile extruded across 2.3 m, wheel wells cut afterwards
    prof = [(2.0, 1.0), (3.98, 1.0), (4.0, 1.15), (4.0, 2.0), (3.88, 2.08), (3.74, 2.72), (3.55, 2.86), (2.05, 2.86), (2.0, 2.75)]
    cab.prism(prof, -1.15, 1.15, cab_p)
    cab.box((3.97, 0, 1.45), (0.07, 1.8, 0.34), trim)                        # lower front panel
    cab_obj = cab.to_object('cab'); cut_arches(cab_obj, wheels[:2], 0.08)
    # windows, door lines, grille, bumper, lamps, mirrors
    det.prism([(3.89, 2.1), (3.76, 2.68), (3.73, 2.68), (3.86, 2.1)], -1.0, 1.0, glass)             # windscreen
    for s in (-1, 1):
        det.box((3.1, s * 1.155, 2.4), (0.95, 0.02, 0.5), glass)                                      # door glass
        det.box((2.55, s * 1.155, 2.45), (0.45, 0.02, 0.4), glass)                                    # quarter glass
        det.box((3.05, s * 1.158, 1.75), (0.03, 0.01, 1.0), chassis)                                  # door gap
    det.box((4.0, 0, 1.62), (0.05, 1.4, 0.5), dark)                                                   # grille
    for k in range(5): det.box((4.035, 0, 1.42 + k * 0.1), (0.03, 1.4, 0.035), trim)
    det.box((4.06, 0, 1.0), (0.2, 2.45, 0.2), steel)                                                  # bumper
    det.box((3.99, 0, 2.55), (0.04, 2.0, 0.12), trim)                                                 # visor band
    lights(det, 4.02, -4.98, 0.95, 1.2, 1.2, 0.2)
    for s in (-1, 1):
        det.box((3.7, s * 1.3, 2.35), (0.06, 0.04, 0.75), steel); det.box((3.68, s * 1.37, 2.45), (0.08, 0.1, 0.32), dark)         # mirror arm + head
        det.cyl((2.2, s * 0.9, 0.85), 0.18, 0.5, 'y', steel, 10)                                     # fuel tank
    det.cyl((1.9, 1.05, 2.2), 0.06, 1.7, 'z', steel, 8)                                              # exhaust stack behind the cab
    # chassis: rails, cross members, fenders over the wheels
    for s in (-1, 1): ch.box((-0.5, s * 0.52, 0.92), (9.0 - 0.9, 0.12, 0.22), chassis)
    for x in (-4.6, -2.7, 0.0, 2.0): ch.box((x, 0, 0.9), (0.16, 1.1, 0.14), chassis)
    ch.box((-4.98, 0, 0.78), (0.1, 2.3, 0.2), steel)                                                  # rear bumper
    for s in (-1, 1):
        ch.box((-2.7, s * 0.88, 1.12), (1.5, 0.78, 0.05), chassis)                                    # rear fenders
    ch.cyl((2.7, 0, R), 0.07, 1.9, 'y', chassis, 8); ch.cyl((-2.7, 0, R), 0.07, 1.9, 'y', chassis, 8)   # axles
    parts = [cab_obj, det.to_object('details'), ch.to_object('chassis')]
    body = Mesh('cargo')
    if kind == 'open':
        body.box((-1.55, 0, 1.17), (6.4, 2.45, 0.12), wood)                                          # floor
        for s in (-1, 1):
            body.box((-1.55, s * 1.2, 1.7), (6.4, 0.07, 0.95), art)                                  # side panels with the truck art
            body.box((-1.55, s * 1.2, 2.22), (6.4, 0.1, 0.1), trim)                                  # top rail
        body.box((-4.72, 0, 1.7), (0.07, 2.45, 0.95), art)                                           # tailgate
        body.box((1.5, 0, 1.95), (0.1, 2.45, 1.55), art)                                             # headboard over the cab roof line
        for x in (-3.9, -2.4, -0.9, 0.6): body.box((x, 0, 1.17), (0.1, 2.5, 0.08), dark)              # cross bearers
    else:
        body.box((-1.45, 0, 2.3), (6.6, 2.45, 2.2), box_p)                                           # closed box
        for s in (-1, 1):
            body.box((-1.45, s * 1.226, 1.45), (6.6, 0.02, 0.4), art)                                # art band along the lower side
            body.box((-1.45, s * 1.226, 3.25), (6.6, 0.02, 0.12), trim)
        body.box((-4.76, 0, 2.3), (0.04, 2.0, 2.0), dark)                                            # rear doors recess
        body.box((-4.78, 0, 2.3), (0.03, 0.04, 2.0), steel)
        body.box((-1.45, 0, 1.12), (6.6, 2.45, 0.1), chassis)
    parts.append(body.to_object('cargo'))
    return parts, wheels, 'Lorry'



def bus(tmp):
    """Indian city / hill bus: front-engine style body 10.5 x 2.5 x 3.2 m, side window band, front-left door, destination board, roof rack; rear twin; front axle +2.65, rear -2.65."""
    cream = material('BusUpper', (0.88, 0.86, 0.75), 0.5); green = material('BusLower', (0.08, 0.38, 0.2), 0.5); trim = material('Trim_Yellow', (0.93, 0.72, 0.08), 0.5)
    glass = material('Glass_Bus', (0, 0, 0), 0.1); dark = material('Dark', (0.08, 0.08, 0.09), 0.8); steel = material('Steel', (0.5, 0.52, 0.55), 0.5, 0.7); chassis = material('Chassis', (0.05, 0.05, 0.055), 0.8)
    board = material('Board', (0.9, 0.55, 0.1), 0.4); seat = material('Interior', (0.1, 0.1, 0.12), 0.9)
    R, ww = 0.52, 0.29
    wheels = [hub_wheel('Tyre_FL', 2.65, 0.95, R, R, ww), hub_wheel('Tyre_FR', 2.65, -0.95, R, R, ww),
              hub_wheel('Tyre_RL', -2.65, 0.88, R, R, ww, twin=0.34), hub_wheel('Tyre_RR', -2.65, -0.88, R, R, ww, twin=0.34)]
    sh = Mesh('shell'); det = Mesh('details'); ch = Mesh('chassis')
    prof = [(-5.5, 0.5), (-5.5, 3.0), (-5.35, 3.15), (4.7, 3.15), (4.95, 3.0), (5.0, 1.5), (5.0, 0.55), (4.9, 0.5)]
    sh.prism(prof, -1.25, 1.25, cream)
    for s in (-1, 1): sh.box((-0.25, s * 1.253, 0.85), (10.4, 0.02, 0.6), green)                    # lower band
    sh.box((5.0, 0, 0.85), (0.02, 2.4, 0.6), green)
    shell = sh.to_object('shell'); cut_arches(shell, wheels)
    for s in (-1, 1):
        for i, x in enumerate((-4.6, -3.3, -2.0, -0.7, 0.6, 1.9, 3.2)):                             # side windows (the door is on the left, front)
            if s > 0 and x > 2.4: continue
            det.box((x, s * 1.262, 2.35), (1.15, 0.02, 0.95), glass)
    det.box((3.55, 1.262, 1.85), (1.15, 0.02, 1.5), glass)                                           # door glass (left)
    det.box((3.55, 1.266, 1.1), (1.15, 0.02, 0.55), dark)                                            # door lower
    det.prism([(5.009, 1.6), (4.964, 2.95), (4.95, 2.95), (4.995, 1.6)], -1.1, 1.1, glass)               # windscreen
    det.box((5.0, 0, 3.05), (0.05, 1.5, 0.22), board)                                                # destination board (blank)
    det.box((-5.5, 0, 2.2), (0.03, 1.8, 0.9), glass)                                                 # rear window
    det.box((5.04, 0, 0.55), (0.12, 2.5, 0.2), steel); det.box((-5.52, 0, 0.55), (0.1, 2.5, 0.2), steel)
    lights(det, 5.0, -5.5, 0.95, 0.85, 0.85, 0.22)
    for k in range(4): det.box((5.02, 0, 0.6 + k * 0.1), (0.03, 0.9, 0.04), trim)                    # grille slats
    for s in (-1, 1): det.box((4.75, s * 1.38, 2.25), (0.08, 0.05, 0.7), steel); det.box((4.72, s * 1.45, 2.35), (0.06, 0.1, 0.4), dark)
    for s in (-1, 1): det.box((0.0, s * 1.0, 3.25), (10.0, 0.04, 0.1), steel)                       # roof rack rails
    for x in np.linspace(-4.8, 4.2, 8): det.box((x, 0, 3.22), (0.05, 2.0, 0.05), steel)
    det.box((0.0, 0, 0.9), (10.0, 2.2, 0.05), seat)                                                  # floor / interior base
    for s in (-1, 1): ch.box((-0.2, s * 0.55, 0.62), (10.0, 0.12, 0.2), chassis)
    ch.cyl((2.65, 0, R), 0.07, 1.9, 'y', chassis, 8); ch.cyl((-2.65, 0, R), 0.07, 1.9, 'y', chassis, 8)
    return [shell, det.to_object('details'), ch.to_object('chassis')], wheels, 'Bus'


def traveller(tmp):
    """Minibus of the Traveller class: 5.7 x 1.95 x 2.4 m, short sloping nose, high roof, side window band, sliding door (left); single tyres."""
    white = material('VanWhite', (0.9, 0.9, 0.88), 0.4); blue = material('VanStripe', (0.1, 0.22, 0.55), 0.5); glass = material('Glass_Van', (0, 0, 0), 0.1)
    dark = material('Dark', (0.08, 0.08, 0.09), 0.8); steel = material('Steel', (0.5, 0.52, 0.55), 0.5, 0.7); chassis = material('Chassis', (0.05, 0.05, 0.055), 0.8)
    R, ww = 0.35, 0.2
    wheels = [hub_wheel('Tyre_FL', 1.65, 0.82, R, R, ww), hub_wheel('Tyre_FR', 1.65, -0.82, R, R, ww), hub_wheel('Tyre_RL', -1.65, 0.82, R, R, ww), hub_wheel('Tyre_RR', -1.65, -0.82, R, R, ww)]
    sh = Mesh('shell'); det = Mesh('details'); ch = Mesh('chassis')
    prof = [(-2.95, 0.55), (-2.95, 2.2), (-2.8, 2.4), (1.45, 2.4), (2.1, 1.3), (2.65, 1.18), (2.75, 1.05), (2.75, 0.5), (2.6, 0.4), (-2.8, 0.4)]
    sh.prism(prof, -0.975, 0.975, white)
    for s in (-1, 1): sh.box((-0.1, s * 0.978, 0.95), (5.4, 0.02, 0.07), blue)
    shell = sh.to_object('shell'); cut_arches(shell, wheels, 0.06)
    for s in (-1, 1):
        for x in (-2.2, -1.2, -0.2, 0.8): det.box((x, s * 0.985, 1.75), (0.85, 0.02, 0.62), glass)
        det.box((1.55, s * 0.985, 1.7), (0.5, 0.02, 0.6), glass)                                  # front door glass
    det.box((-0.7, 0.99, 1.15), (0.02, 0.02, 1.4), dark)                                             # sliding door gap (left)
    det.prism([(2.115, 1.31), (1.515, 2.31), (1.49, 2.31), (2.09, 1.31)], -0.85, 0.85, glass)                 # windscreen
    det.box((-2.96, 0, 1.8), (0.03, 1.3, 0.6), glass)
    det.box((2.78, 0, 0.62), (0.1, 1.95, 0.18), steel); det.box((-2.98, 0, 0.55), (0.08, 1.95, 0.18), steel)
    det.box((2.76, 0, 0.88), (0.04, 0.8, 0.25), dark)                                                 # grille
    lights(det, 2.74, -2.95, 0.7, 1.0, 1.0, 0.16)
    for s in (-1, 1): det.box((1.85, s * 1.1, 1.55), (0.06, 0.04, 0.4), steel); det.box((1.83, s * 1.17, 1.6), (0.06, 0.1, 0.3), dark)
    for s in (-1, 1): ch.box((-0.1, s * 0.5, 0.45), (5.0, 0.1, 0.16), chassis)
    ch.cyl((1.65, 0, R), 0.05, 1.6, 'y', chassis, 8); ch.cyl((-1.65, 0, R), 0.05, 1.6, 'y', chassis, 8)
    return [shell, det.to_object('details'), ch.to_object('chassis')], wheels, 'Van'


def tempo(tmp):
    """Small cargo pickup of the Ace class: 3.8 x 1.5 x 1.85 m, short cab, open bed with low sides; single tyres."""
    cab_p = material('TempoCab', (0.9, 0.9, 0.9), 0.4); bed_p = material('TempoBed', (0.12, 0.28, 0.55), 0.5); glass = material('Glass_Tempo', (0, 0, 0), 0.1)
    dark = material('Dark', (0.08, 0.08, 0.09), 0.8); steel = material('Steel', (0.5, 0.52, 0.55), 0.5, 0.7); chassis = material('Chassis', (0.05, 0.05, 0.055), 0.8)
    R, ww = 0.29, 0.15
    wheels = [hub_wheel('Tyre_FL', 1.05, 0.66, R, R, ww), hub_wheel('Tyre_FR', 1.05, -0.66, R, R, ww), hub_wheel('Tyre_RL', -1.05, 0.66, R, R, ww), hub_wheel('Tyre_RR', -1.05, -0.66, R, R, ww)]
    sh = Mesh('shell'); det = Mesh('details'); ch = Mesh('chassis')
    cab = [(0.1, 0.5), (0.1, 1.85), (1.35, 1.85), (1.8, 1.25), (1.85, 1.0), (1.85, 0.5)]
    sh.prism(cab, -0.73, 0.73, cab_p)
    sh.box((-0.95, 0, 0.75), (1.95, 1.5, 0.08), bed_p)                                               # bed floor
    for s in (-1, 1): sh.box((-0.95, s * 0.72, 0.97), (1.95, 0.05, 0.36), bed_p)
    sh.box((-1.92, 0, 0.97), (0.05, 1.5, 0.36), bed_p)
    shell = sh.to_object('shell'); cut_arches(shell, wheels, 0.05)
    for s in (-1, 1): det.box((0.9, s * 0.735, 1.5), (0.8, 0.02, 0.5), glass)
    det.prism([(1.36, 1.85), (1.795, 1.285), (1.775, 1.265), (1.34, 1.83)], -0.62, 0.62, glass)
    det.box((1.88, 0, 0.75), (0.04, 0.6, 0.2), dark); det.box((1.9, 0, 0.5), (0.1, 1.5, 0.16), steel); det.box((-1.96, 0, 0.55), (0.08, 1.5, 0.12), steel)
    lights(det, 1.86, -1.93, 0.55, 0.88, 0.82, 0.13)
    for s in (-1, 1): det.box((1.55, s * 0.82, 1.35), (0.05, 0.04, 0.3), steel); det.box((1.54, s * 0.88, 1.4), (0.05, 0.08, 0.2), dark)
    for s in (-1, 1): ch.box((-0.1, s * 0.4, 0.4), (3.5, 0.08, 0.14), chassis)
    ch.cyl((1.05, 0, R), 0.04, 1.3, 'y', chassis, 8); ch.cyl((-1.05, 0, R), 0.04, 1.3, 'y', chassis, 8)
    return [shell, det.to_object('details'), ch.to_object('chassis')], wheels, 'Tempo'


def build(name, tmp):
    """name -> (module, builder, kind argument); every builder returns (parts, wheels, label) in the rig convention."""
    import sys, os, importlib
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import vkit
    table = {'Truck_Lorry_Open_A': ('veh_lorry', 'lorry', ('open',)), 'Truck_Lorry_Box_A': ('veh_lorry', 'lorry', ('box',)), 'Bus_City_A': ('veh_bus', 'bus', ()),
             'Van_Traveller_A': ('veh_van', 'traveller', ()), 'Truck_Tempo_A': ('veh_tempo', 'tempo', ()),
             'Bike_Commuter_A': ('veh_bike', 'commuter', ()), 'Scooter_A': ('veh_bike', 'scooter', ())}
    if name not in table: raise RuntimeError('no model for ' + name)
    mod, fn, args = table[name]
    vkit.reset(); vkit.TMP = tmp
    parts, wheels, _ = getattr(importlib.import_module(mod), fn)(*args, tmp)
    return dict(body=vkit.join(parts, 'Body'), wheels=wheels)
