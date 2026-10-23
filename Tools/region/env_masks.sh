#!/bin/bash
# landscape material masks of a region from a generator run (the editor imports them; nothing here touches it): usage env_masks.sh <region> <run tag of scratch/uk_out>
# no Python since 2026-10-24: land cover and the biome / ground textures come from -Task=BuildLandCover and -Task=BuildEnv (HtsEnvGen)
R=${1:?region}
TAG=${2:?run tag}
cd /d/HimalayanTruckSim_UE/HimalayanTruckSim || exit 1
S=/d/HimalayanTruckSim_UE/scratch
SW=D:/HimalayanTruckSim_UE/scratch
P=D:/HimalayanTruckSim_UE/HimalayanTruckSim
G=Data/Generated/$R
GW=$P/Data/Generated/$R
cp $S/uk_out/$TAG/net_prepared.json $G/kumaon_roads_prepared.json || exit 1
echo "== land cover $(date +%T)"
bash $S/hdev_cmd.sh "-Task=BuildLandCover -Raw=$P/Data/Raw/osm/$R/landcover.json -Out=$GW -Regions=$P/Data/Regions/regions.json -Region=$R" 20
[ -f $G/kumaon_landcover.npy ] || { echo "FAILED land cover"; exit 1; }
echo "== biome and ground $(date +%T)"
bash $S/hdev_cmd.sh "-Task=BuildEnv -Steps=biome,ground -Roads=$GW/kumaon_roads_prepared.json -R16=$SW/uk_out/$TAG/carved.r16 -Base=$GW/kumaon_base_z.npy -Gen=$GW -Regions=$P/Data/Regions/$R -Out=$GW" 20
[ -f $G/kumaon_biome.png ] && [ -f $G/kumaon_ground.png ] || { echo "FAILED biome / ground"; exit 1; }
echo "== masks of $R done $(date +%T)"
