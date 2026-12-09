DXVK runs the game's Direct3D 9 on Vulkan. On my RX 7900 XTX it took the game from 52-56 FPS to about 130, which is more
than everything else in this build put together!

To use it, copy d3d9.dll and dxvk.conf next to FalloutNV.exe. You need a GPU and driver
with Vulkan 1.3. I've only tried it on my AMD card, so if the game won't start or something looks wrong, just delete
both files and you're back to the normal D3D9.

This d3d9.dll is DXVK 3.1.1 with one NVGX patch. Stock DXVK turns grass, leaves, hair and fences into a dithered
see-through pattern when the game's transparency multisampling is on. The patch gives them solid insides and smooth
edges instead. It's the d3d9.sharpenAlphaToCoverage line in dxvk.conf: set it to False to get stock DXVK behaviour.
In NVGX, also set DisableTMSAAWithDXVK = false (menu: Main > Main > Misc) and restart. It's on by default and turns
transparency multisampling off under DXVK, which hides the dithering a different way and leaves the patch nothing to do.

DXVK is made by Philip Rebohle and the DXVK contributors (https://github.com/doitsujin/dxvk). It's under the
zlib/libpng license, see LICENSE-DXVK.txt. The changes are in nvgx-dxvk-a2c.patch (DXVK, on top of the v3.1.1 tag)
and nvgx-dxbc-spirv-a2c.patch (its dxbc-spirv submodule). The dxvk.conf is mine.
