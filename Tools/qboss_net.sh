#!/usr/bin/env bash
# Online test of a quest boss of The Deeps (QuestBoss.cpp, 2026-12-07): a world server and two knights (qbossa, qbossb), off screen, port 7798.
#   bash Tools/qboss_net.sh <Warden|Construct|Goblin> [3-second waits, default 110]   Takes three Unreal queue slots. The server's script (-QuestBossTest=<kind>) gives both the
# (the time-out is raised to 240 s for the test: a joining editor client builds the world for 60-80 s without talking to the server.)
# quest, sets them in his chamber and checks: he wakes, health scales for two, his blows land, enraged under half, beaten: both get the quest
# kill and their own loot, he stands again (-QBossRespawn=20), a second fight, both leave: he goes home and heals. PASS / FAIL lines.
K="${1:-Warden}"
W="$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")"
WW="$(cygpath -w "$W")"
UE="C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe"
P="$WW\\Jeebsland.uproject"
cd "$W"; mkdir -p Saved/Logs; rm -f Saved/Logs/qbossS.log Saved/Logs/qbossA.log Saved/Logs/qbossB.log
for n in S A B; do bash Tools/uqueue.sh run qboss-$n >/dev/null; done
MSYS_NO_PATHCONV=1 "$UE" "$P" -server -log -port=7798 -nullrhi -unattended -Multiprocess -LiveCoding=false -nosound "-ini:Engine:[/Script/OnlineSubsystemUtils.IpNetDriver]:ConnectionTimeout=240.0,[/Script/OnlineSubsystemUtils.IpNetDriver]:InitialConnectTimeout=240.0" -QuestBossTest=$K -QBossRespawn=20 "-abslog=$W/Saved/Logs/qbossS.log" >/dev/null 2>&1 &
S=$!
for i in $(seq 1 60); do grep -q -E "JEEBQBOSS (spawned|no )" Saved/Logs/qbossS.log 2>/dev/null && break; sleep 3; done
sleep 10
MSYS_NO_PATHCONV=1 "$UE" "$P" -game -RenderOffScreen -unattended -Multiprocess -LiveCoding=false -ResX=1280 -ResY=720 -nosound "-ini:Engine:[/Script/OnlineSubsystemUtils.IpNetDriver]:ConnectionTimeout=240.0,[/Script/OnlineSubsystemUtils.IpNetDriver]:InitialConnectTimeout=240.0" -QuestBossTest=$K -JeebAutoLogin=qbossa:testpw123:1:new -JeebWorldPort=7798 -JeebServer=127.0.0.1 "-abslog=$W/Saved/Logs/qbossA.log" >/dev/null 2>&1 &
A=$!
sleep 80
MSYS_NO_PATHCONV=1 "$UE" "$P" -game -RenderOffScreen -unattended -Multiprocess -LiveCoding=false -ResX=1280 -ResY=720 -nosound "-ini:Engine:[/Script/OnlineSubsystemUtils.IpNetDriver]:ConnectionTimeout=240.0,[/Script/OnlineSubsystemUtils.IpNetDriver]:InitialConnectTimeout=240.0" -QuestBossTest=$K -JeebAutoLogin=qbossb:testpw123:1:new -JeebWorldPort=7798 -JeebServer=127.0.0.1 "-abslog=$W/Saved/Logs/qbossB.log" >/dev/null 2>&1 &
B=$!
for i in $(seq 1 ${2:-110}); do grep -q "JEEBQBOSSTEST stage 9" Saved/Logs/qbossS.log 2>/dev/null && break; sleep 3; done
sleep 3
kill $A $B $S 2>/dev/null; sleep 2
powershell -NoProfile -Command "Get-CimInstance Win32_Process -Filter \"Name like 'UnrealEditor%'\" | Where-Object { \$_.CommandLine -like ('*' + '$WW' + '\*') } | ForEach-Object { Stop-Process -Id \$_.ProcessId -Force }" 2>/dev/null
for n in S A B; do bash Tools/uqueue.sh release qboss-$n >/dev/null; done
echo "== server"; grep -E "JEEBQBOSSTEST|JEEBQBOSS |JEEBQUEST|Error: |Ensure|Fatal" Saved/Logs/qbossS.log | cut -c30-330 | head -150
for n in A B; do echo "== $n"; grep -E "JEEBQBOSSSEE|JEEBQBOSS |Error: |Ensure|Fatal" Saved/Logs/qboss$n.log | cut -c30-330 | awk 'NR%3==1 || !/JEEBQBOSSSEE/' | head -70; done
rm -f Saved/Accounts/qboss[ab]* Saved/Characters/qboss[ab]*
