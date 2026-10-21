#!/bin/bash
# structures -> validate -> plugin run of the Uttarakhand map after a finalize run (the finalize output kumaon_roads_pre.json is there): usage uk_chain4.sh <tag> <network copy name>
TAG=${1:?tag}
NET=${2:?network copy name, e.g. net_uk_v4}
cd /d/HimalayanTruckSim_UE/HimalayanTruckSim
export HTS_REGION=uttarakhand
S=/d/HimalayanTruckSim_UE/scratch
echo "== structures $(date +%T)"; python -u -I Tools/roads/structures.py > $S/uk_structures_$TAG.log 2>&1 || { echo FAILED structures; exit 1; }
echo "== validate $(date +%T)";   python -u -I Tools/roads/validate_network.py > $S/uk_validate_$TAG.log 2>&1
cp Data/Generated/uttarakhand/kumaon_roads.json $S/uk_out/$NET.json
echo "== plugin run $(date +%T)"; bash $S/run_gen_region.sh $TAG D:/HimalayanTruckSim_UE/scratch/uk_out/$NET.json 2>&1 | tail -n 3
echo "== chain4 done $(date +%T)"
