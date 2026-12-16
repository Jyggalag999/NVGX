// Template for object lighting shaders.
//
// VS
//
// AD
// SLS2028 - LIGHTS = 2 (ONLY_LIGHT)
// SLS2029 - LIGHTS = 2, SKIN (ONLY_LIGHT)
// SLS2030 - LIGHTS = 2, PROJ_SHADOW (ONLY_LIGHT)
// SLS2031 - LIGHTS = 2, PROJ_SHADOW, SKIN (ONLY_LIGHT)
// SLS2032 - LIGHTS = 3 (ONLY_LIGHT)
// SLS2033 - LIGHTS = 3, SKIN (ONLY_LIGHT)
// SLS2034 - LIGHTS = 3, PROJ_SHADOW (ONLY_LIGHT)
// SLS2035 - LIGHTS = 3, PROJ_SHADOW, SKIN (ONLY_LIGHT)
//
// ADTS
// SLS2000 - Base
// SLS2001 - LOD
// SLS2003 - SKIN
// SLS2004 - PROJ_SHADOW
// SLS2006 - PROJ_SHADOW, SKIN
// SLS2007 - STBB
// SLS2008 - LIGHTS = 2
// SLS2009 - LIGHTS = 2, SKIN
// SLS2010 - LIGHTS = 2, PROJ_SHADOW
// SLS2011 - LIGHTS = 2, PROJ_SHADOW, SKIN
// SLS2012 - SPECULAR
// SLS2013 - SPECULAR, SKIN
// SLS2014 - SPECULAR, PROJ_SHADOW
// SLS2015 - SPECULAR, PROJ_SHADOW, SKIN
// SLS2016 - SPECULAR, LIGHTS = 2
// SLS2017 - SPECULAR, LIGHTS = 2, SKIN
// SLS2018 - SPECULAR, LIGHTS = 2, PROJ_SHADOW
// SLS2019 - SPECULAR, LIGHTS = 2, PROJ_SHADOW, SKIN
// (ignored) SLS2102 - LIGHTS = 0
//
// ADTS10
// SLS2020 - LIGHTS = 9
// SLS2021 - LIGHTS = 9, SKIN
// SLS2022 - LIGHTS = 4
// SLS2023 - LIGHTS = 4, OPT
// SLS2024 - LIGHTS = 4, SKIN
// SLS2025 - LIGHTS = 4, SPECULAR
// SLS2026 - LIGHTS = 4, SPECULAR, OPT
// SLS2027 - LIGHTS = 4, SPECULAR, SKIN
//
// DiffusePt
// SLS2036 - LIGHTS = 2 (DIFFUSE)
// SLS2037 - LIGHTS = 2, SKIN (DIFFUSE)
// SLS2038 - LIGHTS = 3 (DIFFUSE)
// SLS2039 - LIGHTS = 3, SKIN (DIFFUSE)
//
// Specular
// SLS2040 - Base (ONLY_SPECULAR)
// SLS2041 - SKIN (ONLY_SPECULAR)
// SLS2042 - PROJ_SHADOW (ONLY_SPECULAR)
// SLS2043 - PROJ_SHADOW, SKIN (ONLY_SPECULAR)
// SLS2044 - POINT (ONLY_SPECULAR)
// SLS2045 - POINT, SKIN (ONLY_SPECULAR)
// SLS2046 - POINT, NUM_PT_LIGHTS = 2 (ONLY_SPECULAR)
// SLS2047 - POINT, NUM_PT_LIGHTS = 2, SKIN (ONLY_SPECULAR)
// SLS2048 - POINT, NUM_PT_LIGHTS = 3 (ONLY_SPECULAR)
// SLS2049 - POINT, NUM_PT_LIGHTS = 3, SKIN (ONLY_SPECULAR)
//
// PS
//
// AD
// SLS2037 - LIGHTS = 2 (ONLY_LIGHT, OPT)
// SLS2038 - LIGHTS = 2, SI (ONLY_LIGHT, OPT)
// SLS2039 - LIGHTS = 2, PROJ_SHADOW (ONLY_LIGHT, OPT)
// SLS2040 - LIGHTS = 2, SI, PROJ_SHADOW (ONLY_LIGHT, OPT)
// SLS2041 - LIGHTS = 3 (ONLY_LIGHT, OPT)
// SLS2042 - LIGHTS = 3, SI (ONLY_LIGHT, OPT)
// SLS2043 - LIGHTS = 3, PROJ_SHADOW (ONLY_LIGHT, OPT)
// SLS2044 - LIGHTS = 3, SI, PROJ_SHADOW (ONLY_LIGHT, OPT)
//
// ADTS
// SLS2000 - Default
// SLS2001 - OPT
// SLS2002 - OPT, LOD
// SLS2004 - SI 
// SLS2005 - PROJ_SHADOW
// SLS2007 - SI, PROJ_SHADOW 
// SLS2008 - STBB
// SLS2009 - HAIR
// SLS2010 - HAIR, PROJ_SHADOW
// SLS2011 - LIGHTS = 2
// SLS2012 - LIGHTS = 2, SI
// SLS2013 - LIGHTS = 2, HAIR
// SLS2014 - LIGHTS = 2, PROJ_SHADOW
// SLS2015 - LIGHTS = 2, SI, PROJ_SHADOW
// SLS2016 - LIGHTS = 2, HAIR, PROJ_SHADOW
// SLS2017 - SPECULAR
// SLS2018 - SPECULAR, SI
// SLS2019 - SPECULAR, HAIR
// SLS2020 - SPECULAR, PROJ_SHADOW
// SLS2021 - SPECULAR, SI, PROJ_SHADOW
// SLS2022 - SPECULAR, HAIR, PROJ_SHADOW
// SLS2023 - SPECULAR, LIGHTS = 2
// SLS2024 - SPECULAR, LIGHTS = 2, SI
// SLS2026 - SPECULAR, LIGHTS = 2, PROJ_SHADOW
// SLS2027 - SPECULAR, LIGHTS = 2, SI, PROJ_SHADOW
// (ignored) SLS2151 - LIGHTS = 0, SILHOUETTE
//
// ADTS10
// SLS2029 - LIGHTS = 9
// SLS2030 - LIGHTS = 9, SI
// SLS2031 - LIGHTS = 4
// SLS2032 - LIGHTS = 4, OPT 
// SLS2033 - LIGHTS = 4, SI
// SLS2034 - LIGHTS = 4, SPECULAR
// SLS2035 - LIGHTS = 4, SPECULAR, OPT
// SLS2036 - LIGHTS = 4, SPECULAR, SI
//
// DiffusePt
// SLS2045 - LIGHTS = 2 (DIFFUSE)
// SLS2046 - LIGHTS = 3 (DIFFUSE)
//
// Specular
// SLS2047 - Base (ONLY_SPECULAR)
// SLS2048 - HAIR (ONLY_SPECULAR)
// SLS2049 - PROJ_SHADOW (ONLY_SPECULAR)
// SLS2050 - PROJ_SHADOW, HAIR (ONLY_SPECULAR)
// SLS2051 - POINT (ONLY_SPECULAR)
// SLS2052 - POINT, HAIR (ONLY_SPECULAR)
// SLS2053 - NUM_PT_LIGHTS = 2, POINT (ONLY_SPECULAR)
// SLS2054 - NUM_PT_LIGHTS = 2, POINT, HAIR (ONLY_SPECULAR)
// SLS2055 - NUM_PT_LIGHTS = 3, POINT (ONLY_SPECULAR)
// SLS2056 - NUM_PT_LIGHTS = 3, POINT, HAIR (ONLY_SPECULAR)

#if defined(__INTELLISENSE__)
    #define VS
    #define DIFFUSE
    #define LIGHTS 2
#endif

#if defined(DIFFUSE)
    #define ONLY_LIGHT
    #define OPT
#endif

#if defined(ONLY_SPECULAR)
    #define ONLY_LIGHT
    #define SPECULAR
#endif

#ifdef ONLY_LIGHT
    #define NO_FOG
    #define NO_VERTEX_COLOR
#endif

// The passes that add the ambient light (first pass, and the AD passes) also get world-up in tangent space from the vertex shader.
#if !defined(DIFFUSE) && !defined(ONLY_SPECULAR)
    #define HAS_AMBIENT
#endif

#include "includes/Helpers.hlsl"
#include "includes/Object.hlsl"
// Forward sun shadows (Includes/ForwardShadow.hlsl). The passes that start a pixel (they carry the ambient: ADTS and AD,
// not the diffuse/specular light passes added on top) and light it with the sun also write the pixel's distance as the
// mark for the screen pass. LIGHTS >= 4 with OPT has no sun.
#define FORWARD_SHADOW
#include "includes/ForwardShadow.hlsl"
#if defined(HAS_AMBIENT) && !(defined(LIGHTS) && LIGHTS >= 4 && defined(OPT))
    #define FORWARD_MARK
#endif

#ifdef SKIN
    #include "includes/SkinHelpers.hlsl"
#endif

// Blood on the first-person weapon and gloves (Includes/HandBlood.hlsl, ported from Vegas Shaders). Empty macros when off.
#ifdef PS
    #include "includes/HandBlood.hlsl"
    #include "includes/ActorWet.hlsl"
    #include "includes/Foliage.hlsl"
    #ifdef HAIR
        #include "includes/Hair.hlsl"
    #else
        #define getHairSunLighting getSunLighting
        #define getHairPointLighting getPointLightLighting
    #endif
    float4 TESR_Foliage;
    float4 NVR_AlphaTested : register(c195);    // x 1 while the mesh drawn is alpha tested and not blended (Render.cpp)

    // uv, model position (w 0: the vertex shader gave none, so no hashing)
    float FoliageObjectAlpha(float alpha, float2 uv, float4 position) {
        const float2 dx = ddx(uv), dy = ddy(uv);
        const float footprint = max(length(ddx(position.xyz)), length(ddy(position.xyz)));
        [branch] if (NVR_AlphaTested.x > 0.5f && TESR_Foliage.z > 0.5f) {
            alpha = FoliageMipAlpha(alpha, dx, dy, TESR_Foliage);
            if (TESR_Foliage.z > 1.5f && position.w > 0.5f)
                alpha = alpha >= FoliageHashThreshold(position.xyz, footprint, TESR_Foliage.w) ? 1.0f : 0.0f;
        }
        return alpha;
    }
#endif

// Toggles.
#define useVertexColor Toggles.x
#define useFog Toggles.y
#define glossPower Toggles.z
#define alphaTestRef Toggles.w

struct VS_INPUT {
    float4 position : POSITION;
    float3 tangent : TANGENT;
    float3 binormal : BINORMAL;
    float3 normal : NORMAL;
    float4 uv : TEXCOORD0;
#ifndef NO_VERTEX_COLOR
    float4 vertexColor : COLOR0;
#endif
#ifdef SKIN
    float3 blendWeight : BLENDWEIGHT;
    float4 blendIndices : BLENDINDICES;
#endif
};

#if defined(VS) && LIGHTS < 4

struct VS_OUTPUT {
#ifndef NO_VERTEX_COLOR
    float4 vertexColor : COLOR0;
#endif
#ifndef NO_FOG
    float4 fogColor : COLOR1;
#endif
    float4 sPosition : POSITION;
    float2 uv : TEXCOORD0;
    float4 lightDir : TEXCOORD1;

#if LIGHTS > 1 || NUM_PT_LIGHTS > 1
    float4 light2Dir : TEXCOORD2;
#endif
    
#if LIGHTS > 2 || NUM_PT_LIGHTS > 2
    float4 light3Dir : TEXCOORD3;
#endif
    
    float3 viewDir : TEXCOORD6;
    
#ifdef PROJ_SHADOW
    float4 shadowUVs : TEXCOORD7;
#endif
#ifdef HAS_AMBIENT
    float3 up : TEXCOORD4;
#endif
    float4 hbPos : TEXCOORD5;   // model space (after skinning), w = 1: hand blood and hashed foliage alpha
#ifdef FORWARD_SHADOW
    float4 forwardPos : TEXCOORD8;
#endif
};

#ifndef NO_FOG
    float3 FogColor : register(c15);
    float4 FogParam : register(c14);
#endif

float4 LightData[10] : register(c25);

#ifndef SKIN
    row_major float4x4 ModelViewProj : register(c0);
#else
    row_major float4x4 SkinModelViewProj : register(c1);
    float4 Bones[54] : register(c44);
#endif

float4 EyePosition : register(c16);

#ifdef PROJ_SHADOW
    row_major float4x4 ShadowProj : register(c18);
    float4 ShadowProjData : register(c22);
    float4 ShadowProjTransform : register(c23);
#endif

float4 TESR_DebugVar : register(c40);

// World up in this mesh's own axes, set per draw by NVGX (Render.cpp UpForObject). Zero if never set: plain model up then.
float4 NVR_ObjectUp : register(c150);
float3 ObjectUp() {
    return dot(NVR_ObjectUp.xyz, NVR_ObjectUp.xyz) > 0.25 ? NVR_ObjectUp.xyz : float3(0, 0, 1);
}

VS_OUTPUT main(VS_INPUT IN) {
    VS_OUTPUT OUT;
    
    OUT.uv = IN.uv.xy;
    
    float4 position = IN.position.xyzw;
    
    #ifndef SKIN
        float3x3 tbn = float3x3(IN.tangent.xyz, IN.binormal.xyz, IN.normal.xyz);
    
        OUT.sPosition.xyzw = mul(ModelViewProj, position.xyzw);
    #else
        float4 offset = IN.blendIndices.zyxw * 765.01001;
        float4 blend = IN.blendWeight.xyzz;
        blend.w = 1 - weight(IN.blendWeight.xyz);
        float3x3 tbn = BonesTransformTBN(Bones, offset, blend, IN.tangent, IN.binormal, IN.normal);
    
        position.w = 1;
        position.xyz = BonesTransformPosition(Bones, offset, blend, position);
    
        OUT.sPosition.xyzw = mul(SkinModelViewProj, position.xyzw);
    #endif
    
    #if defined(DIFFUSE) || defined(POINT)
        float3 light = LightData[0].xyz - position.xyz;
    #else
        float3 light = LightData[0].xyz;
    #endif
    
    OUT.lightDir.w = LightData[0].w;
    OUT.lightDir.xyz = mul(tbn, light);
    
    OUT.viewDir.xyz = mul(tbn, EyePosition.xyz - position.xyz);
    
    OUT.hbPos = float4(position.xyz, 1);
    
    #ifdef HAS_AMBIENT
        // World up in tangent space. Skinned positions are already in world axes.
        #ifdef SKIN
            OUT.up = mul(tbn, float3(0, 0, 1));
        #else
            OUT.up = mul(tbn, ObjectUp());
        #endif
    #endif
    
    #if LIGHTS > 1 || NUM_PT_LIGHTS > 1
        light = LightData[1].xyz - position.xyz;
        OUT.light2Dir.w = LightData[1].w;
        OUT.light2Dir.xyz = mul(tbn, light);
    #endif
    
    #if LIGHTS > 2 || NUM_PT_LIGHTS > 2
        light = LightData[2].xyz - position.xyz;
        OUT.light3Dir.w = LightData[2].w;
        OUT.light3Dir.xyz = mul(tbn, light);
    #endif
    
    #ifndef NO_VERTEX_COLOR
        OUT.vertexColor = clamp(IN.vertexColor, 0.0f, 1.0f);
    #endif

    #ifndef NO_FOG
        float3 fogPos = OUT.sPosition.xyz;
    
        #ifdef REVERSED_DEPTH
            fogPos.z = OUT.sPosition.w - fogPos.z;
        #endif
    
        float fogStrength = 1 - saturate((FogParam.x - length(fogPos)) / FogParam.y);
        fogStrength = log2(fogStrength);
        OUT.fogColor.a = exp2(fogStrength * FogParam.z);
        OUT.fogColor.rgb = FogColor.rgb;
    #endif
    
    #ifdef PROJ_SHADOW
        float shadowParam = dot(ShadowProj[3].xyzw, position.xyzw);
        float2 shadowUV;
        shadowUV.x = dot(ShadowProj[0].xyzw, position.xyzw);
        shadowUV.y = dot(ShadowProj[1].xyzw, position.xyzw);
        OUT.shadowUVs.xy = ((shadowParam * ShadowProjTransform.xy) + shadowUV) / (shadowParam * ShadowProjTransform.w);
        OUT.shadowUVs.zw = ((shadowUV.xy - ShadowProjData.xy) / ShadowProjData.w) * float2(1, -1) + float2(0, 1);
    #endif

#ifdef FORWARD_SHADOW
    OUT.forwardPos = ForwardShadowPosition(OUT.sPosition);
#endif
    return OUT;
};

#elif defined(VS) && LIGHTS >= 4

#if LIGHTS > 4
    #define MAX_LIGHTS 6
#elif LIGHTS > 3 && !defined(SPECULAR)
    #define MAX_LIGHTS 4
#else
    #define MAX_LIGHTS 3
#endif

struct VS_OUTPUT {
    float4 vertexColor : COLOR0;
    float4 fogColor : COLOR1;
    float4 sPosition : POSITION;
    float4 uv : TEXCOORD0;          // .zw = forward shadow position .xy (every input register is taken)
    float4 lPosition : TEXCOORD1;   // .w = forward shadow position .z
    float4 lightDir : TEXCOORD2;  // .w = .x of viewDir
    float4 light2 : TEXCOORD3;   // .w = .y of viewDir
    float4 light3 : TEXCOORD4;  // .w = .z of viewDir
#if MAX_LIGHTS > 3
    float4 light4 : TEXCOORD5;
#endif
#if MAX_LIGHTS > 4
    float4 light5 : TEXCOORD6;
    float4 light6 : TEXCOORD7;
#else
    float3 up : TEXCOORD6;
#endif
};

float3 FogColor : register(c15);
float4 FogParam : register(c14);
float4 LightData[10] : register(c25);
#ifndef SKIN
row_major float4x4 ModelViewProj : register(c0);
#else
    row_major float4x4 SkinModelViewProj : register(c1);
    float4 Bones[54] : register(c44);
#endif
float4 EyePosition : register(c16);
#ifndef OPT
    float4 fvars0 : register(c17);

    #define lightOffset 0
#else
    #define lightOffset 1
#endif

// World up in this mesh's own axes, set per draw by NVGX (Render.cpp UpForObject). Zero if never set: plain model up then.
float4 NVR_ObjectUp : register(c150);
float3 ObjectUp() {
    return dot(NVR_ObjectUp.xyz, NVR_ObjectUp.xyz) > 0.25 ? NVR_ObjectUp.xyz : float3(0, 0, 1);
}

VS_OUTPUT main(VS_INPUT IN) {
    VS_OUTPUT OUT;
    
    OUT.uv = IN.uv.xyxy;
    
    float4 position = IN.position.xyzw;
    
    #ifndef SKIN
    float3x3 tbn = float3x3(IN.tangent.xyz, IN.binormal.xyz, IN.normal.xyz);
    
    OUT.sPosition.xyzw = mul(ModelViewProj, position.xyzw);
    #else
        float4 offset = IN.blendIndices.zyxw * 765.01001;
        float4 blend = IN.blendWeight.xyzz;
        blend.w = 1 - weight(IN.blendWeight.xyz);
        float3x3 tbn = BonesTransformTBN(Bones, offset, blend, IN.tangent, IN.binormal, IN.normal);
    
        position.w = 1;
        position.xyz = BonesTransformPosition(Bones, offset, blend, position);
        OUT.sPosition.xyzw = mul(SkinModelViewProj, position.xyzw);
    #endif
    
    float3 viewDir = mul(tbn, EyePosition.xyz - position.xyz);
    
    OUT.lPosition.xyz = position.xyz;
    OUT.lPosition.w = LightData[0].w;
    
    #ifndef OPT
        float lights = min(MAX_LIGHTS, fvars0.z);
    #elif defined(SPECULAR)
        float lights = min(MAX_LIGHTS, EyePosition.w);
    #else
        float lights = min(MAX_LIGHTS, LightData[0].w);
    #endif
    float lightsFrac = frac(lights);
    float lightsThreshold = (lights < 0.0 ? (-lightsFrac < lightsFrac ? 1.0 : 0.0) : 0) + (lights - lightsFrac);
    float lightUsed;
    
    #ifndef OPT
        OUT.lightDir.w = viewDir.x;
        OUT.lightDir.xyz = mul(tbn, LightData[0].xyz);
    #else
        lightUsed = 0 < lightsThreshold ? 1.0 : 0.0;
        OUT.lightDir.xyz = lightUsed * mul(tbn, LightData[lightOffset + 0].xyz - position.xyz);
        OUT.lightDir.w = viewDir.x;
    #endif
    
    lightUsed = 1 < lightsThreshold ? 1.0 : 0.0;
    OUT.light2.xyz = lightUsed * mul(tbn, LightData[lightOffset + 1].xyz - position.xyz);
    OUT.light2.w = viewDir.y;
    
    lightUsed = 2 < lightsThreshold ? 1.0 : 0.0;
    OUT.light3.xyz = lightUsed * mul(tbn, LightData[lightOffset + 2].xyz - position.xyz);
    OUT.light3.w = viewDir.z;
    
    #if MAX_LIGHTS > 3
        lightUsed = 3 < lightsThreshold ? 1.0 : 0.0;
        OUT.light4.xyz = lightUsed * mul(tbn, LightData[lightOffset + 3].xyz - position.xyz);
        OUT.light4.w = lightUsed * LightData[lightOffset + 3].w;
    #endif
    
    #if MAX_LIGHTS > 4
        lightUsed = 4 < lightsThreshold ? 1.0 : 0.0;
        OUT.light5.xyz = lightUsed * mul(tbn, LightData[lightOffset + 4].xyz - position.xyz);
        OUT.light5.w = lightUsed * LightData[lightOffset + 4].w;
        
        lightUsed = 5 < lightsThreshold ? 1.0 : 0.0;
        OUT.light6.xyz = lightUsed * mul(tbn, LightData[lightOffset + 5].xyz - position.xyz);
        OUT.light6.w = lightUsed * LightData[lightOffset + 5].w;
    #endif
    
    // World up in tangent space (skinned positions are already in world axes). With 9 lights every interpolator is taken, but the .w of light4-6 is unused by the pixel shader.
    #ifdef SKIN
        float3 worldUp = mul(tbn, float3(0, 0, 1));
    #else
        float3 worldUp = mul(tbn, ObjectUp());
    #endif
    #if MAX_LIGHTS > 4
        OUT.light4.w = worldUp.x;
        OUT.light5.w = worldUp.y;
        OUT.light6.w = worldUp.z;
    #else
        OUT.up = worldUp;
    #endif
    
    OUT.vertexColor = clamp(IN.vertexColor, 0.0f, 1.0f);

    float3 fogPos = OUT.sPosition.xyz;
    #ifdef REVERSED_DEPTH
        fogPos.z = OUT.sPosition.w - fogPos.z;
    #endif
    float fogStrength = 1 - saturate((FogParam.x - length(fogPos)) / FogParam.y);
    fogStrength = log2(fogStrength);
    OUT.fogColor.a = exp2(fogStrength * FogParam.z);
    OUT.fogColor.rgb = FogColor.rgb;

    float4 forwardPos = ForwardShadowPosition(OUT.sPosition);
    OUT.uv.zw = forwardPos.xy;
    OUT.lPosition.w = forwardPos.z;
    return OUT;
};
#endif // Vertex shaders.

#if defined(PS) && (!defined(LIGHTS) || LIGHTS < 4)

struct PS_INPUT {
#ifndef NO_VERTEX_COLOR
    float3 vertexColor : COLOR0;
#endif
#ifndef NO_FOG
    float4 fogColor : COLOR1;
#endif
    float2 uv : TEXCOORD0;
    float4 lightDir : TEXCOORD1_centroid;
#if LIGHTS > 1 || NUM_PT_LIGHTS > 1
    float4 light2Dir : TEXCOORD2_centroid;
#endif
#if LIGHTS > 2 || NUM_PT_LIGHTS > 2
    float4 light3Dir : TEXCOORD3_centroid;
#endif
    float3 viewDir : TEXCOORD6_centroid;
#ifdef PROJ_SHADOW
    float4 shadowUVs : TEXCOORD7;
#endif
#ifdef HAS_AMBIENT
    float3 up : TEXCOORD4_centroid;
#endif
    float4 hbPos : TEXCOORD5;
#ifdef FORWARD_SHADOW
    float4 forwardPos : TEXCOORD8;
#endif
};

struct PS_OUTPUT {
    float4 color : COLOR0;
#ifdef FORWARD_MARK
    float4 mark : COLOR1;
#endif
};

#if defined(DIFFUSE) || defined(ONLY_SPECULAR)
    sampler2D NormalMap : register(s0);
#else
    sampler2D BaseMap : register(s0);
    sampler2D NormalMap : register(s1);
#endif

#if !defined(DIFFUSE) && !defined(ONLY_SPECULAR)
    float4 AmbientColor : register(c1);
#endif

float4 PSLightColor[10] : register(c3);

#if (defined(SI) || defined(HAIR)) && !defined(ONLY_SPECULAR)
    #ifdef ONLY_LIGHT
        sampler2D GlowMap : register(s3);
    #else
        sampler2D GlowMap : register(s4);
    #endif
    float4 EmittanceColor : register(c2);
#endif

#ifdef PROJ_SHADOW
    #if defined(ONLY_SPECULAR)
        sampler2D ShadowMap : register(s4);
        sampler2D ShadowMaskMap : register(s5);
    #elif defined(ONLY_LIGHT)
        sampler2D ShadowMap : register(s5);
        sampler2D ShadowMaskMap : register(s6);
    #else
        sampler2D ShadowMap : register(s6);
        sampler2D ShadowMaskMap : register(s7);
    #endif
#endif

#ifndef OPT
    float4 Toggles : register(c27);
#endif

float4 TESR_DebugVar : register(c40);

PS_OUTPUT main(PS_INPUT IN) {
    PS_OUTPUT OUT;
    
    #if !defined(DIFFUSE) && !defined(ONLY_SPECULAR)
        float4 baseColor = tex2D(BaseMap, IN.uv.xy);
        baseColor.a = FoliageObjectAlpha(baseColor.a, IN.uv.xy, IN.hbPos);
    
        #if defined(ONLY_LIGHT)
            baseColor.rgb = 1;
        #endif
    #else
        float4 baseColor = 1;
    #endif
    
    #if !defined(OPT) && !defined(ONLY_SPECULAR)
        clip(AmbientColor.a >= 1 ? 0 : (baseColor.a - alphaTestRef));
    #endif
    
    float4 normal = tex2D(NormalMap, IN.uv.xy);
    normal.xyz = safeNormalize(expand(normal.xyz));
    
    HandBlood(IN.uv.xy, IN.hbPos.xyz, IN.hbPos.w > 0.5f);    // takes derivatives: top level
    normal.xyz = HandBloodNormal(normal.xyz);
    #ifdef ACTOR_WET
        const float3 wetDrop = ActorWetDrop(IN.uv.xy);
    #endif
    
    // Mesh gloss exists in every pass that has specular, except the OPT diffuse-only ones (no specular there).
    #if defined(OPT)
        float roughness = getRoughness(normal.a);
    #else
        float roughness = getRoughness(normal.a, glossPower);
    #endif
    #if PBR_MODE == 1
    roughness = SpecularAA(normal.xyz, roughness, 0, 0);    // geometric specular AA (Tokuyoshi & Kaplanyan 2019): no sparkle on bumpy surfaces
    #endif
    float f0 = getF0(normal.a);
    PBRMaterial(normal.a, baseColor.rgb, roughness);
    roughness = HandBloodRoughness(roughness);
    f0 = HandBloodF0(f0);
    #if defined(HAND_BLOOD) && defined(PBR_METAL)
        PBRMetalness = HAND_BLOOD_METAL(PBRMetalness);
    #endif
    #ifdef ACTOR_WET
        roughness = ActorWetRoughness(roughness, wetDrop.z);
    #endif
    [flatten] if (NVR_SkinSurface.x > 0.0f) {    // character skin: no wet shine, unless it is wet
        roughness = max(roughness, NVR_SkinSurface.x);
        #ifdef ACTOR_WET
            roughness = ActorWetRoughness(ActorWetSkinRoughness(roughness), wetDrop.z);
        #endif
        f0 = min(f0, 0.028);
        #ifdef ACTOR_WET
            f0 = lerp(f0, 0.06, ActorWetDraw.x);
        #endif
    }
    float2 material = float2(roughness, f0);
    #ifdef HAIR
        HairSetup(IN.uv.xy, normal.xyz, normal.a);    // takes derivatives: top level
        #ifdef PBR_METAL
            [flatten] if (HairEnabled) PBRMetalness = 0.0f;    // grey hair is not metal
        #endif
    #endif

    #ifndef NO_VERTEX_COLOR
        #if defined(HAIR)
            float4 glow = tex2D(GlowMap, IN.uv.xy);
            baseColor.rgb = (2 * ((IN.vertexColor.g * (EmittanceColor.rgb - 0.5)) + 0.5)) * lerp(baseColor.rgb, glow.rgb, glow.a);
        #elif !defined(OPT)
            baseColor.rgb = useVertexColor <= 0 ? baseColor.rgb : (baseColor.rgb * IN.vertexColor.rgb);
        #else
            baseColor.rgb = baseColor.rgb * IN.vertexColor.rgb;
        #endif
    #endif
    
    // Blood's colour (after the vertex colour: blood is not tinted by it).
    #if defined(ONLY_SPECULAR)
    #elif defined(ONLY_LIGHT)
        baseColor.rgb = HandBloodLightTint(baseColor.rgb);
    #else
        baseColor.rgb = HandBloodAlbedo(baseColor.rgb);
    #endif
    #ifdef ACTOR_WET
        #if !defined(ONLY_SPECULAR)
            baseColor.rgb = ActorWetAlbedo(baseColor.rgb);
        #endif
    #endif
    
    // Optional linear lighting: albedo to linear here, light colours at the call sites, result back to gamma before fog.
    baseColor.rgb = PBRToLinear(baseColor.rgb);
    
    // Vanilla shadows.
    float3 shadowMultiplier = 1.0;
    #if defined(STBB)
        shadowMultiplier = 0.85;
    #elif defined(PROJ_SHADOW)
        float3 shadow = tex2D(ShadowMap, IN.shadowUVs.xy).xyz;
        float shadowMask = tex2D(ShadowMaskMap, IN.shadowUVs.zw).x;
        shadowMultiplier = lerp(1, shadow, shadowMask);
    #endif
    
    #if !defined(DIFFUSE) && !defined(POINT)
        // the sun before the vanilla multiplier (for the forward sun share), then with it (the light colour scales linearly)
        float3 sunLit = getHairSunLighting(IN.lightDir.xyz, PBRToLinear(PSLightColor[0].rgb), IN.viewDir.xyz, normal.xyz, baseColor.rgb, material);
        float3 lighting = sunLit * PBRToLinear(shadowMultiplier);
    #else
        const float3 sunLit = 0;
        // Pointlights only.
        float3 lighting = getHairPointLighting(IN.lightDir.xyz, IN.lightDir.w, PBRToLinear(PSLightColor[0].rgb * shadowMultiplier), IN.viewDir.xyz, normal.xyz, baseColor.rgb, material);
    #endif
    
    // Self emmitance.
    #ifdef SI
        float3 glow = tex2D(GlowMap, IN.uv.xy).rgb;
        lighting += baseColor.rgb * PBRToLinear(glow.rgb * EmittanceColor.rgb);
    #endif
    
    float3 ambientLit = 0;
    #ifdef HAS_AMBIENT
        // Baked occlusion: the vertex colour (not in the AD passes, where it is absent, nor on hair, where it is a tint).
        float ao = 1.0;
        #if !defined(NO_VERTEX_COLOR) && !defined(HAIR)
            ao = saturate(max(IN.vertexColor.r, max(IN.vertexColor.g, IN.vertexColor.b)));
        #endif
        ambientLit = getAmbientLightingPBR(PBRToLinear(AmbientColor.rgb), baseColor.rgb, normal.xyz, IN.viewDir.xyz, IN.up, material, ao);
        #ifdef HAIR
            [flatten] if (HairDebug) ambientLit = 0;
        #endif
        #if defined(ACTOR_WET) && !defined(HAIR)
            ambientLit += ActorWetSheen(PBRToLinear(AmbientColor.rgb), dot(normal.xyz, safeNormalize(IN.viewDir.xyz)), wetDrop.z, NVR_SkinSurface.x > 0.0f ? 1.0f : 0.35f);
        #endif
        lighting += ambientLit;
    #endif
    
    // Other light sources.
    #if LIGHTS > 1 || NUM_PT_LIGHTS > 1
        lighting += getHairPointLighting(IN.light2Dir.xyz, IN.light2Dir.w, PBRToLinear(PSLightColor[1].rgb), IN.viewDir.xyz, normal.xyz, baseColor.rgb, material);
    #endif
    
    #if LIGHTS > 2 || NUM_PT_LIGHTS > 2
        lighting += getHairPointLighting(IN.light3Dir.xyz, IN.light3Dir.w, PBRToLinear(PSLightColor[2].rgb), IN.viewDir.xyz, normal.xyz, baseColor.rgb, material);
    #endif
    
    #if !defined(ONLY_LIGHT) && !defined(DIFFUSE) && !defined(ONLY_SPECULAR)
        const bool firstPass = true;
    #else
        const bool firstPass = false;
    #endif
    #ifdef FORWARD_MARK
        // total as if the vanilla multiplier were not on the sun (the screen pass shadows that share of the pixel)
        const float sunShare = ForwardSunShare(sunLit, lighting - sunLit * PBRToLinear(shadowMultiplier) + sunLit);
    #endif
    lighting = PBRToGamma(lighting);
    ambientLit = PBRToGamma(ambientLit);
    
    bool debugActive = PBRDebugActive();
    if (debugActive)
        lighting = PBRDebugView(lighting, ambientLit, firstPass, roughness, f0, PBRMetalness, normal.xyz);
    
    float3 finalColor = lighting.rgb;
    
    // Fog.
    #ifndef NO_FOG
        #ifndef OPT
            finalColor.rgb = (useFog <= 0.0 || debugActive ? finalColor.rgb : lerp(finalColor.rgb, IN.fogColor.rgb, IN.fogColor.a));
        #else
            finalColor.rgb = debugActive ? finalColor.rgb : lerp(finalColor.rgb, IN.fogColor.rgb, IN.fogColor.a);
        #endif
    #endif
    
    finalColor.rgb = PBRMaterialDebug(finalColor.rgb, baseColor.rgb);
    // no NaN/negative/Inf pixels (they showed as black blocks). The cap keeps several additive light passes on one pixel inside fp16
    // (65504): at 60000 two passes overflowed to +inf, which the tonemap turned into black.
    finalColor.rgb = min(max(finalColor.rgb, 0.0), 4096.0);
    OUT.color.rgb = finalColor.rgb;
    
    #if defined(DIFFUSE)
        OUT.color.a = 1;
    #elif defined(ONLY_SPECULAR)
        OUT.color.a = weight(finalColor.rgb);
    #elif defined(ONLY_LIGHT)
        OUT.color.a = baseColor.a;
    #else
        OUT.color.a = baseColor.a * AmbientColor.a;
    #endif
    #ifdef FORWARD_MARK
        OUT.color = ForwardDebugColor(IN.forwardPos, sunShare, OUT.color);
        OUT.mark = ForwardMark(IN.forwardPos, sunShare);
    #endif

    return OUT;
}

#elif defined(PS) && LIGHTS >= 4

#if LIGHTS > 4
    #define MAX_LIGHTS 6
#elif LIGHTS > 3 && !defined(SPECULAR)
    #define MAX_LIGHTS 4
#else
    #define MAX_LIGHTS 3
#endif

struct PS_INPUT {
    float4 vertexColor : COLOR0;
    float4 fogColor : COLOR1;
    float4 sPosition : POSITION;
    float4 uv : TEXCOORD0;          // .zw = forward shadow position .xy
    float4 lPosition : TEXCOORD1;   // .w = forward shadow position .z
    float4 lightDir : TEXCOORD2_centroid;  // .w = .x of viewDir
    float4 light2 : TEXCOORD3_centroid; // .w = .y of viewDir
    float4 light3 : TEXCOORD4_centroid; // .w = .z of viewDir
#if MAX_LIGHTS > 3
    float4 light4 : TEXCOORD5_centroid;
#endif
#if MAX_LIGHTS > 4
    float4 light5 : TEXCOORD6_centroid;
    float4 light6 : TEXCOORD7_centroid;
#else
    float3 up : TEXCOORD6_centroid;
#endif
};

struct PS_OUTPUT {
    float4 color : COLOR0;
#ifdef FORWARD_MARK
    float4 mark : COLOR1;
#endif
};

sampler2D BaseMap : register(s0);
sampler2D NormalMap : register(s1);

float4 AmbientColor : register(c1);

float4 PSLightColor[10] : register(c3);
float4 PSLightPosition[8] : register(c19);

#ifndef OPT
    float4 EmittanceColor : register(c2);

    float4 Toggles : register(c27);

    #define lightsUsed EmittanceColor.a
    #define lightOffset 0
    #define glossPow Toggles.z
#else
    #define lightsUsed PSLightColor[0].a
    #define lightOffset 1
    #define glossPow PSLightColor[1].w
#endif

PS_OUTPUT main(PS_INPUT IN) {
    PS_OUTPUT OUT;

    float4 baseColor = tex2D(BaseMap, IN.uv.xy);
    baseColor.a = FoliageObjectAlpha(baseColor.a, IN.uv.xy, float4(IN.lPosition.xyz, 1.0f));
    
    #ifndef OPT
        clip(AmbientColor.a >= 1 ? 0 : (baseColor.a - alphaTestRef));
    #endif
    
    #ifndef OPT
        const float3 baseVertexColor = useVertexColor <= 0 ? float3(1, 1, 1) : IN.vertexColor.rgb;
    #else
        const float3 baseVertexColor = IN.vertexColor.rgb;
    #endif
    
    #ifndef OPT
        baseColor.rgb = useVertexColor <= 0 ? baseColor.rgb : (baseColor.rgb * IN.vertexColor.rgb);
    #else
        baseColor.rgb = baseColor.rgb * IN.vertexColor.rgb;
    #endif
    const float ao = saturate(max(baseVertexColor.r, max(baseVertexColor.g, baseVertexColor.b)));
    HandBlood(IN.uv.xy, IN.lPosition.xyz, true);    // takes derivatives: top level
    baseColor.rgb = HandBloodAlbedo(baseColor.rgb);
    #ifdef ACTOR_WET
        baseColor.rgb = ActorWetAlbedo(baseColor.rgb);
    #endif
    baseColor.rgb = PBRToLinear(baseColor.rgb);
    
    float4 normal = tex2D(NormalMap, IN.uv.xy);
    normal.xyz = safeNormalize(expand(normal.xyz));
    
    normal.xyz = HandBloodNormal(normal.xyz);
    #ifdef ACTOR_WET
        const float3 wetDrop = ActorWetDrop(IN.uv.xy);
    #endif
    
    #if defined(OPT) && !defined(SPECULAR)
        float roughness = getRoughness(normal.a);    // PSLightColor[1].w is only the gloss in the specular variant (SLS2035), not in SLS2032
    #else
        float roughness = getRoughness(normal.a, glossPow);
    #endif
    #if PBR_MODE == 1
    roughness = SpecularAA(normal.xyz, roughness, 0, 0);
    #endif
    float f0 = getF0(normal.a);
    PBRMaterial(normal.a, baseColor.rgb, roughness);
    roughness = HandBloodRoughness(roughness);
    f0 = HandBloodF0(f0);
    #if defined(HAND_BLOOD) && defined(PBR_METAL)
        PBRMetalness = HAND_BLOOD_METAL(PBRMetalness);
    #endif
    #ifdef ACTOR_WET
        roughness = ActorWetRoughness(roughness, wetDrop.z);
    #endif
    [flatten] if (NVR_SkinSurface.x > 0.0f) {    // character skin: no wet shine, unless it is wet
        roughness = max(roughness, NVR_SkinSurface.x);
        #ifdef ACTOR_WET
            roughness = ActorWetRoughness(ActorWetSkinRoughness(roughness), wetDrop.z);
        #endif
        f0 = min(f0, 0.028);
        #ifdef ACTOR_WET
            f0 = lerp(f0, 0.06, ActorWetDraw.x);
        #endif
    }
    float2 material = float2(roughness, f0);
    
    // Lighting.
    float3 viewDir = { IN.lightDir.w, IN.light2.w, IN.light3.w };
    
    float att;
    
    #ifndef OPT
        const float4 forwardPos = float4(IN.uv.zw, IN.lPosition.w, 1.0f);
        const float3 sunLit = getSunLighting(IN.lightDir.xyz, PBRToLinear(PSLightColor[0].rgb), viewDir.xyz, normal.xyz, baseColor.rgb, material);
        float3 lighting = sunLit;
    #else
        att = vanillaAtt(PSLightPosition[0].xyz - IN.lPosition.xyz, PSLightPosition[0].w);
        float3 lighting = (0 >= lightsUsed) ? 0.0 : getPointLightLightingAtt(IN.lightDir.xyz, att, PBRToLinear(PSLightColor[0].rgb), viewDir.xyz, normal.xyz, baseColor.rgb, material);
    #endif
    
    att = vanillaAtt(PSLightPosition[lightOffset + 0].xyz - IN.lPosition.xyz, PSLightPosition[lightOffset + 0].w);
    lighting += (1 >= lightsUsed) ? 0.0 : getPointLightLightingAtt(IN.light2.xyz, att, PBRToLinear(PSLightColor[1].rgb), viewDir.xyz, normal.xyz, baseColor.rgb, material);
    
    att = vanillaAtt(PSLightPosition[lightOffset + 1].xyz - IN.lPosition.xyz, PSLightPosition[lightOffset + 1].w);
    lighting += (2 > lightsUsed) ? 0.0 : getPointLightLightingAtt(IN.light3.xyz, att, PBRToLinear(PSLightColor[2].rgb), viewDir.xyz, normal.xyz, baseColor.rgb, material);
    
    #if MAX_LIGHTS > 3
        att = vanillaAtt(PSLightPosition[lightOffset + 2].xyz - IN.lPosition.xyz, PSLightPosition[lightOffset + 2].w);
        lighting += (3 > lightsUsed) ? 0.0 : getPointLightLightingAtt(IN.light4.xyz, att, PBRToLinear(PSLightColor[3].rgb), viewDir.xyz, normal.xyz, baseColor.rgb, material);
    #endif
    
    #if MAX_LIGHTS > 4
        att = vanillaAtt(PSLightPosition[3].xyz - IN.lPosition.xyz, PSLightPosition[3].w);
        lighting += (4 > lightsUsed) ? 0.0 : getPointLightLightingAtt(IN.light5.xyz, att, PBRToLinear(PSLightColor[4].rgb), viewDir.xyz, normal.xyz, baseColor.rgb, material);
    
        att = vanillaAtt(PSLightPosition[4].xyz - IN.lPosition.xyz, PSLightPosition[4].w);
        lighting += (5 > lightsUsed) ? 0.0 : getPointLightLightingAtt(IN.light6.xyz, att, PBRToLinear(PSLightColor[5].rgb), viewDir.xyz, normal.xyz, baseColor.rgb, material);
    #endif
    
    #if MAX_LIGHTS > 4
        const float3 worldUp = float3(IN.light4.w, IN.light5.w, IN.light6.w);
    #else
        const float3 worldUp = IN.up;
    #endif
    float3 ambientLit = getAmbientLightingPBR(PBRToLinear(AmbientColor.rgb), baseColor.rgb, normal.xyz, viewDir.xyz, worldUp, material, ao);
    #ifdef ACTOR_WET
        ambientLit += ActorWetSheen(PBRToLinear(AmbientColor.rgb), dot(normal.xyz, safeNormalize(viewDir)), wetDrop.z, NVR_SkinSurface.x > 0.0f ? 1.0f : 0.35f);
    #endif
    lighting += ambientLit;
    
    #ifdef FORWARD_MARK
        const float sunShare = ForwardSunShare(sunLit, lighting);
    #endif
    lighting = PBRToGamma(lighting);
    ambientLit = PBRToGamma(ambientLit);
    
    bool debugActive = PBRDebugActive();
    if (debugActive)
        lighting = PBRDebugView(lighting, ambientLit, true, roughness, f0, PBRMetalness, normal.xyz);
    
    // TODO: Vanilla attenuates the full specular term by IN.lPosition.w for some reason. Is this a problem?
    float3 finalColor = lighting;
    
    #ifndef OPT
        finalColor.rgb = (useFog <= 0.0 || debugActive ? finalColor.rgb : lerp(finalColor.rgb, IN.fogColor.rgb, IN.fogColor.a));
    #else
        finalColor.rgb = debugActive ? finalColor.rgb : lerp(finalColor.rgb, IN.fogColor.rgb, IN.fogColor.a);
    #endif
    
    finalColor.rgb = PBRMaterialDebug(finalColor.rgb, baseColor.rgb);
    // no NaN/negative/Inf pixels (they showed as black blocks). The cap keeps several additive light passes on one pixel inside fp16
    // (65504): at 60000 two passes overflowed to +inf, which the tonemap turned into black.
    finalColor.rgb = min(max(finalColor.rgb, 0.0), 4096.0);
    OUT.color.rgb = finalColor.rgb;
    OUT.color.a = baseColor.a * AmbientColor.a;
    #ifdef FORWARD_MARK
        OUT.color = ForwardDebugColor(forwardPos, sunShare, OUT.color);
        OUT.mark = ForwardMark(forwardPos, sunShare);
    #endif

    return OUT;
}

#endif // Pixel shaders.
