// Fantasy night sky (NVGX): replaces the night gradient and the stock stars on sky pixels with nebulae, a galaxy band,
// dense coloured stars, shooting stars and two moons. Original procedural art. Drawn before the aurora and the
// volumetric clouds, so both stay in front.
// The soft parts (nebulae, galaxy) are baked into an equirect texture in the turning sky's frame: technique 0 draws it,
// a tile at a time (FantasySky.cpp sets the scissor). Technique 1 looks it up, adds stars and moons and blends over the
// picture; technique 2 fills the water's sky dome from the same bake.

float4 TESR_FantasyData;     // x: night 0..1, y: time (s), z: nebula amount, w: star density
float4 TESR_FantasyShape;    // x: galaxy, y: horizon blend, z: angle of one pixel (rad), w: 1 = keep the stock moon
float4 TESR_FantasyLook;     // x: brightness, y: shooting stars, zw: half-size texel
float4 TESR_FantasyRot0;     // the turning sky: rows of a rotation matrix
float4 TESR_FantasyRot1;
float4 TESR_FantasyRot2;
float4 TESR_FantasyColorA;   // nebula colour 1 (linear)
float4 TESR_FantasyColorB;   // nebula colour 2 (linear)
float4 TESR_FantasyMasser;   // xyz: direction, w: angular radius (0 = off)
float4 TESR_FantasySecunda;
float4 TESR_FantasyMoonLight; // xyz: light on the moons in their own frame (x right, y up, z towards the viewer)
float4 TESR_FantasyStockMoon;  // the game's moon: xyz direction, w disc radius (rad, 0 = none)
float4 TESR_FantasyStockMoonB; // its second moon, if any
float4 TESR_FantasyBakeData;  // x: cross-fade to the next bake 0..1, y: bake width in texels

float4 TESR_FantasyNextRot0;   // the same for the bake being faded in (styles keep their sky in different frames)
float4 TESR_FantasyNextRot1;
float4 TESR_FantasyNextRot2;
float4 TESR_FantasyStarMix;    // styles 6+: x crowding base, y crowding per gas brightness, z share of them showing, w star brightness
float4 TESR_FantasyLocal;      // x: share of style 6 showing (horizon dimming, airglow), y: zodiacal light, z: city glow, w: drift now
float4 TESR_FantasySun;        // xyz: the sun in the local frame
float4 TESR_FantasyEcliptic;   // xyz: the ecliptic pole in the local frame

float4 TESR_FantasyStyleA;     // style: x cover (more/less gas), y gas gain, z filament gain, w warp (swirl)
float4 TESR_FantasyStyleB;     // x: dark dust, y: galaxy gain, z: galaxy band tightness, w: animation angle (rad, wraps at 20 pi)
float4 TESR_FantasySkyLow;     // rgb: the deep sky near the horizon (linear)
float4 TESR_FantasySkyHigh;    // rgb: and overhead

sampler2D TESR_RenderedBuffer : register(s0) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_DepthBuffer : register(s1) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_SkyNoise : register(s2) = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; };
sampler2D TESR_FantasyBake : register(s3) = sampler_state { ADDRESSU = WRAP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_FantasyBakeNext : register(s4) = sampler_state { ADDRESSU = WRAP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };

sampler2D TESR_FantasyPhoto : register(s5) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };

#include "Includes/Depth.hlsl"
#include "Includes/Helpers.hlsl"
#include "Includes/SkyNoise.hlsl"

struct VSOUT { float4 vertPos : POSITION; float2 UVCoord : TEXCOORD0; };
struct VSIN { float4 vertPos : POSITION0; float2 UVCoord : TEXCOORD0; };
VSOUT FrameVS(VSIN IN) { VSOUT OUT = (VSOUT)0.0f; OUT.vertPos = IN.vertPos; OUT.UVCoord = IN.UVCoord; return OUT; }

static const float3 GALAXY_POLE = float3(0.5390f, -0.4400f, 0.7183f);	// the band is the great circle around this

float3 Turn(float3 d) { return float3(dot(d, TESR_FantasyRot0.xyz), dot(d, TESR_FantasyRot1.xyz), dot(d, TESR_FantasyRot2.xyz)); }

float Fbm(float3 p, int octaves) {
	float v = 0.0f, a = 0.5f, norm = 0.0f;
	[unroll]
	for (int i = 0; i < octaves; i++) {
		v += a * SkyNoise3(p);
		norm += a;
		p = p * 2.07f + 11.3f;
		a *= 0.55f;
	}
	return v / norm;
}

#define DEG 0.01745329f
#define PHOTO_SPIKE 0.0022f		// a star spike is at least a bake texel wide
#define PhotoData TESR_FantasyPhoto
#include "Includes/NightSkyPhoto.hlsl"
#include "Includes/NightSkyStyles.hlsl"

float2 BakeUV(float2 vpos) { return (vpos + 0.5f) / float2(TESR_FantasyBakeData.y, TESR_FantasyBakeData.y * 0.5f); }
float3 BakeDir(float2 vpos) {
	const float2 uv = BakeUV(vpos);
	const float az = (uv.x - 0.5f) * 6.2831853f, polar = uv.y * 3.14159265f;
	return float3(float2(cos(az), sin(az)) * sin(polar), cos(polar));
}

// styles 6-11: rgb = the soft sky, a = what gets through its dust (dims the stars)
float4 StylePS(float2 vpos : VPOS, uniform int style) : COLOR0 {
	const float3 d = BakeDir(vpos);
	Sky s;
	if (style == 6) s = MilkyWay(d);
	else if (style == 7) s = PillarSky(d);
	else if (style == 8) s = CliffSky(d);
	else if (style == 9) s = EmissionSky(d);
	else if (style == 10) s = GalaxySky(d);
	else s = HeartSky(d);
	return float4(s.rgb, saturate(dot(s.trans, float3(0.3f, 0.5f, 0.2f))));
}

// the gas and galaxy along d (the turning sky's frame), as baked: the gas amounts and colours are in, the deep sky
// colour, brightness and animation are not
float3 SoftGas(float3 d) {
	const float off = dot(d, GALAXY_POLE);
	const float band = exp(-off * off * 14.0f);
	float3 sky = 0.0f;

	// the swirl field and the gas sit at fixed offsets in the noise (the bake's moment); SampleGas keeps it moving
	const float t = 0.0f;
	const float3 swirl = float3(sin(t), cos(t), sin(t * 0.7f)) * 0.35f;
	const float3 stream = float3(cos(t * 1.4f), sin(t * 0.9f), cos(t * 1.1f)) * 0.22f;
	const float3 q = d * 2.2f + swirl;
	const float3 warp = float3(Fbm(q + 3.1f, 3), Fbm(q + 19.7f, 3), Fbm(q + 41.2f, 3)) - 0.5f;
	const float3 p = d + warp * TESR_FantasyStyleA.w;

	// two interleaved gas clouds with bright filaments, cut by dark dust
	const float ca = Fbm(p * 2.6f + 5.0f + stream, 5);
	const float cb = Fbm(p * 3.1f + 57.0f - stream, 5);
	const float where_ = smoothstep(0.34f, 0.72f, Fbm(d * 1.35f + 23.0f, 3) + band * 0.18f + TESR_FantasyStyleA.x);
	const float gasA = pows(smoothstep(0.42f, 0.82f, ca), 1.6f) * where_;
	const float gasB = pows(smoothstep(0.45f, 0.85f, cb), 1.8f) * saturate(where_ + band * 0.4f);
	float fil = 1.0f - abs(Fbm(p * 5.5f + 91.0f + stream * 1.8f, 4) * 2.0f - 1.0f);
	fil = pows(fil, 9.0f) * TESR_FantasyStyleA.z;
	const float dust = smoothstep(0.48f, 0.70f, Fbm(p * 4.3f + 131.0f + stream * 0.6f, 5));

	// the two colours trade strength from one part of the sky to another
	const float breathe = 0.25f * sin(t * 3.0f + d.x * 2.7f + d.y * 1.9f);
	float3 neb = TESR_FantasyColorA.rgb * (gasA * 0.16f + gasA * fil * 0.55f) * (1.0f + breathe)
		+ TESR_FantasyColorB.rgb * (gasB * 0.14f + gasB * fil * 0.35f) * (1.0f - breathe);
	neb += (TESR_FantasyColorA.rgb + TESR_FantasyColorB.rgb) * pows(gasA * gasB, 1.2f) * 0.4f;	// hot knots where they meet
	neb *= 1.0f - dust * TESR_FantasyStyleB.x;
	sky += neb * 1.25f * TESR_FantasyData.z * TESR_FantasyStyleA.y;

	// galaxy: a broad glow with a ragged dark lane down the middle
	const float clumps = Fbm(d * 9.0f + warp * 3.0f + stream, 5);
	const float lane = exp(-sqr((off + (Fbm(d * 4.0f + 7.0f, 4) - 0.5f) * 0.35f) * 13.0f)) * smoothstep(0.35f, 0.65f, Fbm(d * 11.0f + 3.0f, 4));
	const float3 galaxyColor = lerp(float3(0.30f, 0.38f, 0.62f), float3(0.85f, 0.68f, 0.55f), exp(-off * off * 60.0f));
	const float tight = TESR_FantasyStyleB.z;
	sky += galaxyColor * (exp(-off * off * 28.0f * tight) * smoothstep(0.25f, 0.8f, clumps) * 0.11f + exp(-off * off * 14.0f * tight) * 0.012f)
		* (1.0f - 0.85f * lane) * TESR_FantasyShape.x * TESR_FantasyStyleB.y;

	return sky;
}

float4 BakePS(float2 vpos : VPOS) : COLOR0 {
	return float4(SoftGas(BakeDir(vpos)), 1.0f);
}

// the baked gas along d. A slow drifting offset of the lookup (one noise octave) keeps the shapes folding and streaming.
float4 SampleBake(sampler2D bake, float3 d, float lod) {
	return tex2Dlod(bake, float4(atan2(d.y, d.x) * 0.15915494f + 0.5f, acos(clamp(d.z, -1.0f, 1.0f)) * 0.31830989f, 0.0f, lod));
}

// dir: local; a: what gets through the dust
float4 SampleGas(float3 dir, float lod) {
	const float t = TESR_FantasyStyleB.w;
	const float3 q = Turn(dir) * 3.5f + float3(sin(t), cos(t), sin(t * 0.7f)) * 1.5f;
	const float3 drift = (float3(SkyNoise3(q), SkyNoise3(q + 17.3f), SkyNoise3(q + 39.1f)) - 0.5f) * TESR_FantasyLocal.w;
	float4 gas = SampleBake(TESR_FantasyBake, normalize(Turn(dir) + drift), lod);
	[branch] if (TESR_FantasyBakeData.x > 0.0f) {
		const float3 n = float3(dot(dir, TESR_FantasyNextRot0.xyz), dot(dir, TESR_FantasyNextRot1.xyz), dot(dir, TESR_FantasyNextRot2.xyz));
		gas = lerp(gas, SampleBake(TESR_FantasyBakeNext, normalize(n + drift), lod), TESR_FantasyBakeData.x);
	}
	return gas;
}

// airglow, zodiacal light and city glow (style 6): fixed to the ground, never baked
float3 LocalLayers(float3 d) {
	const float el = max(d.z, 0.0f);
	const float vr = 1.0f / sqrt(max(1.0f - sqr(0.985f * sqrt(1.0f - el * el)), 0.03f));		// path through a thin high layer
	const float band = Fbm(float3(d.x * 2.0f, d.y * 2.0f, d.z * 9.0f) + 5.0f, 4);
	const float ext = smoothstep(0.0f, 0.14f, d.z);
	float3 col = float3(0.10f, 0.42f, 0.16f) * (vr - 0.8f) * ext * (0.3f + 1.4f * smoothstep(0.35f, 0.7f, band)) * 0.0014f;
	col += float3(0.45f, 0.07f, 0.05f) * smoothstep(0.1f, 0.5f, d.z) * (0.3f + smoothstep(0.4f, 0.75f, band)) * 0.0012f;
	// zodiacal light: along the ecliptic, brighter close to the sun
	const float elong = acos(clamp(dot(d, TESR_FantasySun.xyz), -1.0f, 1.0f)) / DEG;
	const float lat = asin(clamp(dot(d, TESR_FantasyEcliptic.xyz), -1.0f, 1.0f)) / DEG;
	col += float3(0.95f, 0.90f, 0.78f) * exp(-abs(lat) / (5.0f + elong * 0.13f)) * exp(-(elong - 30.0f) / 28.0f) * 0.016f * ext * TESR_FantasyLocal.y;
	// Las Vegas: a low warm dome in the north-east
	const float az = acos(clamp(dot(normalize(float3(d.xy, 1e-4f)), float3(0.7071f, 0.7071f, 0.0f)), -1.0f, 1.0f)) / DEG;
	col += float3(1.0f, 0.55f, 0.22f) * exp(-el / 0.11f) * exp(-sqr(az / 42.0f)) * 0.035f * TESR_FantasyLocal.z;
	return col;
}

// the soft sky (deep colour, nebulae, galaxy) along dir; gas = SampleGas(dir)
float3 SoftSky(float3 dir, float3 gas) {
	float3 sky = lerp(TESR_FantasySkyLow.rgb, TESR_FantasySkyHigh.rgb, saturate(dir.z * 1.6f)) + gas;
	[branch] if (TESR_FantasyLocal.x > 0.0f) {
		const float air = smoothstep(-0.01f, 0.16f, dir.z);		// the air dims the low sky
		sky *= lerp(1.0f, lerp(float3(0.45f, 0.40f, 0.36f), 1.0f, air), TESR_FantasyLocal.x);
		sky += LocalLayers(dir) * TESR_FantasyLocal.x;
	}
	return sky * TESR_FantasyLook.x;
}

// one layer of stars on the faces of a cube around the player
float3 Stars(float3 d, float cells, float share, float size, float gain, float twinkle) {
	const float3 a = abs(d);
	float2 f;
	float face;
	if (a.x >= a.y && a.x >= a.z) { f = d.yz / a.x; face = d.x > 0.0f ? 0.0f : 1.0f; }
	else if (a.y >= a.z) { f = d.xz / a.y; face = d.y > 0.0f ? 2.0f : 3.0f; }
	else { f = d.xy / a.z; face = d.z > 0.0f ? 4.0f : 5.0f; }
	const float2 g = (atan(f) * 1.2732395f * 0.5f + 0.5f) * cells;
	const float2 cell = floor(g);
	const float2 id = cell + float2(face * 157.0f, face * 311.0f) + cells;
	const float pick = SkyHash(id);
	if (pick > share) return 0.0f;
	const float2 at = 0.2f + 0.6f * float2(SkyHash(id + 17.1f), SkyHash(id + 43.7f));
	const float cellAngle = 1.5707963f / cells;
	const float radius = max(size, TESR_FantasyShape.z * 0.75f) / cellAngle;	// never thinner than a pixel
	const float r = length(g - cell - at) / radius;
	const float m = SkyHash(id + 71.3f);
	const float k = SkyHash(id + 113.9f);
	float3 tint = k < 0.5f ? lerp(float3(0.55f, 0.70f, 1.0f), float3(1.0f, 1.0f, 1.0f), k * 2.0f)
		: lerp(float3(1.0f, 1.0f, 1.0f), float3(1.0f, 0.68f, 0.42f), (k - 0.5f) * 2.0f);
	const float blink = 1.0f - twinkle * 0.45f * (0.5f + 0.5f * sin(TESR_FantasyData.y * (2.0f + 5.0f * k) + m * 61.0f));
	const float core = exp(-r * r * 1.6f);
	return tint * (core * (0.12f + m * m * m * m) * gain * blink * min(size / (radius * cellAngle) + 0.35f, 1.0f));
}

float3 ShootingStar(float3 dir, float slot, float offset) {
	const float t = TESR_FantasyData.y / slot + offset;
	const float n = floor(t);
	const float life = frac(t) * slot;		// seconds into this slot
	if (life > 1.1f) return 0.0f;
	const float az = SkyHash(float2(n, offset * 7.0f)) * 6.2831853f;
	const float el = 0.35f + 0.6f * SkyHash(float2(n + 5.0f, offset));
	const float3 start = float3(cos(az) * cos(el), sin(az) * cos(el), sin(el));
	const float heading = SkyHash(float2(n + 11.0f, offset)) * 6.2831853f;
	const float3 e1 = normalize(cross(start, float3(0.0f, 0.0f, 1.0f)));
	const float3 e2 = cross(e1, start);
	const float3 vel = e1 * cos(heading) + e2 * sin(heading);
	const float head = life * 0.42f;
	const float along = dot(dir - start, vel);
	const float3 across = dir - start - vel * along;
	if (dot(dir, start) < 0.5f) return 0.0f;
	const float behind = head - along;
	if (behind < 0.0f || along < 0.0f || behind > 0.14f) return 0.0f;
	const float w = max(0.0009f, TESR_FantasyShape.z);
	const float line_ = exp(-dot(across, across) / (w * w));
	return float3(0.8f, 0.9f, 1.0f) * line_ * exp(-behind * 28.0f) * sin(saturate(life / 1.1f) * 3.14159f) * 1.6f;
}

// a moon: rgb light, a = how much of the sky behind it is covered
float4 Moon(float3 dir, float4 moon, float3 base, float3 mare, float seed) {
	if (moon.w <= 0.0f || dot(dir, moon.xyz) < 0.9f) return 0.0f;
	const float3 right = normalize(cross(moon.xyz, float3(0.0f, 0.0f, 1.0f)));
	const float3 up = cross(right, moon.xyz);
	const float2 p = float2(dot(dir, right), dot(dir, up)) / moon.w;
	const float r = length(p);
	const float3 halo = base * exp(-max(r - 1.0f, 0.0f) * 3.2f) * 0.035f;
	const float edge = saturate((1.0f - r) * moon.w / max(TESR_FantasyShape.z, 1e-5f) + 0.5f);
	if (edge <= 0.0f) return float4(halo, 0.0f);
	const float3 n = float3(p, sqrt(saturate(1.0f - r * r)));
	const float seas = smoothstep(0.40f, 0.68f, Fbm(n * 1.9f + seed, 4));
	const float rough = Fbm(n * 7.0f + seed * 3.0f, 5);
	const float fine = Fbm(n * 26.0f + seed * 5.0f, 3);
	float3 albedo = lerp(base, mare, seas) * (0.55f + 0.6f * rough + 0.35f * fine);
	const float rim = 1.0f - abs(SkyNoise3(n * 9.0f + seed * 7.0f) * 2.0f - 1.0f);
	albedo *= 1.0f + 0.5f * pows(rim, 12.0f) - 0.2f * pows(rim, 5.0f);	// crater rims
	const float lit = smoothstep(-0.08f, 0.55f, dot(n, normalize(TESR_FantasyMoonLight.xyz))) * (0.55f + 0.45f * n.z);
	const float3 surface = albedo * (lit * 0.75f + 0.012f);
	return float4(lerp(halo, surface, edge), edge * 0.97f);
}

// 1 inside the disc of one of the game's moons (a one-pixel soft edge)
float StockDisc(float3 dir, float4 moon) {
	if (moon.w <= 0.0f) return 0.0f;
	return saturate((moon.w - length(dir - moon.xyz)) / max(TESR_FantasyShape.z, 1e-5f) + 0.5f);
}

// the sky dome for the water's reflection: rgb = the new sky times its share, a = that share (the water keeps the rest of
// its own reflection). Only the moons and the soft sky: single stars are lost in the waves.
float4 DomePS(VSOUT IN) : COLOR0 {
	const float3 dir = SkyDomeDir(IN.UVCoord);
	float3 sky = SoftSky(dir, SampleGas(dir, 1.0f).rgb);	// the dome's texels are coarser than the bake's
	const float4 m1 = Moon(dir, TESR_FantasyMasser, float3(0.42f, 0.20f, 0.13f), float3(0.13f, 0.055f, 0.05f), 4.0f);
	sky = sky * (1.0f - m1.a) + m1.rgb;
	const float4 m2 = Moon(dir, TESR_FantasySecunda, float3(0.62f, 0.62f, 0.66f), float3(0.24f, 0.25f, 0.30f), 29.0f);
	sky = sky * (1.0f - m2.a) + m2.rgb;
	const float blend = TESR_FantasyData.x * smoothstep(-0.01f, max(TESR_FantasyShape.y, 1e-3f), dir.z);
	return float4(sky * blend, blend);
}

float4 CompositePS(VSOUT IN) : COLOR0 {
	float4 color = tex2D(TESR_RenderedBuffer, IN.UVCoord);
	[branch] if (tex2D(TESR_DepthBuffer, IN.UVCoord).x < 0.996f) return color;

	const float3 dir = normalize(toWorld(IN.UVCoord));
	const float3 d = Turn(dir);		// the stars turn with the bake that shows
	const float4 gas = SampleGas(dir, 0.0f);
	float3 sky = SoftSky(dir, gas.rgb);

	const float off = dot(d, GALAXY_POLE);
	const float fromBake = TESR_FantasyStarMix.z;
	const float crowd = lerp(exp(-off * off * 18.0f) * TESR_FantasyShape.x,
		TESR_FantasyStarMix.x + TESR_FantasyStarMix.y * dot(gas.rgb, float3(0.3f, 0.5f, 0.2f)), fromBake);
	const float density = TESR_FantasyData.w;
	const float air = saturate(1.0f - dir.z * 3.0f);	// stars twinkle more and dim near the horizon
	float3 stars = Stars(d, 520.0f, saturate((0.10f + 0.35f * crowd) * density), 0.0006f, 0.22f, 0.3f);
	stars += Stars(d, 210.0f, saturate((0.09f + 0.12f * crowd) * density), 0.0009f, 0.7f, 0.4f + air * 0.5f);
	stars += Stars(d, 64.0f, saturate(0.07f * density), 0.0016f, 1.8f, 0.5f + air * 0.5f);
	stars += Stars(d, 17.0f, saturate(0.05f * density), 0.0028f, 3.2f, 0.35f);
	stars *= saturate(dir.z * 6.0f) * lerp(1.0f, TESR_FantasyStarMix.w * gas.a, fromBake);
	stars += (ShootingStar(dir, 9.0f, 0.0f) + ShootingStar(dir, 23.0f, 0.37f)) * TESR_FantasyLook.y;
	sky += stars * TESR_FantasyLook.x;

	const float4 m1 = Moon(dir, TESR_FantasyMasser, float3(0.42f, 0.20f, 0.13f), float3(0.13f, 0.055f, 0.05f), 4.0f);
	sky = sky * (1.0f - m1.a) + m1.rgb;
	const float4 m2 = Moon(dir, TESR_FantasySecunda, float3(0.62f, 0.62f, 0.66f), float3(0.24f, 0.25f, 0.30f), 29.0f);
	sky = sky * (1.0f - m2.a) + m2.rgb;

	float3 lin = linearize(color.rgb);
	float blend = TESR_FantasyData.x * smoothstep(-0.01f, max(TESR_FantasyShape.y, 1e-3f), dir.z);

	// the stock moon: kept inside its own disc wherever it is brighter than the night sky. Its real brightness at night is
	// low (the maria about 0.2), so a plain brightness test cannot tell it apart. The median of five spots drops single
	// stars and keeps the edge where it is.
	float disc = 0.0f;
	[branch] if (TESR_FantasyShape.w > 0.5f) disc = max(StockDisc(dir, TESR_FantasyStockMoon), StockDisc(dir, TESR_FantasyStockMoonB));
	[branch] if (disc > 0.0f) {
		const float2 s = TESR_FantasyLook.zw * 2.0f;
		const float3 w = float3(0.2126f, 0.7152f, 0.0722f);
		const float e = dot(color.rgb, w);
		const float a = dot(tex2Dlod(TESR_RenderedBuffer, float4(IN.UVCoord + float2(s.x, 0.0f), 0.0f, 0.0f)).rgb, w);
		const float b = dot(tex2Dlod(TESR_RenderedBuffer, float4(IN.UVCoord - float2(s.x, 0.0f), 0.0f, 0.0f)).rgb, w);
		const float c = dot(tex2Dlod(TESR_RenderedBuffer, float4(IN.UVCoord + float2(0.0f, s.y), 0.0f, 0.0f)).rgb, w);
		const float g = dot(tex2Dlod(TESR_RenderedBuffer, float4(IN.UVCoord - float2(0.0f, s.y), 0.0f, 0.0f)).rgb, w);
		const float lo = max(min(a, b), min(c, g));
		const float hi = min(max(a, b), max(c, g));
		const float lum = max(min(e, lo), min(max(e, lo), hi));
		blend *= 1.0f - disc * smoothstep(0.03f, 0.10f, lum);
	}

	sky += (SkyHash(IN.UVCoord * 3517.0f) - 0.5f) * 0.0012f;	// no banding in the dark gradient
	color.rgb = delinearize(max(lerp(lin, sky, blend), 0.0f));
	return color;
}

technique {
	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 BakePS();
	}
}

technique {
	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 CompositePS();
	}
}

technique {
	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 DomePS();
	}
}


technique {
	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 StylePS(6);
	}
}

technique {
	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 StylePS(7);
	}
}

technique {
	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 StylePS(8);
	}
}

technique {
	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 StylePS(9);
	}
}

technique {
	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 StylePS(10);
	}
}

technique {
	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 StylePS(11);
	}
}