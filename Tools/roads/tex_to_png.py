"""Turns the *.u8.npy files written by prep_textures.py (inside Blender) into PNGs with the project's own writer.
Usage: python -I Tools/roads/tex_to_png.py [DIR]"""
import glob, os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(HERE, '..', 'kumaon'))
from pngio import write_png

d = sys.argv[1] if len(sys.argv) > 1 else 'D:/HimalayanTruckSim_UE/scratch/tex_out'
for f in sorted(glob.glob(os.path.join(d, '*.u8.npy'))):
    a = np.load(f)
    if a.ndim == 2: a = np.repeat(a[..., None], 3, axis=2)
    write_png(f.replace('.u8.npy', '.png'), a)
    os.remove(f)
    print(os.path.basename(f).replace('.u8.npy', '.png'), a.shape)
