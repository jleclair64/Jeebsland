#!/usr/bin/env bash
# Writes Saved/PvpDump/ (ground snow, height and water every 10 m; the rivers; the coast) for Tools/pvp_borders.py: a server run with -JeebPvpDump.
W="$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")"; WW="$(cygpath -w "$W")"
UE="C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe"
cd "$W"; bash Tools/uqueue.sh run pvpdump >/dev/null
MSYS_NO_PATHCONV=1 timeout 600 "$UE" "$WW\\Jeebsland.uproject" -server -log -port=7793 -nullrhi -unattended -Multiprocess -LiveCoding=false -nosound -JeebPvpDump "-abslog=$WW\\Saved\\Logs\\pvpdump.log" >/dev/null 2>&1
bash Tools/uqueue.sh release pvpdump >/dev/null
grep -E "JEEBPVP|Fatal" Saved/Logs/pvpdump.log | cut -c30-300
