#!/bin/bash
# finalize -> structures -> validate of the Uttarakhand map (the network and the routing stay as they are): after a change in finalize_roads.py
cd /d/HimalayanTruckSim_UE/HimalayanTruckSim
export HTS_REGION=uttarakhand
S=/d/HimalayanTruckSim_UE/scratch
echo "== finalize $(date +%T)";   python -u -I Tools/kumaon/finalize_roads.py > $S/uk_finalize3.log 2>&1 || { echo FAILED finalize; exit 1; }
echo "== structures $(date +%T)"; python -u -I Tools/roads/structures.py > $S/uk_structures3.log 2>&1 || { echo FAILED structures; exit 1; }
echo "== validate $(date +%T)";   python -u -I Tools/roads/validate_network.py > $S/uk_validate3.log 2>&1
echo "== chain3 done $(date +%T)"
