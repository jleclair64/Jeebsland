#!/usr/bin/env bash
# The finished ground's heights for Tools/mount_profile.js (MountScan.cpp): bash Tools/mount_scan.sh TAG [extra switches]
# A hidden dedicated server of this copy on Field with -MountScan writes Saved/MountScan/TAG_{world.f32,mount.f32,water.u8,meta.json}
# and quits (about 2 minutes). Then: node Tools/mount_profile.js TAG [BEFORE_TAG]
W="$(cd "$(dirname "$0")/.." && pwd)"; cd "$W"
TAG=${1:-scan}; shift; P="$(cygpath -w "$W")"
bash Tools/uqueue.sh run mountain >/dev/null
MSYS_NO_PATHCONV=1 timeout 900 "C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe" "$P\Jeebsland.uproject" /Game/Field -server -nullrhi -unattended -RenderOffScreen -Multiprocess -LiveCoding=false -MountScan -MountTag=$TAG "$@" "-abslog=$P\Saved\Logs\mountain_scan_$TAG.log" >/dev/null 2>&1
bash Tools/uqueue.sh release mountain >/dev/null
grep -E "JEEBMOUNTSCAN|JEEBMOUNT road|JEEBMOUNT map|JEEBMOUNT ladder|JEEBMOUNT peaks|JEEBMOUNT pits|JEEBMOUNT cliff|JEEBDEEP mouth|JEEBDEEP all|JEEBSMOOTH|Error" "Saved/Logs/mountain_scan_$TAG.log" | cut -c30-330
