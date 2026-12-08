# The Deeps' cave rock (2026-12-08, AAA cave pass, agent caves; Docs/Polish/Caves.md): /Game/Caves/M_DeepRock.
# Run by Tools\BuildDeepRock.ps1 (a windowless editor, this project's editor closed). Safe to run again: rebuilt from scratch.
#
# The rock past the first 2.5 m of each passage (Source/Jeebsland/DeepCaves.cpp, mesh section 1; the mouths keep M_Ground so they match
# the hill). It starts from exactly M_Ground's stone (the same photo rock without a repeat, the same triplanar sides, the same strata,
# gullies and far photo, the same palette grade), so the two meet without a seam, and adds what a cave needs, from the mesh's vertex colour:
#   R  floor: damp silt deep in, moss and earth near the mouths (only where the point and every face round it look up)
#   G  wet: by the lake, under and round each drip, and seeps down the walls: darker, glossy (the torches' highlights run on it)
#   B  crevice: how shut in the point is (the air's room along its normal): darker in cracks and corners, so the shapes read
#   A  torch warmth: near a wall torch, a warm bounce that fades over about 9 m (Bounce), so a lit room's corners read; never in a dark passage
# UV2.x: how deep inside (0 at the mouth, 1 from 9 m in): no sky light there (ambient occlusion), as M_Ground.
# Parameters (set live from jeeb.Deep.Bounce / jeeb.Deep.Wet by ADeepCaves): Bounce, Wet, CaveTint, RockTint.
import os
import sys
import unreal

os.environ["JEEB_WORLD_ONLY"] = "import"   # (world_material.py: only its helpers, it builds nothing)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import world_material as wm   # noqa: E402
import grass_field            # noqa: E402
import palette                # noqa: E402

lib = unreal.MaterialEditingLibrary
load = unreal.EditorAssetLibrary.load_asset


def fresh(path, name):
    full = path + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(full):
        unreal.EditorAssetLibrary.delete_asset(full)
    return unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, path, unreal.Material, unreal.MaterialFactoryNew())


def build():
    rock_tex, patches = load("/Game/T_Rock"), load("/Game/T_Patches")
    if rock_tex is None or patches is None:
        raise RuntimeError("DEEPROCK T_Rock or T_Patches missing")
    mat = fresh("/Game/Caves", "M_DeepRock")
    g = wm.Graph(mat)
    wp = g.node(unreal.MaterialExpressionWorldPosition)
    xy = g.mask(wp, True, True)
    vc = g.node(unreal.MaterialExpressionVertexColor)
    nrm = g.node(unreal.MaterialExpressionVertexNormalWS)
    depth = g.node(unreal.MaterialExpressionPixelDepth)
    uv2 = g.node(unreal.MaterialExpressionTextureCoordinate)
    uv2.set_editor_property("coordinate_index", 2)
    inside = g.sat(g.mask(uv2, True, False))

    # ---- M_Ground's stone (world_material.build_ground, the rock part), node for node
    rag_a = g.mask(g.tex(patches, g.mul(xy, 1.0 / 170.0)), True, False)
    rag_b = g.mask(g.tex(patches, g.mul(grass_field.rot37(g, xy, 731.0), 1.0 / 263.0)), True, False)
    rag_c = g.mask(g.tex(patches, g.mul(g.add(xy, -1913.0), 1.0 / 410.0)), True, False)
    rag = g.add(g.mul(g.add(g.mul(g.addn(g.addn(rag_a, rag_b), rag_c), 1.0 / 3.0), -0.5), 1.7), 0.5)
    top = wm.rock_untiled(g, rock_tex, xy, patches, 450.0)
    nx = g.one(unreal.MaterialExpressionAbs, g.mask(nrm, True, False))
    ny = g.one(unreal.MaterialExpressionAbs, g.mask(g.mask(nrm, False, True), True, False))
    nz = g.mask(g.mask(nrm, False, False, True), True, False)
    anz = g.one(unreal.MaterialExpressionAbs, nz)
    wz = g.mask(g.mask(wp, False, False, True), True, False)
    side_a = wm.rock_untiled(g, rock_tex, g.append(g.mask(wp, True, False), wz), patches, 450.0)
    side_b = wm.rock_untiled(g, rock_tex, g.append(g.mask(g.mask(wp, False, True), True, False), wz), patches, 450.0)
    side = g.lerp(side_a, side_b, g.ramp(g.subn(nx, ny), -0.2, 0.2))
    rock = g.lerp(top, side, g.ramp(g.addn(g.one(unreal.MaterialExpressionOneMinus, anz), g.mul(rag, 0.1)), 0.42, 0.58))
    face_x = g.ramp(g.subn(nx, ny), -0.3, 0.3)

    def wall_marks(wall_d, salt):
        wall_far = g.append(wall_d, wz)
        big_pic = wm.rock_picture(g, rock_tex, g.mul(g.add(wall_far, 4409.0 + salt), 1.0 / 2300.0))
        wall_d = g.add(wall_d, salt)
        bend = g.mask(g.tex(patches, g.append(g.mul(g.add(wall_d, 2713.0), 1.0 / 2900.0), g.mul(wz, 1.0 / 2900.0))), True, False)
        bend2 = g.mask(g.tex(patches, g.append(g.mul(g.add(wall_d, -941.0), 1.0 / 730.0), g.mul(g.add(wz, 190.0), 1.0 / 1100.0))), True, False)
        fault_a = g.ramp(g.mask(g.tex(patches, g.append(g.mul(g.add(wall_d, 6007.0), 1.0 / 6100.0), g.mul(wz, 1.0 / 23000.0))), True, False), 0.49, 0.51)
        fault_b = g.ramp(g.mask(g.tex(patches, g.append(g.mul(g.add(wall_d, -2203.0), 1.0 / 2700.0), g.mul(g.add(wz, 900.0), 1.0 / 17000.0))), True, False), 0.47, 0.49)
        bed = g.addn(g.addn(wz, g.mul(wall_d, 0.05)), g.mul(g.add(bend, -0.5), 800.0))
        bed = g.addn(g.addn(bed, g.mul(g.add(bend2, -0.5), 110.0)), g.addn(g.mul(fault_a, 350.0), g.mul(fault_b, -150.0)))
        band1 = g.mask(g.tex(patches, g.append(g.mul(wall_d, 1.0 / 5200.0), g.mul(bed, 1.0 / 1700.0))), True, False)
        band2 = g.mask(g.tex(patches, g.append(g.mul(g.add(wall_d, 3331.0), 1.0 / 2900.0), g.mul(g.add(bed, 77.0), 1.0 / 730.0))), True, False)
        band3 = g.mask(g.tex(patches, g.append(g.mul(g.add(wall_d, 517.0), 1.0 / 1300.0), g.mul(g.add(bed, 311.0), 1.0 / 290.0))), True, False)
        gully_a = g.mask(g.tex(patches, g.append(g.mul(g.add(wall_d, 1201.0), 1.0 / 2300.0), g.mul(wz, 1.0 / 9000.0))), True, False)
        gully_b = g.mask(g.tex(patches, g.append(g.mul(g.add(wall_d, -777.0), 1.0 / 870.0), g.mul(g.add(wz, 500.0), 1.0 / 6100.0))), True, False)
        gully = g.addn(g.mul(gully_a, 0.6), g.mul(gully_b, 0.4))
        gully_c = g.mask(g.tex(patches, g.append(g.mul(g.add(g.addn(wall_d, g.mul(wz, 0.35)), 4321.0), 1.0 / 1100.0), g.mul(g.add(wz, -2600.0), 1.0 / 1400.0))), True, False)
        gully = g.lerp(g.c(0.75), gully, g.ramp(gully_c, 0.3, 0.6))
        strata = g.lerpc(0.68, 1.3, g.ramp(g.addn(g.addn(g.mul(band1, 0.45), g.mul(band2, 0.35)), g.mul(band3, 0.2)), 0.36, 0.64))
        beds = g.lerp(g.c3((1.2, 1.06, 0.86)), g.c3((0.96, 1.0, 1.06)), g.ramp(band2, 0.35, 0.65))
        gullies = g.lerpc(0.8, 1.0, g.ramp(gully, 0.25, 0.5))
        return big_pic, g.muln(g.muln(beds, strata), gullies), band2

    wx = g.mask(wp, True, False)
    wy = g.mask(g.mask(wp, False, True), True, False)
    pic_a, marks_a, b2_a = wall_marks(wx, 0.0)
    pic_b, marks_b, b2_b = wall_marks(wy, 1733.0)
    big_pic = g.lerp(pic_a, pic_b, face_x)
    marks = g.lerp(marks_a, marks_b, face_x)
    band2 = g.lerp(b2_a, b2_b, face_x)
    rock = g.lerp(rock, g.lerp(palette.colour(mat, "RockFar"), big_pic, g.c(0.55)), g.ramp(depth, 2500.0, 9000.0))
    tone = g.mask(g.tex(patches, g.mul(g.add(xy, -6131.0), 1.0 / 6500.0)), True, False)
    warmcool = g.lerp(g.c3((1.08, 1.0, 0.9)), g.c3((0.92, 0.97, 1.05)), tone)
    wall = g.ramp(g.one(unreal.MaterialExpressionOneMinus, anz), 0.35, 0.6)
    shaped = g.muln(g.muln(rock, marks), warmcool)
    shaped = g.muln(shaped, g.lerpc(1.0, 1.18, g.ramp(nz, 0.25, 0.6)))
    rock = g.lerp(rock, shaped, wall)
    # (lichen on ledges: only near the mouths, where light gets in)
    lichen = g.muln(g.muln(g.muln(g.ramp(nz, 0.2, 0.45), g.ramp(band2, 0.55, 0.75)), wall), g.one(unreal.MaterialExpressionOneMinus, inside))
    rock = g.lerp(rock, g.c3((0.06, 0.075, 0.035)), g.mul(lichen, 0.6))
    rock = g.muln(rock, g.vector("RockTint", wm.ROCK_TINT))
    rock = grass_field.ground_lift(g, rock)
    rock = palette.grade_world(mat, rock)

    # ---- the cave's own
    # deeper in, the stone a touch darker and cooler (no sky has bleached it), in broad patches so no two stretches match
    big = g.mask(g.tex(patches, g.mul(grass_field.rot37(g, xy, 2917.0), 1.0 / 3700.0)), True, False)
    cave_tint = g.muln(g.vector("CaveTint", (0.86, 0.87, 0.92)), g.lerpc(0.9, 1.1, big))
    col = g.lerp(rock, g.muln(rock, cave_tint), inside)
    # floors: moss and earth near the mouths, damp grey-brown silt deeper in; a ragged edge (three noises, one turned)
    floor_n = g.addn(g.mul(g.add(rag, -0.5), 0.6), g.mul(g.add(big, -0.5), 0.5))
    floor_amt = g.sat(g.mul(g.add(g.addn(g.mul(g.mask(vc, True, False), 1.5), floor_n), -0.45), 2.2))
    silt = g.lerp(g.muln(rock, g.c3((0.62, 0.58, 0.55))), g.c3((0.045, 0.040, 0.034)), g.c(0.45))
    moss = g.muln(g.lerpc(0.7, 1.25, rag), g.c3((0.040, 0.055, 0.020)))
    floor_col = g.lerp(moss, silt, g.ramp(inside, 0.15, 0.6))
    col = g.lerp(col, floor_col, floor_amt)
    # crevices: darker, so the rock's shapes read even in flat light
    crev = g.mask(g.mask(vc, False, False, True), True, False)
    col = g.muln(col, g.lerpc(1.0, 0.36, crev))
    # wet: by the lake, drips and seeps (with a fine broken edge, so a wet patch is never one smooth blob)
    wet_v = g.mask(g.mask(vc, False, True), True, False)
    fleck = g.mask(g.tex(patches, g.mul(grass_field.rot37(g, g.append(g.addn(wx, wy), wz), 377.0), 1.0 / 95.0)), True, False)
    wet = g.sat(g.mul(g.add(g.addn(g.muln(wet_v, g.scalar("Wet", 1.0)), g.mul(g.add(fleck, -0.5), 0.35)), -0.12), 1.6))
    col = g.muln(col, g.lerpc(1.0, 0.52, wet))
    # warm torch bounce: a little of the torches' colour off the nearby rock, less in the crevices
    warm = g.mul(vc, 1.0, "A")
    bounce = g.muln(g.muln(g.muln(col, g.c3((1.0, 0.48, 0.2))), g.mul(g.muln(warm, warm), 1.0)), g.scalar("Bounce", 1.0))
    bounce = g.muln(g.muln(bounce, g.lerpc(1.0, 0.4, crev)), g.c(0.22))

    g.out(col, unreal.MaterialProperty.MP_BASE_COLOR)
    g.out(g.lerp(g.c(0.88), g.c(0.16), wet), unreal.MaterialProperty.MP_ROUGHNESS)
    g.out(g.lerp(g.c(0.2), g.c(0.62), wet), unreal.MaterialProperty.MP_SPECULAR)
    g.out(g.one(unreal.MaterialExpressionOneMinus, inside), unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    g.out(bounce, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    lib.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset("/Game/Caves/M_DeepRock")
    unreal.log("DEEPROCK built M_DeepRock")


build()
