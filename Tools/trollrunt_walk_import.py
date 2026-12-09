# The troll runt's walk candidates (2026-12-08, agent creatures): FBX clips from Tools/trollrunt_walk_export.py (Saved/creatures_scratch/runtbuild or
# the folder in the environment variable RUNT_BUILD) imported on SK_TrollRunt's skeleton as /Game/People/A_TrollRunt_<name>. Keys: RUNT_KEYS (default WalkW,WalkQ,WalkG).
import os
import unreal
tools = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.EditorAssetLibrary
proj = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.environ.get("RUNT_BUILD", os.path.join(proj, "Saved", "creatures_scratch", "runtbuild"))
unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX False")
skel = lib.load_asset("/Game/People/SK_TrollRunt").get_editor_property("skeleton")
for key in os.environ.get("RUNT_KEYS", "WalkW,WalkQ,WalkG").split(","):
    ua = unreal.FbxImportUI()
    ua.set_editor_property("import_mesh", False); ua.set_editor_property("import_as_skeletal", True)
    ua.set_editor_property("import_materials", False); ua.set_editor_property("import_textures", False)
    ua.set_editor_property("import_animations", True); ua.set_editor_property("automated_import_should_detect_type", False)
    ua.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_ANIMATION)
    ua.set_editor_property("skeleton", skel)
    an = ua.get_editor_property("anim_sequence_import_data")
    an.set_editor_property("convert_scene", True)
    an.set_editor_property("animation_length", unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME)
    an.set_editor_property("import_bone_tracks", True); an.set_editor_property("use_default_sample_rate", False)
    an.set_editor_property("custom_sample_rate", 30); an.set_editor_property("snap_to_closest_frame_boundary", True)
    t = unreal.AssetImportTask()
    t.filename = os.path.join(SRC, "A_TrollRunt_%s.fbx" % key); t.destination_path = "/Game/People"; t.destination_name = "A_TrollRunt_%s" % key
    t.replace_existing = True; t.automated = True; t.save = True; t.options = ua
    tools.import_asset_tasks([t])
    seq = lib.load_asset("/Game/People/A_TrollRunt_%s" % key)
    unreal.log("RUNTCLIPS %s %s" % (key, ("%.2f s" % seq.get_play_length()) if seq else "FAILED"))
unreal.log("RUNTCLIPS done")
