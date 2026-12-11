# Community models in the game (2026-12-11)

The 25 Meshy community models the owner picked (CC0, no credit needed; pages and planned uses in `Art/Community/Sources.md`) are clean
Unreal assets in `/Game/Community/<Name>/`: `SM_<Name>`, `MI_<Name>` and `T_<Name>_Base/MR/Normal`. **None is placed in the world yet**;
the agents building caves, chests, Frozen North camps and hamlets place them. Contact sheet: `Docs/Polish/community_sheet.jpg`.

## How they were made

`Tools\BuildCommunity.ps1 [names]` (editor closed; `-ImportOnly` skips Blender) runs:
- `Tools/community_clean.py` (Blender; every number is in its `COMM` table). Two ways, as before:
  - **keep** (buildings and big set pieces, `building_reduce.py`'s way): welded, collapse-decimated to about 300k triangles, the model's own
    UVs and pictures kept (base up to 4096), **Nanite on**.
  - **bake** (props drawn many times, `prop_clean.py`'s / `worldprop_clean.py`'s `bake=True` way): welded, decimated to 8-30k, fresh UVs,
    pictures baked from the full model (base 2048, normal and metal/roughness 1024), **generated LODs (100/30/8%), Nanite off**.
  - Recoloured to the house style by colour classes on the base picture (`paint`): wood to one rich medium-dark brown (`WOOD_TO` 23, 0.60, 0.21;
    0.30 still read orange in the sun), grey metal to dark steel, orange rust specks inside metal to steel, buildings' warm parts pulled half way
    to brown keeping their own saturation, and everything else cleaned of grime (fine detail reduced, specks inside a colour region
    absorbed by it: `unfleck`). The metal/roughness picture is drawn from the classes (only steel is metal; Meshy had painted wood as metal).
  - Origin at the middle of the foot; fronts on local **+Y** (the Fill's convention; the import turns the Meshy models 180 degrees).
  - Simple collision: up to about 36 convex hulls, one per column (`hulls`); none on the rug and the bow.
- `Tools/community_import.py`: one material instance each on `/Game/TownDecor/M_TownDecor` (flagged for instanced meshes), or
  `M_TownDecorTwoSided` for the shipwreck, fur rug and well (thin open parts). Normal maps imported with green flipped (glTF/Blender convention).

Originals: `Art/Community/Originals/` in the main folder (git-ignored, keep them on this PC). Rebuild one: `Tools\BuildCommunity.ps1 Inn`.

## Checking (shattering)

Every model was pictured in the game's noon light from front-left, back-right and close in front (75 pictures), floating in the sky with the
Fill's gallery: Field with `-FillData=<folder holding a FillKinds.csv of only these meshes> -FillGallery` (see `Saved/community_scratch/` in
the shared copy for `mkfill.sh` and the eyes). The gallery sits at about z 6640 (measured: `getall CapsuleComponent RelativeLocation` as an
eye's console command logs where the hidden knight stood under each eye), so eyes use absolute heights (`A<z>`).

## The assets

Size is width x depth x height in cm (front on +Y). Tris: in the game (Nanite: full detail; others: LOD0, LODs 30% and 8%).

| Name | Size (cm) | Tris (from) | Kind | Planned use (Sources.md) | Notes |
|---|---|---|---|---|---|
| Brazier | 92 x 88 x 129 | 24k (1.7M) | bake | Frozen North camps, forts (real fire added in game) | all dark iron; the coals are dark steel too |
| CampKitchen | 230 x 230 x 157 | 30k (2.5M) | bake | bandit, miner, troll and goblin camps, forts | tripod, kettle, pan, embers; stones warm grey |
| CoalMine | 1288 x 1214 x 650 | 300k (3.6M) | keep, Nanite | a second mine mouth, coal seams | a diorama: rock, headframe, carts, rails on a round dirt base |
| Cottage | 806 x 910 x 760 | 300k (3.5M) | keep, Nanite | village and roadside homes | reads very dark (dark timber and stone) |
| CrystalCluster | 171 x 188 x 180 | 16k (3.1M) | bake | gem mining nodes, crystal rooms | cyan crystals on dark rock; colours kept |
| ForgeTable | 263 x 129 x 240 | 24k (1.6M) | bake | smithies, the deep caves' old hearth | brown table, dark steel hood and anvil |
| FurRug | 200 x 142 x 19 | 30k | keep, two-sided | furs in camps and interiors | white fur; no collision |
| Gatehouse | 1117 x 537 x 950 | 80k | keep, Nanite | castle and fort gates | banners kept red; open arch with portcullis teeth |
| HideStretcher | 195 x 73 x 190 | 12k (639k) | bake | Frozen North and hunter camps | frame recoloured from orange to brown |
| HouseStone | 983 x 1052 x 700 | 300k (2.4M) | keep, Nanite | village homes | |
| HouseTall | 705 x 794 x 1100 | 300k (1.8M) | keep, Nanite | town homes | |
| HouseTimber | 976 x 933 x 800 | 300k (2.4M) | keep, Nanite | village homes | |
| HouseTwoStory | 739 x 896 x 950 | 800k (3.4M) | keep, Nanite | village homes | at 300k its window recesses showed shards close up; kept at 800k |
| Inn | 1344 x 1126 x 1000 | 40k | keep, Nanite | an inn for a town | bright terracotta roof (kept: a clean rich colour) |
| LanternPost | 116 x 39 x 300 | 8k (290k) | bake | road and lane lamps | the lantern's glass is painted warm; no light of its own |
| MineHead | 1207 x 1253 x 600 | 300k (2.0M) | keep, Nanite | the Steele Creek caves' mine head mouth | the adit is a shallow dark recess, not a tunnel |
| RecurveBow | 29 x 11 x 150 | 8k (324k) | bake | a high-tier bow look | static mesh only, string included; not wired as a weapon (needs a `prop_clean.py` PROPS line with grip and string cut, as the longbow) |
| RockAdit | 585 x 548 x 550 | 250k (976k) | keep, Nanite | cave mouths, the old shaft | rock evened to warm grey (it read orange in the sun) |
| ShipwreckStern | 1092 x 605 x 800 | 3.5k | keep, Nanite, two-sided | beaches and the new islands | low-poly with single-sided planks (284 open edges): two-sided material |
| Sled | 150 x 49 x 44 | 1.2k | keep | Frozen North camps | |
| SmithyShed | 861 x 509 x 560 | 61k | keep, Nanite | a roadside or hamlet smithy | open front with a hearth |
| StoneWell | 328 x 295 x 340 | 24k (810k) | bake, two-sided | town wells | rope and bucket are open shells (97 open edges) |
| TreasureChest | 110 x 75 x 90 | 14k (2.8M) | bake | the loot chest | one piece: the lid does not open separately |
| Watermill | 933 x 914 x 900 | 300k (3.3M) | keep, Nanite | rivers near Oak Hill | wheel is part of the mesh (does not turn) |
| Windmill | 1174 x 993 x 1500 | 300k (1.4M) | keep, Nanite | farms near Oak Hill | sails are part of the mesh (do not turn) |

Disk: about 610 MB for all 25 (the Nanite buildings 20-55 MB each). Before packaging, only cook what gets placed (or leave `/Game/Community`
out with `DirectoriesToNeverCook` until it is used).

## Open

- Nothing placed yet; the owner judges them live once other agents place them.
- The chest lid, watermill wheel and windmill sails are baked into one mesh: opening or turning them needs the part cut out in Blender.
- The recurve bow is a static model only (see above).
- Placement agents: the Fill can draw them (`Kind,Mesh,...` rows in `FillKinds.csv`, the gallery's file is an example); buildings are not walk-in.
- Codex's view of the sheet was asked at 16:43 but its plan was out of credits until 17:10: ask again
  (`bash Tools/AskCodex.sh --eyes "..." Docs/Polish/community_sheet.jpg`).
- Small leftovers seen in the close-ups: RockAdit's timber ends have a speckled patch; the Cottage and Watermill read very dark in shade.
