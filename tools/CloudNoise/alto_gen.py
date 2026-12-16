"""Makes the altocumulus cell textures of the Clouds renderer (HorizonClouds): round, lumpy, soft-edged cells, tileable,
1024 x 1024 L8 with all 11 mips. Every texture is a full field of cells: the shader decides where the patches are and thins the
cells toward their edges.

    alto_cells2  irregular cells, sizes about 2:1
    alto_rows    cells lined up in slightly wavy rows (the rows run along the texture's u axis)
    alto_fine    smaller, denser cells (cirrocumulus)

Pure Python (no numpy). Run from "Source Code":
    py -3 tools/CloudNoise/alto_gen.py <preview folder>
writes the .dds files into resource/Textures/Effects/HorizonClouds/High (the DDS header is copied from wisps.dds, same format and
size) and a 512 px PNG preview of each into <preview folder>.
"""
import math
import pathlib
import random
import struct
import sys
import zlib

W = 1024
HIGH = pathlib.Path(__file__).resolve().parents[2] / "resource" / "Textures" / "Effects" / "HorizonClouds" / "High"


def smooth(a, b, x):
    t = min(max((x - a) / (b - a), 0.0), 1.0)
    return t * t * (3.0 - 2.0 * t)


def value_noise(n, seed):
    """Tileable value noise on an n x n grid, sampled once per pixel."""
    r = random.Random(seed)
    g = [r.random() for _ in range(n * n)]
    at = []
    for p in range(W):
        x = (p + 0.5) / W * n
        i = int(x)
        f = x - i
        at.append((i % n, (i + 1) % n, f * f * (3.0 - 2.0 * f)))
    out = [0.0] * (W * W)
    for y, (j0, j1, fy) in enumerate(at):
        top = [g[j0 * n + i] + (g[j1 * n + i] - g[j0 * n + i]) * fy for i in range(n)]
        out[y * W:(y + 1) * W] = [top[i0] + (top[i1] - top[i0]) * fx for i0, i1, fx in at]
    return out


def cells_irregular(rnd, across, spread, size):
    """One cell per grid square, jittered: a few overlapping lobes each. Returns lobes (u, v, radius, brightness)."""
    lobes = []
    for j in range(across):
        for i in range(across):
            cx = (i + 0.5 + rnd.uniform(-spread, spread)) / across
            cy = (j + 0.5 + rnd.uniform(-spread, spread)) / across
            s = size[0] * (size[1] / size[0]) ** rnd.random()
            bright = rnd.uniform(0.75, 1.0)
            for _ in range(rnd.randint(2, 4)):
                lobes.append((cx + rnd.uniform(-0.29, 0.29) * s / across, cy + rnd.uniform(-0.20, 0.20) * s / across,
                              rnd.uniform(0.21, 0.31) * s / across, bright * rnd.uniform(0.9, 1.0)))
    return lobes


def cells_in_rows(rnd, across):
    """Cells along rows about 1.3 cells apart; the rows wave a little, in step with their neighbours (no curl)."""
    rows = round(across / 1.3)
    lobes = []
    for j in range(rows):
        phase = 0.7 * math.sin(2.0 * math.pi * j / rows)
        shift = rnd.random()
        for i in range(across):
            u = (i + shift + rnd.uniform(-0.18, 0.18)) / across
            v = (j + 0.5) / rows + 0.22 / rows * math.sin(2.0 * math.pi * 3.0 * u + phase * 3.0) + rnd.uniform(-0.07, 0.07) / across
            s = rnd.uniform(0.8, 1.2)
            bright = rnd.uniform(0.75, 1.0)
            for _ in range(rnd.randint(2, 4)):
                lobes.append((u + rnd.uniform(-0.30, 0.30) * s / across, v + rnd.uniform(-0.10, 0.10) * s / across,
                              rnd.uniform(0.22, 0.30) * s / across, bright * rnd.uniform(0.9, 1.0)))
    return lobes


def render(lobes, lumps):
    """Sum of round lobes (wrapping at the edges), ragged by two octaves of noise."""
    total = [0.0] * (W * W)
    lit = [0.0] * (W * W)
    for u, v, radius, bright in lobes:
        cx, cy, r = u * W - 0.5, v * W - 0.5, radius * W
        reach = int(2.6 * r) + 1
        xs = range(int(cx) - reach, int(cx) + reach + 1)
        gx = [math.exp(-((x - cx) / (1.15 * r)) ** 2) for x in xs]
        for y in range(int(cy) - reach, int(cy) + reach + 1):
            gy = math.exp(-((y - cy) / r) ** 2)
            row = (y % W) * W
            for x, g in zip(xs, gx):
                e = g * gy
                k = row + x % W
                total[k] += e
                lit[k] += e * bright
    n1, n2 = value_noise(lumps, 11), value_noise(lumps * 3, 12)
    img = bytearray(W * W)
    for k in range(W * W):
        f = total[k]
        if f <= 0.05:
            continue
        bright = lit[k] / f
        f *= 0.7 + 0.6 * (n1[k] * 0.55 + n2[k] * 0.45)          # ragged, lumpy edges
        val = smooth(0.22, 0.85, f) * bright * (0.62 + 0.38 * smooth(0.4, 2.2, f))
        img[k] = int(min(val, 1.0) * 255.0 + 0.5)
    return bytes(img)


def mips(img):
    levels = [img]
    w = W
    while w > 1:
        prev = levels[-1]
        h = w // 2
        m = bytearray(h * h)
        for y in range(h):
            for x in range(h):
                a = 2 * y * w + 2 * x
                m[y * h + x] = (prev[a] + prev[a + 1] + prev[a + w] + prev[a + w + 1] + 2) // 4
        levels.append(bytes(m))
        w = h
    return levels


def write_png(path, img, size):
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)
    rows = b"".join(b"\x00" + img[y * size:(y + 1) * size] for y in range(size))
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 0, 0, 0, 0))
                     + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def main():
    previews = pathlib.Path(sys.argv[1])
    previews.mkdir(parents=True, exist_ok=True)
    header = (HIGH / "wisps.dds").read_bytes()[:128]
    height, width = struct.unpack("<II", header[12:20])
    assert (width, height, struct.unpack("<I", header[28:32])[0]) == (W, W, 11), "wisps.dds is not 1024 with 11 mips"
    textures = {
        "alto_cells2": (cells_irregular(random.Random(7), 34, 0.32, (0.72, 1.44)), 40),
        "alto_rows": (cells_in_rows(random.Random(19), 36), 44),
        "alto_fine": (cells_irregular(random.Random(31), 64, 0.28, (0.82, 1.22)), 80),
    }
    for name, (lobes, lumps) in textures.items():
        levels = mips(render(lobes, lumps))
        (HIGH / (name + ".dds")).write_bytes(header + b"".join(levels))
        write_png(previews / (name + ".png"), levels[1], W // 2)
        print(name, "mean %.3f" % (levels[-1][0] / 255.0))


if __name__ == "__main__":
    main()
