#!/usr/bin/env bash
# Silver Point mountain work (agent terrain, 2026-12-08): one editor build of this copy inside the queue (slot name "mountain").
cd "$(dirname "$0")/.."
P="$(cygpath -w "$(pwd)")"
bash Tools/uqueue.sh build mountain >/dev/null
powershell -NoProfile -Command "& 'C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat' JeebslandEditor Win64 Development '$P\Jeebsland.uproject' -waitmutex" > Saved/Logs/mountain_build.txt 2>&1
bash Tools/uqueue.sh release mountain >/dev/null
grep -E "error|Result:" Saved/Logs/mountain_build.txt | tail -12
