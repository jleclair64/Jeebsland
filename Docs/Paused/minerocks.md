# minerocks RESUME (agent copy ../JeebsAgents/minerocks, branch agent/minerocks)
Task: new looks for every mining rock (AMiningRock, MiningRock.cpp/.h). One family per ore (copper, tin, iron, coal, silver,
gold, gems) + cave wall seams (Delve: SteeleDeepDress.cpp SpawnSeams; Yaw +X points INTO the wall). Several variants,
depleted = bare rock. Server behaviour unchanged (ore, XP, respawn). Same variant on every machine (from position).
Don't touch rooms/interiors, Silver Point doorsteps, road/mountain, troll, loot chests. Leave KnightClips.bin uncommitted.
Checks: close-ups (shatter), near/mid/far rock field (tiling), solo frame look if tris grew, map_net.sh if hashes could change,
contact sheet Docs/Polish/minerocks_sheet.jpg + one AskCodex --eyes. Merge main before report. Report <15 lines.

## Method chosen
Shared bodies (Meshy: 3 boulders + 1 wall seam) + one material M_OreRock (M_Boulder-style world rock + ore veins/patches
from custom primitive data: CPD0 snow(RockSnow), 1-3 ore colour, 4 amount, 5 metal, 6 vein style, 7 seed) + accent meshes
(Meshy nugget cluster tinted per ore; Meshy crystal cluster for gems). Depleted: amount 0, accents hidden.

## Credits
Start 1054; 6 pictures (54) + 6 models (90) = 144 spent, balance 910.

## Done
- Meshy concepts Art/MineRocks/concept (prompts mk.js), models Art/MineRocks/Originals/*.glb (bodyA/B/C, seam, nugget, crystal)
- Tools: minerock_veins.py (T_OreVeins.png), community_clean.py entries Mine*, community_import.py env overrides,
  minerock_material.py (M_OreRock, M_OreAccent, MI_Ore_* in /Game/MineRocks), BuildMineRocks.ps1
- C++: MiningRock.h/.cpp rewritten (static mesh body + 5 Bits, CPD looks, SetSeam, lineup -MineLineup=X_Y);
  SteeleDeepDress SpawnSeams SetSeam + JEEBMINE seam log; KnightGameState MineLineup step
- Scripts: Saved/minerocks_scratch/build1.sh [build import mat], shots.sh lineup|delve

## Findings so far
- Physics traces at BeginPlay miss (collision not ready): bits now from Content/Data/MineRockAnchors.csv (minerock_material.py write_anchors)
- Blender needs ABSOLUTE paths (relative image saves fail silently); Build.bat via powershell (build1.sh)
- Lineup spot -87600_7200 (east of Steele quarry, sloped grass); quarry rocks X -89800..-86600 Y 2300..5500
- Delve seams (iron/silver/coal only) logged JEEBMINE seam; miners stand in front: eyes 40 deg off (shots.sh)
- Round 1 look: veins = neon net (gems), then too sparse; now pockets at 280 cm tiling, thr 0.3, gem stone glow x0.12

## Status (late)
- Committed 9fb5c88a, merged main 5c3c84f6 (no conflicts). Sheet Docs/Polish/minerocks_sheet.jpg. Docs written.
- Codex --eyes failed: usage limit until 10:13 PM (no view).
- Perf round 1 (shaders compiling, unreliable): lineup 40 rocks +1.2 GPU ms in view, +460k tris; rerun perf.sh waiting for solo.
## Next
1. perf.sh result (byis7wjhv), then incremental build after merge, then report (<15 lines).
