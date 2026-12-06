"""Rough offline view of cloud looks from the ground: VolumetricClouds' CloudDensity ported to numpy, flat earth, simple
light. For comparing maps before an in-game test, not for judging light or colour. Slow (a few seconds per look).

    py -3 -I preview.py <Textures\Effects folder> <out.png> <coverage> look1[,look2..] [Key=value look overrides]

Settings are fixed to the Mojave Nights 2.0 preset (S below). Keep in step with the shader if CloudDensity changes.
"""
import sys, os, tomllib
import numpy as np
from PIL import Image, ImageDraw

tex, out, cov, names = sys.argv[1], sys.argv[2], float(sys.argv[3]), sys.argv[4].split(",")
over = dict((a.split("=")[0], float(a.split("=")[1])) for a in sys.argv[5:])
# Mojave Nights 2.0 preset (Density, Turbulence, DetailSmoothness from the toml it was tested with)
S = dict(Base=4000, Thickness=2222, ShapeSize=7000, DetailSize=500, Erosion=0.25, EdgeSharpness=3.5, ShapeSmoothing=2.5,
         CumulusShape=1.0, WeatherSize=22000, Density=1.0, Turbulence=1.0, DetailSmoothness=0.5)

def vol(path, n, ch):
    d = open(path, "rb").read()[128:]
    mips, off = [], 0
    while n >= 1:
        c = n * n * n * ch
        a = np.frombuffer(d, np.uint8, c, off).astype(np.float32).reshape(n, n, n, ch) / 255.0
        mips.append(a); off += c; n //= 2
    return mips

def tri(a, p):
    n = a.shape[0]
    q = p * n - 0.5
    i = np.floor(q).astype(np.int64)
    f = (q - i).astype(np.float32)
    i0 = i % n; i1 = (i + 1) % n
    x0, y0, z0 = i0[:, 0], i0[:, 1], i0[:, 2]
    x1, y1, z1 = i1[:, 0], i1[:, 1], i1[:, 2]
    fx, fy, fz = f[:, 0:1], f[:, 1:2], f[:, 2:3]
    c00 = a[z0, y0, x0] * (1 - fx) + a[z0, y0, x1] * fx
    c10 = a[z0, y1, x0] * (1 - fx) + a[z0, y1, x1] * fx
    c01 = a[z1, y0, x0] * (1 - fx) + a[z1, y0, x1] * fx
    c11 = a[z1, y1, x0] * (1 - fx) + a[z1, y1, x1] * fx
    return (c00 * (1 - fy) + c10 * fy) * (1 - fz) + (c01 * (1 - fy) + c11 * fy) * fz

def lodded(m, p, lod):
    a = int(lod); f = lod - a
    v = tri(m[a], p)
    return v if f == 0 else v * (1 - f) + tri(m[min(a + 1, len(m) - 1)], p) * f

def weather_map(path):
    d = open(path, "rb").read()
    n = int.from_bytes(d[16:20], "little")
    return np.frombuffer(d, np.uint8, n * n * 4, 128).reshape(n, n, 4)[..., [2, 1, 0]].astype(np.float32) / 255.0

def bil(a, uv):
    n = a.shape[0]
    q = uv * n - 0.5
    i = np.floor(q).astype(np.int64); f = (q - i).astype(np.float32)
    x0, y0 = i[:, 0] % n, i[:, 1] % n; x1, y1 = (x0 + 1) % n, (y0 + 1) % n
    fx, fy = f[:, 0:1], f[:, 1:2]
    return (a[y0, x0] * (1 - fx) + a[y0, x1] * fx) * (1 - fy) + (a[y1, x0] * (1 - fx) + a[y1, x1] * fx) * fy

def ss(a, b, v):
    t = np.clip((v - a) / np.maximum(b - a, 1e-5), 0, 1); return t * t * (3 - 2 * t)
def remap(v, lo, hi): return (v - lo) / np.maximum(hi - lo, 1e-5)
sat = lambda v: np.clip(v, 0, 1)

noise = vol(os.path.join(tex, "NoiseVolume.dds"), 64, 4)
noise = [m[..., [2, 1, 0, 3]] for m in noise]
looks = tomllib.load(open(os.path.join(tex, "Clouds", "CloudLooks.toml"), "rb"))["Look"]

def render(name, W=640, H=360):
    L = dict(looks[name]); L.update(over)
    folder = os.path.join(tex, "Clouds", "Shapes", L.get("ShapeSet") or "billow")
    shape = vol(os.path.join(folder, "CloudShape.dds"), 128, 1); detail = vol(os.path.join(folder, "CloudDetail.dds"), 32, 1)
    wm = weather_map(os.path.join(tex, "Clouds", "Maps", L["WeatherMap"]))
    coverage = float(np.clip(cov * L.get("CoverageScale", 1), 0, 1))
    base_h = S["Base"] * L.get("Base", 1); thick = S["Thickness"] * L.get("Thickness", 1)
    shape_tile = S["ShapeSize"] * L.get("ShapeSize", 1); wtile = S["WeatherSize"] * L.get("WeatherTile", 1)
    smooth = float(np.clip(S["ShapeSmoothing"] + L.get("ShapeSmoothing", 0), 0, 3))
    cumulus = float(np.clip(S["CumulusShape"] + L.get("CumulusShape", 0), 0, 1)) * (1 - float(ss(0.6, 0.9, coverage)))
    turb = S["Turbulence"] * L.get("Turbulence", 1); dmix = float(np.clip(S["DetailSmoothness"] + L.get("DetailMix", 0), 0, 1))
    density_k = S["Density"] * L.get("Density", 1); tbias = L.get("TypeBias", 0)

    def density(p, h, cheap):
        w = bil(wm, p[:, :2] / wtile)
        local = sat(remap(w[:, 0], 1 - coverage, 1.0))
        res = np.zeros(len(p), np.float32)
        k = np.nonzero((local > 0) & (h > 0) & (h < 1))[0]
        if not len(k): return res
        p, h, local, w = p[k], h[k], local[k], w[k]
        typ = sat(w[:, 1] + tbias)
        s = p / shape_tile
        s = s + (tri(noise[0], s * 0.5)[:, :3] - 0.5) * (0.15 * turb * (1 + (0.4 - 1) * cumulus))
        sh = lodded(shape, s, smooth)[:, 0]
        top = 0.3 + 0.7 * typ; bottom = 0.08 + 0.04 * typ
        prof = ss(0, bottom, h) * (1 - ss(top * 0.6, top, h))
        base = sat(remap(sh * prof, 1 - local, 1.0)) * local
        top2 = 0.45 + 0.55 * typ; rise = sat(h / top2)
        thr = (1 - local) + (1 - (1 - local)) * 0.9 * rise
        core = sat(remap(sh, thr, 1.0)) * ss(0, 0.03, h) * (1 - ss(0.85, 1.0, rise))
        core = sat(remap(core, 0.1, 1.0)) * local
        base = base + (core - base) * cumulus
        if not cheap:
            q = p / S["DetailSize"]
            warp = tri(noise[0], q * 0.125)
            q = q + (warp[:, :3] - 0.5) * turb * (1 - 0.5 * cumulus)
            d = tri(detail[0], q)[:, 0]
            d = d + (warp[:, 1] - d) * dmix
            wisps = d + ((1 - d) - d) * sat(h * 6)
            wisps = wisps + ((1 - d) - wisps) * cumulus
            er = S["Erosion"] * (1 + (0.35 + 0.65 * ss(0, 0.2, h) - 1) * cumulus)
            base = sat(remap(base, wisps * er, 1.0))
        base = sat(base * max(S["EdgeSharpness"], 1) * (1 + 0.5 * cumulus))
        res[k] = base * density_k * (0.6 + 0.4 * w[:, 2])
        return res

    # camera: level view pitched up, horizon at 0.77 of the height, about 100 degrees across
    fx = (np.arange(W) + 0.5 - W / 2) / (W / 2) * 1.19
    fy = (H * 0.8 - (np.arange(H) + 0.5)) / (W / 2) * 1.19
    X, Y = np.meshgrid(fx, fy)
    D = np.stack((X, np.ones_like(X), Y), -1).reshape(-1, 3)
    D /= np.linalg.norm(D, axis=1, keepdims=True)
    up = D[:, 2] > 0.02
    dirs = D[up]
    t0 = base_h / dirs[:, 2]; t1 = (base_h + thick) / dirs[:, 2]
    t1 = np.minimum(t1, t0 + 12000)
    steps = 56
    dt = (t1 - t0) / steps
    trans = np.ones(len(dirs), np.float32); lit = np.zeros(len(dirs), np.float32)
    sun = np.array([0.35, -0.25, 0.9]); sun /= np.linalg.norm(sun)
    for i in range(steps):
        live = np.nonzero((trans > 0.02) & (t0 < 70000))[0]
        if not len(live): break
        pos = dirs[live] * (t0[live] + (i + 0.5) * dt[live])[:, None] + np.array([3000.0, 5000.0, 0])
        h = (pos[:, 2] - base_h) / thick
        d = density(pos, h, False)
        hit = np.nonzero(d > 0)[0]
        if not len(hit): continue
        od = np.zeros(len(hit), np.float32)
        for step in (80.0, 250.0, 600.0):
            lp = pos[hit] + sun * step
            od += density(lp, (lp[:, 2] - base_h) / thick, True) * step * 0.5
        light = 0.35 + 0.65 * np.exp(-od * 0.012)
        a = 1 - np.exp(-d[hit] * 0.04 * dt[live][hit])
        k = live[hit]
        lit[k] += trans[k] * a * light
        trans[k] *= 1 - a
    haze = np.exp(-t0 / 45000.0)
    sky = np.array([0.48, 0.60, 0.80])
    col = sky * trans[:, None] + lit[:, None] * np.array([1.0, 0.97, 0.95])
    col = sky + (col - sky) * haze[:, None]
    img = np.tile(np.array([0.30, 0.24, 0.18]), (W * H, 1))
    img[up] = col
    im = Image.fromarray((sat(img) * 255).astype(np.uint8).reshape(H, W, 3))
    ImageDraw.Draw(im).rectangle([0, 0, 260, 13], fill=(0, 0, 0))
    ImageDraw.Draw(im).text((3, 1), f"{name} cov {coverage:.2f} " + " ".join(f"{a}={b}" for a, b in over.items()), fill=(255, 255, 0))
    return im

ims = [render(n) for n in names]
cols = 3 if len(ims) > 2 else len(ims)
sheet = Image.new("RGB", (cols * 644, ((len(ims) + cols - 1) // cols) * 364), (0, 0, 0))
for i, im in enumerate(ims):
    sheet.paste(im, ((i % cols) * 644, (i // cols) * 364))
sheet.save(out)
