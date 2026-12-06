#!/usr/bin/env bash
# The ground's jagged creases, found from the height data (no pictures): bash Tools/jag_scan.sh [TAG] [extra switches]
# Runs a hidden dedicated server of this project copy on Field with -JagScan (JagScan.cpp), which reads the height at every vertex of
# the meshes that draw the ground and writes Saved/JagScan/<TAG>_summary.txt (counts by area and cause, the worst 40 m cells),
# <TAG>_spots.csv (every flagged vertex) and <TAG>_world.png / <TAG>_silver.png (top down, north up: yellow 20-30, orange 30-45,
# red 45+ degree creases, blue steep faces). About 1 minute. Compare with the smoothing pass off: bash Tools/jag_scan.sh off -NoGroundSmooth
W="$(cd "$(dirname "$0")/.." && pwd)"; cd "$W"
TAG=${1:-scan}; P="$(cygpath -w "$W")"
bash Tools/uqueue.sh run jag_$TAG
MSYS_NO_PATHCONV=1 timeout 600 "C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe" "$P\Jeebsland.uproject" /Game/Field -server -nullrhi -unattended -RenderOffScreen -Multiprocess -LiveCoding=false -JagScan -JagTag=$TAG $2 "-abslog=$P\Saved\Logs\jag_$TAG.log" >/dev/null 2>&1
bash Tools/uqueue.sh release jag_$TAG
grep -E "JEEBSMOOTH|JEEBJAG" "Saved/Logs/jag_$TAG.log" | cut -c30-300
head -14 "Saved/JagScan/${TAG}_summary.txt"
