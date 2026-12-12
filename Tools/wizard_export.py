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

SRC = {}   # (2026-12-09) each body's pictures as arrays, as saved (navy graded): {tag: {"Base": (H, W, 4), "MR": ...}}, for the hip patch and the hands
def save_pics(ob, tag):
    import numpy as np
    mat = ob.material_slots[0].material
    for n in mat.node_tree.nodes:
        if n.type != "TEX_IMAGE" or not n.image: continue
        kind = tex_kind(mat, n)
        if not kind: continue
        c = n.image.copy(); c.scale(TEX, TEX)
        if kind == "Base" and tag in NAVY_ON: navy(c)
        if kind in ("Base", "MR"):
            a = np.empty(TEX * TEX * 4, dtype=np.float32); c.pixels.foreach_get(a)
            SRC.setdefault(tag, {})[kind] = a.reshape(TEX, TEX, 4)
        c.filepath_raw = os.path.join(OUT, "T_Wiz_%s_%s.png" % (tag, kind)); c.file_format = "PNG"; c.save()
        bpy.data.images.remove(c)
    return mat

# ---- (2026-12-09, agent knockdown) pictures carried from one surface onto another's own fresh UVs: every texel of the new surface takes the
# colour of the nearest point of the old one (its UV found from that point's place in its triangle), so no texel samples across a UV seam.
def src_tris(ob, keep):
    """A world-space bmesh of the faces of ob for which keep(face, deform layer, uv layer) is true, triangulated, and its BVH."""
    import bmesh
    from mathutils.bvhtree import BVHTree
    bm = bmesh.new(); bm.from_mesh(ob.data); bm.transform(ob.matrix_world); bm.normal_update()
    dl = bm.verts.layers.deform.verify(); uvl = bm.loops.layers.uv.active
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if not keep(f, dl, uvl)], context="FACES")
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    bm.faces.ensure_lookup_table()
    return bm, BVHTree.FromBMesh(bm)

def sample_at(bm, bvh, pts, pics):
    """Colours (one array per picture in pics) at the nearest point of bm to each of pts; also the nearest face of each."""
    import numpy as np
    from mathutils import geometry
    uvl = bm.loops.layers.uv.active
    out = [np.zeros((len(pts), 4), dtype=np.float32) for _ in pics]
    uvs = np.zeros((len(pts), 2), dtype=np.float32); faces = []
    for i, p in enumerate(pts):
        loc, nrm, fi, dist = bvh.find_nearest(p)
        if fi is None: faces.append(None); continue
        f = bm.faces[fi]; faces.append(f)
        a, b, c = (v.co for v in f.verts)
        w = geometry.barycentric_transform(loc, a, b, c, Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)))
        uv = f.loops[0][uvl].uv * w.x + f.loops[1][uvl].uv * w.y + f.loops[2][uvl].uv * w.z
        uvs[i] = (uv.x, uv.y)
    for k, img in enumerate(pics):
        h, wd = img.shape[:2]
        x = np.clip(uvs[:, 0] % 1.0 * wd - 0.5, 0, wd - 1.001); y = np.clip(uvs[:, 1] % 1.0 * h - 0.5, 0, h - 1.001)
        x0 = x.astype(int); y0 = y.astype(int); fx = (x - x0)[:, None]; fy = (y - y0)[:, None]
        out[k] = (img[y0, x0] * (1 - fx) * (1 - fy) + img[y0, x0 + 1] * fx * (1 - fy) + img[y0 + 1, x0] * (1 - fx) * fy + img[y0 + 1, x0 + 1] * fx * fy)
    return out, faces

def raster(bm, W, H):
    """Every texel centre that falls inside one of bm's UV triangles: (texel x, texel y, its 3D point)."""
    import numpy as np
    uvl = bm.loops.layers.uv.active
    xs, ys, ps = [], [], []
    for f in bm.faces:
        uv = [(l[uvl].uv.x * W - 0.5, l[uvl].uv.y * H - 0.5) for l in f.loops]
        co = np.array([tuple(v.co) for v in f.verts])
        x0 = max(int(np.floor(min(u[0] for u in uv))), 0); x1 = min(int(np.ceil(max(u[0] for u in uv))), W - 1)
        y0 = max(int(np.floor(min(u[1] for u in uv))), 0); y1 = min(int(np.ceil(max(u[1] for u in uv))), H - 1)
        if x1 < x0 or y1 < y0: continue
        gx, gy = np.meshgrid(np.arange(x0, x1 + 1), np.arange(y0, y1 + 1))
        (ax, ay), (bx, by), (cx, cy) = uv
        d = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
        if abs(d) < 1e-12: continue
        l0 = ((by - cy) * (gx - cx) + (cx - bx) * (gy - cy)) / d
        l1 = ((cy - ay) * (gx - cx) + (ax - cx) * (gy - cy)) / d
        l2 = 1 - l0 - l1
        m = (l0 >= -1e-4) & (l1 >= -1e-4) & (l2 >= -1e-4)
        if not m.any(): continue
        xs.append(gx[m]); ys.append(gy[m])
        ps.append(l0[m][:, None] * co[0] + l1[m][:, None] * co[1] + l2[m][:, None] * co[2])
    return np.concatenate(xs), np.concatenate(ys), np.concatenate(ps)

def soften(arr, filled, passes):
    """A blur that stays inside the filled texels (each pass averages a texel with its filled neighbours), for skin carried from another shape."""
    import numpy as np
    a = arr.copy(); m = filled.astype(np.float32)
    for _ in range(passes):
        acc = a * m[..., None]; cnt = m.copy()
        for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0), (1, 1), (-1, -1), (1, -1), (-1, 1)):
            acc += np.roll(a * m[..., None], (dy, dx), (0, 1)); cnt += np.roll(m, (dy, dx), (0, 1))
        b = acc / np.maximum(cnt, 1e-6)[..., None]
        a = np.where(filled[..., None], b, a)
    return a

def preview_pic(mat, name):
    """Blender's own preview pictures show the new picture on a new slot (the game gets it through its material instance)."""
    img = bpy.data.images.load(os.path.join(OUT, name + ".png"), check_existing=False)
    if not mat.use_nodes: mat.use_nodes = True
    nt = mat.node_tree; bsdf = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
    tx = nt.nodes.new("ShaderNodeTexImage"); tx.image = img
    nt.links.new(tx.outputs["Color"], bsdf.inputs["Base Color"])

def write_pic(arr, filled, name, grow=12):
    """Saves an (H, W, 4) array as OUT/<name>.png after spreading the filled texels' colours a few texels out (no dark seams at lower mips)."""
    import numpy as np
    a = arr.copy(); m = filled.copy()
    for _ in range(grow):
        acc = np.zeros_like(a); cnt = np.zeros(m.shape, dtype=np.float32)
        for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
            sm = np.roll(m, (dy, dx), (0, 1)); sa = np.roll(a, (dy, dx), (0, 1))
            acc += sa * sm[..., None]; cnt += sm
        new = (~m) & (cnt > 0)
        a[new] = acc[new] / cnt[new][:, None]; m = m | new
    if (~m).any(): a[~m] = a[m].mean(0)
    a[..., 3] = 1.0
    h, w = a.shape[:2]
    img = bpy.data.images.new(name, w, h, alpha=True); img.pixels.foreach_set(a.ravel())
    img.filepath_raw = os.path.join(OUT, name + ".png"); img.file_format = "PNG"; img.save()
    bpy.data.images.remove(img)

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
    ob.data.transform(arm.matrix_world.inverted(), shape_keys=True); ob.data.update()   # (shape keys too: the hands carry FistR / FistL) (the knight rig carries a scale: its meshes live in its own space)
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
    if FIX2 and os.environ.get("WIZ_NOSIDE") != "1": torso_off_forearms(ob, gname, idx)
    if FIX2 and os.environ.get("WIZ_NOSIDECUT") != "1": cut_sleeve_body(ob, gname)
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

FIX2 = os.environ.get("WIZ_NOFIX2") != "1"   # (2026-12-09 second pass: side hole, belt, hair under the hat; WIZ_NOFIX2=1 builds the look before it)
SLEEVE_R = 0.11    # (m) points further than this from the forearm-to-hand line are not the sleeve's or the hand's
SIDE_LO = float(os.environ.get("WIZ_SIDELO", "0.10"))   # (m) above the hips joint: from here up the side's forearm share goes more and more to the upper arm
SIDE_ARM = float(os.environ.get("WIZ_SIDEARM", "0.6"))   # (share of it at the elbow's height; measured 2026-12-10 with fix2_flaps.py: 0.6 stretches the side least)
SIDE_TOP = float(os.environ.get("WIZ_SIDETOP", "0.0"))   # (m) under the elbow joint's height by this much
BODY_X = float(os.environ.get("WIZ_BODYX", "0.235"))   # (m) (2026-12-10) and only points inside the body's side (the first in-game films: the sleeve's own inner cloth, taken too, hung off him as long flaps)
def torso_off_forearms(ob, gname, idx):
    """(2026-12-09, owner: "There's a hole in the side of the wizard still, also his armpit stretches when he runs".) Meshy's rig gave the torso's
    side above the belt (where the forearms rest in its A-pose) forearm and hand weights. Those points went with the arm, and the faces between
    them and the hip-weighted cloth were cut with the hand-to-thigh bridges below: the hole in his side, open once the arm is up on the staff.
    Points inside the body (nearer his middle than the forearm, and well clear of its line) lose the forearm's and the hand's weights before the
    cut, so the side stays whole and stays on the body."""
    moved = 0
    for sd in ("Left", "Right"):
        a, b = K[sd + "ForeArm"], K[sd + "Hand"]
        c = b + (b - a).normalized() * 0.12   # (the fingers past the hand bone)
        sgn = 1.0 if sd == "Left" else -1.0
        lose = {idx.get(sd + n) for n in ("ForeArm", "Hand")} - {None}
        for v in ob.data.vertices:
            w = {g.group: g.weight for g in v.groups if g.weight > 0}
            if not (lose & set(w)): continue
            p = v.co
            def seg(p0, p1):
                d = p1 - p0; t = max(0.0, min(1.0, (p - p0).dot(d) / max(d.dot(d), 1e-9))); return (p - (p0 + d * t)).length
            if min(seg(a, b), seg(b, c)) < SLEEVE_R: continue
            if abs(p.x) > BODY_X or p.z > a.z - SIDE_TOP: continue   # (and below the elbow: higher up the arm's own share keeps the underarm whole)
            if p.z < K["Hips"].z + 0.03: continue   # (the waist and up only: below it the hands rest on the thighs, which the cuts below handle)
            # nearer his middle than the forearm's line at that height (the sleeve hangs outside the body)
            t = max(0.0, min(1.0, (a.z - p.z) / max(a.z - c.z, 1e-6)))
            if p.x * sgn > (a.x + (c.x - a.x) * t) * sgn - 0.04: continue
            lost = sum(x for gi, x in w.items() if gi in lose)
            for gi in lose & set(w): ob.vertex_groups[gi].remove([v.index])
            # (2026-12-10: what the forearm held goes to the upper arm near the elbow's height and to the body near the belt, so the side still
            # swings with the shoulder like the underarm above it, but no longer lifts with the forearm; all to the body made long flaps)
            zb, za = K["Hips"].z + SIDE_LO, a.z - SIDE_TOP
            fa = SIDE_ARM * max(0.0, min(1.0, (p.z - zb) / max(za - zb, 1e-6)))
            body = idx.get("Hips" if p.z < K["Spine"].z else "Spine")
            if fa > 1e-3: ob.vertex_groups[idx[sd + "Arm"]].add([v.index], lost * fa, "ADD")
            if fa < 1 - 1e-3: ob.vertex_groups[body].add([v.index], lost * (1 - fa), "ADD")
            moved += 1
    for v in ob.data.vertices:
        tot = sum(g.weight for g in v.groups)
        if 0 < tot and abs(tot - 1.0) > 1e-3:
            for g in v.groups: g.weight /= tot
    print("WIZ torso points off the forearms:", moved)

def cut_sleeve_body(ob, gname):
    """(2026-12-10) Where Meshy fused the sleeve to his side (the forearms rest there in its A-pose), faces joining a sleeve point (mostly the
    forearm's or hand's) to a body point (hardly any arm at all) stretch into flaps when the arm lifts: they are cut, waist to armpit."""
    import bmesh
    cls = []
    for v in ob.data.vertices:
        t = max(sum(g.weight for g in v.groups), 1e-6); c = 0
        for sd in ("Left", "Right"):
            fa = sum(g.weight for g in v.groups if gname[g.group] in (sd + "ForeArm", sd + "Hand")) / t
            if fa > 0.5: c = 1
        arm = sum(g.weight for g in v.groups if gname[g.group].endswith(("Arm", "ForeArm", "Hand", "Shoulder"))) / t
        if arm < 0.15: c = 2
        cls.append(c)
    bm = bmesh.new(); bm.from_mesh(ob.data)
    zlo, zhi = K["Hips"].z + 0.03, max(K["LeftForeArm"].z, K["RightForeArm"].z) + 0.08
    cut = [f for f in bm.faces if zlo < f.calc_center_median().z < zhi and {cls[v.index] for v in f.verts} >= {1, 2}]
    bmesh.ops.delete(bm, geom=cut, context="FACES_ONLY")
    bm.to_mesh(ob.data); bm.free(); ob.data.update()
    print("WIZ sleeve-to-body faces cut:", len(cut))

def weights_of(v, gname):
    t = sum(g.weight for g in v.groups) or 1.0
    out = {}
    for g in v.groups:
        if g.weight > 0: out[gname[g.group]] = out.get(gname[g.group], 0.0) + g.weight / t
    return out

def set_weights(ob, v, w, idx):
    for g in list(v.groups): ob.vertex_groups[g.group].remove([v.index])
    tot = sum(w.values()) or 1.0
    for b, x in w.items():
        if x / tot > 1e-4: ob.vertex_groups[idx[b]].add([v.index], x / tot, "REPLACE")

BELT_HIPS = 0.8            # the belt's share on the hips bone (the rest on the spine above): it follows his pelvis, not his thighs
BELT_EASE = (0.07, 0.05)   # (m) below and above the belt the cloth eases from the belt's weights back to its own
def belt_band(ob, gname):
    """The belt's height band, from the paint: 1 cm slices of the body round the waist in which most faces are painted leather brown."""
    import colorsys
    img = base_pixels(ob); uvl = ob.data.uv_layers.active.data
    h, w_ = img.shape[:2]
    tot = {}; brown = {}
    for p in ob.data.polygons:
        z = p.center.z
        if not 0.78 < z < 1.16: continue
        if any(sum(x for b, x in weights_of(ob.data.vertices[i], gname).items() if b.endswith(("ForeArm", "Hand"))) > 0.3 for i in p.vertices): continue
        u = sum((uvl[li].uv for li in p.loop_indices), Vector((0, 0))) / len(p.loop_indices)
        r, g, b = img[min(h - 1, int(u.y % 1 * h)), min(w_ - 1, int(u.x % 1 * w_)), :3]
        hh, s, vv = colorsys.rgb_to_hsv(float(r), float(g), float(b))
        k = int(z * 100)
        tot[k] = tot.get(k, 0) + 1
        if 0.02 < hh < 0.13 and s > 0.3 and 0.1 < vv < 0.65: brown[k] = brown.get(k, 0) + 1
    fr = {k: brown.get(k, 0) / tot[k] for k in tot if tot[k] >= 6}
    print("WIZ belt paint by height (cm: share brown):", " ".join("%d:%.2f" % (k, fr[k]) for k in sorted(fr)))
    runs = []; cur = []
    for k in sorted(fr):
        if fr[k] >= 0.45 and cur and k == cur[-1] + 1: cur.append(k)
        else:
            if cur: runs.append(cur)
            cur = [k] if fr[k] >= 0.45 else []
    if cur: runs.append(cur)
    if not runs: return None
    best = max(runs, key=lambda r: sum(fr[k] for k in r))
    return best[0] / 100.0, (best[-1] + 1) / 100.0

BELT = {}   # tag -> (low, high) of the belt
def belt_points(ob):
    """(for the belt measurement, Saved/knockdown_scratch/fix2_measure.py in the agent's copy) the robe's belt band's points, as built."""
    lo, hi = BELT.get("Robe", (0.0, -1.0))
    names = {g.index: g.name.split(":")[-1] for g in ob.vertex_groups}
    mw = ob.matrix_world
    return {v.index for v in ob.data.vertices if lo <= (mw @ v.co).z <= hi and sum(g.weight for g in v.groups if names[g.group].endswith(("Arm", "Hand"))) < 0.3}

def rigid_belt(ob, gname, tag):
    """(2026-12-09, owner: "his belt moves too much when he runs the belt warps around his waist".) Meshy weighted the belt half to the thighs
    (measured: left thigh 0.27, right thigh 0.24, hips 0.23), so it bent with every stride. The belt band now follows the hips (and a little
    of the spine), as a belt does; the cloth just under and over it eases back to its own weights."""
    band = belt_band(ob, gname)
    if not band: print("WIZ", tag, "belt: none found"); return
    lo, hi = band; BELT[tag] = band
    idx = {}
    for g in ob.vertex_groups: idx.setdefault(gname[g.index], g.index)
    rigid = {"Hips": BELT_HIPS, "Spine": 1.0 - BELT_HIPS}
    n = 0
    for v in ob.data.vertices:
        z = v.co.z
        if z < lo - BELT_EASE[0] or z > hi + BELT_EASE[1]: continue
        w = weights_of(v, gname)
        if sum(x for b, x in w.items() if b.endswith(("Arm", "Hand", "Shoulder"))) > 0.3: continue   # (the sleeves and hands hang beside it)
        k = 1.0 - (lo - z) / BELT_EASE[0] if z < lo else 1.0 - (z - hi) / BELT_EASE[1] if z > hi else 1.0
        k = k * k * (3 - 2 * k)
        new = {b: x * (1 - k) for b, x in w.items()}
        for b, x in rigid.items(): new[b] = new.get(b, 0.0) + x * k
        set_weights(ob, v, new, idx); n += 1
    print("WIZ %s belt %.3f-%.3f m: %d points on the hips" % (tag, lo, hi, n))

# ---- (2026-12-09, owner: "his armpit stretches when he runs"; weights retuned twice without a gain, so a different method) Pose-space
# corrections: for each armpit, the cloth is skinned with the upper arm swung forward, back and out (PIT_POSES, about the shoulder joint, forearm and
# hand with it, as Unreal's linear blend does), then the faces between arm and body are relaxed toward their rest edge lengths (the torso and the arm
# themselves held), and that fix is stored as a shape key in the rest pose (undone through each point's blended turn). The game sets each key by how
# far the upper arm has swung that way from its rest against the chest (FKnightAnimator::SetFists, PitWeights).
# MEASURED (2026-12-09, edges within 16 cm of each armpit, 95% stretch / worst, no key -> key): right arm forward 45 1.27/2.70 -> 1.25/2.06, back 45
# 1.24/2.35 -> 1.24/1.73; left arm forward 45 1.13/1.76 -> 1.26/1.76, out 40 1.12/1.59 -> 1.29/1.96. No clear gain, so OFF (WIZ_PITKEYS=1 builds them; the
# game drives them only if the mesh has them).
PIT_POSES = (("Fwd", Vector((1, 0, 0)), -45.0), ("Back", Vector((1, 0, 0)), 45.0), ("Out", Vector((0, 1, 0)), -40.0))   # (axis, degrees for the left arm (+X is his left); the right arm's out turn is mirrored)
PIT_R, PIT_FULL = 0.20, 0.13   # (m) round each armpit (10 cm under the shoulder joint) the fix reaches, full strength within PIT_FULL
PIT_ITERS = 200
def pit_keys(ob, gname, tag):
    import numpy as np
    from mathutils import kdtree
    me = ob.data; n = len(me.vertices)
    P0 = np.array([tuple(v.co) for v in me.vertices])
    kd = kdtree.KDTree(n)
    for v in me.vertices: kd.insert(v.co, v.index)
    kd.balance()
    root = np.array([min(j for (_, j, _) in kd.find_range(me.vertices[i].co, 1e-5)) for i in range(n)])   # (points at one place, split along texture seams, move as one)
    ed = set()
    for e in me.edges:
        a, b = root[e.vertices[0]], root[e.vertices[1]]
        if a != b: ed.add((min(a, b), max(a, b)))
    E = np.array(sorted(ed)); L0 = np.linalg.norm(P0[E[:, 0]] - P0[E[:, 1]], axis=1)
    if not me.shape_keys: ob.shape_key_add(name="Basis", from_mix=False)
    for sd, s in (("Left", "L"), ("Right", "R")):
        chain = {sd + "Arm", sd + "ForeArm", sd + "Hand"}
        sh = np.zeros(n)
        for v in me.vertices:
            t = sum(g.weight for g in v.groups) or 1.0
            sh[v.index] = sum(g.weight * (1.0 if gname.get(g.group) in chain else 0.33 if gname.get(g.group) == sd + "Shoulder" else 0.0) for g in v.groups) / t   # (the collar bone a third of the way)
        c = np.array(tuple(K[sd + "Arm"]))
        d = np.linalg.norm(P0 - (c - [0, 0, 0.10]), axis=1)
        fade = np.clip((PIT_R - d) / (PIT_R - PIT_FULL), 0, 1)
        free = (d < PIT_R) & (sh < 0.99) & (root == np.arange(n))   # (the arm itself is held; the body round the armpit, out to PIT_R, gives with it)
        fr = np.where(free)[0]
        inE = free[E[:, 0]] | free[E[:, 1]]
        Ef, Lf = E[inE], L0[inE]
        for nm, ax, deg in PIT_POSES:
            if nm == "Out" and sd == "Right": deg = -deg
            R = np.array(Matrix.Rotation(math.radians(deg), 3, ax))
            Pp = P0 + (((P0 - c) @ R.T + c) - P0) * sh[:, None]   # (skinned: each point turned by its share of the arm)
            Q = Pp.copy()
            for _ in range(PIT_ITERS):   # (each free point moves to the average of where its edges, at rest length, would put it)
                acc = np.zeros_like(Q); cnt = np.zeros(n)
                a, b = Ef[:, 0], Ef[:, 1]
                dv = Q[a] - Q[b]; ln = np.maximum(np.linalg.norm(dv, axis=1), 1e-9)[:, None]
                ta = Q[b] + dv / ln * Lf[:, None]; tb = Q[a] - dv / ln * Lf[:, None]
                np.add.at(acc, a, ta); np.add.at(cnt, a, 1); np.add.at(acc, b, tb); np.add.at(cnt, b, 1)
                m = free & (cnt > 0)
                Q[m] = Q[m] * 0.5 + (acc[m] / cnt[m][:, None]) * 0.5
            dlt = Q - Pp
            dlt[~free] = 0.0
            # back to the rest pose: the skinned turn at each point is (1 - share) I + share R
            out = np.zeros_like(dlt)
            for i in fr:
                M = np.eye(3) * (1 - sh[i]) + R * sh[i]
                out[i] = np.linalg.solve(M, dlt[i])
            out = out[root]   # (seam copies move with their first point)
            kb = ob.shape_key_add(name="Pit%s%s%s" % (nm, s, "" if tag == "Robe" else "B"), from_mix=False)
            co = P0 + out
            kb.data.foreach_set("co", co.ravel())
            def st(X): L = np.linalg.norm(X[Ef[:, 0]] - X[Ef[:, 1]], axis=1) / np.maximum(Lf, 1e-6); return np.percentile(L, 95), L.max()
            print("WIZ %s %s armpit %s: %d free points, edge stretch 95%%/max %.2f/%.2f -> %.2f/%.2f, most moved %.1f cm" % (tag, sd, nm, len(fr), *st(Pp), *st(Pp + dlt), np.linalg.norm(dlt, axis=1).max() * 100))

HAIR_IN = 0.012                # (m) the hair under the hat is drawn in this far inside the crown's inner wall
HAIR_FROM = (-0.035, -0.018)   # (m, from the brim's plane) below the first nothing moves; from the second up, all of it
def hat_hair(bd, hat_ob, frame, tag):
    """(2026-12-09, owner: "I can see the wizard's hair through his hat".) The back of his hair stands wider than the crown's foot, so it came
    up through the brim. A shape key (HatHair on the robed body, HatHairBase on the plain one) draws every head point above the brim's plane
    inside the crown's inner wall; the game sets it while the hat is worn (FKnightAnimator::SetFists), so without the hat his hair is as it was."""
    inv = frame.inverted()
    # the crown's wall by height: the lower quarter of the crown's points' distances from its middle in each 1 cm slice (the brim and any
    # small cap or band ring inside left out), from 2 cm over the brim up, never wider higher up (it narrows to its tip)
    pts = [inv @ v.co for v in hat_ob.data.vertices]
    rim = max(math.hypot(p.x, p.y) for p in pts)
    sl = {}
    for p in pts:
        r = math.hypot(p.x, p.y)
        if p.z < 0.02 or r > 0.75 * rim: continue
        sl.setdefault(int(math.floor(p.z * 100)), []).append(r)
    prof = {}
    for k in sorted(sl):
        if len(sl[k]) < 8: continue
        rs = sorted(sl[k]); r = rs[len(rs) // 4]
        prev = [prof[j] for j in prof if j < k]
        prof[k] = min([r] + prev[-1:])
    ks = sorted(prof)
    def r_in(hh):
        k = min(max(int(math.floor(hh * 100)), ks[0]), ks[-1])
        while k not in prof: k -= 1
        return prof[k]
    print("WIZ %s hat crown's inner radius by height (cm): %s" % (tag, " ".join("%d:%.1f" % (k, prof[k] * 100) for k in ks[:16])))
    names = {g.index: g.name.split(":")[-1] for g in bd.vertex_groups}
    if not bd.data.shape_keys: bd.shape_key_add(name="Basis", from_mix=False)
    kb = bd.shape_key_add(name="HatHair" if tag == "Robe" else "HatHairBase", from_mix=False)
    moved = 0; worst = 0.0
    for v in bd.data.vertices:
        t = sum(g.weight for g in v.groups) or 1.0
        if sum(g.weight for g in v.groups if names[g.group] in ("Head", "headfront", "HeadTop_End")) / t < 0.5: continue
        p = inv @ v.co
        if p.z < HAIR_FROM[0]: continue
        k = min(1.0, (p.z - HAIR_FROM[0]) / (HAIR_FROM[1] - HAIR_FROM[0]))
        r = math.hypot(p.x, p.y); lim = r_in(max(p.z, 0.0)) - HAIR_IN
        if r <= lim or r < 1e-6: continue
        s = 1.0 - k * (1.0 - max(lim, 0.0) / r)
        kb.data[v.index].co = frame @ Vector((p.x * s, p.y * s, p.z))
        moved += 1; worst = max(worst, (r - lim) * k)
    print("WIZ %s hair under the hat: %d points drawn in (most %.1f cm)" % (tag, moved, worst * 100))

LINER_IN, SHARD_MAX = 0.015, 12   # (m the lining sits inside the robe, faces in a floating bit)
LINER_Z = (0.48, 1.04)            # (m) the band of the skirt and hips the lining covers
PATCH_ON = os.environ.get("WIZ_NOPATCH") != "1"   # (2026-12-09: the hip patch replaces the lining; WIZ_NOPATCH=1 for the 2026-11-29 lining)
def hip_liner(ob, gname, lining=True):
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
    if not lining:
        bm.to_mesh(ob.data); bm.free(); ob.data.update(); print("WIZ hip lining: none (the hip patch);", len(shards), "floating shard faces removed"); return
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

PATCH_W = 62.0                 # (degrees) either side of each hip the new cloth reaches
PATCH_Z = (0.56, 0.925)        # (m) from just above the hem's trim to just under the belt
PATCH_DA, PATCH_DZ = 3.0, 0.015   # (degrees, m) its grid
PATCH_IN = 0.002               # (m) it sits this far inside where the old cloth was, so the kept cloth round it overlaps its edge
PATCH_TEX = (2048, 1024)       # (texels) right hip in the left half, left hip in the right half
def hip_patch(ob, gname):
    """(2026-12-09, agent knockdown; the hip-rest holes again: the 2026-11-29 lining showed as dark stair-step squares through the holes and as a grey
    wash in front of the right thigh when he walked, because its points took the nearest robe point's weights, often the hand's.) The skirt's
    side at each hip is rebuilt: a clean grid laid ON the old cloth (cast in from outside, points over a hole take their neighbours' depth), the old
    cloth there deleted (shards, holes and the cuff's gold sliver with it), each new point weighted as the cloth under it (in its triangle, not the
    nearest point), and the old cloth's colours carried onto the grid's own UVs (T_Wiz_Patch_*), in its own slot Wiz_RobePatch."""
    import bmesh, numpy as np
    from mathutils import kdtree
    from mathutils.bvhtree import BVHTree
    bm = bmesh.new(); bm.from_mesh(ob.data); bm.verts.ensure_lookup_table(); bm.faces.ensure_lookup_table()
    dl = bm.verts.layers.deform.verify(); uvl = bm.loops.layers.uv.active
    armish = lambda v: sum(w for g, w in v[dl].items() if any(s in gname.get(g, "") for s in ("Arm", "Hand"))) > 0.3
    cy = K["Hips"].y
    zlo, zhi = PATCH_Z
    na = int(round(2 * PATCH_W / PATCH_DA)) + 1; nz = int(round((zhi - zlo) / PATCH_DZ)) + 1
    # the outer cloth, arms and hands left out (the hands rest against the skirt)
    bq = bm.copy(); dq = bq.verts.layers.deform.verify()
    bmesh.ops.delete(bq, geom=[f for f in bq.faces if any(sum(w for g, w in v[dq].items() if any(s in gname.get(g, "") for s in ("Arm", "Hand"))) > 0.3 for v in f.verts)], context="FACES")
    bvh = BVHTree.FromBMesh(bq); bq.free()
    sides = []
    for sd, a0 in (("Right", 180.0), ("Left", 0.0)):
        A = [math.radians(a0 - PATCH_W + i * PATCH_DA) for i in range(na)]
        Z = [zlo + j * PATCH_DZ for j in range(nz)]
        R = [[None] * na for _ in Z]
        for j, z in enumerate(Z):
            for i, a in enumerate(A):
                d = Vector((math.cos(a), math.sin(a), 0)); c = Vector((0, cy, z))
                hit = bvh.ray_cast(c + d * 1.0, -d, 1.0)
                if hit[0] is not None: R[j][i] = (hit[0] - c).length
        for _ in range(4):   # (through a hole the ray reaches something deeper, or nothing: such points take their neighbours' depth)
            for j in range(nz):
                for i in range(na):
                    nb = sorted(R[jj][ii] for jj in range(j - 2, j + 3) for ii in range(i - 2, i + 3) if 0 <= jj < nz and 0 <= ii < na and R[jj][ii])
                    if not nb: continue
                    med = nb[len(nb) // 2]
                    if R[j][i] is None or abs(R[j][i] - med) > 0.02: R[j][i] = med
        for _ in range(2):   # (and a light smoothing: the grid is the cloth's broad shape, its folds stay in the picture)
            R = [[(sum(R[jj][ii] for jj in (j - 1, j, j + 1) for ii in (i - 1, i, i + 1) if 0 <= jj < nz and 0 <= ii < na) /
                   sum(1 for jj in (j - 1, j, j + 1) for ii in (i - 1, i, i + 1) if 0 <= jj < nz and 0 <= ii < na)) for i in range(na)] for j in range(nz)]
        sides.append((sd, a0, A, Z, R))
    def cell(co):
        """(side index, fractional angle index, fractional z index, depth there) of a point, or None outside both grids."""
        ang = math.degrees(math.atan2(co.y - cy, co.x))
        for k, (sd, a0, A, Z, R) in enumerate(sides):
            da = (ang - a0 + 180.0) % 360.0 - 180.0
            fi = (da + PATCH_W) / PATCH_DA; fj = (co.z - zlo) / PATCH_DZ
            if -0.5 <= fi <= na - 0.5 and -0.5 <= fj <= nz - 0.5:
                return k, fi, fj, R[min(nz - 1, max(0, int(round(fj))))][min(na - 1, max(0, int(round(fi))))]
        return None
    def radial(co): return math.hypot(co.x, co.y - cy)
    # what the new cloth copies: the outer cloth in and a little round the grids (not arms or hands, not what lies deeper than the cloth, and
    # only faces that face out: Meshy's skirt has an inner layer a few mm in, painted with other parts of the picture, and a point just inside the
    # outer cloth is often nearer to it)
    def faces_out(f): c = f.calc_center_median(); return f.normal.dot(Vector((c.x, c.y - cy, 0)).normalized()) > 0.2
    keep_src = lambda f, d, u: faces_out(f) and (not any(sum(w for g, w in v[d].items() if any(s in gname.get(g, "") for s in ("Arm", "Hand"))) > 0.3 for v in f.verts)) and \
        (lambda c: c is not None and radial(f.calc_center_median()) > c[3] - 0.02)(cell(f.calc_center_median()))
    sbm, sbvh = src_tris(ob, keep_src)
    sdl = sbm.verts.layers.deform.verify()
    # the old cloth inside the grids (two cells in from their edges) goes: holes, shards, the gold sliver
    gone = []
    for f in bm.faces:
        if any(armish(v) for v in f.verts): continue
        c = f.calc_center_median(); k = cell(c)
        if k is None or not (2 <= k[1] <= na - 3 and 2 <= k[2] <= nz - 3): continue
        if radial(c) > k[3] - 0.03: gone.append(f)
    bmesh.ops.delete(bm, geom=gone, context="FACES")
    # the new cloth
    slot = len(ob.data.materials)
    pts_all = []; newf = []
    for k, (sd, a0, A, Z, R) in enumerate(sides):
        grid = [[None] * na for _ in Z]
        P = [[None] * na for _ in Z]
        for j, z in enumerate(Z):
            for i, a in enumerate(A):
                d = Vector((math.cos(a), math.sin(a), 0))
                P[j][i] = Vector((0, cy, z)) + d * (R[j][i] - PATCH_IN)
        flat = [P[j][i] for j in range(nz) for i in range(na)]
        _, fcs = sample_at(sbm, sbvh, flat, [])
        for j in range(nz):
            for i in range(na):
                nv = bm.verts.new(P[j][i]); f = fcs[j * na + i]
                if f is not None:   # (weighted as the cloth under it: its triangle's three points, by where it lies in it)
                    from mathutils import geometry
                    loc = sbvh.find_nearest(P[j][i])[0]
                    a_, b_, c_ = (v.co for v in f.verts)
                    w = geometry.barycentric_transform(loc, a_, b_, c_, Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)))
                    acc = {}
                    for v, ww in zip(f.verts, (w.x, w.y, w.z)):
                        for g, x in v[sdl].items(): acc[g] = acc.get(g, 0.0) + x * max(ww, 0.0)
                    tot = sum(acc.values()) or 1.0
                    for g, x in acc.items():
                        if x > 1e-4: nv[dl][g] = x / tot
                grid[j][i] = nv
        for j in range(nz - 1):
            for i in range(na - 1):
                q = [grid[j][i], grid[j][i + 1], grid[j + 1][i + 1], grid[j + 1][i]]
                f = bm.faces.new(q if sd == "Left" else list(reversed(q)))
                f.material_index = slot
                for l in f.loops:   # (its own UVs: angle across, height up; the right hip in the picture's left half)
                    for jj in (j, j + 1):
                        for ii in (i, i + 1):
                            if l.vert is grid[jj][ii]: l[uvl].uv = ((k + (ii + 0.5) / na) / 2.0, (jj + 0.5) / nz)
                newf.append(f)
    bm.normal_update()
    for f in newf:
        c = f.calc_center_median(); out = Vector((c.x, c.y - cy, 0))
        if f.normal.dot(out) < 0: f.normal_flip()
    bm.to_mesh(ob.data); ob.data.update()
    m = ob.data.materials[0].copy(); m.name = "Wiz_RobePatch"; ob.data.materials.append(m)
    # its pictures
    W, H = PATCH_TEX
    pb = bmesh.new(); pb.from_mesh(ob.data)
    bmesh.ops.delete(pb, geom=[f for f in pb.faces if f.material_index != slot], context="FACES")
    bmesh.ops.triangulate(pb, faces=pb.faces[:])
    xs, ys, ps = raster(pb, W, H); pb.free(); bm.free()
    (base, mr), _ = sample_at(sbm, sbvh, [Vector(p) for p in ps], [SRC["Robe"]["Base"], SRC["Robe"]["MR"]])
    for name, src in (("Base", base), ("MR", mr)):
        arr = np.zeros((H, W, 4), dtype=np.float32); filled = np.zeros((H, W), dtype=bool)
        arr[ys, xs] = src; filled[ys, xs] = True
        write_pic(arr, filled, "T_Wiz_Patch_" + name)
    sbm.free()
    preview_pic(m, "T_Wiz_Patch_Base")
    print("WIZ hip patch: %d faces, %d old cloth faces gone, %d texels" % (len(newf), len(gone), len(xs)))

# ---- (2026-12-11, agent wizrobe; owner: "a hole or a sharp corner" in the robe at his side just above the belt, the THIRD time the side and hip
# came back after the hip liner, the cut hand-to-thigh bridges and torso_off_forearms; and the armpit: "Rebuild the cloth".) Measured cause: Meshy
# fused the sleeves to the torso, so the torso's own side wall from just above the belt to the armpit (z 1.05-1.35, a third of the way round each
# side) carries 40-90% upper-arm weight, while the belt and the cloth just under it carry none: when the arm comes forward onto the staff the side
# above the belt is dragged with the arm and creases against the still belt. Patching that cloth was tried three times, so it is replaced instead:
# side_panel rebuilds each side of the robe from the hem's trim (0.56 m) to just under the armpit as ONE regular grid of even rings (3 degrees by
# 1.5 cm), passing under the belt, laid on the old cloth's broad shape (rays from inside the sleeve's reach, so the sleeve is not taken), the old
# cloth in it deleted (the arm-weighted side wall, the hand-rest holes and shards, the gold sliver), weighted by place, not by Meshy: the skirt by
# the thighs it covers, the belt band rigid on the hips, the side above by the spine joint it lies between, and only the top rings toward the
# armpit a little of the upper arm; within its border rings the weights ease to the cloth it overlaps, so the edges move together. Its picture is
# carried from the robe's own outward cloth onto its own UVs (T_Wiz_Patch_*, slot Wiz_RobePatch, as the 2026-12-09 hip patch it replaces).
PANEL_ON = os.environ.get("WIZ_OLDPATCH") != "1"           # (WIZ_OLDPATCH=1: the 2026-12-09 hip patch instead)
PANEL_TOP = float(os.environ.get("WIZ_PANELTOP", "1.34"))  # (m) the top ring: up in the armpit (measured 1.22-1.36 with the sleeve kept: the higher, the less stretch; 7 cm under the shoulder joint)
PANEL_W = (62.0, float(os.environ.get("WIZ_PANELW", "56")))  # (degrees either side of each side) below the belt; above it (clear of the front's trim)


PANEL_RIN = 0.27       # (m) above the belt the rays start this far out: inside the sleeve (>= 0.28 out), outside the side wall and the belt
PANEL_KEEP = (2, 5)    # (rings) the border: weights as the cloth it overlaps up to the first, place weights from the second
PANEL_OUT = (0.045, 0.012)  # (m) old cloth this far outside the new surface goes (the belt band: only this little, so the belt stays over it)
PANEL_FREE = 0.012     # (m) above the belt's top the weights are smoothed (below: skirt and belt, as placed)
PANEL_ITERS = 3000
PANEL_BITS = 40       # (faces) floating old cloth this small over the panels goes
PANEL_SLEEVE = float(os.environ.get("WIZ_PANELSLEEVE", "0.10"))   # (m) cloth this near an arm's bones is the sleeve: never taken by the panel, nor aimed at
def side_panel(ob, gname):
    import bmesh, numpy as np
    from mathutils import geometry
    from mathutils.bvhtree import BVHTree
    bm = bmesh.new(); bm.from_mesh(ob.data); bm.verts.ensure_lookup_table(); bm.faces.ensure_lookup_table()
    dl = bm.verts.layers.deform.verify(); uvl = bm.loops.layers.uv.active
    idx = {}
    for g in ob.vertex_groups: idx.setdefault(gname[g.index], g.index)
    fore = lambda v, d: sum(w for g, w in v[d].items() if gname.get(g, "").endswith(("ForeArm", "Hand"))) > 0.3
    def seg_d(p, a, b):
        d = b - a; t = max(0.0, min(1.0, (p - a).dot(d) / max(d.dot(d), 1e-9))); return (p - (a + d * t)).length
    def arm_d(p):   # (m) from the nearer arm's bones (shoulder joint, elbow, wrist): the sleeve lies within PANEL_SLEEVE of them
        return min(min(seg_d(p, K[s + "Arm"], K[s + "ForeArm"]), seg_d(p, K[s + "ForeArm"], K[s + "Hand"])) for s in ("Left", "Right"))
    sleeve = lambda f: arm_d(f.calc_center_median()) < PANEL_SLEEVE or min(arm_d(v.co) for v in f.verts) < PANEL_SLEEVE - 0.01
    cy = K["Hips"].y
    zlo, zhi = PATCH_Z[0], PANEL_TOP
    blo, bhi = BELT.get("Robe", (0.93, 1.01))
    nz = int(round((zhi - zlo) / PATCH_DZ)) + 1
    na = int(round(2 * PANEL_W[0] / PATCH_DA)) + 1
    Z = [zlo + j * (zhi - zlo) / (nz - 1) for j in range(nz)]
    def sstep(t): t = max(0.0, min(1.0, t)); return t * t * (3 - 2 * t)
    def half_w(z): return PANEL_W[0] + (PANEL_W[1] - PANEL_W[0]) * sstep((z - blo) / max(bhi + 0.05 - blo, 1e-3))
    def ang(a0, z, fi): w = half_w(z); return a0 - w + fi * 2 * w / (na - 1)
    # the torso's cloth for the rays: no forearm or hand (the sleeves' lower half and the hands rest against it)
    bq = bm.copy(); dq = bq.verts.layers.deform.verify()
    bmesh.ops.delete(bq, geom=[f for f in bq.faces if f.material_index != 0 or any(fore(v, dq) for v in f.verts) or sleeve(f)], context="FACES")
    bvh = BVHTree.FromBMesh(bq); bq.free()
    sides = []
    for sd, a0 in (("Right", 180.0), ("Left", 0.0)):
        R = [[None] * na for _ in Z]
        for j, z in enumerate(Z):
            r0 = 1.0 if z < blo - 0.01 else PANEL_RIN
            for i in range(na):
                a = math.radians(ang(a0, z, i)); d = Vector((math.cos(a), math.sin(a), 0)); c = Vector((0, cy, z))
                hit = bvh.ray_cast(c + d * r0, -d, r0)
                if hit[0] is not None: R[j][i] = (hit[0] - c).length
        # the belt stands out from the cloth: under it the surface runs straight from the ring below it to the ring above
        jb = [j for j, z in enumerate(Z) if blo - 0.012 <= z <= bhi + 0.012]
        if jb:
            j0, j1 = max(0, jb[0] - 1), min(nz - 1, jb[-1] + 1)
            for i in range(na):
                for j in jb: R[j][i] = None
                for _ in range(2):   # (the rings either side of it, if a ray missed there, from the next ones out)
                    if R[j0][i] is None and j0 > 0: R[j0][i] = R[j0 - 1][i]
                    if R[j1][i] is None and j1 < nz - 1: R[j1][i] = R[j1 + 1][i]
                if R[j0][i] and R[j1][i]:
                    for j in jb: t = (Z[j] - Z[j0]) / (Z[j1] - Z[j0]); R[j][i] = R[j0][i] * (1 - t) + R[j1][i] * t
        for _ in range(6):   # (through a hole the ray reaches something deeper, or nothing: such points take their neighbours' depth)
            for j in range(nz):
                for i in range(na):
                    nb = sorted(R[jj][ii] for jj in range(j - 2, j + 3) for ii in range(i - 2, i + 3) if 0 <= jj < nz and 0 <= ii < na and R[jj][ii])
                    if not nb: continue
                    med = nb[len(nb) // 2]
                    if R[j][i] is None or abs(R[j][i] - med) > 0.02: R[j][i] = med
        miss = sum(1 for row in R for x in row if x is None)
        if miss: print("WIZ side panel", sd, "points with no cloth found:", miss)
        for _ in range(3):   # (a light smoothing: the panel is the cloth's broad shape, its folds stay in the picture)
            R = [[(sum(R[jj][ii] for jj in (j - 1, j, j + 1) for ii in (i - 1, i, i + 1) if 0 <= jj < nz and 0 <= ii < na) /
                   sum(1 for jj in (j - 1, j, j + 1) for ii in (i - 1, i, i + 1) if 0 <= jj < nz and 0 <= ii < na)) for i in range(na)] for j in range(nz)]
        sides.append((sd, a0, R))
    def cell(co):
        """(side index, fractional ring-point index, fractional ring index, depth there) of a point, or None outside both panels."""
        a = math.degrees(math.atan2(co.y - cy, co.x)); fj = (co.z - zlo) / (Z[1] - Z[0])
        if not -0.5 <= fj <= nz - 0.5: return None
        for k, (sd, a0, R) in enumerate(sides):
            w = half_w(co.z); da = (a - a0 + 180.0) % 360.0 - 180.0
            fi = (da + w) / (2 * w / (na - 1))
            if -0.5 <= fi <= na - 0.5:
                return k, fi, fj, R[min(nz - 1, max(0, int(round(fj))))][min(na - 1, max(0, int(round(fi))))]
        return None
    def radial(co): return math.hypot(co.x, co.y - cy)
    def in_belt(z): return blo - 0.005 <= z <= bhi + 0.005
    # what the new cloth copies (picture, and weights at its border): the outer cloth round the panel, facing out, not the forearm or hand,
    # not the sleeve hanging outside it, not what lies deeper (Meshy's skirt has an inner layer a few mm in, painted with other parts of the picture)
    def faces_out(f): c = f.calc_center_median(); return f.normal.dot(Vector((c.x, c.y - cy, 0)).normalized()) > 0.2
    def near_src(f):
        c = f.calc_center_median(); k = cell(c)
        return k is not None and k[3] - 0.02 < radial(c) < k[3] + 0.07
    keep_src = lambda f, d, u: f.material_index == 0 and faces_out(f) and not any(fore(v, d) for v in f.verts) and near_src(f)
    sbm, sbvh = src_tris(ob, keep_src)
    sdl = sbm.verts.layers.deform.verify()
    # the old cloth inside the panels (two rings in from their borders) goes
    gone = []
    for f in bm.faces:
        if f.material_index != 0: continue
        c = f.calc_center_median(); k = cell(c)
        if k is None or not (PANEL_KEEP[0] <= k[1] <= na - 1 - PANEL_KEEP[0] and PANEL_KEEP[0] <= k[2] <= nz - 1 - PANEL_KEEP[0]): continue
        if k[3] - 0.03 < radial(c) < k[3] + PANEL_OUT[1 if in_belt(c.z) else 0] and not sleeve(f): gone.append(f)
    bmesh.ops.delete(bm, geom=gone, context="FACES")
    # small pieces of old cloth the deletion left floating over the panels (cut off from the rest: Meshy's shards and cuff slivers) go too
    def on_panel(f):
        c = f.calc_center_median(); k = cell(c); return k is not None and k[3] - 0.03 < radial(c) < k[3] + 0.06
    seen = set(); bits = []
    for f0 in bm.faces:
        if f0 in seen or f0.material_index != 0: continue
        comp = []; stack = [f0]; seen.add(f0)
        while stack:
            f = stack.pop(); comp.append(f)
            for e in f.edges:
                for g2 in e.link_faces:
                    if g2 not in seen and g2.material_index == 0: seen.add(g2); stack.append(g2)
        if len(comp) <= PANEL_BITS and all(on_panel(f) and not sleeve(f) for f in comp): bits += comp
    bmesh.ops.delete(bm, geom=bits, context="FACES")
    gone += bits
    # the belt's points over the panel: all on the hips (and a little spine), as rigid_belt does where no sleeve hangs
    belt_w = {"Hips": BELT_HIPS, "Spine": 1.0 - BELT_HIPS}
    nb_ = 0
    for v in bm.verts:
        if not (blo - 0.003 <= v.co.z <= bhi + 0.003) or not v.link_faces or v.link_faces[0].material_index != 0: continue
        k = cell(v.co)
        if k is None or radial(v.co) > k[3] + 0.08 or fore(v, dl): continue
        for g in list(v[dl].keys()): del v[dl][g]
        for b, x in belt_w.items(): v[dl][idx[b]] = x
        nb_ += 1
    # the new cloth
    joints = [(b, K[b].z) for b in ("Hips", "Spine", "Spine1", "Spine2")]
    def spine_w(z):
        if z <= joints[0][1]: return {"Hips": 1.0}
        for (b0, z0), (b1, z1) in zip(joints, joints[1:]):
            if z <= z1: t = (z - z0) / (z1 - z0); return {b0: 1 - t, b1: t}
        return {"Spine2": 1.0}
    def mix(a, b, t):
        out = {k: x * (1 - t) for k, x in a.items()}
        for k, x in b.items(): out[k] = out.get(k, 0.0) + x * t
        return out
    TOP = {}; z_arm = bhi + BELT_EASE[1]
    def place_w(z, col, sd, under):
        """frac: 0 at the side's middle, 1 at the panel's front or back edge."""
        kb = 1.0 if blo <= z <= bhi else sstep(1.0 - (blo - z) / BELT_EASE[0]) if z < blo else sstep(1.0 - (z - bhi) / BELT_EASE[1])
        if z < blo:
            sk = {b: x for b, x in under.items() if not b.endswith(("Arm", "Hand", "Shoulder"))}
            tot = sum(sk.values())
            sk = {b: x / tot for b, x in sk.items()} if tot > 1e-3 else {"Hips": 1.0}
            w = mix(sk, belt_w, kb)
        else:
            w = mix(spine_w(z), belt_w, kb)
            top = TOP[sd][col]
            a = top[0] * max(0.0, min(1.0, (z - z_arm) / max(zhi - z_arm, 1e-3)))
            if a > 1e-4: w = mix(w, top[1], a)
        return w
    slot = len(ob.data.materials)
    newf = []; keep_n = 0
    for k, (sd, a0, R) in enumerate(sides):
        grid = [[None] * na for _ in Z]
        P = [[None] * na for _ in Z]
        for j, z in enumerate(Z):
            for i in range(na):
                a = math.radians(ang(a0, z, i)); d = Vector((math.cos(a), math.sin(a), 0))
                P[j][i] = Vector((0, cy, z)) + d * (R[j][i] - PATCH_IN)
        flat = [P[j][i] for j in range(nz) for i in range(na)]
        _, fcs = sample_at(sbm, sbvh, flat, [])
        U = [[{} for _ in range(na)] for _ in Z]
        for j in range(nz):
            for i in range(na):
                f = fcs[j * na + i]
                if f is None: continue   # (the cloth under it: its triangle's three points, by where it lies in it)
                loc = sbvh.find_nearest(P[j][i])[0]
                a_, b_, c_ = (v.co for v in f.verts)
                bw = geometry.barycentric_transform(loc, a_, b_, c_, Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)))
                under = {}
                for v, ww in zip(f.verts, (bw.x, bw.y, bw.z)):
                    for g, x in v[sdl].items():
                        nm = gname.get(g)
                        if nm: under[nm] = under.get(nm, 0.0) + x * max(ww, 0.0)
                tot = sum(under.values()) or 1.0
                U[j][i] = {b: x / tot for b, x in under.items()}
        # the arm's share at the top (under the armpit) is the old cloth's there, column by column (averaged over 5), and it falls evenly to
        # nothing just above the belt: the turn from cloth that follows the arm to cloth that follows the body is spread over the whole side
        # (Meshy's was a step at the belt), and the top ring meets the armpit cloth above it with the same weights
        jt = nz - 1 - PANEL_KEEP[0]; arms = ("Shoulder", "Arm", "ForeArm", "Hand")
        raw = []
        for i in range(na):
            u = U[jt][i]; a = sum(x for b, x in u.items() if b.endswith(arms))
            comp = {}
            for b, x in u.items():
                if b.endswith(arms):
                    b2 = sd + ("Shoulder" if b.endswith("Shoulder") else "Arm"); comp[b2] = comp.get(b2, 0.0) + x / max(a, 1e-6)
            raw.append((a, comp or {sd + "Arm": 1.0}))
        TOP[sd] = []
        for i in range(na):
            nb = raw[max(0, i - 2):i + 3]
            comp = {}
            for _, c in nb:
                for b, x in c.items(): comp[b] = comp.get(b, 0.0) + x / len(nb)
            TOP[sd].append((sum(a for a, _ in nb) / len(nb), comp))
        print("WIZ side panel %s arm share at the top ring, back to front: %s" % (sd, " ".join("%.2f" % a for a, _ in TOP[sd][::4])))
        Wg = [[None] * na for _ in Z]
        for j in range(nz):
            for i in range(na):
                under = U[j][i]
                e = min(i, na - 1 - i, j, nz - 1 - j)
                t = sstep((e - PANEL_KEEP[0] + 1) / float(PANEL_KEEP[1] - PANEL_KEEP[0] + 1)) if under else 1.0
                Wg[j][i] = mix(under, place_w(Z[j], i, sd, under), t)
                if t < 1: keep_n += 1
        # above the belt the weights are then made as smooth as they can be (harmonic: each point the mean of its neighbours, by distance), held
        # at the border rings (the cloth round it) and at the belt's top: no step or corner anywhere between the armpit, the belt and the edges
        bones = sorted({b for row in Wg for w in row for b in w})
        A = np.array([[[w.get(b, 0.0) for b in bones] for w in row] for row in Wg])   # (nz, na, bones)
        free = np.zeros((nz, na), dtype=bool)
        for j in range(nz):
            for i in range(na):
                free[j, i] = min(i, na - 1 - i, j, nz - 1 - j) >= PANEL_KEEP[0] and Z[j] > bhi + PANEL_FREE
        hx = np.array([R[j][na // 2] * math.radians(2 * half_w(Z[j]) / (na - 1)) for j in range(nz)])   # (m) across, per ring
        hz = Z[1] - Z[0]
        cx = (1.0 / hx ** 2)[:, None, None]; cz = 1.0 / hz ** 2
        for _ in range(PANEL_ITERS):
            S = A.copy()
            nb = (np.roll(A, 1, 1) + np.roll(A, -1, 1)) * cx + (np.roll(A, 1, 0) + np.roll(A, -1, 0)) * cz
            S = nb / (2 * cx + 2 * cz)
            A = np.where(free[:, :, None], S, A)
        print("WIZ side panel %s: %d points of %d smoothed above the belt" % (sd, free.sum(), nz * na))
        for j in range(nz):
            for i in range(na):
                nv = bm.verts.new(P[j][i])
                w = {b: float(A[j, i, k]) for k, b in enumerate(bones) if A[j, i, k] > 1e-4}
                tot = sum(w.values()) or 1.0
                for b, x in w.items():
                    if x / tot > 1e-4: nv[dl][idx[b]] = x / tot
                grid[j][i] = nv
        for j in range(nz - 1):
            for i in range(na - 1):
                q = [grid[j][i], grid[j][i + 1], grid[j + 1][i + 1], grid[j + 1][i]]
                f = bm.faces.new(q if sd == "Left" else list(reversed(q)))
                f.material_index = slot
                for l in f.loops:   # (its own UVs: round the side across, height up; the right side in the picture's left half)
                    for jj in (j, j + 1):
                        for ii in (i, i + 1):
                            if l.vert is grid[jj][ii]: l[uvl].uv = ((k + (ii + 0.5) / na) / 2.0, (jj + 0.5) / nz)
                newf.append(f)
    bm.normal_update()
    for f in newf:
        c = f.calc_center_median(); out = Vector((c.x, c.y - cy, 0))
        if f.normal.dot(out) < 0: f.normal_flip()
    bm.to_mesh(ob.data); ob.data.update()
    m = ob.data.materials[0].copy(); m.name = "Wiz_RobePatch"; ob.data.materials.append(m)
    W, H = PATCH_TEX
    pb = bmesh.new(); pb.from_mesh(ob.data)
    bmesh.ops.delete(pb, geom=[f for f in pb.faces if f.material_index != slot], context="FACES")
    bmesh.ops.triangulate(pb, faces=pb.faces[:])
    xs, ys, ps = raster(pb, W, H); pb.free(); bm.free()
    (base, mr), _ = sample_at(sbm, sbvh, [Vector(p) for p in ps], [SRC["Robe"]["Base"], SRC["Robe"]["MR"]])
    for name, src in (("Base", base), ("MR", mr)):
        arr = np.zeros((H, W, 4), dtype=np.float32); filled = np.zeros((H, W), dtype=bool)
        arr[ys, xs] = src; filled[ys, xs] = True
        write_pic(arr, filled, "T_Wiz_Patch_" + name)
    sbm.free()
    preview_pic(m, "T_Wiz_Patch_Base")
    print("WIZ side panel: floating bits %d faces" % len(bits)); print("WIZ side panel: %d faces (%d rings of %d, %.2f-%.2f m), %d old cloth faces gone, %d belt points on the hips, %d border points eased, %d texels"
          % (len(newf), nz, na, zlo, zhi, len(gone), nb_, keep_n, len(xs)))

HANDS_SWAP = os.environ.get("WIZ_OLDHANDS") != "1"
HAND_KEEP_IN = 0.03     # (m) the knight's hand is kept this far up the forearm from the wrist: inside the sleeve's cuff, so no gap shows at the join
HAND_CUT_IN = 0.03      # (m) the wizard's own hand goes from this far up the forearm
HAND_TEX = 1024
HAND_SOFT = 40          # (passes) how much the carried skin is softened
SRC_HAND = {}           # tag -> (bmesh, bvh) of the wizard's own skin, before it goes
def is_skin(r, g, b):
    """Painted skin, not cloth: warm, its blue well under its red but not gold's (gold's blue is about a third of its red)."""
    return r > 0.3 and b < r and b > 0.42 * r and g > 0.5 * r

def base_pixels(ob):
    """The body's own colour picture as an array (the original, before any grading), for telling skin from cloth by a face's paint."""
    import numpy as np
    mat = ob.material_slots[0].material
    n = next(n for n in mat.node_tree.nodes if n.type == "TEX_IMAGE" and n.image and tex_kind(mat, n) == "Base")
    w, h = n.image.size
    a = np.empty(w * h * 4, dtype=np.float32); n.image.pixels.foreach_get(a)
    return a.reshape(h, w, 4)

def face_paint(f, uvl, img):
    h, w = img.shape[:2]
    u = sum((l[uvl].uv for l in f.loops), Vector((0, 0))) / len(f.loops)
    return img[min(h - 1, int(u.y % 1 * h)), min(w - 1, int(u.x % 1 * w)), :3]

def hand_frame(sd):
    return K[sd + "Hand"], (K[sd + "Hand"] - K[sd + "ForeArm"]).normalized()

def cut_hands(ob, gname, tag):
    """(2026-12-09, agent knockdown; owner: his hands stayed open round the staff.) Meshy's hands have no fingers to close (fused to the thigh at
    rest, cut free with ragged tips, and no fist could be fitted: knight_fist.py is tuned to the knight's hand). Both bodies lose their own hands
    from just inside the cuff; one pair, the knight's own (with its proven FistR/FistL), is added by knight_hands, painted with this skin."""
    import bmesh
    def handw(v, dl, sd):
        t = sum(v[dl].values()) or 1.0
        return sum(w for g, w in v[dl].items() if gname.get(g, "") == sd + "Hand") / t
    img = base_pixels(ob)
    def is_hand(f, dl, uvl, sd, deep):
        H0, A0 = hand_frame(sd)
        n = sum(1 for v in f.verts if handw(v, dl, sd) > 0.5 and (v.co - H0).dot(A0) > -deep and (v.co - H0).length < 0.30)
        return n >= 2 and is_skin(*face_paint(f, uvl, img))
    bm = bmesh.new(); bm.from_mesh(ob.data); dl = bm.verts.layers.deform.verify(); uvl = bm.loops.layers.uv.active
    SRC_HAND[tag] = src_tris(ob, lambda f, d, u: any(is_hand(f, d, u, sd, 0.0) for sd in ("Left", "Right")))
    # (only faces painted as skin go: the cuff's rim and inside carry the hand's weights too, and cutting them by weight tore the cuff)
    gone = [f for f in bm.faces if any(is_hand(f, dl, uvl, sd, HAND_CUT_IN) for sd in ("Left", "Right"))]
    bmesh.ops.delete(bm, geom=gone, context="FACES")
    # (and anything left floating once the hands went: small pieces whose every point lies clear of every other piece; Meshy splits its
    # mesh along texture seams, so pieces that share points by place are one)
    from mathutils import kdtree
    bm.faces.ensure_lookup_table(); bm.verts.ensure_lookup_table()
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
    bits = []
    for k, isl in enumerate(isles):
        if len(isl) > 12: continue
        pts = {v for f in isl for v in f.verts}
        if all(all(k in vis.get(i, ()) for (_, i, _) in kd.find_range(v.co, 0.004)) for v in pts): bits += isl
    bmesh.ops.delete(bm, geom=bits, context="FACES")
    bm.to_mesh(ob.data); bm.free(); ob.data.update()
    print("WIZ", tag, "own hands cut:", len(gone), "faces;", len(bits), "loose bit faces")

FIST_SMOOTH = 6   # (passes) the closed fingers' folds smoothed: the bend lays flat facets along each knuckle
def smooth_fists(ob):
    """Smooths each Fist shape key where it moved (the bent fingers), as a softened copy of its own shape: points at one place (UV-seam splits)
    move together, and points the key left alone stay put, so the hand still meets the cuff and the open hand is untouched."""
    from mathutils import kdtree
    me = ob.data; n = len(me.vertices)
    basis = [v.co.copy() for v in me.vertices]
    kd = kdtree.KDTree(n)
    for i, p in enumerate(basis): kd.insert(p, i)
    kd.balance()
    grp = [min(j for (_, j, _) in kd.find_range(basis[i], 1e-5)) for i in range(n)]
    nb = [set() for _ in range(n)]
    for e in me.edges:
        a, b = grp[e.vertices[0]], grp[e.vertices[1]]
        if a != b: nb[a].add(b); nb[b].add(a)
    roots = sorted(set(grp))
    for kb in me.shape_keys.key_blocks[1:]:
        co = [kb.data[i].co.copy() for i in range(n)]
        moved = {r: min(1.0, (co[r] - basis[r]).length / 0.004) for r in roots}
        cur = {r: co[r] for r in roots}
        for it in range(2 * FIST_SMOOTH):   # (Taubin: a smoothing step, then a slightly larger step back, so the fingers keep their size and wrap)
            lam = 0.5 if it % 2 == 0 else -0.53
            new = {}
            for r in roots:
                if moved[r] <= 0 or not nb[r]: new[r] = cur[r]; continue
                avg = sum((cur[q] for q in nb[r]), Vector()) / len(nb[r])
                new[r] = cur[r] + (avg - cur[r]) * (lam * moved[r])
            cur = new
        for i in range(n): kb.data[i].co = cur[grp[i]]
        print("WIZ hands smoothed", kb.name, "%d points moved" % sum(1 for r in roots if moved[r] > 0))

def knight_hands():
    """The knight's bare hands (the chain mail body's, Tools/knight_fist.py: a relaxed half curl and FistR/FistL round the grip line every weapon is
    held on), on the same 24 bones, with fresh UVs and the wizard's skin carried onto them (T_Wiz_Hands_*), in their own slot Wiz_Hands."""
    import bmesh, numpy as np
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); sys.dont_write_bytecode = True
    import knight_fist
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=KNIGHT)
    new = [o for o in bpy.data.objects if o not in before]
    ob = max((o for o in new if o.type == "MESH" and not o.name.startswith("Icosphere")), key=lambda o: len(o.data.vertices))
    knight_rig = next(o for o in new if o.type == "ARMATURE")
    knight_rig.data.pose_position = "REST"; bpy.context.view_layer.update()   # (its world matrix carries the rig's scale only once updated)
    flatten(ob)
    for o in new:
        if o is not ob: bpy.data.objects.remove(o)
    for act in list(bpy.data.actions): bpy.data.actions.remove(act)
    bpy.context.view_layer.update()
    knight_fist.make_fists(ob, arm, bare=True, log=lambda s: print("WIZ hands " + s))
    smooth_fists(ob)
    names = {g.index: g.name.split(":")[-1] for g in ob.vertex_groups}
    bm = bmesh.new(); bm.from_mesh(ob.data); dl = bm.verts.layers.deform.verify()
    def keep(v):
        t = sum(v[dl].values()) or 1.0
        for sd in ("Left", "Right"):
            H0, A0 = hand_frame(sd)
            if sum(w for g, w in v[dl].items() if names.get(g) in (sd + "Hand", sd + "ForeArm")) / t > 0.9 and (v.co - H0).dot(A0) > -HAND_KEEP_IN and (v.co - H0).length < 0.30: return True
        return False
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if not all(keep(v) for v in f.verts)], context="FACES")
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
    bm.to_mesh(ob.data); bm.free(); ob.data.update()
    for p in ob.data.polygons: p.use_smooth = True   # (smooth: the subdivided fingers read faceted flat)
    ob.data.materials.clear()
    m = bpy.data.materials.new("Wiz_Hands"); m.use_nodes = True; ob.data.materials.append(m)
    # fresh UVs
    while ob.data.uv_layers: ob.data.uv_layers.remove(ob.data.uv_layers[0])
    ob.data.uv_layers.new(name="UVMap")
    bpy.ops.object.select_all(action="DESELECT"); ob.select_set(True); bpy.context.view_layer.objects.active = ob
    bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(66), island_margin=0.012)
    bpy.ops.object.mode_set(mode="OBJECT")
    try: bpy.ops.mesh.customdata_custom_splitnormals_clear()   # (the glTF's own corner normals were flat on the cut and subdivided fingers)
    except Exception as e: print("WIZ hands: no custom normals to clear", e)
    for an in ("sharp_edge", "sharp_face"):   # (the glTF import marks edges sharp: they shaded every facet of the bent fingers flat)
        if an in ob.data.attributes: ob.data.attributes.remove(ob.data.attributes[an])
    print("WIZ hands: custom normals", ob.data.has_custom_normals, "attributes", [a.name for a in ob.data.attributes])
    # the skin, from the robed man's own hands (the same man as the plain one); faces painted with cloth (the cuff's inside) left out
    from mathutils.bvhtree import BVHTree
    sbm, _ = SRC_HAND["Robe"]
    suv = sbm.loops.layers.uv.active; img = SRC["Robe"]["Base"]
    def cloth(f): return not is_skin(*face_paint(f, suv, img))
    drop = [f for f in sbm.faces if cloth(f)]
    bmesh.ops.delete(sbm, geom=drop, context="FACES"); sbm.faces.ensure_lookup_table()
    sbvh = BVHTree.FromBMesh(sbm)
    print("WIZ hands: %d cloth-painted faces left out of the skin source, %d kept" % (len(drop), len(sbm.faces)))
    pb = bmesh.new(); pb.from_mesh(ob.data)   # (the basis: the relaxed hand, the shape the skin is taken from)
    bmesh.ops.triangulate(pb, faces=pb.faces[:])
    xs, ys, ps = raster(pb, HAND_TEX, HAND_TEX); pb.free()
    (base, mr), _ = sample_at(sbm, sbvh, [Vector(p) for p in ps], [SRC["Robe"]["Base"], SRC["Robe"]["MR"]])
    for name, src in (("Base", base), ("MR", mr)):
        arr = np.zeros((HAND_TEX, HAND_TEX, 4), dtype=np.float32); filled = np.zeros((HAND_TEX, HAND_TEX), dtype=bool)
        arr[ys, xs] = src; filled[ys, xs] = True
        # (each texel took the nearest point of a differently shaped hand, so neighbouring texels come from different painted spots: a mosaic;
        # softened into an even skin with the broad light and dark kept)
        write_pic(soften(arr, filled, HAND_SOFT), filled, "T_Wiz_Hands_" + name)
    preview_pic(m, "T_Wiz_Hands_Base")
    ob.name = "WizHands"
    print("WIZ knight hands: %d points, %d faces, shape keys %s, %d texels" % (len(ob.data.vertices), len(ob.data.polygons), [k.name for k in ob.data.shape_keys.key_blocks], len(xs)))
    return ob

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
    if tag == "Robe" and os.environ.get("WIZ_NOLINER") != "1": hip_liner(ob, gname, lining=not PATCH_ON)
    if FIX2 and os.environ.get("WIZ_NOBELT") != "1": rigid_belt(ob, gname, tag)
    # (owner, 2026-11-22: "huge hands ... 20% smaller") each hand drawn in toward its wrist, by how much of the point follows the hand bone
    for v in ob.data.vertices:
        tot = sum(g.weight for g in v.groups)
        if tot <= 0: continue
        for sd in ("Left", "Right"):
            h = sum(g.weight for g in v.groups if gname[g.group] == sd + "Hand") / tot
            if h > 0: v.co = K[sd + "Hand"] + (v.co - K[sd + "Hand"]) * (1.0 + (HAND_SCALE - 1.0) * h)
    if HANDS_SWAP: cut_hands(ob, gname, tag)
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
    if tag == "Robe" and PATCH_ON: (side_panel if PANEL_ON else hip_patch)(ob, gname)
    if FIX2 and os.environ.get("WIZ_PITKEYS") == "1": pit_keys(ob, gname, tag)   # (off: measured no clear gain, see pit_keys)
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
    if FIX2: hat_hair(bd, ob, Matrix.Translation(Vector((cx, cy + 0.01, top - HAT_DROP))) @ Matrix.Rotation(math.radians(HAT_TILT), 4, "X") @ Matrix.Rotation(math.radians(HAT_YAW), 4, "Z"), tag)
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
if HANDS_SWAP: parts.append(knight_hands())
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
    looks = {"naked": ("Wiz_BaseUpper", "Wiz_BaseFeet", "Wiz_Hands"), "full": ("Wiz_RobeUpper", "Wiz_RobePatch", "Wiz_RobeFeet", "Wiz_HatRobe", "Wiz_BookRobe", "Wiz_Hands"),
             "robe_only": ("Wiz_RobeUpper", "Wiz_RobePatch", "Wiz_BaseFeet", "Wiz_Hands"), "hat_boots_book": ("Wiz_BaseUpper", "Wiz_RobeFeet", "Wiz_HatBase", "Wiz_BookBase", "Wiz_Hands")}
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
