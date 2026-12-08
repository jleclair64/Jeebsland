#!/usr/bin/env bash
# Online test of Steele Creek's troll guards (TrollGuards.cpp): a world server, a knight (guardk) and a wizard (guardw), off screen, port 7799.
#   bash Tools/guard_net.sh [3-second waits, default 90]   Takes three Unreal queue slots. PASS lines: the knight outside is only warned, inside he is
# hunted, the wizard is left alone, the knight is refused at the trading post and the wizard buys; then a goblin is set by a patrol.
# (GN_EXTRA="-PeopleLog" adds switches to all three, 2026-12-07: the guards' foot slide in a real chase, JEEBNPCSLIP)
W="$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")"
WW="$(cygpath -w "$W")"
UE="C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe"
P="$WW\\Jeebsland.uproject"
cd "$W"; rm -f Saved/Logs/guardS.log Saved/Logs/guardA.log Saved/Logs/guardB.log
for n in S A B; do bash Tools/uqueue.sh run guard-$n >/dev/null; done
MSYS_NO_PATHCONV=1 "$UE" "$P" -server -log -port=7799 -nullrhi -unattended -Multiprocess -LiveCoding=false -nosound -TrollGuardTest $GN_EXTRA "-abslog=$W/Saved/Logs/guardS.log" >/dev/null 2>&1 &
S=$!
for i in $(seq 1 60); do grep -q "JEEBGUARD spawned" Saved/Logs/guardS.log 2>/dev/null && break; sleep 3; done
sleep 10
MSYS_NO_PATHCONV=1 "$UE" "$P" -game -RenderOffScreen -unattended -Multiprocess -LiveCoding=false -ResX=1280 -ResY=720 -nosound -TrollGuardTest $GN_EXTRA -JeebAutoLogin=guardk:testpw123:1:new -JeebWorldPort=7799 -JeebServer=127.0.0.1 "-abslog=$W/Saved/Logs/guardA.log" >/dev/null 2>&1 &
A=$!
sleep 25
MSYS_NO_PATHCONV=1 "$UE" "$P" -game -RenderOffScreen -unattended -Multiprocess -LiveCoding=false -ResX=1280 -ResY=720 -nosound -TrollGuardTest $GN_EXTRA -PlayAs=Wizard -JeebAutoLogin=guardw:testpw123:1:new -JeebWorldPort=7799 -JeebServer=127.0.0.1 "-abslog=$W/Saved/Logs/guardB.log" >/dev/null 2>&1 &
B=$!
for i in $(seq 1 ${1:-90}); do grep -q "JEEBGUARDTEST stage 5" Saved/Logs/guardS.log 2>/dev/null && break; sleep 3; done
sleep 3
kill $A $B $S 2>/dev/null; sleep 2
powershell -NoProfile -Command "Get-CimInstance Win32_Process -Filter \"Name like 'UnrealEditor%'\" | Where-Object { \$_.CommandLine -like ('*' + '$WW' + '\*') } | ForEach-Object { Stop-Process -Id \$_.ProcessId -Force }" 2>/dev/null
for n in S A B; do bash Tools/uqueue.sh release guard-$n >/dev/null; done
echo "== server"; grep -E "JEEBGUARDTEST|JEEBGUARD |JEEBSTEELE.*hash|Error: |Ensure|Fatal" Saved/Logs/guardS.log | cut -c30-330 | head -120
for n in A B; do echo "== $n"; grep -E "JEEBGUARDSEE|JEEBSTEELE.*hash|Error: |Ensure|Fatal" Saved/Logs/guard$n.log | cut -c30-300 | head -120; done
rm -f Saved/Accounts/guard[kw]* Saved/Characters/guard[kw]*
