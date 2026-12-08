# Builds /Game/M_QuestGhost alone (2026-12-07, QuestBoss.cpp: the quest bosses' see-through glows - the Hollow Warden's ghost body, the
# Shardheart Construct's heart, the spears, beams, cones and flash rings of their moves). Unlit and see-through, brighter and more solid
# at the rim (Fresnel) so a shape reads against the dark cave. Color / Bright / Opacity; Skirt > 0: the bottom Skirt cm above
# SkirtZ (a world height the code sets each frame: the floor under him) fades out (the Warden's hem trails into nothing over the floor). Writes motion vectors (no ghost copies under TSR), works on
# skeletal, static and instanced meshes. Uses the helpers of build_materials.py.
# Editor closed for this project folder:
#   UnrealEditor-Cmd.exe <project>.uproject -ExecutePythonScript=<this file, forward slashes> -unattended -nosplash -stdout -FullStdOutLogOutput
# Success logs "MATDIAG built M_QuestGhost".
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
set_flags = _g["set_flags"]

mat, g = unlit("M_QuestGhost", unreal.BlendMode.BLEND_TRANSLUCENT)
set_flags(mat, ("used_with_skeletal_mesh", "used_with_instanced_static_meshes", "output_translucent_velocity"))
rim = g.node(unreal.MaterialExpressionFresnel, exponent=2.2, base_reflect_fraction=0.0)
body = g.add(g.mul(rim, 0.7), 0.3)            # 0.3 in the middle, 1.0 at the rim
# the skirt: saturate((World Z - SkirtZ) / Skirt), or 1 when Skirt is 0 (ObjectPositionWS is the bounds centre, not the feet)
skirt = g.scalar("Skirt", 0.0)
c = g.node(unreal.MaterialExpressionCustom)
c.set_editor_property("code", "return S > 0.5 ? saturate((W.z - Z) / S) : 1.0;")
c.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
c.set_editor_property("description", "Skirt")
ins = []
for nm in ("W", "Z", "S"):
    ci = unreal.CustomInput()
    ci.set_editor_property("input_name", nm)
    ins.append(ci)
c.set_editor_property("inputs", ins)
g.link(g.node(unreal.MaterialExpressionWorldPosition), c, "W")
g.link(g.scalar("SkirtZ", -1.0e6), c, "Z")
g.link(skirt, c, "S")
a = g.muln(g.muln(body, g.scalar("Opacity", 0.6)), c)
g.out(g.one(unreal.MaterialExpressionSaturate, a), unreal.MaterialProperty.MP_OPACITY)
e = g.muln(g.muln(g.vector("Color", (0.5, 0.8, 1.0)), g.scalar("Bright", 1.0)), g.add(g.mul(rim, 1.2), 0.5))
g.out(e, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
finish(mat, "M_QuestGhost")
