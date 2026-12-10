# Brings the walk-in watchtower into the game (2026-12-09; run by Tools\BuildOutposts.ps1 in a windowless editor; Docs/OutpostsPlan.md):
# SM_TL_WatchtowerOpen and SM_TL_WatchtowerOpen_Col (Saved/KnightBuild/Outposts, from Tools/watchtower_open.py) into /Game/TownLab/War,
# imported as interior_import.py imports the walk-in house: normals and vertex colours kept, Nanite, on the old tower's own material
# MI_TL_Watchtower; the _Col with its own triangles as its collision, never drawn.
import os, unreal
proj = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
work = os.path.join(proj, "Saved", "KnightBuild", "Outposts")
tools = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.EditorAssetLibrary

def fbx(f, dest, name, colours, nanite):
    ui = unreal.FbxImportUI()
    ui.set_editor_property("import_mesh", True)
    ui.set_editor_property("import_as_skeletal", False)
    ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    ui.set_editor_property("import_materials", False)
    ui.set_editor_property("import_textures", False)
    ui.set_editor_property("import_animations", False)
    d = ui.get_editor_property("static_mesh_import_data")
    d.set_editor_property("combine_meshes", True)
    d.set_editor_property("auto_generate_collision", False)
    d.set_editor_property("generate_lightmap_u_vs", False)
    d.set_editor_property("convert_scene", True)
    d.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    d.set_editor_property("vertex_color_import_option", unreal.VertexColorImportOption.REPLACE if colours else unreal.VertexColorImportOption.IGNORE)
    d.set_editor_property("build_nanite", nanite)
    if lib.does_asset_exist(dest + "/" + name): lib.delete_asset(dest + "/" + name)
    t = unreal.AssetImportTask()
    t.filename = f; t.destination_path = dest; t.destination_name = name
    t.replace_existing = True; t.automated = True; t.save = True; t.options = ui
    tools.import_asset_tasks([t])
    return lib.load_asset(dest + "/" + name)

unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX False")
folder = "/Game/TownLab/War"
old = lib.load_asset(folder + "/SM_TL_Watchtower")
mat = old.get_material(0) if old else lib.load_asset(folder + "/MI_TL_Watchtower")
m = fbx(os.path.join(work, "SM_TL_WatchtowerOpen.fbx"), folder, "SM_TL_WatchtowerOpen", True, True)
if not m: raise RuntimeError("WTIMPORT SM_TL_WatchtowerOpen did not import")
m.set_material(0, mat)
lib.save_asset(folder + "/SM_TL_WatchtowerOpen")
b = m.get_bounding_box()
print("WTIMPORT SM_TL_WatchtowerOpen lo %.0f %.0f %.0f hi %.0f %.0f %.0f nanite %s material %s" % (b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z, m.get_editor_property("nanite_settings").enabled, mat.get_name() if mat else None))
c = fbx(os.path.join(work, "SM_TL_WatchtowerOpen_Col.fbx"), folder, "SM_TL_WatchtowerOpen_Col", False, False)
if not c: raise RuntimeError("WTIMPORT SM_TL_WatchtowerOpen_Col did not import")
bs = c.get_editor_property("body_setup")
bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
c.set_editor_property("body_setup", bs)
lib.save_asset(folder + "/SM_TL_WatchtowerOpen_Col")
b = c.get_bounding_box()
print("WTIMPORT SM_TL_WatchtowerOpen_Col lo %.0f %.0f %.0f hi %.0f %.0f %.0f" % (b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z))
print("WTIMPORT done")
