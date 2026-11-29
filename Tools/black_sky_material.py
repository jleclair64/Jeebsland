# LOW graphics' black sky dome material (2026-11-28, agent lowgfx): /Game/Effects/M_BlackSky, opaque, unlit, two-sided, emissive 0.
# Opaque so no translucency pass (an unlit see-through dome crashed the GPU skinning); unlit so no sky light or specular turns it navy.
import unreal
lib = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
PATH = "/Game/Effects/M_BlackSky"
if lib.does_asset_exist(PATH): lib.delete_asset(PATH)
m = unreal.AssetToolsHelpers.get_asset_tools().create_asset("M_BlackSky", "/Game/Effects", unreal.Material, unreal.MaterialFactoryNew())
m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
m.set_editor_property("two_sided", True)
c = mel.create_material_expression(m, unreal.MaterialExpressionConstant3Vector, -300, 0)
c.set_editor_property("constant", unreal.LinearColor(0, 0, 0, 1))
mel.connect_material_property(c, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
mel.recompile_material(m)
lib.save_asset(PATH)
unreal.log("BLACKSKYMAT saved %s" % PATH)
