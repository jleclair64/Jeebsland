# Fits a walk-in room inside a building shell (2026-12-09, agent banker; Docs/Interiors/WalkIn.md). General: any Meshy building, any
# footprint, the door on any of the four walls, anywhere along it.
# Usage: blender -b --factory-startup -P Tools/interior_fit.py -- <folder with the shells' FBX> [Model,Model ...]
#   reads Tools/interior_doors.csv (one row per building design: its painted door), writes Content/Data/InteriorFits.csv (the fitted
#   room per design, read by the game: AHouseInterior::Fit) and prints FIT lines. The FBX are the game's own meshes written out by
#   Unreal (Tools/interior_open.ps1 -Export does it: <Mesh>.fbx and <Mesh>_Col.fbx).
#
# Frames. The game's model frame (cm): X, Y, Z as Unreal holds the mesh. The "door frame" turns that so the door's wall faces +Y
# (Side +Y: as is; +X: turned -90; -Y: 180; -X: +90), and every number in the fit is in the door frame:
#   DoorX   the door's middle along its wall (painted door, measured on a front render: Tools/door_front.py or a textured front view)
#   FaceY   the door's outer face (measured here: rays in from the street at 1.0-1.8 m over the threshold)
#   Floor   the threshold (measured: down onto the top step just outside the face)
#   X0..X1, Y0..Y1, H   the room's inside (its walls' room faces; the floor's top at Floor; the ceiling's underside at Floor + H)
# The room's walls (15 cm), floor and ceiling (10 cm) and a 4 cm margin must not touch the shell anywhere (every shell vertex outside
# that box and no shell triangle through it), and the box must stay inside the shell (rays out from every wall and up from the ceiling
# meet the shell): it never pokes through a wall or a roof, so from the street nothing of the room shows but the open doorway. The
# passage from the room's front wall (Y1) out to the face is cut out of the shell (Tools/interior_open.py) and lined.
# The box is grown greedily from a seed just behind the door, 5 cm a side in turn, for each ceiling height from 3.0 m down to 2.4 m;
# the best of area x min(1, (H - 2.25) / 0.45) wins (full credit from 2.7 m). Optional overrides in interior_doors.csv (X0..H) are
# used as they are (checked, not grown).
import bpy, sys, os, math, csv
import numpy as np
from mathutils import Vector, Matrix
from mathutils.bvhtree import BVHTree

HERE = os.path.dirname(os.path.abspath(__file__))
a = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
src = a[0]
only = a[1].split(",") if len(a) > 1 and a[1] else []
T, C = 0.15, 0.04          # wall thickness, margin (m)
CEIL = 0.10                # ceiling slab
STEP = 0.05
DEBUG = bool(os.environ.get("FIT_DEBUG"))
MAXPASS = 1.6   # (longest passage from the door's face to the room's front wall, m)
SIDE_YAW = {"+Y": 0.0, "+X": 90.0, "-Y": 180.0, "-X": -90.0}   # (the turn about Z, degrees, taking that wall to +Y)

def rows():
    out = []
    for r in csv.DictReader(l for l in open(os.path.join(HERE, "interior_doors.csv")) if not l.startswith("#")):
        out.append({k.strip(): (v or "").strip() for k, v in r.items()})
    return out

def load(path, side, scale=1.0):
    """The mesh in the door frame, metres: Unreal's frame (Blender's Y mirrored back), turned so the door faces +Y."""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=path)
    ob = [o for o in bpy.data.objects if o.type == 'MESH'][0]
    bpy.context.view_layer.objects.active = ob; ob.select_set(True)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    m = Matrix.Scale(scale, 4) @ Matrix.Rotation(math.radians(SIDE_YAW[side]), 4, 'Z') @ Matrix.Scale(-1, 4, Vector((0, 1, 0)))   # (Scale: the size it is drawn at, 2026-12-11)
    ob.data.transform(m)
    ob.data.update()
    return ob

class Shell:
    def __init__(s, ob):
        s.ob = ob
        s.V = np.array([v.co[:] for v in ob.data.vertices])
        s.bvh = BVHTree.FromObject(ob, bpy.context.evaluated_depsgraph_get())
        s.lo, s.hi = s.V.min(0), s.V.max(0)
    def clash(s, x0, x1, y0, y1, z0, z1):
        V = s.V
        if ((V[:, 0] > x0) & (V[:, 0] < x1) & (V[:, 1] > y0) & (V[:, 1] < y1) & (V[:, 2] > z0) & (V[:, 2] < z1)).any(): return True
        vs = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0), (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
        fs = [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]
        return len(s.bvh.overlap(BVHTree.FromPolygons(vs, fs))) > 0
    def ray(s, p, d, far=1e3):
        h = s.bvh.ray_cast(Vector(p), Vector(d), far)
        return h[0], h[3]

def measure_door(S, dx, floor=None, w_=1.0):
    """The face: the middle of rays in from the street over the door's height; the threshold: down onto the top step 10 cm out, from
    1.4 m (under any hood or lintel, over any threshold)."""
    def face_at(zs):
        ys = []
        for z in zs:
            h, _ = S.ray((dx, S.hi[1] + 1, z), (0, -1, 0))
            if h: ys.append(h.y)
        return sorted(ys)[len(ys) // 2]
    face = face_at([1.0, 1.2, 1.4, 1.6, 1.8])
    if floor is None:
        fl = []
        for ddx in (-0.25, 0.0, 0.25):
            h, _ = S.ray((dx + ddx, face + 0.10, max(1.4, S.lo[2] + 1.4)), (0, 0, -1))
            if h: fl.append(h.z)
        floor = sorted(fl)[len(fl) // 2] if fl else 0.02   # (no step and no slab under the door: the model's own ground line)
        # (2026-12-11: the Silver town hall's door knobs stand 10 cm proud at 1.2 m and caught the middle rays: a hit more than 60 cm up
        # is checked against rays further out along the door, and the lowest of all wins)
        if floor > min(S.lo[2] + 0.6, 0.6):
            for ddx in (-0.45, -0.35, 0.35, 0.45):
                for oy in (0.10, 0.20):
                    h, _ = S.ray((dx + ddx * w_, face + oy, 1.4), (0, 0, -1))
                    if h: fl.append(h.z)
            floor = min(fl)
    face = face_at([floor + 0.3 + 0.2 * i for i in range(9)])
    if os.environ.get("FIT_PROFILE"):   # (the ground's profile out from the door, to check a threshold by eye: z of the first hit down from 1.4 m)
        print("FIT profile x %.0f face %.0f:" % (dx * 100, face * 100), " ".join("%+d:%s" % (round(d * 100), ("%.0f" % (S.ray((dx, face + d, floor + 1.4), (0, 0, -1))[0].z * 100)) if S.ray((dx, face + d, floor + 1.4), (0, 0, -1))[0] else "-") for d in (-0.3, -0.2, -0.1, -0.05, 0.03, 0.06, 0.1, 0.15, 0.2, 0.3, 0.4, 0.6, 0.8, 1.0, 1.3)))
        print("FIT faces by height:", " ".join("%d:%s" % (round(z * 100), ("%.0f" % (S.ray((dx, S.hi[1] + 1, z), (0, -1, 0))[0].y * 100)) if S.ray((dx, S.hi[1] + 1, z), (0, -1, 0))[0] else "-") for z in [0.1 * i for i in range(1, 32, 2)]))
    return face, floor

def room_clash(S, b, floor):
    x0, x1, y0, y1, H = b
    return S.clash(x0 - T - C, x1 + T + C, y0 - T - C, y1 + T + C, floor + 0.03, floor + H + CEIL + C)

OPEN_FRONT = False   # (the row's Open column, 2026-12-11: a shell whose doorway is already an open hole (the trolls' halls): rays out of
                     # the room's front wall may leave through it)
def room_inside(S, b, floor):
    """Rays out from each wall's outer face (two heights, five spots) and up from the ceiling must meet the shell within reach."""
    x0, x1, y0, y1, H = b
    bad = 0
    for z in (floor + 1.0, floor + H - 0.2):
        for t in (0.1, 0.3, 0.5, 0.7, 0.9):
            xa, ya = x0 + (x1 - x0) * t, y0 + (y1 - y0) * t
            for p, d in (((xa, y0 - T - C, z), (0, -1, 0)), ((x0 - T - C, ya, z), (-1, 0, 0)), ((x1 + T + C, ya, z), (1, 0, 0)), ((xa, y1 + T + C, z), (0, 1, 0))):
                if OPEN_FRONT and d[1] > 0: continue
                h, _ = S.ray(p, d, 20.0)
                if not h: bad += 1
    for tx in (0.15, 0.5, 0.85):
        for ty in (0.15, 0.5, 0.85):
            h, _ = S.ray((x0 + (x1 - x0) * tx, y0 + (y1 - y0) * ty, floor + H + CEIL + C), (0, 0, 1), 20.0)
            if not h: bad += 1
    return bad

def grow_from(S, seed, face, floor):
    b = list(seed)
    lim_front = face - 0.02 - T - C
    moved = True
    while moved:
        moved = False
        for side in (2, 0, 1, 3):   # back, left, right, front
            nb = list(b)
            if side == 0: nb[0] -= STEP
            elif side == 1: nb[1] += STEP
            elif side == 2: nb[2] -= STEP
            else:
                nb[3] += STEP
                if nb[3] > lim_front: continue
            if (nb[1] - nb[0]) > 14 or (nb[3] - nb[2]) > 14: continue
            if not room_clash(S, tuple(nb), floor) and room_inside(S, tuple(nb), floor) == 0: b = nb; moved = True
    return tuple(b)

def grow(S, dx, face, floor, H, w):
    """Seeds 1.0 m wide and 0.2 m deep every 25 cm back from just behind the face (up to MAXPASS + 0.5 m back: the passage from the
    room's front wall to the door is cut and lined, so it is kept short), each grown; the biggest with the door in its front wall wins."""
    best, seen = None, set()
    y = face - T - C - 0.25
    while y > face - MAXPASS - 0.5:
        sd = (dx - 0.5, dx + 0.5, y - 0.2, y, H)
        y -= 0.25
        if room_clash(S, sd, floor) or room_inside(S, sd, floor): continue
        b = grow_from(S, sd, face, floor)
        if b in seen: continue
        seen.add(b)
        ok = b[0] <= dx - w / 2 - 0.07 and b[1] >= dx + w / 2 + 0.07 and face - b[3] <= MAXPASS
        if DEBUG: print("FIT   H %.0f seed y %.0f: grown to x %.0f..%.0f y %.0f..%.0f%s" % (H * 100, sd[3] * 100, b[0] * 100, b[1] * 100, b[2] * 100, b[3] * 100, "" if ok else " (door not in its front wall, or passage too long)"))
        if ok and (not best or (b[1] - b[0]) * (b[3] - b[2]) > (best[1] - best[0]) * (best[3] - best[2])): best = b
    return best

def fit(r):
    side = r.get("Side") or "+Y"
    scale = float(r.get("Scale") or 1)
    global OPEN_FRONT, MAXPASS
    OPEN_FRONT = bool(r.get("Open"))
    MAXPASS = float(r.get("Pass") or 160) / 100   # (the row's Pass column: a porch behind an open doorway may need a longer lined passage)
    S = Shell(load(os.path.join(src, os.path.basename(r["Mesh"]) + ".fbx"), side, scale))
    dx, w, dh = float(r["DoorX"]) / 100, float(r["DoorW"]) / 100, float(r["DoorH"]) / 100
    face, floor = measure_door(S, dx, float(r["Floor"]) / 100 if r.get("Floor") else None, w)
    if r.get("FaceY"): face = float(r["FaceY"]) / 100
    print("FIT %s door face %.0f, floor %.0f" % (r["Model"], face * 100, floor * 100))
    if r.get("X0"):
        b = tuple(float(r[k]) / 100 for k in ("X0", "X1", "Y0", "Y1", "H"))
        best, note = b, "given"
    else:
        best, bs, note = None, -1, ""
        top = float(r.get("MaxH") or 300) / 100   # (MaxH: a hall may try higher ceilings first, 2026-12-11)
        hs = [top - 0.5 * i for i in range(int((top - 3.0) / 0.5 + 0.999))] + [3.0, 2.8, 2.7, 2.6, 2.5, 2.4]
        for H in hs:
            b = grow(S, dx, face, floor, H, w)
            if not b: print("FIT %s H %.0f: no room at the door" % (r["Model"], H * 100)); continue
            ar = (b[1] - b[0]) * (b[3] - b[2]); sc = ar * min(1.0, (H - 2.25) / 0.45) * (1.0 + 0.12 * max(0.0, H - 3.0))   # (a little credit for a hall's height)
            print("FIT %s H %.0f: x %.0f..%.0f y %.0f..%.0f (%.1f m2) score %.2f" % (r["Model"], H * 100, b[0] * 100, b[1] * 100, b[2] * 100, b[3] * 100, ar, sc))
            if sc > bs: best, bs = b, sc
        note = "grown"
    if best and (best[1] - best[0]) * (best[3] - best[2]) < 6.0: print("FIT %s: only %.1f x %.1f m fits, too small" % (r["Model"], best[1] - best[0], best[3] - best[2])); best = None
    if not best: print("FIT %s: NO ROOM FITS" % r["Model"]); return None
    clash = room_clash(S, best, floor); leak = room_inside(S, best, floor)
    dh = min(dh, best[4] - 0.10)
    print("FIT %s (%s): door x %.0f, face %.0f, floor %.0f; room x %.0f..%.0f y %.0f..%.0f h %.0f (%.1f x %.1f m), passage %.0f cm; clash %s, rays out that miss the shell %d"
          % (r["Model"], note, dx * 100, face * 100, floor * 100, best[0] * 100, best[1] * 100, best[2] * 100, best[3] * 100, best[4] * 100, best[1] - best[0], best[3] - best[2], (face - best[3]) * 100, clash, leak))
    return dict(Model=r["Model"], Mesh=r["Mesh"], Side=side, DoorX=round(dx * 100), FaceY=round(face * 100), Floor=round(floor * 100), DoorW=round(w * 100), DoorH=round(dh * 100),
                X0=round(best[0] * 100), X1=round(best[1] * 100), Y0=round(best[2] * 100), Y1=round(best[3] * 100), H=round(best[4] * 100), Clash=int(clash), Leak=leak, Scale="%g" % scale)

if __name__ == "__main__":
    out_path = os.path.join(HERE, "..", "Content", "Data", "InteriorFits.csv")
    old = {}
    if os.path.exists(out_path):
        for r in csv.DictReader(l for l in open(out_path) if not l.startswith("#")): old[r["Model"]] = r
    for r in rows():
        if only and r["Model"] not in only: continue
        f = fit(r)
        if f: old[r["Model"]] = f
        else: old.pop(r["Model"], None)   # (no stale row for a design that no longer fits)
    cols = ["Model", "Mesh", "Side", "DoorX", "FaceY", "Floor", "DoorW", "DoorH", "X0", "X1", "Y0", "Y1", "H", "Clash", "Leak", "Scale"]
    with open(out_path, "w", newline="\n") as fo:
        fo.write("# Walk-in rooms fitted inside building shells (Tools/interior_fit.py; Docs/Interiors/WalkIn.md). cm, in the model's door frame (the door's wall turned to +Y).\n")
        fo.write("# Side: the door's wall in the model frame. DoorX along it, FaceY its outer face, Floor the threshold. X0..Y1: the room's inside, H its height. Clash/Leak: the check (0 = fits). Scale: the scale the building is drawn at; every number here is in drawn cm (empty: 1).\n")
        fo.write(",".join(cols) + "\n")
        for k in sorted(old): fo.write(",".join(str(old[k].get(c, "")) for c in cols) + "\n")
    print("FIT done")
