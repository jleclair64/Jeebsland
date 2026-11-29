#!/usr/bin/env bash
# Online test of the ladders up Silver Point's cliff (2026-11-29; KnightCharacterMovement.cpp TickLadderTest): a world server and two players in
# this project copy, headless or off screen, on port 7793.   bash Tools/ladder_net.sh [ladder 0-5, default 3] [seconds, default 150]
# Takes three Unreal queue slots. The server stands both players at the ladder's foot; the first (a knight) climbs it 6 s after the second
# (a wizard, -PlayAs=Wizard) arrives, then the wizard climbs. Read JEEBLADDER (server and client: PASS standing on the ledge above, corrections)
# and JEEBLADDERSEE (what each player saw of the other's climb). Test accounts are deleted afterwards.
W="$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")"
WW="$(cygpath -w "$W")"
UE="C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe"
P="$WW\\Jeebsland.uproject"
N="${1:-3}"
cd "$W"; rm -f Saved/Logs/ladS.log Saved/Logs/ladA.log Saved/Logs/ladB.log; rm -f Saved/Accounts/ladnet* Saved/Characters/ladnet*
for n in S A B; do bash Tools/uqueue.sh run lad-$n >/dev/null; done
MSYS_NO_PATHCONV=1 "$UE" "$P" -server -log -port=7793 -nullrhi -unattended -Multiprocess -LiveCoding=false -nosound -NetLadder=$N "-abslog=$WW\\Saved\\Logs\\ladS.log" >/dev/null 2>&1 &
S=$!
for i in $(seq 1 60); do grep -q "JEEBFILL total" Saved/Logs/ladS.log 2>/dev/null && break; sleep 3; done
sleep 8
MSYS_NO_PATHCONV=1 "$UE" "$P" -game -RenderOffScreen -unattended -Multiprocess -LiveCoding=false -ResX=640 -ResY=360 -nosound -NetLadder=$N -NetLadderClimb=6 -JeebAutoLogin=ladneta:testpw123:1:new -JeebWorldPort=7793 -JeebServer=127.0.0.1 "-abslog=$WW\\Saved\\Logs\\ladA.log" >/dev/null 2>&1 &
A=$!
sleep 25
MSYS_NO_PATHCONV=1 "$UE" "$P" -game -RenderOffScreen -unattended -Multiprocess -LiveCoding=false -ResX=640 -ResY=360 -nosound -PlayAs=Wizard -NetLadder=$N -NetLadderClimb=26 -JeebAutoLogin=ladnetb:testpw123:1:new -JeebWorldPort=7793 -JeebServer=127.0.0.1 "-abslog=$WW\\Saved\\Logs\\ladB.log" >/dev/null 2>&1 &
B=$!
for i in $(seq 1 $(( ${2:-150} / 3 ))); do [ "$(grep -c "JEEBLADDER client: \(PASS\|FAIL\)" Saved/Logs/ladA.log Saved/Logs/ladB.log 2>/dev/null | awk -F: '{s+=$2} END {print s+0}')" -ge 2 ] && break; sleep 3; done
sleep 6
kill $A $B $S 2>/dev/null; sleep 2
powershell -NoProfile -Command "Get-CimInstance Win32_Process -Filter \"Name like 'UnrealEditor%'\" | Where-Object { \$_.CommandLine -like ('*' + '$WW' + '\*') } | ForEach-Object { Stop-Process -Id \$_.ProcessId -Force }" 2>/dev/null
for n in S A B; do bash Tools/uqueue.sh release lad-$n >/dev/null; done
echo "== server"; grep -E "JEEBLADDER|JEEBMOUNT ladder|Error: |Ensure|Fatal" Saved/Logs/ladS.log | cut -c30-330 | head -40
for n in A B; do echo "== $n"; grep -E "JEEBLADDER|JEEBMOUNT ladders|Error: |Ensure|Fatal" Saved/Logs/lad$n.log | cut -c30-300 | head -40; done
rm -f Saved/Accounts/ladnet* Saved/Characters/ladnet*
