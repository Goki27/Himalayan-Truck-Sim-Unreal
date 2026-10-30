#!/bin/bash
# Bridge kit tests, headless (no render). Usage: bash run_tests.sh   -> params unit tests, kit tests, break tests; exit 1 on any failure.
B="/c/Program Files/Blender Foundation/Blender 5.2/blender.exe"
HERE="$(cd "$(dirname "$0")" && pwd)"
LOGD=/d/HimalayanTruckSim_UE/claude_temp/bridges/logs; mkdir -p "$LOGD"
RC=0
for T in check_bridge_params.py check_bridge_kit.py break_bridge_kit.py; do
  LOG=$LOGD/${T%.py}_$(date +%H%M%S).log
  "$B" -b --factory-startup --python-exit-code 1 --python "$HERE/$T" > "$LOG" 2>&1; R=$?
  grep -E "^(FAIL|RESULT)|Traceback|Error:" "$LOG" | head -40
  echo "$T exit $R  log $LOG"; [ $R -ne 0 ] && RC=1
done
exit $RC
