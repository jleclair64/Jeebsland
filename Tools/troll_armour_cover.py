# How much of the troll's upper body shows between his chest plate and pauldrons (2026-12-06, agent trollrig; owner: "the chest plate is too
# small and skin shows through"). Each skin vertex of his torso and shoulder tops (bind pose, z 1.36-1.95 m, over his belt, not head, arms below the
# deltoid left out) casts a ray out along its normal; it is covered if any armour piece is met within 15 cm. Prints the share uncovered
# overall and by zone (front, back, shoulder tops).
#   blender -b -P troll_armour_cover.py -- <Troll_rigged.glb> <Lo folder with lo_chest.glb, lo_shoulder.glb> [mirror_shoulder]
import bpy, bmesh, sys, os
from mathutils import Vector, Matrix
from mathutils.bvhtree import BVHTree
a = sys.argv[sys.argv.index("--") + 1:]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=a[0])
body = next(o for o in bpy.data.objects if o.type == 'MESH' and o.vertex_groups)
names = {g.index: g.name for g in body.vertex_groups}
bm_all = bmesh.new()
for fn in ("lo_chest.glb", "lo_shoulder.glb"):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=os.path.join(a[1], fn))
    for o in set(bpy.data.objects) - before:
        if o.type != 'MESH': continue
        t = bmesh.new(); t.from_mesh(o.data); t.transform(o.matrix_world)
        mats = [Matrix.Identity(4)]
        if fn == "lo_shoulder.glb": mats.append(Matrix.Scale(-1, 4, Vector((1, 0, 0))))   # (the fit mirrors the one pauldron to the other side)
        for M in mats:
            t2 = t.copy(); t2.transform(M)
            me = bpy.data.meshes.new("x"); t2.to_mesh(me); bm_all.from_mesh(me)
bvh = BVHTree.FromBMesh(bm_all)
W = body.matrix_world; N3 = W.to_3x3().inverted().transposed()
zones = {"front": [0, 0], "back": [0, 0], "shoulder tops": [0, 0]}
for v in body.data.vertices:
    if not v.groups: continue
    g = names[max(v.groups, key=lambda q: q.weight).group]
    p = W @ v.co
    if not (1.36 < p.z < 1.95) or g in ("Head", "headfront", "neck") or "Fore" in g or "Hand" in g: continue
    if g in ("LeftArm", "RightArm") and p.z < 1.62: continue
    n = (N3 @ v.normal).normalized()
    z = "shoulder tops" if abs(p.x) > 0.30 and p.z > 1.62 else ("front" if p.y < 0.0 else "back")
    hit = bvh.ray_cast(p + n * 0.002, n, 0.15)
    zones[z][0] += 1; zones[z][1] += 0 if hit[0] is not None else 1
    if hit[0] is None and os.environ.get("TKCOVER_LIST"): print("TKMISS %s %.2f %.2f %.2f %s" % (z, p.x, p.y, p.z, g))
tot = sum(z[0] for z in zones.values()); bad = sum(z[1] for z in zones.values())
print("TKCOVER uncovered %.1f%% of %d skin points: %s" % (100.0 * bad / tot, tot, ", ".join("%s %.1f%%" % (k, 100.0 * v[1] / max(v[0], 1)) for k, v in zones.items())))
