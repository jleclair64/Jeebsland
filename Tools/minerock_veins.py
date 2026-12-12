# The mining rocks' ore mask picture (2026-12-11, agent minerocks; Docs/Polish/MineRocks.md): Art/MineRocks/T_OreVeins.png, 1024, tiling.
# Run: blender -b --factory-startup -P Tools/minerock_veins.py -- <out.png>   (Tools/BuildMineRocks.ps1 runs it)
#   R  veins: branching cracks (cell borders of a warped Worley pattern, two sizes), 1 on the line falling to 0 about 4% of a tile away
#   G  patches: rounded ore pockets in about half of a smaller grid's cells, each its own size (1 in the middle, 0.5 at its edge)
#   B  fine detail: a soft speckle for glints and colour breakup inside the ore
# All are smooth fields, so M_OreRock's thresholds give crisp edges at any distance without stair steps.
import sys
import numpy as np
import bpy

out = sys.argv[sys.argv.index("--") + 1]
N = 1024
rng = np.random.default_rng(4711)
u = (np.arange(N) + 0.5) / N
X, Y = np.meshgrid(u, u)


def wave_noise(freqs, amp):
    # tiling: whole-number frequencies only
    v = np.zeros((N, N))
    for fx, fy, ph in freqs:
        v += np.sin(2 * np.pi * (fx * X + fy * Y) + ph)
    return v * amp / max(len(freqs), 1)


def worley(cells, px, py, seed):
    r = np.random.default_rng(seed)
    pts = r.random((cells, cells, 2))
    gx = px * cells; gy = py * cells
    ix = np.floor(gx).astype(int); iy = np.floor(gy).astype(int)
    f1 = np.full(px.shape, 9.0); f2 = np.full(px.shape, 9.0); id1 = np.zeros(px.shape, dtype=int)
    for dy in (-1, 0, 1):
        for dx in (-1, 0, 1):
            cx = ix + dx; cy = iy + dy
            p = pts[cx % cells, cy % cells]
            d = np.hypot(cx + p[..., 0] - gx, cy + p[..., 1] - gy)
            cid = (cx % cells) * cells + (cy % cells)
            closer = d < f1
            f2 = np.where(closer, f1, np.minimum(f2, d))
            id1 = np.where(closer, cid, id1)
            f1 = np.where(closer, d, f1)
    return f1, f2, id1


def rnd_freqs(k, lo, hi):
    return [(int(rng.integers(-hi, hi + 1)) or lo, int(rng.integers(-hi, hi + 1)) or lo, float(rng.random() * 6.28)) for _ in range(k)]


# veins: two sizes of warped cell borders
wx = wave_noise(rnd_freqs(6, 1, 5), 0.06); wy = wave_noise(rnd_freqs(6, 1, 5), 0.06)
a1, a2, _ = worley(5, (X + wx) % 1.0, (Y + wy) % 1.0, 11)
b1, b2, _ = worley(11, (X + wx * 1.6 + 0.37) % 1.0, (Y + wy * 1.6 + 0.71) % 1.0, 12)
width = 0.12 + 0.1 * (wave_noise(rnd_freqs(5, 1, 4), 1.0) * 0.5 + 0.5)   # lines thicken and thin along their length
veins_big = np.clip(1.0 - (a2 - a1) / width, 0.0, 1.0)
veins_small = np.clip(1.0 - (b2 - b1) / (width * 0.75), 0.0, 1.0) * 0.8
fade = np.clip(wave_noise(rnd_freqs(4, 1, 3), 1.0) * 0.8 + 0.6, 0.0, 1.0)   # the small ones only in some parts
R = np.maximum(veins_big, veins_small * fade)

# patches: pockets in about half the cells of a 9 x 9 grid, each with its own radius
c1, _, cid = worley(9, (X + wx * 0.7) % 1.0, (Y + wy * 0.7) % 1.0, 21)
cr = np.random.default_rng(22)
on = cr.random(81) < 0.55
rad = 0.22 + 0.2 * cr.random(81)
edge = wave_noise(rnd_freqs(8, 2, 12), 0.05)   # ragged rims
G = np.where(on[cid], np.clip(1.0 - (c1 + edge) / (2.0 * rad[cid]), 0.0, 1.0), 0.0)

# speckle
B = np.clip(wave_noise(rnd_freqs(24, 8, 40), 1.0) * 0.5 + 0.5, 0.0, 1.0)

px = np.stack([R, G, B, np.ones_like(R)], axis=-1).astype(np.float32)
im = bpy.data.images.new("T_OreVeins", N, N, alpha=False, float_buffer=False)
im.colorspace_settings.name = "Non-Color"
im.pixels.foreach_set(px.reshape(-1))
im.filepath_raw = out; im.file_format = "PNG"; im.save()
print("OREVEINS wrote", out, "R mean %.3f G mean %.3f" % (R.mean(), G.mean()))
