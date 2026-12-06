# The cave troll boss and its quest (plan, 2026-12-05, agent trollboss)

Owner: "Let's start making a simple quest. Can you make a side quest about having to go kill a giant troll in a cave? I want you to make a cave
near Oak Hill similar to the other caves you've built. I want the troll to be big and attack the players. Please see how other video games handle
boss battles and do something similar. If you want to use Meshy credits to create a large troll boss please do."

## How other games do it (what we copy)

- **An arena with one way in** (Zelda dungeons, Dark Souls fog gates, RuneScape boss lairs): the fight happens in one big room, the boss never leaves it.
- **A boss bar** across the screen with the boss's name while you are in the room (Souls, WoW, Zelda), with a mark where the next phase starts.
- **Telegraphs**: every heavy attack has a slow, readable wind-up and a mark on the ground where it will land (WoW ground circles, Monster Hunter
  wind-ups, Zelda's Hinox and Talus). Each attack has one clear answer: step out of the circle, jump the shockwave, back away from the sweep, sidestep the charge.
- **A punish window**: after a big attack the boss is open for a moment; a charge that misses leaves him stunned against the wall (Zelda, Hades).
- **A second phase** at half health with a roar: faster, and an attack gains something (here the slam sends two shockwaves) (Hades, Souls, Zelda).
- **Reset**: if everyone leaves or dies he walks home and heals to full (WoW "leash/evade", RuneScape instances).
- **Respawn timer** and **shared credit**: everyone who hurt him gets quest credit, XP and their own loot pile (WoW tap sharing, RuneScape boss drops).

## 1. The quest (data only, the existing quest system)

- New giver in `QuestsPeople.csv`: **Edda Marsh, Shepherd**, on Oak Hill's plaza.
- `Quests.csv` row `CaveTroll` "The Thing in Trollmaw Cave": no needs. Reward: Attack 800, Defence 400 XP, 200 ingots, Healing Potion x3, Vigour Potion x1.
- `QuestsSteps.csv`: `visit` the cave mouth (mark `trollcave`), `kill TrollBoss x1` (mark `trollcave`), `talk Edda`.
- `Foes.csv` row `TrollBoss` ("Grumlok the Cave Troll"): gives the kill step a valid target (`JeebFoes::IsFoeTarget`), the Attack XP for the kill
  and the loot line. Nothing spawns it as a bandit (camps name their foes in FoeCamps.csv).
- Code: `JeebQuests::MarkSpot` learns the mark `trollcave` (the cave's mouth); a visit step's Target may be `trollcave` too.
- The server decides everything already (UQuestComponent): accept and hand-in are Server RPCs with distance checks; the kill is counted by
  `UQuestComponent::OnFoeBeaten`, called on the server for every player with credit.

## 2. Trollmaw Cave (Caves.cpp, the mountain-cave pattern)

- An eighth cave in `JeebCaves` (added LAST, so caves 0-6 keep their numbers and places): `FindBoss` searches the rock bands of the forest hills
  150-520 m from Oak Hill's plaza for a mouth at the foot of a steep face (the same tests as `FindMountain`), clear of Oak Hill's box, roads (40 m),
  water, the old square and Steele Creek. Same on every machine (only `HeightAt` and fixed numbers); in `JEEBCAVE all` hash, which map_net.sh compares.
- Shape (`FCave::bBoss`): a troll-sized mouth (6 m wide, 5.2 m high), a 23 m passage with one bend that drops about 3.5 m, then the boss chamber:
  about 30 m wide, 34 m long, 11.5 m high, flat floor. Same ring shell, frame at the mouth and cut ground cells as the other caves.
- **Sealed**: the shell is one closed sheet; the search only accepts a spot with at least 3 m of rock over every ring, measured at five points
  across (so the wide chamber is covered to its edges), and the log prints the least cover. (The Deeps' seal step works on their signed field and
  doesn't apply to ring shells; the cover test is this pattern's seal.)
- Wall torches (TownDecor's SM_TorchWall, as in the Deeps) every 8 m along the passage and 10 round the chamber, each with a warm shadowless light
  on lighting channel 1 (ACaves, on only when the camera is near or inside). No crystals, no ore.
- `jeeb.Test.GoCave 8` puts a single player outside the mouth; `jeeb.Test.GoBoss 1` inside the chamber's door.

## 3. The boss (`ATrollBoss`, TrollBoss.h/.cpp; server-run, replicated like the troll guards)

**Model: new Meshy model, not the scaled warrior.** The TrollWarrior at 2.3x would read as a Steele Creek townsman grown large (friendly trolls
live there) and has only idle/walk/talk clips, and its Meshy rig task has expired, so new attack clips would need a re-rig anyway. A new body made
for the job costs 62 credits (concept 9, model 30, rig 5, six clips 18; walk/run came free with the rig) and gives real attack, roar and death
animation. Rigged at 2.6 m, drawn at `BossScale` 2.0 = 5.2 m (the player troll is 2.2 m). Assets in `/Game/TrollBoss`, sources in `Art/TrollBoss`,
`Tools/ImportTrollBoss.ps1`. He carries the existing troll club (`SM_TrollClub`) scaled up, in his right hand.

**Server state machine** (`RepState`, `RepMove` as the guards; `RepAim` the attack's spot; `bPhase2`; health in `UHealthComponent`):

| State | What happens | Tell | Answer |
|---|---|---|---|
| Sleep | Stands at the back of the chamber, full health | | |
| Wake (2.2 s) | First living player inside the chamber: roar, fight starts | Roar clip | |
| Chase | Walks at the target (most damage in the last 8 s, else nearest) | | |
| Slam | 1.1 s wind-up, then the club hits the marked spot: heavy damage within 3.2 m; a shockwave ring runs out to 12 m and hurts and pushes anyone on the ground as it passes | club high, red circle on the floor, then the ring | leave the circle; jump the ring |
| Sweep | 0.9 s wind-up, then everyone within 5.6 m in the front 200 degrees is hit and thrown back | crouch and coil, red fan on the floor | back off or get behind |
| Charge | Target further than 9 m: 1.2 s wind-up, then a straight run across the room; anyone in his path is hit and knocked down; hitting the wall stuns him 2.5 s | roar-crouch, red lane on the floor | sidestep; punish the stun |
| Enrage | At 50% health, once: 2 s roar that pushes everyone near away; then `bPhase2`: wind-ups x0.8, cooldowns x0.7, walk x1.25, slams send two rings | roar, red tint | |
| Dead | Death clip, body lies 12 s; after `RespawnSeconds` he is back asleep | | |

- **Arena**: he never leaves a circle round the chamber's middle. Players count as "in the fight" while alive inside the chamber.
- **Reset**: nobody alive in the chamber for `ResetSeconds` (6): he walks home, heals to full, phase 1, credit list cleared.
- **Health**: `Health` + `HealthPerExtraPlayer` for each player beyond the first in the chamber when the fight starts.
- **Damage to players** only through `AKnightCharacter::Hurt` / `TakeReact` / `KnockDownBy` on the server (armour, shields and death rules as any foe).
- **Damage to him** through `UHealthComponent` (hurt capsules scaled to his body) from swings, arrows and spells, as the guards.
- **Kill credit**: the server keeps who damaged him this fight. On death every one of them still in the world and within 80 m gets
  `OnFoeBeaten(TrollBoss)` (quest), the Foes.csv XP, and their own loot pile (`ALootDrop`, `bOneTaker`, claimed for them) rolled from the Foes.csv line.
- **Clients**: glide him from `RepMove` on the analytic chamber floor (no ground lookup: the hill is over him), play the clips from `RepState` and
  the time since it changed, draw the telegraph decals from `RepAim`. Looks only.
- **HUD** (`KnightHUDBoss.cpp`): name and a wide health bar at the top while the local player is in the cave and he is awake; a notch at 50%;
  "ENRAGED" in phase 2. Reads replicated values only.
- **Animation**: `UNpcAnimInstance` gains one "act" clip slot played at a time the actor sets (so a wind-up of any tuned length lands on the clip's
  own hit frame). Idle / Walk / Run through the existing gait slots.

## 4. Tuning

`[TrollBoss]` in Tuning.ini + JeebTuningList.h: Health, HealthPerExtraPlayer, Scale, WalkSpeed, ChargeSpeed, Slam/Sweep/Charge damage, reach,
wind-ups, cooldown, shockwave damage/speed/reach, ChargeStun, Phase2At, Phase2Speed, ResetSeconds, RespawnSeconds, CreditRange.

## 5. Checks (large change)

Plan review (online-reviewer) -> one build -> online-reviewer with `Tools/boss_net.sh` (server + two clients, `-TrollBossTest`: both fight, phase 2,
kill, credit for both, reset, respawn), motion-reviewer on the attacks' frame sheets, visual-reviewer on boss and cave pictures, a 120 fps smear
film of the fight, close-ups of the model for shattering, map_net.sh hashes. At most two rounds.

## 6. What changed after the plan review (online-reviewer, PLAN RISKS) and while building

- **No `visit` step.** The quest is two steps: kill Grumlok (the map points at the cave's mouth through the new mark `trollcave`), then talk to Edda.
- **Loot goes straight into each credited player's pack** (their own roll of the Foes.csv row); only what does not fit lies at their own feet as an ordinary drop. No per-player claimed drops (a pawn pointer does not survive a death or a relog).
- **Credit is kept by account** (`AKnightPlayerController::AccountKey`): damage dealt this fight, at least `BossCreditMinShare` (3%) of his health, the character in the world within `BossCreditRange` when he falls. A player who died helping still gets it.
- **The boss is always relevant** (one actor), so the HUD's bar, a late joiner and someone at the mouth all have him; his state carries the server time it began (`RepStateAt`), so every machine plays the clip from the same moment.
- **Who is "in the fight" is the server's own test** (`ATrollBoss::InArena`: his circle plus 5.2 m, inside the cave). Only someone standing there can hurt him: no arrows from the passage.
- **Health for more players is set once, when the fight starts** (who is in the chamber then). Someone walking in later changes nothing.
- **The cave's place:** the first spot the search chose was a gentle slope (the doorway stood free like a hoop), so the search now wants a real face (the ground rises 3.3 m within 3 m and 5.6 m within 6 m behind the mouth). Result: mouth 23250, 44690, heading 67.5, at the foot of Silver Point's mountain north-east of Oak Hill; the ground rises 6.6 m in 3 m there, 12.6 m of rock over the roof at least, 28 m of rock between the cave and the nearest room of The Deeps. The search took about 5 s on every machine at every start, so that spot is now tried first with the same tests; the full search only runs if the land there ever changes.
- **The mouth in a steep grass face:** the hillside's steep triangles are cut where the boss cave's bore passes (`JeebCaves::CutsAt(P, true)` in WorldTerrain.cpp), and `JeebCaves::Covered` keeps trees (inner forest, Silver ledges, mountain woods) off a widening apron before the mouth.
- **A soft light on him** (380 lumens, no shadows, the cave's lighting channel) so he reads against the dark rock.
- **Reviews (round 1, fixed in round 2):** online: replicated times are doubles, the shockwave time is cleared when he calms or dies, his random stream is seeded from the clock; visual: the club sits in his fist (palm offset from the forearm's line); motion: slam, sweep and charge passed with notes.
- **Model:** a new Meshy boss (concept 9, model 30, rig 5, six clips 18 = 62 credits; 306 left), not the scaled NPC troll warrior: scaled up he would read as a big Steele Creek townsman, he has only idle, walk and talk clips, and his rig task had expired so new clips could not be made for him.
- **Not done:** he has no blocking body (players can walk through him); no sound; the roar is the chest-pound clip; his fingers do not curl round the club (the model has no finger bones); the slam clip brings the empty hand to the floor, not the club.

## 7. The remake (2026-12-05b, agent trollboss2)

Owner: "the red lines on the ground look kind of weird and unnatural. I like the moves and mechanics of getting hit, just not the animations
of the red hit areas. Also the quest feels dull because there's no loot, and the troll cave is very shallow and there's nothing in it. Can you
make the cave about 20 times longer with twists and turns and add items like crates/dead goblins/bones/etc? Also let's add some ingots the troll
drops after he dies. Do arrows work on the troll? ... Can you maybe remake the boss fight to be more similar to a boss."

- **Tells** (TrollBoss.cpp `TickFx`, material `/Game/M_BossFx` from `Tools/build_boss_fx.py`: unlit see-through, vertex colour and alpha,
  per-instance fade): the same spots, reaches and timings; only the looks. A soft dark shadow grows and darkens where a blow lands (slam
  circle, sweep fan, charge lane), the floor cracks out from the slam (seeded by its spot and time: the same on every machine), dust lifts
  and grit falls from the roof; the shockwave is a low ring of dust with puffs kicked up along it. Stones are the troll kit's rock
  (`SM_TrollRock`, motion vectors on). Live: `jeeb.Boss.Shade`, `jeeb.Boss.Dust`, `jeeb.Boss.DustOpacity`.
- **Phases** (`Phase` replicated, 1..3; `BossPhase2At` 0.6, `BossPhase3At` 0.3): each begins with the Enrage roar (the shove). Angered:
  the **rockfall** (new: `RockWind` / `RockHit`; up to 6 spots, one on each fighter and the rest about the room; 1.8 s of shadows and
  trickling grit, then his blow on the floor and the stones land `RockDrop` 0.55 s later; `BossRockRadius` 230, `BossRockDamage` 26,
  `BossRockEvery` 11 s) and two shockwave rings. Enraged: as the old phase 2 (wind-ups x0.8, rests x0.7, walk x1.25, red skin), plus a
  second slam straight after the first more than half the time (a 0.66 s tell). No new animation: the rockfall uses the slam clip.
- **Intro, bar, death** (KnightHUDBoss.cpp): his name big across the screen during the 3 s wake roar, phase notches and names on the bar, a
  call-out at each phase roar, a "DEFEATED" banner; roof grit at every roar; gold spills from him and dust bursts as he falls (looks only).
- **Loot**: Foes.csv `TrollBoss` gains Steel Bar 3-5, Silver Bar 1-3 (60%), Bronze Bar 4-8 (50%), per player into the pack as before;
  Edda's reward gains 5 Steel and 2 Silver Bars.
- **Arrows**: they always could hurt him from inside his chamber (credit and `CanBeHurt` go by the shooter's place). Two fixes: the
  arrow's near-body cut-off (Projectile.cpp) now allows for the body's own height (his head is over 4 m from his feet, so arrows at his
  head could fly through), and an arrow or swing from the passage now says "out of reach: step into his chamber". Hits show: the damage
  number pops at his chest (BarHeight), a warm flash on his skin and a small flinch (`OnHitSeen` on players' machines).
- **The long cave** (Caves.cpp `PrepareBoss`, called after `JeebDeep::Prepare`): the mouth and first 25 m are the old cave's; then a
  winding passage from a seeded plan (turns of 25-80 degrees over 18-42 m, slopes from -12% to +6%, two or three straight side rooms (the seed taken has two) 22 m long and
  about 16 m wide, the last 30 m straight), then the old chamber. The first seed whose cave passes every test is taken: never within 6 m of
  itself, 30 m of another cave, 8-9 m of The Deeps (their field), water or a town, and 3.5-4 m of rock over every ring. Torches every 11 m with
  dark stretches; only those within 40 m of the camera are lit. Dressing (`FDress`, deterministic): crates, barrels, sacks, mine carts,
  rubble, pickaxes, rope, bones, skulls and ribcages (built in code), fallen goblins (the goblin model frozen in its crouch on its side), and
  a loot chest in each room (`JeebHouseLoot` boxes `Trollmaw#0..2`). Props you can bump into have collision on the server too.
