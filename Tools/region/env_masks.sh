#!/bin/bash
# landscape material masks of a region from a generator run (the editor imports them; nothing here touches it): usage env_masks.sh <region> <run tag of scratch/uk_out>
R=${1:?region}
TAG=${2:?run tag}
cd /d/HimalayanTruckSim_UE/HimalayanTruckSim || exit 1
export HTS_REGION=$R
S=/d/HimalayanTruckSim_UE/scratch
G=Data/Generated/$R
cp $S/uk_out/$TAG/net_prepared.json $G/kumaon_roads_prepared.json || exit 1
echo "== carved z npy $(date +%T)";  python -X utf8 -I $S/r16_to_npy.py $S/uk_out/$TAG/carved.r16 $G/kumaon_carved_z.npy || exit 1
echo "== land cover $(date +%T)";    python -X utf8 -u -I Tools/kumaon/build_landcover.py || exit 1
echo "== biome $(date +%T)";         python -X utf8 -u -I Tools/kumaon/build_biome.py || exit 1
echo "== ground $(date +%T)";        python -X utf8 -u -I Tools/kumaon/build_ground.py || exit 1
echo "== masks of $R done $(date +%T)"
