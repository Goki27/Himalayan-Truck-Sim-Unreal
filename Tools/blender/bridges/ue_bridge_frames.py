"""In-engine check of the bridge kit (private copy HtsDevInfra only, never main):
  UnrealEditor.exe D:/HimalayanTruckSim_UE/HtsDevInfra/HtsDev.uproject -ExecCmds="py D:/HimalayanTruckSim_UE/assets/bridges/ue_bridge_frames.py" -unattended
Empties the startup level (not saved), places every example bridge from its golden instance list (Data/Bridges/golden, Blender bridge frame ->
UE: x, -y, z in cm, rotation mirrored in Y), 200 m apart along UE +Y, each on a ground plane at its bed level with a 1.8 m figure on the deck,
then: (1) SceneCapture frames with the same cameras as the Blender sheets (make_bridge_sheets.SHEETS); (2) per mesh Nanite / collision / bounds;
(3) per bridge: instances, distinct meshes, triangles, actor bounds vs the golden list; (4) RHI counters of the viewport with and without the bridges
('stat dumpframe'). Writes claude_temp/bridges/ue/ue_report.json and frames/*.png, then quits. Runs from a Slate tick (shaders and streaming get time)."""
import unreal, json, math, os, sys

KIT = '/Game/HimalayanTruckSim/Bridges/Kit'
EXT = '/Game/HimalayanTruckSim/Roads/Accessories'
ROOT = 'D:/HimalayanTruckSim_UE/HimalayanTruckSim'
GOLD = ROOT + '/Data/Bridges/golden'
OUT = 'D:/HimalayanTruckSim_UE/claude_temp/bridges/ue'
WAIT_SHADERS_S = 240.0
sys.path.insert(0, ROOT + '/Tools/blender/bridges')
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
report = dict(meshes={}, bridges={}, frames=[], notes=[], missing=[])
GAP = 20000.0                                               # 200 m between bridges along UE +Y

# the sheet cameras (Blender bridge frame): name, example id, camera, target, lens (mm, 36 mm film)
CAMS = [('rcc_girder', 'test_rcc_girder_3x20', (-14, -38, -6), (30, 0, -5), 28), ('arch_multi', 'test_arch_3x12', (8, -34, -6.5), (26, 0, -4), 30),
        ('arch_kosi', 'osm_357309432', (8, -30, -4.5), (20, 0, -3), 30), ('truss_tandi', 'test_truss_45p7', (10, -42, -6), (23, 0, 1), 30),
        ('bailey_darcha', 'test_bailey_ds_30m', (-11, -1.0, 2.6), (15, 0, 0), 24), ('jhula_deck', 'test_jhula_80m', (30, 0, 1.7), (-2, 0, 2.2), 22),
        ('jhula_side', 'test_jhula_80m', (92, -16, -7.3), (20, 2, 1.5), 22), ('causeway', 'test_causeway_vented_12m', (-6, -9, 1.0), (6, 0, -0.3), 26),
        ('box_culvert', 'test_box_culvert_2x2', (1, -12, -1.0), (1.4, 0, -1.4), 30)]


def bl_to_ue_point(p, oy): return unreal.Vector(p[0] * 100.0, -p[1] * 100.0 + oy, p[2] * 100.0)


def euler_xyz_matrix(rx, ry, rz):
    """Blender XYZ euler (radians) -> 3x3 rows (R = Rz Ry Rx)."""
    cx, sx, cy, sy, cz, sz = math.cos(rx), math.sin(rx), math.cos(ry), math.sin(ry), math.cos(rz), math.sin(rz)
    return [[cz * cy, cz * sy * sx - sz * cx, cz * sy * cx + sz * sx],
            [sz * cy, sz * sy * sx + cz * cx, sz * sy * cx - cz * sx],
            [-sy, cy * sx, cy * cx]]


def ue_rotator(rot_deg):
    """Blender rotation -> UE: M_ue = S M S with S = diag(1, -1, 1) (the FBX import flips Y); rotator from the mirrored X and Z axes."""
    R = euler_xyz_matrix(*[math.radians(a) for a in rot_deg])
    col = lambda k: (R[0][k], -R[1][k], R[2][k])           # column k mirrored (S on the left); S on the right flips column 1 only, unused here
    x, z = col(0), col(2)
    return unreal.MathLibrary.make_rot_from_xz(unreal.Vector(*x), unreal.Vector(*z))


def mesh(name):
    for base in (KIT, EXT):
        p = '%s/%s' % (base, name)
        if unreal.EditorAssetLibrary.does_asset_exist(p): return unreal.EditorAssetLibrary.load_asset(p)
    report['missing'].append(name); return None


def spawn(m, loc, rot, scale=(1, 1, 1)):
    a = eas.spawn_actor_from_object(m, loc, rot); a.set_actor_scale3d(unreal.Vector(*scale)); return a


def flat_material(name, rgb, rough=0.9):
    path = '/Game/BridgeRef/' + name
    if unreal.EditorAssetLibrary.does_asset_exist(path): return unreal.EditorAssetLibrary.load_asset(path)
    m = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, '/Game/BridgeRef', unreal.Material, unreal.MaterialFactoryNew())
    mel = unreal.MaterialEditingLibrary
    c = mel.create_material_expression(m, unreal.MaterialExpressionConstant3Vector, -300, 0); c.set_editor_property('constant', unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
    r = mel.create_material_expression(m, unreal.MaterialExpressionConstant, -300, 200); r.set_editor_property('r', rough)
    mel.connect_material_property(c, '', unreal.MaterialProperty.MP_BASE_COLOR); mel.connect_material_property(r, '', unreal.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(m); unreal.EditorAssetLibrary.save_loaded_asset(m)
    return m


def mesh_facts(name, m):
    if name in report['meshes'] or m is None: return
    ns = m.get_editor_property('nanite_settings')
    b = m.get_bounding_box()
    report['meshes'][name] = dict(nanite=bool(ns.get_editor_property('enabled')), simple_collision=sms.get_simple_collision_count(m), convex_collision=sms.get_convex_collision_count(m),
                                  lods=sms.get_lod_count(m), size_m=[round((b.max.x - b.min.x) / 100.0, 3), round((b.max.y - b.min.y) / 100.0, 3), round((b.max.z - b.min.z) / 100.0, 3)],
                                  materials=[str(s.material_interface.get_name()) if s.material_interface else None for s in m.static_materials])


def setup():
    ground_mat = flat_material('M_BridgeRef_Ground', (0.22, 0.20, 0.17))
    for a in eas.get_all_level_actors():
        if not isinstance(a, (unreal.WorldSettings, unreal.Brush)) and a.get_class().get_name() not in ('WorldDataLayers', 'LevelBounds'):
            eas.destroy_actor(a)
    sun = eas.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 5000), unreal.Rotator(0, -40, -60))
    lc = sun.get_component_by_class(unreal.DirectionalLightComponent); lc.set_editor_property('atmosphere_sun_light', True); lc.set_intensity(10.0)
    fill = eas.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 4000), unreal.Rotator(0, -20, -90)); state['fill'] = fill      # turned to each camera's view in capture()
    fc = fill.get_component_by_class(unreal.DirectionalLightComponent); fc.set_intensity(2.5); fc.set_editor_property('cast_shadows', False); fc.set_editor_property('atmosphere_sun_light', False)
    sky = eas.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, 1000), unreal.Rotator()); sky.get_component_by_class(unreal.SkyLightComponent).set_editor_property('real_time_capture', True)
    eas.spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector(), unreal.Rotator())
    eas.spawn_actor_from_class(unreal.ExponentialHeightFog, unreal.Vector(), unreal.Rotator())
    files = sorted(f for f in os.listdir(GOLD) if f.endswith('.instances.json'))
    plane = unreal.EditorAssetLibrary.load_asset('/Engine/BasicShapes/Plane')
    for k, f in enumerate(files):
        g = json.load(open(os.path.join(GOLD, f), encoding='utf-8')); oy = k * GAP
        bid = g['id']; acts = []; lo = [1e18] * 3; hi = [-1e18] * 3; kinds = set()
        for r in g['instances']:
            m = mesh(r['piece'])
            if m is None: continue
            mesh_facts(r['piece'], m); kinds.add(r['piece'])
            a = spawn(m, bl_to_ue_point(r['loc'], oy), ue_rotator(r['rot_xyz_deg']), r['scale'])
            a.set_folder_path('Bridges/%s' % bid); acts.append(a)
            o, e = a.get_actor_bounds(False)
            for i, (c, ex) in enumerate(((o.x, e.x), (o.y, e.y), (o.z, e.z))): lo[i] = min(lo[i], c - ex); hi[i] = max(hi[i], c + ex)
        ground = spawn(plane, unreal.Vector((lo[0] + hi[0]) / 2, oy, lo[2] + 25.0), unreal.Rotator(), (600, 400, 1))
        ground.static_mesh_component.set_material(0, ground_mat); ground.set_folder_path('Bridges/%s' % bid)
        fig = spawn(unreal.EditorAssetLibrary.load_asset('/Engine/BasicShapes/Cylinder'), unreal.Vector(300.0, oy + 100.0, 77.5), unreal.Rotator(), (0.4, 0.3, 1.55))
        fig.set_folder_path('Bridges/%s' % bid)
        report['bridges'][bid] = dict(file=f, instances=len(acts), golden_count=g['count'], distinct_meshes=len(kinds), y_offset_m=oy / 100.0,
                                      ue_bounds_m=[round(v / 100.0, 3) for v in lo] + [round(v / 100.0, 3) for v in hi], actors=acts)
    return files


def capture(name, loc, target, lens):
    world = unreal.EditorLevelLibrary.get_editor_world()
    rot = unreal.MathLibrary.find_look_at_rotation(loc, target)
    if state.get('fill'): state['fill'].set_actor_rotation(unreal.Rotator(0, -25, rot.yaw), False)   # shadowless fill from behind the camera: faces turned from the sun are not black (no GI in a capture)
    a = eas.spawn_actor_from_class(unreal.SceneCapture2D, loc, rot)
    c = a.get_component_by_class(unreal.SceneCaptureComponent2D)
    rt = unreal.RenderingLibrary.create_render_target2d(world, 1920, 1280, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB)
    c.set_editor_property('texture_target', rt); c.set_editor_property('capture_source', unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
    c.set_editor_property('fov_angle', math.degrees(2 * math.atan(18.0 / lens))); c.set_editor_property('capture_every_frame', False)
    c.capture_scene()                                          # the full scene, no show-only list (show-only draws the Nanite fallback)
    unreal.RenderingLibrary.export_render_target(world, rt, OUT + '/frames', 'ue_' + name + '.png')
    report['frames'].append(name); eas.destroy_actor(a)


def view_bridges(bid_visible):
    for bid, b in report['bridges'].items():
        for a in b['actors']: a.set_is_temporarily_hidden_in_editor(bid != bid_visible)


state = dict(step=0, t=0.0, i=0, dumps=[])


def tick(dt):
    s = state; s['t'] += dt
    if s['step'] == 99 or s.get('busy'): return
    s['busy'] = True
    try: _tick(s)
    finally: s['busy'] = False


def _tick(s):
    try:
        if s['step'] == 0 and s['t'] > 8.0:
            s['files'] = setup(); s['step'] = 1; s['t'] = 0.0
        elif s['step'] == 1 and s['t'] > WAIT_SHADERS_S:
            s['step'] = 2; s['t'] = 0.0
        elif s['step'] == 2 and s['t'] > 1.0:
            if s['i'] < len(CAMS):
                name, bid, cam, tgt, lens = CAMS[s['i']]; b = report['bridges'].get(bid)
                if b:
                    oy = b['y_offset_m'] * 100.0
                    capture(name, bl_to_ue_point(cam, oy), bl_to_ue_point(tgt, oy), lens)
                s['i'] += 1; s['t'] = 0.0
            else:
                s['step'] = 3; s['t'] = 0.0; s['phase'] = 0
        elif s['step'] == 3:
            # RHI counters of the level viewport: Kosi only, then nothing (same camera), via 'stat dumpframe'
            ue = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
            b = report['bridges'].get('osm_357309432')
            if s['phase'] == 0 and b:
                oy = b['y_offset_m'] * 100.0; cam = bl_to_ue_point((8, -30, -4.5), oy); tgt = bl_to_ue_point((20, 0, -3), oy)
                ue.set_level_viewport_camera_info(cam, unreal.MathLibrary.find_look_at_rotation(cam, tgt))
                view_bridges('osm_357309432'); unreal.SystemLibrary.execute_console_command(None, 'stat RHI'); unreal.SystemLibrary.execute_console_command(None, 'stat Nanite')
                s['phase'] = 1; s['t'] = 0.0
            elif s['phase'] == 1 and s['t'] > 5.0:
                unreal.log('HTSBRIDGE dump with_kosi'); unreal.SystemLibrary.execute_console_command(None, 'stat dumpframe -ms=0'); s['phase'] = 2; s['t'] = 0.0
            elif s['phase'] == 2 and s['t'] > 2.0:
                view_bridges(None); s['phase'] = 3; s['t'] = 0.0
            elif s['phase'] == 3 and s['t'] > 5.0:
                unreal.log('HTSBRIDGE dump without'); unreal.SystemLibrary.execute_console_command(None, 'stat dumpframe -ms=0'); s['phase'] = 4; s['t'] = 0.0
            elif (s['phase'] == 4 and s['t'] > 2.0) or not b:
                s['step'] = 4
        elif s['step'] == 4:
            for b in report['bridges'].values(): b.pop('actors', None)
            json.dump(report, open(OUT + '/ue_report.json', 'w'), indent=1)
            s['step'] = 99; finish()
    except Exception as ex:
        import traceback
        s['step'] = 99; report['notes'].append('error: %r\n%s' % (ex, traceback.format_exc()))
        for b in report['bridges'].values(): b.pop('actors', None)
        json.dump(report, open(OUT + '/ue_report.json', 'w'), indent=1); finish()


def finish():
    for f in (lambda: unreal.unregister_slate_post_tick_callback(handle), unreal.SystemLibrary.quit_editor,
              lambda: unreal.SystemLibrary.execute_console_command(None, 'QUIT_EDITOR')):
        try: f()
        except Exception: pass


os.makedirs(OUT + '/frames', exist_ok=True)
handle = unreal.register_slate_post_tick_callback(tick)
