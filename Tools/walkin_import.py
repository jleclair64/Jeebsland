# Imports the cut-open shells of the walk-in rooms (Tools/interior_open.py's <Mesh>Open.fbx and <Mesh>Open_Col.fbx) next to the closed ones
# (2026-12-09, agent banker; Docs/Interiors/WalkIn.md). Run by Tools/BuildWalkIn.ps1 in the editor's command line, the editor closed.
# Every row of Content/Data/InteriorFits.csv with its two FBX in WALKIN_WORK (default Saved/KnightBuild/WalkIn) is imported: the shell with the
# closed mesh's own material and Nanite as it has, the solid copy with its own triangles as collision (complex as simple), never drawn.
import os, csv, unreal
proj = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
work = os.environ.get("WALKIN_WORK") or os.path.join(proj, "Saved", "KnightBuild", "WalkIn")
lib = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX False")

def fbx(f, dest, name, colours, nanite):
    ui = unreal.FbxImportUI()
    ui.set_editor_property("import_mesh", True); ui.set_editor_property("import_as_skeletal", False)
    ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    ui.set_editor_property("import_materials", False); ui.set_editor_property("import_textures", False); ui.set_editor_property("import_animations", False)
    d = ui.get_editor_property("static_mesh_import_data")
    d.set_editor_property("combine_meshes", True); d.set_editor_property("auto_generate_collision", False); d.set_editor_property("generate_lightmap_u_vs", False)
    d.set_editor_property("convert_scene", True)
    d.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    d.set_editor_property("vertex_color_import_option", unreal.VertexColorImportOption.REPLACE if colours else unreal.VertexColorImportOption.IGNORE)
    d.set_editor_property("build_nanite", nanite)
    if lib.does_asset_exist(dest + "/" + name): lib.delete_asset(dest + "/" + name)
    t = unreal.AssetImportTask(); t.filename = f; t.destination_path = dest; t.destination_name = name
    t.replace_existing = True; t.automated = True; t.save = True; t.options = ui
    tools.import_asset_tasks([t])
    return lib.load_asset(dest + "/" + name)

n = 0
for r in csv.DictReader(l for l in open(os.path.join(proj, "Content", "Data", "InteriorFits.csv")) if not l.startswith("#")):
    folder, base = r["Mesh"].rsplit("/", 1)
    f, fc = os.path.join(work, base + "Open.fbx"), os.path.join(work, base + "Open_Col.fbx")
    if not (os.path.exists(f) and os.path.exists(fc)): print("WALKIMPORT %s: no cut FBX in %s, skipped" % (base, work)); continue
    closed = lib.load_asset(r["Mesh"])
    if not closed: print("WALKIMPORT %s: no closed mesh, skipped" % base); continue
    mat = closed.get_material(0)
    m = fbx(f, folder, base + "Open", True, closed.get_editor_property("nanite_settings").enabled)
    if not m: raise RuntimeError("WALKIMPORT %sOpen did not import" % base)
    m.set_material(0, mat)
    lib.save_asset(folder + "/" + base + "Open")
    c = fbx(fc, folder, base + "Open_Col", False, False)
    if not c: raise RuntimeError("WALKIMPORT %sOpen_Col did not import" % base)
    bs = c.get_editor_property("body_setup"); bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE); c.set_editor_property("body_setup", bs)
    lib.save_asset(folder + "/" + base + "Open_Col")
    b, bc, b0 = m.get_bounding_box(), c.get_bounding_box(), closed.get_bounding_box()
    print("WALKIMPORT %sOpen: box %s..%s (closed %s..%s), solid %s..%s, nanite %s, material %s" % (base, b.min, b.max, b0.min, b0.max, bc.min, bc.max,
          m.get_editor_property("nanite_settings").enabled, mat.get_name() if mat else None))
    n += 1
print("WALKIMPORT done %d" % n)
