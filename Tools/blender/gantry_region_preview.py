"""Renders of the REGION gantries (kit based, Tools/roads/gen_gantries.py) on the real carved ground and roads, the way Unreal places them: every instance row of gantry_instances.json becomes a linked copy of its mesh at
location (x, -y, z), rotation Z = -yaw, scale (sx, sy, sz) (game axes x east / y south are left-handed like Unreal: Blender y = -game y), so the picture shows exactly what the file says.
Run inside Blender after exporting a context with Tools/roads/export_gantry_region_context.py:
    P = {'__name__': 'gantry_region_preview'}; exec(open(PATH).read(), P)
    ctx = json.load(open('.../context_G0001.json')); P['build'](ctx, SIGN_KIT_DIR, GANTRY_KIT_DIR); P['render'](ctx, path, 'driver60' | 'driver25' | 'driver120' | 'aerial' | 'aerial_back' | 'board')
    P['cleanup']()    # removes the work scene and the meshes it imported (the rest of the open Blender file is not touched)"""
import bpy, json, math, os, re
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__)) if '__file__' in globals() else 'D:/HimalayanTruckSim_UE/HimalayanTruckSim/Tools/blender'
CX = {'__name__': 'gantry_context'}
exec(compile(open(os.path.join(HERE, 'gantry_context.py'), encoding='utf-8').read(), 'gantry_context.py', 'exec'), CX)
SCENE = 'HTS_GantryRegion'
MAT_DEF = {'M_HTS_Sign_Green': ((0.00, 0.145, 0.055), 0.0, 0.55), 'M_HTS_Sign_White': ((0.82, 0.82, 0.78), 0.0, 0.45), 'M_HTS_Sign_Metal': ((0.42, 0.43, 0.45), 0.85, 0.42),
           'M_HTS_Sign_Yellow': ((0.85, 0.60, 0.02), 0.0, 0.5), 'M_HTS_Sign_Black': ((0.02, 0.02, 0.02), 0.0, 0.6)}
_imported = set()


def get_scene():
    scn = bpy.data.scenes.get(SCENE) or bpy.data.scenes.new(SCENE)
    scn.unit_settings.system = 'METRIC'; scn.unit_settings.scale_length = 1.0
    return scn


def canon_mat(name):
    base = re.sub(r'\.\d{3}$', '', name)
    m = bpy.data.materials.get(base)
    if m is None:
        rgb, metal, rough = MAT_DEF.get(base, ((0.5, 0.5, 0.5), 0.0, 0.5))
        m = bpy.data.materials.new(base); m.use_nodes = True
        b = m.node_tree.nodes.get('Principled BSDF')
        b.inputs['Base Color'].default_value = (*rgb, 1.0); b.inputs['Metallic'].default_value = metal; b.inputs['Roughness'].default_value = rough
        m.diffuse_color = (*rgb, 1.0)
    return m


def import_mesh(name, dirs, scn):
    """The mesh `name` from the first folder that has <name>.fbx; materials replaced by the canonical M_HTS_Sign_* ones. Returns the mesh datablock (kept for the instances)."""
    ex = bpy.data.meshes.get('R_' + name)
    if ex is not None: return ex
    path = next((os.path.join(d, name + '.fbx') for d in dirs if os.path.exists(os.path.join(d, name + '.fbx'))), None)
    if path is None: raise RuntimeError('no FBX for ' + name)
    vl = scn.view_layers[0]
    before = set(bpy.data.objects.keys()); before_mats = set(bpy.data.materials.keys())
    with bpy.context.temp_override(scene=scn, view_layer=vl):
        bpy.ops.import_scene.fbx(filepath=path, axis_forward='-Y', axis_up='Z', use_manual_orientation=True)
    new = [bpy.data.objects[n] for n in bpy.data.objects.keys() if n not in before]
    ms = [o for o in new if o.type == 'MESH']
    me = ms[0].data
    for i in range(len(me.materials)):
        me.materials[i] = canon_mat(me.materials[i].name)
    me.name = 'R_' + name
    for o in new: bpy.data.objects.remove(o, do_unlink=True)
    for n in list(bpy.data.materials.keys()):
        if n not in before_mats and bpy.data.materials[n].users == 0: bpy.data.materials.remove(bpy.data.materials[n])
    return me


def build(ctx, sign_kit_dir, gantry_kit_dir):
    """Terrain, roads, pads and the gantry of the context file (instance rows -> linked copies of the kit meshes)."""
    scn = get_scene()
    CX['clear_context'](scn)
    for o in list(scn.objects):
        if o.name.startswith('HTSR_'): bpy.data.objects.remove(o, do_unlink=True)
    CX['build_ground'](scn, ctx)
    n = 0
    for mesh, rows in ctx['rows'].items():
        me = import_mesh(mesh, [gantry_kit_dir, sign_kit_dir], scn)
        for r in rows:
            ob = bpy.data.objects.new('HTSR_' + mesh[-24:], me); scn.collection.objects.link(ob)
            ob.location = (r[0], -r[1], r[2]); ob.rotation_euler = (0.0, 0.0, -math.radians(r[3])); ob.scale = (r[4], r[5], r[6]) if len(r) >= 7 else (1.0, 1.0, 1.0)
            n += 1
    if 'HTSG_Cam' not in bpy.data.objects:
        cd = bpy.data.cameras.new('HTSG_Cam'); co = bpy.data.objects.new('HTSG_Cam', cd); scn.collection.objects.link(co)
    scn.camera = bpy.data.objects['HTSG_Cam']
    return n


def render(ctx, path, cam='driver60', res=(1280, 720), lens=35.0):
    scn = get_scene()
    co = bpy.data.objects['HTSG_Cam']; cd = co.data
    cd.lens = lens; cd.sensor_width = 36.0; cd.clip_start = 0.2; cd.clip_end = 3000.0
    gr = ctx['gantry']
    tg = ctx['target']; target = (tg[0], -tg[1], tg[2])
    th = math.radians(gr['yaw_deg']); f = Vector((math.cos(th), math.sin(th))); rt = Vector((f.y, -f.x))
    if cam in ctx['cams']:
        e = ctx['cams'][cam]['eye']; CX['_aim'](co, (e[0], -e[1], e[2]), target)
    elif cam == 'aerial':
        e = Vector((gr['x'], gr['y'])) + f * 75.0 - rt * 45.0
        CX['_aim'](co, (e.x, -e.y, gr['z'] + 30.0), (gr['x'], -gr['y'], gr['z'] + 6.0))
    elif cam == 'aerial_back':
        e = Vector((gr['x'], gr['y'])) - f * 75.0 + rt * 45.0
        CX['_aim'](co, (e.x, -e.y, gr['z'] + 30.0), (gr['x'], -gr['y'], gr['z'] + 6.0))
    elif cam == 'board':                    # close look at the boards from the front (12 m in front of the face, eye at board height)
        e = Vector((gr['x'], gr['y'])) + f * 26.0 + rt * gr['board_centre']
        CX['_aim'](co, (e.x, -e.y, gr['z'] + 8.0), (tg[0], -tg[1], gr['z'] + 8.0))
    scn.render.resolution_x, scn.render.resolution_y = res
    scn.render.filepath = path
    scn.camera = co
    bpy.ops.render.render(write_still=True, scene=scn.name)
    return path


def cleanup():
    scn = bpy.data.scenes.get(SCENE)
    if scn is not None:
        for o in list(scn.objects): bpy.data.objects.remove(o, do_unlink=True)
        bpy.data.scenes.remove(scn)
    for me in list(bpy.data.meshes):
        if me.users == 0 and (me.name.startswith('R_') or me.name.startswith('HTSC_')): bpy.data.meshes.remove(me)
    for c in list(bpy.data.cameras):
        if c.users == 0 and c.name.startswith('HTSG_'): bpy.data.cameras.remove(c)
    for l in list(bpy.data.lights):
        if l.users == 0 and l.name.startswith('HTSG_'): bpy.data.lights.remove(l)
    for w in list(bpy.data.worlds):
        if w.users == 0 and w.name.startswith('HTSG_'): bpy.data.worlds.remove(w)
    for m in list(bpy.data.materials):
        if m.users == 0 and (m.name.startswith('HTSC_') or re.match(r'^M_HTS_Sign_(Green|White|Metal|Yellow|Black)\.\d{3}$', m.name)): bpy.data.materials.remove(m)
