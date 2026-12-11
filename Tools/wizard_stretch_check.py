# Wizard stretch check (agent knockdown 2026-12-10): builds the wizard as Tools/wizard_export.py does (same 4 arguments after --: rig, Art/Wizard,
# out folder, Tools folder), skins both bodies in Blender with each arm swung at the shoulder (+-35, elbow bent 0/80) and prints, per pose, the faces' edges stretched past 2x and 3x and where (PFLAP lines). Flaps and spikes between arm and body show here before any import.
import bpy, sys, os, math
from mathutils import Vector, Matrix
A_ = sys.argv[sys.argv.index("--") + 1:]
TOOLS = A_[3]
os.environ["WIZ_NOPICS"] = "1"
sys.path.insert(0, TOOLS)
g = {"__name__": "wizexp", "__file__": os.path.join(TOOLS, "wizard_export.py")}
exec(open(os.path.join(TOOLS, "wizard_export.py")).read(), g)
import numpy as np
K = g["K"]
def rot_about(deg, ax, c):
    M = Matrix.Translation(c) @ Matrix.Rotation(math.radians(deg), 4, ax) @ Matrix.Translation(-c); return np.array(M)
for name in ("WizRobe", "WizBase"):
    ob = next(p for p in g["parts"] if p.name == name)
    names = {x.index: x.name.split(":")[-1] for x in ob.vertex_groups}
    me = ob.data
    mw = ob.matrix_world; P0 = np.array([tuple(mw @ v.co) for v in me.vertices]); n = len(P0)
    Ph = np.c_[P0, np.ones(n)]
    W = {}
    for v in me.vertices:
        t = sum(x.weight for x in v.groups) or 1.0
        for x in v.groups:
            b = names[x.group]; W.setdefault(b, np.zeros(n))[v.index] += x.weight / t
    E = np.array(sorted({tuple(sorted(k)) for f in me.polygons for k in f.edge_keys})); L0 = np.linalg.norm(P0[E[:, 0]] - P0[E[:, 1]], axis=1)
    for sd in ("Right", "Left"):
        sh, el = Vector(tuple(K[sd + "Arm"])), Vector(tuple(K[sd + "ForeArm"]))
        for sw, bend in ((-35, 80), (0, 80), (35, 80), (-35, 0), (35, 0)):
            Ms = rot_about(sw, Vector((1, 0, 0)), sh)
            el2 = Vector(tuple((Ms @ np.r_[np.array(el), 1])[:3]))
            Mf = rot_about(-bend, Vector((1, 0, 0)), el2) @ Ms
            P = Ph[:, :3].copy() * 0
            rest = np.ones(n)
            for b, M in ((sd + "Arm", Ms), (sd + "ForeArm", Mf), (sd + "Hand", Mf)):
                w = W.get(b, np.zeros(n)); P += (Ph @ M.T)[:, :3] * w[:, None]; rest -= w
            P += P0 * rest[:, None]
            L = np.linalg.norm(P[E[:, 0]] - P[E[:, 1]], axis=1) / np.maximum(L0, 1e-6)
            bad = L > 2.0
            mids = (P0[E[bad, 0]] + P0[E[bad, 1]]) / 2
            longc = np.linalg.norm(P[E[:, 0]] - P[E[:, 1]], axis=1)[bad]
            fa = (W.get(sd + "ForeArm", 0) + W.get(sd + "Hand", 0))
            ua = W.get(sd + "Arm", np.zeros(n))
            body = (fa < 0.2) & (ua < 0.3)
            mix = body[E[bad, 0]] ^ body[E[bad, 1]]
            s = "PFLAP %s %s swing %+d bend %d: edges >2x %d (>3x %d), stretched longer than 4 cm: %d, worst %.1fx" % (name, sd, sw, bend, bad.sum(), (L > 3).sum(), (longc > 0.04).sum(), L.max())
            if bad.any(): s += "; rest z %.3f-%.3f, x %.3f..%.3f; body-to-arm edges %d" % (mids[:, 2].min(), mids[:, 2].max(), mids[:, 0].min(), mids[:, 0].max(), mix.sum())
            print(s)
            if False:
                hz = np.histogram(mids[:, 2], bins=[0.6, 0.8, 0.9, 0.95, 1.0, 1.05, 1.1, 1.15, 1.2, 1.3, 1.5])[0]
                print("   by rest height 0.6/0.8/0.9/0.95/1.0/1.05/1.1/1.15/1.2/1.3:", list(hz), " y (front<0) min/med/max %.3f/%.3f/%.3f" % (mids[:, 1].min(), np.median(mids[:, 1]), mids[:, 1].max()))
