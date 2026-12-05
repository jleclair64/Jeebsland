#!/usr/bin/env bash
# Online test of the cave troll boss (TrollBoss.cpp): a world server and two knights (bossa, bossb), off screen, port 7796.
#   bash Tools/boss_net.sh [3-second waits, default 110]   Takes three Unreal queue slots. The server's script (-TrollBossTest) gives both the
# (the time-out is raised to 240 s for the test: a joining editor client builds the world for 60-80 s without talking to the server.)
# quest, sets them in his chamber and checks: he wakes, health scales for two, his blows land, enraged under half, beaten: both get the quest
# kill and their own loot, he stands again (-BossRespawn=20), a second fight, both leave: he goes home and heals. PASS / FAIL lines.
W="$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")"
WW="$(cygpath -w "$W")"
UE="C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe"
P="$WW\\Jeebsland.uproject"
cd "$W"; mkdir -p Saved/Logs; rm -f Saved/Logs/bossS.log Saved/Logs/bossA.log Saved/Logs/bossB.log
for n in S A B; do bash Tools/uqueue.sh run boss-$n >/dev/null; done
MSYS_NO_PATHCONV=1 "$UE" "$P" -server -log -port=7796 -nullrhi -unattended -Multiprocess -LiveCoding=false -nosound "-ini:Engine:[/Script/OnlineSubsystemUtils.IpNetDriver]:ConnectionTimeout=240.0,[/Script/OnlineSubsystemUtils.IpNetDriver]:InitialConnectTimeout=240.0" -TrollBossTest -BossRespawn=20 "-abslog=$W/Saved/Logs/bossS.log" >/dev/null 2>&1 &
S=$!
for i in $(seq 1 60); do grep -q "JEEBBOSS spawned\|JEEBBOSS none\|JEEBBOSS no " Saved/Logs/bossS.log 2>/dev/null && break; sleep 3; done
sleep 10
MSYS_NO_PATHCONV=1 "$UE" "$P" -game -RenderOffScreen -unattended -Multiprocess -LiveCoding=false -ResX=1280 -ResY=720 -nosound "-ini:Engine:[/Script/OnlineSubsystemUtils.IpNetDriver]:ConnectionTimeout=240.0,[/Script/OnlineSubsystemUtils.IpNetDriver]:InitialConnectTimeout=240.0" -TrollBossTest -JeebAutoLogin=bossa:testpw123:1:new -JeebWorldPort=7796 -JeebServer=127.0.0.1 "-abslog=$W/Saved/Logs/bossA.log" >/dev/null 2>&1 &
A=$!
sleep 80
MSYS_NO_PATHCONV=1 "$UE" "$P" -game -RenderOffScreen -unattended -Multiprocess -LiveCoding=false -ResX=1280 -ResY=720 -nosound "-ini:Engine:[/Script/OnlineSubsystemUtils.IpNetDriver]:ConnectionTimeout=240.0,[/Script/OnlineSubsystemUtils.IpNetDriver]:InitialConnectTimeout=240.0" -TrollBossTest -JeebAutoLogin=bossb:testpw123:1:new -JeebWorldPort=7796 -JeebServer=127.0.0.1 "-abslog=$W/Saved/Logs/bossB.log" >/dev/null 2>&1 &
B=$!
for i in $(seq 1 ${1:-110}); do grep -q "JEEBBOSSTEST stage 8" Saved/Logs/bossS.log 2>/dev/null && break; sleep 3; done
sleep 3
kill $A $B $S 2>/dev/null; sleep 2
powershell -NoProfile -Command "Get-CimInstance Win32_Process -Filter \"Name like 'UnrealEditor%'\" | Where-Object { \$_.CommandLine -like ('*' + '$WW' + '\*') } | ForEach-Object { Stop-Process -Id \$_.ProcessId -Force }" 2>/dev/null
for n in S A B; do bash Tools/uqueue.sh release boss-$n >/dev/null; done
echo "== server"; grep -E "JEEBBOSSTEST|JEEBBOSS |JEEBCAVE (7|all|search)|JEEBQUEST|Error: |Ensure|Fatal" Saved/Logs/bossS.log | cut -c30-330 | head -150
for n in A B; do echo "== $n"; grep -E "JEEBBOSSSEE|JEEBBOSS body|JEEBCAVE all|Error: |Ensure|Fatal" Saved/Logs/boss$n.log | cut -c30-330 | awk 'NR%3==1 || !/JEEBBOSSSEE/' | head -70; done
rm -f Saved/Accounts/boss[ab]* Saved/Characters/boss[ab]*
