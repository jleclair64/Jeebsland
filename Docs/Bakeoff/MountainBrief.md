# Mountain bake-off brief (2026-12-10)

Two sculptors (one Claude agent, one Codex) each sculpt Silver Point's mountain on their own, from the same start, with the same rules. Then the two results are compared blind and the better one goes into the game. Don't look at the other sculptor's branch or files.

## The owner's problem
Silver Point sits on a 175 m mountain. From far away (the Oak Hill road) it reads as a flat-topped mesa, and its cliff looks terraced (stepped bands) instead of a natural peak. Art direction (CLAUDE.md): Breath of the Wild meets Overwatch; the owner also said "more like Skyrim for the nature stuff" and "make it look AAA and more natural".

## What has already failed (read Docs/ProjectNotes.md, grep Silver / mountain / cliff / peak)
- Tuning the analytic profile (SilverShape.ini, SM::Shape in OpenWorld.cpp): mesa stays.
- Analytic cones as peaks: smooth towers on vertical walls.
- An eroded peak overlay laid over the dome by a plain maximum (Tools/silver_peaks.js, SilverPeaks.r16): two shape layers fighting, a peak behind the village mostly hidden from the road at 665 m, once an 87 m pit and a buried cave mouth.

## Start
`Saved/MountScan/base_*` (copied into your folder): the finished ground of today's game, dumped by `Tools/mount_scan.sh` (format in Tools/MountScan / mount_profile.js / meta.json). Measure it first: `node Tools/mount_profile.js base`.

## Rules
- Summit at most 175 m over the slopes' foot; the mountain's reach stays about 465 m (don't spread into the land around it).
- Keep, unchanged or with only gentle blending at their edges: the village and its houses, the road and 30 m each side of it and its houses, the six cliff ladders' ledges (heights may move a little, they must still be usable), and the Deeps' cave mouths (Docs/CavePlan.md; DeepCaves.cpp) with their clear zones.
- No closed pits deeper than 0.3 m; no ground over the rivers or lakes; no spires.
- Deterministic: a script (Node, no new installs) that writes the same heights every run.

## Deliver (commit to your own branch; never push)
1. Your sculpt script: `Tools/bakeoff_<you>.js` (you = claude or codex).
2. Your result as a scan-format tag `<you>` (same files as base_*: copy base's, replace the mountain heights), so the shared tools measure and draw it unchanged:
   - `node Tools/mount_profile.js <you> base` -> `Saved/MountScan/<you>_report.txt`, `_sil.png`, `_mount.png`
   - `node Tools/mount_render.js <you> all --w=640 --out=<you>` -> `Saved/MountScan/<you>_view.png`
   Copy those five files to `Docs/Bakeoff/<you>/` and commit them.
3. Pass targets, from every viewpoint in the report and above all "Oak Hill road 500 m out" (today the mesa view: W90/W50 0.67, flat skyline run 54 m): flat run in the top fifth under 10 m and W90/W50 0.30 or less from every view (a cone is about 0.2, a dome 0.4, a mesa 0.6+); step banding near random; no new pits on the mountain (today's base_report.txt lists the old ones). It must also look good in the renders, not only score well.
4. `Docs/Bakeoff/<you>/Notes.md`: your method in plain words, the numbers before and after, what you'd still improve, and what the game code would need to load your result (which file, which function in OpenWorld.cpp).
No Unreal is needed for this stage: work offline with Node only.
