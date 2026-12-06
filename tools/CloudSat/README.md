# Satellite cloud maps

Weather maps for the volumetric clouds, built from real satellite scenes. They change where the clouds are, how big
they are and how they are grouped. The side-on shape still comes from the shader and the shape noise. No DLL or shader
change is needed: the game loads any map named in `CloudLooks.toml`.

## Rebuild

From this folder, with Python 3, numpy and Pillow, and `cloud_noise.exe` built from `..\CloudNoise\cloud_noise.cpp`:

    py -3 -I fetch_scenes.py recipes.toml <scene folder>
    py -3 -I sat_to_map.py build recipes.toml <scene folder> <pgm folder>
    cloud_noise --frommap <out root> <name> <pgm folder>      (once per name in recipes.toml)
    py -3 -I sat_to_map.py stats recipes.toml <scene folder> <out root>\Maps --md STATS.md --sheet compare.png

`stats` reads each satellite map and the procedural map it stands next to from the same folder, so copy the shipped
`Maps\*.dds` there first.

Two maps ship, `sat_cumulus_a` and `sat_cumulus_b`; their looks are in `CloudLooks.toml` with the settings of the
procedural look each one was matched to. To add one: a recipe, a partner in `PARTNERS` (`sat_to_map.py`), a look with
`WeatherTile` = `side_km` / 22.

## Checking a map before the game

`preview.py` draws looks from the ground with the shader's density formula. What it showed so far:

- The channel values must be spread like a procedural map's. An evenly ranked field drew smooth slabs and domes.
- Detail finer than about 1 km in the map shows as upright pillars: the map is flat. Breakup has to come from the
  shader's 3D noise.
- Scenes made of many small separate dots (open cells, fine streets) still turn into rows of domes. Eleven other
  scenes were tried and dropped for that, or for coming out nearly empty or as one clump.

## Source and credit

Imagery: NASA EOSDIS, through Global Imagery Browse Services (GIBS), part of NASA's Earth Science Data and Information
System (ESDIS). The shipped maps come from MODIS Aqua corrected reflectance. Open data, credit requested. The scenes
themselves are not distributed; their dates, boxes and URLs are in `recipes.toml` and in the `SOURCES.md` that
`fetch_scenes.py` writes.

Credit line (README, CHANGELOG, third-party notices):

> Some cloud maps are derived from NASA MODIS imagery, obtained through NASA's Global Imagery Browse Services (GIBS).
