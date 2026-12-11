#!/usr/bin/env bash
# Frame cost of the outposts (Outposts.cpp), in this project copy, never a visible window: one solo window, four runs of the same two
# views (30 m before Tollgate Fort's gate with its garrison awake; 10 m before Quarrel Watch's door), twice each: HIGH and LOW (-ShotLow),
# with the outposts and without (-NoOutposts). Read the JEEBEYE lines (frame times per eye).   bash Tools/outpost_cost.sh
W="$(cd "$(dirname "$0")/.." && pwd)"
cd "$W"
V1="-42000_70000_250_180_-2_0"; V2="-39600_84161_170_0_2_0"
bash Tools/uqueue.sh solo outpcost
for R in high:"" highoff:"-NoOutposts" low:"-ShotLow" lowoff:"-ShotLow -NoOutposts"; do
  N=outpcost_${R%%:*}; X=${R#*:}
  MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name $N -ArgLine "/Game/Field -game -JeebShot -RenderOffScreen -ShotName=$N -ShotEyes=$V1+$V2+$V1+$V2 -ShotEyesStart=12 -ShotEyesGap=9 -ShotEyesNoPics -ResX=1920 -ResY=1080 $X" -Seconds 240 >/dev/null
done
bash Tools/uqueue.sh release outpcost
for N in high highoff low lowoff; do echo "== $N"; grep -E "JEEBEYE " Saved/Logs/outpcost_$N.log | cut -c30-240 | head -8; done
