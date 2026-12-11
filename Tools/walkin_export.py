# The shells of Tools/interior_doors.csv out of Unreal at full detail for Tools/interior_fit.py and interior_open.py (Tools/BuildWalkIn.ps1 -Export).
# Unreal's FBX export of a Nanite mesh writes its coarse fallback (8k triangles of a 38k home, 2026-12-09): Nanite is turned off in memory
# first (never saved), which rebuilds the full mesh. The solid copies (_Col) as they are.
import os, csv, unreal
proj = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
out = os.path.join(os.environ.get("WALKIN_WORK") or os.path.join(proj, "Saved", "KnightBuild", "WalkIn"), "Src"); os.makedirs(out, exist_ok=True)
only = [s for s in (os.environ.get("WALKIN_ONLY") or "").split(",") if s]
lib = unreal.EditorAssetLibrary
sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
def export(m, path, colours):
    t = unreal.AssetExportTask(); t.object = m; t.filename = path; t.automated = True; t.replace_identical = True; t.prompt = False
    t.exporter = unreal.StaticMeshExporterFBX()
    o = unreal.FbxExportOption(); o.collision = False; o.level_of_detail = False; o.vertex_color = colours; t.options = o
    return unreal.Exporter.run_asset_export_task(t)
for r in csv.DictReader(l for l in open(os.path.join(proj, "Tools", "interior_doors.csv")) if not l.startswith("#")):
    if only and r["Model"] not in only: continue
    base = r["Mesh"].rsplit("/", 1)[1]
    c = lib.load_asset(r["Mesh"] + "_Col")
    if c: print("WALKEXPORT", base + "_Col", export(c, os.path.join(out, base + "_Col.fbx"), False))
    m = lib.load_asset(r["Mesh"])
    if not m: print("WALKEXPORT missing", r["Mesh"]); continue
    ns = m.get_editor_property("nanite_settings")
    if ns.enabled: ns.enabled = False; sms.set_nanite_settings(m, ns, apply_changes=True)
    print("WALKEXPORT", base, export(m, os.path.join(out, base + ".fbx"), True), "verts", sms.get_number_verts(m, 0))
print("WALKEXPORT done")
