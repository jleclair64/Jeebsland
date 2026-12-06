# Builds /Game/M_BossFx alone (2026-12-05b, TrollBoss.cpp: the cave troll's natural tells - the soft shadow that grows where a blow will
# land, the cracks that open in the floor, the dust that rises and the shockwave's rolling dust). Unlit and see-through; the colour and
# the opacity come from the vertices (rgb, alpha) times Color / Bright / Opacity, and from each instance's first custom float (its fade,
# 1 when unset). Soft = 1 (dust puffs): soft at the rim and where it meets the rock. Uses the helpers of build_materials.py.
# Editor closed for this project folder:
#   UnrealEditor-Cmd.exe <project>.uproject -ExecutePythonScript=<this file, forward slashes> -unattended -nosplash -stdout -FullStdOutLogOutput
# Success logs "MATDIAG built M_BossFx".
import os
import unreal

_here = os.path.dirname(os.path.abspath(__file__))
_path = os.path.join(_here, "build_materials.py")
with open(_path, "r") as _f:
    _head = _f.read().split("# ---- everything above only defines")[0]
_g = {"__file__": _path, "__name__": "build_materials_defs"}
exec(compile(_head, _path, "exec"), _g)

unlit = _g["unlit"]
finish = _g["finish"]

mat, g = unlit("M_BossFx", unreal.BlendMode.BLEND_TRANSLUCENT)
vc = g.node(unreal.MaterialExpressionVertexColor)
fade = g.node(unreal.MaterialExpressionPerInstanceCustomData, data_index=0, const_default_value=1.0)
soft = g.scalar("Soft", 0.0)
rim = g.node(unreal.MaterialExpressionFresnel, exponent=1.5, base_reflect_fraction=0.0)
core = g.power(g.one(unreal.MaterialExpressionOneMinus, rim), 1.5)
try:
    df = g.node(unreal.MaterialExpressionDepthFade, fade_distance_default=60.0, opacity_default=1.0)
    soft_f = g.muln(core, df)
except Exception as e:
    unreal.log("MATDIAG depth fade skipped: " + str(e))
    soft_f = core
soft_lerp = g.node(unreal.MaterialExpressionLinearInterpolate, const_a=1.0)
g.link(soft_f, soft_lerp, "B"); g.link(soft, soft_lerp, "Alpha")
a = g.muln(g.muln(g.muln(vc, g.scalar("Opacity", 1.0), "A"), fade), soft_lerp)
g.out(g.one(unreal.MaterialExpressionSaturate, a), unreal.MaterialProperty.MP_OPACITY)
e = g.muln(g.muln(vc, g.vector("Color", (1.0, 1.0, 1.0)), "RGB"), g.scalar("Bright", 1.0))
g.out(e, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
finish(mat, "M_BossFx")
