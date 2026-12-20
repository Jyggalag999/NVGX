// Image space shadows shader for Oblivion Reloaded

float4x4 TESR_WorldViewProjectionTransform;
float4x4 TESR_ShadowCameraToLightTransformNear;
float4x4 TESR_ShadowCameraToLightTransformMiddle;
float4x4 TESR_ShadowCameraToLightTransformFar;
float4x4 TESR_ShadowCameraToLightTransformLod;
float4 TESR_ReciprocalResolution;
float4 TESR_SmoothedSunDir;
float4 TESR_ViewSpaceLightDir;
float4 TESR_ShadowData; // x: quality, y: darkness, z: texel size
float4 TESR_ShadowFormatData; // x: mode, y: format bits per pixels
float4 TESR_ShadowScreenSpaceData; // x: Enabled, y: blurRadius, z: renderDistance, w: intensity
float4 TESR_SunAmbient;
float4 TESR_ShadowFade; // x: sunset attenuation, y: shadows maps active, z: point lights shadows active
float4 TESR_ShadowForwardData; // y: 1 = TESR_ForwardMarkBuffer is valid this frame (forward sun shadows)
float4 TESR_ShadowNearCenter; // x,y,z: center (world space), w: radius
float4 TESR_ShadowMiddleCenter; // x,y,z: center (world space), w: radius
float4 TESR_ShadowFarCenter; // x,y,z: center (world space), w: radius
float4 TESR_ShadowLodCenter; // x,y,z: center (world space), w: radius
float4 TESR_SunDirection;
float4 TESR_CloudsShape; // x: cloud base (m)
float4 TESR_CloudsShadow; // x: cloud shadow strength (0 = off), y: map range (m), z: map size
float4 TESR_ContactData; // x: 1 = Bend contact march (0 = old march), y: samples, z: ray length, w: surface thickness (of depth)
float4 TESR_ContactData2; // x: hard samples, y: fade samples, z: TAA frame index, w: debug view
float4 TESR_WaterSettings; // x: height of the water the camera faces, z: 1 = camera underwater
float4 TESR_WaterShadowSink; // x: 1 = shadows sink into the water, y: how much of a shadow reaches the water's body, z: depth they are seen at (units)

sampler2D TESR_DepthBuffer : register(s0) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_ShadowAtlas : register(s1) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_NormalsBuffer : register(s2) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_PointShadowBuffer : register(s3)  = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_NoiseSampler : register(s4) < string ResourceName = "Effects\bluenoise256.dds"; > = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_CloudShadow : register(s5) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; };
sampler2D TESR_DepthBufferViewModel : register(s6) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
// forward mark (Shaders/Includes/ForwardShadow.hlsl): r = camera distance of the pixel a forward shader drew (0 = none), g = its sun share
sampler2D TESR_ForwardMarkBuffer : register(s7) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };

// the same depth texture as TESR_DepthBuffer, unfiltered, for the contact march
sampler2D TESR_DepthBufferPoint : register(s8) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };

// the light mask Core/Compute/Contact.comp marched this frame (techniques 2 and 3, our DXVK build)
sampler2D TESR_ContactLight : register(s9) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };

// the march's result after DxvkExt::DepthBlur (techniques 4 and 5, our DXVK build)
sampler2D TESR_SunBlurred : register(s10) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; };

#define SSS_STEPNUM 5

// First-person weapon/arms: their reconstructed position sits inside the (hidden) third-person player body, which is
// drawn into the sun shadow maps, so the body shadowed the weapon. Sample the maps this far towards the sun instead,
// past the body. Screen-space shadows are skipped on the weapon (it self-shadowed heavily at that range).
static const float ViewModelSunOffset = 80.0f;

bool isViewModel(float2 uv)
{
	return tex2Dlod(TESR_DepthBufferViewModel, float4(uv, 0.0f, 0.0f)).x > 0.0f;
}

static const float DARKNESS = 1-TESR_ShadowData.y;
static const float SSS_DIST = 2000;
static const float SSS_THICKNESS = 20;
static const float SSS_MAXDEPTH = TESR_ShadowScreenSpaceData.z * TESR_ShadowScreenSpaceData.x;

static const float Mode = TESR_ShadowFormatData.x;
static const float FormatBits = TESR_ShadowFormatData.y;

static const float NormalBias = 1.0f;

struct VSOUT
{
	float4 vertPos : POSITION;
	float4 normal : TEXCOORD1;
	float2 UVCoord : TEXCOORD0;
};

struct VSIN
{
	float4 vertPos : POSITION0;
	float2 UVCoord : TEXCOORD0;
};

#include "Includes/Helpers.hlsl"
#include "Includes/Depth.hlsl"
#include "Includes/Shadows.hlsl"
#include "Includes/Normals.hlsl"
#include "Includes/BlurDepth.hlsl"
// the water plane list from a texture (s11, after every other sampler: effect samplers bind by declaration order): as 17
// constants it pushed this effect past ps_3_0's 224 registers
#define WATER_PLANE_MAP_REGISTER s11
#include "Includes/WaterPlanes.hlsl"


VSOUT FrameVS(VSIN IN)
{
	VSOUT OUT = (VSOUT)0.0f;
	OUT.vertPos = IN.vertPos;
	OUT.UVCoord = IN.UVCoord;
	return OUT;
}

float4 ScreenCoordToTexCoord(float4 coord){
	// apply perspective (perspective division) and convert from -1/1 to range to 0/1 (shadowMap range);
	coord.xyz /= coord.w;
	coord.x = coord.x * 0.5f + 0.5f;
	coord.y = coord.y * -0.5f + 0.5f;

	return coord;
}

// gx, gy: screen derivatives of the sample position (taken outside any branch, so the lookup can sit in one). The cascades
// are orthographic, so the atlas derivatives are the same as tex2D's own.
float GetLightAmountValue(float4x4 lightTransform, float4 coord, float3 gx, float3 gy, float offsetX, float offsetY, float bias, float bleedReduction) {
    float4 LightSpaceCoord = ScreenCoordToTexCoord(mul(coord, lightTransform));
	
	// Offset to the correct position in the atlas.
    LightSpaceCoord.xy *= 0.5;
    LightSpaceCoord.x += offsetX;
    LightSpaceCoord.y += offsetY;
	
    const float2 toAtlas = float2(0.25f, -0.25f);
    float2 uvx = mul(float4(gx, 0.0f), lightTransform).xy * toAtlas;
    float2 uvy = mul(float4(gy, 0.0f), lightTransform).xy * toAtlas;
    float4 shadowBufferValue = tex2Dgrad(TESR_ShadowAtlas, LightSpaceCoord.xy, uvx, uvy);
	
    float shadow;
	
	[branch]
    if (Mode == 0.0f)
        shadow = GetLightAmountValueVSM(shadowBufferValue.xy, LightSpaceCoord.z, bias, bleedReduction);
    else if (Mode == 1.0f)
        shadow = GetLightAmountValueEVSM2(shadowBufferValue.xy, LightSpaceCoord.z, bias, bleedReduction, FormatBits);
	else
        shadow = GetLightAmountValueEVSM4(shadowBufferValue, LightSpaceCoord.z, bias, bleedReduction, FormatBits);
	
    return shadow;
}

// normal-offset sample position for GetLightAmount
float4 ShadowSamplePosition(float4 positionWS, float3 normal)
{
    float NdotL = dot(normal, TESR_SmoothedSunDir.xyz);
    float offsetScale = saturate(1 - NdotL);
    float3 normalOffset = offsetScale * NormalBias * normal;
    return float4(positionWS.xyz + normalOffset.xyz, 1.0f);
}

float GetLightAmount(float4 positionWS, float4 samplePos, float3 gx, float3 gy)
{
	
    const float bias = Mode == 0.0f ? 0.00001f : 0.01f;
	
    const float blend = 0.9f;
	
	float4 shadows = {
        GetLightAmountValue(TESR_ShadowCameraToLightTransformNear, samplePos, gx, gy, 0.0, 0.0, bias, 0.1f),
		GetLightAmountValue(TESR_ShadowCameraToLightTransformMiddle, samplePos, gx, gy, 0.5, 0.0, bias, 0.2f),
		GetLightAmountValue(TESR_ShadowCameraToLightTransformFar, samplePos, gx, gy, 0.0, 0.5, bias, 0.6f),
		GetLightAmountValue(TESR_ShadowCameraToLightTransformLod, samplePos, gx, gy, 0.5, 0.5, bias, 0.8f),
    };
	
    float4 distances = {
        length(positionWS.xyz - TESR_ShadowNearCenter.xyz),
		length(positionWS.xyz - TESR_ShadowMiddleCenter.xyz),
		length(positionWS.xyz - TESR_ShadowFarCenter.xyz),
		length(positionWS.xyz - TESR_ShadowLodCenter.xyz),
    };
	
    if (distances.x < TESR_ShadowNearCenter.w) {
        if (distances.x < TESR_ShadowNearCenter.w * blend)
            return shadows.x;
		
        return lerp(shadows.x, shadows.y, smoothstep(TESR_ShadowNearCenter.w * blend, TESR_ShadowNearCenter.w, distances.x));
    }
    else if (distances.y < TESR_ShadowMiddleCenter.w) {
        if (distances.y < TESR_ShadowMiddleCenter.w * blend)
            return shadows.y;
		
        return lerp(shadows.y, shadows.z, smoothstep(TESR_ShadowMiddleCenter.w * blend, TESR_ShadowMiddleCenter.w, distances.y));
    }
    else if (distances.z < TESR_ShadowFarCenter.w) {
        if (distances.z < TESR_ShadowFarCenter.w * blend)
            return shadows.z;
		
        return lerp(shadows.z, shadows.w, smoothstep(TESR_ShadowFarCenter.w * blend, TESR_ShadowFarCenter.w, distances.z));
    }
    else if (distances.w < TESR_ShadowLodCenter.w) {
        if (distances.w < TESR_ShadowLodCenter.w * blend)
            return shadows.w;
		
        return lerp(shadows.w, 1.0f, smoothstep(TESR_ShadowLodCenter.w * blend, TESR_ShadowLodCenter.w, distances.w));
    }
    else {
        return 1.0f;
    }
}

// returns a semi random float3 between 0 and 1 based on the given seed. (blue noise)
// tailored to return a different value for each uv coord of the screen.
float3 random(float2 seed)
{
	return tex2Dlod(TESR_NoiseSampler, float4((seed/256 + 0.5) / TESR_ReciprocalResolution.xy, 0.0f, 0.0f)).xyz;
}

// Core/Compute/Contact.comp repeats this march's test: change both together.
// Contact shadows after Bend Studio (Aldridge, Days Gone): a short ray towards the sun, walked in evenly spaced screen
// steps, its depth interpolated as 1/z. The first samples give a hard shadow; the rest are collected in four interleaved
// groups (partial coverage reads as a soft edge) and fade out towards the end of the ray. A surface counts as a thin slab,
// its thickness relative to its depth, so the test behaves the same near and far. Returns the light left (1 = lit).
float ContactShadow(float2 uv, float3 pos)
{
	float samples = TESR_ContactData.y;
	float3 light = normalize(TESR_ViewSpaceLightDir.xyz);
	float3 end = pos + light * (TESR_ContactData.z * (1.0f + pos.z / 2000.0f)); // a longer ray far away, or it shrinks to nothing
	float minZ = nearZ * 1.01f;
	if (end.z < minZ) end = lerp(pos, end, saturate((pos.z - minZ) / max(pos.z - end.z, 0.001f)));

	float2 delta = projectPosition(end).xy - uv;
	float lengthPx = length(delta / TESR_ReciprocalResolution.xy);
	float occlusion = 0.0f;

	[branch] if (lengthPx >= 1.0f) {
		// clip the line to the screen, and cap it in pixels so the steps stay a few pixels apart close to the camera
		float2 toEdge = (delta > 0.0f ? 1.0f - uv : uv) / max(abs(delta), 0.000001f);
		float maxPx = samples * 4.0f / (TESR_ReciprocalResolution.y * 1080.0f);
		float tEnd = min(min(1.0f, maxPx / lengthPx), min(toEdge.x, toEdge.y));
		float dt = max(tEnd / (samples + 1.0f), 1.0f / lengthPx);

		float jitter = tex2Dlod(TESR_NoiseSampler, float4(uv / TESR_ReciprocalResolution.xy / 256.0f, 0.0f, 0.0f)).r;
		jitter = frac(jitter + TESR_ContactData2.z * 0.618034f); // moves every frame under TAA

		float invStart = 1.0f / pos.z;
		float invEnd = 1.0f / end.z;
		float hard = 0.0f;
		float4 soft = 0.0f;

		// four samples at a time, so their depth fetches overlap. Sample i of a group belongs to the i-th soft group.
		[loop]
		for (float g = 0.0f; g < samples; g += 4.0f) {
			float4 i = g + float4(1.0f, 2.0f, 3.0f, 4.0f);
			float4 t = (i + jitter) * dt; // starts one step out: no self-shadow from the pixel itself
			if (t.x > tEnd) break;
			float4 x = uv.x + delta.x * t;
			float4 y = uv.y + delta.y * t;
			float4 sceneZ = float4(
				tex2Dlod(TESR_DepthBufferPoint, float4(x.x, y.x, 0.0f, 0.0f)).x,
				tex2Dlod(TESR_DepthBufferPoint, float4(x.y, y.y, 0.0f, 0.0f)).x,
				tex2Dlod(TESR_DepthBufferPoint, float4(x.z, y.z, 0.0f, 0.0f)).x,
				tex2Dlod(TESR_DepthBufferPoint, float4(x.w, y.w, 0.0f, 0.0f)).x) * farZ;
			float4 behind = 1.0f / lerp(invStart, invEnd, t) - sceneZ;
			float4 thickness = TESR_ContactData.w * sceneZ;
			float4 hit = (behind > sceneZ * 0.0005f) * saturate((thickness - behind) / (thickness * 0.25f));
			hit *= (t <= tEnd) * (i <= samples);
			hit *= saturate(min(min(x, 1.0f - x), min(y, 1.0f - y)) * 20.0f);
			[unroll] for (int k = 0; k < 4; k++) {
				// the weapon casts no screen-space shadow onto the world (halos)
				[branch] if (hit[k] > 0.0f) { if (isViewModel(float2(x[k], y[k]))) hit[k] = 0.0f; }
			}
			float4 first = i <= TESR_ContactData2.x;
			float4 near = hit * first;
			hard = max(hard, max(max(near.x, near.y), max(near.z, near.w)));
			float4 fade = saturate((samples - i + 1.0f) / max(TESR_ContactData2.y, 1.0f));
			soft = max(soft, hit * fade * (1.0f - first));
		}
		occlusion = max(hard, dot(soft, 0.25f));
	}

	return 1.0f - occlusion;
}

float4 ScreenSpaceShadow(VSOUT IN) : COLOR0
{	
	// calculates wether a point is in shadow based on screen depth
	float2 uv = IN.UVCoord;
	// clip((uv < 0.5) - 1);
	// uv *= 2;

    float4 color = tex2D(TESR_PointShadowBuffer, IN.UVCoord);
	if (!TESR_ShadowScreenSpaceData.x) return float4(1.0, color.g, 0, 1); // skip is screenspace shadows are disabled
	if (isViewModel(uv)) return float4(1.0, color.g, 0, 1); // no screen-space shadows on the first-person model

	float3 pos = reconstructPosition(uv);// + expand(random3); 

	float bias = 0.01;
	if (pos.z > SSS_MAXDEPTH) return float4(1.0, color.g, 0, 1); // early out for pixels further away than the max render distance

	// DebugView 1: the old march on the left half of the screen, the contact march on the right
	bool contact = TESR_ContactData.x > 0.5f && !(TESR_ContactData2.w > 0.5f && TESR_ContactData2.w < 1.5f && uv.x < 0.5f);
	[branch] if (contact) {
		if (pos.z < farZ * 0.9961f) // not the sky
			color.r = lerp(ContactShadow(uv, pos), 1.0f, smoothstep(SSS_MAXDEPTH * 0.8, SSS_MAXDEPTH, pos.z));
		else
			color.r = 1.0f;
		return color;
	}
	
    float3 random3 = random(uv);
    float rand = lerp(min(0.8f, pos.z / SSS_MAXDEPTH), 1.0f, random3.r); // some noise to vary the ray length

	// scale the step with distance, and randomize length
	float depth = length(toWorld(uv) * readDepthLod(uv)) / farZ;
	float3 step = pows(depth, 0.6) * (SSS_DIST / SSS_STEPNUM) * TESR_ViewSpaceLightDir.xyz * rand;
	float thickness = pows(depth, 0.6) * SSS_THICKNESS;

	float occlusion = 0.0;
	float total = 0;

	// Doing two steps at once to optimize the depth march
	[unroll]
	for (float i = 1; i < SSS_STEPNUM; i+=2){
		float step1 = i;
		float step2 = i + 1;

		float3 pos1 = pos + step1 * step; // we move to the light with bigger steps each time
		float3 pos2 = pos1 + step2 * step; // we move to the light with bigger steps each time
		
		// if (screen_pos.x > 0 && screen_pos.x < 1.0 && screen_pos.y > 0 && screen_pos.y <1){
		float2 depth = {pos1.z, pos2.z};
		float2 depthCompare = {
			readDepthLod(projectPosition(pos1).xy),
			readDepthLod(projectPosition(pos2).xy),
		};

		float2 depthDelta = depth - depthCompare;

		occlusion += (depthDelta.x > bias && depthDelta.x < SSS_THICKNESS)/step1; // in Shadow
		occlusion += (depthDelta.y > bias && depthDelta.y < SSS_THICKNESS)/step2; // in Shadow
		pos = pos2; 
		total += 1/step1 + 1/step2; // weight samples inversely with distance
	}

    occlusion = pows(occlusion / total, 0.3); // get an average shading based on total weights
	

    // save result of SSS in red channel, and fade contribution with distance
    color.r = lerp(1.0f - occlusion, 1.0, smoothstep(SSS_MAXDEPTH * 0.8, SSS_MAXDEPTH, pos.z));
    return color;
}

// ScreenSpaceShadow with the march already done: the same early outs and distance fade around the compute mask.
float4 ContactApply(VSOUT IN) : COLOR0
{
	float2 uv = IN.UVCoord;
	float4 color = tex2D(TESR_PointShadowBuffer, uv);
	if (!TESR_ShadowScreenSpaceData.x || isViewModel(uv)) return float4(1.0, color.g, 0, 1);
	float depth = readDepthLod(uv);
	if (depth > SSS_MAXDEPTH) return float4(1.0, color.g, 0, 1);
	color.r = depth < farZ * 0.9961f ? lerp(tex2Dlod(TESR_ContactLight, float4(uv, 0.0f, 0.0f)).r, 1.0f, smoothstep(SSS_MAXDEPTH * 0.8, SSS_MAXDEPTH, depth)) : 1.0f;
	return color;
}

// UNOFFICIAL cloud shadows: sunlight let through by the volumetric clouds at a world point (game units, absolute: the map's
// centre is the camera's absolute position); the map is the one VolumetricClouds.fx.hlsl ShadowMap draws (same centre and
// light). 1 outside the map (faded in over its last tenth) and above the cloud base.
float CloudShadowAt(float3 worldPos)
{
	float range = max(TESR_CloudsShadow.y, 1000.0);
	float texel = range / max(TESR_CloudsShadow.z, 256.0);
	float2 centre = floor(TESR_CameraPosition.xy / 70.0 / texel) * texel;
	float3 light = normalize(TESR_SunDirection.xyz);
	light.z = max(light.z, 0.25);
	light = normalize(light);
	float3 world = worldPos / 70.0;
	float2 q = world.xy + light.xy * ((TESR_CloudsShape.x - world.z) / light.z);
	float2 suv = (q - centre) / range + 0.5;
	float2 edge = min(suv, 1.0 - suv);
	float inside = saturate(min(edge.x, edge.y) * 10.0) * saturate((TESR_CloudsShape.x - world.z) / 50.0);
	return lerp(1.0, tex2Dlod(TESR_CloudShadow, float4(suv, 0, 0)).r, inside);
}

// Shadows on water (TESR_WaterShadowSink). The surface itself takes no shadow: what it mirrors is lit as it is (a shadow
// does not darken the sky's reflection), and the sun's light goes into the water. So a shadow only shows on the light
// that comes up from below, the share the surface lets through (1 - Fresnel), and it falls where that light was: on the
// bed and in the water under the surface, each point shadowed where its sunlight crossed the surface (bent by refraction).
// rel: camera-relative surface point. gx, gy: screen derivatives of it (taken outside any branch).
float WaterFresnel(float3 rel)
{
	return 0.02f + 0.98f * pow(max(1.0f - saturate(-normalize(rel).z), 1e-5f), 5.0f);
}

// jitter: 0..1 blue noise for this pixel: spreads the depths a little, for a softer shadow under water.
// All the lookups go through one real loop: each inlined GetLightAmount brings its own set of precomputed shadow-format
// constants, and five copies overflowed ps_3_0's 224 constant registers.
float WaterShadow(float3 rel, float3 gx, float3 gy, float jitter)
{
	const float3 up = float3(0.0f, 0.0f, 1.0f);
	float3 view = normalize(rel);
	float3 down = refract(view, up, 0.75f);							// the line of sight, under the surface
	float3 sunIn = refract(-normalize(TESR_SmoothedSunDir.xyz), up, 0.75f);	// sunlight, under the surface
	float3 toEntry = -sunIn / max(-sunIn.z, 0.2f);					// from a point under water back to where its sunlight came in, per unit of depth
	float3 alongView = down / max(-down.z, 0.2f);
	float through = (1.0f - WaterFresnel(rel)) * saturate(TESR_WaterShadowSink.y);
	// the sun's glint off the surface is the one reflected thing a shadow does put out
	float3 sun = normalize(TESR_SmoothedSunDir.xyz);
	float glint = saturate(pow(saturate(dot(reflect(view, up), sun)) + 1e-5f, 300.0f) * 4.0f) * (1.0f - through);

	// steps 0-2: three depths along the line of sight, the nearer counting more (light from deeper is dimmed by the water);
	// step 3: the surface itself, for the glint (only when there is one)
	float lit = 0.0f, litSurface = 1.0f;
	const int steps = glint > 0.01f ? 4 : 3;
	[loop] for (int i = 0; i < steps; i++) {
		float depth = i < 3 ? TESR_WaterShadowSink.z * (0.35f + 0.65f * i + 0.5f * jitter) : 0.0f;
		float4 p = float4(rel + (alongView + toEntry) * depth, 1.0f);
		float amount = GetLightAmount(p, p + float4(up * NormalBias, 0.0f), gx, gy);
		if (i < 3) lit += (0.5f - 0.15f * i) * amount;
		else litSurface = amount;
	}
	lit /= 1.05f;
	return saturate(1.0f - through * (1.0f - lit) - glint * (1.0f - litSurface));
}

// returns a shadow value from darkness setting value (full shadow) to 1 (full light)
float4 Shadow(VSOUT IN, uniform sampler2D mask) : COLOR0
{
	float2 uv = IN.UVCoord;

    float viewDepth;
    float4 worldPos = reconstructWorldPosition(uv, viewDepth);

	// Sample Screen Space shadows
	float4 Shadow = tex2D(mask, IN.UVCoord);
    Shadow = pow(Shadow, TESR_ShadowScreenSpaceData.w);
	// ContactShadow DebugView: only the screen-space mask (no shadow maps, no clouds)
	[branch] if (TESR_ContactData2.w > 0.5f) {
		if (TESR_ContactData2.w < 1.5f && abs(uv.x - 0.5f) < TESR_ReciprocalResolution.x) return float4(0.0f, 0.0f, 0.0f, 1.0f); // divider
		return float4(Shadow.r, 0.0f, 0.0f, 1.0f);
	}
	float cloud = 1.0;
	// reconstructWorldPosition is relative to the camera (the view matrix has no translation): add the camera for the map.
	// Not on the sky: its far-plane points under a cloud would take the cloud's shadow (a dark column in the sky).
	// ReflectionDebug 3: only the raw cloud shadow (no strength, no shadow maps); 4: a black/white world checker of 4 m squares
	// (not using the map: shows whether this pass reaches the screen at all and whether the positions are world-locked)
	// ReflectionDebug 5: the normal result with the point light term (g) shown: dark where g is high
	[branch] if (TESR_CloudsShadow.w > 4.5 && TESR_CloudsShadow.w < 5.5) return float4(1.0 - saturate(Shadow.g), 0.0, 0.0, 1.0);
	[branch] if (TESR_CloudsShadow.w > 2.5 && TESR_CloudsShadow.w < 4.5) {
		float3 world = (worldPos.xyz + TESR_CameraPosition.xyz);
		float value = 1.0;
		if (viewDepth < farZ * 0.9961) {
			if (TESR_CloudsShadow.w < 3.5) value = CloudShadowAt(world);
			else {
				float2 cell = floor(world.xy / 280.0);
				value = frac((cell.x + cell.y) * 0.5) < 0.25 ? 0.0 : 1.0;
			}
		}
		return float4(value, 0.0, 0.0, 1.0);
	}
	[branch] if (TESR_CloudsShadow.x > 0.0 && viewDepth < farZ * 0.9961)
		cloud = lerp(1.0, CloudShadowAt(worldPos.xyz + TESR_CameraPosition.xyz), TESR_CloudsShadow.x); // clouds dim the sunlight only
	if (!TESR_ShadowFade.y) { Shadow.r *= cloud; return Shadow; } // disable shadow maps if ShadowFade.y == 0 (setting for shadow map disabled)

	// water seen from above: the shadow sinks into it (WaterShadow); the screen-space march has no say on a mirror
	float3 waterGx = ddx(worldPos.xyz);
	float3 waterGy = ddy(worldPos.xyz);
	[branch] if (TESR_WaterShadowSink.x > 0.5f && TESR_WaterSettings.z < 0.5f && viewDepth < farZ * 0.9961f && worldPos.z < 0.0f) {
		if (GetWorldNormal(uv).z > 0.9f && OnWaterPlane(worldPos.xyz, max(viewDepth / farZ * 500.0f, 3.0f)) > 0.5f && !isViewModel(uv)) {
			Shadow.r = WaterShadow(worldPos.xyz, waterGx, waterGy, random(uv).x) * lerp(1.0f, cloud, 1.0f - WaterFresnel(worldPos.xyz));
			return Shadow;
		}
	}

	// Sample shadows from shadowmaps
	// forward sun shadows ("sun share"): where the visible surface's mark matches the depth here, its shader said how much
	// of its light is sunlight (mark.g), and only that share is shadowed. A tree, skin, grass or anything drawn in front
	// later does not match and is shadowed whole, as before.
	float sunShare = 1.0f;
	[branch] if (TESR_ShadowForwardData.y > 0.5f) {
		float2 mark = tex2Dlod(TESR_ForwardMarkBuffer, float4(uv, 0.0f, 0.0f)).rg;
		float distance = length(worldPos.xyz);
		bool matched = mark.r > 0.0f && abs(mark.r - distance) < distance * 0.002f + 2.0f;
		if (matched) sunShare = saturate(mark.g);
		[branch] if (TESR_CloudsShadow.w > 5.5) return float4(matched ? sunShare : 0.0f, 0.0f, 0.0f, 1.0f);	// ReflectionDebug 6: the sun share on matched pixels, 0 elsewhere
	}
	if (isViewModel(uv)) worldPos.xyz += TESR_SmoothedSunDir.xyz * ViewModelSunOffset; // step out of the player's own body
	float3 normal = GetWorldNormal(uv);
	float4 samplePos = ShadowSamplePosition(worldPos, normal);
	float3 gx = ddx(samplePos.xyz);
	float3 gy = ddy(samplePos.xyz);
	float sunShadows = 1.0f - sunShare * (1.0f - GetLightAmount(worldPos, samplePos, gx, gy));

	Shadow.r = min(Shadow.r, sunShadows) * cloud; // get the darkest between Screenspace & Sun shadows

	return Shadow;
}


technique {

	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 ScreenSpaceShadow();
	}

	pass {
		VertexShader = compile vs_3_0 FrameVS();
	 	PixelShader = compile ps_3_0 DepthBlur(TESR_PointShadowBuffer, OffsetMaskH, TESR_ShadowScreenSpaceData.y, 3500, SSS_MAXDEPTH);
	}

	pass {
		VertexShader = compile vs_3_0 FrameVS();
	 	PixelShader = compile ps_3_0 DepthBlur(TESR_PointShadowBuffer, OffsetMaskV, TESR_ShadowScreenSpaceData.y, 3500, SSS_MAXDEPTH);
	}

    pass {
        VertexShader = compile vs_3_0 FrameVS();
        PixelShader = compile ps_3_0 Shadow(TESR_PointShadowBuffer);
    }

}

// The contact march without the blur: under TAA its noise moves every frame and TAA averages it.
technique {

	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 ScreenSpaceShadow();
	}

	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 Shadow(TESR_PointShadowBuffer);
	}

}

// Techniques 2 and 3: techniques 0 and 1 with the contact march done in compute.
technique {

	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 ContactApply();
	}

	pass {
		VertexShader = compile vs_3_0 FrameVS();
	 	PixelShader = compile ps_3_0 DepthBlur(TESR_PointShadowBuffer, OffsetMaskH, TESR_ShadowScreenSpaceData.y, 3500, SSS_MAXDEPTH);
	}

	pass {
		VertexShader = compile vs_3_0 FrameVS();
	 	PixelShader = compile ps_3_0 DepthBlur(TESR_PointShadowBuffer, OffsetMaskV, TESR_ShadowScreenSpaceData.y, 3500, SSS_MAXDEPTH);
	}

	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 Shadow(TESR_PointShadowBuffer);
	}

}

technique {

	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 ContactApply();
	}

	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 Shadow(TESR_PointShadowBuffer);
	}

}

// Techniques 4 and 5: techniques 0 and 2 with the blur done in compute between the two passes.
technique {

	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 ScreenSpaceShadow();
	}

	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 Shadow(TESR_SunBlurred);
	}

}

technique {

	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 ContactApply();
	}

	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 Shadow(TESR_SunBlurred);
	}

}
