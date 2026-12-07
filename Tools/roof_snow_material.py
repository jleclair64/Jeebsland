# Snow on roofs (2026-12-06, towns polish). The TownLab buildings are Nanite, which draws no overlay material, so the snow goes into
# their own parent material /Game/TownLab/Buildings/M_TL_Building: a "Snow" scalar (default 0: Oak Hill, Steele Creek unchanged) that
# AOpenWorld sets on the dynamic copies of the buildings that stand in the snow (OpenWorldActor.cpp Put). Where Snow > 0: faces turned up
# (world vertex normal Z 0.35 -> 0.65: roof slopes, sills, ledges, dormer tops) times a ragged noise at two unrelated sizes (1.6 m and
# 5.9 m, the second on turned axes) turn to a cool white, rougher. Run with Tools/RoofSnowMaterial.ps1
# (a windowless editor, this project's editor closed). Safe to run again: skips if the material has Snow already. Run it again after any
# full Tools/townlab_import.py rebuild (that makes M_TL_Building from scratch).
import unreal

lib = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
E = mel.create_material_expression
MP = unreal.MaterialProperty
PATH = "/Game/TownLab/Buildings/M_TL_Building"


def log(s): unreal.log("ROOFSNOW " + s)


def node(m, cls, x, y, **props):
    n = E(m, cls, x, y)
    for k, v in props.items(): n.set_editor_property(k, v)
    return n


def link(a, ao, b, bi):
    if not mel.connect_material_expressions(a, ao, b, bi):
        raise RuntimeError("ROOFSNOW could not link %s.%s -> %s.%s" % (a.get_name(), ao, b.get_name(), bi))


def const(m, v, x, y): return node(m, unreal.MaterialExpressionConstant, x, y, r=v)
def op(m, cls, a, b, x, y, ao="", bo=""):
    n = node(m, cls, x, y); link(a, ao, n, "A"); link(b, bo, n, "B"); return n


m = lib.load_asset(PATH)
if m is None: raise RuntimeError("ROOFSNOW no " + PATH)
names = [str(p) for p in mel.get_scalar_parameter_names(m)]
if "Snow" in names:
    log("already has Snow; done")
else:
    X, Y = -1900, 2200
    base, bo = mel.get_material_property_input_node(m, MP.MP_BASE_COLOR), mel.get_material_property_input_node_output_name(m, MP.MP_BASE_COLOR)
    rough, ro = mel.get_material_property_input_node(m, MP.MP_ROUGHNESS), mel.get_material_property_input_node_output_name(m, MP.MP_ROUGHNESS)
    if base is None or rough is None: raise RuntimeError("ROOFSNOW base colour or roughness not connected")
    snow = node(m, unreal.MaterialExpressionScalarParameter, X, Y, parameter_name="Snow", default_value=0.0)
    vn = node(m, unreal.MaterialExpressionVertexNormalWS, X, Y + 100)
    nz = node(m, unreal.MaterialExpressionComponentMask, X + 200, Y + 100, r=False, g=False, b=True, a=False); link(vn, "", nz, "")
    up = node(m, unreal.MaterialExpressionSmoothStep, X + 400, Y + 100); link(nz, "", up, "Value")
    link(const(m, 0.35, X + 200, Y + 180), "", up, "Min"); link(const(m, 0.65, X + 200, Y + 240), "", up, "Max")
    wp = node(m, unreal.MaterialExpressionWorldPosition, X, Y + 320)
    n1 = node(m, unreal.MaterialExpressionNoise, X + 250, Y + 320, scale=1.0 / 160.0, levels=3, output_min=0.0, output_max=1.0, quality=1); link(wp, "", n1, "")
    tw = op(m, unreal.MaterialExpressionMultiply, wp, node(m, unreal.MaterialExpressionConstant3Vector, X, Y + 450, constant=unreal.LinearColor(0.8, -0.6, 1.0, 1.0)), X + 150, Y + 450)
    tm = node(m, unreal.MaterialExpressionComponentMask, X + 250, Y + 450, r=True, g=True, b=True, a=False); link(tw, "", tm, "")
    n2 = node(m, unreal.MaterialExpressionNoise, X + 400, Y + 450, scale=1.0 / 590.0, levels=2, output_min=0.0, output_max=1.0, quality=1); link(tm, "", n2, "")
    ragged = op(m, unreal.MaterialExpressionAdd, op(m, unreal.MaterialExpressionMultiply, n1, n2, X + 600, Y + 380), const(m, 0.45, X + 600, Y + 480), X + 750, Y + 400)
    cov = op(m, unreal.MaterialExpressionMultiply, op(m, unreal.MaterialExpressionMultiply, up, snow, X + 600, Y + 100), ragged, X + 900, Y + 200)
    edge = node(m, unreal.MaterialExpressionSmoothStep, X + 1050, Y + 200); link(cov, "", edge, "Value")
    link(const(m, 0.30, X + 900, Y + 300), "", edge, "Min"); link(const(m, 0.42, X + 900, Y + 360), "", edge, "Max")
    mask = edge   # (window glass stands upright, so the up-facing test already keeps it clear)
    white = node(m, unreal.MaterialExpressionConstant3Vector, X + 1050, Y - 100, constant=unreal.LinearColor(0.80, 0.84, 0.90, 1.0))
    blue = node(m, unreal.MaterialExpressionConstant3Vector, X + 1050, Y - 200, constant=unreal.LinearColor(0.60, 0.67, 0.80, 1.0))
    tint = node(m, unreal.MaterialExpressionLinearInterpolate, X + 1250, Y - 150); link(blue, "", tint, "A"); link(white, "", tint, "B"); link(n1, "", tint, "Alpha")
    bl = node(m, unreal.MaterialExpressionLinearInterpolate, X + 1450, Y); link(base, bo, bl, "A"); link(tint, "", bl, "B"); link(mask, "", bl, "Alpha")
    rl = node(m, unreal.MaterialExpressionLinearInterpolate, X + 1450, Y + 150); link(rough, ro, rl, "A"); link(const(m, 0.7, X + 1250, Y + 150), "", rl, "B"); link(mask, "", rl, "Alpha")
    mel.connect_material_property(bl, "", MP.MP_BASE_COLOR)
    mel.connect_material_property(rl, "", MP.MP_ROUGHNESS)
    mel.recompile_material(m)
    lib.save_asset(PATH)
    log("Snow added to M_TL_Building")
if lib.does_asset_exist("/Game/Effects/M_RoofSnow"): lib.delete_asset("/Game/Effects/M_RoofSnow"); log("old overlay M_RoofSnow deleted")
log("done")
