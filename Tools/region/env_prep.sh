#!/bin/bash
# environment data of the Uttarakhand map after the extraction (scratch/uk_extract2.log says "done"): put the new extract in place, land cover raster, biome texture
set -e
cd /d/HimalayanTruckSim_UE/HimalayanTruckSim
V2=Data/Raw/osm/uttarakhand_v2
RAW=Data/Raw/osm/uttarakhand
echo "== extract into place $(date +%T)"
test -f $V2/places.json && test -f $V2/landcover.json
mkdir -p $RAW/_v1_backup
for f in water.json places.json admin.json; do [ -f $RAW/$f ] && cp -n $RAW/$f $RAW/_v1_backup/$f; cp $V2/$f $RAW/$f; done
for f in landcover.json pois.json buildings.npz; do [ -f $V2/$f ] && cp $V2/$f $RAW/$f; done
ls -la $RAW | cut -c30-120
export HTS_REGION=uttarakhand
echo "== places $(date +%T)"
python -X utf8 -I Tools/kumaon/build_places.py
echo "== land cover $(date +%T)"
python -X utf8 -u -I Tools/kumaon/build_landcover.py
echo "== biome $(date +%T)"
python -X utf8 -u -I Tools/kumaon/build_biome.py
echo "== env prep done $(date +%T)"
