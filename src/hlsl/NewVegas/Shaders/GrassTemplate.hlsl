// Replacement for the game's GRASS pixel shaders with sunlight through the blades ([Shaders.GrassLighting];
// effects/GrassLighting.h). The vertex shaders stay the game's (or LOD Flicker Fix's), so each variant reads only
// what they output: texture coordinate, ambient (TEXCOORD4), sun light and fade (TEXCOORD5), fog (COLOR0) and the
// shadow and point light coordinates. They give no normal and no view direction.
//
// The thin-sheet split of the surface colour into a front part and a part that lets light through follows Community
// Shaders' Grass Lighting (features/Grass Lighting @ 5a75356, GPL-3.0 with exceptions).
//
// Defines: SHADOW, POINTLIGHT, TMS (transparency multisampling: no alpha test), SM3 (GRASS23x: ps_3_0, the view
// ray comes from the pixel's position; GRASS20xx are ps_2_a and use the camera's direction for the whole screen).

float4 TESR_SunDirection;		// world, toward the sun
float4 TESR_SunColor;
float4 TESR_CameraForward;		// world
float4 TESR_ViewSpaceLightDir;
float4x4 TESR_ProjectionTransform;
float4 TESR_ReciprocalResolution;
float4 TESR_GrassLight;			// x translucency, y balance (share going through), z canopy occlusion
float4 TESR_GrassFoliage;		// Includes/Foliage.hlsl
#include "includes/Foliage.hlsl"

#ifdef POINTLIGHT
	float4 PointLightColor : register(c2);
#endif
#ifndef TMS
	float4 AlphaTestRef : register(c3);
#endif

sampler2D DiffuseMap : register(s0);
#if defined(POINTLIGHT) && defined(SHADOW)
	sampler2D AttMap : register(s1);
	sampler2D ShadowMap : register(s2);
	sampler2D ShadowMaskMap : register(s3);
#elif defined(POINTLIGHT)
	sampler2D AttMap : register(s1);
#elif defined(SHADOW)
	sampler2D ShadowMap : register(s1);
	sampler2D ShadowMaskMap : register(s2);
#endif

struct VS_OUTPUT {
	float2 uv : TEXCOORD0;
#ifdef POINTLIGHT
	float4 attUV : TEXCOORD1;
#endif
#ifdef SHADOW
	float2 shadowUV : TEXCOORD2_centroid;
	float3 shadowMaskUV : TEXCOORD3_centroid;	// xy mask, z fade
#endif
	float3 ambient : TEXCOORD4_centroid;
	float4 sun : TEXCOORD5_centroid;			// rgb lit by the sun, a distance fade
	float4 fog : COLOR0;
#ifdef SM3
	float2 screen : VPOS;
#endif
};

float4 main(VS_OUTPUT IN) : COLOR0 {
	float4 base = tex2D(DiffuseMap, IN.uv);
	// grass is always alpha tested
	const float2 uvDx = ddx(IN.uv), uvDy = ddy(IN.uv);
	[flatten] if (TESR_GrassFoliage.z > 0.5f) base.a = FoliageMipAlpha(base.a, uvDx, uvDy, TESR_GrassFoliage);

	float3 shadow = 1.0;
#ifdef SHADOW
	float3 shadowMap = tex2D(ShadowMap, IN.shadowUV).rgb;
	float mask = tex2D(ShadowMaskMap, IN.shadowMaskUV.xy).x;
	shadow = IN.shadowMaskUV.z * (mask * (shadowMap - 1.0)) + 1.0;
#endif

	float3 light = IN.sun.rgb * shadow + IN.ambient;
#ifdef POINTLIGHT
	float att = saturate(1.0 - tex2D(AttMap, IN.attUV.xy).x - tex2D(AttMap, IN.attUV.zw).x);
	light += 0.4 * PointLightColor.rgb * att;
#endif

	// how much the camera looks toward the sun through this pixel
#ifdef SM3
	float2 ndc = (IN.screen + 0.5) * TESR_ReciprocalResolution.xy * float2(2.0, -2.0) + float2(-1.0, 1.0);
	float3 ray = normalize(float3(ndc.x / TESR_ProjectionTransform._11, ndc.y / TESR_ProjectionTransform._22, 1.0));
	float toward = saturate(dot(ray, normalize(TESR_ViewSpaceLightDir.xyz)));
#else
	float toward = saturate(dot(TESR_CameraForward.xyz, TESR_SunDirection.xyz));
#endif
	toward *= toward;
	toward *= toward;

	// blade height: the bottom of the grass texture is the root
	float height = saturate((1.0 - IN.uv.y) * 1.5);
	float canopy = 1.0 - TESR_GrassLight.z * (1.0 - height);

	// thin sheet: what goes through is no longer reflected
	float through = saturate(0.5 * TESR_GrassLight.x) * TESR_GrassLight.y;
	float3 reflected = base.rgb * (1.0 - through);
	float aboveHorizon = saturate(TESR_SunDirection.z * 5.0);
	float3 transmitted = base.rgb * TESR_SunColor.rgb * shadow * (toward * aboveHorizon * TESR_GrassLight.x * TESR_GrassLight.y * 3.0 * height);

	float3 color = light * reflected * canopy + transmitted;
	color = lerp(color, IN.fog.rgb, IN.fog.a);

#ifdef TMS
	float alpha = saturate(base.a * 1.75) * IN.sun.a;
#else
	// Hashed: the game's vertex shaders give no position, so the pattern is fixed to the texture (it moves with the blade)
	float threshold = AlphaTestRef.x;
	bool keep = base.a > threshold;
	[flatten] if (TESR_GrassFoliage.z > 1.5f) {
		const float footprint = max(length(uvDx), length(uvDy)) * TESR_GrassFoliage.y;
		keep = base.a >= FoliageHashThreshold(float3(IN.uv * TESR_GrassFoliage.y, 0.0), footprint, TESR_GrassFoliage.w);
	}
	float alpha = keep ? IN.sun.a : 0.0;
#endif
	return float4(color, alpha);
}
