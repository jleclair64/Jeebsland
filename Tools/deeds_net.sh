#!/usr/bin/env bash
# Online test of combat levels, deeds and keepsakes (Deeds.cpp), off screen in this project copy, port 7841.
#   bash Tools/deeds_net.sh
# A server and two players (dla, dlb) standing 5 m apart. The server (-DeedsTest) raises dla's Attack and Defence and checks the combat
# level the others see, fires every Oak Hill Easy event for dla (talk, logs, tin, perch, the pen knight, a quest), checks the tier is
# complete for dla and untouched for dlb (whose claim is refused), waits for dla's claim (-DeedsDo: Defence candle) and checks the reward,
# then records a keepsake twice. dlb (-DeedsTagShot) must draw "Name (level N)" over dla with the new level (JEEBTAG) and takes
# Saved/Shots/deeds_tag_net.png. Server lines JEEBDEEDTEST PASS/FAIL. Test accounts are deleted afterwards. Every machine runs -NoDeeps.
W="$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")"
WW="$(cygpath -w "$W")"
UE="C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe"
P="$WW\\Jeebsland.uproject"
cd "$W"
rm -f Saved/Accounts/dl* Saved/Characters/dl* Saved/Logs/deeds[SAB].log
server() { MSYS_NO_PATHCONV=1 "$UE" "$P" -server -log -port=$2 -nullrhi -unattended -Multiprocess -LiveCoding=false -nosound $3 "-abslog=$W/Saved/Logs/deeds$1.log" >/dev/null 2>&1 & }
client() { MSYS_NO_PATHCONV=1 "$UE" "$P" -game -RenderOffScreen -unattended -Multiprocess -LiveCoding=false -ResX=1280 -ResY=720 -nosound $4 -JeebAutoLogin=$3 -JeebWorldPort=$2 -JeebServer=127.0.0.1 "-abslog=$W/Saved/Logs/deeds$1.log" >/dev/null 2>&1 & }
waitfor() { for i in $(seq 1 $(( $3 / 3 ))); do grep -q "$2" "Saved/Logs/deeds$1.log" 2>/dev/null && return 0; sleep 3; done; return 1; }
killall_copy() {   # (only this test's three)
  powershell -NoProfile -Command "Get-CimInstance Win32_Process -Filter \"Name like 'UnrealEditor%'\" | Where-Object { \$_.CommandLine -like ('*' + '$WW' + '\*') -and \$_.CommandLine -like '*7841*' } | ForEach-Object { Stop-Process -Id \$_.ProcessId -Force }" 2>/dev/null
  sleep 3
}
for n in S A B; do bash Tools/uqueue.sh run deeds-$n >/dev/null; done
server S 7841 "-DeedsTest -NoDeeps"
waitfor S "Jeebsland world up" 180; waitfor S "JEEBGUARDCOST" 600; sleep 5
client A 7841 dla:testpw123:1:new "-DeedsDo -NoDeeps"; sleep 20
client B 7841 dlb:testpw123:1:new "-DeedsDo -DeedsTagShot -NoDeeps"
waitfor S "JEEBDEEDTEST DONE" 900; sleep 8
killall_copy
for n in S A B; do bash Tools/uqueue.sh release deeds-$n >/dev/null; done
echo "== server"; grep -E "JEEBDEEDTEST|JEEBDEED |JEEBDEED data|JEEBKEEP|Error: |Ensure|Fatal" Saved/Logs/deedsS.log | cut -c30-400
for c in A B; do echo "== player $c"; grep -hE "JEEBTAG|JEEBDEEDCL|JEEBDEEDTIER|JEEBKEEP|Deed done|Error: |Fatal" Saved/Logs/deeds$c.log | cut -c30-400 | tail -16; done
rm -f Saved/Accounts/dl* Saved/Characters/dl*
