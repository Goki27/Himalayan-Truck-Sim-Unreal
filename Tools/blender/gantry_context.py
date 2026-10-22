"""Context renders of a gantry on the REAL ground and roads (Blender, EEVEE), exec'd after make_road_gantry.py:  g = namespace of make_road_gantry.
    ctx = json.load(open('<scratch>/context/context_<n>.json'))      (written by Tools/roads/export_gantry_context.py)
    build_context(g, ctx, spec)           carved-ground grid as terrain, road ribbons (asphalt, shoulder, skirt, centre / edge lines), junction pads, the gantry mesh at its placement
    render_context(g, ctx, path, cam)     cam: 'driver60' | 'driver25' | 'driver120' | 'aerial' | 'aerial_back'
Axis map game -> Blender: X = x (east), Y = -y (north), Z = z (the game axes x east / y south are left-handed like Unreal). The placement of the FBX mesh in Unreal is location (x, y, z), rotation yaw
(face = +X rotated to atan2(dy, dx)); in this map it is location (x, -y, z), rotation Z = -yaw, so the picture shows exactly what the file says."""
import bpy, math, json
from mathutils import Vector

SINK = 0.45


def _mat(name, rgb, rough=0.9, metal=0.0):
    m = bpy.data.materials.get(name)
    if m is None:
        m = bpy.data.materials.new(name); m.use_nodes = True
    b = m.node_tree.nodes.get('Principled BSDF')
    b.inputs['Base Color'].default_value = (*rgb, 1.0); b.inputs['Roughness'].default_value = rough; b.inputs['Metallic'].default_value = metal
    m.diffuse_color = (*rgb, 1.0)
    return m


def clear_context(scn):
    for o in list(scn.objects):
        if o.name.startswith('HTSC_') or o.name.startswith('SM_HTS_Sign_Gantry'):
            me = o.data; bpy.data.objects.remove(o, do_unlink=True)
            if me is not None and getattr(me, 'users', 1) == 0 and isinstance(me, bpy.types.Mesh): bpy.data.meshes.remove(me)


def _obj(scn, name, verts, faces, mat, smooth=False):
    me = bpy.data.meshes.new(name)
    me.from_pydata(verts, [], faces)
    me.materials.append(mat)
    if smooth:
        for p in me.polygons: p.use_smooth = True
    ob = bpy.data.objects.new(name, me); scn.collection.objects.link(ob)
    return ob


def _runs(P, cx, cy, lim):
    """consecutive polyline points inside the square window -> list of runs (lists of (x, y, z))"""
    runs = []; cur = []
    for (x, y, z) in P:
        if abs(x - cx) <= lim and abs(y - cy) <= lim: cur.append((x, y, z))
        else:
            if len(cur) >= 2: runs.append(cur)
            cur = []
    if len(cur) >= 2: runs.append(cur)
    return runs


def _strip(run, half, dz, V, F, off=0.0):
    """ribbon of half width `half` around the polyline (game coordinates in, Blender coordinates out), centre shifted by `off` to the left of the travel direction"""
    pts = [Vector((x, -y, z)) for (x, y, z) in run]
    n = len(pts)
    left = []; right = []
    for k in range(n):
        a = pts[max(k - 1, 0)]; b = pts[min(k + 1, n - 1)]
        t = (b - a); t.z = 0.0
        if t.length < 1e-6: t = Vector((1, 0, 0))
        t.normalize()
        nrm = Vector((-t.y, t.x, 0.0))
        c = pts[k] + nrm * off
        left.append(c + nrm * half + Vector((0, 0, dz))); right.append(c - nrm * half + Vector((0, 0, dz)))
    base = len(V)
    for k in range(n):
        V.append(tuple(left[k])); V.append(tuple(right[k]))
    for k in range(n - 1):
        a = base + 2 * k
        F.append((a, a + 1, a + 3, a + 2))
    return left, right


def build_ground(scn, ctx):
    """World, sun, terrain from the carved-ground grid, road ribbons (asphalt, shoulder, skirt, centre / edge lines) and junction pads of a context file in the scene `scn`."""
    scn.render.engine = 'BLENDER_EEVEE'
    try:
        scn.eevee.taa_render_samples = 24
    except Exception:
        pass
    scn.render.image_settings.file_format = 'PNG'
    scn.view_settings.view_transform = 'Standard'; scn.view_settings.look = 'None'
    w = bpy.data.worlds.get('HTSG_World') or bpy.data.worlds.new('HTSG_World')       # own world: the sign kit scene HTS_Signs has its own and must not change
    try:
        w.use_nodes = True
        bg = w.node_tree.nodes.get('Background')
        bg.inputs['Color'].default_value = (0.42, 0.55, 0.75, 1.0); bg.inputs['Strength'].default_value = 1.0
    except Exception:
        w.color = (0.42, 0.55, 0.75)
    scn.world = w
    clear_context(scn)
    if 'HTSG_Sun' not in bpy.data.objects:
        ld = bpy.data.lights.new('HTSG_Sun', 'SUN'); ld.energy = 3.2; ld.angle = math.radians(2.0)
        so = bpy.data.objects.new('HTSG_Sun', ld); scn.collection.objects.link(so)
        so.rotation_euler = (math.radians(52), math.radians(8), math.radians(115))
    grass = _mat('HTSC_Grass', (0.12, 0.19, 0.06)); asph = _mat('HTSC_Asphalt', (0.035, 0.035, 0.04), 0.8); shld = _mat('HTSC_Shoulder', (0.07, 0.07, 0.075), 0.85)
    bed = _mat('HTSC_Bed', (0.05, 0.045, 0.04)); yel = _mat('HTSC_Yellow', (0.6, 0.55, 0.1)); wht = _mat('HTSC_White', (0.75, 0.75, 0.72)); pad = _mat('HTSC_Pad', (0.04, 0.04, 0.045), 0.8)
    # ---- terrain
    nx, ny, x0, y0, st = ctx['nx'], ctx['ny'], ctx['x0'], ctx['y0'], ctx['step']
    Z = ctx['z']
    V = [(x0 + i * st, -(y0 + j * st), Z[j][i]) for j in range(ny) for i in range(nx)]
    F = [(j * nx + i, (j + 1) * nx + i, (j + 1) * nx + i + 1, j * nx + i + 1) for j in range(ny - 1) for i in range(nx - 1)]
    _obj(scn, 'HTSC_Terrain', V, F, grass, smooth=True)
    # ---- roads
    lim = ctx['step'] * (nx // 2)
    cx, cy = ctx['cx'], ctx['cy']
    Va, Fa = [], []; Vs, Fs = [], []; Vk, Fk = [], []; Vy, Fy = [], []; Vw, Fw = [], []
    for r in ctx['roads']:
        for run in _runs(r['pts'], cx, cy, lim):
            hw = r['width'] / 2
            _strip(run, hw + r['shoulder'], 0.01, Vs, Fs)
            L, R = _strip(run, hw, 0.02, Va, Fa)
            # skirt (apron under the outer shoulder edges, hides the 0.45 m between the road surface and the ground)
            Ls, Rs = _strip(run, hw + r['shoulder'], 0.01, [], [])
            n = len(Ls); b = len(Vk)
            for k in range(n):
                Vk.append(tuple(Ls[k])); Vk.append((Ls[k].x, Ls[k].y, Ls[k].z - 0.7)); Vk.append(tuple(Rs[k])); Vk.append((Rs[k].x, Rs[k].y, Rs[k].z - 0.7))
            for k in range(n - 1):
                a = b + 4 * k
                Fk.append((a, a + 4, a + 5, a + 1)); Fk.append((a + 6, a + 2, a + 3, a + 7))
            if r['cls'] <= 2:
                offs = (-0.15, 0.15) if (r['width'] >= 10.0) else (0.0,)
                for o in offs: _strip(run, 0.06, 0.03, Vy, Fy, off=o)
            if r['cls'] <= 1:
                for o in (hw - 0.25, -(hw - 0.25)): _strip(run, 0.06, 0.03, Vw, Fw, off=o)
    for p in ctx['pads']:
        n = 24; b = len(Va)
        Va.append((p['x'], -p['y'], p['z'] + 0.025))
        for k in range(n): Va.append((p['x'] + p['r'] * math.cos(2 * math.pi * k / n), -(p['y'] + p['r'] * math.sin(2 * math.pi * k / n)), p['z'] + 0.025))
        for k in range(n): Fa.append((b, b + 1 + (k + 1) % n, b + 1 + k))
    if Va: _obj(scn, 'HTSC_Asphalt', Va, Fa, asph)
    if Vs: _obj(scn, 'HTSC_Shoulder', Vs, Fs, shld)
    if Vk: _obj(scn, 'HTSC_Skirt', Vk, Fk, bed)
    if Vy: _obj(scn, 'HTSC_CentreLine', Vy, Fy, yel)
    if Vw: _obj(scn, 'HTSC_EdgeLine', Vw, Fw, wht)


def build_context(g, ctx, spec):
    scn = g['get_scene']()
    build_ground(scn, ctx)
    # ---- the gantry
    gr = ctx['gantry']
    ob, info = g['make_object'](spec)
    ob.location = (gr['x'], -gr['y'], gr['z'])
    ob.rotation_euler = (0.0, 0.0, -math.radians(gr['yaw_deg']))
    if 'HTSG_Cam' not in bpy.data.objects:
        cd = bpy.data.cameras.new('HTSG_Cam'); co = bpy.data.objects.new('HTSG_Cam', cd); scn.collection.objects.link(co)
    scn.camera = bpy.data.objects['HTSG_Cam']
    return ob, info


def _aim(cam, eye, target):
    cam.location = eye
    d = Vector(target) - Vector(eye)
    cam.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()


def render_context(g, ctx, path, cam='driver60', res=(1280, 720), lens=35.0):
    scn = g['get_scene']()
    co = bpy.data.objects['HTSG_Cam']; cd = co.data
    cd.lens = lens; cd.sensor_width = 36.0; cd.clip_start = 0.2; cd.clip_end = 3000.0
    gr = ctx['gantry']
    tg = ctx['target']
    target = (tg[0], -tg[1], tg[2])
    if cam in ctx['cams']:
        e = ctx['cams'][cam]['eye']
        _aim(co, (e[0], -e[1], e[2]), target)
    else:
        th = math.radians(gr['yaw_deg']); f = Vector((math.cos(th), math.sin(th)))       # game axes: the face direction
        rt = Vector((f.y, -f.x))
        if cam == 'aerial':               # in front of the face, high, from the driver's left: shows the gantry and the road behind it
            e = Vector((gr['x'], gr['y'])) + f * 75.0 - rt * 45.0
            _aim(co, (e.x, -e.y, gr['z'] + 30.0), (gr['x'], -gr['y'], gr['z'] + 4.0))
        elif cam == 'aerial_back':        # behind the gantry (the junction side), the back of the boards
            e = Vector((gr['x'], gr['y'])) - f * 75.0 + rt * 45.0
            _aim(co, (e.x, -e.y, gr['z'] + 30.0), (gr['x'], -gr['y'], gr['z'] + 4.0))
    scn.render.resolution_x, scn.render.resolution_y = res
    scn.render.filepath = path
    scn.camera = co
    bpy.ops.render.render(write_still=True, scene=scn.name)
    return path
