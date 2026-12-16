// UNOFFICIAL: volumetric clouds -- a layer of real 3D clouds high above the ground, marched through and lit by the sun,
// in place of the game's flat cloud pictures. After "The real-time volumetric cloudscapes of Horizon Zero Dawn"
// (Schneider, SIGGRAPH 2015) and "Physically based sky, atmosphere and cloud rendering in Frostbite" (Hillaire, 2016).
// Ported from Vegas Shaders (adeesababa), commit 2bf51104. Trimmed to the D3D9 path: no towers, fine detail, cloud
// shadows, water reflection, physical sky, MSAA sky edges, RenderScale or Stable march.
//
// Techniques, driven by VolumetricCloudsEffect (src/effects/VolumetricClouds.cpp):
//   0 Composite      (full resolution, in the frame chain): the history over the sky (only where the depth buffer shows sky).
//   1 March          (one texel per 2 x 2 block of the low-resolution grid, TESR_CloudCurrent): along the view ray of one
//                    low-resolution pixel of each block (a different one each frame, all four in four frames) through the
//                    cloud layer (a shell round a curved earth, so the clouds sink toward the horizon), at most Steps samples
//                    of the cloud density, each lit by a short march toward the sun. rgb: light the clouds send toward the
//                    eye (linear), a: how much of the sky behind still shows.
//   2 Temporal       (low resolution, into the history): the pixel marched this frame blends its new value into its
//                    history; the other three keep theirs, reprojected where the camera turned and kept within this
//                    frame's neighbourhood.
//   3 LayerProbe     (1 x 1): the mean alpha of one of the game's cloud layer textures (weather sync).
//   4 MarchFixedExit (as March, with a working early exit: the compiler kills March's break).
//   6 Reflection     (into the game's water reflection target, a far-plane quad that the sky shows through): the clouds along each
//                    texel's world direction, from the history where the main view saw it last frame, else a march.
//   5 ShadowMap      (TESR_CloudShadow, square, once a frame): r = the sunlight the clouds let through to the ground at each
//                    texel of a map centred on the camera, along the light's slant through the layer. SunShadows reads it.
//
// Shapes come from three tiling noise textures made by tools/CloudNoise/cloud_noise.cpp: CloudShape (big billows, 3D),
// CloudDetail (wisps, 3D) and CloudWeather (2D: where clouds may form, their type, their density); NoiseVolume twists
// the lookups. Units are metres (70 game units each). The frame here is gamma encoded HDR: the clouds are added in linear light.

float4 TESR_SunDirection;     // the light
float4 TESR_SunColor;          // its colour
float4 TESR_SunAmount;         // x: day 0..1
float4 TESR_SkyColor;          // the sky's top colour
float4 TESR_HorizonColor;
float4 TESR_CloudsShape;       // x: base altitude (m), y: thickness (m), z: coverage 0..1, w: density
float4 TESR_CloudsNoise;       // x: shape tile (m), y: detail tile (m), z: detail erosion 0..1, w: weather map tile (m)
float4 TESR_CloudsLight;       // x: sun strength, y: ambient strength, z: forward scattering g, w: rain darkening 0..1
float4 TESR_CloudsWind;        // xy: wind offset (m), z: detail drift (m), w: cloud type bias -1..1
float4 TESR_CloudsMarch;       // x: steps, y: max distance (m), z: frame number, w: haze distance (m)
float4 TESR_CloudsLayout;      // xy: one low-resolution texel in screen UV, z: history weight (0 = start over), w: brightness
float4 TESR_CloudsBlocks;      // xy: one march texel (a 2 x 2 block) in UV, zw: the block's pixel marched this frame (0 or 1 each)
float4 TESR_CloudsLook;        // x: edge sharpness (1 = soft .. 8 = hard), y: shape noise mip bias (0 = full detail),
                               // z: turbulence (distortion of the noise lookups), w: share of smooth noise in the detail
float4x4 TESR_CloudsPrevViewProj; // last frame's view-projection, for the history
float4 TESR_CloudsDetail;      // x: storm darkness 0..1 (a heavy rain deck), y: lightning glow soft cap, z: rain overhead 0..1 (rain x RainOverhead), w: cumulus shaping 0..1 (0 = the older slab profile)
float4 TESR_CloudsMotion;      // xy: the cloud pattern's move this frame (m), z: layer probe mip, w: sharpness 0..3
float4 TESR_CloudsShadow;      // x: shadow strength now (0 = off), y: map range (m across), z: map size (texels), w: ReflectionDebug 0-4 (3-4: cloud shadow views, SunShadows)
float4x4 TESR_CloudsReflectInvVP;    // the water reflection camera's clip space -> world direction (no translation)
float4x4 TESR_CloudsHistoryViewProj; // the view-projection the cloud history was drawn with
float4 TESR_CloudsReflectData;       // x: strength in the reflection, yz: its size (texels), w: the depth of the far plane
float4 TESR_CloudsTint;        // xyz: the weather's cloud colour now (linear, brightness 1), w: WeatherTint 0..1
float4 TESR_CloudsBlend;       // x: cloud look fade 0..1 (0: only look A's textures are sampled), y: 1 when the two looks' shapes differ, zw: 1 / look B's shape and weather map tile
float4 TESR_CloudsCirrus;      // x: cirrus density of look A (0 = no cirrus), y: of look B, z: altitude (m), w: texture tile (m)
float4 TESR_CloudsMid;         // mid layer: x strength (0 = none), y altitude (m), z tile (m), w bands 0..1
float4 TESR_CloudsMid2;        // x: share of the mid layer in the cloud shadows, y: 1 = debug (the mid layer alone), z: MarchSpacing
float4 TESR_CloudsGlow;        // lightning glow: xyz: the spot in the cloud layer (m, world), w: its radius (m)
float4 TESR_CloudsGlowColor;   // rgb: the glow's light (linear, scaled), a: share that lights every cloud evenly

// Declared in register order: the effect binds TESR_ samplers by declaration order (a mismatch silently swaps them).
sampler2D TESR_RenderedBuffer : register(s0) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_DepthBuffer : register(s1) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler3D TESR_CloudShape : register(s2) = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; ADDRESSW = WRAP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler3D TESR_CloudDetail : register(s3) = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; ADDRESSW = WRAP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_CloudWeather : register(s4) = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_BlueNoiseSampler : register(s5) < string ResourceName = "Effects\bluenoise256.dds"; > = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_CloudCurrent : register(s6) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; };   // linear: the Temporal box (texel-centre reads stay exact)
sampler2D TESR_CloudHistory : register(s7) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; };
sampler3D TESR_NoiseVolume : register(s8) < string ResourceName = "Effects\NoiseVolume.dds"; > = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; ADDRESSW = WRAP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
// Cloud looks (VolumetricClouds.cpp): s2 / s3 / s4 are look A (pointer-bound, the default look's textures when no library), these three look B.
sampler2D TESR_CloudWeatherB : register(s9) = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler3D TESR_CloudShapeB : register(s10) = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; ADDRESSW = WRAP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler3D TESR_CloudDetailB : register(s11) = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; ADDRESSW = WRAP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
// Cirrus (VolumetricClouds.cpp): a thin high layer, one 2D texture per look (A and B while a look fades).
sampler2D TESR_CloudCirrus : register(s12) = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_CloudCirrusB : register(s13) = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
// Weather sync: one of the game's cloud layer textures, bound by hand (VolumetricClouds.cpp ProbeLayer). Not a TESR_ sampler.
sampler2D NVR_CloudLayerProbe : register(s14) = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
texture NoTexture;   // never set: unbinds a technique's own render target from its sampler

#include "Includes/Depth.hlsl"
#include "Includes/Helpers.hlsl"

static const float Base = TESR_CloudsShape.x;
static const float Thickness = max(TESR_CloudsShape.y, 10.0);
static const float Coverage = saturate(TESR_CloudsShape.z);
static const float Density = TESR_CloudsShape.w;
static const float ShapeTile = max(TESR_CloudsNoise.x, 1.0);
static const float DetailTile = max(TESR_CloudsNoise.y, 1.0);
static const float Erosion = saturate(TESR_CloudsNoise.z);
static const float WeatherTile = max(TESR_CloudsNoise.w, 1.0);
static const float SunStrength = TESR_CloudsLight.x;
static const float AmbientStrength = TESR_CloudsLight.y;
static const float Forward = TESR_CloudsLight.z;
static const float RainDark = saturate(TESR_CloudsLight.w);
static const float StormDark = saturate(TESR_CloudsDetail.x);   // the look's Darkness beyond 0.4: grey rain deck .. near-black storm base
static const float Steps = max(TESR_CloudsMarch.x, 4.0);
static const float MaxDistance = TESR_CloudsMarch.y;
static const float HazeDistance = max(TESR_CloudsMarch.w, 1.0);
static const float2 LowTexel = TESR_CloudsLayout.xy;
static const float Sharpness = max(TESR_CloudsMotion.w, 0.0);
// CumulusShape: heaped fair-weather clouds. It fades out as the sky closes over (cloudy, rain, snow).
static const float Cumulus = saturate(TESR_CloudsDetail.w) * (1.0 - smoothstep(0.6, 0.9, saturate(TESR_CloudsShape.z)));

static const float EarthRadius = 6371000.0;
static const float MetresPerUnit = 1.0 / 70.0;
static const float Extinction = 0.04;   // per metre at density 1

struct VSOUT { float4 vertPos : POSITION; float2 UVCoord : TEXCOORD0; };
struct VSIN { float4 vertPos : POSITION0; float2 UVCoord : TEXCOORD0; };
VSOUT FrameVS(VSIN IN) { VSOUT OUT = (VSOUT)0.0f; OUT.vertPos = IN.vertPos; OUT.UVCoord = IN.UVCoord; return OUT; }

float Remap(float v, float lo, float hi, float newLo, float newHi) { return newLo + (v - lo) / max(hi - lo, 1e-5) * (newHi - newLo); }

// Where the ray leaves the camera's height h0 by climbing to the height h above it, on a curved earth: the height
// along the ray is h0 + t dz + t^2 / 2R, so t solves t^2 / 2R + t dz - (h - h0) = 0.
float ShellDistance(float dz, float above) {
	return EarthRadius * (-dz + sqrt(dz * dz + 2.0 * above / EarthRadius));
}

// The cloud's vertical profile by type (0 flat layer .. 1 tall heap), h 0 at the base and 1 at the top of the layer.
float HeightProfile(float h, float type) {
	float top = lerp(0.3, 1.0, type);
	float bottom = lerp(0.08, 0.12, type);
	return smoothstep(0.0, bottom, h) * (1.0 - smoothstep(top * 0.6, top, h));
}

// Cloud density at a point: the weather map decides where and how much, the shape texture the billows and the detail
// texture wears away their edges (wispy underneath, billowy on top). cheap skips the detail (for the light march).
float CloudDensity(float3 p, float h, float lod, bool cheap) {
	if (h <= 0.0 || h >= 1.0) return 0.0;
	float4 weather = tex2Dlod(TESR_CloudWeather, float4(p.xy / WeatherTile, 0.0, 0.0));
	// A look fade is running: the weather map of the look fading in too (a branch on a constant: free when not fading)
	// (the test uses the map's own alpha, 1 in every map: a branch on a pure constant takes a boolean register, and ps_3_0 has too few for the unrolled marches)
	float blend = TESR_CloudsBlend.x * weather.a;
	[branch] if (blend > 0.0) weather = lerp(weather, tex2Dlod(TESR_CloudWeatherB, float4(p.xy * TESR_CloudsBlend.w, 0.0, 0.0)), TESR_CloudsBlend.x);
	// Rain overhead: while it rains (or snows) the weather map is filled in around the player (full inside 2.5 km, fading out by 6 km),
	// so the rain always falls from cloud and the sky right above is never a gap. p carries the wind offset: so does the player's spot.
	// No branch (too few boolean registers in the unrolled marches): 0 when it does not rain.
	float2 fromPlayer = p.xy - (TESR_CameraPosition.xy * MetresPerUnit + TESR_CloudsWind.xy);
	weather.r = max(weather.r, TESR_CloudsDetail.z * (1.0 - smoothstep(2500.0, 6000.0, length(fromPlayer))));
	float local = saturate(Remap(weather.r, 1.0 - Coverage, 1.0, 0.0, 1.0));
	float type = saturate(weather.g + TESR_CloudsWind.w);
	if (local <= 0.0) return 0.0;
	// Turbulence: the shape is read through a slow, large distortion, so the noise's cells do not line up into rows
	float3 s = p / ShapeTile;
	float3 twist = (tex3Dlod(TESR_NoiseVolume, float4(s * 0.5, lod)).rga - 0.5) * (0.15 * TESR_CloudsLook.z * lerp(1.0, 0.4, Cumulus));
	s += twist;
	float shape = tex3Dlod(TESR_CloudShape, float4(s, lod + TESR_CloudsLook.y)).r;
	[branch] if (blend * TESR_CloudsBlend.y > 0.0) shape = lerp(shape, tex3Dlod(TESR_CloudShapeB, float4(p * TESR_CloudsBlend.z + twist, lod + TESR_CloudsLook.y)).r, TESR_CloudsBlend.x);
	float base = saturate(Remap(shape * HeightProfile(h, type), 1.0 - local, 1.0, 0.0, 1.0)) * local;
	// CumulusShape: the base stays flat and crisp but the cloud needs a stronger core the higher it goes, so it narrows
	// as it rises into rounded domes. (Worked out always and blended: ps_3_0's bool registers are scarce.)
	{
		float top = lerp(0.45, 1.0, type);
		float rise = saturate(h / top);
		float threshold = lerp(1.0 - local, 1.0, 0.9 * rise);
		float core = saturate(Remap(shape, threshold, 1.0, 0.0, 1.0));
		core *= smoothstep(0.0, 0.03, h) * (1.0 - smoothstep(0.85, 1.0, rise));
		core = saturate(Remap(core, 0.1, 1.0, 0.0, 1.0)) * local;
		base = lerp(base, core, Cumulus);
	}
	if (base <= 0.0) return 0.0;
	if (!cheap) {
		float3 q = (p + float3(0.0, 0.0, TESR_CloudsWind.z)) / DetailTile;
		// Turbulence again, at the detail's own scale, and part of it smooth fbm, so the surface is not a field of equal dots.
		float4 warp = tex3Dlod(TESR_NoiseVolume, float4(q * 0.125, lod));
		q += (warp.rga - 0.5) * TESR_CloudsLook.z * lerp(1.0, 0.5, Cumulus);
		float detail = tex3Dlod(TESR_CloudDetail, float4(q, lod)).r;
		[branch] if (blend * TESR_CloudsBlend.y > 0.0) detail = lerp(detail, tex3Dlod(TESR_CloudDetailB, float4(q, lod)).r, TESR_CloudsBlend.x);
		detail = lerp(detail, warp.g, TESR_CloudsLook.w);
		float wisps = lerp(detail, 1.0 - detail, saturate(h * 6.0));
		float erosion = Erosion;
		wisps = lerp(wisps, 1.0 - detail, Cumulus);
		erosion *= lerp(1.0, lerp(0.35, 1.0, smoothstep(0.0, 0.2, h)), Cumulus);
		base = saturate(Remap(base, wisps * erosion, 1.0, 0.0, 1.0));
	}
	// edge sharpness: thin cloud at the rim reaches full density sooner, so the outline is crisp
	base = saturate(base * max(TESR_CloudsLook.x, 1.0) * (1.0 + 0.5 * Cumulus));
	return base * Density * lerp(0.6, 1.0, weather.b);
}

// Henyey-Greenstein phase, 1 on average over the sphere.
float Phase(float cosT, float g) {
	return (1.0 - g * g) / pow(max(1.0 + g * g - 2.0 * g * cosT, 1e-4), 1.5);
}

// Mid-level sheet (altocumulus / altostratus): clumps from the look's shape noise, broken into patches and, by
// MidBands, into rolls. The rolls' banding idea follows Community Shaders' MidCloudBands (our own, simpler maths).
float MidDensity(float2 p, float lod) {
	float tile = max(TESR_CloudsMid.z, 1000.0);
	float2 uv = p / tile;
	float patches = tex3Dlod(TESR_CloudShape, float4(uv * 0.21, 0.67, lod)).r;
	float cells = tex3Dlod(TESR_CloudShape, float4(uv * 3.0, 0.31, lod)).r;
	float roll = 0.5 + 0.5 * cos(6.2831853 * (dot(p, float2(0.8, 0.6)) / (tile * 0.16) + patches * 3.0));
	float cover = saturate((patches - 0.3) * 2.5);
	return saturate((cells * lerp(1.0, 0.35 + 0.9 * roll, TESR_CloudsMid.w) - 0.6 * (1.0 - cover) - 0.12) * 2.2) * cover;
}

// ---- 1: March, low resolution ----
// The clouds along one world direction from the camera: rgb the light they send toward it (linear), a how much of the sky
// behind still shows.
float4 MarchRay(float3 dir, float jitter, bool fixedExit) {
	float steps = Steps;
	float3 camera = TESR_CameraPosition.xyz * MetresPerUnit;
	float baseAbove = max(Base - camera.z, 50.0);
	float tStart = ShellDistance(dir.z, baseAbove);
	float tEnd = ShellDistance(dir.z, baseAbove + Thickness);
	if (dir.z < -0.15 || tStart > MaxDistance) return float4(0.0, 0.0, 0.0, 1.0);
	tEnd = min(tEnd, tStart + 4.0 * Thickness + 8000.0);      // flat rays near the horizon cross a long slab: cap it
	float dt = (tEnd - tStart) / steps;

	float3 light = normalize(TESR_SunDirection.xyz);
	float day = saturate(TESR_SunAmount.x);
	float cosT = dot(dir, light);
	// StormDark takes the light under a thick rain deck down much further than rain alone: the sun to 0.3, the shaded underside to 0.25 and the
	// lit top only to 0.55 (so the deck keeps a lighter top and lighter edges, not a flat black lid)
	float3 sun = linearize(TESR_SunColor.rgb) * SunStrength * lerp(0.15, 1.0, day) * (1.0 - 0.6 * RainDark) * lerp(1.0, 0.3, StormDark);
	float3 skyTop = linearize(TESR_SkyColor.rgb);
	float3 skyLow = linearize(TESR_HorizonColor.rgb);
	float3 ambientTop = skyTop * AmbientStrength * (1.0 - 0.4 * RainDark) * lerp(1.0, 0.55, StormDark);
	float3 ambientBottom = lerp(skyLow, skyTop, 0.5) * AmbientStrength * 0.5 * (1.0 - 0.6 * RainDark) * lerp(1.0, 0.25, StormDark);
	float lightStep = Thickness / 12.0;
	float lightRise = max(light.z, 0.1);                     // a low sun still climbs out of the layer

	float3 wind = float3(TESR_CloudsWind.xy, 0.0);
	float spacing = saturate(TESR_CloudsMid2.z);
	float3 scattered = 0.0;
	float transmittance = 1.0;
	float depthSum = 0.0, depthWeight = 0.0;
	// At most 64 steps (Steps): D3DX unrolls this loop. fixedExit (MarchFixedExit): the compiler writes March's 'break' as a
	// never-taken branch, so every ray ran all 64 steps; the same test as the loop's condition compiles to a real exit.
	[loop] for (float i = 0.0; i < 64.0 && (!fixedExit || !(i >= steps || transmittance < 0.01)); i += 1.0) {
		if (!fixedExit && (i >= steps || transmittance < 0.01)) break;
		// MarchSpacing: samples bunch at the near side of the layer and spread out behind it (0: even, dt unchanged)
		float u = (i + jitter) / steps;
		float t = tStart + (tEnd - tStart) * u * lerp(1.0, u, spacing);
		float stepSize = dt * (1.0 - spacing + 2.0 * spacing * saturate(u));
		float altitude = camera.z + t * dir.z + t * t / (2.0 * EarthRadius);
		float h = (altitude - Base) / Thickness;
		float3 p = float3(camera.xy + dir.xy * t, altitude) + wind;
		float lod = saturate(t / 40000.0) * 2.0 * (1.0 - 0.5 * saturate(Sharpness));   // far away, smoother noise: less shimmer
		// with spacing on, long steps read smoother noise too, so they do not slice through detail they cannot follow
		lod += saturate(spacing * 2.0) * clamp(log2(max(stepSize, 1.0) / 120.0), 0.0, 2.0);
		float density = CloudDensity(p, h, lod, false);
		[branch] if (density > 0.0) {
			// light reaching this point: six samples toward the light, each twice as far as the last
			float opticalDepth = 0.0;
			float reach = 0.0;
			// [loop], not [unroll]: the compiler inlines CloudDensity once instead of 6 times per march (compile 7.3 s -> 2.2 s; same maths)
			[loop] for (int j = 0; j < 6; j++) {
				float stepLength = lightStep * exp2((float)j) * 0.5;
				reach += stepLength;
				float3 q = p + light * reach;
				float hq = h + reach * lightRise / Thickness;
				opticalDepth += CloudDensity(q, hq, lod + 1.0, j > 2) * stepLength;
			}
			// several scattering orders, each weaker, less shadowed and more even (Wrenninge's approximation)
			float3 sunLight = 0.0;
			float a = 1.0, b = 1.0, c = 1.0;
			[unroll] for (int k = 0; k < 3; k++) {
				float g = Forward * c;
				sunLight += b * exp(-Extinction * opticalDepth * a) * lerp(Phase(cosT, g), Phase(cosT, -0.3 * c), 0.5);
				a *= 0.25; b *= 0.5; c *= 0.5;
			}
			// powder: the edges facing the light are darker than a plain exponential says
			float powder = 1.0 - exp(-2.0 * Extinction * density * 40.0);
			float3 ambient = lerp(ambientBottom, ambientTop, saturate(h));
			// CumulusShape: grey bases under white tops
			float lowLight = lerp(1.0, lerp(0.75, 1.0, smoothstep(0.0, 0.2, h)), Cumulus);
			float3 radiance = (sun * sunLight * lerp(0.5, 1.0, powder) + ambient) * lowLight;
			float sigma = Extinction * density;
			float stepTransmittance = exp(-sigma * stepSize);
			scattered += transmittance * radiance * (1.0 - stepTransmittance);   // energy-conserving step (Hillaire)
			depthSum += t * transmittance * (1.0 - stepTransmittance);
			depthWeight += transmittance * (1.0 - stepTransmittance);
			transmittance *= stepTransmittance;
		}
	}
	// WeatherTint: the colour the weather gives its own cloud layers at this hour; brightness unchanged
	scattered *= lerp(1.0, TESR_CloudsTint.rgb, TESR_CloudsTint.w);
	// far clouds thin out into the sky (the sky's own colour is the haze)
	float distance = depthWeight > 0.0 ? depthSum / depthWeight : tStart;
	float haze = exp(-(distance * distance) / (HazeDistance * HazeDistance)) * saturate((MaxDistance - distance) / (0.4 * MaxDistance));
	scattered *= haze;
	transmittance = lerp(1.0, transmittance, haze);
	// MidDebug: the mid layer and cirrus alone
	if (TESR_CloudsMid2.y > 0.5) { scattered = 0.0; transmittance = 1.0; }
	// Mid layer: between the cloud layer and the cirrus (drawn first: it lies in front of the cirrus). One plane hit and a
	// short march toward the sun inside the sheet. Strength 0 leaves scattered / transmittance untouched.
	float midOn = TESR_CloudsMid.x * smoothstep(0.02, 0.3, dir.z);   // varies per ray: the branch needs no boolean register
	[branch] if (midOn > 0.0) {
		float midAbove = max(TESR_CloudsMid.y - camera.z, 500.0);
		float midT = ShellDistance(max(dir.z, 0.02), midAbove);
		float2 midP = camera.xy + dir.xy * midT + wind.xy * 0.7;
		float midLod = saturate(midT / 100000.0) * 3.0;
		float d = MidDensity(midP, midLod);
		float2 toSun = light.xy / max(light.z, 0.2) * 90.0;      // 4 steps across a sheet about 350 m deep
		float tau = 0.0;
		[unroll] for (int m = 1; m <= 4; m++) tau += MidDensity(midP + toSun * m, midLod + 0.5);
		float sunThrough = exp(-0.7 * tau);
		float forward = pow(saturate(cosT * 0.5 + 0.5), 6.0);
		float3 midLight = (sun * (0.2 + 0.55 * sunThrough + 1.2 * forward * sunThrough) + lerp(ambientBottom, ambientTop, 0.6))
			* lerp(1.0, TESR_CloudsTint.rgb, TESR_CloudsTint.w);
		float midAlpha = saturate(d * midOn * 0.8);
		scattered += transmittance * midLight * midAlpha;
		transmittance *= 1.0 - midAlpha;
	}
	// Cirrus: a thin sheet far above the clouds (one plane hit, two taps, no light march). It lies behind the cloud layer, so what
	// the layer let through (transmittance) is what shows of it. Density 0 (the default) leaves scattered / transmittance untouched.
	{
		float cirrusAbove = max(TESR_CloudsCirrus.z - camera.z, 500.0);
		float cirrusT = ShellDistance(max(dir.z, 0.03), cirrusAbove);
		float2 cirrusUV = (camera.xy + dir.xy * cirrusT + wind.xy * 0.4) / max(TESR_CloudsCirrus.w, 1.0);
		float cirrusLod = saturate(cirrusT / 200000.0) * 3.0;
		float cirrusDensity = lerp(tex2Dlod(TESR_CloudCirrus, float4(cirrusUV, 0.0, cirrusLod)).r * TESR_CloudsCirrus.x,
			tex2Dlod(TESR_CloudCirrusB, float4(cirrusUV, 0.0, cirrusLod)).r * TESR_CloudsCirrus.y, TESR_CloudsBlend.x);
		// about half the opacity it had (0.85), and it thins out toward the horizon (fully gone at 0.03 up, full at 0.4 up) where the plane is far and grazing
		float cirrusAlpha = saturate(cirrusDensity * 0.42) * smoothstep(0.03, 0.4, dir.z);
		float3 cirrusLight = (sun * (0.35 + 0.65 * pow(saturate(cosT * 0.5 + 0.5), 4.0)) + ambientTop) * lerp(1.0, TESR_CloudsTint.rgb, TESR_CloudsTint.w);
		scattered += transmittance * cirrusLight * cirrusAlpha;
		transmittance *= 1.0 - cirrusAlpha;
	}
	return float4(scattered, transmittance);
}

float4 MarchPS(VSOUT IN, float2 vpos : VPOS, uniform bool fixedExit) : COLOR0 {
	float2 pixel = vpos * 2.0 + TESR_CloudsBlocks.zw;          // this frame's low-resolution pixel of the block
	float2 uv = (pixel + 0.5) * LowTexel;
	float jitter = frac(tex2Dlod(TESR_BlueNoiseSampler, float4(pixel / 256.0, 0, 0)).r + TESR_CloudsMarch.z * 0.61803398875);
	return MarchRay(normalize(toWorld(uv)), jitter, fixedExit);
}

// Catmull-Rom upsampling of the low-resolution history in nine bilinear taps. Clamped (it can overshoot at hard edges).
float4 CatmullRom(float2 uv) {
	float2 size = 1.0 / LowTexel;
	float2 position = uv * size;
	float2 centre = floor(position - 0.5) + 0.5;
	float2 f = position - centre;
	float2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
	float2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
	float2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
	float2 w3 = f * f * (-0.5 + 0.5 * f);
	float2 w12 = w1 + w2;
	float2 offset12 = w2 / w12;
	float2 t0 = (centre - 1.0) * LowTexel, t3 = (centre + 2.0) * LowTexel, t12 = (centre + offset12) * LowTexel;
	float4 result = 0.0;
	result += tex2Dlod(TESR_CloudHistory, float4(t0.x, t0.y, 0, 0)) * w0.x * w0.y;
	result += tex2Dlod(TESR_CloudHistory, float4(t12.x, t0.y, 0, 0)) * w12.x * w0.y;
	result += tex2Dlod(TESR_CloudHistory, float4(t3.x, t0.y, 0, 0)) * w3.x * w0.y;
	result += tex2Dlod(TESR_CloudHistory, float4(t0.x, t12.y, 0, 0)) * w0.x * w12.y;
	result += tex2Dlod(TESR_CloudHistory, float4(t12.x, t12.y, 0, 0)) * w12.x * w12.y;
	result += tex2Dlod(TESR_CloudHistory, float4(t3.x, t12.y, 0, 0)) * w3.x * w12.y;
	result += tex2Dlod(TESR_CloudHistory, float4(t0.x, t3.y, 0, 0)) * w0.x * w3.y;
	result += tex2Dlod(TESR_CloudHistory, float4(t12.x, t3.y, 0, 0)) * w12.x * w3.y;
	result += tex2Dlod(TESR_CloudHistory, float4(t3.x, t3.y, 0, 0)) * w3.x * w3.y;
	return float4(max(result.rgb, 0.0), saturate(result.a));
}

// Sharpness: the history read back sharp (Catmull-Rom) instead of bilinear, held within the four texels around the point.
float4 SharpHistory(float2 uv) {
	float2 size = 1.0 / LowTexel;
	float2 corner = (floor(uv * size - 0.5) + 0.5) * LowTexel;
	float4 a = tex2Dlod(TESR_CloudHistory, float4(corner, 0, 0));
	float4 b = tex2Dlod(TESR_CloudHistory, float4(corner + float2(LowTexel.x, 0.0), 0, 0));
	float4 c = tex2Dlod(TESR_CloudHistory, float4(corner + float2(0.0, LowTexel.y), 0, 0));
	float4 d = tex2Dlod(TESR_CloudHistory, float4(corner + LowTexel, 0, 0));
	return clamp(CatmullRom(uv), min(min(a, b), min(c, d)), max(max(a, b), max(c, d)));
}

// This frame's march texture read bilinearly (one texel per 2 x 2 block, point-sampled it shows as 4-pixel stair-steps on every cloud edge).
// Used where there is no history to lean on (history off, just reset by a look change / camera jump / weather ramp, or the reprojection left the screen).
float4 CurrentSmooth(float2 uv) {
	float2 size = 1.0 / TESR_CloudsBlocks.xy;
	float2 position = uv * size - 0.5;
	float2 f = frac(position);
	float2 c = (floor(position) + 0.5) * TESR_CloudsBlocks.xy;
	float4 a = tex2Dlod(TESR_CloudCurrent, float4(c, 0, 0));
	float4 b = tex2Dlod(TESR_CloudCurrent, float4(c + float2(TESR_CloudsBlocks.x, 0.0), 0, 0));
	float4 d = tex2Dlod(TESR_CloudCurrent, float4(c + float2(0.0, TESR_CloudsBlocks.y), 0, 0));
	float4 e = tex2Dlod(TESR_CloudCurrent, float4(c + TESR_CloudsBlocks.xy, 0, 0));
	return lerp(lerp(a, b, f.x), lerp(d, e, f.x), f.y);
}

// ---- 2: Temporal, low resolution ----
float4 TemporalPS(VSOUT IN, float2 vpos : VPOS) : COLOR0 {
	float2 uv = (vpos + 0.5) * LowTexel;
	float2 block = floor(vpos * 0.5);
	float2 blockUV = (block + 0.5) * TESR_CloudsBlocks.xy;
	float4 current = tex2Dlod(TESR_CloudCurrent, float4(blockUV, 0, 0));
	float4 lo = current, hi = current;
	// The box the history is held in, from this frame's march read bilinearly around the pixel's own position: it changes
	// smoothly from pixel to pixel. Built from the block's texels (the same box for all four pixels of a block), it showed as
	// blocks whenever the clouds changed faster than the history follows (look fades, coverage swings, patches fading in or out).
	[unroll] for (int y = -1; y <= 1; y++) {
		[unroll] for (int x = -1; x <= 1; x++) {
			float4 n = tex2Dlod(TESR_CloudCurrent, float4(uv + float2(x, y) * TESR_CloudsBlocks.xy, 0, 0));
			lo = min(lo, n); hi = max(hi, n);
		}
	}
	bool fresh = all(vpos - block * 2.0 == TESR_CloudsBlocks.zw);
	// the same direction last frame: the clouds are kilometres away, so only the camera's turn moves them on screen
	float3 dir = normalize(toWorld(uv));
	float3 previousDir = dir;
	[branch] if (Sharpness > 0.0) {
		// and the wind: the cloud seen here was last frame where the pattern's move puts it back (at a typical depth)
		float3 camera = TESR_CameraPosition.xyz * MetresPerUnit;
		float reach = ShellDistance(dir.z, max(Base + 0.4 * Thickness - camera.z, 50.0));
		previousDir = dir * reach + float3(TESR_CloudsMotion.xy, 0.0);
	}
	float4 clip = mul(float4(previousDir, 0.0), TESR_CloudsPrevViewProj);
	float weight = TESR_CloudsLayout.z;
	[branch] if (clip.w <= 0.0 || weight <= 0.0) return CurrentSmooth(uv);
	float2 previous = clip.xy / clip.w * float2(0.5, -0.5) + 0.5;
	if (any(previous < 0.0) || any(previous > 1.0)) return CurrentSmooth(uv);
	float4 history = clamp(Sharpness > 0.0 ? SharpHistory(previous) : tex2Dlod(TESR_CloudHistory, float4(previous, 0, 0)), lo, hi);
	return fresh ? lerp(current, history, weight) : history;
}

// ---- 0: Composite, full resolution ----
// The clouds of this pixel from the history: rgb the light they send, a how much of the sky shows through.
float4 CloudsHere(float2 uv) {
	float4 clouds = CatmullRom(uv);
	[branch] if (Sharpness > 0.0) {
		// contrast-adaptive sharpening against the four neighbours a march texel away, held within what those show
		float4 n0 = tex2Dlod(TESR_CloudHistory, float4(uv + float2(LowTexel.x, 0.0), 0, 0));
		float4 n1 = tex2Dlod(TESR_CloudHistory, float4(uv - float2(LowTexel.x, 0.0), 0, 0));
		float4 n2 = tex2Dlod(TESR_CloudHistory, float4(uv + float2(0.0, LowTexel.y), 0, 0));
		float4 n3 = tex2Dlod(TESR_CloudHistory, float4(uv - float2(0.0, LowTexel.y), 0, 0));
		float4 lo = min(min(min(n0, n1), min(n2, n3)), clouds), hi = max(max(max(n0, n1), max(n2, n3)), clouds);
		float4 sharpened = clouds + (clouds - 0.25 * (n0 + n1 + n2 + n3)) * (1.5 * Sharpness);
		clouds = clamp(sharpened, lo, hi);
	}
	return clouds;
}

// ---- Lightning glow (LIGHTNING_PLAN / cloud phase 5) ----
// The clouds lit from inside by a strike or the engine's flash: the cloud layer's point along this ray, its distance to the glow's spot, and
// the clouds' own coverage here. Added at full resolution every frame (the march is one pixel in four with a history: too slow for a flash).
float3 CloudGlow(float3 dir, float cover) {
	float3 camera = TESR_CameraPosition.xyz * MetresPerUnit;
	float reach = ShellDistance(max(dir.z, 0.02), max(Base + 0.35 * Thickness - camera.z, 50.0));
	float3 p = camera + dir * reach;
	float3 d = p - TESR_CloudsGlow.xyz;
	float radius = max(TESR_CloudsGlow.w, 100.0);
	float falloff = exp(-dot(d, d) / (radius * radius));
	float3 glow = TESR_CloudsGlowColor.rgb * (falloff + TESR_CloudsGlowColor.a) * cover;
	return glow / (1.0 + glow / max(TESR_CloudsDetail.y, 0.02));   // soft cap (GlowCap): a strike lights the cloud deck, it never washes the night sky out to a pale sheet
}

float4 CompositePS(VSOUT IN) : COLOR0 {
	float2 uv = IN.UVCoord;
	float4 color = tex2Dlod(TESR_RenderedBuffer, float4(uv, 0, 0));
	float depth = readDepthLod(uv);
	[branch] if (depth < farZ * 0.9961) return color;   // not sky (the same test as VolumetricFog's getSky)
	float4 clouds = CloudsHere(uv);
	float3 lin = linearize(max(color.rgb, 0.0)) * clouds.a + clouds.rgb * TESR_CloudsLayout.w;
	lin += CloudGlow(normalize(toWorld(uv)), saturate(1.0 - clouds.a));
	return float4(delinearize(max(lin, 0.0)), color.a);
}

// ---- 3: LayerProbe, into a 1 x 1 target: how much of a game cloud texture is cloud ----
// The mean alpha of the bound layer texture, from 16 x 16 reads at the mip about 16 texels across (TESR_CloudsMotion.z).
float4 LayerProbePS(VSOUT IN) : COLOR0 {
	float sum = 0.0;
	[loop] for (float y = 0.5; y < 16.0; y += 1.0) {
		[loop] for (float x = 0.5; x < 16.0; x += 1.0) sum += tex2Dlod(NVR_CloudLayerProbe, float4(x / 16.0, y / 16.0, 0.0, TESR_CloudsMotion.z)).a;
	}
	return (sum / 256.0).xxxx;
}

// ---- 5: ShadowMap ----
// (After Vegas Shaders' ShadowMapPS, plain path.) The map's centre (metres, on the cloud base) is the camera snapped to whole
// texels, so the shadows do not crawl. SunShadows.fx.hlsl CloudShadowAt must use the same centre and light.
static const float ShadowRange = max(TESR_CloudsShadow.y, 1000.0);
static const float ShadowMapSize = max(TESR_CloudsShadow.z, 256.0);

float2 ShadowCentre() {
	float texel = ShadowRange / ShadowMapSize;
	return floor(TESR_CameraPosition.xy * MetresPerUnit / texel) * texel;
}

// The sun's (or moon's) direction for the shadows, never flatter than 0.25 high so it still crosses the layer.
float3 ShadowLight() {
	float3 light = normalize(TESR_SunDirection.xyz);
	light.z = max(light.z, 0.25);
	return normalize(light);
}

float4 ShadowMapPS(VSOUT IN, float2 vpos : VPOS) : COLOR0 {
	float2 at = ShadowCentre() + ((vpos + 0.5) / ShadowMapSize - 0.5) * ShadowRange;
	float3 light = ShadowLight();
	float stepLength = Thickness / light.z / 8.0;
	float3 wind = float3(TESR_CloudsWind.xy, 0.0);
	float opticalDepth = 0.0;
	// [loop] (compile time: one CloudDensity copy, not 8)
	[loop] for (int i = 0; i < 8; i++) {
		float3 p = float3(at, Base) + light * ((i + 0.5) * stepLength);
		opticalDepth += CloudDensity(p + wind, (p.z - Base) / Thickness, 1.0, false) * stepLength;   // the full shape, as the clouds seen
	}
	float through = exp(-Extinction * opticalDepth);
	// the mid layer's shadow, at a low weight (MidShadow, 0 off)
	float midShadow = TESR_CloudsMid2.x * saturate(TESR_CloudsMid.x);
	[branch] if (midShadow * saturate(at.x * at.x + 1.0) > 0.0) {
		float2 midP = at + light.xy / light.z * (TESR_CloudsMid.y - Base) + wind.xy * 0.7;
		through *= 1.0 - saturate(MidDensity(midP, 1.0) * midShadow);
	}
	return float4(through, 0.0, 0.0, 1.0);
}

// ---- 6: Reflection ----
// (After Vegas Shaders' ReflectionPS.) Right after the game's reflection pass, into its own target with its own depth buffer: a quad at
// the far plane with the depth test on, so only what is still sky there takes the clouds. Each texel's direction comes from the
// reflection camera; the clouds along it from the history where the main view saw that direction last frame (the same clouds as on
// screen), else a march. Blended over the reflection's sky by the clouds' coverage, in the reflection's own (display) encoding, so the
// water shader waves and tints them like the rest.
VSOUT ReflectionVS(VSIN IN) {
	VSOUT OUT = (VSOUT)0.0f;
	OUT.vertPos = float4(IN.vertPos.xy, TESR_CloudsReflectData.w, 1.0);
	OUT.UVCoord = IN.UVCoord;
	return OUT;
}

float4 ReflectionPS(VSOUT IN, float2 vpos : VPOS) : COLOR0 {
	float2 ndc = float2((vpos.x + 0.5) / TESR_CloudsReflectData.y * 2.0 - 1.0, 1.0 - (vpos.y + 0.5) / TESR_CloudsReflectData.z * 2.0);
	float4 far = mul(float4(ndc, 0.5, 1.0), TESR_CloudsReflectInvVP);
	float3 dir = normalize(far.xyz / far.w);
	float4 clouds = float4(0.0, 0.0, 0.0, 1.0);
	// ReflectionDebug: red where the reflection looks up (sky), blue where down, full cover
	[branch] if (TESR_CloudsShadow.w > 0.0 && TESR_CloudsShadow.w < 2.5) return dir.z > 0.0 ? float4(1.0, 0.0, 0.0, 0.0) : float4(0.0, 0.0, 1.0, 0.0);
	float4 clip = mul(float4(dir, 0.0), TESR_CloudsHistoryViewProj);
	float2 at = clip.xy / max(clip.w, 1e-4) * float2(0.5, -0.5) + 0.5;
	float2 edge = min(at, 1.0 - at);
	float seen = clip.w > 0.0 ? saturate(min(edge.x, edge.y) * 20.0) : 0.0;
	[branch] if (seen > 0.0) clouds = tex2Dlod(TESR_CloudHistory, float4(saturate(at), 0, 0));
	[branch] if (seen < 1.0) {
		float jitter = frac(tex2Dlod(TESR_BlueNoiseSampler, float4(vpos / 256.0, 0, 0)).r + TESR_CloudsMarch.z * 0.61803398875);
		clouds = lerp(MarchRay(dir, jitter, true), clouds, seen);
	}
	float strength = saturate(TESR_CloudsReflectData.x);
	float transmittance = lerp(1.0, saturate(clouds.a), strength);
	float coverage = 1.0 - pow(transmittance, 0.4545);          // the clouds' share in the display encoding
	float3 own = clouds.rgb * strength * TESR_CloudsLayout.w / max(1.0 - transmittance, 1e-3);
	return float4(delinearize(max(own, 0.0)) * coverage, 1.0 - coverage);   // blended ONE, SRCALPHA: own over the sky
}

technique Composite {
	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 CompositePS();
	}
}

technique March {
	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 MarchPS(false);
		Texture[6] = <NoTexture>;
	}
}

technique Temporal {
	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 TemporalPS();
	}
}

technique LayerProbe {
	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 LayerProbePS();
	}
}

technique MarchFixedExit {
	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 MarchPS(true);
		Texture[6] = <NoTexture>;
	}
}

technique ShadowMap {
	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 ShadowMapPS();
	}
}

technique Reflection {
	pass {
		VertexShader = compile vs_3_0 ReflectionVS();
		PixelShader = compile ps_3_0 ReflectionPS();
	}
}
