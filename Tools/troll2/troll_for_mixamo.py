# Blender: makes the bare troll body for Mixamo's auto-rigger from Art/People/Troll/Troll_rigged.glb.
# One mesh, no skeleton or skin, transforms applied, rest (A-)pose, standing on the ground, facing Blender -Y
# (the FBX exporter's default axes turn that into Mixamo's front). Texture embedded. Also renders front + side.
# Run: blender -b --python troll_for_mixamo.py -- <in.glb> <out.fbx> <out.png>
import bpy, sys, math, mathutils
a = sys.argv[sys.argv.index("--")+1:]
src, out_fbx, out_png = a[0], a[1], a[2]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)
body = [o for o in bpy.data.objects if o.type == 'MESH' and o.name == 'char1'][0]
mw = body.matrix_world.copy()
body.parent = None
body.data.transform(mw); body.matrix_world = mathutils.Matrix.Identity(4)
for o in list(bpy.data.objects):
    if o is not body: bpy.data.objects.remove(o, do_unlink=True)
for m in list(body.modifiers): body.modifiers.remove(m)
body.vertex_groups.clear()
if body.data.shape_keys: body.shape_key_clear()
bpy.context.view_layer.objects.active = body; body.select_set(True)
bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
me = body.data
zs = [v.co.z for v in me.vertices]; xs=[v.co.x for v in me.vertices]; ys=[v.co.y for v in me.vertices]
off = mathutils.Vector(((max(xs)+min(xs))/2, (max(ys)+min(ys))/2, min(zs)))
for v in me.vertices: v.co -= off
me.update()
tris = sum(len(p.vertices)-2 for p in me.polygons)
print("RESULT dims", tuple(round(d,3) for d in body.dimensions), "tris", tris)
for img in bpy.data.images:
    if img.source == 'FILE' or img.packed_file: img.pack() if not img.packed_file else None
bpy.ops.export_scene.fbx(filepath=out_fbx, use_selection=True, object_types={'MESH'}, apply_unit_scale=True,
    path_mode='COPY', embed_textures=True, add_leaf_bones=False, bake_anim=False, mesh_smooth_type='FACE')
# picture: front and side, side by side
sc = bpy.context.scene
sc.render.engine = 'BLENDER_EEVEE' if 'BLENDER_EEVEE' in [e.identifier for e in bpy.types.RenderSettings.bl_rna.properties['engine'].enum_items] else 'BLENDER_EEVEE_NEXT'
sc.render.resolution_x, sc.render.resolution_y = 800, 500
sc.render.film_transparent = False
w = bpy.data.worlds.new("W"); sc.world = w; w.use_nodes = True
w.node_tree.nodes['Background'].inputs[1].default_value = 1.2
sun = bpy.data.objects.new("Sun", bpy.data.lights.new("Sun", 'SUN')); sc.collection.objects.link(sun)
sun.data.energy = 3; sun.rotation_euler = (math.radians(50), 0, math.radians(30))
h = body.dimensions.z
for i, (yaw, dx) in enumerate(((0, -0.9), (90, 0.9))):
    if i == 1:
        dup = body.copy(); sc.collection.objects.link(dup); dup.rotation_mode = "XYZ"; dup.rotation_euler.z = math.radians(yaw); dup.location.x = dx
    else:
        body.location.x = dx
cam = bpy.data.objects.new("Cam", bpy.data.cameras.new("Cam")); sc.collection.objects.link(cam); sc.camera = cam
cam.data.type = 'ORTHO'; cam.data.ortho_scale = 3.8
cam.location = (0, -8, h/2); cam.rotation_euler = (math.radians(90), 0, 0)
sc.render.filepath = out_png
bpy.ops.render.render(write_still=True)
import os; print("RESULT done", os.path.exists(out_png))
