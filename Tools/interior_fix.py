# Interior fixes (2026-11-21 evening, owner's report): run by Tools\BuildInterior.ps1 after interior_import.py (or alone).
#  - the UpDraft sampler pieces (trestle desk, barstool, tankard, bottle) came in still placed where they stood in UpDraft's sample
#    scene, metres off their own origin, so the room drew them outside the house, floating: every vertex moved so the foot's middle
#    is the origin (the same rule as the Meshy props). Already there: left alone.
#  - the room read very orange: the tavern pack's plaster (MI_Plaster_Wall_001, used only by the room) a cooler, paler grey-cream
import unreal
lib = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
for p in ["/Game/Interior/Trestle/SM_Int_Trestle", "/Game/Interior/Barstool/SM_Int_Barstool", "/Game/Interior/Tankard/SM_Int_Tankard", "/Game/Interior/Bottle/SM_Int_Bottle"]:
    m = lib.load_asset(p)
    b = m.get_bounding_box()
    off = unreal.Vector(-(b.min.x + b.max.x) * 0.5, -(b.min.y + b.max.y) * 0.5, -b.min.z)
    if abs(off.x) < 1 and abs(off.y) < 1 and abs(off.z) < 1: print("INTFIX", p, "already at its origin"); continue
    d = m.get_static_mesh_description(0)
    for i in range(d.get_vertex_count()):
        v = unreal.VertexID(i)
        d.set_vertex_position(v, d.get_vertex_position(v) + off)
    m.build_from_static_mesh_descriptions([d])
    lib.save_asset(p)
    b = m.get_bounding_box()
    print("INTFIX %s moved by %.0f %.0f %.0f: now %.0f %.0f %.0f .. %.0f %.0f %.0f" % (p, off.x, off.y, off.z, b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z))

pl = "/Game/Medieval_Tavern/Materials/Material_Instance/MI_Plaster_Wall_001"
src = lib.load_asset(pl)
MEL.set_material_instance_vector_parameter_value(src, "ZL - Tint", unreal.LinearColor(0.60, 0.60, 0.70, 1.0))   # (was 0.80 0.76 0.76: its picture is yellow, so blue is kept higher)
MEL.update_material_instance(src)
lib.save_asset(pl)
print("INTFIX plaster tint", MEL.get_material_instance_vector_parameter_value(src, "ZL - Tint"))


# --- 2026-11-21, all ten houses (owner: "warm but not orange"): the tavern pack's woods are a strong orange and its plaster a deep
# ochre, which is what made the first room read orange whatever the lights did. The pack is used only by the rooms, so its own
# instances are tinted: floor, wainscot and furniture woods to a richer, darker brown; and each house's plaster is its own pale
# instance (/Game/Interior/Mats/MI_Int_Plaster_<name>, set per house by Tools/interior_rooms.py through the list's Mat column).
MI = "/Game/Medieval_Tavern/Materials/Material_Instance/"
def tint(path, name, rgb):
    a = lib.load_asset(path)
    if not a: print("INTFIX missing", path); return
    MEL.set_material_instance_vector_parameter_value(a, name, unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
    MEL.update_material_instance(a)
    lib.save_asset(path)
# (2026-12-06, owner: "warm and inviting, lighter plaster": every plaster a step lighter and warmer, and two more colours, Sky and Peach)
PLASTER = {"": (1.05, 1.18, 2.7), "Cream": (1.15, 1.26, 2.6), "Straw": (1.25, 1.24, 2.0), "Rose": (1.30, 1.08, 2.4), "Grey": (0.98, 1.12, 2.7), "Sage": (0.98, 1.26, 2.3),
           "Sky": (0.90, 1.18, 3.2), "Peach": (1.38, 1.14, 2.2)}
# (2026-12-06 polish, measured not eyeballed: Tools/room_px.py on the room pictures. The plaster picture is so yellow that "Grey" rendered
# 232 171 109, an orange peach; the wainscot 199 74 13 and the counter 126 47 12, plain orange; the Cherry floor 137 43 27. Each family's
# tint is multiplied by the linear ratio that brings it to its target in the same light: plaster a warm cream (Grey 212 200 182), wall wood
# and furniture a rich mid brown (120 78 48 / 105 68 42), floors a deep brown (95 62 42).)
def corr(rgb, k): return tuple(round(a * b, 4) for a, b in zip(rgb, k))
# (round 2: the first ratios, 0.83 1.41 3.07 / 0.33 1.08 7.5 / 0.69 2.07 6.2 / 0.46 2.0 2.3, overshot into lilac walls, purple wood and a green floor: the
# picture does not answer a tint in proportion. Two measured points per channel give its power law, Tools/room_tint_solve.py; these are its answers)
CORR_PLASTER = (0.825, 1.669, 2.571)
# (the woods: round 2 (0.336 1.029 2.396 wall wood, 0.756 1.088 1.473 furniture, 0.54 1.425 1.424 floor) suited the Cherry smithy but turned the
# shared wood and floor a cold grey-green in the other rooms: the five woods do not share one answer. Rolled back to no change after two rounds;
# next time solve each wood on its own room.)
CORR_FURN = (1.0, 1.0, 1.0)
# (2026-12-06 polish, round 3: each wood solved in a room of its own, Tools/room_tint_solve.py: wall wood and floor; "" the shared wood)
# Measured wainscot (Tools/room_px.py, the door view of a room of each wood): shared 191 110 35 (CLS1), Walnut 197 109 34 (CLN1), Birch 211 140 88
# (CLN3), Oak 161 110 83 (FL0), Honey 163 104 74 (CLS3), Cherry 199 74 13 (Smithy). Oak and Honey already read as brown and stay. The others are
# solved toward a mid brown (Birch a lighter tan) with the picture's response measured on the smithy, about tint^(1, 1.5, 2) per channel. Floors
# keep their tints (they read brown already).
ONE = (1.0, 1.0, 1.0)
WCORR = {"": ((0.585, 0.855, 1.689), ONE), "Walnut": ((0.468, 0.786, 1.693), ONE), "Birch": ((0.848, 1.059, 1.148), ONE),
         "Cherry": ((0.533, 1.229, 3.2), ONE), "Oak": (ONE, ONE), "Honey": (ONE, ONE)}
CORR_WOOD, CORR_FLOOR = WCORR[""]
PLASTER = {k: corr(v, CORR_PLASTER) for k, v in PLASTER.items()}
tools = unreal.AssetToolsHelpers.get_asset_tools()
for nm, rgb in PLASTER.items():
    if not nm: tint(pl, "ZL - Tint", rgb); continue
    path = "/Game/Interior/Mats/MI_Int_Plaster_" + nm
    if not lib.does_asset_exist(path):
        a = tools.create_asset("MI_Int_Plaster_" + nm, "/Game/Interior/Mats", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(a, lib.load_asset(pl))
    tint(path, "ZL - Tint", rgb)
WOOD = corr((0.66, 0.78, 1.25), CORR_WOOD)   # (2026-12-06: lighter, warmer brown; was 0.50 0.68 1.00)
for nm in ("MI_Wood_001_Wall_001", "MI_Wood_001_Wall_002", "MI_Wood_001_Wall_003", "MI_Wood_001_Wall_004", "MI_Wood_002_Beam_002"): tint(MI + nm, "ZL - Tint", WOOD)
tint(MI + "MI_Floor_002", "ZL - Tint", corr((0.62, 0.76, 0.98), CORR_FLOOR))   # (the planks: a little warmer than the wainscot, or they lean purple)
for nm in ("Chair_001", "Chair_002", "Table_001", "Table_002", "Beanch_001", "Closet_001", "Chest_001", "Shelf_002", "Stand_001", "Box_001", "Box_002", "Barrel_001", "Barrel_002", "Barrel_003", "Barrel_004", "Door_001"):
    tint(MI + "MI_" + nm, "PL - Tint", corr((0.78, 0.88, 1.25), CORR_FURN))   # (2026-12-06: lighter, was 0.60 0.75 1.05)
tint(MI + "MI_Carpet_002", "ZL - Tint", (0.12, 0.42, 0.55))   # (the round carpet: was a yellow olive)
tint(MI + "MI_Carpet_001", "ZL - Tint", (0.85, 0.40, 0.30))   # (the oval rug: was a loud yellow; now a soft straw)
print("INTFIX tints done")

# --- 2026-12-06 (owner: "warm and inviting ... lighter plaster and wood variety, a little colour in rugs and cloth", windows)
# the walls' wood and the floor in several woods, the rugs in several colours (instances per colour; the room list's Mat column picks
# one per piece: Tools/interior_rooms.py), and the window's view material.
def instance(name, parent, **params):
    path = "/Game/Interior/Mats/" + name
    if not lib.does_asset_exist(path):
        a = tools.create_asset(name, "/Game/Interior/Mats", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(a, lib.load_asset(parent))
    a = lib.load_asset(path)
    for k, v in params.items(): MEL.set_material_instance_vector_parameter_value(a, k.replace("_", " - "), unreal.LinearColor(v[0], v[1], v[2], 1.0))
    MEL.update_material_instance(a)
    lib.save_asset(path)
# (the floor's texture is blue-grey: its tints keep blue to red near 1.5 or the planks go purple)
FLOORS = {"Birch": (0.95, 1.15, 1.35), "Oak": (0.75, 0.92, 1.10), "Honey": (0.95, 0.95, 1.00), "Walnut": (0.55, 0.68, 0.82), "Cherry": (0.85, 0.70, 0.85)}
WOODS = {"Birch": (0.95, 1.30, 3.2), "Oak": (0.82, 1.04, 2.3), "Honey": (0.95, 0.90, 1.8), "Walnut": (0.66, 0.78, 1.25), "Cherry": (0.82, 0.62, 1.15)}
for nm, rgb in WOODS.items():
    instance("MI_Int_Wood_" + nm, MI + "MI_Wood_001_Wall_001", ZL_Tint=corr(rgb, WCORR[nm][0]))
    instance("MI_Int_Wood2_" + nm, MI + "MI_Wood_001_Wall_002", ZL_Tint=corr(rgb, WCORR[nm][0]))
    instance("MI_Int_Floor_" + nm, MI + "MI_Floor_002", ZL_Tint=corr(FLOORS[nm], WCORR[nm][1]))
# (the carpets' weave texture is olive-yellow, so a tint can only make browns and greens: the rugs take the plain default texture under their
# tint and keep the weave from the normal map; tints are what a plain grey weave needs to read as these colours)
JEWEL = {"Teal": (0.003, 0.034, 0.042), "Wine": (0.040, 0.004, 0.011), "Forest": (0.008, 0.040, 0.014), "Navy": (0.005, 0.010, 0.050), "Ochre": (0.070, 0.036, 0.006)}
RUGS = {1: dict(JEWEL), 2: dict(JEWEL), 3: dict(JEWEL)}
for _n in RUGS:   # darker twins for the thatched rooms (brighter light there: the same tint reads garish)
    for _k, _v in list(JEWEL.items()): RUGS[_n][_k + "Dk"] = tuple(c * 0.5 for c in _v)
DEFAULT_BC = lib.load_asset("/Game/Medieval_Tavern/Textures/Default/T_Default_BC")
for n, cols in RUGS.items():
    for nm, rgb in cols.items():
        instance("MI_Int_Rug%d_%s" % (n, nm), MI + "MI_Carpet_00%d" % n, ZL_Tint=rgb)
        r = lib.load_asset("/Game/Interior/Mats/MI_Int_Rug%d_%s" % (n, nm))
        MEL.set_material_instance_texture_parameter_value(r, "ZL - BC", DEFAULT_BC)
        MEL.update_material_instance(r)
        lib.save_asset("/Game/Interior/Mats/MI_Int_Rug%d_%s" % (n, nm))
# the window's view: unlit, the vertex colours times a Tint (AHouseInterior::BuildWindowView ties the tint to the time of day)
mpath = "/Game/Interior/Mats/M_Int_WindowSky"
if lib.does_asset_exist(mpath): lib.delete_asset(mpath)
mat = tools.create_asset("M_Int_WindowSky", "/Game/Interior/Mats", unreal.Material, unreal.MaterialFactoryNew())
mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
mat.set_editor_property("two_sided", True)
vc = MEL.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -600, 0)
tn = MEL.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -600, 200)
tn.set_editor_property("parameter_name", "Tint"); tn.set_editor_property("default_value", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
mul = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -300, 100)
MEL.connect_material_expressions(vc, "", mul, "A"); MEL.connect_material_expressions(tn, "", mul, "B")
MEL.connect_material_property(mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
MEL.recompile_material(mat)
lib.save_asset(mpath)
print("INTFIX window sky material built")
# clear window glass for the thatched rooms (their window looks out on the real street; the pack's glass reads as a black pane)
gpath = "/Game/Interior/Mats/M_Int_Glass"
if lib.does_asset_exist(gpath): lib.delete_asset(gpath)
g = tools.create_asset("M_Int_Glass", "/Game/Interior/Mats", unreal.Material, unreal.MaterialFactoryNew())
g.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
g.set_editor_property("two_sided", True)
gc = MEL.create_material_expression(g, unreal.MaterialExpressionConstant3Vector, -500, -100); gc.set_editor_property("constant", unreal.LinearColor(0.75, 0.88, 1.0, 1.0))
go = MEL.create_material_expression(g, unreal.MaterialExpressionConstant, -500, 100); go.set_editor_property("r", 0.55)
gr = MEL.create_material_expression(g, unreal.MaterialExpressionConstant, -500, 200); gr.set_editor_property("r", 0.05)
ge = MEL.create_material_expression(g, unreal.MaterialExpressionConstant3Vector, -500, -300); ge.set_editor_property("constant", unreal.LinearColor(0.50, 0.68, 0.95, 1.0))
MEL.connect_material_property(ge, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)   # (a pale daylight glow: the pane never reads black)
MEL.connect_material_property(gc, "", unreal.MaterialProperty.MP_BASE_COLOR)
MEL.connect_material_property(go, "", unreal.MaterialProperty.MP_OPACITY)
MEL.connect_material_property(gr, "", unreal.MaterialProperty.MP_ROUGHNESS)
MEL.recompile_material(g)
lib.save_asset(gpath)
print("INTFIX glass built")
# slots of the shell pieces, for the room lists' Mat column
for mp in ("Wall_001", "Wall_002", "Floor_002", "Bar_001"):
    m = lib.load_asset("/Game/Medieval_Tavern/Meshes/Modular/SM_" + mp)
    try:
        print("INTFIX slots", mp, [(str(sm.material_slot_name), sm.material_interface.get_name() if sm.material_interface else None) for sm in m.static_materials])
    except Exception as e: print("INTFIX slots failed", mp, e)
print("INTFIX done")
