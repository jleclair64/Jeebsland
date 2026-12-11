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

def load(path, side, scale=1.0):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=path)
    ob = [o for o in bpy.data.objects if o.type == 'MESH'][0]
    bpy.context.view_layer.objects.active = ob; ob.select_set(True)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    to = Matrix.Scale(scale, 4) @ Matrix.Rotation(math.radians(SIDE_YAW[side]), 4, 'Z') @ Matrix.Scale(-1, 4, Vector((0, 1, 0)))   # (Blender's frame to the door frame)
    ob.data.transform(to)
    return ob, to.inverted()

def cut(ob, f, tag, out=0.15):
    DX0, DX1 = f["x"] - f["w"] / 2, f["x"] + f["w"] / 2
    DZ0, DZ1 = f["fl"] - 0.02, f["fl"] + f["h"]
    Y_IN, Y_OUT0, Y_OUT = f["y1"] - 0.01, f["face"] + 0.15, f["face"] + out
    ZB = f["fl"] + 0.30   # (past the usual 15 cm only from 30 cm over the threshold up: the steps in front stay, so he can climb them)
    bm = bmesh.new(); bm.from_mesh(ob.data)
    def region(fc):
        c = fc.calc_center_median()
        return c.y > Y_IN - 0.3
    planes = [((DX0, 0, 0), (1, 0, 0)), ((DX1, 0, 0), (1, 0, 0)), ((0, 0, DZ1), (0, 0, 1)), ((0, 0, DZ0), (0, 0, 1))]
    # (2026-12-11: the cut's outer end is always sliced too: faces lying across it went or stayed whole by their middles, which left a row of
    # sawteeth up the potion shop's stone arch)
    planes += [((0, Y_OUT0, 0), (0, 1, 0))]
    if out > 0.15: planes += [((0, 0, ZB), (0, 0, 1))]
    for co, no in planes:
        ax = 0 if no[0] else (1 if no[1] else 2)
        geom = []
        for fc in bm.faces:
            vs = [v.co[ax] for v in fc.verts]
            if min(vs) < co[ax] < max(vs) and region(fc): geom.append(fc); geom.extend(fc.edges); geom.extend(fc.verts)
        geom = list({id(g): g for g in geom}.values())
        if geom: bmesh.ops.bisect_plane(bm, geom=geom, dist=1e-6, plane_co=co, plane_no=no, clear_inner=False, clear_outer=False)
    gone = [fc for fc in bm.faces if (lambda c: DX0 + 1e-4 < c.x < DX1 - 1e-4 and ((Y_IN < c.y < Y_OUT0 and DZ0 + 1e-4 < c.z < DZ1 - 1e-4) or
            (Y_OUT0 <= c.y < Y_OUT and ZB + 1e-4 < c.z < DZ1 - 1e-4)))(fc.calc_center_median())]
    print("WALKOPEN", f["model"], tag, "faces cut", len(gone))
    bmesh.ops.delete(bm, geom=gone, context='FACES')
    # (2026-12-11: the room's own volume, floor to ceiling, is cleared too: a shell's plinth or ground slab standing above the threshold
    # inside the footprint showed through the room's floor as a white strip along the pet shop's back wall; the fit checks walls, not the floor)
    RX0, RX1, RY0, RY1, RZ0, RZ1 = f["x0"], f["x1"], f["y0"], f["y1"], f["fl"] + 0.005, f["fl"] + f["rh"]
    for co, no in (((RX0, 0, 0), (1, 0, 0)), ((RX1, 0, 0), (1, 0, 0)), ((0, RY0, 0), (0, 1, 0)), ((0, 0, RZ0), (0, 0, 1))):
        ax = 0 if no[0] else (1 if no[1] else 2)
        geom = []
        for fc in bm.faces:
            vs = [v.co[ax] for v in fc.verts]
            if min(vs) < co[ax] < max(vs) and max(v.co.z for v in fc.verts) > RZ0 and min(v.co.z for v in fc.verts) < RZ1: geom.append(fc); geom.extend(fc.edges); geom.extend(fc.verts)
        geom = list({id(g): g for g in geom}.values())
        if geom: bmesh.ops.bisect_plane(bm, geom=geom, dist=1e-6, plane_co=co, plane_no=no, clear_inner=False, clear_outer=False)
    inside = [fc for fc in bm.faces if (lambda c: RX0 < c.x < RX1 and RY0 < c.y < RY1 and RZ0 < c.z < RZ1)(fc.calc_center_median())]
    print("WALKOPEN", f["model"], tag, "room volume faces cleared", len(inside))
    bmesh.ops.delete(bm, geom=inside, context='FACES')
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
    # (2026-12-11: the solid copy gets a solid sill, the threshold's top out to the end of the full-height cut and 30 cm down. Without it a floor
    # set above the street left only the shell's sliced sheets under the doorway: their bare top edges are not ground to the character
    # (a sheet's edge answers with its side's normal), so a 2 to 16 cm rise stopped him at the trolls' huts and Silver Point's tavern)
    else: fs += box(bm, DX0, DX1, IN, f["face"] + 0.16, f["fl"] - 0.30, f["fl"], uv, uvl, col)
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
    f.update(x0=float(r["X0"]) / 100, x1=float(r["X1"]) / 100, y0=float(r["Y0"]) / 100, rh=float(r["H"]) / 100)
    f["y1"] = float(r["Y1"]) / 100   # (the lining runs right in to the room face, covering the room's wall's cut edge)
    base = os.path.basename(r["Mesh"])
    # --- the drawn shell
    scale = float(r.get("Scale") or 1)   # (the fit is in drawn cm: the mesh is cut at its drawn size and written back at its own)
    ob, back = load(os.path.join(src, base + ".fbx"), r["Side"] or "+Y", scale)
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
    ob, back = load(os.path.join(src, base + "_Col.fbx"), r["Side"] or "+Y", scale)
    bm = cut(ob, f, "solid", 1.0)   # (2026-12-11: the solid copy is cut 1 m out: the store's collision model stood 31 cm proud of its drawn door and stopped him)
    fs = lining(bm, f, solid=True)
    finish(ob, bm, back, fs, base + "Open_Col")
    export(ob, os.path.join(out, base + "Open_Col.fbx"), False)
    print("WALKOPEN", r["Model"], "solid triangles", sum(len(p.vertices) - 2 for p in ob.data.polygons))
print("WALKOPEN done")
