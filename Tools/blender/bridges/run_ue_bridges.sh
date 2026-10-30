#!/bin/bash
# Bridge kit in the private copy HtsDevInfra (never main): import (headless) -> check -> frames (GUI, DX12). Waits for the editor lock, holds it per step.
L=/d/HimalayanTruckSim_UE/scratch/editor_lock.sh; U=D:/HimalayanTruckSim_UE/HtsDevInfra/HtsDev.uproject; D=/d/HimalayanTruckSim_UE/claude_temp/bridges/ue
W=D:/HimalayanTruckSim_UE/claude_temp/bridges/ue; E=D:/UE/UE_5.8/Engine/Binaries/Win64
PS="powershell -NoProfile -ExecutionPolicy Bypass -File"
STEP=${1:-all}
if [ "$STEP" = all ] || [ "$STEP" = import ]; then
  bash $L acquire bridges 7200 || exit 1
  echo "materials start $(date +%T)"      # the infra materials FIRST in the destination folder: the import binds the M_HTS_Infra_* slots to them by name (env-gap's order); without it the meshes had no material
  MSYS_NO_PATHCONV=1 $PS $W/launch.ps1 $E/UnrealEditor-Cmd.exe $W/mats.log 900 $U -run=HtsWorldGen -Task=InfraMaterials -Dest=/Game/HimalayanTruckSim/Bridges/Kit -Replace -unattended -nosplash -nullrhi -stdout -FullStdOutLogOutput
  echo "materials exit $? $(date +%T)"; grep -E "infra materials:" $W/mats.log | tail -2 | cut -c1-200
  echo "import start $(date +%T)"
  MSYS_NO_PATHCONV=1 $PS $W/launch.ps1 $E/UnrealEditor-Cmd.exe $W/import.log 1800 $U -run=HtsWorldGen -Task=ImportAssets -Manifest=$W/import_manifest.tsv -Replace -unattended -nosplash -nullrhi -stdout -FullStdOutLogOutput
  echo "import exit $? $(date +%T)"
  bash $L release bridges
  MSYS_NO_PATHCONV=1 $PS D:/HimalayanTruckSim_UE/assets/bridges/check_ue_import.ps1 $W/import.log D:/HimalayanTruckSim_UE/assets/bridges/fbx/bridge_kit_manifest.json > $D/check_import.txt 2>&1
  echo "check exit $?"; tail -3 $D/check_import.txt
fi
if [ "$STEP" = all ] || [ "$STEP" = frames ]; then
  bash $L acquire bridges 7200 || exit 1
  echo "frames start $(date +%T)"
  MSYS_NO_PATHCONV=1 $PS $W/launch.ps1 $E/UnrealEditor.exe $W/frames_stdout.log 2700 $U '-ExecCmds="py D:/HimalayanTruckSim_UE/assets/bridges/ue_bridge_frames.py"' -unattended -nosplash -log=bridges_frames.log
  echo "frames exit $? $(date +%T)"
  bash $L release bridges
  cp /d/HimalayanTruckSim_UE/HtsDevInfra/Saved/Logs/bridges_frames.log $D/ 2>/dev/null
  ls $D/frames
fi
