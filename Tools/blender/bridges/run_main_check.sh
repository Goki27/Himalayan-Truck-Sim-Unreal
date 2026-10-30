#!/bin/bash
# Re-run only the headless placement check on main (read-only), under the lock as bridges.
L=/d/HimalayanTruckSim_UE/scratch/editor_lock.sh; W=D:/HimalayanTruckSim_UE/claude_temp/bridges/ue; D=/d/HimalayanTruckSim_UE/claude_temp/bridges/ue
E=D:/UE/UE_5.8/Engine/Binaries/Win64; U=D:/HimalayanTruckSim_UE/HimalayanTruckSim/HimalayanTruckSim.uproject; T=D:/HimalayanTruckSim_UE/HimalayanTruckSim/Tools/blender/bridges
PS="powershell -NoProfile -ExecutionPolicy Bypass -File"
bash $L acquire bridges 3600 || exit 1
MSYS_NO_PATHCONV=1 HTS_BRIDGE_REPORT=$W/ue_report_main.json $PS $W/launch.ps1 $E/UnrealEditor-Cmd.exe $W/main_check.log 900 $U -run=pythonscript -script=$T/ue_check_main.py -unattended -nosplash -nullrhi -stdout
echo "check run exit $?"; grep -E "HTSBRIDGE" $D/main_check.log | tail -1 | cut -c1-200
bash $L release bridges
"/c/Program Files/Blender Foundation/Blender 5.2/blender.exe" -b --factory-startup --python-exit-code 1 --python $T/check_ue_bridges.py -- $W/ue_report_main.json > $D/main_check_bridges.txt 2>&1; echo "placement check exit $?"; grep -E "^FAIL|RESULT" $D/main_check_bridges.txt | head -8
