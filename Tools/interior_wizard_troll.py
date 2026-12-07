# The step-through rooms of the wizard buildings (Silver Point's homes and shops, the wizard road's homes) and the troll huts (Steele Creek's
# huts and brew hut, the troll road's huts), 2026-12-06 (Docs/InteriorsPlan.md phases 3 and 4). Writes Content/Data/Interior_<Id>.csv for AHouseInterior:
#   WizHome_A..D        the wizard home, four layouts (every copy takes one by its building's id: AHouseInterior::SpawnPortal)
#   SP_PotionShop, SP_WandShop, SP_CrystalShop, SP_PetShop, SP_Store, SP_Smith     Silver Point's shops, the keeper inside behind the counter
#   TrollHut_A..C       the troll hut, three layouts, a room 1.35 times the wizard's size (troll doors, knee-high-to-a-troll tables)
#   SC_BrewHut          Mother Vruska's brew hut (a shop: counter, keeper, cauldrons)
# Run: any Python 3 (Blender's: "C:\Program Files\Blender Foundation\Blender 5.2\5.2\python\bin\python.exe" Tools/interior_wizard_troll.py). No build after.
# It stops with a list of problems if a piece goes through a wall, the floor or the ceiling, stands in the doorway's path, or two floor pieces overlap.
# The kit: Meshy props of 2026-12-06 (/Game/Interior/AlchemyTable ... CrudeShelf, Art/Interior/Kit/*_concept.png) and the star rug (Tools/interior_starrug.py).
import os, sys, math, random, zlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import interior_lib as L
from interior_lib import *
from interior_rooms import (rack_board, shell, seat, rug, chandelier, on, shelf, wall_lamp, hang, bed, face, keeper, pick, jit, P1, P2, P3, P4, P5, P6, P7,
                            CLEAVER, KNIFE, MUG, PLATE, BOWL, CUP, DISH, POTIONS)

PLANS = []
def plan(ids, title):
    def deco(fn):
        for p in ids: PLANS.append((p, title, fn))
        return fn
    return deco
def have(mesh): return mesh in BOUNDS

def starrug(R, x, y, sc=0.8, yaw=0): return R.put(I("StarRug"), x, y, 0.3, yaw, (sc, sc, 1), kind="flat", solid=False)
def float_candles(R, x, y, z=205, lm=100):
    """A pair of candles hung in the air: the wizards' touch (flames and light come from the candlestick fixture's own list)."""
    return R.put(I("Candlesticks"), x, y, z, 0, 1.0, kind="free", light=lm, radius=300)
def opt(R, mesh, *a, **k): return R.put(mesh, *a, **k) if have(mesh) else None
def opt_on(R, base, mesh, *a, **k): return on(R, base, mesh, *a, **k) if have(mesh) else None
BALL, SPELLBOOK, OPENBOOK = P + "CrystalBall", P + "SpellBook", P + "OpenBook"

# ------------------------------------------------------------------------------------------------------------------------ wizard homes
@plan(("WizHome_A", "WizHome_B", "WizHome_C", "WizHome_D"), "a wizard's home: star rug and plum armchairs by the fire, shelves of tomes, an alchemy bench, a robe stand, floating candles")
def wizard_home(R, rng):
    shell(R, pick(rng, "Midnight", "Plum", "Midnight", "Teal"))
    R.note("--- by the fire: two plum armchairs on the star-map rug, the cauldron and the robe stand against the hearth wall")
    starrug(R, -235, -50, 0.85, pick(rng, 0, 45))
    seat(R, I("Armchair"), -235, 62, -385, -50); seat(R, I("Armchair"), -235, -162, -385, -50)
    R.wall("W", I("Cauldron"), 118, sc=0.9)
    R.wall("W", I("RobeStand"), 190)
    R.put(D + "PotVase", -420, -215); R.put(D + "PotJug", -385, -265, 0, 30)
    R.note("--- back wall: tomes (bookshelves), the alchemy bench under the window")
    b = rng.randrange(3)
    if b == 0: R.wall("N", I("Bookshelf"), -235); R.wall("N", I("Bookshelf"), -100)
    elif b == 1: R.wall("N", I("Bookshelf"), -250); R.wall("N", I("Bookshelf"), -120); R.wall("N", I("Bookshelf"), 10)
    else: R.wall("N", I("Bookshelf"), -235); shelf(R, "N", -60, 150, ((I("Bottles"), 0, 0),)); R.wall("N", I("PotionCrate"), -60)
    t = R.wall("N", I("AlchemyTable"), 215)
    R.note("--- the middle: a round table, chairs, a crystal ball or a spellbook, candles floating over it")
    cx, cy = rng.uniform(70, 130), rng.uniform(-40, -10)
    m = rng.randrange(2)
    if m == 0: starrug(R, cx, cy, 1.1, pick(rng, 0, 20))
    tb = R.put(T + "Table_002", cx, cy)
    a0 = rng.uniform(0, 120)
    for a in (a0, a0 + 120, a0 + 240): seat(R, T + "Chair_002", cx + 105 * math.cos(math.radians(a)), cy + 105 * math.sin(math.radians(a)), cx, cy)
    opt_on(R, tb, BALL, 0, 0, 0, sc=pick(rng, 1.4, 1.6)) if m == 0 else (opt_on(R, tb, SPELLBOOK, 0, 0, jit(rng, 40), sc=1.4) or on(R, tb, I("BookStack"), 0, 0))
    on(R, tb, I("Candlesticks"), 40, 30, jit(rng, 60), light=120, radius=280)
    float_candles(R, cx - 50, cy + 40, 200); float_candles(R, cx + 60, cy - 50, 215)
    chandelier(R, cx, cy, rng.choice((220, 260)))
    R.note("--- east end: the bed, a chest, a map on the wall")
    e = rng.randrange(3)
    bed(R, 436, -211)
    if e == 0: c = R.wall("E", I("Chest"), -60, turn=-90); on(R, c, D + "LanternOil", 0, 25, light=110, radius=320); hang(R, "E", I("WallMap"), 120, 130)
    elif e == 1: bed(R, 312, -211); c = R.wall("E", I("Chest"), 10, turn=-90, sc=0.85); on(R, c, I("BookStack"), 0, 0); hang(R, "E", I("Tapestry"), 130, 75)
    else: c = R.wall("E", T + "Chest_001", 10, sc=0.8); on(R, c, D + "LanternOil", 0, 0, light=110, radius=320); R.wall("E", I("Bookshelf"), 140, turn=0)
    R.note("--- front wall: flowers and a lamp left of the door, a wardrobe right of it")
    R.wall("S", I("FlowerPot"), -110); wall_lamp(R, "S", -140)
    s = rng.randrange(2)
    if s == 0: R.wall("S", T + "Closet_001", 300, sc=0.62)
    else: R.wall("S", I("FlowerPot"), 250); R.wall("S", D + "Basket", 330)
    R.wall("S", I("PotionCrate"), -280)

# ------------------------------------------------------------------------------------------------------------------------ wizard shops
def counter_to(R, x, y, items, rng, scale=(1, 1, 0.92)):
    k = R.put(TM + "Bar_001", x, y, 0, 0, scale)
    for i, mm in enumerate(items): R.put(mm, k.lo[0] + 25 + 150 * i / max(1, len(items) - 1), k.hi[1] - 12, k.top, jit(rng, 40), kind="on")
    return k

@plan(("SP_PotionShop",), "Hesper Nightshade's apothecary: bottles on every shelf, the alchemy bench and a great cauldron, the keeper behind a counter of potions")
def sp_potion(R, rng):
    shell(R, "Plum")
    counter_to(R, 200, -140, POTIONS + (I("Bottle"),), rng); keeper(R, 200, -262)
    shelf(R, "N", -60, 170, ((I("Bottles"), 0, 0),)); shelf(R, "N", 400, 170, ((P + "PotionRed", -40, 0), (P + "PotionGreen", -10, 0), (P + "PotionPurple", 20, 0), (P + "Potion", 50, 0)))
    R.wall("N", I("Bookshelf"), -235); R.wall("N", I("PotionCrate"), -135)
    R.wall("W", D + "Cauldron", 128, sc=0.75); R.put(D + "PotAmphora", -410, -205, sc=0.8)
    starrug(R, -235, -50, 0.8); seat(R, I("Armchair"), -235, 65, -385, -50)
    t = R.wall("E", I("AlchemyTable"), -20, turn=0)
    R.wall("E", I("PotionCrate"), 110); R.wall("E", I("PotionCrate"), 175)
    R.wall("S", I("FlowerPot"), -270); R.wall("S", I("FlowerPot"), 200); R.wall("S", I("RobeStand"), 300); wall_lamp(R, "S", -120)
    t2 = R.put(T + "Table_002", -140, 60, sc=0.8); on(R, t2, I("Bottles"), 0, 0); on(R, t2, P + "PotionGreen", 25, 25)
    float_candles(R, 20, 40, 200); chandelier(R, 40, -30, 260)

@plan(("SP_WandShop",), "Alder Wyncroft's wand shop: wands and staves hung on every wall, a glass case of them on the counter, tomes of lore")
def sp_wand(R, rng):
    shell(R, "Midnight")
    counter_to(R, 200, -140, (P + "Wand", I("Candlesticks"), I("BookStack")), rng); keeper(R, 200, -262)
    for i, x in enumerate((-250, -190, -130, -70)): hang(R, "N", P + ("Staff" if i % 2 == 0 else "Wand"), x, 70 if i % 2 == 0 else 110, turn=90, sc=1.0 if i % 2 == 0 else 2.0)
    hang(R, "N", P + "Staff", 380, 60, turn=90); hang(R, "N", P + "Wand", 430, 110, turn=90, sc=2.0)
    R.wall("N", I("Bookshelf"), -300 + 0) if False else None
    hang(R, "E", P + "Staff", -150, 60, turn=90); hang(R, "E", P + "Wand", -90, 110, turn=90, sc=2.0); hang(R, "E", P + "Staff", -30, 60, turn=90); hang(R, "E", P + "Wand", 30, 110, turn=90, sc=2.0)
    hang(R, "E", I("Tapestry"), 110, 70)
    R.wall("E", I("Bookshelf"), 100, turn=0)
    starrug(R, -235, -50, 0.9); seat(R, I("Armchair"), -235, 65, -385, -50); R.wall("W", I("RobeStand"), 190)
    R.wall("W", I("Cauldron"), 110, sc=0.8)
    t = R.put(T + "Table_002", -110, -150, sc=0.7); on(R, t, I("Candlesticks"), 0, 0, light=120, radius=280); opt_on(R, t, BALL, 25, 20, 0, sc=1.2)
    R.wall("S", I("FlowerPot"), -110); wall_lamp(R, "S", -140); R.wall("S", T + "Closet_001", 300, sc=0.62)
    float_candles(R, -20, 20, 200); float_candles(R, 90, 60, 210); chandelier(R, 40, -20, 240)

@plan(("SP_CrystalShop",), "Madame Orla Vey's crystal shop: the seer's round table with its crystal ball under the star rug, tapestries, tomes, candles in the air")
def sp_crystal(R, rng):
    shell(R, "Plum")
    counter_to(R, 200, -140, (I("Candlesticks"), I("BookStack"), P + "PotionPurple"), rng); keeper(R, 200, -262)
    R.wall("N", I("Bookshelf"), -235); R.wall("N", I("Bookshelf"), -100)
    hang(R, "N", I("Tapestry"), 400, 75)
    starrug(R, 30, 0, 1.15)
    tb = R.put(T + "Table_002", 30, 0)
    for a in (180, 0, 270): seat(R, I("Armchair"), 30 + 125 * math.cos(math.radians(a)), 0 + 125 * math.sin(math.radians(a)), 30, 0)
    opt_on(R, tb, BALL, 0, 0, 0, sc=1.7); on(R, tb, I("Candlesticks"), 40, 35, 20, light=120, radius=280)
    float_candles(R, -40, -40, 205); float_candles(R, 110, -20, 215); float_candles(R, 20, 100, 200)
    R.wall("W", I("Cauldron"), 118, sc=0.9); R.wall("W", I("RobeStand"), 190)
    starrug(R, -300, -50, 0.5) if False else None
    R.wall("E", I("Chest"), -60, turn=-90); hang(R, "E", I("WallMap"), 120, 130); hang(R, "E", I("Tapestry"), -140, 75)
    R.wall("S", I("FlowerPot"), -110); wall_lamp(R, "S", -140); R.wall("S", I("RobeStand"), 300); R.wall("S", I("PotionCrate"), -280)
    chandelier(R, 30, 20, 220)

@plan(("SP_PetShop",), "Pip Tumblewick's pet shop: hay and baskets, the nesting boxes and a coop of owls and hens, a counter at the back")
def sp_pets(R, rng):
    shell(R, "Teal")
    counter_to(R, 200, -140, (D + "PotSmall", MUG, I("BookStack")), rng); keeper(R, 200, -262)
    R.wall("N", D + "NestingBoxes", -235); R.wall("N", D + "HayBale", -60, sc=0.9); R.wall("N", D + "Basket", 20)
    R.wall("W", D + "ChickenCoop", 90, sc=0.9); R.put(D + "PotWide", -415, -230)
    R.wall("E", D + "HayBale", -200, sc=0.9, turn=0); R.wall("E", D + "Basket", -90); R.wall("E", D + "Crate", 30, sc=0.8)
    R.wall("E", D + "HayBale", 150, sc=0.9, turn=0)
    R.put(D + "HayBaleRound", -285, -140, 0, 0, 0.7); R.put(D + "WoodTub", -320, 190)
    R.put(D + "Basket", -240, 40); R.put(D + "CrateOpen", -180, 120, 0, 90, 0.6)
    starrug(R, -100, 60, 0.7)
    R.wall("S", D + "CandleCageTall", -230, light=100, radius=300) if False else None
    R.wall("S", I("FlowerPot"), -110); wall_lamp(R, "S", -140); R.wall("S", D + "SackStack", 300, sc=0.7)
    float_candles(R, 0, 0, 205); chandelier(R, 60, -20, 240)

@plan(("SP_Store",), "Mirabel Thistle's grocery: counter with the keeper, sacks and crates, shelves of jars and bottled stars")
def sp_store(R, rng):
    shell(R, "Teal")
    counter_to(R, 200, -140, (BOWL, D + "ClayJug", P3, MUG, D + "PotSmall"), rng); keeper(R, 200, -262)
    shelf(R, "N", -60, 170, ((P5, -50, 0), (P6, -20, 0), (BOWL, 15, 0), (P4, 50, 0))); shelf(R, "N", 400, 170, ((D + "PotSmall", -45, 0), (CUP, -10, 0), (P7, 30, 0)))
    R.wall("N", D + "SackStack", -230, sc=0.7); R.wall("N", D + "WheatSack", -70, sc=0.85)
    seat(R, I("Armchair"), -260, -50, -385, -50); starrug(R, -235, -50, 0.6)
    R.put(D + "WoodTub", -315, 193); R.put(D + "Basket", -400, 195); R.put(D + "PotWide", -415, -200)
    R.wall("E", T + "Barrel_001", -230, sc=0.7); R.wall("E", T + "Barrel_003", -120); R.wall("E", D + "SpiceSacks", 60, sc=0.8)
    R.put(D + "CrateOpen", -190, 40, 0, 90, 0.7); R.put(D + "CabbageCrate", -70, -120); R.put(D + "SackPileOpen", 330, 60, 0, 10, 0.6)
    R.wall("S", D + "Crate", 200, sc=0.8); R.wall("S", D + "WheatSack", 315, sc=0.8); R.wall("S", T + "Barrel_003", -200); R.wall("S", I("RobeStand"), -120) if False else None
    wall_lamp(R, "S", -120); float_candles(R, 40, 20, 205); chandelier(R, 40, -20, 260)

@plan(("SP_Smith",), "Torvald Emberhand's smithy: the forge in the hearth, enchanted blades and shields on the walls, a workbench of runes, the counter")
def sp_smith(R, rng):
    shell(R, "Slate", fire=420)
    counter_to(R, 200, -140, (P + "Sword", P + "Axe", P + "Club"), rng); keeper(R, 200, -262)
    hang(R, "N", P + "ShieldKite", -190, 140, turn=90, sc=1.3); hang(R, "N", P + "Sword", -245, 120, turn=90); hang(R, "N", P + "Sword", -135, 120, turn=90)
    hang(R, "N", P + "Axe", -40, 140, sc=1.3); hang(R, "N", P + "Pickaxe", 20, 140, turn=90, sc=1.2); hang(R, "N", P + "Bow", 400, 170); hang(R, "N", P + "Longbow", 400, 135)
    R.wall("N", T + "Chest_001", -190)
    hang(R, "E", P + "ShieldTower", -150, 140, sc=1.3); hang(R, "E", P + "ShieldRound", 0, 150, sc=1.3); hang(R, "E", P + "ShieldRound", 100, 150, sc=1.3)
    R.wall("W", D + "LogStackSmall", 105, sc=0.7); R.wall("W", T + "Barrel_003", 190)
    bb = R.put(D + "ButcherBlock", -260, -110, 0, 90, 0.85); on(R, bb, CLEAVER, 0, 0, 30); on(R, bb, KNIFE, 10, 15, -40)
    t = R.wall("E", I("AlchemyTable"), 30, turn=0); R.wall("E", T + "Barrel_001", 160, sc=0.7)
    R.wall("S", D + "Crate", 200, sc=0.8); R.wall("S", T + "Box_001", 300, sc=0.7); R.wall("S", D + "FirewoodRack", -240, sc=0.8); wall_lamp(R, "S", -120)
    float_candles(R, 0, 0, 215, 90); chandelier(R, 40, -20, 240)

# ------------------------------------------------------------------------------------------------------------------------ troll rooms (1.35x)
K = 1.35
def big_room(plot, title):
    R = Room(plot, title)
    R.K = K; R.X0, R.X1, R.Y0, R.Y1, R.H = X0 * K, X1 * K, Y0 * K, Y1 * K, H * K
    return R

def scale_rows(R, start):
    """Scales the raw rows the wizard shell wrote (from line index start) by K: places, sizes, lights; the floor slab's top stays at the lists' 3."""
    f = lambda v: ("%.2f" % v).rstrip("0").rstrip(".")
    for i in range(start, len(R.lines)):
        l = R.lines[i]
        if not isinstance(l, str) or l.startswith("#"): continue
        c = l.split(",")
        if c[0] == "ROOM":
            for j in (1, 2, 3, 7, 8, 9): c[j] = f(float(c[j]) * K)
        elif c[0] in ("LIGHT", "FIRE"):
            for j in (1, 2, 3): c[j] = f(float(c[j]) * K)
            c[12] = f(float(c[12]) * K * K); c[13] = f(float(c[13]) * K)
        else:
            z = float(c[3]) * K
            if c[0].endswith("SM_Floor_002") and float(c[6]) == 0 and float(c[3]) < 0: z = FLOOR - 10 * K
            for j in (1, 2): c[j] = f(float(c[j]) * K)
            c[3] = f(z)
            for j in (7, 8, 9): c[j] = f(float(c[j]) * K)
        R.lines[i] = ",".join(c)

def troll_shell(R, plaster="Stone"):
    n0 = len(R.lines)
    shell(R, plaster, hearth=False)
    scale_rows(R, n0)

# (2026-12-06 polish: the TownDecor stump carries loose wood chips round its foot, made for uneven ground; on a flat floor they hovered, so
# the stumps sit 4 cm into the floor, -4 in their tp calls)
def tp(R, mesh, x, y, z=0.0, yaw=0.0, sc=1.0, **k):
    s = sc if isinstance(sc, tuple) else (sc, sc, sc)
    p = R.put(mesh, x, y, z, yaw, tuple(v * K for v in s), **k)
    if z < 0: p.sink = -z + 0.5   # (set into the floor on purpose: the stumps, interior_lib's floor check allows it)
    return p
def tw(R, side, mesh, along, z=0.0, gap=1.0, turn=0.0, sc=1.0, **k):
    s = sc if isinstance(sc, tuple) else (sc, sc, sc)
    return R.wall(side, mesh, along, z, gap, turn, sc=tuple(v * K for v in s), **k)
def ton(R, base, mesh, dx=0, dy=0, yaw=0, sc=1.0, **k):
    s = sc if isinstance(sc, tuple) else (sc, sc, sc)
    return on(R, base, mesh, dx, dy, yaw, sc=tuple(v * K for v in s), **k)

def troll_hearth(R, y=-60, fire=520):
    """The great hearth against the west wall, its fire lit in the firebox (the hearth model holds the unlit logs and the spit)."""
    h = tw(R, "W", I("BigHearth"), y)
    fx, fy = h.hi[0] - 0.40 * (h.hi[0] - h.lo[0]), (h.lo[1] + h.hi[1]) * 0.5
    R.raw(D + "TorchBlazingFlame,%g,%g,%g,0,0,0,1.5,1.5,1.2,0,0" % (fx, fy, 22 * K - 63))
    R.light(h.hi[0] + 60, fy, 85 * K, fire, 1000, fire=True)
    return h

def keeper_ok(R):
    if not getattr(R, "keeper", None): return []
    x, y = R.keeper
    for p in R.pieces:
        if p.kind == "floor" and (p.hi[2] - p.lo[2]) > 6 and p.lo[0] < x + 30 and p.hi[0] > x - 30 and p.lo[1] < y + 30 and p.hi[1] > y - 30: return ["the keeper's spot is taken by %s" % p.mesh.split("/")[-1]]
    if y - 30 < R.Y0: return ["the keeper's spot is in the back wall"]
    return []

@plan(("TrollHut_A", "TrollHut_B", "TrollHut_C"), "a troll hut: the great hearth with its spit, fur beds, a stump table and stools, a bone rack and crude shelves; everything 1.35 times the size")
def troll_hut(R, rng):
    troll_shell(R, "Stone")
    R.note("--- the great hearth (west), a barrel and logs beside it")
    troll_hearth(R, rng.choice((-60, -30, -90)))
    tw(R, "W", T + "Barrel_003", 230, sc=1.0); tw(R, "W", D + "LogStackSmall", -250, sc=0.9)
    R.note("--- the east end: fur beds")
    nb = rng.choice((1, 2, 2))
    tw(R, "E", I("FurBed"), -150 if nb == 2 else -100)
    if nb == 2: tw(R, "E", I("FurBed"), 120)
    else: tw(R, "E", D + "Crate", 100, sc=0.9); tw(R, "E", D + "SackStack", 200, sc=0.55)
    R.note("--- the back wall: the bone rack and crude shelves")
    o = rng.randrange(3)
    if o == 0: tw(R, "N", I("BoneRack"), -250); tw(R, "N", I("CrudeShelf"), 0); tw(R, "N", D + "Barrel", 200, sc=0.8)
    elif o == 1: tw(R, "N", I("CrudeShelf"), -300); tw(R, "N", I("CrudeShelf"), -100); tw(R, "N", I("BoneRack"), 150)
    else: tw(R, "N", I("BoneRack"), -330); tw(R, "N", D + "Cauldron", -120, sc=0.8); tw(R, "N", I("CrudeShelf"), 120); tw(R, "N", T + "Barrel_001", 330, sc=0.8)
    R.note("--- the middle: a stump for a table, stools round it")
    cx, cy = rng.uniform(-50, 40), rng.uniform(-110, -50)
    t = tp(R, D + "Stump", cx, cy, -4, rng.uniform(0, 360), (1.3, 1.3, 1.9))
    a0 = rng.uniform(0, 100)
    for a in (a0, a0 + 100, a0 + 200, a0 + 290):
        s = tp(R, D + "Stump", cx + 170 * math.cos(math.radians(a)), cy + 170 * math.sin(math.radians(a)), -4, a * 3, (0.45, 0.45, 0.8)); s.ok = True
    ton(R, t, I("Tankard"), 30, 20, 40); ton(R, t, PLATE, -35, -15); ton(R, t, D + "ClayJug", 10, 35, 0, 0.9)
    ton(R, t, I("Candlesticks"), -10, 10, 0, 1.0, light=100, radius=350) if False else None
    R.note("--- front: crates and sacks, a lit wall torch, hides (banners) on the walls")
    tw(R, "S", D + "SackStack", -250, sc=0.55); tw(R, "S", D + "WoodTub", 330, sc=0.9)
    tw(R, "S", D + "TorchWall", -120, 150, gap=0, light=160, radius=450)
    tw(R, "N", D + "TorchWall", 350, 160, gap=0, light=150, radius=450)
    hang(R, "S", D + "BannerKnot", -330, 120, turn=0, sc=(1.8, 1.8, 1.4)) if False else None
    R.put(D + "BannerKnot", 0, 0) if False else None
    chandelier(R, 0, -20, 300) if False else None

@plan(("SC_BrewHut",), "Mother Vruska's brew hut: cauldrons bubbling beside the great hearth, shelves of bottles and bones, the counter with the brewer behind it")
def brew_hut(R, rng):
    troll_shell(R, "Stone")
    k = R.put(TM + "Bar_001", 160, -245, 0, 0, (1.3 * K, K, 0.92 * K))
    fy = k.hi[1] - 15 * K
    for i, mm in enumerate(POTIONS + (I("Bottle"), I("Bottles"))):
        y0 = jit(rng, 30); q = R.put(mm, k.lo[0] + 40 + (k.hi[0] - k.lo[0] - 80) * i / 4, fy, k.top, y0, (K, K, K), kind="on")
        if mm == I("Bottles"): rack_board(R, q, y0, K)
    keeper(R, 160, -392)
    troll_hearth(R, -60, 560)
    tw(R, "W", D + "Cauldron", 180, sc=0.9)
    tw(R, "N", I("CrudeShelf"), -400); tw(R, "N", I("BoneRack"), -190); tw(R, "N", I("CrudeShelf"), 500, turn=0)
    tw(R, "E", I("CrudeShelf"), -250); tw(R, "E", D + "Cauldron", 20, sc=0.85); tw(R, "E", I("PotionCrate"), 190)
    t = tp(R, D + "Stump", -290, -20, -4, 0, (1.2, 1.2, 1.7)); ton(R, t, I("Bottles"), 0, 0, 0, 1.0); ton(R, t, D + "Basket", 60, 10, 0, 0.7)
    s = tp(R, D + "Stump", -330, 140, -4, 0, (0.45, 0.45, 0.8)); s.ok = True
    tp(R, D + "FirewoodRack", 70, 150, 0, 0, 0.5) if False else None
    tw(R, "S", D + "TorchWall", -120, 150, gap=0, light=170, radius=450); tw(R, "S", D + "WoodTub", 340, sc=0.9); tw(R, "S", D + "SackStack", -280, sc=0.55)
    tw(R, "N", D + "TorchWall", 0, 160, gap=0, light=140, radius=450)

# ------------------------------------------------------------------------------------------------------------------------ build
def build():
    out = []
    for plot, title, fn in PLANS:
        base = zlib.crc32(plot.encode()) & 0xffffff
        for k in range(120):
            R = big_room(plot, title) if plot.startswith(("TrollHut", "SC_")) else Room(plot, title)
            fn(R, random.Random(base * 131 + k))
            probs = R.check() + keeper_ok(R)
            if not probs: break
        R.seed_try = k
        R.last_problems = probs
        out.append(R)
    return out

if __name__ == "__main__":
    folder = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Content", "Data")
    bad = 0
    for R in build():
        for p in R.last_problems: print("ROOMS %s: %s" % (R.plot, p))
        bad += len(R.last_problems)
        R.write(folder)
        print("ROOMS %s: %d pieces (seed try %d)" % (R.plot, len(R.pieces), R.seed_try))
    print("ROOMS %s" % ("FAILED: %d problems" % bad if bad else "ok"))
    sys.exit(1 if bad else 0)
