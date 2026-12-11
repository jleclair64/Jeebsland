# -ShotEyes for a -WalkInTour run (test pictures of walk-in rooms; Docs/Interiors/WalkIn.md): six eyes per room at the tour's times (from 5.5 s,
# 2 s apart, 12 s a room): the door shut from the street, open as he walks in, the room from its back looking out, the room from the
# doorway's side, and the cut doorway close from either side (the shattering check). Run: python Tools/walkin_eyes.py <log of an earlier run>
# [ids+...] -> prints "-ShotEyes=... -ShotEyesStart=5.5 -ShotEyesGap=2". Any Python 3. Rooms in the tour's order (by id).
import sys, re, math, os, csv
HERE = os.path.dirname(os.path.abspath(__file__))
log = open(sys.argv[1], encoding="utf-8", errors="ignore").read()
want = sys.argv[2].split("+") if len(sys.argv) > 2 and sys.argv[2] else []
fits = {r["Model"]: r for r in csv.DictReader(l for l in open(os.path.join(HERE, "..", "Content", "Data", "InteriorFits.csv")) if not l.startswith("#"))}
rooms = {}
for m in re.finditer(r"JEEBINT WALK-IN ROOM (\S+) \((\S+), (\S+)\): room at V?\(?X=(-?[\d.]+), ?Y=(-?[\d.]+), ?Z=(-?[\d.]+)\)? yaw (-?[\d.]+)", log):
    rooms[m.group(1)] = (m.group(2), m.group(3), float(m.group(4)), float(m.group(5)), float(m.group(6)), float(m.group(7)))
eyes = []
for rid in sorted(rooms):
    if want and rid not in want: continue
    f, model, hx, hy, hz, hyaw = rooms[rid]
    box = None
    for l in open(os.path.join(HERE, "..", "Content", "Data", "Interior_%s.csv" % f), encoding="utf-8"):
        c = l.strip().split(",")
        if c[0] == "ROOM": box = (float(c[1]), float(c[2]), float(c[7]), float(c[8]), float(c[9]))
    x0, y0, x1, y1, h = box
    fit = fits[model]
    fy = 230 + float(fit["FaceY"]) - float(fit["Y1"])
    th = math.radians(hyaw)
    def eye(lx, ly, lz, tx, ty, tz):
        wx, wy = hx + lx * math.cos(th) - ly * math.sin(th), hy + lx * math.sin(th) + ly * math.cos(th)
        yaw = hyaw + math.degrees(math.atan2(ty - ly, tx - lx))
        pitch = -math.degrees(math.atan2(lz - tz, max(math.hypot(tx - lx, ty - ly), 1)))
        return "%.0f_%.0f_A%.0f_%.0f_%.0f" % (wx, wy, hz + lz, yaw, pitch)
    cx = (x0 + x1) / 2
    eyes += [eye(27, fy + 420, 175, 27, 230, 110), eye(147, fy + 300, 195, 27, 200, 100), eye(cx, y0 + 35, 175, 27, 240, 115),
             eye(x0 + 30 if cx > 27 else x1 - 30, 215, 210, cx, y0, 60), eye(-173, fy + 170, 150, 27, fy, 120), eye(227, fy + 170, 150, 27, fy, 120)]
print("-ShotEyes=%s -ShotEyesStart=5.5 -ShotEyesGap=2" % "+".join(eyes))
