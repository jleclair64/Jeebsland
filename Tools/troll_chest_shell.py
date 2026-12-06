# The troll's chest plate, rebuilt as a shell on his own body (2026-12-05, owner: "the chest plate needs to be completely redone to fit the
# troll": see-through back when he holds the club, body poking through, straps showing through, choppy lower edge over the waist fur).
# The Meshy cuirass cut from the V2 set had an open, ragged back and loose plates. This makes the cuirass from his own torso skin instead:
# the torso faces (bind pose) are smoothed into plate shapes, held at least SHELL_OFF off the skin, cut at a clean, level lower edge just over
# the belt and fur, a neckline and smoothed arm holes, and given real thickness (closed all round, so nothing shows through from any side).
# Its pictures are painted in Blender from the shape itself (dark steel plates, belly lames, a centre ridge, rivets, brown leather straps
# and buckles, a leather lower rim, a fur collar) and baked to base colour, metal/roughness (glTF: G rough, B metal) and a tangent normal map.
# Written as <out>/lo_chest.glb, already in place, for troll_armour_fit.py (TK_V2 "Chest": keep). Because the shell is his own skin moved
# out, the fit's nearest-skin weights follow his spine and shoulders exactly.
#   blender -b -P troll_chest_shell.py -- <Troll_rigged.glb> <out Lo folder> [render]
import bpy, bmesh, sys, os, math
import numpy as np
from mathutils import Vector, Matrix
from mathutils.bvhtree import BVHTree

argv = sys.argv[sys.argv.index("--") + 1:]
RIG, OUT = argv[0], os.path.abspath(argv[1])
RENDER = "render" in argv[2:]
TEX = int(os.environ.get("TC_TEX", "2048"))
LOW = float(os.environ.get("TC_LOW", "1.24"))      # the lower edge (m): just over the belt and the top of the fur
TOP = float(os.environ.get("TC_TOP", "1.96"))      # the neckline
OFF = float(os.environ.get("TC_OFF", "0.024"))     # shell's outer face off the skin
THICK = float(os.environ.get("TC_THICK", "0.012"))
ARMX = float(os.environ.get("TC_ARMX", "0.50"))   # (2026-12-06: plate over the arm skin this near his middle, above ARMZ)
ARMZ = float(os.environ.get("TC_ARMZ", "1.58"))
def log(s): print("TCHEST " + s)

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=RIG)
arm = next(o for o in bpy.data.objects if o.type == 'ARMATURE')
body = next(o for o in bpy.data.objects if o.type == 'MESH' and any(m.type == 'ARMATURE' for m in o.modifiers))
arm.data.pose_position = "REST"; bpy.context.view_layer.update()
BW = body.matrix_world
bgrp = [body.vertex_groups[max(v.groups, key=lambda g: g.weight).group].name if v.groups else "" for v in body.data.vertices]
bmb = bmesh.new(); bmb.from_mesh(body.data); bmb.transform(BW); bmb.normal_update()
bvh = BVHTree.FromBMesh(bmb)
log("groups: %s" % sorted(set(bgrp)))

# ---- 1. his torso skin only (the arms are kept out, so the plate's sides follow his ribs, not his hanging arms) ----
TORSO = {"Hips", "Spine01", "Spine02", "LeftShoulder", "RightShoulder"}
ARMS = {"LeftArm", "RightArm"}
tb_ = bmesh.new(); tb_.from_mesh(body.data); tb_.transform(BW); tb_.verts.ensure_lookup_table()
def keepf(f):
    gs = [bgrp[v.index] for v in f.verts]
    c = f.calc_center_median()
    if all(g in TORSO for g in gs): return True
    if all(g in TORSO | {"LeftUpLeg", "RightUpLeg"} for g in gs) and c.z > LOW - 0.08: return True   # (the belt)
    return all(g in TORSO | ARMS for g in gs) and c.z > 1.70 and abs(c.x) < 0.50   # (the top of the shoulder, under the pauldron)
bmesh.ops.delete(tb_, geom=[f for f in tb_.faces if not keepf(f)], context='FACES')
tb_.normal_update()
tbvh = BVHTree.FromBMesh(tb_)
TP = np.array([tuple(v.co) for v in tb_.verts if v.link_faces])
log("torso skin: %d faces" % len(tb_.faces))

# ---- 2. the plate as a grid round his body: rows up the trunk (level rays), then over the shoulders (rays tilting up from the
# top of the trunk); each ray comes in from outside and stops at his skin. The distances are smoothed (muscles and folds gone,
# a plate's broad shape left) and then held at least MINC off the skin everywhere. Rays that find no skin are the arm holes and neck. ----
NT = 128
ZS = float(os.environ.get("TC_ZS", "1.66"))
def yc_at(z):
    s = TP[np.abs(TP[:, 2] - z) < 0.03]
    return 0.5 * (s[:, 1].min() + s[:, 1].max()) if len(s) else 0.0
rows = []   # (origin, elevation)
zr = np.arange(LOW - 0.01, ZS, 0.016)
for z in zr: rows.append((Vector((0, yc_at(z), z)), 0.0))
O = Vector((0, yc_at(ZS), ZS))
for e in np.linspace(0, math.radians(78), 34)[1:]: rows.append((O, e))
NR = len(rows)
th = np.linspace(0, 2 * math.pi, NT, endpoint=False)
R = np.full((NR, NT), np.nan)
for i, (o, e) in enumerate(rows):
    for j, t in enumerate(th):
        d = Vector((math.sin(t) * math.cos(e), -math.cos(t) * math.cos(e), math.sin(e)))   # (t = 0: his front, -Y)
        hit, nrm, idx, dist = bvh.ray_cast(o, d, 1.0)   # (from inside him outward: the first skin met is his trunk, never an arm beyond it)
        if hit is None: continue
        fg = [bgrp[vi] for vi in body.data.polygons[idx].vertices]
        armish = sum(1 for g in fg if g in ARMS or "Fore" in g or "Hand" in g) * 2 > len(fg)
        # (2026-12-06, owner: "the chest plate is too small and skin shows through": 9% of his upper body showed, 13% of his back, measured
        # by Tools/troll_armour_cover.py.) Over the deltoid tops and the upper back, arm skin near his trunk is plated too: TC_ARMX (m) out
        # from his middle, above TC_ARMZ.
        hp = o + d * dist
        if armish and hp.z > ARMZ and abs(hp.x) < ARMX: armish = False
        if any(g == "Head" for g in fg) or armish: continue   # (round 2: no plate over the arm at all; the pauldrons cover the shoulder, a plate over the deltoid read boxy)
        if o.z < 1.40:   # (low down: from outside in on his trunk alone, so the plate goes over the belt, not under it)
            h2 = tbvh.ray_cast(o + d * 1.0, -d, 1.0)
            if h2[0] is not None: dist = max(dist, 1.0 - h2[3])
        R[i, j] = dist
raw = R.copy()
hole = np.isnan(R)
# neck: everything above TOP is open
for i, (o, e) in enumerate(rows):
    for j, t in enumerate(th):
        if not hole[i, j] and o.z + math.sin(e) * R[i, j] > TOP: hole[i, j] = True
# fill the holes for smoothing (row-wise neighbours, then up and down)
F = R.copy()
for _ in range(200):
    m = np.isnan(F)
    if not m.any(): break
    nb = np.stack([np.roll(F, 1, 1), np.roll(F, -1, 1), np.vstack([F[:1], F[:-1]]), np.vstack([F[1:], F[-1:]])])
    fill = np.nanmean(nb, 0)
    F[m] = fill[m]
F = np.nan_to_num(F, nan=0.3)
def blur(A, n):
    for _ in range(n):
        A = (np.roll(A, 1, 1) + 2 * A + np.roll(A, -1, 1)) / 4
        A = (np.vstack([A[:1], A[:-1]]) + 2 * A + np.vstack([A[1:], A[-1:]])) / 4
    return A
MINC = float(os.environ.get("TC_MINC", "0.020"))
# (low down the belt rope is lumpy: there the skin-distance is first taken as the most over its neighbours, so the plate passes smoothly over it)
lowr = np.array([o.z < 1.34 for o, e in rows])
RM = np.nan_to_num(raw, nan=-1)
for _ in range(5):
    RM[lowr] = np.maximum.reduce([RM[lowr], np.roll(RM, 1, 1)[lowr], np.roll(RM, -1, 1)[lowr], np.vstack([RM[:1], RM[:-1]])[lowr], np.vstack([RM[1:], RM[-1:]])[lowr]])
RM[lowr] = blur(RM, 3)[lowr]
raw = np.where(np.isnan(raw), np.nan, np.maximum(np.nan_to_num(raw), RM))
S = blur(F, 14) + OFF   # (2026-12-05 round 2: less blur so it follows his chest and back muscles, not a box)
S = np.where(np.isnan(raw), S, np.maximum(S, np.nan_to_num(raw) + MINC))
S = blur(S, 4)
S = np.where(np.isnan(raw), S, np.maximum(S, np.nan_to_num(raw) + MINC))
# the lower rim flares a little, so it sits over the belt and fur rather than on them
for i, (o, e) in enumerate(rows):
    if e == 0: S[i] += 0.012 * max(0.0, 1 - (o.z - LOW) / 0.07) ** 2
log("grid %d x %d, %d rays found no skin" % (NR, NT, int(np.isnan(raw).sum())))

bm = bmesh.new()
V = [[None] * NT for _ in range(NR)]
uvl = bm.loops.layers.uv.new("UVMap")
for i, (o, e) in enumerate(rows):
    for j, t in enumerate(th):
        d = Vector((math.sin(t) * math.cos(e), -math.cos(t) * math.cos(e), math.sin(e)))
        V[i][j] = bm.verts.new(o + d * float(S[i, j]))
for i in range(NR - 1):
    for j in range(NT):
        k = (j + 1) % NT
        if hole[i, j] or hole[i, k] or hole[i + 1, j] or hole[i + 1, k]: continue
        fc = bm.faces.new((V[i][j], V[i][k], V[i + 1][k], V[i + 1][j]))
        for lp, (a_, b_) in zip(fc.loops, ((j, i), (j + 1, i), (j + 1, i + 1), (j, i + 1))): lp[uvl].uv = (0.01 + 0.98 * a_ / NT, 0.01 + 0.98 * b_ / (NR - 1))   # (his own grid is the UV map)
bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context='VERTS')
# keep the one big piece
bm.faces.ensure_lookup_table(); seen = set(); isl = []
for f in bm.faces:
    if f in seen: continue
    st = [f]; cur = []; seen.add(f)
    while st:
        q = st.pop(); cur.append(q)
        for ed in q.edges:
            for g2 in ed.link_faces:
                if g2 not in seen: seen.add(g2); st.append(g2)
    isl.append(cur)
big = max(isl, key=len)
bmesh.ops.delete(bm, geom=[f for i_ in isl if i_ is not big for f in i_], context='FACES')
bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context='VERTS')
# bow-tie corners (two faces meeting at one point) go
for _ in range(3):
    bad = [v for v in bm.verts if v.is_boundary and sum(1 for ed in v.link_edges if ed.is_boundary) > 2]
    if not bad: break
    bmesh.ops.delete(bm, geom=list({f for v in bad for f in v.link_faces}), context='FACES')
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context='VERTS')
# ---- 3. clean edges: the arm holes and neckline are relaxed along their loops (the lower edge is a level grid row already) ----
for it in range(30):
    mv = {}
    for v in bm.verts:
        if not v.is_boundary or v.co.z < LOW + 0.005: continue
        nb = [ed.other_vert(v) for ed in v.link_edges if ed.is_boundary]
        if len(nb) == 2: mv[v] = (nb[0].co + nb[1].co) / 2
    for v, c in mv.items(): v.co = v.co.lerp(c, 0.5)
inner = [v for v in bm.verts if not v.is_boundary]
bmesh.ops.smooth_vert(bm, verts=inner, factor=0.3, use_axis_x=True, use_axis_y=True, use_axis_z=True)
bm.normal_update()
n_in = 0
for v in bm.verts:   # (last guard: nothing within MINC of his skin)
    loc, nrm, idx, dd = tbvh.find_nearest(v.co)
    if loc is not None and dd < MINC:
        dv = v.co - loc
        if dv.length > 1e-6: v.co = loc + dv.normalized() * MINC; n_in += 1
PP = np.array([tuple(v.co) for v in bm.verts]); log("plate box %s .. %s" % (PP.min(0).round(3), PP.max(0).round(3)))
log("plate: %d faces, %d points nudged off the skin" % (len(bm.faces), n_in))
bmesh.ops.triangulate(bm, faces=bm.faces)
def outward(bm):
    bm.normal_update()
    s = sum(f.normal.dot(Vector((f.calc_center_median().x, f.calc_center_median().y, 0))) for f in bm.faces)
    if s < 0: bmesh.ops.reverse_faces(bm, faces=bm.faces); bm.normal_update()
outward(bm)

me = bpy.data.meshes.new("Chest"); bm.to_mesh(me); bm.free()
ob = bpy.data.objects.new("Chest", me); bpy.context.scene.collection.objects.link(ob)
bpy.context.view_layer.objects.active = ob; ob.select_set(True)
sm = ob.modifiers.new("S", 'SOLIDIFY'); sm.thickness = THICK; sm.offset = -1; sm.use_rim = True; sm.use_even_offset = False
bpy.ops.object.modifier_apply(modifier="S")
for p in me.polygons: p.use_smooth = True
me.set_sharp_from_angle(angle=math.radians(60))
log("shell: %d faces" % len(me.polygons))

# ---- 4. UVs and the painted pictures ----
bpy.ops.object.mode_set(mode='EDIT'); bpy.ops.mesh.select_all(action='SELECT')
pass
bpy.ops.object.mode_set(mode='OBJECT')

mat = bpy.data.materials.new("Chest"); mat.use_nodes = True
nt = mat.node_tree; N = nt.nodes; L = nt.links
for n in list(N): N.remove(n)
out = N.new('ShaderNodeOutputMaterial'); bsdf = N.new('ShaderNodeBsdfPrincipled'); L.new(bsdf.outputs[0], out.inputs[0])
geo = N.new('ShaderNodeNewGeometry'); xyz = N.new('ShaderNodeSeparateXYZ'); L.new(geo.outputs['Position'], xyz.inputs[0])
X, Y, Z = xyz.outputs[0], xyz.outputs[1], xyz.outputs[2]
def M(op, a, b=None, c=None, clamp=False):
    n = N.new('ShaderNodeMath'); n.operation = op; n.use_clamp = clamp
    for i, s in enumerate((a, b, c)):
        if s is None: continue
        if isinstance(s, (int, float)): n.inputs[i].default_value = s
        else: L.new(s, n.inputs[i])
    return n.outputs[0]
def step(v, a, b):   # 0 below a, 1 above b, smooth
    n = N.new('ShaderNodeMapRange'); n.interpolation_type = 'SMOOTHSTEP'; L.new(v, n.inputs[0]) if not isinstance(v, (int, float)) else None
    for i, q in ((1, a), (2, b)):
        if isinstance(q, (int, float)): n.inputs[i].default_value = q
        else: L.new(q, n.inputs[i])
    n.inputs[3].default_value = 0; n.inputs[4].default_value = 1
    return n.outputs[0]
def line(v, c, w):   # 1 on v == c, 0 beyond w
    return M('SUBTRACT', 1.0, step(M('ABSOLUTE', M('SUBTRACT', v, c)), w * 0.35, w))
def noise(scale, detail=4.0, rough=0.55):
    n = N.new('ShaderNodeTexNoise'); n.inputs['Scale'].default_value = scale; n.inputs['Detail'].default_value = detail; n.inputs['Roughness'].default_value = rough
    L.new(geo.outputs['Position'], n.inputs['Vector']); return n.outputs['Fac']
def mix(f, a, b):   # colours (tuples or sockets) mixed by f
    n = N.new('ShaderNodeMix'); n.data_type = 'RGBA'; L.new(f, n.inputs['Factor'])
    for s, v in ((n.inputs[6], a), (n.inputs[7], b)):
        if isinstance(v, tuple): s.default_value = v + (1,) if len(v) == 3 else v
        else: L.new(v, s)
    return n.outputs[2]
def fmix(f, a, b): return M('ADD', M('MULTIPLY', M('SUBTRACT', 1.0, f), a), M('MULTIPLY', f, b))
def mx(a, b): return M('MAXIMUM', a, b)

AX = M('ABSOLUTE', X)
front = step(M('MULTIPLY', Y, -1.0), -0.02, 0.04)          # his front is -Y
back = M('SUBTRACT', 1.0, front)
ang = M('ARCTAN2', X, Y)                                     # round the body
# masks
fur = M('ADD', step(Z, TOP - 0.05, TOP - 0.035), M('MULTIPLY', M('SUBTRACT', noise(60.0), 0.5), 0.0), clamp=True)
rim = M('SUBTRACT', 1.0, step(Z, LOW + 0.032, LOW + 0.038))
strap_x = M('MULTIPLY', step(AX, 0.135, 0.14), M('SUBTRACT', 1.0, step(AX, 0.205, 0.21)))
strap = M('MULTIPLY', M('MULTIPLY', strap_x, step(Z, 1.55, 1.56)), M('SUBTRACT', 1.0, fur))
buckle_z = M('MULTIPLY', step(Z, 1.635, 1.64), M('SUBTRACT', 1.0, step(Z, 1.695, 1.70)))
buckle_x = M('MULTIPLY', step(AX, 0.125, 0.13), M('SUBTRACT', 1.0, step(AX, 0.215, 0.22)))
buckle_in_x = M('MULTIPLY', step(AX, 0.145, 0.15), M('SUBTRACT', 1.0, step(AX, 0.195, 0.20)))
buckle_in_z = M('MULTIPLY', step(Z, 1.648, 1.652), M('SUBTRACT', 1.0, step(Z, 1.683, 1.687)))
buckle = M('MULTIPLY', M('MULTIPLY', M('MULTIPLY', buckle_z, buckle_x), front), M('SUBTRACT', 1.0, M('MULTIPLY', buckle_in_x, buckle_in_z)))
# rivets round the rim and down the straps
rv_a = line(M('SUBTRACT', M('FRACT', M('MULTIPLY', ang, 18.0 / math.pi)), 0.5), 0.0, 0.12)
rivet_rim = M('MULTIPLY', rv_a, line(Z, LOW + 0.018, 0.009))
rv_z = line(M('SUBTRACT', M('FRACT', M('MULTIPLY', Z, 1.0 / 0.07)), 0.5), 0.0, 0.11)
rivet_strap = M('MULTIPLY', M('MULTIPLY', rv_z, line(AX, 0.172, 0.011)), M('MULTIPLY', strap, M('SUBTRACT', 1.0, buckle_z)))
rivets = mx(rivet_rim, rivet_strap)
leather = mx(mx(rim, strap), 0.0)
metal_m = M('MULTIPLY', M('SUBTRACT', 1.0, leather), M('SUBTRACT', 1.0, fur))
metal_m = mx(metal_m, mx(rivets, buckle))
# plate seams (grooves): belly lames in front, the breast plate's lower curve, a back seam across and the spine groove
pec_z = M('ADD', 1.46, M('MULTIPLY', M('MULTIPLY', AX, AX), 1.1))
seams = M('MULTIPLY', line(Z, pec_z, 0.007), front)
for zz in (1.265, 1.325, 1.39):
    seams = mx(seams, M('MULTIPLY', line(Z, zz, 0.006), front))
seams = mx(seams, M('MULTIPLY', line(Z, 1.47, 0.007), back))
seams = mx(seams, M('MULTIPLY', M('MULTIPLY', line(X, 0.0, 0.006), back), step(Z, 1.30, 1.32)))
seams = M('MULTIPLY', seams, M('MULTIPLY', M('SUBTRACT', 1.0, rim), M('SUBTRACT', 1.0, fur)))
ridge = M('MULTIPLY', M('MULTIPLY', line(X, 0.0, 0.03), front), M('MULTIPLY', step(Z, pec_z, M('ADD', pec_z, 0.02)), M('SUBTRACT', 1.0, fur)))
# colours: dark steel with a painted sheen and edge light, brown leather with a touch of grain, a grey-brown fur collar
steel_var = noise(7.0, 3.0, 0.5)
steel = mix(steel_var, (0.085, 0.092, 0.105), (0.15, 0.16, 0.18))
steel = mix(M('MULTIPLY', ridge, 0.6), steel, (0.24, 0.25, 0.27))
steel = mix(M('MULTIPLY', seams, 0.85), steel, (0.025, 0.025, 0.03))
leath = mix(noise(45.0, 5.0, 0.6), (0.17, 0.085, 0.04), (0.26, 0.14, 0.07))
furc = mix(noise(150.0, 6.0, 0.7), (0.13, 0.10, 0.08), (0.36, 0.31, 0.26))
iron = (0.30, 0.30, 0.32)
col = mix(leather, steel, leath)
col = mix(fur, col, furc)
col = mix(mx(rivets, buckle), col, iron)
# metal/roughness (G rough, B metal)
rough = fmix(leather, 0.45, 0.65); rough = fmix(fur, rough, 0.9); rough = fmix(mx(rivets, buckle), rough, 0.3)
metal = M('ROUND', metal_m)
cc = N.new('ShaderNodeCombineColor'); cc.inputs[0].default_value = 1.0; L.new(rough, cc.inputs[1]); L.new(metal, cc.inputs[2])
# height for the normal map: grooves in, ridge and rivets out, strap and rim edges, fur strands
h = M('MULTIPLY', noise(90.0, 6.0, 0.6), 0.15)   # (round 2: only a fine hand-worked grain; the plates and straps come from the Meshy picture)
bump = N.new('ShaderNodeBump'); bump.inputs['Strength'].default_value = 0.6; bump.inputs['Distance'].default_value = 0.004
L.new(h, bump.inputs['Height']); L.new(bump.outputs[0], bsdf.inputs['Normal'])
emit = N.new('ShaderNodeEmission')
me.materials.append(mat)

sc = bpy.context.scene; sc.render.engine = 'CYCLES'; sc.cycles.samples = 4; sc.cycles.device = 'CPU'
bk = sc.render.bake; bk.margin = 8; bk.use_selected_to_active = False
def bake(kind, src, name, colour):
    img = bpy.data.images.new(name, TEX, TEX, alpha=False, float_buffer=False)
    img.colorspace_settings.name = 'sRGB' if colour else 'Non-Color'
    tn = N.new('ShaderNodeTexImage'); tn.image = img; N.active = tn; tn.select = True
    if kind == 'EMIT':
        for l in list(out.inputs[0].links): L.remove(l)
        L.new(src, emit.inputs[0]); L.new(emit.outputs[0], out.inputs[0])
        bpy.ops.object.bake(type='EMIT')
    else:
        for l in list(out.inputs[0].links): L.remove(l)
        L.new(bsdf.outputs[0], out.inputs[0])
        bk.normal_space = 'TANGENT'
        bpy.ops.object.bake(type='NORMAL')
    N.remove(tn)
    img.filepath_raw = os.path.join(OUT, name + ".png"); img.file_format = 'PNG'; img.save()
    log("baked %s" % name)
    return img
bpy.ops.object.select_all(action='DESELECT'); ob.select_set(True); bpy.context.view_layer.objects.active = ob
ib = bake('EMIT', col, "chest_base", True)
im = bake('EMIT', cc.outputs[0], "chest_mr", False)
inn = bake('NORMAL', None, "chest_normal", False)

# ---- 5. (round 2) the original Meshy cuirass's own painting, projected onto the shell where it reaches; the painted fallback elsewhere ----
MESHY = os.environ.get("TC_MESHY", os.path.join(os.path.dirname(OUT), "lo_chest_meshy.glb"))
if os.path.exists(MESHY):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=MESHY)
    src = next(o for o in bpy.data.objects if o not in before and o.type == 'MESH')
    for o in bpy.data.objects:
        if o not in before and o != src: bpy.data.objects.remove(o)
    src.parent = None; src.matrix_world = Matrix.Identity(4)
    pj = bpy.data.images.new("proj", TEX, TEX, alpha=True, float_buffer=False)
    pj.pixels.foreach_set(np.tile(np.array([1, 0, 1, 0], dtype=np.float32), TEX * TEX))
    tn = N.new('ShaderNodeTexImage'); tn.image = pj; N.active = tn
    for l in list(out.inputs[0].links): L.remove(l)
    L.new(bsdf.outputs[0], out.inputs[0])
    bk.use_selected_to_active = True; bk.cage_extrusion = 0.05; bk.max_ray_distance = 0.10; bk.margin = 0
    bk.use_pass_direct = False; bk.use_pass_indirect = False; bk.use_pass_color = True
    bpy.ops.object.select_all(action='DESELECT'); src.select_set(True); ob.select_set(True); bpy.context.view_layer.objects.active = ob
    bpy.ops.object.bake(type='DIFFUSE')
    bk.use_selected_to_active = False
    N.remove(tn)
    P_ = np.array(pj.pixels[:], dtype=np.float32).reshape(-1, 4)
    hitm = ~((P_[:, 0] > 0.99) & (P_[:, 1] < 0.01) & (P_[:, 2] > 0.99))
    # grow the hit mask's edge softly into the fallback
    B_ = np.array(ib.pixels[:], dtype=np.float32).reshape(-1, 4)
    B_[hitm, :3] = P_[hitm, :3]
    ib.pixels.foreach_set(B_.ravel()); ib.save()
    # metal/roughness from the painting: grey and dark is steel (0.45), the rest leather and fur (0.65)
    c = P_[:, :3]; mxc = c.max(1); mnc = c.min(1); sat = (mxc - mnc) / np.maximum(mxc, 1e-4)
    steel = (sat < 0.30) & (mxc < 0.5)
    M_ = np.array(im.pixels[:], dtype=np.float32).reshape(-1, 4)
    M_[hitm, 1] = np.where(steel[hitm], 0.45, 0.65); M_[hitm, 2] = np.where(steel[hitm], 1.0, 0.0)
    im.pixels.foreach_set(M_.ravel()); im.save()
    bpy.data.objects.remove(src)
    log("Meshy painting projected on %.0f%% of the picture" % (100 * hitm.mean()))

# the glTF material: three pictures
for n in list(N): N.remove(n)
out = N.new('ShaderNodeOutputMaterial'); bsdf = N.new('ShaderNodeBsdfPrincipled'); L.new(bsdf.outputs[0], out.inputs[0])
tb = N.new('ShaderNodeTexImage'); tb.image = ib; L.new(tb.outputs[0], bsdf.inputs['Base Color'])
tm = N.new('ShaderNodeTexImage'); tm.image = im; sp = N.new('ShaderNodeSeparateColor'); L.new(tm.outputs[0], sp.inputs[0])
L.new(sp.outputs[1], bsdf.inputs['Roughness']); L.new(sp.outputs[2], bsdf.inputs['Metallic'])
tnm = N.new('ShaderNodeTexImage'); tnm.image = inn; nm = N.new('ShaderNodeNormalMap'); L.new(tnm.outputs[0], nm.inputs['Color']); L.new(nm.outputs[0], bsdf.inputs['Normal'])

N.active = tb
if RENDER:
    body.data.materials  # (his own pictures)
    sc.render.engine = 'BLENDER_WORKBENCH'; sc.display.shading.color_type = 'TEXTURE'; sc.display.shading.light = 'STUDIO'
    sc.render.resolution_x, sc.render.resolution_y = 900, 900
    cam = bpy.data.objects.new("C", bpy.data.cameras.new("C")); sc.collection.objects.link(cam); sc.camera = cam
    cam.data.type = 'ORTHO'; cam.data.ortho_scale = 1.2
    for nm_, d in (("front", Vector((0, -1, 0))), ("back", Vector((0, 1, 0))), ("side", Vector((-1, 0, 0))), ("q", Vector((-0.7, -0.7, 0.2)).normalized()), ("qb", Vector((0.7, 0.7, 0.2)).normalized())):
        cam.location = Vector((0, 0, 1.5)) + d * 6; cam.rotation_euler = (-d).to_track_quat('-Z', 'Y').to_euler()
        sc.render.filepath = os.path.join(OUT, "shell_%s.png" % nm_); bpy.ops.render.render(write_still=True)

bpy.ops.object.select_all(action='DESELECT'); ob.select_set(True)
bpy.ops.export_scene.gltf(filepath=os.path.join(OUT, "lo_chest.glb"), use_selection=True, export_format='GLB')
P = np.array([tuple(v.co) for v in me.vertices])
log("wrote lo_chest.glb: %d faces, box %s .. %s" % (len(me.polygons), P.min(0).round(3), P.max(0).round(3)))
