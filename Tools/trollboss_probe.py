# Blender (background): looks over the boss troll's Meshy files (Art/TrollBoss): each clip's action name, length and the path of the hands,
# head and hips (so the game can time its blows to the clip's own hit), and plain renders of the rigged model from four sides.
# Args after "--": <Art/TrollBoss dir> <out dir>
import bpy, sys, os, math
from mathutils import Vector
argv = sys.argv[sys.argv.index("--") + 1:]
SRC, OUT = argv[0], argv[1]
os.makedirs(OUT, exist_ok=True)
def fresh(path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=path)
    return next(o for o in bpy.data.objects if o.type == 'ARMATURE')
for k in ("idle", "walk", "walking", "running", "slam", "sweep", "roar", "death"):
    p = os.path.join(SRC, "TrollBoss_%s.glb" % k)
    if not os.path.exists(p): continue
    arm = fresh(p)
    sc = bpy.context.scene
    fps = sc.render.fps / sc.render.fps_base
    for act in bpy.data.actions:
        f0, f1 = int(act.frame_range[0]), int(act.frame_range[1])
        print("BOSSPROBE %s action '%s' frames %d..%d (%.2f s at %.0f fps)" % (k, act.name, f0, f1, (f1 - f0) / fps, fps))
        arm.animation_data_create(); arm.animation_data.action = act
        try:
            if act.slots: arm.animation_data.action_slot = act.slots[0]
        except Exception: pass
        rows = []
        for f in range(f0, f1 + 1):
            sc.frame_set(f)
            g = lambda b: arm.matrix_world @ arm.pose.bones[b].head
            rh, lh, hd, hp = g("RightHand"), g("LeftHand"), g("Head"), g("Hips")
            rows.append((f, rh, lh, hd, hp))
        step = max(1, len(rows) // 24)
        for i in range(0, len(rows), step):
            f, rh, lh, hd, hp = rows[i]
            print("BOSSPROBE %s f%03d t%.2f RH %.2f %.2f %.2f LH %.2f %.2f %.2f head %.2f %.2f %.2f hips %.2f %.2f %.2f" % (k, f, (f - f0) / fps, rh.x, rh.y, rh.z, lh.x, lh.y, lh.z, hd.x, hd.y, hd.z, hp.x, hp.y, hp.z))
        lo = min(rows, key=lambda r: min(r[1].z, r[2].z))
        print("BOSSPROBE %s lowest hand at t%.2f (z %.2f); hips travel %.2f m" % (k, (lo[0] - f0) / fps, min(lo[1].z, lo[2].z), (rows[-1][4] - rows[0][4]).length))
# renders
arm = fresh(os.path.join(SRC, "TrollBoss_rigged.glb"))
for o in list(bpy.data.objects):
    if o.type == 'MESH' and not any(m.type == 'ARMATURE' for m in o.modifiers): bpy.data.objects.remove(o)
print("BOSSPROBE bones: %s" % " ".join(b.name for b in arm.data.bones))
ms = [o for o in bpy.data.objects if o.type == 'MESH']
zs = [(o.matrix_world @ v.co) for o in ms for v in o.data.vertices]
print("BOSSPROBE mesh tris %d, x %.2f..%.2f y %.2f..%.2f z %.2f..%.2f" % (sum(len(p.vertices) - 2 for o in ms for p in o.data.polygons), min(v.x for v in zs), max(v.x for v in zs), min(v.y for v in zs), max(v.y for v in zs), min(v.z for v in zs), max(v.z for v in zs)))
for b in ("RightHand", "RightForeArm", "Head", "Hips", "LeftHand"):
    pb = arm.pose.bones[b]; h = arm.matrix_world @ pb.head; t = arm.matrix_world @ pb.tail
    print("BOSSPROBE rest %s head %.2f %.2f %.2f tail %.2f %.2f %.2f" % (b, h.x, h.y, h.z, t.x, t.y, t.z))
sc = bpy.context.scene
sc.render.engine = 'BLENDER_WORKBENCH'
sc.display.shading.light = 'STUDIO'; sc.display.shading.color_type = 'TEXTURE'
sc.render.resolution_x = 700; sc.render.resolution_y = 800
cam = bpy.data.objects.new("Cam", bpy.data.cameras.new("Cam")); sc.collection.objects.link(cam); sc.camera = cam
cam.data.lens = 60
mid = Vector((0, 0, (max(v.z for v in zs) + min(v.z for v in zs)) / 2))
for name, ang in (("front", -90), ("right", 180), ("back", 90), ("left", 0), ("q", -50)):
    a = math.radians(ang); d = 7.5
    cam.location = mid + Vector((math.cos(a) * d, math.sin(a) * d, 0.4))
    cam.rotation_euler = (mid - cam.location).to_track_quat('-Z', 'Y').to_euler()
    sc.render.filepath = os.path.join(OUT, "probe_%s.png" % name)
    bpy.ops.render.render(write_still=True)
print("BOSSPROBE done")
