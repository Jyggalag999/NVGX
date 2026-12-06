"""Satellite scenes -> cloud weather map channels, and numbers to check the maps by.

    py -3 -I sat_to_map.py build <recipes.toml> <scene folder> <out folder>
        writes <name>_<1024|4096>_<r|g|b>.pgm for cloud_noise --frommap
    py -3 -I sat_to_map.py stats <recipes.toml> <scene folder> <Maps folder> [--md <out.md>] [--sheet <out.png>]
        compares every satellite map with its source scene and with the procedural maps (needs the built DDS files)

Channels, as Effects\\VolumetricClouds.fx.hlsl reads them (CloudDensity):
    r coverage  The shader does saturate((r - (1 - Coverage)) / Coverage), so r is a continuous field, not a mask.
                Texels are ordered by cloud thickness in the scene and given the values of the partner procedural map
                (PARTNERS): the look has that map's cloud amount at every Coverage, and lowering it shrinks the clouds
                from their thin edges inward.
    g type      0 flat layers .. 1 tall heaps: the recipe's value, moved by how broken up the area is.
    b density   brightness inside the cloud.
numpy and Pillow only. Deterministic: the same scenes give the same files.
"""
import os
import sys
import tomllib
import zlib

import numpy as np
from PIL import Image, ImageDraw

SIZES = (1024, 4096)
ROUGH = 0.10
# the procedural map each satellite map stands next to: (map, that look's WeatherTile)
PARTNERS = {
    "sat_cumulus_a": ("scattered_cells_a", 4), "sat_cumulus_b": ("scattered_cells_b", 3),
}
WEATHER_KM = 22.0
SHIPPED = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "resource", "Textures", "Effects", "Clouds", "Maps")


def recipes(path):
    with open(path, "rb") as f:
        return tomllib.load(f)["map"]


def blur(a, sigma):
    """Gaussian blur that wraps at the borders (sigma in pixels)."""
    if sigma <= 0:
        return a
    fy = np.fft.fftfreq(a.shape[0])[:, None]
    fx = np.fft.rfftfreq(a.shape[1])[None, :]
    k = np.exp(-2.0 * (np.pi * sigma) ** 2 * (fx * fx + fy * fy))
    return np.fft.irfft2(np.fft.rfft2(a) * k, s=a.shape)


def seam_path(err):
    """Cheapest top-to-bottom cut through err (rows x width), one column step per row, ending next to where it began
    (the other axis wraps too). Columns 1 .. width-1, so column 0 always comes from the continuing side."""
    n, o = err.shape
    best, best_path = np.inf, None
    for start in range(1, o, max(1, o // 32)):
        cost = np.full(o, np.inf)
        cost[start] = err[0, start]
        back = np.zeros((n, o), np.int16)
        for y in range(1, n):
            options = np.stack((np.concatenate(([np.inf], cost[:-1])), cost, np.concatenate((cost[1:], [np.inf]))))
            pick = np.argmin(options, 0)
            back[y] = pick - 1
            cost = options[pick, np.arange(o)] + err[y]
            cost[0] = np.inf
        for end in (start - 1, start, start + 1):
            if 1 <= end < o and cost[end] < best:
                path = np.empty(n, np.int32)
                path[-1] = end
                for y in range(n - 1, 0, -1):
                    path[y - 1] = path[y] + back[y, path[y]]
                best, best_path = cost[end], path
    return best_path


def wrap_columns(a, o):
    """a (rows x (n + o)) -> rows x n that wraps left to right. The first o columns are cut together from the scene's
    own start and from what follows its column n, along the path where the two differ least."""
    n = a.shape[1] - o
    start, follow = a[:, :o], a[:, n:]
    cut = seam_path((start - follow) ** 2 + 1e-4)
    x = np.arange(o)[None, :]
    w = np.clip((cut[:, None] - x) / 3.0 + 0.5, 0.0, 1.0)    # 1: the continuing side; feathered over 3 px
    w[:, 0] = 1.0
    w[:, -1] = 0.0
    out = a[:, :n].copy()
    out[:, :o] = w * follow + (1.0 - w) * start
    return out


def make_tiling(a):
    """Cuts an eighth off each side's length to make the field wrap, using only the scene's own pixels (no mirroring,
    no smooth correction: an FFT periodic decomposition painted a glow into clear sky where the opposite edge was cloudy)."""
    o = a.shape[0] // 8
    a = wrap_columns(a, o)
    return wrap_columns(a.T, o).T


def cloud_field(rgb, ground_kind):
    """0 clear .. 1 thick cloud, per source pixel."""
    r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    if ground_kind == "sea":
        value = np.minimum(np.minimum(r, g), b)
        ground = np.full(value.shape, min(np.percentile(value, 2), 55.0))
    else:
        value = b
        h, w = value.shape
        cell = max(min(h, w) // 10, 8)
        ny, nx = max(h // cell, 1), max(w // cell, 1)
        low = np.zeros((ny, nx), np.float32)
        for y in range(ny):
            for x in range(nx):
                low[y, x] = np.percentile(value[y * h // ny:(y + 1) * h // ny, x * w // nx:(x + 1) * w // nx], 15)
        low = np.minimum(low, np.percentile(value, 12) + 30.0)    # a block that is all cloud takes the open ground's level
        ground = np.asarray(Image.fromarray(low).resize((w, h), Image.BICUBIC), np.float64)
    top = np.percentile(value, 99.0)
    floor = 0.10 if ground_kind == "sea" else 0.18
    c = np.clip((value - ground) / np.maximum(top - ground, 40.0), 0.0, 1.0)
    c = np.clip((c - floor) / (1.0 - floor), 0.0, 1.0)
    if ground_kind == "land":    # sand and salt flats are bright but tan; water cloud is neutral
        c *= np.clip((26.0 - (r - b)) / 12.0, 0.0, 1.0)
    return c


def load_scene(m, folder):
    rgb = np.asarray(Image.open(os.path.join(folder, m["name"] + ".png")).convert("RGB"), np.float64)
    if m.get("rotate", 0) == 90:
        rgb = np.rot90(rgb).copy()
    return rgb


def source_field(m, folder):
    """The cloud field at the source's resolution, tiling."""
    c = cloud_field(load_scene(m, folder), m["ground"])
    c = make_tiling(c)
    px_km = m["side_km"] / c.shape[0]    # the map is stretched back to side_km (about 14 % larger than the scene)
    return blur(c, max(0.6, 0.1 / px_km)), px_km


def resample(a, size):
    """Bicubic resample of a tiling image."""
    pad = max(8, a.shape[0] // 32)
    p = np.pad(a, pad, mode="wrap").astype(np.float32)
    box = (pad, pad, pad + a.shape[1], pad + a.shape[0])
    return np.asarray(Image.fromarray(p).resize((size, size), Image.BICUBIC, box=box), np.float64)


def rank(key):
    order = np.argsort(key, axis=None, kind="stable")
    out = np.empty(key.size, np.float64)
    out[order] = (np.arange(key.size) + 0.5) / key.size
    return out.reshape(key.shape)


def unevenness(name, size, side_km):
    """Tiling noise, mean 0 and spread 1, with wavelengths of 0.9 to 3 km. Seeded by the map's name; the same pattern at
    both sizes. Nothing finer: the map is flat, so finer detail shows in the sky as upright pillars."""
    base = 1024
    rng = np.random.default_rng(zlib.crc32(name.encode("ascii")))
    spectrum = np.fft.rfft2(rng.standard_normal((base, base)))
    k = np.hypot(np.fft.rfftfreq(base)[None, :], np.fft.fftfreq(base)[:, None]) * base / side_km    # cycles per km
    band = (k >= 1.0 / 3.0) & (k <= 1.0 / 0.9)
    n = np.fft.irfft2(spectrum * np.where(band, np.maximum(k, 1e-6) ** -0.8, 0.0), s=(base, base))
    n /= n.std()
    return n if size == base else resample(n, size)


def channels(m, field, size):
    px_km = m["side_km"] / size
    c = np.clip(resample(field, size), 0.0, 1.0)
    # r: thickest first. The other terms only order the clear texels, for coverages above the scene's own cloud share:
    # the clouds grow from their edges, and open sky fills with copies of the scene's own clouds, moved and mirrored
    # elsewhere in the tile (a blur alone left round, featureless blobs there).
    # The scene's edges and interiors are smoother at its 250 m than the procedural maps, which showed as smooth slabs
    # overhead; the unevenness roughens them without moving the clouds.
    inside = np.minimum(blur(c, 0.5 / px_km) * 3.0, 1.0)
    key = (c + 0.06 * blur(c, 0.6 / px_km) + 1e-6 * blur(c, 4.0 / px_km)
           + ROUGH * inside * unevenness(m["name"], size, m["side_km"]))
    for i, (dy, dx) in enumerate(((0.50, 0.33), (0.21, 0.67), (0.74, 0.11), (0.37, 0.83), (0.63, 0.52), (0.09, 0.24),
                                  (0.86, 0.71), (0.44, 0.05))):
        copy = c[::-1, :] if i % 3 == 1 else c[:, ::-1] if i % 3 == 2 else c
        key += 0.05 * 0.7 ** i * np.roll(copy, (int(dy * size), int(dx * size)), (0, 1))
    # The values are those of the procedural map this one stands next to, handed out in the satellite order. The shader
    # only breaks a cloud up with its 3D noise where r is moderate: an evenly ranked field went to full strength inside
    # every cloud and drew smooth slabs and domes. This also keeps the partner look's cloud amount at any Coverage.
    values = np.sort(read_map(os.path.join(SHIPPED, PARTNERS[m["name"]][0] + ".dds")), axis=None)
    places = (rank(key) * values.size).astype(np.int64)
    r = values[np.minimum(places, values.size - 1)]
    soft = blur(c, 0.25 / px_km)
    cloudy = soft[soft > 0.05]
    top = np.percentile(cloudy, 95) if cloudy.size else 1.0
    b = np.clip(0.2 + 0.8 * soft / max(top, 0.05), 0.0, 1.0)
    mean = blur(c, 2.0 / px_km)
    var = np.sqrt(np.maximum(blur(c * c, 2.0 / px_km) - mean * mean, 0.0))
    spread = max(np.percentile(var, 95) - np.percentile(var, 5), 0.02)
    shape = np.clip(2.0 * (var - np.median(var)) / spread, -1.0, 1.0)
    g = np.clip(blur(m["type"] + m["type_span"] * shape, 1.0 / px_km), 0.0, 1.0)
    return r, g, b


def write_pgm(path, a):
    data = np.clip(np.rint(a * 255.0), 0, 255).astype(np.uint8)
    with open(path, "wb") as f:
        f.write(f"P5\n{data.shape[1]} {data.shape[0]}\n255\n".encode("ascii"))
        f.write(data.tobytes())


def build(recipe_path, scenes, out):
    os.makedirs(out, exist_ok=True)
    for m in recipes(recipe_path):
        field, px_km = source_field(m, scenes)
        for size in SIZES:
            for name, a in zip("rgb", channels(m, field, size)):
                write_pgm(os.path.join(out, f"{m['name']}_{size}_{name}.pgm"), a)
        print(f"{m['name']}: source {field.shape[0]} px, {px_km * 1000:.0f} m/px, cloud {np.mean(field > 0.2) * 100:.0f} %")


# ---- stats -----------------------------------------------------------------------------------------------------------

def read_map(path):
    """r of a 1K A8R8G8B8 map as 0..1."""
    with open(path, "rb") as f:
        head = f.read(128)
        h, w = int.from_bytes(head[12:16], "little"), int.from_bytes(head[16:20], "little")
        data = np.frombuffer(f.read(w * h * 4), np.uint8).reshape(h, w, 4)
    return data[..., 2].astype(np.float64) / 255.0


def components(mask):
    """Connected cloud cells of a tiling mask: (area px, centre y, centre x)."""
    h, w = mask.shape
    seen = np.zeros(mask.shape, bool)
    out = []
    for y0, x0 in zip(*np.nonzero(mask)):
        if seen[y0, x0]:
            continue
        seen[y0, x0] = True
        stack = [(int(y0), int(x0))]
        n = sy = sx = 0
        while stack:
            y, x = stack.pop()
            n += 1
            sy += y
            sx += x
            for ny, nx in ((y + 1, x), (y - 1, x), (y, x + 1), (y, x - 1)):    # unwrapped coordinates for the centre
                if mask[ny % h, nx % w] and not seen[ny % h, nx % w]:
                    seen[ny % h, nx % w] = True
                    stack.append((ny, nx))
        out.append((n, (sy / n) % h, (sx / n) % w))
    return out


def measure(field, side_km, share=0.3):
    """Cell count, size, spacing, direction of the cloudiest `share` of a tiling field."""
    n = 256
    f = np.asarray(Image.fromarray(field.astype(np.float32)).resize((n, n), Image.BOX), np.float64)
    mask = f > np.quantile(f, 1.0 - share)
    cells = [c for c in components(mask) if c[0] >= 4]
    px_km = side_km / n
    per100 = len(cells) / (side_km * side_km) * 100.0
    areas = np.array([c[0] for c in cells], np.float64)
    # area-weighted median diameter: the size of the cloud a typical cloudy spot belongs to
    order = np.argsort(areas)
    mid = areas[order][np.searchsorted(np.cumsum(areas[order]), areas.sum() / 2)] if areas.size else 0.0
    size_km = 2.0 * np.sqrt(mid / np.pi) * px_km
    pts = np.array([(c[1], c[2]) for c in cells])
    spacing = 0.0
    if len(pts) > 1:
        d = np.abs(pts[:, None, :] - pts[None, :, :])
        d = np.minimum(d, n - d)
        d = np.sqrt((d * d).sum(-1))
        np.fill_diagonal(d, 1e9)
        spacing = float(np.median(d.min(1)) * px_km)
    spec = np.abs(np.fft.fft2(f - f.mean())) ** 2
    fy = np.fft.fftfreq(n)[:, None] * n * np.ones((1, n))
    fx = np.fft.fftfreq(n)[None, :] * n * np.ones((n, 1))
    k = np.sqrt(fx * fx + fy * fy)
    band = (k >= 2) & (k <= 64)
    w = spec[band] / np.maximum(spec[band].sum(), 1e-12)
    ux, uy = fx[band] / k[band], fy[band] / k[band]
    jxx, jyy, jxy = (w * ux * ux).sum(), (w * uy * uy).sum(), (w * ux * uy).sum()
    aniso = float(np.hypot(jxx - jyy, 2 * jxy) / max(jxx + jyy, 1e-12))
    ks = np.arange(4, 64)
    power = np.array([spec[(k >= q - 0.5) & (k < q + 0.5)].mean() for q in ks])
    slope = float(np.polyfit(np.log(ks), np.log(power + 1e-12), 1)[0])
    return {"per100": per100, "size": size_km, "spacing": spacing, "aniso": aniso, "slope": slope}


def stats(recipe_path, scenes, maps, md=None, sheet=None):
    rows = ["| Map | Cells /100 km2 | Cell size km | Spacing km | Directional 0-1 | Spectrum slope | Sky at C .3/.5/.7 |",
            "|---|---|---|---|---|---|---|"]
    tiles = []

    def row(label, v, r=None):
        sky = "/".join(f"{np.mean(r > 1 - c) * 100:.0f}" for c in (0.3, 0.5, 0.7)) if r is not None else ""
        rows.append(f"| {label} | {v['per100']:.2f} | {v['size']:.1f} | {v['spacing']:.1f} | {v['aniso']:.2f} | {v['slope']:.1f} | {sky} |")

    for m in recipes(recipe_path):
        field, _ = source_field(m, scenes)
        r = read_map(os.path.join(maps, m["name"] + ".dds"))
        row(m["name"] + " source", measure(field, m["side_km"]))
        row(m["name"] + " map", measure(r, m["side_km"]), r)
        partner, tile = PARTNERS[m["name"]]
        old = read_map(os.path.join(maps, partner + ".dds"))
        row(f"{partner} (procedural, tile {tile})", measure(old, tile * WEATHER_KM), old)
        if sheet:
            src = Image.fromarray(load_scene(m, scenes).astype(np.uint8)).resize((384, 384))
            grey = lambda a, n: Image.fromarray((a * 255).astype(np.uint8)).resize((n, n), Image.BOX).convert("RGB")
            cut = lambda a: np.clip((a - 0.5) * 2.0, 0.0, 1.0)    # what the shader keeps at Coverage 0.5
            two = Image.new("RGB", (384, 384))
            for y in (0, 192):
                for x in (0, 192):
                    two.paste(grey(cut(r), 192), (x, y))
            strip = Image.new("RGB", (384 * 5 + 16, 384), (255, 128, 0))
            for i, im in enumerate((src, grey(r, 384), grey(cut(r), 384), two, grey(cut(old), 384))):
                strip.paste(im, (i * 388, 0))
            d = ImageDraw.Draw(strip)
            d.rectangle([0, 0, 170, 12], fill=(0, 0, 0))
            d.text((2, 1), f"{m['name']} | {partner}", fill=(255, 255, 0))
            tiles.append(strip)
    text = "\n".join(rows) + "\n"
    print(text)
    if md:
        with open(md, "w", encoding="utf-8", newline="\r\n") as f:
            f.write("# Satellite cloud maps: shape numbers (tools/CloudSat/sat_to_map.py stats)\n\n" + text)
    if sheet and tiles:
        page = Image.new("RGB", (tiles[0].width, len(tiles) * 388), (255, 128, 0))
        for i, t in enumerate(tiles):
            page.paste(t, (0, i * 388))
        page.save(sheet)


def main():
    a = sys.argv[1:]
    if len(a) == 4 and a[0] == "build":
        build(a[1], a[2], a[3])
        return
    if len(a) >= 4 and a[0] == "stats":
        opt = dict(zip(a[4::2], a[5::2]))
        stats(a[1], a[2], a[3], opt.get("--md"), opt.get("--sheet"))
        return
    raise SystemExit(__doc__)


if __name__ == "__main__":
    main()
