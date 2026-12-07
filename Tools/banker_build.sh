#!/usr/bin/env bash
# towns polish (agent banker): one editor build of this copy inside the queue
cd "$(dirname "$0")/.."
P="$(cygpath -w "$PWD")"
bash Tools/uqueue.sh build banker >/dev/null
powershell -NoProfile -Command "& 'C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat' JeebslandEditor Win64 Development '$P\Jeebsland.uproject' -waitmutex" 2>&1 | grep -E "error|Result:" | tail -8
bash Tools/uqueue.sh release banker >/dev/null
