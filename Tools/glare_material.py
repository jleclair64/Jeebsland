# The sun's glare (2026-12-11, agent look): /Game/Effects/M_SunGlare, a post-process material after the tonemapper.
# Run with Tools/GlareMaterial.ps1 (a windowless editor, this project's editor closed). Safe to run again: rebuilt from scratch.
#
# A soft warm veil toward the sun, as a bright low sun leaves in the eye: strongest round the sun and fading with the angle from it,
# so it still shows at the screen's edge when the sun is just off it, plus a faint even veil over the whole picture. Screen-blended
# onto the tonemapped picture (1 - (1 - scene)(1 - glare)), so it lifts the darks a little and never clips the brights. One full-screen
# pass of a few instructions, at output resolution after TSR (no history: it cannot smear). ADayNight::TickGlare sets its parameters
# and its weight (0 = not drawn): SunAway (the direction the sunlight travels, world), Strength (the lobe round the sun), Width (the
# lobe's size, in 1 - cos(angle)), Veil (the even part), Tint (its colour).
import unreal

lib = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
E = mel.create_material_expression
PATH = "/Game/Effects/M_SunGlare"


def log(s): unreal.log("GLAREMAT " + s)


def node(m, cls, x, y, **props):
    n = E(m, cls, x, y)
    for k, v in props.items(): n.set_editor_property(k, v)
    return n


def link(a, ao, b, bi):
    if not mel.connect_material_expressions(a, ao, b, bi):
        raise RuntimeError("GLAREMAT could not link %s.%s -> %s.%s" % (a.get_name(), ao, b.get_name(), bi))


def sca(m, name, v, x, y): return node(m, unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=v)
def vec(m, name, c, x, y): return node(m, unreal.MaterialExpressionVectorParameter, x, y, parameter_name=name, default_value=unreal.LinearColor(c[0], c[1], c[2], 1.0))


if lib.does_asset_exist(PATH):
    lib.delete_asset(PATH)
m = unreal.AssetToolsHelpers.get_asset_tools().create_asset("M_SunGlare", "/Game/Effects", unreal.Material, unreal.MaterialFactoryNew())
m.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
m.set_editor_property("blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)

scene = node(m, unreal.MaterialExpressionSceneTexture, -900, 0, scene_texture_id=unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)
cam = node(m, unreal.MaterialExpressionCameraVectorWS, -900, 200)
away = vec(m, "SunAway", (0.0, 0.0, -1.0), -900, 300)
strength = sca(m, "Strength", 0.0, -900, 450)
width = sca(m, "Width", 0.12, -900, 520)
veil = sca(m, "Veil", 0.0, -900, 590)
tint = vec(m, "Tint", (1.0, 0.84, 0.63), -900, 660)

cu = node(m, unreal.MaterialExpressionCustom, -400, 200)
cu.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
cu.set_editor_property("description", "SunGlare")
names = ["Scene", "Cam", "Away", "Strength", "Width", "Veil", "Tint"]
ins = []
for n in names:
    ci = unreal.CustomInput()
    ci.set_editor_property("input_name", n)
    ins.append(ci)
cu.set_editor_property("inputs", ins)
cu.set_editor_property("code", "\n".join([
    "// CameraVector points from the pixel to the camera, so dot(Cam, Away) is the cosine of the pixel's angle from the sun",
    "float t = max(0.0, 1.0 - dot(normalize(Cam), normalize(Away.xyz)));",
    "float lobe = Strength * (exp(-t / max(Width, 0.005)) + 0.35 * exp(-t / max(Width * 4.0, 0.02))) + Veil;",
    "float3 g = saturate(Tint.rgb * lobe);",
    "float3 s = saturate(Scene.rgb);",
    "return 1.0 - (1.0 - s) * (1.0 - g);",
]))
link(scene, "Color", cu, "Scene")
link(cam, "", cu, "Cam")
link(away, "", cu, "Away")
link(strength, "", cu, "Strength")
link(width, "", cu, "Width")
link(veil, "", cu, "Veil")
link(tint, "", cu, "Tint")
mel.connect_material_property(cu, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
mel.recompile_material(m)
lib.save_asset(PATH)
log("made %s" % PATH)
log("done")
