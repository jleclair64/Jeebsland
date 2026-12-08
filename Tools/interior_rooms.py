# The rooms inside Oak Hill's ten thatched houses (2026-11-21, owner: "do the interiors of the remaining houses ... similar to how
# the first house interior is set up", each house a bit different). Writes Content/Data/Interior_<PlotId>.csv for AHouseInterior.
# Run: any Python 3, e.g. "C:\Program Files\Blender Foundation\Blender 5.2\5.2\python\bin\python.exe" Tools/interior_rooms.py
# No build needed afterwards: the game reads the lists when it starts. It stops with a list of problems if a piece goes through a
# wall, the floor or the ceiling, stands in the doorway's path, or two floor pieces overlap (Tools/interior_lib.py).
# Every house shares shell(): floor, ceiling, plaster walls over a wainscot, beams, the stone hearth with its fire at the west end.
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from interior_lib import *

MATS = "/Game/Interior/Mats/"
WINDOW = True   # the back wall's piece from X 115 to 305 is the tavern pack's window wall (keep tall furniture off it)

SEEDING = False   # (set while the step-through rooms are made: they get door jambs and a wood each)
def shell(R, plaster="", fire=320, hearth=True, wood="", east_posts=True):
    """wood (2026-12-06): the wainscot's and the floor's wood, one of interior_fix.py's WOODS (Birch Oak Honey Walnut Cherry); "" the shared brown"""
    m = (",,,0=%sMI_Int_Plaster_%s" % (MATS, plaster)) if plaster else ""
    m2 = m
    mf = ""
    if wood:
        pl = ("0=%sMI_Int_Plaster_%s" % (MATS, plaster)) if plaster else "0=/Game/Medieval_Tavern/Materials/Material_Instance/MI_Plaster_Wall_001"
        m = ",,,%s|1=%sMI_Int_Wood_%s" % (pl, MATS, wood)
        m2 = ",,,%s|1=%sMI_Int_Wood2_%s" % (pl, MATS, wood)
        mf = ",,,0=%sMI_Int_Floor_%s" % (MATS, wood)
    W = TM + "Wall_001"
    R.raw("ROOM,-455,-315,0,,,,495,230,270")
    R.note("--- floor, ceiling")
    R.raw(TM + "Floor_002,-455,230,-7,0,0,0,0.95,0.545,1,1,1" + mf)
    R.raw(TM + "Floor_002,-455,-315,280,0,0,180,0.95,0.545,1,1,1" + mf)
    R.note("--- walls: front (door side; the lintel 1 cm in front and 4 cm down over the doorway lining), back, west, east")
    for x, sx in ((-455, 1.015), (-252, 1.015), (103, 0.98), (299, 0.98)): R.raw("%s,%g,242.5,0,0,0,0,%g,0.5,0.9,1,1%s" % (W, x, sx, m))
    R.raw("%s,-53,241.5,222,0,0,0,0.79,0.5,0.16,0,1%s" % (W, m))
    for x in (495, 305, 115, -75, -265):
        win = WINDOW and x == 305
        R.raw("%s,%g,-327.5,0,180,0,0,0.95,0.5,0.9,1,1%s" % (TM + "Wall_002" if win else W, x, m2 if win else m))
    for y in (-315, -133.3, 48.3): R.raw("%s,-467.5,%g,0,90,0,0,0.9083,0.5,0.9,1,1%s" % (W, y, m))
    for y in (230, 48.3, -133.3): R.raw("%s,507.5,%g,0,-90,0,0,0.9083,0.5,0.9,1,1%s" % (W, y, m))
    if SEEDING:
        R.note("--- the doorway is 7 cm wider each side than the door (the shell's cut was for the thatched houses): timber jambs, or the sky shows through")
        R.raw(TM + "Beam_001,-45.5,237,0,0,0,0,0.35,0.75,0.74,0,0")
        R.raw(TM + "Beam_001,99.5,237,0,0,0,0,0.35,0.75,0.74,0,0")
        R.raw(TM + "Floor_002,-49,245,-7,0,0,0,0.152,0.015,1,0,0")   # (the threshold: the floor stops at the wall's inner face, and below the doorway was open sky)
    R.note("--- beams across the ceiling and corner posts")
    for x in (-300, -80, 140, 340): R.raw(TM + "Beam_002,%g,-315,258,90,-90,0,1,1,2.725,0,0" % x)
    # (2026-12-06 polish: in the corner houses the beds fill the east corners and the corner posts rose through them: east_posts=False there)
    for x, y in ((-445, -305), (485, -305), (-445, 220), (485, 220)) if east_posts else ((-445, -305), (-445, 220)): R.raw(TM + "Beam_001,%g,%g,0,0,0,0,1,1,0.9,0,0" % (x, y))
    # (2026-12-07 polish: without the east posts the seam where the east wall meets the back and front walls showed a thin green line, the
    # painted view outside, in every bed picture; a slim 8 cm trim fills the corner, too thin to reach the beds)
    if not east_posts:
        for x, y in ((491, -311), (491, 226)): R.raw(TM + "Beam_001,%g,%g,0,0,0,0,0.4,0.4,0.9,0,0" % (x, y))
    if not hearth: return
    R.note("--- the hearth (west end, under the chimney): stone back, timber jambs and mantle, logs and fire")
    R.raw(D + "WallStone,-436,-50,0,90,0,0,1,0.5,1.05,1,0")
    R.raw(D + "WallStone,-445,-50,124,90,0,0,0.75,0.35,1.25,0,0")
    R.raw(TM + "Beam_001,-385,-130,0,0,0,0,3.5,2,0.42,1,0")
    R.raw(TM + "Beam_001,-385,30,0,0,0,0,3.5,2,0.42,1,0")
    R.raw(TM + "Beam_002,-350,-150,126,90,-90,0,1.3,1.3,1,0,0")
    R.raw(D + "Firewood,-385,-50,0,90,0,0,0.7,0.7,0.7,0,0")
    R.raw(D + "TorchBlazingFlame,-385,-50,-22,0,0,0,1,1,1,0,0")
    R.light(-300, -50, 85, fire, 800, fire=True)   # (out in front of the stone, so the hearth's back doesn't glare white)

def face(x, y, tx, ty): return math.degrees(math.atan2(ty - y, tx - x)) - 90.0   # (a chair's front is its +Y)
def seat(R, mesh, x, y, tx, ty, **k):
    p = R.put(mesh, x, y, 0, face(x, y, tx, ty), **k); p.ok = True; return p
PAL = ("Teal", "Wine", "Forest", "Navy", "Ochre")   # (2026-12-06 round 2: the fixed jewel palette, nothing else)
RUGCOL = {1: PAL, 2: PAL, 3: PAL}   # (2026-12-06: instances made by interior_fix.py)
def rug(R, n, x, y, sc, yaw=0, col=None): return R.put(T + "Carpet_00%d" % n, x, y, 0.3, yaw, (sc, sc, 1), kind="flat", solid=False, mat=("%sMI_Int_Rug%d_%s" % (MATS, n, col)) if col else "")
def chandelier(R, x, y, lm=300): return R.put(T + "Lamp_001", x, y, H - 8 - 44.2 * 0.45, 0, 0.45, kind="free", light=lm, radius=650)
def on(R, base, mesh, dx=0, dy=0, yaw=0, **k):
    p = R.put(mesh, dx, dy, 0, yaw, on=base, **k)
    if mesh == I("Bottles"): rack_board(R, p, yaw, k.get("sc", 1.0))
    return p
def rack_board(R, p, yaw, sc=1.0):
    """(2026-12-06 polish) a free-standing Bottles rack's upper row hung in the air: a half-width shelf board stands over the lower row on
    its end brackets, its top 26 cm (times the rack's size) up, where the upper row stands."""
    z = sc[2] if isinstance(sc, tuple) else sc
    b = R.put(T + "Shelf_002", p.cx, p.cy, p.lo[2] - 1.4 * z, yaw, (0.5 * z, z, z), kind="free"); b.ok = True
    return b
def shelf(R, side, along, z, items=(), **k):
    """A wall shelf with small things along it (items: (mesh, offset along the shelf, yaw))."""
    s = R.wall(side, T + "Shelf_002", along, z, gap=0, **k)
    for mesh, off, yaw in items:
        ax = (off, 0) if side in "NS" else (0, off)
        R.put(mesh, s.cx + ax[0], s.cy + ax[1], s.top - 0.5, yaw, kind="free")   # (the board's top is the model's top)
        if mesh == I("Bottles"):   # (2026-12-06 polish: the Bottles model is two rows; its upper row hung in the air over the one board: a half-width board under it, 26 cm up)
            u = R.wall(side, T + "Shelf_002", along + (off if side in "NS" else 0), z + 26, gap=0, sc=(0.5, 1, 1)); u.ok = True
    return s
def wall_lamp(R, side, along, z=175, lm=110): return R.wall(side, T + "Lamp_002", along, z, gap=0, light=lm, radius=300)
def hang(R, side, mesh, along, z, turn=0, **k):
    assert not (WINDOW and side == "N" and 85 < along < 335), "wall decor over the window (round 2): move %s from %s" % (mesh, along)   # (the window wall piece is X 115..305)
    return R.wall(side, mesh, along, z, gap=0.5, turn=turn, **k)
def bed(R, x, y, yaw=0, sc=1.0): return R.put(I("Bed"), x, y, 0, yaw, sc)
def fireside(R, chairs=(T + "Chair_001", T + "Chair_001"), carpet=1, col=None):
    rug(R, carpet, -235, -50, 0.6, 0, col)
    if chairs[0]: seat(R, chairs[0], -230, 65, -385, -50)
    if len(chairs) > 1 and chairs[1]: seat(R, chairs[1], -230, -165, -385, -50)

ROOMS = []
def room(plot, title):
    def deco(fn):
        R = Room(plot, title); fn(R); ROOMS.append(R); return fn
    return deco

P1, P2, P3, P4, P5, P6, P7 = (T + "Props_00%d" % i for i in range(1, 8))
CLEAVER, KNIFE, MUG, PLATE, BOWL, CUP, DISH = T + "Props_008", T + "Props_009", T + "Props_010", T + "Props_011", T + "Props_012", T + "Props_013", T + "Props_014"

@room("House_CLS1", "the scholar and herbalist's, behind the church: books, potions, a writing desk under the window")
def _(R):
    shell(R)
    R.note("--- by the fire: two high-backed chairs on a rug, the cauldron and a barrel in the corner, pots on the other side")
    fireside(R)
    R.wall("W", I("Cauldron"), 110, sc=0.9); R.wall("W", T + "Barrel_003", 185)
    R.put(T + "Bag_002", -350, 195, 20.3, 40, kind="free")
    R.put(D + "PotRound", -420, -215); R.put(D + "PotJug", -385, -262, 0, 30); R.put(D + "PotVase", -345, -285)
    R.note("--- back wall: two bookshelves, the alchemy shelf over the potion crate, the writing desk under the window")
    R.wall("N", I("Bookshelf"), -235); R.wall("N", I("Bookshelf"), -100)
    shelf(R, "N", 22, 150, ((I("Bottles"), 0, 0),))
    R.wall("N", I("PotionCrate"), 22); R.wall("N", D + "Basket", 85)
    d = R.wall("N", I("Trestle"), 210)
    seat(R, I("Barstool"), 210, -215, 210, -300)
    on(R, d, I("Candelabra"), 55, 0, light=160, radius=320); on(R, d, I("BooksRow"), -45, 8); on(R, d, P2, 10, -15)
    R.note("--- the middle: a round table on a carpet under the chandelier")
    rug(R, 3, 110, -20, 0.7, 90)
    t = R.put(T + "Table_002", 110, -20)
    for a in (20, 140, 260): seat(R, T + "Chair_002", 110 + 105 * math.cos(math.radians(a)), -20 + 105 * math.sin(math.radians(a)), 110, -20)
    on(R, t, I("Candlesticks"), 0, 0, light=120, radius=280); on(R, t, I("Tankard"), 40, 30); on(R, t, I("Bottle"), -40, -35); on(R, t, PLATE, -30, 35); on(R, t, P3, 35, -40)
    chandelier(R, 110, -20)
    R.note("--- east end: the bed, its chest with books and a lantern, a rug beside it")
    bed(R, 436, -211)
    c = R.wall("E", I("Chest"), -60, turn=-90)
    on(R, c, I("BookStack"), 0, -22); on(R, c, D + "LanternOil", 0, 25, light=110, radius=320)
    rug(R, 1, 330, -190, 0.45)
    R.note("--- front wall: a wardrobe and the map right of the door, a flowering pot, bench and wall lamp left of it")
    R.wall("S", T + "Closet_001", 300, sc=0.62)
    hang(R, "E", I("WallMap"), 120, 130)
    R.wall("S", I("FlowerPot"), -110); wall_lamp(R, "S", -140)
    R.wall("S", D + "BenchCarved", -290, sc=0.85)

@room("House_CLS2", "a family home above the graveyard: a long table with benches, three beds, a wash tub")
def _(R):
    shell(R, "Cream")
    R.note("--- by the fire: the big cooking cauldron, a wash tub and pail, pots, a chair on the rug")
    fireside(R, (T + "Chair_001", ""), 1)
    R.wall("W", D + "Cauldron", 128, sc=0.75); R.put(D + "WoodTub", -315, 193); R.put(D + "Pail", -395, 205)
    R.put(D + "PotWide", -415, -200); R.put(D + "ClayPitcher", -375, -265); R.put(D + "Basket", -330, -280)
    R.note("--- the middle: the long table, a bench each side, set for five; the chandelier over it")
    rug(R, 2, 30, -60, 0.72)
    t = R.put(T + "Table_001", 30, -60, sc=0.8)
    b1 = R.put(T + "Bench_001", 30, -60 + 90, sc=0.8); b1.ok = True
    b2 = R.put(T + "Bench_001", 30, -60 - 90, sc=0.8); b2.ok = True
    for i, x in enumerate((-110, -40, 40, 110)):
        on(R, t, PLATE if i % 2 else DISH, x, 30 if i % 2 else -30); on(R, t, MUG, x + 22, 30 if i % 2 else -30, 40 * i)
    on(R, t, D + "ClayJug", 0, 0); on(R, t, I("Candlesticks"), -70, 0, 90, light=120, radius=280); on(R, t, BOWL, 75, 5)
    chandelier(R, 30, -60)
    R.note("--- back wall: a dresser shelf with crockery over a chest, sacks")
    shelf(R, "N", -150, 150, ((P3, -50, 0), (P5, -20, 0), (BOWL, 20, 0), (P6, 55, 0)))
    R.wall("N", T + "Chest_001", -150); R.wall("N", D + "WheatSack", -30, sc=0.8)
    R.note("--- east end: the parents' two beds under the window, the child's small bed by the front wall, a chest and a rug between")
    bed(R, 436, -211); bed(R, 312, -211)
    bed(R, 448, 150, 180, 0.75)
    c = R.wall("E", I("Chest"), 10, turn=-90, sc=0.8)
    on(R, c, D + "LanternOil", 0, 0, light=110, radius=320)
    rug(R, 1, 330, -30, 0.5)
    R.note("--- front wall: the wardrobe right of the door, a bench, flowers and a wall lamp left of it")
    R.wall("S", T + "Closet_001", 270, sc=0.62)
    R.wall("S", D + "BenchCarved", -185, sc=0.85); R.wall("S", I("FlowerPot"), -78); wall_lamp(R, "S", -120)

@room("House_CLN2", "the hunter's, north of Church Lane: bows and a crossbow on the wall, a butcher's block, barrels and sacks")
def _(R):
    shell(R, "Straw")
    R.note("--- by the fire: a stool and a chair on a rug, split logs, a small pot")
    fireside(R, (T + "Chair_001", T + "Chair_002"))
    R.wall("W", D + "LogStackSmall", 150, sc=0.8); R.put(D + "ChoppingBlock", -330, -255, sc=0.7)
    R.put(D + "PotRound", -415, -200)
    R.note("--- back wall: the bows, quiver and crossbow hung over the butcher's block; barrels")
    hang(R, "N", P + "Longbow", -170, 150, pitch=0); hang(R, "N", P + "Bow", -170, 185)
    hang(R, "N", P + "Quiver", -60, 150); hang(R, "N", P + "Crossbow", 40, 140, roll=90)
    bb = R.wall("N", D + "ButcherBlock", -170)
    on(R, bb, CLEAVER, -20, 0, 20); on(R, bb, KNIFE, 20, 10, -30)
    R.wall("N", T + "Barrel_003", -60); R.wall("N", D + "BarrelSmall", 30); R.wall("N", T + "Barrel_001", 380, sc=0.7)
    R.wall("N", T + "Bench_001", 210, sc=0.5)
    R.note("--- the middle: a trestle table with a stool and a bench, his supper and a lantern")
    rug(R, 2, 120, -40, 0.6)
    t = R.put(D + "TrestleTable", 120, -40)
    seat(R, T + "Chair_002", 120, -135, 120, -40); seat(R, T + "Chair_002", 40, 55, 100, -40); seat(R, T + "Chair_002", 200, 55, 140, -40)
    on(R, t, D + "LanternBlack", -60, 0, light=130, radius=330); on(R, t, PLATE, 20, -20); on(R, t, MUG, 55, 15); on(R, t, KNIFE, 20, 20, 60); on(R, t, P1, -20, 25)
    chandelier(R, 120, -40, 220)
    R.note("--- east end: the bed, a trunk, an axe on the wall, rope and sacks")
    bed(R, 436, 125, 180)
    R.wall("E", T + "Chest_001", -40, sc=0.8)
    hang(R, "E", P + "Axe", -40, 130, sc=1.2)
    R.put(D + "RopeCoil", 440, -150)
    R.note("--- front wall: sacks and a crate right of the door; a shield, lamp and bench left of it")
    R.wall("S", D + "Crate", 190, sc=0.8); R.wall("S", D + "WheatSack", 290, sc=0.8)
    wall_lamp(R, "S", -120); hang(R, "S", P + "ShieldRound", -280, 150, turn=-90, sc=1.3)
    R.wall("S", T + "Box_001", -285, sc=0.7)
    R.wall("S", D + "Basket", -200)

@room("House_NL1", "the weaver's, on North Lane: hangings on every wall, cloth and dye sacks, baskets, a work table under the window")
def _(R):
    shell(R, "Rose")
    R.note("--- by the fire: two chairs on the red carpet, the dye tub and pail, a basket of wool")
    fireside(R, carpet=3)
    R.put(D + "WoodTub", -400, 130); R.put(D + "Pail", -335, 195); R.put(D + "Basket", -410, 195)
    R.put(D + "Basket", -410, -215); R.put(D + "PotAmphora", -340, -275, sc=0.8)
    R.note("--- back wall: woven hangings, the dye sacks, the work table under the window with cloth, thread and a candle")
    hang(R, "N", D + "BannerKnot", -200, 62, sc=1.0); hang(R, "N", D + "BannerLion", -60, 70)
    R.wall("N", D + "SpiceSacks", -130)
    d = R.wall("N", D + "TrestleTable", 210, sc=0.85)
    seat(R, T + "Chair_002", 210, -180, 210, -300)
    on(R, d, D + "RopeHank", -55, 0); on(R, d, I("Candlesticks"), 50, 10, light=120, radius=280); on(R, d, D + "PotSmall", 0, 20); on(R, d, KNIFE, 20, -20, 30)
    R.note("--- the middle: carpets laid over one another, a round table with two stools")
    rug(R, 2, 60, -10, 0.62)   # (2026-12-06 polish: the small navy rug on top of it read as a blue circle on the wine rug: taken out)
    t = R.put(T + "Table_002", 40, -40, sc=0.85)
    seat(R, T + "Chair_002", 40, -135, 40, -40); seat(R, T + "Chair_002", -55, -40, 40, -40)
    on(R, t, D + "ClayPitcher", 0, 10, sc=0.7); on(R, t, CUP, 30, -25); on(R, t, CUP, -30, -20)
    chandelier(R, 40, -40)
    R.note("--- east end: the bed with a hanging over it, a chest, a tall wardrobe of cloth")
    bed(R, 436, -211)
    c = R.wall("E", T + "Chest_001", -40, sc=0.8)
    on(R, c, D + "LanternOil", 0, 0, light=110, radius=320)
    R.wall("E", D + "Basket", 60)
    R.wall("S", T + "Closet_001", 300, sc=0.62)
    R.note("--- front wall left of the door: a hanging, baskets, a bench and the wall lamp")
    hang(R, "S", D + "BannerGriffin", -220, 75)
    R.wall("S", D + "SackStack", -220, sc=0.6)
    R.wall("S", I("FlowerPot"), -95); wall_lamp(R, "S", -110)

@room("House_FL1", "the guardsman's, on Fort Lane by the watchtower: shields and swords on the walls, banners, a plain bunk")
def _(R):
    shell(R, "Grey")
    R.note("--- by the fire: a chair and a stool, his club in the corner, a keg")
    fireside(R, (T + "Chair_001", T + "Chair_002"), 3)
    R.wall("W", T + "Barrel_004", 150, turn=90); R.put(D + "Pail", -335, 200)
    R.put(D + "PotJug", -415, -205); R.put(T + "Box_002", -360, -270)
    R.note("--- back wall: the kite shield between crossed swords, the town's banner, an arms chest, a bench under the window")
    hang(R, "N", P + "ShieldKite", -190, 135, turn=90, sc=1.3)
    hang(R, "N", P + "Sword", -245, 120, turn=90, roll=0, pitch=0, sc=1.0); hang(R, "N", P + "Sword", -135, 120, turn=90)
    hang(R, "N", D + "BannerSwordShield", -30, 70)
    R.wall("N", T + "Chest_001", -190); R.wall("N", T + "Box_001", -30, sc=0.7)
    R.wall("N", T + "Bench_001", 210, sc=0.5)
    R.note("--- the middle: a round table, three stools, tankards and a bottle")
    rug(R, 1, 100, -30, 0.7)
    t = R.put(T + "Table_002", 100, -30)
    for a in (40, 160, 280): seat(R, T + "Chair_002", 100 + 105 * math.cos(math.radians(a)), -30 + 105 * math.sin(math.radians(a)), 100, -30)
    on(R, t, I("Tankard"), 35, 20); on(R, t, MUG, -30, 30, 60); on(R, t, I("Bottle"), 0, -40); on(R, t, D + "LanternBlack", 0, 0, light=130, radius=330); on(R, t, PLATE, -40, -20)
    chandelier(R, 100, -30, 240)
    R.note("--- east end: the bunk, a tower shield and banner over it, his trunk")
    bed(R, 436, -211)
    hang(R, "E", P + "ShieldTower", -90, 140, sc=1.3); hang(R, "E", D + "BannerSwords", 60, 75)
    c = R.wall("E", I("Chest"), -40, turn=-90)
    on(R, c, D + "CandleCageShort", 0, 0, light=110, radius=320)
    R.note("--- front wall: crates and a sack right of the door; round shield, wall lamp and bench left of it")
    R.wall("S", D + "Crate", 200, sc=0.8); R.wall("S", T + "Barrel_003", 300)
    hang(R, "S", P + "ShieldRound", -200, 150, turn=-90, sc=1.3); wall_lamp(R, "S", -90)
    R.wall("S", T + "Bench_001", -200, sc=0.55)

@room("House_SE1", "the farmer's, on Southeast Road: grain sacks, hay, cabbages, tools and two beds")
def _(R):
    shell(R, "Straw")
    R.note("--- by the fire: two stools on a rug, the cauldron, a pail and watering can")
    fireside(R, (T + "Chair_002", T + "Chair_002"), 1)
    R.wall("W", I("Cauldron"), 110, sc=0.9); R.put(D + "Pail", -335, 195); R.put(D + "WateringCan", -400, 195, 0, 30)
    R.put(D + "HayBale", -390, -235, 0, 20); R.put(D + "HayBale", -385, -240, 50, -10, kind="free")
    R.note("--- back wall: grain sacks, a cabbage crate, baskets; a bench under the window")
    R.wall("N", D + "SackStack", -175, sc=0.75); R.wall("N", D + "WheatSack", -15, sc=0.85); R.wall("N", D + "CabbageCrate", 70)
    shelf(R, "N", -175, 160, ((D + "PotSmall", -50, 0), (D + "ClayJug", 0, 0), (D + "PotVase", 50, 0)))
    R.wall("N", T + "Bench_001", 210, sc=0.5)
    R.note("--- the middle: the trestle table, stools, bread bowls and a jug")
    rug(R, 2, 90, -50, 0.62)
    t = R.put(D + "TrestleTable", 90, -50)
    seat(R, T + "Chair_002", 30, -145, 60, -50); seat(R, T + "Chair_002", 150, -145, 120, -50); seat(R, T + "Chair_002", 30, 45, 60, -50); seat(R, T + "Chair_002", 150, 45, 120, -50)
    on(R, t, D + "ClayPitcher", -70, 0, sc=0.7); on(R, t, BOWL, 0, -20); on(R, t, BOWL, 40, 22); on(R, t, MUG, 80, -15, 30); on(R, t, I("Candlesticks"), -20, 20, light=120, radius=280)
    chandelier(R, 90, -50, 240)
    R.note("--- east end: two beds, a chest between with a lantern")
    bed(R, 436, -211); bed(R, 436, 125, 180)
    c = R.wall("E", I("Chest"), -42, turn=-90, sc=0.85)
    on(R, c, D + "LanternOil", 0, 0, light=110, radius=320)
    rug(R, 1, 325, -40, 0.45)
    R.note("--- front wall: crates and a barrel right of the door; flowers, a sack and the wall lamp left of it")
    R.wall("S", D + "CrateOpen", 180, sc=0.7, turn=90); R.wall("S", D + "BarrelSmall", 280)
    R.wall("S", I("FlowerPot"), -95); wall_lamp(R, "S", -120); R.wall("S", D + "SackPileOpen", -245, sc=0.7); R.wall("S", D + "Basket", -155)

@room("House_SE2", "the cook's, on Southeast Road: a kitchen counter, the butcher's block, jars on shelves, a keg, a long table")
def _(R):
    shell(R, "Cream")
    R.note("--- by the fire: the great cauldron, pots and jugs all round it, a stool")
    fireside(R, (T + "Chair_002", ""), 1)
    R.wall("W", D + "Cauldron", 128, sc=0.75); R.put(D + "PotWide", -330, 180); R.put(D + "ClayJug", -335, 115)
    R.put(D + "PotAmphora", -410, -205, sc=0.8); R.put(D + "PotJug", -350, -270); R.put(D + "PotRound", -400, -275)
    R.note("--- back wall: the counter with jars, bowls and a knife, two shelves of jars over it, the butcher's block, spice sacks under the window")
    k = R.wall("N", TM + "Bar_001", -150, sc=(1, 0.6, 0.92))
    for i, (mm, dx) in enumerate(((P3, -70), (P4, -40), (BOWL, 0), (KNIFE, 35), (P7, 70))): on(R, k, mm, dx, 0, 25 * i)
    shelf(R, "N", -195, 160, ((P5, -55, 0), (P6, -25, 0), (P3, 10, 0), (CUP, 45, 0)))
    shelf(R, "N", -20, 160, ((P7, -50, 0), (P1, -15, 0), (P2, 15, 0), (P4, 50, 0)))
    bb = R.wall("N", D + "ButcherBlock", 20)
    on(R, bb, CLEAVER, 0, 0, 30)
    R.wall("N", D + "SpiceSacks", 210, sc=0.8)
    R.note("--- the middle: the long table and a bench, laid with plates, bowls and a pitcher")
    t = R.put(T + "Table_001", 60, -20, sc=0.7)
    b1 = R.put(T + "Bench_001", 60, 62, sc=0.7); b1.ok = True
    seat(R, T + "Chair_002", -20, -105, -20, -20); seat(R, T + "Chair_002", 140, -105, 140, -20)
    for i, x in enumerate((-100, -30, 40, 110)): on(R, t, (PLATE, BOWL, DISH, PLATE)[i], x, -22 if i % 2 else 22)
    on(R, t, D + "ClayPitcher", 0, 0, sc=0.7); on(R, t, MUG, 70, 20); on(R, t, MUG, -65, -20, 90); on(R, t, I("Candlesticks"), 130, 0, 90, light=120, radius=280)
    chandelier(R, 60, -20)
    R.note("--- east end: the bed, a keg on its stand, barrels and a sack of flour")
    bed(R, 436, -211)
    R.wall("E", T + "Barrel_004", -50, turn=90); R.wall("E", T + "Barrel_003", 40); R.wall("E", D + "WheatSack", 130, sc=0.8)
    R.put(D + "LanternOil", 0, 0, on=R.pieces[-2], light=110, radius=320)
    R.note("--- front wall: a cupboard right of the door; cabbages, a basket and the wall lamp left of it")
    R.wall("S", T + "Closet_001", 290, sc=0.62)
    R.wall("S", D + "CabbageCrate", -230); R.wall("S", D + "Basket", -140); wall_lamp(R, "S", -100)

@room("House_SE3", "the trader's, on Southeast Road: trunks, crates and strongboxes, a counting desk with a map over it")
def _(R):
    shell(R, "Sage")
    R.note("--- by the fire: two high-backed chairs on the red carpet, a keg, a strongbox")
    fireside(R, carpet=3)
    R.wall("W", T + "Barrel_003", 110); R.wall("W", T + "Box_001", 185, sc=0.7)
    R.put(D + "PotVase", -415, -200); R.put(I("Chest"), -370, -265, 0, 20, 0.8)
    R.note("--- back wall: stacked crates and trunks, bottles on a shelf, the counting desk under the window")
    c1 = R.wall("N", D + "Crate", -220); R.put(D + "CrateNoLid", -10, 0, 0, 12, on=c1, sc=0.7)
    R.wall("N", T + "Chest_001", -70)
    shelf(R, "N", -70, 150, ((P1, -55, 0), (P2, -30, 0), (I("Bottle"), 0, 0), (P5, 35, 0), (CUP, 60, 0)))
    R.wall("N", T + "Box_001", 50, sc=0.8)
    d = R.wall("N", I("Trestle"), 210)
    seat(R, T + "Chair_001", 210, -210, 210, -300)
    on(R, d, I("Candelabra"), 55, 0, light=160, radius=320); on(R, d, I("BookStack"), -45, 0, 20); on(R, d, CUP, 5, -15)
    R.note("--- the middle: the big carpet, a round table with two chairs, wine and plates")
    rug(R, 2, 150, -20, 0.7)
    t = R.put(T + "Table_002", 150, -20, sc=0.9)
    seat(R, T + "Chair_001", 150, 85, 150, -20); seat(R, T + "Chair_001", 45, -20, 150, -20)
    on(R, t, I("Bottle"), 0, 0); on(R, t, CUP, 30, 20); on(R, t, CUP, -25, 25); on(R, t, PLATE, 20, -30); on(R, t, I("Candlesticks"), -30, -25, 40, light=120, radius=280)
    chandelier(R, 150, -20)
    R.note("--- east end: the bed, a chest at its foot, a map and a banner on the wall")
    bed(R, 436, -211)
    c = R.wall("E", I("Chest"), -60, turn=-90)
    on(R, c, D + "LanternOil", 0, 0, light=110, radius=320)
    hang(R, "E", I("WallMap"), 90, 130)
    R.note("--- front wall: the wardrobe right of the door; sacks, a potion crate and the wall lamp left of it")
    R.wall("S", T + "Closet_001", 300, sc=0.62)
    R.wall("S", D + "SackWall", -235, sc=0.6); R.wall("S", I("PotionCrate"), -115); wall_lamp(R, "S", -120)

@room("House_SE4", "the woodcutter's, on Southeast Road: stacked logs, the chopping block, axes on the wall, a workbench")
def _(R):
    shell(R, "Straw")
    R.note("--- by the fire: logs stacked both sides, a stool and a chair on a rug")
    fireside(R, (T + "Chair_001", T + "Chair_002"))
    R.wall("W", D + "LogStackSmall", 140)
    R.wall("W", D + "LogStackSmall", -245, sc=0.85)
    R.note("--- back wall: the firewood rack, axes and a pickaxe hung over it, the workbench under the window")
    R.wall("N", D + "FirewoodRack", -130, sc=0.85)
    hang(R, "N", P + "Axe", -210, 140, sc=1.3); hang(R, "N", P + "Axe", -130, 140, sc=1.3); hang(R, "N", P + "Pickaxe", -50, 140, turn=90, sc=1.2)
    d = R.wall("N", D + "TrestleTable", 210, sc=0.85)
    on(R, d, D + "RopeHank", -50, 0); on(R, d, KNIFE, 20, 10, 40); on(R, d, D + "LanternBlack", 60, 0, light=130, radius=330)
    seat(R, T + "Chair_002", 210, -180, 210, -300)
    R.note("--- the middle: the chopping block on a rug, a round table and stools")
    R.put(D + "ChoppingBlock", -90, -150, 0, 30, 0.8)
    rug(R, 2, 130, -40, 0.55)
    t = R.put(T + "Table_002", 130, -40, sc=0.85)
    seat(R, T + "Chair_002", 130, 50, 130, -40); seat(R, T + "Chair_002", 225, -40, 130, -40); seat(R, T + "Chair_002", 40, -60, 130, -40)
    on(R, t, MUG, 25, 20); on(R, t, PLATE, -25, 10); on(R, t, P1, 0, -35); on(R, t, I("Candlesticks"), 0, 0, 30, light=120, radius=280)
    chandelier(R, 130, -40, 240)
    R.note("--- east end: the bed, a trunk, rope and a barrel")
    bed(R, 436, -211)
    c = R.wall("E", T + "Chest_001", -40, sc=0.8)
    R.wall("E", D + "BarrelSmall", 60); R.put(D + "RopeCoil", 440, 140)
    R.note("--- front wall: a bench and crate right of the door; a log pile, pail and the wall lamp left of it")
    R.wall("S", T + "Bench_001", 290, sc=0.6)
    R.wall("S", D + "LogStackSmall", -230, sc=0.85, turn=90); R.wall("S", D + "Pail", -130); wall_lamp(R, "S", -120)

@room("House_SW2", "the brewer's, on Southwest Road: great casks along the wall, kegs, a counter with tankards, two small tables")
def _(R):
    shell(R, "Cream")
    R.note("--- by the fire: two chairs on the red carpet, the brewing cauldron, a pail and jugs")
    fireside(R, carpet=3)
    R.wall("W", D + "Cauldron", 128, sc=0.75); R.put(D + "Pail", -335, 200)
    R.put(D + "ClayJug", -415, -205); R.put(D + "ClayPitcher", -360, -270); R.put(D + "PotJug", -410, -270)
    R.note("--- back wall: a standing cask, two lying casks, kegs; a bench under the window")
    R.wall("N", T + "Barrel_001", -235, sc=0.8); R.wall("N", T + "Barrel_002", -110, sc=0.8, turn=90); R.wall("N", T + "Barrel_002", 40, sc=0.8, turn=90)
    R.wall("N", T + "Barrel_004", 205, turn=0); R.wall("N", T + "Barrel_003", 280, sc=0.8)
    R.note("--- the middle: the counter with tankards and bottles, two small tables with stools")
    k = R.put(TM + "Bar_001", -60, 40, 0, 180, (1, 0.6, 0.92));
    on(R, k, I("Tankard"), -60, 0); on(R, k, MUG, -25, 5, 50); on(R, k, MUG, 5, -5, 120); on(R, k, I("Bottle"), 45, 0); on(R, k, P1, 70, 5)
    seat(R, I("Barstool"), -110, 120, -110, 40);
    t = R.put(T + "Table_002", 200, -30, sc=0.8)
    for a in (60, 180, 300): seat(R, T + "Chair_002", 200 + 90 * math.cos(math.radians(a)), -30 + 90 * math.sin(math.radians(a)), 200, -30)
    on(R, t, I("Tankard"), 25, 15); on(R, t, MUG, -25, 20, 70); on(R, t, I("Candlesticks"), 0, -15, light=120, radius=280)
    rug(R, 2, 200, -30, 0.5)
    chandelier(R, 60, -40)
    R.note("--- east end: the bed, a chest with a lantern, sacks of barley")
    bed(R, 436, -211)
    c = R.wall("E", I("Chest"), -60, turn=-90)
    on(R, c, D + "LanternOil", 0, 0, light=110, radius=320)
    R.wall("E", D + "WheatSack", 40, sc=0.8); R.wall("E", D + "WheatSack", 120, sc=0.75, turn=20)
    R.note("--- front wall: crates of bottles right of the door; kegs, a basket and the wall lamp left of it")
    R.wall("S", D + "CrateNoLid", 190, sc=0.8); R.wall("S", T + "Box_001", 300, sc=0.7)
    R.wall("S", T + "Barrel_003", -255); R.wall("S", D + "Basket", -165); wall_lamp(R, "S", -120)

# =====================================================================================================================================
# (2026-12-06, Docs/InteriorsPlan.md phase 2) The step-through rooms (option b): one design per building design, arranged by a seed
# from the plot id so every copy differs (the six corner houses); one each for the store, potion shop, bank, smithy, town hall and
# church. Same shell as the thatched rooms (the room's door is in the same place). A shop's KEEPER row is where its keeper stands,
# behind the counter, facing the door (NpcLife.cpp). A design that breaks a rule is tried again with the next seed.
import random, zlib
SEEDED = []
def seeded(plots, title):
    def deco(fn):
        for p in plots: SEEDED.append((p, title, fn))
        return fn
    return deco
def keeper(R, x, y, yaw=90, z=0.0):
    R.raw("KEEPER,%g,%g,%g,%g" % (x, y, FLOOR + z, yaw)); R.keeper = (x, y)
def pick(rng, *opts): return opts[rng.randrange(len(opts))]
def jit(rng, a=15): return rng.uniform(-a, a)
POTIONS = (P + "Potion", P + "PotionGreen", P + "PotionPurple", P + "PotionRed")

def counter(R, x, y, items, rng):
    """The shop counter, its front to the door (+Y), with goods along its top."""
    k = R.put(TM + "Bar_001", x, y, 0, 0, (1, 1, 0.92))
    for i, m in enumerate(items):
        lay = isinstance(m, tuple)   # (2026-12-06 polish: (mesh,) lies on its side along the counter: the smithy's sword and axe stood bolt upright on it)
        if lay: m = m[0]
        R.put(m, k.lo[0] + 25 + 150 * i / max(1, len(items) - 1), k.hi[1] - (30 if lay else 12), k.top, (90 + jit(rng, 12)) if lay else jit(rng, 40), roll=90 if lay else 0, kind="on")
    return k

@seeded(("House_CLS3", "House_CLN1", "House_FL0", "House_CLN3", "House_WS1", "House_SW1"), "a corner-house home (seeded: every copy laid out differently from the same kit)")
def corner_home(R, rng):
    shell(R, pick(rng, "", "Cream", "Straw", "Rose", "Grey", "Sage", "Sky", "Peach"), wood=pick(rng, "Birch", "Oak", "Honey", "Walnut", "Cherry"), east_posts=False)
    R.note("--- by the fire")
    fc = pick(rng, 1, 3)
    fireside(R, pick(rng, (T + "Chair_001", T + "Chair_001"), (T + "Chair_001", T + "Chair_002"), (T + "Chair_002", T + "Chair_002"), (T + "Chair_001", "")), fc, pick(rng, *RUGCOL[fc]))
    w = rng.randrange(4)
    if w == 0: R.wall("W", I("Cauldron"), 110, sc=0.9); R.wall("W", T + "Barrel_003", 185); R.put(D + "PotRound", -420, -215); R.put(D + "PotVase", -345, -285)
    elif w == 1: R.wall("W", D + "LogStackSmall", 150, sc=0.8); R.put(D + "ChoppingBlock", -330, -255, 0, jit(rng, 40), 0.7); R.put(D + "PotRound", -415, -200)
    elif w == 2: R.put(D + "WoodTub", -315, 193); R.put(D + "Pail", -395, 205); R.put(D + "PotWide", -415, -200); R.put(D + "ClayPitcher", -375, -265); R.put(D + "Basket", -330, -280)
    else: R.wall("W", D + "Cauldron", 128, sc=0.75); R.put(D + "Pail", -335, 200); R.put(D + "PotJug", -415, -205); R.put(T + "Box_002", -360, -270)
    R.note("--- back wall")
    n = rng.randrange(5)
    if n == 0: R.wall("N", I("Bookshelf"), -235); R.wall("N", I("Bookshelf"), -100)
    elif n == 1: shelf(R, "N", -150, 150, ((P3, -50, 0), (P5, -20, 0), (BOWL, 20, 0), (P6, 55, 0))); R.wall("N", T + "Chest_001", -150); R.wall("N", D + "WheatSack", -30, sc=0.8)
    elif n == 2: R.wall("N", D + "FirewoodRack", -130, sc=0.85); hang(R, "N", P + "Axe", -210, 140, sc=1.3); hang(R, "N", P + "Pickaxe", -50, 140, turn=90, sc=1.2)
    elif n == 3: hang(R, "N", D + "BannerKnot", -200, 62); R.wall("N", D + "SpiceSacks", -130); R.wall("N", D + "Basket", -40)
    else: R.wall("N", D + "SackStack", -175, sc=0.75); shelf(R, "N", -175, 160, ((D + "PotSmall", -50, 0), (D + "ClayJug", 0, 0), (D + "PotVase", 50, 0)))
    b = rng.randrange(4)
    if b == 0: shelf(R, "N", 45, 150, ((I("Bottles"), 0, 0),)); R.wall("N", I("PotionCrate"), 45)
    elif b == 1: R.wall("N", D + "CabbageCrate", 55)
    elif b == 2: R.wall("N", T + "Box_001", 50, sc=0.8)
    else: R.wall("N", D + "BarrelSmall", 50)
    d = rng.randrange(4)
    if d == 0:
        t = R.wall("N", I("Trestle"), 210); seat(R, I("Barstool"), 210, -215, 210, -300)
        on(R, t, I("Candelabra"), 55, 0, light=160, radius=320); on(R, t, I("BooksRow"), -45, 8)
    elif d == 1: R.wall("N", T + "Bench_001", 210, sc=0.5)
    elif d == 2:
        t = R.wall("N", D + "TrestleTable", 210, sc=0.85); seat(R, T + "Chair_002", 210, -180, 210, -300)
        on(R, t, D + "RopeHank", -50, 0); on(R, t, D + "LanternBlack", 60, 0, light=130, radius=330)
    else: R.wall("N", D + "SpiceSacks", 210, sc=0.8)
    R.note("--- the middle: the table under the chandelier")
    cx, cy = rng.uniform(70, 140), rng.uniform(-50, -20)
    m = rng.randrange(3)
    mc = pick(rng, 1, 2, 3)
    rug(R, mc, cx, cy, 0.62, pick(rng, 0, 90), pick(rng, *RUGCOL[mc]))
    if m == 0:
        t = R.put(T + "Table_002", cx, cy)
        a0 = rng.uniform(0, 120)
        for a in (a0, a0 + 120, a0 + 240): seat(R, T + "Chair_002", cx + 105 * math.cos(math.radians(a)), cy + 105 * math.sin(math.radians(a)), cx, cy)
    elif m == 1:
        t = R.put(T + "Table_001", cx, cy, sc=0.7)
        b1 = R.put(T + "Bench_001", cx, cy + 82, sc=0.7); b1.ok = True
        seat(R, T + "Chair_002", cx - 80, cy - 85, cx - 80, cy); seat(R, T + "Chair_002", cx + 80, cy - 85, cx + 80, cy)
    else:
        t = R.put(D + "TrestleTable", cx, cy)
        for sx in (-60, 60):
            for sy in (-95, 95): seat(R, T + "Chair_002", cx + sx, cy + sy, cx + sx, cy)
    goods = [PLATE, BOWL, MUG, CUP, DISH, I("Tankard"), I("Bottle"), D + "ClayJug", P1, P3]
    rng.shuffle(goods)
    for i, (dx, dy) in enumerate(((-35, 20), (30, -20), (35, 25))): on(R, t, goods[i], dx, dy, jit(rng, 60))
    on(R, t, I("Candlesticks"), -25, -25, jit(rng, 90), light=120, radius=280)
    chandelier(R, cx, cy, rng.choice((220, 260, 300)))
    R.note("--- east end: beds and a chest")
    e = rng.randrange(4)
    bed(R, 436, -211)
    if e == 0:
        c = R.wall("E", I("Chest"), -60, turn=-90); on(R, c, D + "LanternOil", 0, 25, light=110, radius=320); rug(R, 1, 330, -190, 0.45, 0, pick(rng, *RUGCOL[1])); hang(R, "E", I("WallMap"), 120, 130)
    elif e == 1:
        bed(R, 312, -211); bed(R, 448, 150, 180, 0.75)
        c = R.wall("E", I("Chest"), 10, turn=-90, sc=0.8); on(R, c, D + "LanternOil", 0, 0, light=110, radius=320)
    elif e == 2:
        bed(R, 436, 125, 180); c = R.wall("E", I("Chest"), -42, turn=-90, sc=0.85); on(R, c, D + "LanternOil", 0, 0, light=110, radius=320); rug(R, 1, 325, -40, 0.45, 0, pick(rng, *RUGCOL[1]))
    else:
        c = R.wall("E", T + "Chest_001", -40, sc=0.8); on(R, c, D + "CandleCageShort", 0, 0, light=110, radius=320); hang(R, "E", D + "BannerSwords", 60, 75)
    R.note("--- front wall: right of the door, then left of it")
    s = rng.randrange(4)
    if s == 0: R.wall("S", T + "Closet_001", 300, sc=0.62)
    elif s == 1: R.wall("S", D + "Crate", 190, sc=0.8); R.wall("S", D + "WheatSack", 290, sc=0.8)
    elif s == 2: R.wall("S", T + "Bench_001", 290, sc=0.6)
    else: R.wall("S", D + "CrateNoLid", 190, sc=0.8); R.wall("S", T + "Box_001", 300, sc=0.7)
    l = rng.randrange(4)
    if l == 0: R.wall("S", I("FlowerPot"), -110); R.wall("S", D + "BenchCarved", -290, sc=0.85)
    elif l == 1: R.wall("S", D + "CabbageCrate", -230); R.wall("S", D + "Basket", -140)
    elif l == 2: R.wall("S", D + "SackWall", -235, sc=0.6); R.wall("S", I("PotionCrate"), -115)
    else: hang(R, "S", P + "ShieldRound", -280, 150, turn=-90, sc=1.3); R.wall("S", T + "Box_001", -285, sc=0.7); R.wall("S", D + "Basket", -200)
    wall_lamp(R, "S", -120)

def shop_back(R, rng, left, right):
    """Shelves of goods on the back wall either side of the keeper's window."""
    shelf(R, "N", -60, 170, left); shelf(R, "N", 400, 170, right)

@seeded(("Store",), "Tamsin Reed's grocery: a long counter with the keeper behind it, sacks, crates, barrels and shelves of jars")
def store(R, rng):
    shell(R, "Straw", wood="Honey")
    R.note("--- the counter across the back, the keeper behind it under the window")
    counter(R, 200, -140, (BOWL, D + "ClayJug", P3, MUG, D + "PotSmall"), rng)
    keeper(R, 200, -262)
    shop_back(R, rng, ((P5, -50, 0), (P6, -20, 0), (BOWL, 15, 0), (P4, 50, 0)), ((D + "PotSmall", -45, 0), (CUP, -10, 0), (P7, 30, 0)))
    R.wall("N", D + "SackStack", -230, sc=0.7); R.wall("N", D + "WheatSack", -70, sc=0.85, turn=jit(rng))
    R.note("--- by the fire: a stool, a tub of apples, baskets")
    seat(R, T + "Chair_002", -260, -50, -385, -50); R.put(D + "WoodTub", -315, 193); R.put(D + "Basket", -400, 195); R.put(D + "PotWide", -415, -200)
    R.note("--- east end: barrels, a crate of cabbages, spice sacks")
    R.wall("E", T + "Barrel_001", -230, sc=0.7); R.wall("E", T + "Barrel_003", -120); R.wall("E", D + "SpiceSacks", 60, sc=0.8)
    R.note("--- the floor: produce for sale in crates and baskets either side of the way in")
    R.put(D + "CrateOpen", -190, 40, 0, 90 + jit(rng, 8), 0.7); R.put(D + "CabbageCrate", -70, -120, 0, jit(rng)); R.put(D + "Basket", -200, -60)
    R.put(D + "SackPileOpen", 330, 60, 0, jit(rng, 30), 0.6)
    rug(R, 2, 30, 20, 0.5, 0, "Forest")
    chandelier(R, 40, -20, 260)
    R.note("--- front wall")
    R.wall("S", D + "Crate", 200, sc=0.8); R.wall("S", D + "WheatSack", 315, sc=0.8, turn=jit(rng))
    R.wall("S", T + "Barrel_003", -200); R.wall("S", D + "RopeCoil", -120); wall_lamp(R, "S", -120)

@seeded(("PotionShop",), "Elspeth Moss's apothecary: potions on the counter, bottles on every shelf, the cauldron by the fire, books and herbs")
def potion_shop(R, rng):
    shell(R, "Sage", wood="Oak")
    R.note("--- the counter, the keeper behind it")
    counter(R, 200, -140, POTIONS + (I("Bottle"),), rng)
    keeper(R, 200, -262)
    shop_back(R, rng, ((P + "Potion", -45, 0), (P + "PotionRed", -15, 0), (P + "PotionGreen", 15, 0), (P + "PotionPurple", 45, 0)), ((P + "PotionRed", -40, 0), (P + "PotionGreen", -10, 0), (P + "PotionPurple", 20, 0), (P + "Potion", 50, 0)))
    R.wall("N", I("Bookshelf"), -235); R.wall("N", I("PotionCrate"), -60)
    R.note("--- the brewing corner by the fire")
    R.wall("W", D + "Cauldron", 128, sc=0.75); R.put(D + "PotAmphora", -410, -205, sc=0.8); R.put(D + "PotJug", -350, -270); R.put(D + "ClayPitcher", -400, -275)
    seat(R, T + "Chair_001", -250, -50, -385, -50)
    R.note("--- east end: the writing desk with scrolls, potion crates")
    t = R.wall("E", I("Trestle"), -60, turn=0); on(R, t, I("Candelabra"), 0, 40, light=150, radius=320); on(R, t, I("BookStack"), 0, 0, 30)
    R.wall("E", I("PotionCrate"), 110); R.wall("E", I("PotionCrate"), 175)
    hang(R, "E", I("WallMap"), -230, 130)
    R.note("--- herbs in pots along the front, a rug, the chandelier")
    R.wall("S", I("FlowerPot"), -270); R.wall("S", I("FlowerPot"), -200); R.wall("S", I("FlowerPot"), 200); R.wall("S", D + "Basket", 280)
    wall_lamp(R, "S", -120)
    rug(R, 3, 40, -10, 0.6, 90, "Ochre")
    t2 = R.put(T + "Table_002", -150, -10, sc=0.85)
    on(R, t2, P + "PotionRed", -20, 0); on(R, t2, P + "Potion", 5, 15); on(R, t2, P + "PotionGreen", 25, -10)
    chandelier(R, 60, -40, 260)

@seeded(("Bank",), "the Oak Hill bank: a long counter with the goblin banker behind it, strongboxes and chests, banners, a bench to wait on")
def bank(R, rng):
    shell(R, "Grey", wood="Walnut")
    R.note("--- the counter, the banker behind it, the strongboxes along the back")
    k = R.put(TM + "Bar_001", 150, -140, 0, 0, (1.3, 1, 0.92))
    fy = k.hi[1] - 15 - k.cy
    on(R, k, I("BookStack"), -100, fy, 20); on(R, k, T + "Box_002", -30, fy); on(R, k, T + "Bag_002", 40, fy, 40); on(R, k, I("Candlesticks"), 100, fy, light=130, radius=300)
    BANK_STEP = 24.0   # (2026-12-06, owner: the goblin banker must show over the counter: a timber step behind it, his feet on its top)
    R.put(TM + "Floor_002", 150, -258, 0, 0, (0.27, 0.115, BANK_STEP / 10.0), kind="flat", solid=False)
    keeper(R, 150, -258, 90, BANK_STEP)
    R.wall("N", T + "Chest_001", -60); R.wall("N", I("Chest"), 330); R.wall("N", T + "Box_001", 420, sc=0.8)
    hang(R, "N", D + "BannerLion", -60, 70); hang(R, "N", D + "BannerGriffin", 395, 75)
    R.note("--- by the fire: two high-backed chairs; the waiting bench along the front")
    fireside(R, carpet=3, col="Navy")
    R.wall("W", T + "Box_001", 150, sc=0.7); R.put(D + "PotVase", -415, -200)
    R.wall("S", D + "BenchCarved", -270, sc=0.85); R.wall("S", I("FlowerPot"), -110); wall_lamp(R, "S", -120)
    R.wall("S", D + "BenchCarved", 270, sc=0.85)
    R.note("--- east end: the vault's chests and the ledger shelf")
    R.wall("E", I("Chest"), 40, turn=-90); R.wall("E", T + "Chest_001", 140, sc=0.8)
    shelf(R, "E", 90, 165, ((I("BookStack"), -30, 0), (I("BooksRow"), 20, 90)))
    rug(R, 2, 80, 60, 0.45, 0, "Teal")
    chandelier(R, 80, -40, 280)

@seeded(("Smithy",), "Dorran Ashby's smithy: the forge in the hearth, weapons and shields on the walls, a workbench, barrels and a counter")
def smithy(R, rng):
    shell(R, "Grey", fire=420, wood="Cherry")
    R.note("--- the counter, the smith behind it")
    counter(R, 200, -140, ((P + "Sword",), (P + "Axe",), (P + "Club",)), rng)
    keeper(R, 200, -262)
    R.note("--- weapons hung along the back wall, shields on the east")
    hang(R, "N", P + "ShieldKite", -190, 140, turn=90, sc=1.3)
    hang(R, "N", P + "Sword", -245, 120, turn=90); hang(R, "N", P + "Sword", -135, 120, turn=90)
    hang(R, "N", P + "Axe", -40, 140, sc=1.3); hang(R, "N", P + "Pickaxe", 20, 140, turn=90, sc=1.2)
    hang(R, "N", P + "Bow", 400, 170); hang(R, "N", P + "Longbow", 400, 135)
    R.wall("N", T + "Chest_001", -190)
    hang(R, "E", P + "ShieldTower", -150, 140, sc=1.3); hang(R, "E", P + "ShieldRound", 0, 150, sc=1.3); hang(R, "E", P + "ShieldRound", 100, 150, sc=1.3)
    R.note("--- the forge corner: the quench barrel, charcoal and logs, the block he works on")
    R.wall("W", D + "LogStackSmall", 105, sc=0.7); R.wall("W", T + "Barrel_003", 190)
    bb = R.put(D + "ButcherBlock", -260, -110, 0, 90 + jit(rng, 10), 0.85); on(R, bb, CLEAVER, 0, 0, 30); on(R, bb, KNIFE, 10, 15, -40)
    R.put(D + "PotWide", -415, -230)
    R.note("--- the workbench at the east end with his tools")
    t = R.wall("E", D + "TrestleTable", -150, turn=0, sc=0.7)
    on(R, t, D + "RopeHank", 0, -40); on(R, t, D + "LanternBlack", 0, 40, light=140, radius=340)
    R.wall("E", T + "Barrel_001", 150, sc=0.7)
    R.wall("S", D + "Crate", 200, sc=0.8); R.wall("S", T + "Box_001", 300, sc=0.7)
    R.wall("S", D + "FirewoodRack", -240, sc=0.8); wall_lamp(R, "S", -120)
    chandelier(R, 40, -20, 240)

@seeded(("TownHall",), "the town hall's council room: a long table with high-backed chairs, banners, the town's map, books and records")
def town_hall(R, rng):
    shell(R, "Cream", wood="Oak")
    R.note("--- the council table under two chandeliers")
    rug(R, 2, 60, -60, 0.9, 0, "Navy")
    t = R.put(T + "Table_001", 60, -60, 0, 0, 0.9)
    for x in (-60, 20, 100, 180):
        seat(R, T + "Chair_001", x, -60 + 90, x, -60); seat(R, T + "Chair_001", x, -60 - 90, x, -60)
    seat(R, T + "Chair_001", -165, -60, 60, -60)
    on(R, t, I("Candelabra"), -60, 0, light=150, radius=330); on(R, t, I("Candelabra"), 140, 0, light=150, radius=330)
    on(R, t, I("BookStack"), 60, -15); on(R, t, I("Tankard"), 100, 20)
    chandelier(R, -20, -60, 240); chandelier(R, 160, -60, 240)
    R.note("--- the back wall: banners of the town, bookshelves of records")
    R.wall("N", I("Bookshelf"), -250); R.wall("N", I("Bookshelf"), -120)
    hang(R, "N", D + "BannerLion", 20, 70); hang(R, "N", D + "BannerGriffin", -120, 75); hang(R, "N", D + "BannerSwordShield", 400, 70)
    R.note("--- east end: the town's map and the records chest")
    hang(R, "E", I("WallMap"), -60, 130); R.wall("E", I("Chest"), -200, turn=-90); R.wall("E", T + "Chest_001", 100, sc=0.8)
    R.note("--- by the fire, and benches along the front for the townsfolk")
    seat(R, T + "Chair_001", -250, -170, -385, -50)
    R.wall("S", D + "BenchCarved", -270, sc=0.85); R.wall("S", D + "BenchCarved", 230, sc=0.85)
    R.wall("S", I("FlowerPot"), -110); R.wall("S", I("FlowerPot"), 350); wall_lamp(R, "S", -120)

@seeded(("Church",), "the church: pews either side of the aisle facing the altar, candles, a tapestry over the altar, flowers")
def church(R, rng):
    shell(R, "Cream", hearth=False, wood="Birch")
    R.note("--- the altar at the west end, a tapestry over it, tall candles either side")
    a = R.wall("W", I("Trestle"), -50, turn=0)
    on(R, a, I("Candelabra"), 0, -55, light=170, radius=360); on(R, a, I("Candelabra"), 0, 55, light=170, radius=360); on(R, a, I("BookStack"), 0, 0)
    hang(R, "W", D + "BannerKnot", -50, 62)
    R.put(D + "CandleCageTall", -400, -190, light=120, radius=300); R.put(D + "CandleCageTall", -400, 90, light=120, radius=300)
    R.put(I("FlowerPot"), -420, -250); R.put(I("FlowerPot"), -420, 150)
    rug(R, 3, -250, -50, 0.45, 90, "Wine")
    R.note("--- the pews: two blocks either side of the aisle, all facing the altar")
    for x in (-210, -120, 160, 250, 340):
        for y in (-205, 80):
            p = R.put(T + "Bench_001", x, y, 0, 90, 0.55); p.ok = True
    R.note("--- banners on the side walls, a carved bench and flowers by the door")
    hang(R, "N", D + "BannerKnot", -100, 62); hang(R, "N", D + "BannerSwordShield", 400, 70); hang(R, "S", D + "BannerGriffin", 300, 75)
    R.wall("S", D + "BenchCarved", -270, sc=0.85); R.wall("S", I("FlowerPot"), 200); wall_lamp(R, "S", -120); wall_lamp(R, "S", 270)
    R.wall("E", D + "PlanterGilded", -50, sc=0.8)
    chandelier(R, -150, -50, 220); chandelier(R, 250, -50, 220)

def keeper_clear(R):
    if not getattr(R, "keeper", None): return []
    x, y = R.keeper
    for p in R.pieces:
        if p.kind in ("floor",) and (p.hi[2] - p.lo[2]) > 6 and p.lo[0] < x + 30 and p.hi[0] > x - 30 and p.lo[1] < y + 30 and p.hi[1] > y - 30:
            return ["the keeper's spot is taken by %s" % p.mesh.split("/")[-1]]
    if y - 30 < Y0: return ["the keeper's spot is in the back wall"]
    return []

def gap(p, q):
    dx = max(p.lo[0] - q.hi[0], q.lo[0] - p.hi[0], 0.0); dy = max(p.lo[1] - q.hi[1], q.lo[1] - p.hi[1], 0.0)
    return math.hypot(dx, dy)

def clearance(R):
    """(2026-12-06, owner: beds too close behind the tables, a crate touching a bed's foot) room round every bed: 110 cm to a table, chair
    or bench, 30 cm to crates, sacks, barrels and the like, 10 cm to chests and cupboards."""
    bad = []
    beds = [p for p in R.pieces if p.mesh.endswith("SM_Int_Bed")]
    for b in beds:
        for q in R.pieces:
            if q is b or q.kind not in ("floor",) or (q.hi[2] - q.lo[2]) < 6 or q.mesh.endswith("SM_Int_Bed"): continue
            n = q.mesh.split("/")[-1]
            need = 110 if any(w in n for w in ("Table", "Chair", "Bench", "Trestle", "Stool")) else 10 if any(w in n for w in ("Chest", "Closet", "Shelf", "Bar_")) else 30
            if gap(b, q) < need: bad.append("%s is %.0f cm from the bed (needs %d)" % (n, gap(b, q), need))
    return bad

def build_seeded():
    global SEEDING
    SEEDING = True
    out = []
    for plot, title, fn in SEEDED:
        base = zlib.crc32(plot.encode()) & 0xffffff
        for k in range(80):
            R = Room(plot, title)
            fn(R, random.Random(base * 131 + k))
            probs = R.check() + keeper_clear(R) + clearance(R)
            if not probs: break
        R.seed_try = k
        out.append(R)
    return out

if __name__ == "__main__":
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Content", "Data")
    if "--out" in sys.argv: out = sys.argv[sys.argv.index("--out") + 1]   # (2026-12-06: write somewhere else to look first)
    bad = 0
    for R in (ROOMS if "--all" in sys.argv else []) + build_seeded():   # (the thatched rooms were hand-fixed after, Tools/interior_fix.py: rewrite them only with --all)
        probs = R.check()
        for p in probs: print("ROOMS %s: %s" % (R.plot, p))
        bad += len(probs)
        R.write(out)
        print("ROOMS %s: %d pieces, %d lights" % (R.plot, len(R.pieces), sum(1 for l in R.lines if (isinstance(l, Piece) and l.light) or (isinstance(l, str) and l.startswith(("LIGHT", "FIRE"))))))
    print("ROOMS %s" % ("FAILED: %d problems" % bad if bad else "ok"))
    sys.exit(1 if bad else 0)
