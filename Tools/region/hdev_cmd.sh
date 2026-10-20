#!/bin/bash
# runs one task of the dev copy headless. Usage: hdev_cmd.sh "-Task=... " [lines]; output in scratch/cmd_dev_out.txt
"/d/UE/UE_5.8/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" "D:/HimalayanTruckSim_UE/HtsDev/HtsDev.uproject" -run=HtsWorldGen $1 -unattended -nosplash -nullrhi -stdout -FullStdOutLogOutput > /d/HimalayanTruckSim_UE/scratch/cmd_dev_out.txt 2>&1
grep -E "LogHtsWorldGen|Execution of commandlet|Fatal|Assertion failed|Error:" /d/HimalayanTruckSim_UE/scratch/cmd_dev_out.txt | cut -c1-300 | tail -n ${2:-25}
