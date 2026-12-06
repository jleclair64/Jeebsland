# The wizard rooms' star-map rug (2026-12-06, free: made here, not by Meshy): a round rug, deep midnight blue with a plum ring, a gold rim,
# a big eight-point compass star in the middle and small gold stars and moons round it. blender -b --factory-startup -P Tools/interior_starrug.py -- <out.glb>
# A flat disc (1.8 m across, 1 cm thick at the middle, a rounded edge) with its painted picture packed in the file.
import bpy, bmesh, math, sys, numpy as np
out = sys.argv[sys.argv.index("--") + 1]
N = 1024
yy, xx = np.mgrid[0:N, 0:N]
u = (xx + 0.5) / N * 2 - 1; v = (yy + 0.5) / N * 2 - 1
r = np.sqrt(u * u + v * v); th = np.arctan2(v, u)
img = np.zeros((N, N, 4), np.float32); img[..., 3] = 1
blue = np.array([0.05, 0.07, 0.22]); plum = np.array([0.20, 0.07, 0.30]); gold = np.array([0.85, 0.62, 0.18]); cream = np.array([0.95, 0.90, 0.70])
col = np.tile(blue, (N, N, 1))
col = np.where(((r > 0.62) & (r < 0.86))[..., None], plum, col)                       # the plum ring
def band(a, b, c): return np.exp(-((r - a) / b) ** 2) if c else None
for rr, w in ((0.97, 0.018), (0.90, 0.010), (0.60, 0.010), (0.34, 0.008)):         # gold rings
    m = np.exp(-((r - rr) / w) ** 2); col = col * (1 - m[..., None]) + gold * m[..., None]
# the eight-point compass star: long points on the axes, short between
k = 8; ang = np.abs(((th * k / (2 * math.pi)) % 1.0) - 0.5) * 2                        # 0 at a point's tip direction ... 1 between
long_pts = (np.abs(np.sin(th * 2)) > 0)  # (all points drawn from one star radius law)
pts = np.where(np.abs(np.cos(th * 2)) > 0.9999, 1, 0)
star_r = 0.55 * (0.45 + 0.55 * np.abs(np.cos(th * 4)) ** 2.5) * (0.55 + 0.45 * np.abs(np.cos(th * 2)) ** 1.0)
star = r < star_r * np.clip(1.0 - 0.0, 0, 1)
col = np.where(star[..., None], cream * 0.9 + gold * 0.1, col)
inner = r < star_r * 0.45
col = np.where(inner[..., None], gold, col)
# small stars and moons scattered in the blue and the ring
rng = np.random.default_rng(7)
for i in range(46):
    a = rng.uniform(0, 2 * math.pi); d = rng.uniform(0.40, 0.95); cx, cy = d * math.cos(a), d * math.sin(a)
    if 0.58 < d < 0.64 or d > 0.93: continue
    s = rng.uniform(0.012, 0.03)
    rr = np.sqrt((u - cx) ** 2 + (v - cy) ** 2); tt = np.arctan2(v - cy, u - cx)
    sr = s * (0.5 + 0.5 * np.abs(np.cos(tt * 2)) ** 2)
    m = (rr < sr * 1.6)
    col = np.where(m[..., None], cream, col)
# a few crescent moons in the ring
for a in (0.4, 1.9, 3.5, 5.0):
    cx, cy = 0.74 * math.cos(a), 0.74 * math.sin(a)
    rr1 = np.sqrt((u - cx) ** 2 + (v - cy) ** 2); rr2 = np.sqrt((u - cx - 0.025 * math.cos(a + 1)) ** 2 + (v - cy - 0.025 * math.sin(a + 1)) ** 2)
    m = (rr1 < 0.05) & (rr2 > 0.042); col = np.where(m[..., None], gold, col)
# fine weave: a gentle noise so it reads as cloth, never a clean print
noise = rng.normal(0, 0.012, (N, N, 1))
col = np.clip(col + noise, 0, 1)
col = np.where((r > 1.0)[..., None], np.array([0.05, 0.07, 0.22]), col)
img[..., :3] = col
im = bpy.data.images.new("StarRug", N, N, alpha=False); im.pixels = img[::-1].flatten().tolist(); im.pack()
# the disc
bpy.ops.wm.read_factory_settings(use_empty=True)
im = bpy.data.images.new("StarRug", N, N, alpha=False); im.pixels = img[::-1].flatten().tolist(); im.pack()
bm = bmesh.new()
rings = 28; segs = 96; R = 0.9
verts = []
c = bm.verts.new((0, 0, 0.012)); 
prev = []
for ri in range(1, rings + 1):
    f = ri / rings
    row = []
    for s in range(segs):
        a = 2 * math.pi * s / segs
        rad = R * f
        z = 0.012 if f < 0.96 else 0.012 * (1 - ((f - 0.96) / 0.04) ** 2) + 0.002
        row.append(bm.verts.new((rad * math.cos(a), rad * math.sin(a), z)))
    verts.append(row)
for s in range(segs):
    bm.faces.new((c, verts[0][s], verts[0][(s + 1) % segs]))
for ri in range(rings - 1):
    for s in range(segs):
        bm.faces.new((verts[ri][s], verts[ri + 1][s], verts[ri + 1][(s + 1) % segs], verts[ri][(s + 1) % segs]))
uv = bm.loops.layers.uv.new("UV")
for f in bm.faces:
    for l in f.loops:
        l[uv].uv = (l.vert.co.x / R * 0.5 + 0.5, l.vert.co.y / R * 0.5 + 0.5)
bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
me = bpy.data.meshes.new("StarRug"); bm.to_mesh(me); bm.free()
ob = bpy.data.objects.new("StarRug", me); bpy.context.scene.collection.objects.link(ob)
mt = bpy.data.materials.new("StarRug"); mt.use_nodes = True
bsdf = mt.node_tree.nodes["Principled BSDF"]; tex = mt.node_tree.nodes.new("ShaderNodeTexImage"); tex.image = im
mt.node_tree.links.new(tex.outputs[0], bsdf.inputs["Base Color"]); bsdf.inputs["Roughness"].default_value = 0.95
ob.data.materials.append(mt)
bpy.ops.export_scene.gltf(filepath=out, export_format='GLB')
print("STARRUG done", out)
