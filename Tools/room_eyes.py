# Prints the -ShotEyes string for one step-through room (test pictures): 3 overviews from the room's corners and doorway, then close-ups
# of each new kit piece (front and three-quarter views, to check for shattering). Run: python Tools/room_eyes.py <csv name> <world X> <Y> <Z> <yaw>
# (the house's pose from the "JEEBINT house <id> at X Y Z yaw N" log line). Any Python 3.
import sys, math, os
HERE = os.path.dirname(os.path.abspath(__file__))
name, hx, hy, hz, hyaw = sys.argv[1], *map(float, sys.argv[2:6])
KIT = ("AlchemyTable", "RobeStand", "Armchair", "StarRug", "FurBed", "BoneRack", "BigHearth", "CrudeShelf", "CrystalBall", "SpellBook", "Bookshelf", "WoodTub")
rows, room = [], None
for l in open(os.path.join(HERE, "..", "Content", "Data", "Interior_%s.csv" % name), encoding="utf-8"):
    if l.startswith("#") or l.startswith("Mesh"): continue
    c = l.strip().split(",")
    if c[0] == "ROOM": room = [float(v) for v in (c[1], c[2], c[7], c[8])]   # minx miny maxx maxy
    elif c[0].startswith("/Game") and len(c) > 9: rows.append((c[0], float(c[1]), float(c[2]), float(c[3])))
x0, y0, x1, y1 = room
th = math.radians(hyaw)
def world(lx, ly): return hx + lx * math.cos(th) - ly * math.sin(th), hy + lx * math.sin(th) + ly * math.cos(th)
def eye(lx, ly, h, tx, ty, tz):
    wx, wy = world(lx, ly)
    d = math.hypot(tx - lx, ty - ly)
    yaw = hyaw + math.degrees(math.atan2(ty - ly, tx - lx))
    pitch = -math.degrees(math.atan2(h - tz, max(d, 1)))
    return "%.0f_%.0f_A%.0f_%.0f_%.0f" % (wx, wy, hz + h, yaw, pitch)
cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
eyes = [eye(cx, y1 - 30, 150, cx, y0, 90), eye(x1 - 30, y1 - 40, 190, x0, y0, 60), eye(x0 + 30, y1 - 40, 190, x1, y0, 60)]
seen = set()
for m, x, y, z in rows:
    base = m.split("/")[-1].replace("SM_Int_", "").replace("SM_", "")
    if not any(k == base for k in KIT) or base in seen or len(seen) >= 5: continue
    seen.add(base)
    for ang in (0, 50):
        # views from the room's middle side of the piece (toward the centre), then swung round it
        a = math.atan2(cy - y, cx - x) + math.radians(ang) * (1 if x < cx else -1)
        dist = 190
        ex, ey = x + dist * math.cos(a), y + dist * math.sin(a)
        ex = min(max(ex, x0 + 20), x1 - 20); ey = min(max(ey, y0 + 20), y1 - 20)
        eyes.append(eye(ex, ey, 110, x, y, z + 55))
print("+".join(eyes))
