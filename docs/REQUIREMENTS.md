<a id="nvgx-new-vegas-graphics-extender---requirements-and-compatibility"></a>
![NVGX: New Vegas Graphics Extender - requirements and compatibility](images/headers/requirements-nvgx-new-vegas-graphics-extender--requirements-and-compatibility.png)

What NVGX needs, what it replaces and what it clashes with. "Checked" below means checked against the other plugin's
source code, which is not the same as tested in game.

> **Don't use NVGX together with New Vegas Reloaded or Vegas Shaders.** Run one graphics extender at a time. NVGX
> replaces both, and your presets for them keep working. If NVGX finds one of them installed, it shows a message and
> closes the game until you disable one of them.

<a id="required"></a>
![Required](images/headers/requirements-required.png)

| Mod | Why |
|---|---|
| Fallout: New Vegas 1.4.0.525 (the standard Steam/GOG exe, 4GB-patched as usual) | All engine hooks use addresses from this exe |
| xNVSE | NVGX is an xNVSE plugin. xNVSE also switches the game's keyboard/mouse to shared mode, which the menu relies on for normal mouse input |
| Vanilla Plus Terrain | NVGX's terrain shaders are made for its terrain passes. Without `VanillaPlusTerrain.dll` NVGX shows a message and closes the game |

Nothing else is needed for the new features. NVGX's release zip brings its own shaders and textures.

<a id="optional"></a>
![Optional](images/headers/requirements-optional.png)

| Mod or tool | When it matters |
|---|---|
| B42 Optics | Only if you want its picture-in-picture scopes. NVGX recognises the scope render |
| JohnnyGuitar NVSE's viewmodel near plane | NVGX takes it into account for weapon depth when it is set |
| Weather mods that bring their own lightning (Nevada Skies and similar) | Set the lightning's `YieldToWeatherMods` to 1 so you don't get both |
| LOD Flicker Fix | Recommended against distant flicker, no longer required. NVGX works with and without its depth change. Sunlight through grass replaces only the grass pixel shaders, so the fix keeps working |
| DXVK | Never required. Releases offer it as an extra download |

Some features need another NVGX switch. Terrain variation and blending need the Terrain shader. The PBR modes, rain
wetness on people and blood on your weapon need PBR. The [user guide](USER_GUIDE.md) lists these per feature.

<a id="no-longer-needed-for-location-presets"></a>
![No longer needed for location presets](images/headers/requirements-no-longer-needed-for-location-presets.png)

These were only needed because Cartographer is a script mod. The built-in version does the work inside the
DLL:

| Mod | Before | Now |
|---|---|---|
| Cartographer (`Cartographer.esp`) | The location preset framework | **Replaced. Disable it** (see Conflicts) |
| JIP LN NVSE | Cartographer's cell, image space, weather and keyword commands | Not needed for presets (keep it if other mods need it, most lists do) |
| JohnnyGuitar NVSE | Lighting template commands, editor-ID lookup | Not needed for presets |
| ShowOff NVSE | Cartographer's file/INI helpers | Not needed for presets |
| KEYWORDS framework | Assigned keywords to cells | Not needed for presets: the DLL reads `Data\KEYWORDS\*.ini` itself. Keep it if other mods use keywords |

<a id="works-with-reads-the-same-files"></a>
![Works with (reads the same files)](images/headers/requirements-works-with-reads-the-same-files.png)

- Any Cartographer preset mod: everything in `Data\Config\Cartographer\` (`Settings.ini`, `NVR.ini`,
  `Lighting.ini`, `Fog.ini`, `GameSettings.ini` and the `*Presets` folders), e.g. Mojave Nights NVR and Mojave
  Nights Performance Mode.
- Presets made for New Vegas Reloaded or Vegas Shaders. NVGX reads the same settings file, so your old preset keeps
  working. Only the presets carry over: the New Vegas Reloaded and Vegas Shaders plugins themselves have to go (see
  Conflicts).
- Tale of Two Wastelands (TTW).
- Every mod with a Nexus page in A Blue Moon 2.0, the modlist NVGX is built and tested on. They're all safe to use
  with NVGX: [the full list](TESTED_MODS.md), 805 mods.
- Cell keywords from `Data\KEYWORDS\*.ini` (all three formats: `[0]`, `[1]`, `[Keyword]`).
- No preset mod needed: without `Settings.ini` the graphics presets are on (Lighting, Fog and GameSettings off), and without
  `NVR.ini` there are just no location presets yet; weather presets and the Presets page still work and create the
  folders and files on the first save.

<a id="conflicts"></a>
![Conflicts](images/headers/requirements-conflicts.png)

| Mod | Why | What happens |
|---|---|---|
| Cartographer.esp | Does the same job; both would fight | If the DLL sees `Cartographer.esp` loaded, the built-in Locations stays off and shows a warning in the log and menu. Disable the ESP to use the built-in version (preset mods keep working) |
| Atlas | Also swaps graphics settings per location | Use one or the other |
| New Vegas Reloaded, Vegas Shaders and other graphics extenders | Do the same job | Disable or remove them. Your presets for them still work in NVGX (see above). Keep the small `NewVegasReloaded.dll` that ships with NVGX, since some mods look for that file name. If New Vegas Reloaded or Vegas Shaders is installed too, under any file name, NVGX shows a message naming it and closes the game |
| NV Forever | NVGX is a 32-bit DLL made for the normal 32-bit `FalloutNV.exe`. NV Forever is 64-bit | NVGX can't load into it at all. Use the normal game |
| NVAC (New Vegas Anti-Crash, `nvac.dll`) | NVGX does not work with it | Disable or remove it. If `nvac.dll` is still installed, NVGX shows a message and closes the game |
| Standalone OcclusionCulling.dll | NVGX has occlusion culling built in | The built-in one is skipped (and logged) while the standalone DLL is loaded. Use one |

Interior lighting mods (ALT, SILO, GLO, Natural Interiors...): the built-in version only changes the lighting
of the cell you're in, and only when a lighting preset applies there. They coexist better than with
Cartographer, which rewired every interior at startup.

<a id="plugins-checked-for-code-conflicts-source-review-2026-11-21"></a>
![Plugins checked for code conflicts (source review, 2026-11-21)](images/headers/requirements-plugins-checked-for-code-conflicts-source-review-2026-11-21.png)

No byte-level overlap and no conflicting behaviour found with: xNVSE, JIP LN NVSE, JohnnyGuitar NVSE, ShowOff
NVSE, kNVSE, yUI (CrashLogger etc.), New Vegas Tick Fix, Heap Replacer, Better Transitions, Dynamic
Reflections, Real-Time Menus, HDR Patch, Shader Loader, High-Res Bloom / Water Fog, LOD Fixes, Moonlight NVSE,
Mobile PipBoy Light, Alpha Rendering Tweaks, DoF Fix, External Emittance Fix, Muzzle Flash Fix, Viewmodel
fixes, Audio Region Fix, OneTweak, Mod Limit Fix, NVUnloaded, Base Object Swapper NV, fnv-depth-resolve,
vanilla-plus particles, zlib update, dxvk. This review covered the menu and the built-in Locations; features added
later are not part of it.

While the NVGX menu is open, script hotkeys are blocked, and keys that a script has disabled still work in the menu
(not yet confirmed in game).
