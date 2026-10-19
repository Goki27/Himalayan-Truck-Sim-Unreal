#!/bin/bash
# Road network pipeline, step by step: network -> route -> finalize (junction pads) -> validate -> carve (terrain to the roads) -> meshes.
# After it, in the open editor: Tools/kumaon/ue_replace_landscape.py (new heightmap) and Tools/roads/ue_roads_import.py (cells).
# Usage: bash Tools/roads/run_network.sh [route budget minutes]
set -e
cd "$(dirname "$0")/../.."
BUDGET=${1:-20}
echo "== network";   python -u -I Tools/roads/network.py
echo "== route";     python -u -I Tools/kumaon/route_roads.py --budget-min $BUDGET
echo "== finalize";  python -u -I Tools/kumaon/finalize_roads.py
echo "== structures"; python -u -I Tools/roads/structures.py
echo "== validate";  python -u -I Tools/roads/validate_network.py
echo "== hairpins";  python -u -I Tools/roads/selfoverlap.py
echo "== landmarks"; python -u -I Tools/kumaon/place_landmarks.py
echo "== carve";     python -u -I Tools/kumaon/carve.py
echo "== meshes";    python -u -I Tools/roads/gen_roads.py
echo "== pipeline done"
