"""Bridge kit (Blender 5.2, headless):
  "C:/Program Files/Blender Foundation/Blender 5.2/blender.exe" -b --factory-startup --python make_bridge_kit.py -- [<out_dir>] [--no-export [--blend]] [--golden <dir>] [--render <dir>]
Builds every piece twice (clean, _Old), the Geometry Nodes generators (one group per bridge type, + _Old), saves hts_bridge_kit.blend, exports the
FBX pieces + bridge_kit_manifest.json (hts_infra conventions, as the roadside kit) and, with --golden, the instance lists of the example bridges.
Tests: check_bridge_kit.py, break_bridge_kit.py (run_tests.sh). Numbers: bridge_params.DIMS. Doc: Docs/BRIDGE_KIT.md."""
import bpy, json, math, os, re, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import bridge_pieces as BPc
import bridge_params as BP
import bridge_gn as BG
import hts_gn
H = BPc.H
from hts_infra import Part, Kit

TEX_DIR = os.path.normpath(os.path.join(BPc.TOOLS, '..', '..', 'Data', 'Furniture', 'InfraTextures'))
if not os.path.isdir(TEX_DIR): TEX_DIR = r'D:\HimalayanTruckSim_UE\HimalayanTruckSim\Data\Furniture\InfraTextures'
OUT_DEFAULT = HERE
BLEND_NAME = 'hts_bridge_kit.blend'
PIECE_COLL = 'HTS_Bridge_Pieces'
EXAMPLES = os.path.join(BP.DATA, 'examples')


def example_files():
    """The real bridges (data/*.json except the schema) + the test bridges (data/examples/*.json): every one gets a golden instance list."""
    real = [os.path.join(BP.DATA, f) for f in sorted(os.listdir(BP.DATA)) if f.endswith('.json') and 'schema' not in f]
    return real + [os.path.join(EXAMPLES, f) for f in sorted(os.listdir(EXAMPLES)) if f.endswith('.json')]

_build_orig = getattr(Part, '_hts_build_orig', Part.build)


def _build_triangulated(self):
    """Part.build + n-gons cut into triangles and sub-mm slivers dissolved (Nanite renders n-gon fans and zero-area faces as shards: env-gap 30 Oct)."""
    return BPc.triangulate_ngons(_build_orig(self))


Part._hts_build_orig = _build_orig
Part.build = _build_triangulated


def export_clean(kit):
    """FBX export with every same-named object moved aside: an existing object 'X' made the exporter's object 'X.001', and UE then dropped the
    UCX_X_NN collision (31 Oct, all 142 pieces imported with 0 collision shapes). Test: break_bridge_kit 'FBX keeps the mesh name'."""
    aside = [o for o in (bpy.data.objects.get(n) for n in kit.pieces) if o is not None]
    for o in aside: o.name = o.name + '__aside'
    before = set(bpy.data.objects)
    try: kit.export()
    finally:
        for o in set(bpy.data.objects) - before:                # a failed export leaves its object + UCX boxes behind: remove them first
            d = o.data; bpy.data.objects.remove(o, do_unlink=True)
            if d is not None and d.name.startswith('UCX_') and d.users == 0: bpy.data.meshes.remove(d)
        for o in aside: o.name = o.name[:-len('__aside')]


def piece_objects(kit):
    """One object per piece mesh in a collection excluded from the view layer: the generators' Object Info sources."""
    coll = bpy.data.collections.get(PIECE_COLL) or bpy.data.collections.new(PIECE_COLL)
    if coll.name not in bpy.context.scene.collection.children: bpy.context.scene.collection.children.link(coll)
    objs = {}
    for name, p in kit.pieces.items():
        ob = bpy.data.objects.get(name)
        if ob is None:
            ob = bpy.data.objects.new(name, p['me']); coll.objects.link(ob)
        else: ob.data = p['me']
        objs[name] = ob
    lc = bpy.context.view_layer.layer_collection.children.get(PIECE_COLL)
    if lc: lc.exclude = True
    return objs


ENV_GAP_FBX = next((d for d in (os.path.normpath(os.path.join(HERE, '..', 'env_gap', 'road_accessories', 'drainage')), r'D:\HimalayanTruckSim_UE\assets\env_gap\road_accessories\drainage') if os.path.isdir(d)), '')
EXTERNAL = ('SM_HTS_Rd_CausewayPost', 'SM_HTS_Rd_Culvert_Head_D1200')       # env-gap owns them: reused, not rebuilt (names stay env-gap's)


def external_pieces():
    """env-gap's causeway post and culvert headwall, imported from their FBX for the previews and the golden lists (not exported by this kit)."""
    coll = bpy.data.collections.get('HTS_Bridge_External') or bpy.data.collections.new('HTS_Bridge_External')
    if coll.name not in bpy.context.scene.collection.children: bpy.context.scene.collection.children.link(coll)
    out = {}
    for n in EXTERNAL:
        ob = bpy.data.objects.get(n)
        path = os.path.join(ENV_GAP_FBX, n + '.fbx')
        if ob is None and os.path.exists(path):
            before = set(bpy.data.objects)
            bpy.ops.import_scene.fbx(filepath=path)
            for o in set(bpy.data.objects) - before:
                for c in list(o.users_collection): c.objects.unlink(o)
                if o.name.startswith('UCX_') or o.type != 'MESH': bpy.data.objects.remove(o, do_unlink=True); continue
                coll.objects.link(o); o.name = n; ob = o
            if ob is not None:      # bake the import transform into the mesh: Object Info 'Original' ignores it
                ob.data.transform(ob.matrix_basis); ob.matrix_basis.identity()
                for slot in ob.material_slots:      # the FBX brings its own M_HTS_Infra_* copies (Name.001): use the kit's material, drop the copy (31 Oct)
                    m = slot.material; base = re.sub(r'\.\d{3}$', '', m.name) if m else None
                    if m and base != m.name and bpy.data.materials.get(base):
                        slot.material = bpy.data.materials[base]
                        if m.users == 0: bpy.data.materials.remove(m)
        if ob is not None: out[n] = ob
    lc = bpy.context.view_layer.layer_collection.children.get('HTS_Bridge_External')
    if lc: lc.exclude = True
    return out


def build_all(out_dir=None, export=True, blend=True):
    if out_dir is None: out_dir = os.path.join(tempfile.gettempdir(), 'hts_bridge_kit')
    missing = [k for k in ('Concrete', 'Paint', 'Metal', 'Stone', 'Roof', 'Rubber') if not os.path.exists(os.path.join(TEX_DIR, 'T_HTS_Infra_%s_A.png' % k))]
    if missing: raise RuntimeError('shared infra textures missing in %s: %s' % (TEX_DIR, missing))      # build_textures would generate them INTO the project tree
    H.build_textures(TEX_DIR)
    for ob in [o for o in bpy.data.objects if o.name in ('Cube', 'Camera', 'Light')]: bpy.data.objects.remove(ob, do_unlink=True)     # factory-startup scene
    if export: os.makedirs(out_dir, exist_ok=True)            # raises on a bad drive / path: loud, before any work
    kit = Kit('bridge_kit', os.path.join(out_dir, 'fbx') if export else tempfile.mkdtemp(prefix='hts_bk_'))
    free = {}
    for fn, group, note, fs in BPc.PIECES:
        for old in (False, True):
            p = BPc.build(fn, old)
            me = kit.add(p, group, note + (' (weathered finish)' if old else ''))
            free[me.name] = list(fs)
    for n in kit.pieces: kit.pieces[n]['free_scale_axes'] = free[n]
    if export: export_clean(kit)
    objs = piece_objects(kit)
    clean = {n: o for n, o in objs.items() if not n.endswith('_Old')}
    old = {n[:-4]: o for n, o in objs.items() if n.endswith('_Old')}
    ext = external_pieces(); clean.update(ext); old.update(ext)
    groups = {}
    for t, (gname, fn) in BG.GENERATORS.items():
        if gname not in groups: groups[gname] = (fn(clean, ''), fn(old, '_Old'))
    if export:
        if blend: save_blend(os.path.join(out_dir, BLEND_NAME))
    man = kit.manifest(dict(generators={t: v[0] for t, v in BG.GENERATORS.items()}, dims={k: list(v) for k, v in BP.DIMS.items()},
                            frames=BPc.__doc__.split('Frames (all pieces):')[1].split('Each piece:')[0].strip()))
    man['kit'] = kit; man['objects'] = objs; man['groups'] = {k: [g.name for g in v] for k, v in groups.items()}
    return man


def save_blend(path):
    """The .blend for artists: the piece objects (hidden collection), the GN groups, and one demo host per example bridge, 80 m apart along Y."""
    coll = bpy.data.collections.get('HTS_Bridge_Demos') or bpy.data.collections.new('HTS_Bridge_Demos')
    if coll.name not in bpy.context.scene.collection.children: bpy.context.scene.collection.children.link(coll)
    for k, fp in enumerate(example_files()):
        p = json.load(open(fp, encoding='utf-8')); ob = assemble(p)
        for c in list(ob.users_collection): c.objects.unlink(ob)
        coll.objects.link(ob); ob.location = (0.0, 80.0 * k, 0.0)
    bpy.ops.wm.save_as_mainfile(filepath=path, check_existing=False, compress=True)


# ------------------------------------------------------------------------------------------------ parameters -> generator
def group_for(p):
    old = (p.get('age') or {}).get('weathering', 0.0) > 0.5
    return bpy.data.node_groups[BG.GENERATORS[p['type']][0] + ('_Old' if old else '')]


def variant(prefix, value, choices, fmt, old):
    """Nearest modelled variant of a piece (girder depth, pier length ...) -> (object, the modelled value)."""
    v = min(choices, key=lambda c: abs(c - value))
    name = fmt % BPc._n(v) + ('_Old' if old else '')
    return bpy.data.objects[name], v


def apply_params(host, p):
    """GN modifier inputs from a validated parameter file (the driver chooses the piece variants; the group places)."""
    e = BP.validate(p)
    if e: raise ValueError('bad bridge parameters: ' + '; '.join(e))
    d = BP.derive(p); old = (p.get('age') or {}).get('weathering', 0.0) > 0.5
    mod = host.modifiers.get('HTS_Bridge') or host.modifiers.new('HTS_Bridge', 'NODES')
    mod.node_group = group_for(p)
    S = lambda k, v: hts_gn.set_input(mod, k, v)
    S('LengthM', d['length_m']); S('Spans', float(d['spans'])); S('DeckWidthM', float(p['deck_width_m'])); S('HeightM', float(p['deck_top_above_bed_m']))
    S('SkewRad', math.radians(p.get('skew_deg', 0.0))); S('Gradient', float(p.get('gradient', 0.0)))
    if p['type'] in ('rcc_girder', 'rcc_slab'):
        cp = BP.V('rcc.cantilever_m')
        pier_len = max(1.0, p['deck_width_m'] - 2 * cp + 0.6) if p['type'] == 'rcc_girder' else p['deck_width_m'] - 1.0
        po, pv = variant('pier', pier_len, BPc.PIER_LENGTHS, 'SM_HTS_Br_PierWall_L%s_1m', old)
        bo, _ = variant('base', pier_len, BPc.PIER_LENGTHS, 'SM_HTS_Br_PierBase_L%s', old)
        co, cv = variant('cap', pier_len + 1.0, (6.0, 9.0), 'SM_HTS_Br_PierCap_L%s', old)
        S('PierScaleX', d['pier_t_m'] / BP.V('rcc.pier_wall_t_m')); S('PierLengthM', pier_len); S('PierPieceLengthM', pv); S('CapPieceLengthM', cv); S('PierPiece', po); S('BasePiece', bo); S('CapPiece', co)
        if p['type'] == 'rcc_girder':
            go, gv = variant('girder', d['girder_depth_m'], BPc.GIRDER_DEPTHS, 'SM_HTS_Br_Girder_D%s_L2', old)
            S('Girders', float(d['girders'])); S('GirderSpacingM', d['girder_spacing_m']); S('GirderDepthM', d['girder_depth_m']); S('GirderPieceDepthM', gv); S('GirderPiece', go); S('CrossGirderLines', float(d['cross_girder_lines']))
            dpo, dpv = variant('diaphragm', d['girder_depth_m'] - BP.V('rcc.deck_slab_t_m') - 0.15, BPc.DIAPHRAGM_DEPTHS, 'SM_HTS_Br_Diaphragm_D%s', old)
            S('DiaphragmPiece', dpo); S('DiaphragmPieceDepthM', dpv)
            S('SlabPiece', bpy.data.objects['SM_HTS_Br_DeckSlab_2x2' + ('_Old' if old else '')]); S('SlabScaleZ', 1.0)
        else:
            depth = d['slab_depth_m']
            so, sv = variant('slab', depth, (0.5, 0.8), 'SM_HTS_Br_SolidSlab_D%s_2x2', old)
            S('Girders', 0.0); S('GirderDepthM', depth); S('GirderPieceDepthM', depth); S('SlabPiece', so); S('SlabScaleZ', depth / sv)
        rail = {'crash_barrier_rcc': 'SM_HTS_Br_CrashBarrier_L2', 'rcc_post': 'SM_HTS_Br_RccRailing_L2'}.get(p.get('railing'), 'SM_HTS_Br_CrashBarrier_L2')
        S('EdgePiece', bpy.data.objects[rail + ('_Old' if old else '')])
    if p['type'] == 'masonry_arch':
        vo, vd = variant('voussoir', d['ring_m'], [a for a, r in BPc.VOUSSOIR_DEPTHS], 'SM_HTS_Br_Voussoir_D%s_W2', old)
        S('LengthM', d['length_m']); S('ClearSpanM', float(p['spans_m'][0])); S('RiseM', d['rise_m']); S('RadiusM', d['radius_m']); S('HalfAngleRad', d['half_angle'])
        S('RingM', d['ring_m']); S('RingPieceM', vd); S('VoussoirPiece', vo); S('CushionM', d['cushion_m']); S('AbutLenM', d['abut_len_m']); S('PierT', d['pier_t_m'])
        S('Voussoirs', float(d['voussoirs']))
    if p['type'] == 'steel_truss':
        S('Panels', float(d['panels'])); S('DepthM', d['depth_m']); S('TrussHalfSpacingM', d['truss_half_m']); S('Warren', 1.0 if d['form'] == 'warren' else 0.0)
        S('Lattice', 1.0 if d['form'] == 'lattice' else 0.0)
        S('PanelPiece', bpy.data.objects['SM_HTS_Br_TrussPanel_' + d['form'].capitalize() + ('_Old' if old else '')])
    if p['type'] == 'bailey':
        S('Bays', float(d['bays'])); S('Trusses', float(d['trusses'])); S('InnerTrussY', d['inner_truss_y'])
    if p['type'] == 'jhula':
        S('SagM', d['sag_m']); S('TowerHM', d['tower_h_m']); S('CamberM', d['camber_m']); S('WalkScaleY', d['walk_scale_y']); S('Bays', float(d['bays'])); S('BackstayM', d['backstay_m']); S('Netting', 1.0 if (p.get('jhula') or {}).get('netting', True) else 0.0)
        to, tv = variant('tower', d['tower_h_m'], BPc.JHULA_TOWERS, 'SM_HTS_Br_JhulaTower_H%s', old); S('TowerPiece', to); S('TowerPieceHM', tv)
    if p['type'] in ('causeway', 'box_culvert', 'pipe_culvert'):
        S('Kind', float(d['kind'])); S('CellWM', d['cell_w_m']); S('CellWallM', d['cell_wall_m']); S('BarrelM', d['barrel_m'])
        S('DownSign', d['down_sign']); S('PipeFall', d.get('pipe_fall', 0.0))
        if p['type'] == 'box_culvert':
            nm = 'SM_HTS_Br_BoxCell_%dx%d_1m' % ((2, 2) if d['cell_w_m'] < 2.5 else (3, 3))
            S('CellPiece', bpy.data.objects[nm + ('_Old' if old else '')])
    host.update_tag()
    return d


def assemble(p, name=None):
    """A host object carrying the generator for this bridge (bridge frame = object frame)."""
    name = name or 'BR_' + p.get('id', 'bridge')
    ob = bpy.data.objects.get(name)
    if ob is None:
        ob = bpy.data.objects.new(name, bpy.data.meshes.new(name)); bpy.context.scene.collection.objects.link(ob)
    apply_params(ob, p)
    return ob


def golden(ob, p):
    """Instance list of an assembled bridge: what road-real-scale's C++ must reproduce (1 cm, any order)."""
    out = []
    for name, M in hts_gn.instances_of(ob):
        loc, rot, sc = M.decompose(); e = rot.to_euler('XYZ')
        out.append(dict(piece=name, loc=[round(v, 4) for v in loc], rot_xyz_deg=[round(math.degrees(v), 3) for v in e], scale=[round(v, 4) for v in sc]))
    out.sort(key=lambda r: (r['piece'], r['loc']))
    return dict(schema='hts_bridge_instances/1', id=p.get('id'), type=p['type'], frame='bridge frame: origin = road surface on the centre line at the start, +X along the road, +Y left, Z up, metres',
                euler='XYZ (Blender) degrees; UE: Roll = X, Pitch = -Y, Yaw = -Z after the Y flip of the FBX import', count=len(out), instances=out)


# ------------------------------------------------------------------------------------------------ preview render
def render(objs, path, view=(-0.55, -1.0, 0.32), res=(1280, 720), lens=35, target=None, dist=None, bed_z=None):
    """EEVEE still of the assembled bridges (preview materials: shared textures x vertex colour) from a 3/4 view; grey bed plane at the bed level."""
    scn = bpy.context.scene
    scn.render.engine = 'BLENDER_EEVEE'; scn.render.resolution_x, scn.render.resolution_y = res; scn.render.filepath = path
    scn.view_settings.view_transform = 'AgX' if 'AgX' in [i.identifier for i in scn.view_settings.bl_rna.properties['view_transform'].enum_items] else 'Standard'
    dg = bpy.context.evaluated_depsgraph_get(); dg.update()
    import mathutils
    lo = mathutils.Vector((1e9,) * 3); hi = -lo
    for ob in objs:
        for nm, M in hts_gn.instances_of(ob, dg):
            for c in bpy.data.objects[nm].bound_box:
                w = ob.matrix_world @ M @ mathutils.Vector(c); lo = mathutils.Vector(map(min, lo, w)); hi = mathutils.Vector(map(max, hi, w))
    ctr = target or (lo + hi) / 2; size = (hi - lo).length
    cam = bpy.data.objects.get('HTS_Cam') or bpy.data.objects.new('HTS_Cam', bpy.data.cameras.new('HTS_Cam'))
    if cam.name not in scn.collection.objects: scn.collection.objects.link(cam)
    cam.data.lens = lens; cam.data.clip_end = 5000
    d = mathutils.Vector(view).normalized(); cam.location = ctr + d * (dist or size * 1.05)
    cam.rotation_euler = (ctr - cam.location).to_track_quat('-Z', 'Y').to_euler(); scn.camera = cam
    sun = bpy.data.objects.get('HTS_Sun') or bpy.data.objects.new('HTS_Sun', bpy.data.lights.new('HTS_Sun', 'SUN'))
    if sun.name not in scn.collection.objects: scn.collection.objects.link(sun)
    sun.data.energy = 4.0; sun.rotation_euler = (math.radians(50), 0, math.radians(-35))
    w = scn.world or bpy.data.worlds.new('W'); scn.world = w; w.use_nodes = True
    bg = w.node_tree.nodes.get('Background'); bg.inputs[0].default_value = (0.55, 0.66, 0.80, 1); bg.inputs[1].default_value = 0.8
    bed = bpy.data.objects.get('HTS_Bed')
    if bed is None:
        me = bpy.data.meshes.new('HTS_Bed'); me.from_pydata([(-1, -1, 0), (1, -1, 0), (1, 1, 0), (-1, 1, 0)], [], [(0, 1, 2, 3)])
        bed = bpy.data.objects.new('HTS_Bed', me); scn.collection.objects.link(bed)
        m = bpy.data.materials.new('HTS_BedMat'); m.use_nodes = True; m.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value = (0.36, 0.33, 0.28, 1); me.materials.append(m)
    bed.location = (ctr.x, ctr.y, lo.z + 0.25 if bed_z is None else bed_z); bed.scale = (size * 3, size * 3, 1)
    # self-check before rendering: a frame with the camera under the ground or the bridge out of view is refused (31 Oct: a blank jhula sheet went out)
    from bpy_extras.object_utils import world_to_camera_view
    bpy.context.view_layer.update()                       # the camera matrix is stale until the view layer updates
    if cam.location.z <= bed.location.z + 0.3: raise RuntimeError('render %s: camera %.2f m is not above the ground plane %.2f m' % (os.path.basename(path), cam.location.z, bed.location.z))
    pts = [ob.matrix_world @ M.translation for ob in objs for nm, M in hts_gn.instances_of(ob, dg)]
    seen = sum(1 for p in pts if (lambda v: 0.0 <= v.x <= 1.0 and 0.0 <= v.y <= 1.0 and v.z > 0)(world_to_camera_view(scn, cam, p)))
    if seen < 0.2 * max(len(pts), 1): raise RuntimeError('render %s: only %d of %d bridge pieces in the camera view' % (os.path.basename(path), seen, len(pts)))
    bpy.ops.render.render(write_still=True)
    return path


if __name__ == '__main__':
    argv = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
    opts = [a for a in argv if a.startswith('--')]
    out = next((a for a in argv if not a.startswith('--') and argv[argv.index(a) - 1] not in ('--golden', '--render')), OUT_DEFAULT)
    man = build_all(out, export='--no-export' not in opts)
    if '--no-export' in opts and '--blend' in opts:          # the .blend alone, into <out_dir> (31 Oct: a new file while the old one is open in the producer's Blender)
        os.makedirs(out, exist_ok=True); save_blend(os.path.join(out, BLEND_NAME))
    print('KIT', man['piece_count'], 'pieces', man['tris_total'], 'triangles', 'groups', man['groups'])
    for flag in ('--golden', '--render'):
        if flag in argv:
            d = argv[argv.index(flag) + 1]; os.makedirs(d, exist_ok=True)
            for fp in example_files():
                f = os.path.basename(fp); p = json.load(open(fp, encoding='utf-8')); ob = assemble(p)
                if flag == '--golden':
                    json.dump(golden(ob, p), open(os.path.join(d, f.replace('.json', '.instances.json')), 'w', encoding='utf-8'), indent=0)
                else:
                    for o in bpy.context.scene.objects:
                        if o.name.startswith('BR_'): o.hide_render = o is not ob
                    render([ob], os.path.join(d, f.replace('.json', '.png')))
                print('EXAMPLE', f, flag)
