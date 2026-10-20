#!/bin/bash
# generate run on the dev copy for a region: usage run_gen_region.sh <tag> <network json> [region folder = uttarakhand] [extra args]
T=${1:?tag}
NET=${2:?network}
REG=${3:-uttarakhand}
EXTRA=${4:-}
G=D:/HimalayanTruckSim_UE/HimalayanTruckSim/Data/Generated/$REG
S=D:/HimalayanTruckSim_UE/scratch
mkdir -p $S/uk_out/$T/cells
bash $S/hdev_cmd.sh "-Task=Generate -Network=$NET -Base=$G/kumaon_base.r16 -Inputs=$G -OutR16=$S/uk_out/$T/carved.r16 -OutDir=$S/uk_out/$T/cells -DumpNetwork=$S/uk_out/$T/net_prepared.json -QualityOut=$S/uk_out/$T/quality.json -Audit -AuditOut=$S/uk_out/$T/audit.json $EXTRA" 60 > $S/uk_out/$T/summary.txt
cp $S/cmd_dev_out.txt $S/uk_out/$T/log.txt
tail -n 12 $S/uk_out/$T/summary.txt | cut -c1-260
echo "RUN $T DONE"
