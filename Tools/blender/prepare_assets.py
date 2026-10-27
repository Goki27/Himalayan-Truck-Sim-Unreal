"""Prepare producer-supplied models (Sketchfab-style folders) for Unreal.

Run:  blender -b --python prepare_assets.py -- <src_root> <out_root> <tmp_root> [only_entry ...]

Naming: every entry gets a generic in-game name from Docs/Research/AssetOriginals/names.json (producer rule: no brand or source names in
the game). Entries missing there are prepared as New_<Category>_<n> and flagged. Source names survive only in
manifest.json ("source", "licence") for credits.

For every top-level entry of src_root (model file or folder; zips are extracted to tmp_root first):
  1. import (glb / gltf / fbx / obj / blend / usdz); cameras, lights, empties dropped; missing textures re-linked
  2. Sketchfab ground-shadow planes removed; brand-marked objects / faces (logo, badge, emblem, maker names) deleted
  3. joined into one mesh, transforms applied, scaled to the real size in names.json (unit factors 0.01 / 0.1 / 10 / 100 /
     2.54 snapped when within 12 %), vehicles turned so the long axis is X, origin at the base centre
  4. materials renamed M_IN_<Name>_<k>, textures saved as <Name>/textures/T_IN_<Name>_<k>.<ext>
  5. <out_root>/<Category>/<Name>/<Name>.blend (artist source) + SM_IN_<Name>.fbx (Z up, -Y forward), labelled thumbnail
Writes manifest.json (to Docs/Research/AssetOriginals) and contact_sheet.png (in out_root). Rigged characters are listed, not converted. Collada (.dae) is
not readable by Blender 5 and is reported.
"""
import bpy, bmesh, json, math, os, re, shutil, sys, time, zipfile, traceback
from mathutils import Matrix, Vector

argv = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
SRC, OUT, TMP = argv[0], argv[1], argv[2]
ORIG = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'Docs', 'Research', 'AssetOriginals'))   # names.json + manifest.json: the original names, never in Data/
ONLY = set(argv[3:])
MODEL_EXT = ('.glb', '.gltf', '.fbx', '.obj', '.dae', '.blend', '.usdz', '.usd', '.usdc')
PREFER = {'.fbx': 0, '.blend': 1, '.glb': 2, '.gltf': 3, '.obj': 4, '.usdz': 5, '.usd': 5, '.usdc': 5, '.dae': 9}
BRAND = ('logo', 'badge', 'emblem', 'numberplate', 'number_plate', 'licenseplate', 'license_plate', 'licence_plate', 'frontplate',
         'rearplate')                                   # parts with these words are deleted
MAKERS = ('suzuki', 'maruti', 'kia', 'pepsi', 'ford', 'gmc', 'volkswagen', 'vw_', 'hayabusa', 'tata', 'mahindra', 'toyota', 'honda',
          'hyundai', 'coca', 'cola')                    # maker names in part / material names are only flagged (often the model name)
GROUND = ('ground', 'shadow', 'floor', 'plane', 'backdrop')
CAT_KEYS = [('Characters', ('teenager', 'character', 'person', 'people', 'avatar')),
            ('Vehicles', ('alto', 'kia', 'carens', 'carnival', 'seltos', 'sonet', 'sportage', 'carry', 'eeco', 'hayabusa', 'transit',
                          'savana', 'crafter', 'autorik', 'tuk', 'van', 'car', 'bike', 'truck', 'bus', 'jeep', 'scooter', 'rickshaw')),
            ('Buildings', ('house', 'home', 'shop', 'building', 'station', 'storage', 'kirana', 'tea', 'temple', 'hut', 'dhaba')),
            ('Props', ('thela', 'fridge', 'pottery', 'cart', 'bench', 'sign', 'barrel', 'crate', 'wall'))]
UNIT_FACTORS = (1.0, 0.01, 0.1, 10.0, 100.0, 2.54, 0.0254, 0.3048, 0.001)


def log(*a):
    print('[prep]', *a, flush=True)


def guess_category(entry):
    e = entry.lower()
    for cat, keys in CAT_KEYS:
        if any(k in e for k in keys): return cat
    return 'Props'


def find_sources():
    """One model per top-level entry of SRC (file or folder): the preferred format inside it."""
    out = []
    for entry in sorted(os.listdir(SRC)):
        p = os.path.join(SRC, entry)
        if os.path.isfile(p):
            if entry.lower().endswith(MODEL_EXT): out.append((entry, p, p))
            elif entry.lower().endswith('.zip') and not os.path.isdir(os.path.splitext(p)[0]): out.append((entry, p, None))
            continue
        cands = []
        for root, _, files in os.walk(p):
            for f in files:
                fl = f.lower()
                if fl.endswith(MODEL_EXT): cands.append(os.path.join(root, f))
                elif fl.endswith('.zip'):
                    with zipfile.ZipFile(os.path.join(root, f)) as z:
                        inner = [n for n in z.namelist() if n.lower().endswith(MODEL_EXT)]
                    if inner: cands.append(os.path.join(root, f) + '|' + sorted(inner, key=lambda n: PREFER.get(os.path.splitext(n)[1].lower(), 9))[0])
        if cands:
            cands.sort(key=lambda c: PREFER.get(os.path.splitext(c.split('|')[-1])[1].lower(), 9))
            out.append((entry, p, cands[0]))
        else:
            out.append((entry, p, None))
    return out


def extract(zpath, inner, key):
    d = os.path.join(TMP, key); os.makedirs(d, exist_ok=True)
    with zipfile.ZipFile(zpath) as z:
        for n in z.namelist():
            if n.endswith('/') or '..' in n or n.startswith('/'): continue
            z.extract(n, d)
    return os.path.join(d, inner)


def licence_text(folder):
    for root, _, files in os.walk(folder):
        for f in files:
            if f.lower().endswith('.txt') and ('licen' in f.lower() or 'readme' in f.lower()):
                try: return open(os.path.join(root, f), encoding='utf-8', errors='replace').read()[:600]
                except Exception: pass
    return None


def import_model(path):
    ext = os.path.splitext(path)[1].lower()
    if ext in ('.glb', '.gltf'): bpy.ops.import_scene.gltf(filepath=path)
    elif ext == '.fbx':
        try: bpy.ops.wm.fbx_import(filepath=path)
        except Exception: bpy.ops.import_scene.fbx(filepath=path)
    elif ext == '.obj': bpy.ops.wm.obj_import(filepath=path)
    elif ext == '.dae': raise RuntimeError('Collada (.dae) cannot be opened by Blender 5: need FBX / GLB / OBJ of this model')
    elif ext in ('.usdz', '.usd', '.usdc'): bpy.ops.wm.usd_import(filepath=path)
    elif ext == '.blend':
        with bpy.data.libraries.load(path, link=False) as (src, dst): dst.objects = list(src.objects)
        for o in dst.objects:
            if o is not None: bpy.context.scene.collection.objects.link(o)


def tex_key(s):
    """Loose texture-name key: 'fridge_upper pepsi logo_BaseColor.png' == 'fridge_upper_pepsi_logo_BaseColor.png',
    'hara_u1_v1_diffuse.png' == 'hara_u1_v1_diffuse-sharpen.jpeg'."""
    s = os.path.splitext(os.path.basename(s))[0].lower()
    s = re.sub(r'[\s\-.]+', '_', s)
    return re.sub(r'_(sharpen|sharpened|1k|2k|4k|8k)$', '', s)


def relink_textures(folder):
    index = {}
    for root, _, files in os.walk(folder):
        for f in files:
            if f.lower().endswith(('.png', '.jpg', '.jpeg', '.tga', '.tif', '.tiff', '.bmp', '.exr')): index.setdefault(tex_key(f), os.path.join(root, f))
    fixed, missing = 0, []
    for img in bpy.data.images:
        if img.packed_file or img.source != 'FILE': continue
        p = bpy.path.abspath(img.filepath) if img.filepath else ''
        if p and os.path.exists(p): continue
        k = tex_key(p or img.name)
        alt = index.get(k) or next((v for kk, v in index.items() if kk.startswith(k) or k.startswith(kk)), None)
        if alt: img.filepath = alt; img.reload(); fixed += 1
        else: missing.append(img.name)
    return fixed, missing


def neutralise_brand_textures(rec):
    """Logo / maker textures (a soft-drink fridge print, a badge decal sheet) become a flat paint of their mean colour."""
    for img in list(bpy.data.images):
        if has(img.name, MAKERS) or has(img.filepath, MAKERS):
            rec.setdefault('check_logo_textures', []).append(os.path.basename(img.filepath or img.name))
        if not (has(img.name, BRAND) or has(img.filepath, BRAND)): continue
        col = (0.5, 0.5, 0.5, 1.0)
        try:
            if img.has_data or img.size[0]:
                import numpy as np
                px = np.array(img.pixels[:], np.float32).reshape(-1, 4)
                if len(px): col = tuple(float(v) for v in px[:, :3].mean(0)) + (1.0,)
        except Exception: pass
        flat = bpy.data.images.new(img.name + '_flat', 8, 8, alpha=False)
        flat.generated_color = col
        img.user_remap(flat)
        rec['notes'].append('brand texture replaced by flat paint: ' + os.path.basename(img.filepath or img.name))


def has(name, words):
    n = (name or '').lower()
    return any(w in n for w in words)


def is_ground_plane(o, scene_lo_z, scene_span):
    d = o.dimensions
    flat = d.z < 0.02 * max(d.x, d.y, 1e-6)
    big = max(d.x, d.y) > 0.6 * scene_span
    low = min((o.matrix_world @ Vector(c)).z for c in o.bound_box) <= scene_lo_z + 0.02 * scene_span
    named = has(o.name, GROUND) or any(m and has(m.name, GROUND) for m in o.data.materials) or \
        any(m and m.node_tree and any(n.type == 'TEX_IMAGE' and n.image and has(n.image.name, GROUND) for n in m.node_tree.nodes) for m in o.data.materials)
    return flat and low and (named or (big and len(o.data.polygons) <= 4))


def scale_to(obj, spec, cat):
    axis, metres = spec
    d = obj.dimensions
    cur = max(d.x, d.y) if axis == 'L' else d.z
    if cur <= 1e-6: return 1.0, 'zero size'
    ratio = metres / cur
    for f in UNIT_FACTORS:
        if abs(ratio / f - 1.0) <= 0.12: return f, None
    tol = 0.25 if cat != 'Vehicles' else 0.12
    return ratio, ('scaled by measured ratio %.4g (no clean unit)' % ratio) if abs(ratio - 1) > tol else None


def save_textures(obj, name, adir):
    tdir = os.path.join(adir, 'textures'); os.makedirs(tdir, exist_ok=True)
    seen, k = {}, 0
    for mi, m in enumerate([m for m in obj.data.materials if m]):
        m.name = 'M_IN_%s_%02d' % (name, mi)
        if not m.node_tree: continue
        for n in m.node_tree.nodes:
            if n.type != 'TEX_IMAGE' or not n.image or n.image.name in seen: continue
            img = n.image
            ext = '.png' if (img.file_format or 'PNG').upper() == 'PNG' else '.jpg'
            new = 'T_IN_%s_%02d' % (name, k); k += 1
            dst = os.path.join(tdir, new + ext)
            try:
                src = bpy.path.abspath(img.filepath) if img.filepath else ''
                if img.source == 'FILE' and not img.packed_file and not os.path.exists(src):
                    n.image = None; continue                   # missing on disk: leave the slot empty (noted above)
                if img.packed_file or img.source == 'GENERATED' or not os.path.exists(src):
                    img.filepath_raw = dst; img.file_format = 'PNG' if ext == '.png' else 'JPEG'; img.save()
                    if img.packed_file: img.unpack(method='REMOVE')
                else:
                    ext = os.path.splitext(src)[1].lower() or ext; dst = os.path.join(tdir, new + ext)
                    shutil.copyfile(src, dst)
                img.filepath = dst; img.name = new
            except Exception as e:
                log(name, 'texture', img.name, 'not saved:', e)
            seen[img.name] = dst
    return k


def prepare(entry, folder, model_path, spec):
    name, cat = spec['name'], spec['cat']
    rec = dict(name=name, category=cat, source=entry, licence=licence_text(folder if os.path.isdir(folder) else os.path.dirname(folder)), notes=[])
    if spec.get('new'): rec['notes'].append('NEW: give it a name in names.json')
    if cat == 'Characters':
        rec['notes'].append('rigged character: skeletal pipeline later, not converted'); return rec
    if '|' in model_path:
        zpath, inner = model_path.split('|', 1); model_path = extract(zpath, inner, name)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    import_model(model_path)
    rec['textures_relinked'], miss = relink_textures(folder if os.path.isdir(folder) else os.path.dirname(model_path))
    if miss: rec['notes'].append('missing textures: ' + ', '.join(miss[:6]))
    neutralise_brand_textures(rec)
    objs = list(bpy.context.scene.objects)
    for o in objs:
        if o.parent: m = o.matrix_world.copy(); o.parent = None; o.matrix_world = m
    removed = []
    for o in objs:
        if o.type != 'MESH' or has(o.name, BRAND) or (o.data and has(o.data.name, BRAND)):
            if o.type == 'MESH': removed.append(o.name)
            bpy.data.objects.remove(o, do_unlink=True)
    meshes = [o for o in bpy.context.scene.objects if o.type == 'MESH']
    if not meshes: rec['notes'].append('no mesh objects after import'); return rec
    bpy.context.view_layer.update()
    pts = [o.matrix_world @ Vector(c) for o in meshes for c in o.bound_box]
    lo_z = min(p.z for p in pts); span = max(max(p.x for p in pts) - min(p.x for p in pts), max(p.y for p in pts) - min(p.y for p in pts))
    grounds = [o for o in meshes if is_ground_plane(o, lo_z, span)]
    for o in grounds: removed.append('ground plane ' + o.name); bpy.data.objects.remove(o, do_unlink=True)
    meshes = [o for o in bpy.context.scene.objects if o.type == 'MESH']
    for o in meshes:
        bad = {i for i, m in enumerate(o.data.materials) if m and has(m.name, BRAND)}
        if bad:
            bm = bmesh.new(); bm.from_mesh(o.data)
            geom = [f for f in bm.faces if f.material_index in bad]
            if geom: bmesh.ops.delete(bm, geom=geom, context='FACES'); removed.append('%d faces with a brand material' % len(geom))
            bm.to_mesh(o.data); bm.free()
    rec['brand_or_ground_removed'] = removed
    flagged = sorted({o.name for o in meshes if has(o.name, MAKERS)} | {m.name for o in meshes for m in o.data.materials if m and has(m.name, MAKERS)})
    if flagged: rec['notes'].append('maker names in parts (renamed, check textures for logos): %d' % len(flagged))
    for o in bpy.context.scene.objects: o.select_set(o.type == 'MESH')
    bpy.context.view_layer.objects.active = meshes[0]
    bpy.ops.object.make_single_user(type='SELECTED_OBJECTS', object=True, obdata=True)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    if len(meshes) > 1: bpy.ops.object.join()
    bpy.context.view_layer.update()
    obj = bpy.context.view_layer.objects.active
    obj.name = 'SM_IN_' + name; obj.data.name = obj.name
    for md in list(obj.modifiers): obj.modifiers.remove(md)
    obj.rotation_mode = 'XYZ'
    if cat == 'Vehicles':
        d = obj.dimensions
        if d.z > max(d.x, d.y) * 1.2:                 # standing on its nose: Y-up source read as Z-up
            obj.rotation_euler = (math.radians(90), 0, 0); bpy.ops.object.transform_apply(rotation=True); bpy.context.view_layer.update(); rec['notes'].append('stood up: Y-up source')
        if obj.dimensions.y > obj.dimensions.x * 1.15:
            obj.rotation_euler = (0, 0, math.radians(90)); bpy.ops.object.transform_apply(rotation=True); bpy.context.view_layer.update(); rec['notes'].append('turned 90 deg: long axis -> X')
        yaw = spec.get('yaw', 180.0)
        if yaw:
            obj.rotation_euler = (0, 0, math.radians(yaw)); bpy.ops.object.transform_apply(rotation=True); bpy.context.view_layer.update()
        rec['notes'].append('nose on +X (yaw %g)' % yaw)
    factor, note = scale_to(obj, spec['size'], cat)
    if factor != 1.0:
        obj.scale = (factor,) * 3; bpy.ops.object.transform_apply(scale=True); bpy.context.view_layer.update()
    if note: rec['notes'].append(note)
    rec['scale_factor'] = round(factor, 5)
    bb = [Vector(c) for c in obj.bound_box]
    lo = Vector((min(v.x for v in bb), min(v.y for v in bb), min(v.z for v in bb))); hi = Vector((max(v.x for v in bb), max(v.y for v in bb), max(v.z for v in bb)))
    obj.data.transform(Matrix.Translation(-Vector(((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, lo.z))))
    obj.matrix_world = Matrix.Identity(4)
    bpy.context.view_layer.update()
    rec['dims_m'] = [round(v, 2) for v in obj.dimensions]
    rec['tris'] = sum(len(p.vertices) - 2 for p in obj.data.polygons)
    adir = os.path.join(OUT, cat, name)
    if os.path.isdir(adir): shutil.rmtree(adir)
    os.makedirs(adir)
    rec['textures'] = save_textures(obj, name, adir)
    rec['materials'] = len([m for m in obj.data.materials if m])
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(adir, name + '.blend'))
    fbx = os.path.join(adir, 'SM_IN_' + name + '.fbx')
    obj.select_set(True); bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.fbx(filepath=fbx, use_selection=True, apply_scale_options='FBX_SCALE_ALL', axis_forward='-Y', axis_up='Z',
                             mesh_smooth_type='FACE', path_mode='RELATIVE', embed_textures=False)
    rec['fbx'] = os.path.relpath(fbx, OUT).replace('\\', '/')
    rec['thumb'] = render_thumb(obj, name)
    return rec


def render_thumb(obj, name):
    scn = bpy.context.scene
    engines = [i.identifier for i in bpy.types.RenderSettings.bl_rna.properties['engine'].enum_items]
    scn.render.engine = 'BLENDER_EEVEE' if 'BLENDER_EEVEE' in engines else 'BLENDER_EEVEE_NEXT'
    scn.render.resolution_x, scn.render.resolution_y, scn.render.resolution_percentage = 640, 480, 100
    w = scn.world or bpy.data.worlds.new('W'); scn.world = w; w.use_nodes = True
    bg = w.node_tree.nodes.get('Background'); bg.inputs[0].default_value = (0.72, 0.74, 0.78, 1); bg.inputs[1].default_value = 1.0
    sun = bpy.data.objects.new('Sun', bpy.data.lights.new('Sun', 'SUN')); sun.data.energy = 4.0
    sun.rotation_euler = (math.radians(50), math.radians(10), math.radians(35)); scn.collection.objects.link(sun)
    # 1.8 m reference pole (a person) beside the model
    pole = bpy.data.meshes.new('Ref'); bm = bmesh.new(); bmesh.ops.create_cube(bm, size=1.0); bm.to_mesh(pole); bm.free()
    ref = bpy.data.objects.new('Ref', pole); scn.collection.objects.link(ref)
    ref.scale = (0.2, 0.2, 1.8); ref.location = (obj.dimensions.x / 2 + 1.0, -obj.dimensions.y / 2 - 0.5, 0.9)
    rm = bpy.data.materials.new('RefMat'); rm.use_nodes = True; rm.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value = (0.8, 0.1, 0.05, 1)
    pole.materials.append(rm)
    cam = bpy.data.objects.new('Cam', bpy.data.cameras.new('Cam')); scn.collection.objects.link(cam); scn.camera = cam
    dmax = max(max(obj.dimensions), 1.8)
    tgt = bpy.data.objects.new('Tgt', None); scn.collection.objects.link(tgt); tgt.location = (0, 0, obj.dimensions.z * 0.45)
    cam.location = tgt.location + Vector((1.0, -1.35, 0.6)).normalized() * dmax * 1.9
    tr = cam.constraints.new('TRACK_TO'); tr.target = tgt; tr.track_axis = 'TRACK_NEGATIVE_Z'; tr.up_axis = 'UP_Y'
    cam.data.lens = 40
    fc = bpy.data.curves.new('Label', 'FONT'); fc.body = '%s   %.1f x %.1f x %.1f m' % (name, *obj.dimensions); fc.align_x = 'CENTER'; fc.size = 0.05
    txt = bpy.data.objects.new('Label', fc); scn.collection.objects.link(txt); txt.parent = cam; txt.location = (0, -0.33, -1.0)
    lm = bpy.data.materials.new('LabelMat'); lm.use_nodes = True; lm.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value = (0.02, 0.02, 0.02, 1)
    fc.materials.append(lm)
    out = os.path.join(OUT, 'thumbs', name + '.png'); os.makedirs(os.path.dirname(out), exist_ok=True)
    scn.render.filepath = out; scn.render.image_settings.file_format = 'PNG'
    bpy.ops.render.render(write_still=True)
    return os.path.relpath(out, OUT).replace('\\', '/')


def contact_sheet(recs):
    import numpy as np
    thumbs = [r['thumb'] for r in recs if r.get('thumb') and os.path.exists(os.path.join(OUT, r['thumb']))]
    if not thumbs: return
    cols = 4; W, H = 640, 480; rows = (len(thumbs) + cols - 1) // cols
    sheet = np.full((rows * H, cols * W, 4), 1.0, np.float32)
    for k, t in enumerate(thumbs):
        img = bpy.data.images.load(os.path.join(OUT, t))
        px = np.array(img.pixels[:], np.float32).reshape(img.size[1], img.size[0], 4)
        r, c = k // cols, k % cols
        sheet[(rows - 1 - r) * H:(rows - r) * H, c * W:(c + 1) * W] = px[:H, :W]
        bpy.data.images.remove(img)
    out = bpy.data.images.new('sheet', cols * W, rows * H, alpha=True)
    out.pixels.foreach_set(sheet.ravel())
    out.filepath_raw = os.path.join(OUT, 'contact_sheet.png'); out.file_format = 'PNG'; out.save()


def main():
    t0 = time.time()
    os.makedirs(OUT, exist_ok=True); os.makedirs(TMP, exist_ok=True)
    names = {k: v for k, v in json.load(open(os.path.join(ORIG, 'names.json'))).items() if not k.startswith('_')}
    mpath = os.path.join(ORIG, 'manifest.json')
    manifest = json.load(open(mpath)) if os.path.exists(mpath) else {}
    new_n = 0
    for entry, folder, model in find_sources():
        if ONLY and entry not in ONLY: continue
        spec = names.get(entry)
        if spec is None:
            new_n += 1; cat = guess_category(entry)
            spec = dict(name='New_%s_%02d' % (cat, new_n), cat=cat, size=['L' if cat == 'Vehicles' else 'H', {'Vehicles': 4.0, 'Buildings': 5.0}.get(cat, 1.0)], new=True)
        if spec.get('skip'):
            manifest[entry] = dict(name=spec['name'], source=entry, notes=['skipped: ' + spec['skip']]); log(spec['name'], 'SKIP', spec['skip']); continue
        if model is None:
            manifest[entry] = dict(name=spec['name'], source=entry, notes=['no model file found']); log(spec['name'], 'NO MODEL'); continue
        try:
            rec = prepare(entry, folder, model, spec)
            manifest[entry] = rec
            log(rec['name'], rec['category'], rec.get('dims_m'), 'tris', rec.get('tris'), 'x%.4g' % rec.get('scale_factor', 1), rec.get('brand_or_ground_removed'), rec['notes'])
        except Exception as e:
            manifest[entry] = dict(name=spec['name'], source=entry, notes=['FAILED: %s' % e])
            log(spec['name'], 'FAILED', e); traceback.print_exc()
        json.dump(manifest, open(mpath, 'w'), indent=1)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    contact_sheet([manifest[k] for k in sorted(manifest, key=lambda k: manifest[k].get('name', k))])
    log('done %d entries in %.0f s' % (len(manifest), time.time() - t0))


main()
