#!/usr/bin/env bash
# Waterfall set piece (agent lights/waterfall, 2026-12-08): one editor build of this copy inside the queue (slot name "lights").
cd "$(dirname "$0")/.."
P="$(cygpath -w "$(pwd)")"
bash Tools/uqueue.sh build lights >/dev/null
powershell -NoProfile -Command "& 'C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat' JeebslandEditor Win64 Development '$P\Jeebsland.uproject' -waitmutex" > Saved/Logs/fall_build.txt 2>&1
bash Tools/uqueue.sh release lights >/dev/null
grep -E "error|Result:" Saved/Logs/fall_build.txt | tail -12
