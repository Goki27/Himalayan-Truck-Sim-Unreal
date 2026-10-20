#!/bin/bash
# puts a headless Uttarakhand run (scratch/uk_out/<tag>) into the open editor: road cells, carved ground, furniture, water bodies; then the light region and the camera.
# usage: editor_import_uk.sh <tag> [furniture dir name in scratch, default furn_cells_<tag>] [camera x y (game m, default: the Nainital - Haldwani road)]
TAG=${1:?tag}
FURN=${2:-furn_cells_$TAG}
CX=${3:-900}
CY=${4:-3600}
S=/d/HimalayanTruckSim_UE/scratch
G=D:/HimalayanTruckSim_UE/HimalayanTruckSim/Data/Generated
cd /d/HimalayanTruckSim_UE/HimalayanTruckSim || exit 1

echo "== camera before $(date +%T)"
timeout 300 python Tools/kumaon/ue_run.py ../scratch/read_cam.py 100 2>&1 | grep CAMERA | tee $S/cam_before.txt
echo '{"region": "uttarakhand"}' > Data/Generated/ue_region.json

cat > $S/hws_run_import_cells.py <<PYEOF
import unreal
w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
unreal.SystemLibrary.execute_console_command(w, 'Hts.WorldGen.ImportCells D:/HimalayanTruckSim_UE/scratch/uk_out/$TAG/cells')
print('ImportCells finished')
PYEOF
echo "== import cells $(date +%T)"
timeout 3000 python Tools/kumaon/ue_run.py ../scratch/hws_run_import_cells.py 2900 2>&1 | tail -3

echo "{\"r16\": \"D:/HimalayanTruckSim_UE/scratch/uk_out/$TAG/carved.r16\", \"meta\": \"$G/uttarakhand/kumaon_base.json\"}" > Data/Generated/ue_landscape_args.json
echo "== landscape $(date +%T)"
timeout 3300 python Tools/kumaon/ue_run.py Tools/kumaon/ue_replace_landscape.py 3200 2>&1 | tail -3

if [ -f $S/$FURN/manifest.json ]; then
  echo "== furniture $(date +%T)"
  rm -rf Data/Generated/furn_cells_prev && mv Data/Generated/furn_cells Data/Generated/furn_cells_prev && cp -r $S/$FURN Data/Generated/furn_cells
  timeout 3300 python Tools/kumaon/ue_run.py Tools/roads/ue_furn_import.py 3200 2>&1 | tail -6
fi

echo "== water bodies of the region $(date +%T)"
timeout 3300 python Tools/kumaon/ue_run.py Tools/kumaon/ue_build_rivers.py 3200 2>&1 | tail -6

# the light region around the showcase spot (World Partition opens with almost nothing loaded), then the camera
echo "{\"cx\": $CX, \"cy\": $CY, \"r\": 1500.0}" > Data/Generated/ue_show_args.json
echo "== light region around $CX $CY $(date +%T)"
timeout 1200 python Tools/kumaon/ue_run.py Tools/roads/ue_show_region.py 900 2>&1 | tail -3
python -I - <<PYEOF
import numpy as np
N = 8129
a = np.memmap(r'D:\HimalayanTruckSim_UE\scratch\uk_out\\$TAG\carved.r16', dtype='<u2', mode='r', shape=(N, N))
cx, cy = float($CX), float($CY)
i = int(round((cx + 8128.0) / 2.0)); j = int(round((cy + 8128.0) / 2.0))
v = float(a[j, i])
z = 400.0 + (v - 32768.0) * 160.0 / (100.0 * 128.0)            # game metres (actor z 400 m, z scale 160)
ex, ey, ez = cx, cy + 90.0, z + 45.0
open(r'D:\HimalayanTruckSim_UE\scratch\set_cam_uk.py', 'w').write(
"import unreal\nsub = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)\nsub.set_level_viewport_camera_info(unreal.Vector(%.3f, %.3f, %.3f), unreal.Rotator(roll=0.0, pitch=-22.0, yaw=-90.0))\nloc, rot = sub.get_level_viewport_camera_info()\nprint('CAMERA now: x %%.1f y %%.1f z %%.1f pitch %%.1f yaw %%.1f' %% (loc.x / 100.0, loc.y / 100.0, loc.z / 100.0, rot.pitch, rot.yaw))\n" % (ex * 100.0, ey * 100.0, ez * 100.0))
print('ground z %.1f at (%.0f, %.0f)' % (z, cx, cy))
PYEOF
echo "== camera to the showcase spot $(date +%T)"
timeout 300 python Tools/kumaon/ue_run.py ../scratch/set_cam_uk.py 100 2>&1 | grep CAMERA
echo "== editor update done $(date +%T)"
