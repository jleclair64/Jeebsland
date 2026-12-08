#!/usr/bin/env bash
# Join time and the Deeps' hashes (2026-12-08, agent caves): a world server and one player in this project copy, off screen, port 7813.
#   bash Tools/caves_net.sh TAG [seconds the client runs, default 170] [extra switches for both]
# Prints the server's and the client's JEEBDEEP lines (hashes, mesh time, normals check), and the join time: from the client's "Browse"
# to the client's world being built (JEEBFILL total; the game thread is busy all that time), which must stay well under the
# server's 60 s time-out. Takes two queue slots.
W="$(cygpath -m "$(cd "$(dirname "$0")/.." && pwd)")"
WW="$(cygpath -w "$W")"
UE="C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe"
P="$WW\\Jeebsland.uproject"
T="${1:-now}"; S_LOG="caves_${T}_S"; C_LOG="caves_${T}_C"
cd "$W"; rm -f Saved/Logs/$S_LOG.log Saved/Logs/$C_LOG.log; rm -f Saved/Accounts/cavenet* Saved/Characters/cavenet*
bash Tools/uqueue.sh run cavesS >/dev/null; bash Tools/uqueue.sh run cavesC >/dev/null
X="${3:-}"
MSYS_NO_PATHCONV=1 timeout 900 "$UE" "$P" -server -log -port=7813 -nullrhi -unattended -Multiprocess -LiveCoding=false -nosound $X "-abslog=$WW\\Saved\\Logs\\$S_LOG.log" >/dev/null 2>&1 &
for i in $(seq 1 120); do grep -q "JEEBFILL total" Saved/Logs/$S_LOG.log 2>/dev/null && break; sleep 3; done
sleep 8
MSYS_NO_PATHCONV=1 timeout 600 "$UE" "$P" -game -RenderOffScreen -unattended -Multiprocess -LiveCoding=false -ResX=640 -ResY=360 -nosound -JeebAutoLogin=cavenet:testpw123:1:new -JeebWorldPort=7813 -JeebServer=127.0.0.1 $X "-abslog=$WW\\Saved\\Logs\\$C_LOG.log" >/dev/null 2>&1 &
sleep ${2:-170}
powershell -NoProfile -Command "Get-CimInstance Win32_Process -Filter \"Name like 'UnrealEditor%'\" | Where-Object { \$_.CommandLine -like ('*' + '$WW' + '\*') } | ForEach-Object { Stop-Process -Id \$_.ProcessId -Force }" 2>/dev/null
bash Tools/uqueue.sh release cavesS >/dev/null; bash Tools/uqueue.sh release cavesC >/dev/null
rm -f Saved/Accounts/cavenet* Saved/Characters/cavenet*
ts() { sed -nE 's/^\[([0-9.]+)-([0-9]+)\.([0-9]+)\.([0-9]+):([0-9]+)\].*/\2 \3 \4 \5/p' | head -1 | awk '{print $1*3600+$2*60+$3+$4/1000}'; }
echo "== server errors"; grep -E "Error: |Fatal|Ensure" Saved/Logs/$S_LOG.log | cut -c30-250 | head -5
echo "== client errors"; grep -E "Error: |Fatal|Ensure" Saved/Logs/$C_LOG.log | cut -c30-250 | head -5
for n in $S_LOG $C_LOG; do echo "-- $n"; grep -E "JEEBDEEP (all|mesh|normals|cache|time|things built|menu|rock)" Saved/Logs/$n.log | cut -c1-30,60-360; done
B=$(grep -E "LogNet: Browse: .*7813" Saved/Logs/$C_LOG.log | ts); J=$(grep "Join succeeded" Saved/Logs/$S_LOG.log | ts)
F=$(sed -n "/LogNet: Browse: .*7813/,\$p" Saved/Logs/$C_LOG.log | grep "JEEBFILL total" | ts); R=$(grep -E "JEEBDEEP (rock: finished|mesh:)" Saved/Logs/$C_LOG.log | tail -1 | ts)
echo "== client browse $B, server join succeeded $J, client world built $F, client Deeps rock done $R"
[ -n "$B" ] && [ -n "$F" ] && awk -v b="$B" -v f="$F" 'BEGIN{printf "JOIN TIME %.1f s (browse to the world built, the game thread busy; the server cuts at 60 s)\n", f-b}'
[ -n "$B" ] && [ -n "$R" ] && awk -v b="$B" -v r="$R" 'BEGIN{printf "DEEPS ROCK READY %.1f s after browse\n", r-b}'
grep -cE "TIMED OUT" Saved/Logs/$C_LOG.log | sed 's/^/time-outs on the client: /'
