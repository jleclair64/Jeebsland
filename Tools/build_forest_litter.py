# The forest floor's litter skin (2026-12-08, agent forest; AForestFloor's litter, ForestFloor.cpp; Docs/Polish/Nature.md).
# Builds /Game/ForestFloor/M_ForestLitter: a masked, lit ground-hugging layer the game lays on the drawn ground under the trees' canopy
# (JeebCanopy), so the floor of a wood reads as needles, leaves and moss instead of the meadow's lawn.
#   vertex colour R = how deep under the canopy (0 open .. 1 under the crown), G = conifers' share (needles vs leaves), B = spare
#   colour: the Spruce Forest pack's own forest-floor photo (ground_A, its normal and AO), sampled twice in world space at unrelated sizes,
#   the second turned 37 degrees, mixed by a 30 m noise (no visible repeat); broadleaf ground gets a warm leaf-litter tint and our fallen
#   leaf cards' picture (T_LeafLitter) laid over it; moss patches from the pack's Moss_A by their own noise
#   edge: the canopy depth plus two noises at unrelated sizes, through a temporal dither over a soft band (TSR smooths it), shrinking
#   to nothing between FadeNear and FadeFar metres from the camera (no line where it ends)
# Parameters the game sets live (jeeb.Floor.Litter*): NeedleTint, LeafTint, MossTint, Bright, Moss, LeafCards, Edge, FadeNear, FadeFar.
# Standalone (does not run build_materials.py's head, so the palette collection is never touched). Editor closed for this folder:
#   UnrealEditor-Cmd.exe <project>.uproject -ExecutePythonScript=<this file, forward slashes> -unattended -nosplash -stdout
# Also exports the pack pictures it uses to Saved/ForestWork/*.png once (to look at). Success logs "LITTERDIAG built".
import os
import unreal

lib = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
DST = "/Game/ForestFloor"
NAME = "M_ForestLitter"
PACK = "/Game/PN_interactiveSpruceForest/Textures/MasterTextures"

if not eal.does_directory_exist(DST):
    eal.make_directory(DST)
if eal.does_asset_exist(DST + "/" + NAME):
    eal.delete_asset(DST + "/" + NAME)
mat = tools.create_asset(NAME, DST, unreal.Material, unreal.MaterialFactoryNew())
mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
mat.set_editor_property("opacity_mask_clip_value", 0.5)


def node(cls, **props):
    n = lib.create_material_expression(mat, cls, 0, 0)
    for k, v in props.items():
        n.set_editor_property(k, v)
    return n


def link(a, b, pin="", out=""):
    if not lib.connect_material_expressions(a, out, b, pin):
        unreal.log_error("LITTERDIAG link failed into pin '%s' (out '%s')" % (pin, out))


def scalar(name, v):
    return node(unreal.MaterialExpressionScalarParameter, parameter_name=name, default_value=v)


def vector(name, rgb):
    return node(unreal.MaterialExpressionVectorParameter, parameter_name=name, default_value=unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))


def custom(code, inputs, out_type, desc):
    c = node(unreal.MaterialExpressionCustom)
    c.set_editor_property("code", code)
    c.set_editor_property("output_type", out_type)
    c.set_editor_property("description", desc)
    ins = []
    for nm in inputs:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", nm)
        ins.append(ci)
    c.set_editor_property("inputs", ins)
    return c


def tex_sample(path, uv, normal=False):
    t = eal.load_asset(path)
    if t is None:
        raise RuntimeError("LITTERDIAG missing " + path)
    n = node(unreal.MaterialExpressionTextureSample, texture=t)
    if normal:
        n.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    link(uv, n, "UVs")
    return n


def lerp(a, b, alpha, out_a="", out_b="", out_alpha=""):
    n = node(unreal.MaterialExpressionLinearInterpolate)
    link(a, n, "A", out_a); link(b, n, "B", out_b); link(alpha, n, "Alpha", out_alpha)
    return n


def mul(a, b, out_a="", out_b=""):
    n = node(unreal.MaterialExpressionMultiply)
    link(a, n, "A", out_a); link(b, n, "B", out_b)
    return n


wp = node(unreal.MaterialExpressionWorldPosition)
cam = node(unreal.MaterialExpressionCameraPositionWS)
vc = node(unreal.MaterialExpressionVertexColor)

# ---- the two world-space samplings (sizes in cm) and the slow noise that mixes them
UV_HLSL = """float2 p = W.xy;
float a = 0.6458;   // 37 degrees
float2 r = float2(p.x * cos(a) - p.y * sin(a), p.x * sin(a) + p.y * cos(a));
return K > 0.5 ? r / (S * 1.73) + float2(0.37, 0.71) : p / S;"""
uv_a = custom(UV_HLSL, ("W", "S", "K"), unreal.CustomMaterialOutputType.CMOT_FLOAT2, "LitterUV_A")
uv_b = custom(UV_HLSL, ("W", "S", "K"), unreal.CustomMaterialOutputType.CMOT_FLOAT2, "LitterUV_B")
size = scalar("TexSize", 420.0)
for c, k in ((uv_a, 0.0), (uv_b, 1.0)):
    link(wp, c, "W"); link(size, c, "S"); link(node(unreal.MaterialExpressionConstant, r=k), c, "K")

NOISE_FN = """
float h(float2 q) { return frac(sin(dot(q, float2(127.1, 311.7))) * 43758.5453); }
"""
# value noise in a Custom node: no helper functions allowed, so it is written out
VN = """float2 i0 = floor(q); float2 f0 = frac(q); f0 = f0 * f0 * (3.0 - 2.0 * f0);
float a0 = frac(sin(dot(i0, float2(127.1, 311.7))) * 43758.5453);
float b0 = frac(sin(dot(i0 + float2(1, 0), float2(127.1, 311.7))) * 43758.5453);
float c0 = frac(sin(dot(i0 + float2(0, 1), float2(127.1, 311.7))) * 43758.5453);
float d0 = frac(sin(dot(i0 + float2(1, 1), float2(127.1, 311.7))) * 43758.5453);
"""


def vnoise(var, expr):
    """HLSL that sets float <var> to value noise (0..1) at float2 expression <expr>"""
    return ("{ float2 q = %s;\n" % expr) + VN + ("%s = lerp(lerp(a0, b0, f0.x), lerp(c0, d0, f0.x), f0.y); }\n" % var)


MIX_HLSL = ("float2 p = W.xy;\nfloat m = 0; float s = 0; float t = 0;\n"
            + vnoise("m", "p / 3000.0 + float2(5.1, 2.3)")
            + vnoise("s", "p / 1100.0 + float2(-3.7, 8.2)")
            + vnoise("t", "float2(p.y, -p.x) / 1700.0 + float2(9.4, 1.6)")
            + "return float3(saturate((m - 0.5) * 2.5 + 0.5), s, t);")
mix = custom(MIX_HLSL, ("W",), unreal.CustomMaterialOutputType.CMOT_FLOAT3, "LitterMix")
link(wp, mix, "W")
mix_r = node(unreal.MaterialExpressionComponentMask, r=True, g=False, b=False, a=False); link(mix, mix_r)
mix_g = node(unreal.MaterialExpressionComponentMask, r=False, g=True, b=False, a=False); link(mix, mix_g)
mix_b = node(unreal.MaterialExpressionComponentMask, r=False, g=False, b=True, a=False); link(mix, mix_b)

ga = tex_sample(PACK + "/GroundTextures/ground_A", uv_a)
gb = tex_sample(PACK + "/GroundTextures/ground_A", uv_b)
na = tex_sample(PACK + "/GroundTextures/ground_N", uv_a, normal=True)
nb = tex_sample(PACK + "/GroundTextures/ground_N", uv_b, normal=True)
floor_col = lerp(ga, gb, mix_r, "RGB", "RGB")
floor_n = lerp(na, nb, mix_r, "RGB", "RGB")

# ---- needles (conifers) and leaves (broadleaves): each its own tint over the pack's floor
needles = mul(floor_col, vector("NeedleTint", (1.0, 0.92, 0.85)))
leaves = mul(floor_col, vector("LeafTint", (1.15, 0.82, 0.55)))
# our fallen-leaf cards' picture, small, over the leaf ground (its alpha says where a leaf is)
LEAF_UV = "return W.xy / S + float2(0.13, 0.57);"
luv = custom(LEAF_UV, ("W", "S"), unreal.CustomMaterialOutputType.CMOT_FLOAT2, "LeafUV")
link(wp, luv, "W"); link(scalar("LeafSize", 90.0), luv, "S")
lt = tex_sample("/Game/T_LeafLitter", luv)
leaf_col = mul(lt, vector("LeafCardTint", (0.42, 0.22, 0.08)), "RGB")
leaf_a = mul(lt, scalar("LeafCards", 0.7), "A")
leaves = lerp(leaves, leaf_col, leaf_a)
needle_share = node(unreal.MaterialExpressionComponentMask, r=False, g=True, b=False, a=False); link(vc, needle_share)
col = lerp(leaves, needles, needle_share)
# ---- moss patches (the pack's moss picture), by their own noise
muv = custom("return W.xy / S + float2(0.29, 0.83);", ("W", "S"), unreal.CustomMaterialOutputType.CMOT_FLOAT2, "MossUV")
link(wp, muv, "W"); link(scalar("MossSize", 260.0), muv, "S")
moss = mul(tex_sample(PACK + "/CoverTextures/Moss_A", muv), vector("MossTint", (0.8, 0.9, 0.7)), "RGB")
MOSS_HLSL = "return saturate((N - (1.0 - A)) * 4.0);"
moss_w = custom(MOSS_HLSL, ("N", "A"), unreal.CustomMaterialOutputType.CMOT_FLOAT1, "MossShare")
link(mix_b, moss_w, "N"); link(scalar("Moss", 0.3), moss_w, "A")
col = lerp(col, moss, moss_w)
col = mul(col, scalar("Bright", 1.0))
lib.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
lib.connect_material_property(floor_n, "", unreal.MaterialProperty.MP_NORMAL)
lib.connect_material_property(node(unreal.MaterialExpressionConstant, r=0.88), "", unreal.MaterialProperty.MP_ROUGHNESS)
lib.connect_material_property(node(unreal.MaterialExpressionConstant, r=0.25), "", unreal.MaterialProperty.MP_SPECULAR)

# ---- the edge: canopy depth + two noises, a soft band through a temporal dither, shrinking away with distance
EDGE_HLSL = ("float d = length(W - P) / 100.0;\n"
             "float fade = saturate((d - FN) / max(FF - FN, 1.0));\n"
             "float keep = C * 1.3 + (S1 - 0.5) * 0.9 + (S2 - 0.5) * 0.5 - E - fade * 1.4;\n"
             "float band = saturate(keep / 0.18 + 0.5);\n"
             "#if SHADOW_DEPTH_SHADER\nreturn band;\n#endif\n"
             "float n = frac(52.9829189 * frac(dot(Parameters.SvPosition.xy + float(View.StateFrameIndexMod8) * float2(2.083, 4.867), float2(0.06711056, 0.00583715))));\n"
             "return band > n ? 1.0 : 0.0;")
edge = custom(EDGE_HLSL, ("W", "P", "C", "S1", "S2", "E", "FN", "FF"), unreal.CustomMaterialOutputType.CMOT_FLOAT1, "LitterEdge")
cover = node(unreal.MaterialExpressionComponentMask, r=True, g=False, b=False, a=False); link(vc, cover)
link(wp, edge, "W"); link(cam, edge, "P"); link(cover, edge, "C"); link(mix_g, edge, "S1"); link(mix_b, edge, "S2")
link(scalar("Edge", 0.55), edge, "E"); link(scalar("FadeNear", 55.0), edge, "FN"); link(scalar("FadeFar", 95.0), edge, "FF")
lib.connect_material_property(edge, "", unreal.MaterialProperty.MP_OPACITY_MASK)

lib.recompile_material(mat)
eal.save_asset(DST + "/" + NAME)
unreal.log("LITTERDIAG built " + NAME)

# ---- the pictures, to look at (once)
out_dir = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "Saved", "ForestWork").replace("\\", "/")
os.makedirs(out_dir, exist_ok=True)
for p in (PACK + "/GroundTextures/ground_A", PACK + "/CoverTextures/Moss_A", "/Game/T_LeafLitter"):
    png = out_dir + "/" + p.split("/")[-1] + ".tga"
    if os.path.exists(png):
        continue
    t = eal.load_asset(p)
    task = unreal.AssetExportTask()
    task.object = t; task.filename = png; task.automated = True; task.prompt = False; task.replace_identical = True
    ok = unreal.Exporter.run_asset_export_task(task)
    unreal.log("LITTERDIAG exported %s: %s" % (p, ok))
unreal.log("LITTERDIAG done")
