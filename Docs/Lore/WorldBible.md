# Jeebsland: the World Bible

The single source of truth for every quest, person, place, item, sign and book. Read it before writing any line a player will see, and add to
the changelog at the bottom when you add anything. Started 2026-12-08 (agent `lore`, owner: "tie some of it all together with world building
like some hints at a history of the world and the different factions ... make a log so it's consistent and you remember it all").

Sections marked **SECRET** are the true answers. Players never read them outright; they find them piece by piece through quests, talk and the
Lore tab. Never put a SECRET line straight into the game: hint, and let the player put it together.

What already existed and is canon (never contradict): every line in `Content/Data/*.csv`, the storytellers' fragments in
`Source/Jeebsland/Lore.h` (the Lore tab), the Steele Creek greetings in `SteeleCreekTown.cpp`, and the towns as built. This bible was
written to fit all of them. Where two old lines disagreed, the fix is written down under "Canon fixes" (end of section 9).

---

## 1. The pitch

**Jeebsland** is a land held in a golden autumn that never ends. The leaves turn and fall and turn again; the pumpkins glow; nobody living has
seen a spring. It is warm, cosy and a little whimsical: polite floating candles, a broom-maker with opinions, trolls who cry at feasts and
blame the smoke, goblins who bank your gold and goblins who pick your pocket. Under it runs a real mystery. The autumn was a favour, a favour
has a bill, and something under the hills is starting to ask who has been paying it.

Tone: warm first, funny second, eerie third. Ghosts are sad rather than scary, villains smile rather than snarl, monsters are mostly asleep.
No gore, no despair. When something sad happens in a story, someone kind is close by.

**Themes**

1. **Debts and bargains.** The autumn is borrowed. Everything owed is remembered: by ledgers, by stones, by the things that sleep.
   Goblins count it, the Gilded Court stole it, and Lord Jeebs quietly pays it.
2. **Keep a light on.** Lanterns, candles, torches, the Lantern Moon, Glimmer. Light is how the old world kept the dark asleep, and how the
   towns still say "we are here". Half the Deeps are lit, half are yours to light.
3. **Neighbours who were enemies.** Knights drove the trolls out of the hills; wizards looked the other way while the Court took its tithe;
   goblins counted the sacks. Now they live along the same roads, borrow each other's wells and argue about candles. Every quest is a chance
   to make a neighbour.
4. **Old things under new things.** Towns are built on older towns, roads on older roads, banks on older vaults. Dig anywhere and something
   older looks back.

---

## 2. The calendar

Years are counted in **Harvests** from the day the Favour was granted (written "H 412", spoken "the four hundred and twelfth Harvest").
Before the Favour, folk counted **winters**, written "BF" (Before the Fall), and nobody agrees how many there were.

**Now is H 412.**

The months still carry the names of the old seasons, kept from before the Fall, even though the season never changes. That is why folk say
"high summer" and "since spring" while the leaves stay gold (Tobiah, Edda). Children are taught the months as a rhyme:

> Thaw, Seedtide, Spring and Blossom; Midsummer, High Summer, Haysel, Harvest; Leaffall, Mist, Frost and Longnight.

Harvest is the first month of the year. A "harvest" is also just a year: "seventy harvests old". The day itself is short and quick (the moon
"goes from full to fingernail in a quarter of an hour", Lore.h); nobody in Jeebsland finds this odd.

---

## 3. Timeline

| When | Age | What happened |
|---|---|---|
| Before memory | **The Sleepers** | Three great old powers are part of the land: **the Ember** under the Copper Hills, **the Coil** that bores through rock and runs as rivers, and **the Hollow**, a hunger for light. The Coil's burrowing makes the winding tunnels inside the Hill (today's Deeps). The Ember's claws mark the deepest rock. |
| BF ~2000 to ~600 | **The Lamp Age** | **The Ringfolk** sing the three to sleep with the **Lullaby** and keep them sleeping with light: round lamp-towers in a ring round the Copper Hills, standing-stone rings, the lightwells (the crystal grottos), the Library and the Shrine carved into the Coil's old tunnels, a Lantern at the **Door** where the Hollow sleeps, and (folk say) the Lantern Moon itself. |
| same | **The first trolls** | The trolls live in the Copper Hills beside the Ember, whom they call **Grandmother Cinder**. The Ringfolk teach them the Lullaby; the trolls sing it to the hills and work her warm ore. Trollmaw Cave is their first hall. |
| BF ~600 | **The Fading** | The Ringfolk grow few and faint and "go into their lights". The Lullaby falters. The Sleepers turn over in their sleep. |
| BF ~600 to H 0 | **The Long Winter** | Cold pours down from the north. Snow "to a troll's knee". The trolls shelter in the caves. Few people live in the valley. |
| H 1 | **The Favour** | A traveller from beyond the sea lands at the fjord where Anchorage is now, carrying a clock that keeps strange hours. On the hill above the river he asks the three Sleepers, very politely, for a favour, and they grant it: the winter draws back to the far north and autumn comes and stays. **The Long Fall** begins. He is the first Jeeb, "the Polite Man", and the land is named for him. The bill: **every generation, three coins**: grain, metal and light. |
| H 1 to ~140 | **House Jeeb** | Harvest villages along the river. The great houses keep the tithe and pay it at three places: grain to the pond, metal to the hills, light at the Door. **King Jeeb the Third** (H ~70) may have been a pig; the pigs agree and say no more. |
| H 112 | **Silver Point founded** | Star-watchers climb the Hill for its clear nights and find the caves below brighter than the sky. The floating candles come to their square and never leave. The Academy is built. Its first Archmage takes a glowing heart out of the crystal grotto: the **prism heart**. |
| H ~140 | **The Gilded Court** | The great houses put on smiling gold masks, "so the Sleepers would not know whose face owes". The tithe slowly becomes a tax: eleven sacks of every twelve. **The Collectors** ride each harvest; goblin clerks count the sacks; the **Tithe Road** runs from Castle Hill north to the Hill's foot, where the sacks go in. The Court pays the Sleepers a little and keeps the rest in vaults. |
| H ~150 | **The Hill-Taking** | The Court wants the Copper Hills' warm ore. Its knights drive the trolls out. The trolls go south-west, find iron in a creek, learn steel, and found **Steele Creek**. One stubborn line stays in Trollmaw. The wizards refuse the Court their spells for it; the trolls remember that too. |
| H ~160 | **The Great Hall** | Steele Creek's Great Hall is raised (Ulgra Tuskbraid's grandmother's grandmother carried its stones). The first chief's mammoth tusks become the **Tusk Crown**. |
| H ~165 | **Oak Hill founded** | Families who will not live under the Court's masks cross the river and settle round a great oak. House Jeeb's old keep, **Oakhold**, stands on the knoll north of town (today's castle ruins). Oak Hill's dead are blessed at the Shrine under the Hill by its first **Warden**, a knight of the new **Order of the Lantern**, sworn to keep lights at the doors of the dark. |
| H ~190 | **The First Shaking** | The Hill shudders. The Shrine's hall caves in (the Collapsed Hall), the Warden's lantern goes out, and the dark gets into him. He becomes the **Hollow Warden** and sleeps. |
| H ~300 | **The copper years** | "Three hundred years of picks" in the Copper Hills. Oak Hill grows; the church is built beside a yew that was already old. |
| H 355 | **The Hollow Night** | The Court orders **Sir Morrow** of the Lantern to take the Ringfolk's Lantern from the Door, to sell its everlasting flame. He refuses. They take it themselves. For nine nights there is no moon; bats come down "like soot"; the Hollow walks. On the tenth morning every gold mask lies in the road, empty and smiling. Sir Morrow is gone. The Court is gone. |
| H 356 | **The Counting-House** | The Court's goblin clerks are the only ones who know the vaults' stairs. They keep them, turn them into honest banks, and swear the **Ledger Oath**. Every bank in the land is joined below (this is why your bank is the same in every town). |
| H 356 to ~405 | **The Bridge Quarrel** | **Blackrock**, the walled town under Castle Hill, claims the Court's rights; Oak Hill refuses. Forts go up by the bridge and a watchtower faces west. Skirmishes on the bridge, never a true war. |
| H 371 | **The Ember Year** | Nobody has paid the metal coin since the Court fell. Grandmother Cinder half wakes: forty days of forge-red sky, roofs burn, wells boil. The trolls of Steele Creek dig wells for the roadside folk. "Somebody paid something to make it stop." (SECRET: young Jeebs, with Grant the Giant, went into the Copper Hills and paid her from the Court's hoard.) |
| H ~385 | **Jeebs the Leader** | Jeebs of House Jeeb is acclaimed Leader of Jeebsland. He never wore a mask. He blesses every harvest. Oak Hill is run for him by a Steward. |
| H ~400 | Newcomers | Tokugawa Tash comes from beyond the sea "chasing something older" and stays. Wizards begin to build down the Silver Road. |
| H 409 to 411 | **The Emptying** | A buyer nobody sees (the **Smiling Buyer**) buys Blackrock's market, its mill and its smith: Brindle the trader, Hobb Ironhand and Quillon Pell the banker all leave for "better coin". Blackrock's walls are pulled down and its folk scatter to the far towns. Only seven storytellers stay by the old pond. |
| H 412 (now) | **Signs** | Every cart of coal on the river is bought up; flour is dear. Frost runs over Oak Hill's graves. Red Hal's band digs under an old tower. Pip builds a "little helper". Goblins steal the Tusk Crown at the feast. The last human bank counters go to the Counting-House. The stone circles stir at noon and give gifts, and each time they wake a little dimmer. |

---

## 4. Factions

### 4.1 Oak Hill and the knights (the Oak and the Lantern)

Oak Hill is the land's friendliest town: poor, proud and kind. It answers to **Lord Jeebs**, who is almost never there; **Marta Fernside**
keeps it as his Steward. Its knights are two things at once: the **Oak Watch** (Captain Corin, two more, and a dog who sleeps) and the memory
of the **Order of the Lantern**, the old knightly order that kept lights at the doors of the dark. The Order was broken by the Hollow Night;
its last knights are old men on the Silver Road (Sir Aldric Fenwold) and stories (Koehler the Great, Sir Morrow, Max the Warrior).

- **Want:** to be left in peace, enough firewood, a fair price for flour; for the young, to be knights "nice ones" (Wil).
- **Fear:** the rich buyer emptying their town the way he emptied Blackrock; the dark, though they would not say it.
- **Symbol and colours:** an oak leaf over a small lantern, on a kite shield. Oak green and warm lantern gold; the Watch wears river blue.
- **How they talk:** plain, warm, a little dry. "Love", "friend", "dear". Short sentences, a joke at their own expense.
- **Notable people:** Marta Fernside (Steward), Captain Corin, Pell the smith's lad, Nan Bramble, Wil Thatch and his Gran, Hazel Fernwick,
  Bram Holloway, Edda Marsh, Tobiah Grimsby, Mother Agnes (church), Old Tam Hollis; Dorran Ashby (smith); Sir Aldric Fenwold (retired, Silver
  Road). In story: Koehler the Great, Max the Warrior, Sir Morrow.
- **The church:** the **Brothers of the Wick** keep a candle lit day and night "so the dark always knows where we are" (Brother Ansel,
  Lore.h). It is a folk memory of the Ringfolk's lamps. Brother Aldous Quill is one of them (see 4.2 notes).

### 4.2 The wizards of Silver Point

A town of crooked towers on the summit of the Hill, founded H 112 by star-watchers. Clever, comfortable, a little smug, and very fond of
committees ("We mostly argue about candles"). The **Academy** (Archmage Elowen Starling; Magister Fennick Glimmerwold) is the heart of it; the
**Town Hall** with its clock is the Mayor's (Oswin Fairweather).

- **Want:** knowledge, quiet, a tidy explanation for everything, and nobody touching the floating books.
- **Fear:** being blamed. In the Court's days they knew the sacks went into their own mountain and never asked where. Some of the old ones
  are ashamed of it; none will say so.
- **Symbol and colours:** a silver star over a peak. Deep blue and silver; candle white.
- **How they talk:** wordy, precise, gently funny; titles (Magister, Archmage); jokes about paperwork and apprentices.
- **Notable people:** Archmage Elowen Starling, Magister Fennick Glimmerwold, Mayor Oswin Fairweather, Pip Larkspur (apprentice) and his
  sister Tansy, Madame Orla Vey (seer), Gilda Merriwick (inn), Torvald Emberhand (smith), Hesper Nightshade (apothecary), Alder Wyncroft
  (wands), Quillon Ashgrove (brooms), Old Fennick Moonbarrow (the Magister was named after him), Bartholomew Pennyroyal (council, 200 years
  old, remembers the Hollow Night), Ambrose Quill (brother of Brother Aldous Quill).
- **Notes:** the floating candles light themselves at dusk. The Town Hall clock keeps hours that never match the sun (mystery 6).
  **Brother Aldous Quill** was, before he took the Wick's vows, **Sir Aldous**, Blackrock's gate knight (the Lore tab's "Sir Aldous, Gate
  Knight"). He left the gate when Blackrock emptied and went under the Hill to read.

### 4.3 The trolls of Steele Creek

Big, blunt and fair. Driven out of the Copper Hills by the Court's knights (the Hill-Taking, H ~150), they built Steele Creek in the
south-west forest, learned steel, and never let their forge go out. They honour their ancestors at the **Cairn** and settle quarrels in the
**Pit**, with fists, clubs, and no crying after.

- **Want:** honest fights, a hot forge, the Tusk Crown on the chief's head, the ancestors remembered; one day, to sing in the warm hills again.
- **Fear:** being driven out again; forgetting the songs.
- **Symbol and colours:** two crossed tusks. Deep red leather and bone cream, with forge orange.
- **How they talk:** short, no articles, "Hrm", "small one", "little-folk". Runts talk about themselves by name and in a hurry.
- **Knights:** a knight in plate is a soldier, and soldiers took the hills; the guards turn knights away and the traders will not serve them.
  A knight who has hung up his sword is a neighbour (Sir Dunmore keeps the trading post, Sir Kell, Dame Rhosyn and Sir Oswin walk the lanes:
  the **Ridge Knights**, who swore the Creek Oath and wear no order's colours). Wizards are welcome: they refused the Court their spells.
- **Notable people:** Chieftain Gorrumak Ironhide, Mother Hruna (hall-keeper), Mother Vruska (brewer), Old Mossjaw (Keeper of Bones), Elder
  Hruuga, Grakka Steelhand (the war-forge), Krogg Bonesaw, Hasha Hidewright, Durgo Mugsplitter, Skarra the Pitmaster, Vrell the Watcher,
  Grenna Oreheart; the runts Snig, Pokk, Twitch, Nibb, Grot, Wizzle. Down the Steele Road: Grumm, Ogga Mossback, Old Mother Vrask.
- **Grumlok** (the cave troll, quest CaveTroll) was the last of the line that stayed in Trollmaw "to keep Grandmother company". Steele Creek
  does not speak his name and does not claim his sheep-stealing, but Old Mossjaw keeps a stone for him on the Cairn, set apart.
- **Birch Grove** (south, not built yet): the trolls' other, older stronghold behind a wall of birch logs (Roadmap: walled, besieged, in PvP 2).

### 4.4 The goblins: the Counting-House and the Grabbers

Goblins were the Court's clerks: they counted the sacks. When the Court vanished, they kept its vaults and became the **Counting-House**,
honest bankers sworn to the **Ledger Oath** ("what is put down is given back"). Every bank counter in the land is now theirs. Below the
banks, the vaults join up: the **Undervault**, which no one has seen the bottom of.

Not every goblin took the oath. The **Grabbers** live loose: scamps in Silver Point's square, pickpockets round Steele Creek, and a whole
gang in the Deeps under **Grubnik the Gilded**, who calls himself their king.

- **Want:** shiny things; to be counted (bankers); to be someone (Grabbers).
- **Fear:** owls (a little), troll guards (a lot), the bottom of the Undervault (most of all; nobody says why).
- **Symbol and colours:** a gold coin with a bite out of it. Brass gold and bottle green.
- **How they talk:** bankers fussy and pleased with themselves ("Nothing important has ever gone missing"); Grabbers in third person,
  giggling ("Snik not take anything!").
- **Names:** the eldest of every brood is called **Grubnik**, so there are a great many Grubniks. **Grubnik Coinclutch** (Oak Hill's banker)
  and **Grubnik the Gilded** are twins and do not speak.
- **Notable people:** Grubnik Coinclutch and Snickle Pennypinch (Oak Hill), Gribble Coinwhistle (Silver Point), Grumblesnout Vault-Keeper
  (Steele Creek); Grabbers Snik, Grubble, Nettle, Skwee, Mogwort, Fizzik, Blort (Silver Point); Grubnik the Gilded (the Deeps); Nackle and his diggers Skrabb, Pebbik, Chizzle, Nibbort, Kribble, Sporkle, Grizik, Dunkle (the Delve's Warren).

### 4.5 Red Hal's band (the bandits)

Cutpurses and bruisers in dark hoods and red tunics, camped at Thornback, Fernhollow and Ashgrove, with **Red Hal** at Red Hal's Hold, an old
Ringfolk tower. They rob carts (Nan's flour) and dig under the tower by night.

- **Want:** coin without work. Red Hal wants more: he has been promised a "share of what is owed".
- **Fear:** the Watch with a good reason to march; Red Hal.
- **Symbol and colours:** a red hood. Red and soot black.
- **How they talk:** swagger, slang, "friend" said like a threat.
- **Notable:** Red Hal's gold breastplate was a gift, not stolen (SECRET: from the Smiling Buyer, with a smiling face on the inside of the
  collar); the kite shield he "took off a castle knight" belonged to one of the last Ridge Knights.

### 4.6 The Gilt Company and the Smiling Buyer (the hidden villain)

Someone is buying Jeebsland: Blackrock's market, its mill and smiths, every cart of coal on the river, and Hobb Ironhand's hammer. They pay
in old Court gold and send polite letters tied with gold ribbon, signed with a drawn smile. Nobody has seen a face.

- **Want:** to collect "what is owed", and keep it.
- **Money:** pays in House Jeeb's oldest gold coins, struck before ingots, each with a coiled serpent on it (the first Jeeb's sign of the Favour; Lore.h, The Coin in the Crumbs). Nobody else has had such coins in a hundred years.
- **Fear:** being seen; the Hollow.
- **Symbol and colours:** a smiling gold mask. Gold and cream; letters sealed in pale gold wax.
- **How they talk:** courteous, flattering, contractual. "With the warmest regards." "It is only fair."
- **SECRET:** the Company is **Lady Aurelie Aurick**, last heir of House Aurick, once the greatest of the Court's masked houses. She was a
  child on the Hollow Night; her mother's mask lay in the road. She has found the Court's ledgers (every page "Owed") and means to restore the
  tithe, for herself. She has Hobb casting ingots with **no mark** ("unowed gold", which pays no Sleeper), Red Hal digging for the Court's
  old tithe-vault, and she sends Grubnik the Gilded's gang presents. Her counting-house is in Palmer Square. She is not cruel; she truly
  believes the land owes her family. That makes her worse.
- **The tollmen (2026-12-09, Outposts.cpp; Foes.csv `Tollman`, `TollCaptain`).** Her hired swords in the lawless lands: sellswords in cream
  surcoats and pale gold helms who hold the old Quarrel-years forts and watchtowers and take a "toll" from anyone passing, at sword's point.
  They are paid in old serpent coins by letter and have never seen who hires them; ask one and he says "the buyer". They are NOT Collectors and
  nobody calls them that (do-not-contradict 3: nobody has seen a Collector since the Hollow Night); the Company only borrows the Court's
  colours. Their hoard chests are the tolls taken so far. How they talk: bored, businesslike. "Toll's whatever you're carrying."

### 4.7 The Ringfolk (vanished)

The people of the Lamp Age, who built in rings: round towers with one small window, standing-stone circles, ringed carvings in the Shrine
and Library, the lightwells. No names of theirs survive, only a few words in place names (see the naming guide). They did not die out.
SECRET: they **went into their lights**. The polite floating candles over Silver Point and the old square are the last of them, small and
kind, still keeping watch. The stone circles are their old pay-houses, and the crystals are their stored light.

### 4.8 The Sleepers (not a faction, but they want things)

| | The Ember | The Coil | The Hollow |
|---|---|---|---|
| Old songs | "one that burns" | "one that coils" | "one that waits behind a door" |
| Folk names | "her", Grandmother Cinder (trolls), the warm wind | the Knot, the Patient One | the Dark, what the moon hides from |
| Where | asleep under the Copper Hills (the hills near Oak Hill, Trollmaw) | under the old square's pond, its body the river; its old burrows are the Deeps | behind the Door in the old graveyard; an older door under the Shrine in the Deeps |
| Its coin | metal (ingots) | grain (sacks) | light (lamps, candles) |
| Signs | warm ore, claw marks, warm wind, the Ember Year, the ground shaking | the pond deeper than the hill is tall, golden carp (its shed scales), the fountain that runs uphill | frost in summer, empty helms, masks with nobody in them, a rider with no shadow |

None of them is evil. They are very old, very large and very sleepy, and they were promised something.

### 4.9 Relations

| | Oak Hill | Silver Point | Steele Creek | Counting-House | Grabbers | Red Hal | Gilt Company |
|---|---|---|---|---|---|---|---|
| **Oak Hill** | | friendly, a bit in awe | wary but warming (the road folk are friends) | trusted | a nuisance | enemies | do not know it exists |
| **Silver Point** | fond, a bit superior | | friendly (old debt of honour) | trusted | a nuisance they feed | beneath notice | uneasy (gold letters to the Mayor go unanswered) |
| **Steele Creek** | cold to their knights, warm to their farmers | friends | | tolerated ("honest goblins, the ones with ledgers") | hated (the crown) | enemies | unknown |
| **Counting-House** | good customers | good customers | good customers | | embarrassing cousins | refuses his gold | refuses her gold (Ledger Oath) and is afraid of her |
| **Grabbers** | pockets | pockets and pie | pockets, then running | "boring cousins" | | rivals | take her presents |
| **Red Hal** | prey | too far | too big | no account | rivals | | paid by her |
| **Gilt Company** | a market to buy | a vote to buy | in the way of the hills | wants the Undervault | useful | useful | |

---

## 5. Places

**Oak Hill.** Market town east of the river round a great oak (plaza). Founded H ~165 by families leaving the Court's shadow. West Street,
East Street to the church; the **church** and its yew older than the church; the **graveyard** (Tobiah); the **castle ruins** on the knoll
are **Oakhold**, House Jeeb's first keep; the **two forts** by the bridge and the **watchtower** facing west were built in the Bridge Quarrel
and now watch an empty meadow; the boxing ring and training ground; the stable (Bram) and meadow of wild horses.

**The old square ("over the river").** West of the river. Once the heart of everything: **Castle Hill** (the castle on its moated island) was
the Gilded Court's seat; **Blackrock** was the walled town under it. Its walls came down in the Emptying (H 410) and its site is open
meadow (a new town may rise there; owner's call). Left: huts, a cottage, the **pond** (the Coil; golden carp), the **pig pen** (the sparring
knight; King Jeeb the Third's descendants hold meetings at midnight), the **graveyard with the Door**, and seven storytellers. The Tithe Road
lies under its streets.

**Silver Point** and **the Hill.** The mountain north of Oak Hill that old folk still call **the Hill** (Tithe Hill in the Court's day). The
wizard town on its 175 m summit was founded H 112. Fog and snow take turns up there: above the treeline the Long Winter never quite left.
The Academy, Town Hall and its clock, the tavern whose fire never goes out, the floating candles. A spring falls from a cleft on its east
side in strands to a pool.

**The Deeps.** The maze inside the Hill. Its winding tunnels and spiral ramps are the **Coil's old burrows** (the spirals are where it
turned). The Ringfolk carved rooms into them: the **Library**, the **Shrine** (and the old door beneath it), the **crystal grottos** (green
and pink lightwells). Later came the Court's **Mine** at the Hill's foot, where the Tithe Road ended and the sacks went in, the **Great
Cavern**'s old camps, the **Collapsed Hall** (the First Shaking), the **Mushroom grotto** and the **Lake** (the Coil's water, joined to the
river). The **Lair** holds the bones of something that came down from the hills long ago; Grubnik the Gilded has made it his throne room.
Half the passages are torch-lit by the Brothers of the Wick and by miners; the other half have been dark since the Ringfolk faded.

**Steele Creek.** Troll town in the south-west forest, founded after the Hill-Taking (H ~150). Great Hall (H ~160), the war-forge (lit from
a coal carried out of the warm hills; never gone out), Bone Carver, Tanner, Brew Hut, Grog Hall, the Pit in the middle, the Ancestor Cairn,
the watchtower, the Vault (the Counting-House), the quarry up the mine track, the river landing, four bone gates in the palisade.

**The Silver Road** and **the Steele Road.** Roadside houses where knights and wizards (Silver Road) and Oak Hill farmers and trolls (Steele
Road) live side by side. The Steele Road friendship dates from the Ember Year, when the trolls dug wells for the farmers.

**Trollmaw Cave.** In the Copper Hills near Oak Hill: the trolls' first hall, left after the Hill-Taking, home of Grumlok until the player's
visit. Deep inside the rock is warm.

**The Delve.** The trolls' mine under Steele Creek (2026-12-11). They followed the creek's iron down from H ~150: the two upper levels are their worked galleries (timber sets, rails, carts, wall torches), entered by the **Mine Head** (a timbered portal in a rock mound by the mine track, outside the palisade) and the **Old Adit** further out. The two lower levels are older than the trolls: water-worn burrows (the Coil's, mystery 1), with a dry **Underground River** channel, the Grabbers' **Warren** (green goblin lanterns), a silver grotto, the **Old Hearth** (the exiles' first forge, H ~152: soot, hide-paint pictures of trolls at a fire and a great warm shape asleep beneath; its hearthstone stayed warm) and **Grindmaw's Den** at the bottom. People: Bruga Seamsplitter (Mine-Boss, at the Mine Head), Dorga Pickfist (shift-boss, the camp), Tibbs Notchtally (Counting-House tally-clerk at the Ore Hall); troll miners and tally goblins work there peacefully. The Warren is held by **Nackle's Grabber diggers** (Nackle and his gang Skrabb, Pebbik, Chizzle, Nibbort, Kribble, Sporkle, Grizik, Dunkle): they dig ore out of the warren's walls and take troll carts, shout at anyone who comes near, throw rocks or bolt into the side passages; no troll miner goes in.

**The Copper Hills.** The hills round Oak Hill where tin and iron are mined. Grandmother Cinder sleeps under them. The forest ruins stand in a
loose ring round them.

**The forest ruins ("Stones in the Wood").** Round stone towers with one small window, older than Oak Hill and older than the castle: the
Ringfolk's **lamp-towers**. Each once kept a light in its window, and together they made a ring of light round the Copper Hills. One is
**Red Hal's Hold**.

**The stone circles.** **The Grey Ring** on the Hollow Heath (the moor in the middle of the land; the heath grass is grey there, and the old
folk say the moon was last seen over it before the Hollow Night) and **the Frostmere Stones** in the Frozen North, frost-touched among
pines. Ringfolk pay-houses: where the tithe was once laid down. Now they stir at dawn, wake at noon and give a gift to the first hand. SECRET:
they are giving back what they hold, because no one pays in; each waking leaves them a little dimmer.

**The bandit camps.** Thornback (north), Fernhollow (south), Ashgrove (east) and Red Hal's Hold (a ruin, north-east).

**The Frozen North** (PvP). Where the Long Winter was pushed back to. Snow, pines, the Frostmere Stones.

**The Southern Wilds** (PvP). Forest and desert in the middle south; Birch Grove inside it.

**The outposts** (PvP lands; Outposts.csv). Round stone watchtowers and log forts thrown up in the Bridge Quarrel years (H 356 to ~405), when
Oak Hill and Blackrock each watched the far roads for the other's riders; emptied at the Emptying and now held by the Gilt Company's
**tollmen** (4.6). In the Southern Wilds: **Tollgate Fort**, **Ledger Fort**, **Quarrel Watch**, **Tallyman's Watch**, **Southwatch**. In the Frozen
North: **Fort Cold Reckoning**, **Frostwatch**, **Rimewatch**. The towers are the same build as Oak Hill's own watchtower, which can now be
climbed too (a spiral stair to its balcony).

**Anchorage** (not built yet; a site with one house). The fjord at the end of the river's east branch, where the first Jeeb landed in H 1.
Salt, boats, sea-cliffs. Folk there still bow to strangers off ships "in case".

**Birch Grove** (not built yet). See 4.3.

**Palmer Square** (not built yet). A warm market town on the south coast by the river's mouth, palms and awnings. Every cart the Smiling
Buyer fills goes south toward it.

**The abandoned castle** (not built yet; Roadmap PvP 1, the north-east high grasslands). **Castle Morrow**, Sir Morrow's own keep, empty
since the Hollow Night. The Rider on the East Road rides between it and the old square.

---

## 6. Quests and bosses, read in the larger story

Mechanics unchanged. This is what each quest *means*; the small hints placed in their lines are in section 10.

| Quest (Key) | The surface | What it hints at |
|---|---|---|
| Kindling for the Cold (`Kindling`) | logs for Marta | The coal was bought up by a buyer who pays in old gold and never shows his face (the Gilt Company, mystery 4). |
| A Cold Forge (`Hearth`) | help Pell | Hobb left for "better coin" (the Emptying). |
| Supper for the Watch (`Supper`) | perch pie | Nan's mill "changed hands" (mystery 4). |
| The Ways of a Knight (`Sparring`) | beat the sparring knight | "Knights from the far towns" grow bold; some wear colours not seen since the Court (mystery 4). |
| Stones in the Wood (`Ruins`) | find a ruin | The towers kept a light in every window (Ringfolk, mystery 5). |
| Iron for the Gate (`Iron`) | iron ore | The gate faces the old square. |
| Thieves on the Road / Red Hal (`Thieves`, `RedHal`) | beat bandits | Red Hal digs under his ruin; his breastplate was a gift (mystery 4). |
| A Broom of Your Own (`Broom`) | Hazel's broom | Hazel flew on the Hollow Night as a girl. |
| A Horse of Your Own (`StableHorse`) | tame a horse | Horses shy from the east road on still nights (the Rider, mystery 3). |
| The Thing in Trollmaw Cave (`CaveTroll`) | kill Grumlok | Grumlok was the last troll in the hills; the ground shook because Grandmother Cinder turned over (mystery 1). |
| **Cold Light Under the Mountain** (`HollowWarden`) | lay a ghost to rest | **The Hollow Warden** was Oak Hill's first Warden, a knight of the **Order of the Lantern**, keeper of the Shrine's light. The First Shaking put his lantern out and the Hollow got into him. The frost running north is the Hollow's cold, and it is rising because the light-coin goes unpaid (mysteries 1, 2, 3). The **Gravewarden's Amulet** is the Order's badge: a lantern inside a ring. Laying the Warden to rest shows it can be done: one day someone will have to do it for Sir Morrow. |
| **A Most Regrettable Experiment** (`Shardheart`) | stop Pip's golem | **The Shardheart Construct** was built round the **prism heart**, which the Academy's first Archmage took from the crystal grotto in H 112. The heart is a Ringfolk lightwell: put near its siblings and hummed at, it "went home" and fed. Crystals answer song, as the Lullaby did (mystery 5). The **Shardheart Ring** is a chip of it and hums when you sing. |
| **The Great Goblin Grab** (`GoblinGrab`) | get the Tusk Crown back | **Grubnik the Gilded** is Grubnik Coinclutch's twin, who left the Counting-House. His soup-pot crown is lined with a Collector's gold mask, and the mask has been "telling him" that a crown is owed to him (the Court once took troll tribute). The Gilt Company sends him presents; his gang kept Wenzel digging toward the Court's old tithe-vault. In the hoard: a goblin ledger, every page "Owed" (mysteries 2, 4). **Grubnik's Signet** is a Court seal ring with a smiling face. |
| The Deep Shift (`DeepShift`) | find the night shift | The fall that trapped them was *gnawed*. |
| Short Carts (`ShortCarts`) | find who takes the ore | Grabbers sell troll ore to a buyer who pays one old gold coin a cart and seals his letters in pale gold wax with a drawn smile (mystery 4); the unmarked bars are metal "owed to nobody" (mystery 2). The Counting-House refuses that gold. |
| The Old Hearth (`OldHearth`) | fetch the first forge's hearthstone | The forge song is a piece of the Lullaby (mystery 5); the hearthstone is warm with the Ember's coal in the Coil's cold rock (mystery 1). |
| **What Gnaws Below** (`Rockgnawer`) | kill Grindmaw | **Grindmaw the Rockgnawer**: a hulk of gnawed stone slabs round a furnace-red maw, woken when the trolls dug into the Coil's old burrows; it left a shed scale "grey as river stone" by the river. What it is, nobody knows yet. |

The bosses in one line each: **Grumlok** belongs to the trolls and the Ember; **the Hollow Warden** to the knights and the Hollow; **the
Shardheart Construct** to the wizards and the Ringfolk; **Grubnik the Gilded** to the goblins and the Gilded Court.

---

## 7. Mysteries (hooks for future quests)

Each: the question players will ask, the clues already in the game, and the true answer.

### Mystery 1: The Three in the Dark
*"Every old song has three things in the dark: one that burns, one that coils, one that waits behind a door."*
- **Clues:** Lore.h (The Warm Ore, The Warm Wind, Breath on the Hill, The Copper Hills' claw mark, The Knot, The Golden Carp, The Drowned
  Harvest, The Midnight Fountain, The Door in the Graveyard, The Tired One, Three Things in the Dark); Old Tam's skipping rhyme; Madame Orla
  Vey's crystal ball; Torvald's warm and cold ore; Durgo's grog song; Ogga Mossback's smoke; Jory Bell's carp; Edda Marsh (Grumlok's quaking).
- **SECRET:** the Ember (a great fire-drake, "Grandmother Cinder"), the Coil (a river-serpent, its head under the old square's pond) and the
  Hollow (a hunger for light behind the Door). See 4.8. None is evil; all are owed.

### Mystery 2: What Is Owed (the Long Fall)
*Why does the autumn never end, and what is paid "every generation, in three kinds of coin"?*
- **Clues:** Lore.h (The Long Fall, The Polite Man, What Is Owed, The Mark on the Ingot, Eleven Sacks, What the Collectors Banked, Jeebs the
  Leader, What Jeebs Promised, The Last Spring); Marta (the Steward's chair is Lord Jeebs's); Fenn Cotter's old form; Mirabel's turnip; Morwen
  Bramblecloak's cauldron; Elder Hruuga's snow; Wenzel ("Owed, owed"); the ledger in Grubnik's hoard; Tobiah's candles.
- **SECRET:** the first Jeeb bargained with the Sleepers to end the Long Winter; the price is grain, metal and light every generation (the
  three tiny marks on every honest ingot are a sheaf, a flame and a door: which Sleeper that metal is set aside for). The Court kept most of
  the tithe. Since the Hollow Night nobody pays in full, except **Jeebs**, who secretly pays the light-coin himself at each harvest blessing
  (it costs him: he grows a little dimmer every year, which is why he keeps to his many doors, and why Brother Ansel worries). If the bargain
  fails, the Long Winter comes back down from the north; the frost on Oak Hill's graves is its first breath. The way out (a long-term quest
  line) is not to pay more but to **sing the Lullaby again**, so the Sleepers sleep without a bill.

### Mystery 3: The Late Knight
*Who is the knight they call "late", why is his helm empty, and who rides the east road with no shadow?*
- **Clues:** Lore.h (Sir Morrow, the Late Knight; The Hollow Night; The Empty Helm; The Rider on the East Road; The Song of Morrow; Max the
  Warrior's letter; Koehler the Great; Isaac's patient); Bram's horses; Vrell the Watcher's nod; Bartholomew's candles; Thaddeus on the
  Order's lanterns; Quill on lantern-knights; the Gravewarden's Amulet.
- **SECRET:** Sir Morrow refused to take the Lantern from the Door. When the Court took it, he went through after the Hollow and pushed the
  Door shut from the inside, and has held it ever since: he is **the Tired One**. Over fifty-seven years the dark has hollowed him (the dent
  on the inside of the helm); he is still kind. On nights the Hollow sleeps soundly he rides out (the Rider) to look at the world he kept.
  Old Fenwick's pipe is always lit because Morrow lights it. Koehler the Great once stood at the Door and asked what knocked to wait; it was
  Morrow knocking, asking to be relieved. Verse seven of the Song of Morrow (never finished) tells how to relieve him: bring back the
  Lantern. The Lantern is in the Court's tithe-vault (mystery 4).

### Mystery 4: The Smiling Buyer
*Who bought Blackrock's market, Nan's mill, the river's coal and Hobb's hammer, and pays in old gold?*
- **Clues:** Marta (Kindling: the coal), Nan (the mill, coins with a snake on), Pell (Hobb's letter with a smile), Corin (somebody paid
  Blackrock to leave; colours not seen since the Court), Edda Pike's gran and the masks, Skwee's mask, Wenzel (Grubnik's mask-lined pot; the
  goblins digging for a door), the ledger in the hoard, Red Hal digging, Grubnik's Signet's smiling seal, Gribble on the Undervault.
- **SECRET:** Lady Aurelie Aurick and the Gilt Company (4.6). She wants the Court's lost **tithe-vault** under the Hill, where the Court kept
  its hoard and the Ringfolk Lantern taken from the Door. Red Hal digs at his tower because one Ringfolk map marks a way from there; the
  goblins dug from the Mine. The Counting-House knows the vault joins the bottom of the Undervault, which is why they fear it.

### Mystery 5: The Ringfolk's Lights
*Who built the round towers, the stone circles and the Shrine, and where did they go? Why do the circles wake at noon?*
- **Clues:** Wil (Ruins quest, the towers' lights), Brother Quill (rings and little lights carved in the Shrine), Pip (crystals sing back),
  Archmage Elowen (the caves were brighter than the stars), Fennick (the heart hums toward home), Alder Wyncroft (ring-stone that hums at
  noon), Gilda (the candles warm themselves at her fire), Old Fennick Moonbarrow (the candles chose us), Corvin Ashmantle's mud, Old Mossjaw
  (the ring-people's song), Lore.h (The Polite Candles, The Rope That Climbs, Pip and the Lantern, The Lantern Moon), the stone-circle event.
- **SECRET:** the Ringfolk went into their lights: the polite candles are them. The towers were lamp-towers ringing the Copper Hills; the
  circles were pay-houses (now emptying themselves at noon); the crystals hold their stored light; the moon is their great lamp, running low.
  The Lullaby survives in pieces: the trolls' forge song, a skipping rhyme, and the hum the crystals answer to.

### Mystery 6: The Clock of Other Hours
*Silver Point's town hall clock keeps hours that never match the sun. Where is it set to?*
- **Clues:** Mayor Oswin; Old Fennick Moonbarrow; the clock itself (it shows a real-world time zone, US Central); Lore.h (Tokugawa Tash came
  "from beyond the sea, chasing something older").
- **SECRET:** the clock was the first Jeeb's. It keeps the hours of the country he came from, beyond the sea, and has never been wrong about
  them. The Academy's founders found it in the Hill and built the Town Hall round it. Tash crossed the sea following the stories of the
  Polite Man. Nobody in Jeebsland has ever gone back the other way. (A gentle wink at the real world; keep it light, never explain it fully.)

---

## 8. Naming guide

| Who | Sound | Examples (existing first) | Items and places |
|---|---|---|---|
| Oak Hill folk | plain English, crafts and hedgerows | Fernside, Bramble, Thatch, Holloway, Marsh, Grimsby, Reed, Hale, Moss, Cotter, Bell, Hollis | "Oak", "Ash", "Fern", "Holl-": Oakhold, Ashgrove, Fernhollow; homely items (Oakwarden's Band) |
| Knights | Sir / Dame + an old first name, "of the place" | Sir Kell of the Ridge, Dame Rhosyn, Sir Oswin, Sir Aldric Fenwold, Sir Morrow | lanterns, oaks, shields; "the Order of the Lantern" |
| Wizards | flowery or starry double-barrels; titles | Glimmerwold, Starling, Fairweather, Merriwick, Nightshade, Wyncroft, Larkspur, Moonbarrow, Pennyroyal | star, frost, glimmer, prism: Frostpeak Pendant, Starlight Broom |
| Trolls | hard consonants, doubled letters, a deed for a surname; Mother, Elder, Old | Gorrumak Ironhide, Krogg Bonesaw, Hasha Hidewright, Mossjaw, Grakka Steelhand, Thokk, Vruska | tusk, bone, forge, hide, stone: Tusk Crown, Forgefire Ring |
| Troll runts | one short syllable | Snig, Pokk, Nibb, Grot | |
| Goblin bankers | small first name + a money word | Grubnik Coinclutch, Snickle Pennypinch, Gribble Coinwhistle, Grumblesnout Vault-Keeper | ledger, coin, vault; the Undervault, the Ledger Oath |
| Goblin Grabbers | squeaky, -ik, -le, -ort | Snik, Grubble, Skwee, Fizzik, Blort; Grubnik the Gilded | gilded, shiny, grab |
| Bandits | "Red" + a short name; camps are plant + land | Red Hal; Thornback, Fernhollow, Ashgrove | hoods, cutpurse |
| The Gilded Court | Latinate gold names, Lord / Lady, House | House Aurick, Lady Aurelie Aurick; Collectors | gilt, smiling, owed, tithe |
| Ringfolk | almost nothing survives; a few words: **lume** (light), **mere** (still water), **orr** (ring), **aun** (sleep) | (none: they gave no names) | Frostmere, the Grey Ring; a future book could be called *Lume and Aun* |
| Pips | half of Silver Point's boys are named Pip after the lantern boy in the redwood (Lore.h) | Pip Larkspur, Pip Tumblewick, Pip Gorsewhistle | |

---

## 9. Do not contradict

1. The world is **Jeebsland**; it is always autumn (the Long Fall); nobody living has seen a spring, though the months keep the old names.
2. Years are **Harvests**; now is **H 412**. The Hollow Night was H 355 (57 harvests ago), the Ember Year H 371, Silver Point founded H 112.
3. The Gilded Court wore smiling **gold masks**; on the Hollow Night they were left empty in the road. Nobody has seen a Collector since.
4. **Jeebs** is the land's Leader, kind and calm, and never wore a mask. Oak Hill is run for him by Steward Marta.
5. Sir Morrow refused an order; the moon went out for nine nights. Never say he died.
6. The three in the dark burn, coil and wait behind a door. They are asleep and not evil. Never show one fully awake without the owner's say.
7. The **Ringfolk** built the round towers, stone circles, Library and Shrine; they have no names; their lights are the floating candles.
8. Trolls were driven from the Copper Hills by knights; that is why Steele Creek refuses knights in plate. Wizards are welcome there.
9. Every bank keeper is a goblin of the Counting-House; all banks are one bank underneath (this is why the bank is shared).
10. Grubnik is a common goblin name (eldest of a brood). Coinclutch and the Gilded are twins.
11. The bandits are Red Hal's; Red Hal was beaten (quest), but bandits respawn: the band goes on. Treat Red Hal as alive and sore.
12. Blackrock's walls are down and its folk scattered (the Emptying). The forts and watchtower still face the empty meadow.
13. The Smiling Buyer is never seen in the game until the owner chooses to reveal Lady Aurick.
14. Light is protection. Darkness is not evil, but the Hollow is hungry for light.
15. No gore, no despair, nothing grim-dark. Sad things are allowed; cruelty is not shown.
16. Existing Keys, item names and quest mechanics are never changed for lore.

**Canon fixes** (where old lines disagreed):
- Tobiah's "high summer" and Edda's "since spring" are month names (section 2), not seasons.
- Marigold Featherstone once kept her savings "at Barnaby's": Barnaby was Silver Point's banker before the Counting-House took the counter
  (her line now says so).
- Lore.h's banker storyteller "Quillon Pell" (gone in the Emptying) is not Pell the smith's lad of Oak Hill, nor Quillon Ashgrove the broom
  maker. Brother Aldous Quill is the former Sir Aldous (section 4.2).
- Three Pips (Larkspur, Tumblewick, Gorsewhistle) are three people; see the naming guide.
- Silver Point's goblin Grabbers and the bank goblins are different goblins (4.4).
- The Oak Hill storytelling villagers of Lore.h mostly left with Blackrock; seven stayed by the old pond. Their fragments are still told
  in the Lore tab by whoever has their role (Steele Creek's people, shopkeepers, bankers); the "as told by" name is the original teller.

---

## 10. Hints placed (2026-12-08)

All data only; no code was changed. "Greeting" lines are one-per-visit choices (`|`-separated). Mystery numbers refer to section 7.

### QuestsPeople.csv (Greeting, one line added to each)

| Person | Line added | Points to |
|---|---|---|
| Marta | The chair in the hall is Lord Jeebs's. I only keep it warm. He visits at harvest and never stays the night. | Jeebs, M2 |
| Pell | Master Hobb wrote once. No words, just a gold ribbon and a smile drawn on the paper. | M4 |
| Nan | The new miller pays in old gold coins. There's a little snake curled up on every one. | M4, M1 |
| Corin | Blackrock didn't fall, you know. Somebody paid its people to walk away. | M4, Blackrock |
| Wil | Gran says the round towers each kept a light in the window, once. Like a necklace round the hills. | M5 |
| Hazel | I flew the night the moon went out, a girl on my mother's broom. Nine nights, dark as a boot. | M3 |
| Bram | The wild ones won't graze near the east road on still nights. Something passes there without a sound. | M3 |
| Edda | The trolls of Steele Creek won't say Grumlok's name. They leave a stone for him all the same. | trolls, M1 |
| Tobiah | Every grave lantern gets a candle. The old rule. Nobody ever told me why, and I never asked. | M2, M3 |
| Fennick | The prism heart is older than the Academy. Our first Archmage found it glowing in a cave. | M5 |
| Hruna | Hrm. Long ago, little-folk knights took the warm hills from us. We forgive. Slowly. | trolls and knights |
| Quill | The shrine's carvings are older than any church. Rings, and little lights inside them. | M5 |
| Pip | The crystals hum back if you hum to them. I hummed. That may have been the problem. | M5 |
| Wenzel | Those goblins weren't digging for gold. They were digging for a door. Kept muttering 'owed, owed'. | M2, M4 |

### Townsfolk.csv (Greeting, lines added)

| Town | Person | Line added | Points to |
|---|---|---|---|
| Oak Hill | Edda Pike | My gran saw the gold masks lying in the road after the Hollow Night. Still smiling, she said. | M3, M4 |
| Oak Hill | Old Tam Hollis | Seventy harvests and never one spring, whatever the calendar says. | M2 |
| Oak Hill | Old Tam Hollis | We skipped rope to it as children: 'One that burns, one that coils, one that waits behind the door.' | M1 |
| Oak Hill | Rosalind Fern | The candles over Silver Point light themselves, they say. Ours we light by hand, thank you very much. | M5 |
| Oak Hill | Jory Bell | There's a golden carp in the pond over the river. Catch it and put it back, my dad said. It isn't ours to keep. | M1 |
| Oak Hill | Mother Agnes | We keep one candle lit in the church day and night. So the dark always knows where we are. | M2, church |
| Oak Hill | Mother Agnes | Brother Quill went under the mountain to read. He says the oldest prayers are carved down there. | M5 |
| Oak Hill | Fenn Cotter | The Town Hall's oldest form asks how many sacks you owe. Nobody's filled in that box for fifty years. | M2 |
| Silver Point | Mayor Oswin Fairweather | The town hall clock keeps the hours of somewhere else. It is never wrong, and never ours. | M6 |
| Silver Point | Mayor Oswin Fairweather | Gold letters keep coming for the council, sealed with a smile. We do not open them. | M4 |
| Silver Point | Archmage Elowen Starling | Our founders climbed this mountain for the stars, and found the caves beneath were brighter. | M5 |
| Silver Point | Archmage Elowen Starling | If Magister Fennick asks, I know nothing about any prism heart. Nothing at all. | Shardheart |
| Silver Point | Torvald Emberhand | Ore under this mountain is cold. Ore under the Copper Hills is warm. Ask a troll why. They won't say. | M1 |
| Silver Point | Gilda Merriwick | On wet nights the floating candles come in and warm themselves at my fire. Very polite. They wipe their wicks. | M5 |
| Silver Point | Hesper Nightshade | Brother Quill buys my vigil oil by the barrel. He says the dark under the mountain drinks it. | M3 |
| Silver Point | Alder Wyncroft | I've one wand of old ring-stone I'll never sell. It hums at noon, every day, toward the moor. | M5 |
| Silver Point | Madame Orla Vey | Every crystal ball shows me three shapes: a flame, a knot and a door. I've stopped charging extra for them. | M1 |
| Silver Point | Gribble Coinwhistle | Every bank in the land is one bank, underneath. Don't ask how far underneath. | goblins |
| Silver Point | Gribble Coinwhistle | Grubnik the Gilded? No relation. Well. Some relation. Cousins of cousins. We don't talk. | goblins |
| Silver Point | Mirabel Thistle | The turnip says spring is coming. It's been saying so for forty years. | M2 |
| Silver Point | Pip Tumblewick | Half the boys up here are called Pip, after the lantern boy in the redwood. I'm the sensible one. | Lore.h |
| Silver Point | Old Fennick Moonbarrow | Before the candles came this square was as dark as the inside of a hat. They chose us, you know. | M5 |
| Silver Point | Tansy Larkspur | My brother Pip borrowed something from the Academy. I'm not allowed to say what. It hummed. | Shardheart |
| Silver Point | Ambrose Quill | My brother Aldous kept a gate once. Now he keeps books in the caves. His letters smell of candle smoke. | Quill |
| Silver Point | Thaddeus Wicklow | The old knights carried lanterns, not banners. Nobody remembers why. I read about it, though. | M3 |
| Silver Point | Marigold Featherstone | (replaced) I kept my savings at Barnaby's till the goblins took the counter. Now it's Gribble's. And a little under the bed. | canon fix |
| Silver Point | Bartholomew Pennyroyal | I remember the Hollow Night. We lit every candle on the mountain, and still the dark leaned on the windows. | M3 |
| Silver Point | Rosalind Ashby | First rule at the Academy: never hum in the crystal caves. Second rule: see the first rule. | M5 |
| Silver Point | Snik | Snik's grandsnik counted sacks for the gold faces. Snik count socks. Better. | goblins, M4 |
| Silver Point | Skwee | Skwee find shiny mask in cave. Mask smile at Skwee. Skwee put mask back. Very fast. | M4 |
| Steele Creek | Chieftain Gorrumak Ironhide | The Tusk Crown is cut from the first chief's mammoth. A crown you can lift is no crown. | trolls |
| Steele Creek | Chieftain Gorrumak Ironhide | My people dug the warm hills once. Then came little knights with gold-faced masters. Now we dig here. | trolls, Hill-Taking |
| Steele Creek | Old Mossjaw | Grumlok's stone is here too, set apart. He stayed in the hills when we left. Somebody had to. | M1 |
| Steele Creek | Old Mossjaw | The oldest stones hum a song the ancestors learned from the ring-people. We sing it to the forge. | M5 |
| Steele Creek | Vrell the Watcher | Some still nights a rider goes by on the far road. No sound, no shadow. I nod. He nods back. | M3 |
| Steele Creek | Durgo Mugsplitter | Grog song, first verse: 'Grandmother sleeps in the warm hill, so drink quiet.' Nobody remembers the second. | M1 |
| Steele Creek | Skarra the Pitmaster | Knights in plate don't fight in my pit. Knights who hang up the plate, maybe. Ask Sir Dunmore. | knights |
| Steele Creek | Elder Hruuga | Before the long autumn the snow came to a troll's knee. The bones remember. | M2 |
| Steele Creek | Ulgra Tuskbraid | Goblins counted our tribute once, for the gold faces. Now they steal our crown. Goblins never change. | goblins, M4 |
| Steele Creek | Moggra Ashhand | Grakka's forge was lit from a coal carried out of the warm hills. It has never once gone out. | M1 |
| Silver Road | Sir Aldric Fenwold | I served with Koehler the Great. He never drew his sword. Never needed to. | Lore.h, M3 |
| Silver Road | Master Corvin Ashmantle | This mud remembers a people who built everything in rings. Fascinating stuff, mud. | M5 |
| Silver Road | Morwen Bramblecloak | (after "My cauldron's older than Oak Hill.") It was cast before the Long Fall. On cold nights it still remembers snow. | M2 |
| Steele Road | Old Hob Turner | In the Ember Year our wells boiled dry and the trolls dug us new ones. I'll hear no word against them. | Ember Year |
| Steele Road | Ogga Mossback | Smoke say Grandmother turns in her sleep. Smoke say: pay her. | M1, M2 |

### Quests.csv and QuestsSteps.csv (lines touched; no Key, step, count or reward changed)

| Where | Change | Points to |
|---|---|---|
| Quests.csv `Kindling` Offer | the coal buyer "paid in old gold and never showed his face" | M4 |
| Quests.csv `Sparring` Offer | far-town knights "wear colours nobody has worn since the old Court" | M4 |
| Quests.csv `RedHal` Offer | a new line: his lads dig under the ruin by night | M4, M5 |
| Quests.csv `CaveTroll` Offer | Grumlok was the last troll left in those hills | trolls, M1 |
| QuestsSteps.csv `Ruins` step 2 (Wil) | new line: Gran says they kept a light in every window | M5 |
| QuestsSteps.csv `HollowWarden` step 1 (Quill) | the Warden was a lantern-knight of the old order | M3 |
| QuestsSteps.csv `HollowWarden` step 3 (find) | the lantern's cap is worked with a ring of tiny lights | M5, M3 |
| QuestsSteps.csv `Shardheart` step 1 (Pip) | the heart came out of that grotto long ago; maybe it's going home | M5 |
| QuestsSteps.csv `GoblinGrab` step 2 (Wenzel) | the soup pot is lined with an old gold mask that smiles | M4 |
| QuestsSteps.csv `GoblinGrab` step 4 (find) | beside the crown, a goblin ledger, every page marked 'Owed' | M2, M4 |

**Data fixes found on the way:** QuestsSteps.csv `Supper` step 1 had an unquoted comma in its Log, so the log line was cut short, Nan said "south of the start" on handing in and the Waiting line landed in Prop; it is quoted now, and its Waiting line says "the pond over the river" (the old market is gone). Deeds.csv `OH_E_Marta` had the same cut ("Say hello to Marta Fernside"); quoted.

### Accessories.csv (Text, flavour added at the end; stats and rows unchanged)

| Item | Added | Points to |
|---|---|---|
| Gravewarden's Amulet | A lantern inside a ring is worn into its face | M3, M5 |
| Shardheart Ring | A chip of the prism heart: it hums when you sing | M5 |
| Grubnik's Signet | Its seal is a smiling face | M4 |
| Deepglow Amulet | Rings of tiny runes circle the stone | M5 |

### Deeds.csv (Text)

| Key | New text | Points to |
|---|---|---|
| DP_M_Library | Explore the buried library, older than any school | M5 |
| DP_M_Shrine | Find the old shrine where the lantern-knights kept watch | M3 |

### Not placed: text that lives only in code (listed, not changed)

- `Source/Jeebsland/Lore.h`: the Lore tab's 60 fragments. A future code batch can add fragments for the new canon (ideas in 11.4).
- `SteeleCreekTown.cpp` lines 637-650: first words of Grakka Steelhand, Grumblesnout Vault-Keeper, Sir Dunmore, Thessaly the Seer, Brug the
  Miner, Old Marg, Hruk, Sir Kell of the Ridge, Dame Rhosyn, Sir Oswin. Townsfolk.csv rows for these people cannot change their words (the
  code keeps an existing person's greeting). Suggested: Sir Dunmore "I swore the Creek Oath and hung my colours on the hall's wall. Best
  trade I ever made."; Grumblesnout "The Vault's runes are older than the Vault. We only borrowed them."; Thessaly "I saw you coming. I see
  a door behind you, too. Don't turn round."
- `Npc.cpp` MakeConversation: generic hellos and goodbyes of shopkeepers, smiths, gate knights and bankers.
- Shopkeeper-role keepers in Townsfolk.csv (Oak Hill's shops and stalls, Steele Creek's Bone Carver, Tanner, Brew Hut and ore stall) show
  their Greeting whole on the first visit only, so a `|` there would print. They were left as they are.
- `QuestBoss.cpp` boss call-outs, `KnightHUDStones.cpp` (the stone circle's "stirs" message).

### Interiors

The `Interior_*.csv` files place meshes only (no text column), so readable props cannot be added as data. Ideas in 11.3.

---

## 11. Ideas for later (need models or code)

### 11.1 Landmarks

- **A faction banner in each town:** Oak Hill: oak leaf over a lantern on green and gold, at the Town Hall and the forts. Silver Point: silver
  star over a peak on deep blue, at the Academy. Steele Creek: crossed tusks on deep red, at the Great Hall and gates (they already have red
  banners: add the tusks). Counting-House: a bitten coin on brass-and-green over every bank door.
- **The Polite Man's statue** in the old square: a cloaked man bowing, hat in hand, worn smooth; a pocket-watch carved on his waistcoat (M6).
- **The Door** in the old graveyard: a plain wooden door standing in its own stone frame, no wall either side, a dent in the middle panel,
  frost on the step; a pipe left on it on feast days (M3).
- **The Tithe Road:** old paving stones showing through the meadow from the old square to the Hill's foot, with a fallen gold-masked
  milestone (M2, M4).
- **The Hollow Night field** on the Hollow Heath near the Grey Ring: grey grass, a scatter of rusted Court lances, and one smiling mask half
  sunk in the turf that players can see but never pick up.
- **Ringfolk inscriptions** on the forest ruins: a ring of small carved circles round each window; one ruin with a lit window at dusk.
- **A shrine to the Order of the Lantern** in Oak Hill's church: a niche of iron lanterns, one for each Warden, one cold.
- **Grandmother Cinder's vent** in the Copper Hills: a crack that breathes warm air and glows faintly at night; trolls leave ingots in it.
- **The Ancestor Cairn's apart-stone** (Steele Creek): one stone set away from the rest, for Grumlok.
- **Castle Morrow** (PvP 1): an empty keep with an empty suit of armour in the hall, seated, facing the door.
- **The first Jeeb's clock** visible inside Silver Point's Town Hall tower, with a brass plate in an unknown hand.

### 11.2 Quest outlines

1. **The Lullaby** (M1, M5; long chain across all three towns). Collect the Lullaby's pieces: the trolls' forge song (Old Mossjaw), the
   skipping rhyme (Old Tam Hollis), the crystal hum (Pip), a page from the Library (Quill). Sing it at the Grey Ring at noon. Reward: the
   circle wakes brighter, not dimmer.
2. **Three Coins** (M2). Ingot marks: find honest ingots with each of the three marks (flame, sheaf, door) from smiths in three towns, and an
   unmarked one from Red Hal's loot. Take them to Grubnik Coinclutch, who goes pale and tells you about the Ledger Oath.
3. **The Smiling Letter** (M4). Pell finally opens Hobb's letter; it hides a map of the old square's cellars. Follow it to a Gilt Company
   strongbox: unmarked ingots and a contract signed with a smile. Corin takes it to Marta; Marta sends for Lord Jeebs.
4. **The Rider on the East Road** (M3). Wait on the east road on a still night with a lit lantern; the Rider stops; follow him (escort) to
   the Door. A gentle ghost quest; reward a lantern that never goes out (cosmetic torch).
5. **Verse Seven** (M3, needs Kieran the Bard). Kieran is found at last; he will finish the Song of Morrow only by the Door. The verse names
   the Lantern and the tithe-vault.
6. **The Tithe-Vault** (M2, M3, M4; big dungeon under the Hill, through the bottom of the Undervault). Race the Gilt Company and Red Hal for
   the Court's hoard and the Lantern. Boss: **the Gilded Collector**, an empty suit with a gold mask that counts your blows aloud. Choice:
   give the Lantern back to the Door (relieve Sir Morrow) or keep it (a strong light, and a colder graveyard).
7. **Grandmother's Warmth** (M1, trolls). Escort a troll elder back into Trollmaw to sing at Grandmother Cinder's vent; keep goblins and
   bandits off. Reward: Steele Creek's guards let knights in for the day of the feast.
8. **The Clock** (M6, small, funny). The Mayor's clock stopped; the Academy cannot fix it because nobody knows what time it should be. The
   answer is in a Library book about "a country beyond the sea".
9. **Two Grubniks** (goblins). Coinclutch asks you, very quietly, to take a letter to his twin in the Deeps. A comedy of manners in a goblin
   throne room.
10. **The Last Spring** (M2, far future). Wren Ashby's warm button seed; plant it where all three coins have been paid. A single bud.

### 11.3 Readable props for interiors (need a text-prop system)

- Oak Hill Town Hall: the oldest form ("Sacks owed: ___"), the town charter signed "J." with a small bow drawn beside it.
- Oak Hill church: a book of candle-names; a plaque "Keep a light, that the dark may know us."
- Smithies: a mould for ingots with the three marks.
- Banks: a framed Ledger Oath; a locked box with a smiling-mask keyhole (Lore.h, The Unclaimed Boxes).
- Silver Point Academy: a list of Archmages, the first name scratched out and written again; a lecture note "On the Humming of Crystals".
- Wizard homes: star charts with the moon drawn smaller each year.
- Troll huts: hide paintings of a great warm shape asleep under hills.
- The Deeps' Library: Ringfolk ring-script on every shelf end.

### 11.4 Books for a library (title, one line)

- *The Polite Man* (children's): a traveller with a ticking box asks the hills for a favour, and says thank you.
- *Eleven Sacks in Twelve*, by Dame Orsolya Vane: the tithe years, with tallies.
- *A Treatise on the Humming of Crystals*, by Magister Fennick Glimmerwold (unfinished; the last chapter is just "DO NOT").
- *Rings of the Old People*: the round towers, mapped; one tower is circled twice.
- *The Ledger Oath and Other Promises*: a goblin's history of the Counting-House (very long, mostly numbers).
- *The Song of Morrow*: verses one to six; verse seven torn out.
- *Lume and Aun*: a book in ring-script nobody can read; the pictures show three sleepers and a ring of people singing.
- *Gorrumak's Grandfathers*: troll ancestor-tales, told in stones (a picture book).
- *Wild Herbs of the Silver Road*, by Thaddeus Quillfeather: chapter one, don't eat them.
- *The Hours of Elsewhere*: on the Town Hall clock; concludes it is "never wrong, and never ours".

### 11.5 Lore tab fragments for a code batch (Lore.h)

New tellers for the new canon: Mother Agnes ("The Wick"), Old Mossjaw ("Grandmother Cinder"), Gribble ("The Undervault"), Bartholomew
Pennyroyal ("The Hollow Night, From Above"), Madame Orla Vey ("Three Shapes"), Brother Quill ("The First Warden").

---

## 13. Townsfolk chatter (2026-12-09, `Content/Data/Chatter.csv`)

Townsfolk now stop and talk to each other (two or three at a time) and wild goblins mutter while they lurk. The 69 conversations are rumour and
current events, so they are things folk *say*, not always true. New small facts and rumours they introduce (all fit the canon above):

| Where | Says | Points to |
|---|---|---|
| Silver Point | The trolls hold **pit fights every night** now (Skarra's rule: no crying after). Oak Hill folk send nephews to watch; they get a mug of grog and are sent home. | trolls |
| Silver Point | **Brother Quill lights more of the Deeps' torches**; half the tunnels have been dark "since the ring-people went". Someone sells maps of the Deeps in the tavern ("ten rooms and five mouths"). | M5, the Deeps |
| Silver Point | On cold mornings the **strands of the east-side falls freeze like harp strings**; Gilda swears they play if you don't listen. | the Hill |
| Silver Point | Unopened gold letters to the council: the Mayor levels his desk with them. The council "forms a committee" about everything. | M4, wizards |
| Silver Point | The **Frostmere Stones** woke at noon and gave a stranger a gift, like the Grey Ring, "a little dimmer each time". | M5 |
| Silver Point | Pip's "little helper" **hummed down the Academy stairs at midnight** (before the Shardheart quest). | Shardheart |
| Silver Point | The floating candles **sink low over the square on cold nights**; they bob when greeted. | M5 |
| Silver Point, Steele Creek, Oak Hill | Goblins (Grubnik the Gilded's gang, from under the Hill) took the **Tusk Crown**; rumour says a young knight fetched it back out of the Deeps. | GoblinGrab |
| Oak Hill | Mother Agnes lit an **extra candle** for the frost on the graves. The Watch "keeps an eye" on Red Hal's digging ("one eye; the dog's asleep"). A farmer was given a ring by the Grey Ring at noon: "it hummed, then it didn't". | M2, M4, M5 |
| Oak Hill | Lord Jeebs is due for the harvest blessing; "busy man, many doors". | Jeebs, M2 |
| Steele Creek | Brakka fights "the new one" in the pit. Knights in plate are still turned away at the gate ("hang up the sword, like Sir Dunmore"). The Deeps' tunnels are "older than wizards"; ask Mossjaw if older than trolls. | trolls, M1 |
| Roads | Few who go into the Deeps come back with the torch still lit. A wizard's owl chases a farmer's goats. Trolls buy half the cabbages, and honey. | roads |
| Silver Point goblins | Grabbers fear owls, collect socks, plan to steal a pie from the tavern window, and call the bank goblins "boring cousins" (they are proud to be embarrassing). Grubnik the Gilded "sits on a soup pot and calls it a throne". | goblins |
| Wild goblins | Steele Creek's pickpockets mutter in the bushes ("{me} not here. {me} is bush."); names they use: Skritch, Nibbik, Grizzle, Pocket, Sneeb, Wigg. | goblins |

---

## 12. Changelog

| Date | Who | What |
|---|---|---|
| 2026-12-08 | agent `lore` (copy knockdown) | Bible started: pitch, calendar (Harvests, now H 412), timeline, nine factions with relations, places, quests and bosses reread, six mysteries with secrets, naming guide, do-not-contradict list. 59 ambient lines (Oak Hill 17, Silver Point 23, Steele Creek 11, the Deeps 3, the roads 5; one of them replaces a stale line) and 16 quest, item and deed touches placed in the data, plus two comma fixes (section 10). |
| 2026-12-09 | agent `creatures` (npclife) | Townsfolk chatter: `Content/Data/Chatter.csv`, 77 rows: 69 conversations (Silver Point wizards 21, Silver Point goblins 11, Oak Hill 11, Steele Creek trolls 9 and runts 5, roads 9, any town 3) and 8 wild goblin mutters. New rumours and small facts logged in section 13. |
| 2026-12-09 | agent `outposts` | The tollmen added to 4.6 (hired swords of the Gilt Company, never called Collectors); the outposts and their eight names added to 5 (Quarrel-years forts and watchtowers in the two PvP lands); Oak Hill's watchtower can be climbed. |
| 2026-12-11 | agent `delve` | The Delve under Steele Creek added to 5 (places) and its four quests to 6; new people Bruga Seamsplitter, Dorga Pickfist, Tibbs Notchtally (Delve), Pennick Tallyclaw (Counting-House, Steele Creek bank), Mother Ashra Forgesong (forge-singer, smithy); boss Grindmaw the Rockgnawer; the Hearthstone Band. |
| 2026-12-11 | agent `grabbers` | Nackle's Grabber diggers in the Delve's Warren (5, 4.4): Nackle and eight diggers named (Skrabb, Pebbik, Chizzle, Nibbort, Kribble, Sporkle, Grizik, Dunkle); 12 lines in `Chatter.csv` kinds `digger` (muttered at the wall) and `diggershout` (third person, giggling, as 4.4); the buyer stays unnamed ("Smile-letter pays gold"). Short Carts gains its fight: beat 4 diggers before the ledger. |
