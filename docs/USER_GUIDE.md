<a id="user-guide"></a>
![User guide](images/headers/guide-user-guide.png)

This is the plain-language guide to NVGX (New Vegas Graphics Extender): what each feature
does, where it lives in the menu, whether it's on out of the box, and how to use it when you're making your own
presets. You don't need to read code for any of it.

If you only want the short version: install it and play. The defaults put performance first, so you get better FPS and
may see slightly lower visual quality, mostly in shadows. You can change that on the Performance page. Most of the new
looks are off until you switch them on.

<a id="index"></a>
![Index](images/headers/guide-index.png)

1. [The basics](#1-the-basics)
   - [First launch](#first-launch)
   - [Updating](#updating)
   - [Old presets and the converter](#old-presets-and-the-converter)
   - [Opening the menu and saving](#opening-the-menu-and-saving)
   - [How the menu is laid out](#how-the-menu-is-laid-out)
   - [Your settings file](#your-settings-file)
   - [The Stock NVR switch](#the-stock-nvr-switch)
   - [What's on and off by default](#whats-on-and-off-by-default)
2. [Menu tools](#2-menu-tools)
   - [See-through edit mode](#see-through-edit-mode)
   - [Keybinds page](#keybinds-page)
   - [Style page](#style-page)
3. [Performance](#3-performance)
   - [Performance preset](#performance-preset)
   - [Speed-ups](#speed-ups)
   - [Speed-ups that change the picture a little](#speed-ups-that-change-the-picture-a-little)
   - [Occlusion culling](#occlusion-culling)
   - [Profiler and logs](#profiler-and-logs)
   - [Memory log](#memory-log)
   - [Profile CSV](#profile-csv)
4. [Locations (built-in Cartographer)](#4-locations-built-in-cartographer)
   - [When it runs](#when-it-runs)
   - [How a preset gets picked](#how-a-preset-gets-picked)
   - [The Locations window](#the-locations-window)
   - [Preset editor](#preset-editor)
5. [Weather presets and time of day](#5-weather-presets-and-time-of-day)
   - [Weather page](#weather-page)
   - [Weather presets](#weather-presets)
   - [Time slots (Dawn, Day, Dusk, Night)](#time-slots-dawn-day-dusk-night)
   - [Time slots for a location](#time-slots-for-a-location)
   - [Forcing weather](#forcing-weather)
6. [Sky and sun](#6-sky-and-sun)
   - [Sky colours](#sky-colours)
   - [Sky tint](#sky-tint)
   - [Physical sky](#physical-sky)
   - [Sky dither](#sky-dither)
   - [Sun page and smooth sun shadows](#sun-page-and-smooth-sun-shadows)
   - [Sun glare](#sun-glare)
   - [Aurora](#aurora)
   - [Fantasy night sky](#fantasy-night-sky)
7. [Clouds and storms](#7-clouds-and-storms)
   - [Volumetric clouds](#volumetric-clouds)
   - [Cloud looks](#cloud-looks)
   - [A second, higher cloud layer](#a-second-higher-cloud-layer)
   - [Cloud shadows and reflections](#cloud-shadows-and-reflections)
   - [Lightning](#lightning)
   - [Lightning colours](#lightning-colours)
   - [Sandstorm](#sandstorm)
   - [Sand piling up](#sand-piling-up)
   - [Storm sounds](#storm-sounds)
8. [Rain, snow and ice](#8-rain-snow-and-ice)
   - [Wet surfaces and puddles](#wet-surfaces-and-puddles)
   - [Snow detection](#snow-detection)
   - [Snow on the ground](#snow-on-the-ground)
   - [Deep snow trails](#deep-snow-trails)
   - [Snow on the lens](#snow-on-the-lens)
   - [Icy water](#icy-water)
   - [Blood in snow and puddles](#blood-in-snow-and-puddles)
   - [Rain wetness on people](#rain-wetness-on-people)
9. [Light, fog and atmosphere](#9-light-fog-and-atmosphere)
   - [Shadows and ambient occlusion](#shadows-and-ambient-occlusion)
   - [Forward sun shadows](#forward-sun-shadows)
   - [Volumetric fog and the modern fog model](#volumetric-fog-and-the-modern-fog-model)
   - [Volumetric light](#volumetric-light)
   - [Cloud shafts and god rays](#cloud-shafts-and-god-rays)
   - [Mist pockets](#mist-pockets)
   - [Ambient light](#ambient-light)
   - [Heat haze](#heat-haze)
   - [Bloom look](#bloom-look)
   - [Desert haze preset](#desert-haze-preset)
10. [Colour and tone](#10-colour-and-tone)
   - [LUT colour grading](#lut-colour-grading)
   - [Tonemapping additions](#tonemapping-additions)
   - [Temporal anti-aliasing (TAA)](#temporal-anti-aliasing-taa)
   - [Anisotropic filtering](#anisotropic-filtering)
11. [Ground, characters and materials](#11-ground-characters-and-materials)
    - [Terrain variation and blending](#terrain-variation-and-blending)
    - [Mesh edge blending](#mesh-edge-blending)
    - [PBR modes](#pbr-modes)
    - [Sunlight through grass](#sunlight-through-grass)
    - [Skin shader](#skin-shader)
    - [Blood on your weapon and hands](#blood-on-your-weapon-and-hands)
    - [Blood on the screen](#blood-on-the-screen)
12. [Weapon scopes](#12-weapon-scopes)
    - [B42 Optics scopes](#b42-optics-scopes)
13. [Making presets: a walkthrough](#13-making-presets-a-walkthrough)
14. [Troubleshooting](#14-troubleshooting)
15. [Bug reports, ideas and help](#15-bug-reports-ideas-and-help)

<a id="1-the-basics"></a>
![1. The basics](images/headers/guide-1-the-basics.png)

### First launch

**The first launch is slow.** The first time you start the game (and after an update that changes shaders), NVGX compiles
all its shaders, which can take 3 minutes or more before the main menu shows up. The game isn't frozen, so let it
finish. A black screen with a progress bar and a shader count shows how far it is. Later launches load the saved
shaders and start at normal speed. Changing a setting that alters shader
code (PBR mode, Terrain blending or variation, Physical sky, Skin shader, Sunlight through grass, Rain wetness on
people, Blood on your weapon and hands) compiles the affected shaders again on the next start.

**NVAC doesn't work with NVGX.** If New Vegas Anti-Crash (`Data\NVSE\Plugins\nvac.dll`) is installed, NVGX shows a
message and closes the game. Disable or remove NVAC before you start.

### Updating

You don't need to clear the shader cache yourself anymore. The first time you start the game with a new version, the
DLL deletes the old compiled shaders and compiles them again, so that launch is slow once (see First launch; automatic
clearing is not yet confirmed in game). If
something still looks off after an update, deleting the two `Cache` folders by hand still works:
`Data\Shaders\NewVegasReloaded\Shaders\Cache` and `Data\Shaders\NewVegasReloaded\Effects\Cache`. On MO2 they
usually sit in Overwrite or inside the NVGX mod folder, so check both. After the first launch NVGX skips re-reading a shader when
its file size and modified time are the same as last time, so a shader file swapped in with the same size and an old date (for example
restored from an archive) is not noticed: delete the two `Cache` folders then. Keep your own `NewVegasReloaded.dll.toml` when you update (see Your settings file).

### Old presets and the converter

Presets made for New Vegas Reloaded or an older NVGX work as they are. NVGX reads the old LUT and fog setting names
too. To bring a preset's files up to date anyway, use the preset converter (`NVGXPresetConverter.exe`, source in
`tools\PresetConvert`). Drag the preset's folder, archive or file onto it. It renames old settings, turns the ones
NVGX doesn't use into comments, and keeps each original file beside the new one with `.original` added. The
[preset converter guide](PRESET_CONVERTER.md) covers the details and how to undo a conversion.

### Opening the menu and saving

- **End** opens and closes the settings menu.
- **Delete** opens and closes the Locations window (preset manager).
- Changes show up right away, but they're only kept if you **save**: press **Enter** with the menu open, or click
  Save in the menu's top bar. If the settings file can't be written, the menu says so and your changes stay unsaved.
  Revert (top bar) throws away what you changed since the last save. Where Save writes
  is described under [Your settings file](#your-settings-file).
- All keys can be changed on the [Keybinds page](#keybinds-page).

You can type in the menu: the search box, number boxes and preset names all take keyboard input. While the menu is
open, script hotkeys are blocked, and keys that a script has disabled (such as 1 to 9) still work in the menu. (The
hotkey handling is not yet confirmed in game.)

### How the menu is laid out

- **Top bar**: search (finds any setting by name), Save and Revert.
- **Left sidebar**: every effect and setting group from your settings file (Shaders, Main, and so on), each with an
  on/off switch where it has one. At the bottom are the pinned pages: **Performance, Locations, Sun, Weather,
  Keybinds, Style**.
- Features this build adds sit with everything else, on the pages of the effects they belong to. A few on/off keys
  that have no section of their own are listed under **Switches** at the top of their effect's page. A **restart**
  badge marks the ones that need the game restarted.
- **SkyColors** in the Shaders list opens the Sky colours page.

Every number setting has a slider plus a box you can type an exact value into. Hover over anything for a tooltip
explaining it.

### Your settings file

Your settings live in `NewVegasReloaded.dll.toml` (in `Data\nvse\plugins`). The game creates it on first start
from `NewVegasReloaded.dll.defaults.toml`. A toml you already have, from an older version of NVGX or a preset mod, works as it is. When you update the build, keep your own toml: new settings get their
default automatically, and nothing you set gets overwritten.

**Where Save writes.** When location presets apply where you are, a change to a shader setting is saved into a
preset `.ini`, and the top bar shows which one before you press Save (for example `Save -> Default.ini`).

- A setting a preset already sets goes into the preset its value comes from. If a weather preset and a location
  preset both set it, the weather preset gets it.
- A shader setting that no active preset sets goes into the most specific preset for the place.
- With no preset active, and for menu colours, keys and general settings, it goes into your settings file.
- A value that came from a preset and that you didn't change is never copied into your settings file.

If only `Default.ini` applies, an edit made in one place changes every place that uses it.

### The Stock NVR switch

`Compat.OriginalBehaviour` (Main > Main) forces off every feature and performance change
this build adds, whatever their own switches say. Use it to compare against the plain picture or to rule NVGX's additions out
when something looks wrong. Restart the game after flipping it to be safe.

### What's on and off by default

**On by default, for speed**: all the speed-ups, occlusion culling, batched script
settings.

**On by default, only while it rains or snows**: wet surfaces and puddles, snow detection, falling snow, snow on
the ground with drifts and footprints, and snow on the lens (see [section 8](#8-rain-snow-and-ice)).

**On by default, changes the picture slightly**: the Performance preset (shorter, softer sun and lamp shadows),
IsoHeightTaps, ParallaxLite, HiddenObjectCulling. Switch them off on the Performance page if you want full quality. Smooth sun shadows are on too.

**On by default**: sun shadows, contact shadows, indoor lamp shadows and ambient occlusion (see
[Shadows and ambient occlusion](#shadows-and-ambient-occlusion)), and Locations (built-in Cartographer), which only
changes anything where preset files apply.

**Off by default**: the new looks in this guide, including weather presets, time slots, sky colours, sky tint,
physical sky, volumetric clouds and everything built on them, lightning, the modern fog model, mist, volumetric light,
ambient light, forward sun shadows, mesh edge blending, heat haze, bloom look, sandstorm, sand piling, storm sounds,
blood stains, blood on your weapon, blood on the screen, rain
wetness on people, the skin shader, sunlight through grass, deep snow trails, icy water, TAA, LUT, terrain
variation/blending and the PBR modes.

A line saying *Not yet confirmed in game* means that feature is in the build but nobody has signed off on how it
looks or works while playing. Try it, and please report what you see (see [section 15](#15-bug-reports-ideas-and-help)).

<a id="2-menu-tools"></a>
![2. Menu tools](images/headers/guide-2-menu-tools.png)

### See-through edit mode

**Where:** press **Home** while the menu is open. **Default:** available, opacity 0.1.

The menu's backgrounds turn almost clear so you can watch the picture change while you drag sliders. Text and
controls stay solid with a dark shadow so they're readable over a bright sky. Press Home again to go back. The
opacity is `EditOpacity` on the Style page.

**Use it for:** tuning colours, fog or sky without closing the menu after every change.

### Keybinds page

**Where:** sidebar, Keybinds.

Rebind any hotkey (menu, Locations window, save, see-through mode, screenshot, occlusion toggle and so on). Click a
binding, press the new key. Clear removes it, Reset goes back to the default. You get a warning when two actions
share a key.

### Style page

**Where:** sidebar, Style.

The menu, the Locations window, the main menu load line and the shader compile screen use a western look: the Rye
font, gold-edged buttons, star check marks and matching scroll bars.

Pick your own colours: accent (checkmarks, sliders, highlights and the menu title), background, panels, input
fields and text, plus the mouse cursor colour. Changes show live.

- **Plain body font** (off): body text in a plain font. Titles, buttons and tabs stay in Rye.
- **Reset to western** puts the western colours back. **Black & blue** brings back the old ones.

If your settings file still holds the old black and blue defaults, you now see the western colours. Colours you
changed yourself are kept.

<a id="3-performance"></a>
![3. Performance](images/headers/guide-3-performance.png)

### Performance preset

**Where:** Performance page, `PerformancePreset`. **Default: on.**

Trades a little shadow quality for about 2 ms per frame: sun shadows reach a bit less far and are slightly softer,
fewer tiny objects cast them, and lamp shadows are trimmed the same way. It never touches your own toml values;
the preset's values sit on top while it's on.

Rows the preset controls show a **PRESET** badge. You can still edit them: your edit is saved under
`_Preset.Performance` in your toml, and Reset takes the row back to the preset's value. Turn the preset off and
you're back to your own values.

### Speed-ups

**Where:** Performance page. **Default: all on.**

These cut wasted work out of rendering. You
normally never need to touch them; they're switchable only so you can rule them out if something looks off.

| Setting | What it does |
|---|---|
| FrameChain | Effects pass the image along instead of copying the whole frame after each one. |
| ChainUsesGameTexture | Reuses the game's own HDR image as one of the working buffers (one copy fewer). |
| SlimDepthBuffer | Stores depth more compactly so effects read half as much. Restart to change. |
| DedicatedAO | Ambient occlusion gets its own small buffers and does both passes in one. |
| CompositeFog | Sun-shadow and AO blending happen inside the fog pass, two passes fewer. |
| MergedPointShadows | All twelve lamp shadows are worked out in one pass. |
| CubeMapFaceCulling | Lamp shadow maps skip objects that can't reach a given side. |
| SkipUnusedCubeMap | The 12th lamp shadow map, which nothing reads, isn't drawn. |
| CubeMapCameraCulling | Lamp shadow map sides no pixel on screen can see aren't drawn. |
| PartialShadowAtlasUpdate | On frames where the far sun shadow isn't redrawn, it isn't re-processed either. |
| SharedShadowWalk | Sun shadow cascades share one pass over the scene. |
| BatchScriptSettings | Scripts that set lots of graphics values on a cell change cost one settings rebuild per frame instead of one per value. This is what fixed the door freeze. |
| DedicatedGodRays | God rays get their own half-size buffers, no copies. |
| SkipEmptyLayers | Terrain texture layers that add nothing are skipped. |
| SkipRedundantConstants | Skips sending shader values the GPU already has. Measured at +3 FPS at the Mojave Outpost, +8 on the Strip and +6 in the Tops. Turn it off if anything ever renders wrong. |

### Speed-ups that change the picture a little

**Where:** Performance page.

| Setting | Default | What it does |
|---|---|---|
| IsoHeightTaps | on | Cheaper terrain parallax lookups. Slightly more shimmer at grazing angles. |
| ParallaxLite | on | Fewer parallax steps and shadow samples on terrain and objects. |
| HiddenObjectCulling | on | Skips extra lamp passes for objects that weren't visible a few frames ago. They can show up a frame or two late when you spin around fast. |
| PortalLightPriority | off | In interiors, shadow-casting lamp slots go to lamps in rooms you can actually see. |
| PortalCullUnshadowed | off | Needs PortalLightPriority. Lamps behind walls also drop out of the unshadowed lights. |
| StaggeredSunShadows | off | Redraws the middle and far sun shadows less often. Distant shadows can lag behind. |
| No parallax shadows at night (`ShadowsAtNight` on Shaders > Terrain, Parallax) | off | Drops parallax self-shadows in the dark for about 1 ms back at night. On means `ShadowsAtNight` is false. |

### Occlusion culling

**Where:** sidebar, Main > Main > Occlusion. **Default: on.**

Built in from Conor's Occlusion Culling plugin, so you don't need that plugin separately (don't run both). Objects,
land, grass, trees, NPCs and doors that are completely hidden behind something else aren't drawn. Objects that
carry particle effects (dust, smoke) are never hidden, so they don't blink (this particle rule is not yet confirmed
in game). About +12% FPS where it was measured.

`MaxQueriesPerFrame` and `MaxAnswerAge` tune how fast it reacts. `AnimThrottle` (off) updates the bones of
far-away hidden NPCs every other frame.
`Governor` (off) switches culling off in places where it clearly makes frames longer.
`TerrainLOD` (off) also culls distant terrain. It is off because far terrain could flicker.

### Profiler and logs

**Where:** sidebar, Main > Main > Profiler. **Default: off**, except `StartupLog` and `MemoryLog`.

- `Enabled`: writes the GPU cost of every effect and shadow pass to `NVGX.log` every few seconds.
- `WorldBreakdown`: adds a per-category split (terrain, objects, grass, water and so on).
- `CellChangeTiming`: logs how the 300 frames after each cell change went.
- `StartupLog` (on by default): logs every startup step, your Windows, game and DXVK versions and the loaded plugin DLLs.

### Memory log

**Where:** Main > Main > Profiler, `MemoryLog`. **Default: on.**

New Vegas is a 32-bit game, so it can only use 4 GB of memory, and running out is a common cause of crashes. With this
on, `NVGX.log` gets `[Mem]` lines that show how much of those 4 GB is used, how much is free, the largest free block
left and how much NVGX itself holds. A line is written at startup, on every cell change, every `MemoryLogSeconds`
(60 by default; 0 writes only at startup, cell changes and low memory) and whenever memory runs low.

You don't need to do anything with it while playing. If the game crashes, send `NVGX.log` along with your crash log:
the last `[Mem]` lines show whether memory ran out. The profiler doesn't have to be on for this.

### Profile CSV

**Where:** Main > Main > Profiler, `Csv`. **Default: off.** The profiler (`Enabled`) has to be on.

Every profiler report is also added to `NVGX.profile.csv` next to `NVGX.log`, one row per number: frame times,
hitches, whether the frame was waiting on the CPU or the GPU, memory, and the cost of each effect. Each session starts
with your GPU, CPU, RAM and resolution. Open it in Excel and filter by section to compare settings or builds, or attach
it to a performance report.

<a id="4-locations-built-in-cartographer"></a>
![4. Locations (built-in Cartographer)](images/headers/guide-4-locations-built-in-cartographer.png)

This is Cartographer's job done inside the DLL: different graphics settings per cell, worldspace and weather, applied
during the loading screen instead of after you arrive. It reads the same files Cartographer does
(`Data\Config\Cartographer\`), so Cartographer preset mods like Mojave Nights NVR keep working.

### When it runs

It runs on its own and has no switch. The one exception is `Cartographer.esp`: if it's enabled, NVGX leaves
locations to it and the menu tells you why. Disable the ESP to use the built-in version. Its settings are under
sidebar > Locations (or Main > Main > Locations).

You don't need Cartographer, JIP, JohnnyGuitar, ShowOff or the KEYWORDS framework for this. Keywords in
`Data\KEYWORDS\*.ini` are read directly. With no preset mod installed at all, it still works: the preset editor
creates the folders and files the first time you save.

Other settings on that page:
- `BlendSeconds`: how long values take to blend when presets change without a load (menu edits, reload). 0 = instant.
- `BlendHz`: how often a blend writes values per second.
- `PresetEditor`: shows the Presets tab in the Locations window.

### How a preset gets picked

Presets are plain `.ini` files in `Data\Config\Cartographer\NVRPresets\` (plus `LightingPresets`, `FogPresets` and
`GameSettingsPresets` for the other features). Each preset only lists the settings it wants to change.

For the cell you're in, presets are stacked in this order, and **later ones win** when they set the same value:

1. The default: `Exterior` or `Interior` from `NVR.ini`.
2. Presets given by the cell's keywords (from `Data\KEYWORDS`).
3. Overrides listed for that exact cell or worldspace in `NVR.ini` `[Overrides]`.
4. Weather presets (outside only, see [section 5](#weather-presets)).
5. Time-slot presets (see [Time slots](#time-slots-dawn-day-dusk-night)).

**Companion presets:** a preset named `Name+Anything` always comes along right after `Name`, wherever `Name` is
used. Handy for splitting a big preset into parts.

When no preset sets a value any more (you walk from a preset area to one without), your own value from the toml
comes back.

### The Locations window

**Where:** press **Delete**.

- **Current location** tab: where you are, its keywords, which preset files decide it, and what each feature
  ended up applying. Each file has an Open button that jumps to it in the editor.
- **Presets** tab: the preset manager (below).
- **Reload**: re-reads all preset files from disk, so you can edit them in a text editor and see the result
  without restarting.
  Use it for files changed outside the menu. If you have unsaved edits, it asks before dropping them.

### Preset editor

**Where:** Locations window > Presets. **Default: shown** (`PresetEditor`).

Pick a preset type and then a preset in the list. A graphics preset opens in the same layout as the settings menu: the
effect list on the left, the sliders and switches of the picked effect on the right. What you change goes into the
preset file, not into your settings file.

- A setting the preset sets has a dot and a **Remove** button. The others are faded, show the value in the game right
  now and have an **Add** button. Changing a faded one adds it too.
- Effects the preset touches are highlighted in the list, with the number of keys. Their on/off switches work the
  same way: faded means the preset leaves the effect alone.
- **Add all on this page** puts every setting of the effect into the preset with its current value. This is the
  easiest way to start a preset: set things up in the settings menu, then add them here.
- **All keys in the file** (bottom of the list) shows the file as keys and values, for adding or removing any key or
  section, including ones no page shows.
- Hover over a setting to see its description and the value in the game now.
- Changes show in the game at once when the preset is active where you are. If it isn't, the page says so: force its
  weather or go to its location to see them.
- Press **Save** to write the file. **Revert** drops unsaved edits and puts the file's values back.
- **< Presets** goes back to the list. **Duplicate** and **Delete** are at the top (deleted files are renamed to
  `.nvrdeleted`). New presets are made from the list.
- **Used by** lists every location that uses the preset, with a **Go** button that teleports you there.

The other files in the list (feature files, `Settings.ini` and the other preset types) open as tables of keys and
values.

<a id="5-weather-presets-and-time-of-day"></a>
![5. Weather presets and time of day](images/headers/guide-5-weather-presets-and-time-of-day.png)

### Weather page

**Where:** sidebar, Weather.

Everything about weathers in one place. Top: the current weather and shortcuts to the effects you'd usually set per
weather. **Weathers** tab: every weather in your load order on the left (filterable; the current one is
highlighted), and tools for the picked one on the right. **Settings** tab: the weather preset settings below.

- **Force this weather**: switches the sky to that weather right now, so you see what you're editing.
- **Save NVR preset for this weather**: writes `Weather_<weather ID>.ini` with the graphics values that differ from the
  presets below it.
- **Only in `<worldspace>`**: saves `Weather_<ID>@<worldspace>` instead, used only in that worldspace (rain in Zion
  can look different from rain in the Mojave).
- **Open preset**: opens the file in the preset editor.
- **Show current weather**: jumps to the weather you're standing in.
- **Dump weathers**: writes `Data\KEYWORDS\NVR_Weathers.ini` listing every weather, grouped by plugin. Re-running it
  only adds new ones and never touches your edits.

### Weather presets

**Where:** Weather page > Settings, `WeatherPresets.Enabled`. **Default: off.** Needs Locations, so `Cartographer.esp` must be disabled.

Outside, the graphics preset `Weather_<weather editor ID>` is added on top of the location presets, so it wins. The
values blend along with the game's own weather transition (`FollowGameTransition`, on), or over `BlendSeconds` if
you turn that off. On/off switches flip at the start of the blend.

**Use it for:** a darker, greyer picture in rain, stronger fog in a dust storm, warmer grading on clear days.

### Time slots (Dawn, Day, Dusk, Night)

**Where:** Weather page > Settings, `TimeSlots`. **Default: off.** Weather slot files need weather presets on; location slot files (below) do not.

With this on, graphics values also follow the time of day. You make presets named `Weather_<ID>_Dawn`, `_Day`, `_Dusk`
and `_Night` (plus `_Midday` and `_LateNight` if you set those slots), and values blend smoothly from the middle of
one slot to the middle of the next. A weather with no slot files looks exactly as if this were off.

Slot start hours are `DawnStart`, `DayStart`, `DuskStart` and `NightStart`. Left at -1 they follow the climate's
sunrise and sunset times. `MiddayStart` and `LateNightStart` add the optional extra slots.

**Saving a slot preset:** force the weather, pick a slot in the slot picker next to the Save button (the picture
shows that slot's values while the menu is open), change what you want, then Save. "Plain" saves the weather's
own file without a slot. "Time of day" is the normal view and has nothing to save.

#### Time slots for a location

Locations can have their own slots too. For a location preset called `MojaveExt`, make `MojaveExt_Dawn`,
`MojaveExt_Day`, `MojaveExt_Dusk` and `MojaveExt_Night` (plus `_Midday` and `_LateNight` if you set those slots).
Each file only needs the values that change. Use it for things like a pink 7 AM, a blue 10 AM and a warm 19:00 in
one place, without making a file for every weather.

- **Order:** a location slot file sits right above its own preset and under the weather presets. So
  `MojaveExt`, then `MojaveExt_Dawn`, then `Weather_<ID>`, then `Weather_<ID>_Dawn`. A weather that has its own files
  still wins, so a rainy dawn stays rainy.
- **Which presets get slots:** every preset that applies to the place: the default Exterior or Interior preset
  (`Interior_Night`), keyword and alias presets, and presets set under `[Overrides]`.
- **Interiors and no weather:** it works in interiors (`Casino_Dusk`) and with Weather presets turned off.
- **Same switch and hours:** it uses the same `TimeSlots` switch and slot hours as above. With `TimeSlots` off, or no
  slot files, the picture is exactly as before.
- **Reserved names:** a preset whose name ends in `_Dawn`, `_Day`, `_Midday`, `_Dusk`, `_Night` or `_LateNight` is
  treated as a slot file when `TimeSlots` is on. Don't use those endings for ordinary presets.

**Saving one:** press **Delete**, open the Locations window, Current location tab, "Time slots of this location".
Pick a slot (the picture shows that slot's values while the menu is open), change values on any effect page, then
press **Save slot preset**. It writes `<your location preset>_<slot>.ini` with only the values you changed (values
that come from weather presets are not copied in). The Open button jumps to the file. The picker is the same one
as on the weather page.

### Forcing weather

**Where:** Weather page.

- **Force rain** and **Force snow** switch to a rain or snow weather from your load order, so you can build presets
  without waiting for a storm.
- **Release** hands the weather back to the game. (Force rain and Force snow are not yet confirmed in game.)
- **Force sandstorm** is a checkbox that shows the [Sandstorm](#sandstorm) effect outdoors in any weather. The effect has to
  be switched on.

For rain there is also a console command: `NVRForceRain 1` starts it, `NVRForceRain 0` stops it (not yet confirmed in
game).

<a id="6-sky-and-sun"></a>
![6. Sky and sun](images/headers/guide-6-sky-and-sun.png)

### Sky colours

**Where:** Shaders > SkyColors. **Default: off** (the weather's colours are used).

Normally the weather decides the outdoor colours: sky, fog, ambient light, sunlight, sun disk, stars, horizon and
the vanilla cloud layers. Turn off **Use the weather's colours** and five time tables (Sunrise, Day, High noon,
Sunset, Night) decide them instead.

- **Strength** mixes the weather's colours (0) with the tables (1). 0.2 is a gentle nudge, 1 replaces them fully.
- **Copy from current weather** fills the tables from where you're standing, so nothing changes until you edit a
  colour. The first time you use the tables they're filled this way automatically.
- `KeepLightningFlash` keeps the weather's lightning flash on top.
- Everything follows the tables: vanilla and NVGX shaders, actors, grass, LOD, water, fog and clouds.
- The values blend through location, weather and time-slot presets like any other setting. For stormy colours in
  storms, put the tables in that weather's preset.

Interiors and underwater fog aren't affected, and lit windows at night still follow the weather.

**Use it for:** a signature sunset (pink, gold, violet) without editing weather records in xEdit.

### Sky tint

**Where:** Shaders > Sky, Switches > `SkyTint`; values on the same page (`TintDay`, `TintNight`). **Default: off.**

Multiplies the sky colour by day and by night. 1/1/1 is no change. `TintKeepsBrightness` (on) changes only the
colour, not how bright the sky is. Example: 0.85/1.0/1.1 makes a daytime sky bluer.

### Physical sky

**Where:** Shaders > Sky, Physical. **Default: off.** Restart needed.

The sky colour comes from an atmosphere model (deep blue overhead, pale horizon, glow around the sun, red and gold
sunsets) instead of the weather's painted gradient. `WeatherTint` keeps some of the weather's hue, `Haze` makes the
horizon paler and warmer, `Brightness` matches it to the game sky.

### Sky dither

**Where:** Shaders > SkyDither. **Default: off.** About 0.2 ms.

Adds fine noise to the sky so smooth gradients don't show bands.

### Sun page and smooth sun shadows

**Where:** sidebar, Sun.

- **Sun disk colour**: **Set manually (ignore weather)** forces the colour you pick, **Abide by weather** hands it
  back. **Tint disk with weather colour** makes the disk take the weather's own sun colour. Can be set per weather
  preset.
- **Smooth sun shadows** (on): sun shadows glide as the sun moves instead of stepping every few seconds.
  `SmoothingTime` (4 s) is how long they take to catch up; 0 gives the old behaviour.

### Sun glare

**Where:** Shaders > SunGlare. **Default: off.** New in 3.4 and not fully checked in game.

A soft glow round the sun, spikes like a camera aperture makes, a thin ring and faint lens ghosts when the sun is in
view outdoors. It takes the sun's colour and height, and hills, buildings and volumetric clouds hide it.

- `Intensity` sets the overall strength.
- `Glow`, `Starburst`, `Ring`, `Ghosts` and `Streak` set each part; 0 removes it. `Streak` (a horizontal blue line,
  as film lenses make) starts at 0.
- `Spikes`: how many spikes the starburst has.
- `WeatherGlare` (on): weaker in overcast, rain and dust.

Use it for a camera-like look. For screenshots, turn the parts up one at a time.

### Aurora

**Where:** Shaders > Aurora. **Default: off.** New in 3.4 and not fully checked in game.

Northern lights in the night sky: curtains of light behind the clouds, outdoors only. They fade out by dawn.

- **Colours**: your own, or a ready set (classic green, red storm, violet, ice blue, radioactive, shifting).
- `Intensity`, `Speed`: how bright and how fast.
- `Activity`: calm arcs at the low end, deep folds and bright rays at the high end. `Substorm` makes the activity rise
  and fall by itself.
- `Height`, `Thickness`, `BandScale`: where the curtains hang, how tall they are and how many there are.
- `GroundLight`: faint coloured light on the landscape.
- `WaterReflection` (on): shows in the water, if the Water shaders are on.
- `Steps`: smoother curtains for more GPU time.

Turn it on in a weather or night preset if you only want it now and then.

### Fantasy night sky

**Where:** Shaders > FantasySky. **Default: off.** New in 3.4 and not fully checked in game.

Replaces the night sky with nebulae, a galaxy band, coloured stars, two moons and now and then a shooting star. It
covers the game's own cloud layers at night; volumetric clouds still show.

- **Sky style**: nebulae in your two colours, galaxy core, violet void, ember storm, frozen light or radiation.
- `Brightness`, `Nebula`, `Stars`, `Galaxy`: strength of each part.
- `Rotation`: how fast the sky turns (1 is once a game day). `Speed`: how fast the gas moves.
- `Moons`, `MoonSize`: the two extra moons. `KeepMoon` (on) leaves the game's own moon showing.
- `WaterReflection` (on): shows in the water, if the Water shaders are on.

<a id="7-clouds-and-storms"></a>
![7. Clouds and storms](images/headers/guide-7-clouds-and-storms.png)

### Volumetric clouds

**Where:** Shaders > VolumetricClouds. **Default: off.** Experimental.

Real 3D clouds high above the ground in place of the game's flat cloud layers. They're lit by the sun and sky,
drift with the game's wind, follow the weather (fair, cloudy, rain, snow) and change smoothly when the weather does.
Rainy weathers get flat grey layers and dark storm skies.

The settings you'll touch most:
- `CoveragePleasant / Cloudy / Rainy / Snow`: how much sky is filled in each kind of weather.
- `CoverageScale`: more or less cloud than the weather gives, meant for presets.
- `MinSkyFill` (0.25): the least share of the sky that has cloud, so it is never empty. 0 allows a clear sky.
- `CloudBase`, `Thickness`, `Density`: height, depth and how solid they are.
- `SunStrength`, `AmbientStrength`, `Brightness`: how they're lit.
- `WeatherTint`: how much they take the weather's cloud colour (orange at sunset, grey overcast).
- `Resolution`: 0 is cheapest, 1 is sharper (restart needed).
- `GameTime` (on): clouds move by the game clock, so the same save shows the same sky.

### Cloud looks

**Where:** Shaders > VolumetricClouds, `LooksEnabled`. **Default: on** (once clouds are on).

There are eleven looks. Each weather picks a cloud sky from the library (`Textures\Effects\Clouds\CloudLooks.toml`): heaped clouds in fair
weather, layered grey in rain, and so on. The pick is the same every time for the same weather and time slot, and
every look in a weather's pool comes up once before any repeats. `LookChangeHours` changes the look during a long
weather, `ForceLook` shows one look by name (for screenshots), `CirrusStrength` adds thin high cirrus.

### A second, higher cloud layer

**Where:** Shaders > VolumetricClouds. **Default: off** (`MidStrength` 0). Needs volumetric clouds on.

*Not yet confirmed in game.*

Adds a thin layer of cloud between the main clouds and the high cirrus, as patches or in rows (a "mackerel sky").
It shows in the cloud looks that ask for it.

- `MidStrength`: how much of the layer you see. Start around 0.3.
- `MidBands`: 0 gives even clumps, 1 gives rows.
- `MidAltitude`, `MidSize`: how high it sits and how big the pattern is.
- `MidShadow`: how much it adds to the shadows on the ground.

There is also `MarchSpacing` (off) on the same page. If you see stepped layers where you look into a cloud, try 0.5.

### Cloud shadows and reflections

- `Shadows` (1.0): how much the clouds shade the ground. Only sunlight dims; lamps and ambient light don't.
- `WaterReflections` (1.0): the clouds show up in water reflections.

### Lightning

**Where:** Shaders > Lightning. **Default: off.**

Distant lightning strikes (2 km or further, never close) with ten kinds of bolt, the light they throw on the
ground and buildings, and thunder after the right sound delay. Storm cloud looks and rainy weathers bring them.

- `Rate`: how often strikes come.
- `Brightness`, `LightStrength`: how bright the bolt is and how much it lights the scene.
- `Thickness`: bolt thickness (1 = normal, 0.5 = half; not yet confirmed in game).
- `MinDistance`, `MaxDistance`: how near and far they land.
- `ThunderVolume`: thunder volume (needs the files in `Data\Sound\fx\NVR\Thunder`).
- `YieldToWeatherMods`: set to 1 if your weather mod (Nevada Skies and similar) brings its own lightning, so you
  don't get both.
- `ForceStrike`, `ForceStorm`: testing helpers that strike straight ahead so you can see it.

### Lightning colours

**Where:** Shaders > Lightning > Colour. **Default:** `Mode` 0, cold blue-white.

- `Mode` 0 keeps the white bolts, 1 takes the weather's own lightning colour, 2 picks one of four colours for each
  strike.
- `Colour1` to `Colour4` and `Weight1` to `Weight4`: the four colours and how often each comes up. A weight of 0
  leaves that colour out.
- `Variation`: shifts each strike's colour a little at random.
- `CoreTint`: how much the bright middle of the bolt takes the colour. 0 keeps it white.

Use it for green strikes in a radiation storm, or different colours per weather preset.

### Sandstorm

**Where:** Shaders > Sandstorm. **Default: off.** Only draws during a storm.

A full-screen sandstorm effect in sandstorm weathers: drifting plumes of dust, a dimmed sun, gusts, and a wall of dust that rolls in when the storm starts.

- `Visibility`: how far you can see in the full storm.
- `Plumes`, `PlumeScale`: how strongly the dust gathers into clumps, and how wide they are.
- `WindSpeed`, `Stretch`: how fast the dust moves and how far it is drawn out along the wind.
- `DustColorR/G/B`, `Warmth`: the colour of the dust. The page also has ready colours.
- `GustStrength`, `Front`: the gusts and the arriving wall of dust.
- `ForceStorm`: for testing, shows the full storm outdoors in any weather.

### Sand piling up

**Where:** Shaders > SandAccumulation (`Enabled`).
**Default: off.**

Sand collects during sandstorms: on the ground, on top of cars and rocks, and on walls facing the wind. You and nearby
characters leave footprints in it. It thins out after the storm, faster in rain. The snow accumulation effect draws it,
so Shaders > SnowAccumulation has to be on (it is by default). Footprints and drifts also need its Depth setting.

- `Increase`, `Decrease`: game hours to build the full cover (0.5) and to lose it (24).
- `RainWash`: how many times faster rain removes the sand (24, about one game hour). 0 keeps it.
- `Walls`, `WallHeight`: how heavy the coat on walls is and how high it reaches.
- `Drift`: how much sand heaps up behind walls and rocks.
- `Coverage`, `DuneScale`: how much open ground gets sand, and how long the low ridges are.
- `ColorR/G/B`: a tint over the sand's own colour. 1 leaves it as photographed.
- `ForceAmount`: for testing, holds that much sand in any weather. -1 is normal.

So far the sand tends to lie as an even blanket, with little visible drifting. Known issue: how much sand coats walls
and windows can change as you turn the camera.

### Storm sounds

**Where:** Shaders > StormAudio (`Enabled` for storm wind, `SnowSteps` for footsteps).
**Default: both off.**

Looping wind with gusts in sandstorms and snowstorms, and a crunch under footsteps on snow. The two have separate
switches. Sandstorm sounds need the sandstorm effect on, and snow steps need snow accumulation on.

- `WindVolume`, `GustVolume`, `SnowStepVolume`: volumes. The game's own sound sliders apply too.
- `InteriorVolume`: how much of the storm you still hear indoors.
- `SnowStepMin`: how much snow has to be down before steps crunch.

<a id="8-rain-snow-and-ice"></a>
![8. Rain, snow and ice](images/headers/guide-8-rain-snow-and-ice.png)

### Wet surfaces and puddles

**Where:** Shaders > WetWorld. **Default: on**, only in rain.

In rain, every surface open to the sky gets darker and a little shiny. Ground under a roof stays dry. Puddles fill
hollows and potholes over `Increase` game hours (1) and dry over `Decrease` hours (3). They reflect the sky, the
clouds and things on screen, and rings spread where you or nearby characters step.

- `Quality`: 1 reflects the sky only, 2 adds reflections of the scene up to 100 m, 3 (default) up to 200 m.
- `WetLook`, `WetDarkening`, `WetSheen`: how strong the wet look is. `WetLook = 0` wets flat ground only.
- `PuddleDepth`: shallow puddles on flat ground in long rain. They fill from the level of the ground around them,
  lowest spots first, stay off slopes and don't leave a line of water along roof edges. 0 keeps water in hollows only.
- `PuddleMaxRise`: how high a hollow can fill, so sidewalks stay dry.
- `FootstepRipples`: the rings from footsteps.

### Snow detection

**Where:** Shaders > Snow, Switches > `SnowDetection`. **Default: on.**

Many weather mods mark their snow weathers as cloudy or rainy. With this on, a weather that drops snow counts as
snow, so the snow effects, puddles, heat haze and clouds follow it.

### Snow on the ground

**Where:** Shaders > SnowAccumulation. **Default: on**, only after it has been snowing.

Snow builds up over `Increase` game hours and disappears over `Decrease` hours.

- **Depth**: open ground fills first, wind piles drifts behind walls, and snow melts near lamps, fires and in the
  sun (the melting is not yet confirmed in game). The detail covers about 85 m around you. `Rate`, `MaxDepth`, `Drift`, `SunMelt` and `LightMelt` tune it.
- **Footprints**: you and nearby characters leave prints that fresh snow fills again. `PrintSize`, `PrintDepth` and
  `PrintFillHours` tune them. They aren't kept after a load or a trip indoors.
- **Textures**: gives the snow grain, bumps and glints, and fills narrow cracks.
- `ObjectSnow`: snow on top of cars, rocks, roofs and other things open to the sky (not yet confirmed in game).
- `NightBrightness`: lower it if the snow seems to glow at night.

### Deep snow trails

**Where:** Shaders > SnowAccumulation > Depth. **Default: off** (`TrailDepth` 0). Needs footprints on.

Turns the footprints near you into dips with walls, a shaded floor and a rim of pushed-up snow. They fill in while it
snows. The ground itself doesn't move: feet stay on top, and a print seen edge-on has no real cut. It doesn't work on
sand. The effect is subtle, and easiest to see from behind.

- `TrailDepth`: how deep a print looks. 12 is about shin-deep powder.
- `TrailDistance`: how close to the camera the deep prints are drawn (1100 is about 15 m).
- `TrailRim`: how much snow is pushed up beside a print.
- `TrailSteps`: more gives cleaner walls and costs more.

### Snow on the lens

**Where:** Shaders > SnowLens. **Default: on**, only while it snows outdoors.

Flakes land on the screen, melt into drops, and frost grows in from the edges. It clears under a roof and indoors.
`Amount`, `FlakeSize`, `MeltSeconds` and `Frost` change how much you see. `Frost = 0` removes the frost.

### Icy water

**Where:** Shaders > Water > Ice. **Default: off.** Needs the Water shader on.

Outdoor water freezes over `FreezeHours` game hours of snow and thaws over `ThawHours` after it stops, with shallow
edges freezing first. It only changes the look: you still swim and wade through it. `Strength` sets how far full ice
replaces the water, and `Dusting` adds loose snow on top.

### Blood in snow and puddles

**Where:** Shaders > BloodStains. **Default: off.**

Wounds and deaths stain snow cover and rain puddles red. Dry ground keeps the game's own blood. Snow stains need snow
accumulation on, and puddle stains need wet surfaces.

- `Strength`: how strongly the blood shows.
- `LifetimeHours`: game hours until a stain has faded. `RainWash` and `SnowBury` clear it sooner.
- `Drips`, `DeathPool`: drops from badly hurt characters, and the pool under a body.
- `ForceSplat`: for testing, puts blood a few steps ahead of you.

### Rain wetness on people

**Where:** Shaders > ActorWetness. **Default: off.** Restart needed.

*Not yet confirmed in game.*

In rain, people and creatures turn glossy and bead with drops, and dry off after it stops or when they go indoors.
Clothes and armour need PBR on (Shaders > PBR). Faces and bare skin need the [Skin shader](#skin-shader). There is no
roof check for characters yet, so someone under a porch still gets wet.

- `Amount`: how strong the wet look is.
- `Droplets`, `DropletSize`: the beads of water.
- `DryTime`: seconds to dry (120).
- `Darkening`: raise it if clothes don't darken enough.

<a id="9-light-fog-and-atmosphere"></a>
![9. Light, fog and atmosphere](images/headers/guide-9-light-fog-and-atmosphere.png)

### Shadows and ambient occlusion

NVGX keeps all the shadows and ambient occlusion of the extender it's built on, and many of the
[Speed-ups](#speed-ups) exist to make them cheaper.

- **Sun shadows** (Shaders > ShadowsExteriors). **Default: on.** Rendered shadow maps for the sun and moon outdoors,
  near to far. `Darkness` sets how dark they are, and the Forms pages pick which kinds of objects cast them. They glide
  as the sun moves (see [Sun page and smooth sun shadows](#sun-page-and-smooth-sun-shadows)).
- **Contact shadows** (Shaders > ShadowsExteriors > ScreenSpace). **Default: on.** Small screen-space shadows that fill
  in fine detail the shadow maps miss.
- **Lamp shadows indoors** (Shaders > ShadowsInteriors). **Default: on.** Up to 12 lamps cast shadows (`LightPoints`),
  out to `DrawDistance`. `PlayerShadowThirdPerson` adds your own character's shadow.
- **Lamp shadows outdoors** (Shaders > ShadowsExteriors, `UsePointShadowsDay` and `UsePointShadowsNight`).
  **Default: off.** They need a slight darkening of the whole screen, so they're left off.
- **Ambient occlusion** (Shaders > AmbientOcclusion). **Default: on.** Darkens creases, corners and the spots where
  objects sit close together. Exteriors and interiors have their own settings.
- **Ambient light** (Shaders > AmbientLight). **Default: off.** A newer half-resolution ambient occlusion that replaces
  the one above when it's on (see [Ambient light](#ambient-light)).

The [Performance preset](#performance-preset), on by default, makes the sun and lamp shadows a bit shorter and
softer, and stops the tiniest objects casting them. Turn it off on the Performance page for full shadow quality.

### Forward sun shadows

**Where:** Shaders > ShadowsExteriors, `ForwardShadows`. **Default: off.**

Normally a sun shadow darkens everything under it, including the light from lamps, fires and glowing signs, so a
lamp-lit wall in the shade of a building turns dark too. With forward shadows on, NVGX's object, land and parallax
shaders tell the shadow pass how much of each pixel's light comes from the sun. The shadow then dims only the sunlight,
and lamps, fires and glow stay lit inside it. Trees, grass, skin and your weapon are shadowed as before.

Sun shadows (Shaders > ShadowsExteriors) have to be on. It costs about 0.1 ms per frame (measured under DXVK). You'll
see it most in towns in the late afternoon, where street lamps and neon sit in building shadows, like the Strip and
Freeside.

### Volumetric fog and the modern fog model

**Where:** Shaders > VolumetricFog (`Modern`). **Default: off.**

The modern model replaces the fog's look with a more physical one: sun glow in the fog, stronger colour at sunrise
and sunset, aerial perspective on distant hills. Separate settings for exteriors (`Main`) and interiors. About
0.15 ms. The `FogAliases` switch on the same page lets presets written for other extenders set these values too.

### Volumetric light

**Where:** Shaders > VolumetricLight. **Default: off.** About 0.26 ms outside.

Visible light shafts and glow in the air from the sun. Outdoors only, and sun shadows have to be on. It doesn't replace
the god rays.

- `Strength`: how much light the lit air adds. Capped at 3.
- `Darken`: how much shaded air dims what's behind it.
- `Density`: thicker air gives stronger, hazier shafts over a shorter distance. Capped at 2.
- `Anisotropy`: how much the glow gathers around the sun.
- `RainStrength`: how much of the effect stays in rain.
- The Night section has its own values.

Use it for morning light through canyons, ruins and trees.

### Cloud shafts and god rays

**Default: off.** Both need the volumetric clouds.

*Not yet confirmed in game.*

- `CloudShafts` (Shaders > VolumetricLight): the clouds shade the air, so you get beams and dark bands far into the
  sky. Needs volumetric light on and the clouds' `Shadows` above 0. `CloudShaftRange` sets how far it reaches.
- `CloudMask` (Shaders > GodRays): god rays come through the gaps in the clouds.
- `Dither` (Shaders > GodRays): breaks up stripes and rings in the rays. This one works without clouds.

### Mist pockets

**Where:** Shaders > VolumetricFog, the `Mist...` settings. **Default: off** (`MistStrength` 0). Needs volumetric fog
on.

*Not yet confirmed in game.*

Patchy ground mist gathers in hollows and near water, mostly at dawn and dusk and after rain. It ends where the shadow
system's top-down map ends (`Distance` on Shaders > ShadowsExteriors > Ortho).

- `MistStrength`: how thick. 1 is a good test value.
- `MistDepth`: how high above the ground it reaches.
- `MistHours`: 0 keeps it all day, 1 only around dawn, dusk and night.
- `MistNearWater`: how much it also gathers by water.

### Ambient light

**Where:** Shaders > AmbientLight. **Default: off.** Slightly cheaper than the AO it replaces.

A half-resolution ambient light and occlusion pass (GTAO) that replaces the older ambient occlusion. It darkens creases,
corners and the ground under things.

- `OcclusionStrength` and `DarkestOcclusion`: how dark it gets.
- `Radius`: how far it reaches (100 by default). Larger values give a wider dark halo around people.
- `DrawDistance`: where it has faded out.
- `Temporal` (off by default): blends the occlusion with the last few frames. It no longer flickers around lamps, but
  it can make the shading shimmer, so it stays off.

### Heat haze

**Where:** Shaders > HeatHaze. **Default: off.** About 0.08 ms, outside in hot hours.

Shimmering air along the horizon on hot afternoons. It's gone at night and in rain or snow, and never touches things
close to you.

- `Strength`: how far the picture wavers.
- `StartDistance`, `FullDistance`: where it begins and where it's strongest.
- `PeakHour`: the hottest time of day.
- `CloudyScale`: how much is left on cloudy days.

### Bloom look

**Where:** Shaders > Bloom, Switches > `BloomLook`. **Default: off.**

Extra bloom options. At their default values none of them change anything, so switch the row on and then raise what you
want.

- `Spread`: bigger, wider glows (try 0.3 to 1).
- `GlowBoost`: extra glow from neon, lamps and fire (try 2 to 6). `GlowLightLevel` sets how bright something must be.
- `LinearLight`: bright lights on a dark background keep more of their glow.
- `AntiFlicker`: steadier glow around tiny glints.

`Spread` and `GlowBoost` have separate values for day, night and interiors. Use it for the Strip at night.

### Desert haze preset

*Not yet confirmed in game.*

`MojaveHazeAfternoon.ini` (in the release's `NVGX Optional Presets` folder, or `resource\Presets` in the source) gives clear Mojave afternoons a
dusty, warm horizon with heat shimmer. Copy it into your `NVRPresets` folder and pick it for a place in the Locations
window, or rename it to `Weather_<weather editor ID>_Day.ini` (needs weather presets and time slots). It switches on
heat haze and the physical sky. Its thin mid cloud layer only shows if you also turn volumetric clouds on. It hasn't
been tuned in game.

<a id="10-colour-and-tone"></a>
![10. Colour and tone](images/headers/guide-10-colour-and-tone.png)

### LUT colour grading

**Where:** Shaders > Lut. **Default: off.**

A colour lookup table (LUT) applied after the other colouring. Pick a file from `Data\Textures\Effects\LUT`
(`neutral_32.dds` changes nothing). Formats: 3D DDS, or a strip image like a 1024x32 PNG.

- `Strength`: how much of the grade is used.
- `NightFile`, `InteriorFile`: separate LUTs for night and interiors (with the `LutSlots` switch on
  the same page). Outside, day and night blend by time of day.
- `FadeSeconds`: crossfade when the LUT changes, for example when a weather preset brings another one.
- `HDRCompat`: keeps bright highlights from clipping with a normal LUT.
- **Grade** section: an in-game grade on top of the LUT (exposure, temperature, tint, contrast, saturation,
  vibrance, fade, shadow and highlight colour). These blend through presets too.
- **Bake** saves the LUT plus your grade as a new LUT file. **Save LUT to current weather preset** puts it in the
  current weather's preset.

### Tonemapping additions

**Where:** Shaders > Tonemapping.

The tonemapper is picked by name at the top of the page, with one picker for exteriors and one for interiors.

- **Mode 11, Khronos PBR Neutral**: texture colours stay as they are and only the brightest parts roll off to white.
- **Hue-safe clip** (`HueSafeClip` on Shaders > Tonemapping, off): very bright colours keep their hue instead of turning yellow or
  white as they clip.

### Temporal anti-aliasing (TAA)

**Where:** Shaders > TAA. **Default: off.** About 0.17 ms.

Smooths jagged edges and shimmer by blending with earlier frames. It also smooths the dotted look of terrain blending
and fading distant objects.

- `Sharpness`: sharpens the result so it doesn't look soft.
- `HistoryWeight`: higher is smoother, but moving people can trail more.
- `WeaponTAA`: how much it applies to your weapon and hands.
- `Jitter` and `MipBias`: leave these alone unless textures look too soft or too noisy.

### Anisotropic filtering

**Where:** Main > Main > Misc, `AnisotropicFilter`. **Default: 0** (the game's own). Restart needed.

*Not yet confirmed in game.*

Forces a filtering level (up to 16) on the game's main texture slot, which keeps ground textures sharper at a
distance.

<a id="11-ground-characters-and-materials"></a>
![11. Ground, characters and materials](images/headers/guide-11-ground-characters-and-materials.png)

### Terrain variation and blending

**Where:** Shaders > Terrain, Variation and Blending. **Default: off.** Restart needed. The Terrain shader
itself has to be on (it is off by default).

- **Terrain variation**: breaks up the repeating pattern of ground textures. About 0.03 ms.
- **Terrain blending**: rocks and objects blend into the ground instead of showing a hard edge. About 0.2-0.3 ms
  and some extra video memory. It's still fairly buggy, so use it with care and turn it off if something looks wrong.

### Mesh edge blending

**Where:** Shaders > MeshBlend. **Default: off.**

Softens the hard line where two meshes cut into each other, like a rock sunk into the ground or two wall pieces meeting
at an angle. Colour from both sides is mixed in a thin band along the seam. Leaves, grass and water are left alone.

- `Strength` (1): how strong the mix is. 1 is half and half on the seam itself. Up to 4, and above 1 the band also
  gets wider.
- `Radius` (10, about 15 cm): how far from the seam colour is mixed.
- `NormalThreshold` (30 degrees): how sharp a corner has to be to count as a seam. Lower also softens gentle creases.
- `MaxDistance` (3000): no blending further away than this; it fades out toward it.
- `DebugView`: 1 shows the seams it finds in white.

Use it for rocky ground and ruins, where boulders and debris poke through the land with a sharp outline. It works,
but it's still fairly buggy, so use it with care and turn it off if something looks wrong.

### PBR modes

**Where:** Shaders > PBR. Restart needed. PBR itself (Shaders > PBR) is off by default and has to be on for any
of this to show.

`Shaders.PBR.Main Mode`:
- **0**: original PBR (default).
- **1**: this build's PBR: ambient light from sky and ground, shine from the specular mask, roughness from gloss.
- **2**: original shaders with a metal look and per-texture material rules.

Mode 0 keeps the sky colour out of the ambient light, so surfaces don't turn purple at night.

`SkinRoughness` (0.8 by default): character skin drawn by the PBR shaders, such as hands and bodies, is kept at least
this rough, so it doesn't look wet or plastic. Higher is more matte, 0 turns it off. Restart after changing it.

Also on that page: **PBR metal look** and **PBR material rules** (both off). The metal look judged metal by colour
and could turn dull tan surfaces like sandbags gold, which is why it stays off by default. Material rules
(`NewVegasReloaded.dll.materials.txt`) set the material per texture instead.

### Sunlight through grass

**Where:** Shaders > GrassLighting. **Default: off.** Restart needed.

*Not yet confirmed in game.*

Grass glows when you look toward the sun and gets darker toward its roots. Only the grass shaders are replaced, so LOD
Flicker Fix should keep working. Tree leaves aren't covered.

- `Translucency`: how much light glows through.
- `CanopyOcclusion`: how dark the roots get.
- `TransmissionBalance`: how much light goes through a blade rather than bouncing off.

Use it for low morning and evening sun.

### Skin shader

**Where:** Shaders > Skin. **Default: off.** Restart needed.

Gives faces and bodies a soft, coloured shadow edge, light coming through ears when you look toward the sun, and proper
highlights, while keeping the game's face colours.

- `CoeffRed`, `CoeffGreen`, `CoeffBlue`: how far each colour of light wraps past the shadow edge. More red is warmer
  and softer.
- `SpecularStrength`, `Roughness`: how strong and how tight the highlights are.
- `Translucency`, `MaterialThickness`: the light through ears and fingers.
- `RimScalar`: the sun's rim light.

### Blood on your weapon and hands

**Where:** Shaders > HandBlood. **Default: off.** Restart needed. PBR (Shaders >
PBR) has to be on.

Hits close to you spatter your first-person weapon, gloves and hands. The blood runs, dries, fades and washes off in
water. Ported from Vegas Shaders by Winston (adeesababa). Bare hands get spots only, without the running drips, and only with the
Skin shader on; with it off they stay clean.

- `PerHit`: how much each hit adds.
- `Reach`: how close a hit has to be (point blank and melee).
- `DryTime`, `FadeTime`: how fast it dries and wears off. `FadeTime` 0 keeps it.
- `Run`, `RunTime`: how far and how fast drops run.
- `DebugView`: 1 shows it fully bloodied, so you can check it without a fight.

### Blood on the screen

**Where:** Shaders > BloodLens. **Default: off.**

When you get hurt, blood splashes on the screen and fades. A splash needs a hit that takes at least `MinDamage` health
(2), and then has a `Chance` (60%) of showing. A hard fall counts too. Every splash looks different, with pooled and
thin blood, spray and runs.

- `Chance`: percent chance a qualifying hit splashes. Lower it if the screen gets covered too often in big fights.
- `MinDamage`: raise it so scratches don't splash.
- `Duration` (8): seconds a splash takes to fade. It replaces the old `Time` setting.
- `Intensity` (0.8): how opaque the blood is.
- `ColorR`, `ColorG`, `ColorB`: the blood colour.

<a id="12-weapon-scopes"></a>
![12. Weapon scopes](images/headers/guide-12-weapon-scopes.png)

### B42 Optics scopes

**Where:** Main > Main > Scope. **Default: on.** Only matters with B42 Optics installed.

B42 Optics draws the scope picture by rendering the world a second time. NVGX recognises that render and draws it
with the scope camera's own settings.

- `Detect`: recognise the scope render. Restart to switch it on.
- `OwnCamera`: use the scope camera's view settings.
- `Shaders`: 0 draws the scope like the main view, 1 (default) leaves out parallax, 2 uses the game's own shaders
  and is the cheapest.
- `Water`: 1 (default) uses the game's water inside the scope.
- `Clouds`: keeps the game's cloud layers in the scope. Volumetric clouds aren't drawn there.

With PBR on, cracks in roads can look darker and rougher through a scope than outside it.

<a id="13-making-presets-a-walkthrough"></a>
![13. Making presets: a walkthrough](images/headers/guide-13-making-presets-a-walkthrough.png)

A typical way to give one area its own look:

1. Make sure `Cartographer.esp` is disabled. Turn on **Weather presets** if you want per-weather looks, and save.
2. Go to the place. Open the Locations window (Delete) > Current location to see which presets apply here.
3. Open the menu (End), press **Home** for see-through mode, and adjust effects until it looks right. Use the
   Weather page's **Force this weather** to check different weathers, and `set timescale to` / wait to check times
   of day.
4. Put the values in a preset:
   - For the whole area: Locations window > Presets, open (or create) the area's preset, pick each effect you changed
     and add its settings (**Add** or **Add all on this page**), save.
   - For one weather: Weather page > pick the weather > **Save NVR preset for this weather**.
   - For one weather at one time of day: turn on **Time slots**, pick the slot, save.
5. Press **Reload** in the Locations window if you edited files by hand.

Tips:
- Get the light right first (sun, ambient, fog, sky colours), and do colour grading (LUT, grade) last.
- A preset only needs the values it changes. Smaller presets are easier to stack and debug.
- If something looks wrong, check Current location to see which file set the value.

<a id="14-troubleshooting"></a>
![14. Troubleshooting](images/headers/guide-14-troubleshooting.png)

- **Stuck on a black screen at the first start**: shaders are compiling, which can take 3 minutes or more the first
  time. Give it time before assuming it hung.
- **Game won't reach the main menu**: a popup tells you if the defaults toml or shader folder is missing (only part
  of the zip got installed). Otherwise check the last `[Startup]` line in `NVGX.log`. If there is none,
  turn on `StartupLog` (Main > Main > Profiler) and start again.
- **A message about NVAC and the game closes**: NVGX does not work with New Vegas Anti-Crash (`nvac.dll`). Disable it.
- **Grass, leaves, hair or fences look dotted under DXVK**: `DisableTMSAAWithDXVK` (Main > Main > Misc, on by default)
  fixes this by turning transparency multisampling off, so those edges are not smoothed by MSAA. Needs a restart.
  Your game INI is not changed. The DXVK download that comes with NVGX has a patch that fixes the dots and keeps the
  smooth edges: with it, set `DisableTMSAAWithDXVK = false`.
- **Locations does nothing**: check that `Cartographer.esp` is disabled, then look at the Current location tab for
  the reason.
- **Performance preset not active**: an older toml may say `PerformancePreset = false`. Switch it on and save.
- **Something looks off and you don't know why**: turn on the Stock NVR switch and restart. If it's still there,
  it's not this build's additions.
- **A change didn't stick**: press Enter or Save before closing the menu. Rows with a "restart" badge need a
  restart. With location presets in use, the change is in a preset `.ini`, not your settings file (see
  [Your settings file](#your-settings-file)).

<a id="15-bug-reports-ideas-and-help"></a>
![15. Bug reports, ideas and help](images/headers/guide-15-bug-reports-ideas-and-help.png)

Found a bug, want a feature, or stuck on something? Come say hi on the Discord: https://discord.gg/sThTxBRNxm

For a bug report, it helps a lot to send `NVGX.log` (and `CrashLogger.log` if the game crashed), say
where you were in the game, and mention which settings you changed.
