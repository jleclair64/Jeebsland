#!/usr/bin/env bash
# Feet on the ground (2026-12-08, agent creatures): the knight's foot IK and the creatures' JeebFeet, measured, never a visible window.
#   bash Tools/feet_check.sh road [walk]   the knight runs Silver Point's road twice, foot IK off then on (JEEBFOOTGROUND: lowest foot
#                                          against the real ground, cm; under 0 is sunk). "walk" walks it instead.
#   bash Tools/feet_check.sh cost          one solo window, HIGH, Oak Hill's plaza with its townsfolk: JeebFeet and knight IK off, on, off, on (JEEBEYE)
W="$(cd "$(dirname "$0")/.." && pwd)"; cd "$W"
MODE=${1:-road}
run() { bash Tools/uqueue.sh $1 motion; MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name $2 -ArgLine "$3" -Seconds $4; bash Tools/uqueue.sh release motion; }
case "$MODE" in
  road)
    SH=""; [ "$2" = walk ] && SH="-SilverRoadWalkShare=0.4"
    for ik in 0 1; do
      run run motion_road$ik "/Game/Field -game -JeebShot -RenderOffScreen -SilverRoadWalk $SH -ShotFootGround -ExecCmds=\"jeeb.Knight.FootIK $ik\" -ResX=960 -ResY=540" 420
      echo "== foot IK $ik"
      grep -o "JEEBFOOTGROUND .*" Saved/Logs/motion_road$ik.log | awk '{ s=$5+0; m=$11+0; n++; t+=m; if (m<-2) u++; if (m<w) w=m; b=(s<-12?"down>12":s<-4?"down4-12":s<4?"flat":s<12?"up4-12":"up>12"); N[b]++; T[b]+=m; if (m<-2) U[b]++; if (!(b in Wb) || m<Wb[b]) Wb[b]=m }
        END { for (k in N) printf "%-9s mean lowest foot %.1f cm, worst %.1f, %d of %d under -2 cm\n", k, T[k]/N[k], Wb[k], U[k], N[k] }' | sort
    done ;;
  cost)
    V="-3550_17490_170_90_8"
    SET="0:jeeb.Npc.Feet=0;0:jeeb.Knight.FootIK=0;1:jeeb.Npc.Feet=15;1:jeeb.Knight.FootIK=1;2:jeeb.Npc.Feet=0;2:jeeb.Knight.FootIK=0;3:jeeb.Npc.Feet=15;3:jeeb.Knight.FootIK=1"
    run solo motion_cost "/Game/Field -game -JeebShot -RenderOffScreen -ShotName=motion_cost -ShotEyes=$V+$V+$V+$V -ShotEyesSet=$SET -ShotEyesStart=12 -ShotEyesGap=10 -ShotEyesNoPics -ResX=1920 -ResY=1080" 300
    grep -o "JEEBEYE .*" Saved/Logs/motion_cost.log | cut -c1-200 ;;
esac
