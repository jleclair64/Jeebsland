#!/usr/bin/env bash
# Online test of the fishing cast and frog bait (FishCastTest.cpp, Docs/FishingPlan.md): a world server and two knights in this project copy,
# off screen, on port 7809.   bash Tools/fishcast_net.sh [3-second waits, default 130]
# Takes three Unreal queue slots. Knight A catches a real frog (the first ask is from too far and must be refused), casts for real at a river
# spot (wind-up, let go; the frog goes on the hook), reels at the bite. Knight B stands beside him, sends one forged cast and watches.
# Read: JEEBCASTTEST (the server: PASS/FAIL), JEEBCAST / JEEBBAIT / JEEBFROG (the server's decisions), JEEBCASTDO (what each machine holds:
# frogs in the pack and fish left on the hook, the bait chip's numbers), JEEBCASTSEEN (B's machine: A's wind-up, cast and float arriving).
# The test accounts are deleted afterwards.
W="$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")"
WW="$(cygpath -w "$W")"
UE="C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe"
P="$WW\\Jeebsland.uproject"
cd "$W"; rm -f Saved/Logs/fishcastS.log Saved/Logs/fishcastA.log Saved/Logs/fishcastB.log
for n in S A B; do bash Tools/uqueue.sh run fishcast-$n >/dev/null; done
MSYS_NO_PATHCONV=1 "$UE" "$P" -server -log -port=7809 -nullrhi -unattended -Multiprocess -LiveCoding=false -nosound -FishCastNetTest "-abslog=$W/Saved/Logs/fishcastS.log" >/dev/null 2>&1 &
S=$!
for i in $(seq 1 60); do grep -q "JEEBFISH .* river fishing spots" Saved/Logs/fishcastS.log 2>/dev/null && break; sleep 3; done
sleep 10
MSYS_NO_PATHCONV=1 "$UE" "$P" -game -RenderOffScreen -unattended -Multiprocess -LiveCoding=false -ResX=640 -ResY=360 -nosound -FishCastDo=A -JeebAutoLogin=fishcasta:testpw123:1:new -JeebWorldPort=7809 -JeebServer=127.0.0.1 "-abslog=$W/Saved/Logs/fishcastA.log" >/dev/null 2>&1 &
A=$!
sleep 25
MSYS_NO_PATHCONV=1 "$UE" "$P" -game -RenderOffScreen -unattended -Multiprocess -LiveCoding=false -ResX=640 -ResY=360 -nosound -FishCastDo=B -JeebAutoLogin=fishcastb:testpw123:1:new -JeebWorldPort=7809 -JeebServer=127.0.0.1 "-abslog=$W/Saved/Logs/fishcastB.log" >/dev/null 2>&1 &
B=$!
for i in $(seq 1 ${1:-130}); do grep -q "JEEBCASTTEST DONE" Saved/Logs/fishcastS.log 2>/dev/null && break; sleep 3; done
sleep 4
kill $A $B $S 2>/dev/null; sleep 2
powershell -NoProfile -Command "Get-CimInstance Win32_Process -Filter \"Name like 'UnrealEditor%'\" | Where-Object { \$_.CommandLine -like ('*' + '$WW' + '\*') } | ForEach-Object { Stop-Process -Id \$_.ProcessId -Force }" 2>/dev/null
for n in S A B; do bash Tools/uqueue.sh release fishcast-$n >/dev/null; done
echo "== server"; grep -E "JEEBCASTTEST|JEEBCAST |JEEBBAIT|JEEBFROG (caught|refused)|JEEBFISH (cast|reeled)|Error: |Ensure|Fatal" Saved/Logs/fishcastS.log | cut -c30-330 | head -60
echo "== A"; grep -E "JEEBCASTDO|JEEBCASTSEEN|JEEBFROG the frog|Error: |Ensure|Fatal" Saved/Logs/fishcastA.log | cut -c30-300 | head -40
echo "== B"; grep -E "JEEBCASTDO|JEEBCASTSEEN|JEEBFROG the frog|Error: |Ensure|Fatal" Saved/Logs/fishcastB.log | cut -c30-300 | head -40
rm -f Saved/Accounts/fishcasta* Saved/Characters/fishcasta* Saved/Accounts/fishcastb* Saved/Characters/fishcastb*
