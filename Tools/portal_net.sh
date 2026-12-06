#!/usr/bin/env bash
# Online test of the step-through rooms (HouseInterior.cpp PortalNetTest; Docs/InteriorsPlan.md option b): a world server and two
# players in this project copy, on port 7797.   bash Tools/portal_net.sh [plot id, default Store]
# Takes three Unreal queue slots. The server puts both knights at the plot's street door; player A asks to go in (fade, server move),
# player B 2 s later; each logs every 2 s whether he is in the room and which other knights he sees there (JEEBINT net); A goes back
# out 16 s after asking, B 22 s after; the clients quit at 70 s. Read JEEBINT (portal/fade/net/guard) and the JEEBLIFE keeper lines.
# Test accounts are deleted afterwards.
PLOT="${1:-Store}"
W="$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")"
WW="$(cygpath -w "$W")"
UE="C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe"
P="$WW\\Jeebsland.uproject"
cd "$W"; rm -f Saved/Logs/portalS.log Saved/Logs/portalA.log Saved/Logs/portalB.log
for n in S A B; do bash Tools/uqueue.sh run portal-$n >/dev/null; done
MSYS_NO_PATHCONV=1 "$UE" "$P" -server -log -port=7797 -nullrhi -unattended -Multiprocess -LiveCoding=false -nosound "-ini:Engine:[/Script/OnlineSubsystemUtils.IpNetDriver]:InitialConnectTimeout=300,[/Script/OnlineSubsystemUtils.IpNetDriver]:ConnectionTimeout=300" -HouseDoorNet -OpenHouse=$PLOT "-abslog=$W/Saved/Logs/portalS.log" >/dev/null 2>&1 &
S=$!
for i in $(seq 1 150); do grep -q "JEEBLIFE keeper of" Saved/Logs/portalS.log 2>/dev/null && break; sleep 3; done   # (the world built, not just the level up: 3 min on a busy PC)
sleep 10
MSYS_NO_PATHCONV=1 timeout 240 "$UE" "$P" -game -RenderOffScreen -unattended -Multiprocess -LiveCoding=false -ResX=1280 -ResY=720 -nosound "-ini:Engine:[/Script/OnlineSubsystemUtils.IpNetDriver]:InitialConnectTimeout=300,[/Script/OnlineSubsystemUtils.IpNetDriver]:ConnectionTimeout=300" -HouseDoorNet -HouseDoorNetA -OpenHouse=$PLOT -JeebAutoLogin=portalreva:testpw123:1:new -JeebWorldPort=7797 -JeebServer=127.0.0.1 "-abslog=$W/Saved/Logs/portalA.log" >/dev/null 2>&1 &
A=$!
sleep 3
MSYS_NO_PATHCONV=1 timeout 240 "$UE" "$P" -game -RenderOffScreen -unattended -Multiprocess -LiveCoding=false -ResX=1280 -ResY=720 -nosound "-ini:Engine:[/Script/OnlineSubsystemUtils.IpNetDriver]:InitialConnectTimeout=300,[/Script/OnlineSubsystemUtils.IpNetDriver]:ConnectionTimeout=300" -HouseDoorNet -HouseDoorNetB -OpenHouse=$PLOT -JeebAutoLogin=portalrevb:testpw123:1:new -JeebWorldPort=7797 -JeebServer=127.0.0.1 "-abslog=$W/Saved/Logs/portalB.log" >/dev/null 2>&1 &
B=$!
wait $A $B
kill $S 2>/dev/null; sleep 3
for n in S A B; do bash Tools/uqueue.sh release portal-$n >/dev/null; done
echo "== server"; grep -E "JEEBINT (portal|net|guard)|PORTAL HOUSE $PLOT|keeper of|Error: |Ensure|Fatal" Saved/Logs/portalS.log | cut -c30-330 | head -60
for n in A B; do echo "== $n"; grep -E "JEEBINT (portal|fade|net|room $PLOT)|keeper of|Error: |Ensure|Fatal" Saved/Logs/portal$n.log | cut -c30-330 | head -60; done
rm -f Saved/Accounts/portalrev* Saved/Characters/portalrev*
