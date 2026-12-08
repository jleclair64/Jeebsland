# The ambient birds' four bodies from Meshy models (2026-12-08, agent water, round 2; Source/Jeebsland/AmbientBirds.h). Blender, run by
# Tools/BuildBirds.ps1:  blender -b --factory-startup -P Tools/bird_meshy.py -- <Art/Birds folder>
# Sources (Art/Birds/Sources.md; the GLBs themselves are git-ignored in Art/Birds/src): a crow in flight made for us on Meshy (picture then
# image-to-3D), and three CC0 models from Meshy's community library: a perched crow, a songbird in flight, a perched house sparrow.
# Each is turned to face +X (wings along Y, up Z), its armature pose applied, cut down to about 4000 triangles, scaled to size, and its
# origin set (in flight: the body's middle; perched: under the feet). The vertex colour carries the wing beat for M_BirdTex: RGB white, A how
# far out along the wing the point is (0 on the body, 1 at the tip), so the material's World Position Offset beats only the wings.
# Writes SM_<Name>.fbx and T_<Name>.png (the model's own painted colour, 1024) beside the sources' folder.
import bpy, bmesh, sys, os, math
from mathutils import Vector, Matrix

argv = sys.argv[sys.argv.index("--") + 1:]
ART = argv[0]
SRC = os.path.join(ART, "src")

# name, source, turn about Z (deg, to face +X), size (m: span in flight, beak-to-tail perched), in flight, triangles
BIRDS = [
    ("CrowFly", "crow_fly_src.glb", 90.0, 0.75, True, 5000),
    ("CrowPerch", "crow_perch_src.glb", 0.0, 0.42, False, 4000),
    ("SongFly", "song_fly_src.glb", 90.0, 0.60, True, 4000),
    ("SongPerch", "song_perch_src.glb", 90.0, 0.36, False, 4000),
]


def one_mesh():
    """Every mesh in the file, its modifiers (the armature pose) applied, joined into one object; everything else removed."""
    dg = bpy.context.evaluated_depsgraph_get()
    parts = []
    for o in list(bpy.context.scene.objects):
        if o.type != 'MESH': continue
        me = bpy.data.meshes.new_from_object(o.evaluated_get(dg), preserve_all_data_layers=True, depsgraph=dg)
        me.transform(o.matrix_world)
        n = bpy.data.objects.new(o.name + "_flat", me)
        bpy.context.scene.collection.objects.link(n)
        parts.append(n)
    for o in list(bpy.context.scene.objects):
        if o not in parts: bpy.data.objects.remove(o, do_unlink=True)
    bpy.ops.object.select_all(action='DESELECT')
    for p in parts: p.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    if len(parts) > 1: bpy.ops.object.join()
    return bpy.context.view_layer.objects.active


def base_image(ob):
    for slot in ob.material_slots:
        m = slot.material
        if not m or not m.use_nodes: continue
        for n in m.node_tree.nodes:
            if n.type == 'BSDF_PRINCIPLED':
                l = n.inputs['Base Color'].links
                if l and l[0].from_node.type == 'TEX_IMAGE': return l[0].from_node.image
        for n in m.node_tree.nodes:
            if n.type == 'TEX_IMAGE' and n.image: return n.image
    return None


def level_body(ob):
    """The songbird in flight hangs nearly upright: tip its body level (head a little up), measured from the points near its middle."""
    vs = [v.co.copy() for v in ob.data.vertices]
    span = max(abs(v.x) for v in vs)
    mid = [v for v in vs if abs(v.x) < 0.12 * span]
    mid.sort(key=lambda v: v.z)
    k = max(1, len(mid) // 5)
    tail = sum(mid[:k], Vector()) / k
    head = sum(mid[-k:], Vector()) / k
    body = head - tail   # (in the source's frame: the wings along X, the head toward -Y, before the turn to +X)
    ang = math.atan2(body.z, -body.y)   # how far the head end is tipped up from straight forward (-Y)
    want = math.radians(12.0)
    ob.data.transform(Matrix.Rotation(ang - want, 4, "X"))
    print("BIRDM SongFly: body tipped %.0f deg up, levelled to 12" % math.degrees(ang))


for name, src, turn, size, fly, tris in BIRDS:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=os.path.join(SRC, src))
    ob = one_mesh()
    img = base_image(ob)
    me = ob.data
    if name == "SongFly": level_body(ob)
    me.transform(Matrix.Rotation(math.radians(turn), 4, 'Z'))
    # fewer triangles
    n0 = sum(len(p.vertices) - 2 for p in me.polygons)
    if n0 > tris * 1.1:
        d = ob.modifiers.new("dec", 'DECIMATE'); d.ratio = tris / n0
        bpy.ops.object.modifier_apply(modifier="dec")
    bpy.ops.object.mode_set(mode='EDIT'); bpy.ops.mesh.select_all(action='SELECT'); bpy.ops.mesh.quads_convert_to_tris(); bpy.ops.object.mode_set(mode='OBJECT')
    # size and origin
    vs = [v.co for v in me.vertices]
    lo = Vector((min(v.x for v in vs), min(v.y for v in vs), min(v.z for v in vs)))
    hi = Vector((max(v.x for v in vs), max(v.y for v in vs), max(v.z for v in vs)))
    s = size / ((hi.y - lo.y) if fly else (hi.x - lo.x))
    org = (lo + hi) / 2
    if not fly: org.z = lo.z
    me.transform(Matrix.Scale(s, 4) @ Matrix.Translation(-org))
    # the wing beat in the vertex alpha
    half = 0.5 * size
    ca = me.color_attributes.new("Col", 'BYTE_COLOR', 'CORNER') if fly or True else None
    for poly in me.polygons:
        for li in poly.loop_indices:
            v = me.vertices[me.loops[li].vertex_index].co
            w = min(1.0, max(0.0, (abs(v.y) - 0.09 * size) / (half - 0.09 * size))) if fly else 0.0
            ca.data[li].color = (1.0, 1.0, 1.0, w)
    me.color_attributes.active_color = ca
    # the painted colour, 1024
    if img:
        im = img.copy(); im.scale(min(1024, im.size[0]), min(1024, im.size[1]))
        im.filepath_raw = os.path.join(ART, "T_%s.png" % name); im.file_format = 'PNG'; im.save()
    else:
        print("BIRDM %s: NO TEXTURE" % name)
    me.materials.clear()
    me.materials.append(bpy.data.materials.new("M_" + name))
    for o in bpy.data.objects: o.select_set(o == ob)
    bpy.context.view_layer.objects.active = ob
    bpy.ops.export_scene.fbx(filepath=os.path.join(ART, "SM_%s.fbx" % name), use_selection=True, apply_unit_scale=True, global_scale=1.0,
                             mesh_smooth_type="FACE", colors_type="LINEAR", bake_anim=False, add_leaf_bones=False, object_types={"MESH"})
    d = ob.dimensions
    print("BIRDM %s: %d -> %d triangles, %.2f x %.2f x %.2f m, texture %s" % (name, n0, sum(len(p.vertices) - 2 for p in me.polygons), d.x, d.y, d.z, img.size[:] if img else None))
