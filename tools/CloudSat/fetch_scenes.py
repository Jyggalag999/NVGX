"""Download the source scenes listed in recipes.toml from NASA GIBS and write SOURCES.md.

    py -3 -I fetch_scenes.py <recipes.toml> <scene folder>

A scene is a square of side_km around (lat, lon), fetched as PNG at the layer's native resolution. Files that are
already there are kept. The images are NASA EOSDIS open data (credit requested); they are source material only and are
never shipped.
"""
import math
import os
import sys
import tomllib
import urllib.request

LAYERS = {
    "aqua": ("MODIS_Aqua_CorrectedReflectance_TrueColor", 250.0),
    "terra": ("MODIS_Terra_CorrectedReflectance_TrueColor", 250.0),
    "landsat": ("HLS_L30_Nadir_BRDF_Adjusted_Reflectance", 30.0),
}
GIBS = "https://gibs.earthdata.nasa.gov/wms/epsg4326/best/wms.cgi"


def scene_url(scene):
    layer, metres = LAYERS[scene["layer"]]
    km = scene["side_km"]
    dlat = km / 111.2
    dlon = km / (111.32 * math.cos(math.radians(scene["lat"])))
    px = int(round(km * 1000.0 / metres))
    box = (scene["lon"] - dlon / 2, scene["lat"] - dlat / 2, scene["lon"] + dlon / 2, scene["lat"] + dlat / 2)
    return (f"{GIBS}?SERVICE=WMS&REQUEST=GetMap&VERSION=1.1.1&LAYERS={layer}&STYLES=&SRS=EPSG:4326"
            f"&BBOX={box[0]:.4f},{box[1]:.4f},{box[2]:.4f},{box[3]:.4f}&WIDTH={px}&HEIGHT={px}"
            f"&FORMAT=image/png&TIME={scene['date']}"), px


def main():
    recipes, folder = sys.argv[1], sys.argv[2]
    with open(recipes, "rb") as f:
        maps = tomllib.load(f)["map"]
    os.makedirs(folder, exist_ok=True)
    lines = [
        "# Satellite source scenes (never shipped, never published)",
        "",
        "NASA EOSDIS imagery served by Global Imagery Browse Services (GIBS), part of NASA's Earth Science Data and",
        "Information System. Open data; NASA asks for this acknowledgement. Landsat scenes are the HLS L30 product",
        "(USGS/NASA Landsat data, public domain).",
        "",
        "| File | Layer | Date | Centre (lat, lon) | Side km | px | URL |",
        "|---|---|---|---|---|---|---|",
    ]
    total = 0
    for m in maps:
        url, px = scene_url(m)
        path = os.path.join(folder, m["name"] + ".png")
        if not os.path.exists(path):
            data = urllib.request.urlopen(url, timeout=180).read()
            if data[:8] != b"\x89PNG\r\n\x1a\n":
                raise SystemExit(f"{m['name']}: not a PNG: {data[:300]!r}")
            with open(path, "wb") as f:
                f.write(data)
        total += os.path.getsize(path)
        lines.append(f"| {m['name']}.png | {LAYERS[m['layer']][0]} | {m['date']} | {m['lat']}, {m['lon']} | "
                     f"{m['side_km']} | {px} | {url} |")
        print(m["name"], px, "px", os.path.getsize(path) // 1024, "KB")
    with open(os.path.join(folder, "SOURCES.md"), "w", encoding="utf-8", newline="\r\n") as f:
        f.write("\n".join(lines) + "\n")
    print("total", total // 1024, "KB")


if __name__ == "__main__":
    main()
