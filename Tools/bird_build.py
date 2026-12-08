# Blender (background): the ambient birds' two bodies (2026-12-08, agent water; Source/Jeebsland/AmbientBirds.h).
#   blender -b --factory-startup -P Tools/bird_build.py -- <out folder>     (run by Tools/BuildBirds.ps1)
# A small jackdaw-like crow, made here rather than downloaded (Meshy's free library has perched crows only, which cannot flap, and no
# matching pair): about 34 cm beak to tail, 70 cm across the wings. Art direction (CLAUDE.md): Breath of the Wild meets Overwatch,
# simple, smooth, natural proportions a touch bold: a round head with a grey hood, a short stout beak, a fanned tail, long fingered wings.
#   SM_BirdFly    wings spread, origin at the body's middle, facing +X (as the eagle). Vertex colour RGB the paint (linear), A how far out
#                 along the wing a point is (0 at the shoulder, 1 at the tip): M_Bird bends the wings up and down by it (the wing beat).
#   SM_BirdPerch  wings folded along the back, standing on two legs, origin under its feet. A = 0 everywhere (no beat).
import bpy, bmesh, sys, os, math
from mathutils import Vector, Matrix

OUT = sys.argv[sys.argv.index("--") + 1]
os.makedirs(OUT, exist_ok=True)

# paint (linear): a dark slate-blue-black body, a soft grey hood, a darker beak and legs, slightly lighter undersides of the wings
BODY = (0.030, 0.032, 0.042)
HOOD = (0.105, 0.108, 0.118)
BEAK = (0.018, 0.018, 0.020)
WING = (0.024, 0.026, 0.036)
WING_UNDER = (0.055, 0.058, 0.066)
EYE = (0.55, 0.57, 0.60)


def clear():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def paint(bm, rgb_fn):
    """vertex colours per loop from a function of the vertex (position, normal) -> (r, g, b, a)"""
    lay = bm.loops.layers.color.new("Col")
    for f in bm.faces:
        for l in f.loops:
            l[lay] = rgb_fn(l.vert.co, l.vert.normal)


def ellipsoid(bm, centre, radii, segs=16, rings=10, taper=None, col=None):
    """a UV sphere stretched to radii; taper(x01) scales the cross-section along X (0 back .. 1 front)"""
    res = bmesh.ops.create_uvsphere(bm, u_segments=segs, v_segments=rings, radius=1.0)
    vs = res["verts"]
    for v in vs:
        x, y, z = v.co
        k = taper((x + 1.0) * 0.5) if taper else 1.0
        v.co = Vector((centre[0] + x * radii[0], centre[1] + y * radii[1] * k, centre[2] + z * radii[2] * k))
    return vs


def cone(bm, base, tip, r0, segs=10):
    d = (Vector(tip) - Vector(base))
    res = bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=True, segments=segs, radius1=r0, radius2=0.0005, depth=d.length)
    rot = Vector((0, 0, 1)).rotation_difference(d.normalized()).to_matrix().to_4x4()
    bmesh.ops.transform(bm, matrix=Matrix.Translation((Vector(base) + Vector(tip)) * 0.5) @ rot, verts=res["verts"])
    return res["verts"]


def wing_grid(bm, side, spread=True):
    """a long tapered wing as a grid (31 stations out, 5 across), with a little camber, dihedral and a fingered tip; thickness by
    two faces (the material is two-sided). Returns its verts. side +1 right (+Y), -1 left."""
    NS, NC = 31, 5
    rows = []
    for i in range(NS):
        s = i / (NS - 1)                      # 0 shoulder .. 1 tip
        y = side * (0.035 + 0.315 * s)
        # leading edge sweeps back gently past the wrist (s 0.45); chord shrinks to the tip
        le = 0.045 - 0.02 * s - 0.05 * max(0.0, s - 0.45) ** 1.3
        chord = 0.13 * (1.0 - 0.35 * s ** 1.4) * (1.0 - 0.55 * max(0.0, s - 0.85) / 0.15)
        # the primaries: fingers along the outer third (the trailing edge goes in and out)
        if s > 0.6:
            chord *= 0.6 + 0.4 * (0.5 + 0.5 * math.cos((s - 0.6) / 0.4 * math.pi * 2.0 * 5.0)) ** 0.5   # five primaries
        z0 = 0.018 + 0.04 * s ** 1.5            # dihedral: the wing rises a little toward the tip
        row = []
        for j in range(NC):
            c = j / (NC - 1)                  # 0 leading .. 1 trailing
            x = le - chord * c
            z = z0 + 0.012 * math.sin(math.pi * min(1.0, c * 1.3)) * (1.0 - 0.5 * s)   # camber
            row.append(bm.verts.new((x, y, z)))
        rows.append(row)
    vs = [v for r in rows for v in r]
    for i in range(NS - 1):
        for j in range(NC - 1):
            q = [rows[i][j], rows[i + 1][j], rows[i + 1][j + 1], rows[i][j + 1]]
            if side < 0: q.reverse()
            bm.faces.new(q)
    return vs


def build(perch):
    clear()
    bm = bmesh.new()
    part = bm.verts.layers.int.new("part")   # 0 body, 1 wing, 2 leg, 3 eye, 4 beak
    # body: fuller at the chest, narrowing to the tail
    ellipsoid(bm, (0.0, 0.0, 0.0), (0.105, 0.052, 0.056), 18, 12, taper=lambda t: 0.62 + 0.38 * math.sin(math.pi * min(1.0, t * 0.85 + 0.12)))
    # head and its grey hood
    ellipsoid(bm, (0.112, 0.0, 0.032), (0.046, 0.040, 0.042), 16, 10)
    # beak: short and stout
    for v in cone(bm, (0.148, 0.0, 0.027), (0.192, 0.0, 0.020), 0.013, 10): v[part] = 4
    # eyes: small pale beads (a jackdaw's pale eye; reads as life up close)
    for sd in (-1, 1):
        for v in ellipsoid(bm, (0.137, sd * 0.030, 0.044), (0.008, 0.006, 0.008), 8, 6): v[part] = 3
    # tail: a fan, a flattened wedge
    tv = []
    for k in range(7):
        a = (k / 6.0 - 0.5) * 0.7
        tv.append(Vector((-0.20 - 0.015 * math.cos(a * 4), math.sin(a) * 0.085, -0.004)))
    root = [bm.verts.new((-0.07, -0.018, 0.004)), bm.verts.new((-0.07, 0.018, 0.004))]
    tvs = [bm.verts.new(p) for p in tv]
    for k in range(6):
        bm.faces.new((root[0] if k < 3 else root[1], tvs[k], tvs[k + 1]))
    bm.faces.new((root[0], tvs[3], root[1]))
    if perch:
        # wings folded along the back, tips crossing over the tail
        for sd in (-1, 1):
            vs = ellipsoid(bm, (-0.045, sd * 0.040, 0.020), (0.125, 0.018, 0.034), 14, 8)
            for v in vs:   # tips lean in and down
                t = max(0.0, (-v.co.x - 0.06) / 0.11)
                v.co.y -= sd * 0.018 * t
                v.co.z -= 0.012 * t
        # legs and feet
        for sd in (-1, 1):
            legs = cone(bm, (0.005, sd * 0.02, -0.035), (0.01, sd * 0.022, -0.105), 0.006, 6)
            for a in (-0.5, 0.0, 0.5):
                legs += cone(bm, (0.01, sd * 0.022, -0.103), (0.01 + 0.03 * math.cos(a), sd * 0.022 + 0.03 * math.sin(a), -0.106), 0.004, 5)
            legs += cone(bm, (0.01, sd * 0.022, -0.103), (-0.016, sd * 0.022, -0.106), 0.004, 5)
            for v in legs: v[part] = 2
    else:
        for sd in (-1, 1):
            for v in wing_grid(bm, sd): v[part] = 1
    bm.normal_update()
    bmesh.ops.recalc_face_normals(bm, faces=[f for f in bm.faces])

    def col(v, n):
        x, y, z = v.co
        k = v[part]
        if k == 1:   # wings (flying): darker on top, a touch lighter under; A how far out along the wing
            a = min(1.0, max(0.0, (abs(y) - 0.035) / 0.315))
            c = WING if n.z >= 0 else WING_UNDER
            return (c[0], c[1], c[2], a)
        if k == 3:
            return (*EYE, 0.0)
        if k in (2, 4):
            return (*BEAK, 0.0)
        # the hood: the back of the head and the nape
        if 0.07 < x < 0.14 and z > 0.0 and (x < 0.115 or z > 0.05):
            return (*HOOD, 0.0)
        return (*BODY, 0.0)

    lay = bm.loops.layers.color.new("Col")
    for f in bm.faces:
        for l in f.loops:
            l[lay] = col(l.vert, f.normal)
    if perch:   # origin under the feet
        bmesh.ops.translate(bm, vec=Vector((0, 0, 0.106)), verts=bm.verts)
    me = bpy.data.meshes.new("Bird")
    bm.to_mesh(me)
    bm.free()
    for p in me.polygons:
        p.use_smooth = True
    me.materials.append(bpy.data.materials.new("Bird"))
    ob = bpy.data.objects.new("SM_BirdPerch" if perch else "SM_BirdFly", me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def export(ob, path):
    for o in bpy.data.objects:
        o.select_set(o == ob)
    bpy.context.view_layer.objects.active = ob
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, apply_unit_scale=True, global_scale=1.0, mesh_smooth_type="FACE",
                             colors_type="LINEAR", bake_anim=False, add_leaf_bones=False, object_types={"MESH"})
    d = ob.dimensions
    print("BIRDB %s: %d triangles, %.2f x %.2f x %.2f m" % (ob.name, sum(len(p.vertices) - 2 for p in ob.data.polygons), d.x, d.y, d.z))


for perch in (False, True):
    ob = build(perch)
    export(ob, os.path.join(OUT, ob.name + ".fbx"))
print("BIRDB done")
