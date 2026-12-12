# wizrobe (copy knockdown, branch agent/knockdown) - rebuild the wizard robe's side panel armpit->below belt
Task: owner 2026-12-11 "hole or sharp corner" in blue robe at his side just above brown belt (3rd time). Plus armpit option B (remade cloth).
Method: in Tools/wizard_export.py remove Meshy cloth in the side band, fill with regular quad rings, distance weights, texture projected.
Measure: Tools/wizard_stretch_check.py (95% stretch armpit arm fwd 45 both sides; hip/belt through walk/run/staff), backfaces, notches.
Pictures: Docs/Polish/wizrobe_before_after.jpg (both sides belt+underarm, stand/walk/run/cast; before|after half size). Film 120fps HIGH if cloth moves differently.
Then AskCodex --eyes once. Merge main, commit agent/knockdown, never push, leave Content/Data/KnightClips.bin uncommitted.
## Done
- copy reset to main b3fd7685 (2026-12-11)
## Next
- Cause measured: Meshy fused sleeves to torso; side wall z1.05-1.35 has 40-90% upper-arm weight, belt none -> step at belt:
  worst edge staff 5.8x / cast 9.6x at (x-0.19..0.20, z1.05) = owner's notch.
- side_panel() in Tools/wizard_export.py (replaces hip_patch unless WIZ_OLDPATCH=1): grid z0.56-PANEL_TOP, +-62 deg below belt, PANEL_W above,
  under the belt, deletes old cloth in radius window, skirt=under minus arms, belt rigid, above belt harmonic weights (border rings = cloth under).
- Tools here: blend.sh SCRIPT (Blender with export args), wr_common.py (LBS poses, renders), wr_measure_new.py (stretch, back/miss rays, dents;
  WR_WORST=1, WR_POSES=, WR_MAP=), wr_diag.py, wr_xsec.py, wr_shots.sh NAME (game close-ups 24 eyes: stand/walk/run/cast x RB LB RK LK RP LP).
- Copy built (Result Succeeded) at b3fd7685.
- Sleeve guard: never delete/aim at faces within PANEL_SLEEVE 0.10 m of arm bones (else the sleeve's inner side tore open); floating
  bits <=40 faces only if on the panel surface. Default top 1.34, W above belt 56.
- Blender measure (wr_measure_new.py), staff pose worst edge 5.8x -> 1.66x; cast 9.6x -> 3.3x; run >3x edges 17 -> 0; armpit fwd45 95%
  R 1.34->1.23, L 1.20->1.25 (max 2.58/2.91 -> 1.66/1.74). Logs g_1.34.txt vs m_before.txt.
- Blender preview shows the patch dark (graded texture vs ungraded robe in Blender only); judge colour in game.
- Game before film (queued, slow queue): wrbefore; bvawt77qu waits then import.sh; b6hqyaef2 waits import then wr_shots wrafter.
## Next: sheets before|after (frame 015 of each eye, plus walk/run frames), Docs/Polish/wizrobe_before_after.jpg, smear check, AskCodex --eyes, docs (ProjectNotes wizard, Motion.md, HowToTest), commit, merge main.
