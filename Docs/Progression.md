# Progression: level-ups, XP drops, skill guides, quest points (2026-12-07, agent banker)

Owner's words: "keep working to make the game ... more like RuneScape for the gameplay like levels ups, skills, quests, etc. ... Keep
developing this game to be like a AAA game." In the spirit of RuneScape, but our own names, look and text.

## What was there

- `USkillComponent` (server-owned, owner-only replication): 16 skills, cap 29, `AddXP` on the server, `ClientXP` tells the owner,
  `ShowXP` drives the bottom-left pop-up (one skill, its bar, "+N", "LEVEL UP!") and a green chat-area message.
- `SkillTips.h`: hover tips (what a skill does now, the next tier).
- K: a skills board (11 of the 16 skills, total level). Tab: the side panel's small skill tiles with tips.
- Quests: journal (J) with ACTIVE / AVAILABLE / COMPLETED, tracker, marker, QUEST COMPLETE title. No quest points.
- Nobody else ever saw a level-up; no sound; no per-skill list of unlocks; level gates only appear as a refusal message.

## What is built

1. **Level-up moment, seen by everyone.** Server: `AddXP` sees the level rise and calls `AKnightCharacter::OnLevelUp(skill, old, new)`.
   That sends `MulticastLevelUp(skill, level)` (reliable, at most one per 0.3 s per character, a burst of levels is one call with the
   top level). Every machine (not the dedicated server) plays `ALevelUpFx` on the character: a ring of motes at the feet that spirals
   up round him in the skill's colour, a soft column of light, a burst of sparks over his head and a short warm light; and a
   synthesised four-note chime (made in code, like the frogs' croak: no sound asset), flat for the player, placed in the world for
   others. Other players also get a floating "LEVEL 12 / Mining" over his head for a few seconds. The top level (29) is announced to
   the whole world in chat.
2. **Level-up card (the player's own screen).** "LEVEL UP" title, "Mining is now level 12" and a card naming what just opened
   (from the data files), or, for skills that grow steadily (Climbing, Agility ...), what got better ("Climbing stamina 13 s, was
   12.4"), then the next goal ("Next: Silver Ore at level 20"). Queued behind QUEST COMPLETE and the town titles. `ClientXP` now carries
   the new level so the card never reads a stale replicated level.
3. **XP drops.** Every XP gain floats up beside the knight as the skill's icon and "+N" in its colour; gains of one skill within half
   a second merge; the slow trickle skills keep their once-a-minute rule. Settings tab: "Show XP drops" (remembered).
4. **Skills screen (K), rebuilt.** All 16 skills on a 4 x 4 board (undiscovered ones dim with "?"), each with icon, level, bar and XP;
   header: total level of 464, total XP, quest points. Click a skill: its **guide** on the right: level, XP to the next level, every
   unlock by level (reached ones ticked, the next one gold, later ones grey), and for steady skills a table of what it gives at levels
   1, 5, 10, 15, 20, 25 and 29. Below the board: **Next goals**, the three nearest unlocks across your skills. Clicking a skill tile
   in the Tab side panel opens its guide.
5. **Quest points.** The `Points` column of `Content/Data/Quests.csv` (FQuestDef::Points, an empty cell is worth 1; QuestPoints.csv, used first, was folded into it on 2026-12-08). The journal header shows
   "Quest points 7 / 24", the reading pane's rewards line names them (RewardText), QUEST COMPLETE adds "+2 quest points", the skills screen shows the total.
   Display only (from the replicated quest state); nothing is gated on points yet.
6. **Skill-gated hints.** Facing a rock or tree above your level within a few metres: "Needs Mining 20 (you have 12)" over it
   before you click. The guide lists the quests a skill opens ("Quest: ... needs Mining 10").

## Where the data comes from (`SkillGuide.h`, `JeebGuide`)

Tiers.csv EquipLevel (weapons for Attack / Archery / Magic, shields and armour for Defence, tools for the gathering skills) and
SmithLevel; Materials.csv GatherLevel (ores and gems, wood, fish) and SmeltLevel (bars); Arrows.csv Level (Smithing); Spells.csv
LevelNeeded (Magic); Quests.csv needs; Tuning.ini TorchSmithLevel; the house locks' loot bands (HouseLoot.cpp: 1-9, 10-19, 20+).
Vaulted rows are left out. Abilities come from the same functions the hover tips use (`AKnightCharacter::ClimbSeconds` etc.).

## Online

- XP, levels and quest state stay server-owned. The new RPC is server to clients only (`MulticastLevelUp`), rate-limited; the client
  never asks for anything new. The card and drops come from `ClientXP` (owner-only, as before).
- Test: `Tools/progress_net.sh` (server + 2 players, `-ProgressTest` / `-ProgressDo`): the server gives player A enough Mining XP for
  a level, then a burst of several levels; B's machine must log A's celebration (JEEBLVLSEE), A's must log its card and unlocks.
- Result (2026-12-08): 7 PASS, 0 FAIL. A got all four cards and celebrations; B saw all four on A (Mining 2, Woodcutting 10, Fishing 2
  held 0.3 s and sent, Mining 29) and the banner on screen over A's head 5 m away; the world news went to both. The test waits until
  both machines have finished building their world (a celebration sent while a machine is still building is lost to it: harmless in
  play) and runs with `-NoDeeps` on every machine.
- Found on the way: a level-check rounding bug in `USkillComponent` (exactly `XPForLevel(L)` XP could still read as L - 1, e.g. Fishing
  2; the Test kit's "every skill at level N" left some skills one short). The check now uses the same whole-XP threshold.

## Pictures

`Docs/Progression/LevelUpCard.jpg` (the card, the XP drops, the glow), `SkillsScreen.jpg` (K: the board, totals, next goals, the
Smithing guide), `BannerOverPlayer.jpg` (the banner, shown here over your own knight by the picture run). Picture run:
`bash Tools/progress_shots.sh`.

## Tuning (`[Progression]` in Tuning.ini)

LevelUpGap (0.3 s between celebrations per character), LevelFxSeconds (2.2), LevelChimeVolume (0.6), LevelBannerSeconds (4),
LevelBannerRange (4000), LevelCardSeconds (6), XPDropSeconds (1.8), XPDropMerge (0.5), AnnounceTopLevel (1), NodeHintRange (450).
Round 2: CombatDefence (0.3), CombatBest (0.55), CombatOther (0.075), LevelColourBand (3), PlayerTagRange (3000), FoeTagRange (2000).

## Round 2 (2026-12-08): combat level, Deeds, Keepsakes

Data and server: `Deeds.h/.cpp` (`UDeedsComponent` on every knight, saved in JeebSave). Screen: `KnightHUDDeeds.cpp`.

1. **Combat level.** `floor(CombatDefence x Defence + CombatBest x best of (Attack, Archery, Magic) + CombatOther x the other two)`
   (0.3 / 0.55 / 0.075: 1 at the start, 29 with all four at 29; there is no Hitpoints skill). The server works it out every half
   second and replicates one byte to everyone (`CombatLevel`, the only non-owner field). Shown: on the skills screen (K) left of the
   total level, with a tip; over other players as "Name (level N)" (within PlayerTagRange 30 m, hidden while their LEVEL banner or a
   chat bubble shows); over foes and beasts as "Name (level N)", the level green (`LevelColourBand` 3 or more below yours), yellow
   (within 2) or red (3 or more above). Foes' levels are `Content/Data/CombatLevels.csv` (Key, Name, Level, Tag): "near" ones show within
   FoeTagRange (20 m), "hit" ones (small game) only while their health bar shows. Lurking or hiding goblins show no tag. Bosses show
   their level on their wide bar. The old bandit-name text over the bar is replaced by the tag.
2. **Deeds** (our own name for regional task lists): `Content/Data/Deeds.csv`, 70 tasks: Oak Hill, Silver Point, Steele Creek and
   The Deeps, each Easy / Medium / Hard of 5-7 tasks. Kinds: gather (item or item type, mined/chopped/fished at a place), craft
   (smelt, smith gear, arrows, torch), kill (foe or animal key or group), visit (a town circle, `near:Town:metres`, `deeps`,
   `room:Name`), quest (finished), talk (to a person, standing beside them), level (a skill at N), combat (combat level N), buy, sell.
   Counting hooks: `UDeedsComponent::Note / NoteGather / NoteLoot`, called on the server from ResourceNode, the shop, smelt and smith,
   arrows, torches, `UQuestComponent::OnFoeBeaten` (kills, arrows credited to the shooter) and the quest talk path (a new `Greet` op,
   rate-limited, counted only when `NearPerson`). Visit, level, combat and quest tasks are checked against state every half second,
   so old progress counts. A finished task says "Deed done: ..."; a finished tier shows a gold "OAK HILL DEEDS: EASY" title (after
   QUEST COMPLETE, never over it). **Rewards** (`Content/Data/DeedRewards.csv`): a scholar's candle (CandleXP in Attack-equivalent XP,
   scaled to the skill you pick; 200 / 500 / 1100), plus potions, arrows or bars, and on each Hard tier one of four new accessories
   (Oakwarden's Band, Frostpeak Pendant, Forgefire Ring, Deepglow Amulet: rows appended at the end of Accessories.csv, not sold).
   Claimed in the journal (`ServerClaim`, rate-limited; the server checks every task, that the tier is unclaimed, the skill is known
   and below 29, and that the items fit in the pack; nothing is taken from the client).
3. **Keepsakes** (our collection log): one page per foe, boss and beast (built from their Loot, Meat and Bones in Foes.csv and
   Animals.csv) and a Quests page (every quest's reward items). The server records the first time each item comes from each source
   and counts the rest ("New keepsake: Steel Sword (Red Hal)" and a small card on the right). Unfound items show in shadow with "?".

**Journal (J): JOURNAL / DEEDS / KEEPSAKES** buttons top right. DEEDS: regions down the left with Easy / Medium / Hard buttons ("3/6",
glowing "CLAIM", "done" with a tick); the chosen tier's tasks with ticks and counts, the reward, a skill picker for the candle and
CLAIM. KEEPSAKES: pages grouped Foes / Bosses / Beasts / Quests with found/total; the chosen page as a grid of items.

Tests: `bash Tools/deeds_net.sh` (server + 2 players, `-DeedsTest` / `-DeedsDo`, port 7841; server lines JEEBDEEDTEST PASS/FAIL) and
`bash Tools/deeds_shots.sh [1280x720 1920x1080]` (`-JeebShot -ShotDeeds`, `Saved/Shots/deeds_*.png`).

Result (2026-12-08): online test 12 PASS, 0 FAIL. dla's combat level 15 on the server (Attack 20, Defence 15) and dlb's machine
drew "dla (level 15)" over him 5 m away; Oak Hill Easy counted through the game's hooks and completed (dla's screen showed the
title, every task replicated); dlb's deeds untouched and his claim refused; dla's machine claimed through ServerClaim (200 Defence XP,
2 Healing Potions, 50 ingots), a second claim refused; a keepsake recorded and counted, an item not on the page ignored. Shipping compiles.
Pictures: `Docs/Progression/DeedsPage.jpg`, `KeepsakesPage.jpg`, `NameTags.jpg` (bandits green against level 16, your own tag
shown by the picture run), `TagOnline.jpg` (the other player's view in the online test).

Known: Steele Creek's tasks send knights among the troll guards (hard at low levels; that is the Hard tier's point, but its Easy
tier asks for a visit and gathering near the town). The Deeps' tasks can't be checked online with `-NoDeeps`; they use the same
place test as the quests (`JeebDeep::InsideAt`, room boxes). Amulet slots in Accessories.csv are now full (10 of 10).

## Not done / later

- Quest points gating quests (a "Needs 5 quest points" need would go in QuestData, the quest agent's file).
- A real sound asset (the chime is synthesised).
