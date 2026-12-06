#!/usr/bin/env bash
# Online check of the quest tracker (KnightHUDQuests.cpp): a world server and one client, both -JeebQuestTest (QuestTest.cpp: the client
# takes Marta's quest through the real request, the server plays the rest), the client with -QuestHudLog: every 5 s it logs what its
# tracker and marker show from the replicated state (JEEBQHUD). Port 7797, off screen, two Unreal queue slots.
W="$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")"
WW="$(cygpath -w "$W")"
UE="C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe"
P="$WW\\Jeebsland.uproject"
TO="-ini:Engine:[/Script/OnlineSubsystemUtils.IpNetDriver]:ConnectionTimeout=240.0,[/Script/OnlineSubsystemUtils.IpNetDriver]:InitialConnectTimeout=240.0"
cd "$W"; mkdir -p Saved/Logs; rm -f Saved/Logs/qhudS.log Saved/Logs/qhudA.log
for n in S A; do bash Tools/uqueue.sh run qhud-$n >/dev/null; done
MSYS_NO_PATHCONV=1 "$UE" "$P" -server -log -port=7797 -nullrhi -unattended -Multiprocess -LiveCoding=false -nosound "$TO" -JeebQuestTest -QuestTestWait=300 -QuestTestGap=4 "-abslog=$W/Saved/Logs/qhudS.log" >/dev/null 2>&1 &
S=$!
for i in $(seq 1 80); do grep -qa "JEEBCAVE crystals and lights" Saved/Logs/qhudS.log 2>/dev/null && break; sleep 3; done; sleep 15

MSYS_NO_PATHCONV=1 "$UE" "$P" -game -RenderOffScreen -unattended -Multiprocess -LiveCoding=false -ResX=1280 -ResY=720 -nosound "$TO" -JeebQuestTest -QuestHudLog -JeebAutoLogin=qhuda:testpw123:1:new -JeebWorldPort=7797 -JeebServer=127.0.0.1 "-abslog=$W/Saved/Logs/qhudA.log" >/dev/null 2>&1 &
A=$!
for i in $(seq 1 ${1:-160}); do grep -qa "client: quitting" Saved/Logs/qhudA.log 2>/dev/null && break; sleep 3; done
sleep 12
kill $A $S 2>/dev/null; sleep 2
powershell -NoProfile -Command "Get-CimInstance Win32_Process -Filter \"Name like 'UnrealEditor%'\" | Where-Object { \$_.CommandLine -like '*qhud[SA].log*' } | ForEach-Object { Stop-Process -Id \$_.ProcessId -Force }" 2>/dev/null
for n in S A; do bash Tools/uqueue.sh release qhud-$n >/dev/null; done
echo "== server"; grep -aE "JEEBQUESTTEST|Error: |Fatal" Saved/Logs/qhudS.log | cut -c30-300 | head -40
echo "== client"; grep -aE "JEEBQHUD|JEEBQUESTTEST|Error: |Fatal" Saved/Logs/qhudA.log | cut -c30-300 | head -120
rm -f Saved/Accounts/qhuda* Saved/Characters/qhuda*
