DXVK 3.2.1-nvgx (optional)

DXVK runs the game's Direct3D 9 on Vulkan. This d3d9.dll is DXVK 3.2.1 with a few additions for NVGX.


Install

Copy d3d9.dll and dxvk.conf next to FalloutNV.exe (with MO2, into a mod's Root folder). To go back to the normal
D3D9, delete both files.

You need a GPU and driver with Vulkan 1.3, and a recent driver. DXVK lists driver support here:
https://github.com/doitsujin/dxvk/wiki/Driver-support
I've only tried it on an AMD card (RX 7900 XTX). If the game won't start or something looks wrong, delete the two
files.


What it adds to stock DXVK

Smooth edges on grass, leaves, hair and fences. With the game's transparency multisampling on, stock DXVK draws
them as a dithered see-through pattern. This build gives them solid insides and smooth edges. It's the
d3d9.sharpenAlphaToCoverage line in dxvk.conf; set it to False for stock behaviour and restart the game.

NVGX recognizes this build. While that line is True, NVGX ignores its DisableTMSAAWithDXVK setting, so you can leave
it at its default. NVGX.log says which DXVK it found.

A compute shader interface for NVGX. With this build loaded, NVGX runs faster compute versions of these effects
on its own. With stock DXVK or without DXVK they're greyed out and NVGX uses the normal versions. You can turn each
one off in the menu:

  WetWorld: HiZCompute, SsrCompute (puddle reflections)
  ShadowsExteriors > ScreenSpace: ContactCompute, BlurCompute
  Bloom, Specular, SnowAccumulation: BloomCompute / BlurCompute
  AmbientLight: GICompute (bounced light)
  Water: OceanFFT (ocean waves and foam on large bodies of water)

Out of memory. FNV is a 32 bit game, so it only has 4 GB to work with. When a texture can't get memory, stock DXVK
leaves it black, which is where black hills after a long session come from. This build crashes instead (exception
C0000017), so the crash log and NVGX.log's [Mem] lines show what ran out.


ReShade and ENB

ReShade: DXVK takes the d3d9.dll name, so install ReShade for Vulkan instead of Direct3D 9. I haven't tested NVGX
with ReShade. If NVGX.log says the compute interface was not offered, the greyed out settings are expected.

ENB also uses its own d3d9.dll. I haven't tested it with this build and don't support that combination.


Credits and license

DXVK is made by Philip Rebohle and the DXVK contributors (https://github.com/doitsujin/dxvk), under the zlib/libpng
license (LICENSE-DXVK.txt). This is a modified version, not an official DXVK release, so please don't report its
problems to the DXVK developers.

The changes are in the patches folder:
  patches/dxvk        apply on top of the DXVK v3.2.1 tag, in number order
  patches/dxbc-spirv  apply inside subprojects/dxbc-spirv (commit 2ecf5bc, the one v3.2.1 uses)

The dxvk.conf is mine.
