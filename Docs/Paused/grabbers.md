# grabbers agent RESUME (copy ../JeebsAgents/grabbers, branch agent/grabbers)
Task: hostile Grabber diggers (Nackle's gang, 9) in the Delve's Goblin Warren (L2); shout within 12 m, throwers lob rocks, runners
hide in the warren's side passages; beatable; asleep with no player underground within 60 m; server decides all; Foes.csv drop table;
wired into Short Carts (kill 4 GoblinDigger). Report <12 lines to main session; never push; leave KnightClips.bin uncommitted; merge main.
## Done (code written, not yet built)
- Source/Jeebsland/Diggers.h/.cpp (ADigger, ADiggerBand, net test FDiggerTest -DiggerNetTest/-DiggerNetA/B, -DiggerLab, -NoDiggers)
- Foes.csv GoblinDigger row; Tuning.ini [Diggers] + JeebTuningList.h; Chatter.csv kinds digger/diggershout; NpcLife KindLine
- KnightHUD bubbles; KnightGameState ServerFolk spawn; Goblins.cpp pickpockets ignore underground knights
- QuestsSteps.csv: ShortCarts kill GoblinDigger x4 after talk Tibbs; QuestTest.cpp GoblinDigger branch
- Tools/digger_net.sh, Tools/digger_lab.sh (stills|film|cost)
## Status 18:15: quest_run ShortCarts PASS (9 diggers, kills credited). First net run: server killed externally 4 s after band line (unknown); rerunning after crawl-spot fix (was 1 hiding spot; now samples every 1.2 m along the passage, runners spread)
## Next
1 build (uqueue build grabbers) 2 digger_net.sh 3 quest_run.sh ShortCarts 4 digger_lab.sh film (smear) 5 digger_lab.sh cost
6 WorldBible (Nackle + names), HowToTest, ProjectNotes 7 commit, merge main, report. No geometry change -> map_net not needed.
Warren: C -84987 5554 floor -3820 (28x23 m).
