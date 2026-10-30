"""Side-by-side sheets: bridge kit render (left) | CC reference photo of the same TYPE (right), same height (producer rule: every visual result next to a real photo).
  blender -b --factory-startup --python make_bridge_sheets.py -- [<refs dir>] [<out dir>]
Renders with the preview materials (shared infra textures x vertex colour); the photos stay reference only (claude_temp/bridges/refs, sidecar .txt = licence)."""
import bpy, json, os, sys
import numpy as np
from mathutils import Vector
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import make_bridge_kit as K

ARGV = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
REFS = ARGV[0] if ARGV else r'D:\HimalayanTruckSim_UE\claude_temp\bridges\refs'
OUT = ARGV[1] if len(ARGV) > 1 else r'D:\HimalayanTruckSim_UE\claude_temp\bridges\sheets'
EX = K.EXAMPLES
# name, example file, photo, camera location and target in the bridge frame (None = 3/4 view of the whole bridge), lens
SHEETS = [
    ('rcc_girder', os.path.join(EX, 'test_rcc_girder_3x20.json'), 'wm_bhoothnath_bridge_beas_kullu.jpg', (-14, -38, -6), (30, 0, -5), 28),
    ('arch_multi', os.path.join(EX, 'test_arch_3x12.json'), 'wm_old_chambi_bridge_arch.jpg', (8, -34, -6.5), (26, 0, -4), 30),
    ('arch_kosi', os.path.join(K.BP.DATA, 'kosi_357309432.json'), 'wm_old_chambi_bridge_arch.jpg', (8, -30, -4.5), (20, 0, -3), 30),
    ('truss_tandi', os.path.join(EX, 'test_truss_45p7.json'), 'wm_tandi_bridge_bhaga_lahaul.jpg', (10, -42, -6), (23, 0, 1), 30),
    ('truss_khairna', os.path.join(EX, 'test_truss_45p7.json'), 'wm_almora_nainital_midway.jpg', (-40, -70, 25), (23, 0, 0), 35),
    ('bailey_darcha', os.path.join(EX, 'test_bailey_ds_30m.json'), 'wm_darcha_bailey_bridge_bro.jpg', (-11, -1.0, 2.6), (15, 0, 0), 24),
    ('jhula_deck', os.path.join(EX, 'test_jhula_80m.json'), 'wm_new_basti_bridge_kosi_hawalbagh.jpg', (30, 0, 1.7), (-2, 0, 2.2), 22),
    ('jhula_side', os.path.join(EX, 'test_jhula_80m.json'), 'wm_lakshman_jhula_rishikesh.jpg', (92, -16, -7.3), (20, 2, 1.5), 22),
    ('jhula_walkway_nepal', os.path.join(EX, 'test_jhula_80m.json'), 'wm_shikha_kindu_trail_bridge_nepal.jpg', (1.2, 0, 2.6), (60, 0, -0.5), 28),
    ('causeway', os.path.join(EX, 'test_causeway_vented_12m.json'), 'wm_jeep_ford_goa.jpg', (-6, -9, 1.0), (6, 0, -0.3), 26),
    ('box_culvert', os.path.join(EX, 'test_box_culvert_2x2.json'), 'wm_box_culvert_rajasthan.jpg', (1, -12, -1.0), (1.4, 0, -1.4), 30),
]
H_OUT = 720


def load(path):
    img = bpy.data.images.load(path); w, h = img.size
    a = np.array(img.pixels[:], dtype=np.float32).reshape(h, w, 4); bpy.data.images.remove(img)
    return a


def resize_h(a, hh):
    h, w = a.shape[:2]; ww = int(round(w * hh / h))
    return a[(np.arange(hh) * h / hh).astype(int)][:, (np.arange(ww) * w / ww).astype(int)]


def compose(fa, fb, out):
    a, b = resize_h(load(fa), H_OUT), resize_h(load(fb), H_OUT)
    s = np.concatenate([a, np.ones((H_OUT, 16, 4), np.float32), b], axis=1); s[..., 3] = 1.0
    h, w = s.shape[:2]; img = bpy.data.images.new(os.path.basename(out), w, h, alpha=True); img.pixels.foreach_set(s.ravel())
    img.filepath_raw = out; img.file_format = 'PNG'; img.save(); bpy.data.images.remove(img)


if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    K.build_all(None, export=False)
    bpy.context.scene.view_settings.view_transform = 'AgX'
    for name, ex, photo, loc, tgt, lens in SHEETS:
        ph = os.path.join(REFS, photo)
        if not os.path.exists(ph): print('SHEET missing photo', name, ph); continue
        p = json.load(open(ex, encoding='utf-8')); ob = K.assemble(p)
        for o in bpy.context.scene.objects:
            if o.name.startswith('BR_'): o.hide_render = o is not ob
        loc, tgt = Vector(loc), Vector(tgt)
        frame = os.path.join(OUT, 'frame_%s.png' % name)
        K.render([ob], frame, view=tuple((loc - tgt).normalized()), target=tgt, dist=(loc - tgt).length, lens=lens, res=(1280, 853), bed_z=-p['deck_top_above_bed_m'])
        compose(frame, ph, os.path.join(OUT, 'sheet_%s.png' % name)); print('SHEET', name)
