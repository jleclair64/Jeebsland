# Writes the round stone watchtower and the log fort (SM_TL_Watchtower, SM_TL_Fort and their solid copies, /Game/TownLab/War) out as FBX
# into Saved/KnightBuild/Outposts for Tools/watchtower_open.py (2026-12-09, Docs/OutpostsPlan.md). Run by Tools/BuildOutposts.ps1.
import os, unreal
proj = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
out = os.path.join(proj, "Saved", "KnightBuild", "Outposts"); os.makedirs(out, exist_ok=True)
lib = unreal.EditorAssetLibrary
for n in ("SM_TL_Watchtower", "SM_TL_Watchtower_Col", "SM_TL_Fort", "SM_TL_Fort_Col"):
    m = lib.load_asset("/Game/TownLab/War/" + n)
    t = unreal.AssetExportTask(); t.object = m; t.filename = os.path.join(out, n + ".fbx"); t.automated = True; t.replace_identical = True; t.prompt = False
    t.exporter = unreal.StaticMeshExporterFBX()
    o = unreal.FbxExportOption(); o.collision = False; o.level_of_detail = False; t.options = o
    b = m.get_bounding_box()
    print("WTEXPORT", n, unreal.Exporter.run_asset_export_task(t), "lo", b.min, "hi", b.max, [s.material_interface.get_path_name() if s.material_interface else None for s in m.static_materials])
# the tower's painted picture, for the colour patches the new stone and wood take (Tools/watchtower_open.py reads its pixels)
for n in ("T_TL_Watchtower_Base",):
    tx = lib.load_asset("/Game/TownLab/War/" + n)
    t = unreal.AssetExportTask(); t.object = tx; t.filename = os.path.join(out, n + ".png"); t.automated = True; t.replace_identical = True; t.prompt = False
    t.exporter = unreal.TextureExporterPNG()
    print("WTEXPORT", n, unreal.Exporter.run_asset_export_task(t))
for p in ("/Game/Medieval_Tavern/Meshes/Modular/SM_Door_001", "/Game/Interior/Chest/SM_Int_Chest", "/Game/Medieval_Tavern/Meshes/Props/SM_Chest_001"):
    m = lib.load_asset(p)
    if m: b = m.get_bounding_box(); print("WTEXPORT bounds", p, b.min, b.max)
    else: print("WTEXPORT missing", p)
print("WTEXPORT done")
