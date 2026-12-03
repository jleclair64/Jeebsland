# Traces the PvP zones' borders from the real ground (2026-12-02) and writes Content/Data/PvpZonePoints.csv.
#   1. run the game once with -JeebPvpDump (PvpSigns.cpp) to write Saved/PvpDump/grid.csv, rivers.csv, coast.csv
#   2. python Tools/pvp_borders.py [info]
# Zone "Snowy North": the north-west snow; its south/east edge is the snow line (SnowOnGround = 0.5 contour) near the owner's drawn line.
# Zone "Southern Wilds": the south-east coast; its west and north edges follow the river's middle near the owner's drawn line.
# Coordinates are metres, X north, Y east. Run with the Unreal Python (no extra modules).
import csv, math, os, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
D = os.path.join(ROOT, 'Saved', 'PvpDump')

def load(name):
    with open(os.path.join(D, name)) as f:
        return list(csv.DictReader(f))

grid = {}
for r in load('grid.csv'):
    grid[(int(float(r['X'])), int(float(r['Y'])))] = r
rivers = {}
for r in load('rivers.csv'):
    rivers.setdefault(int(r['River']), []).append((float(r['X']), float(r['Y']), float(r['Half'])))
coast = [(float(r['X']), float(r['CoastY'])) for r in load('coast.csv')]

xs = sorted({k[0] for k in grid}); ys = sorted({k[1] for k in grid})
def at(X, Y):
    return grid.get((xs[0] + 10 * round((X - xs[0]) / 10), ys[0] + 10 * round((Y - ys[0]) / 10)))
def snow(X, Y):   # (smoothed over 30 m, so single patches don't make the line jag)
    v = [float(g['Snow']) for dx in (-10, 0, 10) for dy in (-10, 0, 10) for g in [at(X + dx, Y + dy)] if g]
    return sum(v) / max(len(v), 1)

def simplify(pts, tol):   # Douglas-Peucker, metres
    if len(pts) < 3: return pts
    (ax, ay), (bx, by) = pts[0], pts[-1]
    L = math.hypot(bx - ax, by - ay) or 1e-9
    d = [abs((bx - ax) * (ay - y) - (ax - x) * (by - ay)) / L for x, y in pts[1:-1]]
    i = max(range(len(d)), key=d.__getitem__)
    if d[i] <= tol: return [pts[0], pts[-1]]
    return simplify(pts[:i + 2], tol)[:-1] + simplify(pts[i + 1:], tol)

def nearest(r, X, Y, where=lambda p: True):
    return min((i for i in range(len(r)) if where(r[i])), key=lambda i: math.hypot(r[i][0] - X, r[i][1] - Y))

# ---- Zone A, the Frozen North: the snow's east edge from the north map edge down to X 866 (where the west snow patch ends), the owner's
# corner at (768, 236) on to the main river, the river's middle down to (462, 142), then the owner's hand line to the west map edge
snowline = []
for X in range(1056, 860, -10):
    e = max((Y for Y in range(-350, 330, 5) if snow(X, Y) > 0.5), default=None)
    if e is not None: snowline.append((X, e))
r0 = [(x, y) for x, y, h in rivers[0]]
i0 = nearest(r0, 642, 233); i1 = nearest(r0, 462, 142)
A = [(1400, -400), (1400, snowline[0][1])] + simplify(snowline, 4) + [(768, 236)] + simplify(r0[i0:i1 + 1], 3) + [(443, -161), (280, -343), (280, -400)]

# ---- Zone B, the Southern Wilds: the east-flowing river's middle (river 1) from the owner's west line (Y 327) to the sea, out past the
# coast, back along the south river's middle (river 2) from the sea to the owner's west line, then that line north again
r1 = [(x, y) for x, y, h in rivers[1]]
r2 = [(x, y) for x, y, h in rivers[2]]
j0 = nearest(r1, -202, 327)
k0 = nearest(r2, -1009, 327, lambda p: p[0] < -900 and p[1] > 200)
north = simplify(r1[j0:], 3)
south = simplify(r2[k0:], 3)   # (west to east)
B = north + [(north[-1][0], 1400), (south[-1][0], 1400)] + list(reversed(south))

if 'info' in sys.argv:
    print('A', len(A), A); print('B', len(B), B)
out = ['Zone,X,Y',
       '# The PvP zones\' outlines (2026-12-02), metres, X north, Y east, in order round each edge; made by Tools/pvp_borders.py from the real',
       '# ground (Tools/pvp_dump.sh): THE FROZEN NORTH follows the snow\'s edge and the main river, THE SOUTHERN WILDS the two rivers. Corners past',
       '# the map\'s edge are fine. The zone names match PvpZones.csv (rows with blank X0..Y1).']
for name, P in (('Snowy North', A), ('Southern Wilds', B)):
    out += ['%s,%.1f,%.1f' % (name, x, y) for x, y in P]
open(os.path.join(ROOT, 'Content', 'Data', 'PvpZonePoints.csv'), 'w', newline='\n').write('\n'.join(out) + '\n')
print('Snowy North', len(A), 'points; Southern Wilds', len(B), 'points')
