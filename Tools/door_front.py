# Front orthographic renders of the building models, to measure where each painted door is along the front (2026-12-06, Docs/InteriorsPlan.md).
# blender -b --factory-startup -P Tools/door_front.py -- <glb folder> <out folder> Name1 Name2 ...   (Name: SilverHome, TrollHut ... for <Name>_300k.glb)
# Prints "DOORFRONT <Name> span <cm across the picture> half <cm: the game's X at the picture's middle is 0>" ; then Tools/door_grid.ps1 draws a ruler in game X.
# Game X = (file X - the file's middle X) * length / file width, as Tools/building_clean.py sets it; the front is the model's -Y.
import bpy, sys, os
from mathutils import Vector
a = sys.argv[sys.argv.index("--") + 1:]
src, out, names = a[0], a[1], a[2:]
LEN = {"SilverHome": 720, "SilverPetShop": 1100, "SilverCrystalShop": 900, "SilverBroomShop": 1300, "SilverWandShop": 560, "SilverStore": 1300, "SilverSmith": 1100, "SilverPotionShop": 900, "TrollHut": 900, "TrollBrewHut": 900}
os.makedirs(out, exist_ok=True)
for n in names:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=os.path.join(src, n + "_300k.glb"))
    obs = [o for o in bpy.data.objects if o.type == 'MESH']
    lo = Vector((1e9,) * 3); hi = Vector((-1e9,) * 3)
    for o in obs:
        for c in o.bound_box:
            w = o.matrix_world @ Vector(c)
            for k in range(3): lo[k] = min(lo[k], w[k]); hi[k] = max(hi[k], w[k])
    mid = (lo + hi) * 0.5
    S = LEN[n] / (hi.x - lo.x)
    sc = bpy.context.scene
    sc.render.engine = 'BLENDER_EEVEE'
    pass
    sc.render.resolution_x = 1600; sc.render.resolution_y = 1000
    sc.world = bpy.data.worlds.new("w"); sc.world.use_nodes = True; sc.world.node_tree.nodes['Background'].inputs[0].default_value = (0.9, 0.9, 0.9, 1); sc.world.node_tree.nodes['Background'].inputs[1].default_value = 1.6
    cam = bpy.data.objects.new("c", bpy.data.cameras.new("c")); sc.collection.objects.link(cam); sc.camera = cam
    cam.data.type = 'ORTHO'
    span = max(hi.x - lo.x, (hi.z - lo.z) * 1.6) * 1.1
    cam.data.ortho_scale = span
    cam.location = (mid.x, lo.y - 50, lo.z + span * 1000 / 1600 * 0.5)
    cam.rotation_euler = (1.5707963, 0, 0)
    sc.render.filepath = os.path.abspath(os.path.join(out, n + "_front.png"))
    bpy.ops.render.render(write_still=True)
    print("DOORFRONT %s span %.1f zbase %.1f scale %.4f" % (n, span * S, 0.0, S))
