# Builds M_Water (2026-11-13) and M_Waterfall (2026-12-08, the waterfalls: build_waterfall), the material on every water sheet: the sea and the rivers (WorldTerrain.cpp), the original
# square's pond (Pond.cpp), the castle's moat (Castle.cpp) and MoveLab's pond, all set through JeebWater.h. Pictures:
# Tools/water_textures.py (T_WaterN, T_WaterFoam). Run by Tools\BuildWater.ps1 in a windowless editor (editor closed).
#
# The look (owner, 2026-11-13: "more realistic ... right now the pond and lake are just flat blue"; CLAUDE.md art direction,
# Breath of the Wild meets real water): Unreal's Single Layer Water shading (no Water plugin, no Lumen needed). The water is
# see-through and tints what is under it by depth: clear in the shallows by the banks, teal over a metre or so, deep blue-green
# further down, so the shore has no hard colour edge and the knight's legs show when he wades. The sky and the banks reflect
# in it (screen-space reflections and the sky light), more at grazing angles (Fresnel), and the sun glints on small wind
# ripples: two ripple pictures at unrelated sizes crossing each other plus a gentle long undulation (2026-12-09). Rivers flow: the sheets carry the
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


def build(normal_tex, foam_tex, streak_tex=None, normal2_tex=None):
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

    # The ripples (2026-12-09, agent lights: the real fix for the blotchy water, OpenWorld.md item 5). Until now one picture at 4.2 m,
    # the same turned 35 degrees at 2.3 m and once more at 29 m as a "swell" with the largest weight: the old picture kept most of its
    # slope in its longest waves, so the swell and the 4.2 m sampling tilted whole metre-wide patches at once and the sky's reflection
    # broke into blotchy cells. Now two finer pictures with a peaked spectrum (water_textures.py version 3: no big lumps), each its own
    # waves: T_WaterN at 2.9 m drifting with the wind (about 12 cm/s), T_WaterN2, the fine chop, at 1.17 m turned 63 degrees drifting
    # across it the other way (7 cm/s); their sizes are unrelated (2.48 times), so their repeats never line up near or at 20-60 m. A
    # gentle third sampling of T_WaterN at 8.3 m, turned -24 degrees and slow, gives long soft undulations (a fifth of the slope, not
    # the half the swell had). Same number of texture samples as before.
    C63, S63 = math.cos(math.radians(63.0)), math.sin(math.radians(63.0))
    Cm24, Sm24 = math.cos(math.radians(-24.0)), math.sin(math.radians(-24.0))

    def turn_by(v, ca, sa):
        vx, vy = g.mask(v, True, False), g.mask(v, False, True)
        return g.append(g.addn(g.mul(vx, ca), g.mul(vy, -sa)), g.addn(g.mul(vx, sa), g.mul(vy, ca)))
    xq = turn_by(xy, C63, S63)

    def ripple_a(off):
        return g.tex(normal_tex, g.addn(g.mul(g.subn(xy, off), 1.0 / 290.0), g.muln(t, g.c2(0.034, 0.021))), True)

    def ripple_b(off):
        return g.tex(normal2_tex, g.addn(g.mul(g.add(g.subn(xq, turn_by(off, C63, S63)), 37.0), 1.0 / 117.0), g.muln(t, g.c2(-0.050, 0.036))), True)

    na = g.lerp(ripple_a(off0), ripple_a(off1), blend)
    nb = g.lerp(ripple_b(off0), ripple_b(off1), blend)
    swell = g.tex(normal_tex, g.addn(g.mul(g.add(turn_by(xy, Cm24, Sm24), 5100.0), 1.0 / 830.0), g.muln(t, g.c2(0.0062, -0.0041))), True)
    # (the samplings' tilts are turned back into the world's frame: a picture laid turned has its slopes turned too)
    sb = turn_by(g.mask(nb, True, True), C63, -S63)
    sw = turn_by(g.mask(swell, True, True), Cm24, -Sm24)
    slope = g.addn(g.addn(g.mul(g.mask(na, True, True), 0.46), g.mul(sb, 0.36)), g.mul(sw, 0.22))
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
    # (2026-12-08, agent water: gentle shore foam) the line's reach breathes in and out, each stretch of bank at its own time (a 9 m
    # noise sets the phase), and it is broken at two unrelated sizes (1.9 m, and 0.7 m turned) into a ragged lace, never a solid line.
    # Exactly none away from the shore (x shore twice): even 0.05 of foam shows in Single Layer Water as pale hard-edged patches
    big = g.mask(g.tex(foam_tex, g.mul(g.add(xy, 733.0), 1.0 / 900.0)), True, False)
    sn = g.node(unreal.MaterialExpressionSine, period=6.2831853)
    g.link(g.addn(g.mul(t, 0.9), g.mul(big, 6.2831853)), sn)
    per2 = g.node(unreal.MaterialExpressionDivide)
    g.link(thick, per2, "A"); g.link(g.muln(g.scalar("FoamDepth", FOAM_DEPTH), g.add(g.mul(sn, 0.22), 0.78)), per2, "B")
    shore = g.one(unreal.MaterialExpressionOneMinus, g.sat(per2))
    blobs = g.mask(g.tex(foam_tex, g.addn(g.mul(xy, 1.0 / 190.0), g.muln(t, g.c2(0.012, 0.007)))), True, False)
    fine = g.mask(g.tex(foam_tex, g.addn(g.mul(yx, 1.0 / 70.0), g.muln(t, g.c2(-0.020, 0.015)))), True, False)
    foam = g.sat(g.mul(g.add(g.subn(g.subn(shore, g.mul(blobs, 0.8)), g.mul(fine, 0.45)), 0.15), 2.6))
    foam = g.muln(g.muln(foam, shore), shore)
    foam = g.muln(g.muln(g.mul(foam, 0.55), g.scalar("Foam", FOAM)), g.lerpc(1.0, 0.35, far))
    # (water round 2, 2026-12-08) none at the river sheet's own outer ring (UV1.x: 1 on its edge points, 0.5 one 4 m cell in; the sea and
    # the ponds carry no UVs, so 0): the foam's pale straight line along the sheet's edge over a gentle bank is gone
    ring = g.mask(g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=1), True, False)
    inner = g.one(unreal.MaterialExpressionOneMinus, g.sat(ring))
    foam = g.muln(foam, g.muln(inner, inner))
    # The rapids' white water (2026-12-08): the foam picture at two sizes (3.1 m and 1.3 m, the smaller turned like the ripples), both
    # carried downstream by the flow map's own offsets (so it drifts with the current and never visibly resets), summed and cut into
    # patches; how much of the surface breaks white grows with the rapid share. Exactly none where the share is 0 (multiplied by it),
    # so no pale haze over the calm reaches (see the shore foam's note above)
    # (2026-12-08, agent water: the near white water read blotchy, same-sized blobs) The small sampling is now smeared along the current
    # (three taps 40 cm apart down the flow: blobs become streaks, as real white water is), and how much breaks white varies at 11 m
    # (a third sampling, turned 71 degrees, standing still) so neighbouring patches never match
    fl = g.node(unreal.MaterialExpressionDotProduct); g.link(flow, fl, "A"); g.link(flow, fl, "B")
    dirn = g.node(unreal.MaterialExpressionDivide); g.link(flow, dirn, "A"); g.link(g.add(g.one(unreal.MaterialExpressionSquareRoot, fl), 1.0), dirn, "B")
    dirr = turn(dirn)

    def white(off, offr):
        a = None   # (the large sampling smeared too: three taps 1.1 m apart down the flow)
        for k in range(3):
            q = g.addn(g.mul(g.subn(g.subn(xy, off), g.mul(dirn, 110.0 * k)), 1.0 / 310.0), g.muln(t, g.c2(0.004, -0.003)))
            s_ = g.mask(g.tex(foam_tex, q), True, False)
            a = s_ if a is None else g.addn(a, s_)
        a = g.mul(a, 1.0 / 3.0)
        base = g.subn(yx, offr)
        b = None
        for k in range(5):   # (round 3: five taps 30 cm apart at a finer 0.9 m size, so the small white reads as streaks down the flow)
            q = g.addn(g.mul(g.subn(base, g.mul(dirr, 30.0 * k)), 1.0 / 90.0), g.muln(t, g.c2(-0.006, 0.005)))
            s_ = g.mask(g.tex(foam_tex, q), True, False)
            b = s_ if b is None else g.addn(b, s_)
        return g.addn(g.mul(a, 0.35), g.mul(b, 0.65 / 5.0))
    wn = g.lerp(white(off0, off0r), white(off1, off1r), blend)
    # (water round 2, 2026-12-08: the round foam blobs still read as clouds) Most of the white is now the streak picture laid down the
    # channel itself (UV0: x across the river in m, y down it in m; WorldTerrain's river sheets), at 1.6 m and 0.7 m across, 4 m and
    # 2.2 m along, running downstream at 2.2 and 3 m/s: long white streaks down the rapids, the old blobs only a little under them
    if streak_tex is not None:
        ch = g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=0)
        cu, cv = g.mask(ch, True, False), g.mask(ch, False, True)
        st1 = g.mask(g.tex(streak_tex, g.append(g.mul(cu, 1.0 / 1.6), g.mul(g.subn(cv, g.mul(t, 2.2)), 1.0 / 4.0))), True, False)
        st2 = g.mask(g.tex(streak_tex, g.append(g.add(g.mul(cu, 1.0 / 0.7), 0.37), g.add(g.mul(g.subn(cv, g.mul(t, 3.0)), 1.0 / 2.2), 0.5))), True, False)
        wn = g.addn(g.mul(wn, 0.35), g.addn(g.mul(st1, 0.38), g.mul(st2, 0.27)))
    C71, S71 = math.cos(math.radians(71.0)), math.sin(math.radians(71.0))
    xv_, yv_ = g.mask(xy, True, False), g.mask(xy, False, True)
    xy71 = g.append(g.addn(g.mul(xv_, C71), g.mul(yv_, -S71)), g.addn(g.mul(xv_, S71), g.mul(yv_, C71)))
    patchy = g.mask(g.tex(foam_tex, g.mul(g.add(xy71, 2917.0), 1.0 / 1100.0)), True, False)
    cover = g.sat(g.muln(g.muln(rapid, g.scalar("RapidFoam", RAPID_FOAM)), g.lerpc(0.55, 1.3, patchy)))
    cut = g.add(g.mul(cover, -0.62), 0.92)   # (the noise level above which it is white: 0.92 at the edge of a rapid, 0.30 at its heart)
    rfoam = g.muln(g.sat(g.mul(g.subn(wn, cut), 1.8)), cover)   # (2026-12-08: softer edges, was 3.5, then 2.4)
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


def build_waterfall(foam_tex, streak_tex):
    """M_Waterfall (2026-12-08; round 3 by agent water: the set piece, Waterfalls.cpp): the falling water, the foam pool where it lands
    and the spray round it, one material, the part chosen by the vertex colour's B (1 falling water, 0.5 spray, 0 pool).
    Unlit and see-through: its colour is the light of the hour (the game sets Light, ADayNight::TrailLight, and Bright), so it never
    goes dark in the cliff's shadow or glows at night.
    Falling water (UV: U metres across, V metres down from the lip, negative in the spring's mouth; R fades the ragged sides, G the
    ends, A the layer's share): the streaks' texture coordinate down the fall is the time since the water left the lip,
    (sqrt(v0^2 + 2 g V) - v0) / g, minus the time, so every streak falls with the water, speeding up and stretching as it goes: short
    lumps at the lip, long white streaks at the foot. Three samplings (two streak pictures, one foam) at unrelated sizes; thin
    see-through water between white sheets; at the sides only the thickest strands remain, so the edges are ragged, never a ruler line.
    Pool (U metres round, V metres out, R its rim): foam streaming outward, at two sizes and speeds. Spray (U, V across and up in
    3 m units; R the sides, G the top): soft rising billows.
    Every pixel moves by Time with no motion vector: Pixel Animation and Responsive AA, so TSR takes the new frame there rather than
    smearing old ones (Docs/ReviewLessons.md: water ghosts); no Output Velocity (it would break the soft depth fade, ReviewLessons)."""
    mat = fresh_material("M_Waterfall")
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("has_pixel_animation", True)
    for prop in ("enable_responsive_aa",):
        try:
            mat.set_editor_property(prop, True)
        except Exception as e:
            unreal.log("WATERDIAG waterfall %s: %s" % (prop, e))
    g = Graph(mat)
    uv = g.node(unreal.MaterialExpressionTextureCoordinate)
    u = g.mask(uv, True, False)
    v = g.mask(uv, False, True)
    t = g.node(unreal.MaterialExpressionTime)
    vc = g.node(unreal.MaterialExpressionVertexColor)
    r = g.mask(vc, True, False)
    gg = g.mask(vc, False, True)
    b = g.mask(vc, False, False, True)
    va = g.node(unreal.MaterialExpressionMultiply, const_b=1.0); g.link(vc, va, "A", "A")   # (alpha: the A pin)
    w_fall = g.sat(g.mul(g.add(b, -0.7), 5.0))
    w_pool = g.sat(g.mul(g.add(b, -0.3), -5.0))
    w_spray = g.sat(g.subn(g.subn(g.c(1.0), w_fall), w_pool))

    def mono(texture, uvn):
        return g.mask(g.tex(texture, uvn), True, False)

    # -- falling water
    V0, GR = 1.2, 9.8
    vpos = g.node(unreal.MaterialExpressionMax); g.link(v, vpos, "A"); vpos.set_editor_property("const_b", 0.0)
    vneg = g.node(unreal.MaterialExpressionMin); g.link(v, vneg, "A"); vneg.set_editor_property("const_b", 0.0)
    tau = g.addn(g.mul(g.add(g.one(unreal.MaterialExpressionSquareRoot, g.add(g.mul(vpos, 2.0 * GR), V0 * V0)), -V0), 1.0 / GR), g.mul(vneg, 1.0 / V0))
    age = g.subn(tau, g.muln(t, g.scalar("FallRate", 1.0)))   # (seconds since this bit of water left the lip, as it appears now)
    # (water round 2, 2026-12-08: the curtain read as an even comb of stripes) Six samplings at unrelated sizes and speeds: streaks
    # 3.7 m, 1.9 m and 0.8 m wide falling at 0.6, 1.25 and 2.7 texture rows a second, foam lumps at 1.1 m and a fine aerated sparkle at
    # 0.45 m falling fastest; a slow 4.5 m band moves the white's threshold (thick and thin sheets), and a 2.6 m sampling that drifts
    # sideways opens see-through gaps. The water is glassy for its first metre and a half off the lip, breaks white and aerated at its
    # ragged sides, and turns to churning white foam over its last 3.5 m above the pool (world height under PoolZ + 350 cm).
    s1 = mono(streak_tex, g.append(g.mul(u, 1.0 / 1.9), g.mul(age, 1.25)))
    s2 = mono(streak_tex, g.append(g.add(g.mul(u, 1.0 / 0.8), 0.37), g.add(g.mul(age, 2.7), 0.5)))
    s3 = mono(foam_tex, g.append(g.mul(u, 1.0 / 1.1), g.mul(age, 3.6)))
    s5 = mono(foam_tex, g.append(g.add(g.mul(u, 1.0 / 0.45), 0.13), g.mul(age, 6.0)))
    s6 = mono(streak_tex, g.append(g.add(g.mul(u, 1.0 / 3.7), 0.71), g.add(g.mul(age, 0.6), 0.23)))
    n = g.addn(g.addn(g.addn(g.mul(s1, 0.32), g.mul(s2, 0.24)), g.addn(g.mul(s3, 0.14), g.mul(s5, 0.12))), g.mul(s6, 0.18))
    s4 = mono(foam_tex, g.append(g.add(g.mul(u, 1.0 / 4.5), 0.61), g.mul(age, 0.35)))
    white = g.sat(g.mul(g.subn(n, g.add(g.mul(s4, -0.36), 0.62)), 2.6))
    edge = g.one(unreal.MaterialExpressionOneMinus, r)   # (0 in the middle of the sheet, 1 at its sides)
    airy = g.muln(g.sat(g.add(g.mul(edge, 1.4), -0.2)), g.sat(g.add(g.mul(n, 1.6), -0.3)))
    wmax = g.node(unreal.MaterialExpressionMax); g.link(white, wmax, "A"); g.link(airy, wmax, "B"); white = wmax
    glassy = g.sat(g.mul(vpos, 1.0 / 1.5))
    white = g.muln(white, g.lerpc(0.3, 1.0, glassy))
    wz = g.mask(g.node(unreal.MaterialExpressionWorldPosition), False, False, True)
    near = g.sat(g.add(g.mul(g.subn(wz, g.scalar("PoolZ", -20.0)), -1.0 / 350.0), 1.0))
    churn = g.muln(near, g.sat(g.add(g.mul(g.addn(s3, s5), 0.9), 0.15)))
    wmax2 = g.node(unreal.MaterialExpressionMax); g.link(white, wmax2, "A"); g.link(churn, wmax2, "B"); white = wmax2
    gaps = g.sat(g.mul(g.add(mono(foam_tex, g.append(g.add(g.addn(g.mul(u, 1.0 / 2.6), g.mul(t, 0.03)), 0.29), g.mul(age, 0.5))), -0.22), 3.0))
    keep = g.sat(g.mul(g.add(g.addn(n, g.mul(r, 1.1)), -0.72), 4.0))   # (ragged sides: only the thick strands reach the edge)
    body = g.muln(g.lerpc(0.26, 0.95, white), g.lerpc(0.3, 1.0, g.sat(g.addn(gaps, g.mul(white, 0.8)))))
    op_fall = g.muln(g.muln(g.muln(keep, body), gg), va)
    opmax = g.node(unreal.MaterialExpressionMax); g.link(op_fall, opmax, "A"); g.link(g.muln(g.muln(g.mul(near, 0.9), keep), va), opmax, "B"); op_fall = opmax
    col_fall = g.lerp(g.vector("Water", (0.22, 0.32, 0.36)), g.vector("White", (0.86, 0.90, 0.93)), white)

    # -- (2026-12-08, finish) the water running down the chute (V under -0.15 m: before it leaves the lip). It was the falling water's
    # look, a pale even ribbon seen from above. Now it is water over rock: dark teal in the middle of the channel, lighter and clearer at
    # its shallow sides, with white streaks laid down the channel and running down it at 2.2 and 3 m/s (the rapids' method in M_Water:
    # the streak picture in the channel's own coordinates), plus a finer foam sampling; where the vertex alpha says the water is
    # thick and fast (the step and the lip, about 0.8; the calm chute about 0.3) most of it breaks white. A little sky sheen at
    # grazing angles. (Round 2: the first was bright opaque turquoise with short dashes: now a dim slate-green body the rock shows
    # through, about half see-through in the middle, and the streaks are twice as long.) It lies 8 cm over its bed, so its depth fade is 8 cm, not the falling water's 50.
    chute = g.sat(g.mul(g.add(v, 0.15), -3.0))
    cs1 = mono(streak_tex, g.append(g.mul(u, 1.0 / 0.9), g.mul(g.subn(v, g.mul(t, 2.2)), 1.0 / 3.2)))
    cs2 = mono(streak_tex, g.append(g.add(g.mul(u, 1.0 / 0.45), 0.37), g.add(g.mul(g.subn(v, g.mul(t, 3.0)), 1.0 / 2.0), 0.5)))
    cf = mono(foam_tex, g.append(g.add(g.mul(u, 1.0 / 0.6), 0.21), g.mul(g.subn(v, g.mul(t, 2.6)), 1.0 / 1.3)))
    cn = g.addn(g.addn(g.mul(cs1, 0.4), g.mul(cs2, 0.3)), g.mul(cf, 0.3))
    brk = g.sat(g.mul(g.add(va, -0.42), 2.6))
    cwhite = g.sat(g.mul(g.subn(cn, g.lerpc(0.6, 0.26, brk)), 2.0))
    cbody = g.lerp(g.vector("ChuteShallow", (0.035, 0.045, 0.042)), g.vector("ChuteDeep", (0.012, 0.022, 0.024)), g.sat(g.add(g.mul(r, 1.6), -0.2)))
    camv = g.node(unreal.MaterialExpressionCameraVectorWS)
    graze = g.one(unreal.MaterialExpressionOneMinus, g.one(unreal.MaterialExpressionAbs, g.mask(camv, False, False, True)))
    sheen = g.muln(g.vector("ChuteSky", (0.30, 0.38, 0.46)), g.muln(g.muln(graze, graze), graze))
    col_chute = g.addn(g.lerp(cbody, g.vector("White", (0.86, 0.90, 0.93)), g.mul(cwhite, 0.9)), sheen)
    op_chute = g.muln(g.muln(g.sat(g.addn(g.lerpc(0.22, 0.5, r), g.mul(cwhite, 0.5))), g.sat(g.mul(r, 3.0))), gg)
    col_fall = g.lerp(col_fall, col_chute, chute)
    op_fall = g.lerp(op_fall, op_chute, chute)

    # -- the pool's foam, streaming outward
    p1 = mono(foam_tex, g.append(g.mul(u, 1.0 / 2.2), g.mul(g.subn(v, g.mul(t, 0.55)), 1.0 / 2.4)))
    p2 = mono(foam_tex, g.append(g.add(g.mul(u, 1.0 / 0.95), 0.3), g.mul(g.subn(v, g.mul(t, 0.9)), 1.0 / 1.1)))
    pn = g.addn(g.mul(p1, 0.55), g.mul(p2, 0.45))
    op_pool = g.muln(g.sat(g.mul(g.add(g.subn(pn, g.mul(g.one(unreal.MaterialExpressionOneMinus, r), 0.85)), -0.12), 3.2)), va)

    # -- spray, billowing up
    q1 = mono(foam_tex, g.append(u, g.subn(g.mul(v, 0.8), g.mul(t, 0.35))))
    q2 = mono(foam_tex, g.append(g.add(g.mul(u, 2.3), 0.5), g.subn(g.mul(v, 1.9), g.mul(t, 0.6))))
    qn = g.addn(g.mul(q1, 0.6), g.mul(q2, 0.4))
    op_spray = g.muln(g.muln(g.muln(g.sat(g.add(g.mul(qn, 1.6), -0.35)), r), gg), g.mul(va, 0.55))

    op = g.addn(g.addn(g.muln(op_fall, w_fall), g.muln(op_pool, w_pool)), g.muln(op_spray, w_spray))
    op = g.muln(op, g.scalar("Opacity", 1.0))
    try:
        fade = g.node(unreal.MaterialExpressionDepthFade, fade_distance_default=50.0)
        g.link(op, fade, "Opacity")
        # (50 cm on the falling water where it meets the rock and the river; 3 cm on the pool, which lies 3 cm over the water; 1.2 m on the spray)
        fd = g.addn(g.addn(g.muln(w_fall, g.lerpc(50.0, 8.0, chute)), g.mul(w_pool, 3.0)), g.mul(w_spray, 120.0))
        g.link(fd, fade, "FadeDistance")
        op = fade
    except Exception as e:
        unreal.log("WATERDIAG waterfall depth fade skipped: " + str(e))
    g.out(g.sat(op), unreal.MaterialProperty.MP_OPACITY)
    white_c = g.vector("White", (0.86, 0.90, 0.93))
    col = g.addn(g.addn(g.muln(col_fall, w_fall), g.muln(white_c, w_pool)), g.muln(g.vector("Spray", (0.80, 0.85, 0.89)), w_spray))
    col = g.muln(g.muln(col, g.vector("Light", (1.0, 1.0, 1.0))), g.scalar("Bright", 1.0))
    g.out(col, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    lib.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset("/Game/M_Waterfall")
    unreal.log("WATERDIAG built M_Waterfall")


def build_shore_wet(foam_tex):
    """M_ShoreWet (2026-12-08, agent water): the wet bank band, a deferred decal laid down the rivers and over the lake
    (JeebWaterLook::BuildShore). Whatever it lands on within WetHeight (cm, about 28) over the water's level (WaterZ) turns darker and
    a little shiny, as wet earth, sand and stone are; its top edge wanders +-12 cm by two noises at unrelated sizes (1.7 m, and 5.3 m
    turned), with a faint damp fringe for 45 cm above. The decal's own ends fade over EdgeFrac of its length (river decals overlap
    there, so the band runs on unbroken)."""
    mat = fresh_material("M_ShoreWet")
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    for prop, val in (("decal_blend_mode", "DBM_DBUFFER_TRANSLUCENT_COLOR_ROUGHNESS"),):
        try:
            mat.set_editor_property(prop, getattr(unreal.DecalBlendMode, val))
        except Exception as e:
            unreal.log("WATERDIAG shore wet %s: %s" % (prop, e))
    g = Graph(mat)
    wp = g.node(unreal.MaterialExpressionWorldPosition)
    xy = g.mask(wp, True, True)
    z = g.mask(wp, False, False, True)
    n1 = g.mask(g.tex(foam_tex, g.mul(xy, 1.0 / 170.0)), True, False)
    CA, SA = math.cos(math.radians(37.0)), math.sin(math.radians(37.0))
    xu, yu = g.mask(xy, True, False), g.mask(xy, False, True)
    xyr = g.append(g.addn(g.mul(xu, CA), g.mul(yu, -SA)), g.addn(g.mul(xu, SA), g.mul(yu, CA)))
    n2 = g.mask(g.tex(foam_tex, g.mul(g.add(xyr, 1311.0), 1.0 / 530.0)), True, False)
    hgt = g.scalar("WetHeight", 28.0)
    top = g.addn(g.scalar("WaterZ", -20.0), g.muln(hgt, g.add(g.mul(g.addn(n1, n2), 0.45), 0.55)))
    above = g.subn(z, top)
    wet = g.one(unreal.MaterialExpressionOneMinus, g.sat(g.mul(g.add(above, 14.0), 1.0 / 14.0)))
    damp = g.one(unreal.MaterialExpressionOneMinus, g.sat(g.mul(above, 1.0 / 45.0)))
    amt = g.node(unreal.MaterialExpressionMax); g.link(wet, amt, "A"); g.link(g.mul(damp, 0.3), amt, "B")
    dc = g.node(unreal.MaterialExpressionTextureCoordinate)
    du, dv = g.mask(dc, True, False), g.mask(dc, False, True)
    def endfade(x):
        m = g.node(unreal.MaterialExpressionMin); g.link(x, m, "A"); g.link(g.one(unreal.MaterialExpressionOneMinus, x), m, "B")
        d = g.node(unreal.MaterialExpressionDivide); g.link(m, d, "A"); g.link(g.scalar("EdgeFrac", 0.17), d, "B")
        return g.sat(d)
    edge = g.muln(endfade(du), endfade(dv))
    op = g.muln(g.muln(g.mul(amt, 0.5), g.scalar("Wet", 1.0)), edge)
    g.out(g.sat(op), unreal.MaterialProperty.MP_OPACITY)
    g.out(g.c3((0.02, 0.02, 0.018)), unreal.MaterialProperty.MP_BASE_COLOR)
    g.out(g.c(0.32), unreal.MaterialProperty.MP_ROUGHNESS)
    lib.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset("/Game/M_ShoreWet")
    unreal.log("WATERDIAG built M_ShoreWet")


if os.environ.get("JEEB_WATER_ONLY", "") == "fall":
    # (2026-12-08: only M_Waterfall, from the pictures already in the project; M_Water, M_ShoreWet and the pictures stay as they are)
    foam_tex = unreal.EditorAssetLibrary.load_asset("/Game/T_WaterFoam")
    streak_tex = unreal.EditorAssetLibrary.load_asset("/Game/T_FallStreak")
    build_waterfall(foam_tex, streak_tex)
else:
    normal_tex = import_texture(water_textures.water_normal(), "T_WaterN", normal=True)
    normal2_tex = import_texture(water_textures.water_normal2(), "T_WaterN2", normal=True)
    foam_tex = import_texture(water_textures.water_foam(), "T_WaterFoam")
    streak_tex = import_texture(water_textures.fall_streak(), "T_FallStreak")
    build(normal_tex, foam_tex, streak_tex, normal2_tex)
    build_waterfall(foam_tex, streak_tex)
    build_shore_wet(foam_tex)
unreal.log("WATERDIAG water material built")
