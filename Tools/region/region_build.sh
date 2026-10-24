#!/bin/bash
# One region (Data/Regions/regions.json) from the downloaded tiles and map files to the network the road generator takes. C++ tasks only (no Python), headless, offline, D: only.
#   usage: [SKIP="stage ..."] [OUT_ROOT=<folder>] region_build.sh <region> [first stage]
#   stages: heightmap extract_roads network numbered route repair pads extract_other water bridges places building_inputs structures   (the first stage resumes a run; SKIP leaves stages out)
# Needs: the SRTM tiles of the region (Data/Raw/dem) and the Geofabrik files named in the region's 'pbf' list (Data/Raw/osm/geofabrik); both are downloads (Tools/osm/fetch_*.py, on a machine with a network).
# Result under OUT_ROOT (default Data/): Raw/osm/<region>/ (roads.json, controls.json, water.json, places.json, ...), Generated/<region>/ (kumaon_base.r16 / _z.npy, kumaon_roads.json = the network for the generator,
#   kumaon_roads_pre.json, kumaon_roads_lost.json, kumaon_rivers.json, osm_bridges.json, kumaon_places.json; one folder per road stage under chain/), Regions/<region>/building_*.json. Logs in scratch/reg/<region>/.
#   OUT_ROOT=<scratch folder> makes a trial run that touches none of the data in Data/.
# The C++ stages run in the dev copy HtsDev (scratch/hdev_cmd.sh) and wait until no other headless editor is running (they share the DLL and one scratch file).
# The generator itself: scratch/run_gen_region.sh <tag> Data/Generated/<region>/kumaon_roads.json <region> "-Places=Data/Regions/<region>/building_places.json ..."
# Not in this chain: the acceptance checks (the generator run does them: N-series). Stage `numbered` makes the numbered-road skeleton (kumaon_roads_numbered.json) that the plugin's restore stage reads.
R=${1:?region id}
FROM=${2:-heightmap}
P=D:/HimalayanTruckSim_UE/HimalayanTruckSim
PB=/d/HimalayanTruckSim_UE/HimalayanTruckSim
S=/d/HimalayanTruckSim_UE/scratch
OUT=${OUT_ROOT:-$P/Data}                       # where everything is written (Windows form, for the tasks)
OUTB=$(echo "$OUT" | sed 's#^\([A-Za-z]\):#/\L\1#')   # the same folder in shell form, for cp
GEN=$OUT/Generated/$R; RAW=$OUT/Raw/osm/$R; REG=$OUT/Regions/$R
GENB=$OUTB/Generated/$R
L=$S/reg/$R
mkdir -p $L $GENB
cd $PB || exit 1
ORDER="heightmap extract_roads network numbered route repair pads extract_other water bridges places building_inputs structures"
GO=0
[[ " $ORDER " == *" $FROM "* ]] || { echo "unknown stage $FROM"; exit 2; }
REGIONS=$P/Data/Regions/regions.json
GEOFABRIK=$P/Data/Raw/osm/geofabrik
CH=$GEN/chain

wait_idle() { while tasklist | grep -qi "UnrealEditor-Cmd"; do echo "  waiting for another headless run $(date +%T)"; sleep 30; done; }
stage() {                                   # stage <name> <command...>: runs it when it is the first stage or after it, logs to $L/<name>.log
    local n=$1; shift
    [ $n == $FROM ] && GO=1
    [ $GO == 1 ] || return 0
    [[ " $SKIP " == *" $n "* ]] && return 0
    echo "== $n $(date +%T)"
    "$@" > $L/$n.log 2>&1 || { echo "FAILED $n (see $L/$n.log)"; tail -n 5 $L/$n.log; exit 1; }
}
# runs one task of the dev copy; fails when the task logged an error (hdev_cmd.sh itself only prints the last lines)
cpp() { wait_idle; bash $S/hdev_cmd.sh "$1" 40; ! grep -q "LogHtsWorldGen: Error" $S/cmd_dev_out.txt; }
copy() { mkdir -p $(dirname $2) && cp $1 $2; }

stage heightmap       cpp "-Task=BuildHeightmap -Dem=$P/Data/Raw/dem -Out=$GEN -Regions=$REGIONS -Region=$R"
stage extract_roads   cpp "-Task=ExtractOsm -Regions=$REGIONS -Region=$R -PbfFolder=$GEOFABRIK -Out=$RAW"
stage network         cpp "-Task=BuildRoadNetwork -Roads=$RAW/roads.json -Terrain=$GEN/kumaon_base_z.npy -Out=$CH/network -Regions=$REGIONS -Region=$R"
stage numbered        cpp "-Task=BuildRoadNetwork -Numbered -Roads=$RAW/roads.json -Terrain=$GEN/kumaon_base_z.npy -Out=$GEN -Regions=$REGIONS -Region=$R"
stage route           cpp "-Task=RouteRoads -Roads=$CH/network/kumaon_roads_raw.json -Terrain=$GEN/kumaon_base_z.npy -Out=$CH/route"
stage repair          cpp "-Task=FinalizeRepair -Roads=$CH/route/kumaon_roads_raw.json -Out=$CH/repair"
stage pads            cpp "-Task=FinalizePads -Roads=$CH/repair/kumaon_roads_raw.json -Terrain=$GEN/kumaon_base_z.npy -Out=$CH/pads"
stage extract_other   cpp "-Task=BuildOsmLayers -Out=$RAW -Regions=$REGIONS -Region=$R -PbfFolder=$GEOFABRIK"
stage water           cpp "-Task=BuildWater -Raw=$RAW/water.json -Base=$GEN/kumaon_base_z.npy -Out=$GEN -Regions=$REGIONS -Region=$R"
stage bridges         cpp "-Task=BuildOsmBridges -Roads=$RAW/roads.json -Out=$GEN -Regions=$REGIONS -Region=$R"
stage places          cpp "-Task=BuildPlaces -Raw=$RAW/places.json -Ground=$GEN/kumaon_base_z.npy -Out=$GEN -Regions=$REGIONS -Region=$R"
stage building_inputs cpp "-Task=BuildBuildingInputs -Places=$GEN/kumaon_places.json -Buildings=$RAW/buildings.npz -Pois=$RAW/pois.json -Out=$REG -Regions=$REGIONS -Region=$R -Kits=$P/Data/Regions/building_kits.json"
stage structures      cpp "-Task=DataStructures -Roads=$CH/pads/kumaon_roads_pre.json -Terrain=$GEN/kumaon_base_z.npy -Rivers=$GEN/kumaon_rivers.json -Out=$CH/structures"
if [ $GO == 1 ] && [ -f $GENB/chain/structures/kumaon_roads.json ]; then          # the result of the road chain where the generator and the other tools read it
    for f in kumaon_roads.json; do copy $GENB/chain/structures/$f $GENB/$f; done
    for f in kumaon_roads_pre.json kumaon_roads_lost.json; do [ -f $GENB/chain/pads/$f ] && copy $GENB/chain/pads/$f $GENB/$f; done
fi
echo "== region $R done $(date +%T)"
