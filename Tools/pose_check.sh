#!/usr/bin/env bash
# Every character's poses measured, no pictures: bash Tools/pose_check.sh [extra switches, e.g. -GripMeasure]
# Runs a hidden dedicated server of this project copy on Field with -PoseCheck (PoseCheck.cpp): the real animator driven through every
# scenario and held item at 60 fps, once with jeeb.Grip.Auto 0 (old offsets) and once with 1 (GripSolver.cpp). Writes
# Saved/PoseCheck/report.txt (both summaries), baseline_report.txt / auto_report.txt (grouped failures) and *_fails.csv (one line per
# failing frame). -GripMeasure also measures every Grips.csv mesh into Saved/PoseCheck/grips_measured.csv. Limits: Tuning.ini [PoseCheck].
W="$(cd "$(dirname "$0")/.." && pwd)"; cd "$W"
WP="$(cygpath -w "$W")"
mkdir -p Saved/PoseCheck
bash Tools/uqueue.sh run posecheck_run
MSYS_NO_PATHCONV=1 timeout 900 "C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe" "$WP\\Jeebsland.uproject" /Game/Field -server -nullrhi -unattended -RenderOffScreen -Multiprocess -LiveCoding=false -PoseCheck $1 $2 "-abslog=$WP\\Saved\\Logs\\posecheck.log" >/dev/null 2>&1
bash Tools/uqueue.sh release posecheck_run
grep -E "JEEBPOSE|JEEBGRIP" "Saved/Logs/posecheck.log" | cut -c30-300
head -24 Saved/PoseCheck/baseline_report.txt; echo; head -24 Saved/PoseCheck/auto_report.txt
