# Paints the water's pictures (2026-11-13) as PNG files in Saved/, each painted again only when its version number changes:
#   T_WaterN     a tiling normal map of wind ripples: a sum of a couple of hundred sine waves whose wave vectors are whole
#                numbers of cycles per tile (so it tiles both ways with no seam), random phases, a slope spectrum peaked at one
#                size family (2026-12-09, version 3: no big lumps), crests running round the wind. T_WaterN2 the same with its own
#                waves, finer and spread wider (the chop). M_Water lays them at 2.9 m and 1.17 m (turned 63 degrees), drifting apart.
#   T_WaterFoam  a tiling soft noise of blobs and gaps that breaks up the foam line where the water meets the bank.
# Pure Python (runs inside the editor's Python, or the engine's own python.exe).
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gen_textures import Noise, NoiseXY, cached, clamp01, fbm, to8   # noqa: E402  (shared helpers only; gen_textures is not changed)

NORMAL_VERSION = 3   # (2026-12-09: a peaked ripple spectrum with no big lumps, and T_WaterN2, the fine chop; 2 (2026-12-07) narrowed the spread)
FOAM_VERSION = 1
STREAK_VERSION = 1


def paint_ripples(seed, wind, kp, spread, spread_far, count=220, kmin=3.0, kmax=90.0):
    """(2026-12-09, agent lights: the real fix for the blotchy water, OpenWorld.md item 5) A tiling normal map of wind ripples: a sum
    of `count` sine waves, whole numbers of cycles per tile (so it tiles with no seam), random phases (so the sum is an even, cell-free
    noise of crests), log-spread frequencies. The slope spectrum peaks at kp cycles per tile and falls off hard below it (r^1.2 e^-0.6r^2,
    r = kp / f: a wave three times longer than the peak is 30 times weaker) and slowly above it, so there are no big lumps to break the
    sky's reflection into blotches, only crests of one size family with finer chop on them. The crests run round the wind, spread `spread`
    radians at the peak and wider (`spread_far`) for the finest chop, as real ripples. The old picture (version 2) put most of its slope in
    its longest waves, and M_Water's broad swell sampling made metre-wide blotches of it."""
    N = 512
    rnd = random.Random(seed)
    waves = []
    seen = set()
    tries = 0
    while len(waves) < count and tries < 20000:
        tries += 1
        f = math.exp(rnd.uniform(math.log(kmin), math.log(kmax)))
        t = max(0.0, min(1.0, math.log(max(f, kp) / kp) / math.log(kmax / kp)))
        ang = wind + rnd.gauss(0.0, spread + (spread_far - spread) * t)
        m = int(round(f * math.cos(ang)))
        n = int(round(f * math.sin(ang)))
        if (m, n) == (0, 0) or (m, n) in seen or (-m, -n) in seen:
            continue
        seen.add((m, n))
        k = math.hypot(m, n)
        r = kp / k
        slope = r ** 1.2 * math.exp(-0.6 * r * r)
        waves.append((m, n, slope / k, rnd.random() * 2.0 * math.pi))   # (height amplitude: the slope over the wavenumber)
    try:
        import numpy as np   # (fast path: Blender's or any Python with numpy; the editor's own Python takes the slow loop below)
        y, x = np.mgrid[0:N, 0:N].astype(np.float64)
        gx = np.zeros((N, N)); gy = np.zeros((N, N))
        for (m, n, amp, ph) in waves:
            c = np.cos(2.0 * math.pi * (m * x + n * y) / N + ph)
            gx += amp * 2.0 * math.pi * m * c
            gy += amp * 2.0 * math.pi * n * c
        gx = gx.ravel().tolist(); gy = gy.ravel().tolist()
    except ImportError:
        two_pi = 2.0 * math.pi
        gx = [0.0] * (N * N)
        gy = [0.0] * (N * N)
        for (m, n, amp, ph) in waves:
            cx = [math.cos(two_pi * m * xx / N) for xx in range(N)]
            sx_ = [math.sin(two_pi * m * xx / N) for xx in range(N)]
            for yy in range(N):
                b = two_pi * n * yy / N + ph
                cb, sb = math.cos(b), math.sin(b)
                ax, ay = amp * two_pi * m, amp * two_pi * n
                row = yy * N
                for xx in range(N):
                    c = cx[xx] * cb - sx_[xx] * sb
                    gx[row + xx] += ax * c
                    gy[row + xx] += ay * c
    # scale so the steepest slopes land near 45 degrees (M_Water sets the strength it wants)
    big = sorted(math.hypot(gx[i], gy[i]) for i in range(0, N * N, 37))
    s = 1.0 / max(big[int(len(big) * 0.995)], 1e-6)
    px = bytearray(N * N * 4)
    for i in range(N * N):
        nx, ny, nz = -gx[i] * s, -gy[i] * s, 1.0
        l = math.sqrt(nx * nx + ny * ny + nz * nz)
        o = i * 4
        px[o] = to8(0.5 + 0.5 * nx / l)
        px[o + 1] = to8(0.5 + 0.5 * ny / l)
        px[o + 2] = to8(0.5 + 0.5 * nz / l)
        px[o + 3] = 255
    return N, N, px


def paint_water_normal():
    # T_WaterN (version 3): the main ripples, crests peaking at 11 cycles a tile
    return paint_ripples(7307, 0.6, 11.0, 0.5, 1.0)


def paint_water_normal2():
    # T_WaterN2 (2026-12-09): the fine chop laid over them, its own seed, peaking at 17 cycles a tile, crests spread wider
    return paint_ripples(9151, 0.6, 17.0, 0.75, 1.25)


def paint_water_foam():
    N = 256
    oct_ = [Noise(2201 + i, 8 << i) for i in range(4)]
    px = bytearray(N * N * 4)
    for j in range(N):
        for i in range(N):
            v = fbm(oct_, i / N, j / N)
            v = clamp01((v - 0.32) * 2.8)       # blobs and gaps, soft edged
            o = (j * N + i) * 4
            px[o] = px[o + 1] = px[o + 2] = to8(v)
            px[o + 3] = 255
    return N, N, px


def paint_fall_streak():
    """T_FallStreak (2026-12-08, the waterfall): long soft streaks running down (tiles both ways), for M_Waterfall's falling water. Noise
    with many cells across and few down, three octaves, plus a little round lumpiness so the streaks break up along their length."""
    W, H = 256, 256
    octs = [(NoiseXY(4101, 14, 2), 0.5), (NoiseXY(4102, 31, 4), 0.3), (NoiseXY(4103, 67, 9), 0.2)]
    lump = [Noise(4111 + i, 6 << i) for i in range(2)]
    px = bytearray(W * H * 4)
    for j in range(H):
        for i in range(W):
            u, v = i / W, j / H
            x = sum(n.at01(u, v) * a for n, a in octs)
            x = 0.8 * x + 0.2 * fbm(lump, u, v)
            x = clamp01((x - 0.28) * 2.3)
            o = (j * W + i) * 4
            px[o] = px[o + 1] = px[o + 2] = to8(x)
            px[o + 3] = 255
    return W, H, px


def fall_streak():
    return cached("T_FallStreak", STREAK_VERSION, paint_fall_streak)


def water_normal():
    return cached("T_WaterN", NORMAL_VERSION, paint_water_normal)


def water_normal2():
    return cached("T_WaterN2", NORMAL_VERSION, paint_water_normal2)


def water_foam():
    return cached("T_WaterFoam", FOAM_VERSION, paint_water_foam)


if __name__ == "__main__":
    print(water_normal())
    print(water_normal2())
    print(water_foam())
