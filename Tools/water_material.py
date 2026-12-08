# Builds M_Water (2026-11-13) and M_Waterfall (2026-12-08, the waterfalls: build_waterfall), the material on every water sheet: the sea and the rivers (WorldTerrain.cpp), the original
# square's pond (Pond.cpp), the castle's moat (Castle.cpp) and MoveLab's pond, all set through JeebWater.h. Pictures:
# Tools/water_textures.py (T_WaterN, T_WaterFoam). Run by Tools\BuildWater.ps1 in a windowless editor (editor closed).
#
# The look (owner, 2026-11-13: "more realistic ... right now the pond and lake are just flat blue"; CLAUDE.md art direction,
# Breath of the Wild meets real water): Unreal's Single Layer Water shading (no Water plugin, no Lumen needed). The water is
# see-through and tints what is under it by depth: clear in the shallows by the banks, teal over a metre or so, deep blue-green
# further down, so the shore has no hard colour edge and the knight's legs show when he wades. The sky and the banks reflect
# in it (screen-space reflections and the sky light), more at grazing angles (Fresnel), and the sun glints on small wind
# ripples: a ripple picture at two sizes crossing each other plus a slow broad swell. Rivers flow: the sheets carry the
# river's direction in their vertex colours (R, G = direction x 0.5 + 0.5, B = 0; still water is white), and the ripples drift
# downstream (a flow map: two copies half a cycle apart, faded across so the drift never visibly resets). A soft broken foam
# line where the water meets the bank or a wading leg. Far away the ripples calm and roughen so they never shimmer.
#
# Every number the look depends on is a material parameter; JeebWater.cpp's jeeb.Water.* console variables override them in
# a running game for tuning (no build).
import math
import os
import sys
import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import water_textures   # noqa: E402
import palette          # noqa: E402  (2026-11-15: the water's colours are the world palette's, Content/Data/Palette.ini; the game pushes them, graded)

# Water by depth, per centimetre (Single Layer Water's units). Absorption takes red first, so depth turns teal then blue-green;
# scattering gives the water its own body colour where it is too deep to see the bottom.
ABSORPTION = palette.rgb("WaterAbsorb")   # (owner 2026-11-13: dark natural slate, not bright blue, like a calm river below a weir)
SCATTERING = palette.rgb("WaterScatter")   # (the slate body colour, matched to the owner's river picture at noon: about sRGB 63,77,87.
                                        # The sun lights it, so WaterLook.cpp fades it to a tenth at the low sun, else orange mud
                                        # striped with tree shadows; the emissive Glow below keeps that water a dim slate instead)
PHASE_G = 0.25
BEHIND_TINT = palette.rgb("WaterBehind")   # what is seen through the water: a touch green-brown, like a real riverbed
ROUGHNESS = 0.23       # (lower and the sky's reflection breaks into hard white blotches)
ROUGHNESS_FAR = 0.25
SPECULAR = 0.25        # real water
RIPPLE = 0.28          # ripple strength (1 tilts the ripples up to 35 degrees: choppy, glittering everywhere)
FLOW_SPEED = 55.0      # cm/s downstream on the rivers
FOAM = 0.0            # (2026-11-21, owner: the foam made a hard pale line where the water meets the bank; without it the water fades into the bank by depth. jeeb.Water.Foam brings it back)
FOAM_DEPTH = 10.0      # cm of water under which the foam line runs
FOAM_COLOR = palette.rgb("WaterFoam")   # greyish, not white
GLOW = (0.0, 0.0, 0.0)  # a faint even slate light of the water's own (emissive, so no tree-shadow stripes); the game sets it by
                        # the sun's height (jeeb.Water.Glow / GlowDusk in WaterLook.cpp) so the low-sun water is dim slate, not black
FLOW_PERIOD = 3.0      # seconds per flow-map cycle
RAPID_SPEED = 2.6      # (2026-12-08) the flow in the heart of a rapid, times the calm river's
RAPID_RIPPLE = 2.2     # its ripples, times the calm river's
RAPID_FOAM = 1.0       # how much of a rapid breaks white (jeeb.Water.RapidFoam)
RAPID_COLOR = (0.74, 0.79, 0.82)   # white water: a clean light grey (sunlit, it reads white; never paper white)

tools = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.MaterialEditingLibrary


def fresh_material(name):
    if unreal.EditorAssetLibrary.does_asset_exist("/Game/" + name):
        unreal.EditorAssetLibrary.delete_asset("/Game/" + name)
    return tools.create_asset(name, "/Game", unreal.Material, unreal.MaterialFactoryNew())


def import_texture(png, name, normal=False):
    task = unreal.AssetImportTask()
    task.filename = png
    task.destination_path = "/Game"
    task.destination_name = name
    task.replace_existing = True
    task.automated = True
    task.save = True
    tools.import_asset_tasks([task])
    tex = unreal.EditorAssetLibrary.load_asset("/Game/" + name)
    if tex is None:
        raise RuntimeError("WATERDIAG the picture " + name + " did not import")
    if normal:
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("srgb", False)
    else:
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_GRAYSCALE)
        tex.set_editor_property("srgb", False)
    unreal.EditorAssetLibrary.save_asset("/Game/" + name)
    return tex


class Graph:
    """Small helpers for wiring material nodes (as world_material.py's)"""

    def __init__(self, mat):
        self.mat = mat

    def node(self, cls, **props):
        n = lib.create_material_expression(self.mat, cls, 0, 0)
        for k, v in props.items():
            n.set_editor_property(k, v)
        return n

    def link(self, a, b, pin="", out=""):
        if not lib.connect_material_expressions(a, out, b, pin):
            unreal.log_warning("WATERDIAG could not connect %s.%s -> %s.%s" % (a.get_name(), out, b.get_name(), pin))

    def c(self, v):
        return self.node(unreal.MaterialExpressionConstant, r=v)

    def c2(self, x, y):
        return self.node(unreal.MaterialExpressionConstant2Vector, r=x, g=y)

    def c3(self, rgb):
        return self.node(unreal.MaterialExpressionConstant3Vector, constant=unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))

    def mul(self, a, k, out=""):
        n = self.node(unreal.MaterialExpressionMultiply, const_b=k); self.link(a, n, "A", out); return n

    def add(self, a, k, out=""):
        n = self.node(unreal.MaterialExpressionAdd, const_b=k); self.link(a, n, "A", out); return n

    def muln(self, a, b):
        n = self.node(unreal.MaterialExpressionMultiply); self.link(a, n, "A"); self.link(b, n, "B"); return n

    def addn(self, a, b):
        n = self.node(unreal.MaterialExpressionAdd); self.link(a, n, "A"); self.link(b, n, "B"); return n

    def subn(self, a, b):
        n = self.node(unreal.MaterialExpressionSubtract); self.link(a, n, "A"); self.link(b, n, "B"); return n

    def one(self, cls, a):
        n = self.node(cls); self.link(a, n, ""); return n

    def sat(self, a):
        return self.one(unreal.MaterialExpressionSaturate, a)

    def lerp(self, a, b, alpha):
        n = self.node(unreal.MaterialExpressionLinearInterpolate)
        self.link(a, n, "A"); self.link(b, n, "B"); self.link(alpha, n, "Alpha")
        return n

    def lerpc(self, a_const, b_const, alpha):
        n = self.node(unreal.MaterialExpressionLinearInterpolate, const_a=a_const, const_b=b_const)
        self.link(alpha, n, "Alpha")
        return n

    def ramp(self, a, lo, hi):
        return self.sat(self.mul(self.add(a, -lo), 1.0 / (hi - lo)))

    def mask(self, a, r, g, b=False, alpha=False):
        n = self.node(unreal.MaterialExpressionComponentMask, r=r, g=g, b=b, a=alpha); self.link(a, n); return n

    def append(self, a, b):
        n = self.node(unreal.MaterialExpressionAppendVector); self.link(a, n, "A"); self.link(b, n, "B"); return n

    def tex(self, texture, uv, normal=False):
        n = self.node(unreal.MaterialExpressionTextureSample, texture=texture)
        n.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL if normal else unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE)
        self.link(uv, n, "UVs")
        return n

    def vector(self, name, rgb):
        return self.node(unreal.MaterialExpressionVectorParameter, parameter_name=name, default_value=unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))

    def scalar(self, name, v):
        return self.node(unreal.MaterialExpressionScalarParameter, parameter_name=name, default_value=v)

    def out(self, a, prop, pin=""):
        if not lib.connect_material_property(a, pin, prop):
            unreal.log_warning("WATERDIAG could not connect to " + str(prop))


def build(normal_tex, foam_tex):
    mat = fresh_material("M_Water")
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_SINGLE_LAYER_WATER)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("tangent_space_normal", False)   # the sheets are flat and have no UVs: the normal is built in world space
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    # (2026-11-17, owner: the water "shows up multiple times in the same frame", like the leaves and bats did) The ripples and the
    # foam move by Time in the material, which no motion vector describes (the sheets stand still). TSR (HIGH) took the drifting
    # ripples for flicker and thin detail and kept blending older frames' ripples in, so each glint and reflection patch smeared into
    # several faint copies along the flow and the camera's turn. "Has Pixel Animation" marks every water pixel in the velocity buffer
    # so TSR treats it as moving: it turns off the anti-flicker and thin-geometry history keeping there and takes the new frame.
    mat.set_editor_property("has_pixel_animation", True)
    g = Graph(mat)

    wp = g.node(unreal.MaterialExpressionWorldPosition)
    xy = g.mask(wp, True, True)
    # the same, turned 35 degrees (90 until 2026-12-07: two sets of crests at right angles boxed the reflection into cells)
    CA, SA = math.cos(math.radians(35.0)), math.sin(math.radians(35.0))

    def turn(v):
        vx, vy = g.mask(v, True, False), g.mask(v, False, True)
        return g.append(g.addn(g.mul(vx, CA), g.mul(vy, -SA)), g.addn(g.mul(vx, SA), g.mul(vy, CA)))
    yx = turn(xy)
    t = g.node(unreal.MaterialExpressionTime)
    vc = g.node(unreal.MaterialExpressionVertexColor)
    depth = g.node(unreal.MaterialExpressionPixelDepth)
    far = g.ramp(depth, 1500.0, 9000.0)

    # Flow (rivers): the direction from the vertex colour, nothing on still water (white)
    still = g.mask(vc, False, False, True)
    flow = g.muln(g.add(g.mul(g.mask(vc, True, True), 2.0), -1.0), g.one(unreal.MaterialExpressionOneMinus, still))
    # (2026-12-08, agent lights: rapids) white water where the river runs fast: the sheet's vertex alpha is 1 - how much (WorldMap.h RapidAt:
    # the narrowest reaches and the main river's first stretch, out in the channel only, never by the bank or on still water). There the
    # water runs faster, ripples harder and breaks into drifting white foam
    rapid = g.node(unreal.MaterialExpressionOneMinus); g.link(vc, rapid, "", "A")   # (the vertex colour's main output is RGB only: alpha is its A pin)
    flow = g.muln(flow, g.muln(g.scalar("FlowSpeed", FLOW_SPEED), g.add(g.mul(rapid, RAPID_SPEED - 1.0), 1.0)))
    cyc = g.mul(t, 1.0 / FLOW_PERIOD)
    ph0 = g.one(unreal.MaterialExpressionFrac, cyc)
    ph1 = g.one(unreal.MaterialExpressionFrac, g.add(cyc, 0.5))
    blend = g.one(unreal.MaterialExpressionAbs, g.add(g.mul(ph0, 2.0), -1.0))   # 1 where copy 0 resets, so copy 1 shows then
    off0 = g.mul(g.muln(flow, ph0), FLOW_PERIOD)   # how far each copy has drifted (cm)
    off1 = g.mul(g.muln(flow, ph1), FLOW_PERIOD)
    off0r = turn(off0)   # (turned like yx)
    off1r = turn(off1)

    # The ripples: one picture at 4.2 m drifting with the wind, the same turned 35 degrees at 2.3 m drifting across it
    def ripple_a(off):
        return g.tex(normal_tex, g.addn(g.mul(g.subn(xy, off), 1.0 / 420.0), g.muln(t, g.c2(0.011, 0.006))), True)

    def ripple_b(off):
        return g.tex(normal_tex, g.addn(g.mul(g.subn(yx, off), 1.0 / 230.0), g.muln(t, g.c2(-0.013, 0.010))), True)

    na = g.lerp(ripple_a(off0), ripple_a(off1), blend)
    nb = g.lerp(ripple_b(off0r), ripple_b(off1r), blend)
    swell = g.tex(normal_tex, g.addn(g.mul(g.add(xy, 5100.0), 1.0 / 2900.0), g.muln(t, g.c2(0.0024, -0.0016))), True)
    slope = g.addn(g.addn(g.mul(g.mask(na, True, True), 0.42), g.mul(g.mask(nb, True, True), 0.30)), g.mul(g.mask(swell, True, True), 0.45))
    calm = g.lerpc(1.0, 0.30, far)   # far away the ripples calm (no shimmer)
    slope = g.muln(g.muln(slope, calm), g.scalar("Ripple", RIPPLE))
    slope = g.muln(slope, g.add(g.mul(rapid, RAPID_RIPPLE - 1.0), 1.0))   # (choppier in the rapids)
    normal = g.one(unreal.MaterialExpressionNormalize, g.append(slope, g.c(1.0)))
    g.out(normal, unreal.MaterialProperty.MP_NORMAL)

    rough = g.lerp(g.scalar("Roughness", ROUGHNESS), g.scalar("RoughnessFar", ROUGHNESS_FAR), far)
    g.out(rough, unreal.MaterialProperty.MP_ROUGHNESS)
    g.out(g.scalar("Specular", SPECULAR), unreal.MaterialProperty.MP_SPECULAR)
    g.out(g.c(0.0), unreal.MaterialProperty.MP_METALLIC)

    # Foam where the water is only a few centimetres deep over the bank (or a wading leg), broken into blobs
    behind = g.node(unreal.MaterialExpressionSceneDepthWithoutWater)
    try:
        behind.set_editor_property("fallback_depth", 100000.0)   # (anything not drawn behind: deep)
    except Exception:
        pass
    cam = g.node(unreal.MaterialExpressionCameraVectorWS)
    upness = g.one(unreal.MaterialExpressionAbs, g.mask(cam, False, False, True))
    thick = g.muln(g.subn(behind, depth), g.add(g.mul(upness, 0.85), 0.15))   # roughly the depth straight down
    per = g.node(unreal.MaterialExpressionDivide)
    g.link(thick, per, "A"); g.link(g.scalar("FoamDepth", FOAM_DEPTH), per, "B")
    shore = g.one(unreal.MaterialExpressionOneMinus, g.sat(per))
    blobs = g.mask(g.tex(foam_tex, g.addn(g.mul(xy, 1.0 / 190.0), g.muln(t, g.c2(0.012, 0.007)))), True, False)
    foam = g.sat(g.mul(g.subn(shore, g.mul(blobs, 1.25)), 3.0))   # (the blobs cut wide gaps right through the line)
    foam = g.muln(foam, shore)   # exactly none away from the shore: even 0.05 of foam shows in Single Layer Water as pale
                                 # hard-edged patches in the shape of the blob texture's gaps
    foam = g.muln(g.muln(foam, g.scalar("Foam", FOAM)), g.lerpc(1.0, 0.35, far))
    # The rapids' white water (2026-12-08): the foam picture at two sizes (3.1 m and 1.3 m, the smaller turned like the ripples), both
    # carried downstream by the flow map's own offsets (so it drifts with the current and never visibly resets), summed and cut into
    # patches; how much of the surface breaks white grows with the rapid share. Exactly none where the share is 0 (multiplied by it),
    # so no pale haze over the calm reaches (see the shore foam's note above)
    def white(off, offr):
        a = g.mask(g.tex(foam_tex, g.addn(g.mul(g.subn(xy, off), 1.0 / 310.0), g.muln(t, g.c2(0.004, -0.003)))), True, False)
        b = g.mask(g.tex(foam_tex, g.addn(g.mul(g.subn(yx, offr), 1.0 / 130.0), g.muln(t, g.c2(-0.006, 0.005)))), True, False)
        return g.addn(g.mul(a, 0.55), g.mul(b, 0.45))
    wn = g.lerp(white(off0, off0r), white(off1, off1r), blend)
    cover = g.sat(g.muln(rapid, g.scalar("RapidFoam", RAPID_FOAM)))
    cut = g.add(g.mul(cover, -0.62), 0.92)   # (the noise level above which it is white: 0.92 at the edge of a rapid, 0.30 at its heart)
    rfoam = g.muln(g.sat(g.mul(g.subn(wn, cut), 3.5)), cover)
    rfoam = g.muln(rfoam, g.lerpc(1.0, 0.6, far))
    both = g.node(unreal.MaterialExpressionMax); g.link(foam, both, "A"); g.link(rfoam, both, "B")
    shore_part = foam
    foam = both
    g.out(foam, unreal.MaterialProperty.MP_OPACITY)   # (in Single Layer Water, opacity is how much of the surface is foam)
    # the shore foam's grey, the white water a cleaner white-grey (each where it is the larger)
    pick = g.sat(g.mul(g.subn(rfoam, shore_part), 8.0))
    g.out(g.lerp(g.vector("FoamColor", FOAM_COLOR), g.vector("RapidColor", RAPID_COLOR), pick), unreal.MaterialProperty.MP_BASE_COLOR)
    g.out(g.muln(g.vector("Glow", GLOW), g.one(unreal.MaterialExpressionOneMinus, foam)), unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    # The water's body: what it does to light by depth
    out = g.node(unreal.MaterialExpressionSingleLayerWaterMaterialOutput)
    def link_pin(src, names):
        for nm in names:   # (the pins' names, with or without spaces depending on the engine version)
            if lib.connect_material_expressions(src, "", out, nm):
                return
        unreal.log_error("WATERDIAG could not connect the water output pin " + names[0])

    link_pin(g.vector("Scattering", SCATTERING), ("ScatteringCoefficients", "Scattering Coefficients"))
    link_pin(g.vector("Absorption", ABSORPTION), ("AbsorptionCoefficients", "Absorption Coefficients"))
    link_pin(g.scalar("PhaseG", PHASE_G), ("PhaseG", "Phase G"))
    link_pin(g.vector("BehindTint", BEHIND_TINT), ("ColorScaleBehindWater", "Color Scale Behind Water"))

    lib.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset("/Game/M_Water")
    unreal.log("WATERDIAG built M_Water")


def build_waterfall(foam_tex):
    """M_Waterfall (2026-12-08, agent lights): the falling water of the waterfalls (Waterfalls.cpp) and the white water where each lands.
    Unlit and see-through: its colour is the light of the hour (the game sets Light, ADayNight::TrailLight, and Bright), so it never goes
    dark in the cliff's shadow or glows at night. The mesh's UVs are metres: U across, V down the fall (or out from the foot, on the pool).
    The foam picture runs down it in long streaks at two sizes and speeds (the water speeds up as it falls), cut into white sheets with
    darker, thinner water between. Vertex colour: R fades the sides, G the top and bottom, B is the speed (1 on the fall, about 0.15 on
    the pool), A the overall share. Each pixel moves by Time with no motion vector, so it has Pixel Animation (Docs/ReviewLessons.md:
    water ghosts), and it fades where it meets the rock and the river (depth fade) so no hard line shows."""
    mat = fresh_material("M_Waterfall")
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("has_pixel_animation", True)
    # (no Output Velocity: a translucent material that writes velocity writes depth too, and then cannot read the depth its soft
    # depth fade needs; the soft edge against the rock and the river matters more. The 120 fps film decides whether it smears)
    g = Graph(mat)
    uv = g.node(unreal.MaterialExpressionTextureCoordinate)
    u = g.mask(uv, True, False)
    v = g.mask(uv, False, True)
    t = g.node(unreal.MaterialExpressionTime)
    vc = g.node(unreal.MaterialExpressionVertexColor)
    speed = g.muln(g.mask(vc, False, False, True), g.scalar("Speed", 1.0))
    def streak(across, down, rate):
        # (U / across, (V - t * rate * speed) / down): long streaks down the fall
        su = g.mul(u, 1.0 / across)
        sv = g.mul(g.subn(v, g.muln(g.mul(t, rate), speed)), 1.0 / down)
        return g.mask(g.tex(foam_tex, g.append(su, sv)), True, False)
    a = streak(1.6, 7.0, 2.4)
    b = streak(0.7, 3.2, 3.6)
    n = g.addn(g.mul(a, 0.6), g.mul(b, 0.4))
    white = g.sat(g.mul(g.add(n, -0.30), 2.2))   # 0 in the thin water between the sheets, 1 in the white
    edge = g.muln(g.mask(vc, True, False), g.mask(vc, False, True))
    va = g.node(unreal.MaterialExpressionMultiply, const_b=1.0); g.link(vc, va, "A", "A")   # (alpha: the A pin)
    share = g.muln(g.muln(edge, va), g.scalar("Opacity", 0.9))
    op = g.muln(g.lerpc(0.35, 1.0, white), share)
    try:
        fade = g.node(unreal.MaterialExpressionDepthFade, fade_distance_default=60.0)
        g.link(op, fade, "Opacity")
        # (60 cm on the fall, where it meets the rock and the river; 2 cm on the white water disc, which lies 3 cm over the water)
        g.link(g.lerpc(2.0, 60.0, g.sat(g.mul(g.add(g.mask(vc, False, False, True), -0.3), 3.0))), fade, "FadeDistance")
        op = fade
    except Exception as e:
        unreal.log("WATERDIAG waterfall depth fade skipped: " + str(e))
    g.out(g.sat(op), unreal.MaterialProperty.MP_OPACITY)
    col = g.lerp(g.vector("Water", (0.30, 0.38, 0.42)), g.vector("White", (0.86, 0.90, 0.93)), white)
    col = g.muln(g.muln(col, g.vector("Light", (1.0, 1.0, 1.0))), g.scalar("Bright", 1.0))
    g.out(col, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    lib.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset("/Game/M_Waterfall")
    unreal.log("WATERDIAG built M_Waterfall")


normal_tex = import_texture(water_textures.water_normal(), "T_WaterN", normal=True)
foam_tex = import_texture(water_textures.water_foam(), "T_WaterFoam")
build(normal_tex, foam_tex)
build_waterfall(foam_tex)
unreal.log("WATERDIAG water material built")
