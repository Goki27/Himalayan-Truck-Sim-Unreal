"""Carved height map of a plugin run (r16) -> float32 game metres .npy (what the biome builder and the places tool read).
usage: python -X utf8 -I r16_to_npy.py <carved.r16> <out.npy>"""
import os, sys
import numpy as np

ROOT = r'D:\HimalayanTruckSim_UE\HimalayanTruckSim'
sys.path.insert(0, os.path.join(ROOT, 'Tools', 'kumaon'))
import mapspec as ms
raw = np.fromfile(sys.argv[1], dtype='<u2').reshape(ms.LS_SIZE, ms.LS_SIZE)
z = ms.u16_to_z(raw.astype(np.float64)).astype(np.float32)
np.save(sys.argv[2], z)
print('wrote', sys.argv[2], z.shape, 'z %.1f .. %.1f' % (float(z.min()), float(z.max())))
