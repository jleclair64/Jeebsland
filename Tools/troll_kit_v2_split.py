# The troll's second armour set (2026-12-03, owner approved a new approach: a Meshy set made for the upright body).
# Art/TrollKit/V2/troll_set.glb is one Meshy image-to-3d of the troll wearing the whole set (concept set_concept.png, drawn from
# Docs/Troll/Concept_Base_2.png, the picture his body was made from, so the armour sits on the same proportions). This cuts the armour out
# of it: the model is scaled to his 2.2 m and stood on the floor, the green skin faces (and the loincloth, belt, face) dropped, and the rest
# split by place into the cuirass, the right pauldron, the right bracer and the right boot, written as Art/TrollKit/V2/Lo/lo_<piece>.glb
# in his bind-pose space for troll_armour_fit.py (TK_LO=V2 mode: pieces are already in place).
#   blender -b -P troll_kit_v2_split.py -- <troll_set.glb> <out Lo folder> [render]
import bpy, bmesh, sys, os
import numpy as np
from mathutils import Vector, Matrix

argv = sys.argv[sys.argv.index("--") + 1:]
SRC, OUT = argv[0], os.path.abspath(argv[1])
os.makedirs(OUT, exist_ok=True)
def log(s): print("TKSPLIT " + s)

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=SRC)
ob = next(o for o in bpy.data.objects if o.type == 'MESH')
for o in list(bpy.data.objects):
    if o != ob: bpy.data.objects.remove(o)
ob.parent = None
me = ob.data; me.transform(ob.matrix_world); ob.matrix_world = Matrix.Identity(4)
# (Meshy gave 1.39M faces: brought to about 260k before sorting, keeping the UVs)
bpy.context.view_layer.objects.active = ob; ob.select_set(True)
dm = ob.modifiers.new("D", 'DECIMATE'); dm.ratio = 260000 / len(me.polygons); bpy.ops.object.modifier_apply(modifier="D")
P = np.array([tuple(v.co) for v in me.vertices])
s = 2.2 / (P[:, 2].max() - P[:, 2].min())
me.transform(Matrix.Translation((0, 0, -P[:, 2].min() * s)) @ Matrix.Scale(s, 4))
log("scaled x%.3f, %d faces" % (s, len(me.polygons)))

# face colours from the base colour picture
mat = ob.material_slots[0].material
base = None
for n in mat.node_tree.nodes:
    if n.type == 'BSDF_PRINCIPLED' and n.inputs['Base Color'].links: base = n.inputs['Base Color'].links[0].from_node.image
w, h = base.size
B = np.array(base.pixels[:], dtype=np.float32).reshape(h, w, 4)[..., :3]
uv = me.uv_layers.active.data
nf = len(me.polygons)
cen = np.zeros((nf, 3)); col = np.zeros((nf, 3))
for p in me.polygons:
    u = sum((uv[l].uv for l in p.loop_indices), Vector((0, 0))) / len(p.loop_indices)
    col[p.index] = B[min(h - 1, max(0, int(u.y * h))), min(w - 1, max(0, int(u.x * w)))]
    cen[p.index] = tuple(p.center)
r, g, b = col[:, 0], col[:, 1], col[:, 2]
mx = col.max(1); mn = col.min(1); sat = (mx - mn) / np.maximum(mx, 1e-4)
skin = (g >= r * 0.95) & (g > b * 1.1) & (sat > 0.15) & (mx > 0.06)
x, y, z = cen[:, 0], cen[:, 1], cen[:, 2]
ax = np.abs(x)
# by place (his bind pose, metres; +X his left, -Y his front). Measured off the model: boot tops 0.62, belt 1.08-1.2, pauldrons above
# 1.52 outside 0.36, bracers on the hanging forearm 0.9-1.45 outside 0.5.
part = np.full(nf, "", dtype=object)
part[(z < float(os.environ.get("TK_BOOT_TOP", "0.70"))) & (x < -0.17)] = "boot"
part[(z > 0.86) & (z < 1.47) & (ax > 0.52) & (x < 0)] = "gauntlet"
part[(z > 1.50) & (ax > float(os.environ.get("TK_PAULDRON_X", "0.37"))) & (x < 0)] = "shoulder"
part[(z > float(os.environ.get("TK_CHEST_LOW", "1.21"))) & (z < 2.0) & (ax <= float(os.environ.get("TK_PAULDRON_X", "0.37")))] = "chest"
part[(z > 1.50) & (z < 1.62) & (ax > 0.37) & (ax < 0.47) & (part == "shoulder")] = "shoulder"
part[skin] = ""
for k in ("chest", "shoulder", "gauntlet", "boot"): log("%s: %d faces" % (k, int((part == k).sum())))

if "render" in argv[2:]:
    # a quick picture of the sort: each part its own colour
    cols = {"chest": (0.9, 0.2, 0.2, 1), "shoulder": (0.2, 0.4, 0.95, 1), "gauntlet": (0.95, 0.85, 0.1, 1), "boot": (0.7, 0.2, 0.9, 1), "": (0.6, 0.6, 0.6, 1)}
    for k, c in cols.items():
        m = bpy.data.materials.new("S_" + k); m.diffuse_color = c; me.materials.append(m)
    keys = list(cols)
    for p in me.polygons: p.material_index = 1 + keys.index(part[p.index])
    sc = bpy.context.scene
    sc.render.engine = 'BLENDER_WORKBENCH'; sc.display.shading.color_type = 'MATERIAL'
    sc.render.resolution_x, sc.render.resolution_y = 800, 1100
    cam = bpy.data.objects.new("C", bpy.data.cameras.new("C")); sc.collection.objects.link(cam); sc.camera = cam
    cam.data.type = 'ORTHO'; cam.data.ortho_scale = 2.5
    for nm, d in (("front", Vector((0, -1, 0))), ("back", Vector((0, 1, 0))), ("side", Vector((-1, 0, 0)))):
        cam.location = Vector((0, 0, 1.1)) + d * 6; cam.rotation_euler = (-d).to_track_quat('-Z', 'Y').to_euler()
        sc.render.filepath = os.path.join(OUT, "sort_%s.png" % nm); bpy.ops.render.render(write_still=True)
    for p in me.polygons: p.material_index = 0
    while len(me.materials) > 1: me.materials.pop()

TARGET = {"chest": 16000, "shoulder": 6000, "gauntlet": 4000, "boot": 7000}
for k, tgt in TARGET.items():
    c = ob.copy(); c.data = me.copy(); bpy.context.scene.collection.objects.link(c); c.name = k
    bm = bmesh.new(); bm.from_mesh(c.data); bm.faces.ensure_lookup_table()
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if part[f.index] != k], context='FACES')
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.0005)
    # small islands (stray bits of the neighbours) go
    seen = set(); isl = []
    bm.faces.ensure_lookup_table()
    for f in bm.faces:
        if f in seen: continue
        st = [f]; cur = []; seen.add(f)
        while st:
            q = st.pop(); cur.append(q)
            for e in q.edges:
                for g2 in e.link_faces:
                    if g2 not in seen: seen.add(g2); st.append(g2)
        isl.append(cur)
    big = max(len(i) for i in isl)
    drop = [f for i in isl if len(i) < max(60, big * 0.02) for f in i]
    bmesh.ops.delete(bm, geom=drop, context='FACES')
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
    bm.to_mesh(c.data); bm.free()
    bpy.ops.object.select_all(action='DESELECT'); c.select_set(True); bpy.context.view_layer.objects.active = c
    if len(c.data.polygons) > tgt:
        d = c.modifiers.new("D", 'DECIMATE'); d.ratio = tgt / len(c.data.polygons); bpy.ops.object.modifier_apply(modifier="D")
    Q = np.array([tuple(v.co) for v in c.data.vertices])
    log("%s: %d faces in %d islands (dropped %d small), box %s .. %s" % (k, len(c.data.polygons), len(isl), len(drop), Q.min(0).round(3), Q.max(0).round(3)))
    bpy.ops.export_scene.gltf(filepath=os.path.join(OUT, "lo_%s.glb" % k), use_selection=True, export_format='GLB')
log("done")
