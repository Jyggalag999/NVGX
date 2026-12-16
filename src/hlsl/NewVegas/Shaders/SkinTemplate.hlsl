// Replacement for the game's SKIN20xx pixel shaders, one source for all of them (the variants are in effects/Skin.h).
// Registers and interpolators are the vanilla shaders' own (shaderpackage013), so the vertex shaders stay untouched.
//
// Defines:
//   SUN          the pass has the directional light
//   POINTS n     point lights (0-4)
//   FULL         the whole surface: albedo with FaceGen, vertex colour, fog
//   LIGHTONLY    lighting pass, alpha from the base map
//   ADDITIVE     added lights only
//   SHADOW       directional shadow map
//   POSLIGHTS    point lights from positions (PSLightPosition, light count in EmittanceColor.a) instead of attenuation maps
//   SPECFADE     the specular fades with the position interpolator's w

#ifndef POINTS
	#define POINTS 0
#endif

#define ACTOR_WET_REGISTER c31
#include "Includes/ActorWet.hlsl"
#include "Includes/Skin.hlsl"
#if defined(FULL) && defined(HAND_BLOOD)
	#include "Includes/HandBloodSkin.hlsl"
#endif

#if defined(FULL) || defined(LIGHTONLY)
	float4 AmbientColor : register(c1);
#endif
#if defined(POSLIGHTS)
	float4 EmittanceColor : register(c2);
	float4 PSLightPosition[8] : register(c19);
#endif
float4 PSLightColor[10] : register(c3);
#if defined(FULL)
	float4 Toggles : register(c27);
#endif

// Samplers
#if defined(ADDITIVE)
	sampler2D NormalMap : register(s0);
	sampler2D AttenuationMap : register(s3);
#else
	sampler2D BaseMap : register(s0);
	sampler2D NormalMap : register(s1);
	#if defined(FULL)
		sampler2D FaceGenMap0 : register(s2);
		sampler2D FaceGenMap1 : register(s3);
		#if POINTS > 0 && !defined(POSLIGHTS)
			sampler2D GlowMap : register(s4);
			sampler2D AttenuationMap : register(s5);
		#endif
		#if defined(SHADOW)
			sampler2D ShadowMap : register(s6);
			sampler2D ShadowMaskMap : register(s7);
		#endif
	#else
		sampler2D GlowMap : register(s3);
		sampler2D AttenuationMap : register(s4);
		#if defined(SHADOW)
			sampler2D ShadowMap : register(s5);
			sampler2D ShadowMaskMap : register(s6);
		#endif
	#endif
#endif

struct VS_OUTPUT {
	float2 uv : TEXCOORD0;
#if defined(POSLIGHTS)
	float4 position : TEXCOORD1;	// model space
	float3 eye : TEXCOORD2_centroid;
	float3 sun : TEXCOORD3_centroid;
	float3 light1 : TEXCOORD4_centroid;
	#if POINTS > 1
		float3 light2 : TEXCOORD5_centroid;
		float3 light3 : TEXCOORD6_centroid;
	#endif
	#if POINTS > 3
		float3 light4 : TEXCOORD7_centroid;
	#endif
#elif defined(SUN) && defined(FULL)
	float3 sun : TEXCOORD1_centroid;
	#if POINTS > 0
		float3 light1 : TEXCOORD2_centroid;
		float4 atten1 : TEXCOORD4;
	#endif
	float3 eye : TEXCOORD6_centroid;
	#if defined(SHADOW)
		float4 shadowUV : TEXCOORD7;
	#endif
#elif defined(SUN)
	float3 sun : TEXCOORD1_centroid;
	float3 light1 : TEXCOORD2_centroid;
	float4 atten1 : TEXCOORD4;
	#if POINTS > 1
		float3 light2 : TEXCOORD3_centroid;
		float4 atten2 : TEXCOORD5;
	#endif
	#if defined(SHADOW)
		float4 shadowUV : TEXCOORD6;
	#endif
	float3 eye : TEXCOORD7_centroid;
#else
	float3 light1 : TEXCOORD1_centroid;
	float3 light2 : TEXCOORD2_centroid;
	float4 atten1 : TEXCOORD4;
	float4 atten2 : TEXCOORD5;
	#if POINTS > 2
		float3 light3 : TEXCOORD3_centroid;
		float4 atten3 : TEXCOORD6;
	#endif
	float3 eye : TEXCOORD7_centroid;
#endif
#if defined(FULL)
	float3 color : COLOR0;
	float4 fog : COLOR1;
#endif
};

float MapAttenuation(float4 uv) {
#if defined(POSLIGHTS) || (!defined(ADDITIVE) && POINTS == 0)
	return 1.0;
#else
	return saturate(1.0 - tex2D(AttenuationMap, uv.xy).x - tex2D(AttenuationMap, uv.zw).x);
#endif
}

// One point light's diffuse (rgb of `diffuse`) and specular into the sums.
void AddPoint(float3 N, float3 E, float3 lightDir, float3 color, float3 tint, float gloss, float amount,
	inout float3 diffuse, inout float3 specular) {
	float3 L = normalize(lightDir);
	diffuse += SkinPoint(N, E, L, color, tint) * amount;
	specular += color * (SkinSpecular(N, E, L, gloss) * amount);
}

#if defined(POSLIGHTS)
// distance fall-off, zero when the light is past the count (the count includes the sun)
float PositionAmount(float3 position, float4 light, float index) {
	float3 d = (light.xyz - position) / light.w;
	return (EmittanceColor.a > index) ? 1.0 - saturate(dot(d, d)) : 0.0;
}
#endif

float4 main(VS_OUTPUT IN) : COLOR0 {

#if !defined(ADDITIVE)
	float4 base = tex2D(BaseMap, IN.uv);
#endif
#if defined(FULL)
	float alpha = base.a * AmbientColor.a;
	clip((AmbientColor.a < 1.0) ? base.a - Toggles.w : 1.0);
#endif

	float4 normalSample = tex2D(NormalMap, IN.uv);
	float3 N = normalize(SkinExpand(normalSample.xyz));
	float gloss = normalSample.a;
#ifdef ACTOR_WET
	float3 wetDrop = ActorWetDrop(IN.uv);
	skinWetTilt = float3(wetDrop.xy, 0.0);
	skinWetDrop = wetDrop.z;
	gloss = lerp(gloss, 1.0, ActorWetDraw.x);
#endif
#if defined(FULL) && defined(HAND_BLOOD)
	float blood = HandBloodSkinCover(IN.uv);	// bare first-person hands
	gloss = lerp(gloss, 1.0, blood * HandBloodDraw.y * 0.6);	// wet blood shines
#endif
	float3 E = normalize(IN.eye);

#if POINTS > 0 && (defined(ADDITIVE) || defined(POSLIGHTS))
	float3 tint = float3(0.3, 0.0, 0.0);
#elif POINTS > 0
	float3 tint = tex2D(GlowMap, IN.uv).rgb;
#endif

	float3 diffuse = 0.0;
	float3 specular = 0.0;

#if defined(SUN)
	{
		float3 L = normalize(IN.sun);
		float3 sunColor = PSLightColor[0].rgb;
		#if defined(SHADOW)
			float3 shadow = tex2D(ShadowMap, IN.shadowUV.xy).rgb;
			float mask = tex2D(ShadowMaskMap, IN.shadowUV.zw).x;
			sunColor *= lerp(1.0, shadow, mask);
		#endif
		diffuse += SkinSun(N, E, L, sunColor);
		specular += sunColor * SkinSpecular(N, E, L, gloss);
	}
#endif

#if defined(POSLIGHTS)
	#if POINTS > 0
		AddPoint(N, E, IN.light1, PSLightColor[1].rgb, tint, gloss, PositionAmount(IN.position.xyz, PSLightPosition[0], 1.0), diffuse, specular);
	#endif
	#if POINTS > 1
		AddPoint(N, E, IN.light2, PSLightColor[2].rgb, tint, gloss, PositionAmount(IN.position.xyz, PSLightPosition[1], 2.0), diffuse, specular);
		AddPoint(N, E, IN.light3, PSLightColor[3].rgb, tint, gloss, PositionAmount(IN.position.xyz, PSLightPosition[2], 3.0), diffuse, specular);
	#endif
	#if POINTS > 3
		AddPoint(N, E, IN.light4, PSLightColor[4].rgb, tint, gloss, PositionAmount(IN.position.xyz, PSLightPosition[3], 4.0), diffuse, specular);
	#endif
#elif defined(ADDITIVE)
	// no sun: the lights start at PSLightColor[0]
	AddPoint(N, E, IN.light1, PSLightColor[0].rgb, tint, gloss, MapAttenuation(IN.atten1), diffuse, specular);
	AddPoint(N, E, IN.light2, PSLightColor[1].rgb, tint, gloss, MapAttenuation(IN.atten2), diffuse, specular);
	#if POINTS > 2
		AddPoint(N, E, IN.light3, PSLightColor[2].rgb, tint, gloss, MapAttenuation(IN.atten3), diffuse, specular);
	#endif
#else
	#if POINTS > 0
		AddPoint(N, E, IN.light1, PSLightColor[1].rgb, tint, gloss, MapAttenuation(IN.atten1), diffuse, specular);
	#endif
	#if POINTS > 1
		AddPoint(N, E, IN.light2, PSLightColor[2].rgb, tint, gloss, MapAttenuation(IN.atten2), diffuse, specular);
	#endif
#endif

#if defined(ACTOR_WET) && !defined(ADDITIVE)
	specular += ActorWetSheen(AmbientColor.rgb, dot(N, E), 0.0, 1.0);	// (no drop term: SKIN2010 is at the ps_2_a instruction limit)
#endif

#if defined(SPECFADE)
	specular *= IN.position.w;
#endif

#if defined(ADDITIVE)
	return float4(diffuse + specular, 1.0);
#elif defined(LIGHTONLY)
	return float4(max(diffuse + AmbientColor.rgb, 0.0) + specular, base.a);
#else
	// FaceGen: the game's own formula
	float3 detail = SkinExpand(tex2D(FaceGenMap0, IN.uv).rgb);
	float3 tone = tex2D(FaceGenMap1, IN.uv).rgb;
	float3 albedo = 2.0 * ((detail + base.rgb) * (2.0 * tone));
	albedo = (Toggles.x > 0.0) ? albedo * IN.color : albedo;
#ifdef HAND_BLOOD
	albedo = HandBloodSkinAlbedo(albedo, blood);
#endif
#ifdef ACTOR_WET
	albedo = ActorWetAlbedo(albedo);
#endif

	float3 color = max(diffuse + AmbientColor.rgb, 0.0) * albedo + specular;
	color = (Toggles.y > 0.0) ? lerp(color, IN.fog.rgb, IN.fog.a) : color;
	return float4(color, alpha);
#endif
}
