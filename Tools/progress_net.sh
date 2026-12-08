#!/usr/bin/env bash
# Online test of the level-up moment (KnightCharacterLevelUp.cpp), off screen in this project copy, port 7831.
#   bash Tools/progress_net.sh
# A server and two players (prga, prgb) standing 5 m apart: prga levels up (one level, a quick burst that the server holds back and sends
# after LevelUpGap, then Mining to 29 for the world news). prgb must see each celebration (JEEBLVLSEE) and the banner over prga
# (JEEBLVLBANNER); prga gets the card (JEEBLVLCARD). Server lines JEEBPRGTEST PASS/FAIL, JEEBLVL. Test accounts are deleted afterwards.
# Every machine runs -NoDeeps (the cave maze takes minutes to build on a busy PC and is not needed here).
W="$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")"
WW="$(cygpath -w "$W")"
UE="C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe"
P="$WW\\Jeebsland.uproject"
cd "$W"
rm -f Saved/Accounts/prg* Saved/Characters/prg* Saved/Logs/prg*.log
server() { MSYS_NO_PATHCONV=1 "$UE" "$P" -server -log -port=$2 -nullrhi -unattended -Multiprocess -LiveCoding=false -nosound $3 "-abslog=$W/Saved/Logs/prg$1.log" >/dev/null 2>&1 & }
client() { MSYS_NO_PATHCONV=1 "$UE" "$P" -game -RenderOffScreen -unattended -Multiprocess -LiveCoding=false -ResX=960 -ResY=540 -nosound $4 -JeebAutoLogin=$3 -JeebWorldPort=$2 -JeebServer=127.0.0.1 "-abslog=$W/Saved/Logs/prg$1.log" >/dev/null 2>&1 & }
waitfor() { for i in $(seq 1 $(( $3 / 3 ))); do grep -q "$2" "Saved/Logs/prg$1.log" 2>/dev/null && return 0; sleep 3; done; return 1; }
killall_copy() {   # (only this test's three: other runs in this copy, such as pictures, keep going)
  powershell -NoProfile -Command "Get-CimInstance Win32_Process -Filter \"Name like 'UnrealEditor%'\" | Where-Object { \$_.CommandLine -like ('*' + '$WW' + '\*') -and \$_.CommandLine -like '*7831*' } | ForEach-Object { Stop-Process -Id \$_.ProcessId -Force }" 2>/dev/null
  sleep 3
}
for n in S A B; do bash Tools/uqueue.sh run progress-$n >/dev/null; done
server S 7831 "-ProgressTest -NoDeeps"
waitfor S "Jeebsland world up" 180; waitfor S "JEEBGUARDCOST" 600; sleep 5   # (the world is built and ticking: a busy PC takes minutes)
client A 7831 prga:testpw123:1:new "-ProgressDo -NoDeeps"; sleep 20
client B 7831 prgb:testpw123:1:new "-ProgressDo -NoDeeps"
waitfor S "JEEBPRGTEST DONE" 900; sleep 3
killall_copy
for n in S A B; do bash Tools/uqueue.sh release progress-$n >/dev/null; done
echo "== server"; grep -E "JEEBPRGTEST|JEEBLVL|JEEBNEWS|Error: |Ensure|Fatal" Saved/Logs/prgS.log | cut -c30-400
for c in A B; do echo "== player $c"; grep -hE "JEEBLVLSEE|JEEBLVLCARD|JEEBLVLBANNER|has reached level|Error: |Fatal" Saved/Logs/prg$c.log | cut -c30-400 | tail -14; done
rm -f Saved/Accounts/prg* Saved/Characters/prg*
