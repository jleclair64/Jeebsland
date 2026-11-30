#!/usr/bin/env bash
# Online test of the weekly and all-time boards (PvpWins.cpp, JeebRecords.cpp): world servers and players in this project copy, off screen.
#   bash Tools/leaders_net.sh two      two worlds (7811, 7812): player A on world 1 records 3 PvP wins and three fish; player B on world 2
#                                       then looks (the boards are shared through Saved/Boards). Takes three queue slots.
#   bash Tools/leaders_net.sh look [N]  world 1 restarted (pretending N days later, default 0): player A only looks. Two slots.
# Read JEEBRECORDS (servers) and JEEBRECORDSDO (players: the lines the server sent, and pictures Saved/Shots/leaders_<mode>_<board>.png).
W="$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")"
WW="$(cygpath -w "$W")"
UE="C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe"
P="$WW\\Jeebsland.uproject"
cd "$W"
MODE=${1:-two}; SHIFT=${2:-0}
server() {   # name port extra
	MSYS_NO_PATHCONV=1 "$UE" "$P" -server -log -port=$2 -nullrhi -unattended -Multiprocess -LiveCoding=false -nosound -JeebRecordsTest "-ini:Engine:[/Script/OnlineSubsystemUtils.IpNetDriver]:ConnectionTimeout=180,[/Script/OnlineSubsystemUtils.IpNetDriver]:InitialConnectTimeout=180" $3 "-abslog=$W/Saved/Logs/leaders$1.log" >/dev/null 2>&1 &
	LAST=$!
}
player() {   # name port login mode
	MSYS_NO_PATHCONV=1 "$UE" "$P" -game -RenderOffScreen -unattended -Multiprocess -LiveCoding=false -ResX=1280 -ResY=720 -nosound -JeebRecordsDo=$4 -JeebAutoLogin=$3 -JeebWorldPort=$2 -JeebServer=127.0.0.1 "-abslog=$W/Saved/Logs/leaders$1.log" >/dev/null 2>&1 &
	LAST=$!
}
waitfor() {   # log pattern tries
	for i in $(seq 1 $3); do grep -q "$2" "Saved/Logs/leaders$1.log" 2>/dev/null && return 0; sleep 3; done; return 1
}
rm -f Saved/Logs/leaders*.log
[ "$MODE" = two ] && rm -f Saved/Accounts/leaders[ab].* Saved/Characters/leaders[ab]*   # (fresh test accounts)
if [ "$MODE" = two ]; then
	for n in S1 S2 A; do bash Tools/uqueue.sh run leaders-$n >/dev/null; done
	server S1 7811 ""; server S2 7812 ""
	waitfor S1 "JEEBFISH .* river fishing spots" 60; waitfor S2 "JEEBFISH .* river fishing spots" 60; sleep 10
	player A 7811 leadersa:testpw123:1:new record
	waitfor A "JEEBRECORDSDO DONE" 120
	kill $LAST 2>/dev/null; sleep 5   # (B takes A's queue slot)
	player B 7812 leadersb:testpw123:1:new look
	waitfor B "JEEBRECORDSDO DONE" 120
	NAMES="S1 S2 A"
else
	for n in S1 A; do bash Tools/uqueue.sh run leaders-$n >/dev/null; done
	server S1 7811 "-JeebWeekShift=$SHIFT"
	waitfor S1 "JEEBFISH .* river fishing spots" 60; sleep 10
	player A 7811 leadersa:testpw123:1 look$SHIFT
	waitfor A "JEEBRECORDSDO DONE" 120
	NAMES="S1 A"
fi
sleep 2
powershell -NoProfile -Command "Get-CimInstance Win32_Process -Filter \"Name like 'UnrealEditor%'\" | Where-Object { \$_.CommandLine -like ('*' + '$WW' + '\*') } | ForEach-Object { Stop-Process -Id \$_.ProcessId -Force }" 2>/dev/null
for n in $NAMES; do bash Tools/uqueue.sh release leaders-$n >/dev/null; done
for n in S1 S2; do [ -f Saved/Logs/leaders$n.log ] && { echo "== server $n"; grep -E "JEEBRECORDS|Error: |Ensure|Fatal" Saved/Logs/leaders$n.log | cut -c30-330 | head -40; }; done
for n in A B; do [ -f Saved/Logs/leaders$n.log ] && { echo "== player $n"; grep -E "JEEBRECORDSDO|Error: |Ensure|Fatal" Saved/Logs/leaders$n.log | cut -c30-300 | head -60; }; done
