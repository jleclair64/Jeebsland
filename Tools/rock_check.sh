#!/usr/bin/env bash
# bash Tools/rock_check.sh TAG [switches]: a hidden server on Field until the building check logs
cd "$(dirname "$0")/.."; P="$(cygpath -w "$PWD")"; TAG=$1; shift
LOG="Saved/Logs/rock_$TAG.log"; rm -f "$LOG"
bash Tools/uqueue.sh run rock_$TAG >/dev/null
MSYS_NO_PATHCONV=1 timeout 400 "C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe" "$P\Jeebsland.uproject" /Game/Field -server -nullrhi -unattended -RenderOffScreen -Multiprocess -LiveCoding=false "$@" "-abslog=$P\Saved\Logs\rock_$TAG.log" >/dev/null 2>&1 &
PID=$!
for i in $(seq 1 380); do sleep 1; grep -q "JEEBHOUSECHECK [0-9]" "$LOG" 2>/dev/null && break; done
sleep 1; kill $PID 2>/dev/null; wait $PID 2>/dev/null
bash Tools/uqueue.sh release rock_$TAG >/dev/null
grep -E "JEEBROCK|JEEBHOUSECHECK|JEEBHOUSE " "$LOG" | cut -c30-400
