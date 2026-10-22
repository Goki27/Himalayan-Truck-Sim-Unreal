"""Overhead gantry boards for the Indian highway sign kit (HtsRoads), modelled in Blender. Reads kumaon_signs_gantry_spec.json (written by Tools/roads/place_gantries.py), builds one mesh per
distinct gantry (text + span) and exports one FBX each:
    SM_HTS_Sign_Gantry_<Place><km><arrow>_..._S<span>      two legs, a triangular truss over the carriageway, one or two big direction boards hanging on it
Conventions = the sign kit (Tools/blender/make_road_signs.py, same FBX export call, same MB mesh builder, same lettering as REAL GEOMETRY, same three material slots
M_HTS_Sign_Green (board face) / M_HTS_Sign_White (border, arrows, letters) / M_HTS_Sign_Metal (legs, truss, brackets, board back)): 1 Blender unit = 1 m, Z up, one joined mesh named like the file,
the board FACE points +X, +Y is the driver's right hand when he looks at the face (text reads left to right along +Y). PIVOT = ON THE ROAD CENTRE LINE ON THE GROUND (x = 0, y = 0, z = 0);
the legs stand at y = -span/2 (left of the driver) and y = +span/2, the truss runs along Y, the legs reach LEG_SINK m below the pivot. The lowest board edge is `clear` m above the pivot
(the pivot is the carved ground, which lies 0.45 m under the road surface), the truss is above the boards. Boards: roadside layout (arrow, place, km) x K, left board = left / slight-left lines,
right board = ahead / right lines, one board only if all lines are on one side; UV of every board face = the board rectangle (0..1).
In Unreal (FBX import: Blender y -> -y) the face still points along +X: placement yaw = direction the face points to = atan2(dy, dx) in game axes, z = ground at the road centre.
Run inside Blender (MCP or the text editor):  exec(open(PATH).read()); build_all_gantries(spec_path, out_dir)
or headless:  blender -b --python make_road_gantry.py -- <kumaon_signs_gantry_spec.json> <out_dir> [--only NAME ...]"""
import bpy, bmesh, json, math, os, re, sys, time
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__)) if '__file__' in globals() else 'D:/HimalayanTruckSim_UE/HimalayanTruckSim/Tools/blender'
SIGNS_PY = os.path.join(HERE, 'make_road_signs.py')
SCENE_NAME = 'HTS_Gantry'

# ---- the sign kit module in a private namespace (its builder helpers: MB, text_loops, place_text, arrow_loop, rrect, tri_count, export_fbx ...)
G = {'__name__': 'make_road_signs'}
exec(compile(open(SIGNS_PY, encoding='utf-8').read(), SIGNS_PY, 'exec'), G)


def get_scene():
    scn = bpy.data.scenes.get(SCENE_NAME) or bpy.data.scenes.new(SCENE_NAME)
    scn.unit_settings.system = 'METRIC'; scn.unit_settings.scale_length = 1.0
    G['SCN'] = scn
    return scn


G['get_scene'] = get_scene                 # the kit's helpers (text, export) now work in the gantry scene, the sign gallery scene stays untouched

GFACE = 0.64                               # the board face plane: in front of the truss
G['FACE_X'] = GFACE
RAISE = G['RAISE']
GREEN, WHITE, METAL = 'M_HTS_Sign_Green', 'M_HTS_Sign_White', 'M_HTS_Sign_Metal'
SLOTS = [GREEN, WHITE, METAL]
rrect = G['rrect']; arrow_loop = G['arrow_loop']; place_text = G['place_text']

LEG_R = 0.21               # leg: octagonal tube, 0.42 m across
LEG_SEGS = 8
CHORD_R = 0.07             # truss chords: 140 mm tubes
TRUSS_HALF_W = 0.45        # the two bottom chords stand at x = +-0.45, the top chord at x = 0
OVERHANG = 0.45            # the truss reaches this far past the leg axes
WEB_R = 0.035
BRACE_R = 0.05
PANEL = 3.4                # web panel length (m), rounded up to whole panels
TRI_BUDGET = 1500
TOL_LADDER = G['TOL_LADDER']


class GB(G['MB']):
    """MB with a board centre offset for the board UV (several boards on one mesh)."""
    cu = 0.0

    def board_uv(self, y, z):
        return (((y - self.cu) / self.bw) + 0.5, (z - self.b0) / self.bh)


def tube(mb, p0, p1, r, segs, slot=METAL, cap0=False, cap1=False, uvlen=0.3):
    """Prism along p0 -> p1 (any direction), `segs` sides, optional end caps."""
    bm = mb.bm
    a = Vector(p0); b = Vector(p1)
    d = b - a; L = d.length
    d.normalize()
    ref = Vector((0.0, 0.0, 1.0)) if abs(d.z) < 0.9 else Vector((1.0, 0.0, 0.0))
    u = d.cross(ref); u.normalize()
    v = d.cross(u); v.normalize()
    r0 = []; r1 = []
    for k in range(segs):
        ang = 2.0 * math.pi * k / segs
        off = u * (r * math.cos(ang)) + v * (r * math.sin(ang))
        r0.append(bm.verts.new(a + off)); r1.append(bm.verts.new(b + off))
    for k in range(segs):
        k2 = (k + 1) % segs
        mb.face([r0[k], r0[k2], r1[k2], r1[k]], slot, [(k / segs, 0.0), ((k + 1) / segs, 0.0), ((k + 1) / segs, L * uvlen), (k / segs, L * uvlen)])
    if cap1: mb.face(list(r1), slot, [(0.5, 0.5)] * segs)
    if cap0: mb.face(list(reversed(r0)), slot, [(0.5, 0.5)] * segs)


def board_frame(mb, cu, w, h, z0, K):
    """Board slab (face green, edge + back metal) + white border ring, centred on y = cu, bottom edge at z0, face plane x = GFACE."""
    mb.bw = w; mb.bh = h; mb.b0 = z0; mb.cu = cu
    cz = z0 + h / 2
    corner = 0.10 * K
    border = (0.05 * K, 0.095 * K)
    outer = rrect(w, h, corner, 2, cu, cz)
    x_back = GFACE - 0.05
    ff = [mb.v(GFACE, p[0], p[1]) for p in outer]
    fb = [mb.v(x_back, p[0], p[1]) for p in outer]
    mb.face(ff, GREEN)
    mb.face(list(reversed(fb)), METAL)
    n = len(outer)
    fs0 = [mb.v(GFACE, p[0], p[1]) for p in outer]; fs1 = [mb.v(x_back, p[0], p[1]) for p in outer]
    for k in range(n):
        k2 = (k + 1) % n
        mb.face([fs0[k], fs1[k], fs1[k2], fs0[k2]], METAL, [(0, 0)] * 4)
    o1 = rrect(w - 2 * border[0], h - 2 * border[0], corner - 0.02 * K, 2, cu, cz)
    o2 = rrect(w - 2 * border[1], h - 2 * border[1], corner - 0.045 * K, 2, cu, cz)
    r1 = [mb.v(GFACE + RAISE, p[0], p[1]) for p in o1]; r2 = [mb.v(GFACE + RAISE, p[0], p[1]) for p in o2]
    for k in range(len(o1)):
        k2 = (k + 1) % len(o1)
        mb.face([r1[k], r1[k2], r2[k2], r2[k]], WHITE)


def board_text(mb, b, K, tol_rel):
    """The lines of one board: arrow left, place name, km number + small 'km' right (layout of Tools/blender/make_road_signs.build_dir, every length x K)."""
    cu, w, h, cap = b['cu'], b['w'], b['h'], b['cap']
    z0 = b['z0']
    dests = b['dests']; n = len(dests)
    pitch = 0.62 * K if n > 1 else 0.0
    mid = z0 + h / 2
    for k, d in enumerate(dests):
        vc = z0 + h - 0.20 * K - pitch * (k + 0.5) if n > 1 else mid
        base = vc - cap / 2
        ua = cu - w / 2 + (0.22 + 0.29) * K
        mb.poly([arrow_loop(d['arrow'], 0.42 * K, ua, vc)], GFACE + RAISE, WHITE)
        kmw = place_text(mb, 'km', cap, 0.62, cu + w / 2 - 0.22 * K, base, 'r', tol_rel)[1]
        numw = place_text(mb, str(d['km']), cap, 1.0, cu + w / 2 - 0.22 * K - kmw - 0.07 * K, base, 'r', tol_rel)[1]
        left = cu - w / 2 + (0.22 + 0.58) * K
        avail = (cu + w / 2 - 0.22 * K - kmw - 0.07 * K - numw - 0.30 * K) - left
        place_text(mb, d['name'], cap, 1.0, left, base, 'l', tol_rel, maxw=avail)


def levels(spec):
    """The vertical layout shared with Tools/roads/place_gantries.py: z of the board bottom edge, the board top edge (hanging line), the bottom chord axis, the top chord axis."""
    hmax = max(b['h'] for b in spec['boards'])
    clear = spec.get('clear', 6.1)
    z_bt = clear + hmax
    z_bc = z_bt + spec.get('hang', 0.14)
    z_tc = z_bc + spec.get('truss_h', 0.85)
    return dict(z_bb=clear, z_bt=z_bt, z_bc=z_bc, z_tc=z_tc, hmax=hmax)


def build_structure(mb, spec):
    S = spec['span']; sink = spec.get('leg_sink', 2.0)
    lv = levels(spec)
    z_bc, z_tc = lv['z_bc'], lv['z_tc']
    L = S + 2 * OVERHANG
    # legs: one octagonal tube each, buried `sink` m below the pivot, topped just under the top chord
    for sg in (-1.0, 1.0):
        tube(mb, (0.0, sg * S / 2, -sink), (0.0, sg * S / 2, z_tc - CHORD_R), LEG_R, LEG_SEGS, cap1=True, uvlen=0.25)
    # chords: top (x = 0) and two bottom ones (x = +-TRUSS_HALF_W)
    tube(mb, (0.0, -L / 2, z_tc), (0.0, L / 2, z_tc), CHORD_R, 6, cap0=True, cap1=True)
    for sx in (-TRUSS_HALF_W, TRUSS_HALF_W):
        tube(mb, (sx, -L / 2, z_bc), (sx, L / 2, z_bc), CHORD_R, 6, cap0=True, cap1=True)
    # webs: Warren zig-zag between the top chord and each bottom chord
    npn = max(4, int(math.ceil(L / PANEL)))
    p = L / npn
    for sx in (-TRUSS_HALF_W, TRUSS_HALF_W):
        for j in range(npn):
            yb0 = -L / 2 + j * p; yt = yb0 + p / 2; yb1 = yb0 + p
            tube(mb, (sx, yb0, z_bc), (0.0, yt, z_tc), WEB_R, 3)
            tube(mb, (0.0, yt, z_tc), (sx, yb1, z_bc), WEB_R, 3)
    # saddles that tie the two bottom chords to each leg, knee braces from each leg into the truss
    for sg in (-1.0, 1.0):
        mb.box(-TRUSS_HALF_W - 0.10, TRUSS_HALF_W + 0.10, sg * S / 2 - 0.10, sg * S / 2 + 0.10, z_bc - 0.10, z_bc + 0.10, METAL)
        tube(mb, (0.0, sg * (S / 2 - 0.12), z_bc - 1.7), (0.0, sg * (S / 2 - 2.0), z_bc - 0.12), BRACE_R, 4)
    # clamps that hang the boards on the front bottom chord
    for b in spec['boards']:
        nb = 2 if b['w'] <= 5.2 else 3
        ys = [b['cu'] - b['w'] / 2 + 0.7, b['cu'] + b['w'] / 2 - 0.7] if nb == 2 else [b['cu'] - b['w'] / 2 + 0.7, b['cu'], b['cu'] + b['w'] / 2 - 0.7]
        for y in ys:
            mb.box(TRUSS_HALF_W - 0.05, GFACE - 0.05, y - 0.07, y + 0.07, lv['z_bt'] - 0.6, z_bc + 0.09, METAL)


def build_gantry(spec, tol_rel):
    mb = GB(spec['name'], SLOTS)
    K = spec.get('K', 1.5)
    lv = levels(spec)
    build_structure(mb, spec)
    for b in spec['boards']:
        b = dict(b); b['z0'] = lv['z_bt'] - b['h']             # all boards hang from the same top line
        board_frame(mb, b['cu'], b['w'], b['h'], b['z0'], K)
        board_text(mb, b, K, tol_rel)
    return mb


# ================================================================================ build + export
def clear_gantries():
    scn = get_scene()
    for o in list(scn.objects):
        if o.name.startswith('SM_HTS_') or o.name.startswith('_t'):
            me = o.data
            bpy.data.objects.remove(o, do_unlink=True)
            if me is not None and getattr(me, 'users', 1) == 0 and isinstance(me, bpy.types.Mesh): bpy.data.meshes.remove(me)


def make_object(spec):
    """Builds the gantry mesh object (linked into the scene HTS_Gantry); coarsens the lettering outline step by step until TRI_BUDGET fits. Returns (obj, info)."""
    scn = get_scene()
    old = bpy.data.objects.get(spec['name'])
    if old is not None: G['remove_object'](old)
    for tol in TOL_LADDER:
        mb = build_gantry(spec, tol)
        me = mb.finish()
        tris = G['tri_count'](me)
        if tris <= TRI_BUDGET or tol == TOL_LADDER[-1]: break
        bpy.data.meshes.remove(me)
    ob = bpy.data.objects.new(spec['name'], me)
    scn.collection.objects.link(ob)
    co = [v.co for v in me.vertices]
    xs = [c.x for c in co]; ys = [c.y for c in co]; zs = [c.z for c in co]
    lv = levels(spec)
    gz = [min(me.vertices[i].co.z for i in p.vertices) for p in me.polygons if p.material_index in (0, 1)]       # board face + lettering faces
    info = dict(name=spec['name'], span=spec['span'], tris=tris, verts=len(me.vertices), tol=round(tol, 4),
                bbox=[round(min(xs), 3), round(max(xs), 3), round(min(ys), 3), round(max(ys), 3), round(min(zs), 3), round(max(zs), 3)],
                materials=[m.name for m in me.materials], board_bottom_z=round(min(gz), 3) if gz else None, levels={k: round(v, 3) for k, v in lv.items()},
                boards=[dict(side=b['side'], cu=b['cu'], w=b['w'], h=b['h']) for b in spec['boards']], over_budget=tris > TRI_BUDGET)
    return ob, info


def build_all_gantries(spec_path, out_dir, only=None, preview=None, report_path=None):
    """Builds every gantry of the spec and exports <out_dir>/<name>.fbx. preview(ob, spec, info) is called before the object is removed."""
    specs = json.load(open(spec_path))
    os.makedirs(out_dir, exist_ok=True)
    clear_gantries()
    infos = []
    t0 = time.time()
    for spec in specs:
        if only and spec['name'] not in only: continue
        ob, info = make_object(spec)
        G['export_fbx'](ob, os.path.join(out_dir, spec['name'] + '.fbx'))
        infos.append(info)
        if preview: preview(ob, spec, info)
        G['remove_object'](ob)
    if report_path:
        json.dump(infos, open(report_path, 'w'), indent=0)
    tot = sum(i['tris'] for i in infos)
    over = [i for i in infos if i['over_budget']]
    print('exported %d gantries (%.0f s), triangles min/mean/max %d / %.0f / %d, over budget: %d' % (len(infos), time.time() - t0, min(i['tris'] for i in infos), tot / max(1, len(infos)), max(i['tris'] for i in infos), len(over)))
    return infos


def check_fbx_files(spec_path, fbx_dir, report_path=None):
    """Re-imports every exported FBX (same axis settings as the export) and measures what the file really contains: one mesh named like the file, the three material slots, triangle count, bounding box,
    pivot / leg positions (legs at y = -+span/2, reaching 2 m below the pivot), the lowest board edge and the lowest point of anything over the carriageway (>= `clear`), the direction of the board face (+X)
    and the UV range of the board faces. Returns the list of rows (one dict per FBX)."""
    specs = json.load(open(spec_path))
    scn = get_scene(); vl = scn.view_layers[0]
    rows = []
    for spec in specs:
        path = os.path.join(fbx_dir, spec['name'] + '.fbx')
        row = dict(name=spec['name'], file=os.path.exists(path), span=spec['span'])
        if not row['file']:
            rows.append(row); continue
        before = set(bpy.data.objects.keys()); before_mats = set(bpy.data.materials.keys())
        with bpy.context.temp_override(scene=scn, view_layer=vl):
            bpy.ops.import_scene.fbx(filepath=path, axis_forward='-Y', axis_up='Z', use_manual_orientation=True)
        new = [bpy.data.objects[n] for n in bpy.data.objects.keys() if n not in before]
        meshes = [o for o in new if o.type == 'MESH']
        row['objects'] = len(new); row['meshes'] = len(meshes)
        if len(meshes) == 1:
            ob = meshes[0]; me = ob.data
            M = ob.matrix_world
            S = spec['span']; clear = spec.get('clear', 6.1)
            vco = [M @ v.co for v in me.vertices]
            me.calc_loop_triangles()
            row['mesh_name'] = ob.name
            row['materials'] = [re.sub(r'\.\d{3}$', '', m.name) if m else None for m in me.materials]      # the re-import renames a material that already exists in the file (.001)
            row['tris'] = len(me.loop_triangles)
            row['scale'] = [round(c, 4) for c in M.to_scale()]
            row['bbox'] = [round(min(v.x for v in vco), 3), round(max(v.x for v in vco), 3), round(min(v.y for v in vco), 3), round(max(v.y for v in vco), 3), round(min(v.z for v in vco), 3), round(max(v.z for v in vco), 3)]
            low = [v for v in vco if v.z < -sink_eps(spec)]
            ly = [v.y for v in low if v.y < 0]; ry = [v.y for v in low if v.y > 0]
            row['leg_axes_y'] = [round(sum(ly) / len(ly), 3), round(sum(ry) / len(ry), 3)] if ly and ry else None
            bz = [min(vco[i].z for i in p.vertices) for p in me.polygons if p.material_index in (0, 1)]
            row['board_bottom_z'] = round(min(bz), 3) if bz else None
            inside = [min(vco[i].z for i in p.vertices) for p in me.polygons if p.material_index == 2 and all(abs(vco[i].y) <= S / 2 - 0.5 for i in p.vertices)]
            row['span_min_z'] = round(min(inside), 3) if inside else None                   # lowest metal point between the legs
            nx = Vector((0, 0, 0)); cnt = 0
            R = M.to_3x3()
            for p in me.polygons:
                if p.material_index == 0 and p.normal.length > 0.5:
                    nx += (R @ p.normal).normalized() * p.area; cnt += 1
            row['board_face_normal'] = [round(c, 3) for c in nx.normalized()] if cnt else None
            uvl = me.uv_layers.active
            us = []; vs = []
            if uvl is not None:
                for p in me.polygons:
                    if p.material_index == 0:
                        for li in p.loop_indices:
                            u, v = uvl.data[li].uv; us.append(u); vs.append(v)
            row['board_uv'] = [round(min(us), 3), round(max(us), 3), round(min(vs), 3), round(max(vs), 3)] if us else None
        for o in new:
            me = o.data if o.type == 'MESH' else None
            bpy.data.objects.remove(o, do_unlink=True)
            if me is not None and me.users == 0: bpy.data.meshes.remove(me)
        for n in list(bpy.data.materials.keys()):
            if n not in before_mats and bpy.data.materials[n].users == 0: bpy.data.materials.remove(bpy.data.materials[n])
        rows.append(row)
    if report_path:
        json.dump(rows, open(report_path, 'w'), indent=0)
    return rows


def sink_eps(spec):
    return spec.get('leg_sink', 2.0) - 0.1


def build_and_check(spec_path, out_dir, report_path):
    """Builds + exports every gantry, re-imports the files and writes ONE report: per mesh the build data (triangles, lettering tolerance, levels) and what the FBX really contains."""
    infos = build_all_gantries(spec_path, out_dir)
    rows = {r['name']: r for r in check_fbx_files(spec_path, out_dir)}
    out = []
    for i in infos:
        out.append(dict(name=i['name'], span=i['span'], tris=i['tris'], tol=i['tol'], levels=i['levels'], boards=i['boards'], over_budget=i['over_budget'], fbx=rows.get(i['name'])))
    json.dump(out, open(report_path, 'w'), indent=0)
    return out


if __name__ == '__main__' and '--' in sys.argv:
    a = sys.argv[sys.argv.index('--') + 1:]
    only = a[a.index('--only') + 1:] if '--only' in a else None
    build_all_gantries(a[0], a[1], only=only)
