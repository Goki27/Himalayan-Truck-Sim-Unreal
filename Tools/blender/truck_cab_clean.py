"""Cab props of the three drivable trucks without real flags, brands or plates (Blender, headless; textures only).

  blender -b --factory-startup --python Tools/blender/truck_cab_clean.py -- [--src <Art/Trucks of the Unity project>] [--out <dir>]

The accessories atlas of the Kraz250 trucks (also its twin Accessories2) carries a Ukrainian flag, a radio with the printed name and model number, a navigation device with app icons, a phone
with a maker name, and a lap timer with its maker's logo; the Kraz250 frame texture and the Magirus290 cab texture carry a licence plate. Each area is painted over in place with a neutral
replacement (Indian tricolour, blank panels, blank plates), so the UVs, meshes and materials stay as they are. The source files are never touched: the cleaned PNGs go to <out>/<Truck>/<name>.png
(the same asset name, for an -Replace import). Self check on every file: the pixels outside the listed rectangles are identical to the source, the pixels inside changed.
Rectangles are in pixels of the 2048 x 2048 texture, origin top left: (x0, y0, x1, y1).
"""
import bpy, os, sys
import numpy as np

ARGV = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []


def opt(flag, default):
    return ARGV[ARGV.index(flag) + 1] if flag in ARGV else default


SRC = opt('--src', 'D:/HimalayanTruckSim/Assets/_MAIN_DoNotDelete/HimalayanTruckSim/Art/Trucks')
OUT = opt('--out', 'D:/HimalayanTruckSim_UE/claude_temp/out/truck_cab')

FLAG = (0, 0, 430, 286)
RADIO = (1389, 191, 1709, 517)
GPS = (1447, 627, 1988, 933)
PHONE = (495, 1170, 1160, 1790)
CLOCK = (23, 1765, 360, 2040)
ACCESSORIES = [FLAG, RADIO, GPS, PHONE, CLOCK]
JOBS = [('Kraz250', 'T_Kraz_Accessories_BaseColor.png', 'accessories'), ('Kraz250', 'T_Kraz_Accessories2_BaseColor.png', 'accessories'),
        ('Kraz250', 'T_Kraz_Frame_BaseColor.png', 'plate_kraz'), ('Magirus290', 'T_Magirus290_Cab2_BaseColor.tga', 'plate_magirus')]
PLATE_KRAZ = (0, 0, 576, 123)
PLATE_MAGIRUS = (731, 1484, 1043, 1548)


def fill(a, r, rgb):
    x0, y0, x1, y1 = r
    a[y0:y1, x0:x1, :3] = np.array(rgb, np.float32) / 255.0


def disc(a, cx, cy, r_out, r_in, rgb):
    ys, xs = np.mgrid[0:a.shape[0], 0:a.shape[1]]
    m = (xs - cx) ** 2 + (ys - cy) ** 2
    a[(m <= r_out ** 2) & (m >= r_in ** 2), :3] = np.array(rgb, np.float32) / 255.0


def gradient(a, r, top, bottom):
    x0, y0, x1, y1 = r
    t = np.linspace(0, 1, y1 - y0, dtype=np.float32)[:, None, None]
    a[y0:y1, x0:x1, :3] = (np.array(top, np.float32) * (1 - t) + np.array(bottom, np.float32) * t) / 255.0


def accessories(a):
    x0, y0, x1, y1 = FLAG; h = (y1 - y0) // 3
    fill(a, FLAG, (255, 255, 255))
    fill(a, (x0, y0, x1, y0 + h), (255, 153, 51)); fill(a, (x0, y1 - h, x1, y1), (19, 136, 8))
    cx, cy = (x0 + x1) // 2, (y0 + y1) // 2
    disc(a, cx, cy, h * 0.42, h * 0.36, (0, 0, 128)); disc(a, cx, cy, 6, 0, (0, 0, 128))
    for k in range(12):                                            # 24-spoke wheel reduced to 12 spokes at this size
        ang = np.pi * k / 12
        for s in np.linspace(-h * 0.38, h * 0.38, 40):
            a[int(cy + s * np.sin(ang)), int(cx + s * np.cos(ang)), :3] = np.array((0, 0, 128), np.float32) / 255.0
    x0, y0, x1, y1 = RADIO
    fill(a, RADIO, (24, 24, 26)); fill(a, (x0 + 24, y0 + 22, x1 - 24, y0 + 100), (70, 8, 8))
    for r in range(4):
        for c in range(5):
            bx, by = x0 + 26 + c * 56, y0 + 130 + r * 50
            fill(a, (bx, by, bx + 44, by + 36), (46, 46, 50))
    gradient(a, GPS, (30, 84, 108), (18, 52, 70))
    x0, y0, x1, y1 = GPS
    for k in range(3):                                             # plain map-like lines, no icons or text
        yy = y0 + 70 + k * 80
        fill(a, (x0 + 30, yy, x1 - 30, yy + 4), (70, 130, 150))
    fill(a, PHONE, (22, 24, 28)); gradient(a, (880, 1198, 1135, 1750), (30, 64, 86), (22, 44, 60))
    fill(a, CLOCK, (20, 20, 22)); fill(a, (64, 1834, 318, 1940), (0, 96, 116))
    for c in range(4): disc(a, 75 + c * 70, 2000, 14, 0, (40, 40, 44))


def plate(a, r, rgb):
    x0, y0, x1, y1 = r
    fill(a, r, (60, 60, 60)); fill(a, (x0 + 4, y0 + 4, x1 - 4, y1 - 4), rgb)


EDIT = {'accessories': (accessories, ACCESSORIES), 'plate_kraz': (lambda a: plate(a, PLATE_KRAZ, (226, 226, 220)), [PLATE_KRAZ]),
        'plate_magirus': (lambda a: plate(a, PLATE_MAGIRUS, (226, 188, 40)), [PLATE_MAGIRUS])}


def run(truck, name, kind):
    im = bpy.data.images.load(os.path.join(SRC, truck, 'textures', name))
    im.colorspace_settings.name = 'Non-Color'                         # raw values in, raw values out: untouched pixels stay identical
    w, h = im.size
    assert (w, h) == (2048, 2048), (name, w, h)
    src = np.array(im.pixels[:], np.float32).reshape(h, w, 4)[::-1].copy()
    a = src.copy()
    fn, rects = EDIT[kind]
    fn(a)
    a[..., 3] = src[..., 3]
    inside = np.zeros((h, w), bool)
    for x0, y0, x1, y1 in rects: inside[y0:y1, x0:x1] = True
    changed = np.abs(a - src).max(axis=2) > 1.5 / 255
    outside = int((changed & ~inside).sum()); inside_changed = int((changed & inside).sum())
    assert outside == 0, '%s: %d pixels changed outside the areas' % (name, outside)
    assert inside_changed > 0, '%s: nothing changed' % name
    d = os.path.join(OUT, truck); os.makedirs(d, exist_ok=True)
    o = bpy.data.images.new('o', w, h, alpha=True); o.colorspace_settings.name = 'Non-Color'
    o.pixels.foreach_set(a[::-1].reshape(-1))
    p = os.path.join(d, os.path.splitext(name)[0] + '.png'); o.filepath_raw = p; o.file_format = 'PNG'; o.save()
    print('TRUCKCLEAN', truck, name, 'changed pixels', inside_changed, '->', p, flush=True)


for t, n, k in JOBS:
    run(t, n, k)
