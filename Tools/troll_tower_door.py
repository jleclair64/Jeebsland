# Steele Creek's watchtower gets a door at its base (2026-11-29/30; Docs/TrollTownPlan.md: it had none, only the ladder up the side).
# Usage: blender -b -P Tools/troll_tower_door.py -- <in.glb> <out.glb>
# Meshy's model in Blender axes after the glTF import: +Z up, the front (ladder on its right) faces -Y; 1.903 units tall = 700 cm in
# game (1 unit = 3.68 m). Round 2 (review 2026-11-30: the first door was a flat-coloured sticker over the frame): everything new is made
# from copies of the model's own painted pieces, so it keeps the hand-painted look:
#   1. the stone base's front is built up round the doorway into a stone gatehouse block, from copies of its own stone courses;
#   2. a doorway 1.36 m wide and 2.45 m high is cut through the front;
#   3. the door is six of the tower's own bark-painted leg logs side by side, set back in the opening, with log posts and a log lintel;
#   4. two of the tower's own bone tusks stand either side of the door, like the other troll buildings' doors.
# Round 4 (2026-12-09): the door painted its own lighter wood in new rows under the model's pictures (step 3). Closed shell like every troll building (no interior). BuildTrollTown.ps1 runs this before building_clean.py.
import bpy, bmesh, sys, math
from mathutils import Vector, Matrix

a = sys.argv[sys.argv.index("--") + 1:]
src, dst = a[0], a[1]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)
ob = [o for o in bpy.data.objects if o.type == 'MESH'][0]
me = ob.data
bm = bmesh.new(); bm.from_mesh(me)
uvl = bm.loops.layers.uv.active
img = next((l.from_node.image for m in me.materials if m and m.use_nodes for n in m.node_tree.nodes if n.type == 'BSDF_PRINCIPLED' for l in n.inputs["Base Color"].links if l.from_node.type == 'TEX_IMAGE'), None)
W, H = img.size; PX = img.pixels[:]

def col(f):   # the painted colour under a face (its loops' mean UV)
    u = sum((l[uvl].uv for l in f.loops), Vector((0, 0))) / len(f.loops)
    x = min(W - 1, max(0, int((u.x % 1.0) * W))); y = min(H - 1, max(0, int((u.y % 1.0) * H))); i = (y * W + x) * 4
    return PX[i], PX[i + 1], PX[i + 2]
def grey(f):
    r, g, b = col(f); return max(r, g, b) - min(r, g, b) < 0.08
def pale(f):
    r, g, b = col(f); return (r + g + b) / 3 > 0.55 and max(r, g, b) - min(r, g, b) < 0.12
def brown(f):
    r, g, b = col(f); return r > b + 0.03 and (r + g + b) / 3 < 0.5
def pick(test):
    return [f for f in bm.faces if test(f.calc_center_median(), f)]
def copy(faces):
    d = bmesh.ops.duplicate(bm, geom=faces)
    return [g for g in d["geom"] if isinstance(g, bmesh.types.BMVert)]
def bbox(vs):
    return Vector((min(v.co.x for v in vs), min(v.co.y for v in vs), min(v.co.z for v in vs))), Vector((max(v.co.x for v in vs), max(v.co.y for v in vs), max(v.co.z for v in vs)))
def place(vs, lo, hi):   # stretch a copy's box onto the box lo..hi
    a0, a1 = bbox(vs)
    for v in vs:
        for k in range(3):
            s = (v.co[k] - a0[k]) / max(a1[k] - a0[k], 1e-6)
            v.co[k] = lo[k] + s * (hi[k] - lo[k])

X0, X1 = -0.30, 0.15              # the doorway (0.45 units, 1.8 m at the plot's 1.12x), centred on the stone base (2026-12-08: was 1.36 m x 2.45 m, too tight for the 1.04 x 2.4 m troll)
Z0, ZT = -0.905, -0.13            # its foot (under the ground: the model is sunk 25 cm) and the lintel's underside (about 3.1 m above the ground at 1.12x)
FRONT_Y = -0.30
GX0, GX1, GTOP = X0 - 0.17, X1 + 0.17, ZT + 0.13   # the stone gatehouse block round the doorway

# 1. the stone courses of the base's front (grey faces), copied up to make the gatehouse block
band = pick(lambda c, f: c.y < -0.33 and GX0 < c.x < GX1 and -0.80 < c.z < -0.47 and grey(f))
print("TOWERDOOR stone faces", len(band))
if band:
    vs = copy(band); lo, hi = bbox(vs)
    place(vs, Vector((GX0, lo.y, -0.50)), Vector((GX1, hi.y, GTOP)))
# 2. split the front on the doorway's planes and cut it out
for co, no in (((X0, 0, 0), (1, 0, 0)), ((X1, 0, 0), (1, 0, 0)), ((0, 0, ZT), (0, 0, 1))):
    ax = 0 if no[0] else 2
    geom = []
    for f in bm.faces:
        vals = [v.co[ax] for v in f.verts]
        if min(vals) < co[ax] < max(vals) and f.calc_center_median().y < FRONT_Y: geom.append(f); geom.extend(f.edges); geom.extend(f.verts)
    geom = list({id(g): g for g in geom}.values())
    if geom: bmesh.ops.bisect_plane(bm, geom=geom, dist=1e-7, plane_co=co, plane_no=no, clear_inner=False, clear_outer=False)
gone = pick(lambda c, f: c.y < FRONT_Y and X0 + 1e-5 < c.x < X1 - 1e-5 and c.z < ZT - 1e-5)
print("TOWERDOOR cut faces", len(gone))
bmesh.ops.delete(bm, geom=gone, context='FACES')
bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context='VERTS')
# 3. the door (round 4, 2026-12-09, polish: "the door reads very dark (plank boxes)"). Round 3's planks each took one flat colour from the
# tower's bark, which is dark (median sRGB value 0.23 over the picture's wood) and, flat, recessed and in the gatehouse's shadow, read as
# a near-black slab. Now the door has wood of its own: the model's pictures get 512 new rows at the bottom (every old texel kept exactly:
# the old UVs are moved up into the old rows at the end), painted with hand-painted planks in the tower's own wood hue, lifted (WOOD_LIFT),
# with soft grain streaks, darker plank edges and a knot or two; vertical grain for the planks and posts, horizontal for the battens, the
# brace and the lintel. The door: six planks with thin dark seams over a dark back board (nothing to see through), two battens and a
# diagonal brace across them (a door, not a wall), posts and a lintel, all closed boxes.
import random
import numpy as np
rnd = random.Random(7)
E = 512                       # the new rows
WOOD_LIFT = 1.45              # the door's wood value against the picture's mean wood colour (hue kept)
WOOD_CHROMA = 2.0             # ...and its colour this much richer (the tower's bark mean is a greyish brown)
pv = np.array(PX, np.float32).reshape(H, W, 4)
lum = pv[..., :3].mean(-1)
woodm = (pv[..., 0] > pv[..., 2] + 0.03) & (lum > 0.15) & (lum < 0.38) & ((pv[..., :3].max(-1) - pv[..., :3].min(-1)) > 0.05)
WOOD = pv[woodm][:, :3].mean(0)
print("TOWERDOOR wood mean", [round(float(x), 3) for x in WOOD], "texels", int(woodm.sum()))
_m = float(WOOD.mean())
plank_c = np.clip(_m * WOOD_LIFT + (WOOD - _m) * WOOD_CHROMA, 0, 1)   # (rich brown: the tower wood's own hue, lighter and richer; the bark is greyish)
dark_c = WOOD * 0.45
NH = H + E
SV, SW = 64, 16               # vertical-grain slots: 16 of 64 x 512 texels at the strip's left half
HR = 64                       # horizontal-grain slots: 8 rows of 1024 x 64 texels in the right half
strip = np.zeros((E, W, 3), np.float32)
def grain(w, h, seed, tone):
    # a hand-painted plank, grain along h (rows): broad soft value changes along it, 6-9 thin wandering streaks, darker edges, a knot
    r = np.random.default_rng(seed)
    y = np.arange(h, dtype=np.float32)[:, None]; x = np.arange(w, dtype=np.float32)[None, :]
    g = 0.07 * np.sin(y / h * np.pi * r.uniform(1.0, 2.5) + r.uniform(0, 6.28)) + 0.04 * np.sin(y / r.uniform(25, 60) + r.uniform(0, 6.28))
    g = g + 0.0 * x
    for k in range(r.integers(6, 10)):
        x0 = r.uniform(4, w - 4); a = r.uniform(-0.20, 0.10) if k % 3 else r.uniform(0.04, 0.10)
        xc = x0 + r.uniform(1.5, 4.0) * np.sin(y / r.uniform(40, 120) + r.uniform(0, 6.28))
        wd = r.uniform(0.8, 2.2)
        g = g + a * np.exp(-((x - xc) / wd) ** 2) * (0.6 + 0.4 * np.sin(y / r.uniform(20, 70) + r.uniform(0, 6.28)))
    if r.uniform() < 0.6:   # a knot: a dark eye with a ring round it
        ky, kx = r.uniform(0.2, 0.8) * h, r.uniform(0.3, 0.7) * w
        d = np.sqrt(((x - kx) / 5.0) ** 2 + ((y - ky) / 9.0) ** 2)
        g = g - 0.25 * np.exp(-d ** 2) + 0.08 * np.exp(-(d - 1.8) ** 2 / 0.3)
    edge = np.minimum(x, w - 1 - x)
    g = g - 0.16 * np.clip(1.0 - edge / 5.0, 0, 1)          # (the plank's edges a little darker: a painter's bevel)
    g = g + 0.06 * np.clip(1.0 - np.abs(edge - 7.0) / 3.0, 0, 1)   # (and a light line just inside them)
    g = g + r.normal(0, 0.012, (h, w))
    return np.clip(tone[None, None, :] * (1.0 + g[..., None]), 0, 1)
for i in range(SW):
    t = plank_c * rnd.uniform(0.92, 1.06) * np.array([1.0, rnd.uniform(0.97, 1.02), rnd.uniform(0.95, 1.03)])
    if i >= 12: t = plank_c * 0.78   # (posts: a shade deeper)
    strip[:, i * SV:(i + 1) * SV] = grain(SV, E, 100 + i, t)
strip[:, 15 * SV:16 * SV] = dark_c                          # (the back board behind the seams: one deep brown)
for j in range(E // HR):
    t = plank_c * rnd.uniform(0.84, 0.95)
    strip[j * HR:(j + 1) * HR, W // 2:] = np.transpose(grain(HR, W // 2, 200 + j, t), (1, 0, 2))
newfaces = set()
def slot_v(i): return (i * SV + 2) / W, ((i + 1) * SV - 2) / W, 2 / NH, (E - 2) / NH          # u0 u1 v0 v1, grain along v
def slot_h(j): return (W // 2 + 2) / W, (W - 2) / W, (j * HR + 2) / NH, ((j + 1) * HR - 2) / NH   # grain along u
def slab(x0, x1, y0, y1, z0, z1, rect, along, rot=None, piv=None):
    # a closed box; every face's UVs fill rect, the box's long side (along: 'z' or 'x') along the slot's grain
    r = bmesh.ops.create_cube(bm, size=1.0)
    vs = r["verts"]
    lo = Vector((x0, y0, z0)); hi = Vector((x1, y1, z1))
    for v in vs:
        v.co = Vector((x0 + (v.co.x + 0.5) * (x1 - x0), y0 + (v.co.y + 0.5) * (y1 - y0), z0 + (v.co.z + 0.5) * (z1 - z0)))
    u0, u1, v0, v1 = rect
    fs = {f for v in vs for f in v.link_faces}
    for f in fs:
        n = f.normal
        ax = [k for k in range(3) if k != max(range(3), key=lambda k: abs(n[k]))]   # the face's two in-plane axes
        g = 2 if along == 'z' else 0
        a_len = g if g in ax else ax[0]; a_wid = [k for k in ax if k != a_len][0]
        for l in f.loops:
            sl = (l.vert.co[a_len] - lo[a_len]) / max(hi[a_len] - lo[a_len], 1e-6)
            sw = (l.vert.co[a_wid] - lo[a_wid]) / max(hi[a_wid] - lo[a_wid], 1e-6)
            l[uvl].uv = Vector((u0 + sw * (u1 - u0), v0 + sl * (v1 - v0))) if along == 'z' else Vector((u0 + sl * (u1 - u0), v0 + sw * (v1 - v0)))
        newfaces.add(f)
    if rot is not None:
        for v in vs: v.co = piv + rot @ (v.co - piv)
    return fs
n = 6; w = (X1 - X0) / n; gap = 0.0035
slab(X0 - 0.004, X1 + 0.004, -0.332, -0.318, Z0, ZT + 0.006, slot_v(15), 'z')                                 # back board
for i in range(n):
    slab(X0 + i * w + gap / 2, X0 + (i + 1) * w - gap / 2, -0.362 + rnd.uniform(-0.003, 0.003), -0.330, Z0, ZT + 0.005, slot_v(i), 'z')
ZG = Z0 + 0.06                # (about the ground: the model stands 25 cm sunk)
for j, zc in enumerate((ZG + 0.20, ZT - 0.14)):                                                                  # battens
    slab(X0 + 0.012, X1 - 0.012, -0.384, -0.360, zc - 0.026, zc + 0.026, slot_h(j), 'x')
p0 = Vector((X0 + 0.04, 0, ZG + 0.20 + 0.026)); p1 = Vector((X1 - 0.04, 0, ZT - 0.14 - 0.026))
L = (p1 - p0).length; ang = math.atan2(p1.z - p0.z, p1.x - p0.x); mid = (p0 + p1) / 2
slab(mid.x - L / 2, mid.x + L / 2, -0.380, -0.360, mid.z - 0.021, mid.z + 0.021, slot_h(2), 'x', Matrix.Rotation(-ang, 3, 'Y'), Vector((mid.x, 0, mid.z)))   # brace
slab(X0 - 0.06, X1 + 0.06, -0.43, -0.32, ZT - 0.01, ZT + 0.075, slot_h(3), 'x')                               # lintel
slab(X0 - 0.055, X0 + 0.005, -0.42, -0.31, Z0, ZT + 0.01, slot_v(12), 'z')                                     # posts
slab(X1 - 0.005, X1 + 0.055, -0.42, -0.31, Z0, ZT + 0.01, slot_v(13), 'z')
print("TOWERDOOR door faces", len(newfaces), "plank colour", [round(float(x), 3) for x in plank_c])
# 4. the tusks: one of the pale bone horns on the platform's front corners, copied either side of the door
box = set(pick(lambda c, f: c.y < -0.2 and c.x < -0.45 and 0.15 < c.z < 0.55))
seed = [f for f in box if pale(f)]
horn = []
if seed:   # the biggest joined piece of bone in that corner (a whole horn, not loose bright flecks)
    left = set(f for f in box); best = []
    for s in seed:
        if s not in left: continue
        isl = [s]; left.discard(s); k = 0
        while k < len(isl):
            for e in isl[k].edges:
                for g in e.link_faces:
                    if g in left: left.discard(g); isl.append(g)
            k += 1
        if sum(1 for f in isl if pale(f)) > sum(1 for f in best if pale(f)): best = isl
    horn = best
print("TOWERDOOR horn faces", len(horn))
if horn:
    for side in (-1, 1):
        vs = copy(horn)
        if side > 0:
            for v in vs: v.co.x = -v.co.x
        xin = X0 - 0.03 if side < 0 else X1 + 0.03
        xout = xin - 0.16 if side < 0 else xin + 0.16
        place(vs, Vector((min(xin, xout), -0.50, ZT - 0.30)), Vector((max(xin, xout), -0.40, ZT + 0.20)))
# the pictures' new rows: the painted door wood in the colour picture; in the others the wood's own mean (roughness), a flat normal, no
# glow. Every old UV is moved up into the old rows, so each old texel is drawn exactly as before.
_vs = [l[uvl].uv.y for f in bm.faces if f not in newfaces for l in f.loops]; _us = [l[uvl].uv.x for f in bm.faces if f not in newfaces for l in f.loops]
print("TOWERDOOR old uv range u %.3f..%.3f v %.3f..%.3f" % (min(_us), max(_us), min(_vs), max(_vs)))
mat_imgs = []
for m in me.materials:
    if not (m and m.use_nodes): continue
    for nd in m.node_tree.nodes:
        if nd.type != 'TEX_IMAGE' or not nd.image: continue
        kind = 'other'
        for o in nd.outputs:
            for l in o.links:
                if l.to_node.type == 'BSDF_PRINCIPLED' and l.to_socket.name == 'Base Color': kind = 'base'
                elif l.to_node.type == 'NORMAL_MAP': kind = 'normal'
                elif 'Emission' in l.to_socket.name or 'Glow' in nd.image.name: kind = 'glow'
        mat_imgs.append((nd, kind))
import os, tempfile
tmp = tempfile.mkdtemp(prefix="towerdoor_")
done = {}
for nd, kind in mat_imgs:
    im = nd.image
    if im.name in done: nd.image = done[im.name]; continue
    w0, h0 = im.size
    p = np.empty(w0 * h0 * 4, np.float32); im.pixels.foreach_get(p); p = p.reshape(h0, w0, 4)
    if (w0, h0) != (W, H): print("TOWERDOOR picture size differs", im.name, w0, h0); continue
    s = np.ones((E, W, 4), np.float32)
    if kind == 'base': s[..., :3] = strip
    elif kind == 'normal': s[..., 0] = 0.5; s[..., 1] = 0.5; s[..., 2] = 1.0
    elif kind == 'glow': s[..., :3] = 0.0
    else: s[..., :3] = p[woodm][:, :3].mean(0)
    q = np.concatenate([s, p], 0)
    ni = bpy.data.images.new(im.name + "_door", W, NH, alpha=True)
    ni.pixels.foreach_set(q.ravel())
    path = os.path.join(tmp, im.name.replace(" ", "_") + ".png")
    ni.filepath_raw = path; ni.file_format = 'PNG'; ni.save()
    li = bpy.data.images.load(path); li.colorspace_settings.name = im.colorspace_settings.name
    bpy.data.images.remove(ni)
    nd.image = li; done[im.name] = li
    print("TOWERDOOR picture", im.name, kind, "->", W, NH)
for f in bm.faces:
    if f in newfaces: continue
    for l in f.loops:
        uv = l[uvl].uv
        l[uvl].uv = Vector((uv.x, (min(max(uv.y, 0.0), 1.0) * H + E) / NH))
bm.normal_update()
bm.to_mesh(me); bm.free()
bpy.ops.export_scene.gltf(filepath=dst, export_format='GLB')
print("TOWERDOOR wrote", dst)
