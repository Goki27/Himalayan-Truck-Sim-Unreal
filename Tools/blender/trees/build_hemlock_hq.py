# Blender headless: the FULL detail hemlock (400,000 triangle trunk + branches + twigs, 22,000 needle sprays of 18 triangles) as ONE mesh CO_Hemlock_0<n>_HQ, for a Nanite mesh (producer's rule 12: detail where it is seen).
# Same size, shape and trunk base as build_hemlock.py's variant n; vertex colours as there. usage: blender -b --factory-startup --python build_hemlock_hq.py -- <outdir> [variant ...]
import bpy, bmesh, sys, os, math, time, mathutils
sys.path.insert(0, os.path.dirname(__file__))
import tree_lib as TL
import hts_common as H
import build_hemlock as BH            # VARIANTS, SRC, load_src, preview_mats (the module's main block does not run on import)

argv = sys.argv[sys.argv.index('--') + 1:]
OUT = argv[0]
ONLY = [int(a) for a in argv[1:]] or [1, 2, 3]
READY = 'D:/HimalayanTruckSim_UE/assets/tree/_ready/CO_Hemlock/hq'
os.makedirs(READY, exist_ok=True)

def build(n, td):
    cfg = BH.VARIANTS[n]
    t0 = time.time()
    bark, leaf = BH.load_src(cfg['src'])
    TL.trim_below(bark, -0.5)
    TL.merge_distance(bark, 1e-4)
    for o, mat in ((bark, 'HTS_Hemlock_Bark'), (leaf, 'HTS_Hemlock_Needle')):
        o.data.materials.clear(); o.data.materials.append(bpy.data.materials[mat])
    for s in bpy.context.selected_objects: s.select_set(False)
    bark.select_set(True); leaf.select_set(True)
    bpy.context.view_layer.objects.active = bark
    bpy.ops.object.join()
    o = bark; o.name = 'CO_Hemlock_%02d_HQ' % n; o.data.name = o.name
    sxy = cfg['H'] / cfg['h0']
    TL.deform(o, cfg['H'], scale_xy=sxy * cfg['wxy'], scale_z=sxy, mirror=cfg['mirror'], droop=cfg['droop'], twist=cfg['twist'], crown_r=6.0)
    TL.paint_wind(o, cfg['H'], card_mats=(1,), seed=cfg['seed'])
    lo = min(v.co.z for v in o.data.vertices if math.hypot(v.co.x, v.co.y) < 1.2)
    o.data.transform(mathutils.Matrix.Translation((0, 0, -0.25 - lo)))
    TL.log('HQ variant', n, 'triangles', TL.tri_count(o), '%.0f s' % (time.time() - t0))
    TL.export_fbx([o], READY + '/CO_Hemlock_%02d_HQ.fbx' % n)
    bpy.data.objects.remove(o, do_unlink=True)

if __name__ == '__main__':
    td = BH.prepare_textures()
    BH.preview_mats(td)
    for n in ONLY: build(n, td)
    TL.log('done')
