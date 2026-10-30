"""In-engine frames of the roadside kit (private copy HtsDevInfra only, never main):
  UnrealEditor.exe D:/HimalayanTruckSim_UE/HtsDevInfra/HtsDev.uproject -ExecutePythonScript="D:/HimalayanTruckSim_UE/assets/env_gap/ue_frames.py"
Builds a throw-away level (the startup level, emptied, not saved), lays every kit mesh out by category in rows, each row with a 1.8 m figure and a
Kraz 250 truck for scale, sun + sky + atmosphere, and exports one SceneCapture frame per row plus a roadside group scene to claude_temp/env_gap/frames.
Runs from a Slate tick callback so shaders and streaming get time between steps; quits the editor at the end. Writes frames_report.json."""
import unreal, json, math, os

KIT = '/Game/HimalayanTruckSim/Roads/Accessories'
TRUCK = '/Game/EnvGapRef/Truck'
OUT = 'D:/HimalayanTruckSim_UE/claude_temp/env_gap/frames'
MAN = 'D:/HimalayanTruckSim_UE/assets/env_gap/road_accessories/roadside_kit_manifest.json'
FACE_X = ('stone', 'delineator', 'sign', 'board')         # pieces whose front looks at -X: turned to look at the camera (+Y in UE)
WAIT_SHADERS_S = 300.0

man = json.load(open(MAN, encoding='utf-8'))
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
report = dict(frames=[], missing=[], notes=[])


def M(cm): return cm * 100.0


def spawn_mesh(path, loc, yaw=0.0, scale=(1, 1, 1)):
    mesh = unreal.EditorAssetLibrary.load_asset(path)
    if mesh is None:
        report['missing'].append(path); return None
    a = eas.spawn_actor_from_object(mesh, unreal.Vector(*loc), unreal.Rotator(0, 0, yaw))
    a.set_actor_scale3d(unreal.Vector(*scale))
    return a


def spawn_list(path, loc, yaw=0.0, scale=(1, 1, 1)):
    a = spawn_mesh(path, loc, yaw, scale)
    return [a] if a else []


def figure(x, y):
    """1.8 m reference figure: cylinder body 1.55 m + sphere head 0.25 m."""
    return spawn_list('/Engine/BasicShapes/Cylinder', (x, y, M(0.775)), 0, (0.40, 0.30, 1.55)) + spawn_list('/Engine/BasicShapes/Sphere', (x, y, M(1.675)), 0, (0.25, 0.25, 0.25))


def truck(x, y, yaw=0.0):
    out = []
    for part in ['Body', 'Tyre_FL', 'Tyre_FR', 'Tyre_ML', 'Tyre_MR', 'Tyre_RL', 'Tyre_RR', 'Mirror_L', 'Mirror_R']:
        out += spawn_list('%s/%s' % (TRUCK, part), (x, y, 0), yaw)
    return out


def kit(n, x, y, yaw, z=0.0):
    p = man['pieces'][n]
    out = spawn_list('%s/%s' % (KIT, n), (M(x), M(y), M(z)), yaw)
    if p.get('glass_companion'): out += spawn_list('%s/%s' % (KIT, p['glass_companion']), (M(x), M(y), M(z)), yaw)
    return out


def fit_camera(x0, x1, ycentre, depth, h, pitch=-8.0, hfov=50.0):
    """Camera on the +Y side looking -Y: the whole x0..x1 width and the height h in frame (16:9)."""
    w = x1 - x0; vfov = 2 * math.degrees(math.atan(math.tan(math.radians(hfov / 2)) * 9 / 16))
    d = max((w / 2 + 0.8) / math.tan(math.radians(hfov / 2)), (h / 2 + 0.6) / math.tan(math.radians(vfov / 2)), 4.0)
    loc = (M((x0 + x1) / 2), M(ycentre + depth / 2 + d), M(h * 0.45 + d * math.tan(math.radians(-pitch))))
    return loc, unreal.Rotator(0, pitch, -90), hfov


def setup():
    MATS['ground'] = flat_material('M_EnvGap_Ground', (0.22, 0.20, 0.17)); MATS['asphalt'] = flat_material('M_EnvGap_Asphalt', (0.05, 0.05, 0.055), 0.75)   # before any spawn: making an asset mid-scene invalidated a component
    for nm in DECALS: MATS['decal_' + nm] = decal_material(nm)
    # no new_level(): switching worlds from a tick crashed the editor (old world held by MassEntitySubsystem, GC fatal). Use the startup level, emptied.
    for a in eas.get_all_level_actors():
        if not isinstance(a, (unreal.WorldSettings, unreal.Brush)) and a.get_class().get_name() not in ('WorldDataLayers', 'LevelBounds'):
            eas.destroy_actor(a)
    ground = spawn_mesh('/Engine/BasicShapes/Plane', (M(0), M(-500), 0), 0, (3000, 3000, 1))
    ground.static_mesh_component.set_material(0, MATS['ground'])   # plain earth grey: the grid material streamed in as camouflage
    sun = eas.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, M(50)), unreal.Rotator(0, -40, -60))
    lc = sun.get_component_by_class(unreal.DirectionalLightComponent)
    lc.set_editor_property('atmosphere_sun_light', True); lc.set_intensity(10.0)
    fill = eas.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, M(40)), unreal.Rotator(0, -20, -90))   # shadowless fill from the camera side: the capture has no GI, shadow under eaves rendered pure black
    fc = fill.get_component_by_class(unreal.DirectionalLightComponent); fc.set_intensity(2.5); fc.set_editor_property('cast_shadows', False); fc.set_editor_property('atmosphere_sun_light', False)
    sky = eas.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, M(10)), unreal.Rotator())
    sky.get_component_by_class(unreal.SkyLightComponent).set_editor_property('real_time_capture', True)
    eas.spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector(), unreal.Rotator())
    eas.spawn_actor_from_class(unreal.ExponentialHeightFog, unreal.Vector(), unreal.Rotator())
    by = {}
    for n, p in man['pieces'].items():
        if not n.endswith('_Glass'): by.setdefault(p['group'], []).append((n, p))
    shots = []; y = 0.0
    for group in sorted(by):
        x = 0.0; row = [ground] + truck(M(-10.0), M(y + 0.5)); chunk = None; k = 0; maxh = 0.0; maxd = 0.0
        for n, p in sorted(by[group], key=lambda t: t[0]):
            sx, sy = p['size'][0], p['size'][1]
            if group in FACE_X: sx, sy = sy, sx
            if sx > 25: continue                                                       # the 40 m wire span: in the roadside scene
            if chunk is None or (x + sx - chunk['x0'] > 12.0 and chunk['items']):
                if chunk: shots.append(chunk)
                fig = figure(M(x + 0.4), M(y)); x += 1.4
                chunk = dict(name='%s_%d' % (group, k), actors=[ground] + fig, x0=x - 1.4, items=[], h=1.8, d=1.0, y=y); k += 1; row += fig
            yaw = -90.0 if group in FACE_X else 0.0
            bx0 = p['bbox'][0] if group not in FACE_X else -p['bbox'][3]
            acts = kit(n, x - bx0, y, yaw)
            if n.startswith(('SM_HTS_Rd_SignW_', 'SM_HTS_Rd_SignM_')): acts += kit('SM_HTS_Rd_SignPost_H2p6', x - bx0, y, yaw)   # plates are modelled in their post's frame
            chunk['actors'] += acts; row += acts; chunk['items'].append(n)
            top = p['bbox'][5]; chunk['h'] = max(chunk['h'], top); chunk['d'] = max(chunk['d'], sy); maxh = max(maxh, top); maxd = max(maxd, sy)
            x += sx + 1.0; chunk['x1'] = x
        if chunk: shots.append(chunk)
        shots.append(dict(name='%s_all' % group, actors=row, x0=-14.0, x1=x, h=max(maxh, 3.5), d=maxd, y=y, items=[]))
        y -= 40.0
    shots.extend(roadside_scene()); shots.extend(km_letter_scene()); shots.extend(house_scene())
    return shots


def roadside_scene():
    """A Kumaon-style roadside at 1:1 for the comparison with the reference photos (Sarna Garden road / Kosi): 7.0 m two-lane road, valley side (-Y in UE)
    with SP:48 parapet blocks (gaps 0.8 m), delineators on top, km stone, hairpin sign, chevrons; hill side with drain, breast wall, PSC poles + LT wire, shrine, chai stall."""
    Y = -1000.0; acts = []
    acts += spawn_list('/Engine/BasicShapes/Plane', (M(30), M(Y), M(0.01)), 0, (80, 7.0, 1))
    if acts: acts[0].static_mesh_component.set_material(0, MATS['asphalt'])
    yv = Y - 3.5 - 0.225; x = 0.0; i = 0
    while x < 58:
        n = 'SM_HTS_Rd_Parapet_L3_BW' if i % 4 == 1 else 'SM_HTS_Rd_Parapet_L3_WW'      # whitewashed blocks as on the Ranikhet roads (photo), a painted one now and then
        acts += kit(n, x + 1.5, yv, 0.0)
        if i % 2 == 0: acts += kit('SM_HTS_Rd_Delineator_Parapet', x + 1.5, yv, 0.0, z=0.60)
        x += 3.8; i += 1
    acts += kit('SM_HTS_Rd_KmStone_NH', 9.0, yv - 0.8, 0.0)
    acts += kit('SM_HTS_Rd_SignPost_H2p6', 16.0, yv - 0.9, 0.0) + kit('SM_HTS_Rd_SignW_HairpinL', 16.0, yv - 0.9, 0.0)
    for cx in (40.0, 46.0, 52.0): acts += kit('SM_HTS_Rd_Chevron', cx, yv - 0.9, 0.0)
    yh = Y + 3.5
    for x0 in range(0, 60, 4): acts += kit('SM_HTS_Rd_Drain_L4', x0, yh + 0.3, 180.0)
    for xc in (6.0, 9.0, 30.0, 33.0): acts += kit('SM_HTS_Rd_BreastWall_L3_H1p5', xc, yh + 0.65, 180.0)
    acts += kit('SM_HTS_Rd_Pole_PSC8_LT', 4.0, yh + 1.2, 0.0) + kit('SM_HTS_Rd_Pole_PSC8_LT', 44.0, yh + 1.2, 0.0) + kit('SM_HTS_Rd_Wire_LT_Span40', 4.0, yh + 1.2, 0.0)
    acts += kit('SM_HTS_Rd_Shrine_Small', 20.0, yh + 1.8, 180.0) + kit('SM_HTS_Rd_Shrine_Flag', 21.2, yh + 1.4, 0.0)
    acts += kit('SM_HTS_Rd_ChaiStall', 26.0, yh + 2.3, 180.0) + kit('SM_HTS_Rd_Bench_Wood', 26.0, yh + 0.9, 180.0)
    acts += figure(M(25.0), M(yh + 0.8)) + truck(M(30.0), M(Y + 1.75), -90.0)      # the truck model's length runs along its Y: turned along the road, oncoming lane
    for nm, x, y, yaw in (('Cracks', 6.0, Y - 1.6, 0), ('Pothole', 12.0, Y - 1.9, 20), ('Patch', 19.0, Y - 1.4, 0), ('Skid', 35.0, Y - 1.2, 3),
                          ('OilStain', 26.0, yh + 0.9, 0), ('PineNeedles', 44.0, Y - 3.2, 0), ('PineNeedles', 49.0, Y - 3.0, 180)):
        decal(nm, x, y, yaw)
    return [dict(name='group_roadside', actors=None, cam=((M(-10.0), M(Y - 1.75), M(2.4)), unreal.Rotator(0, -3, 0), 62.0), items=[]),   # driver's eye, left lane
            dict(name='group_roadside_wear', actors=None, cam=((M(2.0), M(Y - 1.0), M(5.5)), unreal.Rotator(0, -32, 0), 60.0), items=[])]


DECALS = json.load(open('D:/HimalayanTruckSim_UE/assets/env_gap/road_accessories/decals/wear_decals_manifest.json'))['decals']


def decal(name, x, y, yaw):
    d = DECALS[name]; a = eas.spawn_actor_from_class(unreal.DecalActor, unreal.Vector(M(x), M(y), M(0.2)), unreal.Rotator(0, -90, yaw))
    c = a.get_component_by_class(unreal.DecalComponent); c.set_decal_material(MATS['decal_' + name])
    c.set_editor_property('decal_size', unreal.Vector(M(0.3), M(d['size_m'][1] / 2), M(d['size_m'][0] / 2)))
    return a


def decal_material(name):
    """Deferred decal, translucent: colour + opacity from _A, normal from _N, roughness from the manifest (private copy only, /Game/EnvGapRef)."""
    path = '/Game/EnvGapRef/M_Decal_' + name
    if unreal.EditorAssetLibrary.does_asset_exist(path): return unreal.EditorAssetLibrary.load_asset(path)
    ta = unreal.EditorAssetLibrary.load_asset('%s/Decals/T_HTS_Decal_%s_A' % (KIT, name)); tn = unreal.EditorAssetLibrary.load_asset('%s/Decals/T_HTS_Decal_%s_N' % (KIT, name))
    tn.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_NORMALMAP); tn.set_editor_property('srgb', False); unreal.EditorAssetLibrary.save_loaded_asset(tn)
    m = unreal.AssetToolsHelpers.get_asset_tools().create_asset('M_Decal_' + name, '/Game/EnvGapRef', unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT); m.set_editor_property('material_domain', unreal.MaterialDomain.MD_DEFERRED_DECAL)   # blend first: a decal domain on an opaque material fails to compile
    mel = unreal.MaterialEditingLibrary
    sa = mel.create_material_expression(m, unreal.MaterialExpressionTextureSample, -400, 0); sa.set_editor_property('texture', ta)
    sn = mel.create_material_expression(m, unreal.MaterialExpressionTextureSample, -400, 300); sn.set_editor_property('texture', tn); sn.set_editor_property('sampler_type', unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    r = mel.create_material_expression(m, unreal.MaterialExpressionConstant, -400, 550); r.set_editor_property('r', DECALS[name]['roughness'])
    mel.connect_material_property(sa, 'RGB', unreal.MaterialProperty.MP_BASE_COLOR); mel.connect_material_property(sa, 'A', unreal.MaterialProperty.MP_OPACITY)
    mel.connect_material_property(sn, 'RGB', unreal.MaterialProperty.MP_NORMAL); mel.connect_material_property(r, '', unreal.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(m); unreal.EditorAssetLibrary.save_loaded_asset(m)
    return m


def km_letter_scene():
    """The lettered DEMO km stones (km_stones_DEMO.json) close up, broad faces to the camera: two shots of three stones."""
    Y = -1100.0; shots = []
    names = ['SM_HTS_Rd_KmStone_NH_DEMO_K01', 'SM_HTS_Rd_KmStone_NH_DEMO_K02', 'SM_HTS_Rd_KmStone_NH_DEMO_K05', 'SM_HTS_Rd_KmStone_NH_DEMO_K22', 'SM_HTS_Rd_KmStone_SH_DEMO_SH7', 'SM_HTS_Rd_KmStone_ODR_DEMO_ODR3']
    for g in range(2):
        acts = []
        for i, n in enumerate(names[g * 3:(g + 1) * 3]):
            acts += spawn_list('%s/%s' % (KIT, n), (M(g * 20.0 + i * 0.9), M(Y), 0), -90.0)
        shots.append(dict(name='kmletter_%d' % g, actors=None, cam=((M(g * 20.0 + 0.9), M(Y + 2.6), M(0.75)), unreal.Rotator(0, -7, -90), 38.0), items=names[g * 3:(g + 1) * 3]))
    return shots


def flat_material(name, rgb, rough=0.9):
    """A plain colour material for the frame set-up only (private copy, /Game/EnvGapRef)."""
    path = '/Game/EnvGapRef/' + name
    m = unreal.EditorAssetLibrary.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    if m: return m
    m = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, '/Game/EnvGapRef', unreal.Material, unreal.MaterialFactoryNew())
    mel = unreal.MaterialEditingLibrary
    c = mel.create_material_expression(m, unreal.MaterialExpressionConstant3Vector, -300, 0); c.set_editor_property('constant', unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
    r = mel.create_material_expression(m, unreal.MaterialExpressionConstant, -300, 200); r.set_editor_property('r', rough)
    mel.connect_material_property(c, '', unreal.MaterialProperty.MP_BASE_COLOR); mel.connect_material_property(r, '', unreal.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(m)
    unreal.EditorAssetLibrary.save_loaded_asset(m)        # unsaved new assets put a save dialog in front of quit_editor (the run hung 25 min)
    return m


def capture(name, loc, rot, fov=55.0, show_only=None):
    world = unreal.EditorLevelLibrary.get_editor_world()
    a = eas.spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(*loc), rot)
    c = a.get_component_by_class(unreal.SceneCaptureComponent2D)
    rt = unreal.RenderingLibrary.create_render_target2d(world, 1920, 1080, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB)
    c.set_editor_property('texture_target', rt); c.set_editor_property('capture_source', unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
    c.set_editor_property('fov_angle', fov); c.set_editor_property('capture_every_frame', False)
    if show_only:
        c.set_editor_property('primitive_render_mode', unreal.SceneCapturePrimitiveRenderMode.PRM_USE_SHOW_ONLY_LIST)
        for x in show_only:                         # the ShowOnlyActors property is read-only from Python ("cannot be edited on templates"): use the function
            if x: c.show_only_actor_components(x)
    c.capture_scene()
    unreal.RenderingLibrary.export_render_target(world, rt, OUT, name + '.png')
    report['frames'].append(name)
    eas.destroy_actor(a)


state = dict(step=0, t=0.0, rows=None, i=0)
MATS = {}


def tick(dt):
    s = state; s['t'] += dt
    if s['step'] == 99 or s.get('busy'): return            # saving an asset pumps Slate and re-entered this tick: setup ran 1,476 times
    s['busy'] = True
    try:
        _tick(s)
    finally:
        s['busy'] = False


def _tick(s):
    try:
        if s['step'] == 0 and s['t'] > 8.0:
            s['rows'] = setup(); s['step'] = 1; s['t'] = 0.0
        elif s['step'] == 1 and s['t'] > WAIT_SHADERS_S:
            s['step'] = 2; s['t'] = 0.0
        elif s['step'] == 2 and s['t'] > 1.0:
            if s['i'] < len(s['rows']):
                r = s['rows'][s['i']]
                if r.get('cam'):
                    loc, rot, fov = r['cam']; capture(r['name'], loc, rot, fov)
                else:
                    loc, rot, fov = fit_camera(r['x0'], r['x1'], r['y'], r['d'], r['h'])
                    capture(r['name'], loc, rot, fov)        # no show-only list: show-only captures drew the 256-triangle Nanite fallback (shredded thin parts); rows stand 40 m apart instead
                s['i'] += 1; s['t'] = 0.0
            else:
                s['step'] = 3
        elif s['step'] == 3:
            report['shots'] = [dict(name=r['name'], items=r['items']) for r in s['rows']]
            json.dump(report, open(OUT + '/frames_report.json', 'w'), indent=1)
            s['step'] = 99; finish()
    except Exception as ex:
        import traceback
        s['step'] = 99                                  # dead: never re-enter (a failed setup looped 130 times on the last run)
        report['notes'].append('error: %r\n%s' % (ex, traceback.format_exc()))
        json.dump(report, open(OUT + '/frames_report.json', 'w'), indent=1)
        finish()


def finish():
    for f in (lambda: unreal.unregister_slate_post_tick_callback(handle), unreal.SystemLibrary.quit_editor,
              lambda: unreal.SystemLibrary.execute_console_command(None, 'QUIT_EDITOR')):
        try: f()
        except Exception: pass


os.makedirs(OUT, exist_ok=True)
handle = unreal.register_slate_post_tick_callback(tick)


def house_scene():
    """The four Kumaoni houses at 1:1 in the FULL scene (no show-only list: show-only captures drew the 256-triangle Nanite fallback, which shredded thin
    timbers), a 1.8 m figure at each door, one camera per house, three-quarter front view."""
    Y = -1200.0; shots = []
    for i, n in enumerate(['SM_HTS_Rd_KumaoniHouse_A', 'SM_HTS_Rd_KumaoniHouse_B', 'SM_HTS_Rd_KumaoniHouse_C', 'SM_HTS_Rd_KumaoniHouse_Ruin']):
        x = i * 25.0
        spawn_list('%s/%s' % (KIT, n), (M(x), M(Y), 0), 0.0)
        figure(M(x + 1.6), M(Y + 3.6))
        shots.append(dict(name='house_%s' % n.split('_')[-1], actors=None, cam=((M(x - 5.5), M(Y + 13.0), M(3.4)), unreal.Rotator(0, -6, -66), 55.0), items=[n]))
    return shots
