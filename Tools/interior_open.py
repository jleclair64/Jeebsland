# Cuts the doorway of a walk-in room into a building's shell (2026-12-09, agent banker; Docs/Interiors/WalkIn.md). General: any design with a
# row in Content/Data/InteriorFits.csv (Tools/interior_fit.py), its door on any wall. The same bisect-and-delete as interior_house_open.py
# (Oak Hill's house), driven by the fit's numbers instead of hand-measured ones.
# Usage: blender -b --factory-startup -P Tools/interior_open.py -- <folder with <Mesh>.fbx and <Mesh>_Col.fbx> <out folder> [Model,Model ...]
#   The FBX are the game's own meshes written out by Unreal (Tools/BuildWalkIn.ps1 -Export). Out: <Mesh>Open.fbx and <Mesh>Open_Col.fbx
#   (imported by Tools/BuildWalkIn.ps1 next to the closed ones, which stay for -PortalRooms and the roadside houses).
# In the fit's door frame (the door's wall turned to +Y, cm/100 here): every face of the shell in the passage (between the room's front wall
# Y1 and 15 cm in front of the door's face, X DoorX -+ DoorW/2, from 2 cm under the threshold to DoorH over it) is cut away. A lining (two
# jambs, a head, a threshold board) runs from the face back to the room's front wall, coloured from the door frame's own picture patch and
# marked "not glass" in the vertex colour (window_inserts.py's glass mark), so the shell stays one mesh and one material. The solid copy gets
# the same cut and solid jambs and head (so nobody slips between the shell and the room's walls).
import bpy, bmesh, sys, os, math, csv
from mathutils import Vector, Matrix

HERE = os.path.dirname(os.path.abspath(__file__))
a = sys.argv[sys.argv.index("--") + 1:]
src, out = a[0], a[1]
only = a[2].split(",") if len(a) > 2 and a[2] else []
os.makedirs(out, exist_ok=True)
JAMB, HEAD, SET = 0.07, 0.10, 0.006
SIDE_YAW = {"+Y": 0.0, "+X": 90.0, "-Y": 180.0, "-X": -90.0}   # (as interior_fit.py: the turn taking that wall to +Y)

def load(path, side):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=path)
    ob = [o for o in bpy.data.objects if o.type == 'MESH'][0]
    bpy.context.view_layer.objects.active = ob; ob.select_set(True)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    to = Matrix.Rotation(math.radians(SIDE_YAW[side]), 4, 'Z') @ Matrix.Scale(-1, 4, Vector((0, 1, 0)))   # (Blender's frame to the door frame)
    ob.data.transform(to)
    return ob, to.inverted()

def cut(ob, f, tag):
    DX0, DX1 = f["x"] - f["w"] / 2, f["x"] + f["w"] / 2
    DZ0, DZ1 = f["fl"] - 0.02, f["fl"] + f["h"]
    Y_IN, Y_OUT = f["y1"] - 0.01, f["face"] + 0.15
    bm = bmesh.new(); bm.from_mesh(ob.data)
    def region(fc):
        c = fc.calc_center_median()
        return c.y > Y_IN - 0.3
    for co, no in (((DX0, 0, 0), (1, 0, 0)), ((DX1, 0, 0), (1, 0, 0)), ((0, 0, DZ1), (0, 0, 1)), ((0, 0, DZ0), (0, 0, 1))):
        ax = 0 if no[0] else 2
        geom = []
        for fc in bm.faces:
            vs = [v.co[ax] for v in fc.verts]
            if min(vs) < co[ax] < max(vs) and region(fc): geom.append(fc); geom.extend(fc.edges); geom.extend(fc.verts)
        geom = list({id(g): g for g in geom}.values())
        if geom: bmesh.ops.bisect_plane(bm, geom=geom, dist=1e-6, plane_co=co, plane_no=no, clear_inner=False, clear_outer=False)
    gone = [fc for fc in bm.faces if (lambda c: Y_IN < c.y < Y_OUT and DX0 + 1e-4 < c.x < DX1 - 1e-4 and DZ0 + 1e-4 < c.z < DZ1 - 1e-4)(fc.calc_center_median())]
    print("WALKOPEN", f["model"], tag, "faces cut", len(gone))
    bmesh.ops.delete(bm, geom=gone, context='FACES')
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context='VERTS')
    return bm

def box(bm, x0, x1, y0, y1, z0, z1, uv=None, uvl=None, col=None):
    vs = [bm.verts.new(Vector(p)) for p in ((x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0), (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1))]
    fs = []
    for q in ((0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)):
        fc = bm.faces.new([vs[i] for i in q])
        for k, l in enumerate(fc.loops):
            if uvl and uv is not None: l[uvl].uv = uv + Vector((0.002 * (k % 2), 0.002 * (k // 2)))
            if col is not None: l[col] = (0.0, 0.0, 1.0, 1.0)
        fc.smooth = False
        fs.append(fc)
    return fs

def lining(bm, f, uv=None, uvl=None, col=None, solid=False):
    DX0, DX1 = f["x"] - f["w"] / 2, f["x"] + f["w"] / 2
    DZ0, DZ1 = f["fl"] - 0.02, f["fl"] + f["h"]
    OUT, IN = f["face"] + 0.01, f["y1"] + 0.002   # (out at the door's face; in to the room's front wall's room face, where the door hangs)
    st = 0 if solid else SET
    fs = []
    fs += box(bm, DX0 - JAMB, DX0, IN + st, OUT - st, DZ0 - 0.02, DZ1 + (HEAD if solid else 0), uv, uvl, col)
    fs += box(bm, DX1, DX1 + JAMB, IN + st, OUT - st, DZ0 - 0.02, DZ1 + (HEAD if solid else 0), uv, uvl, col)
    fs += box(bm, DX0 - JAMB, DX1 + JAMB, IN, OUT, DZ1, DZ1 + HEAD, uv, uvl, col)
    if not solid: fs += box(bm, DX0, DX1, IN, OUT, DZ0 - 0.04, f["fl"], uv, uvl, col)   # (threshold board, its top on the threshold)
    return fs

def export(ob, path, colours):
    bpy.ops.object.select_all(action='DESELECT'); ob.select_set(True)
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={"MESH"}, apply_scale_options="FBX_SCALE_NONE",
                             global_scale=1.0, apply_unit_scale=True, axis_forward="-Y", axis_up="Z", mesh_smooth_type="FACE",
                             use_tspace=False, bake_anim=False, add_leaf_bones=False, path_mode="AUTO", embed_textures=False, colors_type="LINEAR" if colours else "NONE")

def finish(ob, bm, back, new_faces, name):
    bm.transform(back)   # (back to Blender's frame: the turn and the Y mirror undone, so every old face is as it was; the lining's boxes,
    bmesh.ops.reverse_faces(bm, faces=new_faces)   # made in the mirrored door frame, come back inside out: turned the right way)
    bm.normal_update()
    bm.to_mesh(ob.data); bm.free(); ob.data.update()
    ob.name = name

rows = [r for r in csv.DictReader(l for l in open(os.path.join(HERE, "..", "Content", "Data", "InteriorFits.csv")) if not l.startswith("#"))]
for r in rows:
    if only and r["Model"] not in only: continue
    if int(r["Clash"]) or int(r["Leak"]): print("WALKOPEN", r["Model"], "skipped: its room does not fit"); continue
    f = dict(model=r["Model"], x=float(r["DoorX"]) / 100, w=float(r["DoorW"]) / 100, h=float(r["DoorH"]) / 100, fl=float(r["Floor"]) / 100,
             face=float(r["FaceY"]) / 100, y1=float(r["Y1"]) / 100 + 0.15)   # (y1: the room's front wall's OUTER face; the room face is Y1, the wall 15 thick)
    f["y1"] = float(r["Y1"]) / 100   # (the lining runs right in to the room face, covering the room's wall's cut edge)
    base = os.path.basename(r["Mesh"])
    # --- the drawn shell
    ob, back = load(os.path.join(src, base + ".fbx"), r["Side"] or "+Y")
    bm0 = bmesh.new(); bm0.from_mesh(ob.data); uvl0 = bm0.loops.layers.uv.active
    us = []   # (the door frame's colour: faces just beside the cut at waist height, on the door's face)
    DX0, DX1 = f["x"] - f["w"] / 2, f["x"] + f["w"] / 2
    for fc in bm0.faces:
        c = fc.calc_center_median()
        if f["face"] - 0.10 < c.y < f["face"] + 0.30 and f["fl"] + 0.6 < c.z < f["fl"] + 1.6 and (DX0 - 0.14 < c.x < DX0 - 0.005 or DX1 + 0.005 < c.x < DX1 + 0.14) and uvl0:
            for l in fc.loops: us.append(l[uvl0].uv.copy())
    uv0 = sum(us, Vector((0, 0))) / max(1, len(us)) if us else Vector((0.5, 0.5))
    print("WALKOPEN", r["Model"], "frame colour from", len(us), "corners, uv", tuple(round(x, 3) for x in uv0))
    bm0.free()
    bm = cut(ob, f, "shell")
    uvl = bm.loops.layers.uv.active
    col = bm.loops.layers.float_color.active or bm.loops.layers.color.active
    fs = lining(bm, f, uv0, uvl, col)
    print("WALKOPEN", r["Model"], "lining faces", len(fs), "colour layer", bool(col), "uv layer", bool(uvl))
    finish(ob, bm, back, fs, base + "Open")
    export(ob, os.path.join(out, base + "Open.fbx"), True)
    print("WALKOPEN", r["Model"], "shell triangles", sum(len(p.vertices) - 2 for p in ob.data.polygons))
    # --- the solid copy
    ob, back = load(os.path.join(src, base + "_Col.fbx"), r["Side"] or "+Y")
    bm = cut(ob, f, "solid")
    fs = lining(bm, f, solid=True)
    finish(ob, bm, back, fs, base + "Open_Col")
    export(ob, os.path.join(out, base + "Open_Col.fbx"), False)
    print("WALKOPEN", r["Model"], "solid triangles", sum(len(p.vertices) - 2 for p in ob.data.polygons))
print("WALKOPEN done")
