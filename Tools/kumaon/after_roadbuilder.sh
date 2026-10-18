#!/usr/bin/env bash
# Runs the offline map steps that depend on the RoadBuilder export (kumaon_rb_geometry.json), in order:
#   bridges (road x river) -> carve (lakes, rivers, roads to RB geometry, bridge spans left open) -> furniture -> biome
# then the editor steps: new landscape, markings, furniture + bridges, rivers + lakes, biome texture.
# Usage: bash Tools/kumaon/after_roadbuilder.sh [offline|editor|all]   (default all)
set -euo pipefail
cd "$(dirname "$0")"
export PYTHONIOENCODING=utf-8
step=${1:-all}
if [[ $step == offline || $step == all ]]; then
  python -I build_bridges.py
  python -I carve.py
  python -I place_furniture.py
  python -I build_biome.py
fi
if [[ $step == editor || $step == all ]]; then
  for s in ue_replace_landscape.py ue_markings.py ue_import_furniture.py ue_build_rivers.py ue_import_biome.py; do
    echo "== $s"; python ue_run.py "$s" 3600
  done
fi
