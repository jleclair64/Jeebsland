# landforms agent RESUME (copy ../JeebsAgents/landforms, branch agent/landforms)
Task (brief from main session): Codex terrain review Docs/Reviews/Codex_TerrainReview_2026-12-11.md items 2 then 4.
1. River valleys: WorldMap.h SeaAndRivers valley blend (was Smooth(Top+4667,Top,Dr) every reach). Per-reach widths cached (left/right),
   inside of bend broad meadow, outside short steeper climb, using uncarved side rise. Switch -OldValleys. Keep channel/banks/bars/bridge/falls.
2. Cliffs: OpenWorld.cpp Raw/Terrace (22 m steps). Finite tilted rock bands (fixed order), ends taper to turf, scree apron in GroundMask.
   Switch -OldCliffs. Keep roads, ladders, caves exclusions; keep old terrace near the two waterfalls (set pieces fitted to ground).
Tests each part: timeout 2400 bash Tools/map_net.sh (hash lines, 0 missing), -RoadCheck, -SilverRoadWalk, -CliffLadderTest(part 2),
  one solo frame look, before/after sheet Docs/Polish/landforms_rivers.jpg / landforms_cliffs.jpg, AskCodex --eyes one per part.
Commit each part separately; never push; merge main before report; leave Content/Data/KnightClips.bin uncommitted. Report <15 lines.
Lesson (ProjectNotes 1271): any bank/valley change moves roads + Silver Point road foot + fall sites: check JEEBFALL "within N cm" (<60).
## Status
- copy made from main 2de2fc34; no build stamp copied (must build in copy, ~10 min).
- Part 1 code written (uncommitted): WorldMap.h Valleys()/ValleyAt/OldValleys, FWaterNear Seg/SegT/bLeft, SeaAndRivers uses them
  (old zones bit-identical); OpenWorld.cpp JeebOpen::ValleyLand (land+Raw, Free mask) + ValleyCheck (-ValleyCheck logs JEEBVALLEYX/EYE);
  KnightGameState hook. Logs JEEBVALLEY river N ... hash.
- Scripts: Saved/landforms_scratch/build.sh (uqueue + Build.bat via powershell), check.sh NAME [switches] (-ValleyCheck -RoadCheck run).
- Part 2 plan: refactor Raw's range into RangeShape(); Bands() jittered 110 m cells in X>60000 (fixed order, hash params: half len 45-110 m,
  face 9-22 m, tilt +-0.05..0.16, Z0 near centre height); single-period terrace remap around tilted Zb, weight taper*across; OutScree
  to grid array G.S -> JeebOpen::CliffScree -> GroundMask Rock; old Terrace kept within 250-400 m of both falls; -OldCliffs.
- Run 1 findings: Free mask too strict (0 free points on rivers 0,1) -> loosened (no HillZone; towns R+50..120 m, Oak box 150-250 m,
  falls 180-260, Silver reach+20..100); bend chord +-30 m; crash fixed (Valleys() init clobbered NearWater's thread cache: now forced
  at top of SeaAndRivers). Baseline (-OldValleys) RoadCheck other roads: side>20deg 72 m, >25 1 m, steepest 25.0; grade>8 209 m.
- Part 2 code written too (Raw refactor RangeShape/Bands/ApplyBands, G.S scree, JeebOpen::CliffScree, GroundMask hook). Both in one build;
  test part 1 alone with -OldCliffs. For separate commits: part-2 hunks are the Raw block (Saved/landforms_scratch/part2_raw.txt),
  G.S lines, CliffScree, GroundMask, OpenWorld.h CliffScree decl.
- Build 3 (19:38): bends normalised (full at 0.45), bands loosened (75 m lattice, reject counters in JEEBCLIFF bands line).
  p1 (-OldCliffs): river1 sides 31-78 m, river2 39-64 m, meadows 16+13; roads unchanged (>20deg 72 m, >25 1 m); falls 129/168 cm (= base).
  Bend 1 (-104726 48263): inside floor 28->46 m, outside 22->18. river 0 has 0 free points (Silver mountain + falls + Oak Hill).
- Pictures: pics.sh rvB (-OldValleys -OldCliffs) / rvA (-OldCliffs), eyes in river_eyes.txt (bend1 close/mid/far, bend0 close/mid/far).
  Sheet: powershell Tools/banker_sheet.ps1 -Out Docs/Polish/landforms_rivers.jpg -InList B0,A0,B1,A1,B2,A2.
