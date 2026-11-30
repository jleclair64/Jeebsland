#!/usr/bin/env bash
# Online test of Steele Creek's pit (PitFight.cpp): a world server, a knight (pitk) and a wizard (pitw), off screen, port 7797, plus a
# server-side third fighter. bash Tools/pit_net.sh [3-second waits, default 100]. PASS lines: join, queue, the wager and the lower stake,
# the fight and payout, champion stays, the next enters the other gate, leaving town drops you from the queue, a logout forfeits.
W="$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")"
WW="$(cygpath -w "$W")"
UE="C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe"
P="$WW\\Jeebsland.uproject"
cd "$W"; rm -f Saved/Logs/pitS.log Saved/Logs/pitA.log Saved/Logs/pitB.log
bash Tools/uqueue.sh solo pit-net >/dev/null   # (all three slots at once, as pvp_net.sh)
MSYS_NO_PATHCONV=1 "$UE" "$P" -server -log -port=7797 -nullrhi -unattended -Multiprocess -LiveCoding=false -nosound -PitTest -ini:Engine:[/Script/OnlineSubsystemUtils.IpNetDriver]:ConnectionTimeout=180 -ini:Engine:[/Script/OnlineSubsystemUtils.IpNetDriver]:InitialConnectTimeout=180 "-abslog=$W/Saved/Logs/pitS.log" >/dev/null 2>&1 &
S=$!
for i in $(seq 1 60); do grep -q "JEEBPIT ring at" Saved/Logs/pitS.log 2>/dev/null && break; sleep 3; done
sleep 10
MSYS_NO_PATHCONV=1 "$UE" "$P" -game -RenderOffScreen -unattended -Multiprocess -LiveCoding=false -ResX=1280 -ResY=720 -nosound -PitTest -JeebAutoLogin=pitk:testpw123:1:new -JeebWorldPort=7797 -JeebServer=127.0.0.1 "-abslog=$W/Saved/Logs/pitA.log" >/dev/null 2>&1 &
A=$!
for i in $(seq 1 80); do grep -q "pitk logged in" Saved/Logs/pitS.log 2>/dev/null && break; sleep 3; done   # (the second player starts once the first is in: two loading at once dropped one)
MSYS_NO_PATHCONV=1 "$UE" "$P" -game -RenderOffScreen -unattended -Multiprocess -LiveCoding=false -ResX=1280 -ResY=720 -nosound -PitTest -PlayAs=Wizard -JeebAutoLogin=pitw:testpw123:1:new -JeebWorldPort=7797 -JeebServer=127.0.0.1 "-abslog=$W/Saved/Logs/pitB.log" >/dev/null 2>&1 &
B=$!
for i in $(seq 1 ${1:-100}); do grep -q "JEEBPITTEST stage 10" Saved/Logs/pitS.log 2>/dev/null && break; sleep 3; done
sleep 3
kill $A $B $S 2>/dev/null; sleep 2
powershell -NoProfile -Command "Get-CimInstance Win32_Process -Filter \"Name like 'UnrealEditor%'\" | Where-Object { \$_.CommandLine -like ('*' + '$WW' + '\*') } | ForEach-Object { Stop-Process -Id \$_.ProcessId -Force }" 2>/dev/null
bash Tools/uqueue.sh release pit-net >/dev/null
echo "== server"; grep -E "JEEBPITTEST|JEEBPIT |JEEBPVP|JEEBSTEELE.*hash|Error: |Ensure|Fatal" Saved/Logs/pitS.log | cut -c30-330 | head -120
for n in A B; do echo "== $n"; grep -E "JEEBPITSEE|JEEBPIT |JEEBSTEELE.*hash|Error: |Ensure|Fatal" Saved/Logs/guard$n.log | cut -c30-300 | head -120; done
rm -f Saved/Accounts/pit[kw]* Saved/Characters/pit[kw]*
