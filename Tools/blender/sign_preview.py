"""Preview renders of the sign kit (Blender, EEVEE), exec'd after make_road_signs.py:  g = namespace of make_road_signs.
    P = setup_preview(g)            # sets the scene HTS_Signs up (world, sun, ground, camera)
    render(g, ob, path, 'front'|'angle'|'back'|'driver'|'close', res=(1280, 720))"""
import bpy, math, os
from mathutils import Vector


def _mat(name, rgb, rough=0.9, metal=0.0):
    m = bpy.data.materials.get(name)
    if m is None:
        m = bpy.data.materials.new(name); m.use_nodes = True
    b = m.node_tree.nodes.get('Principled BSDF')
    b.inputs['Base Color'].default_value = (*rgb, 1.0); b.inputs['Roughness'].default_value = rough; b.inputs['Metallic'].default_value = metal
    m.diffuse_color = (*rgb, 1.0)
    return m


def setup_preview(g):
    scn = g['get_scene']()
    scn.render.engine = 'BLENDER_EEVEE'
    try:
        scn.eevee.taa_render_samples = 24
    except Exception:
        pass
    scn.render.image_settings.file_format = 'PNG'
    scn.view_settings.view_transform = 'Standard'
    scn.view_settings.look = 'None'
    # world
    w = bpy.data.worlds.get('HTS_Sign_World') or bpy.data.worlds.new('HTS_Sign_World')
    try:
        w.use_nodes = True
        bg = w.node_tree.nodes.get('Background')
        bg.inputs['Color'].default_value = (0.42, 0.55, 0.75, 1.0); bg.inputs['Strength'].default_value = 1.0
    except Exception:
        w.color = (0.42, 0.55, 0.75)
    scn.world = w
    # sun
    if 'HTS_Sun' not in bpy.data.objects:
        ld = bpy.data.lights.new('HTS_Sun', 'SUN'); ld.energy = 3.2; ld.angle = math.radians(2.0)
        so = bpy.data.objects.new('HTS_Sun', ld); scn.collection.objects.link(so)
        so.rotation_euler = (math.radians(52), math.radians(8), math.radians(115))
    # ground + road
    if 'HTS_Ground' not in bpy.data.objects:
        me = bpy.data.meshes.new('HTS_Ground')
        me.from_pydata([(-80, -60, 0), (120, -60, 0), (120, 60, 0), (-80, 60, 0)], [], [(0, 1, 2, 3)])
        me.materials.append(_mat('HTS_Prev_Grass', (0.10, 0.17, 0.05)))
        go = bpy.data.objects.new('HTS_Ground', me); scn.collection.objects.link(go)
        me2 = bpy.data.meshes.new('HTS_Road')
        me2.from_pydata([(-80, 6.5, 0.02), (120, 6.5, 0.02), (120, 13.5, 0.02), (-80, 13.5, 0.02)], [], [(0, 1, 2, 3)])
        me2.materials.append(_mat('HTS_Prev_Asphalt', (0.035, 0.035, 0.04), 0.8))
        ro = bpy.data.objects.new('HTS_Road', me2); scn.collection.objects.link(ro)
        me3 = bpy.data.meshes.new('HTS_Line')
        me3.from_pydata([(-80, 9.95, 0.03), (120, 9.95, 0.03), (120, 10.05, 0.03), (-80, 10.05, 0.03)], [], [(0, 1, 2, 3)])
        me3.materials.append(_mat('HTS_Prev_Line', (0.6, 0.55, 0.1)))
        lo = bpy.data.objects.new('HTS_Line', me3); scn.collection.objects.link(lo)
    if 'HTS_Cam' not in bpy.data.objects:
        cd = bpy.data.cameras.new('HTS_Cam'); co = bpy.data.objects.new('HTS_Cam', cd); scn.collection.objects.link(co)
    scn.camera = bpy.data.objects['HTS_Cam']
    return scn


def _aim(cam, eye, target):
    cam.location = eye
    d = Vector(target) - Vector(eye)
    cam.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()


def render(g, ob, path, mode='front', res=(1280, 720), lens=40.0):
    scn = setup_preview(g)
    cam = bpy.data.objects['HTS_Cam']; cd = cam.data
    cd.lens = lens; cd.sensor_width = 36.0; cd.clip_start = 0.1; cd.clip_end = 500.0
    bb = [ob.matrix_world @ Vector(c) for c in ob.bound_box]
    xs = [v.x for v in bb]; ys = [v.y for v in bb]; zs = [v.z for v in bb]
    # the board = upper part: use the part above 1.4 m for framing
    top = max(zs); cy = 0.5 * (min(ys) + max(ys)); wid = max(ys) - min(ys)
    board_z0 = 2.0; zc = 0.5 * (board_z0 + top)
    hgt = top - board_z0
    scn.render.resolution_x, scn.render.resolution_y = res
    scn.render.filepath = path
    if mode == 'front':
        dist = max(wid * 1.15 / (36.0 / lens) * 1.0, hgt * 1.4 / (36.0 / lens * res[1] / res[0]))
        _aim(cam, (dist, cy, zc), (0, cy, zc))
    elif mode == 'close':
        dist = max(wid * 0.62 / (36.0 / lens), hgt * 0.75 / (36.0 / lens * res[1] / res[0]))
        _aim(cam, (dist, cy, zc), (0, cy, zc))
    elif mode == 'angle':
        dist = max(wid * 1.5 / (36.0 / lens), hgt * 2.2 / (36.0 / lens * res[1] / res[0]))
        a = math.radians(32)
        _aim(cam, (dist * math.cos(a), cy + dist * math.sin(a) * 0.9, zc * 0.55 + 0.6), (0, cy, zc * 0.55))
    elif mode == 'back':
        dist = max(wid * 1.5 / (36.0 / lens), hgt * 2.2 / (36.0 / lens * res[1] / res[0]))
        a = math.radians(150)
        _aim(cam, (dist * math.cos(a), cy + dist * math.sin(a) * 0.9, zc * 0.55 + 0.6), (0, cy, zc * 0.55))
    elif mode == 'driver':
        # a driver on the left lane (road centre at y = +10, the driver's left is -y), 45 m before the sign, eye 1.9 m (truck cab)
        _aim(cam, (45.0, 10.0 - 1.75, 1.9), (0, cy, zc))
    elif mode == 'driver_near':
        _aim(cam, (22.0, 10.0 - 1.75, 1.9), (0, cy, zc))
    scn.camera = cam
    bpy.ops.render.render(write_still=True, scene=scn.name)
    return path
