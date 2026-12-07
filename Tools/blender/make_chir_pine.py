# blender -b --factory-startup -P Tools/blender/make_chir_pine.py : five chir pines from the Meshy tree (105): its trunk and branches kept, its shard leaves replaced by cards of the
# producer's needle picture (106), their bark (107) on the wood. 10 m native height (the forest placer scales 1.5 .. 2.3). FBX per variant and LOD, textures, stats, a preview.
import bpy, bmesh, glob, json, math, os, random
import numpy as np
from mathutils import Vector, Matrix

DROP = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim 5.9/AssetDrop/'
OUT = 'D:/HimalayanTruckSim_UE/claude_temp/pine/out/'
HEIGHT = 10.0
os.makedirs(OUT, exist_ok=True)


def textures():
    """Needle cut-out with the leaf colour bled under the clear pixels (else mip maps pull in the background), 1024; bark 1024."""
    out = {}
    for name, pattern, size in (('T_ChirPine_Needle', '106_*/*_2.png', 1024), ('T_ChirPine_Bark', '107_*/*_2.png', 1024)):
        img = bpy.data.images.load(glob.glob(DROP + pattern)[0])
        img.scale(size, size)
        a = np.array(img.pixels[:], dtype=np.float32).reshape(size, size, 4)
        if 'Needle' in name:
            solid = a[..., 3] > 0.5
            mean = a[solid][:, :3].mean(axis=0)
            filled, rgb = solid.copy(), a[..., :3].copy()
            for _ in range(48):
                for ax, step in ((0, 1), (0, -1), (1, 1), (1, -1)):
                    grow = ~filled & np.roll(filled, step, ax)
                    rgb[grow] = np.roll(rgb, step, ax)[grow]
                    filled |= grow
            rgb[~filled] = mean
            a[..., :3] = rgb
        o = bpy.data.images.new(name, size, size, alpha=True)
        o.pixels.foreach_set(a.ravel())
        o.filepath_raw = OUT + name + '.png'; o.file_format = 'PNG'; o.save()
        out[name] = o
    return out


def material(name, image, cut):
    m = bpy.data.materials.new(name); m.use_nodes = True
    n = m.node_tree.nodes; b = n['Principled BSDF']; b.inputs['Roughness'].default_value = 0.85
    t = n.new('ShaderNodeTexImage'); t.image = image
    m.node_tree.links.new(t.outputs['Color'], b.inputs['Base Color'])
    if cut:
        clip = n.new('ShaderNodeMath'); clip.operation = 'GREATER_THAN'; clip.inputs[1].default_value = 0.3
        m.node_tree.links.new(t.outputs['Alpha'], clip.inputs[0])
        m.node_tree.links.new(clip.outputs[0], b.inputs['Alpha'])
    return m


def source():
    """The wood (brown faces) as a mesh, and the centres of the green faces, both scaled to HEIGHT with the trunk foot at the origin."""
    bpy.ops.import_scene.gltf(filepath=glob.glob(DROP + '105_*/*.glb')[0])
    o = next(x for x in bpy.context.scene.objects if x.type == 'MESH')
    me = o.data; M = o.matrix_world.copy()
    me.transform(M); o.matrix_world = Matrix()
    zs = [v.co.z for v in me.vertices]; lo, hi = min(zs), max(zs)
    foot = [v.co for v in me.vertices if v.co.z < lo + (hi - lo) * 0.03]
    base = Vector((sum(p.x for p in foot) / len(foot), sum(p.y for p in foot) / len(foot), lo))
    me.transform(Matrix.Scale(HEIGHT / (hi - lo), 4) @ Matrix.Translation(-base))
    img = next(n.image for n in me.materials[0].node_tree.nodes if n.type == 'TEX_IMAGE' and n.outputs['Color'].links and n.outputs['Color'].links[0].to_socket.name == 'Base Color')
    w, h = img.size; px = np.array(img.pixels[:], dtype=np.float32)
    uv = me.uv_layers.active.data
    leaf, centres = set(), []
    for p in me.polygons:
        u = sum(uv[i].uv.x for i in p.loop_indices) / p.loop_total
        v = sum(uv[i].uv.y for i in p.loop_indices) / p.loop_total
        k = (int(v % 1 * (h - 1)) * w + int(u % 1 * (w - 1))) * 4
        if px[k + 1] > px[k] * 1.04 and p.center.z > HEIGHT * 0.4:
            leaf.add(p.index); centres.append(p.center.copy())
    bm = bmesh.new(); bm.from_mesh(me); bm.faces.ensure_lookup_table()
    bmesh.ops.delete(bm, geom=[bm.faces[i] for i in leaf], context='FACES')
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.002)
    wood = bpy.data.meshes.new('wood'); bm.to_mesh(wood); bm.free()
    bpy.data.objects.remove(o)
    return wood, centres


def bark_uv(me):
    """Cylinder UVs round the trunk axis: bark repeats every 1.2 m up and twice round."""
    uv = me.uv_layers.active or me.uv_layers.new()
    while len(me.uv_layers) > 1:
        me.uv_layers.remove(me.uv_layers[1] if me.uv_layers[1] != uv else me.uv_layers[0])
    uv = me.uv_layers[0]; uv.name = 'UVMap'
    for p in me.polygons:
        angles = [math.atan2(me.vertices[me.loops[i].vertex_index].co.y, me.vertices[me.loops[i].vertex_index].co.x) / (2 * math.pi) for i in p.loop_indices]
        for i, a in zip(p.loop_indices, angles):
            if max(angles) - a > 0.5:
                a += 1.0
            uv.data[i].uv = (a * 2.0, me.vertices[me.loops[i].vertex_index].co.z / 1.2)


def pole(me, sides, rings):
    """Far-version trunk: a tapered tube along the real trunk's own centre and thickness (decimating the many small wood pieces bent and spiked it)."""
    pts = []
    for z in (0.0, 1.0, 2.5, 4.0, 5.0):
        ring = [v.co for v in me.vertices if abs(v.co.z - z) < 0.3]
        c = sum(ring, Vector()) / len(ring)
        pts.append((z, c.x, c.y, sum(math.hypot(p.x - c.x, p.y - c.y) for p in ring) / len(ring)))
    top = HEIGHT * 0.9
    pts.append((top, pts[-1][1] * 0.5, pts[-1][2] * 0.5, pts[-1][3] * 0.25))
    pts = pts[:1] + pts[len(pts) - rings + 1:] if rings < len(pts) else pts
    verts, faces = [], []
    for z, x, y, r in pts:
        verts += [(x + r * math.cos(2 * math.pi * i / sides), y + r * math.sin(2 * math.pi * i / sides), z) for i in range(sides)]
    for k in range(len(pts) - 1):
        for i in range(sides):
            a, b = k * sides + i, k * sides + (i + 1) % sides
            faces.append((a, b, b + sides, a + sides))
    o = bpy.data.meshes.new('pole'); o.from_pydata(verts, [], faces)
    for p in o.polygons:
        p.use_smooth = True
    bark_uv(o)
    return o


def clusters(centres, cell):
    grid = {}
    for c in centres:
        grid.setdefault((int(c.x // cell), int(c.y // cell), int(c.z // cell)), []).append(c)
    return [sum(v, Vector()) / len(v) for k, v in sorted(grid.items()) if len(v) > 8]


def cards(points, seed, size, per, stretch):
    """Needle cards: each tuft's twig starts a little toward the trunk and the needles spread outward; `per` cards turned round that axis."""
    rng = random.Random(seed)
    verts, faces, uvs, normals = [], [], [], []
    crown = sum(points, Vector()) / len(points)
    for c in points:
        c = Vector((c.x * stretch, c.y * stretch, c.z))
        out = Vector((c.x, c.y, 0)).normalized() if (c.x or c.y) else Vector((1, 0, 0))
        axis = (out + Vector((rng.uniform(-0.3, 0.3), rng.uniform(-0.3, 0.3), rng.uniform(0.1, 0.7)))).normalized()
        s = size * rng.uniform(0.85, 1.2)
        side0 = axis.orthogonal().normalized()
        for k in range(per):
            side = Matrix.Rotation(math.pi * (k + rng.uniform(-0.15, 0.15)) / per, 3, axis) @ side0
            start = c - axis * s * 0.55
            n = len(verts)
            verts += [start - side * s / 2, start + side * s / 2, start + side * s / 2 + axis * s, start - side * s / 2 + axis * s]
            faces.append((n, n + 1, n + 2, n + 3))
            uvs += [(0, 0), (1, 0), (1, 1), (0, 1)]
            for v in verts[n:]:                                    # normals out from the crown's middle: the tuft is lit like a soft volume, not like flat paper
                normals.append(((v - crown).normalized() * 0.8 + Vector((0, 0, 0.35))).normalized())
    me = bpy.data.meshes.new('needles')
    me.from_pydata(verts, [], faces)
    layer = me.uv_layers.new(name='UVMap')
    for i, uv in enumerate(uvs):
        layer.data[i].uv = uv
    for p in me.polygons:
        p.use_smooth = True
    me.normals_split_custom_set_from_vertices(normals)
    return me


def obj(name, me, mat):
    me.materials.clear(); me.materials.append(mat)
    o = bpy.data.objects.new(name, me); bpy.context.scene.collection.objects.link(o)
    return o


def tris(o):
    o.data.calc_loop_triangles()
    return len(o.data.loop_triangles)


bpy.ops.wm.read_factory_settings(use_empty=True)
tex = textures()
wood, centres = source()
bark_uv(wood)
bark = material('M_ChirPine_Bark', tex['T_ChirPine_Bark'], False)
needle = material('M_ChirPine_Needle', tex['T_ChirPine_Needle'], True)
stats = {'height_m': HEIGHT, 'variants': {}}
# LOD: (cluster cell m, card size m, cards per cluster, trunk: None = the whole model wood, else (sides, rings) of a tube)
LODS = [(0.42, 0.85, 3, None), (0.65, 1.15, 2, (7, 6)), (1.1, 1.8, 2, (4, 3))]
rng = random.Random(7)
for v in range(1, 6):
    turn = Matrix.Rotation(rng.uniform(0, 2 * math.pi), 4, 'Z')
    stretch = rng.uniform(0.85, 1.15)
    stats['variants'][v] = []
    ring = [co.co for co in wood.vertices if abs(co.co.z - 1.0) < 0.3]           # the trunk a bumper meets, about 1 m up
    mid = sum(ring, Vector()) / len(ring)
    at = turn @ Vector((mid.x * stretch, mid.y * stretch, 0))
    stats.setdefault('trunk', {})[v] = [round(at.x, 3), round(at.y, 3), round(stretch * sum(math.hypot(p.x - mid.x, p.y - mid.y) for p in ring) / len(ring), 3)]
    for lod, (cell, size, per, tube) in enumerate(LODS):
        me = wood.copy() if tube is None else pole(wood, *tube)
        me.transform(Matrix.Diagonal((stretch, stretch, 1, 1)))
        trunk = obj('wood', me, bark)
        leaves = obj('needles', cards(clusters(centres, cell), v * 10 + lod, size, per, stretch), needle)
        name = 'CHIR_%02d_LOD%d' % (v, lod)
        for o in (trunk, leaves):
            o.data.transform(turn)
        stats['variants'][v].append(tris(trunk) + tris(leaves))
        bpy.ops.object.select_all(action='DESELECT'); trunk.select_set(True); leaves.select_set(True)
        bpy.context.view_layer.objects.active = trunk
        bpy.ops.object.join()
        trunk.name = name; trunk.data.name = name
        bpy.ops.export_scene.fbx(filepath=OUT + name + '.fbx', use_selection=True, mesh_smooth_type='FACE', apply_scale_options='FBX_SCALE_ALL', axis_forward='-Y', axis_up='Z', path_mode='STRIP')
        if v == 1:
            trunk.location.x = lod * 7.0
        else:
            bpy.data.objects.remove(trunk)
json.dump(stats, open(OUT + 'stats.json', 'w'))
print('PINE', stats)
assert all(0.05 < t[2] < 0.4 for t in stats['trunk'].values()) and all(n[2] < n[1] < n[0] <= 13000 for n in stats['variants'].values())
print('PINE tufts', len(clusters(centres, 0.42)), 'lowest', round(min(p.z for p in clusters(centres, 0.42)), 2))

# preview: LOD0, LOD1, LOD2 side by side
s = bpy.context.scene
s.render.engine = 'BLENDER_EEVEE'; s.render.resolution_x, s.render.resolution_y = 1500, 900
s.view_settings.view_transform = 'Standard'
w = bpy.data.worlds.new('w'); s.world = w; w.use_nodes = True
bg = w.node_tree.nodes['Background']; bg.inputs['Color'].default_value = (0.55, 0.62, 0.75, 1); bg.inputs['Strength'].default_value = 0.9
sun = bpy.data.objects.new('sun', bpy.data.lights.new('sun', 'SUN')); sun.data.energy = 3; sun.rotation_euler = (math.radians(50), 0, math.radians(30)); s.collection.objects.link(sun)
cam = bpy.data.objects.new('cam', bpy.data.cameras.new('cam')); cam.data.type = 'ORTHO'; cam.data.ortho_scale = 19.0
cam.location = (7.0, -40, 5.2); cam.rotation_euler = (math.radians(90), 0, 0); s.collection.objects.link(cam); s.camera = cam
s.render.filepath = OUT + 'preview.png'
bpy.ops.render.render(write_still=True)
print('PINE done')
