#!/bin/bash
# copies the plugin sources of the main project into the dev build project (Binaries / Intermediate of the copy are kept)
cmd.exe //c "robocopy D:\HimalayanTruckSim_UE\HimalayanTruckSim\Plugins\HtsWorldGen D:\HimalayanTruckSim_UE\HtsDev\Plugins\HtsWorldGen /MIR /XD Binaries Intermediate /NFL /NDL /NJH /NJS /NP" > /dev/null 2>&1
rc=$?
if [ $rc -ge 8 ]; then echo "SYNC FAILED $rc"; exit 1; fi
echo "synced"
