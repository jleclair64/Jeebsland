# Steele Creek's watchtower gets a door at its base (2026-11-29/30; Docs/TrollTownPlan.md: it had none, only the ladder up the side).
# Usage: blender -b -P Tools/troll_tower_door.py -- <in.glb> <out.glb>
# Meshy's model in Blender axes after the glTF import: +Z up, the front (ladder on its right) faces -Y; 1.903 units tall = 700 cm in
# game (1 unit = 3.68 m). Round 2 (review 2026-11-30: the first door was a flat-coloured sticker over the frame): everything new is made
# from copies of the model's own painted pieces, so it keeps the hand-painted look:
#   1. the stone base's front is built up round the doorway into a stone gatehouse block, from copies of its own stone courses;
#   2. a doorway 1.36 m wide and 2.45 m high is cut through the front;
#   3. the door is six of the tower's own bark-painted leg logs side by side, set back in the opening, with log posts and a log lintel;
#   4. two of the tower's own bone tusks stand either side of the door, like the other troll buildings' doors.
# Closed shell like every troll building (no interior). BuildTrollTown.ps1 runs this before building_clean.py.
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
# 3. the door (round 3, 2026-12-08: copies of the sharpened leg logs stretched into ragged black strips with see-through gaps and torn
# bottoms): six solid plank boxes side by side with thin dark seams, a lintel and two posts, all closed boxes. Each takes the painted colour
# of one of the tower's own bark faces (its UV set to that face's centre), so the wood matches the logs without their pointed ends.
log = pick(lambda c, f: all(v.co.y < -0.22 and -0.46 < v.co.x < -0.34 and -0.15 < v.co.z < -0.03 for v in f.verts) and not pale(f))
log = [f for f in pick(lambda c, f: c.y < -0.2 and c.z > -0.9 and brown(f)) if 0.17 < sum(col(f)) / 3 < 0.5] or log   # (the brighter bark: the first try took the darkest logs, a black door)
print("TOWERDOOR log faces", len(log))
import random
rnd = random.Random(7)
def logs_uv():
    f = rnd.choice(log) if log else None
    return sum((l[uvl].uv for l in f.loops), Vector((0, 0))) / len(f.loops) if f else Vector((0.5, 0.5))
def slab(x0, x1, y0, y1, z0, z1):
    r = bmesh.ops.create_cube(bm, size=1.0)
    vs = r["verts"]
    for v in vs:
        v.co = Vector((x0 + (v.co.x + 0.5) * (x1 - x0), y0 + (v.co.y + 0.5) * (y1 - y0), z0 + (v.co.z + 0.5) * (z1 - z0)))
    uv = logs_uv()
    for f in {f for v in vs for f in v.link_faces}:
        for l in f.loops: l[uvl].uv = uv
n = 6; w = (X1 - X0) / n
for i in range(n):
    slab(X0 + i * w - 0.003, X0 + (i + 1) * w + 0.003, -0.365, -0.325, Z0, ZT + 0.005)
slab(X0 - 0.06, X1 + 0.06, -0.43, -0.32, ZT - 0.01, ZT + 0.075)   # lintel
slab(X0 - 0.055, X0 + 0.005, -0.42, -0.31, Z0, ZT + 0.01)         # posts
slab(X1 - 0.005, X1 + 0.055, -0.42, -0.31, Z0, ZT + 0.01)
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
bm.normal_update()
bm.to_mesh(me); bm.free()
bpy.ops.export_scene.gltf(filepath=dst, export_format='GLB')
print("TOWERDOOR wrote", dst)
