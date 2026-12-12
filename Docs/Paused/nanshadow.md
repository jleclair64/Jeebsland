# nanshadow RESUME (agent copy ../JeebsAgents/nanshadow, branch agent/nanshadow)
Task: owner 2026-12-11 "shadows still grainy and fuzzy ... only on nanite stuff like the buildings or the stone path". Repeat problem:
measure the cause, fix at source, behind a jeeb.* cvar; HIGH fixed, LOW sensible. Deliver Docs/Polish/nanshadow_before_after.jpg,
frame ms (solo, plaza + pine woods), 120 fps moving film smear check, Codex --quick opinion, merge main, commit (never push), report <15 lines.

## Source reading (done)
- Nanite CSM shadows: LOD = r.Nanite.MaxPixelsPerEdge (game sets 2) x 2^r.Shadow.NaniteLODBias (default 1) => 4 shadow texels/edge:
  coarser caster than the visible surface -> self-shadow acne suspect.
- Nanite CSM gets ONLY the constant depth bias (NaniteEmitShadow.usf); slope bias is in the non-Nanite vertex shader, and r.Shadow.CSMCaching 1
  zeroes it there too (ShadowDepthRendering.cpp:214).
- Settings in KnightCharacterUI.cpp ApplyGraphics (~line 245-340).

## Tools
- Saved/nanshadow_scratch/build.sh (editor build via uqueue), shots.sh NAME EYES [switches] (QMODE=solo for timing),
  grain.ps1 -Dir -Name -Eyes 0,1 -Rects x,y,w,h/... (fine, blotch, temporal scores on film frames).

## Progress
- [ ] build  - [ ] find views  - [ ] A/B suspects  - [ ] fix + cvar  - [ ] timing, film, picture  - [ ] Codex  - [ ] merge, commit
