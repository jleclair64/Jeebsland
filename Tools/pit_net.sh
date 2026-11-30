#!/usr/bin/env bash
# Online test of Steele Creek's pit (PitFight.cpp): a world server, a troll (pitt) and a wizard (pitw), off screen, port 7797, plus a
# server-side third fighter. bash Tools/pit_net.sh [3-second waits, default 100]. PASS lines: join, queue, the wager and the lower stake,
# the fight and payout, champion stays, the next enters the other gate, leaving town drops you from the queue, a logout forfeits.
W="$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")"
WW="$(cygpath -w "$W")"
UE="C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe"
P="$WW\\Jeebsland.uproject"
cd "$W"; rm -f Saved/Logs/pitS.log Saved/Logs/pitA.log Saved/Logs/pitB.log
for n in S A B; do bash Tools/uqueue.sh run pit-$n >/dev/null; done
MSYS_NO_PATHCONV=1 "$UE" "$P" -server -log -port=7797 -nullrhi -unattended -Multiprocess -LiveCoding=false -nosound -PitTest -ini:Engine:[/Script/OnlineSubsystemUtils.IpNetDriver]:ConnectionTimeout=180 -ini:Engine:[/Script/OnlineSubsystemUtils.IpNetDriver]:InitialConnectTimeout=180 "-abslog=$W/Saved/Logs/pitS.log" >/dev/null 2>&1 &
S=$!
for i in $(seq 1 60); do grep -q "JEEBPIT ring at" Saved/Logs/pitS.log 2>/dev/null && break; sleep 3; done
sleep 10
MSYS_NO_PATHCONV=1 "$UE" "$P" -game -RenderOffScreen -unattended -Multiprocess -LiveCoding=false -ResX=1280 -ResY=720 -nosound -PitTest -ini:Engine:[/Script/OnlineSubsystemUtils.IpNetDriver]:ConnectionTimeout=180 -PlayAs=Troll -JeebAutoLogin=pitt:testpw123:1:new -JeebWorldPort=7797 -JeebServer=127.0.0.1 "-abslog=$W/Saved/Logs/pitA.log" >/dev/null 2>&1 &
A=$!
sleep 25
MSYS_NO_PATHCONV=1 "$UE" "$P" -game -RenderOffScreen -unattended -Multiprocess -LiveCoding=false -ResX=1280 -ResY=720 -nosound -PitTest -ini:Engine:[/Script/OnlineSubsystemUtils.IpNetDriver]:ConnectionTimeout=180 -PlayAs=Wizard -JeebAutoLogin=pitw:testpw123:1:new -JeebWorldPort=7797 -JeebServer=127.0.0.1 "-abslog=$W/Saved/Logs/pitB.log" >/dev/null 2>&1 &
B=$!
for i in $(seq 1 ${1:-100}); do grep -q "JEEBPITTEST stage 10" Saved/Logs/pitS.log 2>/dev/null && break; sleep 3; done
sleep 3
kill $A $B $S 2>/dev/null; sleep 2
powershell -NoProfile -Command "Get-CimInstance Win32_Process -Filter \"Name like 'UnrealEditor%'\" | Where-Object { \$_.CommandLine -like ('*' + '$WW' + '\*') } | ForEach-Object { Stop-Process -Id \$_.ProcessId -Force }" 2>/dev/null
for n in S A B; do bash Tools/uqueue.sh release pit-$n >/dev/null; done
echo "== server"; grep -E "JEEBPITTEST|JEEBPIT |JEEBPVP|JEEBSTEELE.*hash|Error: |Ensure|Fatal" Saved/Logs/pitS.log | cut -c30-330 | head -120
for n in A B; do echo "== $n"; grep -E "JEEBPITSEE|JEEBPIT |JEEBSTEELE.*hash|Error: |Ensure|Fatal" Saved/Logs/guard$n.log | cut -c30-300 | head -120; done
rm -f Saved/Accounts/pit[tw]* Saved/Characters/pit[tw]*
