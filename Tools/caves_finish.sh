#!/usr/bin/env bash
# The Deeps' finishing pass (2026-12-09, agent banker; Docs/Polish/Caves.md section 7), this copy, never a visible window.
#   bash Tools/caves_finish.sh shots [TAG]   the five mouths (10 m, close, 30 m), every room with a torch in hand, a lit and a dark passage,
#                                            close-ups of the mushrooms and both crystal grottos: Saved/Shots/<TAG>_<n>.png (TAG cf)
#   bash Tools/caves_finish.sh glint         one lit passage four times: as is, jeeb.Armour.Glint 0, back on, specular off (no floor lines in any:
#                                            the glint stays off underground since 2026-12-09)
#   bash Tools/caves_finish.sh cost          one solo window, HIGH 1920x1080: the Mushroom cavern with its mushrooms on, hidden, on; the
#                                            Road Mouth from 10 m (JEEBEYE lines)
cd "$(dirname "$0")/.."
NC=58111_65729_A14160_-136_-12_0; SC=52275_69412_A15140_-105_-12_0
RD=63085_35839_A12690_91_-8_0;  FT=39174_22771_A3730_46_-8_0; SU=60381_58417_A22040_-179_-8_0
RDC=63230_36150_A12650_102_-12_0; SUC=59800_58600_A21850_-156_-15_0
RD30=63159_33791_A13230_92_-12_0; FT30=37784_21263_A4270_47_-12_0
MINE=43689_35785_A3791_135_-8_0; LAKE=50965_65028_A3818_27_-8_0; LAIR=63196_42509_A3857_103_-8_0
MUSH=36224_61028_A8773_124_-8_0; MUSHUP=36224_61028_A8773_124_35_0; COLL=52858_39663_A8625_172_-8_0
GREAT=51805_60685_A13644_98_-8_0; CRY=43427_59524_A13740_138_-8_0; SHR=47814_46760_A17158_71_-8_0
LIB=40377_50389_A17157_162_-8_0; CRY2=51514_56519_A20562_163_-8_0
LITP=45971_51971_A13560_-157_-4_0; DARKP=55289_55953_A20619_-128_-4_0
MUSHC=36000_61360_A8700_124_-5_0; CRYC=43204_59725_A13700_138_-12_0; CRY2C=51227_56607_A20530_163_-15_0
case "${1:-shots}" in
  shots)
    TAG=${2:-cf}
    # eyes 0-13: NC SC RD FT SU (each twice), Road and Summit close, Road and Foot from 30 m; 14-26 the rooms and passages; 27-29 close-ups
    EYES="$NC+$NC+$SC+$SC+$RD+$RD+$FT+$FT+$SU+$SU+$RDC+$SUC+$RD30+$FT30+$MINE+$LAKE+$LAIR+$MUSH+$MUSHUP+$COLL+$GREAT+$CRY+$SHR+$LIB+$CRY2+$LITP+$DARKP+$MUSHC+$CRYC+$CRY2C"
    bash Tools/deep_run.sh $TAG 600 -ShotName=$TAG -ShotEyes=$EYES -ShotEyesSet="14:jeeb.Test.Light=1" -ShotEyesStart=14 -ShotEyesGap=4 -ResX=1280 -ResY=720 -ShotNoHud ;;
  glint)
    bash Tools/deep_run.sh cfglint 420 -ShotName=cfglint -ShotEyes=$LITP+$LITP+$LITP+$LITP -ShotEyesSet="1:jeeb.Armour.Glint=0;2:jeeb.Armour.Glint=0.1345;3:exec=ShowFlag.Specular~0" -ShotEyesStart=14 -ShotEyesGap=3 -ResX=1280 -ResY=720 -ShotNoHud ;;
  cost)
    DEEPSOLO=1 bash Tools/deep_run.sh cfcost 480 -ShotName=cfcost -ShotEyes=$MUSH+$MUSH+$MUSH+$RD -ShotEyesSet="1:hide=M_DeepGem;2:hide=-" -ShotEyesStart=14 -ShotEyesGap=9 -ShotEyesNoPics -ResX=1920 -ResY=1080 ;;
esac
