#!/bin/bash
# the environment data of the Uttarakhand map after a plugin run: carved height npy, biome, ground, villages, forest, rocks. usage: uk_env_rebuild.sh <tag>
TAG=${1:?tag}
cd /d/HimalayanTruckSim_UE/HimalayanTruckSim || exit 1
export HTS_REGION=uttarakhand
S=/d/HimalayanTruckSim_UE/scratch
G=Data/Generated/uttarakhand
R16=$S/uk_out/$TAG/carved.r16
cp $S/uk_out/$TAG/net_prepared.json $G/kumaon_roads_prepared.json || exit 1
echo "== carved z npy $(date +%T)";  python -X utf8 -I $S/r16_to_npy.py $R16 $G/kumaon_carved_z.npy || exit 1
echo "== biome $(date +%T)";         python -X utf8 -u -I Tools/kumaon/build_biome.py || exit 1
echo "== ground $(date +%T)";        python -X utf8 -u -I Tools/kumaon/build_ground.py || exit 1
echo "== villages $(date +%T)";      python -X utf8 -u -I Tools/kumaon/build_villages.py || exit 1
echo "== forest $(date +%T)";        python -X utf8 -u -I Tools/kumaon/build_forest.py --r16 $R16 || exit 1
echo "== rocks $(date +%T)";         python -X utf8 -u -I Tools/kumaon/build_rocks.py --r16 $R16 --big 3.5 --small 12 || exit 1
echo "== env rebuild done $(date +%T)"
