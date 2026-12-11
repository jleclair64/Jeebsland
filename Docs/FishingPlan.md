# Fishing redo and trophy boards (2026-11-26)

The owner's request: Docs/ThursdayList.md item 9, and the Leaderboards decision (one board across all world servers; the weekly board resets Sunday midnight).

## How it plays
- **River spots** (`AFishingSpot::SpawnRiverSpots`, Pond.cpp): every 120 m along each river (`JeebWorld::Rivers()`), near alternate banks and at least 1.2 m inside the water, up to 80, skipping the bridge. Built from the fixed river data on every machine, like the pond. The pond keeps its perch, trout and golden carp; the river gives bass (any level), trout (Fishing 5) and salmon (Fishing 15).
- **Fish you can see:** three dark fish shapes (the bass item model in one murky colour, one mesh each) circle under the water at every spot, each on its own path. Players' machines only; hidden past 60 m from the camera; the server doesn't tick spots at all.
- **Bites (server):** a click casts. The server waits evenly between `FishBiteMin` (6 s) and the longest wait at your level (32 s at Fishing 1, 12 s at 99, straight between), times the pole's speed. Before, a fish came every 5 s. All in `[Fishing]` in Tuning.ini.
- **The reel:** at the bite the float is pulled under, shaking, and "A bite! Click now!" shows. The player has `FishReelWindow` (0.5 s) to click. Online the server adds the player's ping, at most 0.3 s (`FishPingAllowance`), since the bite and the click each cross the network once. Too late: "It got away!" and the cast ends. Too soon (clicking before the bite): the fish are spooked and the wait starts again, so clicking over and over doesn't work.
- **The catch:** the fish comes up out of the water to the rod tip in 0.4 s, flops hard and then weaker for 1.3 s, hangs limp, and is gone into the pack at 2.2 s. It's the pack's own fish model (ItemModels.h) grown to the fish's real length. Only the fisher's machine shows it (others see him fishing, as before).

## Sizes (JeebRecords.cpp)
Normal curve; the 0.03% upper tail is z = 3.4316.
- Trout and salmon: mean 27 in, 36 in at 0.03%: **SD = 9 / 3.4316 = 2.62 in**. Board at 36 in or more.
- Bass: mean 15 in, 21 in at 0.03%: **SD = 6 / 3.4316 = 1.75 in**. Board at 21 in or more.
- Stag antlers: mean **8 points**, board at **14 points**. A mature red deer stag usually carries 8 to 12 points; 12 is a "royal" and 14 an "imperial", the hunter's traditional trophy. Same 0.03% tail on whole points (14 or more = 13.5 or more on the curve): **SD = 5.5 / 3.4316 = 1.60**. So about 1.5% of stags are royals (12+) and 0.03% imperials. Range 2 (a young spiker) to 20.
- Fish sizes are kept to 0.1 in and clamped (trout/salmon 16 to 42, bass 8 to 25).
- **Fish in the pack keep their size (2026-11-26, agent fishsize).** A caught trout, salmon or bass is its own pack slot (never stacks) holding its length in `FInvSlot::Size`, tenths of an inch (0 = no size). Perch and golden carp have no size and stack as before; bones, meat and every other item are unchanged. The server decides everything: `AFishingSpot::YieldSizeTenths` hands the rolled length to `AResourceNode::FinishGathering`, which adds the fish with `USkillComponent::AddInvItem(Id, 1, Size)`. The size travels with the fish: pack to bank and back (`PutInto`), a drop and its pick-up (`ALootDrop`, `EInvOp::DropPack`, death sacks, gathered sacks), and the save (`UJeebSave::SlotSizes`, `BankSizes`, and `FJeebClassPack::SlotSizes` for the other classes' packs). A dropped sized fish lies at its real length (`ALootDrop::BuildItemLook`; 12 to 150 cm). The pack tooltip says "Length 27.3 in" and, for a fish at or over the board threshold (`JeebProps::IsBoardFish`: 36 in trout and salmon, 21 in bass), "Board fish"; the side-panel cell prints the length (gold for a board fish). A sized fish sells on its own by clicking it in the store's pack grid (`EInvOp::SellSlot`; the same price per fish as SELL ALL; SELL ALL still sells every fish of that kind, sized or not). There is no weight: the fishing code has none. The size is also still in the catch message and the boards.
- **A full pack:** a sized fish needs an empty slot, because it never joins a stack. Before, a catch of a kind already in the pack needed no free slot until the stack hit its limit; now every trout, salmon or bass needs a free slot (perch and carp still stack). With a full pack the catch is refused as before ("Your inventory is full"), and the cast is lost. Roughly: a 24-slot pack can hold 24 river fish. Quest hand-ins (`RemoveItems`) take plain stacks first and the smallest sized fish last.
- **Saves:** no version bump. `SlotSizes` and `BankSizes` are new `UPROPERTY` arrays (the rule in `UJeebSave`: adding one is fine, an old save simply doesn't have it). An older save's fish load as plain stacks with no size (`UJeebSave::ApplyTo` fills the size only where the array has a value, only on a trout, salmon or bass, and forces Count 1 there). Sizes are clamped to 1 to 2500 tenths on load.

## Boards across world servers
- The world servers run on one host and share `Saved/` (accounts and characters already live in `Saved/Accounts` and `Saved/Characters`, with `.online` marks that stop a double login across worlds).
- Each world server writes **only its own** file, `Saved/Boards/World_<port>.json` (single player: `World_0.json`). It holds that world's top 10 per species (any size), its board entries (at or over the threshold, the last 400) and each account's personal bests. Written whole to a `.tmp` file and moved over the old one, so a reader never sees half a file.
- To show the boards a server reads every `World_*.json` (at most every 15 s) plus its own live copy, and merges them. No two servers ever write the same file, so nothing needs a lock and every world shows the same boards (give or take 15 s).
- **All-time board:** the top 3 per species of all worlds, any size. **Weekly board:** board-size entries since the last Sunday midnight (host local time), top 3 per species. Personal best: the largest per species for the account, across all worlds.
- A catch's message adds "A new personal best!", "A trophy! It goes on the weekly board." or "The largest ... anyone has ever landed!".

## Achievements page
The Escape screen's new **RECORDS** tab (third, after QUESTS): your largest trout, salmon, bass and antlers (with the trophy size still to beat), then the all-time and this week's boards. The tab asks the server (`ServerAskRecords`, at most every 2 s per player; refreshed every 10 s while open).

## Not done / later
- Fish models (done 2026-11-26): the five fish are free Meshy community models (`Art/Fish/Sources.md`, `Tools/BuildFish.ps1`, `/Game/Fish`), used swimming, on the line, dropped and on the shop wall. The pack icons are still drawn in code (new colours).
- Other players don't see the fish on someone else's line (only the fishing pose).
- Moose antlers aren't counted (only stags).

# Casting, charge and aim, frog bait (2026-12-09, agent fishing)

The owner: "The fishing rod is swung like a sword. Can you fix this so it instead does a casting motion? Also take care to make it so the player can hold down longer to cast further, and aim where they are casting, similar to how the bow works. Please reference the game how to fish for all things fishing here. Also, I want frogs to be used as bait. Please make it so that frogs can be caught with "E" and put in inventory. I want the frogs to show up next to the fishing rod icon (on the right) on the bottom. I want a frog to last 3-5 fish before it gets used up."

## What "How to Fish" does (Dazed Games, Steam, 2026), and what we take
Found on public guides (allthings.how, nerdschalk, keengamer, dexerto; the store page and the long reviews would not load, and no source describes its float, bite cue or line):
- **Cast:** rod in hand, face open water, HOLD left click ("Pull Back Rod (Hold)"), let go to throw the line. You aim by looking. No meter or marker is described. **We take:** hold left click to pull the rod back, let go to cast, aim by looking. **We add** (the owner asked for the bow's feel): the hold sets the distance, a charge ring like the bow's, and a marker on the water where the float will land.
- **Bite and reel:** wait for a bite, then "Reel In (Hold/Spam)" until the fish is on land; no timing window. **We keep our own** 0.5 s click when the float goes under (the 2026-11-26 redo, which the owner asked for then), not a button mash.
- **After landing** the fish is a flopping physics object you club or shoot. Not taken: ours goes into the pack (sizes, boards).
- **Bait** there is a gate: each island's fish need that island's lure. **Not taken** (decision below).
- One site (gamingpromax, doubtful) says hold time plus look angle set the distance. We use hold time only, so the marker is easy to place.

## How it plays now
- **No more sword swing.** With a fishing pole in hand, left click never swings: it always casts. (The pole is out of the sword moves.)
- **Hold to cast further:** hold left click and he draws the pole back over his shoulder (the wind-up of the FishCast clip, scrubbed by the charge). The charge fills in `FishChargeTime` (1.2 s) and stays full. Distance = `FishCastMin` (3 m) to `FishCastMax` (14 m; a better pole adds `FishCastPerTier` 1 m a tier).
- **Aim like the bow:** he turns with the camera while he holds; a ring on the water shows where the float will land: gold with a fish mark when fish are near (within `FishNear`, 7 m, of a fishing spot's ripples), pale when it is water with no fish, red on dry ground. The bow's ring in the middle of the screen closes as the charge fills.
- **Let go:** the whip forward plays, the float flies in an arc to the marker with the line behind it, and lands with rings. On dry ground or in empty water it is reeled straight back with a message. Right click (or putting the pole away, rolling, being hit) cancels a wind-up.
- **Bites (server):** as before, times the nearness of the float to the ripples (`FishAimBonus`: 25% sooner dead on, nothing at the edge of `FishNear`), times the bait.
- **The reel, the catch, sizes, boards:** unchanged. The float now sits where it landed, and the catch comes up from there.
- **Everyone sees it:** the wind-up, the cast, the float and the line of every player near you (replicated `RepFish`, `RepFishFloat`).

## Frogs as bait
- **Catch:** near a frog (within `FrogReach`, 2.6 m) the prompt says "Press E to catch the frog". The server decides: you must be within reach of where that frog lives, it must be a place frogs can be (near water), not caught in the last `FrogBackAfter` (180 s), at most one catch every 0.6 s, and the pack must have room. Then a **Frog** goes into the pack (stacks to 20) and everyone near sees that frog gone until it is back.
- Frogs are drawn only on players' machines (AFrogs), so the server cannot see the frog itself. It checks the place and the pace instead. The worst a cheat can do is collect frogs faster beside water, 100 a minute at most; a frog is worth 1 ingot.
- **Use:** casting with no frog on the hook takes one Frog from the pack and hooks it ("You hook a frog"). It lasts a random 3 to 5 fish (server), one use per fish landed, then "Your frog is used up". Uses left stay on the hook between casts (not saved: logging out loses a part-used frog).
- **Decision (the owner did not say): fishing still works without bait.** With a frog on the hook, bites come sooner (`FrogBiteMul` 0.6 of the wait) and the better fish bite more (`FrogRareMul` 1.3 x the chance of salmon, trout and golden carp: at Fishing 15+ on the river about 32% salmon, 46% trout, 22% bass, from 25 / 35 / 40). Sizes are untouched, so the trophy boards' odds stay as the owner set them.
- **HUD:** a small frog chip on the right of the fishing pole's slot in the bottom bar: the frog and how many are in the pack, and little pips for the fish left on the hooked frog. Hidden when you have none.

## Server rules
- The client sends: wind-up started, cancelled, and the release with the float's point and its own charge. The server keeps its own clock from the wind-up and never grants more charge than it has seen (+0.15), recomputes the distance from the charge and the pole, takes only the direction from the client, measures from its own copy of the knight, checks water there (JeebWater + terrain, the same on every machine) and picks the spot. Bait and bites are all server.
- Animator inputs are replicated state plus each machine's own timers, as the rules in KnightAnimator.h ask.

## Animation
- The old FishCast clip turned out to be a weak cast (a baseline frame sheet showed the pole stirred low, then lifted), so a real cast no longer plays it. The trunk and pole arm play Mixamo's overhand **Throw** (already in the game for the troll's rocks, `TrollThrow`), laid over whatever the rest of him does (`FKnightAnimator::FishCastOver`, KnightAnimatorFish.cpp): the wind-up holds the clip's furthest-back frame, deeper with more charge; the release frame lands 0.12 s after he lets go, when the float leaves the pole; then FishIdle holds the pole out while he waits. Where the pole points is then set by measurement (back over the shoulder, up and out ahead at the release, a little lower while he waits): live `jeeb.Fish.BackUp`, `CastUp`, `RestUp`, `HoldUp`. A purpose-made clip would be better still: Mixamo "Fishing Cast", "Fishing Idle", "Reeling" (the main session fetches; ON Y BOT, FBX Binary, Without Skin, 30 fps).
