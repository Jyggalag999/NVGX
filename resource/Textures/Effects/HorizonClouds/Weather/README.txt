HorizonClouds weather maps
==========================

A weather map says where clouds are, how much of the sky they cover and what kind they are. HorizonClouds reads
one 2D picture of it and repeats it in every direction, so the sky never runs out. You can paint your own and use
it for one weather or one preset.

File format
-----------
- A DDS file in this folder (Data\Textures\Effects\HorizonClouds\Weather\), named whatever you like: my_map.dds.
  The maps that ship are named hz_* (hz_streets_a...): HorizonClouds' own, never the classic Volumetric Clouds' maps
  in Textures\Effects\Clouds\Maps. Give your own maps another prefix so they never clash with the shipped ones.
- Square, a power of two. 512 x 512 is plenty; 256 works for a soft map, 1024 for fine edges.
- Uncompressed 32-bit (A8R8G8B8, "ARGB 8 bits"). DXT1/BC1 and DXT5/BC3 also load, but they smear colour and make
  blocky edges in a smooth map, so use them only if file size matters.
- With mipmaps if your tool can make them (it helps at a distance). Without them it still works.

What the colours mean (alpha is ignored)
----------------------------------------
- Red   = coverage as a sheet. 0 = clear sky, 1 = solid cloud. Soft ramps give soft cloud edges; hard edges give hard ones.
          Paint connected decks and fronts here.
- Green = coverage as islands. The same idea, but paint separate cloud clumps with gaps between them. The game
          blends red and green with the CoverageChannel setting (0 = red only, 1 = green only). Fair-weather
          skies lean to green, overcast and rain to red. If you only paint one, copy it into both.
- Blue  = cloud type. 0 = flat layer cloud (stratus), 0.5 = lumpy layer (stratocumulus), 1 = tall heaps (cumulus).
          A flat grey of 0.8 gives cumulus everywhere.

Size on the ground
------------------
- One map covers WeatherSize metres in both directions (16000 m = 16 km by default). One pixel is WeatherSize / width
  metres: at 512 pixels and 16 km that is 31 m.
- Cloud footprints of 1-4 km (32-130 pixels) read as cumulus; decks and fronts can be 10 km or more.
- The map tiles: the right edge continues on the left edge, the bottom on the top. Make your picture tile, or a
  straight seam shows in the sky. In GIMP use Filters > Map > Tile Seamless; in Photoshop use Filter > Other > Offset
  with "wrap around" and clean up the seam; in Paint.NET paint near the edge and offset by hand.
- A big slow "air mass" noise (RegionSize, default 100 km) already varies the coverage, so a small map does not
  show its repeat. You do not need to paint the whole sky.

Painting one
------------
1. New image 512 x 512, black.
2. Paint coverage on the red and green channels. In GIMP: Colors > Components > Decompose to RGB layers, paint on
   each layer, recompose. In Photoshop or Paint.NET use the Channels panel.
3. Fill blue with the cloud type (a flat colour is fine, or a soft gradient).
4. Export as DDS: format "ARGB 8888" (GIMP DDS plug-in: Compression None, Format A8R8G8B8, generate mipmaps;
   Paint.NET: A8R8G8B8; Photoshop with the NVIDIA DDS plug-in: ARGB 8 Bit).

Using it
--------
- For everything: in the NVGX settings file, under [Shaders.HorizonClouds.Main], set WeatherMap = "my_map" (no .dds).
- For one preset or weather: put the same line in that Cartographer preset's [Shaders.HorizonClouds.Main] block.
  Changing preset or weather fades from one map to the other as the sky changes.
- "auto" (the default) picks one of the built-in maps for each weather.
- The in-game menu (HorizonClouds page) shows the same key; edit it there to try a map live.
