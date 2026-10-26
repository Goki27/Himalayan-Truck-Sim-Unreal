#!/bin/bash
# The Himalayan conifers (deodar CO_Deodar_01..04, hemlock CO_Hemlock_01..03): Blender builds the game FBX, the headless importer and the C++ task BuildTreeAssets make the assets.
# Sources (outside git, licence verdict in Docs/ASSET_INVENTORY.md): D:\HimalayanTruckSim_UE\assets\tree\cedar-tree and ...\ja19-tsuga-diversifolia-japanese-hemlock
# Work folder: D:\HimalayanTruckSim_UE\claude_temp\trees (work\hemlock_src_<k>.blend from extract_hemlock.py, out\<species>\ previews and blends). Result: assets\tree\_ready\CO_<Species>\ (FBX + textures + import_trees.tsv).
# Usage: run_trees.sh blender   (the FBX and textures)   |   run_trees.sh unreal <project dir of a PRIVATE copy>   (import + materials; the main editor stays open)
B="C:/Program Files/Blender Foundation/Blender 5.2/blender.exe"
T=$(dirname "$0")
W=D:/HimalayanTruckSim_UE/claude_temp/trees
case $1 in
  blender)
    mkdir -p $W/work $W/out/hemlock $W/out/deodar
    [ -f $W/work/hemlock_src_5.blend ] || "$B" -b --factory-startup --python $T/extract_hemlock.py -- "D:/HimalayanTruckSim_UE/assets/tree/ja19-tsuga-diversifolia-japanese-hemlock/source/primary upload/primary upload/TsugaDiversifolia-Master.fbx" $W/work
    "$B" -b --factory-startup --python $T/build_hemlock.py -- $W/out/hemlock 1 2 3
    "$B" -b --factory-startup --python $T/build_deodar.py -- $W/out/deodar 1 2 3 4
    for s in Deodar Hemlock; do mkdir -p D:/HimalayanTruckSim_UE/assets/tree/_ready/CO_$s/textures; cp $W/out/$(echo $s | tr A-Z a-z)/textures/*.png D:/HimalayanTruckSim_UE/assets/tree/_ready/CO_$s/textures/; done ;;
  unreal)
    P=${2:?private project dir}
    export MSYS2_ARG_CONV_EXCL='*'
    E="/d/UE/UE_5.8/Engine/Binaries/Win64/UnrealEditor-Cmd.exe"
    rm -rf $P/Content/HimalayanTruckSim/Vegetation/Trees
    "$E" $P/HtsDev.uproject -run=HtsWorldGen -Task=ImportAssets -Manifest=D:/HimalayanTruckSim_UE/assets/tree/_ready/import_trees.tsv -MaxTexture=2048 -unattended -nosplash -nullrhi -Multiprocess
    "$E" $P/HtsDev.uproject -run=HtsWorldGen -Task=BuildTreeAssets -unattended -nosplash -nullrhi -Multiprocess
    rm -rf $P/Content/HimalayanTruckSim/Vegetation/Trees/_import ;;
  *) echo "usage: run_trees.sh blender | unreal <project dir>"; exit 2 ;;
esac
