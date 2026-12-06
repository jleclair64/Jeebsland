# The troll's finger bones (2026-12-06, agent trollrig; owner: "add finger bones so his hands can wrap around the club, sack and rock").
# Meshy's rig has no fingers: each hand was one bone, the fingers sculpted half curled. This adds per hand a thumb (2 bones + tip) and the
# four fingers as one group (2 bones + tip), parented to the hand, and moves the hand's skin weight onto them by where each vertex is.
# Called by people_export.py for the Troll (add(arm, meshes)); run alone it renders the hands opened and closed to check the weights:
#   blender -b -P troll_fingers.py -- <Troll_rigged.glb> <out picture prefix>
# Joint places were read off the mesh (Blender metres, the right hand; the left is its mirror in X): the hand's vertices sliced every 5 cm.
import bpy, math
from mathutils import Vector, Matrix

# the right hand's chains: base, middle, tip (Blender: +X his left, -Y his front, +Z up)
THUMB = [Vector((-0.668, -0.075, 1.045)), Vector((-0.650, -0.190, 0.985)), Vector((-0.630, -0.295, 0.935))]
FING = [Vector((-0.755, -0.015, 0.895)), Vector((-0.745, -0.125, 0.770)), Vector((-0.735, -0.300, 0.840))]


def ss(a, b, x):
    t = min(1.0, max(0.0, (x - a) / (b - a)))
    return t * t * (3 - 2 * t)


def chains(side):
    s = 1.0 if side == "Right" else -1.0
    m = lambda v: Vector((v.x * s, v.y, v.z))
    return [m(v) for v in THUMB], [m(v) for v in FING]


def seg_t(p, a, b):
    d = b - a
    return max(0.0, min(1.0, (p - a).dot(d) / d.length_squared))


def add(arm, meshes):
    bpy.context.view_layer.objects.active = arm
    for o in bpy.context.view_layer.objects: o.select_set(o == arm)
    bpy.ops.object.mode_set(mode='EDIT')
    eb = arm.data.edit_bones
    inv = arm.matrix_world.inverted()
    for side in ("Right", "Left"):
        th, fi = chains(side)
        hand = eb[side + "Hand"]
        for name, ch in (("Thumb", th), ("Fingers", fi)):
            parent = hand
            for i in range(3):
                b = eb.new("%sHand%s%d" % (side, name, i + 1))
                b.head = inv @ ch[i]
                tip = ch[i + 1] if i < 2 else ch[2] + (ch[2] - ch[1]).normalized() * 0.04
                b.tail = inv @ tip
                b.roll = 0.0
                b.parent = parent
                b.use_connect = False
                b.use_deform = i < 2
                parent = b
    bpy.ops.object.mode_set(mode='OBJECT')
    n = {}
    for o in meshes:
        mw = o.matrix_world
        for side in ("Right", "Left"):
            s = 1.0 if side == "Right" else -1.0
            th, fi = chains(side)
            hg = o.vertex_groups.get(side + "Hand")
            if hg is None: continue
            gs = {k: o.vertex_groups.get(k) or o.vertex_groups.new(name=k) for k in
                  ("%sHand%s%d" % (side, a, i) for a in ("Thumb", "Fingers") for i in (1, 2))}
            for v in o.data.vertices:
                wh = next((g.weight for g in v.groups if g.group == hg.index), 0.0)
                if wh <= 1e-4: continue
                p = mw @ v.co
                x = p.x * s   # (in the right hand's terms)
                # thumb: the inner side (toward his middle), ahead of the palm, above the finger tips
                t = ss(-0.700, -0.680, x) * ss(-0.055, -0.115, p.y) * ss(0.875, 0.905, p.z)
                # fingers: below the knuckles, outside the thumb
                f = ss(0.925, 0.865, p.z) * (1.0 - t)
                if t + f <= 1e-4: continue
                # along each chain: the first bone near its base, the second past the middle joint (blended over 4 cm)
                def split(ch):
                    d0 = (p - (ch[0] + (ch[1] - ch[0]) * seg_t(p, ch[0], ch[1]))).length
                    d1 = (p - (ch[1] + (ch[2] - ch[1]) * seg_t(p, ch[1], ch[2]))).length
                    k = ss(-0.02, 0.02, d0 - d1)   # (1: nearer the second bone)
                    return 1.0 - k, k
                rest = wh * (1.0 - t - f)
                t1, t2 = split(th); f1, f2 = split(fi)
                hg.add([v.index], rest, 'REPLACE') if rest > 1e-4 else hg.remove([v.index])
                for k, w in (("Thumb1", t * t1), ("Thumb2", t * t2), ("Fingers1", f * f1), ("Fingers2", f * f2)):
                    if w * wh > 1e-4:
                        gs[side + "Hand" + k].add([v.index], w * wh, 'REPLACE'); n[side + k] = n.get(side + k, 0) + 1
    print("PEOPLE TROLLFINGERS added 12 bones; vertices per new bone:", n)


if __name__ == "__main__":
    import sys
    a = sys.argv[sys.argv.index("--") + 1:]
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=a[0])
    for o in list(bpy.data.objects):
        if o.type == 'MESH' and not o.vertex_groups: bpy.data.objects.remove(o)
    arm = next(o for o in bpy.data.objects if o.type == 'ARMATURE')
    meshes = [o for o in bpy.data.objects if o.type == 'MESH']
    add(arm, meshes)
    sc = bpy.context.scene
    sc.render.engine = "BLENDER_WORKBENCH"; sc.render.resolution_x = sc.render.resolution_y = 500
    sc.display.shading.light = "STUDIO"; sc.display.shading.color_type = "TEXTURE"
    cam = bpy.data.objects.new("c", bpy.data.cameras.new("c")); sc.collection.objects.link(cam); sc.camera = cam
    cam.data.type = "ORTHO"; cam.data.ortho_scale = 0.55
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode='POSE')
    for label, ang in (("open", -25.0), ("rest", 0.0), ("shut", 30.0)):
        for side in ("Right", "Left"):
            th, fi = chains(side)
            ax_f = (fi[1] - fi[0]).cross(fi[2] - fi[1]).normalized()
            ax_t = (th[1] - th[0]).cross(fi[1] - th[0]).normalized()
            for k, ax, mul in (("Fingers1", ax_f, 1.0), ("Fingers2", ax_f, 1.0), ("Thumb1", ax_t, 0.6), ("Thumb2", ax_t, 0.6)):
                pb = arm.pose.bones[side + "Hand" + k]
                loc_ax = (arm.matrix_world.to_3x3() @ pb.bone.matrix_local.to_3x3()).inverted() @ ax
                pb.rotation_mode = 'QUATERNION'
                pb.rotation_quaternion = Matrix.Rotation(math.radians(ang * mul), 4, loc_ax).to_quaternion()
        bpy.context.view_layer.update()
        for side, cx in (("R", -0.72), ("L", 0.72)):
            tgt = Vector((cx, -0.12, 0.93))
            for view, d in (("front", (0, -1, 0)), ("out", (1 if cx > 0 else -1, 0, 0)), ("in", (-1 if cx > 0 else 1, -0.4, 0)), ("below", (0.01, -0.2, -1))):
                cam.location = tgt + Vector(d).normalized() * 3
                cam.rotation_euler = (tgt - cam.location).to_track_quat('-Z', 'Y').to_euler()
                sc.render.filepath = "%s_%s_%s_%s.png" % (a[1], side, label, view)
                bpy.ops.render.render(write_still=True)
