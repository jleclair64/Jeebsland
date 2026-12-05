# Brings the cave troll boss (Tools/people_export.py wrote Saved/TrollBossBuild from Art/TrollBoss) into /Game/TrollBoss: the skeletal mesh
# with its own skeleton and 4 LODs, the colour texture, its own plain material M_TrollBoss, and seven clips (Idle, Walk, Run, Slam, Sweep,
# Roar, Death). Run by Tools/ImportTrollBoss.ps1 inside a windowless editor. Touches nothing outside /Game/TrollBoss.
import os
import unreal

tools = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
proj = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(proj, "Saved", "TrollBossBuild")
FOLDER = "/Game/TrollBoss"
N = "TrollBoss"

def log(s): unreal.log("BOSSDIAG " + s)

unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX False")

def run(task_file, dest, name, options=None):
    t = unreal.AssetImportTask()
    t.filename = task_file
    t.destination_path = dest
    t.destination_name = name
    t.replace_existing = True
    t.automated = True
    t.save = True
    if options is not None: t.options = options
    tools.import_asset_tasks([t])
    return lib.load_asset(dest + "/" + name)

tb = run(os.path.join(SRC, "T_%s_Base.png" % N), FOLDER, "T_%s_Base" % N)
tb.set_editor_property("max_texture_size", 2048)
lib.save_loaded_asset(tb, False)

mpath = FOLDER + "/M_TrollBoss"
if lib.does_asset_exist(mpath): lib.delete_asset(mpath)
m = tools.create_asset("M_TrollBoss", FOLDER, unreal.Material, unreal.MaterialFactoryNew())
m.set_editor_property("used_with_skeletal_mesh", True)
tex = mel.create_material_expression(m, unreal.MaterialExpressionTextureSampleParameter2D, -700, 0)
tex.set_editor_property("parameter_name", "Base")
tex.set_editor_property("texture", tb)
# (a tint and a brightness, so the game can flash him on a hit and darken him in phase two without a new texture)
tint = mel.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -700, 300)
tint.set_editor_property("parameter_name", "Tint")
tint.set_editor_property("default_value", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
mul = mel.create_material_expression(m, unreal.MaterialExpressionMultiply, -400, 100)
mel.connect_material_expressions(tex, "RGB", mul, "A")
mel.connect_material_expressions(tint, "", mul, "B")
mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_BASE_COLOR)
glowc = mel.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -700, 550)
glowc.set_editor_property("parameter_name", "Glow")
glowc.set_editor_property("default_value", unreal.LinearColor(0.0, 0.0, 0.0, 1.0))
mel.connect_material_property(glowc, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
for prop, val, y, pn in ((unreal.MaterialProperty.MP_ROUGHNESS, 0.9, 800, "Rough"), (unreal.MaterialProperty.MP_SPECULAR, 0.25, 900, "Spec")):
    c = mel.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -400, y)
    c.set_editor_property("parameter_name", pn)
    c.set_editor_property("default_value", val)
    mel.connect_material_property(c, "", prop)
mel.recompile_material(m)
lib.save_loaded_asset(m, False)

ui = unreal.FbxImportUI()
ui.set_editor_property("import_mesh", True)
ui.set_editor_property("import_as_skeletal", True)
ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_SKELETAL_MESH)
ui.set_editor_property("import_materials", False)
ui.set_editor_property("import_textures", False)
ui.set_editor_property("import_animations", False)
ui.set_editor_property("create_physics_asset", False)
sk = ui.get_editor_property("skeletal_mesh_import_data")
sk.set_editor_property("import_morph_targets", False)
sk.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
sk.set_editor_property("convert_scene", True)
skm = run(os.path.join(SRC, "SK_%s.fbx" % N), FOLDER, "SK_%s" % N, ui)
if skm is None: raise RuntimeError("BOSSDIAG SK_%s did not import" % N)
slots = []
for s in skm.get_editor_property("materials"):
    s.set_editor_property("material_interface", m)
    slots.append(s)
skm.set_editor_property("materials", slots)
smes = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
try:
    log("LODs regenerated: %s" % smes.regenerate_lod(skm, 4, False, False))
except Exception as e:
    log("LOD regeneration failed: %s" % e)
skm.modify()
lib.save_loaded_asset(skm, False)
skel = skm.get_editor_property("skeleton")
lib.save_loaded_asset(skel, False)
b = skm.get_bounds()
log("mesh: bounds origin %s extent %s" % (b.origin, b.box_extent))
for key in ("Idle", "Walk", "Run", "Slam", "Sweep", "Roar", "Death"):
    f = os.path.join(SRC, "A_%s_%s.fbx" % (N, key))
    if not os.path.exists(f): log("missing clip %s" % key); continue
    ua = unreal.FbxImportUI()
    ua.set_editor_property("import_mesh", False)
    ua.set_editor_property("import_as_skeletal", True)
    ua.set_editor_property("import_materials", False)
    ua.set_editor_property("import_textures", False)
    ua.set_editor_property("import_animations", True)
    ua.set_editor_property("automated_import_should_detect_type", False)
    ua.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_ANIMATION)
    ua.set_editor_property("skeleton", skel)
    an = ua.get_editor_property("anim_sequence_import_data")
    an.set_editor_property("convert_scene", True)
    an.set_editor_property("animation_length", unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME)
    an.set_editor_property("import_bone_tracks", True)
    an.set_editor_property("use_default_sample_rate", False)
    an.set_editor_property("custom_sample_rate", 30)
    an.set_editor_property("snap_to_closest_frame_boundary", True)
    seq = run(f, FOLDER, "A_%s_%s" % (N, key), ua)
    if seq is None: log("clip %s did not import" % key); continue
    log("clip %s: %.2f s" % (key, seq.get_play_length()))
lib.save_directory(FOLDER, only_if_is_dirty=False, recursive=True)
log("done")
