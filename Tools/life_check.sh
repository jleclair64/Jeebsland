#!/usr/bin/env bash
# NPC life and chatter checks (2026-12-09, agent creatures; NpcLife.h). Never a visible window; every Unreal run through the queue.
#   bash Tools/life_check.sh shares          one run: the lively plan's JEEBLIFESHARE lines, then jeeb.Life.Lively 0 at the third eye (~22 s; -JeebShot alone quits at 13 s) (the old rounds) and theirs;
#                                            also the plan (JEEBLIFE meet / lively / hash / walks inside buildings) and the chatter heard near the knight
#   bash Tools/life_check.sh eyes NAME EYES SETS [secs]   pictures: -ShotEyes EYES with -ShotEyesSet SETS (HUD on: the speech bubbles show)
#   bash Tools/life_check.sh cost EYES SETS  one solo window, HIGH 1920x1080, no pictures: JEEBEYE frame times per eye
cd "$(dirname "$0")/.."
run() { bash Tools/uqueue.sh $1 creatures >/dev/null; MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name $2 -ArgLine "$3" -Seconds $4; bash Tools/uqueue.sh release creatures >/dev/null; }
case "$1" in
  shares)
    run run life_shares "/Game/Field -game -JeebShot -RenderOffScreen -ResX=640 -ResY=360 -ChatLog -LifeMapCheck -ShotName=lifeshares -ShotEyes=-3550_17490_170_90_8+-3550_17490_170_90_8+-3550_17490_170_90_8+-3550_17490_170_90_8+-3550_17490_170_90_8 -ShotEyesSet=2:jeeb.Life.Lively=0 -ShotEyesStart=14 -ShotEyesGap=4 -ShotEyesNoPics" 480
    grep -E "JEEBLIFESHARE|JEEBLIFE (lively|built|map|walks inside|chatter|planning|counter BankStall|.*places to go)|overruns" Saved/Logs/life_shares.log | cut -c30-400 ;;
  eyes)
    run run life_$2 "/Game/Field -game -JeebShot -RenderOffScreen -ResX=1280 -ResY=720 -ShotName=$2 -ShotEyes=$3 -ShotEyesSet=$4 -ShotEyesStart=14 -ShotEyesGap=${EYEGAP:-4} -ChatLog $EXTRA" ${5:-300}
    ls Saved/Shots/$2_* 2>/dev/null | wc -l ;;
  cost)
    bash Tools/uqueue.sh solo creatures >/dev/null
    MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name life_cost -ArgLine "/Game/Field -game -JeebShot -RenderOffScreen -ShotName=lifecost -ShotEyes=$2 -ShotEyesSet=$3 -ShotEyesStart=14 -ShotEyesGap=10 -ShotEyesNoPics -ResX=1920 -ResY=1080" 400
    bash Tools/uqueue.sh release creatures >/dev/null
    grep -o "JEEBEYE .*" Saved/Logs/life_cost.log | cut -c1-200 ;;
esac
