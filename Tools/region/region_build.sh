#!/bin/bash
# One region (Data/Regions/regions.json) from the downloaded tiles and map files to the network the road generator takes. Headless, offline, D: only.
#   usage: [SKIP="stage ..."] region_build.sh <region> [first stage]     (the first stage resumes a run: heightmap extract_roads network route finalize extract_other water bridges places structures validate; SKIP leaves stages out)
# Needs: the SRTM tiles of the region (python Tools/osm/fetch_srtm.py --region <id>) and the Geofabrik files named in the region's 'pbf' list.
# Result: Data/Raw/osm/<region>/ (roads.json, controls.json, water.json, places.json ...), Data/Generated/<region>/ (kumaon_base.r16 / _z.npy, kumaon_roads.json = the network for the generator), logs in scratch/reg/<region>/.
# The C++ stages run in the dev copy HtsDev (scratch/hdev_cmd.sh) and wait until no other headless editor is running (they share the DLL and one scratch file).
# The generator itself: scratch/run_gen_region.sh <tag> Data/Generated/<region>/kumaon_roads.json <region> "-Places=Data/Regions/<region>/building_places.json ..."
R=${1:?region id}
FROM=${2:-heightmap}
P=D:/HimalayanTruckSim_UE/HimalayanTruckSim
PB=/d/HimalayanTruckSim_UE/HimalayanTruckSim
S=/d/HimalayanTruckSim_UE/scratch
L=$S/reg/$R
mkdir -p $L
cd $PB || exit 1
export HTS_REGION=$R
PY="python -X utf8 -u -I"
ORDER="heightmap extract_roads network route finalize extract_other water bridges places building_inputs structures validate"
GO=0
[[ " $ORDER " == *" $FROM "* ]] || { echo "unknown stage $FROM"; exit 2; }

reg() { python -I -c "import json,sys;r=json.load(open('Data/Regions/regions.json',encoding='utf-8'))['regions']['$R'];print($1)"; }
BBOX=$(reg "','.join(str(v) for v in r['download_bbox'])")
PBFS=$(reg "','.join('$P/Data/Raw/osm/geofabrik/%s.osm.pbf' % n for n in r['pbf'])")
wait_idle() { while tasklist | grep -qi "UnrealEditor-Cmd"; do echo "  waiting for another headless run $(date +%T)"; sleep 30; done; }
stage() {                                   # stage <name> <command...>: runs it when it is the first stage or after it, logs to $L/<name>.log
    local n=$1; shift
    [ $n == $FROM ] && GO=1
    [ $GO == 1 ] || return 0
    [[ " $SKIP " == *" $n "* ]] && return 0
    echo "== $n $(date +%T)"
    "$@" > $L/$n.log 2>&1 || { echo "FAILED $n (see $L/$n.log)"; tail -n 5 $L/$n.log; exit 1; }
}
cpp() { wait_idle; bash $S/hdev_cmd.sh "$1" 40; }

stage heightmap      cpp "-Task=BuildHeightmap -Dem=$P/Data/Raw/dem -Out=$P/Data/Generated/$R -Regions=$P/Data/Regions/regions.json -Region=$R"
stage extract_roads  cpp "-Task=ExtractOsm -Pbf=$PBFS -Bbox=$BBOX -Out=$P/Data/Raw/osm/$R"
stage network        cpp "-Task=BuildRoadNetwork -Roads=$P/Data/Raw/osm/$R/roads.json -Terrain=$P/Data/Generated/$R/kumaon_base_z.npy -Out=$P/Data/Generated/$R -Regions=$P/Data/Regions/regions.json -Region=$R"
stage route          $PY Tools/kumaon/route_roads.py --workers 16 --budget-min 30
stage finalize       $PY Tools/kumaon/finalize_roads.py
stage extract_other  cpp "-Task=BuildOsmLayers -Out=$P/Data/Raw/osm/$R -Regions=$P/Data/Regions/regions.json -Region=$R -PbfFolder=$P/Data/Raw/osm/geofabrik"
stage water          cpp "-Task=BuildWater -Raw=$P/Data/Raw/osm/$R/water.json -Base=$P/Data/Generated/$R/kumaon_base_z.npy -Out=$P/Data/Generated/$R -Regions=$P/Data/Regions/regions.json -Region=$R"
stage bridges        cpp "-Task=BuildOsmBridges -Roads=$P/Data/Raw/osm/$R/roads.json -Out=$P/Data/Generated/$R -Regions=$P/Data/Regions/regions.json -Region=$R"
stage places         cpp "-Task=BuildPlaces -Raw=$P/Data/Raw/osm/$R/places.json -Ground=$P/Data/Generated/$R/kumaon_base_z.npy -Out=$P/Data/Generated/$R -Regions=$P/Data/Regions/regions.json -Region=$R"
stage building_inputs cpp "-Task=BuildBuildingInputs -Places=$P/Data/Generated/$R/kumaon_places.json -Buildings=$P/Data/Raw/osm/$R/buildings.npz -Pois=$P/Data/Raw/osm/$R/pois.json -Out=$P/Data/Regions/$R -Regions=$P/Data/Regions/regions.json -Region=$R -Kits=$P/Data/Regions/building_kits.json"
stage structures     $PY Tools/roads/structures.py
stage validate       $PY Tools/roads/validate_network.py
echo "== region $R done $(date +%T)"
