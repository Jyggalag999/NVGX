// WetWorld fullscreen shader for Oblivion/NewVegas Reloaded
//----------------------------------------------------------
//Todo:
//----------------------------------------------------------
// Fix viewmodel issue
// Look into adding code from refraction for better looking water(?)
// Reflection buffer(?)
// Make better ripple normal(?)
// Add ripples to other water sources(?)
// Add world spec multi(?)
//----------------------------------------------------------
// Boomstick was here

float4 TESR_SunDirection;
float4 TESR_ReciprocalResolution;
float4x4 TESR_WorldViewProjectionTransform;
float4x4 TESR_ShadowCameraToLightTransformOrtho;

float4 TESR_GameTime;
float4 TESR_SkyColor;
float4 TESR_HorizonColor;
float4 TESR_SunColor;
float4 TESR_SunAmbient;
float4 TESR_OrthoData; // max ortho radius
float4 TESR_WetWorldCoeffs; // w: ReflectionSteps; x: puddle roughness (GGX alpha), y: wet ground roughness, z: sky reflection strength
float4 TESR_WaterSettings; // for water height to avoid rendering puddles underwater
float4 TESR_WetWorldLook; // x: PuddleWater (0 = old puddle look, 1 = flat water), y: PuddleTint, z: wave scale (world units per tile), w: wave strength
float4 TESR_WetWorldWet; // x: WetLook (0 = wet look off: flat ground only, as before), y: WetDarkening, z: WetSaturation, w: WetSheen
float4 TESR_WetWorldTint; // rgb: puddle water tint colour
float4 TESR_WetWorldLevel; // puddle water level (game units): x: PuddleDepth, y: reach of the "lowest ground nearby" search, z: patch noise size, w: highest rim above that ground
float4 TESR_WetWorldSteps[16]; // footstep rings in puddles: xy world position, z feet height, w age (0 new - 1 gone)
float4 TESR_WetWorldStepData; // x: rings in use (0 = none), y: how far a ring spreads, z: normal strength, w: height the TAA jitter adds per unit of depth
float4 TESR_WetWorldRay; // x: screen-space reflection ray length (game units, from Quality / ReflectionDistance), y: half a mask texel in uv, z: Hi-Z march iterations
float4 TESR_WetWorldData; // x: current rain amount, y: max rain amount, z: puddle amount, w:puddle darkness/intensity
float4 TESR_SunPosition;
float4 TESR_SkyData;
float4 TESR_SkyLowColor;
float4 TESR_SunAmount;
float4 TESR_LightPosition[12];
float4 TESR_ShadowLightPosition[12];
float4 TESR_LightColor[24];
float4 TESR_WetWorldLights; // x: number of valid shadow-casting lights, y: number of valid plain lights (set by ShaderManager::GetNearbyLights)

sampler2D TESR_RenderedBuffer : register(s0) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_DepthBuffer : register(s1) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_SourceBuffer : register(s2) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_RippleSampler : register(s3) < string ResourceName = "Precipitations\ripples.dds"; > = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_OrthoMapBuffer : register(s4) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_NormalsBuffer : register(s5) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = NONE; MINFILTER = NONE; MIPFILTER = NONE; };
sampler2D TESR_PointShadowBuffer : register(s6) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_DepthBufferViewModel : register(s7) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_WetMaskBuffer : register(s8) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; }; // puddle mask in ortho UV space (s0 stays the blur source of the mask passes, so all samplers stay used and keep their register order)
sampler2D TESR_WaterNormalSampler : register(s9) < string ResourceName = "Water\watercalm_NRM.dds"; > = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; }; // the game's own calm water normal map (same path the water shaders use, so a water texture mod applies)
// blood stain map (BloodStains): r amount, g world tile, b age, a ground height
sampler2D TESR_BloodStainMap : register(s10) = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
float4 TESR_BloodParams; // x: strength (0 = none), y: 1 / map range, z: 1 while it rains
float4 TESR_BloodColor;  // rgb: blood colour
static const float BloodRes = 1024.0f; // must equal BloodStainsEffect::MapRes

// The shading shader (Wet) is at the ps_3_0 constant register limit: what follows is only read by the small passes before it.
float4 NVR_HiZSource;				// Hi-Z build: xy source size, zw this level's size
float4 NVR_HistoryU, NVR_HistoryV, NVR_HistoryW;	// dot with (view position, 1): last frame's uv times w, and w
float NVR_HistoryFar;
sampler2D NVR_HistoryDepth : register(s12) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D NVR_HiZPrevious : register(s14) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D NVR_SceneHistory : register(s15) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; };
static const int HiZTop = 5;		// last mip of the pyramid (WetWorldEffect::HiZLevels - 1)


//------------------------------------------------------
// Custimizable
//------------------------------------------------------
static const float SUNINFLUENCE = 1/TESR_SkyData.y;
static const float PI = 3.14159265;
static const float time1 = TESR_GameTime.z * 0.96f; // Ripple timing, make sure to offset each by atleast a few
static const float time2 = TESR_GameTime.z * 0.97f; // Ripple timing, original 1.0-1.4
static const float time3 = TESR_GameTime.z * 0.98f; // Ripple timing
static const float time4 = TESR_GameTime.z * 0.99f; // Ripple timing
static const float DrawD = TESR_OrthoData.x * 0.9; // Max draw distance for puddles 0-1000000
static const float rippleScale = 120.0f;
// static const float rippleScale = 80.0f;
static const float refractionScale = 25;
//------------------------------------------------------

struct VSOUT
{
	float4 vertPos : POSITION;
	float2 UVCoord : TEXCOORD0;
};

struct VSIN
{
	float4 vertPos : POSITION0;
	float2 UVCoord : TEXCOORD0;
};

VSOUT FrameVS(VSIN IN)
{
	VSOUT OUT = (VSOUT)0.0f;
	OUT.vertPos = IN.vertPos;
	OUT.UVCoord = IN.UVCoord;
	return OUT;
}

#include "Includes/Helpers.hlsl"
#include "Includes/Depth.hlsl"
#include "Includes/Blur.hlsl"
#include "Includes/Normals.hlsl"
#include "Includes/Sky.hlsl"
#include "Includes/PBR.hlsl"
#define WATER_PLANE_MAP_REGISTER s11
#include "Includes/WaterPlanes.hlsl"

// after WaterPlanes: effect samplers bind by declaration order, and these must be s12 and s13
// What a reflection ray hit looks like: a copy of the frame as it is now (no shadows or fog yet), or, with ReflectionLit,
// last frame's finished picture moved to where things are now (technique 3). WetWorldEffect picks the texture.
sampler2D TESR_ReflectionSource : register(s12) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; };
sampler2D TESR_HiZBuffer : register(s13) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = POINT; };

// Hi-Z march (after AMD FidelityFX SSSR's hierarchical raymarch, MIT, Copyright (c) 2021 Advanced Micro Devices, Inc.;
// rewritten for ps_3_0 and a linear min-depth pyramid). The ray runs in screen space, where 1/viewZ is linear. A cell
// whose nearest depth lies behind the ray is skipped whole and the next one tried a level coarser; otherwise the march
// steps a level finer, down to the full-res depth (level -1), where a surface within the thickness is a hit.
// Returns x: distance along the ray of the hit (-1: none), y: the distance just before it.
float2 TraceHiZ(float3 origin, float3 rayDir, float rayLen, int iterations, out float2 blockedUV)
{
	blockedUV = float2(-1, -1);
	if (rayDir.z < 0) rayLen = min(rayLen, (nearZ * 2 - origin.z) / rayDir.z); // stop before the near plane
	float3 end = origin + rayDir * rayLen;
	float2 p0 = projectPosition(origin).xy, delta = projectPosition(end).xy - p0;
	float k0 = 1.0 / origin.z, k1 = 1.0 / end.z;
	float2 fullRes = 1.0 / TESR_ReciprocalResolution.xy;
	float pixels = length(delta * fullRes);
	delta = abs(delta) < 1e-6 ? float2(1e-6, 1e-6) : delta;
	float2 toEdge = (step(0, delta) - p0) / delta; // where the ray leaves the screen
	float tMax = min(1.0, min(toEdge.x, toEdge.y));
	float nudge = 0.25 / max(pixels, 1.0);
	float t = 2.0 / max(pixels, 1.0); // past the ray's own pixel
	float tBefore = t;
	float tHit = -1;
	float level = 0;
	bool marching = rayLen > 1 && origin.z > nearZ * 2 && pixels >= 2;
	[loop] for (int i = 0; i < 96; i++) {
		[branch] if (marching && i < iterations) {
			if (t >= tMax) marching = false;
			else {
				float2 uv = p0 + delta * t;
				float2 dim = level < 0 ? fullRes : floor(fullRes / exp2(level + 1));
				float2 side = (floor(uv * dim) + step(0, delta)) / dim;
				float2 cross = (side - p0) / delta;
				float tExit = max(min(cross.x, cross.y), t) + nudge;
				float zIn = 1.0 / lerp(k0, k1, t), zOut = 1.0 / lerp(k0, k1, min(tExit, tMax));
				float nearest = level < 0 ? readDepthLod(uv) : tex2Dlod(TESR_HiZBuffer, float4(uv, 0, level)).r;
				[branch] if (max(zIn, zOut) <= nearest) { // in front of everything in the cell
					tBefore = t;
					t = tExit;
					level = min(level + 1, HiZTop);
				}
				else if (level >= 0) {
					if (zIn < nearest && k1 < k0) { // going away: up to where the ray reaches the nearest depth
						tBefore = t;
						t = clamp((1.0 / nearest - k0) / (k1 - k0), t, tExit);
					}
					level -= 1;
				}
				else {
					bool sky = nearest >= farZ * 0.9961;
					if (!sky && min(zIn, zOut) < nearest + max(8.0, nearest * 0.05)) { tHit = t; marching = false; }
					else {
						if (sky) marching = false; // behind sky only: nothing to hit
						if (blockedUV.x < 0) blockedUV = uv;
						tBefore = t;
						t = tExit;
						level = 0;
					}
				}
			}
		}
	}
	// screen parameter to distance along the ray (perspective correct)
	float exit = tHit + nudge * 4;
	return tHit < 0 ? float2(-1, 0) : rayLen * k1 * float2(exit / lerp(k0, k1, exit), tBefore / lerp(k0, k1, tBefore));
}

// Hi-Z build: the nearest depth under each texel. vPos is the texel being written, so no half-pixel offsets come into it.
// base 2 x 2, and a third row or column at the far edge of an odd size.
float4 HiZFirst(float2 vPos : VPOS) : COLOR0
{
	float2 base = floor(vPos) * 2;
	float2 last = NVR_HiZSource.xy - 1;
	float nearest = 1e9;
	[unroll] for (int y = 0; y < 3; y++) [unroll] for (int x = 0; x < 3; x++) {
		float2 at = min(base + float2(x, y), last);
		bool used = (x < 2 || base.x + 3 >= NVR_HiZSource.x) && (y < 2 || base.y + 3 >= NVR_HiZSource.y);
		if (used) nearest = min(nearest, readDepthLod((at + 0.5) / NVR_HiZSource.xy));
	}
	return nearest;
}

float4 HiZDown(float2 vPos : VPOS) : COLOR0
{
	float2 base = floor(vPos) * 2;
	float2 last = NVR_HiZSource.xy - 1;
	float nearest = 1e9;
	[unroll] for (int y = 0; y < 3; y++) [unroll] for (int x = 0; x < 3; x++) {
		float2 at = min(base + float2(x, y), last);
		bool used = (x < 2 || base.x + 3 >= NVR_HiZSource.x) && (y < 2 || base.y + 3 >= NVR_HiZSource.y);
		if (used) nearest = min(nearest, tex2Dlod(NVR_HiZPrevious, float4((at + 0.5) / NVR_HiZSource.xy, 0, 0)).r);
	}
	return nearest;
}


float3 ComputeRipple(float2 UV, float CurrentTime, float Weight)
{
    float4 Ripple = tex2D(TESR_RippleSampler, UV);
	
    Ripple.yz = expand(Ripple.yz); // convert from 0/1 to -1/1 

    float period = frac(Ripple.w + CurrentTime);
    float TimeFrac = period - 1.0f + Ripple.x;
    float DropFactor = saturate(0.2f + Weight * 0.8f - period);
    float FinalFactor = DropFactor * Ripple.x * sin( clamp(TimeFrac * 9.0f, 0.0f, 3.0f) * PI);

    return float3(Ripple.yz * FinalFactor * 0.35f, 1.0f);
}


// Water specular (GGX), already multiplied by N.L: D * G * F / (4 * N.V). L points to the light, V to the camera.
// N.V has a floor so grazing views stay finite (the old code passed the camera-to-pixel vector, so N.V was 0 on the
// ground and the 4*N.L*N.V denominator fell to its 1e-7 clamp: a x10^7 glint). F0 = 0.02 (water).
static const float MinWetRoughness = 0.02; // GGX alpha floor: below this the sun peak is a white needle in 8 bit
float WaterSpecular(float alpha, float3 N, float3 L, float3 V){
	float3 H = normalize(L + V);
	float NdotL = dot(N, L);
	float NdotV = max(dot(N, V), 0.05);
	float NdotH = shades(N, H);
	float F = 0.02 + 0.98 * pow(1 - shades(H, V), 5);
	float spec = GGX(alpha, NdotH) * GeometryShadowing(alpha, NdotV, saturate(NdotL)) * F / (4 * NdotV);
	return spec * saturate(NdotL * 20); // soft terminator: no light from below the surface
}


float3 getPointLightSpecular(float3 surfaceNormal, float4 lightPosition, float3 worldPosition, float3 eyeDirection, float3 specColor, float roughness){
	if (lightPosition.w == 0) return float3(0, 0, 0);

	float3 lightDir = lightPosition.xyz - worldPosition;
	float distance = length(lightDir) / lightPosition.w;

	// radius based attenuation based on https://lisyarus.github.io/blog/graphics/2022/07/30/point-light-attenuation.html
	float s = saturate(distance * distance); 
	if (s >= 1) return float3(0, 0, 0); // out of range
	float atten = saturate(((1 - s) * (1 - s)) / (1 + 5.0 * s));

	// eyeDirection runs camera -> pixel, so the view vector is its negative
	return WaterSpecular(roughness, surfaceNormal, normalize(lightDir), -eyeDirection) * linearize(specColor) * atten;
}


float4 ScreenCoordToTexCoord(float4 coord, float mult){
	// apply perspective (perspective division) and convert from -1/1 to range to 0/1 (shadowMap range);
	coord.xyz /= coord.w;
	coord.x = coord.x * 0.5f + 0.5f;
	coord.y = coord.y * -0.5f + 0.5f;
	coord *= mult;

	return coord;
}


// Puddle water levels, built in ortho map UV space (WetMask target, same size as the ortho map) when the ortho map was redrawn.
// r: how high the water stands here, -NOGROUND where the ground drains. Filled like real water (technique 6): every place that is
//    level with, or above, the ground around it drains; from there the lowest way out is followed texel by texel, so a hole has
//    one level from side to side, its lowest rim. (The level used to be worked out for every texel on its own: half a hole was
//    wet, the other half dry, and the water followed the bed.) Cars, poles and other things with lower ground on two opposite
//    sides are taken out of the height map first.
// g: the local ground level: the average height within about a quarter of PuddleReach, used for the flat puddles. (It was
//    the lowest ground within the whole reach: one ditch or a gentle fall left every level street around it dry.)
// b: the lowest ground nearby allowing for a CAPSLOPE slope (min of height + CAPSLOPE x distance): ground higher above it than
//    PuddleMaxRise drains, so raised places (planters) stay dry.
// A pixel is under water when it lies below the level, so water is level, reaches the edges of the hole and follows its shape.
// Heights are game units (up positive, arbitrary zero). The ortho view is slightly tilted, so the stored depth also changes
// across the map: depth = a*u + b*v + c*height, with a, b, c taken from the ortho transform.
static const float NOGROUND = 1e9;
static const float CAPSLOPE = 0.1; // rise per unit of distance that counts as the lie of the ground, not as "raised"
static const float RIMABOVE = 48.0; // heights further than this above a point (walls) say nothing about the ground around it, game units
static const float GROUNDSTEP = 24.0; // heights further than this from the point are not its ground (walls, roofs, pits)
static const float SLOPETAP = 48.0; // distance of the slope test, game units

float OrthoHeight(float2 uv, float depthValue)
{
	float4x4 M = TESR_ShadowCameraToLightTransformOrtho;
	float2 jx = float2(0.5 * M._11, -0.5 * M._12); // uv change per game unit east
	float2 jy = float2(0.5 * M._21, -0.5 * M._22); // uv change per game unit north
	float det = jx.x * jy.y - jx.y * jy.x;
	float a = (M._13 * jy.y - jx.y * M._23) / det;
	float b = (jx.x * M._23 - jy.x * M._13) / det;
	float cz = M._33 - a * 0.5 * M._31 + b * 0.5 * M._32;
	return (depthValue - a * uv.x - b * uv.y) / cz;
}

// The level passes draw with the D3D9 half pixel shift: IN.UVCoord is the corner of the texel being written, not its centre.
// Without this each level lands half a texel off its ground (and one more per pass), which put street water on the sidewalks.
float2 TexelCentre(float2 uv) { return uv + TESR_WetWorldRay.y; }

// uv per game unit, and the tap spacing of the low ground search (20 taps each way cover the reach)
float OrthoUnit() { return 0.5 * length(float2(TESR_ShadowCameraToLightTransformOrtho._11, TESR_ShadowCameraToLightTransformOrtho._21)); }
float ReachSpacing() { return TESR_WetWorldLevel.y / 20 * OrthoUnit(); }

// The ground under a car, a pole or a crate: with lower ground on two opposite sides the thing itself is not the ground.
float GroundUnder(float2 uv, float height)
{
	static const float2 dirs[4] = { float2(1, 0), float2(0, 1), float2(0.7071, 0.7071), float2(0.7071, -0.7071) };
	static const float reach[3] = { 50, 90, 140 };
	float ground = NOGROUND;
	[unroll] for (int i = 0; i < 4; i++) {
		float2 low = NOGROUND;
		[unroll] for (int k = 0; k < 3; k++) {
			float2 a = uv + dirs[i] * (reach[k] * OrthoUnit()), b = uv - dirs[i] * (reach[k] * OrthoUnit());
			float da = tex2Dlod(TESR_OrthoMapBuffer, float4(a, 0, 0)).r, db = tex2Dlod(TESR_OrthoMapBuffer, float4(b, 0, 0)).r;
			low.x = da < 0.9999 ? min(low.x, OrthoHeight(a, da)) : low.x;
			low.y = db < 0.9999 ? min(low.y, OrthoHeight(b, db)) : low.y;
		}
		if (max(low.x, low.y) < height - 30 && abs(low.x - low.y) < GROUNDSTEP) ground = min(ground, max(low.x, low.y));
	}
	return ground < NOGROUND * 0.5 ? ground : height;
}

// pass 0: from the ortho map, the height (r) and, along x, the local ground (g), the slope-aware lowest (b) and the average of
// everything around that is no wall (a)
float4 LevelFirst(VSOUT IN) : COLOR0
{
	float spacing = ReachSpacing();
	float2 centre = TexelCentre(IN.UVCoord);
	float own = tex2Dlod(TESR_OrthoMapBuffer, float4(centre, 0, 0)).r;
	float ownHeight = GroundUnder(centre, OrthoHeight(centre, own));
	float sum = 0, count = 0, base = NOGROUND;
	float2 around = 0;
	[loop] for (int j = -20; j <= 20; j++) { // unrolled it runs out of temporary registers
		float2 uv = centre + float2(j * spacing, 0);
		float d = tex2Dlod(TESR_OrthoMapBuffer, float4(uv, 0, 0)).r;
		base = d < 0.9999 ? min(base, OrthoHeight(uv, d) + CAPSLOPE * abs(j) * TESR_WetWorldLevel.y / 20) : base;
		float2 close = centre + float2(j * spacing * 0.25, 0);
		float dc = tex2Dlod(TESR_OrthoMapBuffer, float4(close, 0, 0)).r;
		float h = OrthoHeight(close, dc);
		float ok = dc < 0.9999 && abs(h - ownHeight) < GROUNDSTEP;
		sum += ok ? h : 0;
		count += ok;
		ok = dc < 0.9999 && h < ownHeight + RIMABOVE;
		around += float2(ok ? h : 0, ok);
	}
	return own < 0.9999 && count > 0 ? float4(ownHeight, sum / count, base, around.x / max(around.y, 1)) : float4(-NOGROUND, NOGROUND, base, -NOGROUND);
}

// passes 1-3 (TESR_RenderedBuffer is bound to the previous pass by WetWorld.cpp). Pass 1 finishes g and b along y; passes 2
// and 3 smooth g further and carry the rest over. last: a becomes the slope test (the pass before it keeps the average for FloodFirst).
float4 LevelPass(VSOUT IN, uniform float2 axis, uniform bool smoothOnly, uniform bool last) : COLOR0
{
	float spacing = ReachSpacing();
	float2 centre = TexelCentre(IN.UVCoord);
	float4 here = tex2Dlod(TESR_RenderedBuffer, float4(centre, 0, 0));
	float2 own = here.gb;
	float sum = 0, count = 0, base = NOGROUND;
	float2 around = 0;
	[loop] for (int j = -20; j <= 20; j++) { // as above
		float4 at = tex2Dlod(TESR_RenderedBuffer, float4(centre + axis * (j * spacing * 0.25), 0, 0));
		float low = at.g;
		float ok = abs(low - own.x) < GROUNDSTEP;
		sum += ok ? low : 0;
		count += ok;
		ok = at.a > -NOGROUND * 0.5 && at.a < here.r + RIMABOVE;
		around += float2(ok ? at.a : 0, ok);
		if (!smoothOnly) base = min(base, tex2Dlod(TESR_RenderedBuffer, float4(centre + axis * (j * spacing), 0, 0)).b + CAPSLOPE * abs(j) * TESR_WetWorldLevel.y / 20);
	}
	float ground = own.x < NOGROUND * 0.5 && count > 0 ? sum / count : NOGROUND;
	if (smoothOnly) base = own.y;
	float sloped = smoothOnly ? here.a : around.x / max(around.y, 1);
	if (last) {
		// the lie of the ground: from the local ground level around, the flatter side each way (a wall or ledge on one side
		// is not a slope). Water does not stand on slopes.
		float tap = SLOPETAP * OrthoUnit();
		float east = min(abs(tex2Dlod(TESR_RenderedBuffer, float4(centre + float2(tap, 0), 0, 0)).g - own.x),
			abs(tex2Dlod(TESR_RenderedBuffer, float4(centre - float2(tap, 0), 0, 0)).g - own.x));
		float north = min(abs(tex2Dlod(TESR_RenderedBuffer, float4(centre + float2(0, tap), 0, 0)).g - own.x),
			abs(tex2Dlod(TESR_RenderedBuffer, float4(centre - float2(0, tap), 0, 0)).g - own.x));
		sloped = smoothstep(0.025, 0.07, length(float2(east, north)) / SLOPETAP);
	}
	return float4(here.r, ground, base, sloped);
}

// The fill (WetWorldEffect::FloodMask), at half the mask's size; TESR_RenderedBuffer is the picture before, point sampled, and
// TESR_WetWorldRay.y is half a texel of the fill here. x: ground height, y: water level.
// First: ground that drains holds no water (level = ground), everything else starts without a limit.
float4 FloodFirst(VSOUT IN) : COLOR0
{
	float2 centre = TexelCentre(IN.UVCoord);
	float quarter = TESR_WetWorldRay.y * 0.5; // the four mask texels under this one
	float4 here = 0;
	float lowest = NOGROUND;
	[unroll] for (int k = 0; k < 4; k++) {
		float4 at = tex2Dlod(TESR_RenderedBuffer, float4(centre + quarter * float2(k % 2 * 2 - 1, k / 2 * 2 - 1), 0, 0));
		here += at * 0.25;
		lowest = min(lowest, at.r);
	}
	if (lowest < -NOGROUND * 0.5) return float4(-NOGROUND, -NOGROUND, 0, 1); // nothing in the map: an open drain
	bool drains = here.r > here.a - 1.5 || here.r > here.b + TESR_WetWorldLevel.w || any(abs(centre - 0.5) > 0.498);
	return float4(here.r, drains ? here.r : NOGROUND, 0, 1);
}

// One step: water runs off to whichever side lets it out lowest, never below the ground. Two texels each way: the further one
// counts for at least the ground between.
float4 FloodStep(VSOUT IN) : COLOR0
{
	float2 centre = TexelCentre(IN.UVCoord);
	float texel = 2 * TESR_WetWorldRay.y;
	float2 here = tex2Dlod(TESR_RenderedBuffer, float4(centre, 0, 0)).rg;
	float level = here.g;
	[unroll] for (int k = 0; k < 4; k++) {
		float2 way = (k < 2 ? float2(texel, 0) : float2(0, texel)) * (k % 2 * 2 - 1);
		float2 next = tex2Dlod(TESR_RenderedBuffer, float4(centre + way, 0, 0)).rg;
		float beyond = tex2Dlod(TESR_RenderedBuffer, float4(centre + way * 2, 0, 0)).g;
		level = min(level, min(next.g, max(next.r, beyond)));
	}
	return float4(here.r, max(here.r, level), 0, 1);
}

// The levels for the mask's red channel (drawn at the mask's size, red only): only where water stands, and one texel up the rim,
// so the real ground (much finer than the map) decides where the waterline runs.
float4 FloodLast(VSOUT IN) : COLOR0
{
	float2 centre = IN.UVCoord + TESR_WetWorldRay.y * 0.5;
	float texel = 2 * TESR_WetWorldRay.y;
	float own = -NOGROUND, beside = NOGROUND;
	[unroll] for (int y = -1; y <= 1; y++) [unroll] for (int x = -1; x <= 1; x++) {
		float2 at = tex2Dlod(TESR_RenderedBuffer, float4(centre + float2(x, y) * texel, 0, 0)).rg;
		bool wet = at.g > at.r + 0.5 && at.g < NOGROUND * 0.5;
		if (wet && x == 0 && y == 0) own = at.g;
		if (wet) beside = min(beside, at.g);
	}
	return own > -NOGROUND * 0.5 ? own : beside < NOGROUND * 0.5 ? beside : -NOGROUND;
}

// The water level at uv from the four mask texels around it: the lowest of those with water (one hole has one level), or
// -NOGROUND without any.
float BrimAt(float2 uv)
{
	float texel = 2 * TESR_WetWorldRay.y;
	float2 corner = (floor(uv / texel - 0.5) + 0.5) * texel;
	float4 q = float4(tex2Dlod(TESR_WetMaskBuffer, float4(corner, 0, 0)).r, tex2Dlod(TESR_WetMaskBuffer, float4(corner + float2(texel, 0), 0, 0)).r,
		tex2Dlod(TESR_WetMaskBuffer, float4(corner + float2(0, texel), 0, 0)).r, tex2Dlod(TESR_WetMaskBuffer, float4(corner + texel, 0, 0)).r);
	q = q > -NOGROUND * 0.5 ? q : NOGROUND;
	float low = min(min(q.x, q.y), min(q.z, q.w));
	return low < NOGROUND * 0.5 ? low : -NOGROUND;
}

float PuddleHash(float2 p)
{
	return frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5453);
}

float PuddleNoise(float2 p)
{
	float2 i = floor(p), f = frac(p);
	f = f * f * (3 - 2 * f);
	return lerp(lerp(PuddleHash(i), PuddleHash(i + float2(1, 0)), f.x), lerp(PuddleHash(i + float2(0, 1)), PuddleHash(i + float2(1, 1)), f.x), f.y);
}


// blood in the water at a world position: the strongest of a few taps around it, so it spreads wider than on land
float BloodInWater(float3 world)
{
	float found = 0.0f;
	[loop] for (int i = 0; i < 9; i++) {
		// the place itself, four taps 14 units out, four more on the diagonals 28 out (worked out: a table costs nine registers)
		float2 at;
		sincos(PI * 0.5 * i + (i < 5 ? 0 : PI * 0.25), at.y, at.x);
		float2 texel = floor((world.xy + at * (i == 0 ? 0 : i < 5 ? 14 : 28)) * TESR_BloodParams.y * BloodRes);
		float4 v = tex2Dlod(TESR_BloodStainMap, float4((texel + 0.5f) / BloodRes, 0.0f, 0.0f));
		float2 k = floor((texel + 0.5f) / BloodRes);
		float share = i == 0 ? 1.0f : i < 5 ? 0.7f : 0.45f;
		if (v.g == (k.x + 512.0f) * 1024.0f + (k.y + 512.0f) && abs(v.a - world.z) < 70.0f) found += v.r * share / 5.8f * 2.2f;
	}
	return saturate(found);
}


// ReflectionLit: for every pixel, the point it shows now as last frame's finished picture had it. Off screen (or behind the
// weapon) the frame as it is now stands in. viewPos is in the space of mul(camera_vector, TESR_ViewTransform), as in Wet.
float4 LitSource(VSOUT IN) : COLOR0
{
	float2 uv = IN.UVCoord + TESR_ReciprocalResolution.xy * 0.5; // the half-res target's texel centre
	float depth = readDepthLod(uv);
	float3 viewPos = float3((uv.x * 2 - 1) / TESR_ProjectionTransform[0][0], (1 - uv.y * 2) / TESR_ProjectionTransform[1][1], 1) * depth;
	float4 at = float4(viewPos, 1.0);
	float w = dot(at, NVR_HistoryW);
	float2 last = float2(dot(at, NVR_HistoryU), dot(at, NVR_HistoryV)) / max(w, 0.001);
	float viewmodel = tex2Dlod(TESR_DepthBufferViewModel, float4(uv, 0, 0)).x;
	bool hidden = (TESR_DepthConstants.z == 0 && viewmodel < 0.9) || (TESR_DepthConstants.z > 0 && viewmodel > 0.01);
	if (!hidden && w > 0 && all(last > 0) && all(last < 1)) {
		float previousDepth = tex2Dlod(NVR_HistoryDepth, float4(last, 0, 0)).x * NVR_HistoryFar;
		if (abs(previousDepth - w) <= max(2.0, w * 0.01))
			return tex2Dlod(NVR_SceneHistory, float4(last, 0, 0));
	}
	return tex2Dlod(TESR_RenderedBuffer, float4(uv, 0, 0));
}


// trace: how the reflected ray finds its hit. 0 = fixed steps here, 1 = marched through the depth pyramid here (Hi-Z),
// 2 = already traced in compute (our DXVK build: core/Compute/Ssr*.comp). Three shaders, because the marches and the
// debug views do not fit in one; the debug views are only in the fixed-step one.
float4 Wet( VSOUT IN, uniform int trace ) : COLOR0
{
	float4 baseColor = tex2D(TESR_SourceBuffer, IN.UVCoord);

	float depth = readDepth(IN.UVCoord);
	float3 eyeDirection = toWorld(IN.UVCoord);
	float3 camera_vector = eyeDirection * depth;
	float4 worldPos = float4(TESR_CameraPosition.xyz + camera_vector, 1.0f);
	float3 normal = GetWorldNormal(IN.UVCoord);
	float3 up = float3(0, 0, 1);
	float floorAngle = smoothstep(0.94,1, dot(normal, up));
	eyeDirection = normalize(eyeDirection);

	// early out to avoid computing pixels that aren't puddles
	float wetLook = TESR_WetWorldWet.x;
    if (depth > DrawD || (floorAngle == 0 && wetLook <= 0) ) return baseColor;
	float isFlat = saturate(floorAngle * 4); // ripples on flat ground (soft, so road facets do not switch on and off); water below sets it to 1
	float viewmodelDepth = tex2D(TESR_DepthBufferViewModel, IN.UVCoord).x;
	if ((TESR_DepthConstants.z == 0 && viewmodelDepth < 0.9) || (TESR_DepthConstants.z > 0 && viewmodelDepth > 0.01)) return baseColor; // filter out viewmodel

	float LODfade = smoothstep(DrawD, 0, depth);
	float thickness = 0.003; // thickness of the valid areas around the ortho map depth that will receive the effect (cancels out too far above or below ortho value)

	// ortho map (top-down heights) at this pixel
    float temp;
    float4 worldPosRel = reconstructWorldPosition(IN.UVCoord, temp);
    float4 ortho_pos = mul(worldPosRel, TESR_ShadowCameraToLightTransformOrtho);
	ortho_pos.xy = ScreenCoordToTexCoord(ortho_pos, 1).xy;
	float ortho = tex2D(TESR_OrthoMapBuffer, ortho_pos.xy).r; // ripples, ortho height

	float aboveGround = ortho_pos.z < ortho + thickness;

	// Under a roof: something is well above this pixel. Generous, because one ortho texel covers a whole pothole or kerb.
	// The depth buffer is drawn with the TAA jitter and the matrices here are without it: every frame the ground came out a little
	// higher or lower (half a unit at 1000 units away, more further out), and the waterline flickered.
	float height = OrthoHeight(ortho_pos.xy, ortho_pos.z) + depth * TESR_WetWorldStepData.w;

	// No puddles on water. Water planes are not in the height map: a surface that is in the map at the pixel's own height is
	// solid ground; it is only water when the map's surface lies well below (the bed) or the map does not reach here.
	[branch] if (floorAngle > 0.9 && OnWaterPlane(worldPosRel.xyz, max((depth / farZ) * 500, 8.0f)) > 0.5f) {
		bool mapped = all(abs(ortho_pos.xy - 0.5) < 0.5) && ortho < 0.9999;
		if (!mapped || height - OrthoHeight(ortho_pos.xy, ortho) > 16.0f) return baseColor;
	}
	float openSky = max(aboveGround, 1 - smoothstep(40, 90, OrthoHeight(ortho_pos.xy, ortho) - height));

	// Water depth here. Hollows: below the hole's water level; the water rises with the puddle amount, deepest places first. Flat low ground: shallow
	// patches that appear in the second half of the fill and join into wider puddles.
	float4 levels = tex2D(TESR_WetMaskBuffer, ortho_pos.xy);
	levels.r = BrimAt(ortho_pos.xy);
	// Where the eye's ray meets that surface there must be the same water. It keeps a hole's level off the far side of its rim: the
	// face of a wall or kerb below a puddle shares the puddle's texels.
	float2 toSurfaceXY = camera_vector.xy * (clamp(levels.r - height, 0, 100) / min(camera_vector.z, -4));
	levels.r = min(levels.r, BrimAt(ortho_pos.xy + mul(toSurfaceXY, (float2x2)TESR_ShadowCameraToLightTransformOrtho) * float2(0.5, -0.5)));
	float fill = saturate(TESR_WetWorldData.z);
	float nz = dot(normal, up);
	float noise = PuddleNoise(worldPos.xy / max(TESR_WetWorldLevel.z, 1.0)) * 0.7 + PuddleNoise(worldPos.xy / max(TESR_WetWorldLevel.z * 0.35, 1.0) + 17.3) * 0.3;
	float brimDepth = levels.r - 0.7 - height - (1 - fill) * TESR_WetWorldLevel.w;
	float flatDepth = levels.g + TESR_WetWorldLevel.x * (noise * 3 - 1.7 - (1 - saturate(fill * 2 - 1)) * 2) - height - levels.a * 20; // a: too sloped (mask pass)
	// Both of these thin the water out instead of lowering its level: the screen normal is noisy, and a level that follows it
	// moved the waterline by whole units from frame to frame. A "ground level" well above the pixel is a roof or wall leaking into
	// the average at its edge; shallow water does not lie on a slope (the skirt of a road slab): none from 20 degrees.
	flatDepth *= saturate((6 - levels.g + height) * 0.5) * saturate(nz * 40 - 37.6);

	// debug 6: red = too sloped for a flat puddle, green = at or below the local ground level, blue = depth of a closed hollow
	if (trace == 0 && TESR_WetWorldTint.w > 5.5)
		return float4(levels.a, saturate(1 + (levels.g - height) / 4), saturate((levels.r - height) / 12), 1);
	float waterDepth = max(brimDepth, flatDepth);
	float inMap = all(abs(ortho_pos.xy - 0.5) < 0.49);
	// Under a roof it stays dry, but water runs in under a car (there the ground level in the map is already the one below it).
	float covered = saturate((OrthoHeight(ortho_pos.xy, ortho) - levels.g) * 0.1 - 3);
	float valid = inMap * max(openSky, covered) * saturate(fill * 8) * all(abs(levels.gb) < NOGROUND * 0.5) * (waterDepth < 100);

	// debug 5: puddle map: red = under water, green = under a roof, blue = water depth (white-ish = deep); olive = a hollow that
	// stays dry (PuddleMaxRise cap, or not filled that far yet)
	if (trace == 0 && TESR_WetWorldTint.w > 4.5) {
		float dryHollow = (levels.r - height > 3) * !(valid * (waterDepth > 0) > 0);
		return float4(max(valid * (waterDepth > 0), dryHollow * 0.25), max(1 - openSky, dryHollow * 0.25), valid * saturate(waterDepth / 12), 1);
	}

	// the waterline gets softer with distance (by distance alone: the depth differences between pixels are themselves noisy)
	float edge = smoothstep(0.0, clamp(depth * 0.001, 1.0, 6.0), waterDepth) * valid;
	float puddlemask = saturate(waterDepth / 6) * valid; // the deeper part of the puddle
	float waterMask = lerp(puddlemask, edge, TESR_WetWorldLook.x); // "is water" (PuddleWater 0 = only the deeper part goes flat)
	float depthT = saturate(waterDepth / 14) * valid; // puddle depth 0 (rim) - 1 (deepest)
	isFlat = max(isFlat, waterMask); // water lies level, whatever the ground under it does
	// where the eye's ray enters the water: waves and rain rings lie on the surface, not on the bed (they bent over every slope of it)
	float2 surfaceXY = worldPos.xy + camera_vector.xy * (clamp(waterDepth, 0, 100) * valid / min(camera_vector.z, -4));

	// Wetness of this pixel: rain (or puddles still drying) x open to the sky (ortho map: roofed ground stays dry) x slope
	// (flat full, vertical about 0.3, facing down none). Drives the darker, more saturated, shinier look of every wet surface.
	float slopeWet = smoothstep(-0.2, 0.15, nz) * lerp(0.3, 1.0, smoothstep(0.3, 0.95, nz));
	float wetness = saturate(max(TESR_WetWorldData.x, TESR_WetWorldData.z)) * openSky * slopeWet * LODfade * wetLook;

	// sample and combine rain ripples
	float2 rippleUV = surfaceXY / rippleScale;
	float4 Weights = float4(1, 0.75, 0.5, 0.25) * TESR_WetWorldData.x;
	Weights = saturate(Weights * 4);
	float3 Ripple1 = ComputeRipple(rippleUV + float2( 0.25f,0.0f), time1, Weights.x);
	float3 Ripple2 = ComputeRipple(rippleUV * 1.1 + float2(-0.55f,0.3f), time2, Weights.y);
	float3 Ripple3 = ComputeRipple(rippleUV * 1.3 + float2(0.6f, 0.85f), time3, Weights.z);
	float3 Ripple4 = ComputeRipple(rippleUV * 1.5 + float2(0.5f,-0.75f), time4, Weights.w);

	float4 Z = lerp(1, float4(Ripple1.z, Ripple2.z, Ripple3.z, Ripple4.z), Weights);
	float3 ripple = float3( Weights.x * Ripple1.xy + Weights.y * Ripple2.xy + Weights.z * Ripple3.xy + Weights.w * Ripple4.xy, Z.x * Z.y * Z.z * Z.w);
	float3 ripnormal = normalize(ripple);
	// float3 combinedNormals = float3(ripnormal.xy, ripnormal.z); //only add ripple to surfaces that match ortho depth
	float3 combinedNormals = ripnormal; //only add ripple to surfaces that match ortho depth

	combinedNormals = normalize(lerp(blue.xyz, combinedNormals, max(aboveGround, waterMask) * isFlat * LODfade));
	// the game's calm water normal map, puddle sized and drifting with time, two layers so it does not tile visibly (inside the pool only)
	{ // no [branch]: the texture lookups need gradients
		float2 waveUV = surfaceXY / max(TESR_WetWorldLook.z, 1.0);
		float t = TESR_GameTime.z;
		float2 wave = expand(tex2D(TESR_WaterNormalSampler, waveUV + float2(0.012, 0.005) * t).xy) + expand(tex2D(TESR_WaterNormalSampler, waveUV * 1.7 - float2(0.008, 0.011) * t + 0.37).xy);
		combinedNormals = normalize(float3(combinedNormals.xy + wave * 0.5 * TESR_WetWorldLook.w * TESR_WetWorldLook.x * waterMask * LODfade, combinedNormals.z)); // (waterMask is 0 outside puddles)
	}

	// footstep rings: where an actor stepped, a short wave train spreads out and fades (water only)
	float stepCrest = 0;
	[branch] if (waterMask > 0.01 && TESR_WetWorldStepData.x > 0.5) {
		float2 slope = 0;
		int rings = (int)TESR_WetWorldStepData.x;
		[loop] for (int s = 0; s < rings; s++) {
			float4 ring = TESR_WetWorldSteps[s];
			float2 away = surfaceXY - ring.xy;
			float dist = length(away);
			float x = (dist - 6 - ring.w * TESR_WetWorldStepData.y) / 12; // across the ring front: -1 .. 1
			float amp = saturate(1 - abs(x)) * (1 - ring.w) * (1 - ring.w) * (abs(worldPos.z - ring.z) < 40);
			slope += away / max(dist, 1) * (sin(x * PI * 2) * amp);
			stepCrest += saturate(cos(x * PI * 2)) * amp;
		}
		stepCrest = saturate(stepCrest) * waterMask * LODfade;
		combinedNormals = normalize(float3(combinedNormals.xy + slope * TESR_WetWorldStepData.z * waterMask * LODfade, combinedNormals.z));
	}

	// refract image through ripple normals
	// only under water: on merely damp ground the rain rings bent the picture too, and concrete looked melted
	float2 refractionUV = expand(projectPosition(combinedNormals)).xy * TESR_ReciprocalResolution.xy * (refractionScale * waterMask);
	float4 rippleColor = linearize(tex2D(TESR_SourceBuffer, refractionUV + IN.UVCoord)); 
	// wet surfaces: pores fill with water, so the colour gets darker (bright dusty ground more than dark asphalt) and more saturated
	{
		float lum = dot(rippleColor.rgb, float3(0.299, 0.587, 0.114));
		float porosity = lerp(0.6, 1.0, saturate(lum * 3));
		rippleColor.rgb *= 1 - saturate(TESR_WetWorldWet.y * wetness * porosity);
		float gray = dot(rippleColor.rgb, float3(0.299, 0.587, 0.114));
		rippleColor.rgb = max(lerp(gray.xxx, rippleColor.rgb, 1 + (TESR_WetWorldWet.z - 1) * wetness), 0);
	}

	// How much of the sun disk the puddle sees. A sharp glint needs a direct sun:
	// - shadow buffer r = sunlight reaching the pixel (1 lit, the shadow darkness setting in full shadow, cloud shadows already
	//   multiplied in by SunShadows). The old (r + g) / sunAmbient made it 1 almost everywhere once the ambient got dark (rain),
	//   and g is the point light term, not sunlight. pow 4 takes the shadow floor (~0.3-0.5) to near 0.
	// - the weather's sun glare (TESR_SunColor.w, 0-1): overcast weathers set it low.
	// - rain (TESR_WetWorldData.x, the Rain animator): no sun glint while it rains.
	float4 shadows = tex2D(TESR_PointShadowBuffer, IN.UVCoord);
	float sunLit = pow(saturate(shadows.r), 4);
	float sunVisible = sunLit * smoothstep(0.1, 0.5, TESR_SunColor.w) * (1 - smoothstep(0.0, 0.3, TESR_WetWorldData.x));

	// calculate sky color
    float sunHeight = shade(TESR_SunPosition.xyz, up);
    float sunDir = dot(eyeDirection, TESR_SunPosition.xyz);
	float sunInfluence = pows(compress(sunDir), SUNINFLUENCE);
	float3 fresnelColor = GetSkyColor(0, 0.5, sunHeight, sunInfluence, TESR_SkyData.z, TESR_SkyColor.rgb, TESR_SkyLowColor.rgb, TESR_HorizonColor.rgb, TESR_SunColor.rgb);

	// calculate puddle color
	float3 puddleColor = rippleColor.rgb * lerp(1, 0.5, TESR_WetWorldData.w); // base color is just darkened ground color

	// float specularMask = saturate(puddlemask + invlerp(1.0, 0.98, combinedNormals.z) * 0.5);
	float specularMask = saturate(waterMask + wetness * 0.5 + pow((1 - shades(combinedNormals, blue.xyz)), 0.5));

	float4 sunColor = linearize(TESR_SunColor);
	// float3 specular = pow(shades(combinedNormals, halfwayDir), lerp(1, 5, specularMask)) * inShadow * sunColor * 1000;

	float3 puddleNormal = normalize(lerp(normal, combinedNormals, specularMask * isFlat)); // off flat ground the surface keeps its own normal
	float3 lightNormal = lerp(puddleNormal, combinedNormals, isFlat);
	// settings WetRoughness / PuddleRoughness (GGX alpha), floored: presets with 0.01 gave a needle peak of 1/(pi*alpha^2) = 3200
	// damp ground is never smoother than 0.45 (presets with a low WetRoughness made the whole road glint like water)
	float roughness = clamp(lerp(max(TESR_WetWorldCoeffs.y, 0.45), TESR_WetWorldCoeffs.x, waterMask), MinWetRoughness, 1.0);
	// sun: L = sun direction (was the scalar sunDir, i.e. dot(view, sun), broadcast to a vector), V = -eyeDirection
	float3 specular = WaterSpecular(roughness, puddleNormal, TESR_SunDirection.xyz, -eyeDirection) * sunColor.rgb * sunVisible;
	// keep the glint bright but bounded (8 bit target: anything above ~1 is white; this stops it smearing into a wide band)
	specular = min(specular, 2.0);

	// point lights: only the valid ones, and only where the result can show (it is multiplied by specularMask below).
	// Not scaled by the sun: lamps glint in sun shadow, at night and in rain.
	[branch] if (specularMask > 0.0001) {
		float3 lightSpecular = 0;
		int shadowLights = (int)TESR_WetWorldLights.x;
		int plainLights = (int)TESR_WetWorldLights.y;
		[loop] for (int i = 0; i < shadowLights; i++)
			lightSpecular += getPointLightSpecular(lightNormal, TESR_ShadowLightPosition[i], worldPos.rgb, eyeDirection, TESR_LightColor[i].rgb, roughness);
		[loop] for (int k = 0; k < plainLights; k++)
			lightSpecular += getPointLightSpecular(lightNormal, TESR_LightPosition[k], worldPos.rgb, eyeDirection, TESR_LightColor[k+12].rgb, roughness);
		specular += min(lightSpecular, 2.0);
	}

	// transition between surface ripple and deeper puddles
	puddleColor = lerp(rippleColor.rgb, puddleColor.rgb, puddlemask);
	// water depth tint: the bed seen through the water, absorbed toward the tint colour the deeper the puddle (PuddleTint 0 = off)
	float3 waterTint = linearize(TESR_WetWorldTint.rgb);
	puddleColor = lerp(puddleColor, puddleColor * waterTint, saturate(depthT * TESR_WetWorldLook.y) * waterMask);

	// float4 color = float4(lerp(puddleColor, fresnelColor, fresnel * specularMask), 1.0);
	// float4 color = float4(lerp(puddleColor, fresnelColor, fresnel * specularMask), 1.0);
	// blood in the puddle: the water turns dark red, pinker and thinner while the rain dilutes it
	[branch] if (TESR_BloodParams.x > 0.0f && waterMask > 0.01) {
		float blood = saturate(BloodInWater(worldPos.xyz) * TESR_BloodParams.x * (1.0 - 0.45 * TESR_BloodParams.z)) * waterMask;
		float3 stain = linearize(float4(sqrt(TESR_BloodColor.rgb), 1)).rgb;
		puddleColor = lerp(puddleColor, puddleColor * float3(0.8, 0.12, 0.1) + stain * 0.12 * dot(linearize(TESR_SunAmbient).rgb + linearize(TESR_SunColor).rgb, 0.333), blood * 0.9);
	}

	// sky reflection (Schlick Fresnel, water F0 0.02): strong at grazing angles, faint looking straight down.
	// Deep puddles reflect fully, wet ground a little; ripples bend the reflected ray. TESR_WetWorldCoeffs.z = Reflection setting (0 = a DLL that does not send it: full reflection).
	float3 reflDir = reflect(eyeDirection, puddleNormal);
	float reflUp = saturate(reflDir.z);
	float reflSun = pows(compress(dot(reflDir, TESR_SunPosition.xyz)), SUNINFLUENCE);
	float3 skyReflection = GetSkyColor(reflUp, 1 - reflUp, sunHeight, reflSun, TESR_SkyData.z, TESR_SkyColor.rgb, TESR_SkyLowColor.rgb, TESR_HorizonColor.rgb, TESR_SunColor.rgb);
	// clouds (volumetric clouds are drawn before WetWorld, vanilla cloud layers with the sky): look the reflected direction up in the
	// frame itself. Used only where that point is on screen and is sky; elsewhere (looking down, edges, objects) the sky colour above.
	float NdotV = saturate(dot(puddleNormal, -eyeDirection));
	float fresnel = 0.02 + 0.98 * pow(1 - NdotV, 5);
	float reflectMask = waterMask; // mirror reflections only in standing water; damp ground gets the soft sheen below
	float3 reflView = mul(float4(reflDir, 0.0), TESR_ViewTransform).xyz;
	[branch] if (reflView.z > 0.01) {
		float2 reflUV = projectPosition(reflView).xy;
		float2 edge = saturate(min(reflUV, 1 - reflUV) * 10);
		float onScreen = edge.x * edge.y;
		[branch] if (onScreen > 0) {
			float isSky = readDepthLod(reflUV) >= farZ * 0.9961;
			float3 frameSky = linearize(tex2Dlod(TESR_SourceBuffer, float4(reflUV, 0, 0)).rgb);
			skyReflection = lerp(skyReflection, frameSky, onScreen * isSky);
		}
		// screen-space reflection (ReflectionMode 1): march the reflected ray in view space against the depth buffer; a hit on
		// geometry (buildings, poles, props, far ground) replaces the sky colour with that pixel of the frame. Miss, off screen or
		// a sky hit keep the sky colour above. Only where the reflection can show.
		[branch] if (TESR_WetWorldTint.w > 0.5 && fresnel * reflectMask > 0.004) {
			// the ray starts on the water surface, not on the bed seen through it (rubble in a pothole would catch it: pale shards)
				float toSurface = camera_vector.z < -4 ? saturate((camera_vector.z + clamp(waterDepth, 0, 60) * waterMask) / camera_vector.z) : 1;
				float3 viewPos = mul(float4(camera_vector * toSurface, 0.0), TESR_ViewTransform).xyz; // same transform as reflView, so both live in one space
			float3 rayDir = normalize(reflView);

			if (trace == 0 && TESR_WetWorldTint.w > 2.5) rayDir = normalize(viewPos); // debug 3: march straight through the surface: must hit everywhere (checks the depth compare)
			float rayLen = min(TESR_WetWorldRay.x > 0 ? TESR_WetWorldRay.x : 15000.0, farZ * 0.5); // High = about 200 m: the street, buildings and the near hills
			int steps = trace == 0 && TESR_WetWorldTint.w > 3.5 ? 0 : (int)clamp(TESR_WetWorldCoeffs.w, 4, 32);
			[branch] if (trace == 0 && TESR_WetWorldTint.w > 3.5) { // debug 4: does viewPos project back onto its own pixel, and is viewPos.z the depth? black = yes
				float2 puv = projectPosition(viewPos).xy;
				skyReflection = float3(abs(puv - IN.UVCoord) * 30, abs(viewPos.z - depth) / depth * 30);
			}
			float tPrev = 0, tHit = -1;
			float2 blockedUV = -1; // first screen point where the ray went behind something
			float reason = 0; // debug: 1 ray start behind the near plane, 2 left the screen, 3 passed behind sky, 0 ran out of steps
			// No break statements: the old D3DX9 compiler used for the effects gets loops with breaks wrong, so a flag stops the march.
			bool marching = true;
			if (trace == 2) {
				// the compute result of this pixel's half-res texel (bound in place of the pyramid): distances along the
				// flat water ray, taken along this pixel's rippled ray
				float2 full = 1.0 / TESR_ReciprocalResolution.xy;
				float2 at = (floor(floor(IN.UVCoord * full) * 0.5) + 0.5) / floor((full + 1.5) * 0.5);
				float4 traced = tex2Dlod(TESR_HiZBuffer, float4(at, 0, 0));
				tHit = traced.x; tPrev = traced.y;
				if (traced.z > 0) blockedUV = projectPosition(viewPos + rayDir * traced.z).xy;
			}
			else if (trace == 1) {
				float2 found = TraceHiZ(viewPos, rayDir, rayLen, (int)TESR_WetWorldRay.z, blockedUV);
				tHit = found.x; tPrev = found.y;
			}
			else {
				[loop] for (int i = 1; i <= 32; i++) {
					[branch] if (marching && i <= steps) {
						float f = i / (float)steps;
						float t = rayLen * f * f; // small steps near the surface, long ones far away
						float3 sp = viewPos + rayDir * t;
						float2 suv = projectPosition(sp).xy;
						if (sp.z < nearZ) { reason = 1; marching = false; }
						else if (suv.x < 0 || suv.x > 1 || suv.y < 0 || suv.y > 1) { reason = 2; marching = false; }
						else {
							float sceneZ = readDepthLod(suv);
							float behind = sp.z - sceneZ;
							if (behind > 0 && behind < max(8.0, sceneZ * 0.05) + (t - tPrev) * 0.5) { tHit = t; marching = false; }
							else if (sceneZ >= farZ * 0.9961 && behind > 0) { reason = 3; marching = false; } // behind sky only: nothing to hit
							else {
								if (behind > 0 && blockedUV.x < 0) blockedUV = suv;
								tPrev = t;
							}
						}
					}
				}
			}
			// A ray that went behind something and finds no clean hit would fall back to the bright sky: pale blocks in a puddle
			// that should mirror a dark wall. Use what blocked it instead (a hit below is blended over this).
			[branch] if (blockedUV.x >= 0) {
				float2 bedge = saturate(min(blockedUV, 1 - blockedUV) * 10);
				float viewmodelAtBlock = tex2Dlod(TESR_DepthBufferViewModel, float4(blockedUV, 0, 0)).x;
				float blockedFade = bedge.x * bedge.y * !((TESR_DepthConstants.z == 0 && viewmodelAtBlock < 0.9) || (TESR_DepthConstants.z > 0 && viewmodelAtBlock > 0.01));
				skyReflection = lerp(skyReflection, linearize(tex2Dlod(TESR_ReflectionSource, float4(blockedUV, 0, 0)).rgb), blockedFade);
			}
			[branch] if (tHit > 0) {
				// refine the hit between tPrev and tHit
				float lo = tPrev, hi = tHit;
				[unroll] for (int r = 0; r < 4; r++) {
					float mid = 0.5 * (lo + hi);
					float3 mp = viewPos + rayDir * mid;
					float sz = readDepthLod(projectPosition(mp).xy);
					if (mp.z > sz) hi = mid; else lo = mid;
				}
				float3 hp = viewPos + rayDir * hi;
				float2 huv = projectPosition(hp).xy;
				float hz = readDepthLod(huv);
				float2 hedge = saturate(min(huv, 1 - huv) * 10);
				float hitFade = hedge.x * hedge.y * (1 - saturate(hi / rayLen)) * (hz < farZ * 0.9961);
				// the weapon and hands are in the frame colour but not in the world depth: never reflect them
				float viewmodelAtHit = tex2Dlod(TESR_DepthBufferViewModel, float4(huv, 0, 0)).x;
				hitFade *= !((TESR_DepthConstants.z == 0 && viewmodelAtHit < 0.9) || (TESR_DepthConstants.z > 0 && viewmodelAtHit > 0.01));
				// a real hit ends ON the surface. A ray that only passed behind a nearer object (a pole, a kerb edge) is still far
				// from it after refining: taking that colour drew blocky ghost images next to foreground things.
				hitFade *= 1 - smoothstep(1.0, 2.0, abs((viewPos + rayDir * hi).z - hz) / (max(8.0, hz * 0.02) + (tHit - tPrev) * 0.125));
				float3 hitColor = linearize(tex2Dlod(TESR_ReflectionSource, float4(huv, 0, 0)).rgb);
				skyReflection = lerp(skyReflection, hitColor, hitFade);
				if (trace == 0 && TESR_WetWorldTint.w > 1.5) skyReflection = float3(1, 0, 1) * 0.5; // debug: ray hit
			}
			else if (trace == 0 && TESR_WetWorldTint.w > 1.5 && TESR_WetWorldTint.w < 3.5) skyReflection = reason == 1 ? float3(0, 0, 1) : reason == 2 ? float3(1, 0, 0) : reason == 3 ? float3(1, 1, 0) : float3(0, 0.5, 0); // debug: miss (blue near plane, red off screen, yellow behind sky, green ran out of steps)
		}
	}
	float reflectStrength = TESR_WetWorldCoeffs.z > 0 ? TESR_WetWorldCoeffs.z : 1.0;
	puddleColor = lerp(puddleColor, skyReflection, saturate(fresnel * reflectMask * reflectStrength));
	puddleColor = lerp(puddleColor, skyReflection, stepCrest * 0.1); // the ring crests catch some sky, so they show looking down too
	// damp ground (not under water): real wet asphalt shows no mirror image, only a soft sheen at grazing angles, brighter toward
	// the light. So: the plain sky colour well above the horizon (nothing from the frame, no ripples), at grazing angles only.
	float3 softDir = reflect(eyeDirection, normal);
	float softSun = pows(compress(dot(softDir, TESR_SunPosition.xyz)), SUNINFLUENCE);
	float softUp = max(softDir.z, 0.3);
	float3 softSky = GetSkyColor(softUp, 1 - softUp, sunHeight, softSun, TESR_SkyData.z, TESR_SkyColor.rgb, TESR_SkyLowColor.rgb, TESR_HorizonColor.rgb, TESR_SunColor.rgb);
	float grazing = pow(1 - saturate(dot(normal, -eyeDirection)), 4);
	puddleColor = lerp(puddleColor, softSky, saturate(grazing * wetness * (1 - waterMask) * TESR_WetWorldWet.w * 2 * reflectStrength));
	float4 color = float4(puddleColor, 1);
	// color.rgb += specular * specularMask * 1000;
	// the BRDF is already radiance per unit light: no x10-50 sun-height boost (that and N.V = 0 made the white blowout)
	color.rgb += specular * max(waterMask, wetness * 0.2); // glints: full in water, faint on damp ground
	
	color = delinearize(color);
    return float4(lerp(baseColor.rgb, color.rgb, LODfade), 1); // fade out puddles
}


// technique 0: puddle water levels in ortho space (rendered by WetWorldEffect::UpdateMask into its own targets)
technique MaskTechnique
{
	pass
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 LevelFirst();
	}
	pass
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 LevelPass(float2(0.0f, 1.0f), false, false);
	}
	pass
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 LevelPass(float2(1.0f, 0.0f), true, false);
	}
	pass
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 LevelPass(float2(0.0f, 1.0f), true, true);
	}
}

// technique 1: shading of the scene
technique WetTechnique
{
	pass
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 Wet(0);
	}
}

// technique 2: the Hi-Z pyramid (WetWorldEffect::BuildHiZ)
technique HiZTechnique
{
	pass
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 HiZFirst();
	}
	pass
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 HiZDown();
	}
}

// technique 3: the reflection source for ReflectionLit
technique LitSourceTechnique
{
	pass
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 LitSource();
	}
}

// technique 4: the shading of technique 1 with the Hi-Z march (ReflectionTrace 1)
technique WetHiZTechnique
{
	pass
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 Wet(1);
	}
}

// technique 5: the shading of technique 1 with the ray already traced in compute (SsrCompute, our DXVK build)
technique WetTracedTechnique
{
	pass
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 Wet(2);
	}
}

// technique 6: the water levels of the hollows (WetWorldEffect::FloodMask, after technique 0)
technique FloodTechnique
{
	pass
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 FloodFirst();
		MinFilter[0] = POINT;
		MagFilter[0] = POINT;
	}
	pass
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 FloodStep();
		MinFilter[0] = POINT;
		MagFilter[0] = POINT;
	}
	pass
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 FloodLast();
		ColorWriteEnable = RED;
		MinFilter[0] = POINT;
		MagFilter[0] = POINT;
	}
}
