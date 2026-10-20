#!/bin/bash
# the Python chain for the Uttarakhand map, second run (whole-landscape mask): rivers, lakes -> network -> route -> finalize -> structures -> validate
cd /d/HimalayanTruckSim_UE/HimalayanTruckSim
export HTS_REGION=uttarakhand
S=/d/HimalayanTruckSim_UE/scratch
echo "== rivers $(date +%T)";    python -u -I Tools/kumaon/build_rivers.py > $S/uk_rivers.log 2>&1 || exit 1
echo "== lakes $(date +%T)";     python -u -I Tools/kumaon/build_lakes.py > $S/uk_lakes.log 2>&1 || exit 1
echo "== network $(date +%T)";   python -u -I Tools/roads/network.py > $S/uk_network.log 2>&1 || exit 1
echo "== route $(date +%T)";     python -u -I Tools/kumaon/route_roads.py --workers 20 --budget-min 30 > $S/uk_route.log 2>&1 || exit 1
echo "== finalize $(date +%T)";  python -u -I Tools/kumaon/finalize_roads.py > $S/uk_finalize.log 2>&1 || exit 1
echo "== structures $(date +%T)"; python -u -I Tools/roads/structures.py > $S/uk_structures.log 2>&1 || exit 1
echo "== validate $(date +%T)";  python -u -I Tools/roads/validate_network.py > $S/uk_validate.log 2>&1
echo "== chain done $(date +%T)"
