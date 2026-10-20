"""3D preview of a spot with the camera placed from the ground height: python -X utf8 -I pv_at.py TAG X Y [back=110] [up=60] [az_deg=0 (0: camera south of the spot)] [radius=260] [out]"""
import math, os, subprocess, sys
import numpy as np

S = r'D:\HimalayanTruckSim_UE\scratch'
tag, x, y = sys.argv[1], float(sys.argv[2]), float(sys.argv[3])
back = float(sys.argv[4]) if len(sys.argv) > 4 else 110.0
up = float(sys.argv[5]) if len(sys.argv) > 5 else 60.0
az = math.radians(float(sys.argv[6])) if len(sys.argv) > 6 else 0.0
rad = sys.argv[7] if len(sys.argv) > 7 else '260'
out = sys.argv[8] if len(sys.argv) > 8 else os.path.join(S, 'user_sites', 'pv_%s_%d_%d.png' % (tag, round(x), round(y)))
N = 8129; Q = 2.0; C = -(N - 1) * Q * 0.5
a = np.memmap(os.path.join(S, 'uk_out', tag, 'carved.r16'), dtype='<u2', mode='r', shape=(N, N))
g = lambda px, py: 400.0 + (float(a[min(max(int(round((py - C) / Q)), 0), N - 1), min(max(int(round((px - C) / Q)), 0), N - 1)]) - 32768.0) * 160.0 / (100.0 * 128.0)
z = g(x, y)
ex, ey = x + back * math.sin(az), y + back * math.cos(az)
ez = max(g(ex, ey), z) + up
cmd = [sys.executable, '-X', 'utf8', '-I', os.path.join(S, 'preview3d.py'), out, os.path.join(S, 'uk_out', tag, 'cells'), os.path.join(S, 'uk_out', tag, 'carved.r16'),
       '%.1f,%.1f,%.1f' % (ex, ey, ez), '%.1f,%.1f,%.1f' % (x, y, z), '62', '1500', rad, '0']
print('ground %.1f at (%.0f, %.0f); camera (%.0f, %.0f, %.0f)' % (z, x, y, ex, ey, ez))
subprocess.run(cmd, check=True)
