"""Preview renders of the gantry kit (Blender, EEVEE), exec'd after make_road_gantry.py:  g = namespace of make_road_gantry.
    render(g, ob, path, mode, width=7.0, dual=False, res=(1280, 720))    mode: 'front' | 'angle' | 'back' | 'driver' | 'driver_near' | 'side'
The preview road lies along X with its centre line on y = 0 (the pivot of the gantry), the road SURFACE is 0.45 m above the ground z = 0 (the carved ground lies 0.45 m under the road surface,
carve.py SINK_M) so the legs, which reach 2 m below the pivot, stand in the verge ground exactly as in the map. width = carriageway width (NH 7, SH 6, dual NH 14), shoulders 1.5 m each side.
The driver stands in the LEFT lane (the driver's left is -Y), 60 m before the gantry, eye 2.3 m (truck cab)."""
import bpy, math, os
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


def _quad(scn, name, pts, mat):
    me = bpy.data.meshes.new(name)
    me.from_pydata(pts, [], [(0, 1, 2, 3)])
    me.materials.append(mat)
    ob = bpy.data.objects.new(name, me); scn.collection.objects.link(ob)
    return ob


def _box(scn, name, x0, x1, y0, y1, z0, z1, mat):
    V = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0), (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
    F = [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]
    me = bpy.data.meshes.new(name); me.from_pydata(V, [], F); me.materials.append(mat)
    ob = bpy.data.objects.new(name, me); scn.collection.objects.link(ob)
    return ob


def clear_preview(scn):
    for o in list(scn.objects):
        if o.name.startswith('HTSG_'):
            me = o.data; bpy.data.objects.remove(o, do_unlink=True)
            if me is not None and getattr(me, 'users', 1) == 0 and isinstance(me, bpy.types.Mesh): bpy.data.meshes.remove(me)


def setup_preview(g, width=7.0, dual=False, shoulder=1.5):
    scn = g['get_scene']()
    scn.render.engine = 'BLENDER_EEVEE'
    try:
        scn.eevee.taa_render_samples = 24
    except Exception:
        pass
    scn.render.image_settings.file_format = 'PNG'
    scn.view_settings.view_transform = 'Standard'
    scn.view_settings.look = 'None'
    w = bpy.data.worlds.get('HTS_Sign_World') or bpy.data.worlds.new('HTS_Sign_World')
    try:
        w.use_nodes = True
        bg = w.node_tree.nodes.get('Background')
        bg.inputs['Color'].default_value = (0.42, 0.55, 0.75, 1.0); bg.inputs['Strength'].default_value = 1.0
    except Exception:
        w.color = (0.42, 0.55, 0.75)
    scn.world = w
    if 'HTSG_Sun' not in bpy.data.objects:
        ld = bpy.data.lights.new('HTSG_Sun', 'SUN'); ld.energy = 3.2; ld.angle = math.radians(2.0)
        so = bpy.data.objects.new('HTSG_Sun', ld); scn.collection.objects.link(so)
        so.rotation_euler = (math.radians(52), math.radians(8), math.radians(115))
    clear_preview(scn)
    grass = _mat('HTS_Prev_Grass', (0.10, 0.17, 0.05)); asph = _mat('HTS_Prev_Asphalt', (0.035, 0.035, 0.04), 0.8)
    shld = _mat('HTS_Prev_Shoulder', (0.06, 0.06, 0.065), 0.85); line = _mat('HTS_Prev_Line', (0.6, 0.55, 0.1)); edge = _mat('HTS_Prev_Edge', (0.75, 0.75, 0.72))
    X0, X1 = -400.0, 600.0
    _quad(scn, 'HTSG_Ground', [(X0, -300, 0.0), (X1, -300, 0.0), (X1, 300, 0.0), (X0, 300, 0.0)], grass)
    hw = width / 2; ze = SINK
    _box(scn, 'HTSG_RoadBed', X0, X1, -(hw + shoulder), hw + shoulder, 0.0, ze, asph)
    zt = ze + 0.01
    _quad(scn, 'HTSG_Asphalt', [(X0, -hw, zt), (X1, -hw, zt), (X1, hw, zt), (X0, hw, zt)], asph)
    for sg in (-1, 1):
        _quad(scn, 'HTSG_Shoulder%d' % sg, [(X0, sg * hw, zt), (X1, sg * hw, zt), (X1, sg * (hw + shoulder), zt), (X0, sg * (hw + shoulder), zt)], shld)
        _quad(scn, 'HTSG_EdgeLine%d' % sg, [(X0, sg * (hw - 0.15), zt + 0.005), (X1, sg * (hw - 0.15), zt + 0.005), (X1, sg * (hw - 0.05), zt + 0.005), (X0, sg * (hw - 0.05), zt + 0.005)], edge)
    cl = 0.06
    for off in ((-0.15, 0.15) if dual else (0.0,)):
        _quad(scn, 'HTSG_Centre%.2f' % off, [(X0, off - cl, zt + 0.005), (X1, off - cl, zt + 0.005), (X1, off + cl, zt + 0.005), (X0, off + cl, zt + 0.005)], line)
    if 'HTSG_Cam' not in bpy.data.objects:
        cd = bpy.data.cameras.new('HTSG_Cam'); co = bpy.data.objects.new('HTSG_Cam', cd); scn.collection.objects.link(co)
    scn.camera = bpy.data.objects['HTSG_Cam']
    return scn


def _aim(cam, eye, target):
    cam.location = eye
    d = Vector(target) - Vector(eye)
    cam.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()


def render(g, ob, path, mode='front', width=7.0, dual=False, res=(1280, 720), lens=35.0, setup=True):
    scn = setup_preview(g, width, dual) if setup else g['get_scene']()
    cam = bpy.data.objects['HTSG_Cam']; cd = cam.data
    cd.lens = lens; cd.sensor_width = 36.0; cd.clip_start = 0.1; cd.clip_end = 1500.0
    bb = [ob.matrix_world @ Vector(c) for c in ob.bound_box]
    ys = [v.y for v in bb]; zs = [v.z for v in bb]
    top = max(zs); wid = max(ys) - min(ys)
    cy = 0.5 * (min(ys) + max(ys))
    hfov = 36.0 / lens; vfov = hfov * res[1] / res[0]
    scn.render.resolution_x, scn.render.resolution_y = res
    scn.render.filepath = path
    drv_y = -0.375 * width if dual else -0.25 * width           # centre of the left lane (dual: the left lane of the approaching carriageway)
    zc = 0.5 * (top + 0.45)
    if mode == 'front':
        dist = max(wid * 1.1 / hfov, (top - 0.0) * 1.2 / vfov)
        _aim(cam, (dist, cy, zc), (0, cy, zc))
    elif mode == 'angle':
        dist = max(wid * 1.25 / hfov, top * 1.8 / vfov)
        a = math.radians(35)
        _aim(cam, (dist * math.cos(a), cy - dist * math.sin(a), 3.5), (0, cy * 0.5, zc * 0.85))
    elif mode == 'back':
        dist = max(wid * 1.25 / hfov, top * 1.8 / vfov)
        a = math.radians(145)
        _aim(cam, (dist * math.cos(a), cy + dist * math.sin(a) * 0.9, 3.5), (0, cy * 0.5, zc * 0.85))
    elif mode == 'side':
        _aim(cam, (0.0, -40.0, 4.0), (0.0, 0.0, 4.5))
    elif mode == 'driver':
        _aim(cam, (60.0, drv_y, 2.3), (0, cy, zc + 1.0))
    elif mode == 'driver_near':
        _aim(cam, (25.0, drv_y, 2.3), (0, cy, zc + 1.0))
    elif mode == 'driver_far':
        _aim(cam, (150.0, drv_y, 2.3), (0, cy, zc + 1.0))
    scn.camera = cam
    bpy.ops.render.render(write_still=True, scene=scn.name)
    return path
