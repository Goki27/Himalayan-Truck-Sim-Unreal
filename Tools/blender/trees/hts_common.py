# shared Blender helpers (Blender's own Python): preview materials and a 4 view turntable montage
import bpy, math, mathutils, os

def clear():
    bpy.ops.wm.read_factory_settings(use_empty=True)

def img(path, nonc=False):
    i = bpy.data.images.load(path, check_existing=True)
    if nonc: i.colorspace_settings.name = 'Non-Color'
    return i

def foliage_mat(name, diffuse, normal=None, alpha_from_diffuse=True, alpha_img=None, tint=(1, 1, 1), double=True):
    m = bpy.data.materials.new(name); m.use_nodes = True
    nt = m.node_tree; nt.nodes.clear()
    out = nt.nodes.new('ShaderNodeOutputMaterial'); bs = nt.nodes.new('ShaderNodeBsdfPrincipled')
    nt.links.new(bs.outputs['BSDF'], out.inputs['Surface'])
    t = nt.nodes.new('ShaderNodeTexImage'); t.image = img(diffuse)
    mix = nt.nodes.new('ShaderNodeMix'); mix.data_type = 'RGBA'; mix.blend_type = 'MULTIPLY'; mix.inputs[0].default_value = 1.0; mix.inputs[7].default_value = (tint[0], tint[1], tint[2], 1)
    nt.links.new(t.outputs['Color'], mix.inputs[6]); nt.links.new(mix.outputs[2], bs.inputs['Base Color'])
    if alpha_img:
        a = nt.nodes.new('ShaderNodeTexImage'); a.image = img(alpha_img, True)
        nt.links.new(a.outputs['Color'], bs.inputs['Alpha'])
    elif alpha_from_diffuse:
        nt.links.new(t.outputs['Alpha'], bs.inputs['Alpha'])
    if normal:
        n = nt.nodes.new('ShaderNodeTexImage'); n.image = img(normal, True)
        nm = nt.nodes.new('ShaderNodeNormalMap'); nt.links.new(n.outputs['Color'], nm.inputs['Color']); nt.links.new(nm.outputs['Normal'], bs.inputs['Normal'])
    bs.inputs['Roughness'].default_value = 0.8
    try: bs.inputs['Specular IOR Level'].default_value = 0.2
    except Exception: pass
    if hasattr(m, 'blend_method'):
        try: m.blend_method = 'CLIP'
        except Exception: pass
    m.use_backface_culling = not double
    return m

def bark_mat(name, diffuse, normal=None, tint=(1, 1, 1)):
    return foliage_mat(name, diffuse, normal, alpha_from_diffuse=False, tint=tint)

def bbox_of(objs):
    mn = mathutils.Vector((1e9,) * 3); mx = mathutils.Vector((-1e9,) * 3)
    for o in objs:
        for c in o.bound_box:
            w = o.matrix_world @ mathutils.Vector(c)
            mn = mathutils.Vector((min(mn[i], w[i]) for i in range(3))); mx = mathutils.Vector((max(mx[i], w[i]) for i in range(3)))
    return mn, mx

def render_views(objs, outpng, views=4, res=(420, 640), samples=24, bg=(0.62, 0.72, 0.85), height_hint=None, ground=True):
    """renders `views` angles of the objects (already in the scene) and tiles them into one PNG"""
    scn = bpy.context.scene
    for eng in ('BLENDER_EEVEE', 'BLENDER_EEVEE_NEXT', 'CYCLES'):
        try: scn.render.engine = eng; break
        except Exception: continue
    if scn.render.engine == 'CYCLES':
        scn.cycles.samples = samples; scn.cycles.device = 'CPU'
    else:
        try: scn.eevee.taa_render_samples = samples
        except Exception: pass
    scn.render.resolution_x, scn.render.resolution_y = res; scn.render.resolution_percentage = 100
    scn.render.image_settings.file_format = 'PNG'
    scn.view_settings.view_transform = 'Standard'
    w = bpy.data.worlds.new('w'); w.use_nodes = True; scn.world = w
    bgn = w.node_tree.nodes['Background']; bgn.inputs[0].default_value = (bg[0], bg[1], bg[2], 1); bgn.inputs[1].default_value = 1.0
    mn, mx = bbox_of(objs)
    h = max(mx.z, 1.0) if height_hint is None else height_hint
    c = mathutils.Vector(((mn.x + mx.x) / 2, (mn.y + mx.y) / 2, h * 0.5))
    if ground:
        bpy.ops.mesh.primitive_plane_add(size=h * 8, location=(c.x, c.y, 0.0)); g = bpy.context.object; g.name = 'ground_preview'
        gm = bpy.data.materials.new('g'); gm.diffuse_color = (0.25, 0.22, 0.15, 1); g.data.materials.append(gm)
    sun = bpy.data.lights.new('sun', 'SUN'); sun.energy = 4.0
    so = bpy.data.objects.new('sun', sun); scn.collection.objects.link(so); so.rotation_euler = (math.radians(50), math.radians(10), math.radians(35))
    cam = bpy.data.cameras.new('cam'); cam.lens = 70; cam.clip_end = 2000
    co = bpy.data.objects.new('cam', cam); scn.collection.objects.link(co); scn.camera = co
    dist = h * 2.6
    tiles = []
    tmp = os.path.dirname(outpng)
    for v in range(views):
        a = math.radians(v * (360.0 / views) + 20)
        co.location = (c.x + math.cos(a) * dist, c.y + math.sin(a) * dist, h * 0.5 + h * 0.08)
        d = c - co.location; co.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()
        p = os.path.join(tmp, '_v%d.png' % v); scn.render.filepath = p
        bpy.ops.render.render(write_still=True); tiles.append(p)
    import numpy as np
    arrs = []
    for p in tiles:
        i = bpy.data.images.load(p); a = np.array(i.pixels[:]).reshape(i.size[1], i.size[0], 4); arrs.append(a); bpy.data.images.remove(i)
        os.remove(p)
    m = np.concatenate(arrs, axis=1)
    out = bpy.data.images.new('montage', m.shape[1], m.shape[0]); out.pixels = m.ravel().tolist(); out.filepath_raw = outpng; out.file_format = 'PNG'; out.save()
    return outpng

def render_row(objs, outpng, H, spacing, spins=(0.0, 1.1), res=(1500, 640), samples=16, bg=(0.62, 0.72, 0.85)):
    """objs stand in a row along x (their own spacing), the camera looks along +y from far away; one image per spin (rotation of the objects about z), tiled below each other"""
    import numpy as np
    scn = bpy.context.scene
    for eng in ('BLENDER_EEVEE', 'BLENDER_EEVEE_NEXT', 'CYCLES'):
        try: scn.render.engine = eng; break
        except Exception: continue
    scn.render.resolution_x, scn.render.resolution_y = res; scn.render.resolution_percentage = 100
    scn.view_settings.view_transform = 'Standard'
    w = bpy.data.worlds.new('w'); w.use_nodes = True; scn.world = w
    b = w.node_tree.nodes['Background']; b.inputs[0].default_value = (bg[0], bg[1], bg[2], 1); b.inputs[1].default_value = 1.0
    sun = bpy.data.lights.new('sun', 'SUN'); sun.energy = 4.0
    so = bpy.data.objects.new('sun', sun); scn.collection.objects.link(so); so.rotation_euler = (math.radians(55), math.radians(10), math.radians(-35))
    cam = bpy.data.cameras.new('cam'); cam.lens = 85; cam.clip_end = 3000
    co = bpy.data.objects.new('cam', cam); scn.collection.objects.link(co); scn.camera = co
    xs = [o.location.x for o in objs]
    cx = (min(xs) + max(xs)) / 2
    width = (max(xs) - min(xs)) + H * 0.9
    dist = max(width * 85 / 36.0 * 1.05, H * 1.35 / (36.0 * res[1] / res[0] / 85.0))
    co.location = (cx, -dist, H * 0.5); co.rotation_euler = (math.radians(90), 0, 0)
    tiles = []
    for k, sp in enumerate(spins):
        for o in objs: o.rotation_euler = (0, 0, sp)
        p = os.path.join(os.path.dirname(outpng), '_r%d.png' % k); scn.render.filepath = p
        bpy.ops.render.render(write_still=True); tiles.append(p)
    arrs = []
    for p in tiles:
        i = bpy.data.images.load(p); a = np.array(i.pixels[:]).reshape(i.size[1], i.size[0], 4); arrs.append(a); bpy.data.images.remove(i); os.remove(p)
    m = np.concatenate(arrs[::-1], axis=0)
    out = bpy.data.images.new('montage', m.shape[1], m.shape[0]); out.pixels = m.ravel().tolist(); out.filepath_raw = outpng; out.file_format = 'PNG'; out.save()
    for o in objs: o.rotation_euler = (0, 0, 0)

def flat_copy(m):
    """an emission-only copy of a preview material (colour straight from the texture, alpha kept): the albedo for the billboard atlas"""
    f = bpy.data.materials.new(m.name + '_flat'); f.use_nodes = True
    nt = f.node_tree; nt.nodes.clear()
    src = None
    for n in m.node_tree.nodes:
        if n.bl_idname == 'ShaderNodeTexImage' and n.image and n.image.colorspace_settings.name != 'Non-Color' and src is None: src = n.image
    out = nt.nodes.new('ShaderNodeOutputMaterial')
    t = nt.nodes.new('ShaderNodeTexImage'); t.image = src
    em = nt.nodes.new('ShaderNodeEmission'); nt.links.new(t.outputs['Color'], em.inputs['Color'])
    tr = nt.nodes.new('ShaderNodeBsdfTransparent'); mx = nt.nodes.new('ShaderNodeMixShader')
    nt.links.new(t.outputs['Alpha'], mx.inputs['Fac']); nt.links.new(tr.outputs[0], mx.inputs[1]); nt.links.new(em.outputs[0], mx.inputs[2]); nt.links.new(mx.outputs[0], out.inputs['Surface'])
    try: f.surface_render_method = 'DITHERED'
    except Exception: pass
    return f

def bake_view_atlas(objs, H, path, views=2, size=(512, 1024), samples=48, shade=(0.55, 1.0)):
    """renders the objects flat (albedo only) along +y and along -x with an orthographic camera; two views side by side -> one RGBA PNG (views * size[0] wide).
    Colour is spread into the transparent texels (no dark fringes in the mips), the alpha is firmed up (a far tree is a solid shape), the lower, inner part is darker."""
    import numpy as np
    scn = bpy.context.scene
    saved = []
    for o in objs:
        for s in o.material_slots:
            saved.append((s, s.material)); s.material = flat_copy(s.material)
    for eng in ('BLENDER_EEVEE', 'BLENDER_EEVEE_NEXT', 'CYCLES'):
        try: scn.render.engine = eng; break
        except Exception: continue
    try: scn.eevee.taa_render_samples = samples
    except Exception: pass
    scn.render.film_transparent = True
    scn.render.resolution_x, scn.render.resolution_y = size; scn.render.resolution_percentage = 100
    scn.view_settings.view_transform = 'Standard'
    w = bpy.data.worlds.new('w'); w.use_nodes = True; scn.world = w
    cam = bpy.data.cameras.new('bcam'); cam.type = 'ORTHO'; cam.ortho_scale = H; cam.clip_end = 1000
    co = bpy.data.objects.new('bcam', cam); scn.collection.objects.link(co); scn.camera = co
    D = H * 2.0
    poses = [((0, -D, H / 2), (math.radians(90), 0, 0)), ((D, 0, H / 2), (math.radians(90), 0, math.radians(90)))]
    arrs = []
    for k in range(views):
        co.location, co.rotation_euler = poses[k]
        p = path + '_view%d.png' % k; scn.render.filepath = p
        bpy.ops.render.render(write_still=True)
        i = bpy.data.images.load(p); a = np.array(i.pixels[:], dtype=np.float32).reshape(i.size[1], i.size[0], 4); bpy.data.images.remove(i); os.remove(p)
        arrs.append(a)
    for s, m in saved: s.material = m
    bpy.data.objects.remove(co, do_unlink=True)
    h, wd = arrs[0].shape[:2]
    for a in arrs:
        al = a[:, :, 3]
        # spread the colour of the opaque texels into the transparent ones
        rgb = a[:, :, :3].copy(); have = al > 0.2
        for _ in range(8):
            for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                sh = np.roll(np.roll(rgb, dy, 0), dx, 1); shm = np.roll(np.roll(have, dy, 0), dx, 1)
                take = (~have) & shm
                rgb[take] = sh[take]; have = have | take
        a[:, :, :3] = rgb
        t = np.clip((al - 0.08) / (0.40 - 0.08), 0, 1); a[:, :, 3] = t * t * (3 - 2 * t)          # smoothstep: firm silhouette
        zz = np.linspace(0.0, 1.0, h)[::-1][:, None]                                                   # row 0 of a Blender image is the bottom: zz = 0 at the bottom
        zz = np.linspace(0.0, 1.0, h)[:, None]
        g = shade[0] + (shade[1] - shade[0]) * np.clip(zz / 0.7, 0, 1)
        a[:, :, :3] *= g[:, :, None]
    m = np.concatenate(arrs, axis=1)
    out = bpy.data.images.new('atlas', m.shape[1], m.shape[0], alpha=True); out.pixels = m.ravel().tolist(); out.filepath_raw = path; out.file_format = 'PNG'; out.save()
    return path
