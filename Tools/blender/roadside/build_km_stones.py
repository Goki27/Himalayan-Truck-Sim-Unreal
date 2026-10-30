"""Lettered km stones of a placed set (km_stones.json written by the roadside stage, -Task=Roadside / Tests/RoadsideCore/run_roadside.bat):
  blender -b --factory-startup --python-exit-code 1 --python build_km_stones.py -- <km_stones.json> <out folder>
One FBX per stone (SM_HTS_Rd_KmStone_<cls>_<id>) plus km_stones_manifest.json; import them into /Game/HimalayanTruckSim/Roads/Accessories (the slot materials live there).
Check them with: HTS_KM_LIST=<km_stones.json> blender -b --factory-startup --python-exit-code 1 --python check_km_lettering.py"""
import os, sys
argv = sys.argv[sys.argv.index('--') + 1:]
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_env_gap_kit as K
out = K.build_km_set(argv[0], argv[1], export=True)
print('STONES', len(out), 'scripts', sorted(set(i['script'] for i in out)))
