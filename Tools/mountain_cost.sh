#!/usr/bin/env bash
# Silver Point mountain frame cost (agent terrain, 2026-12-08): the same views of the mountain with the old shape and the new, inside one
# solo window of the Unreal queue (no other Unreal runs while it times). Log lines JEEBEYE (frame times per view).
#   bash Tools/mountain_cost.sh "EYES"      (EYES as -ShotEyes, joined by +)
cd "$(dirname "$0")/.."
EYES=$1
bash Tools/uqueue.sh solo mountain >/dev/null
for V in old new; do
  X=""; [ "$V" = old ] && X="-OldSilverShape"
  MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name mountain_cost_$V -ArgLine "/Game/Field -game -JeebShot -RenderOffScreen -ShotName=mcost$V -ShotEyes=$EYES -ShotEyesStart=16 -ShotEyesGap=8 -ShotEyesNoPics -ResX=1280 -ResY=720 -ShotCmds=jeeb.Weather.Force~0;jeeb.Silver.Weather~0 $X" -Seconds 300
done
bash Tools/uqueue.sh release mountain >/dev/null
for V in old new; do echo "== $V"; grep -E "JEEBEYE " Saved/Logs/mountain_cost_$V.log | cut -c30-260; done
