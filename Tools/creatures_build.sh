#!/usr/bin/env bash
# npc life (agent creatures): one editor build of this copy inside the queue
cd "$(dirname "$0")/.."
P="$(cygpath -w "$PWD")"
bash Tools/uqueue.sh build creatures >/dev/null
powershell -NoProfile -Command "& 'C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat' JeebslandEditor Win64 Development '$P\Jeebsland.uproject' -waitmutex" > Saved/creatures_scratch/build.log 2>&1
bash Tools/uqueue.sh release creatures >/dev/null
grep -E "error|Result:" Saved/creatures_scratch/build.log | tail -20
