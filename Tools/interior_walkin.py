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
from interior_wizard_troll import starrug, float_candles, BALL, SPELLBOOK

HERE = os.path.dirname(os.path.abspath(__file__))
MATS = "/Game/Interior/Mats/"
def have(mesh): return mesh in BOUNDS

def fits():
    out = {}
    for r in csv.DictReader(l for l in open(os.path.join(HERE, "..", "Content", "Data", "InteriorFits.csv")) if not l.startswith("#")):
        if int(r["Clash"]) or int(r["Leak"]): continue
        out[r["Model"]] = {k: (float(v) if k not in ("Model", "Mesh", "Side") else v) for k, v in r.items()}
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
            if p.lo[2] < -0.6 or p.hi[2] > s.H + 0.5: bad.append("%s through the floor or ceiling" % n)
            if p.kind == "floor" and p.hi[2] - p.lo[2] > 6:
                for (a, b, c, d) in s.reserved:
                    if p.hi[0] > a and p.lo[0] < c and p.hi[1] > b and p.lo[1] < d: bad.append("%s stands in the doorway's path or a lane" % n); break
            if p.kind == "wall" and p.lo[1] > 200 and p.hi[0] > 27 - s.W / 2 - 10 and p.lo[0] < 27 + s.W / 2 + 10: bad.append("%s hangs over the doorway" % n)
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
        for l in s.lines: out.append(l.row() if isinstance(l, Piece) else l)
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
    free(R, rng, lambda x, y: starrug(R, x, y, 0.6), margin=70)
    common_light(R, rng, 250)

PROGRAMS = {"home": home, "shop": shop}
# (room list id, the fit's Model, program, title, options)
ROOMS = [("WizHomeW_%s" % c, "SilverHome", "home", "a wizard's home behind its real door", {}) for c in "ABCD"] + [
    ("SP_W_PotionShop", "SilverPotionShop", "shop", "Hesper Nightshade's apothecary, walk-in", {"shop": "PotionShop"}),
    ("SP_W_CrystalShop", "SilverCrystalShop", "shop", "Madame Orla Vey's crystal shop, walk-in", {"shop": "CrystalShop"}),
    ("SP_W_PetShop", "SilverPetShop", "shop", "Pip Tumblewick's pet shop, walk-in", {"shop": "PetShop"}),
    ("SP_W_Store", "SilverStore", "shop", "Mirabel Thistle's grocery, walk-in", {"shop": "Store"}),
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
