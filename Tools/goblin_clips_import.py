# The goblins' extra gaits (2026-11-29, agent polish): a crouched creep and a leaning sprint (Meshy actions 616 Cautious_Crouch_Walk_Forward_inplace
# and 644 Lean_Forward_Sprint_inplace on the goblin's own Meshy rig, exported by people_export.py into Saved/GoblinBuild) imported onto
# /Game/People/SK_Goblin's skeleton as /Game/Goblin/A_Goblin_Crouch and A_Goblin_Sprint. Its own folder: ImportPeople.ps1 wipes /Game/People.
# Run: Tools/ImportGoblinClips.ps1 (editor closed).
import os
import unreal
tools = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.EditorAssetLibrary
proj = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(proj, "Saved", "GoblinBuild")
unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX False")
skm = lib.load_asset("/Game/People/SK_Goblin")
skel = skm.get_editor_property("skeleton")
for key in ("Crouch", "Sprint"):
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
    t = unreal.AssetImportTask()
    t.filename = os.path.join(SRC, "A_Goblin_%s.fbx" % key); t.destination_path = "/Game/Goblin"; t.destination_name = "A_Goblin_%s" % key
    t.replace_existing = True; t.automated = True; t.save = True; t.options = ua
    tools.import_asset_tasks([t])
    seq = lib.load_asset("/Game/Goblin/A_Goblin_%s" % key)
    unreal.log("GOBLINCLIPS %s %s" % (key, ("%.2f s" % seq.get_play_length()) if seq else "FAILED"))
lib.save_directory("/Game/Goblin", only_if_is_dirty=False, recursive=True)
unreal.log("GOBLINCLIPS done")
