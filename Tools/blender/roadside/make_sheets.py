"""Side-by-side comparison sheets: in-engine frame (left) | real reference photo (right), same height, numpy only (no render).
  blender -b --factory-startup --python make_sheets.py
Writes claude_temp/env_gap/sheets/sheet_<name>.png. The photos are CC-licensed references (sidecar .txt in refs/); the sheets stay in claude_temp."""
import bpy, os
import numpy as np

F = 'D:/HimalayanTruckSim_UE/claude_temp/env_gap/frames/'; R = 'D:/HimalayanTruckSim_UE/claude_temp/env_gap/refs/'; OUT = 'D:/HimalayanTruckSim_UE/claude_temp/env_gap/sheets/'
SHEETS = [('house_stone', F + 'house_A.png', R + 'wm_walls_that_remember.jpg'),
          ('house_limewash', F + 'house_C.png', R + 'wm_traditional_kumaoni_house.jpg'),
          ('house_ruin', F + 'house_Ruin.png', R + 'wm_walls_that_remember.jpg'),
          ('km_stone', F + 'kmletter_0.png', R + 'wm_ranikhet_1.jpg'),
          ('roadside', F + 'group_roadside.png', R + 'wm_sarna_garden_road_ranikhet.jpg'),
          ('road_wear', F + 'group_roadside_wear.png', R + 'wm_ranikhet_1.jpg')]
H_OUT = 720


def load(path):
    img = bpy.data.images.load(path); w, h = img.size
    a = np.array(img.pixels[:], dtype=np.float32).reshape(h, w, 4); bpy.data.images.remove(img)
    return a


def resize_h(a, hh):
    h, w = a.shape[:2]; ww = int(round(w * hh / h))
    ys = (np.arange(hh) * h / hh).astype(int); xs = (np.arange(ww) * w / ww).astype(int)
    return a[ys][:, xs]


os.makedirs(OUT, exist_ok=True)
for name, fa, fb in SHEETS:
    if not (os.path.exists(fa) and os.path.exists(fb)): print('SHEET missing', name); continue
    a, b = resize_h(load(fa), H_OUT), resize_h(load(fb), H_OUT)
    gap = np.ones((H_OUT, 16, 4), np.float32)
    s = np.concatenate([a, gap, b], axis=1); s[..., 3] = 1.0
    h, w = s.shape[:2]
    img = bpy.data.images.new('sheet_' + name, w, h, alpha=True); img.pixels.foreach_set(s.ravel())
    img.filepath_raw = OUT + 'sheet_%s.png' % name; img.file_format = 'PNG'; img.save(); bpy.data.images.remove(img)
    print('SHEET', name, w, h)
