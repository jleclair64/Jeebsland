# Blender (background), 2026-12-08, agent creatures: the troll runt's walk from another Meshy rig's action (same 24-bone Meshy skeleton, bone names match).
# Args after "--": <out dir> <name>=<source glb>:<action>[:<hips scale>] ...   e.g. WalkW=Art/People/Townswoman/Townswoman_clips.glb:Walking_Woman
# The target is the runt's own Run_02 file (its rig); the source action is bound to it, every location key scaled by the runt/source hip-height ratio
# (the runt's legs are about two thirds of the source's), and the result is baked to A_TrollRunt_<name>.fbx for Unreal (trollrunt_walk_import.py).
import bpy, sys, os
import numpy as np
argv = sys.argv[sys.argv.index("--") + 1:]
OUT = argv[0]; os.makedirs(OUT, exist_ok=True)
RUNT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Art", "People", "TrollRunt", "TrollRunt_rigged.glb")

def import_arm(path):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=path)
    new = [o for o in bpy.data.objects if o not in before]
    arm = next(o for o in new if o.type == 'ARMATURE')
    for o in new:
        if o.type == 'MESH': bpy.data.objects.remove(o)
    return arm

def hips_z(arm):
    return float((arm.matrix_world @ arm.pose.bones["Hips"].head).z)

for spec in argv[1:]:
    name, rest = spec.split("=", 1)
    k = rest.lower().index(".glb:") + 4   # (2026-12-09: a Windows path has its own colon after the drive letter)
    parts = [rest[:k]] + rest[k + 1:].split(":")
    src_path, action = os.path.abspath(parts[0]), parts[1]
    bpy.ops.wm.read_factory_settings(use_empty=True)
    tgt = import_arm(RUNT); tgt.name = "Armature"
    bpy.context.scene.frame_set(0)
    th = hips_z(tgt)
    src = import_arm(src_path)
    sh_rest = hips_z(src)
    act = bpy.data.actions.get(action) or next((a for a in bpy.data.actions if action in a.name.split("|")), None)
    if act is None: raise RuntimeError("no action %s: %s" % (action, [a.name for a in bpy.data.actions]))
    # the source's own rest hips height (walk clips move the hips; the bind pose is the fair measure)
    bpy.context.view_layer.update()
    sh = hips_z(src)
    ratio = float(parts[2]) if len(parts) > 2 else th / sh
    print("RUNTWALK %s hips target %.3f source %.3f ratio %.3f" % (name, th, sh, ratio))
    # drop the source armature's own action link, bind the action to the target
    src.animation_data_clear()
    bpy.data.objects.remove(src)
    tgt.animation_data_create(); tgt.animation_data.action = act
    try:
        if act.slots: tgt.animation_data.action_slot = act.slots[0]
    except Exception: pass
    for a in list(bpy.data.actions):
        if a != act: bpy.data.actions.remove(a)
    # scale the location channels (bone offsets) to the runt's size
    fcs = []
    try:
        for layer in act.layers:
            for strip in layer.strips:
                for cb in strip.channelbags: fcs += list(cb.fcurves)
    except Exception:
        fcs = list(act.fcurves)
    n = 0
    for fc in fcs:
        if fc.data_path.endswith(".location"):
            for kp in fc.keyframe_points:
                kp.co[1] *= ratio; kp.handle_left[1] *= ratio; kp.handle_right[1] *= ratio
            fc.update(); n += 1
    print("RUNTWALK %s scaled %d location curves" % (name, n))
    # optional lift boost (4th field): the feet's swing is raised by (k-1) x their height over the lowest ankle, with two-bone IK on each leg
    # baked back to bone rotations: more clearance so the foot leaves the ground band quickly (the gait lab counts every low frame as planted)
    if len(parts) > 3:
        k = float(parts[3])
        bpy.context.view_layer.objects.active = tgt
        sc0 = bpy.context.scene; g0, g1 = int(act.frame_range[0]), int(act.frame_range[1])
        ank = {}
        for side in ("Left", "Right"):
            ank[side] = []
            for f in range(g0, g1 + 1):
                sc0.frame_set(f); ank[side].append(np.array(tgt.matrix_world @ tgt.pose.bones[side + "Foot"].head))
        zmin = min(min(p[2] for p in v) for v in ank.values())
        empties = {}
        for side in ("Left", "Right"):
            e = bpy.data.objects.new("T" + side, None); bpy.context.scene.collection.objects.link(e); empties[side] = e
            for i, f in enumerate(range(g0, g1 + 1)):
                p = ank[side][i].copy(); p[2] += (k - 1.0) * max(0.0, p[2] - zmin)
                e.location = p; e.keyframe_insert("location", frame=f)
            pb = tgt.pose.bones[side + "Leg"]
            c = pb.constraints.new('IK'); c.target = e; c.chain_count = 2; c.use_tail = True
        bpy.ops.object.mode_set(mode='POSE')
        bpy.ops.pose.select_all(action='SELECT')
        bpy.ops.nla.bake(frame_start=g0, frame_end=g1, only_selected=True, visual_keying=True, clear_constraints=True, use_current_action=True, bake_types={'POSE'})
        bpy.ops.object.mode_set(mode='OBJECT')
        for e in empties.values(): bpy.data.objects.remove(e)
        act = tgt.animation_data.action
        post = np.array([ (sc0.frame_set(f), np.array(tgt.matrix_world @ tgt.pose.bones["LeftFoot"].head))[1] for f in range(g0, g1 + 1)])
        pre = np.array(ank["Left"]); print("RUNTWALK ankle L pre z %.1f-%.1f y %.1f-%.1f x %.1f-%.1f ; post z %.1f-%.1f y %.1f-%.1f x %.1f-%.1f" % ((pre[:,2].min()*100, pre[:,2].max()*100, pre[:,1].min()*100, pre[:,1].max()*100, pre[:,0].min()*100, pre[:,0].max()*100) + (post[:,2].min()*100, post[:,2].max()*100, post[:,1].min()*100, post[:,1].max()*100, post[:,0].min()*100, post[:,0].max()*100)))
        print("RUNTWALK %s lift x%.2f baked" % (name, k))
    sc = bpy.context.scene
    f0, f1 = int(act.frame_range[0]), int(act.frame_range[1])
    sc.frame_start, sc.frame_end = f0, f1
    fps = sc.render.fps / sc.render.fps_base
    L, R, H = [], [], []
    for f in range(f0, f1 + 1):
        sc.frame_set(f)
        L.append(np.array(tgt.matrix_world @ tgt.pose.bones["LeftToeBase"].head)); R.append(np.array(tgt.matrix_world @ tgt.pose.bones["RightToeBase"].head)); H.append(np.array(tgt.matrix_world @ tgt.pose.bones["Hips"].head))
    L, R, H = np.array(L), np.array(R), np.array(H)
    v = [np.linalg.norm(((L if L[i, 2] < R[i, 2] else R)[i] - (L if L[i, 2] < R[i, 2] else R)[i - 1])[:2]) * fps for i in range(1, len(L))]
    print("RUNTWALK %s clip %.2f s, planted toe speed %.1f cm/s, hips z %.2f-%.2f, lowest toe %.1f cm" % (name, (f1 - f0) / fps, 100 * float(np.median(v)), H[:, 2].min(), H[:, 2].max(), 100 * float(min(L[:, 2].min(), R[:, 2].min()))))
    act.name = "A_TrollRunt_%s" % name; tgt.animation_data.action = act
    bpy.ops.object.select_all(action='DESELECT'); tgt.select_set(True); bpy.context.view_layer.objects.active = tgt
    bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, "A_TrollRunt_%s.fbx" % name), use_selection=True, object_types={"ARMATURE"}, add_leaf_bones=False,
                             bake_anim=True, bake_anim_use_all_bones=True, bake_anim_use_nla_strips=False, bake_anim_use_all_actions=False,
                             bake_anim_force_startend_keying=True, bake_anim_simplify_factor=0.0, apply_scale_options="FBX_SCALE_NONE", global_scale=1.0, apply_unit_scale=True,
                             axis_forward="-Y", axis_up="Z", mesh_smooth_type="OFF", colors_type="NONE", use_armature_deform_only=False, primary_bone_axis="Y", secondary_bone_axis="X", use_tspace=True, path_mode='STRIP')
print("RUNTWALK done")
