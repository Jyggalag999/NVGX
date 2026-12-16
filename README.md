![NVGX: New Vegas Graphics Extender](docs/images/headers/title.png)

NVGX (New Vegas Graphics Extender) is a graphics extender for Fallout: New Vegas. It puts performance first and
adds new looks and tools.

**Documentation:** https://omnioculary.com/nvgx/

> **Don't use NVGX together with New Vegas Reloaded or Vegas Shaders.** Run one graphics extender at a time. NVGX
> replaces both, and your presets for them keep working. If NVGX finds one of them installed, it shows a message and
> closes the game until you disable one of them.

I love what a graphics extender does for this game, I just didn't love what it cost on my modlist. In the casinos it
spent 14 to 17 ms of CPU time on its own work every frame, and outdoors its shadow maps alone took about 5 ms of GPU
time. So NVGX goes after that
per-frame overhead. It also has a settings menu you can actually use with a mouse.

**The defaults trade a little visual quality for performance.** `PerformancePreset` is on and trims the sun and lamp
shadows (shorter range, a bit softer, fewer tiny objects casting them) for roughly 2 ms back per frame. Since 1.2 two small
terrain shortcuts (`IsoHeightTaps`, `ParallaxLite`) are on too and change the picture slightly. If you'd rather have full quality, switch them off on the menu's Performance page. Your own settings are never touched.

**Shadows and ambient occlusion are all still here**, on by default: sun shadows, contact shadows, lamp shadows
indoors and ambient occlusion, with lamp shadows outdoors as an option. Most of the speed-ups go into making them
cheaper. There's also a newer, optional ambient occlusion (Shaders > AmbientLight). The
[user guide](docs/USER_GUIDE.md#shadows-and-ambient-occlusion) has the details.

<a id="why-nvgx-exists"></a>
![Why NVGX exists](docs/images/headers/why-nvgx-exists.png)



I started it because what was out there wasn't after what I wanted. They tend to pile features in without much profiling, or
without asking whether a feature is worth what it costs. With an aging renderer and an engine this old, I'd rather measure
first.

It began as a test of how far I could push performance in the extender. Over a few weeks it turned into my own benchmarking
and testing playground: fixing annoyances, trying out new effects, and adding things I felt the game
was missing.

Compatibility mattered just as much. Having to remake your whole preset is one of the biggest reasons not to switch, so any
preset you already have should work in NVGX without breaking. Every addition was built to stay compatible and configurable, with a full
set of options for preset makers and for anyone who just wants to change how their game looks.

To bring an old preset up to date there is a drag-and-drop converter in `tools\PresetConvert`. It keeps your values,
renames what NVGX renamed, lists what NVGX does not use, and keeps your original files, marked `.original` when it converts a folder in place. [How to use it](docs/PRESET_CONVERTER.md).

<a id="whats-changed"></a>
![What's changed](docs/images/headers/whats-changed.png)

Each version's changes are in [CHANGELOG.md](CHANGELOG.md), newest first. In short, 2.0 is faster, adds a pile of new
looks that stay off until you switch them on (volumetric clouds, distant lightning, physical sky, fog, TAA and more) with
a switch for each on the New features page, and fixes PBR changing brightness as you turn the camera.

2.1 adds a see-through mode for the menu (press Home to watch the picture change while you edit), a button for adding settings and proper controls in the preset editor, and fixes metal objects blinking in PBR mode 2.

3.0 renames the project to NVGX and turns the snow effects on by default. It also adds a Sky colours page (presets can
set the sky and light colours instead of the weather), puddles and wet surfaces in rain, and location presets for each
time of day.

3.1 adds a reworked sandstorm with sand piling up and
storm sounds, blood in snow and on your weapon, a skin shader, rain wetness on people, sunlight through grass, more
cloud options, mist and deep snow trails. The new looks are off by default, and several haven't been confirmed in game.
One speed-up (`SkipRedundantConstants`) is now on by default.
The menu and the shader compile screen also have a new western look you can recolour, and Save now writes preset-controlled
settings into the preset `.ini` that applies where you are.

3.1.1 slows the volumetric clouds down to a gentle drift. They used to cross the sky at 30 to 120 m/s.

3.2 changes the preset editor to look and work like the settings menu, and drops the New features page: its switches
now sit on the pages of the effects they belong to.

3.3 swaps the cloud looks for a smaller hand-picked set of eleven, and lets you pick the tonemapper by name.

3.4 adds an aurora, a fantasy night sky and sun glare (all off by default), fixes flickering sun shadows, and removes a
speed-up that could break first-person arm animations after using a door.

3.4.1 fixes a crash when the menu's Weathers page was drawn.

3.4.2 fixes the dithered grass, leaves and hair under DXVK, along with a few smaller problems.

3.5.0 adds mesh edge blending and forward shadows (both off by default) and a memory log for crash reports. It also
fixes the blood splash, occlusion flickering around lamps, and purple surfaces at night in PBR mode 0.

3.6.0 cuts the startup shader compile from about 5 minutes to about 12 seconds with an empty cache, shows the version at startup and refuses to run with NVHR. It also fixes rocks changing colour in PBR mode when they switch to LOD.

3.6.1 adds license terms for the NVGX name and for the art and documentation. No code changes.

3.7.0 adds Clouds, a new cloud renderer with a choice of looks (off by default), cloud and fog colour per location, and fixes for wire shadows and PBR gloss.

4.0.0 adds an optional DXVK build that NVGX runs compute versions of its effects on (with FFT ocean waves), plus contact shadows, a new motion blur, hair shading, distant foliage that stays full, flowing rivers and footprints on dirt. Water can reflect what's on screen instead of the game drawing the world twice (on through the Performance preset), and far sun shadows only rebuild when something changes. It also fixes rain puddles, wet skin, the flashlight beam, snow on water and the night rain flicker in Honest Hearts.

<a id="how-to-use-it"></a>
![How to use it](docs/images/headers/how-to-use-it.png)

The [user guide](docs/USER_GUIDE.md) covers every feature in plain language: what it does, where it is in the
menu, whether it's on by default, and how to make your own location, weather and time-of-day presets.

<a id="bugs-ideas-and-questions"></a>
![Bugs, ideas and questions](docs/images/headers/bugs-ideas-and-questions.png)

Bug reports, feature requests or anything else go to the Discord: https://discord.gg/sThTxBRNxm

<a id="31-against-441-and-boutique"></a>
![3.1 against 4.4.1 and Boutique](docs/images/headers/readme-31-against-441-and-boutique.png)

I ran the unmodified New Vegas Reloaded 4.4.1, the unmodified Boutique fork and a 3.1 development build on 4
Dec 2026: same save, settings toml and route, 3 rounds each, on a Ryzen 7 9800X3D and RX 7900 XTX at 2560x1440 with
native D3D9, A Blue Moon 2.0 and clear weather. Average FPS:

| Spot | Time | Original 4.4.1 | Boutique | 3.1 | 3.1 vs 4.4.1 | 3.1 vs Boutique |
|---|---|---|---|---|---|---|
| Mojave Outpost (save spot) | noon | 39.0 | 40.3 | 51.4 | +32% | +28% |
| Mojave Outpost (save spot) | night | 38.4 | 39.0 | 50.9 | +33% | +31% |
| Primm | noon | 29.6 | 31.7 | 42.2 | +43% | +33% |
| Primm | night | 30.5 | 31.4 | 43.1 | +41% | +37% |
| The Strip | noon | 70.3 | 75.7 | 87.0 | +24% | +15% |
| The Strip | night | 68.0 | 69.9 | 91.2 | +34% | +31% |
| Freeside street | noon | 53.9 | 51.9 | 64.4 | +19% | +24% |
| Freeside street | night | 51.1 | 53.8 | 66.0 | +29% | +23% |
| Camp Golf | noon | 40.2 | 43.3 | 52.8 | +31% | +22% |
| Camp Golf | night | 38.8 | 39.6 | 53.8 | +39% | +36% |
| Tops casino | - | 21.2 | 29.1 | 52.4 | +147% | +80% |
| Lucky 38 casino floor | - | 35.4 | 60.9 | 83.3 | +135% | +37% |

| Across all 12 tests | Original 4.4.1 | Boutique | 3.1 |
|---|---|---|---|
| Average FPS | 43.0 | 47.2 | 61.5 |
| Average 1% low FPS | 29.5 | 32.6 | 43.4 |
| NVR effects GPU time | 11.6 ms | 8.7 ms | 6.0 ms |
| Tests averaging 60 FPS or more | 2 | 3 | 5 |

3.1 was fastest in all 12 tests, about 43% over 4.4.1 and 30% over Boutique on average. Outdoors the main saving is in
the shadow maps (1.9 ms of GPU time against 5.0 ms in the other two). In the casinos, 4.4.1 spent 14 to 17 ms of CPU time
in NVR and 3.1 under 2 ms. It still doesn't hold 60 FPS everywhere on this PC: Primm sits around 42 FPS.

In this test 3.1 ran with `PerformancePreset` (smaller, shorter sun and lamp shadows) and
`ParallaxLite` on, and it also ran effects the other two don't have, such as TAA, volumetric clouds and AmbientLight. I
didn't compare picture quality or measure how much of the lead each setting gives.

Other limits: one PC; no rain, snow or sandstorm; some 4.4.1 and Boutique rounds differ by up to 12.5 FPS at the same
spot; and the casino tests that switch effects on and off failed their own check, so there are no per-effect costs
indoors.

Every test, the frame breakdown and the per-effect costs are in the
[full benchmark sheet](https://docs.google.com/spreadsheets/d/1X1kpVNz7KsSDh5Qf9mscBJKJKhfQyhp85KJ4GzU_1-o/edit).

<a id="the-door-freeze-is-gone"></a>
![The door freeze is gone](docs/images/headers/the-door-freeze-is-gone.png)

This was the big one for me. Cartographer sets the graphics values with scripts every time you change cells, and each of those
calls rebuilt the whole settings table. On my setup at Mojave Outpost that was 95 rebuilds per door, over a full second of frozen
game!

Now script calls get batched into one rebuild per frame, and better still, Cartographer's job is built right into the DLL.
Location presets get applied during the loading screen instead of after you're already standing in the room.

| | Before | After |
|---|---|---|
| Script settings calls (`BatchScriptSettings`) | 95 reloads, 1060-1100 ms, worst frame ~1100 ms | 1 reload, 11-13 ms, worst frame 45-52 ms |
| Built-in Locations (no Cartographer.esp) | worst frame 45-52 ms | worst frame ~34 ms, no frame over 50 ms |
| Locations apply, faster lookups | 26.8 ms, worst frame at WastelandNV 222 ms | 7.7-12 ms, worst frame ~34 ms |

Your Cartographer preset mods (Mojave Nights NVR and friends) keep working, since the DLL reads the same
`Data\Config\Cartographer` files. Locations runs
automatically; if `Cartographer.esp` is enabled, NVGX leaves locations to it, so disable the ESP. More on that in
[docs/REQUIREMENTS.md](docs/REQUIREMENTS.md).

<a id="faster-frames"></a>
![Faster frames](docs/images/headers/faster-frames.png)

Most of the per-frame savings come from the base NVGX is built on (see [Credits](#credits-and-license)): effects chain
into each other without copying the whole frame after each one, the depth buffer is slimmer, ambient occlusion and god
rays get their own small buffers, and lamp shadows skip cube map sides nobody can see.

On top of that I added a few sun shadow tricks. `PartialShadowAtlasUpdate` and `SharedShadowWalk` are always on. `SpreadLod` spreads the far shadow update out so you don't get a spike every 4th frame, and it comes
with the preset. I haven't measured them one by one yet, so I'm not putting numbers on them.

And the preset: on my RX 7900 XTX it took the extender's own GPU time from about **6.2 to 4.0 ms** per frame in the Wasteland. That's
one card in one area, so if you benchmark it on yours, I'd love to see the results!

New in 1.2, measured on my RX 7900 XTX with DXVK in the Wasteland (Mojave Outpost), flipping one setting on and off in
the same spot:

| | Off | On |
|---|---|---|
| Built-in occlusion culling | 22.00 ms (45.5 FPS) | 19.68 ms (50.8 FPS), about +12% FPS |
| Terrain `SkipEmptyLayers` | 21.74 ms | 21.57 ms, -0.18 ms |
| `IsoHeightTaps` | 18.37 ms | 18.64 ms, no measurable gain |
| `ParallaxLite` | 19.45 ms | 19.36 ms, about -0.1 ms (noise level) |
| `HiddenObjectCulling` | | no measurable difference outdoors |

**Your mileage may vary.** I tested these quickly, in one or two spots, on one PC, not across lots of cells. How much you
get depends on the cell, your GPU and CPU and your settings, and some of these didn't show a gain where I tested them.
Interiors and the Strip/Freeside weren't measured for the 1.2 features at all.

Everything I've measured, with where and how, lives in [docs/OPTIMIZATIONS.md](docs/OPTIMIZATIONS.md). If I didn't
measure something, it says so.

<a id="dxvk-optional-but-wow"></a>
![DXVK (optional, but wow)](docs/images/headers/dxvk-optional-but-wow.png)

Honestly, the biggest jump on my PC wasn't the graphics extender at all. Swapping AMD's D3D9 driver for DXVK took me from 52-56 FPS to about
130 in the same build, because the native driver was choking on draw calls. The extender's own passes cost 2.4-4 ms either way.

It's included in [`DXVK (optional)/`](DXVK%20(optional)): DXVK 3.2.1-nvgx, with its license and the patches. It stops
grass, leaves, hair and fences turning into a dithered see-through pattern, and NVGX runs faster compute versions of
several effects on it (and the FFT ocean waves). NVGX recognizes the build, so there's nothing to set. You need a GPU
with Vulkan 1.3, and I've only tried it on my AMD card. If the game won't start or something looks off, delete the two
files and you're back to normal.

My `dxvk.conf` makes the launcher report the same AMD GPU as the game. DXVK only does that for `FalloutNV.exe` on its own,
so the launcher saw your real card and could pick different settings.

<a id="install"></a>
![Install](docs/images/headers/install.png)

> **Don't use NVGX together with New Vegas Reloaded or Vegas Shaders.** Run one graphics extender at a time. NVGX
> replaces both, and your presets for them keep working. If NVGX finds one of them installed, it shows a message and
> closes the game until you disable one of them.

**You need:** Fallout: New Vegas 1.4.0.525 (the normal Steam or GOG version, 4GB patched), xNVSE and Vanilla Plus Terrain. The
[requirements page](docs/REQUIREMENTS.md) lists the rest.

![Compatibility](docs/images/headers/compatibility.png)

- **Works with** Tale of Two Wastelands.
- **Works with** the presets you already have for New Vegas Reloaded or Vegas Shaders. NVGX reads the same settings files.
- **Tested with** the [805 mods](docs/TESTED_MODS.md) in A Blue Moon 2.0.
- **Doesn't work with** the New Vegas Reloaded or Vegas Shaders plugins themselves. Disable them, NVGX replaces them. If one
  is still installed, NVGX shows a message and closes the game.
- **Doesn't work with** NV Forever. NVGX is a 32-bit DLL for the normal 32-bit game, and NV Forever is 64-bit, so it
  can't load there.
- **Doesn't work with** NVAC (New Vegas Anti-Crash, `nvac.dll`). Disable it. If it is still installed, NVGX shows a
  message and closes the game.

**Download:** from the [Files tab on Nexus](https://www.nexusmods.com/newvegas/mods/100877?tab=files). The main file,
`NVGX-New-Vegas-Graphics-Extender-vX.Y.Z.zip`, is the whole mod. The preset converter and DXVK zips are optional extras.

### Mod Organizer 2 (recommended)

Don't unzip anything yourself, MO2 does it.

> **Updating, or your settings are inside your old graphics mod?** Read [Keeping your settings](#keeping-your-settings) first.

1. In MO2's left list, **untick** any other graphics extender and any older NVGX. NVGX replaces them.
2. Click **Install a new mod from an archive** at the top left (or press `Ctrl+M`) and pick the zip.
3. Name it `NVGX` and click **OK**. If MO2 shows you the contents, `nvse`, `Shaders` and `Textures` belong at the top
   level, so leave them as they are.
4. **Tick the box** next to `NVGX` to turn it on.
5. Drag `NVGX` to where your old graphics mod sat in the left list. Preset mods go **below** it, so their files win.
6. Start the game from MO2 through **NVSE**, the way you normally do.
7. **Wait.** The first start can take 3 minutes or more (see [First start](#first-start)).
8. In game, press **End**. If the NVGX menu opens, you're done.

On a new install the game creates your settings file, `NewVegasReloaded.dll.toml`, and MO2 usually puts it in
**Overwrite**. That's normal.

### Vortex or manual install

- **Vortex:** use **Install From File**, pick the zip, then enable and deploy it. Disable any other graphics extender and
  older NVGX versions.
- **Manual:** back up your settings, remove your old graphics extender files, then unzip into the game's `Data` folder. Afterwards you
  should have `Data\nvse\Plugins\NVGX.dll`.

### First start

NVGX compiles all its shaders the first time, which can take 3 minutes or more before the main menu shows up. **The
game isn't frozen, so let it finish.** Later starts are normal speed. An update makes it compile again, and so does
changing a setting that alters shader code (PBR mode, Terrain blending or variation, Physical sky, Skin shader, Sunlight
through grass, Rain wetness on people, Blood on your weapon and hands).

**End** opens the settings menu and **Delete** opens the Locations window. You can change both on the menu's Keybinds
page.

### Keeping your settings

There is nothing to rename. NVGX uses the same `NewVegasReloaded.dll.toml` and the
same `Data\Shaders\NewVegasReloaded` folder, so your settings, preset mods and shader addons keep working. The zip has
no toml, so it won't overwrite yours.

**On MO2**, your settings can live inside the old mod's folder, where unticking or replacing that mod loses them. Before
you do either:

1. Right-click the old mod and choose **Open in Explorer**.
2. Look for `nvse\Plugins\NewVegasReloaded.dll.toml` (your settings) and `Config\Cartographer` (location presets).
3. If they're there, copy them somewhere safe. After installing NVGX, right-click it, choose **Open in Explorer** and
   copy them into the same places.

Files that are in **Overwrite** instead can stay there. They keep working.

### Updating NVGX on MO2

1. Copy your settings out of the `NVGX` mod folder, as described above.
2. Install the new zip, name it `NVGX` again and choose **Replace** when MO2 asks. This removes the old files.
3. Copy your settings back and check that the mod is still ticked.

The old compiled shaders are cleared automatically, so the next start is slow once.

### DXVK (optional)

DXVK does **not** go in MO2 or Vortex. Download the DXVK zip from the same release and copy `d3d9.dll` and `dxvk.conf`
next to `FalloutNV.exe`, in the folder the game really runs from (many modlists use their own "Stock Game" folder). To
remove it, delete those two files.

### If something goes wrong

- **NVGX shows a message and closes the game:** another graphics extender is still active, so disable that mod. Keep
  the small `NewVegasReloaded.dll` that comes with NVGX. Some mods look for that file name to find NVGX.
- **A popup says the defaults toml or shader folder is missing:** only part of the zip got installed. Install it again.
- **The game won't reach the main menu:** send me `NVGX.log` and your `CrashLogger.log`. The startup log is on by default, and the
  last `[Startup]` line shows where it stopped. If there are no `[Startup]` lines, set `StartupLog = true` under
  `[_Main.Main.Profiler]` in `NewVegasReloaded.dll.toml` and start again.
- **The picture looks wrong after an update:** delete `Data\Shaders\NewVegasReloaded\Shaders\Cache` and
  `Data\Shaders\NewVegasReloaded\Effects\Cache`. On MO2 look in both **Overwrite** and the `NVGX` mod folder.
- **The performance preset isn't kicking in:** an earlier NVGX build may have saved `PerformancePreset = false` in your
  toml. Turn it on in the menu and it sticks.
- **Can I run it next to another graphics extender?** No. NVGX replaces it.

<a id="compile-it-yourself"></a>
![Compile it yourself](docs/images/headers/compile-it-yourself.png)

You'll want Windows, Visual Studio 2019 (Build Tools is fine) with the C++ x86 toolset and Windows SDK, and git. Run these
from a "Developer Command Prompt for VS 2019":

```powershell
git clone --recurse-submodules https://github.com/Jyggalag999/NVGX.git
cd NVGX
msbuild TESReloaded.sln -t:Restore -p:RestorePackagesConfig=true
msbuild TESReloaded.sln -target:NewVegasReloaded /property:Configuration=Release /property:Platform=x86 -m
```

The first msbuild line grabs the D3DX9 NuGet package, and `toml11` comes in as a submodule. You end up with
`NewVegasReloaded\Release\NVGX.dll` and `NVGXCompat\Release\NewVegasReloaded.dll` (the project and folder keep the
upstream name). The defaults file is `resource\NewVegasReloaded.dll.defaults.toml`, and
`build.bat "NewVegasReloaded" "C:/DeployFolder/"` does the build and copies everything to a folder for you.

<a id="credits-and-license"></a>
![Credits and license](docs/images/headers/credits-and-license.png)

NVGX started as a fork of the New Vegas Reloaded graphics extender and has since grown into its own thing. By default it
puts performance first: it cuts overhead, and you may see a slight drop in visual quality in exchange. That trade is
configurable. It also adds new looks and tools. Most of them stay off until you switch them on; the snow
effects are on by default and only show while it snows. Up to 2.1 it was
called "Jyggs NVR Unofficial Vibecode Slop (Optimization Edition)".

> **Unofficial build.** NVGX is based on New Vegas Reloaded / TESReloaded by Alessio Tamburini (Alenet), Llde, the NVR
> team and contributors. It is not made, endorsed or supported by them, so please
> don't ask for help with it in the official NVR channels (Discord, Nexus, wiki or the upstream issue trackers). Open an
> issue here instead.

All the real heavy lifting is theirs: New Vegas Reloaded / TESReloaded by Alessio Tamburini (Alenet), maintained by Llde,
with the NVR team and everyone in [License.md](License.md), and the 4.4.1 release by pr0bability. The performance base is
CountessAshe and Winston's Boutique fork, itself a port of
[NVR UNOFFICIAL Optimized](https://github.com/adeesababa/NVR-Unofficial-Optimized) by Winston (adeesababa). [WallSoGB](https://github.com/WallSoGB)'s
IDA database made the engine digging possible. [DXVK](https://github.com/doitsujin/dxvk) is by Philip Rebohle and
contributors (zlib/libpng license, see `DXVK (optional)/LICENSE-DXVK.txt`). Most of the 2.0 looks come from the NVR fork
NVR Unofficial Optimized (p84) and from [Vegas Shaders](https://github.com/adeesababa/VegasShaders), both by Winston
(adeesababa), an absolute based badass. The lightning bolts are made from the Resource Boy
lightning pack, and the thunder, wind and snow step sounds are CC0 recordings; the details are in
[THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt). Dear ImGui, toml11 and the rest of `lib/` keep their own licenses.

Some cloud maps are derived from NASA MODIS imagery, obtained through NASA's Global Imagery Browse Services (GIBS).

Thanks to Sneeze for the textures he has provided for NVGX.

Same license as the original: GPL-3.0 with the extra terms in [License.md](License.md), provided as is. Builds have to keep
a custom name and can't be sold. The NVGX name and branding are covered by [NAME-AND-BRANDING-TERMS.md](NAME-AND-BRANDING-TERMS.md): forks can't use the name or claim to be official. The art and documentation are separate from the code and licensed CC BY-NC-ND 4.0 ([ASSETS-LICENSE.md](ASSETS-LICENSE.md)).

The original NVR 4.4.1 / Boutique readme is still here: [docs/README-NVR-441-and-Boutique.md](docs/README-NVR-441-and-Boutique.md).
