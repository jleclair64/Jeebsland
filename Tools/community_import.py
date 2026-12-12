# Brings the community models from Saved/KnightBuild/Community (made by Tools/community_clean.py) into /Game/Community/<Name> (2026-12-11):
# SM_<Name> with its UCX_ hulls as simple collision, MI_<Name> on the shared /Game/TownDecor/M_TownDecor (BaseTex, MRTex G roughness /
# B metal, NormalTex; flagged for instanced meshes) and T_<Name>_Base/MR/Normal. Keep-mode models (buildings, set pieces) are Nanite;
# bake-mode props get generated LODs. Run by Tools\BuildCommunity.ps1 in a windowless editor (this copy's editor closed).
import os
import unreal

tools = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
proj = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
work = os.environ.get("JEEB_COMMUNITY_WORK") or os.path.join(proj, "Saved", "KnightBuild", "Community")   # (the mining rocks: their own work folder and /Game/MineRocks, Tools/BuildMineRocks.ps1)
root = os.environ.get("JEEB_COMMUNITY_ROOT") or "/Game/Community"
PARENT = "/Game/TownDecor/M_TownDecor"
PARENT2 = "/Game/TownDecor/M_TownDecorTwoSided"   # (thin, open models: the shipwreck's single planks, the fur's strands, the well's rope and bucket)
TWO_SIDED = {"ShipwreckStern", "FurRug", "StoneWell"}
NAMES = sorted(n[:-4] for n in os.listdir(work) if n.endswith(".fbx"))
ONLY = [s for s in os.environ.get("JEEB_COMMUNITY", "").split(",") if s]
if ONLY: NAMES = [n for n in NAMES if n in ONLY]


def info(n):
    d = {}
    with open(os.path.join(work, n + ".info")) as fh:
        for kv in fh.read().split()[1:]:
            k, v = kv.split("="); d[k] = v
    return d


def pic(folder, name, kind, big):
    f = os.path.join(work, name + ".png")
    if not os.path.exists(f): return None
    task = unreal.AssetImportTask()
    task.filename = f; task.destination_path = folder; task.destination_name = name
    task.replace_existing = True; task.automated = True; task.save = True
    tools.import_asset_tasks([task])
    t = lib.load_asset(folder + "/" + name)
    t.set_editor_property("srgb", kind == "Base")
    if kind == "Normal":
        t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        t.set_editor_property("flip_green_channel", True)   # (glTF's and Blender's normal maps point green the other way from Unreal's)
    elif kind == "MR": t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    if big:   # (buildings: their own texture groups, uncapped, as building_import.py)
        t.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_PROJECT02 if kind == "Normal" else unreal.TextureGroup.TEXTUREGROUP_PROJECT01)
    else:
        t.set_editor_property("max_texture_size", 2048 if kind == "Base" else 1024)
    lib.save_asset(folder + "/" + name)
    return t


parent = lib.load_asset(PARENT)
if parent is None or not parent.get_editor_property("used_with_instanced_static_meshes"):
    raise RuntimeError("COMMDIAG " + PARENT + " missing or not flagged for instanced meshes")
unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX False")
for n in NAMES:
    I = info(n)
    nanite = I.get("nanite") == "1"
    folder = root + "/" + n
    if not lib.does_directory_exist(folder): lib.make_directory(folder)
    mi_path = folder + "/MI_" + n
    if lib.does_asset_exist(mi_path): lib.delete_asset(mi_path)
    mi = tools.create_asset("MI_" + n, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, lib.load_asset(PARENT2) if n in TWO_SIDED else parent)
    for kind in ("Base", "MR", "Normal"):
        t = pic(folder, "T_%s_%s" % (n, kind), kind, nanite)
        if t is None: raise RuntimeError("COMMDIAG %s has no %s picture" % (n, kind))
        mel.set_material_instance_texture_parameter_value(mi, kind + "Tex", t)
    lib.save_asset(mi_path)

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
    d.set_editor_property("one_convex_hull_per_ucx", True)
    d.set_editor_property("generate_lightmap_u_vs", False)
    d.set_editor_property("convert_scene", True)
    d.set_editor_property("build_nanite", nanite)
    d.set_editor_property("import_rotation", unreal.Rotator(0.0, 0.0, 180.0))   # (Meshy fronts come out on local -Y: turned to +Y, the fronts of Fill.h)
    d.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS)
    task = unreal.AssetImportTask()
    task.filename = os.path.join(work, n + ".fbx")
    task.destination_path = folder; task.destination_name = "SM_" + n
    task.replace_existing = True; task.automated = True; task.save = True
    task.options = ui
    tools.import_asset_tasks([task])
    sm = lib.load_asset(folder + "/SM_" + n)
    if sm is None: raise RuntimeError("COMMDIAG " + n + " did not import")
    slots = sm.get_editor_property("static_materials")
    for i_ in range(len(slots)): sm.set_material(i_, mi)
    ns = sm.get_editor_property("nanite_settings")
    ns.set_editor_property("enabled", nanite)
    sm.set_editor_property("nanite_settings", ns)
    if not nanite:
        unreal.JeebMeshTools.set_generated_lods(sm, [1.0, 0.3, 0.08], [1.0, 0.25, 0.06])
    bs = sm.get_editor_property("body_setup")
    bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_DEFAULT)
    lib.save_asset(folder + "/SM_" + n)
    hulls = len(bs.get_editor_property("agg_geom").get_editor_property("convex_elems"))
    b = sm.get_bounding_box()
    tris = [unreal.JeebMeshTools.lod_triangles(sm, i) for i in range(sm.get_num_lods())]
    unreal.log("COMMDIAG %s nanite %d min %s max %s hulls %d slots %d lod tris %s" % (n, int(nanite), b.min, b.max, hulls, len(slots), tris))
unreal.log("COMMDIAG done")
