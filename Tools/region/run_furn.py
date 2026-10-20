"""Regenerates the roadside furniture (barriers.py) from the plugin's prepared network and carved ground, so that posts, walls and parapets stand at the edges of the widened roads.
Usage: python -I run_furn.py <prepared network json> <carved r16> [out dir]
The Python stage reads Data/Generated/kumaon_roads.json and kumaon_carved_z.npy; both are taken from a temporary folder holding the plugin's versions."""
import os, shutil, sys, time
import numpy as np

ROOT = r'D:\HimalayanTruckSim_UE\HimalayanTruckSim'
sys.path.insert(0, os.path.join(ROOT, 'Tools', 'roads'))
sys.path.insert(0, os.path.join(ROOT, 'Tools', 'kumaon'))
net, r16 = sys.argv[1], sys.argv[2]
out = sys.argv[3] if len(sys.argv) > 3 else os.path.join(ROOT, 'Data', 'Generated', 'furn_cells')
TMP = r'D:\HimalayanTruckSim_UE\scratch\furn_gen'
os.makedirs(TMP, exist_ok=True)
t0 = time.time()
shutil.copyfile(net, os.path.join(TMP, 'kumaon_roads.json'))
import mapspec as ms
raw = np.fromfile(r16, dtype='<u2').reshape(8129, 8129)
z = ms.u16_to_z(raw.astype(np.float64)).astype(np.float32)
np.save(os.path.join(TMP, 'kumaon_carved_z.npy'), z)
print('inputs ready in %.0f s (z %.1f .. %.1f)' % (time.time() - t0, float(z.min()), float(z.max())), flush=True)
import gen_roads as g
g.GEN = TMP
import barriers
barriers.GEN = TMP
sys.argv = ['barriers.py', '--out', out]
barriers.main()
