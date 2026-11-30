# The wizard for Unreal (2026-11-21, agent wizard): his two Meshy bodies (the plain-clothes base and the robed one, each rigged by Meshy), his hat and his
# spell book, as ONE skinned mesh on the KNIGHT's own 24-bone skeleton, so he has exactly the knight's dimensions and plays the knight's moves as they are.
#
# How a Meshy body gets onto the knight's bones: Meshy's rig has the same 24 bones under other names (as the troll's, Tools/troll_rig_export.py). Each point is
# moved by its bones' offsets (knight joint minus wizard joint, eased along each bone toward the next joint, mixed by the point's weights), which lays the
# wizard's joints exactly on the knight's; then the weights are renamed to the knight's bones.
#
# Material slots (FKnightAnimator shows and hides them, KnightAnimatorWizard.cpp):
#   Wiz_BaseUpper  the plain-clothes man above the boot line (his "naked" look)      Wiz_BaseFeet  his socks and ankle boots
#   Wiz_RobeUpper  the robed man above the boot line (worn robe: replaces BaseUpper) Wiz_RobeFeet  the tall wizard boots (worn boots: replaces BaseFeet)
#   Wiz_HatBase / Wiz_HatRobe    the hat, fitted to each head       Wiz_BookBase / Wiz_BookRobe   the spell book on his belt, fitted to each outfit
# A worn piece replaces what is under it rather than covering it, so nothing can show through.
# Writes <out>\SK_Wizard.fbx, T_Wiz_<Base|Robe|Hat|Book>_<Base|MR|Normal>.png and preview pictures wizard_<look>_<side>.png.
# Run: blender -b -P wizard_export.py -- <rigged knight.glb> <Art\Wizard folder> <output folder>
import bpy, sys, os, math
from mathutils import Vector, Matrix

a = sys.argv[sys.argv.index("--") + 1:]
KNIGHT, ART, OUT = a[0], a[1], a[2]
os.makedirs(OUT, exist_ok=True)
TEX = 2048
ZCUT = {"Base": 0.345, "Robe": 0.345}    # (m) the boot line on each body: below it is the Feet slot
HAND_SCALE = 0.8      # his hands, about the wrist (Meshy drew them big)
HAT_WIDTH = 0.56      # (m) the brim's width on his head (owner 2026-11-22: "about 30% smaller", was 0.80)
HAT_DROP = 0.085     # (m) how far the brim's plane sits under the top of his head
HAT_YAW = 0.0         # (degrees) turns the hat about the upright
HAT_TILT = -8.0       # (degrees) tips it back
BOOK_LONG = 0.25      # (m) the book's long side
BOOK_AT = 140.0       # (degrees round his waist from straight ahead, toward his left: behind the left hip, clear of the swinging arm)
BOOK_Z = 0.90         # (m) its middle's height
# Meshy's bone -> the knight's (without "mixamorig:")
NAME = {"Spine02": "Spine", "Spine01": "Spine1", "Spine": "Spine2", "neck": "Neck", "head_end": "HeadTop_End"}
NEXT = {"Hips": "Spine", "Spine": "Spine1", "Spine1": "Spine2", "Spine2": "Neck", "Neck": "Head"}
for s in ("Left", "Right"):
    NEXT.update({s + "Shoulder": s + "Arm", s + "Arm": s + "ForeArm", s + "ForeArm": s + "Hand", s + "UpLeg": s + "Leg", s + "Leg": s + "Foot", s + "Foot": s + "ToeBase"})

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=KNIGHT)
arm = next(x for x in bpy.data.objects if x.type == "ARMATURE")
for x in [o for o in bpy.data.objects if o.type == "MESH"]: bpy.data.objects.remove(x)
for act in list(bpy.data.actions): bpy.data.actions.remove(act)
arm.name = "Armature"
arm.data.pose_position = "REST"; bpy.context.view_layer.update()
K = {b.name.replace("mixamorig:", ""): arm.matrix_world @ b.head_local for b in arm.data.bones}

def tex_kind(mat, node):
    for l in mat.node_tree.links:
        if l.from_node != node: continue
        if l.to_socket.name == "Base Color": return "Base"
        if l.to_node.type == "NORMAL_MAP": return "Normal"
        if l.to_node.type in ("SEPARATE_COLOR", "SEPRGB", "SEPARATE_RGB") or l.to_socket.name in ("Metallic", "Roughness"): return "MR"
    return None

def save_pics(ob, tag):
    mat = ob.material_slots[0].material
    for n in mat.node_tree.nodes:
        if n.type != "TEX_IMAGE" or not n.image: continue
        kind = tex_kind(mat, n)
        if not kind: continue
        c = n.image.copy(); c.scale(TEX, TEX)
        if kind == "Base" and tag in NAVY_ON: navy(c)
        c.filepath_raw = os.path.join(OUT, "T_Wiz_%s_%s.png" % (tag, kind)); c.file_format = "PNG"; c.save()
        bpy.data.images.remove(c)
    return mat

NAVY_ON = ("Robe", "Hat")   # (owner 2026-11-22: "less bright blue, somewhere between this current color and navy blue. Keep the gold trim.")
NAVY_HUE = (185.0, 265.0)   # (degrees) the blues that are darkened; the gold trim (about 40) and the skin are left as they are
NAVY_VAL, NAVY_SAT = 0.50, 1.10
def navy(img):
    import numpy as np
    px = np.empty(len(img.pixels), dtype=np.float32); img.pixels.foreach_get(px)
    a = px.reshape(-1, 4); rgb = a[:, :3]
    mx = rgb.max(1); mn = rgb.min(1); d = mx - mn; dd = np.maximum(d, 1e-6)
    r, g, b = rgb[:, 0], rgb[:, 1], rgb[:, 2]
    h = np.where(d < 1e-6, 0, np.where(mx == r, ((g - b) / dd) % 6, np.where(mx == g, (b - r) / dd + 2, (r - g) / dd + 4))) * 60.0
    s = np.where(mx > 0, d / np.maximum(mx, 1e-6), 0)
    # eased in over the hue and saturation edges so no seam shows where blue meets grey or purple
    e = np.clip(np.minimum(h - NAVY_HUE[0], NAVY_HUE[1] - h) / 15.0, 0, 1) * np.clip((s - 0.18) / 0.1, 0, 1)
    v2 = mx * (1 - (1 - NAVY_VAL) * e); s2 = np.minimum(1, s * (1 + (NAVY_SAT - 1) * e))
    nmin = v2 * (1 - s2); frac = np.where(d[:, None] > 1e-6, (rgb - mn[:, None]) / dd[:, None], 0)
    rgb[:] = nmin[:, None] + frac * (v2 - nmin)[:, None]
    img.pixels.foreach_set(a.ravel())
    print("WIZ navy on %s: %.0f%% of pixels" % (img.name, 100.0 * (e > 0.5).mean()))

def flatten(ob):
    """The mesh in world space, with no parent."""
    M = ob.matrix_world.copy()
    ob.parent = None
    for m in list(ob.modifiers): ob.modifiers.remove(m)
    ob.data.transform(M); ob.matrix_world = Matrix.Identity(4)
    ob.data.update()

def bind(ob):
    ob.data.transform(arm.matrix_world.inverted()); ob.data.update()   # (the knight rig carries a scale: its meshes live in its own space)
    ob.parent = arm; ob.matrix_parent_inverse.identity(); ob.matrix_basis.identity()
    m = ob.modifiers.new("Armature", "ARMATURE"); m.object = arm

def split_slots(ob, mat, names, pick):
    ob.data.materials.clear()
    for n in names:
        m = mat.copy(); m.name = n; ob.data.materials.append(m)
    cnt = [0] * len(names)
    for p in ob.data.polygons:
        p.material_index = pick(p); cnt[p.material_index] += 1
    print("WIZ slots", dict(zip(names, cnt)))

ARM_PIT = 0.06    # (m) torso points this far in from the upper arm's line lose its weights, eased over ARM_EASE
ARM_EASE = 0.07
SHARD_INNER, SHARD_NEAR, SHARD_RINGS = 0.27, 0.012, 3   # (m, m, times)
HAND_DOWN, HAND_RADIUS, HAND_INNER = 0.10, 0.13, 0.31
LEFTOVER_INNER = 0.26   # (m) hand leftovers lie this far or more out from his middle; the robe's side stays inside   # (m) the palm's middle under the wrist, how far round it fingers reach, and how far out from his middle a finger point lies (the robe stays inside)
def clean_weights(ob, gname):
    """(2026-11-22, owner: "the hands stretch out when he's running", "the armpit seems to stretch out", the open hand "stiff orange spikes".)
    Meshy's auto-rig bled weights across parts that touch in its A-pose: fingers and wrists follow the thigh (the hand hangs at the hip),
    the robe's sides follow the hand, and the torso's side 20-30 cm under the armpit follows the upper arm. Each point is first given to
    its own limb (the arm chain or the leg chain, by which holds more of it) and loses the other chain's weights; then torso points
    inside the upper arm's line lose the arm's weights to the rest (the chest if nothing is left)."""
    idx = {}
    for g in ob.vertex_groups: idx.setdefault(gname[g.index], g.index)
    chest = idx.get("Spine2")
    changed = 0
    for sd in ("Left", "Right"):
        arm = {sd + b for b in ("Arm", "ForeArm", "Hand")}
        leg = {sd + b for b in ("UpLeg", "Leg", "Foot", "ToeBase")} | {"Hips"}
        sgn = -1.0 if sd == "Right" else 1.0
        a0, a1 = K[sd + "Arm"], K[sd + "ForeArm"]
        for v in ob.data.vertices:
            w = {gname[g.group]: g.weight for g in v.groups if g.weight > 0}
            A = sum(x for b, x in w.items() if b in arm); L = sum(x for b, x in w.items() if b in leg)
            if A <= 0: continue
            drop = {}
            if L > 0:
                kill = leg if A >= L else arm
                drop = {b: 0.0 for b in w if b in kill}
            # the torso under the armpit: points nearer the body's middle than the upper arm's line (at their height) are the body's, not the arm's
            if a1.z < v.co.z < a0.z - 0.03:
                t = (a0.z - v.co.z) / max(a0.z - a1.z, 1e-6)
                inside = (a0.x + (a1.x - a0.x) * t) * sgn - v.co.x * sgn - ARM_PIT
                if inside > 0:
                    keep = max(0.0, 1.0 - inside / ARM_EASE)
                    for b in w:
                        if b in arm and b not in drop: drop[b] = w[b] * keep
            if not drop: continue
            lost = sum(w[b] - x for b, x in drop.items())
            for b, x in drop.items():
                if x <= 0: ob.vertex_groups[idx[b]].remove([v.index])
                else: ob.vertex_groups[idx[b]].add([v.index], x, "REPLACE")
            if sum(x for b, x in w.items() if b not in drop) + sum(drop.values()) < 1e-3 and chest is not None:
                ob.vertex_groups[chest].add([v.index], max(lost, 1e-3), "ADD")
            changed += 1
    print("WIZ weights cleaned on", changed, "points")
    # finger tips Meshy weighted to the thigh they touched go back to the hand: points round the palm, out past the robe
    moved = 0
    for sd in ("Left", "Right"):
        h0 = K[sd + "Hand"]; palm = h0 - Vector((0, 0, HAND_DOWN)); out = 1.0 if sd == "Left" else -1.0
        hi = idx.get(sd + "Hand"); fi = idx.get(sd + "ForeArm")
        for v in ob.data.vertices:
            if v.co.x * out < HAND_INNER: continue
            # (round the palm, and up the sleeve's cuff above the wrist: the first in-game pictures showed cuff and finger shards left on the belt)
            cuff = h0.z < v.co.z < h0.z + 0.12 and abs(v.co.y - h0.y) < 0.12
            if not cuff and (v.co.z > h0.z + 0.02 or (v.co - palm).length > HAND_RADIUS): continue
            w = {gname[g.group]: g.weight for g in v.groups if g.weight > 0}
            if sum(x for b, x in w.items() if b in (sd + "UpLeg", sd + "Leg", "Hips", "Spine")) <= 0.5 * sum(w.values()): continue   # (only the strays the leg had taken)
            for g in list(v.groups): ob.vertex_groups[g.group].remove([v.index])
            ob.vertex_groups[fi if cuff else hi].add([v.index], 1.0, "REPLACE"); moved += 1
    print("WIZ finger points back on the hands:", moved)
    # (2026-11-22, the second in-game pictures: shards of the cuffs and finger tips still hung at his hips when the arms moved.) Leg points out past
    # the robe that lie on an arm point's surface (within SHARD_NEAR) take that point's weights, a few rings out from the arm.
    from mathutils import kdtree
    for ring in range(SHARD_RINGS):
        arm_pts = [v for v in ob.data.vertices if sum(g.weight for g in v.groups if gname[g.group].endswith(("ForeArm", "Hand"))) > 0.5 * max(sum(g.weight for g in v.groups), 1e-6)]
        kd = kdtree.KDTree(len(arm_pts))
        for i, v in enumerate(arm_pts): kd.insert(v.co, i)
        kd.balance()
        took = 0
        for v in ob.data.vertices:
            if abs(v.co.x) < SHARD_INNER or v.co.z < 0.6 or v.co.z > 1.15: continue
            w = {gname[g.group]: g.weight for g in v.groups if g.weight > 0}
            tot = max(sum(w.values()), 1e-6)
            if sum(x for b, x in w.items() if b.endswith(("ForeArm", "Hand"))) > 0.5 * tot: continue
            co, i, d = kd.find(v.co)
            if i is None or d > SHARD_NEAR: continue
            src = arm_pts[i]
            for g in list(v.groups): ob.vertex_groups[g.group].remove([v.index])
            for g in src.groups: ob.vertex_groups[g.group].add([v.index], g.weight, "REPLACE")
            took += 1
        print("WIZ shard points back on the arms, ring", ring, ":", took)
        if not took: break
    for v in ob.data.vertices:   # (what was taken away is shared out among what is left: every point's weights add up to one again)
        tot = sum(g.weight for g in v.groups)
        if 0 < tot and abs(tot - 1.0) > 1e-3:
            for g in v.groups: g.weight /= tot
    # Meshy fused each hand to the thigh it rested on: triangles bridging a hand/arm point and a leg point stretch into long spikes when
    # either moves. Those bridges are cut out (they lie hidden where hand meets robe in the rest pose).
    cls = []
    for v in ob.data.vertices:
        w = {gname[g.group]: g.weight for g in v.groups if g.weight > 0}
        tot = max(sum(w.values()), 1e-6); c = 0
        for i, sd in enumerate(("Left", "Right")):
            if sum(x for b, x in w.items() if b in (sd + "ForeArm", sd + "Hand")) / tot > 0.5: c = 1 + i
            if sum(x for b, x in w.items() if b in (sd + "UpLeg", sd + "Leg", "Hips")) / tot > 0.5: c = 3 + i
        cls.append(c)
    import bmesh
    bm = bmesh.new(); bm.from_mesh(ob.data)
    cut = [f for f in bm.faces if len({cls[v.index] for v in f.verts} & {1, 2}) and len({cls[v.index] for v in f.verts} & {3, 4})]
    # (they are cut out, not copied onto the robe: copies kept the hand's picture and hung at his hips as cuff and finger shards when the arms moved;
    # the few small holes left lie where the hand rested, under it at rest)
    bmesh.ops.delete(bm, geom=cut, context="FACES_ONLY")
    bm.to_mesh(ob.data); bm.free(); ob.data.update()
    print("WIZ hand-to-thigh bridges cut:", len(cut))
    # (2026-11-22, round 5: cuff and finger bits still hung at his hips.) Once the bridges are cut, leg-weighted points that lie in the hand's
    # rest space (round the palm or up the cuff, out past the robe's side) are the hand's leftovers, chosen by weights and place rather than by
    # piece size (a size rule took the sleeves too). Giving them the hand's weights stretched them into strips (they join leg faces), so
    # every face touching one is cut out.
    arm_pts = [v for v in ob.data.vertices if cls[v.index] in (1, 2)]
    kd = kdtree.KDTree(len(arm_pts))
    for i, v in enumerate(arm_pts): kd.insert(v.co, i)
    kd.balance()
    back = {"Left": 0, "Right": 0}; left = set()
    for sd, c in (("Left", 3), ("Right", 4)):
        h0 = K[sd + "Hand"]; palm = h0 - Vector((0, 0, HAND_DOWN)); out = 1.0 if sd == "Left" else -1.0
        for v in ob.data.vertices:
            if cls[v.index] != c or v.co.x * out < LEFTOVER_INNER: continue
            cuff = h0.z - 0.02 < v.co.z < h0.z + 0.22 and abs(v.co.y - h0.y) < 0.15
            if not cuff and (v.co - palm).length > HAND_RADIUS * 1.9: continue
            co, i, d = kd.find(v.co)
            if i is None or d > 0.12: continue
            left.add(v.index); back[sd] += 1
    bm = bmesh.new(); bm.from_mesh(ob.data)
    gone = [f for f in bm.faces if any(v.index in left for v in f.verts)]
    bmesh.ops.delete(bm, geom=gone, context="FACES_ONLY")
    bm.to_mesh(ob.data); bm.free(); ob.data.update()
    print("WIZ hand leftovers cut:", back, "points,", len(gone), "faces")

LINER_IN, SHARD_MAX = 0.015, 12   # (m the lining sits inside the robe, faces in a floating bit)
LINER_Z = (0.48, 1.04)            # (m) the band of the skirt and hips the lining covers
def hip_liner(ob, gname):
    """(2026-11-29, owner: the hole at the robe's right hip.) Cutting the hand-to-thigh bridges left open rings round each hand's rest spot
    that no fill closes cleanly. Instead a lining is built behind each side of the skirt: a grid round the hips, each point cast in onto the
    robe (points that fall through a hole take their neighbours' depth), set LINER_IN inside it and given the nearest robe point's picture spot
    and weights, so it moves with the robe and any gap shows robe cloth. Tiny floating bits (no point shared with the rest) are removed."""
    import bmesh
    from mathutils import kdtree
    from mathutils.bvhtree import BVHTree
    bm = bmesh.new(); bm.from_mesh(ob.data); bm.verts.ensure_lookup_table(); bm.faces.ensure_lookup_table()
    dl = bm.verts.layers.deform.verify(); uvl = bm.loops.layers.uv.active
    # floating bits: small pieces whose every point lies clear of every other piece (seam copies share exact spots, so they stay)
    isl_of = {}; isles = []
    for f in bm.faces:
        if f.index in isl_of: continue
        isl = []; st = [f]; isl_of[f.index] = len(isles)
        while st:
            g = st.pop(); isl.append(g)
            for e in g.edges:
                for h in e.link_faces:
                    if h.index not in isl_of: isl_of[h.index] = len(isles); st.append(h)
        isles.append(isl)
    vis = {}
    for k, isl in enumerate(isles):
        for f in isl:
            for v in f.verts: vis.setdefault(v.index, set()).add(k)
    kd = kdtree.KDTree(len(bm.verts))
    for v in bm.verts: kd.insert(v.co, v.index)
    kd.balance()
    shards = []
    for k, isl in enumerate(isles):
        if len(isl) > SHARD_MAX: continue
        pts = {v for f in isl for v in f.verts}
        if all(all(k in vis.get(i, ()) for (_, i, _) in kd.find_range(v.co, 0.004)) for v in pts): shards += isl
    bmesh.ops.delete(bm, geom=shards, context="FACES")
    bm.verts.ensure_lookup_table(); bm.faces.ensure_lookup_table()
    # cuff slivers: robe-weighted faces round the hand's rest spot that still carry the sleeve cuff's picture (gold strips stuck on the skirt)
    armw = lambda v: sum(w for g, w in v[dl].items() if any(s in gname.get(g, "") for s in ("ForeArm", "Hand"))) > 0.5
    spots = [K[sd + "Hand"] - Vector((0, 0, HAND_DOWN)) for sd in ("Left", "Right")]
    cuff_uv = [l[uvl].uv.copy() for f in bm.faces if all(armw(v) for v in f.verts) for l in f.loops]
    ku = kdtree.KDTree(max(len(cuff_uv), 1))
    for i, u in enumerate(cuff_uv): ku.insert((u.x, u.y, 0), i)
    ku.balance()
    sliv = []
    for f in bm.faces:
        c = f.calc_center_median()
        if min((c - p).length for p in spots) > 0.32 or any(armw(v) for v in f.verts): continue
        u = sum((l[uvl].uv for l in f.loops), Vector((0, 0))) / len(f.loops)
        if cuff_uv and ku.find((u.x, u.y, 0))[2] < 0.004: sliv.append(f)
    bmesh.ops.delete(bm, geom=sliv, context="FACES")
    print("WIZ cuff slivers on the skirt removed:", len(sliv), "faces")
    bm.verts.ensure_lookup_table(); bm.faces.ensure_lookup_table()
    bq = bm.copy(); dq = bq.verts.layers.deform.verify()
    armish = lambda v: sum(w for g, w in v[dq].items() if any(s in gname.get(g, "") for s in ("Arm", "Hand"))) > 0.3
    bmesh.ops.delete(bq, geom=[f for f in bq.faces if any(armish(v) for v in f.verts)], context="FACES")
    bvh = BVHTree.FromBMesh(bq); bq.free()
    vpos = [v.co.copy() for v in bm.verts]
    kd = kdtree.KDTree(len(vpos))
    for i, c in enumerate(vpos): kd.insert(c, i)
    kd.balance()
    uv_at = {}
    for f in bm.faces:
        for l in f.loops: uv_at.setdefault(l.vert.index, l[uvl].uv.copy())
    cy = K["Hips"].y
    # the lining takes one plain spot of robe cloth (the skirt's side above the hands' rest, plain blue), not a patchwork of nearby picture spots
    a = math.radians(200.0); d = Vector((math.cos(a), math.sin(a), 0)); hit = bvh.ray_cast(Vector((0, cy, 0.90)) + d, -d, 1.0)
    plain = uv_at.get(kd.find(hit[0])[1]) if hit[0] is not None else None
    wts =[list(v[dl].items()) for v in bm.verts]
    made = 0; newf = []
    for sd, a0 in (("Right", 180.0), ("Left", 0.0)):
        A = [math.radians(a0 + d) for d in range(-72, 73, 4)]
        Z = [LINER_Z[0] + i * 0.02 for i in range(int((LINER_Z[1] - LINER_Z[0]) / 0.02) + 1)]
        R = [[None] * len(A) for _ in Z]
        for zi, z in enumerate(Z):
            for ai, a in enumerate(A):
                d = Vector((math.cos(a), math.sin(a), 0)); c = Vector((0, cy, z))
                hit = bvh.ray_cast(c + d * 1.0, -d, 1.0)
                if hit[0] is not None: R[zi][ai] = (hit[0] - c).length
        # through a hole the ray reaches something deeper (or nothing): such points take the depth of their neighbours
        for _ in range(3):
            for zi in range(len(Z)):
                for ai in range(len(A)):
                    nb = [R[zz][aa] for zz in (zi - 2, zi, zi + 2) for aa in (ai - 2, ai, ai + 2) if 0 <= zz < len(Z) and 0 <= aa < len(A) and R[zz][aa]]
                    if not nb: continue
                    nb.sort(); med = nb[len(nb) // 2]
                    if R[zi][ai] is None or abs(R[zi][ai] - med) > 0.03: R[zi][ai] = med
        grid = [[None] * len(A) for _ in Z]
        for zi, z in enumerate(Z):
            for ai, a in enumerate(A):
                if R[zi][ai] is None: continue
                d = Vector((math.cos(a), math.sin(a), 0))
                co = Vector((0, cy, z)) + d * (R[zi][ai] - LINER_IN)
                nv = bm.verts.new(co)
                _, i, _ = kd.find(co)
                for g, w in wts[i]: nv[dl][g] = w
                grid[zi][ai] = (nv, plain if plain is not None else uv_at.get(i))
        for zi in range(len(Z) - 1):
            for ai in range(len(A) - 1):
                q = [grid[zi][ai], grid[zi][ai + 1], grid[zi + 1][ai + 1], grid[zi + 1][ai]]
                if any(x is None for x in q): continue
                f = bm.faces.new([x[0] for x in q] if sd == "Left" else [x[0] for x in reversed(q)])
                f.material_index = 0
                for l, x in zip(f.loops, q if sd == "Left" else list(reversed(q))):
                    if x[1] is not None: l[uvl].uv = x[1]
                made += 1; newf.append(f)
    bm.normal_update()
    for f in newf:
        c = f.calc_center_median(); out = Vector((c.x, c.y - cy, 0))
        if f.normal.dot(out) < 0: f.normal_flip()
    bm.to_mesh(ob.data); bm.free(); ob.data.update()
    print("WIZ hip lining:", made, "faces;", len(shards), "floating shard faces removed")

def body(tag):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=os.path.join(ART, "wizard_%s_rigged.glb" % ("base" if tag == "Base" else "robed")))
    new = [o for o in bpy.data.objects if o not in before]
    rig = next(o for o in new if o.type == "ARMATURE")
    ob = max((o for o in new if o.type == "MESH"), key=lambda o: len(o.data.vertices))
    rig.data.pose_position = "REST"; bpy.context.view_layer.update()
    W = {NAME.get(b.name, b.name): rig.matrix_world @ b.head_local for b in rig.data.bones}
    miss = [k for k in K if k not in W]
    if miss: print("WIZ", tag, "bones the Meshy rig lacks:", miss)
    flatten(ob)
    d = {k: K[k] - W[k] for k in K if k in W}
    print("WIZ", tag, "largest joint move (cm):", max((round(v.length * 100, 1), k) for k, v in d.items()))
    gname = {g.index: NAME.get(g.name, g.name) for g in ob.vertex_groups}
    for v in ob.data.vertices:
        off = Vector(); tot = 0.0
        for g in v.groups:
            b = gname[g.group]
            if b not in d or g.weight <= 0: continue
            o = d[b]; c = NEXT.get(b)
            if c and c in d:
                ab = W[c] - W[b]
                t = max(0.0, min(1.0, (v.co - W[b]).dot(ab) / max(ab.dot(ab), 1e-9)))
                o = d[b].lerp(d[c], t)
            off += o * g.weight; tot += g.weight
        if tot > 0: v.co += off / tot
    clean_weights(ob, gname)
    if tag == "Robe" and os.environ.get("WIZ_NOLINER") != "1": hip_liner(ob, gname)
    # (owner, 2026-11-22: "huge hands ... 20% smaller") each hand drawn in toward its wrist, by how much of the point follows the hand bone
    for v in ob.data.vertices:
        tot = sum(g.weight for g in v.groups)
        if tot <= 0: continue
        for sd in ("Left", "Right"):
            h = sum(g.weight for g in v.groups if gname[g.group] == sd + "Hand") / tot
            if h > 0: v.co = K[sd + "Hand"] + (v.co - K[sd + "Hand"]) * (1.0 + (HAND_SCALE - 1.0) * h)
    for g in ob.vertex_groups: g.name = "mixamorig:" + NAME.get(g.name, g.name)
    for o in new:
        if o is not ob: bpy.data.objects.remove(o)
    mat = save_pics(ob, tag)
    zc = ZCUT[tag]
    # a clean edge at the boot line: the mesh is cut there, so the two slots part along a level ring, not a ragged row of triangles
    import bmesh
    bm = bmesh.new(); bm.from_mesh(ob.data)
    bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], dist=1e-5, plane_co=(0, 0, zc), plane_no=(0, 0, 1))
    bm.to_mesh(ob.data); bm.free(); ob.data.update()
    split_slots(ob, mat, ["Wiz_%sUpper" % tag, "Wiz_%sFeet" % tag], lambda p: 1 if p.center.z < zc else 0)
    ob.name = "Wiz" + tag
    return ob

def prop(file, tag):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=os.path.join(ART, file))
    new = [o for o in bpy.data.objects if o not in before]
    ob = max((o for o in new if o.type == "MESH"), key=lambda o: len(o.data.vertices))
    flatten(ob)
    for o in new:
        if o is not ob: bpy.data.objects.remove(o)
    save_pics(ob, tag)
    return ob

def weight_all(ob, bone):
    g = ob.vertex_groups.new(name="mixamorig:" + bone)
    g.add(list(range(len(ob.data.vertices))), 1.0, "REPLACE")

def head_of(bd):
    """The top of the head and its middle, from the points that follow the head bone."""
    gi = bd.vertex_groups["mixamorig:Head"].index
    P = [v.co for v in bd.data.vertices if any(g.group == gi and g.weight > 0.6 for g in v.groups) and v.co.z > K["Head"].z + 0.10]
    top = max(p.z for p in P)
    crown = [p for p in P if p.z > top - 0.06]
    return top, sum((p.x for p in crown)) / len(crown), sum((p.y for p in crown)) / len(crown)

def hat_for(src, bd, tag):
    ob = src.copy(); ob.data = src.data.copy(); bpy.context.scene.collection.objects.link(ob)
    me = ob.data
    r = max(math.hypot(v.co.x, v.co.y) for v in me.vertices)
    rim = sorted(v.co.z for v in me.vertices if math.hypot(v.co.x, v.co.y) > 0.8 * r)
    brim_z = rim[len(rim) // 2]
    top, cx, cy = head_of(bd)
    s = HAT_WIDTH / (2 * r)
    M = Matrix.Translation(Vector((cx, cy + 0.01, top - HAT_DROP))) @ Matrix.Rotation(math.radians(HAT_TILT), 4, "X") @ Matrix.Rotation(math.radians(HAT_YAW), 4, "Z") @ Matrix.Scale(s, 4) @ Matrix.Translation(Vector((0, 0, -brim_z)))
    me.transform(M); me.update()
    me.materials[0] = me.materials[0].copy(); me.materials[0].name = "Wiz_Hat" + tag
    weight_all(ob, "Head"); ob.name = "WizHat" + tag
    print("WIZ hat", tag, "head top %.3f, scale %.3f" % (top, s))
    return ob

def book_for(src, bd, tag):
    ob = src.copy(); ob.data = src.data.copy(); bpy.context.scene.collection.objects.link(ob)
    me = ob.data
    lo = Vector((min(v.co[i] for v in me.vertices) for i in range(3))); hi = Vector((max(v.co[i] for v in me.vertices) for i in range(3)))
    size = hi - lo; mid = (lo + hi) / 2
    order = sorted(range(3), key=lambda i: size[i])   # thin, short, long
    s = BOOK_LONG / size[order[2]]
    # the book's frame: its long side up, its thin side out from his body
    ang = math.radians(BOOK_AT)
    out = Vector((math.sin(ang), -math.cos(ang), 0.0))   # (his front is -Y, his left +X)
    side = Vector((0, 0, 1)).cross(out).normalized()
    ax = [Vector(), Vector(), Vector()]
    ax[order[0]] = out; ax[order[2]] = Vector((0, 0, 1)); ax[order[1]] = side
    R = Matrix((ax[0], ax[1], ax[2])).transposed().to_4x4()
    if R.determinant() < 0:
        ax[order[1]] = -side; R = Matrix((ax[0], ax[1], ax[2])).transposed().to_4x4()
    # how far out his body reaches there (hips, spine and thigh points only: not the arm)
    names = {g.index: g.name for g in bd.vertex_groups}
    reach = 0.0
    for v in bd.data.vertices:
        if abs(v.co.z - BOOK_Z) > 0.07: continue
        w = sum(g.weight for g in v.groups if any(k in names[g.group] for k in ("Hips", "Spine", "UpLeg")))
        if w < 0.9: continue
        p = Vector((v.co.x - K["Hips"].x, v.co.y - K["Hips"].y, 0.0))
        if p.length > 1e-4 and p.normalized().dot(out) > 0.9: reach = max(reach, p.dot(out))
    at = Vector((K["Hips"].x, K["Hips"].y, BOOK_Z)) + out * (reach + size[order[0]] * s * 0.5 - 0.012)
    me.transform(Matrix.Translation(at) @ R @ Matrix.Scale(s, 4) @ Matrix.Translation(-mid)); me.update()
    me.materials[0] = me.materials[0].copy(); me.materials[0].name = "Wiz_Book" + tag
    weight_all(ob, "Hips"); ob.name = "WizBook" + tag
    print("WIZ book", tag, "body reaches %.3f, scale %.3f" % (reach, s))
    return ob

base = body("Base")
robe = body("Robe")
hat_src = prop("wizard_hat.glb", "Hat")
book_src = prop("wizard_book.glb", "Book")
parts = [base, robe, hat_for(hat_src, base, "Base"), hat_for(hat_src, robe, "Robe"), book_for(book_src, base, "Base"), book_for(book_src, robe, "Robe")]
bpy.data.objects.remove(hat_src); bpy.data.objects.remove(book_src)
for p in parts: bind(p)
bpy.context.view_layer.update()
print("WIZ triangles", {p.name: len(p.data.polygons) for p in parts})

# ---- preview pictures: each look from the front, the side, the back and a corner ----
def pictures():
    s = bpy.context.scene
    s.render.engine = "BLENDER_EEVEE"; s.render.resolution_x = 520; s.render.resolution_y = 760
    s.world = bpy.data.worlds.new("w"); s.world.use_nodes = True
    s.world.node_tree.nodes["Background"].inputs[0].default_value = (0.8, 0.8, 0.82, 1); s.world.node_tree.nodes["Background"].inputs[1].default_value = 0.9
    l = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN")); l.data.energy = 3; l.rotation_euler = (0.8, 0.2, 0.6); s.collection.objects.link(l)
    cam = bpy.data.objects.new("c", bpy.data.cameras.new("c")); s.collection.objects.link(cam); s.camera = cam
    cam.data.type = "ORTHO"; cam.data.ortho_scale = 2.3
    mid = Vector((0, 0, 1.0))
    looks = {"naked": ("Wiz_BaseUpper", "Wiz_BaseFeet"), "full": ("Wiz_RobeUpper", "Wiz_RobeFeet", "Wiz_HatRobe", "Wiz_BookRobe"),
             "robe_only": ("Wiz_RobeUpper", "Wiz_BaseFeet"), "hat_boots_book": ("Wiz_BaseUpper", "Wiz_RobeFeet", "Wiz_HatBase", "Wiz_BookBase")}
    hidden = []
    for name, on in looks.items():
        tmp = []
        for p in parts:
            c = p.copy(); c.data = p.data.copy(); s.collection.objects.link(c); tmp.append(c)
            keep = [i for i, m in enumerate(c.data.materials) if m.name.split(".")[0] in on]
            import bmesh
            bm = bmesh.new(); bm.from_mesh(c.data)
            bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.material_index not in keep], context="FACES")
            bm.to_mesh(c.data); bm.free()
        for p in parts: p.hide_render = True
        for n, dv in (("front", (0, -1, 0)), ("side", (1, 0, 0)), ("back", (0, 1, 0)), ("corner", (-0.6, 0.7, 0.4))):
            D = Vector(dv).normalized(); cam.location = mid + D * 6
            cam.rotation_euler = D.to_track_quat("Z", "Y").to_euler()
            s.render.filepath = os.path.join(OUT, "wizard_%s_%s.png" % (name, n))
            bpy.ops.render.render(write_still=True)
        if name == "robe_only":   # (2026-11-29) close-ups of the hips with the arms lifted off them, where the hand-rest holes were
            arm.data.pose_position = "POSE"
            for sd in ("Left", "Right"):
                pb = arm.pose.bones["mixamorig:%sArm" % sd]; pb.rotation_mode = "XYZ"; pb.rotation_euler = (math.radians(-50), 0, 0)
            bpy.context.view_layer.update(); cam.data.ortho_scale = 0.9
            for n, dv in (("front", (0, -1, 0)), ("rside", (-1, 0, 0)), ("rcorner", (-0.7, -0.7, 0.1)), ("lside", (1, 0, 0)), ("rback", (-0.6, 0.8, 0))):
                D = Vector(dv).normalized(); hip = Vector((0, 0, 0.95)); cam.location = hip + D * 6
                cam.rotation_euler = D.to_track_quat("Z", "Y").to_euler()
                s.render.filepath = os.path.join(OUT, "wizard_hip_%s.png" % n)
                bpy.ops.render.render(write_still=True)
            for sd in ("Left", "Right"): arm.pose.bones["mixamorig:%sArm" % sd].rotation_euler = (0, 0, 0)
            arm.data.pose_position = "REST"; bpy.context.view_layer.update(); cam.data.ortho_scale = 2.3
        for c in tmp: bpy.data.objects.remove(c)
        for p in parts: p.hide_render = False
    bpy.data.objects.remove(cam); bpy.data.objects.remove(l)
if os.environ.get("WIZ_NOPICS") != "1": pictures()

bpy.ops.object.select_all(action="DESELECT")
for x in [arm] + parts: x.select_set(True)
bpy.context.view_layer.objects.active = arm
fbx = os.path.join(OUT, "SK_Wizard.fbx")
bpy.ops.export_scene.fbx(filepath=fbx, use_selection=True, object_types={"ARMATURE", "MESH"}, add_leaf_bones=False, bake_anim=False,
                         apply_scale_options="FBX_SCALE_NONE", global_scale=1.0, apply_unit_scale=True,
                         axis_forward="-Y", axis_up="Z", mesh_smooth_type="OFF", colors_type="NONE",
                         use_armature_deform_only=False, primary_bone_axis="Y", secondary_bone_axis="X", use_tspace=True)
print("WIZ wrote", fbx, os.path.getsize(fbx) // 1024, "KB")
