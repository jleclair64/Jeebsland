#!/usr/bin/env bash
# Plays the new quests start to end on their own (QuestTest.cpp FQuestRunDriver, 2026-12-07), single player, off screen, one queue slot.
#   bash Tools/quest_run.sh [Quest+Quest...] [shots]   default HollowWarden+Shardheart+GoblinGrab; "shots" also takes pictures (Saved/Shots/qrun_*.png)
# Accept beside the giver, each talk beside the person, bring steps' items put in the pack, find steps stood on, goblins struck, the boss
# fought in his room (his hits softened: -QuestBossSoft), back to the giver. JEEBQUESTRUN PASS / FAIL lines.
W="$(cd "$(dirname "$0")/.." && pwd)"
cd "$W"; mkdir -p Saved/Logs
LIST=${1:-HollowWarden+Shardheart+GoblinGrab}
SH=""; [ "$2" = shots ] && SH="-QuestRunShots"
bash Tools/uqueue.sh run questrun
MSYS_NO_PATHCONV=1 powershell -NoProfile -ExecutionPolicy Bypass -File Tools/deer_run.ps1 -Name questrun -ArgLine "/Game/Field -game -JeebOffline -RenderOffScreen -ResX=1280 -ResY=720 -JeebQuestRun=$LIST -QuestBossSoft -QuestRunQuit $SH" -Seconds 600
bash Tools/uqueue.sh release questrun
grep -aE "JEEBQUESTRUN|JEEBQUEST (late|people|find)|JEEBQBOSS (spawned|no |.*floor)|LogJeebQuests: (Error|Warning)|Error: |Ensure|Fatal" Saved/Logs/questrun.log | cut -c30-330 | head -150
