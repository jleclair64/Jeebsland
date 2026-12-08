#!/usr/bin/env bash
# Pictures of the combat level on the skills screen, the DEEDS and KEEPSAKES pages, the tier title and the name tags (KnightHUDDeeds.cpp),
# single player, off screen (720p and 1080p by default): Saved/Shots/deeds_<stage>_<height>.png. Log lines JEEBDEEDSHOT, JEEBTAG.
W="$(cd "$(dirname "$0")/.." && pwd)"
cd "$W"; mkdir -p Saved/Logs
for R in ${@:-1280x720 1920x1080}; do
  X=${R%x*}; Y=${R#*x}; NAME=deedshot$Y
  bash Tools/uqueue.sh run $NAME >/dev/null
  MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name $NAME -ArgLine "/Game/Field -game -JeebShot -ShotDeeds -RenderOffScreen -ForceRes -ResX=$X -ResY=$Y" -Seconds 300
  bash Tools/uqueue.sh release $NAME >/dev/null
  grep -aE "JEEBDEEDSHOT|JEEBTAG|JEEBDEED data|Error: |Fatal" Saved/Logs/$NAME.log | cut -c30-260 | head -30
done
ls Saved/Shots | grep deeds_
