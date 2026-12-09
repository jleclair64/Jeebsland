#!/usr/bin/env bash
# Online check of the waterfall's solid rock (2026-12-08, Waterfalls.cpp): a world server and one player in this project copy, off screen,
# port 7795; prints both machines' JEEBFALL lines (the "solid ... hash=" and "built ... hash=" values must match; a player builds the
# world twice, the login backdrop first: compare its last lines).
#   bash Tools/fall_net.sh [seconds the client runs, default 150]      Takes two queue slots (this copy's folder name, and that plus 2).
W="$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")"
WW="$(cygpath -w "$W")"
N="$(basename "$W")"
UE="C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe"
P="$WW\\Jeebsland.uproject"
cd "$W"; rm -f Saved/Logs/fallnS.log Saved/Logs/fallnC.log Saved/Accounts/fallnet* Saved/Characters/fallnet*
bash Tools/uqueue.sh run $N >/dev/null; bash Tools/uqueue.sh run ${N}2 >/dev/null
MSYS_NO_PATHCONV=1 "$UE" "$P" -server -log -port=7795 -nullrhi -unattended -Multiprocess -LiveCoding=false -nosound "-abslog=$WW\\Saved\\Logs\\fallnS.log" >/dev/null 2>&1 &
for i in $(seq 1 60); do grep -q "JEEBFILL total" Saved/Logs/fallnS.log 2>/dev/null && break; sleep 3; done
sleep 8
MSYS_NO_PATHCONV=1 "$UE" "$P" -game -RenderOffScreen -unattended -Multiprocess -LiveCoding=false -ResX=640 -ResY=360 -nosound -JeebAutoLogin=fallnet:testpw123:1:new -JeebWorldPort=7795 -JeebServer=127.0.0.1 "-abslog=$WW\\Saved\\Logs\\fallnC.log" >/dev/null 2>&1 &
sleep ${1:-150}
powershell -NoProfile -Command "Get-CimInstance Win32_Process -Filter \"Name like 'UnrealEditor%'\" | Where-Object { \$_.CommandLine -like ('*' + '$WW' + '\*') } | ForEach-Object { Stop-Process -Id \$_.ProcessId -Force }" 2>/dev/null
bash Tools/uqueue.sh release $N >/dev/null; bash Tools/uqueue.sh release ${N}2 >/dev/null
rm -f Saved/Accounts/fallnet* Saved/Characters/fallnet*
echo "== server errors"; grep -E "Error: |Fatal|Ensure" Saved/Logs/fallnS.log | cut -c30-250 | head -5
echo "== client joined"; grep -E "Join succeeded|JEEBLOGIN|logged in" Saved/Logs/fallnC.log | cut -c30-200 | head -3
for n in fallnS fallnC; do echo "-- $n"; grep -E "JEEBFALL (solid|built|set piece)" Saved/Logs/$n.log | cut -c30-260; done
