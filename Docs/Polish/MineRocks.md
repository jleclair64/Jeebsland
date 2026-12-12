# Mining rocks: a look per ore (2026-12-11, agent minerocks)

Owner's list: new looks for every mineable rock, one family per ore (copper, tin, iron, coal, silver, gold, gems) plus wall seams for
the caves, several variants each, a bare depleted state; read at a glance, ore-coloured veins or crystals in a stone that suits the ground.

## Method: shared bodies plus an ore layer (not seven model sets)

- **Bodies** (Meshy, our own: picture with `nano-banana-pro`, then `image-to-3d` `meshy-6-lite`, 8000 triangles): three boulders
  (A broad faceted, waist high; B two leaning crags, chest high; C a low boulder with two stones grown into it) and a **wall seam**
  (a stepped slab, its face +Y). Nugget cluster and crystal cluster for the accents. Prompts in `Art/MineRocks/concept/mk.js`,
  originals `Art/MineRocks/Originals/*.glb`. Cleaned by `Tools/community_clean.py` (bake mode, 6000 / 1500 / 1200 triangles, LODs).
- **One material for every ore**, `/Game/MineRocks/M_OreRock`: the painted Meshy stone half way to the world's photo rock (as
  M_Boulder, so it sits in the ground's colours), with the ore drawn from `T_OreVeins` (`Tools/minerock_veins.py`: R veins, G pockets,
  B speckle) laid on in world space from three sides, so every rock shows its own veins from where it stands. A thin dark rim round
  every vein or pocket keeps it crisp. Snow from `JeebRockSnow::At` (never over the ore). Accents use `M_OreAccent` (their own
  shading as light and dark, the ore colour, a glow for crystals).
- **Per rock, from custom primitive data** (MiningRock.cpp): 0 snow, 1 amount (fades as it is mined, 0 = bare), 2 metal, 3 style
  (0 pockets .. 1 veins), 4-7 colour, 8 glow, 9 roughness. No dynamic material instances.
- **Ores:** copper orange metal pockets and veins with copper nuggets; tin pale blue-grey pockets; iron deep red-brown; coal glossy
  black lumps; silver bright white veins; gold gold veins and nuggets with a faint glow; emerald and diamond crystal clusters (the big
  one on top) with a little colour in the stone.
- **Variants:** body (3), size (0.92-1.1, a little uneven), turn, where the 3-5 nuggets or crystals sit (picked from 28 spots per
  body in `Content/Data/MineRockAnchors.csv`, written by `Tools/minerock_material.py` from the meshes) and the veins (world space): all
  from the rock's own spot, the same on every machine. Physics traces at BeginPlay found nothing (the body's collision is not ready
  then), hence the anchor file.
- **Depleted:** amount 0 and the nuggets hidden: bare stone. Mining shrinks the nuggets (35-100%) and thins the ore.
- **Seams:** the Delve's seams (`ASteeleDeep::SpawnSeams`) call `SetSeam()`: the slab faces the room and runs about 2 m back into the wall.
  The small caves' rocks (Caves.cpp) stay boulders on their chamber floors.
- **Server:** unchanged: ore, XP, charges and respawn are as before; the body now has the mesh's hulls for collision.
  `SurfaceAlong` traces the body (fine during play) and counts the nuggets. Nothing drawn or coloured on a world server.

## Rebuild

`Tools\BuildMineRocks.ps1` (editor closed): veins picture, Blender clean, import to `/Game/MineRocks`, materials and anchors.
`-MaterialOnly` for the material and anchors alone.

## Tests

`-MineLineup=X_Y` (not Shipping): rows along +Y, 3 m apart: every ore on bodies A, B, C, the seams, emptied and 40%-full rocks
(`JEEBMINE lineup`). The pictures used `-MineLineup=-87600_7200` (grass east of Steele Creek's quarry). `JEEBMINE seam` logs each Delve
seam's spot; `JEEBMINE rock` the first rocks' body and nuggets.

## Open

- Coal seams in the Delve's dark rooms read only by their lumps' gloss in torchlight.
- The quarry and field rocks are spread out, so a rock field's repeat could only be judged on the 40-rock lineup.
