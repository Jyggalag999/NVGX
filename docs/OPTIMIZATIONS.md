<a id="what-got-faster-and-by-how-much"></a>
![What got faster, and by how much](images/headers/optimizations-what-got-faster-and-by-how-much.png)

Every optimization in this build, with the numbers I actually measured and where. If there's no number, it says
"not measured". I'd rather leave a gap than guess!

My test setup unless noted: RX 7900 XTX, A Blue Moon 2.0 modlist, November 2026.

**Your mileage may vary.** Most of this was tested quickly in one or two spots, not across many cells, weathers and
settings. Your gain depends on the cell, your GPU and CPU and your settings, and several features showed no measurable
gain where they were tested.

<a id="added-in-this-build"></a>
![Added in this build](images/headers/optimizations-added-in-this-build.png)

| Change | Before | After | Measured on |
|---|---|---|---|
| Script `SetSetting` calls batched into one settings reload per frame (`BatchScriptSettings`) | 95 reloads per door, 1060-1100 ms, worst frame 1101-1115 ms | 1 reload, 11-13 ms, worst frame 45-52 ms | DXVK, Mojave Outpost doors |
| Built-in Locations (Cartographer's job inside the DLL, applied during the loading screen) | worst frame 45-52 ms, 95 script calls | worst frame 34.0-34.7 ms, no script calls, nothing over 50 ms | same doors |
| Faster settings lookups when Locations applies a preset | apply 26.8 ms, worst frame at WastelandNV 222 ms | apply 7.7-12 ms, worst frame ~34 ms | same, `[Locations] phases` log |
| `PerformancePreset`, on by default (shorter, softer sun and lamp shadows) | extender GPU ~6.2 ms per frame, 47-57 FPS | extender GPU ~4.0 ms per frame, 52-59 FPS | native D3D9, WastelandNV, 6 benchmark windows |
| `PartialShadowAtlasUpdate`: only resolve and blur the shadow cascades that changed | blur 0.65 + resolve 0.55 ms every frame | not measured | - |
| `SharedShadowWalk`: one pass over the scene for all shadow cascades | ~0.44 ms CPU | not measured | - |
| `SpreadLod`: far shadow update spread over frames (part of the preset) | ~6 ms spike every 4th frame, up to 8-16 ms | not measured | - |
| Built-in occlusion culling (1.2, on by default): objects proven hidden aren't drawn | hiding off: 22.00 ms (45.5 FPS) | hiding on: 19.68 ms (50.8 FPS), -2.3 ms, +12% FPS, all 3 blocks faster | DXVK, WastelandNV (Mojave Outpost), blocks of 600 frames. Interiors and Freeside not measured |
| Terrain `SkipEmptyLayers` (1.2, on by default): land layers with zero weight skip their texture reads | 21.74 ms (46.0 FPS) | 21.57 ms (46.4 FPS), -0.18 ms, faster in 4 of 5 pairs | DXVK, WastelandNV, in-session A/B |
| Terrain `IsoHeightTaps` (1.2, on by default; slightly lossy) | 18.37 ms | 18.64 ms: no measurable gain | DXVK, WastelandNV, in-session A/B |
| `ParallaxLite` (1.2, on by default; lossy) | 19.45 ms (51.4 FPS) | 19.36 ms (51.7 FPS), about -0.1 ms, noise level | DXVK, WastelandNV, in-session A/B |
| `HiddenObjectCulling` (1.2, on by default): skips later lamp passes of hidden objects | same-spot pairs 19.52/19.12, 12.44, 16.73 ms | 19.29/19.25, 12.37/12.49, 16.87/16.85 ms: no measurable difference | DXVK, WastelandNV exteriors. Interiors not measured |

The preset's FPS range is wide because the scene kept moving around during the test. The extender GPU number is the solid one.
It's also only my card, so numbers from other GPUs are very welcome!

There's tooling too, none of which changes FPS: a GPU profiler that writes `[GPU]` lines to the log, `[CellChange]` and
`[Locations]` timings, and `AutoBenchmark`, which flips the preset on and off on a timer and writes
`NewVegasReloaded.benchmark.csv`. All of it is off by default, with switches on the menu's Performance page.

<a id="three-way-benchmark-31"></a>
![Three-way benchmark (3.1)](images/headers/optimizations-three-way-benchmark-31.png)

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

GPU time of the biggest effects, from switching each one off outdoors (Outpost noon / Strip night, one launch each, so
treat a few tenths of a millisecond as noise):

| Effect | Original 4.4.1 | Boutique | 3.1 |
|---|---|---|---|
| Exterior shadows | 5.1 / 4.4 ms | 4.7 / 4.2 ms | 2.1 / 1.4 ms |
| Ambient occlusion | 0.85 / 0.75 ms | 0.52 / 0.68 ms | 0.27 / 0.15 ms |
| Specular | 0.29 / 0.50 ms | 0.42 / 0.60 ms | 0.47 / 0.62 ms |
| Depth of field (Outpost only) | 0.81 ms | 0.63 ms | 0.75 ms |

<a id="dxvk"></a>
![DXVK](images/headers/optimizations-dxvk.png)

Not an NVGX change, but the biggest jump I've seen. DXVK 3.1.1 instead of AMD's native D3D9 driver went from 52-56 FPS to
about 130. World render GPU dropped from 11-13 ms to 4 ms and the game's own CPU work from 8-9 ms to 2.5 ms. The extender's passes cost about 3-4 ms either way. That was two separate runs, not the exact same spot, so treat it as a ballpark.

<a id="still-on-the-list"></a>
![Still on the list](images/headers/optimizations-still-on-the-list.png)

- Locations still spends 7.6-12 ms applying a preset during the loading screen. There's probably more to get there.
- A proper same-spot native vs DXVK comparison, and a closer look that every effect renders right under DXVK.
