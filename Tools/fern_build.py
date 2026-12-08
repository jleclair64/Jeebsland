# Ferns for the forest floor (2026-12-07, agent lights; owner: "make the game more like Skyrim for the nature stuff", Docs/Polish/Nature.md).
# No pack in the project holds a fern (the Project Nature packs are grass and flowers, DZ and Spruce Forest trees), and a Meshy model is
# solid, never a see-through frond, so the fern is made here: a painted frond picture and a clump of arching frond cards.
#
#   blender -b --factory-startup -P Tools/fern_build.py -- <output folder>
#
# Writes:
#   T_Fern.png        1024 x 1024 RGBA: two fronds side by side (left a lady fern, right a broader, darker shield fern), each standing
#                     upright in its half, base at the bottom (V = 1) and tip at the top (V = 0), so M_Fern's wind (build_materials.py
#                     add_wind, tips only) sways the tips and keeps the base still. Pinnae in pairs along a rachis, each lance-shaped with
#                     lobed edges (pinnules), longest a third of the way up, lighter toward their tips; transparent between, the colour
#                     carried out under the transparent part so far mips never darken the edges.
#   SM_FernA.fbx / SM_FernA_LOD1.fbx   a lady-fern clump: 12 fronds round a small crown (0.55-0.95 m), arching up and out and drooping at
#                     their tips, each card folded in a shallow V along its rachis so it has body from the side; 3 young fronds upright in
#                     the middle. LOD1: 7 fronds, 3 straight segments, no fold.
#   SM_FernB.fbx / SM_FernB_LOD1.fbx   a shield-fern clump: fewer, broader, flatter fronds (the right half of the picture).
# Normals point up and out from the clump's middle, so it lights as one soft mass (as the bushes, Tools/bush_build.py).
import bpy, bmesh, sys, os, math, random
import numpy as np
from mathutils import Vector

OUT = sys.argv[sys.argv.index('--') + 1:][0]
os.makedirs(OUT, exist_ok=True)

# ------------------------------------------------------------------ the picture
N = 1024
rgb = np.zeros((N, N, 3), np.float32)
alpha = np.zeros((N, N), np.float32)
yy, xx = np.mgrid[0:N, 0:N].astype(np.float32)   # (row 0 = top of the picture)

def srgb(c):
    c = np.asarray(c, np.float32) / 255.0
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)

def frond(col0, seed, base_rgb, tip_rgb, rib_rgb, width_k, lobes, n_pairs, angle0, angle1):
    """One frond in the half starting at column col0: rachis from the bottom to the top, n_pairs pairs of pinnae."""
    rnd = random.Random(seed)
    cx = col0 + 256.0
    y_base, y_tip = N - 14.0, 18.0
    def rach(t):   # the rachis at t (0 base .. 1 tip): x, y
        return cx + 10.0 * math.sin(math.pi * t) * (1 if seed % 2 else -1), y_base + (y_tip - y_base) * t
    # the rachis itself: a tapering line
    pts = np.array([rach(k / 200.0) for k in range(201)], np.float32)
    half_w = np.linspace(3.2, 0.8, 201)
    for k in range(200):
        (x0, y0), (x1, y1) = pts[k], pts[k + 1]
        lo_y, hi_y = int(min(y0, y1)) - 4, int(max(y0, y1)) + 5
        lo_x, hi_x = int(min(x0, x1)) - 6, int(max(x0, x1)) + 7
        sy, sx = slice(max(lo_y, 0), min(hi_y, N)), slice(max(lo_x, 0), min(hi_x, N))
        px, py = xx[sy, sx], yy[sy, sx]
        dx, dy = x1 - x0, y1 - y0
        L2 = dx * dx + dy * dy
        s = np.clip(((px - x0) * dx + (py - y0) * dy) / L2, 0, 1)
        d = np.hypot(px - (x0 + s * dx), py - (y0 + s * dy))
        a = np.clip(half_w[k] - d + 0.5, 0, 1)
        m = a > alpha[sy, sx]
        alpha[sy, sx] = np.maximum(alpha[sy, sx], a)
        rgb[sy, sx][m] = rib_rgb
    # pinnae, pair by pair from the base up; alternate a little
    for p in range(n_pairs):
        t = 0.09 + 0.89 * (p / n_pairs) ** 0.92   # (a short bare stalk at the base)
        prof = math.sin(math.pi * min(1.0, 0.12 + 0.95 * t)) ** 0.75          # longest about a third of the way up, nothing at the tip
        prof *= 0.55 + 0.45 * min(1.0, t / 0.25)                                 # the lowest pairs a little shorter
        L = (232.0 - 6.0) * prof * rnd.uniform(0.93, 1.04)
        if L < 6.0: continue
        for side in (-1, 1):
            ts = min(0.995, t + (0.012 if side > 0 else 0.0))
            bx, by = rach(ts)
            ang = math.radians(angle0 + (angle1 - angle0) * t + rnd.uniform(-4, 4))   # from the rachis' upward line
            ux, uy = side * math.sin(ang), -math.cos(ang)
            # a gentle upward curl toward the pinna's tip
            ctrl = [(bx + ux * L * k / 12.0 + 0.0, by + uy * L * k / 12.0 - 0.06 * L * (k / 12.0) ** 2) for k in range(13)]
            W = width_k * (0.35 * L + 6.0)
            cl = np.array(ctrl, np.float32)
            lo_x, hi_x = int(cl[:, 0].min() - W - 3), int(cl[:, 0].max() + W + 4)
            lo_y, hi_y = int(cl[:, 1].min() - W - 3), int(cl[:, 1].max() + W + 4)
            sy, sx = slice(max(lo_y, 0), min(hi_y, N)), slice(max(lo_x, col0), min(hi_x, col0 + 512))
            px, py = xx[sy, sx], yy[sy, sx]
            best_d = np.full(px.shape, 1e9, np.float32); best_s = np.zeros(px.shape, np.float32)
            for k in range(12):
                (x0, y0), (x1, y1) = cl[k], cl[k + 1]
                dx, dy = x1 - x0, y1 - y0
                L2 = dx * dx + dy * dy + 1e-6
                s = np.clip(((px - x0) * dx + (py - y0) * dy) / L2, 0, 1)
                d = np.hypot(px - (x0 + s * dx), py - (y0 + s * dy))
                better = d < best_d
                best_d = np.where(better, d, best_d); best_s = np.where(better, (k + s) / 12.0, best_s)
            sS = best_s
            # lance-shaped, lobed: full width just out from the rachis, narrowing to a point; pinnule lobes along both edges
            w = W * np.clip(sS * 7.0 + 0.45, 0, 1) * (1.0 - sS ** 1.6)
            tri = np.abs(np.mod(lobes * sS + 0.15, 1.0) * 2.0 - 1.0)   # (a sawtooth of pinnules: straight sides, sharp notches, leaning toward the tip)
            w = w * (0.55 + 0.45 * np.sqrt(tri))
            a = np.clip(w - best_d + 0.5, 0, 1)
            a = np.where(sS >= 0.999, 0, a)
            c = base_rgb[None, None, :] * (1 - sS[..., None] ** 1.2) + tip_rgb[None, None, :] * (sS[..., None] ** 1.2)
            c = c * (1.0 + 0.10 * np.clip(1.0 - best_d / np.maximum(w, 1e-3) * 3.0, 0, 1))[..., None]   # a faint light midrib
            c = c * rnd.uniform(0.92, 1.06)
            m = a > alpha[sy, sx] * 0.98
            region = rgb[sy, sx]
            region[m] = c[m]
            rgb[sy, sx] = region
            alpha[sy, sx] = np.maximum(alpha[sy, sx], a)

LADY = dict(base_rgb=srgb((70, 112, 38)), tip_rgb=srgb((122, 158, 62)), rib_rgb=srgb((96, 104, 46)), width_k=0.17, lobes=12.0, n_pairs=23, angle0=80, angle1=50)
SHIELD = dict(base_rgb=srgb((48, 86, 34)), tip_rgb=srgb((84, 124, 48)), rib_rgb=srgb((74, 70, 38)), width_k=0.21, lobes=9.0, n_pairs=20, angle0=84, angle1=58)
frond(0, 11, **LADY)
frond(512, 12, **SHIELD)

# carry the colour out under the transparent part (a few blur-and-fill passes), so mips never mix in black
fill = rgb.copy(); have = (alpha > 0.5).astype(np.float32)
avg = (rgb * have[..., None]).sum(axis=(0, 1)) / max(have.sum(), 1)
for _ in range(24):
    acc = np.zeros_like(fill); cnt = np.zeros_like(have)
    for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
        acc += np.roll(np.roll(fill * have[..., None], dy, 0), dx, 1); cnt += np.roll(np.roll(have, dy, 0), dx, 1)
    grow = (have == 0) & (cnt > 0)
    fill[grow] = acc[grow] / cnt[grow][..., None]; have[grow] = 1
fill[have == 0] = avg
out_rgb = np.where((alpha > 0.5)[..., None], rgb, fill)
img = bpy.data.images.new('T_Fern', N, N, alpha=True)
img.colorspace_settings.name = 'sRGB'
lin = out_rgb
s = np.where(lin <= 0.0031308, lin * 12.92, 1.055 * np.power(np.maximum(lin, 0), 1 / 2.4) - 0.055)
px = np.concatenate([s, alpha[..., None]], axis=2)[::-1].astype(np.float32)   # (Blender writes its first row at the bottom: flipped, so the base is at the bottom of the PNG and the tip at the top, V = 0 in Unreal)
img.pixels.foreach_set(px.ravel())
img.filepath_raw = os.path.join(OUT, 'T_Fern.png'); img.file_format = 'PNG'
img.save()
print('FERNB picture: %.1f%% of it frond' % (100.0 * (alpha > 0.5).mean()))

# ------------------------------------------------------------------ the clumps
def clear():
    for o in list(bpy.data.objects): bpy.data.objects.remove(o, do_unlink=True)
    for m in list(bpy.data.meshes): bpy.data.meshes.remove(m)

def clump(name, seed, half, n, n_young, length, rise0, droop, fold, segs, width_k, bend):
    """half: 0 the left frond of the picture, 1 the right; n fronds round a 6 cm crown, n_young short upright ones in the middle"""
    rnd = random.Random(seed)
    bm = bmesh.new(); uvl = bm.loops.layers.uv.new('UVMap')
    norms = []
    u0 = 0.5 * half
    fronds = [(2 * math.pi * k / n + rnd.uniform(-0.25, 0.25), length * rnd.uniform(0.62, 1.0), rise0 + rnd.uniform(-10, 8), False) for k in range(n)]
    fronds += [(rnd.uniform(0, 2 * math.pi), length * rnd.uniform(0.32, 0.45), 84.0, True) for _ in range(n_young)]
    for az, L, rise, young in fronds:
        dirh = Vector((math.cos(az), math.sin(az), 0.0))
        side = Vector((-dirh.y, dirh.x, 0.0))
        hw = width_k * L               # the card is half as wide as long (the picture's halves are 512 x 1024)
        p = dirh * 0.06; rows = []
        steps = segs
        for s in range(steps + 1):
            t = s / steps
            el = math.radians(rise - (rise + droop) * (t ** bend)) if not young else math.radians(rise - 25 * t * t)
            if s > 0:
                p = p + (dirh * math.cos(el) + Vector((0, 0, math.sin(el)))) * (L / steps)
            # the cross-section: edges lower than the rachis (a shallow V), narrowing toward the tip with the picture
            f = fold * hw * (1.0 - 0.5 * t)
            rows.append([(p - side * hw - Vector((0, 0, f)), (u0 + 0.0, t)), (p, (u0 + 0.25, t)), (p + side * hw - Vector((0, 0, f)), (u0 + 0.5, t))] if fold > 0 else
                        [(p - side * hw, (u0 + 0.0, t)), (p + side * hw, (u0 + 0.5, t))])
        verts = [[bm.verts.new(q[0]) for q in row] for row in rows]
        cols = len(rows[0])
        for s in range(steps):
            for c in range(cols - 1):
                quad = [(s, c), (s, c + 1), (s + 1, c + 1), (s + 1, c)]
                fce = bm.faces.new([verts[a][b] for a, b in quad])
                for loop, (a, b) in zip(fce.loops, quad):
                    pos, (u, t) = rows[a][b]
                    loop[uvl].uv = (u, t)          # (Blender's V up: t = 1 at the tip is the picture's top, V = 0 in Unreal)
                    out = Vector((pos.x, pos.y, 0.0)); out = out.normalized() if out.length > 1e-4 else Vector((0, 0, 0))
                    norms.append((out * 0.45 + Vector((0, 0, 1.0))).normalized())
    me = bpy.data.meshes.new(name); bm.to_mesh(me); bm.free()
    me.materials.append(bpy.data.materials.get('Fern') or bpy.data.materials.new('Fern'))
    me.normals_split_custom_set(norms)
    ob = bpy.data.objects.new(name, me); bpy.context.scene.collection.objects.link(ob)
    print('FERNB %s: %d fronds, %d triangles, size %s' % (name, len(fronds), sum(len(p.vertices) - 2 for p in me.polygons), tuple(round(x, 2) for x in ob.dimensions)))
    return ob

def export(ob, path):
    bpy.ops.object.select_all(action='DESELECT')
    ob.select_set(True); bpy.context.view_layer.objects.active = ob
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, apply_unit_scale=True, global_scale=1.0, apply_scale_options='FBX_SCALE_NONE',
                             object_types={'MESH'}, mesh_smooth_type='OFF', use_mesh_modifiers=False, axis_forward='-Y', axis_up='Z',
                             colors_type='LINEAR', use_tspace=False, add_leaf_bones=False, bake_anim=False)

KINDS = {
    'FernA': dict(seed=31, half=0, n=12, n_young=3, length=0.95, rise0=78, droop=15, fold=0.22, segs=7, width_k=0.25, bend=2.2),
    'FernB': dict(seed=47, half=1, n=9, n_young=2, length=0.85, rise0=66, droop=20, fold=0.15, segs=6, width_k=0.27, bend=1.8),
}
for name, k in KINDS.items():
    clear(); export(clump(name, **k), os.path.join(OUT, 'SM_%s.fbx' % name))
    far = dict(k); far.update(n=7, n_young=0, segs=3, fold=0.0)
    clear(); export(clump(name + '_LOD1', **far), os.path.join(OUT, 'SM_%s_LOD1.fbx' % name))
print('FERNB done')

# ------------------------------------------------------------------ a preview (Saved/FernBuild/preview_*.png): the picture over dark
# ground and both clumps rendered side by side with their picture, for a look before importing
if '--preview' in sys.argv:
    bg = np.array([0.03, 0.05, 0.02], np.float32)
    comp = out_rgb * alpha[..., None] + bg * (1 - alpha[..., None])
    s2 = np.where(comp <= 0.0031308, comp * 12.92, 1.055 * np.power(np.maximum(comp, 0), 1 / 2.4) - 0.055)
    pv = bpy.data.images.new('preview_tex', N, N, alpha=False)
    pv.pixels.foreach_set(np.concatenate([s2, np.ones((N, N, 1), np.float32)], axis=2)[::-1].astype(np.float32).ravel())
    pv.filepath_raw = os.path.join(OUT, 'preview_tex.png'); pv.file_format = 'PNG'; pv.save()
    clear()
    tex = bpy.data.images.load(os.path.join(OUT, 'T_Fern.png'))
    mat = bpy.data.materials.new('FernPreview'); mat.use_nodes = True
    nt = mat.node_tree; bsdf = nt.nodes['Principled BSDF']
    ti = nt.nodes.new('ShaderNodeTexImage'); ti.image = tex
    nt.links.new(ti.outputs['Color'], bsdf.inputs['Base Color']); nt.links.new(ti.outputs['Alpha'], bsdf.inputs['Alpha'])
    try: mat.blend_method = 'CLIP'
    except Exception: pass
    xs = 0.0
    for name, k in KINDS.items():
        ob = clump(name, **k); ob.location.x = xs; ob.data.materials[0] = mat; xs += 1.8
    bpy.ops.mesh.primitive_plane_add(size=8, location=(0.9, 0, 0))
    gm = bpy.data.materials.new('G'); gm.use_nodes = True; gm.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value = (0.08, 0.06, 0.04, 1)
    bpy.context.active_object.data.materials.append(gm)
    sun = bpy.data.objects.new('Sun', bpy.data.lights.new('Sun', 'SUN')); sun.data.energy = 4.0; sun.rotation_euler = (math.radians(50), 0, math.radians(30))
    bpy.context.scene.collection.objects.link(sun)
    cam = bpy.data.objects.new('Cam', bpy.data.cameras.new('Cam')); bpy.context.scene.collection.objects.link(cam)
    cam.location = (0.9, -3.4, 1.5); cam.rotation_euler = (math.radians(70), 0, 0); bpy.context.scene.camera = cam
    sc = bpy.context.scene; sc.render.engine = 'CYCLES'; sc.cycles.samples = 24; sc.cycles.device = 'CPU'
    sc.render.resolution_x, sc.render.resolution_y = 960, 540
    sc.world = bpy.data.worlds.new('W'); sc.world.use_nodes = True; sc.world.node_tree.nodes['Background'].inputs['Color'].default_value = (0.5, 0.6, 0.8, 1)
    sc.render.filepath = os.path.join(OUT, 'preview_clumps.png'); bpy.ops.render.render(write_still=True)
    print('FERNB preview written')
