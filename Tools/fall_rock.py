# The waterfall's set piece (2026-12-08, agent lights; Docs/Polish/Nature.md item 9; Source/Jeebsland/Waterfalls.cpp).
#   "C:\Program Files\Blender Foundation\Blender 5.2\blender.exe" -b --factory-startup --python Tools/fall_rock.py [-- preview | colonly]
# (about a minute; no Unreal needed: the game reads the three files it writes when it starts; "colonly" remakes only the rock's solid,
# Content/Data/FallCol0.bin, from the committed FallRock0.bin, in a few seconds)
# Four rounds of tuning a noise curtain fitted to the bare cliff failed at 20 m (a striped panel; borrowed boulders read as piled
# helmets), so the method changed: a sculpted rock outcrop with a real channel, and the water laid along that channel, broken into a
# few short falls over ledges (Breath of the Wild / Skyrim): a spring from a cleft high on the slope, a narrowing chute with one step,
# a rounded lip that throws a 6 m fall into a basin on a jutting ledge, and two strands of unequal width from notches in that ledge's
# rim into the pool.
#
# In: Art/Waterfall/site0.{f32,u8,json}: the drawn ground round the fall in the fall's own frame (x along the river's "down" from the
# foot, away from the cliff; y, here u, across; z over the river; 25 cm). Made by a game run with -FallSite (Saved/FallSite, then
# copied here). If the land at the fall changes, the game logs "JEEBFALL the ground under fall 0's set piece moved": dump it again,
# copy it here and run this.
# Out (committed): Content/Data/FallRock0.bin (the rock, cm, in that frame) and Content/Data/FallPiece0.csv (the water's sheets,
# foam, spray, mist, and check heights). With "preview": Saved/FallRock/*.png, rendered here over the measured ground (note: Blender
# is right-handed, so these come out as the mirror image of the game's view).
#
# How the rock is made: a signed distance field on a 10 cm grid (numpy, OpenVDB). The drawn ground itself is turned into a distance
# field, and the rock is that ground pushed out by about half a metre round the falls and along the chute (it hugs the cliff and
# sinks under it at its edges, so there is no seam: it is painted with the ground's own M_Ground stone in world space), plus a few
# rough convex blocks melted in (the jutting ledge, its lower step and foot, the headwall with the cleft, the chute's ridges, two pool
# stones); the water's channel, the step, the basin, its two notches, the hollow behind the upper fall and the cleft are cut out of it.
# Then it is chiselled: the surface is split into cells (seeds on a jittered grid, squashed in height so they read as strata), and in
# each cell the rock is cut back to a flat plane near its surface, tilted a little at random: flat faces with crisp edges, never round
# boulders; shallow wavering bedding grooves on the dry faces; the channel is cut less (water-worn). OpenVDB turns the field into a
# mesh, Blender reduces it to about 70k triangles and splits the normals at sharp edges. Vertex data: M_Ground's rock amount (grass only
# on a few flat dry tops, as moss) and a shade (UV2.x: no sky light deep in the cleft, under the ledge and behind the falls).
import json
import math
import os
import sys

import bmesh
import bpy
import numpy as np
import openvdb as vdb

HERE = os.path.dirname(os.path.abspath(__file__))
PROJ = os.path.dirname(HERE)
SITE = os.path.join(PROJ, "Art", "Waterfall")
ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
# (2026-12-11, agent water) "site N" builds set piece N from Art/Waterfall/siteN.* (1: the Frozen North's side fall off the main river's
# east bank, Waterfalls.cpp SideFall). The design below was drawn for site 0's cliff; another site gets it moved along x by DX and
# stretched in height by ZS, fitted to that site's own face (its ground in the design's frame is the site's ground moved back by DX
# and squashed by ZS; the rock, water and checks come back out through the same map), "dx V" / "zs V" to set them by hand.
SITE_IDX = int(ARGS[ARGS.index("site") + 1]) if "site" in ARGS else 0
OUT_BIN = os.path.join(PROJ, "Content", "Data", "FallRock%d.bin" % SITE_IDX)
OUT_CSV = os.path.join(PROJ, "Content", "Data", "FallPiece%d.csv" % SITE_IDX)
PREV = os.path.join(PROJ, "Saved", "FallRock%s" % ("" if SITE_IDX == 0 else str(SITE_IDX)))
PREVIEW = "preview" in ARGS
TARGET_TRIS = 70000
RNG = np.random.default_rng(20261208)
OUT_COL = os.path.join(PROJ, "Content", "Data", "FallCol%d.bin" % SITE_IDX)
COL_TRIS = 6000


def write_collision(pos_cm, tri_game):
    """(2026-12-08, waterfall finish) The rock's solid, built on the server and every player's machine (Waterfalls.cpp): the drawn rock
    (70k triangles) with its corners merged and reduced to about COL_TRIS triangles, so its ledges stop a player the same on every
    machine without the cost of the drawn mesh. Out: Content/Data/FallCol0.bin: 'JFC1', vertex count, index count, then the places (cm,
    the fall's frame) and the triangles (wound as the drawn rock's). Prints how far it strays from the drawn rock (proud: feet would
    hover; under: they would sink)."""
    import mathutils
    from mathutils.bvhtree import BVHTree
    P = np.asarray(pos_cm, dtype=np.float64) / 100.0
    key = np.round(P * 1000).astype(np.int64)
    _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
    Pm = P[first]
    T = inv.reshape(-1)[np.asarray(tri_game).reshape(-1, 3)][:, [0, 2, 1]]   # (Blender's own winding: faces point out of the rock)
    T = T[(T[:, 0] != T[:, 1]) & (T[:, 1] != T[:, 2]) & (T[:, 0] != T[:, 2])]
    cm = bpy.data.meshes.new("FallCol"); cm.from_pydata(Pm.tolist(), [], T.tolist()); cm.update()
    co_ob = bpy.data.objects.new("FallCol", cm); bpy.context.scene.collection.objects.link(co_ob)
    for o in bpy.context.view_layer.objects:
        o.select_set(o == co_ob)
    bpy.context.view_layer.objects.active = co_ob
    mod = co_ob.modifiers.new("dec", "DECIMATE"); mod.ratio = COL_TRIS / len(T); mod.use_collapse_triangulate = True
    bpy.ops.object.modifier_apply(modifier="dec")
    cm = co_ob.data
    bm = bmesh.new(); bm.from_mesh(cm); bmesh.ops.triangulate(bm, faces=bm.faces[:]); bm.to_mesh(cm); bm.free()
    nv = len(cm.vertices)
    co = np.zeros(nv * 3); cm.vertices.foreach_get("co", co); co = co.reshape(-1, 3)
    ft = np.zeros(len(cm.polygons) * 3, dtype=np.int64); cm.polygons.foreach_get("vertices", ft); ft = ft.reshape(-1, 3)
    rock_bvh = BVHTree.FromPolygons(Pm.tolist(), T.tolist())
    col_bvh = BVHTree.FromPolygons(co.tolist(), ft.tolist())
    # (signed: + the solid stands proud of the drawn rock, - it lies under it)
    sd = []
    for p in co:
        loc, nrm, _, dist = rock_bvh.find_nearest(mathutils.Vector(p))
        sd.append(dist if (mathutils.Vector(p) - loc).dot(nrm) >= 0 else -dist)
    for p in Pm[::5]:
        loc, nrm, _, dist = col_bvh.find_nearest(mathutils.Vector(p))
        sd.append(-dist if (mathutils.Vector(p) - loc).dot(nrm) >= 0 else dist)
    sd = np.abs(np.array(sd)) * np.sign(sd)
    print("FALLCOL %d vertices %d triangles; off the drawn rock (m): 50%% within %.3f, 95%% within %.3f, 99%% within %.3f, max proud %.3f, max under %.3f"
          % (nv, len(ft), np.percentile(np.abs(sd), 50), np.percentile(np.abs(sd), 95), np.percentile(np.abs(sd), 99), sd.max(), -sd.min()))
    with open(OUT_COL, "wb") as f:
        f.write(b"JFC1")
        f.write(np.array([nv, ft.size], dtype=np.int32).tobytes())
        f.write((co * 100.0).astype(np.float32).tobytes())
        f.write(ft[:, [0, 2, 1]].astype(np.int32).tobytes())
    print("FALLCOL wrote %s (%.0f KB)" % (OUT_COL, os.path.getsize(OUT_COL) / 1e3))
    bpy.data.objects.remove(co_ob)


# ("colonly": only the solid, from the committed FallRock0.bin, leaving the drawn rock and the water as they are)
if "colonly" in ARGS:
    raw = open(OUT_BIN, "rb").read()
    nv_, ni_ = np.frombuffer(raw[4:12], dtype=np.int32)
    vv = np.frombuffer(raw[12:12 + nv_ * 32], dtype=np.float32).reshape(-1, 8)[:, :3]
    ii = np.frombuffer(raw[12 + nv_ * 32:], dtype=np.int32)
    write_collision(vv, ii)
    sys.exit(0)

# ---------------------------------------------------------------- the measured ground
meta = json.load(open(os.path.join(SITE, "site%d.json" % SITE_IDX)))
GH = np.fromfile(os.path.join(SITE, "site%d.f32" % SITE_IDX), dtype=np.float32).reshape(meta["nx"], meta["ny"]) / 100.0
GX0, GU0, GS = meta["x0"] / 100.0, meta["y0"] / 100.0, meta["step"] / 100.0
DX, ZS = 0.0, 1.0
if SITE_IDX != 0:
    def _bil(G, x, u):
        fx = np.clip((np.asarray(x) - GX0) / GS, 0, meta["nx"] - 1.001); fu = np.clip((np.asarray(u) - GU0) / GS, 0, meta["ny"] - 1.001)
        i, j = fx.astype(int), fu.astype(int); a, b = fx - i, fu - j
        return G[i, j] * (1 - a) * (1 - b) + G[i + 1, j] * a * (1 - b) + G[i, j + 1] * (1 - a) * b + G[i + 1, j + 1] * a * b
    # the fit: site 0's face (x -12..1 m, u -5..3 m, under 22 m) against this one moved by DX and squashed by ZS, least mean difference
    m0 = json.load(open(os.path.join(SITE, "site0.json")))
    G0 = np.fromfile(os.path.join(SITE, "site0.f32"), dtype=np.float32).reshape(m0["nx"], m0["ny"]) / 100.0
    fx_, fu_ = np.meshgrid(np.arange(-12.0, 1.01, 0.5), np.arange(-5.0, 3.01, 1.0), indexing="ij")
    ref = _bil(G0, fx_, fu_)
    best = (1e9, 0.0, 1.0)
    for dx_ in np.arange(-8.0, 8.01, 0.25):
        for zs_ in np.arange(0.6, 1.61, 0.05):
            d = np.minimum(_bil(GH, fx_ + dx_, fu_) / zs_, 22.0) - np.minimum(ref, 22.0)
            e = float(np.mean(np.abs(d)))
            if e < best[0]: best = (e, float(dx_), float(zs_))
    DX, ZS = best[1], best[2]
    if "dx" in ARGS: DX = float(ARGS[ARGS.index("dx") + 1])
    if "zs" in ARGS: ZS = float(ARGS[ARGS.index("zs") + 1])
    print("FALLROCK site %d: fitted to site 0's face, mean difference %.2f m at dx %.2f, zs %.2f; using dx %.2f zs %.2f" % (SITE_IDX, best[0], best[1], best[2], DX, ZS))
    gi, gj = np.meshgrid(np.arange(meta["nx"]), np.arange(meta["ny"]), indexing="ij")
    GH = (_bil(GH, GX0 + gi * GS + DX, GU0 + gj * GS) / ZS).astype(np.float32)


def to_site(x, z):
    """design frame (m) to the site's own frame"""
    return x + DX, z * ZS


def ground(x, u):
    """the drawn ground's height (m over the river) at frame points (bilinear)"""
    fx = np.clip((np.asarray(x) - GX0) / GS, 0, meta["nx"] - 1.001)
    fu = np.clip((np.asarray(u) - GU0) / GS, 0, meta["ny"] - 1.001)
    i, j = fx.astype(int), fu.astype(int)
    a, b = fx - i, fu - j
    return (GH[i, j] * (1 - a) * (1 - b) + GH[i + 1, j] * a * (1 - b) + GH[i, j + 1] * (1 - a) * b + GH[i + 1, j + 1] * a * b)


# ---------------------------------------------------------------- the design (metres, the fall's frame)
# The water's way: the chute's floor (x, u, z, half width) from inside the cleft, over one step, through the throat to the lip
CH = [(-8.0, -1.2, 18.35, 0.62), (-6.7, -1.2, 17.95, 0.66), (-5.0, -1.25, 17.05, 0.68), (-3.35, -1.3, 16.15, 0.62),
      (-3.3, -1.3, 15.45, 0.66), (-1.6, -1.35, 14.75, 0.58), (-0.2, -1.4, 14.05, 0.78), (1.05, -1.4, 13.6, 1.05)]
LIP = CH[-1][:3]
SPRING = CH[1][:3]
BASIN = (2.5, -1.35, 7.45)     # the basin on the ledge the upper fall lands in (its water level)
LEDGE_TOP, LEDGE_FRONT = 7.95, 3.8
H = 0.1
X0, X1, U0, U1, Z0, Z1 = -14.0, 9.0, -10.5, 6.5, -3.6, 24.0
NX, NU, NZ = int(round((X1 - X0) / H)) + 1, int(round((U1 - U0) / H)) + 1, int(round((Z1 - Z0) / H)) + 1
xs = X0 + np.arange(NX) * H
us = U0 + np.arange(NU) * H
zs = Z0 + np.arange(NZ) * H
PX, PU, PZ = np.meshgrid(xs.astype(np.float32), us.astype(np.float32), zs.astype(np.float32), indexing="ij")
print("FALLROCK grid %d x %d x %d" % (NX, NU, NZ))


def unit(v):
    v = np.asarray(v, dtype=np.float64)
    return v / np.linalg.norm(v)


def planes_sdf(planes):
    """a convex block: the intersection of half-spaces n.p <= o"""
    d = None
    for n, o in planes:
        n = np.asarray(n, dtype=np.float64); L = np.linalg.norm(n); n = n / L; o = o / L
        v = (n[0] * PX + n[1] * PU + n[2] * PZ - np.float32(o)).astype(np.float32)
        d = v if d is None else np.maximum(d, v)
    return d


def through(n, p):
    n = np.asarray(n, dtype=np.float64)
    return (n, float(np.dot(n, p)))


def smin(a, b, k):
    h = np.clip(0.5 + 0.5 * (b - a) / k, 0.0, 1.0)
    return (b * (1 - h) + a * h - k * h * (1 - h)).astype(np.float32)


def smax(a, b, k):
    return -smin(-a, -b, k)


def wob(n, amount):
    return unit(np.asarray(n, dtype=np.float64) + RNG.normal(0, amount, 3))


def ss(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3 - 2 * t)


# 1. The drawn ground as a distance field (OpenVDB, from the measured heights as a closed solid), so the rock can hug the cliff
TX0, TX1, TU0, TU1 = -22.0, 16.0, -16.0, 12.0
ti = np.arange(int((TX0 - GX0) / GS), int((TX1 - GX0) / GS) + 1)
tj = np.arange(int((TU0 - GU0) / GS), int((TU1 - GU0) / GS) + 1)
TI, TJ = np.meshgrid(ti, tj, indexing="ij")
top = np.stack([GX0 + TI * GS, GU0 + TJ * GS, GH[TI, TJ]], axis=-1).reshape(-1, 3)
bot = top.copy(); bot[:, 2] = -14.0
na, nb = len(ti), len(tj)
pts_t = np.concatenate([top, bot]).astype(np.float32)
quads = []
idx = np.arange(na * nb).reshape(na, nb)
q = np.stack([idx[:-1, :-1], idx[:-1, 1:], idx[1:, 1:], idx[1:, :-1]], axis=-1).reshape(-1, 4)
quads.append(q); quads.append(q[:, ::-1] + na * nb)
for edge in (idx[0, :], idx[:, -1], idx[-1, ::-1], idx[::-1, 0]):
    e = np.asarray(edge)
    quads.append(np.stack([e[1:], e[:-1], e[:-1] + na * nb, e[1:] + na * nb], axis=-1))
quads = np.concatenate(quads).astype(np.uint32)
tgrid = vdb.FloatGrid.createLevelSetFromPolygons(pts_t, quads=quads, transform=vdb.createLinearTransform(voxelSize=H), halfWidth=28.0)
T = np.zeros((NX, NU, NZ), dtype=np.float32)
tgrid.copyToArray(T, ijk=(int(round(X0 / H)), int(round(U0 / H)), int(round(Z0 / H))))
# (the solid's winding may come out either way: inside must be negative, under the ground)
if T[int((-10 - X0) / H), int((0 - U0) / H), int((5 - Z0) / H)] > 0:
    T = -T
print("FALLROCK ground field: %.2f under the slope, %.2f over the pool" % (T[int((-10 - X0) / H), int((0 - U0) / H), int((5 - Z0) / H)], T[int((6 - X0) / H), int((0 - U0) / H), int((3 - Z0) / H)]))


# 2. How far the rock stands out of the drawn cliff: about half a metre over the wall round the falls and along the chute (more at
# the chute's walls), sinking under the drawn ground at the piece's edges, so it grows out of the cliff with no seam
def line_dist(px, pu, line):
    """distance in plan to a polyline of (x, u)"""
    best = np.full(px.shape, 1e9, dtype=np.float32)
    for (ax, au), (bx_, bu_) in zip(line[:-1], line[1:]):
        dx, du = bx_ - ax, bu_ - au
        L2 = dx * dx + du * du
        t = np.clip(((px - ax) * dx + (pu - au) * du) / L2, 0, 1)
        best = np.minimum(best, np.sqrt((px - ax - t * dx) ** 2 + (pu - au - t * du) ** 2))
    return best


plan = [(-9.5, -1.2)] + [(c[0], c[1]) for c in CH[1:]] + [(1.6, -1.4)]
dl = line_dist(PX, PU, plan)
# (only on the steep wall itself: on the gentle slope over it a thin sheet of rock broke through the grass in flakes)
gz_ = np.gradient(T, H, axis=2)
steep = (1 - ss(0.45, 0.75, gz_)).astype(np.float32)
del gz_
wall = (0.55 * steep * ss(-8.2, -5.6, PU) * (1 - ss(2.6, 5.0, PU)) * (1 - ss(13.0, 16.0, PZ)) * ss(-9.0, -5.0, PX)) - 0.45
gully = (0.55 + 0.6 * np.exp(-((dl - 1.4) / 1.1) ** 2)) * (1 - ss(3.2, 5.6, dl)) * ss(-12.0, -9.5, PX) * ss(11.0, 13.0, PZ) - 0.45
proud = np.maximum(wall, gully).astype(np.float32)
del dl, wall, gully
M = (T - proud).astype(np.float32)
M = np.maximum(M, -(proud + 0.12))   # (where it is well under the ground, no rock: the hidden part of the field stays empty)

blocks = []
# 3. The ledge (lower tier): stands out of the foot of the wall to LEDGE_FRONT; its face leans in below the rim so the strands fall
# free; its sides turn back into the cliff
blocks.append(planes_sdf([
    through(wob((1, 0, -0.12), 0.02), (LEDGE_FRONT, 0, LEDGE_TOP)),
    through(wob((0.06, 0.02, 1), 0.02), (0, 0, LEDGE_TOP)),
    through((-1, 0, 0), (-4.0, 0, 0)),
    through(wob((-0.5, -1, 0.15), 0.04), (1.2, -5.5, 0)),
    through(wob((0.45, 1, 0.3), 0.04), (1.0, 2.5, 6.0)),
    through((0, 0, -1), (0, 0, -3.2)),
    through(wob((0.75, -0.65, 0.3), 0.04), (LEDGE_FRONT - 0.6, -4.3, LEDGE_TOP)),
    through(wob((0.75, 0.6, 0.3), 0.04), (LEDGE_FRONT - 0.5, 1.6, LEDGE_TOP)),
]))
# a lower step north of the ledge, and the ledge's foot spreading into the pool
blocks.append(planes_sdf([
    through(wob((1, 0.2, -0.05), 0.03), (2.4, 2.4, 0)),
    through(wob((0.15, 0.1, 1), 0.03), (0, 2.4, 4.4)),
    through((-1, 0, 0), (-3.0, 0, 0)),
    through(wob((0, -1, 0.2), 0.04), (0, 1.0, 0)),
    through(wob((0.35, 1, 0.45), 0.04), (0, 3.9, 2.0)),
    through((0, 0, -1), (0, 0, -3.2)),
]))
blocks.append(planes_sdf([
    through(wob((1, 0, 0.6), 0.03), (4.5, 0, 0.4)),
    through(wob((0, 0, 1), 0.03), (0, 0, 1.0)),
    through((-1, 0, 0), (-1.0, 0, 0)),
    through(wob((-0.2, -1, 0.4), 0.03), (0, -5.7, 0)),
    through(wob((0.2, 1, 0.4), 0.03), (0, 3.0, 0)),
    through((0, 0, -1), (0, 0, -3.2)),
]))
# 4. The headwall the spring comes out of: a jutting block high on the slope, its back deep in it
blocks.append(planes_sdf([
    through(wob((1, 0, 0.1), 0.03), (-6.3, 0, 19.0)),
    through(wob((0.45, 0, 1), 0.04), (-7.6, 0, 21.4)),
    through((-1, 0, 0), (-12.5, 0, 0)),
    through(wob((-0.2, -1, 0.2), 0.04), (0, -4.3, 0)),
    through(wob((-0.2, 1, 0.2), 0.04), (0, 2.0, 0)),
    through((0, 0, -1), (0, 0, 14.0)),
    through(wob((0.6, -0.6, 0.45), 0.05), (-6.6, -3.6, 20.8)),
    through(wob((0.6, 0.6, 0.45), 0.05), (-6.6, 1.4, 20.8)),
]))
# 5. two low stones in the pool, sunk to their shoulders
for c, r in (((6.4, -5.0, -0.35), (1.1, 0.9, 0.8)), ((6.9, 2.4, -0.5), (0.9, 0.8, 0.75))):
    pl = []
    for k in range(9):
        n = unit(RNG.normal(0, 1, 3) * np.array([1, 1, 0.6]) + np.array([0, 0, 0.25]))
        pl.append((n, float(np.dot(n, c)) + float(np.sqrt((n[0] * r[0]) ** 2 + (n[1] * r[1]) ** 2 + (n[2] * r[2]) ** 2))))
    pl.append(((0, 0, -1), 3.2))
    blocks.append(planes_sdf(pl))


# 6. The chute: its solid hull (walls 1.1 m thick, standing 1.1-1.4 m over the water) melted in, then the channel cut out
WALL_H = {-8.0: 1.15, -6.7: 1.1, -5.0: 1.0, -3.3: 0.85, -1.6: 0.6, -0.2: 0.35}


def chute(walls):
    d = None
    for a, b in zip(CH[:-1], CH[1:]):
        if abs(b[0] - a[0]) < 0.2:
            continue
        t = unit((b[0] - a[0], 0, b[2] - a[2]))
        nf = unit((t[2], 0, -t[0]))
        if nf[2] > 0: nf = -nf
        um = (a[1] + b[1]) / 2
        grow = 2.2 if walls else 0.0   # (the walls are ridges: 2.2 m thick at the water's level, leaning in to about 0.6 m at their tops)
        seg = [through(nf, (a[0], 0, a[2] - (3.5 if walls else 0.0))),
               through((-1, 0, 0), (min(a[0], b[0]) - 0.12, 0, 0)),
               through((1, 0, 0), (max(a[0], b[0]) + 0.12, 0, 0)),
               through(-nf, (a[0], 0, a[2] + (WALL_H.get(a[0], 1.0) if walls else 6.0)))]
        for s in (-1, 1):
            pa = np.array([a[0], um + s * (a[3] + grow), a[2]]); pb = np.array([b[0], um + s * (b[3] + grow), b[2]])
            al = pb - pa
            lean = 0.8 if walls else -0.45
            nx = -(s * al[1] + lean * al[2]) / al[0]
            seg.append(through(unit((nx, s, lean)) if not walls else wob((nx, s, lean), 0.08), pa))
        v = planes_sdf(seg)
        d = v if d is None else np.minimum(d, v)
    return d


hull = chute(True)
# (the hull ends under the lip with an undercut: the water leaves the rock there and falls free)
hull = np.maximum(hull, planes_sdf([through(unit((1, 0, -0.35)), (LIP[0] + 0.1, 0, LIP[2]))]))
lipcurve = (np.sqrt((PX - (LIP[0] - 1.6)) ** 2 + ((PU - LIP[1]) * 0.8) ** 2) - 1.75).astype(np.float32)   # (the middle juts 10-20 cm past the sides)
hull = np.maximum(hull, np.where((PZ > LIP[2] - 1.5) & (PX > LIP[0] - 1.6), lipcurve, -1.0).astype(np.float32))
blocks.append(hull)
del hull
for b in blocks:
    M = smin(M, b, 0.4)
del blocks
C = chute(False)
M = smax(M, -C, 0.2)
# the basin on the ledge: a rounded hollow, and the two notches its water spills through
bx, bu, bz = BASIN
basin = ((np.sqrt(((PX - bx) / 1.35) ** 2 + ((PU - bu) / 1.75) ** 2 + ((PZ - (bz + 0.25)) / 0.55) ** 2) - 1.0) * 0.55).astype(np.float32)
M = smax(M, -basin, 0.15)
# (2026-12-09, agent lights: from the pool at 5 m the wide strand started at a straight edge, the flat sill of its notch meeting the ledge's
# front in a ruler-straight corner.) Each notch's floor is now worn: lower in its middle (the water has cut it), wavering along its length
# at two unrelated sizes, and it rolls over the ledge's front as a rounded lip (a bullnose 24-40 cm in radius, its own radius wavering),
# set back in the middle so the lip is a shallow bay in plan; under it a groove worn down the face fades out 1.5 m lower. The chisel's flat
# cells and the bedding grooves keep off the lip (LIPZONE), or they would cut it straight again.
NOTCHES = ((-3.0, -1.05, 7.58, 0.10), (0.25, 0.95, 7.63, 0.06))   # (u from, u to, the sill's height at its sides, how much lower its middle is worn)


def notch_lip(u, u_lo, u_hi, z_lip, dip):
    """the worn lip at u (numpy or float): its height, how far out its front stands (x) and the bullnose's radius"""
    uc, hw = (u_lo + u_hi) / 2, (u_hi - u_lo) / 2
    a = np.clip(1 - ((u - uc) / hw) ** 2, 0, 1)
    zl = z_lip - dip * a + 0.035 * np.sin(u * 4.1 + 1.3) + 0.02 * np.sin(u * 9.7 + 0.4)
    xf = 3.74 - 0.16 * a + 0.05 * np.sin(u * 5.3 + 0.7)
    r = 0.32 + 0.08 * np.sin(u * 3.3 + 2.0)
    return zl, xf, r


LIPZONE = np.zeros(M.shape, dtype=np.float32)
for u_lo, u_hi, z_lip, dip in NOTCHES:
    zl, xf, r = notch_lip(PU, u_lo, u_hi, z_lip, dip)
    qx, qz = PX - (xf - r), PZ - (zl - r)
    quad = (np.sqrt(np.maximum(qx, 0) ** 2 + np.maximum(qz, 0) ** 2) + np.minimum(np.maximum(qx, qz), 0) - r).astype(np.float32)
    sides = planes_sdf([through(unit((0, -1, -0.35)), (0, u_lo, z_lip)), through(unit((0, 1, -0.35)), (0, u_hi, z_lip))])
    notch = np.maximum(np.maximum(2.0 - PX, sides), -quad).astype(np.float32)
    M = smax(M, -notch, 0.12)
    uc, hw = (u_lo + u_hi) / 2, (u_hi - u_lo) / 2
    near_lip = (1 - ss(0.45, 0.9, np.sqrt((PX - xf) ** 2 + (PZ - zl) ** 2))) * (1 - ss(hw, hw + 0.45, np.abs(PU - uc)))
    LIPZONE = np.maximum(LIPZONE, near_lip.astype(np.float32))
    del zl, xf, r, qx, qz, quad, sides, notch, near_lip
# the hollow behind the upper fall (the water drops in front of a shaded recess) and the spring's cleft
alcove = planes_sdf([through((-1, 0, 0), (-0.6, 0, 0)), through(unit((0, -1, 0.2)), (0, -2.85, 0)), through(unit((0, 1, 0.2)), (0, 0.1, 0)),
                     through((0, 0, -1), (0, 0, LEDGE_TOP + 0.3)), through(unit((0.4, 0, 1)), (0.5, 0, 12.5))])
M = smax(M, -alcove, 0.3)
cleft = planes_sdf([through((-1, 0, 0), (-9.5, 0, 0)), through(wob((0, -1, 0.35), 0.06), (0, -1.95, SPRING[2])), through(wob((0, 1, 0.35), 0.06), (0, -0.45, SPRING[2])),
                    through((0, 0, -1), (0, 0, SPRING[2] - 0.2)), through(wob((0.5, 0, 1), 0.08), (-6.3, 0, SPRING[2] + 1.6))])   # (a wedge, narrowing upward)
M = smax(M, -cleft, 0.15)
M = np.maximum(M, np.maximum.reduce([X0 + 0.3 - PX, PX - (X1 - 0.3), U0 + 0.3 - PU, PU - (U1 - 0.3), Z0 + 0.3 - PZ, PZ - (Z1 - 0.3)]).astype(np.float32))
print("FALLROCK carved")
# ---------------------------------------------------------------- sampling helpers
def sample(F, p):
    """trilinear sample of a grid field at points p (N x 3, metres)"""
    f = (p - np.array([X0, U0, Z0])) / H
    f = np.clip(f, 0, np.array([NX, NU, NZ]) - 1.001)
    i = f.astype(int); a = f - i
    out = np.zeros(len(p), dtype=np.float64)
    for dx in (0, 1):
        for du in (0, 1):
            for dz in (0, 1):
                w = (a[:, 0] if dx else 1 - a[:, 0]) * (a[:, 1] if du else 1 - a[:, 1]) * (a[:, 2] if dz else 1 - a[:, 2])
                out += w * F[i[:, 0] + dx, i[:, 1] + du, i[:, 2] + dz]
    return out


def grad(F, p):
    e = 0.15
    g = np.stack([(sample(F, p + np.array([e, 0, 0])) - sample(F, p - np.array([e, 0, 0]))),
                  (sample(F, p + np.array([0, e, 0])) - sample(F, p - np.array([0, e, 0]))),
                  (sample(F, p + np.array([0, 0, e])) - sample(F, p - np.array([0, 0, e])))], axis=1)
    return g / np.maximum(np.linalg.norm(g, axis=1, keepdims=True), 1e-6)


# ---------------------------------------------------------------- chiselling
CELL = np.array([2.3, 2.3, 1.15])   # (strata: cells flatter than they are wide)
gi = [np.arange(int(np.floor((lo - 1) / c)), int(np.ceil((hi + 1) / c)) + 1) for lo, hi, c in ((X0, X1, CELL[0]), (U0, U1, CELL[1]), (Z0, Z1, CELL[2]))]
LI, LJ, LK = np.meshgrid(*gi, indexing="ij")
lat = np.stack([LI.ravel(), LJ.ravel(), LK.ravel()], axis=1)
seeds = (lat + 0.5 + RNG.uniform(-0.4, 0.4, lat.shape)) * CELL
q = seeds.copy()
for _ in range(4):
    q = q - sample(M, q)[:, None] * grad(M, q)
okk = np.abs(sample(M, q)) < 0.08
nq = grad(M, q) + RNG.normal(0, 0.2, (len(q), 3))
nq[:, 2] += np.where(nq[:, 2] > 0.5, 0.6, 0.0)   # (up-facing cells come out flat: ledges)
nq /= np.linalg.norm(nq, axis=1, keepdims=True)
# how far each cell is cut back: little in the water's way (worn smooth), more on the faces
in_water = sample(C, q) < 0.12
in_water |= np.sqrt(((q[:, 0] - bx) / 1.6) ** 2 + ((q[:, 1] - bu) / 2.0) ** 2 + ((q[:, 2] - bz) / 0.9) ** 2) < 1.0
depth = np.where(in_water, 0.03, RNG.uniform(0.1, 0.3, len(q)))
print("FALLROCK %d facet cells (of %d)" % (int(okk.sum()), len(q)))

F = M.copy()
bi = np.nonzero(np.abs(M) < 0.8)
P = np.stack([xs[bi[0]], us[bi[1]], zs[bi[2]]], axis=1)
cell = np.floor(P / CELL).astype(int)
best = np.full(len(P), 1e9); bidx = np.zeros(len(P), dtype=np.int64)
best2 = np.full(len(P), 1e9); bidx2 = np.zeros(len(P), dtype=np.int64)
n1, n2 = len(gi[1]), len(gi[2])
for dx in (-1, 0, 1):
    for du in (-1, 0, 1):
        for dz in (-1, 0, 1):
            kk = cell + np.array([dx, du, dz])
            valid = (kk[:, 0] >= gi[0][0]) & (kk[:, 0] <= gi[0][-1]) & (kk[:, 1] >= gi[1][0]) & (kk[:, 1] <= gi[1][-1]) & (kk[:, 2] >= gi[2][0]) & (kk[:, 2] <= gi[2][-1])
            ii = np.where(valid, (kk[:, 0] - gi[0][0]) * (n1 * n2) + (kk[:, 1] - gi[1][0]) * n2 + (kk[:, 2] - gi[2][0]), 0)
            dd = np.where(valid, np.sum(((P - seeds[ii]) / CELL) ** 2, axis=1), 1e9)
            take = dd < best
            take2 = ~take & (dd < best2)
            best2 = np.where(take, best, np.where(take2, dd, best2)); bidx2 = np.where(take, bidx, np.where(take2, ii, bidx2))
            best = np.where(take, dd, best); bidx = np.where(take, ii, bidx)
# (round 4: a hard switch between two cells' planes left voxel sawteeth along every facet edge; now the two nearest cells' cuts are
# blended over a narrow band either side of their border, so an edge is a crisp crease, not a staircase)
m0 = M[bi]
def cell_cut(idx):
    plane = np.sum((P - q[idx]) * nq[idx], axis=1) + depth[idx]
    return np.where(okk[idx], np.maximum(m0, np.minimum(plane, m0 + 0.5)), m0)
c1, c2 = cell_cut(bidx), cell_cut(bidx2)
gap = np.sqrt(best2) - np.sqrt(best)   # (in cell units: 0 on the border)
w = 0.5 + 0.5 * np.clip(gap / 0.12, 0, 1)
lz = LIPZONE[bi]
F[bi] = ((c1 * w + c2 * (1 - w)) * (1 - lz) + m0 * lz).astype(np.float32)   # (2026-12-09: no flat cells on the notches' rounded lips)
# strata: shallow grooves along the bedding every 0.7-1.1 m, wavering, never in the water's way (big flat faces read as layered stone)
zb = P[:, 2] + 0.25 * np.sin(P[:, 0] * 0.43 + P[:, 1] * 0.31) + 0.18 * np.sin(P[:, 1] * 0.9 - P[:, 0] * 0.2)
ph = zb / 0.9 + 0.3 * np.sin(P[:, 0] * 0.17 + 1.3)
tri_w = 1 - np.abs(2 * (ph - np.floor(ph)) - 1)
groove = np.clip((tri_w - 0.82) / 0.18, 0, 1) ** 1.5 * (0.035 + 0.035 * (0.5 + 0.5 * np.sin(P[:, 1] * 0.6 + P[:, 0] * 0.35)))
dryv = C[bi] > 0.25
F[bi] = F[bi] + (np.where(dryv, groove, 0.0) * (1 - lz)).astype(np.float32)   # (nor straight grooves along them)
del P, cell, best, bidx, best2, bidx2, c1, c2, gap, w, m0, zb, ph, tri_w, groove, dryv, lz
# (round 4: the 10 cm grid cannot hold a knife edge: the mesher left sawteeth along the sharpest facet edges. A soft blur of about one
# voxel rounds every edge to a 10-15 cm bevel the grid can draw, and takes off flakes too thin to be stone)
for _ in range(2):
    for ax in range(3):
        F = (0.25 * np.roll(F, 1, axis=ax) + 0.5 * F + 0.25 * np.roll(F, -1, axis=ax)).astype(np.float32)
print("FALLROCK chiselled")
# ---------------------------------------------------------------- the mesh
grid = vdb.FloatGrid(background=1.0)
grid.copyFromArray(F)
pts, tris, quads = grid.convertToPolygons(isovalue=0.0, adaptivity=0.05)
V = np.asarray(pts, dtype=np.float64) * H + np.array([X0, U0, Z0])
faces = [list(t) for t in np.asarray(tris)] + [list(f) for f in np.asarray(quads)]
print("FALLROCK raw mesh %d verts %d faces" % (len(V), len(faces)))

me = bpy.data.meshes.new("FallRock")
me.from_pydata(V.tolist(), [], faces)
me.update()
ob = bpy.data.objects.new("FallRock", me)
bpy.context.scene.collection.objects.link(ob)
bpy.context.view_layer.objects.active = ob
ob.select_set(True)
bm = bmesh.new(); bm.from_mesh(me)
bmesh.ops.triangulate(bm, faces=bm.faces[:])
bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.002)
bm.to_mesh(me); bm.free()
# faces point out of the rock (the field rises outward)
cen = np.array([sum((me.vertices[v].co for v in p.vertices), __import__("mathutils").Vector()) / 3 for p in me.polygons[:2000]])
fn = np.array([p.normal for p in me.polygons[:2000]])
outward = np.mean(np.sum(fn * grad(F, cen), axis=1))
if outward < 0:
    for p in me.polygons: p.flip()
    me.update()
print("FALLROCK faces outward (%.2f before)" % outward)
tri_now = len(me.polygons)
if tri_now > TARGET_TRIS:
    mod = ob.modifiers.new("dec", "DECIMATE"); mod.ratio = TARGET_TRIS / tri_now
    bpy.ops.object.modifier_apply(modifier="dec")
me = ob.data
bm = bmesh.new(); bm.from_mesh(me)
bmesh.ops.triangulate(bm, faces=bm.faces[:])
# (drop slivers and anything that floats free: only the biggest piece and pieces of 500 corners or more stay. 2026-12-09: this was
# only a comment until now, so a 40 cm lump the mesher left loose on the cliff right of the lip (frame 1.8, -6.6, 12.7 m) showed as a
# small pale "jug" in low sun, solid in FallCol0 too, and a 20 cm sliver sat in the spring's cleft)
bm.verts.ensure_lookup_table()
seen = set(); pieces = []
for v0 in bm.verts:
    if v0.index in seen:
        continue
    stack = [v0]; seen.add(v0.index); comp = []
    while stack:
        v = stack.pop(); comp.append(v)
        for e in v.link_edges:
            o = e.other_vert(v)
            if o.index not in seen:
                seen.add(o.index); stack.append(o)
    pieces.append(comp)
pieces.sort(key=len, reverse=True)
loose = [p for p in pieces[1:] if len(p) < 500]
for p in loose:
    c = sum((v.co for v in p), __import__("mathutils").Vector()) / len(p)
    print("FALLROCK dropped a loose piece: %d corners at %.2f %.2f %.2f" % (len(p), c.x, c.y, c.z))
bmesh.ops.delete(bm, geom=[v for p in loose for v in p], context="VERTS")
print("FALLROCK %d pieces, %d dropped" % (len(pieces), len(loose)))
bm.to_mesh(me); bm.free()
me.set_sharp_from_angle(angle=math.radians(38))
me.update()
print("FALLROCK final %d triangles" % len(me.polygons))

# ---------------------------------------------------------------- vertex data and export
nv = len(me.vertices)
co = np.zeros(nv * 3); me.vertices.foreach_get("co", co); co = co.reshape(-1, 3)
loops_v = np.zeros(len(me.loops), dtype=np.int64); me.loops.foreach_get("vertex_index", loops_v)
cn = np.array([c.vector[:] for c in me.corner_normals])
# per vertex: rock amount and shade
vn = grad(F, co)
occ = np.zeros(nv)
for dist, w in ((0.25, 0.35), (0.6, 0.3), (1.2, 0.2), (2.4, 0.15)):
    occ += w * np.clip((dist - sample(F, co + vn * dist)) / dist, 0, 1)
up_open = np.clip((sample(F, co + np.array([0, 0, 1.5])) ) / 1.5, 0, 1)   # (something over it within 1.5 m: shaded)
shade = np.clip(1.25 * occ + 0.35 * (1 - up_open), 0, 0.9)
inside_cleft = sample(cleft, co) < 0.05
shade = np.where(inside_cleft, np.maximum(shade, 0.7), shade)
mossn = np.clip((vn[:, 2] - 0.7) / 0.2, 0, 1)
noise = 0.5 + 0.5 * np.sin(co[:, 0] * 1.7 + np.sin(co[:, 1] * 1.3) * 2.0) * np.cos(co[:, 1] * 1.1 - co[:, 2] * 0.7)
dry = (sample(C, co) > 0.6) & (co[:, 2] > 1.2) & (np.sqrt(((co[:, 0] - bx) / 1.8) ** 2 + ((co[:, 1] - bu) / 2.2) ** 2) > 1.0)
rock = 1.0 - np.where(dry, 0.75 * mossn * np.clip(noise * 1.4 - 0.2, 0, 1), 0.0)
# corners: one vertex per position and normal
key = {}
outv = []; outi = []
for li in range(len(me.loops)):
    v = int(loops_v[li]); n = cn[li]
    k = (v, int(round(n[0] * 50)), int(round(n[1] * 50)), int(round(n[2] * 50)))
    idx = key.get(k)
    if idx is None:
        idx = len(outv); key[k] = idx
        ns = np.array([n[0], n[1], n[2] / ZS]); ns /= np.linalg.norm(ns)
        outv.append(((co[v][0] + DX) * 100, co[v][1] * 100, co[v][2] * ZS * 100, ns[0], ns[1], ns[2], rock[v], shade[v]))
    outi.append(idx)
# (the game's front faces wind the other way: a triangle's cross product points into the rock, as the drawn ground's)
tri = np.array(outi, dtype=np.int32).reshape(-1, 3)[:, [0, 2, 1]]
os.makedirs(os.path.dirname(OUT_BIN), exist_ok=True)
with open(OUT_BIN, "wb") as f:
    f.write(b"JFR1")
    f.write(np.array([len(outv), tri.size], dtype=np.int32).tobytes())
    f.write(np.array(outv, dtype=np.float32).tobytes())
    f.write(tri.astype(np.int32).tobytes())
print("FALLROCK wrote %s: %d vertices, %d triangles, %.1f MB" % (OUT_BIN, len(outv), len(tri), os.path.getsize(OUT_BIN) / 1e6))
write_collision(np.array(outv, dtype=np.float32)[:, :3], tri)
lo, hi = co.min(axis=0), co.max(axis=0)
print("FALLROCK bounds x %.1f..%.1f u %.1f..%.1f z %.1f..%.1f" % (lo[0], hi[0], lo[1], hi[1], lo[2], hi[2]))


# ---------------------------------------------------------------- the water
def fall_path(x, u, z, vh, hw0, hw1, stop_z, vz=0.0):
    """a free fall from (x, z) at vh m/s along x (and vz m/s up), until it meets the rock or stop_z"""
    out = []
    t = 0.0
    while True:
        t += 0.05
        xx = x + vh * t; zz = z + vz * t - 4.9 * t * t
        fr = min(1.0, (z - zz) / max(z - stop_z, 0.1))
        hit = zz <= stop_z or (t > 0.2 and sample(F, np.array([[xx, u, zz]]))[0] < 0.0)
        out.append((xx, u, max(zz, stop_z), hw0 + (hw1 - hw0) * fr))
        if hit:
            return out


LIFT = 0.08
sheets = []
# Each sheet's points carry how much water is there (times its share): thin, glassy water in the chute, white over its step and the
# lip, full where it falls.
# the chute and the upper fall: one sheet from inside the cleft, down the chute (over its step), over the lip and down to the basin
run = [(CH[0][0] + 0.5, CH[0][1], CH[0][2] - 0.2 + LIFT, 0.5)]
ral = [0.0]
for k, (x, u, z, hw) in enumerate(CH[1:], 1):
    if k == 4:   # (the step: the water curls over its edge and lands 30 cm on, white)
        run.append((x + 0.1, u, z + 0.42 + LIFT, hw - 0.1)); ral.append(0.85)
        nx_, nz_ = CH[5][0], CH[5][2]
        z3 = z + (nz_ - z) * 0.3 / (nx_ - x)
        run.append((x + 0.3, u, z3 + LIFT, hw - 0.1)); ral.append(0.8)
        continue
    run.append((x, u, z + LIFT, hw - 0.12)); ral.append(0.32)
run[-1] = (LIP[0] - 0.05, LIP[1], LIP[2] + LIFT, 0.78); ral[-1] = 0.85
upper = fall_path(LIP[0] - 0.05, LIP[1], LIP[2] + LIFT, 1.45, 0.78, 1.2, BASIN[2])
sheets.append(dict(u=LIP[1], share=0.95, uoff=0.0, bow=32.0, endz=BASIN[2], pts=run + upper, al=ral + [1.0] * len(upper), lip=len(run)))
# a thinner veil in front of the upper fall, a little wider, another pattern
veil = [(LIP[0], LIP[1], LIP[2] + LIFT + 0.03, 0.72)] + fall_path(LIP[0], LIP[1], LIP[2] + LIFT + 0.03, 1.6, 0.74, 1.35, BASIN[2])
sheets.append(dict(u=LIP[1], share=0.42, uoff=7.31, bow=22.0, endz=BASIN[2], pts=veil, al=[0.3] + [1.0] * (len(veil) - 1), lip=1))
# the two strands from the ledge's notches into the pool, each with a wider, thinner veil of its own
# (2026-12-09) Each strand runs over its notch's worn floor, then hugs the rounded lip (NOTCHES above) for 60 degrees of it, where it is
# too fast for the curve and leaves along its tangent (about 1.25 m/s), so from below the water is seen pouring round a lip, not
# starting at an edge.
for (uc, hw, share, uoff), (u_lo, u_hi, z_lip, dip) in zip(((-2.0, 0.9, 0.95, 3.77), (0.6, 0.32, 0.85, 1.93)), NOTCHES):
    zl, xf, rr = (float(v) for v in notch_lip(uc, u_lo, u_hi, z_lip, dip))
    head = [(BASIN[0] + 0.3, uc, BASIN[2] + 0.06, hw * 0.9), (xf - rr - 0.25, uc, zl + LIFT, hw)]
    al = [0.0, 0.7]
    for th in (20.0, 40.0, 60.0):
        s_, c_ = math.sin(math.radians(th)), math.cos(math.radians(th))
        head.append((xf - rr + (rr + LIFT) * s_, uc, zl - rr + (rr + LIFT) * c_, hw * (1.0 + 0.02 * th / 60.0))); al.append(0.75 + 0.25 * th / 60.0)
    x6, _, z6, _ = head[-1]
    fall = fall_path(x6, uc, z6, 0.62, hw * 1.02, hw * 1.6, -0.3, vz=-1.08)
    sheets.append(dict(u=uc, share=share, uoff=uoff, bow=10.0 + 22 * hw, endz=0.0, pts=head + fall, al=al + [1.0] * len(fall), lip=2))
    vhead = [(xf - rr - 0.1, uc, zl + LIFT + 0.02, hw * 1.05)]
    for th in (30.0, 60.0):
        s_, c_ = math.sin(math.radians(th)), math.cos(math.radians(th))
        vhead.append((xf - rr + (rr + LIFT + 0.02) * s_, uc, zl - rr + (rr + LIFT + 0.02) * c_, hw * 1.08))
    fv = fall_path(vhead[-1][0], uc, vhead[-1][2], 0.75, hw * 1.12, hw * 2.1, -0.3, vz=-1.2)
    sheets.append(dict(u=uc, share=0.3, uoff=uoff + 5.13, bow=18.0 + 22 * hw, endz=0.0, pts=vhead + fv, al=[0.0] + [1.0] * (len(vhead) - 1 + len(fv)), lip=1))
pads = [("foam", BASIN[0] - 0.05, BASIN[1], BASIN[2] + 0.02, 1.05, 0.15), ("spray", BASIN[0] + 0.1, BASIN[1], BASIN[2], 1.5, 1.0),
        ("foam", LEDGE_FRONT + 1.4, -1.2, 0.0, 2.7, 1.6), ("spray", LEDGE_FRONT + 1.35, -1.3, 0.0, 3.4, 1.9), ("mist", LEDGE_FRONT + 1.5, -1.0, 0.0, 6.5, 0)]

with open(OUT_CSV, "w", newline="\n") as f:
    f.write("# The waterfall's set piece (Tools/fall_rock.py; do not edit by hand). cm, in the fall's frame: x along the river's down from\n")
    f.write("# the foot, u across, z over the river. sheet: u, share, uoff, bow, endz, v0, then x,u,z,halfwidth,amount per point (v0: the arc where\n")
    f.write("# it leaves its lip). foam: x,u,z,radius,stretch. spray: x,u,z,height,radius. mist: x,u,z,radius. check: x,u,ground z.\n")
    for s in sheets:
        arc = 0.0; v0 = 0.0
        for k in range(1, len(s["pts"])):
            a, b = s["pts"][k - 1], s["pts"][k]
            arc += math.dist((a[0], a[2]), (b[0], b[2]))
            if k == s["lip"] - 1: v0 = arc
        row = ["sheet", "%.1f" % (s["u"] * 100), "%.2f" % s["share"], "%.2f" % s["uoff"], "%.1f" % s["bow"], "%.1f" % (s["endz"] * ZS * 100), "%.1f" % (v0 * 100)]
        arc = 0.0
        for k, ((x, u, z, hw), al) in enumerate(zip(s["pts"], s["al"])):
            if k: arc += math.dist((s["pts"][k - 1][0], s["pts"][k - 1][2]), (x, z))
            # (once it falls free its sides wander at two lengths, so a strand never has ruler edges. 2026-12-09: the upper fall's
            # shoulders looked boxy at 20 m: both sides swelled together by up to 21% a metre or two under the lip, a narrow neck stepping
            # out to a wider body. Now each side wanders on its own, by a third of that, and eases in over the first 3 m of the fall, so
            # the sheet widens evenly as it falls and its two edges never mirror each other.)
            ramp = float(ss(0.4, 3.0, arc - v0))
            wl = 1.0 + ramp * (0.06 * math.sin(arc / 2.1 + s["uoff"]) + 0.035 * math.sin(arc / 0.83 + 2.0 * s["uoff"] + 1.1))
            wr = 1.0 + ramp * (0.06 * math.sin(arc / 1.7 + 1.9 * s["uoff"] + 2.3) + 0.035 * math.sin(arc / 0.67 + s["uoff"] + 0.4))
            uu, hh = u + hw * (wr - wl) / 2, hw * (wl + wr) / 2
            row += ["%.1f" % ((x + DX) * 100), "%.1f" % (uu * 100), "%.1f" % (z * ZS * 100), "%.1f" % (hh * 100), "%.2f" % al]
        f.write(",".join(row) + "\n")
    for kind, x, u, z, a, b in pads:
        f.write("%s,%.1f,%.1f,%.1f,%.1f,%.2f\n" % (kind, (x + DX) * 100, u * 100, z * ZS * 100, a * 100, b if kind == "foam" else b * 100))
    for x, u in ((-12, -6), (-12, 4), (-8, -1), (-5, -6), (-5, 4), (-2, -6), (-2, 4), (0, -6), (2, 4), (5, -7), (8, 4), (-15, -1)):
        f.write("check,%.0f,%.0f,%.1f\n" % ((x + DX) * 100, u * 100, float(ground(np.array([x]), np.array([u]))[0]) * ZS * 100))
    # (2026-12-09) the frame in the world (from site0.json), and where the rock stands on the ground: a 50 cm grid in the frame, 1 where
    # the rock covers the drawn ground (the field is rock 10 cm over it at a cell's middle or any corner), grown by one cell. The game
    # keeps trees, bushes, stones, ferns and litter off it (Waterfalls.cpp JeebFall::Covered; a stone had come up through the rock right
    # of the lip). frame: foot x, y, down x, y, the river's level (cm). cover: x0, u0 (cm), step (cm), nx, nu, then nx*nu digits, u fastest.
    f.write("frame,%.1f,%.1f,%.6f,%.6f,%.1f\n" % (meta["foot"][0], meta["foot"][1], meta["down"][0], meta["down"][1], meta["river"]))
    CS = 0.5
    cx0, cu0 = X0 + 0.5, U0 + 0.5
    cnx, cnu = int((X1 - 0.5 - cx0) / CS), int((U1 - 0.5 - cu0) / CS)
    cov = np.zeros((cnx, cnu), dtype=bool)
    for ci in range(cnx):
        for dx_, du_ in ((0.5, 0.5), (0, 0), (1, 0), (0, 1), (1, 1)):
            xq = np.full(cnu, cx0 + (ci + dx_) * CS)
            uq = cu0 + (np.arange(cnu) + du_) * CS
            zq = ground(xq, uq) + 0.1
            cov[ci] |= sample(F, np.stack([xq, uq, zq], axis=1)) < 0.0
    grown = cov.copy()
    grown[1:] |= cov[:-1]; grown[:-1] |= cov[1:]; grown[:, 1:] |= cov[:, :-1]; grown[:, :-1] |= cov[:, 1:]
    f.write("cover,%.0f,%.0f,%.0f,%d,%d,%s\n" % ((cx0 + DX) * 100, cu0 * 100, CS * 100, cnx, cnu, "".join("1" if b else "0" for b in grown.ravel())))
print("FALLROCK cover: %d of %d half-metre cells" % (int(grown.sum()), grown.size))
print("FALLROCK wrote %s: %d sheets" % (OUT_CSV, len(sheets)))

# ---------------------------------------------------------------- the water's way checked: in the open (over the rock and over the drawn ground)
in_rock = in_ground = 0; total = 0
for s in sheets:
    for x, u, z, hw in s["pts"][1:-1]:
        for du in (-hw * 0.8, 0, hw * 0.8):
            total += 1
            if sample(F, np.array([[x, u + du, z]]))[0] < -0.02: in_rock += 1
            if float(ground(np.array([x]), np.array([u + du]))[0]) > z + 0.05 and sample(F, np.array([[x, u + du, z]]))[0] > 0: in_ground += 1
for s in sheets:
    print("FALLROCK sheet u %.1f: from %s to %s, %d points" % (s["u"], tuple(round(float(v), 2) for v in s["pts"][0][:3]), tuple(round(float(v), 2) for v in s["pts"][-1][:3]), len(s["pts"])))
print("FALLROCK water points (of %d) inside the rock: %d; under the drawn ground in the open: %d" % (total, in_rock, in_ground))
# ---------------------------------------------------------------- previews
if PREVIEW:
    os.makedirs(PREV, exist_ok=True)
    sc = bpy.context.scene
    # the ground, 25 cm, the part round the piece
    i0, i1 = int((-26 - GX0) / GS), int((16 - GX0) / GS)
    j0, j1 = int((-18 - GU0) / GS), int((18 - GU0) / GS)
    gv = []; gf = []
    W = j1 - j0 + 1
    for i in range(i0, i1 + 1):
        for j in range(j0, j1 + 1):
            gv.append((GX0 + i * GS, GU0 + j * GS, float(GH[i, j])))
    for i in range(i1 - i0):
        for j in range(j1 - j0):
            a = i * W + j; gf.append((a, a + W, a + W + 1, a + 1))
    gm = bpy.data.meshes.new("Ground"); gm.from_pydata(gv, [], gf); gm.update()
    go = bpy.data.objects.new("Ground", gm); sc.collection.objects.link(go)
    wm = bpy.data.meshes.new("River"); wm.from_pydata([(-26, -18, 0), (16, -18, 0), (16, 18, 0), (-26, 18, 0)], [], [(0, 1, 2, 3)]); wm.update()
    wo = bpy.data.objects.new("River", wm); sc.collection.objects.link(wo)
    sv = []; sf = []
    for s in sheets:
        b0 = len(sv)
        for x, u, z, hw in s["pts"]:
            sv += [(x, u - hw, z), (x, u + hw, z)]
        for k in range(len(s["pts"]) - 1):
            a = b0 + 2 * k; sf.append((a, a + 2, a + 3, a + 1))
    sm = bpy.data.meshes.new("Water"); sm.from_pydata(sv, [], sf); sm.update()
    so = bpy.data.objects.new("Water", sm); sc.collection.objects.link(so)

    def mat(name, rgb):
        m = bpy.data.materials.new(name); m.diffuse_color = (*rgb, 1); return m
    ob.data.materials.append(mat("rock", (0.45, 0.42, 0.4)))
    go.data.materials.append(mat("ground", (0.25, 0.4, 0.18)))
    wo.data.materials.append(mat("river", (0.1, 0.25, 0.35)))
    so.data.materials.append(mat("water", (0.85, 0.95, 1.0)))
    try:
        sc.render.engine = "BLENDER_WORKBENCH"
    except Exception:
        pass
    sh = sc.display.shading
    sh.light = "STUDIO"; sh.color_type = "MATERIAL"; sh.show_shadows = True; sh.show_cavity = True
    sc.render.resolution_x, sc.render.resolution_y = 960, 640
    cam = bpy.data.objects.new("Cam", bpy.data.cameras.new("Cam")); sc.collection.objects.link(cam); sc.camera = cam
    cam.data.lens = 24
    import mathutils
    for name, eye, look in (("chute", (-1, 5, 20), (-5, -1, 16.5)), ("lipview", (3, 4, 16), (-2, -1.4, 14.5)), ("front20", (21, -2, 4.5), (0, -1, 9)), ("left12", (9, -12, 6), (0, -1, 10)), ("right12", (10, 9, 6), (0, -1, 10)),
                            ("close5", (6.5, -1.5, 2.2), (2, -1.5, 9)), ("top", (12, -1, 30), (-2, -1, 10)), ("far60", (60, -6, 12), (0, -1, 9))):
        cam.location = eye
        d = mathutils.Vector(look) - mathutils.Vector(eye)
        cam.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
        sc.render.filepath = os.path.join(PREV, name + ".png")
        bpy.ops.render.render(write_still=True)
    print("FALLROCK previews in " + PREV)
