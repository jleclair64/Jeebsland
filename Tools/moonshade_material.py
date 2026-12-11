# The hills' shadow in the moonlight (2026-12-11, agent look): /Game/Effects/M_MoonShade, a light function for the moon.
# Run with Tools/GlareMaterial.ps1 (it runs this and glare_material.py; a windowless editor, this project's editor closed).
#
# The moon never moves (ADayNight::MoonDir), so where the land hides it is worked out once at load (ADayNight::BakeMoonShade: a top-down
# map of the world, 8 m texels, each one's look toward the moon over the land's heights). The moon's own shadow maps reach only 120 m
# (100 on MEDIUM, none on LOW), so past them a slope turned from the moon was dark while the trees on it, whose leaves face every way,
# stood in full moonlight: bright green trees on a black cliff. This light function multiplies the moonlight by that map at each lit
# pixel, so the land's shadow reaches every distance; near the camera it gives way to the real shadow maps (NearFade, from NearStart to
# NearEnd cm; NearEnd 0: everywhere, for LOW). Parameters: Shade (the map, R8), Box (x0, y0, 1/size x, 1/size y in cm), NearStart, NearEnd.
import unreal

lib = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
E = mel.create_material_expression
PATH = "/Game/Effects/M_MoonShade"


def log(s): unreal.log("GLAREMAT " + s)


def node(m, cls, x, y, **props):
    n = E(m, cls, x, y)
    for k, v in props.items(): n.set_editor_property(k, v)
    return n


def link(a, ao, b, bi):
    if not mel.connect_material_expressions(a, ao, b, bi):
        raise RuntimeError("GLAREMAT could not link %s.%s -> %s.%s" % (a.get_name(), ao, b.get_name(), bi))


def custom(m, x, y, names, out, code):
    cu = node(m, unreal.MaterialExpressionCustom, x, y)
    cu.set_editor_property("output_type", out)
    ins = []
    for n in names:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        ins.append(ci)
    cu.set_editor_property("inputs", ins)
    cu.set_editor_property("code", code)
    return cu


if lib.does_asset_exist(PATH):
    lib.delete_asset(PATH)
m = unreal.AssetToolsHelpers.get_asset_tools().create_asset("M_MoonShade", "/Game/Effects", unreal.Material, unreal.MaterialFactoryNew())
m.set_editor_property("material_domain", unreal.MaterialDomain.MD_LIGHT_FUNCTION)

wp = node(m, unreal.MaterialExpressionWorldPosition, -1100, 0)
cam = node(m, unreal.MaterialExpressionCameraPositionWS, -1100, 150)
box = node(m, unreal.MaterialExpressionVectorParameter, -1100, 250, parameter_name="Box", default_value=unreal.LinearColor(0.0, 0.0, 0.0, 0.0))
ns = node(m, unreal.MaterialExpressionScalarParameter, -1100, 400, parameter_name="NearStart", default_value=8000.0)
ne = node(m, unreal.MaterialExpressionScalarParameter, -1100, 470, parameter_name="NearEnd", default_value=11000.0)

uv = custom(m, -750, 250, ["WP", "Box", "BoxW"], unreal.CustomMaterialOutputType.CMOT_FLOAT2,
            "return (WP.xy - Box.xy) * float2(Box.z, BoxW);")   # (a vector parameter's main output is only its RGB: alpha comes separately)
link(wp, "", uv, "WP")
link(box, "", uv, "Box")
link(box, "A", uv, "BoxW")
white = unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture")
tex = node(m, unreal.MaterialExpressionTextureSampleParameter2D, -500, 250, parameter_name="Shade", sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
if white:
    tex.set_editor_property("texture", white)
link(uv, "", tex, "UVs")

out = custom(m, -200, 150, ["S", "UV", "WP", "Cam", "NS", "NE"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, "\n".join([
    "// outside the map: lit; near the camera the shadow maps take over (NE <= 0: the map everywhere)",
    "float inside = (all(UV > 0.0) && all(UV < 1.0)) ? 1.0 : 0.0;",
    "float d = length(WP - Cam);",
    "float fade = NE > 0.0 ? saturate((d - NS) / max(NE - NS, 1.0)) : 1.0;",
    "float s = lerp(1.0, saturate(S), inside * fade);",
    "return float3(s, s, s);",
]))
link(tex, "R", out, "S")
link(uv, "", out, "UV")
link(wp, "", out, "WP")
link(cam, "", out, "Cam")
link(ns, "", out, "NS")
link(ne, "", out, "NE")
mel.connect_material_property(out, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
mel.recompile_material(m)
lib.save_asset(PATH)
log("made %s" % PATH)
