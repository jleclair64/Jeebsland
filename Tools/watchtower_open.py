# The walk-in stone watchtower (2026-12-09, owner: "make this tower bigger so the players can fit in the doorway, and add a spiral staircase
# inside that goes up to the floor"; Docs/OutpostsPlan.md).
# Usage: blender -b -P Tools/watchtower_open.py -- <work folder> [picture folder]
# In (the work folder, written by Tools/watchtower_export.py): SM_TL_Watchtower.fbx, the game model as Unreal holds it, and
# T_TL_Watchtower_Base.png, its painted picture. Out: SM_TL_WatchtowerOpen.fbx and SM_TL_WatchtowerOpen_Col.fbx.
# Everything below is metres in Blender's frame: the door on -Y (Unreal's +Y), angles from +X toward +Y.
#  1. the model 1.65 times bigger (S): the painted door, 1.0 x 1.65 m, becomes a doorway a troll walks through
#  2. the doorway cut through the wall (planes, as fort_open_gate.py / interior_house_open.py), lined with stone
#  3. a stone floor, a newel post and a spiral stair of N steps up to the balcony floor, starting beside the door's swing
#  4. the balcony floor inside the wall line cut out as the stair's well (a 24-sided hole), with a timber curb and a rail round it, open
#     where the stair arrives
#  5. Meshy's model is hollow but its inner skin is not kept by the game model's bake, so the inner wall is built here
# New stone and wood are mapped onto patches of the tower's own picture, found by ray casts on its wall, door and balcony planks (several of
# each, mirrored at random), so the tower stays one mesh and one material.
# The solid copy is built from plain shapes at the same measures (never from Meshy's skin): the same on the server and every client.
import bpy, bmesh, sys, os, math, random
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from mathutils.interpolate import poly_3d_calc

a = sys.argv[sys.argv.index("--") + 1:]
work = a[0]
pics = a[1] if len(a) > 1 else ""
random.seed(4127)

S = 1.65
DH, DOOR_TOP = 0.83, 2.62        # the doorway's half width and height
PITCH = 3.4                      # the stair's rise per turn
STEP = 0.18                      # about; the real rise comes from the height
NEWEL = 0.28
A0 = math.radians(-125.0)        # the first step's front edge (the door is at -90); the stair climbs toward smaller angles
TURN = -1.0
WALL = 0.55                      # the wall's thickness where the inner wall is built here
LAND = math.radians(40.0)        # the landing at the top
COL_RAMP = False                 # the solid stair: real steps (False) or a smooth ramp through their middles (True)

def load(path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=path)
    ob = [o for o in bpy.data.objects if o.type == 'MESH'][0]
    bpy.context.view_layer.objects.active = ob
    ob.select_set(True)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    return ob

ob = load(os.path.join(work, "SM_TL_Watchtower.fbx"))
me = ob.data
bm = bmesh.new(); bm.from_mesh(me)
bmesh.ops.triangulate(bm, faces=bm.faces[:])
for v in bm.verts: v.co *= S
bm.normal_update()
uvl = bm.loops.layers.uv.active
col = bm.loops.layers.float_color.active or bm.loops.layers.color.active
lo = Vector((min(v.co.x for v in bm.verts), min(v.co.y for v in bm.verts), min(v.co.z for v in bm.verts)))
hi = Vector((max(v.co.x for v in bm.verts), max(v.co.y for v in bm.verts), max(v.co.z for v in bm.verts)))
print("WTOPEN model", len(bm.faces), "triangles, box", tuple(round(c, 3) for c in lo), tuple(round(c, 3) for c in hi))

bm.faces.ensure_lookup_table()
bvh = BVHTree.FromBMesh(bm)
def pol(r, ang, z=0.0): return Vector((r * math.cos(ang), r * math.sin(ang), z))
SIDE = [math.radians(d) for d in (0, 30, 60, 90, 120, 150, 180)]   # away from the door
def med(xs): xs = sorted(xs); return xs[len(xs) // 2] if xs else None
def r_out(z):
    rs = []
    for an in SIDE:
        h, n, fi, d = bvh.ray_cast(pol(12.0, an, z), -pol(1.0, an))
        if h: rs.append(math.hypot(h.x, h.y))
    return med(rs)
def r_in(z):   # the first thing out from the axis, and whether it faces the axis (an inner skin)
    rs = []; facing = 0
    for an in SIDE:
        h, n, fi, d = bvh.ray_cast(pol(0.0, an, z), pol(1.0, an))
        if h:
            rs.append(math.hypot(h.x, h.y))
            if bm.faces[fi].normal.dot(pol(1.0, an)) < 0: facing += 1
    return med(rs), facing

# ---- measures of the scaled model
# the balcony floor: down from above at 3.5 m from the axis (between the wall and the railing)
zs = []
for an in SIDE:
    p = pol(3.5, an, hi.z + 1.0); hits = []
    for _ in range(8):
        h, n, fi, d = bvh.ray_cast(p, Vector((0, 0, -1)))
        if not h: break
        hits.append((h.z, n.z)); p = h + Vector((0, 0, -1e-4))
    ups = [z for z, nz in hits if nz > 0.5 and 8.0 < z < 14.0]
    if ups: zs.append(min(ups))
FLOOR_TOP = med(zs)
dn = []
for an in SIDE:
    h, n, fi, d = bvh.ray_cast(pol(3.5, an, FLOOR_TOP - 1.5), Vector((0, 0, 1)))
    if h: dn.append(h.z)
FLOOR_BOT = med(dn)
PROFILE = []
z = 0.25
while z < FLOOR_BOT - 0.1:
    ro = r_out(z); ri, facing = r_in(z)
    PROFILE.append((z, ro, ri, facing)); z += 0.5
has_inner = sum(1 for p in PROFILE if p[2] and p[2] < p[1] - 0.15 and p[3] >= 4) > len(PROFILE) * 0.6
print("WTOPEN balcony floor", round(FLOOR_BOT, 3), "to", round(FLOOR_TOP, 3), "; inner skin in the game model:", has_inner)
for z, ro, ri, fc in PROFILE[::3]: print("WTOPEN profile z %.2f outer %.3f inner %s facing %d" % (z, ro, "%.3f" % ri if ri else "-", fc))
def lerp_profile(z, k):
    pts = [(p[0], p[k]) for p in PROFILE if p[k]]
    if z <= pts[0][0]: return pts[0][1]
    for (z0, r0), (z1, r1) in zip(pts, pts[1:]):
        if z <= z1: return r0 + (r1 - r0) * (z - z0) / (z1 - z0)
    return pts[-1][1]
# the wall's outer face above its footing is a straight taper: a line through it (the footing ring at the bottom is wider)
up = [(p[0], p[1]) for p in PROFILE if p[0] > 1.6]
OUT_K = (up[-1][1] - up[0][1]) / (up[-1][0] - up[0][0]); OUT_0 = up[0][1] - OUT_K * up[0][0]
def RO(z): return OUT_0 + OUT_K * z
if has_inner:
    inn = [(p[0], p[2]) for p in PROFILE if p[0] > 1.0]
    IN_K = (inn[-1][1] - inn[0][1]) / (inn[-1][0] - inn[0][0]); IN_0 = inn[0][1] - IN_K * inn[0][0]
else:
    IN_K, IN_0 = OUT_K, OUT_0 - WALL
def RI(z): return IN_0 + IN_K * z
FOOT_R = max(p[1] for p in PROFILE if p[0] < 1.0) + 0.05   # the footing ring
FOOT_Z = max([p[0] for p in PROFILE if p[1] > RO(p[0]) + 0.12] + [0.5]) + 0.3
ZTOP = FLOOR_TOP + 0.03          # the curb's top: the stair ends here
WELL = round(RI(FLOOR_BOT) - 0.02, 2)
N = round((ZTOP - 0.03) / STEP)
H = (ZTOP - 0.03) / N
DA = TURN * 2 * math.pi * H / PITCH
AEND = A0 + N * DA
ALAND = AEND + TURN * LAND
print("WTOPEN outer r = %.3f %+.4f z, inner r = %.3f %+.4f z, footing r %.2f to z %.2f" % (OUT_0, OUT_K, IN_0, IN_K, FOOT_R, FOOT_Z))
print("WTOPEN stair: %d steps of %.4f m, %.2f deg each, %.2f turns, from %.1f to %.1f deg, landing to %.1f; top z %.3f, well r %.2f" %
      (N, H, math.degrees(DA), abs(N * DA) / (2 * math.pi), math.degrees(A0), math.degrees(AEND) % 360, math.degrees(ALAND) % 360, ZTOP, WELL))

# ---- the picture, and patches of it
img = bpy.data.images.load(os.path.join(work, "T_TL_Watchtower_Base.png"))
IW, IH = img.size; PX = img.pixels[:]
def pixel(uv):
    x = min(IW - 1, max(0, int((uv.x % 1.0) * IW))); y = min(IH - 1, max(0, int((uv.y % 1.0) * IH))); i = (y * IW + x) * 4
    return PX[i], PX[i + 1], PX[i + 2]
def uv_hit(o, d):
    h, n, fi, dist = bvh.ray_cast(o, d)
    if h is None: return None
    f = bm.faces[fi]
    w = poly_3d_calc([v.co for v in f.verts], h)
    uv = Vector((0.0, 0.0))
    for wi, l in zip(w, f.loops): uv += l[uvl].uv * wi
    return uv
def patch(cast, test):   # cast(s, t) -> (origin, direction) for s, t in -1..1 across the patch; the 4 corners' UVs if it is one clean piece
    g = {}
    for si in (-1, 0, 1):
        for ti in (-1, 0, 1):
            uv = uv_hit(*cast(si, ti))
            if uv is None: return None
            g[(si, ti)] = uv
    span = max((g[(1, 0)] - g[(-1, 0)]).length, (g[(0, 1)] - g[(0, -1)]).length)
    if span < 1e-4 or min((g[(1, 0)] - g[(-1, 0)]).length, (g[(0, 1)] - g[(0, -1)]).length) < span * 0.4: return None
    tol = span * 0.08
    for si, ti in ((0, 0), (0, 1), (0, -1)):   # every middle lies between its neighbours: one piece of the picture, not two islands
        if (g[(si, ti)] - (g[(-1, ti)] + g[(1, ti)]) * 0.5).length > tol: return None
    for si, ti in ((0, 0), (1, 0), (-1, 0)):
        if (g[(si, ti)] - (g[(si, -1)] + g[(si, 1)]) * 0.5).length > tol: return None
    cols = [pixel(uv) for uv in g.values()]
    if not all(test(c) for c in cols): return None
    return [g[(-1, -1)], g[(1, -1)], g[(1, 1)], g[(-1, 1)]]
def is_wood(c): return c[0] > c[2] + 0.05 and (c[0] + c[1] + c[2]) / 3 < 0.5
def is_stone(c): return not is_wood(c) and (c[0] + c[1] + c[2]) / 3 > 0.18
STONE, WOOD, PLANK = [], [], []
HALF = 0.42
for zc in (2.2, 3.4, 4.6, 5.8, 7.0, 8.2, 9.4, 10.4):
    for an in SIDE:
        r = RO(zc)
        def cast(s, t, an=an, zc=zc, r=r):
            aa = an + s * HALF / r
            return pol(12.0, aa, zc + t * HALF), -pol(1.0, aa)
        p = patch(cast, is_stone)
        if p: STONE.append(p)
for zc in (0.55, 1.05, 1.55, 2.0):   # the painted door's planks, before they are cut away
    for xc in (-0.35, 0.0, 0.35):
        p = patch(lambda s, t, xc=xc, zc=zc: (Vector((xc + s * 0.26, -12.0, zc + t * 0.26)), Vector((0, 1, 0))), is_wood)
        if p: WOOD.append(p)
for an in [math.radians(d) for d in range(0, 360, 15)]:   # the balcony's planks, from above
    for rr in (3.2, 3.7):
        def cast(s, t, an=an, rr=rr):
            aa = an + s * 0.3 / rr
            return pol(rr + t * 0.3, aa, FLOOR_TOP + 0.6), Vector((0, 0, -1))
        p = patch(cast, lambda c: (c[0] + c[1] + c[2]) / 3 > 0.05)
        if p: PLANK.append(p)
print("WTOPEN picture patches: stone %d, door wood %d, balcony planks %d" % (len(STONE), len(WOOD), len(PLANK)))
if not STONE: raise RuntimeError("WTOPEN no stone patch found on the wall")
if not PLANK: PLANK = WOOD or STONE
if not WOOD: WOOD = PLANK
KINDS = {"stone": STONE, "wall": STONE, "wood": PLANK, "door": WOOD}

# ---- cutting
def bisect(co, no, region):
    ax = max(range(3), key=lambda i: abs(no[i]))
    geom = []
    for f in bm.faces:
        if not region(f.calc_center_median()): continue
        ds = [(v.co - Vector(co)).dot(Vector(no)) for v in f.verts]
        if min(ds) < -1e-6 and max(ds) > 1e-6: geom.append(f); geom.extend(f.edges); geom.extend(f.verts)
    geom = list({id(g): g for g in geom}.values())
    if geom: bmesh.ops.bisect_plane(bm, geom=geom, dist=1e-6, plane_co=co, plane_no=no, clear_inner=False, clear_outer=False)
def door_region(c): return c.y < -1.2 and abs(c.x) < 2.2 and c.z < 4.2
for co, no in (((-DH, 0, 0), (1, 0, 0)), ((DH, 0, 0), (1, 0, 0)), ((0, 0, DOOR_TOP), (0, 0, 1)), ((0, 0, 0.0), (0, 0, 1))):
    bisect(co, no, door_region)
gone = [f for f in bm.faces if door_region(f.calc_center_median()) and abs(f.calc_center_median().x) < DH - 1e-4 and 1e-4 < f.calc_center_median().z < DOOR_TOP - 1e-4]
print("WTOPEN doorway: faces cut", len(gone))
bmesh.ops.delete(bm, geom=gone, context='FACES')
# the well: a 24-sided hole through the balcony floor
NW = 24
def well_n(i): return pol(1.0, 2 * math.pi * (i + 0.5) / NW)
def in_band(c): return FLOOR_BOT - 0.25 < c.z < FLOOR_TOP + 0.08
for i in range(NW):
    n = well_n(i)
    bisect(tuple(n * WELL), tuple(n), lambda c, n=n: in_band(c) and math.hypot(c.x, c.y) < WELL + 0.9 and c.dot(n) > WELL * 0.55)
gone = [f for f in bm.faces if in_band(f.calc_center_median()) and max(f.calc_center_median().dot(well_n(i)) for i in range(NW)) < WELL - 1e-4]
print("WTOPEN well: faces cut", len(gone))
bmesh.ops.delete(bm, geom=gone, context='FACES')
if not has_inner:
    # anything of the old model left inside the new inner wall's line (stray inner faces) goes
    gone = [f for f in bm.faces if 0.3 < f.calc_center_median().z < FLOOR_BOT - 0.05 and math.hypot(f.calc_center_median().x, f.calc_center_median().y) < RI(f.calc_center_median().z) - 0.02]
    print("WTOPEN stray inner faces removed", len(gone))
    bmesh.ops.delete(bm, geom=gone, context='FACES')
# the old model's ragged bottom inside the wall (it stood through the new floor as dark shards) goes
gone = [f for f in bm.faces if max(v.co.z for v in f.verts) < 0.5 and max(math.hypot(v.co.x, v.co.y) for v in f.verts) < RI(0.0) - 0.04]
print("WTOPEN old bottom faces removed", len(gone))
bmesh.ops.delete(bm, geom=gone, context='FACES')
bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context='VERTS')
old_faces = len(bm.faces)

# ---- building: every new face is a flat quad with its own corners, split into cells of about 0.8 m, each on a patch of the picture
def face(bmx, pts, n, uvs=None, layer=None):
    vs = [bmx.verts.new(p) for p in pts]
    f = bmx.faces.new(vs)
    f.normal_update()
    if f.normal.dot(n) < 0: f.normal_flip()
    f.smooth = False
    if uvs is not None and layer is not None:
        for l in f.loops: l[layer].uv = uvs[vs.index(l.vert)]
    if col is not None and bmx is bm:
        for l in f.loops: l[col] = (0.0, 0.0, 1.0, 1.0)
    return f
def quad(p00, p10, p11, p01, n, kind="stone", cell=0.8):   # p00 -> p10 along (the picture's u), p00 -> p01 up (its v)
    nu = max(1, math.ceil(max((p10 - p00).length, (p11 - p01).length) / cell))
    nv = max(1, math.ceil(max((p01 - p00).length, (p11 - p10).length) / cell))
    def at(s, t): return (p00 * (1 - s) + p10 * s) * (1 - t) + (p01 * (1 - s) + p11 * s) * t
    for i in range(nu):
        for j in range(nv):
            c = random.choice(KINDS[kind])
            q = [c[0], c[1], c[2], c[3]]
            if random.random() < 0.5: q = [q[1], q[0], q[3], q[2]]                      # mirrored left to right
            if kind in ("stone", "wood") and random.random() < 0.5: q = [q[3], q[2], q[1], q[0]]   # floors and treads: upside down too
            face(bm, [at(i / nu, j / nv), at((i + 1) / nu, j / nv), at((i + 1) / nu, (j + 1) / nv), at(i / nu, (j + 1) / nv)], n, q, uvl)
def box(x0, x1, y0, y1, z0, z1, kind, skip=""):   # skip: faces left out, of "x-", "x+", "y-", "y+", "z-", "z+"
    V = Vector
    if "z+" not in skip: quad(V((x0, y0, z1)), V((x1, y0, z1)), V((x1, y1, z1)), V((x0, y1, z1)), V((0, 0, 1)), kind)
    if "z-" not in skip: quad(V((x0, y0, z0)), V((x1, y0, z0)), V((x1, y1, z0)), V((x0, y1, z0)), V((0, 0, -1)), kind)
    if "y-" not in skip: quad(V((x0, y0, z0)), V((x1, y0, z0)), V((x1, y0, z1)), V((x0, y0, z1)), V((0, -1, 0)), kind)
    if "y+" not in skip: quad(V((x0, y1, z0)), V((x1, y1, z0)), V((x1, y1, z1)), V((x0, y1, z1)), V((0, 1, 0)), kind)
    if "x-" not in skip: quad(V((x0, y0, z0)), V((x0, y1, z0)), V((x0, y1, z1)), V((x0, y0, z1)), V((-1, 0, 0)), kind)
    if "x+" not in skip: quad(V((x1, y0, z0)), V((x1, y1, z0)), V((x1, y1, z1)), V((x1, y0, z1)), V((1, 0, 0)), kind)
def beam(p, q, w, h, kind):   # a square timber from p to q (its top's middle line), w wide, h deep
    d = (q - p); d.z = 0; d.normalize(); s = Vector((-d.y, d.x, 0)) * (w * 0.5); dz = Vector((0, 0, h))
    quad(p - s, q - s, q + s, p + s, Vector((0, 0, 1)), kind)
    quad(p - s - dz, q - s - dz, q + s - dz, p + s - dz, Vector((0, 0, -1)), kind)
    quad(p - s - dz, q - s - dz, q - s, p - s, -s, kind)
    quad(p + s - dz, q + s - dz, q + s, p + s, s, kind)
def post(c, w, z0, z1, kind):
    box(c.x - w / 2, c.x + w / 2, c.y - w / 2, c.y + w / 2, z0, z1, kind, skip="z-")

# the wall's faces at the doorway, measured beside the cut
ys = [bvh.ray_cast(Vector((sx * (DH + 0.06), -12.0, zz)), Vector((0, 1, 0)))[0] for sx in (-1, 1) for zz in (0.6, 1.3, 2.0)]
Y_OUT = -max(abs(h.y) for h in ys if h) - 0.03                # the stone arch's face
Y_IN = -(math.sqrt(max(RI(1.3) ** 2 - DH ** 2, 0.1)) - 0.06)  # the inner wall's face at the jambs
print("WTOPEN doorway: half width %.2f, top %.2f, lining from y %.3f (outside) to %.3f (inside)" % (DH, DOOR_TOP, Y_OUT, Y_IN))
V = Vector
# the lining: two jambs and a head, facing into the passage, and the threshold
quad(V((-DH, Y_OUT, 0.0)), V((-DH, Y_IN, 0.0)), V((-DH, Y_IN, DOOR_TOP)), V((-DH, Y_OUT, DOOR_TOP)), V((1, 0, 0)), "wall")
quad(V((DH, Y_OUT, 0.0)), V((DH, Y_IN, 0.0)), V((DH, Y_IN, DOOR_TOP)), V((DH, Y_OUT, DOOR_TOP)), V((-1, 0, 0)), "wall")
quad(V((-DH, Y_OUT, DOOR_TOP)), V((DH, Y_OUT, DOOR_TOP)), V((DH, Y_IN, DOOR_TOP)), V((-DH, Y_IN, DOOR_TOP)), V((0, 0, -1)), "wall")
box(-DH, DH, Y_OUT - 0.25, Y_IN + 0.3, -0.5, 0.03, "stone", skip="z-y+x-x+")
# the floor: rings of flagstones
FLOOR_R = RI(0.0) + 0.12
r0 = 0.0
while r0 < FLOOR_R - 1e-3:
    r1 = min(FLOOR_R, r0 + 0.75)
    ns = 28   # (the same on every ring: rings of different counts leave slivers open between their chords)
    for i in range(ns):
        b0, b1 = 2 * math.pi * i / ns, 2 * math.pi * (i + 1) / ns
        quad(pol(r0, b0, 0.03), pol(r1, b0, 0.03), pol(r1, b1, 0.03), pol(r0, b1, 0.03), V((0, 0, 1)), "stone", cell=9.0)
    r0 = r1
# the inner wall (the game model has none): courses of quads from the floor to the balcony floor's underside, with the doorway left open
if not has_inner:
    NS = 28
    zc = [0.0]
    while zc[-1] < FLOOR_BOT - 0.4: zc.append(zc[-1] + 0.8)
    zc[-1] = FLOOR_BOT + 0.02
    half_gap = math.asin(min(1.0, DH / RI(1.3)))
    for j in range(len(zc) - 1):
        z0, z1 = zc[j], zc[j + 1]
        for i in range(NS):
            b0, b1 = 2 * math.pi * i / NS, 2 * math.pi * (i + 1) / NS
            mid = (b0 + b1) * 0.5
            dd = abs((mid + math.pi / 2 + math.pi) % (2 * math.pi) - math.pi)   # the angle from the door's middle
            if dd < half_gap + math.pi / NS and z0 < DOOR_TOP - 0.05: continue   # (the doorway: closed again below by the pieces beside the jambs)
            quad(pol(RI(z0), b0, z0), pol(RI(z0), b1, z0), pol(RI(z1), b1, z1), pol(RI(z1), b0, z1), -pol(1.0, mid), "wall", cell=9.0)
    # beside the jambs and over the head: flat pieces from the jambs' inner ends to the first whole wall panels
    gap_lo = -math.pi / 2 - (half_gap + 2 * math.pi / NS); gap_hi = -math.pi / 2 + (half_gap + 2 * math.pi / NS)
    def snap_dn(b): return 2 * math.pi * math.floor(b / (2 * math.pi / NS) + 1e-6) / NS
    def snap_up(b): return 2 * math.pi * math.ceil(b / (2 * math.pi / NS) - 1e-6) / NS
    for j in range(len(zc) - 1):
        z0, z1 = zc[j], min(zc[j + 1], DOOR_TOP)
        if z0 >= DOOR_TOP - 0.05: break
        # the panels left out span whole steps of the ring: find their outer edges
        outs = [i for i in range(NS) if abs(((2 * math.pi * (i + 0.5) / NS) + math.pi / 2 + math.pi) % (2 * math.pi) - math.pi) < half_gap + math.pi / NS]
        bl = 2 * math.pi * min(outs) / NS; br = 2 * math.pi * (max(outs) + 1) / NS
        quad(pol(RI(z0), bl, z0), V((-DH, Y_IN, z0)), V((-DH, Y_IN, z1)), pol(RI(z1), bl, z1), V((0, 1, 0)), "wall", cell=9.0)
        quad(V((DH, Y_IN, z0)), pol(RI(z0), br, z0), pol(RI(z1), br, z1), V((DH, Y_IN, z1)), V((0, 1, 0)), "wall", cell=9.0)
    ztop_panel = next(z for z in zc if z >= DOOR_TOP - 0.05)
    if ztop_panel > DOOR_TOP + 1e-3:   # the strip between the doorway's head and the first whole course over it
        outs = [i for i in range(NS) if abs(((2 * math.pi * (i + 0.5) / NS) + math.pi / 2 + math.pi) % (2 * math.pi) - math.pi) < half_gap + math.pi / NS]
        bl = 2 * math.pi * min(outs) / NS; br = 2 * math.pi * (max(outs) + 1) / NS
        quad(pol(RI(DOOR_TOP), bl, DOOR_TOP), pol(RI(DOOR_TOP), br, DOOR_TOP), pol(RI(ztop_panel), br, ztop_panel), pol(RI(ztop_panel), bl, ztop_panel), V((0, 1, 0)), "wall")
# the newel post
NN = 10
for i in range(NN):
    b0, b1 = 2 * math.pi * i / NN, 2 * math.pi * (i + 1) / NN
    quad(pol(NEWEL, b0, 0.0), pol(NEWEL, b1, 0.0), pol(NEWEL, b1, ZTOP + 1.1), pol(NEWEL, b0, ZTOP + 1.1), pol(1.0, (b0 + b1) / 2), "wall", cell=1.2)
    quad(pol(0.0, b0, ZTOP + 1.1), pol(NEWEL, b0, ZTOP + 1.1), pol(NEWEL, b1, ZTOP + 1.1), pol(0.0, b1, ZTOP + 1.1), V((0, 0, 1)), "stone", cell=9.0)
# the steps: stone wedges from the newel into the wall, each 0.3 m deep so the soffit is stepped stone, not daylight
TH = 0.30
def wedge(b0, b1, zt, th, kind="stone", r_out_=None):
    ro = r_out_ if r_out_ else RI(zt - 0.1) + 0.06
    ri = NEWEL - 0.05
    tan = pol(1.0, (b0 + b1) / 2 + math.pi / 2) * (1.0 if b1 > b0 else -1.0)   # the way the stair climbs here
    quad(pol(ri, b0, zt), pol(ro, b0, zt), pol(ro, b1, zt), pol(ri, b1, zt), V((0, 0, 1)), kind)
    quad(pol(ri, b0, zt - th), pol(ro, b0, zt - th), pol(ro, b1, zt - th), pol(ri, b1, zt - th), V((0, 0, -1)), kind)
    quad(pol(ri, b0, zt - th), pol(ro, b0, zt - th), pol(ro, b0, zt), pol(ri, b0, zt), -tan, kind)
    quad(pol(ri, b1, zt - th), pol(ro, b1, zt - th), pol(ro, b1, zt), pol(ri, b1, zt), tan, kind)
for k in range(N):
    wedge(A0 + k * DA, A0 + (k + 1) * DA, 0.03 + (k + 1) * H, TH if k else H + 0.05)
# the landing, at the curb's height, inside the well
LSEG = 4
for i in range(LSEG):
    wedge(AEND + TURN * LAND * i / LSEG, AEND + TURN * LAND * (i + 1) / LSEG, ZTOP, TH, "stone", WELL - 0.02)
# the well's curb: a 24-sided timber ring, 3 cm proud of the floor, covering the cut
CI, CO = WELL - 0.04, WELL + 0.20
CB = FLOOR_BOT - 0.10
def ngon(r, i): return pol(r / math.cos(math.pi / NW), 2 * math.pi * i / NW)
for i in range(NW):
    p0, p1, q0, q1 = ngon(CI, i), ngon(CI, i + 1), ngon(CO, i), ngon(CO, i + 1)
    n = well_n(i); up = V((0, 0, 1))
    def zed(p, z): return V((p.x, p.y, z))
    quad(zed(p0, CB), zed(p1, CB), zed(p1, ZTOP), zed(p0, ZTOP), -n, "wood")                 # into the well
    quad(zed(p0, ZTOP), zed(p1, ZTOP), zed(q1, ZTOP), zed(q0, ZTOP), up, "wood")              # its top
    quad(zed(q0, FLOOR_TOP - 0.02), zed(q1, FLOOR_TOP - 0.02), zed(q1, ZTOP), zed(q0, ZTOP), n, "wood")   # the lip over the floor
    quad(zed(p0, CB), zed(p1, CB), zed(q1, CB), zed(q0, CB), -up, "wood")                     # under the floor
    quad(zed(q0, CB), zed(q1, CB), zed(q1, FLOOR_BOT + 0.02), zed(q0, FLOOR_BOT + 0.02), n, "wood")
# the rail round the well: posts on the curb, a top and a middle rail; open from the last step to the landing's far edge
RAIL_R, RAIL_H = WELL + 0.08, 1.05
def norm(b): return (b + math.pi) % (2 * math.pi) - math.pi
gap_a, gap_b = AEND - DA, ALAND                      # (the last step's front edge .. the landing's far edge)
gap_mid = (gap_a + gap_b) / 2; gap_half = abs(gap_b - gap_a) / 2
rail_span = 2 * math.pi - 2 * gap_half
NP = max(6, round(rail_span / math.radians(22)))
RAIL_POSTS = [gap_mid + gap_half + rail_span * i / NP for i in range(NP + 1)]
for i, b in enumerate(RAIL_POSTS):
    post(pol(RAIL_R, b), 0.10, ZTOP - 0.01, ZTOP + RAIL_H, "wood")
    if i:
        for zz, hh in ((RAIL_H, 0.07), (0.55, 0.06)):
            beam(pol(RAIL_R, RAIL_POSTS[i - 1], ZTOP + zz), pol(RAIL_R, b, ZTOP + zz), 0.08, hh, "wood")
# ... and along the landing's far edge, from the curb to the newel
for rr in (1.55, 0.85):
    post(pol(rr, ALAND), 0.10, ZTOP - 0.01, ZTOP + RAIL_H, "wood")
for zz, hh in ((RAIL_H, 0.07), (0.55, 0.06)):
    beam(pol(NEWEL - 0.02, ALAND, ZTOP + zz), pol(RAIL_R, ALAND, ZTOP + zz), 0.08, hh, "wood")
print("WTOPEN built", len(bm.faces) - old_faces, "new faces; rail posts", len(RAIL_POSTS), "gap", round(math.degrees(norm(gap_a)), 1), "to", round(math.degrees(norm(gap_b)), 1))

# the roof posts on the balcony (for the solid copy): what a ring of rays from the axis meets just above the well rail
POSTS = []
hits = []
for d in range(0, 360, 2):
    an = math.radians(d)
    h, n, fi, dist = bvh.ray_cast(pol(0.0, an, FLOOR_TOP + 1.9), pol(1.0, an))
    if h and dist < RO(FLOOR_BOT) + 1.2: hits.append((d, dist))
grp = []
for d, dist in hits:
    if grp and d - grp[-1][0] > 4: POSTS.append(grp); grp = []
    grp.append((d, dist))
if grp: POSTS.append(grp)
if len(POSTS) > 1 and POSTS[0][0][0] == 0 and POSTS[-1][-1][0] >= 356: POSTS[0] = [(d - 360, r) for d, r in POSTS.pop()] + POSTS[0]
POSTS = [(math.radians(sum(d for d, r in g) / len(g)), min(r for d, r in g) + 0.15) for g in POSTS]
# the roof: its eave and tip
eave = [math.hypot(v.co.x, v.co.y) for v in bm.verts if v.co.z > FLOOR_TOP + 2.5]
ROOF_R = max(eave) if eave else 4.2
ROOF_Z0 = min(v.co.z for v in bm.verts if v.co.z > FLOOR_TOP + 2.5 and math.hypot(v.co.x, v.co.y) > ROOF_R - 0.3)
RAILING_R = max(math.hypot(v.co.x, v.co.y) for v in bm.verts if FLOOR_TOP + 0.3 < v.co.z < FLOOR_TOP + 1.2)
RAILING_Z = max(v.co.z for v in bm.verts if FLOOR_TOP < v.co.z < FLOOR_TOP + 2.2 and math.hypot(v.co.x, v.co.y) > RAILING_R - 0.25 and v.co.z < ROOF_Z0 - 0.3)
PLAT_R = max(math.hypot(v.co.x, v.co.y) for v in bm.verts if FLOOR_BOT - 0.05 < v.co.z < FLOOR_TOP + 0.05)
print("WTOPEN balcony: floor out to r %.2f, railing r %.2f up to z %.2f, %d roof posts at %s (r %s), roof eave r %.2f at z %.2f, tip z %.2f" %
      (PLAT_R, RAILING_R, RAILING_Z, len(POSTS), [round(math.degrees(p[0])) for p in POSTS], [round(p[1], 2) for p in POSTS], ROOF_R, ROOF_Z0, hi.z))

bm.to_mesh(me); bm.free(); me.update()
ob.name = "SM_TL_WatchtowerOpen"
bpy.ops.object.select_all(action='DESELECT'); ob.select_set(True)
bpy.ops.export_scene.fbx(filepath=os.path.join(work, "SM_TL_WatchtowerOpen.fbx"), use_selection=True, object_types={"MESH"}, apply_scale_options="FBX_SCALE_NONE",
                         global_scale=1.0, apply_unit_scale=True, axis_forward="-Y", axis_up="Z", mesh_smooth_type="FACE",
                         use_tspace=False, bake_anim=False, add_leaf_bones=False, path_mode="AUTO", embed_textures=False, colors_type="LINEAR")
print("WTOPEN shell triangles", sum(len(p.vertices) - 2 for p in me.polygons))

if pics:
    os.makedirs(pics, exist_ok=True)
    mat = bpy.data.materials.new("WT"); mat.use_nodes = True
    bsdf = next(n for n in mat.node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
    tex = mat.node_tree.nodes.new("ShaderNodeTexImage"); tex.image = img
    mat.node_tree.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    me.materials.clear(); me.materials.append(mat)
    sc = bpy.context.scene
    sc.render.engine = 'BLENDER_WORKBENCH'
    sc.display.shading.light = 'STUDIO'; sc.display.shading.color_type = 'TEXTURE'; sc.display.shading.show_backface_culling = True
    sc.render.resolution_x = 900; sc.render.resolution_y = 900
    def shot(name, loc, look, lens=18.0, ortho=0.0):
        cam = bpy.data.cameras.new(name); cam.lens = lens; cam.clip_start = 0.05; cam.clip_end = 200
        if ortho: cam.type = 'ORTHO'; cam.ortho_scale = ortho
        co = bpy.data.objects.new(name, cam); sc.collection.objects.link(co); co.location = loc
        d = Vector(look) - Vector(loc); co.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()
        sc.camera = co; sc.render.filepath = os.path.join(pics, name + ".png")
        bpy.ops.render.render(write_still=True)
    shot("wt_front", (0, -16, 4), (0, 0, 6), 24)
    shot("wt_door", (0.6, -7.5, 1.7), (0, 0, 1.6), 24)
    shot("wt_in_from_door", (0, Y_IN + 0.3, 1.7), (-0.4, 1.0, 1.9), 14)
    shot("wt_in_up", (1.6, -1.4, 1.2), (0.0, 0.3, 9.0), 12)
    shot("wt_stair_mid", tuple(pol(1.9, A0 + 20 * DA, 0.03 + 20 * H + 1.7)), tuple(pol(1.6, A0 + 26 * DA, 0.03 + 25 * H + 1.2)), 12)
    shot("wt_top", (3.0, 3.0, ZTOP + 5.5), (0, 0, ZTOP), 16)
    shot("wt_balcony", tuple(pol(3.6, AEND + 2.4, ZTOP + 1.7)), tuple(pol(1.0, AEND, ZTOP + 0.6)), 14)
    shot("wt_well_down", (0.9, 0.9, ZTOP + 1.6), (1.2, -0.6, ZTOP - 6.0), 12)

# ---------------------------------------------------------------- the solid copy, from plain shapes
bpy.ops.wm.read_factory_settings(use_empty=True)
cm = bmesh.new()
def cq(p00, p10, p11, p01, n): face(cm, [p00, p10, p11, p01], n)
def cbox(x0, x1, y0, y1, z0, z1):
    cq(V((x0, y0, z1)), V((x1, y0, z1)), V((x1, y1, z1)), V((x0, y1, z1)), V((0, 0, 1)))
    cq(V((x0, y0, z0)), V((x1, y0, z0)), V((x1, y1, z0)), V((x0, y1, z0)), V((0, 0, -1)))
    cq(V((x0, y0, z0)), V((x1, y0, z0)), V((x1, y0, z1)), V((x0, y0, z1)), V((0, -1, 0)))
    cq(V((x0, y1, z0)), V((x1, y1, z0)), V((x1, y1, z1)), V((x0, y1, z1)), V((0, 1, 0)))
    cq(V((x0, y0, z0)), V((x0, y1, z0)), V((x0, y1, z1)), V((x0, y0, z1)), V((-1, 0, 0)))
    cq(V((x1, y0, z0)), V((x1, y1, z0)), V((x1, y1, z1)), V((x1, y0, z1)), V((1, 0, 0)))
def cbeam(p, q, w, z0, z1):   # an upright slab from p to q, w thick
    d = (q - p); d.z = 0; d.normalize(); s = V((-d.y, d.x, 0)) * (w * 0.5)
    def zz(p, z): return V((p.x, p.y, z))
    cq(zz(p - s, z0), zz(q - s, z0), zz(q - s, z1), zz(p - s, z1), -s)
    cq(zz(p + s, z0), zz(q + s, z0), zz(q + s, z1), zz(p + s, z1), s)
    cq(zz(p - s, z1), zz(q - s, z1), zz(q + s, z1), zz(p + s, z1), V((0, 0, 1)))
    cq(zz(p - s, z0), zz(p + s, z0), zz(p + s, z1), zz(p - s, z1), -d)
    cq(zz(q - s, z0), zz(q + s, z0), zz(q + s, z1), zz(q - s, z1), d)
CS = 32
GAP = [i for i in range(CS) if abs(((2 * math.pi * (i + 0.5) / CS) + math.pi / 2 + math.pi) % (2 * math.pi) - math.pi) < math.radians(24)]   # the panels at the door
def ring_wall(rf, z0, z1, sign, skip_below=None):   # sign +1: faces out, -1: faces the axis
    for i in range(CS):
        if skip_below is not None and i in GAP and z0 < skip_below - 1e-3: continue
        b0, b1 = 2 * math.pi * i / CS, 2 * math.pi * (i + 1) / CS
        cq(pol(rf(z0), b0, z0), pol(rf(z0), b1, z0), pol(rf(z1), b1, z1), pol(rf(z1), b0, z1), pol(1.0, (b0 + b1) / 2) * sign)
HEAD = DOOR_TOP
SOL_B = -0.6 * S
# the wall: the footing ring, the outer taper and the inner face, with the door's panels left out below the head
ring_wall(lambda z: FOOT_R, SOL_B, FOOT_Z, 1, HEAD)
for i in range(CS):   # the footing's top ledge
    if i in GAP: continue
    b0, b1 = 2 * math.pi * i / CS, 2 * math.pi * (i + 1) / CS
    cq(pol(RO(FOOT_Z), b0, FOOT_Z), pol(FOOT_R, b0, FOOT_Z), pol(FOOT_R, b1, FOOT_Z), pol(RO(FOOT_Z), b1, FOOT_Z), V((0, 0, 1)))
ring_wall(RO, FOOT_Z, HEAD, 1, HEAD)
ring_wall(RO, HEAD, FLOOR_BOT, 1)
ring_wall(RI, 0.0, HEAD, -1, HEAD)
ring_wall(RI, HEAD, FLOOR_BOT, -1)
# the doorway: two solid jambs from the cut to the first whole panels, and the head over the passage
gb0 = 2 * math.pi * min(GAP) / CS; gb1 = 2 * math.pi * (max(GAP) + 1) / CS
xl = min(pol(RI(0.5), gb0).x, -DH - 0.3); xr = max(pol(RI(0.5), gb1).x, DH + 0.3)
ydeep = min(pol(RI(2.0), gb0).y, pol(RI(2.0), gb1).y, Y_IN) + 0.0
cbox(xl - 0.5, -DH, -FOOT_R - 0.02, max(ydeep, Y_IN) + 0.25, SOL_B, HEAD)
cbox(DH, xr + 0.5, -FOOT_R - 0.02, max(ydeep, Y_IN) + 0.25, SOL_B, HEAD)
cbox(xl - 0.5, xr + 0.5, -RO(HEAD) - 0.25, Y_IN + 0.25, HEAD, HEAD + 0.5)
cbox(-DH, DH, Y_OUT - 0.25, Y_IN + 0.3, SOL_B, 0.03)   # the threshold
# the floor
for i in range(CS):
    b0, b1 = 2 * math.pi * i / CS, 2 * math.pi * (i + 1) / CS
    cq(pol(0.0, b0, 0.03), pol(FLOOR_R, b0, 0.03), pol(FLOOR_R, b1, 0.03), pol(0.0, b1, 0.03), V((0, 0, 1)))
# the newel
for i in range(8):
    b0, b1 = 2 * math.pi * i / 8, 2 * math.pi * (i + 1) / 8
    cq(pol(NEWEL, b0, 0.0), pol(NEWEL, b1, 0.0), pol(NEWEL, b1, ZTOP + 1.1), pol(NEWEL, b0, ZTOP + 1.1), pol(1.0, (b0 + b1) / 2))
# the stair
def cwedge(b0, b1, z_a, z_b, th, ro, riser=True):
    ri = NEWEL - 0.05
    tan = pol(1.0, (b0 + b1) / 2 + math.pi / 2) * (1.0 if b1 > b0 else -1.0)
    cq(pol(ri, b0, z_a), pol(ro, b0, z_a), pol(ro, b1, z_b), pol(ri, b1, z_b), V((0, 0, 1)))
    cq(pol(ri, b0, z_a - th), pol(ro, b0, z_a - th), pol(ro, b1, z_b - th), pol(ri, b1, z_b - th), V((0, 0, -1)))
    if riser:
        cq(pol(ri, b0, z_a - th), pol(ro, b0, z_a - th), pol(ro, b0, z_a), pol(ri, b0, z_a), -tan)
        cq(pol(ri, b1, z_b - th), pol(ro, b1, z_b - th), pol(ro, b1, z_b), pol(ri, b1, z_b), tan)
for k in range(N):
    zt = 0.03 + (k + 1) * H
    ro = RI(zt - 0.1) + 0.06
    if COL_RAMP: cwedge(A0 + k * DA, A0 + (k + 1) * DA, zt - H * 0.5, min(zt + H * 0.5, ZTOP), TH, ro, riser=(k == 0))
    else: cwedge(A0 + k * DA, A0 + (k + 1) * DA, zt, zt, TH if k else H + 0.05, ro)
for i in range(LSEG):
    cwedge(AEND + TURN * LAND * i / LSEG, AEND + TURN * LAND * (i + 1) / LSEG, ZTOP, ZTOP, TH, WELL - 0.02)
# the balcony: its floor ring (top, underside, edge), the curb, the model's railing, the well's rail, the roof posts and the roof
for i in range(CS):
    b0, b1 = 2 * math.pi * i / CS, 2 * math.pi * (i + 1) / CS
    cq(pol(WELL, b0, FLOOR_TOP), pol(PLAT_R, b0, FLOOR_TOP), pol(PLAT_R, b1, FLOOR_TOP), pol(WELL, b1, FLOOR_TOP), V((0, 0, 1)))
    cq(pol(RO(FLOOR_BOT) - 0.05, b0, FLOOR_BOT), pol(PLAT_R, b0, FLOOR_BOT), pol(PLAT_R, b1, FLOOR_BOT), pol(RO(FLOOR_BOT) - 0.05, b1, FLOOR_BOT), V((0, 0, -1)))
    cq(pol(PLAT_R, b0, FLOOR_BOT), pol(PLAT_R, b1, FLOOR_BOT), pol(PLAT_R, b1, FLOOR_TOP), pol(PLAT_R, b0, FLOOR_TOP), pol(1.0, (b0 + b1) / 2))
    cq(pol(WELL, b0, FLOOR_BOT - 0.1), pol(WELL, b1, FLOOR_BOT - 0.1), pol(WELL, b1, ZTOP), pol(WELL, b0, ZTOP), -pol(1.0, (b0 + b1) / 2))   # the well's side
    cq(pol(WELL, b0, ZTOP), pol(CO, b0, ZTOP), pol(CO, b1, ZTOP), pol(WELL, b1, ZTOP), V((0, 0, 1)))                                           # the curb's top
    # the railing: a wall 12 cm thick at the model's railing
    cq(pol(RAILING_R - 0.14, b0, FLOOR_TOP), pol(RAILING_R - 0.14, b1, FLOOR_TOP), pol(RAILING_R - 0.14, b1, RAILING_Z), pol(RAILING_R - 0.14, b0, RAILING_Z), -pol(1.0, (b0 + b1) / 2))
    cq(pol(RAILING_R, b0, FLOOR_TOP), pol(RAILING_R, b1, FLOOR_TOP), pol(RAILING_R, b1, RAILING_Z), pol(RAILING_R, b0, RAILING_Z), pol(1.0, (b0 + b1) / 2))
    cq(pol(RAILING_R - 0.14, b0, RAILING_Z), pol(RAILING_R, b0, RAILING_Z), pol(RAILING_R, b1, RAILING_Z), pol(RAILING_R - 0.14, b1, RAILING_Z), V((0, 0, 1)))
    # the roof: a cone from the eave to the tip, and its underside
    cq(pol(ROOF_R, b0, ROOF_Z0), pol(ROOF_R, b1, ROOF_Z0), pol(0.05, b1, hi.z), pol(0.05, b0, hi.z), pol(1.0, (b0 + b1) / 2) + V((0, 0, 0.6)))
    cq(pol(0.0, b0, ROOF_Z0 + 0.4), pol(ROOF_R, b0, ROOF_Z0), pol(ROOF_R, b1, ROOF_Z0), pol(0.0, b1, ROOF_Z0 + 0.4), V((0, 0, -1)))
for i in range(1, len(RAIL_POSTS)):
    cbeam(pol(RAIL_R, RAIL_POSTS[i - 1]), pol(RAIL_R, RAIL_POSTS[i]), 0.10, ZTOP - 0.02, ZTOP + RAIL_H)
cbeam(pol(NEWEL - 0.02, ALAND), pol(RAIL_R, ALAND), 0.10, ZTOP - 0.02, ZTOP + RAIL_H)
for an, rr in POSTS:
    c = pol(rr, an)
    cbox(c.x - 0.16, c.x + 0.16, c.y - 0.16, c.y + 0.16, FLOOR_TOP, ROOF_Z0 + 0.3)
cme = bpy.data.meshes.new("SM_TL_WatchtowerOpen_Col"); cm.to_mesh(cme); ntri = sum(len(f.verts) - 2 for f in cm.faces); cm.free()
cob = bpy.data.objects.new("SM_TL_WatchtowerOpen_Col", cme); bpy.context.scene.collection.objects.link(cob)
bpy.ops.object.select_all(action='DESELECT'); cob.select_set(True); bpy.context.view_layer.objects.active = cob
bpy.ops.export_scene.fbx(filepath=os.path.join(work, "SM_TL_WatchtowerOpen_Col.fbx"), use_selection=True, object_types={"MESH"}, apply_scale_options="FBX_SCALE_NONE",
                         global_scale=1.0, apply_unit_scale=True, axis_forward="-Y", axis_up="Z", mesh_smooth_type="FACE",
                         use_tspace=False, bake_anim=False, add_leaf_bones=False, path_mode="AUTO", embed_textures=False, colors_type="NONE")
print("WTOPEN solid triangles", ntri)
# the numbers Outposts.h needs (cm, Unreal's frame: Y is -this Y, angles mirrored)
print("WTOPEN for Outposts.h: DoorHalf %.0f DoorTall %.0f DoorInnerY %.0f DoorOuterY %.0f BalconyZ %.0f CurbZ %.0f WellR %.0f BalconyR %.0f InnerR0 %.0f InnerRTop %.0f StairStartDeg %.1f StairEndDeg %.1f LandingEndDeg %.1f" %
      (DH * 100, DOOR_TOP * 100, -Y_IN * 100, -Y_OUT * 100, FLOOR_TOP * 100, ZTOP * 100, WELL * 100, (RAILING_R - 0.14) * 100, RI(0.0) * 100, RI(FLOOR_BOT) * 100,
       -math.degrees(A0), (-math.degrees(AEND)) % 360, (-math.degrees(ALAND)) % 360))
print("WTOPEN done")
