#!/bin/bash
# Writes the ImportAssets manifests of the toll and station kits (Docs/TOLL_AND_STATION.md): source file <TAB> content folder <TAB> asset name <TAB> kind.
#   -Task=ImportAssets -Manifest=Data/Furniture/InfraTextures/import_manifest.tsv -MaxTexture=2048        textures first (the materials need them)
#   -Task=InfraMaterials -Dest=/Game/HimalayanTruckSim/Roads/Toll  and then -Dest=/Game/HimalayanTruckSim/Landmarks/Station (one folder per run: cmd.exe cuts an argument at a comma)  materials (the FBX import finds them by name in the mesh folder)
#   -Task=ImportAssets -Manifest=Data/Furniture/TollKit/import_manifest.tsv  and  StationKit/import_manifest.tsv      the meshes (UCX_ boxes become the collision)
ROOT=${1:-D:/HimalayanTruckSim_UE/HimalayanTruckSim}
mk() { # folder kitdest kind pattern
  out="$ROOT/Data/Furniture/$1/import_manifest.tsv"
  printf 'source\tdestination\tname\tkind\n' > "$out"
  for f in "$ROOT"/Data/Furniture/$1/$4; do
    [ -f "$f" ] || continue
    b=$(basename "$f"); n="${b%.*}"
    printf '%s/Data/Furniture/%s/%s\t%s\t%s\t%s\n' "$ROOT" "$1" "$b" "$2" "$n" "$3" >> "$out"
  done
  echo "$out: $(($(wc -l < "$out") - 1)) rows"
}
mk TollKit /Game/HimalayanTruckSim/Roads/Toll fbxkit '*.fbx'
mk StationKit /Game/HimalayanTruckSim/Landmarks/Station fbxkit '*.fbx'
mk InfraTextures /Game/HimalayanTruckSim/Infra/Textures texture '*.png'
