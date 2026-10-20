"""montage.py <out.png> <cols> <tile_w> in1.png in2.png ... : tiles screenshots (box-filter downscale to tile_w wide) into one picture, to look at many sites at once."""
import sys
import numpy as np
sys.path.insert(0, 'D:/HimalayanTruckSim_UE/HimalayanTruckSim/Tools/kumaon')
from pngio import read_png, write_png

out, cols, tw = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
tiles = []
for p in sys.argv[4:]:
    a = read_png(p)[..., :3].astype(np.float32)
    f = max(1, int(round(a.shape[1] / tw)))
    h = (a.shape[0] // f) * f; w = (a.shape[1] // f) * f
    a = a[:h, :w].reshape(h // f, f, w // f, f, 3).mean((1, 3))
    tiles.append(a[:, :tw])
th = max(t.shape[0] for t in tiles)
rows = (len(tiles) + cols - 1) // cols
canvas = np.zeros((rows * th, cols * tw, 3), dtype=np.float32)
for k, t in enumerate(tiles):
    r, c = divmod(k, cols)
    canvas[r * th:r * th + t.shape[0], c * tw:c * tw + t.shape[1]] = t
write_png(out, canvas.clip(0, 255).astype(np.uint8))
print('wrote', out, canvas.shape)
