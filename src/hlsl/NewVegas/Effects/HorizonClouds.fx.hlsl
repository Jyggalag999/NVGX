// UNOFFICIAL: HorizonClouds -- clouds after "The Real-time Volumetric Cloudscapes of Horizon Zero Dawn" (Schneider & Vos,
// SIGGRAPH 2015). A method only: written from the talk's description, no code from it. Driven by HorizonCloudsEffect
// (src/effects/HorizonClouds.cpp). Plan: _PLAN/HZD_CLOUDS_PLAN.md (section 4 has the maths).
//
// Techniques:
//   0 Composite (full resolution, in the frame chain): the cloud buffer over the sky pixels only (depth = far plane).
//   1 March     (low-resolution buffer TESR_HZDHistory): along each pixel's view ray through a shell round a curved earth,
//               cheap samples until a cloud is hit, then full samples lit by a cone of samples toward the sun.
//               rgb: light the clouds send toward the eye (linear), a: how much of the sky behind still shows.
//
// Noise (tools/CloudNoise --hzd): Shape 128^3 (R Perlin-Worley, GBA Worley 1x 2x 4x), Detail 32^3 (RGB Worley), Curl 128^2,
// Weather 2D (R coverage, G precipitation, B type). Units are metres (70 game units each). Frame is gamma encoded HDR:
// the clouds are added in linear light.

float4 TESR_SunDirection;
float4 TESR_SunColor;
float4 TESR_SunAmount;         // x: day 0..1
float4 TESR_SkyColor;
float4 TESR_HorizonColor;
float4 TESR_HZDLayer;          // x: layer bottom (m above sea), y: layer top, z: max distance (m), w: horizon rule start (m)
float4 TESR_HZDNoise;          // x: shape tile (m), y: detail tile (m), z: curl tile (m), w: curl strength (detail tiles)
float4 TESR_HZDWeather;        // x: coverage scale, y: coverage bias, z: type bias, w: weather map tile (m)
float4 TESR_HZDLight;          // x: absorption per metre, y: rain absorption gain, z: HG g (forward), w: powder strength 0..1
float4 TESR_HZDMarch;          // x: steps looking up, y: steps at the horizon, z: frame, w: empty samples before going cheap again
float4 TESR_HZDWind;           // xy: wind offset (m), z: detail drift up (m), w: edge sharpness 0..1
float4 TESR_HZDDir;            // xy: wind direction (unit), z: how far the cloud tops lean along it (m), w: rain darkening of the light 0..1
float4 TESR_HZDColour;         // x: sun strength, y: ambient strength, z: haze distance (m), w: density
float4 TESR_HZDState;          // x: precipitation 0..1, y: weather blend A -> B, z: cone radius, w: brightness
float4 TESR_HZDLayout;         // xy: one cloud-buffer texel in UV, z: history weight (0 = no history), w: history clamp padding
float4 TESR_HZDHigh;           // high 2D layers: x: alto strength, y: cirrus strength, z: alto altitude (m), w: cirrus altitude (m)
float4 TESR_HZDBlocks;         // xy: one march texel (a 4 x 4 block) in UV, zw: the block's pixel marched this frame
float4 TESR_CloudsShadow;      // (VolumetricClouds' constants, shared) x: shadow strength now, y: map range (m across), z: map size (texels)
float4 TESR_CloudsGlow;        // lightning glow: xyz: the spot in the cloud layer (m, world), w: its radius (m)
float4 TESR_CloudsGlowColor;   // rgb: the glow's light (linear, scaled), a: share that lights every cloud evenly
float4x4 TESR_HZDReflectInvVP;  // the water reflection camera's clip space -> world direction
float4x4 TESR_HZDReflectVP;     // last frame's main view-projection (where the history saw a direction)
float4 TESR_HZDReflectData;     // x: strength in the reflection, yz: its size (texels), w: depth of the far plane
float4 TESR_HZDTone;           // x: ambient tint (0 sky colour .. 1 neutral grey), y: shadow floor (least sun light deep in a cloud), z: ground bounce, w: longest full march step (m)
float4 TESR_HZDTint;           // rgb: colour of the sun light on the clouds (linear), a: strength of both tints (0 = off)
float4 TESR_HZDTint2;          // rgb: colour of the sky light on the clouds: shaded sides and undersides (linear); a: StrayClouds 0..1
float4 TESR_HZDMore;           // x: lightning glow soft cap, y: alto coverage, z: cirrus coverage, w: erosion (detail carve)
float4x4 TESR_HZDPrevViewProj; // last frame's view-projection
float4 TESR_HZDExtra;         // x: region tile (m), y: coverage channel (0 R connected .. 1 G islands), z: anvil bias, w: cirrus stretch
float4 TESR_HZDHigh2;          // x: alto tile (m), y: cirrus tile (m), z: alto drift (x wind), w: cirrus drift (x wind)
float4 TESR_HZDVary;           // x: coverage floor (least coverage everywhere), y: breaks (share of the cover carved out), z: break field tile (m), w: alto patch field tile (m)
float4 TESR_HZDDrift;          // xy: air-mass field offset (m), zw: break field offset (m)
float4 TESR_HZDRain;           // rain cover that follows the camera: x: cover 0..1, y: radius (m), z: cloud type inside it, w: how far the base drops (m)
float4 TESR_HZDFine;           // x: shape mip bias (finer) within 15 km, y: skip far detail, z: transmittance a ray stops at
float4 TESR_HZDPerf;           // x: skip blocks under geometry, y: clear-sky skip, z: light reuses the weather, w: 3 light samples deep inside
float4 TESR_HZDMid;            // the mid deck: x: cover (0 = off), y: density, z: base (m above sea), w: top (m)
float4 TESR_HZDMapA;           // weather map A (the weather being left): xy: uv offset (0..1), z: cos, w: sin of its turn
float4 TESR_HZDMapB;           // weather map B (the weather now): the same
float4 TESR_HZDSkyData;        // the water-reflection sky map: x: in use (0 = ReflectionPS marches as before), yz: its size (texels), w: 1 = redraw every texel
float4 TESR_ReciprocalResolution; // x: 1 / width, y: 1 / height (the screen)
float4 TESR_HZDScatter;        // x: multiple-scattering octaves (1 = the old beer pair), y: octave attenuation (extinction and light), z: octave phase, w: back-scatter share
float4 TESR_HZDSkyTop;         // physical sky (Sky > Physical), worked out on the CPU: rgb: the sky straight up (linear), w: share of it (0 = off or night)
float4 TESR_HZDSkyLow;         // rgb: the sky just above the horizon (linear, mean round the compass), a: detail noise size (texels)

// Declared in register order: the effect binds TESR_ samplers by declaration order (a mismatch silently swaps them).
sampler2D TESR_RenderedBuffer : register(s0) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_DepthBuffer : register(s1) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler3D TESR_HZDShape : register(s2) = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; ADDRESSW = WRAP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler3D TESR_HZDDetail : register(s3) = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; ADDRESSW = WRAP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_HZDCurl : register(s4) = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_HZDWeatherMap : register(s5) = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_HZDWeatherMapB : register(s6) = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_BlueNoiseSampler : register(s7) < string ResourceName = "Effects\bluenoise256.dds"; > = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_HZDHistory : register(s8) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; };
sampler2D TESR_HZDAlto : register(s9) = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_HZDCirrus : register(s10) = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_HZDCurrent : register(s11) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; };   // linear: the Temporal box (texel-centre reads stay exact)
sampler2D TESR_HZDSdf : register(s12) = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_HZDSkyMap : register(s13) = sampler_state { ADDRESSU = WRAP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; };
texture NoTexture;   // never set: unbinds a technique's own render target from its sampler

#include "Includes/Depth.hlsl"
#include "Includes/Helpers.hlsl"

static const float LayerBase = TESR_HZDLayer.x - TESR_HZDRain.w;      // the lowest the base gets (rain cover lowers it where it rains)
static const float LayerTop = max(TESR_HZDLayer.y, TESR_HZDLayer.x + 100.0);
static const float Thickness = LayerTop - LayerBase;
static const float MaxDistance = TESR_HZDLayer.z;
static const float HorizonStart = TESR_HZDLayer.w;
static const float EarthRadius = 6371000.0;
static const float MetresPerUnit = 1.0 / 70.0;
static const float2 BufferTexel = TESR_HZDLayout.xy;
// The cloud colour settings go into the light, not the finished cloud, so the silver lining and the shading stay right.
static const float3 SunTint = lerp(float3(1.0, 1.0, 1.0), TESR_HZDTint.rgb, saturate(TESR_HZDTint.a));
static const float3 ShadeTint = lerp(float3(1.0, 1.0, 1.0), TESR_HZDTint2.rgb, saturate(TESR_HZDTint.a));
static const float3 ConeKernel[6] = {
	float3(0.38, 0.27, -0.45), float3(-0.45, 0.36, 0.24), float3(0.15, -0.62, 0.33),
	float3(-0.22, -0.31, -0.56), float3(0.55, -0.05, 0.31), float3(-0.12, 0.58, -0.21) };

// Light samples toward the sun: where segment k of `count` begins, for a path of `reach` metres. Near ones are tens of metres long and they
// grow with the cube of k, so a cloud is shaded by its own bumps whatever the sun's height (even steps were 1.8 km apart at a low sun: every
// point came out fully lit or fully dark). LightReachMax: a low sun's slanted path is cut there.
static const float LightReachMax = 4000.0;
float LightEdge(float k, float count, float reach) { float x = k / count; return 40.0 * k + (reach - 40.0 * count) * x * x * x; }

struct VSOUT { float4 vertPos : POSITION; float2 UVCoord : TEXCOORD0; };
struct VSIN { float4 vertPos : POSITION0; float2 UVCoord : TEXCOORD0; };
VSOUT FrameVS(VSIN IN) { VSOUT OUT = (VSOUT)0.0f; OUT.vertPos = IN.vertPos; OUT.UVCoord = IN.UVCoord; return OUT; }

float Remap(float v, float lo, float hi, float newLo, float newHi) { return newLo + (v - lo) / max(hi - lo, 1e-5) * (newHi - newLo); }

// Distance along a ray whose direction has vertical part dz to climb `above` metres on a curved earth: the height along the ray
// is t dz + t^2 / 2R (the parabola stays exact to the metre over the distances used and keeps float precision).
float ShellDistance(float dz, float above) {
	return EarthRadius * (-dz + sqrt(dz * dz + 2.0 * above / EarthRadius));
}

// Height gradients by cloud type (slide 34): each a ramp up (start, full) and a ramp down (full, end) over the layer's height 0..1.
float Ramp(float h, float4 r) { return smoothstep(r.x, r.y, h) * (1.0 - smoothstep(r.z, r.w, h)); }
float HeightGradient(float h, float type) {
	float stratus = Ramp(h, float4(0.00, 0.05, 0.10, 0.20));
	float strato = Ramp(h, float4(0.02, 0.15, 0.30, 0.55));
	// flat floor: cumulus reaches full density within the first 3% of the layer (the condensation level), so the bottoms are level
	float cumulus = Ramp(h, float4(0.00, 0.03, 0.60, 0.95));
	return type < 0.5 ? lerp(stratus, strato, type * 2.0) : lerp(strato, cumulus, type * 2.0 - 1.0);
}

// The weather at a point: R coverage, G precipitation, B cloud type. The map is lerped to the next one while the weather changes;
// then the talk's rules: far clouds (past HorizonStart) turn to cumulus at about half coverage, and rain builds cumulonimbus.
float4 WeatherAt(float2 xy, float distance) {
	float2 uv = xy / TESR_HZDWeather.w;
	// each map is read turned by its own angle and slid by its own offset (picked per weather and game day), so a repeated map looks new
	float2 uvA = float2(uv.x * TESR_HZDMapA.z - uv.y * TESR_HZDMapA.w, uv.x * TESR_HZDMapA.w + uv.y * TESR_HZDMapA.z) + TESR_HZDMapA.xy;
	float2 uvB = float2(uv.x * TESR_HZDMapB.z - uv.y * TESR_HZDMapB.w, uv.x * TESR_HZDMapB.w + uv.y * TESR_HZDMapB.z) + TESR_HZDMapB.xy;
	float3 w = tex2Dlod(TESR_HZDWeatherMap, float4(uvA, 0.0, 0.0)).rgb;
	w = lerp(w, tex2Dlod(TESR_HZDWeatherMapB, float4(uvB, 0.0, 0.0)).rgb, TESR_HZDState.y);
	// R: connected sheets, G: separate islands (Nubis 2017); CoverageChannel blends them
	float cov = saturate(lerp(w.r, w.g, TESR_HZDExtra.y) * TESR_HZDWeather.x + TESR_HZDWeather.y);
	// air masses: the map tile is small (16 km), so a slow 2D field (the 4x Worley of the shape noise, read at a big tile) lifts the coverage in
	// some regions and thins it in others; the repeat of the map then never shows as a pattern
	// (it drifts with a share of the wind, AirDrift, so heavy and thin regions pass over one spot through the day)
	float air = tex3Dlod(TESR_HZDShape, float4((xy + TESR_HZDDrift.xy) / max(TESR_HZDExtra.x, 1000.0), 0.37, 1.0)).a;
	cov = saturate(cov * lerp(0.45, 1.35, smoothstep(0.25, 0.75, air)));
	// coverage floor: a least coverage everywhere (still varied by the air mass), so "lots of cloud" is one slider; the type stays the map's
	cov = max(cov, TESR_HZDVary.x * lerp(0.75, 1.1, smoothstep(0.25, 0.75, air)));
	// the field round the camera that the rain closes (used by the breaks here and by the rain cover below)
	float2 camera = TESR_CameraPosition.xy * MetresPerUnit;
	float radius = max(TESR_HZDRain.y, 500.0);
	float field = 1.0 - smoothstep(radius, radius * 2.0, length(xy - camera));
	float cover = saturate(TESR_HZDRain.x) * field;
	// breaks: a large slow field opens holes of blue in the cover (and through the floor); not where the rain cover is
	float hole = tex3Dlod(TESR_HZDShape, float4((xy + TESR_HZDDrift.zw) / max(TESR_HZDVary.z, 1000.0), 0.61, 1.0)).a;
	cov *= 1.0 - saturate(TESR_HZDVary.y) * smoothstep(0.55, 0.8, hole) * (1.0 - cover);
	// StrayClouds: weak coverage lets only the shape noise's peaks through, as many tiny islands; thin it (1 = all of them)
	cov *= lerp(TESR_HZDTint2.w, 1.0, smoothstep(0.06, 0.22, cov));
	// the air-mass noise also nudges the type a little: one sky mixes cumulus and stratocumulus areas
	float type = saturate(w.b + TESR_HZDWeather.z + (air - 0.5) * 0.3);
	float far = smoothstep(HorizonStart, max(MaxDistance, HorizonStart + 1000.0), distance);
	cov = max(cov, 0.5 * far);
	type = lerp(type, 1.0, far);
	float precip = saturate(TESR_HZDState.x);
	cov = lerp(cov, max(cov, 0.7), precip);
	type = lerp(type, 1.0, precip);
	// rain cover (follows the camera): while it rains the sky overhead is closed. A field round the camera, full inside RainRadius and gone by
	// twice that, lifts the coverage, turns the clouds to layer cloud and lowers their base; further out the map shows (breaks toward the horizon)
	cov = max(cov, cover);
	type = lerp(type, TESR_HZDRain.z, cover);
	precip = max(precip, cover);
	return float4(cov, precip, type, TESR_HZDRain.w * field);
}

// Cloud density at a point (slides 29-37). p: world metres, wind already added; h: 0..1 in the layer; fullDetail 0 = the cheap
// shape only (the first test of the march, and the far light samples), 1 = the detail erosion with curl distortion too.
// lod: x the mip of the shape (and curl) read, y of the detail read.
float SampleDensity(float3 p, float h, float4 weather, float2 lod, float fullDetail) {
	float cov = weather.x;
	// the base is lowered where the rain cover is (weather.w metres): h is re-read against the lowered base
	float baseHere = TESR_HZDLayer.x - weather.w;
	h = (LayerBase + h * Thickness - baseHere) / max(LayerTop - baseHere, 1.0);
	if (cov <= 0.0 || h <= 0.0 || h >= 1.0) return 0.0;
	// anvil bias (Nubis 2017): near the top coverage is raised, so storm clouds spread into an anvil
	cov = pow(cov, lerp(1.0, lerp(1.0, 0.5, TESR_HZDExtra.z), saturate((h - 0.7) / 0.1)));
	// the tops of the clouds lean along the wind: the lookup slides back with the height squared (slide 36)
	float3 s = float3(p.xy - TESR_HZDDir.xy * (h * h * TESR_HZDDir.z), p.z) / TESR_HZDNoise.x;
	float4 n = tex3Dlod(TESR_HZDShape, float4(s, lod.x));
	float lowFbm = n.g * 0.625 + n.b * 0.25 + n.a * 0.125;
	float base = saturate(Remap(n.r, -(1.0 - lowFbm), 1.0, 0.0, 1.0));
	base *= HeightGradient(h, weather.z);
	base = saturate(Remap(base, 1.0 - cov, 1.0, 0.0, 1.0)) * sqrt(cov);  // coverage: thins the bottoms too (slide 35); sqrt keeps cell centres solid
	[branch] if (fullDetail > 0.5 && base > 0.0 && (TESR_HZDFine.y < 0.5 || lod.y < 2.5)) {
		// the curl field is shifted a different way at every height (a flat 2D field would stir whole columns in the same circle) and only
		// pushes sideways; more swirl low down (slide 37)
		float2 curl = tex2Dlod(TESR_HZDCurl, float4(p.xy / TESR_HZDNoise.z + h * float2(0.37, 0.61), 0.0, lod.x)).rg * 2.0 - 1.0;
		float3 q = float3(p.xy, p.z + TESR_HZDWind.z) / TESR_HZDNoise.y + float3(curl, 0.0) * TESR_HZDNoise.w * (1.0 - h);
		float3 d = tex3Dlod(TESR_HZDDetail, float4(q, lod.y)).rgb;
		float hiFbm = d.r * 0.625 + d.g * 0.25 + d.b * 0.125;
		float modifier = lerp(hiFbm, 1.0 - hiFbm, saturate(h * 10.0));      // wispy bottoms, billowy tops
		// the erosion fades out at the very floor, so the detail wisps the sides and tops but does not eat the base upward (flat bottoms)
		base = saturate(Remap(base, modifier * TESR_HZDMore.w * smoothstep(0.02, 0.14, h), 1.0, 0.0, 1.0));   // Erosion: how far the detail noise carves the edges
	}
	else if (fullDetail > 0.5 && base > 0.0) {
		// SkipFarDetail: far off the detail is at its coarsest, close to flat: carve by its mean instead of reading it
		base = saturate(Remap(base, 0.5 * TESR_HZDMore.w * smoothstep(0.02, 0.14, h), 1.0, 0.0, 1.0));
	}
	// EdgeSharpness: the faint fringe is cut and low densities rise fast to solid, so a cloud has a silhouette (the cheap test uses it too)
	float k = TESR_HZDWind.w;
	base = saturate((base - 0.04 * k) / (1.0 - 0.04 * k));
	return pow(base, lerp(1.0, 0.45, k));
}

// Henyey-Greenstein, normalised over the sphere.
float HG(float c, float g) {
	return (1.0 - g * g) / (12.5663706 * pow(max(1.0 + g * g - 2.0 * g * c, 1e-4), 1.5));
}

// Two lobes (Frostbite, Hillaire 2016 5.7): the forward one (the silver lining) and a faint one back toward the sun's side of the
// viewer, BackScatter of the light; k narrows both (the later scattering octaves are closer to even).
float DualPhase(float c, float k) {
	return lerp(HG(c, TESR_HZDLight.z * k), HG(c, -0.3 * k), TESR_HZDScatter.w);
}

// The cloud's position at distance t along the ray: world metres with the wind added, and its height in the layer.
float3 RayPoint(float3 camera, float3 dir, float t, out float h) {
	float altitude = camera.z + t * dir.z + t * t / (2.0 * EarthRadius);
	h = (altitude - LayerBase) / Thickness;
	return float3(camera.xy + dir.xy * t + TESR_HZDWind.xy, altitude);
}

// ---- 1: March ----
float4 MarchRay(float3 dir, float jitter) {
	float3 camera = TESR_CameraPosition.xyz * MetresPerUnit;
	float inner = max(LayerBase - camera.z, 50.0);
	float outer = max(LayerTop - camera.z, inner + 100.0);
	float tStart = ShellDistance(dir.z, inner);
	float tEnd = min(ShellDistance(dir.z, outer), MaxDistance / max(length(dir.xy), 0.05));
	if (dir.z < -0.05 || tStart >= tEnd) return float4(0.0, 0.0, 0.0, 1.0);
	float steps = lerp(TESR_HZDMarch.y, TESR_HZDMarch.x, saturate(dir.z / 0.3));
	float dt = (tEnd - tStart) / steps;
	float t = tStart + dt * jitter;
	// MaxStep: full samples are never further apart than this; the cheap test keeps the long stride, so a ray still reaches far
	float dtShort = min(dt, max(TESR_HZDTone.w, 1.0));
	float hitAt = 0.0;     // where the cheap test last found a cloud: full samples run at least to there

	float3 light = normalize(TESR_SunDirection.xyz);
	float day = saturate(TESR_SunAmount.x);
	float cosView = dot(dir, light);
	float rain = TESR_HZDDir.w;
	float absorb = TESR_HZDLight.x * (1.0 + TESR_HZDLight.y * rain);
	float3 sun = linearize(TESR_SunColor.rgb) * SunTint * TESR_HZDColour.x * lerp(0.15, 1.0, day) * (1.0 - 0.5 * rain);
	float3 skyTop = linearize(TESR_SkyColor.rgb);
	float3 skyLow = linearize(TESR_HorizonColor.rgb);
	// Colour rule: a cloud must never sink into the sky behind it. Sky light is pulled toward a neutral grey of the same brightness
	// (AmbientTint), so shaded sides and undersides read grey-white, not sky blue; and a back-lit centre keeps a floor of sun light, so it
	// stays brighter than, or a grey distinct from, the sky behind it.
	float3 ambBottomSky = lerp(skyLow, skyTop, 0.5);
	float3 ambientBottom = lerp(ambBottomSky, dot(ambBottomSky, float3(0.3, 0.59, 0.11)).xxx, TESR_HZDTone.x) * ShadeTint * TESR_HZDColour.y * 0.5 * (1.0 - 0.5 * rain);
	float3 ambientTop = lerp(skyTop, dot(skyTop, float3(0.3, 0.59, 0.11)).xxx, TESR_HZDTone.x) * ShadeTint * TESR_HZDColour.y * (1.0 - 0.3 * rain);
	// physical sky on: the tops of the clouds take the sky straight up, the bases the horizon's light scaled by GroundBounce
	// (Frostbite 5.5.1: a height gradient from that share to 1), so clouds and sky agree at sunset
	float physShare = TESR_HZDSkyTop.w;
	float3 physTop = lerp(TESR_HZDSkyTop.rgb, dot(TESR_HZDSkyTop.rgb, float3(0.3, 0.59, 0.11)).xxx, TESR_HZDTone.x) * ShadeTint * TESR_HZDColour.y * (1.0 - 0.3 * rain);
	float3 physLow = lerp(TESR_HZDSkyLow.rgb, dot(TESR_HZDSkyLow.rgb, float3(0.3, 0.59, 0.11)).xxx, TESR_HZDTone.x) * ShadeTint * TESR_HZDColour.y * TESR_HZDTone.z * (1.0 - 0.5 * rain);
	ambientTop = lerp(ambientTop, physTop, physShare);
	ambientBottom = lerp(ambientBottom, physLow, physShare);
	float phase = DualPhase(cosView, 1.0);
	float multiView = saturate(0.5 - 0.5 * cosView);     // multiple scattering only away from the sun
	// multiple-scattering octaves (Wrenninge; Frostbite 5.8): octave i sees extinction a^i, gives a^i of the light and has its phase
	// narrowed by c^i. The weights and attenuations are the same along the whole ray, so a lit sample costs one exp. The sum is divided
	// by the octaves' total away from the sun (not toward it), so the silver lining keeps its strength and the rest does not wash out.
	float a = TESR_HZDScatter.y, c = TESR_HZDScatter.z;
	float4 attenuation = float4(1.0, a, a * a, a * a * a);
	float4 octaveMask = step(float4(0.0, 1.5, 2.5, 3.5), TESR_HZDScatter.x);
	float4 octaveWeight = float4(phase, DualPhase(cosView, c), DualPhase(cosView, c * c), DualPhase(cosView, c * c * c)) * attenuation * octaveMask;
	octaveWeight /= lerp(1.0, dot(attenuation, octaveMask), multiView);
	float lightRise = max(light.z, 0.2);
	float lightReach = clamp(Thickness / lightRise * 1.3333, 400.0, LightReachMax);     // the light path the six samples cover

	// mip by footprint: how wide one cloud-buffer pixel is at distance t against one texel of each volume (Shape 128^3, Detail 64^3)
	float pixelAngle = 2.0 / TESR_ProjectionTransform[1][1] * BufferTexel.y;
	float2 texelsPerMetre = pixelAngle * float2(128.0 / TESR_HZDNoise.x, max(TESR_HZDSkyLow.w, 32.0) / TESR_HZDNoise.y);
	float mode = 0.0;      // 0 = cheap samples at twice the step, 1 = full samples
	float empty = 0.0;
	float transmittance = 1.0;
	float3 scattered = 0.0;
	float depthSum = 0.0, depthWeight = 0.0;
	// The loop's own condition carries the exit (a 'break' inside is compiled to a never-taken branch: every ray would run all steps)
	[loop] for (float i = 0.0; i < 200.0 && t < tEnd && transmittance > max(TESR_HZDFine.z, 0.01); i += 1.0) {
		float h;
		float3 p = RayPoint(camera, dir, t, h);
		float horizontal = t * length(dir.xy);
		float4 weather = WeatherAt(p.xy - TESR_HZDWind.xy, horizontal);
		float2 lod = clamp(log2(max(t * texelsPerMetre, 1.0)), 0.0, 3.0);
		lod.x = max(lod.x - TESR_HZDFine.x * (1.0 - smoothstep(12000.0, 15000.0, t)), 0.0);     // SharpBias: a finer shape mip near by
		float density = SampleDensity(p, h, weather, lod, mode) * TESR_HZDColour.w;
		if (mode < 0.5) {
			if (density > 0.0) { hitAt = t; t -= dt * 2.0; mode = 1.0; empty = 0.0; }    // a cloud: step back, then full samples
			else {
				float stride = dt * 2.0;
				[branch] if (TESR_HZDPerf.y > 0.5) {
					// SkipClearSky: no cover within `far` of here, so jump; never past HorizonStart, where the far rule makes cover
					float2 uv = (p.xy - TESR_HZDWind.xy) / TESR_HZDWeather.w;
					uv = float2(uv.x * TESR_HZDMapB.z - uv.y * TESR_HZDMapB.w, uv.x * TESR_HZDMapB.w + uv.y * TESR_HZDMapB.z) + TESR_HZDMapB.xy;
					float far = tex2Dlod(TESR_HZDSdf, float4(uv, 0.0, 0.0)).r * TESR_HZDWeather.w - 200.0;
					float along = max(length(dir.xy), 0.05);
					stride = max(stride, min(far, HorizonStart - horizontal) / along);
				}
				t += stride;
			}
		}
		else {
			float ds = i < 136.0 ? dtShort : dt;     // the last samples of the budget go long again, so the ray still ends
			[branch] if (density > 0.0) {
				empty = 0.0;
				// light: 6 samples in a cone toward the sun, close together first and far apart last (LightEdge). Full detail until
				// the ray is mostly opaque (slide 83), cheap after.
				float lightDetail = transmittance > 0.7 ? 1.0 : 0.0;
				float lightDepth = 0.0;
				// DeepLightSamples: deep inside (little of what is here reaches the eye) every other sample is enough
				float every = TESR_HZDPerf.w > 0.5 && transmittance < 0.3 ? 2.0 : 1.0;
				[loop] for (int j = 0; j < 6; j++) {
					[branch] if (every > 1.5 && (j == 0 || j == 2 || j == 4)) continue;
					float from = LightEdge(j + 1.0 - every, 6.0, lightReach);     // the three deep samples each cover two segments
					float width = LightEdge(j + 1.0, 6.0, lightReach) - from;
					float reach = from + 0.5 * width;
					float3 q = p + light * reach + ConeKernel[j] * (reach * TESR_HZDState.z);
					float hq = h + (light.z * reach) / Thickness + ConeKernel[j].z * reach * TESR_HZDState.z / Thickness;
					// LightWeatherReuse: the near samples are within about a kilometre, so the march sample's weather serves
					float4 wq = weather;
					[branch] if (TESR_HZDPerf.z < 0.5 || j >= 4) wq = WeatherAt(q.xy - TESR_HZDWind.xy, horizontal);
					lightDepth += SampleDensity(q, hq, wq, lod + 0.4 * j, lightDetail) * TESR_HZDColour.w * width;     // longer segments read a coarser mip
				}
				// Nubis (Schneider, SIGGRAPH 2017): beer plus a second, wider beer so light reaches deep into the cloud when looking away
				// from the sun, and the in-scatter probability (deep inside and high up, more light has scattered into the point) in
				// place of the 2015 powder term, which made thin cloud read as holes.
				float depthLight = lightDepth * absorb;
				float beer = exp(-depthLight);
				float multi = max(beer, exp(-depthLight * 0.25) * 0.7);
				float inScatter = (0.05 + pow(saturate(density), lerp(0.5, 2.0, saturate((h - 0.3) / 0.55)))) * pow(lerp(0.1, 1.0, saturate((h - 0.07) / 0.07)), 0.8);
				float single = max(lerp(beer, multi, lerp(0.6, 1.0, multiView)), TESR_HZDTone.y) * phase;       // ScatterOctaves = 1
				float octaves = max(dot(octaveWeight, exp(-depthLight * attenuation)), TESR_HZDTone.y * phase);
				float energy = (TESR_HZDScatter.x > 1.5 ? octaves : single) * lerp(1.0, saturate(inScatter), TESR_HZDLight.w);
				// shading: undersides and cloud interiors are darker, tops stay bright (the 2017 vertical term on the sun, the height and the
				// light's depth on the sky light), so the base reads dark against a lit top
				float vertical = lerp(0.6, 1.0, smoothstep(0.0, 0.5, h));
				float3 ambient = lerp(ambientBottom, ambientTop, saturate(h)) * vertical * lerp(0.75, 1.0, multi);
				float3 radiance = sun * energy * lerp(0.75, 1.0, vertical) + ambient;
				float extinction = density * absorb;
				float stepT = exp(-extinction * ds);
				scattered += transmittance * radiance * (1.0 - stepT);   // energy-conserving step
				depthSum += t * transmittance * (1.0 - stepT);
				depthWeight += transmittance * (1.0 - stepT);
				transmittance *= stepT;
			}
			else {
				empty += 1.0;
				mode = empty >= TESR_HZDMarch.w && t >= hitAt ? 0.0 : 1.0;
			}
			t += ds;
		}
	}
	// far clouds thin out into the sky (the sky's own colour is the haze)
	float distance = depthWeight > 0.0 ? depthSum / depthWeight : tStart;
	float haze = exp(-distance / max(TESR_HZDColour.z, 1.0));
	scattered *= haze;
	transmittance = lerp(1.0, transmittance, haze);

	return float4(scattered, transmittance);
}

// The mid deck (sky layers): a thin stratocumulus sheet of its own between the low clouds and the flat alto layer, so the decks
// pass over each other with parallax. Its cover is the weather map's island channel read at another size and place.
float MidDensityAt(float3 p, float h, float2 lod, float fullDetail) {
	float2 uv = p.xy / (TESR_HZDWeather.w * 1.7);
	uv = float2(uv.x * TESR_HZDMapB.z - uv.y * TESR_HZDMapB.w, uv.x * TESR_HZDMapB.w + uv.y * TESR_HZDMapB.z) + TESR_HZDMapB.xy + float2(0.37, 0.61);
	float cov = saturate(tex2Dlod(TESR_HZDWeatherMapB, float4(uv, 0.0, 0.0)).g + lerp(-0.6, 0.6, TESR_HZDMid.x));
	if (cov <= 0.0 || h <= 0.0 || h >= 1.0) return 0.0;
	float3 moved = float3(p.xy + TESR_HZDWind.xy, p.z);
	float4 n = tex3Dlod(TESR_HZDShape, float4(moved / (TESR_HZDNoise.x * 0.6), lod.x));
	float base = saturate(Remap(n.r, -(1.0 - (n.g * 0.625 + n.b * 0.25 + n.a * 0.125)), 1.0, 0.0, 1.0));
	base *= smoothstep(0.0, 0.15, h) * (1.0 - smoothstep(0.65, 1.0, h));      // flat base, flat top
	base = saturate(Remap(base, 1.0 - cov, 1.0, 0.0, 1.0)) * sqrt(cov);
	[branch] if (fullDetail > 0.5 && lod.y < 1.5 && base > 0.0) {
		float3 d = tex3Dlod(TESR_HZDDetail, float4(float3(moved.xy, moved.z + TESR_HZDWind.z) / TESR_HZDNoise.y, lod.y)).rgb;
		base = saturate(Remap(base, (1.0 - (d.r * 0.625 + d.g * 0.25 + d.b * 0.125)) * TESR_HZDMore.w * 0.5, 1.0, 0.0, 1.0));
	}
	return base * TESR_HZDMid.y;
}

float4 MarchMid(float3 dir, float jitter) {
	float3 camera = TESR_CameraPosition.xyz * MetresPerUnit;
	float thick = max(TESR_HZDMid.w - TESR_HZDMid.z, 100.0);
	float inner = max(TESR_HZDMid.z - camera.z, 50.0);
	float tStart = ShellDistance(dir.z, inner);
	float tEnd = min(ShellDistance(dir.z, max(TESR_HZDMid.w - camera.z, inner + 100.0)), MaxDistance * 1.5 / max(length(dir.xy), 0.05));
	if (dir.z < 0.0 || tStart >= tEnd) return float4(0.0, 0.0, 0.0, 1.0);
	float steps = lerp(12.0, 24.0, saturate(dir.z / 0.3));
	float dt = (tEnd - tStart) / steps;

	float3 light = normalize(TESR_SunDirection.xyz);
	float rain = TESR_HZDDir.w;
	float absorb = TESR_HZDLight.x * (1.0 + TESR_HZDLight.y * rain);
	float3 sun = linearize(TESR_SunColor.rgb) * SunTint * TESR_HZDColour.x * lerp(0.15, 1.0, saturate(TESR_SunAmount.x)) * (1.0 - 0.5 * rain);
	float3 sky = lerp(lerp(linearize(TESR_HorizonColor.rgb), linearize(TESR_SkyColor.rgb), 0.75), TESR_HZDSkyTop.rgb, TESR_HZDSkyTop.w);
	float3 ambient = lerp(sky, dot(sky, float3(0.3, 0.59, 0.11)).xxx, TESR_HZDTone.x) * ShadeTint * TESR_HZDColour.y * (1.0 - 0.3 * rain);
	float phase = DualPhase(dot(dir, light), 1.0);
	float lightReach = min(thick / max(light.z, 0.2), LightReachMax);
	float pixelAngle = 2.0 / TESR_ProjectionTransform[1][1] * BufferTexel.y;
	float2 texelsPerMetre = pixelAngle * float2(128.0 / (TESR_HZDNoise.x * 0.6), max(TESR_HZDSkyLow.w, 32.0) / TESR_HZDNoise.y);

	float t = tStart + dt * jitter;
	float transmittance = 1.0;
	float3 scattered = 0.0;
	float depth = tStart;
	[loop] for (float i = 0.0; i < 24.0 && t < tEnd && transmittance > 0.02; i += 1.0) {
		float altitude = camera.z + t * dir.z + t * t / (2.0 * EarthRadius);
		float3 p = float3(camera.xy + dir.xy * t, altitude);
		float h = (altitude - TESR_HZDMid.z) / thick;
		float2 lod = clamp(log2(max(t * texelsPerMetre, 1.0)), 0.0, 3.0);
		float density = MidDensityAt(p, h, lod, 1.0);
		[branch] if (density > 0.0) {
			float lightDepth = 0.0;
			[loop] for (int j = 0; j < 3; j++) {
				float from = LightEdge(j, 3.0, lightReach);
				float width = LightEdge(j + 1.0, 3.0, lightReach) - from;
				float3 q = p + light * (from + 0.5 * width);
				lightDepth += MidDensityAt(q, (q.z - TESR_HZDMid.z) / thick, lod + 0.5 * j, 0.0) * TESR_HZDColour.w * width;
			}
			float depthLight = lightDepth * absorb;
			float energy = max(exp(-depthLight), exp(-depthLight * 0.25) * 0.7) * phase;
			float3 radiance = sun * energy + ambient * lerp(0.6, 1.0, saturate(h));
			float stepT = exp(-density * TESR_HZDColour.w * absorb * dt);
			if (transmittance > 0.99) depth = t;
			scattered += transmittance * radiance * (1.0 - stepT);
			transmittance *= stepT;
		}
		t += dt;
	}
	float haze = exp(-depth / max(TESR_HZDColour.z, 1.0));
	return float4(scattered * haze, lerp(1.0, transmittance, haze));
}

float4 MarchPS(VSOUT IN, float2 vpos : VPOS) : COLOR0 {
	// SkipHidden: a block with no sky anywhere in or around it is not marched (alpha -1000: TemporalPS keeps what it had)
	[branch] if (TESR_HZDPerf.x > 0.5) {
		float sky = 0.0;
		[unroll] for (int y = 0; y < 3; y++) {
			[unroll] for (int x = 0; x < 3; x++)
				sky += step(farZ * 0.9961, readDepthLod((vpos * 4.0 + float2(x, y) * 2.5 - 0.5) * BufferTexel));
		}
		if (sky < 0.5) return float4(0.0, 0.0, 0.0, -1000.0);
	}
	float2 pixel = vpos * 4.0 + TESR_HZDBlocks.zw;          // this frame's pixel of the 4 x 4 block, in cloud-buffer pixels
	float2 uv = (pixel + 0.5) * BufferTexel;
	float jitter = frac(tex2Dlod(TESR_BlueNoiseSampler, float4(pixel / 256.0, 0, 0)).r + TESR_HZDMarch.z * 0.61803398875);
	float3 dir = normalize(toWorld(uv));
	float4 low = MarchRay(dir, jitter);
	[branch] if (TESR_HZDMid.x > 0.0 && low.a > 0.01) {
		float4 mid = MarchMid(dir, jitter);
		low = float4(low.rgb + low.a * mid.rgb, low.a * mid.a);
	}
	return low;
}

// This frame's march read bilinearly: used where there is no history (reset, or the reprojection left the screen).
float4 CurrentSmooth(float2 uv) {
	float2 size = 1.0 / TESR_HZDBlocks.xy;
	float2 position = uv * size - 0.5;
	float2 f = frac(position);
	float2 c = (floor(position) + 0.5) * TESR_HZDBlocks.xy;
	float4 a = tex2Dlod(TESR_HZDCurrent, float4(c, 0, 0));
	float4 b = tex2Dlod(TESR_HZDCurrent, float4(c + float2(TESR_HZDBlocks.x, 0.0), 0, 0));
	float4 d = tex2Dlod(TESR_HZDCurrent, float4(c + float2(0.0, TESR_HZDBlocks.y), 0, 0));
	float4 e = tex2Dlod(TESR_HZDCurrent, float4(c + TESR_HZDBlocks.xy, 0, 0));
	// blocks that were not marched (hidden by geometry, alpha -1000) take no part
	float4 w = float4((1.0 - f.x) * (1.0 - f.y), f.x * (1.0 - f.y), (1.0 - f.x) * f.y, f.x * f.y) * step(0.0, float4(a.a, b.a, d.a, e.a));
	float total = dot(w, 1.0);
	return total > 1e-4 ? (a * w.x + b * w.y + d * w.z + e * w.w) / total : float4(0.0, 0.0, 0.0, 1.0);
}

// ---- 2: Temporal reconstruction ----
// Each cloud-buffer pixel is marched once in 16 frames; the other 15 it takes from last frame's picture, moved by the camera's turn
// (the clouds are kilometres away, so only the rotation shifts them on screen) and held within what this frame's march shows around it.
float4 TemporalPS(VSOUT IN, float2 vpos : VPOS) : COLOR0 {
	float2 uv = (vpos + 0.5) * BufferTexel;
	float2 block = floor(vpos * 0.25);
	float2 blockUV = (block + 0.5) * TESR_HZDBlocks.xy;
	float4 current = tex2Dlod(TESR_HZDCurrent, float4(blockUV, 0, 0));
	bool hidden = current.a < 0.0;     // not marched this frame (SkipHidden)
	float4 lo = hidden ? float4(1e6, 1e6, 1e6, 1.0) : current, hi = hidden ? float4(0.0, 0.0, 0.0, 0.0) : current;
	// the box from this frame's march read bilinearly around the pixel's own position, so it changes smoothly from pixel to pixel
	// (built from the block's texels it was the same for all 16 pixels of a block and showed as blocks while the clouds change)
	[unroll] for (int y = -1; y <= 1; y++) {
		[unroll] for (int x = -1; x <= 1; x++) {
			float4 n = tex2Dlod(TESR_HZDCurrent, float4(uv + float2(x, y) * TESR_HZDBlocks.xy, 0, 0));
			if (n.a >= 0.0) { lo = min(lo, n); hi = max(hi, n); }     // a read that mixes in an unmarched block goes negative
		}
	}
	// the box the history is held in is widened by a share of its own range: the march samples a block apart are all a pixel sees, and
	// clamping to them exactly throws away the detail the 16 frames have built up
	float4 pad = (hi - lo) * TESR_HZDLayout.w;
	lo -= pad; hi += pad;
	bool fresh = all(vpos - block * 4.0 == TESR_HZDBlocks.zw);
	float3 dir = normalize(toWorld(uv));
	float4 clip = mul(float4(dir, 0.0), TESR_HZDPrevViewProj);
	float weight = TESR_HZDLayout.z;
	[branch] if (clip.w <= 0.0 || weight <= 0.0) return CurrentSmooth(uv);
	float2 previous = clip.xy / clip.w * float2(0.5, -0.5) + 0.5;
	if (any(previous < 0.0) || any(previous > 1.0)) return CurrentSmooth(uv);
	float4 seen = tex2Dlod(TESR_HZDHistory, float4(previous, 0, 0));
	if (hidden) return seen;
	float4 history = clamp(seen, lo, hi);
	return fresh ? lerp(current, history, weight) : history;
}

// ---- 0: Composite ----
// Catmull-Rom upsampling of the cloud buffer in nine bilinear taps. Clamped (it can overshoot at hard edges).
float4 CatmullRom(float2 uv) {
	float2 size = 1.0 / BufferTexel;
	float2 position = uv * size;
	float2 centre = floor(position - 0.5) + 0.5;
	float2 f = position - centre;
	float2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
	float2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
	float2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
	float2 w3 = f * f * (-0.5 + 0.5 * f);
	float2 w12 = w1 + w2;
	float2 offset12 = w2 / w12;
	float2 t0 = (centre - 1.0) * BufferTexel, t3 = (centre + 2.0) * BufferTexel, t12 = (centre + offset12) * BufferTexel;
	float4 result = 0.0;
	result += tex2Dlod(TESR_HZDHistory, float4(t0.x, t0.y, 0, 0)) * w0.x * w0.y;
	result += tex2Dlod(TESR_HZDHistory, float4(t12.x, t0.y, 0, 0)) * w12.x * w0.y;
	result += tex2Dlod(TESR_HZDHistory, float4(t3.x, t0.y, 0, 0)) * w3.x * w0.y;
	result += tex2Dlod(TESR_HZDHistory, float4(t0.x, t12.y, 0, 0)) * w0.x * w12.y;
	result += tex2Dlod(TESR_HZDHistory, float4(t12.x, t12.y, 0, 0)) * w12.x * w12.y;
	result += tex2Dlod(TESR_HZDHistory, float4(t3.x, t12.y, 0, 0)) * w3.x * w12.y;
	result += tex2Dlod(TESR_HZDHistory, float4(t0.x, t3.y, 0, 0)) * w0.x * w3.y;
	result += tex2Dlod(TESR_HZDHistory, float4(t12.x, t3.y, 0, 0)) * w12.x * w3.y;
	result += tex2Dlod(TESR_HZDHistory, float4(t3.x, t3.y, 0, 0)) * w3.x * w3.y;
	return float4(max(result.rgb, 0.0), saturate(result.a));
}

// High clouds (slide 86; Nubis 2022 for the heights): alto and cirrus as 2D textures on planes above the layer, behind the low clouds.
// Drawn at full resolution every frame in the composite (and the water reflection), not in the march: the march is a quarter-size buffer
// with one pixel in 16 new each frame, and the small, sharp alto cells came out blocky and kept reshaping through the history.
// rgb: the light they send toward the eye (linear), a: how much of the sky behind still shows. pixelAngle: one pixel's angle (radians).
static const float HighTextureSize = 1024.0;   // High\*.dds are 1024 x 1024

// The mip whose texels are about one pixel wide on a plane distance t along a ray rising dz (the mean of the two axes' footprints).
float FootprintLod(float t, float pixelAngle, float dz, float tile) {
	float metres = t * pixelAngle / sqrt(max(dz, 0.03));
	return log2(max(metres / tile * HighTextureSize, 1.0));
}

float4 HighLayers(float3 dir, float pixelAngle) {
	float3 camera = TESR_CameraPosition.xyz * MetresPerUnit;
	float3 light = normalize(TESR_SunDirection.xyz);
	float day = saturate(TESR_SunAmount.x);
	float cosView = dot(dir, light);
	float rain = TESR_HZDDir.w;
	float3 sun = linearize(TESR_SunColor.rgb) * SunTint * TESR_HZDColour.x * lerp(0.15, 1.0, day) * (1.0 - 0.5 * rain);
	float3 skyTop = lerp(linearize(TESR_SkyColor.rgb), TESR_HZDSkyTop.rgb, TESR_HZDSkyTop.w);	// the physical sky's when it is on
	float3 skyLow = lerp(linearize(TESR_HorizonColor.rgb), TESR_HZDSkyLow.rgb, TESR_HZDSkyTop.w);
	float3 ambientTop = lerp(skyTop, dot(skyTop, float3(0.3, 0.59, 0.11)).xxx, TESR_HZDTone.x) * ShadeTint * TESR_HZDColour.y * (1.0 - 0.3 * rain);
	float phase = HG(cosView, TESR_HZDLight.z);
	float transmittance = 1.0;
	float3 scattered = 0.0;
	float up = smoothstep(0.03, 0.4, dir.z);
	[branch] if (up > 0.0) {
		float2 wind = TESR_HZDWind.xy;
		float2 turn = float2(0.906, 0.423);     // the second tap's direction: the wind turned by about 25 degrees
		float altoT = ShellDistance(max(dir.z, 0.03), max(TESR_HZDHigh.z - camera.z, 500.0));
		float2 altoP = camera.xy + dir.xy * altoT;
		float altoTile = max(TESR_HZDHigh2.x, 1.0);
		float altoFar = saturate(altoT / 120000.0);                       // far cells fade: less contrast, a blurrier mip
		float altoLod = max(saturate(altoT / 60000.0) * 4.0, FootprintLod(altoT, pixelAngle, dir.z, altoTile));   // never finer than the pixel: no shimmer
		// the cell texture is a full field of cells; the second tap has its own size and direction, so the cells stay irregular
		// no curl warp: bent rows read as wavy lines; the cells stay irregular through the two sizes mixed. Both taps move with one drift
		// (the second is the same moved point, turned): two patterns sliding at different speeds made the cells reshape all the time
		float2 ap = altoP + wind * TESR_HZDHigh2.z;
		float a1 = tex2Dlod(TESR_HZDAlto, float4(ap / altoTile, 0.0, altoLod)).r;
		float a2 = tex2Dlod(TESR_HZDAlto, float4(float2(ap.x * turn.x - ap.y * turn.y, ap.x * turn.y + ap.y * turn.x) / (altoTile * 2.3) + 0.37, 0.0, altoLod)).r;
		// far away the cells merge toward the texture's mean (its 1 x 1 mip)
		float mean = tex2Dlod(TESR_HZDAlto, float4(0.5, 0.5, 0.0, 10.0)).r;
		float altoDensity = lerp(a1 * 0.75 + a2 * 0.35, mean * 1.1, 0.6 * altoFar);
		// patches with clear sky between them (a slow noise decides where), about AltoCoverage of the sky. It moves with the cells, so
		// they keep their shape
		float field = tex3Dlod(TESR_HZDShape, float4((altoP + wind * TESR_HZDHigh2.z) / max(TESR_HZDVary.w, 1000.0), 0.71, 2.0)).a;
		float cover = saturate(TESR_HZDMore.y);
		float thr = lerp(0.78, 0.22, cover);
		float patch = smoothstep(thr - 0.2, thr + 0.2, field) * saturate(cover * 20.0);
		// packed in the middle of a patch, smaller and sparser toward its edge, nothing outside
		float edge = 1.0 - patch * 0.9;
		float cell = smoothstep(edge, edge + 0.25, altoDensity);
		float altoX = saturate(altoDensity * 3.0 * TESR_HZDHigh.x) * cell;
		float altoAlpha = altoX * altoX * (3.0 - 2.0 * altoX) * up;      // soft edges: no hard rim on thin cells
		float altoBeer = exp(-altoDensity * 2.0);
		// a tap about half a cell toward the sun: less cloud there than here is the sunny side of a cell, more is the grey side
		float2 toSun = light.xy / max(length(light.xy), 0.1);
		float aSun = tex2Dlod(TESR_HZDAlto, float4(ap / altoTile + toSun * 0.008, 0.0, altoLod)).r;
		float lit = saturate(0.6 + (a1 - aSun) * 2.0);
		float3 altoLight = sun * phase * lerp(0.2, 1.0, lit) * (0.6 + 0.4 * altoBeer) + ambientTop * lerp(0.55, 1.0, altoBeer) * lerp(0.75, 1.05, lit);
		scattered += transmittance * altoLight * altoAlpha;
		transmittance *= 1.0 - altoAlpha;
		// cirrus: the texture is stretched along the wind (CirrusStretch times as long as wide), thin, lit mostly by forward scattering: bright
		// near the sun, faint away from it, with the sky's colour in it at dusk
		float cirrusT = ShellDistance(max(dir.z, 0.03), max(TESR_HZDHigh.w - camera.z, 500.0));
		float2 cirrusP = camera.xy + dir.xy * cirrusT + wind * TESR_HZDHigh2.w;
		float cirrusTile = max(TESR_HZDHigh2.y, 1.0);
		float cirrusLod = max(1.0 + saturate(cirrusT / 200000.0) * 3.0, FootprintLod(cirrusT, pixelAngle, dir.z, cirrusTile));         // soft: never the sharpest mip
		float2 along = normalize(TESR_HZDDir.xy + 1e-4), across = float2(-along.y, along.x);
		// smooth veils: no curl warp and no fine line detail. Two reads at high mips (soft, no thin parallel lines) at different sizes and
		// angles blend into a low-contrast sheet; the gentle streaking along the wind comes from the stretch alone
		float2 cuv = float2(dot(cirrusP, along) / (cirrusTile * max(TESR_HZDExtra.w, 1.0)), dot(cirrusP, across) / cirrusTile);
		float c1 = tex2Dlod(TESR_HZDCirrus, float4(cuv, 0.0, cirrusLod + 1.0)).r;
		float2 cuv2 = float2(cuv.x * 0.43 - cuv.y * 0.9, cuv.x * 0.9 + cuv.y * 0.43) * 0.61 + float2(0.37, 0.19);
		float c2 = tex2Dlod(TESR_HZDCirrus, float4(cuv2, 0.0, cirrusLod + 1.5)).r;
		float cirrusD = lerp(0.5, c1 * 0.6 + c2 * 0.5, 0.8);
		// patchy, and gone toward the horizon (the flat plane would fan the lines into a vanishing point)
		float cfield = tex3Dlod(TESR_HZDShape, float4((cirrusP + wind * TESR_HZDHigh2.w * 0.4) / 60000.0, 0.43, 2.0)).a;
		float cthr = lerp(0.8, 0.25, saturate(TESR_HZDMore.z));
		float cmask = smoothstep(cthr - 0.15, cthr + 0.15, cfield);
		float cirrusFade = smoothstep(0.15, 0.6, dir.z);
		float sunFade = 1.0 - 0.8 * smoothstep(0.906, 0.99, cosView);      // within about 25 degrees of the sun the cirrus fades (the glare is the sun's)
		float cx = saturate(cirrusD * 0.9 * TESR_HZDHigh.y) * cmask * cirrusFade * sunFade;
		float cirrusAlpha = cx * cx * (3.0 - 2.0 * cx) * up;
		// forward scatter tamed: a wide lobe, capped, so the sky near the sun does not turn to a starburst
		float3 cirrusLight = sun * (min(HG(cosView, 0.4), 1.2) * 0.25 + 0.03) + lerp(ambientTop, skyLow * ShadeTint * TESR_HZDColour.y, 0.5) * 1.3;
		scattered += transmittance * cirrusLight * cirrusAlpha;
		transmittance *= 1.0 - cirrusAlpha;
	}
	return float4(scattered, transmittance);
}

// Lightning glow (as VolumetricClouds): the clouds lit from inside by a strike or the engine's flash, added at full resolution every frame
// (the march is one pixel in 16 with a history: too slow for a flash). The cloud layer's point along the ray, its distance to the glow's
// spot, scaled by how much cloud is there.
float3 CloudGlow(float3 dir, float cover) {
	float3 camera = TESR_CameraPosition.xyz * MetresPerUnit;
	float reach = ShellDistance(max(dir.z, 0.02), max(LayerBase + 0.35 * Thickness - camera.z, 50.0));
	float3 d = camera + dir * reach - TESR_CloudsGlow.xyz;
	float radius = max(TESR_CloudsGlow.w, 100.0);
	float3 glow = TESR_CloudsGlowColor.rgb * (exp(-dot(d, d) / (radius * radius)) + TESR_CloudsGlowColor.a) * cover;
	return glow / (1.0 + glow / max(TESR_HZDMore.x, 0.02));
}

float4 CompositePS(VSOUT IN) : COLOR0 {
	float2 uv = IN.UVCoord;
	float4 color = tex2Dlod(TESR_RenderedBuffer, float4(uv, 0, 0));
	float depth = readDepthLod(uv);
	[branch] if (depth < farZ * 0.9961) return color;   // not sky (the same test as VolumetricClouds)
	float4 clouds = CatmullRom(uv);
	float3 dir = normalize(toWorld(uv));
	float4 high = HighLayers(dir, 2.0 / TESR_ProjectionTransform[1][1] * TESR_ReciprocalResolution.y);   // behind the low clouds
	float3 lin = linearize(max(color.rgb, 0.0)) * clouds.a * high.a + (clouds.rgb + clouds.a * high.rgb) * TESR_HZDState.w;
	lin += CloudGlow(dir, saturate(1.0 - clouds.a));
	return float4(delinearize(max(lin, 0.0)), color.a);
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
		PixelShader = compile ps_3_0 MarchPS();
		Texture[11] = <NoTexture>;
	}
}

// ---- 3: ShadowMap (into VolumetricClouds' TESR_CloudShadow, once a frame; SunShadows reads it) ----
// r = the sunlight the clouds let through to the ground at each texel of a square map centred on the camera (snapped to whole texels so the
// shadows do not crawl), along the light's slant through the layer: six samples of the same density the clouds are drawn with (shape only).
float4 ShadowMapPS(VSOUT IN, float2 vpos : VPOS) : COLOR0 {
	float range = max(TESR_CloudsShadow.y, 1000.0), size = max(TESR_CloudsShadow.z, 256.0);
	float texel = range / size;
	float2 centre = floor(TESR_CameraPosition.xy * MetresPerUnit / texel) * texel;
	float2 at = centre + ((vpos + 0.5) / size - 0.5) * range;
	float3 light = normalize(TESR_SunDirection.xyz);
	light.z = max(light.z, 0.25);
	light = normalize(light);
	float stepLength = Thickness / light.z / 6.0;
	float absorb = TESR_HZDLight.x * (1.0 + TESR_HZDLight.y * TESR_HZDDir.w);
	float optical = 0.0;
	[loop] for (int i = 0; i < 6; i++) {
		float3 p = float3(at, LayerBase) + light * ((i + 0.5) * stepLength);
		float4 weather = WeatherAt(p.xy, 0.0);
		optical += SampleDensity(float3(p.xy + TESR_HZDWind.xy, p.z), (p.z - LayerBase) / Thickness, weather, 1.0, 0.0) * TESR_HZDColour.w * stepLength;
	}
	return float4(exp(-absorb * optical), 0.0, 0.0, 1.0);
}

technique Temporal {
	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 TemporalPS();
	}
}

technique ShadowMap {
	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 ShadowMapPS();
	}
}

// ---- 4: Reflection ---- (as VolumetricClouds' technique 6: a far-plane quad into the game's water reflection target, blended ONE, SRCALPHA.)
VSOUT ReflectionVS(VSIN IN) {
	VSOUT OUT = (VSOUT)0.0f;
	OUT.vertPos = float4(IN.vertPos.xy, TESR_HZDReflectData.w, 1.0);
	OUT.UVCoord = IN.UVCoord;
	return OUT;
}

// ---- 5: SkyMap (the water reflection's clouds, a small upper-sky map worked out a few texels a frame) ----
// u = azimuth round the compass (WRAP), v = sqrt of the elevation share from dir.z = -0.05 to 1 (CLAMP): denser near the horizon, where
// the reflection mostly looks. SkyMapDir and SkyMapUV are a pair: what SkyMapPS writes is what ReflectionPS reads.
float3 SkyMapDir(float2 uv) {
	float e = uv.y * uv.y;
	float z = e * 1.05 - 0.05;
	float a = (uv.x - 0.5) * 6.28318531;
	float r = sqrt(max(1.0 - z * z, 0.0));
	return float3(cos(a) * r, sin(a) * r, z);
}
float2 SkyMapUV(float3 dir) {
	float e = saturate((dir.z + 0.05) / 1.05);
	return float2(atan2(dir.y, dir.x) * 0.15915494 + 0.5, sqrt(e));
}
float4 SkyMapPS(VSOUT IN, float2 vpos : VPOS) : COLOR0 {
	// one texel in 16 a frame (the main march's 4 x 4 order), or all of them after a reset
	float2 block = vpos - 4.0 * floor(vpos * 0.25);
	[branch] if (TESR_HZDSkyData.w < 0.5 && any(abs(block - TESR_HZDBlocks.zw) > 0.5)) { clip(-1.0); return 0.0; }
	float2 uv = (vpos + 0.5) / TESR_HZDSkyData.yz;
	float3 dir = SkyMapDir(uv);
	float jitter = frac(tex2Dlod(TESR_BlueNoiseSampler, float4(vpos / 256.0, 0, 0)).r + TESR_HZDMarch.z * 0.61803398875);
	float4 clouds = MarchRay(dir, jitter);
	[branch] if (TESR_HZDMid.x > 0.0 && clouds.a > 0.01) {
		float4 mid = MarchMid(dir, jitter);
		clouds = float4(clouds.rgb + clouds.a * mid.rgb, clouds.a * mid.a);
	}
	return clouds;
}

float4 ReflectionPS(VSOUT IN, float2 vpos : VPOS) : COLOR0 {
	float2 ndc = float2((vpos.x + 0.5) / TESR_HZDReflectData.y * 2.0 - 1.0, 1.0 - (vpos.y + 0.5) / TESR_HZDReflectData.z * 2.0);
	float4 far = mul(float4(ndc, 0.5, 1.0), TESR_HZDReflectInvVP);
	float3 dir = normalize(far.xyz / far.w);
	float4 clouds = float4(0.0, 0.0, 0.0, 1.0);
	float4 clip = mul(float4(dir, 0.0), TESR_HZDReflectVP);
	float2 at = clip.xy / max(clip.w, 1e-4) * float2(0.5, -0.5) + 0.5;
	float2 edge = min(at, 1.0 - at);
	float seen = clip.w > 0.0 ? saturate(min(edge.x, edge.y) * 20.0) : 0.0;
	[branch] if (seen > 0.0) clouds = tex2Dlod(TESR_HZDHistory, float4(saturate(at), 0, 0));
	[branch] if (seen < 1.0) {
		float jitter = frac(tex2Dlod(TESR_BlueNoiseSampler, float4(vpos / 256.0, 0, 0)).r + TESR_HZDMarch.z * 0.61803398875);
		clouds = lerp(MarchRay(dir, jitter), clouds, seen);
	}
	float4 high = HighLayers(dir, 2.0 / TESR_ProjectionTransform[1][1] / max(TESR_HZDReflectData.z, 1.0));
	clouds = float4(clouds.rgb + clouds.a * high.rgb, clouds.a * high.a);
	float strength = saturate(TESR_HZDReflectData.x);
	float transmittance = lerp(1.0, saturate(clouds.a), strength);
	float coverage = 1.0 - pow(transmittance, 0.4545);
	float3 own = clouds.rgb * strength * TESR_HZDState.w / max(1.0 - transmittance, 1e-3);
	return float4(delinearize(max(own, 0.0)) * coverage, 1.0 - coverage);
}

technique Reflection {
	pass {
		VertexShader = compile vs_3_0 ReflectionVS();
		PixelShader = compile ps_3_0 ReflectionPS();
	}
}

// the sky map: blended over what it holds so the march's jitter averages out (BlendFactor 0.5), or written whole after a reset
technique SkyMap {
	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 SkyMapPS();
		AlphaBlendEnable = TRUE;
		SrcBlend = BLENDFACTOR;
		DestBlend = INVBLENDFACTOR;
		BlendOp = ADD;
		BlendFactor = 0x80808080;
		ColorWriteEnable = RED | GREEN | BLUE | ALPHA;
		Texture[13] = <NoTexture>;
	}
}

technique SkyMapReset {
	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 SkyMapPS();
		AlphaBlendEnable = FALSE;
		ColorWriteEnable = RED | GREEN | BLUE | ALPHA;
		Texture[13] = <NoTexture>;
	}
}

// 7: the same quad read from the sky map (SkyMapUV): one tap plus the high layers. (A second technique: one shader with both bodies runs out of registers.)
float4 ReflectionMapPS(VSOUT IN, float2 vpos : VPOS) : COLOR0 {
	float2 ndc = float2((vpos.x + 0.5) / TESR_HZDReflectData.y * 2.0 - 1.0, 1.0 - (vpos.y + 0.5) / TESR_HZDReflectData.z * 2.0);
	float4 far = mul(float4(ndc, 0.5, 1.0), TESR_HZDReflectInvVP);
	float3 dir = normalize(far.xyz / far.w);
	float4 clouds = tex2Dlod(TESR_HZDSkyMap, float4(SkyMapUV(dir), 0, 0));
	float4 high = HighLayers(dir, 2.0 / TESR_ProjectionTransform[1][1] / max(TESR_HZDReflectData.z, 1.0));
	clouds = float4(clouds.rgb + clouds.a * high.rgb, clouds.a * high.a);
	float strength = saturate(TESR_HZDReflectData.x);
	float transmittance = lerp(1.0, saturate(clouds.a), strength);
	float coverage = 1.0 - pow(transmittance, 0.4545);
	float3 own = clouds.rgb * strength * TESR_HZDState.w / max(1.0 - transmittance, 1e-3);
	return float4(delinearize(max(own, 0.0)) * coverage, 1.0 - coverage);
}

technique ReflectionMap {
	pass {
		VertexShader = compile vs_3_0 ReflectionVS();
		PixelShader = compile ps_3_0 ReflectionMapPS();
	}
}
