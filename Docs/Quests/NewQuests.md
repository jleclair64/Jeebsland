# Three new quests (2026-12-07, agent creatures)

Owner: "develop 3 new quests similar to the troll in the cave quest."

Each one is built like *The Thing in Trollmaw Cave*: a giver in a town, travel, people to talk to, something to find or gather, and a
boss fight with clear tells, decided on the server. The three are spread over the three towns and have three tones. All three bosses fight
in rooms of **The Deeps** (the cave maze inside Silver Point's mountain), each in a different room with its own look, and every quest
also sends you through open country and a second room.

| | Cold Light Under the Mountain | A Most Regrettable Experiment | The Great Goblin Grab |
|---|---|---|---|
| Tone | haunted, sad, a ghost laid to rest | a wizard's experiment gone wrong, comic | a goblin heist, slapstick |
| Giver | Tobiah Grimsby, gravedigger, **Oak Hill** (by the church) | Magister Fennick Glimmerwold, **Silver Point** (at the Academy's door) | Mother Hruna, hall-keeper, **Steele Creek** (at the Great Hall's door) |
| Needs | Attack 12, Defence 10, Mining 10 | Magic 14, Mining 10 | Archery 8, Lockpicking 6 |
| Second room | the Library (Brother Quill), the Collapsed Hall (the lantern) | the Great Cavern (Pip's camp), the Library (Pip's notebook) | the Mine (Wenzel Cobb), the Lair's hoard (the crown) |
| Boss room | the Shrine (level 4, lit) | the Crystal Grotto (level 3, dark: he is his own light) | the Lair (level 1, dark: he lit his throne room) |
| Boss | The Hollow Warden, a spirit | The Shardheart Construct, a crystal golem | Grubnik the Gilded, the Goblin King |
| Reward | 700 Defence, 300 Magic XP, 180 ingots, Gravewarden's Amulet, 2 Healing Potions, 2 quest points | 800 Magic, 200 Mining XP, 160 ingots, Shardheart Ring, 2 quest points | 500 Archery, 300 Lockpicking, 200 Attack XP, 250 ingots, Grubnik's Signet, 2 quest points |

Quest points are a new column in `Quests.csv` (`Points`). The new rewards are new rows at the end of `Accessories.csv` (no existing row moved).
The bosses' own loot (each player with a fair share of the damage gets a roll, as with Grumlok) is in `Foes.csv`.

---

## 1. Cold Light Under the Mountain (Key `HollowWarden`)

**Hook.** Oak Hill's graves are being opened from the inside. Tobiah followed the frost on the grass north, to Silver Point's mountain, and
heard a bell ring under the rock.

**Giver:** Tobiah Grimsby, Gravedigger. A stooped old man in a dark coat, by the church at the end of East Street.

| # | Step | Where |
|---|---|---|
| 1 | Talk to Brother Aldous Quill, the hermit scholar | the Library, deep in The Deeps (travel) |
| 2 | Bring Quill 3 coal for the vigil lamp | gather: the coal rocks (Mining 10) |
| 3 | Find the Warden's Lantern under the rubble | the Collapsed Hall (find) |
| 4 | Lay the Hollow Warden to rest | the Shrine (boss) |
| 5 | Tell Tobiah the graves will stay shut | Oak Hill |

**Dialogue (short).**
- Tobiah (offer): "Graves on the church hill are open of a morning. Not dug, mind. Opened. | There's frost on the grass in high summer, running north to the mountain. I followed it. I heard a bell under the rock. | There's a hermit lives down in the old caves, a Brother Quill. He reads about such things. Ask him what's walking."
- Quill: "A bell? Then it's the Warden. He kept the shrine below when the town was young, and he swore to keep watch over its dead. | When the roof came down his lantern went out. Now he calls the dead to keep the watch with him. | I'll need light to bind him. Coal, for my vigil lamp. Three lumps."
- Quill (coal): "That'll burn till morning. Now, his lantern fell in the Collapsed Hall. Find it. Carry it to the Shrine and he'll come for it. | Mind his wail, and when the floor goes cold round him, stand close. He never could bear to strike the near ones."
- Finding the lantern: "Under the rubble: an old iron lantern, cold as a gravestone. Something below is waiting for it."
- Done: Tobiah: "Quiet as a church last night. Quieter. | Here: the town's thanks, and something I dug up that I think wants you to have it."

**Boss: The Hollow Warden** (1000 health, +450 per extra player). A robed spirit with a lantern, floating 0.4 m up, pale and see-through.
Readable patterns (all tells pale cyan on the floor):
- **Grave Lances:** a pale ring under every fighter and a few spots more, filling in over 1.5 s; then spears of light drop into them.
  Step out of your ring.
- **Wail:** he faces his target and rises; a cone in front of him fills over 1.2 s; then a scream that hurts and throws everyone in it back.
  Get beside or behind him.
- **The Toll:** his lantern flares; a wide ring round him (3.5 to 12 m) fills over 1.8 s while the floor at his feet stays dark; then it
  tolls. **Get close to him** (the opposite of Grumlok's shockwave, which you jump).
- **Phase 2 (half health), "the Hollowing":** he fades out; a cold mist circle gathers behind his target for 1 s; he reappears there and
  wails at once (a shorter tell). Lances come in larger numbers.

## 2. A Most Regrettable Experiment (Key `Shardheart`)

**Hook.** Fennick's apprentice, Pip, "borrowed" the Academy's prism heart to build a helper out of cave crystals. The helper is now
twelve feet tall and eating the Crystal Grotto.

**Giver:** Magister Fennick Glimmerwold, master of the Academy. A wizard in deep blue, at the Academy's door in Silver Point.

| # | Step | Where |
|---|---|---|
| 1 | Find Pip, hiding in the Deeps | the Great Cavern, by the old camp (travel, talk) |
| 2 | Bring Pip 4 iron ore for a damping spike | gather: the iron rocks (Mining 10) |
| 3 | Fetch Pip's notebook | the Library (find) |
| 4 | Shatter the Shardheart Construct | the Crystal Grotto (boss) |
| 5 | Tell Fennick | Silver Point |

**Dialogue.**
- Fennick (offer): "Ah. You. You look sturdy, and not at all like an apprentice. | My apprentice, Pip, has taken the Academy's prism heart into the Deeps to build, and I quote, 'a little helper'. | The mountain has been humming for three days. Find him, please, before the humming becomes a crunching."
- Pip: "Oh thank the stars, a grown-up! It isn't little any more. It ate my lamp. And my lunch. And very nearly me. | It went for the Crystal Grotto. It's feeding. | Iron drinks magic. Bring me four lumps of iron ore and I'll make a spike that keeps its heart from mending."
- Pip (ore): "Lovely, lovely. Spike's done. | One more thing: my notebook. I dropped it in the Library running away. It says how to stop it. I think. I wrote it very fast."
- Finding the notebook: "Pip's notebook, scorched at the edges. The last page: 'WHEN HEART GOES RED IT IS COOLING. HIT IT THEN. ALSO RUN FROM THE PURPLE LINE.'"
- Done: Fennick: "Shattered? And the heart? Cracked, but whole. Splendid. Pip will be scrubbing cauldrons until he is forty. | Take this. And please do not tell the Archmage."

**Boss: The Shardheart Construct** (1100 health, +500 per extra player). A floating golem of cave crystals round a glowing heart, crystals
for shoulders, arms and a crown, slowly turning. Tells in prism pink and crystal blue:
- **Prism Beam:** a thin line on the floor runs from him to his target and widens over 1.3 s (it stops following at 70%); then a beam fires
  down it. Step off the line.
- **Shard Eruption:** glowing patches under every fighter and a few more fill over 1.4 s; then crystal spikes burst up and knock you down.
- **Shatter Pulse:** his arms pull in and the shards close round the heart (1.6 s) while a circle 6.5 m round him fills; then everything
  bursts outward. Get away.
- **Venting (the weak spot):** after every Shatter Pulse his heart glows red and he sinks for 3.5 s: he takes double damage.
- **Phase 2 (half health):** the shards spin faster, the beam fires in a fan of three, eruptions add two patches, and he vents after beams too.

## 3. The Great Goblin Grab (Key `GoblinGrab`)

**Hook.** During the feast, goblins stole the Tusk Crown out of Steele Creek's Great Hall from under the chieftain's nose. The goblin
pickpockets round town know where it went.

**Giver:** Mother Hruna, Hall-Keeper of the Great Hall. An old troll shaman.

| # | Step | Where |
|---|---|---|
| 1 | Catch 3 goblin pickpockets round Steele Creek | open country round town (fight) |
| 2 | Talk to Wenzel Cobb, an old miner the goblins kept as a digger | the Mine in the Deeps, by the foot of Silver Point's mountain (travel) |
| 3 | Beat Grubnik the Gilded, the Goblin King | the Lair (boss) |
| 4 | Take back the Tusk Crown from his hoard | the Lair's hoard (find) |
| 5 | Give the crown back to Mother Hruna | Steele Creek |

**Dialogue.**
- Hruna (offer): "Hrm. Small one. You have quick hands? Good. | At the feast, goblins took the Tusk Crown. From the Hall. From the chief's own head, while he sang. | The little thieves who lurk round town know where it went. Catch three. Shake them. Follow."
- On the third goblin: "The goblin drops a greasy scrap of map: a cave mouth at the foot of Silver Point's mountain, and a crude drawing of a mine cart."
- Wenzel: "You're not a goblin! Good. They had me digging for a month. | Their king's Grubnik. Calls himself 'the Gilded'. Wears a soup pot. | He throws bombs, so watch where the floor glows. And if he goes up in smoke, turn round. He likes your back best. | His throne room's the old Lair. Go easy. Or don't."
- Finding the crown: "On top of a heap of stolen spoons, buckles and one boot: the Tusk Crown, two great yellowed tusks bound in bronze."
- Done: Hruna: "The crown. Hrm. Hrm! The chief will cry. He will say it is the smoke. | You are friend of Steele Creek now. Take. Goblin gold spends same as ours."

**Boss: Grubnik the Gilded, the Goblin King** (950 health, +420 per extra player). Silver Point's goblin body at 1.8x, a soup pot for a
crown, a goblin club. He walks and dashes (clip rate matched to his speed; foot slide measured). Tells in amber and red:
- **Bomb Toss:** amber circles appear where his bombs will land, each with a fuse ring that shrinks for 1.6 s; the bombs arc from his hand
  and burst. Phase 2 throws five.
- **Smoke and Stab:** he slams a smoke bomb at his feet and vanishes; a red mark glows behind his target for 0.9 s; he pops out there and
  stabs everything in front of him. Turn and step away (or raise your shield).
- **Tantrum:** he crouches with a circle round him (0.9 s), then spins his club. Back off.
- **Greedy Gulp (once, under 40%):** he backs off and drinks a big potion over 2.2 s. Hit him for 4% of his health during it and he
  chokes (stunned 2.5 s); otherwise he heals 12%.

---

## How it is built

- **One boss class for all three**, `AQuestBoss` (`Source/Jeebsland/QuestBoss.h/.cpp`), like `ATrollBoss`: one replicated actor per boss
  spawned by the server in its room (spawned from `AQuestPeople`, server only), the mind on the server, players' machines drawing the body,
  the tells and the effects from replicated state alone (state, move, the time it began, its wind-up, its spots). Damage, credit (by
  account, a fair share of the damage, as Grumlok), loot (Foes.csv rows `HollowWarden`, `ShardheartConstruct`, `GoblinKing`) and the
  quest's kill step all happen on the server. Health scales for extra players when the fight starts. Only someone standing in the room
  can hurt him; nobody in the room for a while: he heals and goes home; beaten: back after `QBossRespawnSeconds`.
- **Floor for the tells:** the Deeps' rock field (`JeebDeep::Field`), which every machine has; clients have no collision there.
- **Numbers:** `Content/Data/Tuning.ini [QuestBosses]`.
- **The HUD's boss bar** (`KnightHUDBoss.cpp`) shows whichever boss is awake in the room you stand in, with phase notches and call-outs.
- **Quest data, new parts** (`QuestData.*`, `QuestPeople.*`):
  - `Points` column (quest points) in Quests.csv; `RewardText` names them.
  - People and places in any town or room: Anchor `silver:<plot>` (Silver Point, in front of that building's door), `steele:<plot>`
    (Steele Creek), `deep:<Room>:<kind>` (a CaveSpots.csv spot in The Deeps). Facing `door`.
  - Step type `find`: walk up to the thing at a spot (`deep:<Room>:<kind>`, 3 m, measured in 3D so the mountain's surface above does
    not count); the thing is drawn there on every machine (QuestsSteps.csv `Prop`). Visit and find places check height in The Deeps.
  - Marks `deep:<Room>:<kind>`, `silver`, `steele`.
  - Kill target `Goblin` (Steele Creek's pickpockets; one line in `AGoblin::Die`).
- **People in caves** stand on the cave floor (`ANpc::SetFloorZ`, a small addition to Npc.h/.cpp).

## Art

- No new body models: the Warden is Silver Point's wizard body under a new see-through spirit material (`M_QuestGhost`, built by
  `Tools/build_quest_fx.py`; it writes motion vectors so it does not smear); the Construct is built from crystals in code with the caves'
  crystal material; Grubnik is the goblin body scaled up, with Oak Hill's small pot for a crown and the goblin club.
- Props: the Warden's lantern is the town's oil lantern; Pip's notebook the open book; the Tusk Crown is one Meshy model (picture, then
  image-to-3D), the only credits spent.
