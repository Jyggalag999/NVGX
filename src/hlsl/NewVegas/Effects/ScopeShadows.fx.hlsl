// Sun shadows over a picture-in-picture scope's own picture (effects/ScopeShadows.cpp). The lookup is SunShadows.fx's and the
// darkening ShadowsExteriors.fx's: change them together. The cascades are relative to the main camera of the last frame,
// TESR_ScopeShadowOffset moves the scope's positions there. No point lights, no blur.

float4x4 TESR_ShadowCameraToLightTransformNear;
float4x4 TESR_ShadowCameraToLightTransformMiddle;
float4x4 TESR_ShadowCameraToLightTransformFar;
float4x4 TESR_ShadowCameraToLightTransformLod;
float4 TESR_ShadowNearCenter; // x,y,z: center, w: radius
float4 TESR_ShadowMiddleCenter;
float4 TESR_ShadowFarCenter;
float4 TESR_ShadowLodCenter;
float4x4 TESR_InvViewTransform;
float4 TESR_CameraData; // x: near, y: far (the scope's)
float4 TESR_CameraPosition; // the scope's
float4 TESR_SmoothedSunDir;
float4 TESR_ViewSpaceLightDir;
float4 TESR_SunDirection;
float4 TESR_SkyColor;
float4 TESR_ShadowData; // y: darkness
float4 TESR_ShadowFormatData; // x: mode, y: format bits per pixels
float4 TESR_ShadowScreenSpaceData; // x: Enabled, z: renderDistance, w: intensity
float4 TESR_ShadowFade; // x: sunset attenuation, y: shadows maps active
float4 TESR_ContactData; // x: 1 = contact march, y: samples, z: ray length, w: surface thickness (of depth)
float4 TESR_ContactData2; // x: hard samples, y: fade samples
float4 TESR_CloudsShape; // x: cloud base (m)
float4 TESR_CloudsShadow; // x: cloud shadow strength (0 = off), y: map range (m), z: map size
float4 TESR_ScopeShadowOffset; // xyz: scope camera - the cascades' camera, w: 1 = reversed depth
float4 TESR_ScopeShadowMainCamera; // the main camera of the last frame (centre of the cloud shadow map)
float4 TESR_ScopeShadowProjection; // xy: projection scale, zw: projection offset
float4 TESR_ScopeShadowSize; // xy: picture size / depth buffer size, zw: one pixel in uv

sampler2D TESR_ScopePicture : register(s0) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_ScopeDepth : register(s1) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_ShadowAtlas : register(s2) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; };
sampler2D TESR_CloudShadow : register(s3) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; };

static const float DARKNESS = max(0.0f, 1.0f - TESR_ShadowData.y);
static const float nearZ = TESR_CameraData.x;
static const float farZ = TESR_CameraData.y;
static const float CONTACT_MAXDEPTH = TESR_ShadowScreenSpaceData.z * TESR_ShadowScreenSpaceData.x;

#include "Includes/Helpers.hlsl"
#include "Includes/Shadows.hlsl"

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

// view space depth
float ViewDepth(float2 uv)
{
	float d = tex2Dlod(TESR_ScopeDepth, float4(uv * TESR_ScopeShadowSize.xy, 0.0f, 0.0f)).x;
	d = TESR_ScopeShadowOffset.w > 0.5f ? d : 1.0f - d;
	return nearZ * farZ / (nearZ + d * (farZ - nearZ));
}

float3 ViewPosition(float2 uv, float z)
{
	float2 clip = float2(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f);
	return float3((clip - TESR_ScopeShadowProjection.zw) / TESR_ScopeShadowProjection.xy * z, z);
}

float2 ProjectToUV(float3 pos)
{
	float2 clip = pos.xy / pos.z * TESR_ScopeShadowProjection.xy + TESR_ScopeShadowProjection.zw;
	return float2(clip.x * 0.5f + 0.5f, 0.5f - clip.y * 0.5f);
}

float CascadeLight(float4x4 lightTransform, float4 pos, float2 offset, float bleedReduction)
{
	float bias = TESR_ShadowFormatData.x == 0.0f ? 0.00001f : 0.01f;
	float4 coord = mul(pos, lightTransform);
	coord.xyz /= coord.w;
	float2 uv = (coord.xy * float2(0.5f, -0.5f) + 0.5f) * 0.5f + offset;
	float4 moments = tex2Dlod(TESR_ShadowAtlas, float4(uv, 0.0f, 0.0f));
	[branch]
	if (TESR_ShadowFormatData.x == 0.0f) return GetLightAmountValueVSM(moments.xy, coord.z, bias, bleedReduction);
	else if (TESR_ShadowFormatData.x == 1.0f) return GetLightAmountValueEVSM2(moments.xy, coord.z, bias, bleedReduction, TESR_ShadowFormatData.y);
	else return GetLightAmountValueEVSM4(moments, coord.z, bias, bleedReduction, TESR_ShadowFormatData.y);
}

// SunShadows.fx GetLightAmount: each cascade is a sphere, its last tenth blends into the next one, lit past the last one
float SunLight(float3 pos, float4 samplePos)
{
	float4 light = {
		CascadeLight(TESR_ShadowCameraToLightTransformNear, samplePos, float2(0.0f, 0.0f), 0.1f),
		CascadeLight(TESR_ShadowCameraToLightTransformMiddle, samplePos, float2(0.5f, 0.0f), 0.2f),
		CascadeLight(TESR_ShadowCameraToLightTransformFar, samplePos, float2(0.0f, 0.5f), 0.6f),
		CascadeLight(TESR_ShadowCameraToLightTransformLod, samplePos, float2(0.5f, 0.5f), 0.8f),
	};
	float4 radius = float4(TESR_ShadowNearCenter.w, TESR_ShadowMiddleCenter.w, TESR_ShadowFarCenter.w, TESR_ShadowLodCenter.w);
	float4 distances = float4(length(pos - TESR_ShadowNearCenter.xyz), length(pos - TESR_ShadowMiddleCenter.xyz),
		length(pos - TESR_ShadowFarCenter.xyz), length(pos - TESR_ShadowLodCenter.xyz));
	float4 blend = smoothstep(radius * 0.9f, radius, distances);
	if (distances.x < radius.x) return lerp(light.x, light.y, blend.x);
	if (distances.y < radius.y) return lerp(light.y, light.z, blend.y);
	if (distances.z < radius.z) return lerp(light.z, light.w, blend.z);
	if (distances.w < radius.w) return lerp(light.w, 1.0f, blend.w);
	return 1.0f;
}

// SunShadows.fx ContactShadow without its noise: nothing averages it in the scope's picture
float ContactLight(float2 uv, float3 pos)
{
	float samples = min(TESR_ContactData.y, 32.0f);
	float3 end = pos + normalize(TESR_ViewSpaceLightDir.xyz) * (TESR_ContactData.z * (1.0f + pos.z / 2000.0f));
	float minZ = nearZ * 1.01f;
	if (end.z < minZ) end = lerp(pos, end, saturate((pos.z - minZ) / max(pos.z - end.z, 0.001f)));

	float2 delta = ProjectToUV(end) - uv;
	float lengthPx = length(delta / TESR_ScopeShadowSize.zw);
	float hard = 0.0f;
	float soft = 0.0f;
	[branch] if (lengthPx >= 1.0f) {
		float2 toEdge = (delta > 0.0f ? 1.0f - uv : uv) / max(abs(delta), 0.000001f);
		float tEnd = min(min(1.0f, samples * 4.0f / lengthPx), min(toEdge.x, toEdge.y));
		float dt = max(tEnd / (samples + 1.0f), 1.0f / lengthPx);
		[loop]
		for (float i = 1.0f; i <= samples; i += 1.0f) {
			float t = (i + 0.5f) * dt;
			if (t > tEnd) break;
			float sceneZ = ViewDepth(uv + delta * t);
			float behind = 1.0f / lerp(1.0f / pos.z, 1.0f / end.z, t) - sceneZ;
			float thickness = TESR_ContactData.w * sceneZ;
			// the second part covers the depth buffer's own steps, coarse far away
			float bias = sceneZ * (0.0005f + sceneZ / (nearZ * 4000000.0f));
			float hit = (behind > bias) * saturate((thickness - behind) / (thickness * 0.25f));
			if (i <= TESR_ContactData2.x) hard = max(hard, hit);
			else soft += hit * saturate((samples - i + 1.0f) / max(TESR_ContactData2.y, 1.0f)) * 0.25f;
		}
	}
	return 1.0f - max(hard, saturate(soft));
}

// SunShadows.fx CloudShadowAt, centred on the main camera the map was drawn for
float CloudLight(float3 worldPos)
{
	float range = max(TESR_CloudsShadow.y, 1000.0f);
	float texel = range / max(TESR_CloudsShadow.z, 256.0f);
	float2 centre = floor(TESR_ScopeShadowMainCamera.xy / 70.0f / texel) * texel;
	float3 light = normalize(TESR_SunDirection.xyz);
	light.z = max(light.z, 0.25f);
	light = normalize(light);
	float3 world = worldPos / 70.0f;
	float2 q = world.xy + light.xy * ((TESR_CloudsShape.x - world.z) / light.z);
	float2 suv = (q - centre) / range + 0.5f;
	float2 edge = min(suv, 1.0f - suv);
	float inside = saturate(min(edge.x, edge.y) * 10.0f) * saturate((TESR_CloudsShape.x - world.z) / 50.0f);
	return lerp(1.0f, tex2Dlod(TESR_CloudShadow, float4(suv, 0.0f, 0.0f)).r, inside);
}

float4 ScopeShadow(VSOUT IN, float2 pixel : VPOS) : COLOR0
{
	float2 uv = (pixel + 0.5f) * TESR_ScopeShadowSize.zw;
	float4 color = tex2Dlod(TESR_ScopePicture, float4(uv, 0.0f, 0.0f));
	float z = ViewDepth(uv);
	float3 viewPos = ViewPosition(uv, z);
	float3 pos = mul(float4(viewPos, 1.0f), TESR_InvViewTransform).xyz; // relative to the scope's camera
	float3 normal = cross(ddx(pos), ddy(pos));
	normal = dot(normal, normal) > 0.0f ? normalize(normal) : float3(0.0f, 0.0f, 1.0f);
	if (dot(normal, pos) > 0.0f) normal = -normal;

	float light = 1.0f;
	[branch] if (z < farZ * 0.9961f) { // not the sky
		[branch] if (TESR_ContactData.x > 0.5f && z < CONTACT_MAXDEPTH) {
			float contact = lerp(ContactLight(uv, viewPos), 1.0f, smoothstep(CONTACT_MAXDEPTH * 0.8f, CONTACT_MAXDEPTH, z));
			light = pows(contact, TESR_ShadowScreenSpaceData.w);
		}
		[branch] if (TESR_ShadowFade.y) {
			float3 fromMain = pos + TESR_ScopeShadowOffset.xyz;
			float4 samplePos = float4(fromMain + saturate(1.0f - dot(normal, TESR_SmoothedSunDir.xyz)) * normal, 1.0f);
			light = min(light, SunLight(fromMain, samplePos));
		}
		[branch] if (TESR_CloudsShadow.x > 0.0f)
			light *= lerp(1.0f, CloudLight(pos + TESR_CameraPosition.xyz), TESR_CloudsShadow.x);
	}
	light = lerp(TESR_ShadowFade.x, 1.0f, saturate(light)); // fade shadows to light when sun is low
	light = saturate(lerp(DARKNESS, 1.0f, light));

	// ShadowsExteriors.fx Shadow
	float3 scene = pows(color.rgb, 2.2f);
	float3 sky = pows(TESR_SkyColor.rgb, 2.2f);
	float3 shaded = lerp(luma(scene) * light * sky, scene * light, saturate(light + 0.5f));
	return float4(pows(max(0.0f, shaded), 1.0f / 2.2f), color.a);
}

technique
{
	pass
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 ScopeShadow();
	}
}
