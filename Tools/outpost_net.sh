#!/usr/bin/env bash
# Online test of the outposts (Outposts.cpp, Docs/OutpostsPlan.md): a world server and two knights in this project copy, headless or off
# screen, on port 7797.   bash Tools/outpost_net.sh [3-second waits, default 70]
# Takes three Unreal queue slots. The server stands A before the first fort's gate (does its garrison wake and come at him?), beats the
# garrison with A's own damage call, has A take the first hoard chest and B ask for the same one (empty), opens the first tower's door and
# stands A half way up its stair and on its balcony. Every machine measures the tower's stair against its own solids.
# Read JEEBOUTPOSTTEST (PASS / FAIL; the stair line's hash must match on all three), JEEBOUTPOST (hash= lines must match on all three),
# JEEBOUTPOSTCLIENT (what reaches each player) and JEEBDOOR. Its test accounts are deleted afterwards.
W="$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")"
WW="$(cygpath -w "$W")"
UE="C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe"
P="$WW\\Jeebsland.uproject"
cd "$W"; rm -f Saved/Logs/outpS.log Saved/Logs/outpA.log Saved/Logs/outpB.log; rm -f Saved/Accounts/outprev* Saved/Characters/outprev*
for n in S A B; do bash Tools/uqueue.sh run outp-$n >/dev/null; done
MSYS_NO_PATHCONV=1 "$UE" "$P" -server -log -port=7797 -nullrhi -unattended -Multiprocess -LiveCoding=false -nosound -OutpostTest "-abslog=$WW\\Saved\\Logs\\outpS.log" >/dev/null 2>&1 &
S=$!
for i in $(seq 1 80); do grep -q "JEEBOUTPOST built" Saved/Logs/outpS.log 2>/dev/null && break; sleep 3; done
sleep 10
MSYS_NO_PATHCONV=1 "$UE" "$P" -game -RenderOffScreen -unattended -Multiprocess -LiveCoding=false -ResX=1280 -ResY=720 -nosound -OutpostTest -JeebAutoLogin=outpreva:testpw123:1:new -JeebWorldPort=7797 -JeebServer=127.0.0.1 "-abslog=$WW\\Saved\\Logs\\outpA.log" >/dev/null 2>&1 &
A=$!
sleep 25
MSYS_NO_PATHCONV=1 "$UE" "$P" -game -RenderOffScreen -unattended -Multiprocess -LiveCoding=false -ResX=1280 -ResY=720 -nosound -OutpostTest -JeebAutoLogin=outprevb:testpw123:1:new -JeebWorldPort=7797 -JeebServer=127.0.0.1 "-abslog=$WW\\Saved\\Logs\\outpB.log" >/dev/null 2>&1 &
B=$!
for i in $(seq 1 ${1:-70}); do grep -q "JEEBOUTPOSTTEST done" Saved/Logs/outpS.log 2>/dev/null && break; sleep 3; done
sleep 8
kill $A $B $S 2>/dev/null; sleep 2
powershell -NoProfile -Command "Get-CimInstance Win32_Process -Filter \"Name like 'UnrealEditor%'\" | Where-Object { \$_.CommandLine -like ('*' + '$WW' + '\*') } | ForEach-Object { Stop-Process -Id \$_.ProcessId -Force }" 2>/dev/null
for n in S A B; do bash Tools/uqueue.sh release outp-$n >/dev/null; done
echo "== server"; grep -E "JEEBOUTPOSTTEST|JEEBOUTPOST (all|built|[A-Za-z]+ (wakes|sleeps)|[0-9]+ foes)|JEEBDOOR|JEEBLOOT outpr|Jeebsland (loot|outposts|foes)|Error: |Ensure|Fatal" Saved/Logs/outpS.log | cut -c30-420 | head -70
for n in A B; do echo "== $n"; grep -E "JEEBOUTPOSTTEST|JEEBOUTPOST (all|built)|JEEBDOOR .*(from the server|matches)|Jeebsland (loot|outposts|foes)|Error: |Ensure|Fatal" Saved/Logs/outp$n.log | cut -c30-420 | head -24; grep "JEEBOUTPOSTCLIENT" Saved/Logs/outp$n.log | cut -c30-330 | awk 'NR%4==1' | head -14; done
rm -f Saved/Accounts/outprev* Saved/Characters/outprev*
