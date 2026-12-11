#!/usr/bin/env bash
# Online test of the Grabber diggers (Diggers.cpp): a world server and two knights in this project copy, off screen, port 7811.
#   bash Tools/digger_net.sh [3-second waits, default 110]   Takes three Unreal queue slots.
# The server checks the gang sleeps with nobody near (PASS asleep), puts A and B in the Goblin Warren: they wake and shout (PASS wake),
# throw rocks (PASS throw) and run into the passages (PASS run); A and B each beat one in three blows and pick up its loot (PASS kills,
# PASS loot); both leave and the gang sleeps again at its wall (PASS sleep). Each player logs JEEBDIGGERSEE every 3 s: every digger as
# index:state/health/last throw time, to compare A with B. Test accounts are deleted afterwards.
W="$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")"
WW="$(cygpath -w "$W")"
UE="C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe"
P="$WW\\Jeebsland.uproject"
cd "$W"; rm -f Saved/Logs/diggerS.log Saved/Logs/diggerA.log Saved/Logs/diggerB.log
for n in S A B; do bash Tools/uqueue.sh run digger-$n >/dev/null; done
MSYS_NO_PATHCONV=1 "$UE" "$P" -server -log -port=7811 -nullrhi -unattended -Multiprocess -LiveCoding=false -nosound -DiggerNetTest "-abslog=$W/Saved/Logs/diggerS.log" >/dev/null 2>&1 &
S=$!
for i in $(seq 1 60); do grep -q "JEEBDIGGER band:" Saved/Logs/diggerS.log 2>/dev/null && break; sleep 3; done
sleep 10
MSYS_NO_PATHCONV=1 "$UE" "$P" -game -RenderOffScreen -unattended -Multiprocess -LiveCoding=false -ResX=1280 -ResY=720 -nosound -DiggerNetA -JeebAutoLogin=diggerreva:testpw123:1:new -JeebWorldPort=7811 -JeebServer=127.0.0.1 "-abslog=$W/Saved/Logs/diggerA.log" >/dev/null 2>&1 &
A=$!
sleep 25
MSYS_NO_PATHCONV=1 "$UE" "$P" -game -RenderOffScreen -unattended -Multiprocess -LiveCoding=false -ResX=1280 -ResY=720 -nosound -DiggerNetB -JeebAutoLogin=diggerrevb:testpw123:1:new -JeebWorldPort=7811 -JeebServer=127.0.0.1 "-abslog=$W/Saved/Logs/diggerB.log" >/dev/null 2>&1 &
B=$!
for i in $(seq 1 ${1:-110}); do grep -q "JEEBDIGGERTEST stage 8" Saved/Logs/diggerS.log 2>/dev/null && break; sleep 3; done
sleep 3
kill $A $B $S 2>/dev/null; sleep 2
powershell -NoProfile -Command "Get-CimInstance Win32_Process -Filter \"Name like 'UnrealEditor%'\" | Where-Object { \$_.CommandLine -like ('*' + '$WW' + '\*') } | ForEach-Object { Stop-Process -Id \$_.ProcessId -Force }" 2>/dev/null
for n in S A B; do bash Tools/uqueue.sh release digger-$n >/dev/null; done
echo "== server"; grep -E "JEEBDIGGERTEST|JEEBDIGGER (band|grid|[0-9]+ .*(beaten|rock hits))|Error: |Ensure|Fatal" Saved/Logs/diggerS.log | cut -c30-330 | head -60
for n in A B; do echo "== $n"; grep -E "JEEBDIGGERSEE|Error: |Ensure|Fatal" Saved/Logs/digger$n.log | cut -c30-300 | head -60; done
rm -f Saved/Accounts/diggerrev* Saved/Characters/diggerrev*
