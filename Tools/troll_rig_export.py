# The playable troll's joints (2026-11-19): where each of the knight's 24 bones sits in the knight's rig and in the troll's (both Meshy rigs,
# the same 24 bones under different names), at their bind poses, in Blender's metres. FClipLib::GetTroll (KnightAnimatorTroll.cpp) reads it to
# give the knight's animator the troll's proportions; the knight's clips then play on the troll unchanged.
# Run: blender -b -P troll_rig_export.py -- <rigged knight.glb | old TrollRig.csv> <Troll_rigged.glb> <out csv>
# (2026-12-06, agent trollrig) The troll's joints are his drawn mesh's own bind pose (the same .glb SK_Troll is imported from), so the file
# matches SK_Troll exactly. What was wrong was not this file: Blender's axes are a MIRROR of ours, not a turn, and the game laid the file on
# us by a turn only, which put his knees and ankles in behind (FClipLib now fits with the mirror). Passing the old csv as the first
# argument keeps its knight columns (the chain-mail knight .glb is not in the project). Finger bones (troll_fingers.py) are not listed:
# the animator has no finger bones; TrollPose curls them on the drawn mesh.
import bpy, sys
a = sys.argv[sys.argv.index("--") + 1:]
KNIGHT, TROLL, OUT = a[0], a[1], a[2]
# knight bone (without "mixamorig:") -> troll bone
MAP = {"Hips": "Hips", "Spine": "Spine02", "Spine1": "Spine01", "Spine2": "Spine", "Neck": "neck", "Head": "Head", "HeadTop_End": "head_end", "headfront": "headfront"}
def joints(path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=path)
    arm = next(x for x in bpy.data.objects if x.type == "ARMATURE")
    return {b.name.replace("mixamorig:", ""): tuple(arm.matrix_world @ b.head_local) for b in arm.data.bones}
if KNIGHT.lower().endswith(".csv"):
    K = {}
    for line in open(KNIGHT):
        f = line.strip().split(",")
        if len(f) >= 8 and not f[0].startswith("#") and f[0] != "Bone": K[f[0]] = (float(f[1]), float(f[2]), float(f[3]))
else:
    K = joints(KNIGHT)
T = joints(TROLL)
rows = []
for k, p in K.items():
    t = MAP.get(k, k)
    if t not in T: print("TROLLRIG missing", t); continue
    q = T[t]
    rows.append("%s,%.4f,%.4f,%.4f,%s,%.4f,%.4f,%.4f\n" % (k, p[0], p[1], p[2], t, q[0], q[1], q[2]))
with open(OUT, "w", newline="\n") as f:
    f.write("Bone,KnightX,KnightY,KnightZ,TrollBone,TrollX,TrollY,TrollZ\n")
    f.write("# Made by Tools/troll_rig_export.py from the two rigs (Blender metres, +X the model's left, -Y its front, +Z up; a mirror of the game's axes, FClipLib fits it with the mirror). Don't edit by hand.\n")
    f.writelines(rows)
print("TROLLRIG wrote", OUT, len(rows), "bones")
