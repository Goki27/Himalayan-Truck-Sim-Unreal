"""Renders the toll kit: blender -b --python Tools/blender/preview_toll_kit.py -- <out_dir> [lanes]
Builds the kit in memory (no FBX), assembles a plaza with make_toll_kit.assemble(n), puts a truck proxy (8 x 2.5 x 3.5 m, the Yak) and a 1.75 m person in it and renders: aerial, driver view, side elevation, booth close-up,
lineup of every piece. The pictures go to <out_dir>; the report (clearances, truck fit) is printed and written to preview_report.json."""
import bpy, math, os, sys, json
from mathutils import Vector
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import hts_infra as H
import make_toll_kit as TK

ARGV = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
OUT = ARGV[0] if ARGV else os.path.join(HERE, '..', '..', '..', 'claude_temp', 'out', 'toll_station')
N = int(ARGV[1]) if len(ARGV) > 1 and ARGV[1].isdigit() else 4
RES = (1600, 900)


def clear_scene(scn):
    for o in list(scn.objects): bpy.data.objects.remove(o, do_unlink=True)


def put(scn, mesh_name, x, y, z, yaw=0.0, sx=1.0, sy=1.0, coll=None):
    me = bpy.data.meshes[mesh_name]
    ob = bpy.data.objects.new(mesh_name, me)
    (coll or scn.collection).objects.link(ob)
    ob.location = (x, y, z); ob.rotation_euler = (0, 0, math.radians(yaw)); ob.scale = (sx, sy, 1.0)
    return ob


def box_obj(scn, name, size, loc, rgb, rough=0.5):
    me = bpy.data.meshes.new(name)
    import bmesh
    bm = bmesh.new(); bmesh.ops.create_cube(bm, size=1.0); bm.to_mesh(me); bm.free()
    ob = bpy.data.objects.new(name, me); scn.collection.objects.link(ob)
    ob.scale = size; ob.location = loc
    m = bpy.data.materials.new(name + '_m'); m.use_nodes = True
    b = m.node_tree.nodes['Principled BSDF']; b.inputs['Base Color'].default_value = (*rgb, 1); b.inputs['Roughness'].default_value = rough
    me.materials.append(m)
    return ob


def truck(scn, x_cab_front, y, yaw=0.0):
    """Yak proxy: 8 x 2.5 x 3.5 m: cab 2.3 m long at the front, load box behind; nose +x."""
    L, W, Hh = 8.0, 2.5, 3.5
    x0 = x_cab_front - L
    box_obj(scn, 'truck_cab', (2.4, W, 3.3), (x_cab_front - 1.2, y, 1.9), (0.1, 0.25, 0.6))
    box_obj(scn, 'truck_box', (5.5, W, Hh), (x0 + 2.75, y, 0.3 + Hh / 2), (0.85, 0.85, 0.82))
    box_obj(scn, 'truck_chassis', (L, W * 0.8, 0.5), (x0 + L / 2, y, 0.55), (0.05, 0.05, 0.05))
    return x0, x_cab_front


def person(scn, x, y):
    box_obj(scn, 'person', (0.45, 0.5, 1.75), (x, y, 0.875), (0.9, 0.5, 0.1))


def setup_world_light(scn, sun_deg=(55, 0, 35)):
    w = bpy.data.worlds.new('w'); w.use_nodes = True
    bg = w.node_tree.nodes['Background']; bg.inputs['Color'].default_value = (0.55, 0.72, 0.95, 1); bg.inputs['Strength'].default_value = 1.0
    scn.world = w
    sun = bpy.data.lights.new('sun', 'SUN'); sun.energy = 4.0
    so = bpy.data.objects.new('sun', sun); scn.collection.objects.link(so)
    so.rotation_euler = tuple(math.radians(a) for a in sun_deg)


def camera(scn, loc, target, lens=28, name='cam'):
    cam = bpy.data.cameras.new(name); cam.lens = lens; cam.clip_end = 600
    co = bpy.data.objects.new(name, cam); scn.collection.objects.link(co)
    co.location = loc
    d = Vector(target) - Vector(loc)
    co.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()
    scn.camera = co
    return co


def render(scn, path):
    scn.render.filepath = path; scn.render.resolution_x, scn.render.resolution_y = RES; scn.render.image_settings.file_format = 'PNG'
    bpy.ops.render.render(write_still=True, scene=scn.name)


def ground(scn, half_x=150, half_y=60):
    me = bpy.data.meshes.new('ground')
    import bmesh
    bm = bmesh.new()
    vs = [bm.verts.new(p) for p in ((-half_x, -half_y, -0.02), (half_x, -half_y, -0.02), (half_x, half_y, -0.02), (-half_x, half_y, -0.02))]
    bm.faces.new(vs); bm.to_mesh(me); bm.free()
    ob = bpy.data.objects.new('ground', me); scn.collection.objects.link(ob)
    m = bpy.data.materials.new('ground_m'); m.use_nodes = True; b = m.node_tree.nodes['Principled BSDF']; b.inputs['Base Color'].default_value = (0.20, 0.27, 0.12, 1); b.inputs['Roughness'].default_value = 0.95
    me.materials.append(m)
    return ob


def road(scn, rw, half_x=150):
    me = bpy.data.meshes.new('road')
    import bmesh
    bm = bmesh.new()
    vs = [bm.verts.new(p) for p in ((-half_x, -rw, 0.0), (half_x, -rw, 0.0), (half_x, rw, 0.0), (-half_x, rw, 0.0))]
    bm.faces.new(vs); bm.to_mesh(me); bm.free()
    ob = bpy.data.objects.new('road', me); scn.collection.objects.link(ob)
    m = bpy.data.materials.new('road_m'); m.use_nodes = True; b = m.node_tree.nodes['Principled BSDF']; b.inputs['Base Color'].default_value = (0.08, 0.08, 0.085, 1); b.inputs['Roughness'].default_value = 0.9
    me.materials.append(m)


def lineup(scn, man, path, row_w=80.0, blend=None):
    """Every piece of a kit on a neutral floor in rows, three size classes (small props, medium, large) each seen in its own picture plus an overview; a collection per piece; optional .blend.
    Pictures: <path stem>_small.png / _medium.png / _large.png and <path>."""
    clear_scene(scn); ground(scn, 400, 400); setup_world_light(scn)
    gm = bpy.data.objects['ground'].data.materials[0]; gm.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value = (0.20, 0.20, 0.21, 1)      # dark neutral floor: the pieces stand out
    classes = [('small', 3.5, 36.0), ('medium', 9.0, 60.0), ('large', 1e9, 100.0)]
    pcs = [n for n in man['pieces'] if man['pieces'][n]['group'] != 'glass']
    regions = {}; members = {}; y = 0.0; prev = 0.0
    for cname, limit, rw in classes:
        names = sorted([n for n in pcs if prev <= max(man['pieces'][n]['size'][:2]) < limit], key=lambda n: max(man['pieces'][n]['size'][:2]))
        prev = limit
        if not names: continue
        x = 0.0; row_h = 0.0; y0 = y; xmax = 0.0; members[cname] = []
        for n in names:
            bb = man['pieces'][n]['bbox']; w = bb[1] - bb[0]; d = bb[3] - bb[2]
            if x > 0 and x + w > rw: x = 0.0; y -= row_h + 3.0; row_h = 0.0
            pc = bpy.data.collections.new(n); scn.collection.children.link(pc)             # a collection per piece (the producer opens the .blend and picks pieces by name)
            members[cname].append(pc)
            put(scn, n, x - bb[0], y - bb[2], 0, coll=pc)
            if man['pieces'][n].get('glass_companion'): put(scn, man['pieces'][n]['glass_companion'], x - bb[0], y - bb[2], 0, coll=pc)
            x += w + 2.0; xmax = max(xmax, x); row_h = max(row_h, d)
        y_end = y - row_h
        regions[cname] = (0.0, xmax, y_end, y0 + 1.0)
        y = y_end - 14.0
    stem = os.path.splitext(path)[0]
    for cname, (xa, xb, ya, yb) in regions.items():
        cx, cy = (xa + xb) / 2, (ya + yb) / 2; span = max(xb - xa, (yb - ya) * 1.4)
        for k, pcs_ in members.items():                          # only this class in the picture: the big pieces of the other classes stand in front of it otherwise
            for pc_ in pcs_:
                for o in pc_.objects: o.hide_render = (k != cname)
        c = camera(scn, (cx, ya - span * 0.85, span * 0.24 + 1.5), (cx, cy, min(1.5, span * 0.04)), 30, 'lineup_' + cname)
        render(scn, '%s_%s.png' % (stem, cname))
        bpy.data.objects.remove(c, do_unlink=True)
    for pcs_ in members.values():
        for pc_ in pcs_:
            for o in pc_.objects: o.hide_render = False
    ymin = min(r[2] for r in regions.values()); span = max(row_w, -ymin)
    c = camera(scn, (row_w / 2, ymin - span * 0.55, span * 0.62), (row_w / 2, ymin / 2, 1.0), 34, 'lineup')
    render(scn, path)
    if blend:                                                  # a viewable .blend: textures packed, a collection per piece
        bpy.ops.file.pack_all(); bpy.ops.wm.save_as_mainfile(filepath=blend, compress=True)
    bpy.data.objects.remove(c, do_unlink=True)


def main():
    os.makedirs(OUT, exist_ok=True)
    scn = bpy.context.scene
    try:
        scn.render.engine = 'BLENDER_EEVEE'
    except Exception:
        scn.render.engine = 'BLENDER_WORKBENCH'
    H.build_textures(os.path.join(OUT, 'Textures'))
    words = os.path.join(OUT, 'hindi_words_infra.json')
    man = TK.build_all(os.path.join(OUT, 'kit_toll'), words if os.path.exists(words) else None, export=False)
    # ---------------------------------------------------------------- plaza assembly
    clear_scene(scn); ground(scn); road(scn, 3.5); setup_world_light(scn)
    inst = TK.assemble(N, 3.5, doubles=(1,))
    for (pc, x, y, z, yaw, sx, sy) in inst:
        put(scn, pc, x, y, z, yaw, sx, sy)
        if man['pieces'].get(pc, {}).get('glass_companion'): put(scn, man['pieces'][pc]['glass_companion'], x, y, z, yaw, sx, sy)
    # trucks: one stopped at the booth of lane 1 (cab front on the window line), one approaching in lane 0
    P = TK.PITCH
    yc = lambda k: (k - (N - 1) / 2.0) * P
    truck(scn, 1.4, yc(1)); truck(scn, -22.0, yc(0)); person(scn, -1.0, (1 - N / 2.0) * P + 1.4)
    # ---------------------------------------------------------------- measured report
    rep = dict(lanes=N, plaza_width=N * P + TK.ISL, instances=len(inst), canopy_clear=TK.CLEAR, truck=[8.0, 2.5, 3.5], lane_clear=TK.LANE, truck_margin_each_side=round((TK.LANE - 2.5) / 2, 3),
               headroom=round(TK.CLEAR - 3.5, 3))
    json.dump(rep, open(os.path.join(OUT, 'preview_report.json'), 'w'), indent=1)
    half = N * P / 2
    shots = [('aerial', (-48, -60, 36), (0, 0, 2), 30), ('aerial_back', (50, 55, 30), (0, 0, 2), 30), ('driver', (-62, yc(0), 2.3), (0, yc(0), 3.0), 24), ('driver_funnel', (-95, 0.0, 2.6), (-20, 0, 1.5), 28),
             ('side', (0, -70, 3.2), (0, 0, 3.2), 24), ('booth', (-9, yc(1) - 9, 2.6), (0, yc(1), 1.6), 38), ('booth_close', (-4.5, yc(1) - 7.5, 2.1), (0.2, yc(1), 1.6), 40), ('barrier_close', (6.5, yc(1) - 3.2, 1.5), (2.2, yc(1) - 0.6, 1.0), 40),
             ('canopy_low', (-18, yc(1), 1.8), (0, yc(1), 5.0), 28), ('canopy_under', (-3.0, yc(1), 1.5), (4.0, yc(1) + 0.5, 6.0), 36)]
    props = [o for o in scn.objects if o.name.startswith(('truck', 'person'))]             # the truck proxy only stands in the pictures that show the scale
    for name, loc, tgt, lens in shots:
        for o in props: o.hide_render = name not in ('aerial', 'aerial_back', 'driver', 'driver_funnel', 'side')
        c = camera(scn, loc, tgt, lens, name)
        render(scn, os.path.join(OUT, 'toll_%s.png' % name))
        bpy.data.objects.remove(c, do_unlink=True)
    lineup(scn, man, os.path.join(OUT, 'toll_lineup.png'), blend=os.path.join(OUT, 'toll_kit_lineup.blend'))
    print('rendered toll kit previews to', OUT)


if __name__ == '__main__':
    main()
