#!/bin/bash
# MAIN import of the bridge kit (head order 31 Oct): headless commandlets beside any open editor, under the editor lock as 'bridges'.
# Lock order set by the head: head rebuild -> road's look13 -> this import -> env-gap's main run. This script waits until road ('r1to1') has
# held and released the lock (or 4 h passed), then queues with editor_lock.sh acquire; never takes over another session's lock.
L=/d/HimalayanTruckSim_UE/scratch/editor_lock.sh; LO=/d/HimalayanTruckSim_UE/scratch/editor.lock/owner
U=D:/HimalayanTruckSim_UE/HimalayanTruckSim/HimalayanTruckSim.uproject; W=D:/HimalayanTruckSim_UE/claude_temp/bridges/ue; D=/d/HimalayanTruckSim_UE/claude_temp/bridges/ue
E=D:/UE/UE_5.8/Engine/Binaries/Win64; PS="powershell -NoProfile -ExecutionPolicy Bypass -File"; T=D:/HimalayanTruckSim_UE/HimalayanTruckSim/Tools/blender/bridges
seen=0; end=$((SECONDS + 14400))      # 4 h cap: the head rebuild and road go first
while [ $SECONDS -lt $end ]; do                                   # phase 1: let road's look13 go first
  if grep -q "^r1to1 " $LO 2>/dev/null; then seen=1; fi
  if [ $seen = 1 ] && ! grep -q "^r1to1 " $LO 2>/dev/null; then break; fi
  sleep 30
done
echo "road turn seen=$seen at $(date +%T)"
bash $L acquire bridges 7200 || exit 1
grep -q "^bridges " $LO || { echo "REFUSED: the lock is not held by bridges"; exit 3; }
echo "main materials $(date +%T)"
MSYS_NO_PATHCONV=1 $PS $W/launch.ps1 $E/UnrealEditor-Cmd.exe $W/main_mats.log 900 $U -run=HtsWorldGen -Task=InfraMaterials -Dest=/Game/HimalayanTruckSim/Bridges/Kit -unattended -nosplash -nullrhi -stdout -FullStdOutLogOutput
echo "materials exit $?"; grep -E "infra materials: /Game/HimalayanTruckSim/Bridges/Kit:" $W/main_mats.log | tail -1 | cut -c1-200
echo "main import $(date +%T)"
MSYS_NO_PATHCONV=1 $PS $W/launch.ps1 $E/UnrealEditor-Cmd.exe $W/main_import.log 1800 $U -run=HtsWorldGen -Task=ImportAssets -Manifest=$W/import_manifest.tsv -unattended -nosplash -nullrhi -stdout -FullStdOutLogOutput
echo "import exit $?"
echo "main mesh bounds $(date +%T)"      # head 31 Oct: -nullrhi builds can leave NaN bounds / no Nanite data in the DDC: road's check, -Repair = synchronous rebuild + save of the bad ones
MSYS_NO_PATHCONV=1 $PS $W/launch.ps1 $E/UnrealEditor-Cmd.exe $W/main_meshbounds.log 1800 $U -run=HtsWorldGen -Task=MeshBounds -Paths=/Game/HimalayanTruckSim/Bridges/Kit -Repair -unattended -nosplash -nullrhi -stdout -FullStdOutLogOutput
echo "meshbounds exit $?"; grep -E "mesh bounds: [0-9]+ static meshes" $W/main_meshbounds.log | tail -1 | cut -c1-220
echo "main placement check $(date +%T)"
MSYS_NO_PATHCONV=1 HTS_BRIDGE_REPORT=$W/ue_report_main.json $PS $W/launch.ps1 $E/UnrealEditor-Cmd.exe $W/main_check.log 900 $U -run=pythonscript -script=$T/ue_check_main.py -unattended -nosplash -nullrhi -stdout
echo "check run exit $?"; grep -E "HTSBRIDGE" $W/main_check.log | tail -1 | cut -c1-200
bash $L release bridges
MSYS_NO_PATHCONV=1 $PS $T/check_ue_import.ps1 $W/main_import.log D:/HimalayanTruckSim_UE/assets/bridges/fbx/bridge_kit_manifest.json > $D/main_check_import.txt 2>&1; echo "import check exit $?"; tail -2 $D/main_check_import.txt
"/c/Program Files/Blender Foundation/Blender 5.2/blender.exe" -b --factory-startup --python-exit-code 1 --python $T/check_ue_bridges.py -- $W/ue_report_main.json > $D/main_check_bridges.txt 2>&1; echo "placement check exit $?"; grep -E "^FAIL|RESULT" $D/main_check_bridges.txt | head -8
