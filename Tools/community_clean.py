# The owner's Meshy community models (CC0, Art/Community/Sources.md; originals in Art/Community/Originals, git-ignored), 2026-12-11.
# Run in Blender: blender -b -P Tools/community_clean.py -- <Art/Community/Originals> <out dir> [names]   (Tools/BuildCommunity.ps1 runs it)
# Writes <out>/<Name>.fbx (cm, game frame, origin at the middle of the foot, UCX_ hulls) and T_<Name>_Base/MR/Normal.png, plus
# <out>/preview/<Name>_a/_b.png (textured Blender views, for a first look at the colours only; judge the look in the game).
# Two modes (COMM below):
#   keep: building_reduce.py's way for buildings and big set pieces: welded, collapse-decimated to 'reduce' triangles (Nanite in the game),
#         the model's own UVs and pictures kept (base at most 4096).
#   bake: prop_clean.py's / worldprop_clean.py's bake=True way for smaller props drawn many times: welded, decimated to 'reduce', fresh UVs,
#         pictures baked from the full model (base 2048, normal and metal/roughness 1024); LODs and no Nanite in the game.
# Size: ("h", cm) the height, or ("long", cm) the longest side. axes: where the model's own x, y, z go in the game's frame (Blender's
# glTF import is already z-up); front is game +Y after the axes. The origin goes to the middle of the foot, at the lowest point.
# Colour (owner's art direction: rich brown wood, not yellow or orange; dark steel; no rust, grime or dirt; rich clean colours): 'paint' is a
# list of classes; each pixel of the base picture goes to the first class whose test (numpy arrays: H hue degrees, S, V, G = the share of
# grey pixels round it, B = brightness round it) passes, and is repainted:
#   to=(hue, sat, val): one clean colour, keeping 'fine' of the fine detail (grain, joints; grime and specks are fine detail too) and 'slow'
#   of the gentle shading, and 'keep' of each pixel's own hue offset; to=None keeps the pixel's own hue and saturation (pulled 'pull' of the
#   way to the class's own mean saturation) and only evens its value ('fine', 'slow', 'gain').
#   metal/rough: what the class gets in the metal/roughness picture (G roughness, B metal); Meshy often paints wood as metal, which the game
#   draws as black mirrors (ProjectNotes, the longbow).
# Pixels no class takes keep their colour, with metal 0 and roughness 0.8.
import bpy, bmesh, os, sys, math
import numpy as np
from mathutils import Vector, Matrix

a = sys.argv[sys.argv.index("--") + 1:]
src, out = a[0], a[1]
os.makedirs(out, exist_ok=True); os.makedirs(os.path.join(out, "preview"), exist_ok=True)

# ---- paint classes
WARM = lambda H, S: ((H < 62.0) | (H > 340.0)) & (S > 0.22)
def C(name, test, to=None, fine=0.6, slow=0.3, keep=0.15, pull=0.0, gain=1.0, metal=0.0, rough=0.75):
    return dict(name=name, test=test, to=to, fine=fine, slow=slow, keep=keep, pull=pull, gain=gain, metal=metal, rough=rough)
WOOD_TO = (23.0, 0.60, 0.21)          # rich medium-dark brown (prop_clean's wood is 25, 0.74, 0.28; 0.30 still read orange in the sun on the chest and forge, 2026-12-11)
STEEL_TO = (215.0, 0.08, 0.19)        # dark steel, a hint of blue
RUST = lambda H, S, V, G, B: WARM(H, S) & (G > 0.4)                       # orange specks inside grey metal
wood = lambda **k: C("wood", lambda H, S, V, G, B: WARM(H, S), WOOD_TO, **({"fine": 0.55, "slow": 0.3} | k))
steel = lambda **k: C("steel", lambda H, S, V, G, B: (S < 0.2) & (V < 0.7), STEEL_TO, **({"fine": 0.35, "slow": 0.4, "metal": 0.55, "rough": 0.45} | k))
rust = lambda **k: C("rust", RUST, STEEL_TO, **({"fine": 0.2, "slow": 0.3, "metal": 0.55, "rough": 0.45} | k))
clean = lambda **k: C("clean", lambda H, S, V, G, B: V >= 0.0, None, **({"fine": 0.65, "slow": 0.8} | k))
brown = lambda **k: C("brown", lambda H, S, V, G, B: WARM(H, S), (24.0, None, None), **({"fine": 0.6, "slow": 0.7, "keep": 0.5, "gain": 0.92} | k))
# buildings: the warm parts (timber, doors, roofs) pulled half way to brown, keeping their own saturation and shading; the rest only cleaned
BUILD = lambda: [brown(), clean()]

COMM = {
    # --- buildings and set pieces: keep mode, Nanite
    "Cottage":       dict(file="Cottage_Gadus.glb", mode="keep", size=("h", 760.0), reduce=300000, paint=BUILD()),
    "HouseStone":    dict(file="HouseStone_rawchex.glb", mode="keep", size=("h", 700.0), reduce=300000, paint=BUILD()),
    "HouseTimber":   dict(file="HouseTimber_rawchex.glb", mode="keep", size=("h", 800.0), reduce=300000, paint=BUILD()),
    "HouseTwoStory": dict(file="HouseTwoStory_rawchex.glb", mode="keep", size=("h", 950.0), reduce=800000, paint=BUILD()),
    "HouseTall":     dict(file="HouseTall_ricoelyes.glb", mode="keep", size=("h", 1100.0), reduce=300000, paint=BUILD()),
    "Inn":           dict(file="Inn_joonbumpark864.glb", mode="keep", size=("h", 1000.0), reduce=300000, fleck=80,
                          paint=BUILD()),
    "SmithyShed":    dict(file="SmithyShed_joonbumpark864.glb", mode="keep", size=("h", 560.0), reduce=300000, paint=BUILD()),
    "Gatehouse":     dict(file="Gatehouse_joonbumpark864.glb", mode="keep", size=("h", 950.0), reduce=300000,
                          paint=[C("banner", lambda H, S, V, G, B: ((H < 12.0) | (H > 330.0)) & (S > 0.45), None, fine=0.6, slow=0.8), brown(), clean()]),
    "Watermill":     dict(file="Watermill_gregorycrost.glb", mode="keep", size=("h", 900.0), reduce=300000, paint=BUILD()),
    "Windmill":      dict(file="Windmill_missa.glb", mode="keep", size=("h", 1500.0), reduce=300000, paint=BUILD()),
    "MineHead":      dict(file="MineHead_jefasmiranda.glb", mode="keep", size=("h", 600.0), reduce=300000, paint=BUILD()),
    "CoalMine":      dict(file="CoalMine_NovaNix.glb", mode="keep", size=("h", 650.0), reduce=300000, paint=BUILD()),
    "RockAdit":      dict(file="RockAdit_sheikh28.glb", mode="keep", size=("h", 550.0), reduce=250000, paint=[C("timber", lambda H, S, V, G, B: WARM(H, S) & (S > 0.45), WOOD_TO, fine=0.55, slow=0.3), C("rock", lambda H, S, V, G, B: V >= 0.0, (32.0, 0.14, None), fine=0.6, slow=0.7, keep=0.3, gain=0.95)]),
    "ShipwreckStern": dict(file="ShipwreckStern_jered7k.glb", mode="keep", size=("h", 800.0), reduce=300000, paint=BUILD()),
    # --- props: bake mode (LODs, no Nanite), except the light ones kept as they are
    "Brazier":       dict(file="Brazier_RaBBiTStudios.glb", mode="bake", size=("h", 130.0), reduce=24000,
                          paint=[C("iron", lambda H, S, V, G, B: V >= 0.0, STEEL_TO, fine=0.15, slow=0.4, keep=0.0, metal=0.55, rough=0.45)]),
    "CampKitchen":   dict(file="CampKitchen_jgeers.glb", mode="bake", size=("long", 230.0), reduce=30000,
                          paint=[C("ember", lambda H, S, V, G, B: WARM(H, S) & (V > 0.55) & (S > 0.5), None, fine=0.8, slow=0.8), rust(), brown(), clean()]),
    "ForgeTable":    dict(file="ForgeTable_eclips753.glb", mode="bake", size=("h", 240.0), reduce=24000, paint=[rust(), wood(), steel()]),
    "CrystalCluster": dict(file="CrystalCluster_editshifter.glb", mode="bake", size=("h", 180.0), reduce=16000, paint=[clean(fine=0.7, slow=0.8)]),
    "HideStretcher": dict(file="HideStretcher_styps85.glb", mode="bake", size=("h", 190.0), reduce=12000, paint=[C("frame", lambda H, S, V, G, B: WARM(H, S) & (S > 0.55) & (V < 0.85), WOOD_TO, fine=0.55, slow=0.3), clean(fine=0.7, slow=0.8)]),
    "LanternPost":   dict(file="LanternPost_LiamWade.glb", mode="bake", size=("h", 300.0), reduce=8000,
                          paint=[C("glass", lambda H, S, V, G, B: WARM(H, S) & (V > 0.6), None, fine=0.8, slow=0.8), rust(), wood(), steel()]),
    "StoneWell":     dict(file="StoneWell_togaykurtulus.glb", mode="bake", size=("h", 340.0), reduce=24000, paint=[C("wood", lambda H, S, V, G, B: WARM(H, S) & (S > 0.4), WOOD_TO, fine=0.55, slow=0.3), clean()]),
    "TreasureChest": dict(file="TreasureChest_mintcinder.glb", mode="bake", size=("long", 110.0), reduce=14000, paint=[rust(), wood(), steel()]),
    "RecurveBow":    dict(file="RecurveBow_Gadus.glb", mode="bake", size=("long", 150.0), reduce=8000, hulls=None, paint=[rust(), wood(), steel()]),
    "Sled":          dict(file="Sled_trixitys.glb", mode="keep", size=("long", 150.0), reduce=300000, nanite=False, paint=[wood(), steel()]),
    "FurRug":        dict(file="FurRug_anteryasa.glb", mode="keep", size=("long", 200.0), reduce=300000, nanite=False, hulls=None, paint=[clean(fine=0.8, slow=0.8)]),
    # --- mining rocks (2026-12-11, agent minerocks; Docs/Polish/MineRocks.md): our own Meshy models (Art/MineRocks/Originals), shared bodies
    # coloured by ore in the game (M_OreRock, M_OreAccent; Tools/minerock_material.py), so only cleaned here
    "MineBodyA":     dict(file="bodyA.glb", mode="bake", size=("h", 92.0), reduce=6000, paint=[clean(fine=0.7, slow=0.8)]),
    "MineBodyB":     dict(file="bodyB.glb", mode="bake", size=("h", 128.0), reduce=6000, paint=[clean(fine=0.7, slow=0.8)]),
    "MineBodyC":     dict(file="bodyC.glb", mode="bake", size=("h", 68.0), reduce=6000, paint=[clean(fine=0.7, slow=0.8)]),
    "MineSeam":      dict(file="seam.glb", mode="bake", size=("h", 210.0), reduce=6000, paint=[clean(fine=0.7, slow=0.8)]),
    "MineNugget":    dict(file="nugget.glb", mode="bake", size=("h", 24.0), reduce=1500, hulls=None, paint=[clean(fine=0.7, slow=0.8)]),
    "MineCrystal":   dict(file="crystal.glb", mode="bake", size=("h", 50.0), reduce=1200, hulls=None, paint=[clean(fine=0.7, slow=0.8)]),
}
names = a[2:] or list(COMM)
IDX = {"X": 0, "Y": 1, "Z": 2}

def axis_matrix(ax):
    m = Matrix.Identity(3)
    for col, s in enumerate(ax):
        sign = -1.0 if s[0] == "-" else 1.0
        for row in range(3): m[row][col] = 0.0
        m[IDX[s[-1]]][col] = sign
    return m

def tex_node(mat, sock_name):
    pr = next(n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    stack = [pr.inputs[sock_name]]
    while stack:
        s = stack.pop()
        for l in s.links:
            n = l.from_node
            if n.type == "TEX_IMAGE": return n
            stack.extend(n.inputs)
    return None

def blur(a_, rad):
    for ax in (0, 1):
        c = np.cumsum(a_, axis=ax, dtype=np.float64)
        n = a_.shape[ax]
        hi_ = np.minimum(np.arange(n) + rad, n - 1); lo_ = np.maximum(np.arange(n) - rad - 1, -1)
        t = np.take(c, hi_, axis=ax); b_v = np.take(c, np.maximum(lo_, 0), axis=ax)
        shape = [1, 1]; shape[ax] = n
        a_ = t - np.where(lo_.reshape(shape) < 0, 0.0, b_v)
    return a_

def pixels(im):
    W, H = im.size
    arr = np.empty(W * H * 4, dtype=np.float32); im.pixels.foreach_get(arr)
    return arr.reshape(H, W, 4)

def new_image(name, arr, noncolor=False):
    H, W = arr.shape[:2]
    im = bpy.data.images.new(name, W, H, alpha=True)
    if noncolor: im.colorspace_settings.name = "Non-Color"
    im.pixels.foreach_set(arr.reshape(-1).astype(np.float32)); im.update()
    return im

def save(im, path):
    im.filepath_raw = path; im.file_format = "PNG"; im.save()

def hsv_to_rgb(Hn, Sn, Vn):
    h6 = (Hn % 360.0) / 60.0; X = 1.0 - np.abs(h6 % 2.0 - 1.0)
    Cn = Vn * Sn; Xn = Cn * X; m = Vn - Cn
    seg = np.floor(h6).astype(np.int32) % 6
    z = 0 * Cn
    R = np.choose(seg, [Cn, Xn, z, z, Xn, Cn]); G = np.choose(seg, [Xn, Cn, Cn, Xn, z, z]); B = np.choose(seg, [z, z, Xn, Cn, Cn, Xn])
    return R + m, G + m, B + m

def paint(arr, classes, name, frad=256):
    # repaints the base picture by class; returns the class index per pixel (-1: none)
    rgb = arr[..., :3]
    V = rgb.max(axis=2); Cc = V - rgb.min(axis=2); S = Cc / np.maximum(V, 1e-4)
    r_, g_, b_ = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    Hd = np.where(V == r_, ((g_ - b_) / np.maximum(Cc, 1e-6)) % 6.0, np.where(V == g_, (b_ - r_) / np.maximum(Cc, 1e-6) + 2.0, (r_ - g_) / np.maximum(Cc, 1e-6) + 4.0)) * 60.0
    Hd = np.where(Cc < 1e-6, 0.0, Hd)
    Hh, Ww = V.shape
    rad = max(3, Ww // frad)
    used = V > 0.004
    nb = blur(np.ones_like(V, dtype=np.float64), rad)
    G = blur(((S < 0.2) & used).astype(np.float64), rad) / np.maximum(nb, 1.0)
    Bv = blur(V.astype(np.float64), rad) / np.maximum(nb, 1.0)
    cls = np.full(V.shape, -1, dtype=np.int16)
    for i, c in enumerate(classes):
        m = (cls < 0) & used & c["test"](Hd, S, V, G, Bv)
        cls[m] = i
    # unfleck: a pixel inside a region of another class (over 70% of its neighbours) that its own class barely holds (under 25%) joins that
    # class and loses its fine detail: rust and grime specks, white flecks on roofs
    fleck = np.zeros(V.shape, dtype=bool)
    if len(classes) > 1:
        own = np.zeros(V.shape, dtype=np.float32); best = np.zeros(V.shape, dtype=np.float32); arg = np.full(V.shape, -1, dtype=np.int16)
        for i in range(len(classes)):
            sh = (blur((cls == i).astype(np.float64), rad) / np.maximum(nb, 1.0)).astype(np.float32)
            own = np.where(cls == i, sh, own)
            better = sh > best; best = np.where(better, sh, best); arg = np.where(better, i, arg)
        fleck = used & (arg != cls) & (best > 0.7) & (own < 0.25)
        cls = np.where(fleck, arg, cls)
        print("CPROP", name, "unfleck %.2f%% of the picture" % (100.0 * fleck.mean()))
    srad = max(4, Ww // 48)
    outR, outG, outB = r_.copy(), g_.copy(), b_.copy()
    report = []
    for i, c in enumerate(classes):
        m = cls == i
        if not m.any(): continue
        wt = blur(m.astype(np.float64), srad)
        slow = blur(np.where(m, V, 0.0), srad) / np.maximum(wt, 1.0)
        fine = np.where(m & ~fleck, V / np.maximum(slow, 0.02), 1.0)
        mean_ = max(float(V[m].mean()), 0.02)
        if c["to"] is not None:
            h0, s0, v0 = c["to"]
            if v0 is None: v0 = c["gain"] * mean_
            Vn = v0 * np.power(np.maximum(slow, 0.02) / mean_, c["slow"]) * np.power(np.maximum(fine, 0.0), c["fine"])
            dh = ((Hd - h0 + 180.0) % 360.0) - 180.0
            Hn = (h0 + c["keep"] * np.clip(dh, -40.0, 40.0)) % 360.0
            Sn = np.clip(s0 + 0.15 * (S - s0), 0.0, 1.0) if s0 is not None else np.minimum(S, 0.72)
        else:
            Vn = c["gain"] * mean_ * np.power(np.maximum(slow, 0.02) / mean_, c["slow"]) * np.power(np.maximum(fine, 0.0), c["fine"])
            Hn = Hd
            Sn = S + c["pull"] * (float(S[m].mean()) - S)
        Vn = np.clip(Vn, 0.0, 1.0); Sn = np.clip(Sn, 0.0, 1.0)
        R, Gc, B = hsv_to_rgb(Hn, Sn, Vn)
        outR = np.where(m, R, outR); outG = np.where(m, Gc, outG); outB = np.where(m, B, outB)
        report.append("%s %.0f%% (v %.2f)" % (c["name"], 100.0 * m[used].mean() if used.any() else 0.0, mean_))
    arr[..., 0] = outR; arr[..., 1] = outG; arr[..., 2] = outB
    print("CPROP", name, "paint:", ", ".join(report))
    return cls

def mr_from(cls, classes, size):
    # metal/roughness picture (R unused, G roughness, B metal) at 'size' from the class map
    H, W = cls.shape
    ys = (np.arange(size) * H // size); xs = (np.arange(size) * W // size)
    c = cls[ys][:, xs]
    out_ = np.zeros((size, size, 4), dtype=np.float32); out_[..., 3] = 1.0
    out_[..., 1] = 0.8
    for i, k in enumerate(classes):
        m = c == i
        out_[..., 1][m] = k["rough"]; out_[..., 2][m] = k["metal"]
    return out_

def to_game(o, P):
    me = o.data
    M3 = axis_matrix(P.get("axes", ("X", "Y", "Z")))
    for v in me.vertices: v.co = M3 @ v.co
    if M3.determinant() < 0:
        bm = bmesh.new(); bm.from_mesh(me); bmesh.ops.reverse_faces(bm, faces=bm.faces); bm.to_mesh(me); bm.free()
    co = np.empty(len(me.vertices) * 3, dtype=np.float64); me.vertices.foreach_get("co", co); co = co.reshape(-1, 3)
    lo, hi = co.min(0), co.max(0)
    kind, cm = P["size"]
    S = cm / ((hi[2] - lo[2]) if kind == "h" else (hi - lo).max())
    g = np.array([(lo[0] + hi[0]) * 0.5, (lo[1] + hi[1]) * 0.5, lo[2]])
    co = (co - g) * S
    me.vertices.foreach_set("co", co.reshape(-1).astype(np.float32)); me.update()

def open_edges(me):
    bm = bmesh.new(); bm.from_mesh(me); n = sum(1 for e in bm.edges if e.is_boundary); bm.free(); return n

def reduce(o, budget):
    me = o.data
    bm = bmesh.new(); bm.from_mesh(me)
    ext = max((max(v.co[i] for v in bm.verts) - min(v.co[i] for v in bm.verts)) for i in range(3))
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=ext * 1e-5)
    bm.to_mesh(me); bm.free(); me.update()
    n = sum(len(p.vertices) - 2 for p in me.polygons)
    if n > budget:
        bpy.ops.object.select_all(action="DESELECT"); bpy.context.view_layer.objects.active = o; o.select_set(True)
        md = o.modifiers.new("Dec", "DECIMATE"); md.decimate_type = "COLLAPSE"; md.ratio = budget / float(n); md.use_collapse_triangulate = True
        bpy.ops.object.modifier_apply(modifier=md.name)
    me = o.data
    if me.has_custom_normals:
        bpy.context.view_layer.objects.active = o
        try: bpy.ops.mesh.customdata_custom_splitnormals_clear()
        except Exception as e_: print("CPROP custom normals kept:", e_)
    me.shade_smooth(); me.set_sharp_from_angle(angle=math.radians(50.0))

def bake(o, hi, name, size=2048):
    # fresh UVs on the reduced model and its pictures baked from the full one (worldprop_clean.py's bake)
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"; sc.cycles.device = "CPU"; sc.cycles.samples = 1
    me = o.data
    old = [l.name for l in me.uv_layers]
    uvb = me.uv_layers.new(name="Bake"); me.uv_layers.active = uvb
    bpy.ops.object.select_all(action="DESELECT")
    bpy.context.view_layer.objects.active = o; o.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(66.0), island_margin=0.003)
    bpy.ops.object.mode_set(mode="OBJECT")
    hmat = hi.data.materials[0]
    tb = tex_node(hmat, "Base Color"); tn = tex_node(hmat, "Normal")
    lmat = bpy.data.materials.new("Baked"); lmat.use_nodes = True
    me.materials.clear(); me.materials.append(lmat)
    ln = lmat.node_tree.nodes
    tgt = ln.new("ShaderNodeTexImage")
    def img(tag, sz, noncolor):
        im = bpy.data.images.new("%s_%s" % (tag, name), sz, sz, alpha=True)
        if noncolor: im.colorspace_settings.name = "Non-Color"
        return im
    co = np.empty(len(me.vertices) * 3); me.vertices.foreach_get("co", co); co = co.reshape(-1, 3)
    diag = float(np.linalg.norm(co.max(0) - co.min(0)))
    hi.select_set(True); o.select_set(True); bpy.context.view_layer.objects.active = o
    kw = dict(use_selected_to_active=True, cage_extrusion=0.006 * diag, max_ray_distance=0.02 * diag, margin=16, use_clear=True)
    got = {}
    if tn:
        im = img("Normal", size // 2, True); tgt.image = im; ln.active = tgt
        bpy.ops.object.bake(type="NORMAL", normal_space="TANGENT", **kw); got["Normal"] = im
    out_node = next(n for n in hmat.node_tree.nodes if n.type == "OUTPUT_MATERIAL")
    em = hmat.node_tree.nodes.new("ShaderNodeEmission")
    hmat.node_tree.links.new(em.outputs[0], out_node.inputs["Surface"])
    hmat.node_tree.links.new(tb.outputs["Color"], em.inputs["Color"])
    im = img("Base", size, False); tgt.image = im; ln.active = tgt
    bpy.ops.object.bake(type="EMIT", **kw); got["Base"] = im
    for n_ in old: me.uv_layers.remove(me.uv_layers[n_])
    bpy.data.objects.remove(hi, do_unlink=True)
    return got

def hulls_for(o, P, name):
    spec = P.get("hulls", "auto")
    if spec is None: return []
    me = o.data
    co = np.empty(len(me.vertices) * 3); me.vertices.foreach_get("co", co); co = co.reshape(-1, 3)
    lo, hi = co.min(0), co.max(0)
    cell = spec[0] if spec != "auto" else max(30.0, float(max(hi[0] - lo[0], hi[1] - lo[1])) / 6.0)
    lowest = spec[1] if spec != "auto" else 10.0
    keys = np.floor(co[:, :2] / cell).astype(np.int64)
    order = np.lexsort((keys[:, 1], keys[:, 0])); keys = keys[order]; pts = co[order]
    cuts = np.nonzero(np.any(np.diff(keys, axis=0) != 0, axis=1))[0] + 1
    hulls = []
    for ps in np.split(pts, cuts):
        if len(ps) < 8: continue
        if ps[:, 2].max() < lowest: continue
        if len(ps) > 4000: ps = ps[np.linspace(0, len(ps) - 1, 4000).astype(np.int64)]
        hb = bmesh.new()
        for p in ps: hb.verts.new(Vector(p))
        res = bmesh.ops.convex_hull(hb, input=hb.verts[:])
        loose = list({v for v in list(res.get("geom_interior", [])) + list(res.get("geom_unused", [])) if isinstance(v, bmesh.types.BMVert)})
        if loose: bmesh.ops.delete(hb, geom=loose, context="VERTS")
        if len(hb.faces) < 4: hb.free(); continue
        if len(hb.verts) > 64: bmesh.ops.dissolve_limit(hb, angle_limit=math.radians(8.0), verts=hb.verts[:], edges=hb.edges[:])
        hm = bpy.data.meshes.new("UCX_%s_%02d" % (name, len(hulls)))
        hb.to_mesh(hm); hb.free()
        ho = bpy.data.objects.new(hm.name, hm); bpy.context.scene.collection.objects.link(ho)
        hulls.append(ho)
    print("CPROP", name, "collision hulls", len(hulls), "cell %.0f cm" % cell)
    return hulls

def preview(o, base, name, lo, hi):
    # textured workbench views from front-left and back-right (colour check only)
    sc = bpy.context.scene
    sc.render.engine = "BLENDER_WORKBENCH"; sc.display.shading.light = "STUDIO"; sc.display.shading.color_type = "TEXTURE"
    sc.render.resolution_x = 420; sc.render.resolution_y = 420
    mat = bpy.data.materials.new("Prev"); mat.use_nodes = True
    nt = mat.node_tree; pr = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
    tn = nt.nodes.new("ShaderNodeTexImage"); tn.image = base; nt.links.new(tn.outputs["Color"], pr.inputs["Base Color"]); nt.nodes.active = tn
    o.data.materials.clear(); o.data.materials.append(mat)
    ctr = (Vector(lo) + Vector(hi)) / 2; rad = (Vector(hi) - Vector(lo)).length / 2
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); sc.collection.objects.link(cam); sc.camera = cam
    cam.data.clip_end = rad * 20; cam.data.clip_start = rad * 0.01
    for tag, d in (("a", (-0.8, 1.2, 0.55)), ("b", (1.0, -1.1, 0.5))):
        D = Vector(d).normalized(); cam.location = ctr + D * rad * 2.5
        cam.rotation_euler = (ctr - cam.location).to_track_quat("-Z", "Y").to_euler()
        sc.render.filepath = os.path.join(out, "preview", "%s_%s.png" % (name, tag))
        bpy.ops.render.render(write_still=True)
    bpy.data.objects.remove(cam, do_unlink=True)

for name in names:
    P = COMM[name]
    f = os.path.join(src, P["file"])
    if not os.path.exists(f): print("CPROP missing", f); continue
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=f)
    ms = [x for x in bpy.data.objects if x.type == "MESH"]
    bpy.ops.object.select_all(action="DESELECT")
    for x in ms: x.select_set(True)
    o = ms[0]; bpy.context.view_layer.objects.active = o
    if len(ms) > 1: bpy.ops.object.join()
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    for x in [x for x in bpy.data.objects if x.type != "MESH"]: bpy.data.objects.remove(x, do_unlink=True)
    me = o.data
    tris0 = sum(len(p.vertices) - 2 for p in me.polygons)
    mat = me.materials[0]
    tbn = tex_node(mat, "Base Color")
    if tbn.image.size[0] > 4096: tbn.image.scale(4096, 4096)
    to_game(o, P)
    if P["mode"] == "bake":
        hi = o.copy(); hi.data = o.data.copy(); bpy.context.scene.collection.objects.link(hi)
        reduce(o, P["reduce"])
        got = bake(o, hi, name)
        base_im = got["Base"]; nrm_im = got.get("Normal"); mr_size = 1024
    else:
        reduce(o, P["reduce"])
        base_im = tbn.image
        nn = tex_node(mat, "Normal"); nrm_im = nn.image if nn else None
        mm = tex_node(mat, "Metallic") or tex_node(mat, "Roughness")
        mr_size = mm.image.size[0] if mm else 2048
    me = o.data
    arr = pixels(base_im)
    cls = paint(arr, P["paint"], name, P.get("fleck", 256))
    base_new = new_image("T_%s_Base" % name, arr)
    save(base_new, os.path.join(out, "T_%s_Base.png" % name))
    save(new_image("T_%s_MR" % name, mr_from(cls, P["paint"], min(mr_size, 2048)), True), os.path.join(out, "T_%s_MR.png" % name))
    if nrm_im is not None:
        narr = pixels(nrm_im)
        if narr.shape[1] > 2048:   # (normal pictures at most 2048)
            narr = narr[::narr.shape[0] // 2048, ::narr.shape[1] // 2048]
        save(new_image("T_%s_Normal" % name, narr, True), os.path.join(out, "T_%s_Normal.png" % name))
    else:
        flat = np.zeros((256, 256, 4), dtype=np.float32); flat[..., 0] = 0.5; flat[..., 1] = 0.5; flat[..., 2] = 1.0; flat[..., 3] = 1.0
        save(new_image("T_%s_Normal" % name, flat, True), os.path.join(out, "T_%s_Normal.png" % name))
    co = np.empty(len(me.vertices) * 3); me.vertices.foreach_get("co", co); co = co.reshape(-1, 3)
    lo, hi_ = co.min(0), co.max(0)
    tris = sum(len(p.vertices) - 2 for p in me.polygons)
    print("CPROP %s mode %s tris %d -> %d size cm %s open edges %d base %dx%d" % (name, P["mode"], tris0, tris, tuple(int(round(x)) for x in (hi_ - lo)), open_edges(me), base_new.size[0], base_new.size[1]))
    preview(o, base_new, name, lo, hi_)
    hulls = hulls_for(o, P, name)
    # out to FBX: Blender's y -> the game's -y under the importer's scene conversion (as prop_clean.py / worldprop_clean.py)
    o.name = name; o.data.name = name
    for ob in [o] + hulls:
        c2 = np.empty(len(ob.data.vertices) * 3); ob.data.vertices.foreach_get("co", c2); c2 = c2.reshape(-1, 3); c2[:, 1] *= -1.0
        ob.data.vertices.foreach_set("co", c2.reshape(-1)); ob.data.update()
        bm = bmesh.new(); bm.from_mesh(ob.data); bmesh.ops.reverse_faces(bm, faces=bm.faces); bm.to_mesh(ob.data); bm.free(); ob.data.update()
    bpy.ops.object.select_all(action="DESELECT")
    for ob in [o] + hulls: ob.select_set(True)
    bpy.context.view_layer.objects.active = o
    fbx = os.path.join(out, name + ".fbx")
    bpy.ops.export_scene.fbx(filepath=fbx, use_selection=True, object_types={"MESH"}, apply_scale_options="FBX_SCALE_NONE", global_scale=0.01, apply_unit_scale=True,
                             axis_forward="-Y", axis_up="Z", mesh_smooth_type="FACE", use_tspace=True, bake_anim=False, add_leaf_bones=False, path_mode="COPY", embed_textures=False)
    with open(os.path.join(out, name + ".info"), "w") as fh:
        fh.write("%s mode=%s nanite=%d tris0=%d tris=%d size=%d,%d,%d hulls=%d\n" % (name, P["mode"], int(P.get("nanite", P["mode"] == "keep")), tris0, tris,
                 *(int(round(x)) for x in (hi_ - lo)), len(hulls)))
    print("CPROP wrote", fbx)
