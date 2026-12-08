#!/usr/bin/env bash
# Pictures of the level-up card, XP drops, banner, skills screen and guides, journal points, the XP drops setting and the node hint (KnightHUDProgress.cpp),
# single player, off screen (720p and 1080p by default): Saved/Shots/prog_<stage>_<height>.png. Log lines JEEBPROG, JEEBLVLCARDSHOW, JEEBNODEHINT.
W="$(cd "$(dirname "$0")/.." && pwd)"
cd "$W"; mkdir -p Saved/Logs
for R in ${@:-1280x720 1920x1080}; do
  X=${R%x*}; Y=${R#*x}; NAME=prog$Y
  bash Tools/uqueue.sh run $NAME >/dev/null
  MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name $NAME -ArgLine "/Game/Field -game -JeebShot -ShotProgress -RenderOffScreen -ForceRes -ResX=$X -ResY=$Y" -Seconds 300
  bash Tools/uqueue.sh release $NAME >/dev/null
  grep -aE "JEEBPROG|JEEBLVLCARDSHOW|JEEBNODEHINT|JEEBLVLBANNER|Error: |Fatal" Saved/Logs/$NAME.log | cut -c30-260 | head -20
done
ls Saved/Shots | grep prog_
