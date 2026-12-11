<a id="changelog"></a>
![Changelog](docs/images/headers/changelog-changelog.png)

NVGX: New Vegas Graphics Extender, newest first. Dates are YYYY-MM-DD.

<a id="361-2026-12-11"></a>
## 3.6.1 (2026-12-11)

License update, no code changes to the game side.

- New: name and branding terms ([NAME-AND-BRANDING-TERMS.md](NAME-AND-BRANDING-TERMS.md)). Forks can use the code under the GPL but can't use the NVGX name or claim to be official.
- New: the NVGX art and documentation are licensed separately under CC BY-NC-ND 4.0 ([ASSETS-LICENSE.md](ASSETS-LICENSE.md)).

<a id="360-2026-12-10"></a>
## 3.6.0 (2026-12-10)

Startup shader compiling is much faster. With an empty shader cache, the wait went from about 5 minutes to about 12 seconds on a 16-thread CPU.

- Faster: shaders and effects compile with Windows' newer shader compiler (d3dcompiler_47) on every CPU thread at once. Before, the old D3DX compiler did them one at a time. The new `ShaderCompileThreads` setting (Main > Performance) sets the thread count: 0 uses all of them (default), 1 compiles one at a time like before. If the game runs low on memory, compiling pauses until it frees up.
- Faster: on later launches, shaders whose files haven't changed load straight from the cache without being read and checked again.
- Faster: Volumetric Clouds and Snow Lens compile several times faster, and Volumetric Clouds runs a little faster on the GPU too.
- The first launch after updating recompiles everything once, because the old compiler's cache gets replaced.
- The name shown at startup, on the main menu and the compile screen, now includes the version.
- Fixed: in PBR mode, rocks and other tilted meshes changed colour when they switched to LOD. The sky/ground ambient split now uses true world up.
- New: NVGX refuses to start when NVHR (New Vegas Heap Replacer) is installed, because NVHR made it crash. A message says why.
- The NVAC check also finds renamed copies of NVAC now.

<a id="350-2026-12-08"></a>
## 3.5.0 (2026-12-09)

The new effects are off by default. Mesh edge blending and terrain blending work, but both are still fairly buggy, so use them with care.

- New: mesh edge blending (Shaders > MeshBlend, off by default). It softens the hard line where two meshes cut into each other, like a rock sunk into the ground. `Strength` goes up to 4, and above 1 the blended band also gets wider. Leaves, grass and water are left alone.
- New: forward shadows (Shaders > ShadowsExteriors, `ForwardShadows`, off by default). NVGX's own object, land and parallax shaders tell the shadow pass how much of each pixel's light comes from the sun, so sun shadows only dim the sunlight and lamps, fires and glowing things stay lit inside them. Trees, grass, skin and the weapon are shadowed as before.
- New: memory log (`MemoryLog`, on by default). NVGX.log gets `[Mem]` lines with how much of the 4 GB a 32-bit game can use is taken, the largest free block left and how much NVGX itself holds. They're written at startup, on every cell change, every `MemoryLogSeconds` (60) and when memory runs low. If the game runs out of memory, send NVGX.log with the crash report.
- New: the profiler can also write `NVGX.profile.csv` (`Csv`, off by default) with one row per number and your GPU, CPU, RAM and resolution at the top of each session. It opens in Excel. The profiler has to be on.
- Fixed: the blood splash on the screen (BloodLens, off by default) never appeared in New Vegas. It now shows when a hit takes at least `MinDamage` health (2), with a `Chance` of 60%. A hard fall counts too. How long it lasts is now `Duration`, in seconds, and replaces `Time`. The splash has a new look: every hit is different, with pooled and thin blood, spray and runs.
- Checked in game: blood on your weapon and hands now shows from real hits, and blood in snow and puddles (hits on bodies too) works with its smoother look. Both were marked unconfirmed since 3.1. They stay off by default.
- Checked in game: the skin shader, deep snow trails (still subtle), forward shadows at lamp-lit walls, the menu under Proton/Wine, the preset saving changes, and starting without LOD Flicker Fix. The sandstorm look is no longer marked as being reworked.
- Checked in game: mesh edge blending, the new rain puddles (they look much better), the Ambient Light flicker fix, the memory log and the purple surfaces at night in PBR mode 0.
- Known issue: terrain blending and mesh edge blending are fairly buggy. Both are off by default. Turn them on with care, and turn them off again if something looks wrong.
- Known issue: with sand piling up on, how much sand coats walls and windows can change as you turn the camera.
- LOD Flicker Fix is no longer required: NVGX no longer closes the game when it is missing. It is still recommended. The requirements page now lists Vanilla Plus Terrain, which NVGX has always needed.
- Fixed: with Ambient Light's `Temporal` on, the occlusion flickered around lamps.
- Changed: Ambient Light's `Temporal` is now off by default, because it could make the shading shimmer.
- Fixed: skin could look wet or plastic with PBR on. Actor skin now stays matte. `[Shaders.PBR.Main] SkinRoughness` sets how matte (default 0.8, 0 turns it off).
- Fixed: surfaces turned purple at night in PBR mode 0. The ambient light no longer picks up the sky colour.
- Fixed: on Linux (Proton/Wine), the menu could stop showing after a few opens while the camera stayed locked. Wine sometimes reports the game window as 0 pixels tall, and the menu took its size from the window. It now uses the game's render size.
- Rain puddles on flat ground now fill from the level of the ground around them, stay off slopes, and no longer leave a line of water along roof edges.
- Saving settings no longer copies untouched defaults into your settings file, so when a later NVGX version retunes a default, you get the new value. A `1` where a decimal number is expected (`1.0`) now works; before, NVGX ignored that line. The log also gets a short summary of the preset it loaded.
- The optional DXVK download is now DXVK 3.1.1 with an NVGX patch: grass, leaves, hair and fences keep smooth edges without the dithered see-through pattern. Set `DisableTMSAAWithDXVK = false` to use it. Its README, license and the patch files are in the zip.
- Docs: a guide for the preset converter ([docs/PRESET_CONVERTER.md](docs/PRESET_CONVERTER.md)) and a user guide section listing every shadow and ambient occlusion effect.
- Preset converter: knows the 3.5.0 settings. A preset's old blood splash `Time` is turned into a comment with the reason, because NVR counted it in frames and the new `Duration` is in seconds. "New in NVGX" now lists mesh edge blending and forward shadows, and no longer marks the skin shader, blood on weapons and hands, blood in snow and puddles, or deep snow trails as still being tested.

<a id="342-2026-12-07"></a>
## 3.4.2 (2026-12-07)

Tested in game, except the sand changes.

- Fixed: grass, leaves and hair looked dithered under DXVK. NVGX now turns transparency multisampling off when DXVK is in use (`DisableTMSAAWithDXVK`, on by default).
- Fixed: the sky darkened with the view angle in interiors that show it (New Vegas Reloaded does this too).
- Fixed: if the settings file can't be written, the menu now says so and keeps your changes as unsaved.
- Fixed: distant terrain flickered. `TerrainLOD` occlusion is now off by default.
- Sand now blends with the ground it lands on, thick sand is less orange, and the fine grain no longer flickers in the distance.
- The default Ambient Light `Radius` is 100 instead of 250, which shrinks the dark halo around NPCs.
- Fixed: a very high Volumetric Light `Strength` or `Density` (from a preset or hand-edited settings file) could wash the whole view out in white haze. They are now capped at 3 and 2.
- The startup log (`StartupLog`) is now on by default, so a log from a game that won't start shows where it stopped. A settings file that already has it set to `false` keeps it off.
- New: NVGX does not work with NVAC (New Vegas Anti-Crash). If `nvac.dll` is installed, NVGX now shows a message and closes the game. Disable NVAC and start again.
- Fixed: the menu's Blood switch (Oblivion's blood shader, which does nothing in New Vegas) wouldn't flip. It now turns on and off like the others.

<a id="341-2026-12-06"></a>
## 3.4.1 (2026-12-06)

- Fixed: a crash when drawing the menu's Weathers page, caused by a weather with no editor name or by the weather list not being ready yet. Such weathers are now skipped.
- Fixed: the same kind of crash in other places that read a weather, cell or worldspace by its editor ID: loading weathers with Weather mode on, the Coloring effect in cells with no editor ID, the location console command, and weather menu pages for a weather that can't be found.
- New: if New Vegas Reloaded or Vegas Shaders is installed next to NVGX, NVGX now shows a message naming the file and closes the game before it can crash. Disable one of them and start again. Before, only a full New Vegas Reloaded under its own file name was caught.
- Docs: NVGX works with Tale of Two Wastelands and with your existing New Vegas Reloaded and Vegas Shaders presets, but not alongside those plugins themselves, and not with NV Forever (NVGX is a 32-bit DLL). New page listing the 805 mods from A Blue Moon 2.0 that are tested with NVGX.

<a id="34-2026-12-05"></a>
## 3.4 (2026-12-05)

- Aurora (new, off by default): northern lights in the night sky, behind the clouds, with six ready colour sets or your own colours. It can light the ground faintly and show in the water. Settings are under `[_Shaders.Aurora.Main]`.
- Fantasy night sky (new, off by default): nebulae, a galaxy band, coloured stars and two moons replace the night sky, in six styles. Settings are under `[_Shaders.FantasySky.Main]`.
- Sun glare (new, off by default): a glow, aperture spikes, a ring and lens ghosts when the sun is in view. Hills, buildings and volumetric clouds hide it. Settings are under `[_Shaders.SunGlare.Main]`.
- Volumetric clouds: changing cloud looks no longer sweeps across the sky. New `MinSkyFill` (0.25) keeps some cloud around you in every weather; 0 turns the minimum off.
- Fixed: first-person arm and weapon animations could break after using a door. The cause was the `BatchBoneUploads` optimization, which is now removed. It had no measurable speed gain.
- Fixed: thin sun shadows flickered as the sun moved.
- Fixed: puddles now stay off real water only, so flat ground at the height of some other water is no longer treated as water.
- Fixed: with MSAA forced on, one piece of water could lose the volumetric clouds from its reflection, a different
  piece as the camera turned.
- Preset editor: changes apply at once, your edits hold while presets blend between time slots, and Reload asks before it drops unsaved edits.
- Menu: dragging a number no longer stutters.
- Culling governor (off by default): it now turns culling off only where culling clearly makes frames longer.
- Registered some shader constants that material rules use.

<a id="33-2026-12-05"></a>
## 3.3 (2026-12-05)

- Tonemapping page: the tonemapper is now picked by name (exteriors and interiors) instead of typed as a number from 0 to 11.
- Clouds: a smaller, hand-picked set of cloud skies. Eleven looks replace the sixteen from before. The ones that came out nearly empty, clumped or oddly shaped are gone, and two new fair-weather skies place their clouds the way a satellite photographed them. The cloud maps now take about 61 MB on disk instead of 87 MB.
- Some cloud maps are derived from NASA MODIS imagery, obtained through NASA's Global Imagery Browse Services (GIBS).

<a id="32-2026-12-04"></a>
## 3.2 (2026-12-04)

- Preset editor: graphics presets now open in the same layout as the settings menu, with the effect list, switches, sliders and value boxes. Settings the preset sets have a dot and **Remove**; the rest show the value in the game and have **Add**. **All keys in the file** keeps the key and value view. The old settings picker is gone.
- The **New features** page is gone. Its switches are on the pages of the effects they belong to, SkyColors is in the Shaders list, and settings that need a restart say so. The All on / All off / Defaults buttons and the cost notes went with it.
- Fixed the **Reset** button not showing in the settings tables.
- Snow, sand and puddles: fixed the ground cover coming and going as you turned or looked down. The top-down height map it is tested against now stays centred on the camera.
- Sandstorm sand: rain washes it off much faster (`RainWash` under Sand piling up now defaults to 24, about one game hour for open ground).
- Snow and sand: fixed large bare patches on roads and flat ground that came and went as you looked around (flat ground at the height of some other water was taken for water).
- Puddles and wet ground: the same fix as for snow, so flat ground at the height of some other water is no longer left dry.
- Snow: much less change in brightness with the viewing angle (it turned grey when you looked down).
- Blood on weapon and hands: bare first-person hands now get blood spots too (needs the Skin shader on).

<a id="311-2026-12-04"></a>
## 3.1.1 (2026-12-04)

- Clouds: the volumetric clouds drift slowly now. `WindSpeed` under Volumetric clouds defaults to 0.3 instead of 2.0, so they move at about 5 to 18 m/s with the weather's wind, down from 30 to 120 m/s. Presets that set their own `WindSpeed` keep it.
- Sandstorm: reworked again and still not final. The dust has a new colour model (`Warmth`, `FogTint`, `MaxSaturation`) and new plume settings (`Plumes`, `PlumeScale`), and piled sand uses photographed textures with `Coverage` and `DuneScale`. Older sandstorm settings such as `SheetStrength`, `RibbonStrength` and `ColorFromDust` are no longer used.

<a id="31-2026-12-04"></a>
![3.1 (2026-12-04)](docs/images/headers/changelog-31-2026-12-04.png)

**Experimental in 3.1.** These are new and not fully checked in game. All of them are off by default.

- Skin shader and rain wetness on people: they load and run, but their look has not been judged.
- Blood on your weapon and hands: the blood draws in its debug view; blood from real hits has not been confirmed.
- Sunlight through grass: it loads, but has not been seen on grass yet.
- Deep snow trails: they draw, and the effect is subtle when seen from behind.

**Known issue.** If ground snow turns grey and patchy as you tilt the camera, check `Range` under Ambient Occlusion, Exteriors in your preset. Very large values (some older presets use 99999) cause it; the default is 30.

**Western menu.** The settings menu, the Locations window, the main menu load line and the shader compile screen have a new western look: the Rye font, gold-edged buttons, star check marks and themed scroll bars. The five menu colours still recolour all of it. On the Style page, Plain body font swaps body text back to a plain font, Reset to western restores the new colours and Black & blue brings back the old ones. If your settings file holds the old black and blue defaults, you now see western; colours you changed yourself are kept.

**Sandstorm (off by default, still being reworked).** Dust is drawn at half resolution in plumes stretched along the wind, with shadows inside it, a sun that dims in the storm, and wind that comes in gusts. When the weather turns into a sandstorm a wall of dust rolls in from upwind, and it rolls away when the storm ends. The Sandstorm page has ready dust colours. Its look is not final. `StreakStrength` is gone.

**Sand piles up (new, off by default).** During sandstorms sand collects on the ground and on object tops and coats walls that face the wind. It drifts behind obstacles, takes footprints, thins out over a day of game time and washes away faster in rain. It is drawn by the Snow accumulation effect, which has to be on. Settings are under `[_Shaders.SandAccumulation.Main]`.

**Blood in snow and puddles (new, off by default).** Wounds, deaths and badly hurt actors stain snow cover and rain puddles red. Dry ground keeps the game's own blood.

**Blood on your weapon and hands (new, off by default).** Hits close to you spatter your first-person weapon, gloves and hands; the blood runs, dries, fades and washes off in water. Needs a restart and the PBR shaders. Ported from Vegas Shaders by adeesababa.

**Skin shader, finished (off by default).** `[_Shaders.Skin.Status]` now gives faces and bodies a soft, coloured shadow edge, light coming through ears when you look toward the sun, and real highlights, with the game's FaceGen colours. The earlier skin files were unfinished and have been replaced. `Attenuation` and `SpecularPower` are gone; `Roughness`, `SpecularStrength` and `Translucency` are new. Restart after turning it on.

**Rain wetness on people (new, off by default).** In rain, people and creatures turn glossy and bead with drops, and dry again after it stops or indoors. Clothes and armour need PBR on; faces need the Skin shader. There is no roof check for characters yet, so someone under a porch still gets wet. Settings are under `[_Shaders.ActorWetness.Main]`; restart after turning it on.

**Sunlight through grass (new, off by default).** Grass glows when you look toward the sun and darkens toward its roots. Only the grass pixel shaders are replaced, so LOD Flicker Fix keeps working. Tree leaves are not covered: the game draws them like any other cut-out object. Settings are under `[_Shaders.GrassLighting.Main]`; restart after turning it on.

**A second, higher cloud layer (off by default).** The volumetric clouds can add a thin mid-height layer, as patches or in rows (a mackerel sky). Some cloud looks use it; `MidStrength` under `[_Shaders.VolumetricClouds.Main]` sets it for the rest.

**Mist pockets (new, off by default).** Patchy ground mist gathers in hollows and near water, mostly at dawn and dusk and after rain. It needs the volumetric fog on, and it reaches as far as the shadow system's top-down map (`Distance` under `[_Shaders.ShadowsExteriors.Ortho]`). Settings are the `Mist...` keys under `[_Shaders.VolumetricFog.Main]`.

**A desert haze preset.** `Presets\MojaveHazeAfternoon.ini` gives clear Mojave afternoons a dusty, warm horizon with heat shimmer. It is in the release's `NVGX Optional Presets` folder; copy it into your `NVRPresets` folder to use it. It has not been tuned in game yet.

**Deep snow trails (off by default).** With footprints on, `TrailDepth` under `[_Shaders.SnowAccumulation.Depth]` turns the prints near you into dips with walls, a shaded floor and a rim of pushed-up snow. They fill in while it snows. This is a screen trick: the ground itself does not move, so feet stay on top and a print seen edge-on has no real cut.

**Volumetric clouds: steadier march.** Each cloud pixel now spreads its samples evenly over its own updates, which should reduce layering. New `MarchSpacing` (off by default) under `[_Shaders.VolumetricClouds.Main]` takes finer steps where the ray enters the clouds and longer, smoother ones behind.

**Cloud shafts (new, off by default).** `CloudShafts` under `[_Shaders.VolumetricLight.Main]` lets the volumetric clouds shade the air, far into the sky. `CloudMask` under `[_Shaders.GodRays.Main]` makes god rays come through the gaps in the clouds, and `Dither` there breaks up stripes in the rays.

**Sounds (new, off by default).** Wind loops and gust whooshes in sandstorms and snowstorms, and a crunch under footsteps on snow. All are CC0 recordings, credited in `THIRD-PARTY-NOTICES.txt`.

**Lightning colours.** Strikes can keep the cold white, take the weather's lightning colour, or pick one of four colours per strike.

**Skip redundant shader constants is on by default.** NVGX no longer sends the GPU shader values it already has, with no intended change to the picture. Measured at +3 FPS at the Mojave Outpost, +8 on the Strip and +6 in the Tops (native D3D9). The switch is `SkipRedundantConstants` on the Performance page.

**Documentation.** Every section of the documentation has a header image in the western style.

**Preset converter.** A small Windows program turns an older preset into an NVGX one: drag a preset file, folder, .zip or .7z onto it. It keeps your values, renames what NVGX renamed, turns settings NVGX does not have into comments with the reason, and always keeps your originals: a folder or file is converted where it is, with each old file kept beside it as `.original`, and an archive is left alone with the converted files in a new folder. It has a built-in help screen. After converting, it lists NVGX features your preset does not use yet, without adding them. Source and build script are in `tools\PresetConvert`.

**User guide.** It now has a section for each new feature and marks the ones that have not been confirmed in game.

**Thanks** to Sneeze for the textures he has provided for NVGX.

**Fixes**
- The menu's Save no longer writes location preset values into your settings file. A change to a setting a preset controls now goes into that preset's INI (the one active where you made it); with no preset active, and for menu colours, keys and general settings, it goes into your settings file.
- A shadow Quality value NVGX does not know, or Custom with no custom shadow map settings, now falls back to quality 3 and writes a warning to the log. Not yet confirmed in game.
- Volumetric clouds no longer ship with a forced look, which showed one sky in every weather. Each weather now picks its own.
- Bloom's AntiFlicker no longer spreads single bright pixels into round discs.
- Snow footprints no longer show as small blocks.
- The edge of the snow cover no longer shows steps.
- Drawing a dark weapon no longer brightens the whole picture: the first-person weapon is left out of auto exposure.
- Sun shadows are meant to stop snapping when you cross into a new cell or after a hitch, and the sun used for them stays above the horizon while the real sun is up. Not yet confirmed in game.

<a id="30-2026-12-03"></a>
![3.0 (2026-12-03)](docs/images/headers/changelog-30-2026-12-03.png)

**Picture-in-picture scopes (B42 Optics).** NVGX now draws the scope picture with the scope camera's own view settings. This is meant to remove the black stair-stepped outlines on road cracks in the scope and to match its sky to the main view. By default parallax is off inside the picture, and water there uses the game's own shaders. The new settings are under `[_Main.Main.Scope]`: `Detect`, `OwnCamera`, `Shaders`, `Water` and `Clouds`. Scope camera handling adapted from Vegas Shaders by adeesababa.

**Snow is on by default.** Falling snow, snow building up over time (drifts, melting near lamps, fires and in the sun), footprints, ground snow textures, snow on object tops and snow on the lens are now on in the defaults. They only show while it snows; a preset or your toml can still switch each one off.

**Locations is always on.** The built-in Cartographer now runs whenever `Cartographer.esp` is not loaded. The `[_Main.Main.Locations] Enabled` setting and its menu entry are gone; an old value in your toml is ignored.

**Renamed to NVGX: New Vegas Graphics Extender**.
- The DLL is now `NVGX.dll` and the log is `NVGX.log`. The settings files (`NewVegasReloaded.dll.toml` and the others) and the `Data\Shaders\NewVegasReloaded` folder keep their names, so your settings, preset mods and shader addons keep working.
- NVSE now sees the plugin as `NVGX`. NVGX also ships a small `NewVegasReloaded.dll` so mods that look for that plugin name or file still work. It reports version 441.
- The game closes with a message if a real `NewVegasReloaded.dll` is installed in place of that file.

**Look**
- New **Sky colours** page (New features, Look tab) lets presets set the outdoor colours that normally come from the weather: sky, fog, ambient light, sunlight, sun disk, stars, horizon and the vanilla cloud layers. Turn off "Use the weather's colours" and five time tables (sunrise, day, high noon, sunset, night) take over. A Strength slider mixes the weather's colours with the tables. Vanilla and NVGX shaders, actors, grass, LOD, water, fog and clouds all follow the tables. "Copy from current weather" fills them from the weather you're standing in, so the picture stays the same until you change a colour. The values blend through location, weather and time presets like any other setting. It's off by default, which keeps the weather's colours and the stock picture. Interiors and underwater fog don't change, and lit windows at night still follow the weather.

**Rain and snow**
- Rain now makes every exposed surface look wet, and puddles fill up in hollows and potholes over game hours, then dry after the rain. They reflect the sky, the clouds and the scene, and footsteps ring in them. This comes with the existing WetWorld switch, which is on by default.
- WetWorld has a `Quality` setting (1-3) for how far puddle reflections reach, and the rain look on PBR objects and terrain was retuned.
- Snow is detected by the weather's precipitation model, so snow weathers typed as cloudy or rainy count too, and it stays right after loads and time jumps.
- Icy water: outdoor water freezes while it snows and thaws afterwards (`[Shaders.Water.Ice]`, off by default, looks only).
- Volumetric clouds: the cloud look now follows the weather and the game time, and the sky fills in overhead while it rains or snows.
- Lightning has a `Thickness` setting.

**Menu and tools**
- A compiling screen with a progress bar replaces the apparent freeze while shaders build.
- The shader cache clears itself when the DLL version changes.
- Location presets can have their own time-of-day slots.
- The weather page lists the weathers in your load order and has Force rain, Force snow, Force sandstorm and Release buttons.
- New `NVRForceRain` console command.
- Script hotkeys are blocked while the menu is open, and keys a script has disabled still work in the menu.
- New [user guide](docs/USER_GUIDE.md).
- The user guide covers rain, snow, ice, forced weather and B42 Optics scopes.
- The README has image headers and says up front that the defaults trade a little visual quality for performance.

**Fixes**
- PBR objects no longer show black blocks (seen with TTW).
- Occlusion culling no longer hides objects with particle effects, which made dust blink.
- No more white sun glint and ripple blowout in rain.
- Weather transitions no longer stick or blend in from the look you had when the game loaded.
- The lens effect is off while the Pip-Boy is open, which removes a pink tint.
- Snow no longer flickers onto lakes and ponds for single frames.
- Fades with a duration of zero no longer break, and loading an older save mid-fade no longer overshoots.

<a id="21-2026-11-30"></a>
![2.1 (2026-11-30)](docs/images/headers/changelog-21-2026-11-30.png)

**Menu**
- New **see-through edit mode**: press Home while the menu is open and its backgrounds go almost clear, so you see the picture change as you edit. Text and controls stay solid, with a dark shadow so they read over a bright sky. The key is on the Keybinds page, and the opacity (`EditOpacity`, 0.1 by default) is on the Style page.

**Preset editor (Locations > Presets)**
- New button for adding settings to a graphics preset: pick an effect section from a searchable list and add some or all of its settings with their current values.
- Settings in a preset now get proper controls: a checkbox for on/off values, a number box for whole numbers, a slider for decimals, and the setting's description as a tooltip.
- New keys follow the file's own style (`key = value` or `key=value`).
- Locations no longer needs any Cartographer files. Without `Settings.ini` the graphics presets are on, without `NVR.ini` weather presets still apply, and the editor creates the folders and files when you save. Cartographer preset mods still work and take over when installed.

**Fixes**
- PBR mode 2 and material rules: objects no longer blink or swap their metal look when you turn the camera. Objects drawn in one batch used to keep the first object's material values; every object now gets its own.

<a id="20-2026-11-30"></a>
![2.0 (2026-11-30)](docs/images/headers/changelog-20-2026-11-30.png)

The first release under version 2.0, and the name changes again.

**Speed**
- **SkipRedundantConstants**: shader constants that did not change are not sent again. In the test scenes about 82% of the pixel and 48% of the vertex uploads were skipped.
- **BatchBoneUploads**: skinned meshes send their bone matrices in one call per partition.
- **PortalLightPriority** (off by default): in interiors, shadow slots go to the lamps in visible rooms first.
- Ortho map redraws can be limited (`LimitFrequency`), and the WetWorld pass runs before the fused composite instead of breaking it.

**New looks** (all off by default; most come from the P84 fork and are credited in the third-party notices)
- Volumetric clouds, with cloud shadows on the sunlight and in the water reflection, and smooth weather transitions. Each weather type picks from its own set of cloud looks: heaped clouds in fair weather, flat grey layers and dark storm skies in rain. A weather counts as rainy when it has rain particles or lightning, whatever its type says.
- Lightning: strikes 2 km away or further, drawn from 30 bolt textures made from the Resource Boy lightning pack, with thunder from CC0 recordings. There are no close strikes.
- Physical sky, VolumetricFog, VolumetricLight, Sandstorm, HeatHaze, TAA, the P84 bloom look and half-resolution GTAO (AmbientLight).
- Terrain Variation and Terrain Blending (restart needed), HueSafeClip tonemapping and a Parallax night-shadow switch.
- Tonemapper 11, Khronos PBR Neutral: texture colours stay as they are and only the brightest parts roll off to white.
- LUT: night and interior slots, PNG and 2-D strip LUTs, an in-game grade editor and bake, and a drag-and-drop converter in `tools`.
- **PBR Mode** switch: 0 original, 1 our PBR (hemisphere ambient, specular from the specular mask, roughness from gloss), 2 original shaders with the P84 metal look and per-texture material rules. Restart to apply.
- Sun: disk colour forcing, a Sun page with a colour picker, and sun shadows that glide instead of stepping (`SmoothingTime`, default 4 s; 0 gives the old per-frame behaviour).

**Menu**
- A **New features** page, with Look, Effects, PBR and Performance tabs, has a switch for every feature this build adds. A Weather page holds all weather controls.
- The menu header and the line on the main menu use the colour you pick on the Style page.
- Every number setting has a box to type the value into.
- The LUT switch and the other p84-named switches now read and write the same setting.
- Version info and texts no longer carry the upstream version number. `Compat.OriginalBehaviour` still switches back to stock behaviour, and existing tomls keep working.

**Fixes**
- With PBR on, objects no longer get brighter or darker as the camera turns. The sky reflection is now kept for metals, and sunlight on a surface no longer depends on where you look from.
- The PBR metal look stays off by default: it judged metal by colour and turned sandbags and other dull tan or grey surfaces gold.

**Other**
- The test runner, the `[Bench]` frame logger and the location tests are no longer in the release DLL; they are built only in the developer configuration.
- Locations settings are written without a full settings rebuild.

<a id="v12-2026-11-23"></a>
![v1.2 (2026-11-23)](docs/images/headers/changelog-v12-2026-11-23.png)

A new name for the project.

**Speed**
- Built-in **occlusion culling** (Conor's Occlusion Culling plugin, integrated): objects, land, grass, trees, NPCs and doors that are completely hidden behind something are not drawn. On by default; you no longer need the separate plugin. Under *Main > Main > Occlusion*.
- Three parallax/terrain speed-ups ported from Vegas Shaders: **SkipEmptyLayers** (land layers that contribute nothing are skipped), **IsoHeightTaps** and **ParallaxLite** (cheaper parallax, a little lossy; both are part of the Performance preset).
- **HiddenObjectCulling** (from Vegas Shaders): later lamp passes of objects that were not visible are skipped.
- The occlusion culling, HiddenObjectCulling, IsoHeightTaps and ParallaxLite defaults are now **on** (each can be switched off in *Main > Main > Performance* / *Occlusion*). See the performance section of the README for what was measured, and what was not.

**Locations (built-in Cartographer)**
- New **Locations window** (Delete key by default): a preset manager for the Cartographer files (create, duplicate, delete, edit and save presets, see which locations use a preset) and a *Current location* tab showing what was applied where you stand.
- **Go**: teleport to any location a preset is used for, from the "Used by" list. Worldspaces land in the middle of their map instead of cell 0,0, and the teleport runs from the game's main loop (an earlier version froze the game).

**Menu**
- The Settings and Locations windows were redesigned: a fixed header bar with search and Save/Revert, a resizable sidebar, value columns that line up (and scroll sideways instead of squashing), sliders whose value no longer sits under the handle, and no more cut-off text.
- **Typing now works** in the menu (search box, value boxes, preset names): keys are read from DirectInput, because the game window never received them in some setups.
- Rows locked by the **Performance preset are editable**. They carry a PRESET badge, Reset goes back to the preset's value, and your edits are saved under `_Preset.Performance` in your toml.
- New **Keybinds** page: rebind every hotkey (menu, Locations, save, occlusion toggle and compare, screenshot, shader trace, fly camera) by pressing the new key, with Clear and Reset, and a warning when two bindings use the same key.
- Preview program for the menu layout (`tools/MenuPreview`, developers only).

<a id="v11-2026-11-23"></a>
![v1.1 (2026-11-23)](docs/images/headers/changelog-v11-2026-11-23.png)

Fixes for people whose game wouldn't reach the main menu.
- A popup tells you what is missing when only part of the zip was installed (the DLL without its defaults file or shaders), instead of a black screen and a crash.
- No more crash in the shadow setup when a shadow shader fails to load.
- New `StartupLog` switch under `[_Main.Main.Profiler]` (off by default): logs every startup step, your Windows/game/DXVK versions and every plugin DLL.
- The GPU profiler and cell-change timing logs are off by default.
- DXVK `dxvk.conf` makes the launcher report the same AMD GPU as the game.

<a id="v10-2026-11-23"></a>
![v1.0 (2026-11-23)](docs/images/headers/changelog-v10-2026-11-23.png)

First release, everything in one zip. The base optimizations (no full-frame copies between effects, smaller AO and god-ray buffers, merged lamp shadows, culled shadow cube maps, a lighter depth buffer), a Performance preset (on by default, trims sun and lamp shadows for about 2 ms per frame), the built-in Locations feature (Cartographer inside the DLL, applied during the loading screen), batched script settings, and an optional DXVK 3.1.1 package.
