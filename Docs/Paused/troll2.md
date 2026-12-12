# troll2 RESUME (stage 0: Mixamo prep) - DONE 2026-12-11
Task: bare troll FBX for Mixamo auto-rigger + picture + clip list (Docs/TrollRebuildPlan.md, owner's answers: upright heavy set).
Done:
- Tools/troll2/troll_for_mixamo.py (Blender 5.2, -b): Art/People/Troll/Troll_rigged.glb -> char1 mesh only,
  parent/armature/skin removed (world matrix baked: 1.658 x 0.675 x 2.2 m), feet at z=0, centred, facing Blender -Y,
  FBX default axes, texture embedded (JPEG 2048). Also renders front+side PNG (800x500).
- Saved/troll2_scratch/Troll_ForMixamo.fbx 3.8 MB, 20,895 tris (Meshy remesh; under Mixamo limits, left as is).
- Saved/troll2_scratch/Troll_ForMixamo.png, mixamo_clips.md (12 clips, certain/guess marked).
Notes: pose is a low A-pose with hands just clear of the thighs; mesh includes the loincloth (body, not armour).
Next (main session): upload FBX to Mixamo in Chrome, place markers, preview clips.
Run: blender -b --python Tools/troll2/troll_for_mixamo.py -- <in.glb> <out.fbx> <out.png> (ABSOLUTE paths).
