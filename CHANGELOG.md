<a id="changelog"></a>
![Changelog](docs/images/headers/changelog-changelog.png)

NVGX: New Vegas Graphics Extender. Newest first. Dates are YYYY-MM-DD.

<a id="unreleased"></a>
## Unreleased

- New: shadows sink into water instead of lying on its surface (`[Shaders.Water.Shadows]` `Sink`, on). What the water mirrors stays lit; the shadow shows on the bed and in the water below, shifted where the refracted sunlight would have gone, and fades at shallow viewing angles where water is mostly a mirror. `Strength` and `Depth` tune it.

<a id="400-2026-12-16"></a>
## 4.0.0 (2026-12-16)

A new optional DXVK build that NVGX runs compute versions of its effects on, new contact shadows, motion blur, hair and water, faster water reflections and far shadows, and a lot of rain, snow and lighting fixes.

DXVK:

- New: the optional DXVK download is now DXVK 3.2.1-nvgx. It keeps the smooth grass, leaf, hair and fence edges from before, and adds a compute interface for NVGX. With it loaded, NVGX runs faster compute versions of bloom, the specular, snow and screen-space shadow blurs, contact shadows and the puddle reflections on its own. Each has a `...Compute` switch on its effect's page. With stock DXVK or plain D3D9 those switches are greyed out and the normal versions run. NVGX.log and the menu say which DXVK it found.
- New: FFT ocean waves and crest foam on large outdoor water (`OceanFFT`, on with the NVGX DXVK build only). `OceanStrength` and `OceanFoam` tune them.
- New: bounced light (`GIStrength` under Ambient light, off by default). Surfaces pick up the colour of the lit surfaces around them. It runs in compute with the NVGX DXVK build.
- Changed: when a texture can't get memory, this DXVK build crashes instead of leaving the texture black. Black hills after a long session came from that. The crash log and NVGX.log's `[Mem]` lines then show what ran out.

New looks:

- New: contact shadows. Small, sharp shadows where things touch the ground, like boots, rocks on sand, fence posts and grass roots. They replace the old screen-space shadow pass (`ContactMode` 1, on). `ContactMode` 0 brings the old one back. About 0.3 ms at 1440p.
- New: motion blur that follows each pixel's distance (`Mode` 1 under Shaders > MotionBlur, off by default). Near and far things blur by different amounts, edges stay clean and your weapon stays sharp. `Shutter` and `CameraMove` tune it. `Mode` 0 is the old blur.
- New: hair shading (Shaders > PBR > Hair, needs PBR on). Hair gets two highlight bands across the strands and softer shading instead of the plastic shine.
- New: trees, bushes, fences and grass stay full in the distance instead of thinning out (`Mode` 1 under PBR > Foliage and GrassLighting > Foliage). Mode 2 adds a stable noise pattern for the edges when transparency multisampling is off.
- New: rivers can flow (`FlowSpeed`, `FlowDirX`, `FlowDirY`, meant for location presets), long wind swells break up the repeating pattern on large water (`SwellStrength`, `SwellScale`), and sunlight patterns show on shallow beds seen from above (`causticsAbove`).
- New: footprints on dirt, scrub and sand without any snow (Shaders > MaterialFootprints, off by default). They fade after `Lifetime` seconds, and `NearbyActors` gives up to three people near you prints too.
- New: six more fantasy night sky styles, 6 to 11. Style 6 is the real sky over the Mojave for the game's date and hour (`Latitude`, `RealDate`, `CityGlow` for the glow of Vegas). The sky is now baked into a texture and fades over `FadeSeconds` when the colours change.
- New: screen-space reflection options for puddles. `ReflectionTrace` 1 catches thin poles and edges the fixed steps miss, and `ReflectionLit` 1 shows the finished picture of the last frame in the reflection.
- Changed: Clouds (HorizonClouds) has a `RenderScale` slider (0.25 to 1.0, default 0.5) in place of the old 0/1/2 `Resolution` switch, and `EdgeDefinition` for crisper cloud edges.

Faster:

- New: water can now reflect what's on screen instead of the game drawing the whole world a second time just for the water. Where a reflection runs off the screen, you see the sky and clouds. It saves about 1 to 2.5 ms when water is in view. The downside is that things off screen, like a cliff behind you, don't show up in the water. It's on by default through the Performance preset. The setting is `Mode` 1 under Shaders > Water > ScreenReflections. Restart after turning the preset on.
- New: `WaterReflectionSkip` stops drawing the water reflection when there's no water on screen. `WaterReflectionHalfRate` redraws it every other frame when water covers less than 5% of the screen. Both are off by default.
- New: `NormalsSinglePass` skips two blur passes on the surface direction buffer (about 0.3 ms). `LampShadowFarEveryOther` redraws far lamp shadows every other frame. Both are off by default.
- Changed: the surface direction buffer that AO, specular, fog, snow, wetness and other effects read is now half the size (`NormalsPacked10`, on). If your card can't do it, it falls back to the old one.
- Changed: clouds in water reflections now come from a small sky map (`ReflectionMapSize`, 256). That's about 1 ms back on DXVK and 0.3 ms on D3D9. Set it to 0 for the old way.
- Changed: the far (LOD) sun shadows only rebuild when something they depend on changes (`LodOnDemand`, on). If people or other moving things are in them, they rebuild once a second (`LodMovingSeconds`).
- Changed: the puddle effect turns itself off once the puddles have dried up.
- Removed: the culling governor. Occlusion culling and hidden object culling now run wherever you have them on. The `Governor` key under Occlusion is gone.

Fixed:

- Rain puddles. Water now fills a hole up to its lowest edge at one flat level. Before, half the hole could be dry and the other half wet. Waves sit on the water and don't bend over the sides anymore. The edges don't flicker, and water stays off walls, kerbs and the sloped edges of road slabs.
- Damp concrete looked melted in the rain. The rain rings were bending the picture on ground that had no water on it.
- Rain wetness on people did nothing unless it was on when the game started. Skin and hair now look wet and shiny. Before, the drops showed up as bumps on the skin.
- Footprints were hard to see, and some scrub and grass ground didn't get any.
- Snow flickered on water.
- Snow on rivers and lakes came and went as you turned the camera. Shallow and distant water got snow too.
- A thin strip of snow showed on water along the right and bottom edges of the screen.
- The flashlight beam (`ProjectedBeam`) washed out everything it hit and did nothing in some spots. Now it has a bright middle that fades out to the edge, and you can still see textures in it. The default colour is white now. It used to be yellow, so a preset with its own `ColorB` keeps its tint until you raise that value.
- Box shapes showed around people in rain and snow, because they counted as roofs.
- A new night sky style took a while to show up. Now it switches right away.
- Brightness jumped when you crossed a cell border outdoors.
- Compute contact shadows got stuck on the slower D3D9 version for the rest of the session after one frame with no light to trace.
- The picture flickered at night in the rain in Honest Hearts and mods that use it, like 3D Rain. The mist in that rain was as bright at midnight as at noon, so the screen lit up every time some blew past. Now it follows the light outside. `MistLight` on the rain page controls it, and 0 brings back the old look.
- See-through parts of people and creatures, like wings, fur and torn skin, cast a solid shadow from the sun, lamps and the flashlight. Now only the visible parts cast one.
- B42 Optics scopes had no sun shadows. The scope picture now gets sun, contact and cloud shadows. `Shadows` under Main > Main > Scope turns them off.
- Clouds (HorizonClouds) looked blotchy and flat with a low sun, with pale blobs on grey sheets. Now clouds shade their own bumps at any sun height. The mid deck was a solid slab, so `MidDensity` now defaults to 0.2 (was 1.0) and sunlight gets through it.
- Stripes showed in the bounced light on flat ground.
- The game crashed at startup when the shadow settings loaded before the sun shadows.

Changed:

- The memory log (`MemoryLog`) is now off by default. Every `MemoryLogSeconds` it scans the game's whole memory map. That's quick on Windows, but it can cause a short hitch on Proton/Wine. Turn it on when you need `[Mem]` lines for an out of memory crash.

<a id="370-2026-12-12"></a>
## 3.7.0 (2026-12-12)

A new cloud renderer called Clouds (off by default), cloud and fog colour per location, and fixes for shadows and PBR.

- New: Clouds, a second cloud renderer. It's under Shaders > HorizonClouds, or the Clouds button in the menu sidebar, and it's off by default. It draws 3D clouds from weather maps that say where clouds form, how much sky they cover and how tall they get. Each weather type (Pleasant, Cloudy, Rain, Snow, and Clearing after rain) picks from its own maps. Above the low clouds there's a thin mid deck, then flat alto and cirrus layers. It also casts cloud shadows on the ground, shows up in water reflections and lights up with lightning.
- New: a Look slider at the top of the Clouds page. Soft decks (the default) gives you broad, soft clouds with lots of cover. Crisp cumulus gives lumpier, sharper clouds with more blue sky. Custom leaves everything to your presets.
- New: cloud presets in `Data\NVGX\CloudPresets`. Eight come with the mod. You can preview, assign, save and edit them on the Clouds page.
- New: clouds you can see change slowly, over a few minutes (`HoldUntilLoad`, `ChangeMinutes`). Big changes, like a new weather map, wait for a loading screen or for you to wait or sleep.
- New: while Clouds is on, Volumetric Clouds draws nothing, so you never get both at once.
- New: cloud and fog colour per location, and a thick fog bank low over the ground.
- New: `ShadowMaps.ThinCasterDebug` for tracking down stray wire shadow lines.
- Faster: Clouds skips parts of the screen with no sky, jumps over clear sky, uses fewer light samples deep inside clouds and drops fine detail far away. Each of these has its own switch.
- Fixed: wires keep a solid shadow line, because thin objects get an outline in the shadow. Only the thin parts of a mesh get it now, so roads, roofs and rocks don't cast their triangle edges as extra lines anymore.
- Fixed: skinned meshes without a skin partition cast a frozen second shadow.
- Fixed: setting values can now be up to 511 characters long. This fixes a crash with long cloud map lists.
- Fixed: a script's `set <Shader>.Status Enabled` now reads a stored `true` as on.
- Fixed: with the metal look on (PBR mode 2, MetalOn or material rules), some interior surfaces got a light grey sheen from some camera angles and went dark again from others. The floors in Hopeville Missile Silo are one example. The extra highlight passes the game draws for some objects had no texture colour, so they took the surface for bare metal and put a white reflection on it. Those passes don't guess metal anymore.
- Fixed: PBR debug views 1 to 4 (roughness, specular level, metallic, normal) changed as the camera turned. The screen effects that shade or relight the frame are now skipped while one of them is on.
- The Debug settings (DebugMode, DebugVar1-4, TraceShaders) are now on the Performance page of the menu.

<a id="361-2026-12-11"></a>
## 3.6.1 (2026-12-11)

A license update, plus two fixes added on 2026-12-12.

- New: name and branding terms ([NAME-AND-BRANDING-TERMS.md](NAME-AND-BRANDING-TERMS.md)). Forks can use the code under the GPL, but they can't use the NVGX name or say they're official.
- New: the NVGX art and documentation have their own license, CC BY-NC-ND 4.0 ([ASSETS-LICENSE.md](ASSETS-LICENSE.md)).
- Fixed (2026-12-12): in PBR mode, glossy surfaces in interiors went black when a lot of lights reached them.
- Fixed (2026-12-12): Volumetric Clouds showed blocky patches while the clouds changed, like during a weather fade. The changes blend smoothly now.

<a id="360-2026-12-10"></a>
## 3.6.0 (2026-12-10)

Shaders compile a lot faster at startup. With an empty shader cache, the wait went from about 5 minutes to about 12 seconds on a 16 thread CPU.

- Faster: shaders and effects now compile with Windows' newer shader compiler (d3dcompiler_47) on every CPU thread at once. The old D3DX compiler did them one at a time. The new `ShaderCompileThreads` setting (Main > Performance) sets how many threads to use. 0 uses all of them (the default) and 1 compiles one at a time like before. If the game runs low on memory, compiling pauses until some frees up.
- Faster: on later launches, shaders whose files haven't changed load straight from the cache without being read and checked again.
- Faster: Volumetric Clouds and Snow Lens compile several times faster, and Volumetric Clouds runs a bit faster on the GPU too.
- The first launch after updating recompiles everything once, because the old compiler's cache gets replaced.
- The name shown at startup, on the main menu and on the compile screen now includes the version.
- Fixed: in PBR mode, rocks and other tilted meshes changed colour when they switched to LOD. The sky and ground ambient split now uses true world up.
- New: NVGX won't start if NVHR (New Vegas Heap Replacer) is installed, because NVHR made it crash. A message tells you why.
- The NVAC check now finds renamed copies of NVAC too.

<a id="350-2026-12-08"></a>
## 3.5.0 (2026-12-09)

The new effects are off by default. Mesh edge blending and terrain blending work, but both are still pretty buggy, so be careful with them.

- New: mesh edge blending (Shaders > MeshBlend, off by default). It softens the hard line where two meshes cut into each other, like a rock sunk into the ground. `Strength` goes up to 4, and above 1 the blended band gets wider too. Leaves, grass and water are left alone.
- New: forward shadows (Shaders > ShadowsExteriors, `ForwardShadows`, off by default). NVGX's own object, land and parallax shaders tell the shadow pass how much of each pixel's light comes from the sun. That way sun shadows only dim sunlight, and lamps, fires and glowing things stay lit inside them. Trees, grass, skin and the weapon get shadowed like before.
- New: a memory log (`MemoryLog`, on by default). NVGX.log gets `[Mem]` lines showing how much of the 4 GB a 32 bit game can use is taken, the biggest free block left and how much NVGX itself is using. They're written at startup, on every cell change, every `MemoryLogSeconds` (60) and when memory runs low. If the game runs out of memory, send NVGX.log with the crash report.
- New: the profiler can also write `NVGX.profile.csv` (`Csv`, off by default). It has one row per number, plus your GPU, CPU, RAM and resolution at the top of each session. It opens in Excel. The profiler has to be on.
- Fixed: the blood splash on the screen (BloodLens, off by default) never showed up in New Vegas. Now it shows when a hit takes at least `MinDamage` health (2), with a 60% `Chance`. A hard fall counts too. How long it lasts is now `Duration`, in seconds, which replaces `Time`. The splash has a new look too. Every hit is different, with pooled and thin blood, spray and runs.
- Checked in game: blood on your weapon and hands now shows from real hits, and blood in snow and puddles (hits on bodies too) works with its smoother look. Both had been marked unconfirmed since 3.1. They stay off by default.
- Checked in game: the skin shader, deep snow trails (still subtle), forward shadows on lamp lit walls, the menu on Proton/Wine, the preset saving changes, and starting without LOD Flicker Fix. The sandstorm look isn't marked as being reworked anymore.
- Checked in game: mesh edge blending, the new rain puddles (they look a lot better), the Ambient Light flicker fix, the memory log and the purple surfaces at night in PBR mode 0.
- Known issue: terrain blending and mesh edge blending are pretty buggy. Both are off by default. Be careful turning them on, and turn them off again if something looks wrong.
- Known issue: with sand piling up on, the amount of sand on walls and windows can change as you turn the camera.
- LOD Flicker Fix isn't required anymore. NVGX doesn't close the game when it's missing. It's still recommended. The requirements page now lists Vanilla Plus Terrain, which NVGX has always needed.
- Fixed: with Ambient Light's `Temporal` on, the occlusion flickered around lamps.
- Changed: Ambient Light's `Temporal` is now off by default, because it could make the shading shimmer.
- Fixed: skin could look wet or plastic with PBR on. Actor skin stays matte now. `[Shaders.PBR.Main] SkinRoughness` sets how matte (default 0.8, 0 turns it off).
- Fixed: surfaces turned purple at night in PBR mode 0. The ambient light doesn't pick up the sky colour anymore.
- Fixed: on Linux (Proton/Wine), the menu could stop showing after opening it a few times, and the camera stayed locked. Wine sometimes says the game window is 0 pixels tall, and the menu was taking its size from the window. Now it uses the game's render size.
- Rain puddles on flat ground now fill from the level of the ground around them, stay off slopes, and don't leave a line of water along roof edges anymore.
- Saving settings doesn't copy untouched defaults into your settings file anymore. So when a later NVGX version changes a default, you get the new value. A `1` where a decimal number is expected (`1.0`) works now. Before, NVGX ignored that line. The log also gets a short summary of the preset it loaded.
- The optional DXVK download is now DXVK 3.1.1 with an NVGX patch. Grass, leaves, hair and fences keep smooth edges without the dithered see-through pattern. Set `DisableTMSAAWithDXVK = false` to use it. Its README, license and patch files are in the zip.
- Docs: a guide for the preset converter ([docs/PRESET_CONVERTER.md](docs/PRESET_CONVERTER.md)), and a user guide section listing every shadow and ambient occlusion effect.
- Preset converter: it knows the 3.5.0 settings. A preset's old blood splash `Time` becomes a comment with the reason, because NVR counted it in frames and the new `Duration` is in seconds. "New in NVGX" now lists mesh edge blending and forward shadows. It doesn't mark the skin shader, blood on weapons and hands, blood in snow and puddles, or deep snow trails as still being tested anymore.

<a id="342-2026-12-07"></a>
## 3.4.2 (2026-12-07)

Tested in game, except the sand changes.

- Fixed: grass, leaves and hair looked dithered on DXVK. NVGX now turns transparency multisampling off when DXVK is in use (`DisableTMSAAWithDXVK`, on by default).
- Fixed: the sky got darker depending on the view angle in interiors that show it. New Vegas Reloaded does this too.
- Fixed: if the settings file can't be written, the menu now tells you and keeps your changes as unsaved.
- Fixed: distant terrain flickered. `TerrainLOD` occlusion is now off by default.
- Sand now blends with the ground it lands on, thick sand is less orange, and the fine grain doesn't flicker in the distance anymore.
- The default Ambient Light `Radius` is 100 instead of 250. This shrinks the dark halo around NPCs.
- Fixed: a really high Volumetric Light `Strength` or `Density`, from a preset or a hand edited settings file, could wash the whole view out in white haze. They're capped at 3 and 2 now.
- The startup log (`StartupLog`) is now on by default, so if the game won't start, the log shows where it stopped. If your settings file already has it set to `false`, it stays off.
- New: NVGX doesn't work with NVAC (New Vegas Anti-Crash). If `nvac.dll` is installed, NVGX shows a message and closes the game. Disable NVAC and start again.
- Fixed: the menu's Blood switch wouldn't flip. It's Oblivion's blood shader, which does nothing in New Vegas. It turns on and off like the others now.

<a id="341-2026-12-06"></a>
## 3.4.1 (2026-12-06)

- Fixed: a crash when drawing the menu's Weathers page. It happened with a weather that has no editor name, or when the weather list wasn't ready yet. Those weathers get skipped now.
- Fixed: the same kind of crash in other places that look up a weather, cell or worldspace by its editor ID. That covers loading weathers with Weather mode on, the Coloring effect in cells with no editor ID, the location console command, and weather menu pages for a weather that can't be found.
- New: if New Vegas Reloaded or Vegas Shaders is installed next to NVGX, NVGX shows a message naming the file and closes the game before it can crash. Disable one of them and start again. Before, it only caught a full New Vegas Reloaded under its own file name.
- Docs: NVGX works with Tale of Two Wastelands and with your existing New Vegas Reloaded and Vegas Shaders presets. It doesn't work alongside those plugins themselves, and it doesn't work with NV Forever (NVGX is a 32 bit DLL). There's a new page listing the 805 mods from A Blue Moon 2.0 that are tested with NVGX.

<a id="34-2026-12-05"></a>
## 3.4 (2026-12-05)

- New: Aurora (off by default). Northern lights in the night sky, behind the clouds, with six ready made colour sets or your own colours. It can light the ground a little and show up in the water. Settings are under `[_Shaders.Aurora.Main]`.
- New: Fantasy night sky (off by default). Nebulae, a galaxy band, coloured stars and two moons replace the night sky, in six styles. Settings are under `[_Shaders.FantasySky.Main]`.
- New: Sun glare (off by default). A glow, aperture spikes, a ring and lens ghosts when the sun is in view. Hills, buildings and volumetric clouds hide it. Settings are under `[_Shaders.SunGlare.Main]`.
- Volumetric clouds: changing cloud looks doesn't sweep across the sky anymore. The new `MinSkyFill` (0.25) keeps some cloud around you in every weather. 0 turns the minimum off.
- Fixed: first person arm and weapon animations could break after using a door. It was caused by the `BatchBoneUploads` optimization, which is now removed. It didn't give any measurable speed gain.
- Fixed: thin sun shadows flickered as the sun moved.
- Fixed: puddles now only stay off real water, so flat ground at the same height as some other water isn't treated as water anymore.
- Fixed: with MSAA forced on, one piece of water could lose the volumetric clouds from its reflection, and which piece changed as the camera turned.
- Preset editor: changes apply right away, your edits stay while presets blend between time slots, and Reload asks before it throws away unsaved edits.
- Menu: dragging a number doesn't stutter anymore.
- Culling governor (off by default): it now only turns culling off where culling clearly makes frames take longer.
- Registered some shader constants that material rules use.

<a id="33-2026-12-05"></a>
## 3.3 (2026-12-05)

- Tonemapping page: you now pick the tonemapper by name (exteriors and interiors) instead of typing a number from 0 to 11.
- Clouds: a smaller, hand picked set of cloud skies. Eleven looks replace the sixteen from before. The ones that came out nearly empty, clumped or oddly shaped are gone. Two new fair weather skies place their clouds the way a satellite photographed them. The cloud maps take about 61 MB on disk now instead of 87 MB.
- Some cloud maps come from NASA MODIS imagery, obtained through NASA's Global Imagery Browse Services (GIBS).

<a id="32-2026-12-04"></a>
## 3.2 (2026-12-04)

- Preset editor: graphics presets now open in the same layout as the settings menu, with the effect list, switches, sliders and value boxes. Settings the preset sets have a dot and a Remove button. The rest show the value in the game and have an Add button. "All keys in the file" keeps the key and value view. The old settings picker is gone.
- The New features page is gone. Its switches are on the pages of the effects they belong to now, SkyColors is in the Shaders list, and settings that need a restart say so. The All on, All off and Defaults buttons and the cost notes went with it.
- Fixed: the Reset button didn't show in the settings tables.
- Snow, sand and puddles: fixed the ground cover coming and going as you turned or looked down. The top down height map it's checked against stays centred on the camera now.
- Sandstorm sand: rain washes it off a lot faster. `RainWash` under Sand piling up now defaults to 24, which is about one game hour for open ground.
- Snow and sand: fixed big bare patches on roads and flat ground that came and went as you looked around. Flat ground at the same height as some other water was being taken for water.
- Puddles and wet ground: the same fix as for snow, so flat ground at the same height as some other water isn't left dry anymore.
- Snow: its brightness changes a lot less with the viewing angle. It used to turn grey when you looked down.
- Blood on weapon and hands: bare first person hands get blood spots now too. Needs the Skin shader on.

<a id="311-2026-12-04"></a>
## 3.1.1 (2026-12-04)

- Clouds: the volumetric clouds drift slowly now. `WindSpeed` under Volumetric clouds defaults to 0.3 instead of 2.0, so they move at about 5 to 18 m/s with the weather's wind instead of 30 to 120 m/s. Presets that set their own `WindSpeed` keep it.
- Sandstorm: reworked again, and still not final. The dust has a new colour model (`Warmth`, `FogTint`, `MaxSaturation`) and new plume settings (`Plumes`, `PlumeScale`). Piled sand uses photographed textures with `Coverage` and `DuneScale`. Older sandstorm settings like `SheetStrength`, `RibbonStrength` and `ColorFromDust` aren't used anymore.

<a id="31-2026-12-04"></a>
![3.1 (2026-12-04)](docs/images/headers/changelog-31-2026-12-04.png)

Experimental in 3.1. These are new and not fully checked in game yet. All of them are off by default.

- Skin shader and rain wetness on people: they load and run, but nobody has judged how they look yet.
- Blood on your weapon and hands: the blood draws in its debug view, but blood from real hits hasn't been confirmed.
- Sunlight through grass: it loads, but hasn't been seen on grass yet.
- Deep snow trails: they draw, and the effect is subtle when you see it from behind.

Known issue: if ground snow turns grey and patchy as you tilt the camera, check `Range` under Ambient Occlusion, Exteriors in your preset. Really big values cause it (some older presets use 99999). The default is 30.

- Western menu: the settings menu, the Locations window, the main menu load line and the shader compile screen have a new western look, with the Rye font, gold edged buttons, star check marks and themed scroll bars. The five menu colours still recolour all of it. On the Style page, Plain body font switches body text back to a plain font, Reset to western brings back the new colours, and Black & blue brings back the old ones. If your settings file has the old black and blue defaults, you'll see western now. Colours you changed yourself are kept.
- Sandstorm (off by default, still being reworked): dust is drawn at half resolution in plumes stretched along the wind, with shadows inside it, a sun that dims in the storm and wind that comes in gusts. When the weather turns into a sandstorm, a wall of dust rolls in from upwind, and it rolls away when the storm ends. The Sandstorm page has ready made dust colours. The look isn't final. `StreakStrength` is gone.
- Sand piles up (new, off by default): during sandstorms, sand collects on the ground and on top of objects and coats walls that face the wind. It drifts behind obstacles, takes footprints, thins out over a day of game time and washes away faster in rain. The Snow accumulation effect draws it, so that has to be on. Settings are under `[_Shaders.SandAccumulation.Main]`.
- Blood in snow and puddles (new, off by default): wounds, deaths and badly hurt actors stain snow and rain puddles red. Dry ground keeps the game's own blood.
- Blood on your weapon and hands (new, off by default): hits close to you spatter your first person weapon, gloves and hands. The blood runs, dries, fades and washes off in water. Needs a restart and the PBR shaders. Ported from Vegas Shaders by adeesababa.
- Skin shader, finished (off by default): `[_Shaders.Skin.Status]` now gives faces and bodies a soft, coloured shadow edge, light coming through ears when you look toward the sun, and real highlights, using the game's FaceGen colours. The earlier skin files were unfinished and have been replaced. `Attenuation` and `SpecularPower` are gone. `Roughness`, `SpecularStrength` and `Translucency` are new. Restart after turning it on.
- Rain wetness on people (new, off by default): in rain, people and creatures get glossy and covered in drops, and dry off after it stops or when they go inside. Clothes and armour need PBR on, and faces need the Skin shader. There's no roof check for characters yet, so someone under a porch still gets wet. Settings are under `[_Shaders.ActorWetness.Main]`. Restart after turning it on.
- Sunlight through grass (new, off by default): grass glows when you look toward the sun and gets darker toward its roots. Only the grass pixel shaders are replaced, so LOD Flicker Fix keeps working. Tree leaves aren't covered, because the game draws them like any other cut out object. Settings are under `[_Shaders.GrassLighting.Main]`. Restart after turning it on.
- A second, higher cloud layer (off by default): the volumetric clouds can add a thin mid height layer, as patches or in rows (a mackerel sky). Some cloud looks use it. `MidStrength` under `[_Shaders.VolumetricClouds.Main]` sets it for the rest.
- Mist pockets (new, off by default): patchy ground mist gathers in hollows and near water, mostly at dawn and dusk and after rain. It needs volumetric fog on, and it reaches as far as the shadow system's top down map (`Distance` under `[_Shaders.ShadowsExteriors.Ortho]`). Settings are the `Mist...` keys under `[_Shaders.VolumetricFog.Main]`.
- A desert haze preset: `Presets\MojaveHazeAfternoon.ini` gives clear Mojave afternoons a dusty, warm horizon with heat shimmer. It's in the release's `NVGX Optional Presets` folder. Copy it into your `NVRPresets` folder to use it. It hasn't been tuned in game yet.
- Deep snow trails (off by default): with footprints on, `TrailDepth` under `[_Shaders.SnowAccumulation.Depth]` turns the prints near you into dips with walls, a shaded floor and a rim of pushed up snow. They fill in while it snows. It's a screen trick. The ground itself doesn't move, so feet stay on top and a print seen from the side has no real cut.
- Volumetric clouds, steadier march: each cloud pixel now spreads its samples evenly over its own updates, which should cut down on layering. The new `MarchSpacing` (off by default) under `[_Shaders.VolumetricClouds.Main]` takes finer steps where the ray enters the clouds and longer, smoother ones behind.
- Cloud shafts (new, off by default): `CloudShafts` under `[_Shaders.VolumetricLight.Main]` lets the volumetric clouds shade the air, far into the sky. `CloudMask` under `[_Shaders.GodRays.Main]` makes god rays come through the gaps in the clouds, and `Dither` there breaks up stripes in the rays.
- Sounds (new, off by default): wind loops and gust whooshes in sandstorms and snowstorms, and a crunch under your feet on snow. They're all CC0 recordings, credited in `THIRD-PARTY-NOTICES.txt`.
- Lightning colours: strikes can stay cold white, use the weather's lightning colour, or pick one of four colours per strike.
- Skipping repeated shader values is on by default: NVGX doesn't send the GPU shader values it already has, and the picture isn't meant to change. Measured at +3 FPS at the Mojave Outpost, +8 on the Strip and +6 in the Tops (native D3D9). The switch is `SkipRedundantConstants` on the Performance page.
- Docs: every section of the documentation has a header image in the western style.
- Preset converter: a small Windows program that turns an older preset into an NVGX one. Drag a preset file, folder, .zip or .7z onto it. It keeps your values, renames what NVGX renamed, and turns settings NVGX doesn't have into comments with the reason. It always keeps your originals. A folder or file gets converted where it is, with each old file kept next to it as `.original`. An archive is left alone, and the converted files go in a new folder. It has a built in help screen. After converting, it lists NVGX features your preset doesn't use yet, without adding them. The source and build script are in `tools\PresetConvert`.
- User guide: it has a section for each new feature now, and marks the ones that haven't been confirmed in game.
- Thanks to Sneeze for the textures he's provided for NVGX.

Fixes:

- The menu's Save doesn't write location preset values into your settings file anymore. If you change a setting a preset controls, it goes into that preset's INI (the one active where you made the change). With no preset active, and for menu colours, keys and general settings, it goes into your settings file.
- If the shadow Quality value is one NVGX doesn't know, or it's Custom with no custom shadow map settings, it now falls back to quality 3 and writes a warning to the log. Not yet confirmed in game.
- Volumetric clouds don't ship with a forced look anymore. That forced look showed the same sky in every weather. Each weather picks its own now.
- Bloom's AntiFlicker doesn't spread single bright pixels into round discs anymore.
- Snow footprints don't show up as small blocks anymore.
- The edge of the snow cover doesn't show steps anymore.
- Drawing a dark weapon doesn't brighten the whole picture anymore. The first person weapon is left out of auto exposure.
- Sun shadows should stop snapping when you cross into a new cell or after a hitch, and the sun used for them stays above the horizon while the real sun is up. Not yet confirmed in game.

<a id="30-2026-12-03"></a>
![3.0 (2026-12-03)](docs/images/headers/changelog-30-2026-12-03.png)

- Picture in picture scopes (B42 Optics): NVGX now draws the scope picture with the scope camera's own view settings. This should get rid of the black stair stepped outlines on road cracks in the scope and make its sky match the main view. By default parallax is off inside the scope, and water there uses the game's own shaders. The new settings are under `[_Main.Main.Scope]`: `Detect`, `OwnCamera`, `Shaders`, `Water` and `Clouds`. Scope camera handling is adapted from Vegas Shaders by adeesababa.
- Snow is on by default: falling snow, snow building up over time (drifts, and melting near lamps, fires and in the sun), footprints, ground snow textures, snow on top of objects and snow on the lens are all on in the defaults now. They only show while it snows. A preset or your toml can still turn each one off.
- Locations is always on: the built in Cartographer now runs whenever `Cartographer.esp` isn't loaded. The `[_Main.Main.Locations] Enabled` setting and its menu entry are gone. An old value in your toml gets ignored.

Renamed to NVGX: New Vegas Graphics Extender.

- The DLL is now `NVGX.dll` and the log is `NVGX.log`. The settings files (`NewVegasReloaded.dll.toml` and the others) and the `Data\Shaders\NewVegasReloaded` folder keep their names, so your settings, preset mods and shader addons keep working.
- NVSE sees the plugin as `NVGX` now. NVGX also comes with a small `NewVegasReloaded.dll`, so mods that look for that plugin name or file still work. It reports version 441.
- If a real `NewVegasReloaded.dll` is installed in place of that file, the game closes with a message.

Look:

- New Sky colours page (New features, Look tab). Presets can set the outdoor colours that normally come from the weather: sky, fog, ambient light, sunlight, sun disk, stars, horizon and the vanilla cloud layers. Turn off "Use the weather's colours" and five time tables (sunrise, day, high noon, sunset, night) take over. A Strength slider mixes the weather's colours with the tables. Vanilla and NVGX shaders, actors, grass, LOD, water, fog and clouds all follow the tables. "Copy from current weather" fills them in from the weather you're standing in, so the picture stays the same until you change a colour. The values blend through location, weather and time presets like any other setting. It's off by default, which keeps the weather's colours and the stock picture. Interiors and underwater fog don't change, and lit windows at night still follow the weather.

Rain and snow:

- Rain now makes every exposed surface look wet, and puddles fill up in hollows and potholes over a few game hours, then dry after the rain. They reflect the sky, the clouds and the scene, and footsteps make rings in them. It comes with the existing WetWorld switch, which is on by default.
- WetWorld has a `Quality` setting (1-3) for how far puddle reflections reach, and the rain look on PBR objects and terrain was retuned.
- Snow is detected from the weather's precipitation, so snow weathers marked as cloudy or rainy count too, and it stays right after loads and time jumps.
- Icy water: outdoor water freezes while it snows and thaws after (`[Shaders.Water.Ice]`, off by default, looks only).
- Volumetric clouds: the cloud look follows the weather and the game time now, and the sky fills in overhead while it rains or snows.
- Lightning has a `Thickness` setting.

Menu and tools:

- A compiling screen with a progress bar replaces what looked like a freeze while shaders build.
- The shader cache clears itself when the DLL version changes.
- Location presets can have their own time of day slots.
- The weather page lists the weathers in your load order and has Force rain, Force snow, Force sandstorm and Release buttons.
- New `NVRForceRain` console command.
- Script hotkeys are blocked while the menu is open, and keys a script has disabled still work in the menu.
- New [user guide](docs/USER_GUIDE.md).
- The user guide covers rain, snow, ice, forced weather and B42 Optics scopes.
- The README has image headers and says up front that the defaults trade a little picture quality for performance.

Fixes:

- PBR objects don't show black blocks anymore (seen with TTW).
- Occlusion culling doesn't hide objects with particle effects anymore. That was making dust blink.
- No more white sun glint and ripple blowout in rain.
- Weather transitions don't get stuck or blend in from the look you had when the game loaded anymore.
- The lens effect is off while the Pip-Boy is open, which gets rid of a pink tint.
- Snow doesn't flicker onto lakes and ponds for single frames anymore.
- Fades with a duration of zero don't break anymore, and loading an older save mid fade doesn't overshoot anymore.

<a id="21-2026-11-30"></a>
![2.1 (2026-11-30)](docs/images/headers/changelog-21-2026-11-30.png)

Menu:

- New see-through edit mode. Press Home while the menu is open and its backgrounds go almost clear, so you can see the picture change while you edit. Text and controls stay solid, with a dark shadow so you can still read them over a bright sky. The key is on the Keybinds page, and the opacity (`EditOpacity`, 0.1 by default) is on the Style page.

Preset editor (Locations > Presets):

- New button for adding settings to a graphics preset. Pick an effect section from a searchable list and add some or all of its settings with their current values.
- Settings in a preset get proper controls now: a checkbox for on and off values, a number box for whole numbers, a slider for decimals, and the setting's description as a tooltip.
- New keys follow the file's own style (`key = value` or `key=value`).
- Locations doesn't need any Cartographer files anymore. Without `Settings.ini` the graphics presets are on, without `NVR.ini` weather presets still apply, and the editor makes the folders and files when you save. Cartographer preset mods still work and take over when they're installed.

Fixes:

- PBR mode 2 and material rules: objects don't blink or swap their metal look when you turn the camera anymore. Objects drawn in one batch were keeping the first object's material values. Now every object gets its own.

<a id="20-2026-11-30"></a>
![2.0 (2026-11-30)](docs/images/headers/changelog-20-2026-11-30.png)

The first release under version 2.0, and the name changes again.

Speed:

- SkipRedundantConstants: shader values that didn't change aren't sent again. In the test scenes, about 82% of the pixel and 48% of the vertex uploads got skipped.
- BatchBoneUploads: skinned meshes send their bone matrices in one call per partition.
- PortalLightPriority (off by default): in interiors, shadow slots go to the lamps in rooms you can see first.
- Ortho map redraws can be limited (`LimitFrequency`), and the WetWorld pass runs before the fused composite instead of breaking it.

New looks (all off by default, most come from the P84 fork and are credited in the third party notices):

- Volumetric clouds, with cloud shadows on the sunlight and in the water reflection, and smooth weather transitions. Each weather type picks from its own set of cloud looks: heaped clouds in fair weather, flat grey layers and dark storm skies in rain. A weather counts as rainy if it has rain particles or lightning, whatever its type says.
- Lightning: strikes 2 km away or further, drawn from 30 bolt textures made from the Resource Boy lightning pack, with thunder from CC0 recordings. There are no close strikes.
- Physical sky, VolumetricFog, VolumetricLight, Sandstorm, HeatHaze, TAA, the P84 bloom look and half resolution GTAO (AmbientLight).
- Terrain Variation and Terrain Blending (restart needed), HueSafeClip tonemapping and a Parallax night shadow switch.
- Tonemapper 11, Khronos PBR Neutral: texture colours stay the way they are, and only the brightest parts roll off to white.
- LUT: night and interior slots, PNG and 2D strip LUTs, an in game grade editor and bake, and a drag and drop converter in `tools`.
- PBR Mode switch: 0 is the original, 1 is our PBR (hemisphere ambient, specular from the specular mask, roughness from gloss), and 2 is the original shaders with the P84 metal look and per texture material rules. Restart to apply.
- Sun: sun disk colour forcing, a Sun page with a colour picker, and sun shadows that glide instead of stepping (`SmoothingTime`, default 4 s. 0 gives the old per frame behaviour).

Menu:

- A New features page, with Look, Effects, PBR and Performance tabs, has a switch for every feature this build adds. A Weather page has all the weather controls.
- The menu header and the line on the main menu use the colour you pick on the Style page.
- Every number setting has a box you can type the value into.
- The LUT switch and the other p84 named switches read and write the same setting now.
- Version info and text don't carry the upstream version number anymore. `Compat.OriginalBehaviour` still switches back to stock behaviour, and existing tomls keep working.

Fixes:

- With PBR on, objects don't get brighter or darker as the camera turns anymore. Metals keep the sky reflection, and sunlight on a surface doesn't depend on where you look from anymore.
- The PBR metal look stays off by default. It judged metal by colour and turned sandbags and other dull tan or grey surfaces gold.

Other:

- The test runner, the `[Bench]` frame logger and the location tests aren't in the release DLL anymore. They're only built in the developer configuration.
- Locations settings get written without a full settings rebuild.

<a id="v12-2026-11-23"></a>
![v1.2 (2026-11-23)](docs/images/headers/changelog-v12-2026-11-23.png)

A new name for the project.

Speed:

- Built in occlusion culling, from Conor's Occlusion Culling plugin: objects, land, grass, trees, NPCs and doors that are completely hidden behind something don't get drawn. It's on by default, so you don't need the separate plugin anymore. It's under Main > Main > Occlusion.
- Three parallax and terrain speed ups ported from Vegas Shaders: SkipEmptyLayers (land layers that add nothing get skipped), and IsoHeightTaps and ParallaxLite (cheaper parallax that loses a little detail, both part of the Performance preset).
- HiddenObjectCulling (from Vegas Shaders): later lamp passes for objects that weren't visible get skipped.
- Occlusion culling, HiddenObjectCulling, IsoHeightTaps and ParallaxLite are now on by default. You can turn each one off in Main > Main > Performance or Occlusion. The performance section of the README says what was measured and what wasn't.

Locations (built in Cartographer):

- New Locations window (Delete key by default). It's a preset manager for the Cartographer files. You can create, copy, delete, edit and save presets and see which locations use a preset. A Current location tab shows what got applied where you're standing.
- Go: teleport to any location a preset is used for, from the "Used by" list. Worldspaces put you in the middle of their map instead of cell 0,0, and the teleport runs from the game's main loop (an earlier version froze the game).

Menu:

- The Settings and Locations windows were redesigned. There's a fixed header bar with search and Save and Revert, a sidebar you can resize, value columns that line up (and scroll sideways instead of getting squashed), sliders whose value doesn't sit under the handle anymore, and no more cut off text.
- Typing works in the menu now (search box, value boxes, preset names). Keys are read from DirectInput, because in some setups the game window never got them.
- Rows locked by the Performance preset can be edited. They have a PRESET badge, Reset goes back to the preset's value, and your edits are saved under `_Preset.Performance` in your toml.
- New Keybinds page. You can rebind every hotkey (menu, Locations, save, occlusion toggle and compare, screenshot, shader trace, fly camera) by pressing the new key. It has Clear and Reset, and warns you when two bindings use the same key.
- A preview program for the menu layout (`tools/MenuPreview`, for developers only).

<a id="v11-2026-11-23"></a>
![v1.1 (2026-11-23)](docs/images/headers/changelog-v11-2026-11-23.png)

Fixes for people whose game wouldn't get to the main menu.

- If only part of the zip was installed (the DLL without its defaults file or shaders), a popup tells you what's missing instead of a black screen and a crash.
- No more crash in the shadow setup when a shadow shader fails to load.
- New `StartupLog` switch under `[_Main.Main.Profiler]` (off by default). It logs every startup step, your Windows, game and DXVK versions and every plugin DLL.
- The GPU profiler and cell change timing logs are off by default.
- DXVK's `dxvk.conf` makes the launcher report the same AMD GPU as the game.

<a id="v10-2026-11-23"></a>
![v1.0 (2026-11-23)](docs/images/headers/changelog-v10-2026-11-23.png)

The first release, with everything in one zip. It has the base optimizations (no full frame copies between effects, smaller AO and god ray buffers, merged lamp shadows, culled shadow cube maps and a lighter depth buffer), a Performance preset (on by default, it trims sun and lamp shadows for about 2 ms per frame), the built in Locations feature (Cartographer inside the DLL, applied during the loading screen), batched script settings, and an optional DXVK 3.1.1 package.
