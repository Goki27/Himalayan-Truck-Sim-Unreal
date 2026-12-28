#!/bin/bash
# One lock for the main editor (Play sessions, automation tests, drives, restarts, installs): several sessions share it and their runs disturbed each other.
# usage: editor_lock.sh acquire <who> [max wait in seconds, default 1800]   |   editor_lock.sh release <who>   |   editor_lock.sh status
# Hold it for one job (30 minutes at most; a lock older than 60 minutes is taken over), release it when the job ends, also when it failed.
L=/d/HimalayanTruckSim_UE/scratch/editor.lock
case "$1" in
  acquire)
    who=${2:?who}; end=$((SECONDS + ${3:-1800}))
    until mkdir "$L" 2>/dev/null; do
      if [ -f "$L/owner" ]; then
        born=$(stat -c %Y "$L/owner" 2>/dev/null); now=$(date +%s); age=$(( now - ${born:-$now} ))     # released just now: no file, age 0
        if [ $age -gt 3600 ]; then echo "stale lock of $(cat $L/owner) taken over"; rm -rf "$L"; continue; fi
      fi
      if [ $SECONDS -ge $end ]; then echo "TIMEOUT: the editor lock is held by $(cat $L/owner 2>/dev/null)"; exit 1; fi
      sleep 10
    done
    echo "$who since $(date +%T)" > "$L/owner"; echo "editor lock acquired by $who" ;;
  release) rm -rf "$L"; echo "editor lock released by ${2:-?}" ;;
  status) if [ -d "$L" ]; then echo "held by $(cat $L/owner 2>/dev/null)"; else echo free; fi ;;
  *) echo "usage: editor_lock.sh acquire <who> [wait s] | release <who> | status"; exit 2 ;;
esac
