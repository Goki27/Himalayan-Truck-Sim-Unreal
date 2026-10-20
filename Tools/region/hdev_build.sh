#!/bin/bash
# builds the dev copy of the plugin (the main editor can stay open). Usage: hdev_build.sh <logname>
LOG=/d/HimalayanTruckSim_UE/scratch/${1:-build_dev}.log
bash /d/HimalayanTruckSim_UE/scratch/hdev_sync.sh || exit 1
cmd.exe //c "D:\UE\UE_5.8\Engine\Build\BatchFiles\Build.bat HtsDevEditor Win64 Development -Project=D:\HimalayanTruckSim_UE\HtsDev\HtsDev.uproject -WaitMutex -NoHotReloadFromIDE" > $LOG 2>&1
echo "BUILD EXIT $?" >> $LOG
grep -E "error C|error LNK|Error:|BUILD EXIT|Total execution|Result:" $LOG | head -40 | cut -c1-300
