#!/bin/bash
# Road network QA scoreboard (no editor needed): every check that must read zero (or close) before the roads are shown.
# Usage: bash Tools/roads/qa.sh
cd "$(dirname "$0")/../.."
echo "== network checks";  python -u -I Tools/roads/validate_network.py 2>&1 | grep -E "roads,|overlap:|connection:|grade:|curve:"
echo "== hairpin legs";    python -u -I Tools/roads/selfoverlap.py 2>&1 | head -1
echo "== connectivity";    python -u -I Tools/roads/components.py --classes 0,1,2,3,4 2>&1 | head -4
echo "== islands";         python -u -I Tools/roads/islands.py 2>&1 | head -1
echo "== gaps (main roads that stop short of another road)"; python -u -I Tools/roads/gaps.py --classes 0,1,2 --reach 90 2>&1 | head -3
echo "== mesh vs ground, joints, pads"; python -u -I Tools/roads/audit_mesh.py 2>&1 | grep -E "cells,|bad vertices|blobs on|ordinary roads|joints:|pad arms|short roads|within 30"
echo "== bridge decks: ground above the deck surface"; python -u -I Tools/roads/audit_decks.py --top 3 2>&1 | head -4
echo "== main-road free ends (why)"; python -u -I Tools/roads/ends_report.py 2>&1 | head -8
echo "== junction pads: holes and needles"; python -u -I Tools/roads/audit_pads.py --top 3 2>&1 | head -5
echo "== junction pad shapes (spikes, notches, long slabs)"; python -u -I Tools/roads/audit_pad_shape.py --top 4 2>&1 | head -6
echo "== junction pads touching no / one road strip"; python -u -I Tools/roads/audit_pad_touch.py 2>&1 | head -1
echo "== why the buried / floating blobs are there"; python -u -I Tools/roads/diag_blobs.py --min 1.0 2>&1 | grep -E "^[0-9]+ \("
