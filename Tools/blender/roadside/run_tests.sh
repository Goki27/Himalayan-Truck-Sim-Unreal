#!/bin/bash
# Runs the roadside kit tests headless (no render). Usage: bash run_tests.sh [--export <dir>]
B="/c/Program Files/Blender Foundation/Blender 5.2/blender.exe"
HERE="$(cd "$(dirname "$0")" && pwd)"
LOG=/d/HimalayanTruckSim_UE/claude_temp/env_gap/test_$(date +%H%M%S).log
"$B" -b --factory-startup --python-exit-code 1 --python "$HERE/check_env_gap_kit.py" -- "$@" > "$LOG" 2>&1
RC=$?
grep -E "^(FAIL|RESULT)|Error|Traceback" "$LOG" | head -60
echo "exit $RC  log $LOG"
exit $RC
