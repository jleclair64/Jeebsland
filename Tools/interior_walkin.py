# Walk-in rooms for any building (2026-12-09, agent banker; Docs/Interiors/WalkIn.md): the room behind a building's real doorway, any size,
# furnished by a program (a home, a shop with its keeper behind a counter ...) that places each piece in a free slot and keeps it only if the
# room's check passes, so one program furnishes a closet-sized room and a hall alike. Writes Content/Data/Interior_<Id>.csv for AHouseInterior.
# Run: any Python 3 (Blender's: "C:\Program Files\Blender Foundation\Blender 5.2\5.2\python\bin\python.exe" Tools/interior_walkin.py). No build after.
#
# Inputs: Content/Data/InteriorFits.csv (Tools/interior_fit.py: the room box that fits behind the door, the door's size) and the ROOMS list
# below: (room list id, the fit's Model, program, title, options). Ids ending in a letter A..H make a pool: AHouseInterior::SpawnWalkIn picks
# one per building by its id ("WizHomeW_*").
# Frame (the standard one AHouseInterior's door code uses, as Oak Hill's house): the door's middle at X 27, the front wall's room face at
# Y 230 (+Y out of the door), Z from the floor (the planks' top is the list's Z 3). The fit's box is moved there: X - DoorX + 27, Y - Y1 + 230.
# The door (DoorW x DoorH) hangs at Y 230 hinged on its +X post and swings in along that side: nothing stands in its swing or the doorway's path.
import os, sys, math, random, zlib, csv
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import interior_lib as L
from interior_lib import T, TM, D, P, I, BOUNDS, Room, Piece, FLOOR
from interior_rooms import seat, on, keeper, pick, jit, POTIONS, MUG, BOWL, CUP, P3, P4, P5, P6, P7, CLEAVER, KNIFE
from interior_wizard_troll import starrug, float_candles, BALL, SPELLBOOK, OPENBOOK

HERE = os.path.dirname(os.path.abspath(__file__))
MATS = "/Game/Interior/Mats/"
def have(mesh): return mesh in BOUNDS
# (2026-12-11: these two models are shattered in the game, most of their triangles missing (close-ups in Docs/Polish/Rooms.md): left out of
# every walk-in list until the models are remade; take a name out of here once its model is whole)
BROKEN = (I("Scroll"), I("Tapestry"))

def fits():
    out = {}
    for r in csv.DictReader(l for l in open(os.path.join(HERE, "..", "Content", "Data", "InteriorFits.csv")) if not l.startswith("#")):
        if int(r["Clash"]) or int(r["Leak"]): continue
        out[r["Model"]] = {k: (float(v or 1) if k not in ("Model", "Mesh", "Side") else v) for k, v in r.items()}
    return out

class WRoom(Room):
    """A Room in the standard frame with the fit's box and door; check() knows the door's own size and any reserved floor (a lane to a counter)."""
    def __init__(s, plot, title, fit):
        Room.__init__(s, plot, title)
        dx, dy = 27.0 - fit["DoorX"], 230.0 - fit["Y1"]
        s.X0, s.X1, s.Y0, s.Y1, s.H = fit["X0"] + dx, fit["X1"] + dx, fit["Y0"] + dy, 230.0, fit["H"]
        s.W, s.DH = fit["DoorW"], fit["DoorH"]
        s.fit = fit
        s.reserved = []   # (x0, y0, x1, y1): floor kept clear
        # the doorway's path and the door's swing (its leaf lies along the +X post, W deep, when open)
        s.reserved.append((27 - s.W / 2 - 15, 230 - max(s.W, 120) - 35, 27 + s.W / 2 + 25, 231))
    def check(s):
        bad = s.problems = []
        for p in s.pieces:
            n = p.mesh.split("/")[-1]
            if p.kind == "shell": continue
            if p.lo[0] < s.X0 - 0.5 or p.hi[0] > s.X1 + 0.5 or p.lo[1] < s.Y0 - 0.5 or p.hi[1] > s.Y1 + 0.5: bad.append("%s through a wall" % n)
            if p.lo[2] < -0.6 - getattr(p, "sink", 0.0) or p.hi[2] > s.H + 0.5: bad.append("%s through the floor or ceiling" % n)
            if p.kind == "floor" and p.hi[2] - p.lo[2] > 6:
                for (a, b, c, d) in s.reserved:
                    if p.hi[0] > a and p.lo[0] < c and p.hi[1] > b and p.lo[1] < d: bad.append("%s stands in the doorway's path or a lane" % n); break
            if p.kind == "wall" and p.lo[1] > 200 and p.hi[0] > 27 - s.W / 2 - 10 and p.lo[0] < 27 + s.W / 2 + 10: bad.append("%s hangs over the doorway" % n)
            hz = getattr(s, "hearth", None)
            if hz and p.kind in ("wall", "free") and p.lo[0] < s.X0 + 60 and p.hi[1] > hz[0] and p.lo[1] < hz[1]: bad.append("%s hangs over the hearth" % n)
            if p.kind == "on" and p.parent is not None:
                q = p.parent
                if p.cx < q.lo[0] or p.cx > q.hi[0] or p.cy < q.lo[1] or p.cy > q.hi[1]: bad.append("%s is not over %s" % (n, q.mesh.split("/")[-1]))
        fl = [p for p in s.pieces if p.kind == "floor" and (p.hi[2] - p.lo[2]) > 6]
        for i, p in enumerate(fl):
            for q in fl[i + 1:]:
                ox = min(p.hi[0], q.hi[0]) - max(p.lo[0], q.lo[0]); oy = min(p.hi[1], q.hi[1]) - max(p.lo[1], q.lo[1])
                if ox > 2 and oy > 2 and not (getattr(p, "ok", False) and getattr(q, "ok", False)): bad.append("%s and %s overlap" % (p.mesh.split("/")[-1], q.mesh.split("/")[-1]))
        k = getattr(s, "keeper", None)
        if k:
            for p in fl:
                if p.lo[0] < k[0] + 28 and p.hi[0] > k[0] - 28 and p.lo[1] < k[1] + 28 and p.hi[1] > k[1] - 28: bad.append("the keeper's spot is taken by %s" % p.mesh.split("/")[-1])
        return bad
    def write(s, folder):
        out = ["Mesh,X,Y,Z,Yaw,Pitch,Roll,SX,SY,SZ,Solid,Shadow,Light,Radius,Mat",
               "# %s: %s. Written by Tools/interior_walkin.py (edit there and run it again; no build needed). AHouseInterior::SpawnWalkIn, Docs/Interiors/WalkIn.md." % (s.plot, s.title),
               "# The walk-in room inside %s's shell (Content/Data/InteriorFits.csv). Standard frame: door middle X 27, front wall's room face Y 230, +Y out; Z from the floor." % s.fit["Model"],
               "# Room X %g..%g, Y %g..230, %g high; door %g x %g." % (s.X0, s.X1, s.Y0, s.H, s.W, s.DH)]
        for l in s.lines:
            if isinstance(l, Piece) and l.mesh in BROKEN: continue
            out.append(l.row() if isinstance(l, Piece) else l)
        open(os.path.join(folder, "Interior_%s.csv" % s.plot), "w", newline="\n").write("\n".join(out) + "\n")

# ------------------------------------------------------------------------------------------------ the shell: floor, ceiling, walls, beams
def tiles(a, b):
    """Wall pieces (each 200 long at scale 1) covering a..b: (start, x-scale) list."""
    L_ = b - a
    if L_ < 1: return []
    n = max(1, int(math.ceil(L_ / 200.0 - 1e-6)))
    return [(a + i * L_ / n, L_ / n / 200.0) for i in range(n)]

def shell(R, plaster="", wood="", hearth=False, fire=320):
    m = ""
    if plaster or wood:
        pl = ("0=%sMI_Int_Plaster_%s" % (MATS, plaster)) if plaster else "0=/Game/Medieval_Tavern/Materials/Material_Instance/MI_Plaster_Wall_001"
        m = ",,,%s%s" % (pl, ("|1=%sMI_Int_Wood_%s" % (MATS, wood)) if wood else "")
    mf = (",,,0=%sMI_Int_Floor_%s" % (MATS, wood)) if wood else ""
    W, X0, X1, Y0, Y1, H = TM + "Wall_001", R.X0, R.X1, R.Y0, R.Y1, R.H
    sz = H / 300.0
    R.raw("ROOM,%g,%g,0,,,,%g,%g,%g" % (X0, Y0, X1, Y1, H))
    R.note("--- floor, ceiling")
    R.raw(TM + "Floor_002,%g,%g,-7,0,0,0,%.4g,%.4g,1,1,1%s" % (X0, Y1, (X1 - X0) / 1000, (Y1 - Y0) / 1000, mf))
    R.raw(TM + "Floor_002,%g,%g,%g,0,0,180,%.4g,%.4g,1,1,1%s" % (X0, Y0, H + 10, (X1 - X0) / 1000, (Y1 - Y0) / 1000, mf))
    R.note("--- walls: front (the doorway %g wide with its 7 cm jambs; the lintel over it), back, west, east" % (R.W + 14))
    o0, o1 = 27 - R.W / 2 - 7, 27 + R.W / 2 + 7
    for x, sx in tiles(X0, o0) + tiles(o1, X1): R.raw("%s,%g,242.5,0,0,0,0,%.4g,0.5,%.4g,1,1%s" % (W, x, sx, sz, m))
    top = R.DH + 6
    if H - top > 2: R.raw("%s,%g,241.5,%g,0,0,0,%.4g,0.5,%.4g,1,1%s" % (W, o0 - 4, top, (o1 - o0 + 8) / 200, (H - top) / 300, m))
    for x, sx in tiles(X0, X1): R.raw("%s,%g,%g,0,180,0,0,%.4g,0.5,%.4g,1,1%s" % (W, x + sx * 200, Y0 - 12.5, sx, sz, m))
    for y, sx in tiles(Y0, Y1): R.raw("%s,%g,%g,0,90,0,0,%.4g,0.5,%.4g,1,1%s" % (W, X0 - 12.5, y, sx, sz, m))
    for y, sx in tiles(Y0, Y1): R.raw("%s,%g,%g,0,-90,0,0,%.4g,0.5,%.4g,1,1%s" % (W, X1 + 12.5, y + sx * 200, sx, sz, m))
    R.note("--- beams across the ceiling, corner posts")
    nb = max(1, int((X1 - X0) / 220))
    for i in range(nb): R.raw(TM + "Beam_002,%g,%g,%g,90,-90,0,1,1,%.4g,0,0" % (X0 + (X1 - X0) * (i + 0.5) / nb, Y0, H - 12, (Y1 - Y0) / 200))
    for x, y in ((X0 + 10, Y0 + 10), (X1 - 10, Y0 + 10), (X0 + 10, Y1 - 10), (X1 - 10, Y1 - 10)): R.raw(TM + "Beam_001,%g,%g,0,0,0,0,1,1,%.4g,0,0" % (x, y, sz))
    R.solid_posts = [(x, y) for x, y in ((X0 + 10, Y0 + 10), (X1 - 10, Y0 + 10), (X0 + 10, Y1 - 10), (X1 - 10, Y1 - 10))]
    if hearth:
        my = (Y0 + Y1) / 2 - 20
        R.note("--- the hearth on the west wall: stone back, timber jambs and mantle, logs and fire")
        R.raw(D + "WallStone,%g,%g,0,90,0,0,1,0.5,1.05,1,0" % (X0 + 19, my))
        R.raw(TM + "Beam_001,%g,%g,0,0,0,0,3.5,2,0.42,1,0" % (X0 + 70, my - 80))
        R.raw(TM + "Beam_001,%g,%g,0,0,0,0,3.5,2,0.42,1,0" % (X0 + 70, my + 80))
        R.raw(TM + "Beam_002,%g,%g,126,90,-90,0,1.3,1.3,1,0,0" % (X0 + 105, my - 100))
        R.raw(D + "Firewood,%g,%g,0,90,0,0,0.7,0.7,0.7,0,0" % (X0 + 70, my))
        R.raw(D + "TorchBlazingFlame,%g,%g,-22,0,0,0,1,1,1,0,0" % (X0 + 70, my))
        R.light(X0 + 155, my, 85, fire, 800, fire=True)
        R.reserved.append((X0, my - 95, X0 + 150, my + 95))   # (the hearth and the floor in front of it)
        R.hearth = (my - 125, my + 125)   # (nothing hangs on the west wall over it: WRoom.check)

def chandelier(R, x, y, lm=260): return R.put(T + "Lamp_001", x, y, R.H - 8 - 44.2 * 0.45, 0, 0.45, kind="free", light=lm, radius=650)
def hang(R, side, mesh, along, z, turn=0, **k): return R.wall(side, mesh, along, z, gap=0.5, turn=turn, **k)

# ------------------------------------------------------------------------------------------------ slots: try a piece, keep it if the room passes
def attempt(R, fn):
    """Runs fn (which puts pieces); undoes them all if the room's check gets worse. Returns the first piece or None."""
    n0, l0, bad0 = len(R.pieces), len(R.lines), len(R.check())
    try: got = fn()
    except (KeyError, AssertionError): got = None
    if got is None or len(R.check()) > bad0:
        del R.pieces[n0:]; del R.lines[l0:]
        return None
    return got

def walls(R, sides="NWES"):
    """(side, along range) for each wall; the front wall only beside the doorway, away from the door's swing."""
    out = []
    for s_ in sides:
        if s_ == "N": out.append(("N", R.X0 + 40, R.X1 - 40))
        if s_ == "W": out.append(("W", R.Y0 + 40, R.Y1 - 40))
        if s_ == "E": out.append(("E", R.Y0 + 40, R.Y1 - 40))
        if s_ == "S":
            out.append(("S", R.X0 + 40, 27 - R.W / 2 - 60)); out.append(("S", 27 + R.W / 2 + 60, R.X1 - 40))
    return [w for w in out if w[2] > w[1]]

def corner(R, side, mesh, end, **k):
    """Against a wall, pushed into one end of it (end 0: the low X or Y end, 1: the high one)."""
    p = R.wall(side, mesh, 0, **k)
    ax = 0 if side in "NS" else 1
    half = (p.hi[ax] - p.lo[ax]) * 0.5
    R.pieces.remove(p); R.lines.remove(p)
    lo, hi = (R.X0, R.X1) if ax == 0 else (R.Y0, R.Y1)
    return R.wall(side, mesh, (lo + half + 1) if end == 0 else (hi - half - 1), **k)

def against(R, rng, mesh, sides="NWES", tries=14, corners=False, **k):
    """Against one of the walls, at a random spot along it (corners: the walls' ends first)."""
    if corners:
        for side in sides:
            for end in (1, 0) if rng.random() < 0.5 else (0, 1):
                got = attempt(R, lambda: corner(R, side, mesh, end, **k))
                if got: return got
    ws = walls(R, sides)
    for _ in range(tries if ws else 0):
        side, a, b = ws[rng.randrange(len(ws))]
        p = attempt(R, lambda: R.wall(side, mesh, rng.uniform(a, b), **k))
        if p: return p
    return None

def hang_any(R, rng, mesh, z, sides="NWE", tries=10, **k):
    ws = walls(R, sides)
    for _ in range(tries if ws else 0):
        side, a, b = ws[rng.randrange(len(ws))]
        p = attempt(R, lambda: hang(R, side, mesh, rng.uniform(a, b), z, **k))
        if p: return p
    return None

def free(R, rng, fn, tries=16, margin=70):
    """fn(x, y) puts a group somewhere on the open floor."""
    for _ in range(tries):
        x, y = rng.uniform(R.X0 + margin, R.X1 - margin), rng.uniform(R.Y0 + margin, R.Y1 - margin)
        if R.X1 - R.X0 < 2 * margin or R.Y1 - R.Y0 < 2 * margin: return None
        p = attempt(R, lambda: fn(x, y))
        if p: return p
    return None

# ------------------------------------------------------------------------------------------------ the counter and its keeper
def counter(R, rng, items):
    """The counter with the keeper behind it, against the back or a side wall (the one with most room that leaves a lane from the door);
    its length shrinks to fit. A lane 100 wide from the doorway to the counter's front stays clear."""
    best = None
    for side in ("N", "W", "E"):
        for sc in (1.0, 0.85, 0.7):
            L_ = 200 * sc
            if side == "N": a, b = R.X0 + 20 + L_ / 2, R.X1 - 20 - L_ / 2
            else: a, b = R.Y0 + 20 + L_ / 2, R.Y1 - 130 - L_ / 2
            if b < a: continue
            for t in range(6):
                along = a + (b - a) * (t / 5.0) if b > a else a
                n0, l0 = len(R.pieces), len(R.lines)
                k = R.wall(side, TM + "Bar_001", along, gap=68, sc=(sc, 1, 0.92))
                # the keeper between it and the wall, the lane from the door to its front
                if side == "N": kx, ky, kyaw, front = k.cx, R.Y0 + 34, 90, (k.cx, k.hi[1])
                elif side == "W": kx, ky, kyaw, front = R.X0 + 34, k.cy, 0, (k.hi[0], k.cy)
                else: kx, ky, kyaw, front = R.X1 - 34, k.cy, 180, (k.lo[0], k.cy)
                ok = not R.check()
                lane = (min(27, front[0]) - 50, min(230 - 60, front[1]) - (0 if side == "N" else 50), max(27, front[0]) + 50, 231)
                score = sc * 10 + (3 if side == "N" else 0) - abs(along - (a + b) / 2) / 500
                del R.pieces[n0:]; del R.lines[l0:]
                if ok and (not best or score > best[0]): best = (score, side, along, sc, kx, ky, kyaw, lane)
        if best and best[1] == "N": break
    if not best: return None
    _, side, along, sc, kx, ky, kyaw, lane = best
    k = R.wall(side, TM + "Bar_001", along, gap=68, sc=(sc, 1, 0.92))
    if side == "N": R.reserved.append(lane)
    else: R.reserved.append((lane[0], lane[1], lane[2], lane[3]))
    R.reserved.append((kx - 30, ky - 30, kx + 30, ky + 30))
    keeper(R, kx, ky, kyaw)
    along_ax = 0 if side == "N" else 1
    lo, hi = (k.lo[along_ax], k.hi[along_ax])
    out = (0, 1) if side == "N" else ((1, 0) if side == "W" else (-1, 0))
    for i, mm in enumerate(items):
        t = lo + 25 + (hi - lo - 50) * i / max(1, len(items) - 1)
        x = t if along_ax == 0 else (k.hi[0] - 12 if side == "W" else k.lo[0] + 12)
        y = (k.hi[1] - 12) if along_ax == 0 else t
        if have(mm): R.put(mm, x, y, k.top, jit(rng, 40), kind="on").parent = k
    return k

# ------------------------------------------------------------------------------------------------ programs
def common_light(R, rng, lm=240):
    cx, cy = (R.X0 + R.X1) / 2, (R.Y0 + R.Y1) / 2 - 20
    chandelier(R, cx, cy, lm)
    if R.X1 - R.X0 > 450: chandelier(R, R.X0 + (R.X1 - R.X0) * 0.25, cy, lm * 0.7); chandelier(R, R.X0 + (R.X1 - R.X0) * 0.75, cy, lm * 0.7)
    float_candles(R, cx + jit(rng, 60), cy + jit(rng, 40), min(205, R.H - 60))
    attempt(R, lambda: R.wall("S", T + "Lamp_002", 27 - R.W / 2 - 55, 175, gap=0, light=110, radius=300))

def home(R, rng, o):
    small = (R.X1 - R.X0) * (R.Y1 - R.Y0) < 140000
    shell(R, pick(rng, "Midnight", "Plum", "Teal"), hearth=not small or o.get("hearth", True))
    R.note("--- a wizard's home, small: the bed in a back corner, a chair by the fire, tomes and a chest, candles in the air")
    for sc in (0.9, 0.85, 0.8):
        if against(R, rng, I("Bed"), "NE", corners=True, sc=sc): break
    against(R, rng, I("Bookshelf"), "NE", sc=pick(rng, 0.8, 0.9))
    against(R, rng, I("Chest"), "NES", sc=0.8)
    if have(I("Armchair")): free(R, rng, lambda x, y: seat(R, I("Armchair"), x, y, R.X0 + 40, (R.Y0 + R.Y1) / 2 - 20, sc=0.9), margin=60)
    free(R, rng, lambda x, y: starrug(R, x, y, 0.6, pick(rng, 0, 45)), margin=70)
    tb = free(R, rng, lambda x, y: R.put(T + "Table_002", x, y, sc=0.75), margin=80)
    if tb:
        attempt(R, lambda: on(R, tb, I("Candlesticks"), 15, 10, jit(rng, 60), light=120, radius=280))
        attempt(R, lambda: on(R, tb, BALL if rng.random() < 0.5 else I("BookStack"), -15, -10, sc=1.3))
        for a in (rng.uniform(0, 360), ):
            free(R, rng, lambda x, y: seat(R, T + "Chair_002", x, y, tb.cx, tb.cy), tries=10, margin=50)
    for m in (I("RobeStand"), I("Cauldron"), I("PotionCrate"), I("FlowerPot"), D + "Basket"):
        if have(m): against(R, rng, m, "NWES", sc=0.85)
    hang_any(R, rng, I("WallMap") if rng.random() < 0.5 else I("Tapestry"), 120, "NWE")
    common_light(R, rng, 220)

SHOPS = {
    "PotionShop": dict(plaster="Plum", items=POTIONS + (I("Bottle"),), walls=(I("Bookshelf"), I("PotionCrate"), I("AlchemyTable"), D + "Cauldron", I("PotionCrate"), I("RobeStand"), I("FlowerPot")),
                       shelves=((I("Bottles"),), (P + "PotionRed", P + "PotionGreen", P + "PotionPurple")), floor=(I("Cauldron"),), hangs=(I("Tapestry"),)),
    "CrystalShop": dict(plaster="Plum", items=(I("Candlesticks"), I("BookStack"), P + "PotionPurple"), walls=(I("Bookshelf"), I("Chest"), I("RobeStand"), I("FlowerPot"), I("PotionCrate")),
                        shelves=((P + "PotionPurple", I("BookStack")),), floor=("SEER",), hangs=(I("Tapestry"), I("WallMap"))),
    "PetShop": dict(plaster="Teal", items=(D + "PotSmall", MUG, I("BookStack")), walls=(D + "NestingBoxes", D + "HayBale", D + "Basket", D + "ChickenCoop", D + "HayBale", D + "Crate", D + "SackStack", D + "WoodTub"),
                    shelves=(), floor=(D + "HayBaleRound", D + "Basket", D + "CrateOpen"), hangs=(I("Tapestry"),)),
    "Store": dict(plaster="Teal", items=(BOWL, D + "ClayJug", P3, MUG, D + "PotSmall"), walls=(D + "SackStack", D + "WheatSack", T + "Barrel_001", T + "Barrel_003", D + "SpiceSacks", D + "Crate", D + "WheatSack"),
                  shelves=((P5, P6, BOWL, P4), (D + "PotSmall", CUP, P7)), floor=(D + "CabbageCrate", D + "CrateOpen", D + "SackPileOpen"), hangs=()),
}

def shop(R, rng, o):
    S = SHOPS[o["shop"]]
    shell(R, S["plaster"])
    R.note("--- %s: the counter and the keeper behind it, goods along the walls" % o["shop"])
    if not counter(R, rng, S["items"]): R.problems.append("no counter fits"); raise SystemExit("WALKIN %s: no counter fits" % R.plot)
    for items in S["shelves"]:
        for _ in range(8):
            ws = walls(R, "NWE")
            side, a, b = ws[rng.randrange(len(ws))]
            along = rng.uniform(a, b)
            def put_shelf():
                s_ = R.wall(side, T + "Shelf_002", along, 165, gap=0, kind="wall")
                for i, mm in enumerate(items):
                    off = -50 + 100 * i / max(1, len(items) - 1)
                    ax = (off, 0) if side in "NS" else (0, off)
                    if have(mm): R.put(mm, s_.cx + ax[0], s_.cy + ax[1], s_.top - 0.5, jit(rng, 30), kind="free")
                return s_
            if attempt(R, put_shelf): break
    for m in S["walls"]:
        if have(m): against(R, rng, m, "NWES", sc=pick(rng, 0.75, 0.85))
    for m in S["floor"]:
        if m == "SEER":
            def seer(x, y):
                tb = R.put(T + "Table_002", x, y, sc=0.8)
                if have(BALL): on(R, tb, BALL, 0, 0, sc=1.5)
                return tb
            tb = free(R, rng, seer, margin=90)
            if tb:
                starrug(R, tb.cx, tb.cy, 0.9)
                for a in (0, 180):
                    attempt(R, lambda: seat(R, I("Armchair"), tb.cx + 95 * math.cos(math.radians(a)), tb.cy + 95 * math.sin(math.radians(a)), tb.cx, tb.cy, sc=0.85))
        elif have(m): free(R, rng, lambda x, y: R.put(m, x, y, 0, rng.uniform(0, 360), 0.7), margin=60)
    for m in S["hangs"]: hang_any(R, rng, m, 120, "NWE")
    if S.get("plain"): lights_along(R, 250); return   # (a knight's shop: no star rug, no candles in the air)
    free(R, rng, lambda x, y: starrug(R, x, y, 0.6), margin=70)
    common_light(R, rng, 250)

# ------------------------------------------------------------------------------------------------ halls (2026-12-11, agent rooms2: every building gets an inside)
def rugc(R, n, x, y, sx, sy, col, yaw=0): return R.put(T + "Carpet_00%d" % n, x, y, 0.3, yaw, (sx, sy, 1), kind="flat", solid=False, mat="%sMI_Int_Rug%d_%s" % (MATS, n, col))
def aisle_x(R): return min(max(27.0, R.X0 + 150), R.X1 - 150)
def lights_along(R, lm=240, every=420):
    """Chandeliers down the room's long axis, and a lamp by the door."""
    wx, wy = R.X1 - R.X0, R.Y1 - R.Y0
    if wx >= wy:
        n = max(1, int(round(wx / every)))
        for i in range(n): chandelier(R, R.X0 + wx * (i + 0.5) / n, (R.Y0 + R.Y1) / 2, lm)
    else:
        n = max(1, int(round(wy / every)))
        for i in range(n): chandelier(R, (R.X0 + R.X1) / 2, R.Y0 + wy * (i + 0.5) / n, lm)
    attempt(R, lambda: R.wall("S", T + "Lamp_002", 27 - R.W / 2 - 55, 175, gap=0, light=110, radius=300))
    attempt(R, lambda: R.wall("S", T + "Lamp_002", 27 + R.W / 2 + 55, 175, gap=0, light=110, radius=300))
def side_lamps(R, every=300, lm=100):
    for side in "WE":
        n = int((R.Y1 - R.Y0 - 120) / every)
        for i in range(n): attempt(R, lambda: R.wall(side, T + "Lamp_002", R.Y0 + 90 + (R.Y1 - R.Y0 - 180) * (i + 0.5) / n, 185, gap=0, light=lm, radius=320))
def banners(R, rng, sides="WE", names=("BannerLion", "BannerGriffin", "BannerKnot", "BannerSwordShield", "BannerSwords"), n=4, z=None):
    z = (R.H - 200) if z is None else z
    for i in range(n):
        m = D + names[(i + rng.randrange(len(names))) % len(names)]
        if have(m): hang_any(R, rng, m, max(40, z), sides)

def church(R, rng, o):
    shell(R, o.get("plaster", "Cream"), wood=o.get("wood", "Birch"))
    slim = (R.X1 - R.X0) < 520   # (a narrow nave: the aisle down its middle, short pews)
    ax = (R.X0 + R.X1) / 2 if slim else aisle_x(R)
    AH, MG = (52, 22) if slim else (70, 35)
    R.note("--- the aisle's runner from the door to the altar; the altar at the back wall, a tapestry over it, tall candles either side")
    L_ = R.Y1 - R.Y0 - 60
    n = max(1, int(math.ceil(L_ / 480.0)))
    for i in range(n): rugc(R, 3, ax, R.Y0 + 40 + L_ * (i + 0.5) / n, 0.3 if slim else 0.42, L_ / n / 500.0, "Wine")
    R.reserved.append((ax - AH + 6, R.Y0 + 200, ax + AH - 6, 231))
    a = R.wall("N", I("Trestle"), ax, gap=45)
    on(R, a, I("Candelabra"), -55, 0, light=170, radius=380); on(R, a, I("Candelabra"), 55, 0, light=170, radius=380)
    on(R, a, SPELLBOOK if have(SPELLBOOK) else I("BookStack"), 0, 0)
    attempt(R, lambda: hang(R, "N", I("Tapestry"), ax, min(110, R.H - 158)))
    for dx in ((-115, 115) if slim else (-140, 140)):
        attempt(R, lambda: R.put(D + "CandleCageTall", ax + dx, R.Y0 + 75, light=120, radius=320))
        attempt(R, lambda: R.put(I("FlowerPot"), ax + dx * 1.45, R.Y0 + 40))
    R.note("--- the pews: a block either side of the aisle, all facing the altar")
    y = R.Y0 + 290
    while y < 230 - 150:
        for sgn in (-1, 1):
            room = (ax - AH - R.X0 - MG) if sgn < 0 else (R.X1 - MG - ax - AH)
            sc = min(0.8, room / 350.6)
            if sc < 0.26: continue
            def pew():
                p = R.put(T + "Bench_001", ax + sgn * (AH + 175.3 * sc), y, 0, 180, (sc, 0.9, 0.9)); p.ok = True
                return p
            attempt(R, pew)
        y += 115
    R.note("--- banners and lamps on the side walls, a carved bench by the door")
    banners(R, rng, "WE", n=4)
    side_lamps(R)
    for s_ in "S":
        attempt(R, lambda: against(R, rng, D + "BenchCarved", "S", sc=0.8))
    lights_along(R, 230)

def hall(R, rng, o):
    """A council chamber: the long table and its chairs, the chair of office at the back, banners, records."""
    wx, wy = R.X1 - R.X0, R.Y1 - R.Y0
    shell(R, o.get("plaster", "Cream"), wood=o.get("wood", "Oak"), hearth=wx > 700)
    along_x = wx >= wy
    cx, cy = (R.X0 + R.X1) / 2 + (40 if wx > 700 else 0), (R.Y0 + R.Y1) / 2 - 40
    if along_x:   # (the chairs on the door's side stay out of the door's swing; a shallow hall keeps only the swing itself clear)
        cy = max(R.Y0 + 200, min(cy, -112))
        a_, b_, c_, d_ = R.reserved[0]; R.reserved[0] = (a_, max(b_, 230 - R.W - 12), c_, d_)
    long_ = (wx if along_x else wy) - 420
    sc = max(0.5, min(1.1, long_ / 443.0))
    R.note("--- the council table and chairs under the chandeliers, a rug beneath")
    def table():
        rugc(R, 2, cx, cy, (sc * 1.25) if along_x else 0.62, 0.62 if along_x else (sc * 1.25), o.get("rug", "Navy"))
        t = R.put(T + "Table_001", cx, cy, 0, 0 if along_x else 90, (sc, 0.9, 1))
        return t
    t = attempt(R, table)
    if t:
        half = 221 * sc - 40
        k = max(2, int(half * 2 / 95))
        for i in range(k):
            u = -half + 2 * half * (i + 0.5) / k
            for sgn in (-1, 1):
                if along_x: attempt(R, lambda: seat(R, T + "Chair_001", cx + u, cy + sgn * 104, cx + u, cy))
                else: attempt(R, lambda: seat(R, T + "Chair_001", cx + sgn * 108, cy + u, cx, cy + u))
        on(R, t, I("Candelabra"), (-half * 0.5) if along_x else 0, 0 if along_x else (-half * 0.5), light=150, radius=340)
        on(R, t, I("Candelabra"), (half * 0.5) if along_x else 0, 0 if along_x else (half * 0.5), light=150, radius=340)
        on(R, t, I("BookStack"), 10, -12); on(R, t, I("Scroll"), -35 if along_x else 12, 14 if along_x else -40) if have(I("Scroll")) else None
    R.note("--- the chair of office at the table's head, banners on the back wall, shelves of records")
    if t and along_x: attempt(R, lambda: seat(R, T + "Chair_001", t.hi[0] + 55, cy, cx, cy, sc=1.2))
    elif t: attempt(R, lambda: seat(R, T + "Chair_001", cx, t.lo[1] - 55, cx, cy, sc=1.2))
    else: attempt(R, lambda: R.wall("N", D + "BenchCarved", cx, sc=0.9))
    for dx in (-150, 150): attempt(R, lambda: hang(R, "N", D + ("BannerLion" if dx < 0 else "BannerGriffin"), cx + dx, max(40, R.H - 200)))
    for _ in range(3 if wx * wy > 300000 else 2): against(R, rng, I("Bookshelf"), "NE", corners=True)
    against(R, rng, I("Chest"), "NES", sc=0.9); against(R, rng, T + "Chest_001", "NE", sc=0.8)
    hang_any(R, rng, I("WallMap"), 130, "EW"); hang_any(R, rng, I("Tapestry"), min(100, R.H - 158), "EWN")
    R.note("--- benches along the front for the townsfolk, flowers")
    against(R, rng, D + "BenchCarved", "S", sc=0.85); against(R, rng, D + "BenchCarved", "SWE", sc=0.85)
    for _ in range(2): against(R, rng, I("FlowerPot"), "SWE", corners=True)
    banners(R, rng, "WE", n=2)
    lights_along(R, 240)

def library(R, rng, o):
    """The academy's library: shelves round the walls and in rows, reading tables, armchairs, candles in the air."""
    wx, wy = R.X1 - R.X0, R.Y1 - R.Y0
    shell(R, o.get("plaster", "Midnight"), wood=o.get("wood", "Walnut"))
    R.reserved.append((27 - 70, 230 - 330, 27 + 70, 231))   # (a way in past the shelves)
    R.note("--- shelves all round the walls")
    for side, a, b in walls(R, "NWE"):
        n = int((b - a + 60) / 138)
        for i in range(n):
            attempt(R, lambda: R.wall(side, I("Bookshelf"), a - 30 + 69 + (b - a + 60 - 138) * (i / max(1, n - 1) if n > 1 else 0.5), sc=1.0))
    R.note("--- rows of shelves back to back across the far end, reading tables nearer the door")
    rows_y = []
    y = R.Y0 + 230
    while y < R.Y0 + wy * (0.45 if wx > 900 and wy > 600 else 0.62) and wx > 520:
        for x in (R.X0 + 200, R.X1 - 200) if wx < 900 else (R.X0 + 210, (R.X0 + R.X1) / 2, R.X1 - 210):
            def stack():
                p = R.put(I("Bookshelf"), x, y - 32, 0, 180, 1.0); q = R.put(I("Bookshelf"), x, y + 32, 0, 0, 1.0); p.ok = q.ok = True
                return p
            if abs(x - 27) > 150: attempt(R, stack)
        rows_y.append(y); y += 215
    if wx > 900 and wy > 600:
        R.note("--- the long reading table before the stacks, a runner under it")
        ty = min(-110, (rows_y[-1] if rows_y else R.Y0 + 200) + 300)
        def longtable():
            mx = (R.X0 + 27 - 70) / 2 if 27 - R.X0 > R.X1 - 27 else (R.X1 + 27 + 70) / 2   # (in the bigger part beside the way in)
            rugc(R, 3, mx, ty, 0.62, 1.15, "Navy", 90)
            tb = R.put(T + "Table_001", mx, ty, 0, 0, (1.0, 0.85, 1))
            for u in (-150, -50, 50, 150):
                for sgn in (-1, 1): seat(R, T + "Chair_001", mx + u, ty + sgn * 104, mx + u, ty)
            on(R, tb, I("Candelabra"), -110, 0, light=150, radius=340); on(R, tb, I("Candelabra"), 110, 0, light=150, radius=340)
            on(R, tb, OPENBOOK if have(OPENBOOK) else I("BookStack"), 0, -20); on(R, tb, I("BookStack"), -50, 18); on(R, tb, BALL if have(BALL) else I("BookStack"), 55, 10)
            return tb
        attempt(R, longtable)
    def reading(x, y):
        tb = R.put(T + "Table_002", x, y, sc=0.8)
        on(R, tb, I("Candlesticks"), 18, 12, jit(rng, 60), light=120, radius=300)
        on(R, tb, OPENBOOK if have(OPENBOOK) else I("BookStack"), -14, -8, jit(rng, 40)); on(R, tb, I("BookStack"), 20, -22, jit(rng, 90))
        return tb
    for _ in range(3 if wx * wy > 450000 else 2 if wx * wy > 200000 else 1):
        tb = free(R, rng, reading, margin=140, tries=30)
        if tb:
            for a in (0, 180): attempt(R, lambda: seat(R, T + "Chair_002" if have(T + "Chair_002") else T + "Chair_001", tb.cx + 88 * math.cos(math.radians(a)), tb.cy + 88 * math.sin(math.radians(a)), tb.cx, tb.cy))
    R.note("--- a corner to read in: armchairs on a star rug, the crystal ball")
    def nook(x, y):
        starrug(R, x, y, 0.9, pick(rng, 0, 45))
        s1 = seat(R, I("Armchair"), x - 70, y + 10, x, y - 60, sc=0.9); seat(R, I("Armchair"), x + 70, y + 10, x, y - 60, sc=0.9)
        return s1
    if have(I("Armchair")): free(R, rng, nook, margin=150, tries=30)
    against(R, rng, I("RobeStand"), "SWE", corners=True) if have(I("RobeStand")) else None
    against(R, rng, I("Chest"), "SWE", sc=0.85)
    hang_any(R, rng, I("WallMap"), 130, "S")
    cx, cy = (R.X0 + R.X1) / 2, (R.Y0 + R.Y1) / 2
    for (fx, fy) in ((0.25, 0.3), (0.75, 0.3), (0.5, 0.7), (0.2, 0.75), (0.8, 0.75)):
        float_candles(R, R.X0 + wx * fx, R.Y0 + wy * fy, min(215, R.H - 60))
    lights_along(R, 230)

def tavern(R, rng, o):
    wx, wy = R.X1 - R.X0, R.Y1 - R.Y0
    shell(R, o.get("plaster", "Peach"), wood=o.get("wood", "Honey"), hearth=wx > 450)
    R.note("--- the bar and the keeper behind it, casks along the wall")
    counter(R, rng, (MUG, I("Tankard"), I("Bottle"), I("Tankard"), MUG))
    for m in (T + "Barrel_001", T + "Barrel_003", T + "Barrel_001"): against(R, rng, m, "NE", corners=True, sc=pick(rng, 0.75, 0.85))
    for _ in range(2):
        ws = walls(R, "NWE")
        if not ws: break
        def put_shelf():
            side, a, b = ws[rng.randrange(len(ws))]
            s_ = R.wall(side, T + "Shelf_002", rng.uniform(a, b), 165, gap=0, kind="wall")
            R.put(I("Bottles"), s_.cx, s_.cy, s_.top - 0.5, 0 if side == "N" else 90, kind="free")
            return s_
        for _t in range(8):
            if attempt(R, put_shelf): break
    R.note("--- round tables with stools and tankards")
    def tab(x, y):
        tb = R.put(T + "Table_002", x, y, sc=0.8)
        on(R, tb, I("Tankard"), 20, 14, jit(rng, 90)); on(R, tb, I("Tankard"), -22, -10, jit(rng, 90)); on(R, tb, I("Candlesticks"), 0, 0, jit(rng, 60), light=110, radius=280)
        a0 = rng.uniform(0, 90)
        for a in (a0, a0 + 120, a0 + 240):   # (the stools with it: a table goes only where all three fit)
            R.put(I("Barstool"), x + 98 * math.cos(math.radians(a)), y + 98 * math.sin(math.radians(a)), 0, 0, 0.72)
        return tb
    for _ in range(4 if wx * wy > 400000 else 3 if wx * wy > 250000 else 2):
        free(R, rng, tab, margin=135, tries=60)
    R.note("--- a settle by the fire, sacks and a crate, a tapestry")
    against(R, rng, D + "BenchCarved", "SWE", sc=0.85)
    against(R, rng, D + "Crate", "SE", sc=0.7); against(R, rng, D + "FirewoodRack", "SW", sc=0.6) if have(D + "FirewoodRack") else None
    hang_any(R, rng, I("Tapestry"), min(110, R.H - 158), "EN")
    banners(R, rng, "WE", n=1)
    lights_along(R, 250)

def bank(R, rng, o):
    shell(R, o.get("plaster", "Slate"), wood=o.get("wood", "Walnut"))
    R.note("--- the counter and the banker behind it, strongboxes and ledgers")
    if not counter(R, rng, (I("BookStack"), I("Candlesticks"), I("Scroll") if have(I("Scroll")) else I("BookStack"))): raise SystemExit("WALKIN %s: no counter fits" % R.plot)
    for m, sc in ((T + "Chest_001", 0.85), (I("Chest"), 0.9), (T + "Chest_001", 0.8), (I("Bookshelf"), 0.9), (I("Chest"), 0.85), (T + "Box_001", 0.6)):
        if have(m): against(R, rng, m, "NWE", corners=True, sc=sc)
    against(R, rng, D + "BenchCarved", "SWE", sc=0.8)
    against(R, rng, I("FlowerPot"), "SWE", corners=True)
    hang_any(R, rng, I("WallMap"), 130, "WE"); banners(R, rng, "WEN", n=2)
    free(R, rng, lambda x, y: rugc(R, 1, x, y, 0.6, 0.6, o.get("rug", "Navy")), margin=110)
    lights_along(R, 240)

SHOPS["BroomShop"] = dict(plaster="Teal", items=(I("BookStack"), I("Candlesticks"), P + "PotionGreen"), walls=(D + "Crate", I("Chest"), D + "Basket", I("RobeStand"), D + "SackStack", I("FlowerPot"), D + "Crate"),
                          shelves=((I("Bottles"),),), floor=(D + "CrateOpen",), hangs=(I("Tapestry"), I("WallMap")), lean=P + "Broom")
def cottage(R, rng, o):
    """A knight's corner house: the bed in a back corner, a table by the fire, chests and a shelf."""
    small = (R.X1 - R.X0) * (R.Y1 - R.Y0) < 140000
    shell(R, pick(rng, "Cream", "Straw", "Sage", "Peach", "Rose"), wood=pick(rng, "Oak", "Honey", "Birch", "Cherry"), hearth=not small)
    R.note("--- a townsman's home: the bed in a back corner, the table and chairs, a chest, a shelf of books")
    for sc in (0.95, 0.9, 0.8):
        if against(R, rng, I("Bed"), "NE", corners=True, sc=sc): break
    against(R, rng, T + "Closet_001", "NE", sc=0.7); against(R, rng, I("Bookshelf"), "NES", sc=pick(rng, 0.85, 0.95))
    against(R, rng, I("Chest"), "NES", sc=0.85); against(R, rng, T + "Chest_001", "NE", sc=0.75)
    def table(x, y):
        rugc(R, 1, x, y, 0.75, 0.75, pick(rng, "Wine", "Forest", "Navy", "Ochre", "Teal"))
        tb = R.put(T + "Table_002", x, y, sc=0.85)
        on(R, tb, I("Candlesticks"), 12, 8, jit(rng, 60), light=120, radius=300); on(R, tb, BOWL, -20, -12); on(R, tb, MUG, 22, -18, jit(rng, 90))
        a0 = pick(rng, 0, 90)
        for a in (a0, a0 + 180): seat(R, T + "Chair_001", x + 100 * math.cos(math.radians(a)), y + 100 * math.sin(math.radians(a)), x, y)
        return tb
    free(R, rng, table, margin=150, tries=40)
    if not small: attempt(R, lambda: seat(R, T + "Chair_001", R.X0 + 175, (R.Y0 + R.Y1) / 2 + 60, R.X0 + 40, (R.Y0 + R.Y1) / 2 - 20))
    for m in (T + "Barrel_003", D + "Basket", I("FlowerPot"), D + "SackStack", D + "Crate"):
        if have(m): against(R, rng, m, "NWES", sc=pick(rng, 0.6, 0.75))
    hang_any(R, rng, I("Tapestry") if rng.random() < 0.5 else I("WallMap"), min(110, R.H - 158), "NWE")
    banners(R, rng, "NE", n=1)
    lights_along(R, 230)

def forge(R, rng, o):
    """A smithy's shop room: the counter and the smith, arms on the walls, the bench and the quench barrel."""
    shell(R, o.get("plaster", "Grey"), wood=o.get("wood", "Cherry"), hearth=(R.X1 - R.X0) > 420, fire=420)
    R.note("--- the counter and the smith behind it; arms hung on the walls")
    if not counter(R, rng, (P + "Sword", P + "Axe", P + "Club")): raise SystemExit("WALKIN %s: no counter fits" % R.plot)
    for m, z, tn, sc in ((P + "ShieldKite", 140, 90, 1.3), (P + "Sword", 120, 90, 1.0), (P + "Axe", 140, 0, 1.3), (P + "ShieldRound", 150, 0, 1.3), (P + "Pickaxe", 140, 90, 1.2), (P + "ShieldTower", 140, 0, 1.3), (P + "Longbow", 135, 0, 1.0)):
        if have(m): hang_any(R, rng, m, z, "NWE", turn=tn, sc=sc)
    R.note("--- the block he works on, the quench barrel, charcoal and logs, a bench of tools")
    def block(x, y):
        bb = R.put(D + "ButcherBlock", x, y, 0, 90 + jit(rng, 10), 0.85); on(R, bb, CLEAVER, 0, 0, 30); on(R, bb, KNIFE, 10, 15, -40)
        return bb
    free(R, rng, block, margin=110, tries=30)
    for m, sc in ((T + "Barrel_003", 1.0), (D + "LogStackSmall", 0.7), (T + "Chest_001", 0.8), (D + "Crate", 0.8), (T + "Barrel_001", 0.7), (D + "FirewoodRack", 0.7), (T + "Box_001", 0.7)):
        if have(m): against(R, rng, m, "NWES", corners=True, sc=sc)
    lights_along(R, 240)

SHOPS["OHPotionShop"] = dict(plaster="Sage", items=POTIONS + (I("Bottle"),), walls=(I("Bookshelf"), I("PotionCrate"), I("AlchemyTable"), D + "Cauldron", I("PotionCrate"), I("FlowerPot"), T + "Barrel_003"),
                             shelves=((I("Bottles"),), (P + "PotionRed", P + "PotionGreen", P + "PotionPurple")), floor=(I("Cauldron"),), hangs=(I("Tapestry"),), plain=True)

# ------------------------------------------------------------------------------------------------ the trolls' rooms (2026-12-11): big, rough, firelit
KT = 1.3   # (a troll's furniture against a knight's)
PLATE_ = T + "Props_011"
def tput(R, mesh, x, y, z=0.0, yaw=0.0, sc=1.0, **k):
    s3 = sc if isinstance(sc, tuple) else (sc, sc, sc)
    p = R.put(mesh, x, y, z, yaw, tuple(v * KT for v in s3), **k)
    if z < 0: p.sink = -z + 0.5
    return p
def twall(R, side, mesh, along, z=0.0, gap=1.0, turn=0.0, sc=1.0, **k):
    s3 = sc if isinstance(sc, tuple) else (sc, sc, sc)
    return R.wall(side, mesh, along, z, gap, turn, sc=tuple(v * KT for v in s3), **k)
def tagainst(R, rng, mesh, sides="NWES", sc=1.0, **k):
    s3 = sc if isinstance(sc, tuple) else (sc, sc, sc)
    return against(R, rng, mesh, sides, sc=tuple(v * KT for v in s3), **k)
def troll_shell(R, o):
    shell(R, o.get("plaster", "Stone"), wood=o.get("wood", "Walnut"))
    R.reserved[0] = (27 - R.W / 2 - 25, 230 - max(R.W, 150) - 60, 27 + R.W / 2 + 35, 231)   # (a troll's own way in)
def troll_fire(R, rng, fire=520):
    """The great hearth against the back or a side wall, lit; returns it."""
    for side in ("W", "E", "N"):
        lo, hi = (R.Y0, R.Y1) if side in "WE" else (R.X0, R.X1)
        for t in (0.5, 0.35, 0.65, 0.25):
            def put():
                h = twall(R, side, I("BigHearth"), lo + (hi - lo) * t - (20 if side in "WE" else 0))
                return h
            h = attempt(R, put)
            if h:
                if side == "W": fx, fy, lx, ly = h.hi[0] - 0.40 * (h.hi[0] - h.lo[0]), h.cy, h.hi[0] + 60, h.cy
                elif side == "E": fx, fy, lx, ly = h.lo[0] + 0.40 * (h.hi[0] - h.lo[0]), h.cy, h.lo[0] - 60, h.cy
                else: fx, fy, lx, ly = h.cx, h.hi[1] - 0.40 * (h.hi[1] - h.lo[1]), h.cx, h.hi[1] + 60
                R.raw(D + "TorchBlazingFlame,%g,%g,%g,0,0,0,1.5,1.5,1.2,0,0" % (fx, fy, 22 * KT - 63))
                R.light(lx, ly, 85 * KT, fire, 1000, fire=True)
                R.reserved.append((h.hi[0], h.lo[1], h.hi[0] + 110, h.hi[1]) if side == "W" else (h.lo[0] - 110, h.lo[1], h.lo[0], h.hi[1]) if side == "E" else (h.lo[0], h.hi[1], h.hi[0], h.hi[1] + 110))   # (the floor before the fire)
                return h
    return None
def torches(R, rng, n=4, lm=170):
    got = 0
    for _ in range(n * 6):
        if got >= n: break
        ws = walls(R, "NWES")
        side, a, b = ws[rng.randrange(len(ws))]
        if attempt(R, lambda: R.wall(side, D + "TorchWall", rng.uniform(a, b), min(165, R.H - 110), gap=0, sc=KT, light=lm, radius=520)): got += 1
def stumps(R, rng, stools=4, big=1.2, tries=60):
    """A stump table with a stool at each end along the room, to one side of the way from the door to the back (the middle stays clear)."""
    for b in (big, 0.9, 0.7):
        half = 66 * b * KT + 8
        zones = [z for z in ((R.X0 + half + 75, 27 - 72 - half), (27 + 72 + half, R.X1 - half - 75)) if z[1] > z[0]]
        if not zones or R.Y0 + 260 > 230 - 260: continue
        for _ in range(tries):
            a, c = zones[rng.randrange(len(zones))]
            x, y = rng.uniform(a, c), rng.uniform(R.Y0 + 260, 230 - 260)
            t = attempt(R, lambda: stump_table(R, rng, x, y, 2, b, 90))
            if t: return t
    return None
def stump_table(R, rng, x, y, stools=4, big=1.3, a0=None):
    t = tput(R, D + "Stump", x, y, -4, rng.uniform(0, 360), (big, big, 1.5))
    a0 = rng.uniform(0, 90) if a0 is None else a0
    for i in range(stools):
        a = a0 + 360.0 * i / stools
        s_ = tput(R, D + "Stump", x + (95 + 60 * big) * math.cos(math.radians(a)), y + (95 + 60 * big) * math.sin(math.radians(a)), -4, a * 3, (0.42, 0.42, 0.62))
    on(R, t, I("Tankard"), 30, 20, 40, sc=KT); on(R, t, PLATE_, -35, -15, sc=KT); on(R, t, D + "ClayJug", 10, 38, 0, sc=0.9 * KT)
    return t
def troll_counter(R, rng, items):
    """A troll's counter (taller, a wider gap behind for the keeper), against the back or a side wall; the keeper's spot; a lane from the door."""
    for side in ("N", "E", "W"):
        for sc in (1.3, 1.1, 0.9):
            L_ = 200 * sc
            lo, hi = (R.X0 + 30 + L_ / 2, R.X1 - 30 - L_ / 2) if side == "N" else (R.Y0 + 30 + L_ / 2, R.Y1 - 190 - L_ / 2)
            if hi < lo: continue
            for t in (0.5, 0.3, 0.7, 0.15, 0.85):
                along = lo + (hi - lo) * t
                n0, l0 = len(R.pieces), len(R.lines)
                k = R.wall(side, TM + "Bar_001", along, gap=105, sc=(sc, 1.2, 0.92 * KT))
                if side == "N": kx, ky, kyaw, front = k.cx, R.Y0 + 52, 90, (k.cx, k.hi[1])
                elif side == "W": kx, ky, kyaw, front = R.X0 + 52, k.cy, 0, (k.hi[0], k.cy)
                else: kx, ky, kyaw, front = R.X1 - 52, k.cy, 180, (k.lo[0], k.cy)
                if R.check(): del R.pieces[n0:]; del R.lines[l0:]; continue
                R.reserved.append((min(27, front[0]) - 65, min(230 - 60, front[1]) - (0 if side == "N" else 65), max(27, front[0]) + 65, 231))
                R.reserved.append((kx - 50, ky - 50, kx + 50, ky + 50))
                keeper(R, kx, ky, kyaw)
                ax = 0 if side == "N" else 1
                for i, mm in enumerate(items):
                    u = k.lo[ax] + 30 + (k.hi[ax] - k.lo[ax] - 60) * i / max(1, len(items) - 1)
                    x = u if ax == 0 else (k.hi[0] - 16 if side == "W" else k.lo[0] + 16)
                    y = (k.hi[1] - 16) if ax == 0 else u
                    if have(mm): R.put(mm, x, y, k.top, jit(rng, 40), KT if "Props" not in mm else 1.0, kind="on").parent = k
                return k
    return None

def troll_hall(R, rng, o):
    """The chieftain's great hall: the fire, long boards and benches, the high seat on furs at the far end, racks of bones and trophies."""
    troll_shell(R, o)
    wx, wy = R.X1 - R.X0, R.Y1 - R.Y0
    R.note("--- the great hearth; the high seat on a hide at the far end between banner poles")
    troll_fire(R, rng, 600)
    ax = aisle_x(R)
    def seat_of_power():
        rugc(R, 1, ax, R.Y0 + 150, 1.0, 0.8, "WineDk")
        b = twall(R, "N", D + "BenchCarved", ax, sc=1.0)
        return b
    attempt(R, seat_of_power)
    for dx in (-190, 190): attempt(R, lambda: R.wall("N", D + "BannerPostTattered", ax + dx, sc=min(1.25, (R.H - 15) / 312.0)))
    R.note("--- the long boards down the hall, benches either side")
    y = R.Y0 + 430
    if y >= 230 - 330: y = min(R.Y0 + 300, 230 - 335)   # (a shallow hall: one row of boards across it)
    while y < 230 - 330:
        for sgn in (-1, 1):
            room = (ax - 130 - R.X0 - 60) if sgn < 0 else (R.X1 - 60 - ax - 130)
            sc = min(1.0, room / (443.0 * KT))
            if sc < 0.4: continue
            def board():
                cx = ax + sgn * (130 + 221.6 * KT * sc)
                tb = tput(R, T + "Table_001", cx, y, 0, 0, (sc, 0.8, 0.95))
                for s2 in (-1, 1): tput(R, T + "Bench_001", cx, y + s2 * 118, 0, 0, (sc * 1.2, 0.9, 0.9))
                on(R, tb, I("Tankard"), -60, 10, 30, sc=KT); on(R, tb, I("Tankard"), 50, -14, 200, sc=KT); on(R, tb, PLATE_, 0, 12); on(R, tb, D + "ClayJug", 110 * sc, 0, 0, sc=KT)
                return tb
            attempt(R, board)
        y += 330
    R.note("--- racks of bones, shelves, casks and hides along the walls; torches")
    for m, sc in ((I("BoneRack"), 1.0), (I("CrudeShelf"), 1.0), (T + "Barrel_001", 0.8), (I("BoneRack"), 1.0), (D + "Barrel", 0.8), (I("CrudeShelf"), 1.0), (D + "LogStackSmall", 0.9), (D + "SackStack", 0.55)):
        if have(m): tagainst(R, rng, m, "WEN" if "Rack" in m or "Shelf" in m else "WES", sc=sc)
    torches(R, rng, max(4, int(wx * wy / 160000)))

def troll_home(R, rng, o):
    troll_shell(R, o)
    R.note("--- a troll's hut: the hearth, fur beds, a stump for a table, bones and crude shelves")
    troll_fire(R, rng, 520)
    for _ in range(pick(rng, 1, 2, 2)): tagainst(R, rng, I("FurBed"), "NE", corners=True)
    for m, sc in ((I("BoneRack"), 0.8), (I("CrudeShelf"), 0.8), (T + "Barrel_003", 0.9), (D + "LogStackSmall", 0.7), (D + "Crate", 0.6), (D + "SackStack", 0.4), (D + "WoodTub", 0.7), (D + "BarrelSmall", 0.8), (D + "Basket", 1.0), (D + "PotWide", 1.2)):
        if have(m): tagainst(R, rng, m, "NWES", sc=sc)
    stumps(R, rng, 3, 1.2)
    torches(R, rng, 3, 160)

TROLL_SHOPS = {
    "Vault": dict(tables=1, items=(T + "Box_002", I("Candlesticks"), T + "Box_002"), walls=((T + "Chest_001", 1.0), (I("Chest"), 1.1), (T + "Chest_001", 0.9), (T + "Box_001", 0.8), (I("Chest"), 1.0), (I("BoneRack"), 1.0), (T + "Chest_001", 1.0), (D + "Barrel", 0.8))),
    "Store": dict(items=(D + "ClayJug", PLATE_, D + "PotSmall", I("Tankard")), walls=((D + "SackStack", 0.6), (I("CrudeShelf"), 1.0), (T + "Barrel_001", 0.8), (D + "Crate", 0.9), (I("CrudeShelf"), 1.0), (D + "WheatSack", 0.9), (D + "CrateOpen", 0.8), (D + "Barrel", 0.8), (D + "SackPileOpen", 0.7))),
    "BoneCarver": dict(items=(P + "TrollClub", P + "Club", P + "Axe"), walls=((I("BoneRack"), 1.0), (I("BoneRack"), 1.0), (I("CrudeShelf"), 1.0), (D + "ChoppingBlock", 0.8), (D + "Crate", 0.9), (D + "LogStackSmall", 0.9), (T + "Barrel_003", 1.0)), hangs=(P + "ShieldRound", P + "TrollClub", P + "Axe")),
    "Tanner": dict(items=(P + "ShieldRound", D + "RopeHank", D + "RopeCoil"), walls=((I("CrudeShelf"), 1.0), (D + "WoodTub", 1.0), (D + "Barrel", 0.8), (I("FurBed"), 0.8), (D + "Crate", 0.9), (D + "WoodTub", 0.9), (I("BoneRack"), 1.0), (D + "SackStack", 0.55)), hangs=(P + "ShieldRound", P + "ShieldRound")),
    "Smithy": dict(items=(P + "TrollClub", P + "Axe", P + "Sword"), walls=((D + "LogStackSmall", 0.9), (T + "Barrel_003", 1.1), (D + "ChoppingBlock", 0.8), (I("BoneRack"), 1.0), (D + "Crate", 0.9), (T + "Barrel_001", 0.8), (D + "FirewoodRack", 0.8)), hangs=(P + "ShieldRound", P + "Axe", P + "TrollClub", P + "ShieldTower"), fire=True),
    "GrogHall": dict(items=(I("Tankard"), D + "ClayJug", I("Tankard"), D + "ClayPitcher", I("Tankard")), walls=((T + "Barrel_003", 1.0), (T + "Barrel_003", 0.9), (D + "BarrelSmall", 0.9), (T + "Barrel_003", 1.0), (I("CrudeShelf"), 0.8), (D + "BarrelSmall", 0.8), (T + "Barrel_003", 0.9), (D + "Crate", 0.7), (D + "BarrelSmall", 0.9)), fire=True, tables=3),
}
def troll_shop(R, rng, o):
    S = TROLL_SHOPS[o["shop"]]
    troll_shell(R, o)
    R.note("--- %s: the counter with the keeper behind it, the goods along the walls" % o["shop"])
    if not troll_counter(R, rng, S["items"]): raise SystemExit("WALKIN %s: no counter fits" % R.plot)
    if S.get("fire"): troll_fire(R, rng, 560)
    for m, sc in S["walls"]:
        if have(m): tagainst(R, rng, m, "NWES", corners=rng.random() < 0.5, sc=sc)
    for m in S.get("hangs", ()):
        if have(m): hang_any(R, rng, m, 150, "NWE", sc=1.4 * KT if "Shield" in m else KT, turn=0 if "Shield" in m else 90)
    for _ in range(S.get("tables", 1 if (R.X1 - R.X0) * (R.Y1 - R.Y0) > 300000 else 0)):
        stumps(R, rng, 4 if S.get("tables") else 2, 1.2)
    torches(R, rng, max(3, int((R.X1 - R.X0) * (R.Y1 - R.Y0) / 150000)))

def troll_den(R, rng, o):
    """A cave dwelling or the tower's guard room: bare, a fire, furs, a few stores."""
    troll_shell(R, o)
    R.note("--- %s" % o.get("what", "a bare den: furs by the fire, stores, bones"))
    if (R.X1 - R.X0) > 420 and (R.Y1 - R.Y0) > 380: troll_fire(R, rng, 480)
    tagainst(R, rng, I("FurBed"), "NE", corners=True)
    for m, sc in ((I("BoneRack"), 1.0), (T + "Barrel_003", 1.0), (D + "Crate", 0.9), (I("CrudeShelf"), 1.0), (D + "LogStackSmall", 0.8), (D + "SackStack", 0.55)):
        if have(m): tagainst(R, rng, m, "NWES", sc=sc)
    for m in o.get("hangs", ()):
        if have(m): hang_any(R, rng, m, 150, "NWE", sc=1.4 * KT if "Shield" in m else KT, turn=0 if "Shield" in m else 90)
    stumps(R, rng, 2, 1.1)
    torches(R, rng, 2, 170)

PROGRAMS = {"home": home, "shop": shop, "church": church, "hall": hall, "library": library, "tavern": tavern, "bank": bank, "cottage": cottage, "forge": forge,
            "troll_hall": troll_hall, "troll_home": troll_home, "troll_shop": troll_shop, "troll_den": troll_den}
# (room list id, the fit's Model, program, title, options)
ROOMS = [("WizHomeW_%s" % c, "SilverHome", "home", "a wizard's home behind its real door", {}) for c in "ABCD"] + [
    ("OHCornerW_%s" % c, "OakHillCornerHouse", "cottage", "an Oak Hill corner house behind its real door", {}) for c in "ABCD"] + [
    ("TrollHutW_%s" % c, "TrollHut", "troll_home", "a troll's hut behind its real door", {}) for c in "ABCD"] + [
    ("SP_W_PotionShop", "SilverPotionShop", "shop", "Hesper Nightshade's apothecary, walk-in", {"shop": "PotionShop"}),
    ("SP_W_CrystalShop", "SilverCrystalShop", "shop", "Madame Orla Vey's crystal shop, walk-in", {"shop": "CrystalShop"}),
    ("SP_W_PetShop", "SilverPetShop", "shop", "Pip Tumblewick's pet shop, walk-in", {"shop": "PetShop"}),
    ("SP_W_Store", "SilverStore", "shop", "Mirabel Thistle's grocery, walk-in", {"shop": "Store"}),
    # (2026-12-11, agent rooms2: the buildings that had no inside at all)
    ("SP_W_Bank", "SilverBank", "bank", "Silver Point's bank: the counter, strongboxes and ledgers", {"plaster": "Slate", "rug": "Navy"}),
    ("SP_W_Tavern", "SilverTavern", "tavern", "Silver Point's tavern: the bar, casks, round tables by the fire", {"plaster": "Peach"}),
    ("SP_W_TownHall", "SilverTownHall", "hall", "Silver Point's town hall: the council chamber", {"plaster": "Sky", "wood": "Walnut", "rug": "Navy"}),
    ("OH_W_Church", "OakHillChurch", "church", "Oak Hill's church: the aisle, pews, the altar under its tapestry", {}),
    ("OH_W_TownHall", "OakHillTownHall", "hall", "Oak Hill's town hall: the council chamber", {"plaster": "Cream", "wood": "Oak", "rug": "Wine"}),
    ("OH_W_Bank", "OakHillBank", "bank", "Oak Hill's bank: the counter, strongboxes and ledgers", {"plaster": "Cream", "wood": "Walnut", "rug": "Forest"}),
    ("OH_W_Smithy", "OakHillSmith", "forge", "Oak Hill's smithy: the shop room behind the forge", {}),
    ("OH_W_PotionShop", "OakHillPotionShop", "shop", "Oak Hill's potion shop, walk-in", {"shop": "OHPotionShop"}),
    ("SC_W_GreatHall", "TrollHall", "troll_hall", "the chieftain's Great Hall", {}),
    ("SC_W_Bank", "TrollVault", "troll_shop", "the Vault: the trolls' bank", {"shop": "Vault"}),
    ("SC_W_Store", "TrollTradingPost", "troll_shop", "the Trading post", {"shop": "Store"}),
    ("SC_W_GrogHall", "TrollGrogHall", "troll_shop", "the Grog hall: casks, the bar, stumps to sit at", {"shop": "GrogHall"}),
    ("SC_W_Smithy", "TrollWarForge", "troll_shop", "the War-forge's store room behind the forge", {"shop": "Smithy"}),
    ("SP_W_Academy", "SilverAcademy", "library", "the Academy's library: shelves to the rafters, reading tables, candles in the air", {}),
]

def build(only=()):
    F = fits()
    out = []
    for rid, model, prog, title, o in ROOMS:
        if only and rid not in only: continue
        if model not in F: print("WALKIN %s: no fit for %s (Tools/interior_fit.py)" % (rid, model)); continue
        R = WRoom(rid, title, F[model])
        PROGRAMS[prog](R, random.Random(zlib.crc32(rid.encode())), o)
        R.last_problems = R.check()
        out.append(R)
    return out

if __name__ == "__main__":
    folder = os.path.join(HERE, "..", "Content", "Data")
    if "--out" in sys.argv: folder = sys.argv[sys.argv.index("--out") + 1]
    bad = 0
    for R in build([a for a in sys.argv[1:] if not a.startswith("--") and a != folder]):
        for p in R.last_problems: print("WALKIN %s: %s" % (R.plot, p))
        bad += len(R.last_problems)
        R.write(folder)
        print("WALKIN %s: room %.0f x %.0f x %.0f, %d pieces, keeper %s" % (R.plot, R.X1 - R.X0, R.Y1 - R.Y0, R.H, len(R.pieces), getattr(R, "keeper", None)))
    print("WALKIN %s" % ("FAILED: %d problems" % bad if bad else "ok"))
    sys.exit(1 if bad else 0)
