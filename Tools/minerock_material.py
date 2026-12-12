# The mining rocks' materials (2026-12-11, agent minerocks; Docs/Polish/MineRocks.md). Run by Tools\BuildMineRocks.ps1 after the models are
# imported to /Game/MineRocks (community_import.py with JEEB_COMMUNITY_ROOT): a windowless editor, this project's editor closed.
#
# One look for every ore from shared bodies: the body is the painted Meshy stone mixed with the world's photo rock (as M_Boulder, so the rocks
# suit the ground), and the ore is a layer drawn from T_OreVeins (R veins, G pockets, B speckle) laid on in world space from three sides,
# so every rock shows its own veins from where it stands. The game sets each rock's ore in custom primitive data (MiningRock.cpp):
#   0 snow (the ground's snow at the rock, JeebRockSnow::At)   1 amount (0 = bare: a depleted rock)   2 metal   3 style (0 pockets .. 1 veins)
#   4-7 ore colour (rgb)   8 glow   9 ore roughness
# M_OreAccent: the nuggets and crystals that stand out of the rock, coloured from the same data (their own shading kept as light and dark).
import os
import sys
import unreal

os.environ["JEEB_WORLD_ONLY"] = "import"   # (world_material.py: only its helpers)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import world_material as wm   # noqa: E402
import palette                # noqa: E402

lib = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
ROOT = "/Game/MineRocks"
proj = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def fresh(name):
    full = ROOT + "/" + name
    if eal.does_asset_exist(full):
        eal.delete_asset(full)
    return tools.create_asset(name, ROOT, unreal.Material, unreal.MaterialFactoryNew())


def save(name):
    eal.save_asset(ROOT + "/" + name)
    unreal.log("MINEROCK built " + name)


def cpd(g, name, index, default):
    return g.node(unreal.MaterialExpressionScalarParameter, parameter_name=name, use_custom_primitive_data=True, primitive_data_index=index, default_value=default)


def cpd_vec(g, name, index, rgb):
    return g.node(unreal.MaterialExpressionVectorParameter, parameter_name=name, use_custom_primitive_data=True, primitive_data_index=index,
                  default_value=unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))


def tex_param(g, name, tex, uv, kind):
    st = {"normal": unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, "mask": unreal.MaterialSamplerType.SAMPLERTYPE_MASKS}.get(kind, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    n = g.node(unreal.MaterialExpressionTextureSampleParameter2D, parameter_name=name, texture=tex, sampler_type=st)
    g.link(uv, n, "UVs")
    return n


def import_veins():
    task = unreal.AssetImportTask()
    task.filename = os.path.join(proj, "Art", "MineRocks", "T_OreVeins.png")
    task.destination_path = ROOT; task.destination_name = "T_OreVeins"
    task.replace_existing = True; task.automated = True; task.save = True
    tools.import_asset_tasks([task])
    t = eal.load_asset(ROOT + "/T_OreVeins")
    t.set_editor_property("srgb", False)
    t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    eal.save_asset(ROOT + "/T_OreVeins")
    return t


def body_tex(n, kind):
    return eal.load_asset("%s/%s/T_%s_%s" % (ROOT, n, n, kind))


def build_rock(veins, rock_tex, patches):
    mat = fresh("M_OreRock")
    g = wm.Graph(mat)
    uv = g.node(unreal.MaterialExpressionTextureCoordinate)
    wp = g.node(unreal.MaterialExpressionWorldPosition)
    nrm = g.node(unreal.MaterialExpressionVertexNormalWS)
    nx = g.one(unreal.MaterialExpressionAbs, g.mask(nrm, True, False))
    ny = g.one(unreal.MaterialExpressionAbs, g.mask(g.mask(nrm, False, True), True, False))
    nz = g.mask(g.mask(nrm, False, False, True), True, False)
    wz = g.mask(g.mask(wp, False, False, True), True, False)
    side_w = g.ramp(g.subn(nx, ny), -0.2, 0.2)
    top_w = g.ramp(g.one(unreal.MaterialExpressionAbs, nz), 0.5, 0.8)
    xy = g.mask(wp, True, True)
    xz = g.append(g.mask(wp, True, False), wz)
    yz = g.append(g.mask(g.mask(wp, False, True), True, False), wz)

    def tri(texture, size, off):
        a = g.tex(texture, g.mul(g.add(xz, off), 1.0 / size))
        b = g.tex(texture, g.mul(g.add(yz, off), 1.0 / size))
        t = g.tex(texture, g.mul(g.add(xy, off), 1.0 / size))
        return g.lerp(g.lerp(a, b, side_w), t, top_w)

    # the body: the model's painted stone, half way to the world's photo rock lit by the model's own light and dark
    base = tex_param(g, "BaseTex", body_tex("MineBodyA", "Base"), uv, "color")
    painted = g.mask(base, True, True, True)
    shade = g.lum(painted)
    S = 150.0
    photo = g.lerp(g.lerp(wm.rock_picture(g, rock_tex, g.mul(xz, 1.0 / S)), wm.rock_picture(g, rock_tex, g.mul(yz, 1.0 / S)), side_w),
                   wm.rock_picture(g, rock_tex, g.mul(xy, 1.0 / S)), top_w)
    photo = g.muln(photo, g.lerpc(0.5, 1.3, g.ramp(shade, 0.08, 0.65)))
    body = g.lerp(g.muln(painted, g.vector("PaintTint", (1.0, 1.0, 1.0))), photo, g.scalar("Photo", 0.45))
    body = g.muln(body, g.vector("Tint", (0.9, 0.9, 0.9)))

    # the ore: veins or pockets (style), shown more as the amount rises; a thin dark rim round each so it reads crisply
    vm = tri(veins, 110.0, 0.0)
    pm = tri(veins, 280.0, 333.0)   # (the pockets from a larger tiling: 15-30 cm across, read from a few metres away)
    field = g.lerp(g.mask(pm, False, True), g.mask(vm, True, False), cpd(g, "OreStyle", 3, 0.5))
    # (first look: the veins made an even net over the whole stone) only in broad bands: a slower, turned noise thins them elsewhere
    region = g.mask(tri(patches, 170.0, 777.0), True, False)
    field = g.muln(field, g.lerpc(0.45, 1.15, g.ramp(region, 0.3, 0.7)))
    amount = cpd(g, "OreAmount", 1, 1.0)
    thr = g.lerpc(1.08, 0.3, amount)   # (amount 0: nothing reaches the threshold: bare rock)
    t_hi = g.add(thr, 0.07)
    ore = g.sat(g.muln(g.subn(field, thr), g.c(1.0 / 0.07)))
    near = g.sat(g.muln(g.subn(field, g.add(thr, -0.14)), g.c(1.0 / 0.14)))
    rim = g.sat(g.subn(near, ore))
    speck = g.mask(vm, False, False, True)
    ore_c = cpd_vec(g, "OreColor", 4, (0.85, 0.4, 0.12))
    ore_col = g.muln(g.muln(ore_c, g.lerpc(0.7, 1.25, speck)), g.lerpc(0.75, 1.1, g.ramp(shade, 0.1, 0.6)))
    col = g.muln(body, g.lerpc(1.0, 0.45, rim))
    col = g.lerp(col, ore_col, ore)

    # snow as the world's boulders (only as deep as the ground's at the rock), never over the ore
    s = wm.rock_snow(g)
    big = g.mask(tri(patches, 330.0, 1234.0), True, False)
    up = g.ramp(nz, 0.05, 0.85)
    sfield = g.addn(g.addn(g.mul(s, 0.9), g.mul(g.ramp(up, 0.25, 0.8), 0.9)), g.mul(g.add(big, -0.5), 0.35))
    snow_a = g.muln(g.muln(g.ramp(sfield, 0.95, 1.25), g.ramp(s, 0.02, 0.15)), g.one(unreal.MaterialExpressionOneMinus, ore))
    col = g.lerp(col, palette.colour(mat, "Snow"), g.mul(snow_a, 0.95))

    g.out(palette.grade_world(mat, col), unreal.MaterialProperty.MP_BASE_COLOR)
    g.out(tex_param(g, "NormalTex", body_tex("MineBodyA", "Normal"), uv, "normal"), unreal.MaterialProperty.MP_NORMAL)
    g.out(g.muln(ore, cpd(g, "OreMetal", 2, 0.8)), unreal.MaterialProperty.MP_METALLIC)
    g.out(g.lerp(g.lerpc(0.86, 0.6, snow_a), cpd(g, "OreRough", 9, 0.35), ore), unreal.MaterialProperty.MP_ROUGHNESS)
    g.out(g.lerpc(0.3, 0.5, ore), unreal.MaterialProperty.MP_SPECULAR)
    g.out(g.muln(g.muln(ore_c, g.mul(cpd(g, "OreGlow", 8, 0.0), 0.12)), ore), unreal.MaterialProperty.MP_EMISSIVE_COLOR)   # (the stone's ore glows far less than the crystals)
    lib.recompile_material(mat)
    save("M_OreRock")
    return mat


def build_accent():
    mat = fresh("M_OreAccent")
    g = wm.Graph(mat)
    uv = g.node(unreal.MaterialExpressionTextureCoordinate)
    base = tex_param(g, "BaseTex", body_tex("MineNugget", "Base"), uv, "color")
    shade = g.ramp(g.lum(g.mask(base, True, True, True)), 0.08, 0.85)
    ore_c = cpd_vec(g, "OreColor", 4, (0.85, 0.4, 0.12))
    col = g.muln(ore_c, g.lerpc(0.45, 1.3, shade))
    rim = g.node(unreal.MaterialExpressionFresnel, exponent=2.5, base_reflect_fraction=0.0)
    face = g.lerpc(1.0, 0.5, rim)   # (crystals: each flat facet reads, brightest face-on)
    g.out(palette.grade_world(mat, col), unreal.MaterialProperty.MP_BASE_COLOR)
    g.out(tex_param(g, "NormalTex", body_tex("MineNugget", "Normal"), uv, "normal"), unreal.MaterialProperty.MP_NORMAL)
    g.out(cpd(g, "OreMetal", 2, 0.8), unreal.MaterialProperty.MP_METALLIC)
    g.out(cpd(g, "OreRough", 9, 0.35), unreal.MaterialProperty.MP_ROUGHNESS)
    g.out(g.c(0.5), unreal.MaterialProperty.MP_SPECULAR)
    g.out(g.muln(g.muln(g.muln(ore_c, cpd(g, "OreGlow", 8, 0.0)), face), g.lerpc(0.6, 1.0, shade)), unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    lib.recompile_material(mat)
    save("M_OreAccent")
    return mat


def instance(n, parent, kinds):
    folder = "%s/%s" % (ROOT, n)
    path = "%s/MI_Ore_%s" % (folder, n)
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    mi = tools.create_asset("MI_Ore_" + n, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    lib.set_material_instance_parent(mi, parent)
    for k in kinds:
        lib.set_material_instance_texture_parameter_value(mi, k + "Tex", body_tex(n, k))
    eal.save_asset(path)
    sm = eal.load_asset("%s/SM_%s" % (folder, n))
    for i in range(len(sm.get_editor_property("static_materials"))):
        sm.set_material(i, mi)
    eal.save_asset("%s/SM_%s" % (folder, n))
    old = "%s/MI_%s" % (folder, n)   # (the import's M_TownDecor instance: not used)
    if eal.does_asset_exist(old):
        eal.delete_asset(old)
    unreal.log("MINEROCK %s on %s" % (n, parent.get_name()))


def write_anchors():
    """Where nuggets and crystals may sit on each body (MiningRock.cpp PlaceBits): Content/Data/MineRockAnchors.csv, mesh space (cm).
    Physics traces at BeginPlay found nothing (the body's collision is not ready then), so the spots come from the mesh itself: faces
    that look outward and up (the seam: its face, +Y), above the foot, spread out by farthest-point picking, 28 a body; the first is the
    highest (a gem rock's big crystal)."""
    import math
    rows = ["Body,X,Y,Z,NX,NY,NZ"]
    for n in ("MineBodyA", "MineBodyB", "MineBodyC", "MineSeam"):
        sm = eal.load_asset("%s/%s/SM_%s" % (ROOT, n, n))
        got = unreal.ProceduralMeshLibrary.get_section_from_static_mesh(sm, 0, 0)
        V, T, N = got[0], got[1], got[2]
        hz = max(v.z for v in V)
        cands = []
        for i in range(0, len(T), 3):
            a, b, c = V[T[i]], V[T[i + 1]], V[T[i + 2]]
            p = ((a.x + b.x + c.x) / 3.0, (a.y + b.y + c.y) / 3.0, (a.z + b.z + c.z) / 3.0)
            nx = N[T[i]].x + N[T[i + 1]].x + N[T[i + 2]].x
            ny = N[T[i]].y + N[T[i + 1]].y + N[T[i + 2]].y
            nz = N[T[i]].z + N[T[i + 1]].z + N[T[i + 2]].z
            ln = math.sqrt(nx * nx + ny * ny + nz * nz) or 1.0
            nx, ny, nz = nx / ln, ny / ln, nz / ln
            if p[2] < 0.15 * hz:
                continue
            if n == "MineSeam":
                if ny < 0.35 or p[2] > 0.85 * hz:
                    continue
            elif nz < -0.05:
                continue
            cands.append((p, (nx, ny, nz)))
        if not cands:
            raise RuntimeError("MINEROCK no anchor faces on " + n)
        pick = [max(cands, key=lambda q: q[0][2])]
        dist = [sum((q[0][k] - pick[0][0][k]) ** 2 for k in range(3)) for q in cands]
        while len(pick) < 28:
            j = max(range(len(cands)), key=lambda k: dist[k])
            pick.append(cands[j])
            pj = cands[j][0]
            for k in range(len(cands)):
                pk = cands[k][0]
                d = (pk[0] - pj[0]) ** 2 + (pk[1] - pj[1]) ** 2 + (pk[2] - pj[2]) ** 2
                if d < dist[k]:
                    dist[k] = d
        for p, q in pick:
            rows.append("%s,%.1f,%.1f,%.1f,%.3f,%.3f,%.3f" % (n, p[0], p[1], p[2], q[0], q[1], q[2]))
        unreal.log("MINEROCK anchors %s: %d of %d faces, top %.0f" % (n, len(pick), len(cands), hz))
    with open(os.path.join(proj, "Content", "Data", "MineRockAnchors.csv"), "w") as fh:
        fh.write("\n".join(rows) + "\n")


palette.ensure_mpc()
veins = import_veins()
rock = build_rock(veins, eal.load_asset("/Game/T_Rock"), eal.load_asset("/Game/T_Patches"))
acc = build_accent()
for n in ("MineBodyA", "MineBodyB", "MineBodyC", "MineSeam"):
    instance(n, rock, ("Base", "Normal"))
for n in ("MineNugget", "MineCrystal"):
    instance(n, acc, ("Base", "Normal"))
write_anchors()
unreal.log("MINEROCK done")
