#!/usr/bin/env bash
# The Deeps' five mouths after the mouth pads (2026-12-08, agent mouths; Docs/Polish/Caves.md section 5), this copy, never a visible window.
#   bash Tools/mouth_shots.sh shots   each mouth from about 10 m and 30 m (eyes 0-9: North Cliff, South Cliff, Road, Foot, Summit), then the
#                                     six views of caves_mouths_after_merge.jpg (eyes 10-15), Saved/Shots/mouths_<n>.png
#   bash Tools/mouth_shots.sh walk    walks into and out of every mouth (-DeepWalk=3_4+1_2+2_0 -DeepWalkEnds=6, 30 legs)
#   bash Tools/mouth_shots.sh cost    one solo window, HIGH, 1920x1080: the Great cavern, a lit passage, the Road, Foot and Summit mouths from 10 m
cd "$(dirname "$0")/.."
NEAR="56636_64305_A13620_-137_-8_0+58111_65729_A14160_-136_-12_0+51745_67431_A14600_-106_-8_0+52275_69412_A15140_-105_-12_0+63085_35839_A12690_91_-8_0+63159_33791_A13230_92_-12_0+39174_22771_A3730_46_-8_0+37784_21263_A4270_47_-12_0+60381_58417_A22040_-179_-8_0+62429_58499_A22580_-178_-12_0"
OLD="57587_65117_A13661_-139_-8_0+52142_68616_A14644_-108_-8_0+63052_34590_A12828_89_-8_0+38270_21907_A3873_45_-8_0+63230_36150_A12650_102_-12_0+59800_58600_A21850_-156_-15_0"
case "${1:-shots}" in
  shots) bash Tools/deep_run.sh mouths 480 -ShotName=mouths -ShotEyes=$NEAR+$OLD -ShotEyesStart=14 -ShotEyesGap=4 -ResX=1280 -ResY=720 -ShotNoHud ${2:-} ;;
  walk)  DEEPLINES=200 bash Tools/deep_run.sh mouthwalk 900 -DeepWalk=3_4+1_2+2_0 -DeepWalkEnds=6 ;;
  cost)  DEEPSOLO=1 bash Tools/deep_run.sh mouthcost 420 -ShotName=mouthcost -ShotEyes=53822_41818_A13286_51_-8_0+49672_60839_A16814_-89_-4_0+63085_35839_A12690_91_-8_0+39174_22771_A3730_46_-8_0+60381_58417_A22040_-179_-8_0 -ShotEyesStart=14 -ShotEyesGap=9 -ShotEyesNoPics -ResX=1920 -ResY=1080 ;;
esac
