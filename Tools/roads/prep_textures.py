"""Converts the producer's Poly Haven style texture packs (D:/HimalayanTruckSim_UE/assets/texture/<name>_8k.blend/textures/*) into game-sized maps.
RUNS INSIDE BLENDER (background):  blender -b -P Tools/roads/prep_textures.py -- [OUT_DIR] [SIZE] [name,name,...]
For every pack it writes into OUT_DIR (default D:/HimalayanTruckSim_UE/scratch/tex_out):
  <name>_BC.png   base colour, SIZE x SIZE (sRGB, 8 bit)
  <name>_N.png    normal map converted from OpenGL (Y+) to DirectX (Y-, what Unreal expects), re-normalised, 8 bit
  <name>_R.png    roughness, one channel stored as grey
  <name>_H.npy    displacement as float32 0..1 at HEIGHT_SIZE (mid grey is the surface), for the road mesh generator (numpy, no PNG decoder needed)
  <name>_H.png    the same height map as 16 bit grey (for the material / parallax)
and prints the displacement scale found in the .blend material (metres of relief)."""
import os, sys, json
import numpy as np
import bpy

ROOT = 'D:/HimalayanTruckSim_UE/assets/texture'
args = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
OUT = args[0] if len(args) > 0 else 'D:/HimalayanTruckSim_UE/scratch/tex_out'
SIZE = int(args[1]) if len(args) > 1 else 2048
ONLY = set(args[2].split(',')) if len(args) > 2 and args[2] else None
HEIGHT_SIZE = 1024
os.makedirs(OUT, exist_ok=True)


def load(path):
    img = bpy.data.images.load(path, check_existing=False)
    img.colorspace_settings.name = 'Non-Color'                       # raw numbers for every map, converted below where needed
    return img


def shrink(img, size):
    w, h = img.size
    while w > size * 2:                                              # halve step by step: a box-like filter instead of one big bilinear jump
        w //= 2; h //= 2
        img.scale(w, h)
    img.scale(size, size)


def pixels(img):
    a = np.empty(img.size[0] * img.size[1] * 4, np.float32)
    img.pixels.foreach_get(a)
    return a.reshape(img.size[1], img.size[0], 4)


def save_png(arr, path, bits=8):
    """arr float 0..1, (h, w, c). Stored as uint8 .npy next to the target name (Tools/roads/tex_to_png.py turns it into a PNG)."""
    a = np.clip(arr, 0.0, 1.0)
    if a.shape[2] == 1: a = a[..., 0]
    np.save(os.path.splitext(path)[0] + '.u8.npy', (a * 255.0 + 0.5).astype(np.uint8))


def find(folder, key):
    for f in sorted(os.listdir(folder)):
        if key in f.lower(): return os.path.join(folder, f)
    return None


def displacement_scale(blend_path):
    """Metres of relief the pack's own material asks for (the Displacement node's Scale), or None."""
    try:
        bpy.ops.wm.open_mainfile(filepath=blend_path)
        for mat in bpy.data.materials:
            if not mat.use_nodes: continue
            for n in mat.node_tree.nodes:
                if n.bl_idname == 'ShaderNodeDisplacement':
                    return float(n.inputs['Scale'].default_value)
                if n.bl_idname == 'ShaderNodeGroup' and n.node_tree:
                    for m in n.node_tree.nodes:
                        if m.bl_idname == 'ShaderNodeDisplacement': return float(m.inputs['Scale'].default_value)
    except Exception as e:
        print('  (no displacement scale: %s)' % e)
    return None


report = {}
for pack in sorted(os.listdir(ROOT)):
    if not pack.endswith('.blend'): continue
    name = pack.replace('_8k.blend', '')
    if ONLY and name not in ONLY: continue
    folder = os.path.join(ROOT, pack, 'textures')
    if not os.path.isdir(folder): continue
    print('== %s' % name, flush=True)
    scale = displacement_scale(os.path.join(ROOT, pack, pack))
    # colour
    p = find(folder, '_diff_')
    if p:
        img = load(p); shrink(img, SIZE); a = pixels(img)
        # the file was read as Non-Color (raw sRGB values): store them as they are
        save_png(np.clip(a[..., :3], 0, 1), os.path.join(OUT, name + '_BC.png'))
        bpy.data.images.remove(img)
    # normal (EXR, OpenGL): float -> DirectX, renormalise
    p = find(folder, '_nor_gl_')
    if p:
        img = load(p); shrink(img, SIZE); a = pixels(img)[..., :3]
        n = a * 2.0 - 1.0
        n[..., 1] *= -1.0                                             # OpenGL (Y+) -> DirectX (Y-)
        n /= np.maximum(np.linalg.norm(n, axis=-1, keepdims=True), 1e-6)
        save_png(np.clip(n * 0.5 + 0.5, 0, 1), os.path.join(OUT, name + '_N.png'))
        bpy.data.images.remove(img)
    # roughness
    p = find(folder, '_rough_')
    if p:
        img = load(p); shrink(img, SIZE); a = pixels(img)[..., :1]
        save_png(np.clip(a, 0, 1), os.path.join(OUT, name + '_R.png'))
        bpy.data.images.remove(img)
    # displacement -> npy (1k) + 16 bit png
    p = find(folder, '_disp_')
    if p:
        img = load(p); shrink(img, HEIGHT_SIZE); a = pixels(img)[..., 0]
        np.save(os.path.join(OUT, name + '_H.npy'), a.astype(np.float32))
        bpy.data.images.remove(img)
        report[name] = dict(disp_scale_m=scale, h_min=float(a.min()), h_max=float(a.max()), h_mean=float(a.mean()), h_std=float(a.std()))
    print('  done, displacement scale %s' % scale, flush=True)
json.dump(report, open(os.path.join(OUT, 'report.json'), 'w'), indent=1)
print('REPORT', json.dumps(report))
