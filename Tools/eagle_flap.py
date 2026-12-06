# Makes the flying eagle's wing beat (2026-12-06): /Game/Animals/M_EagleFlap = a copy of M_Animal plus World Position Offset that bends the
# wing tips up and down by Time (local Z, growing with the square of the distance from the body, tip at 100 cm out), and points
# MI_EagleFly at it. Parameters: Amp (cm the tips travel; 0 = gliding, set from AEagle::TickLook), Rate (radians/s), Phase.
# Run once after Tools/BuildDeer.ps1 (which rebuilds /Game/Animals from scratch): Tools/BuildEagleFlap.ps1. Editor closed.
import unreal
mel = unreal.MaterialEditingLibrary
lib = unreal.EditorAssetLibrary
def log(s): unreal.log("EAGLEFLAP " + s)
SRC, DST = "/Game/Animals/M_Animal", "/Game/Animals/M_EagleFlap"
if lib.does_asset_exist(DST): lib.delete_asset(DST)
m = lib.duplicate_asset(SRC, DST)
if m is None: log("duplicate failed"); raise SystemExit
m.set_editor_property("used_with_static_lighting", False)
def node(cls, x, y):
    return mel.create_material_expression(m, cls, x, y)
def scalar(name, v, x, y):
    n = node(unreal.MaterialExpressionScalarParameter, x, y); n.set_editor_property("parameter_name", name); n.set_editor_property("default_value", v); return n
def link(a, b, bin=""):
    mel.connect_material_expressions(a, "", b, bin)
t = node(unreal.MaterialExpressionTime, -1400, 900)
rate = scalar("Rate", 14.0, -1400, 1000)
phase = scalar("Phase", 0.0, -1400, 1100)
amp = scalar("Amp", 0.0, -1400, 1200)
tr = node(unreal.MaterialExpressionMultiply, -1200, 900); link(t, tr, "A"); link(rate, tr, "B")
tp = node(unreal.MaterialExpressionAdd, -1050, 900); link(tr, tp, "A"); link(phase, tp, "B")
sn = node(unreal.MaterialExpressionSine, -900, 900); sn.set_editor_property("period", 6.2831853); link(tp, sn)
# the vertex's own side-to-side spot, in the mesh's own frame
wp = node(unreal.MaterialExpressionWorldPosition, -1400, 600)
lp = node(unreal.MaterialExpressionTransformPosition, -1200, 600)
lp.set_editor_property("transform_source_type", unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD)
lp.set_editor_property("transform_type", unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL)
link(wp, lp)
side = node(unreal.MaterialExpressionComponentMask, -1000, 600)
side.set_editor_property("r", False); side.set_editor_property("g", True); side.set_editor_property("b", False); side.set_editor_property("a", False)
link(lp, side)
ab = node(unreal.MaterialExpressionAbs, -850, 600); link(side, ab)
dv = node(unreal.MaterialExpressionDivide, -700, 600); link(ab, dv, "A"); dv.set_editor_property("const_b", 100.0)
sat = node(unreal.MaterialExpressionSaturate, -560, 600); link(dv, sat)
sq = node(unreal.MaterialExpressionMultiply, -420, 600); link(sat, sq, "A"); link(sat, sq, "B")
a1 = node(unreal.MaterialExpressionMultiply, -420, 900); link(sn, a1, "A"); link(amp, a1, "B")
a2 = node(unreal.MaterialExpressionMultiply, -250, 750); link(a1, a2, "A"); link(sq, a2, "B")
up = node(unreal.MaterialExpressionConstant3Vector, -250, 880); up.set_editor_property("constant", unreal.LinearColor(0, 0, 1, 0))
a3 = node(unreal.MaterialExpressionMultiply, -80, 800); link(up, a3, "A"); link(a2, a3, "B")
tw = node(unreal.MaterialExpressionTransform, 80, 800)
tw.set_editor_property("transform_source_type", unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL)
tw.set_editor_property("transform_type", unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
link(a3, tw)
mel.connect_material_property(tw, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
mel.recompile_material(m)
lib.save_loaded_asset(m, False)
mi = lib.load_asset("/Game/Animals/MI_EagleFly")
mel.set_material_instance_parent(mi, m)
mel.set_material_instance_scalar_parameter_value(mi, "Amp", 0.0)
lib.save_loaded_asset(mi, False)
log("done; MI_EagleFly parent %s" % mi.get_editor_property("parent").get_name())
