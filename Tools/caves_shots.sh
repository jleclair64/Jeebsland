#!/usr/bin/env bash
# Pictures, a drip film and frame cost of The Deeps' AAA pass (2026-12-08, agent caves; Docs/Polish/Caves.md), this project copy, never a
# visible window. Pictures land in Saved/Shots (<name>_<eye>.png). Eyes come from the JEEBDEEP room / eyes / drip eye / hang eye log lines.
#   bash Tools/caves_shots.sh stills [extra switches]   the Mushroom cavern's roof, lit rooms and passages (old rock, then new, same view),
#                                                       crystals, two mouths from outside and inside, the mouths' stalactites and roots
#   bash Tools/caves_shots.sh mouths                    the five mouths, outside and inside
#   bash Tools/caves_shots.sh oldnormals                the Mushroom cavern's roof views with -DeepOldNormals (before)
#   bash Tools/caves_shots.sh film                      120 fps film by a lit drip, camera moving (smears)
#   bash Tools/caves_shots.sh cost                      one solo window, HIGH, 1920x1080: Great cavern and a lit passage, new look on, off, on
W="$(cd "$(dirname "$0")/.." && pwd)"
cd "$W"
MODE=${1:-stills}
MUSH="39366_47217_A8368"
GREAT="53822_41818_A13286_51_-8_0"
LITP="49672_60839_A16814_-89_-4_0"; DARKP="44848_41011_A13073_36_-4_0"
MINE="49249_36253_A3897_96_-8_0"
SHRINE="59256_52617_A17027_93_-8_0"
CRY="61820_51015_A13066_72_-8_0"
CRY2="44690_49335_A20567_87_-8_0"
ROADOUT="63052_34590_A12828_89_-8_0"; ROADIN="62844_37741_A12618_105_-3_0"; ROADBACK="62844_37741_A12618_285_0_0"
FOOTOUT="38270_21907_A3873_45_-8_0"
case "$MODE" in
  stills)
    EYES="${MUSH}_172_35_0+${MUSH}_120_40_0+${MUSH}_220_30_0+$GREAT+$GREAT+$LITP+$LITP+$MINE+$SHRINE+$CRY+$CRY2+$ROADOUT+$ROADIN+$ROADBACK+$FOOTOUT+$DARKP"
    SET="3:jeeb.Deep.NewRock=0;4:jeeb.Deep.NewRock=1;5:jeeb.Deep.NewRock=0;6:jeeb.Deep.NewRock=1"
    [ -n "${HANGEYES:-}" ] && EYES="$EYES+$HANGEYES"
    ARGS="-ShotName=caves -ShotEyes=$EYES -ShotEyesSet=$SET -ShotEyesStart=14 -ShotEyesGap=4 -ResX=1280 -ResY=720 ${2:-}"; SECS=420; NAME=caves; Q=run ;;
  mouths)
    # (the five mouths from outside and inside; eyes from the JEEBDEEP eyes lines after the 2026-12-08 terrain merge)
    EYES="57587_65117_A13661_-139_-8_0+55521_63064_A13551_-123_-3_0+52142_68616_A14644_-108_-8_0+51427_65743_A14534_-92_-3_0+$ROADOUT+$ROADIN+$FOOTOUT+40740_24985_A3663_60_-3_0+61630_58390_A22178_180_-8_0+58094_58064_A21968_-165_-3_0+63230_36150_A12650_102_-12_0+59800_58600_A21850_-156_-15_0"
    ARGS="-ShotName=cavesmouth -ShotEyes=$EYES -ShotEyesStart=14 -ShotEyesGap=4 -ResX=1280 -ResY=720"; SECS=360; NAME=cavesmouth; Q=run ;;
  oldnormals)
    EYES="${MUSH}_172_35_0+${MUSH}_120_40_0+${MUSH}_220_30_0+$ROADIN+44848_41011_A13073_36_-4_0"
    ARGS="-ShotName=cavesold -DeepOldNormals -ShotEyes=$EYES -ShotEyesSet=*:jeeb.Deep.NewRock=0 -ShotEyesStart=14 -ShotEyesGap=4 -ResX=1280 -ResY=720"; SECS=300; NAME=cavesold; Q=run ;;
  film)
    E=${DRIPEYE:?set DRIPEYE to a JEEBDEEP drip eye}
    ARGS="-ShotName=cavesfilm -ShotEyes=$E -ShotEyesStart=14 -ShotEyesGap=10 -ShotEyesMove=2_25_0 -ShotEyesFilm=2.5_24 -benchmark -fps=120 -ResX=1280 -ResY=720"; SECS=300; NAME=cavesfilm; Q=run ;;
  cost)
    EYES="$GREAT+$GREAT+$GREAT+$LITP+$LITP+$LITP"
    SET="0:jeeb.Deep.NewRock=1;1:jeeb.Deep.NewRock=0;1:jeeb.Deep.Haze=0;1:jeeb.Deep.Drips=0;2:jeeb.Deep.NewRock=1;2:jeeb.Deep.Haze=1;2:jeeb.Deep.Drips=1;3:jeeb.Deep.NewRock=1;4:jeeb.Deep.NewRock=0;4:jeeb.Deep.Haze=0;4:jeeb.Deep.Drips=0;5:jeeb.Deep.NewRock=1;5:jeeb.Deep.Haze=1;5:jeeb.Deep.Drips=1"
    ARGS="-ShotName=cavescost -ShotEyes=$EYES -ShotEyesSet=$SET -ShotEyesStart=14 -ShotEyesGap=9 -ShotEyesNoPics -ResX=1920 -ResY=1080"; SECS=360; NAME=cavescost; Q=solo ;;
esac
bash Tools/uqueue.sh $Q $NAME
MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name $NAME -ArgLine "/Game/Field -game -JeebShot -RenderOffScreen $ARGS" -Seconds $SECS
bash Tools/uqueue.sh release $NAME
grep -E "JEEBEYE |JEEBDEEP (mesh|normals|time|looks|drip eye|hang eye|things built)|Error: |Failed to compile|Warning: JEEBDEEP" Saved/Logs/$NAME.log | cut -c30-300 | head -40
