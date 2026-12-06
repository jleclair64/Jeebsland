#!/usr/bin/env bash
# Pictures of the quest tracker, its tick, the objective marker beside the boss bar's place and the journal's three tabs (KnightHUDQuests.cpp),
# single player, off screen, at 720p, 1080p and 1440p: Saved/Shots/qhud_<stage>_<height>.png. Log lines JEEBQHUD.
W="$(cd "$(dirname "$0")/.." && pwd)"
cd "$W"; mkdir -p Saved/Logs
for R in "1280 720" "1920 1080" "2560 1440"; do
  set -- $R; NAME=qhud$2
  bash Tools/uqueue.sh run $NAME >/dev/null
  MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name $NAME -ArgLine "/Game/Field -game -JeebShot -ShotQuestHUD -RenderOffScreen -ResX=$1 -ResY=$2" -Seconds 300
  bash Tools/uqueue.sh release $NAME >/dev/null
  grep -aE "JEEBQHUD|Error: |Fatal" Saved/Logs/$NAME.log | cut -c30-260 | head -20
done
ls Saved/Shots | grep qhud
