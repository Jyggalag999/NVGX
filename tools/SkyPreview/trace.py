"""Writes nightsky_photo.hlsl: hand-traced outlines, palette points and bright stars of the reference photos for the
night sky styles 7-9. Coordinates are pixels of a gridded working copy of each photo. Colours are the median of a small
window round each point, so only a few dozen palette values come from the photo.

Usage (from this folder):
  py -3 -I trace.py <reference dir> ../../src/hlsl/NewVegas/Effects/Includes/NightSkyPhoto.hlsl ../../src/effects/NightSkyPhoto.h
Also writes nightsky_photo.bin here, the float4 data texture the offline preview loads.
"""
import os
import struct
import sys
from PIL import Image

Image.MAX_IMAGE_PIXELS = None


def work(path, width, box=None):
    im = Image.open(path).convert("RGB")
    if box:
        w, h = im.size
        im = im.crop((int(w * box[0]), int(h * box[1]), int(w * box[2]), int(h * box[3])))
    return im.resize((width, int(im.height * width / im.width)), Image.LANCZOS)


def lin(c):
    c /= 255.0
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def sample(im, x, y, r=9):
    px = list(im.crop((max(x - r, 0), max(y - r, 0), min(x + r, im.width), min(y + r, im.height))).get_flattened_data())
    return [lin(float(sorted(p[i] for p in px)[len(px) // 2])) for i in range(3)]


# ---- Pillars (Hubble 2015), crop 1200 x 1250
PILLAR_OUTLINE = """340,245 378,207 430,182 490,165 520,190 556,218 548,248 515,265 490,265 475,300 462,345 470,375 448,410
432,470 438,500 425,545 462,550 492,525 506,560 500,590 470,605 462,650 505,662 525,690 560,735 575,690 600,640 610,590
600,540 620,495 635,440 665,395 690,345 722,335 738,360 735,390 748,415 725,450 715,490 708,545 712,600 718,628 748,625
770,610 795,600 805,560 808,522 832,515 840,535 860,540 852,585 830,590 825,640 845,685 870,715 868,745 850,740 845,790
825,800 815,860 800,930 805,970 848,985 830,1030 810,1080 790,1150 780,1270 275,1270 300,1210 320,1150 330,1090 345,1040
325,960 355,955 385,1000 420,1020 430,990 380,935 310,935 280,915 280,860 300,830 270,800 280,760 265,740 285,690
290,640 330,618 335,560 345,545 330,500 332,440 318,410 330,390 335,330 350,290 335,260"""
# the bright edges inside the body
PILLAR_LEDGES = ["292,665 330,625 375,615 420,640 470,660 520,690", "335,560 370,545 405,560 440,590 462,625",
                 "430,1045 500,1022 560,1035 620,1050 680,1040", "590,975 630,992 665,1005 690,1030",
                 "330,495 370,488 400,495", "690,625 730,628 760,612"]
# colour inside the columns (x, y)
PILLAR_BODY = [(420, 230), (500, 200), (380, 320), (420, 420), (370, 500), (460, 570), (380, 660), (340, 760), (320, 860),
               (470, 720), (560, 800), (620, 860), (680, 380), (660, 460), (650, 560), (640, 700), (600, 750), (720, 800),
               (760, 720), (730, 900), (770, 960), (830, 560), (820, 680), (840, 730), (400, 1000), (520, 1100),
               (650, 1130), (420, 1180), (580, 1200), (350, 1100), (500, 900), (700, 1050)]
PILLAR_SKY = [(40, 40), (250, 60), (450, 60), (650, 60), (900, 60), (1150, 60), (60, 200), (250, 230), (640, 220),
              (900, 220), (1150, 230), (60, 440), (220, 440), (560, 340), (900, 400), (1150, 420), (130, 620),
              (560, 480), (760, 500), (980, 600), (1140, 640), (60, 780), (200, 800), (940, 820), (1140, 840),
              (60, 960), (220, 1000), (960, 1000), (1150, 1000), (60, 1180), (220, 1180), (900, 1180), (1100, 1200),
              (500, 620), (520, 420)]
PILLAR_STARS = [(122, 335, 1.0), (367, 67, .75), (490, 465, .8), (787, 155, .5), (487, 396, .35), (227, 343, .35),
                (190, 362, .35), (282, 56, .3), (314, 120, .35), (833, 101, .3), (1121, 1094, .5), (1051, 928, .35),
                (1159, 853, .3), (622, 1180, .45), (875, 503, .25), (222, 1150, .3)]

# ---- Cosmic Cliffs (Webb 2022), 1600 x 926
CLIFF_OUTLINE = """-80,205 45,200 95,215 120,250 170,268 230,272 280,285 295,262 318,258 326,275 312,300 320,345 350,385
390,415 430,422 470,412 530,395 580,385 640,370 690,335 725,328 760,345 800,365 840,395 870,385 900,380 940,372
975,368 1010,385 1030,405 1050,412 1070,400 1120,395 1170,372 1210,362 1260,360 1290,330 1340,318 1390,325 1440,315
1480,280 1520,260 1560,232 1680,200 1680,1100 -80,1100"""
CLIFF_GAS_X = [40, 160, 300, 420, 540, 660, 780, 900, 1020, 1140, 1280, 1420, 1560]
CLIFF_GAS_Y = [260, 340, 420, 490, 570, 660, 750, 840, 910]
CLIFF_SKY = [(40, 40), (250, 40), (430, 40), (640, 40), (850, 40), (1060, 40), (1300, 40), (1560, 40), (60, 140),
             (300, 150), (500, 140), (760, 150), (960, 150), (1150, 150), (1340, 120), (1560, 140), (200, 240),
             (420, 260), (560, 270), (800, 270), (940, 290), (1100, 280), (1300, 260), (400, 370), (560, 350),
             (860, 340), (1000, 330), (1150, 340)]
CLIFF_STARS = [(583, 100, .9), (650, 182, 1.0), (1395, 225, 1.0), (1210, 292, .65), (718, 350, .7), (1482, 872, 1.0),
               (338, 763, .75), (22, 662, .55), (55, 368, .4), (148, 384, .35), (466, 518, .5), (422, 572, .45),
               (1332, 660, .4), (1515, 857, .5), (165, 742, .4), (320, 737, .45), (240, 152, .3), (910, 25, .35),
               (1055, 772, .35), (1205, 700, .35), (965, 315, .35), (605, 488, .4)]

# ---- Lagoon (ESO), 1600 x 1094
LAGOON_X = [30, 130, 230, 340, 450, 560, 670, 780, 880, 980, 1080, 1180, 1280, 1400, 1520]
LAGOON_Y = [30, 120, 220, 310, 400, 500, 600, 700, 800, 900, 1000, 1070]
# (kind, strength, width in pixels, polyline): kind 0 bright ionised rim, 1 dark dust
LAGOON_LINES = [
    (0, 1.0, 9, "215,255 250,300 275,365 262,440 235,490 180,540 140,575"),
    (0, 0.7, 8, "650,260 690,305 740,318 785,285 800,235"),
    (0, 0.6, 7, "120,780 200,760 260,800 330,870 380,940 420,975"),
    (0, 0.6, 7, "340,940 400,905 470,930 520,985"),
    (0, 0.5, 6, "550,880 620,900 700,875 760,885"),
    (0, 0.5, 7, "1215,690 1290,700 1340,745 1400,730 1440,755"),
    (0, 0.45, 10, "1090,40 1180,45 1260,90 1300,190"),
    (1, 1.0, 14, "430,575 450,620 465,690 480,720 465,750"),
    (1, 0.9, 11, "745,615 770,640 790,665 800,700"),
    (1, 0.8, 9, "800,500 830,560 825,580"),
    (1, 0.7, 26, "195,700 200,760 160,800 150,850 200,900"),
    (1, 0.9, 12, "545,915 560,950 585,975 590,1000"),
    (1, 0.7, 20, "800,990 820,1040 860,1090"),
    (1, 0.6, 16, "1110,520 1150,640 1160,760 1185,860"),
    (1, 0.7, 30, "1225,690 1260,780 1240,880 1150,960 1050,1010"),
    (1, 0.55, 8, "700,240 690,290 715,305 760,285 775,250"),
    (1, 0.5, 22, "1040,330 1120,420 1210,440 1300,480"),
    (1, 0.5, 30, "250,120 420,190 600,200 700,180"),
]
# round dark knots: x, y, radius, strength
LAGOON_KNOTS = [(670, 475, 11, 1.0), (608, 298, 20, .9), (318, 310, 8, 1.0), (622, 585, 14, .8), (590, 800, 7, .9),
                (975, 485, 16, .6), (1418, 750, 34, .8), (805, 1000, 24, .9), (470, 730, 26, .8), (160, 265, 16, .6)]
LAGOON_STARS = [(55, 425, .7), (120, 515, .4), (395, 760, .8), (630, 365, .45), (742, 405, .4), (858, 617, .45),
                (885, 697, .45), (1270, 570, .9), (1350, 522, .75), (1340, 508, .5), (680, 738, .4), (632, 712, .35),
                (613, 648, .35), (655, 668, .3), (675, 680, .3), (690, 690, .3), (705, 688, .3), (640, 740, .3),
                (578, 678, .3), (612, 838, .35), (468, 855, .3), (1250, 214, .3), (1352, 185, .3), (378, 50, .3),
                (888, 101, .3), (690, 825, .3), (760, 690, .3), (748, 505, .35), (272, 437, .3), (1525, 126, .3)]


def pts(s):
    return [tuple(map(int, p.split(","))) for p in s.split()]


def main(ref, out, header=None):
    pil = work(ref + "/08_hubble_2015_pillars_of_creation.jpg", 1200, (0.383, 0.047, 0.977, 0.822))
    cli = work(ref + "/09_webb_2022_cosmic_cliffs_2000.png", 1600)
    lag = work(ref + "/10_eso1403a_lagoon_nebula.jpg", 1600)
    L = ["// Made by trace.py: outlines, palettes and bright stars traced from the reference photos. Do not edit by hand.",
         "// All positions are in units of the picture's height (x runs 0..aspect), colours are linear.", ""]

    rows = []          # the data texture: one array a row, 256 float4 wide
    def arr(name, type_, values):
        n = len(rows)
        texels = []
        for v in values:
            f = [float(t) for t in v.strip("{} ").split(",")]
            texels.append(f + [0.0] * (4 - len(f)))
        assert len(texels) <= 256, name
        rows.append(texels + [[0.0] * 4] * (256 - len(texels)))
        swizzle = {"float": ".x", "float2": ".xy", "float3": ".xyz", "float4": ""}[type_]
        L.append("#define %s(i) (tex2Dlod(PhotoData, float4(((i) + 0.5f) / 256.0f, (%d + 0.5f) / PHOTO_ROWS, 0.0f, 0.0f))%s)" % (name, n, swizzle))

    f2 = lambda x, y, H: "{ %.4f, %.4f }" % (x / H, y / H)
    f3 = lambda c: "{ %.4f, %.4f, %.4f }" % tuple(c)

    H = pil.height
    outline = pts(PILLAR_OUTLINE)
    L.append("#define PILLAR_ASPECT %.4f" % (pil.width / H))
    L.append("#define PILLAR_VERTS %d" % len(outline))
    arr("PillarOutline", "float2", [f2(x, y, H) for x, y in outline])
    segs = [(a, b) for s in PILLAR_LEDGES for a, b in zip(pts(s), pts(s)[1:])]
    L.append("#define PILLAR_LEDGES %d" % len(segs))
    arr("PillarLedge", "float4", ["{ %.4f, %.4f, %.4f, %.4f }" % (a[0] / H, a[1] / H, b[0] / H, b[1] / H) for a, b in segs])
    for name, p in (("PillarBody", PILLAR_BODY), ("PillarSkyP", PILLAR_SKY)):
        L.append("#define %s_N %d" % (name.upper(), len(p)))
        arr(name + "At", "float2", [f2(x, y, H) for x, y in p])
        arr(name + "Rgb", "float3", [f3(sample(pil, x, y, 12)) for x, y in p])
    L.append("#define PILLAR_STARS %d" % len(PILLAR_STARS))
    arr("PillarStar", "float3", ["{ %.4f, %.4f, %.2f }" % (x / H, y / H, m) for x, y, m in PILLAR_STARS])

    H = cli.height
    outline = pts(CLIFF_OUTLINE)
    L.append("#define CLIFF_ASPECT %.4f" % (cli.width / H))
    L.append("#define CLIFF_VERTS %d" % len(outline))
    arr("CliffOutline", "float2", [f2(x, y, H) for x, y in outline])
    L.append("#define CLIFF_GX %d" % len(CLIFF_GAS_X))
    L.append("#define CLIFF_GY %d" % len(CLIFF_GAS_Y))
    arr("CliffGasX", "float", ["%.4f" % (x / H) for x in CLIFF_GAS_X])
    arr("CliffGasY", "float", ["%.4f" % (y / H) for y in CLIFF_GAS_Y])
    # a gas point above the ridge takes the colour just under the ridge there
    ridge = outline[:-2]

    def top(x):
        ys = [a[1] + (b[1] - a[1]) * (x - a[0]) / (b[0] - a[0]) for a, b in zip(ridge, ridge[1:])
              if a[0] != b[0] and min(a[0], b[0]) <= x <= max(a[0], b[0])]
        return max(ys) if ys else 200

    arr("CliffGasRgb", "float3", [f3(sample(cli, x, int(min(max(y, top(x) + 30), cli.height - 12)), 14))
                                  for y in CLIFF_GAS_Y for x in CLIFF_GAS_X])
    L.append("#define CLIFF_SKY_N %d" % len(CLIFF_SKY))
    arr("CliffSkyAt", "float2", [f2(x, y, H) for x, y in CLIFF_SKY])
    arr("CliffSkyRgb", "float3", [f3(sample(cli, x, y, 16)) for x, y in CLIFF_SKY])
    L.append("#define CLIFF_STARS %d" % len(CLIFF_STARS))
    arr("CliffStar", "float3", ["{ %.4f, %.4f, %.2f }" % (x / H, y / H, m) for x, y, m in CLIFF_STARS])

    H = lag.height
    L.append("#define LAGOON_ASPECT %.4f" % (lag.width / H))
    L.append("#define LAGOON_GX %d" % len(LAGOON_X))
    L.append("#define LAGOON_GY %d" % len(LAGOON_Y))
    arr("LagoonX", "float", ["%.4f" % (x / H) for x in LAGOON_X])
    arr("LagoonY", "float", ["%.4f" % (y / H) for y in LAGOON_Y])
    arr("LagoonRgb", "float3", [f3(sample(lag, x, y, 22)) for y in LAGOON_Y for x in LAGOON_X])
    segs = []
    for kind, s, w, line in LAGOON_LINES:
        p = pts(line)
        segs += [(a, b, kind, s, w) for a, b in zip(p, p[1:])]
    L.append("#define LAGOON_SEGS %d" % len(segs))
    arr("LagoonSeg", "float4", ["{ %.4f, %.4f, %.4f, %.4f }" % (a[0] / H, a[1] / H, b[0] / H, b[1] / H) for a, b, *_ in segs])
    arr("LagoonSegInfo", "float3", ["{ %d, %.2f, %.4f }" % (k, s, w / H) for _, _, k, s, w in segs])
    L.append("#define LAGOON_KNOTS %d" % len(LAGOON_KNOTS))
    arr("LagoonKnot", "float4", ["{ %.4f, %.4f, %.4f, %.2f }" % (x / H, y / H, r / H, s) for x, y, r, s in LAGOON_KNOTS])
    L.append("#define LAGOON_STARS %d" % len(LAGOON_STARS))
    arr("LagoonStar", "float3", ["{ %.4f, %.4f, %.2f }" % (x / H, y / H, m) for x, y, m in LAGOON_STARS])

    L.insert(3, "#define PHOTO_ROWS %d.0f" % len(rows))
    open(out, "w", newline="\r\n").write("\n".join(L) + "\n")
    values = [v for row in rows for texel in row for v in texel]
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "nightsky_photo.bin"), "wb") as f:      # for the offline preview
        f.write(struct.pack("%df" % len(values), *values))
    if header:                                                  # built into the DLL
        with open(header, "w", newline="\r\n") as f:
            f.write("// Made by tools/SkyPreview/trace.py: the data texture of night sky styles 7-9, 256 RGBA float a row.\n")
            f.write("#define NIGHT_SKY_PHOTO_ROWS %d\n" % len(rows))
            f.write("static const float NightSkyPhoto[NIGHT_SKY_PHOTO_ROWS * 256 * 4] = {\n")
            for i in range(0, len(values), 16):
                f.write("".join("0," if v == 0 else "%.6gf," % v if "." in "%.6g" % v or "e" in "%.6g" % v else "%.6g," % v for v in values[i:i + 16]) + "\n")
            f.write("};\n")


if __name__ == "__main__":
    main(*sys.argv[1:])
