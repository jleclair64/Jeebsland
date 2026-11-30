# Steele Creek's watchtower gets a door at its base (2026-11-29; Docs/TrollTownPlan.md: it had none, only the ladder up the side).
# Usage: blender -b -P Tools/troll_tower_door.py -- <in.glb> <out.glb>
# Works on Meshy's own model (Blender axes after the glTF import: +Z up, the front with the ladder on its right faces -Y; 1.903 units
# tall = 700 cm in game, so 1 unit = 3.68 m). Like the other troll buildings the door is a closed shell (no interior yet), and like
# them it is comfortably bigger than the player troll (1.04 x 2.4 m): 1.36 m wide, 2.65 m from the ground to the lintel. Everything in
# front of the stone base inside the doorway (stones, the leaning spear, the low end of the X brace) is cut out; then two timber door
# posts, a heavy lintel a little proud, and a plank door set back in the opening with two cross battens. New pieces take their colour
# from the tower's own leg posts in the picture, so no new texture. BuildTrollTown.ps1 runs this before building_clean.py.
import bpy, bmesh, sys
from mathutils import Vector

a = sys.argv[sys.argv.index("--") + 1:]
src, dst = a[0], a[1]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)
ob = [o for o in bpy.data.objects if o.type == 'MESH'][0]
me = ob.data
bm = bmesh.new(); bm.from_mesh(me)
uvl = bm.loops.layers.uv.active

X0, X1 = -0.26, 0.11        # the doorway's sides (1.36 m), centred on the stone base
Z0, ZT = -0.905, -0.185     # its foot (a little under the ground: building_clean sinks the model 25 cm) and the lintel's underside
FRONT_Y = -0.30             # what is in front of this plane inside the doorway is cut away
# 1. the timber colour: the left leg post, above the stone base
us = []
for f in bm.faces:
    c = f.calc_center_median()
    if c.y < -0.30 and -0.44 < c.x < -0.36 and -0.15 < c.z < 0.0 and uvl:
        for l in f.loops: us.append(l[uvl].uv.copy())
uv0 = sum(us, Vector((0, 0))) / max(1, len(us)) if us else Vector((0.5, 0.5))
# the tones: the post's own picture is read at every sampled point and only the mid browns are kept (not the dark lashings or the
# pale highlights); each new piece takes one of them, so the planks differ a little from each other like painted boards
img = next((n.image for m in me.materials if m and m.use_nodes for n in m.node_tree.nodes if n.type == 'TEX_IMAGE' and n.image), None)
tones = []
if img and us:
    W, H = img.size; px = img.pixels[:]
    def lum(uv):
        x = min(W - 1, max(0, int((uv.x % 1.0) * W))); y = min(H - 1, max(0, int((uv.y % 1.0) * H))); i = (y * W + x) * 4
        return 0.3 * px[i] + 0.59 * px[i + 1] + 0.11 * px[i + 2]
    ls = sorted((lum(u), k) for k, u in enumerate(us))
    mid = ls[len(ls) // 2][0]
    tones = [us[k] for L, k in ls if abs(L - mid) < 0.035][::max(1, len(ls) // 200)]
if not tones: tones = [uv0]
print("TOWERDOOR tones", len(tones))
piece = [0]
print("TOWERDOOR uv sample", len(us), tuple(uv0))
# 2. split the front's geometry on the doorway's three planes so the cut is clean
for co, no in (((X0, 0, 0), (1, 0, 0)), ((X1, 0, 0), (1, 0, 0)), ((0, 0, ZT), (0, 0, 1))):
    geom = []
    ax = 0 if no[0] else 2
    for f in bm.faces:
        vals = [v.co[ax] for v in f.verts]
        if min(vals) < co[ax] < max(vals) and f.calc_center_median().y < FRONT_Y: geom.append(f); geom.extend(f.edges); geom.extend(f.verts)
    geom = list({id(g): g for g in geom}.values())
    if geom: bmesh.ops.bisect_plane(bm, geom=geom, dist=1e-7, plane_co=co, plane_no=no, clear_inner=False, clear_outer=False)
bm.faces.ensure_lookup_table()
# 3. cut out the front inside the doorway
gone = []
for f in bm.faces:
    c = f.calc_center_median()
    if c.y < FRONT_Y and X0 + 1e-5 < c.x < X1 - 1e-5 and c.z < ZT - 1e-5: gone.append(f)
print("TOWERDOOR cut faces", len(gone))
bmesh.ops.delete(bm, geom=gone, context='FACES')
bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context='VERTS')
# 4. new timber
def box(x0, x1, y0, y1, z0, z1, shade=0.0):
    piece[0] += 1
    vs = [bm.verts.new(Vector(p)) for p in ((x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0), (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1))]
    for q in ((0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)):
        f = bm.faces.new([vs[i] for i in q])
        for k, l in enumerate(f.loops):
            if uvl: l[uvl].uv = tones[(piece[0] * 37) % len(tones)]
        f.smooth = False
box(X0 - 0.050, X0 + 0.004, -0.440, -0.300, Z0, ZT + 0.02)          # left post
box(X1 - 0.004, X1 + 0.050, -0.440, -0.300, Z0, ZT + 0.02)          # right post
box(X0 - 0.085, X1 + 0.085, -0.455, -0.290, ZT, ZT + 0.065)         # lintel, proud of the posts
box(X0 - 0.020, X1 + 0.020, -0.440, -0.300, Z0 - 0.02, Z0 + 0.025)  # threshold
# the door: five planks, set back in the opening, each a hair proud or shy of its neighbour
n = 5
w = (X1 - X0) / n
for i in range(n):
    d = 0.004 * ((i * 7) % 3)
    box(X0 + i * w + 0.002, X0 + (i + 1) * w - 0.002, -0.335 - d, -0.300, Z0, ZT - 0.004, shade=0.0)
for zc in (Z0 + 0.20, ZT - 0.18):                                    # two cross battens
    box(X0 + 0.02, X1 - 0.02, -0.352, -0.335, zc - 0.025, zc + 0.025)
bm.to_mesh(me); bm.free()
bpy.ops.export_scene.gltf(filepath=dst, export_format='GLB')
print("TOWERDOOR wrote", dst)
