#!/bin/bash
# Closes the open editor (after saving), rebuilds the MAIN project binary of the plugin (panel, settings class, all passes), reopens the editor and waits until it answers.
# usage: main_rebuild.sh <build log name>     (run only when no import / script is running in the editor; the producer is told afterwards)
LOGN=${1:-main_rebuild}
S=/d/HimalayanTruckSim_UE/scratch
cd /d/HimalayanTruckSim_UE/HimalayanTruckSim || exit 1
echo "== save everything $(date +%T)"
cat > $S/save_all.py <<'PYEOF'
import unreal
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
dm = unreal.EditorLoadingAndSavingUtils.get_dirty_map_packages()
dc = unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()
print('DIRTY after save: maps', len(dm), 'content', len(dc))
PYEOF
timeout 900 python Tools/kumaon/ue_run.py ../scratch/save_all.py 800 2>&1 | grep -E "DIRTY|RESULT"
echo "== quit editor $(date +%T)"
timeout 120 python Tools/kumaon/ue_run.py ../scratch/quit_editor.py 60 2>&1 | tail -n 2
for i in $(seq 1 60); do
  if ! tasklist //FI "IMAGENAME eq UnrealEditor.exe" 2>/dev/null | grep -q UnrealEditor.exe; then break; fi
  sleep 5
done
if tasklist //FI "IMAGENAME eq UnrealEditor.exe" 2>/dev/null | grep -q UnrealEditor.exe; then echo "editor still running after 5 minutes: stop"; exit 2; fi
echo "== editor closed $(date +%T)"
bash $S/hws_build.sh $LOGN
echo "== start editor $(date +%T)"
powershell.exe -NoProfile -Command "Start-Process -FilePath 'D:\UE\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe' -ArgumentList '\"D:\HimalayanTruckSim_UE\HimalayanTruckSim\HimalayanTruckSim.uproject\"'"
for i in $(seq 1 120); do
  out=$(timeout 40 python Tools/kumaon/ue_run.py ../scratch/read_cam.py 30 2>&1 | grep CAMERA)
  if [ -n "$out" ]; then echo "$out"; break; fi
  sleep 10
done
echo "== editor answers $(date +%T)"
