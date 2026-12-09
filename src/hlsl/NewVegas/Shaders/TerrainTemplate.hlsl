//  Template for terrain shaders for blending up to 7 textures and using up to 8 pointlights.

#if defined(__INTELLISENSE__)
    #define PS
    #define NUM_PT_LIGHTS 24
#endif

#define TERRAIN

#define REVERSED_DEPTH

#ifndef TEX_COUNT
    #define TEX_COUNT 1
#endif

#if defined(NUM_PT_LIGHTS) && (NUM_PT_LIGHTS > 24)
    #define NUM_PT_LIGHTS 24
#endif

#ifndef TERRAIN_BLEND
    #define TERRAIN_BLEND 0
#endif

#include "includes/Helpers.hlsl"
#include "includes/Terrain.hlsl"
#include "includes/ForwardShadow.hlsl"
#include "includes/Parallax.hlsl"

struct VS_INPUT {
    float4 position : POSITION;
    float3 tangent : TANGENT;
    float3 binormal : BINORMAL;
    float3 normal : NORMAL;
    float4 uv : TEXCOORD0;
    float4 vertex_color : COLOR0;
    float4 blend_0 : TEXCOORD1;
    float4 blend_1 : TEXCOORD2;
};

struct VS_OUTPUT {
    float4 blend_0 : COLOR0;
    float4 blend_1 : COLOR1;
    float4 sPosition : POSITION;
    float2 uv : TEXCOORD0;
    float3 vertex_color : TEXCOORD1;
#if TERRAIN_BLEND
    float4 lPosition : TEXCOORD2;	// w = view depth
#else
    float3 lPosition : TEXCOORD2;
#endif
    float4 tangent : TEXCOORD3;	// w = camera-relative world position (forward shadows)
    float4 binormal : TEXCOORD4;	// w = camera-relative world position (forward shadows)
    float4 normal : TEXCOORD5;	// w = camera-relative world position (forward shadows)
    float4 projectionPosition : TEXCOORD6;
    float3 viewPosition : TEXCOORD7;
};

#ifdef VS

row_major float4x4 ModelViewProj : register(c0);

float4 FogParam : register(c14);
float3 FogColor : register(c15);
float4 EyePosition : register(c16);

VS_OUTPUT main(VS_INPUT IN) {
    VS_OUTPUT OUT;

    float4 posPS = mul(float4x4(ModelViewProj[0].xyzw, ModelViewProj[1].xyzw, ModelViewProj[2].xyzw, ModelViewProj[3].xyzw), IN.position.xyzw);

    OUT.blend_0 = IN.blend_0;
    OUT.blend_1 = IN.blend_1;
    
    OUT.sPosition.xyzw = posPS;
    OUT.uv.xy = IN.uv.xy;
    OUT.vertex_color.xyz = clamp(IN.vertex_color.rgb, 0.0f, 1.0f);
    OUT.lPosition.xyz = IN.position.xyz;
#if TERRAIN_BLEND
    OUT.lPosition.w = posPS.w;
#endif
    OUT.tangent.xyz = IN.tangent.xyz;
    OUT.binormal.xyz = IN.binormal.xyz;
    OUT.normal.xyz = IN.normal.xyz;
    OUT.projectionPosition.xyzw = posPS;
    OUT.viewPosition.xyz = EyePosition.xyz;

    float3 forwardPos = ForwardShadowPosition(posPS).xyz;
    OUT.tangent.w = forwardPos.x;
    OUT.binormal.w = forwardPos.y;
    OUT.normal.w = forwardPos.z;

    return OUT;
};

#endif  // Vertex shader.

struct PS_INPUT
{
    float2 uv : TEXCOORD0;
    float3 vertex_color : TEXCOORD1_centroid;
#if TERRAIN_BLEND
    float4 lPosition : TEXCOORD2;	// not centroid, same as the VPOS pixel centre the depth is read at
#else
    float3 lPosition : TEXCOORD2_centroid;
#endif
    float4 tangent : TEXCOORD3_centroid;
    float4 binormal : TEXCOORD4_centroid;
    float4 normal : TEXCOORD5_centroid;
    float4 blend_0 : COLOR0;
    float4 blend_1 : COLOR1;
    float4 projectionPosition : TEXCOORD6_centroid;
    float3 viewPosition : TEXCOORD7_centroid;
    float4 sPosition : POSITION1;
#if TERRAIN_BLEND
    float2 screenPos : VPOS;
#endif
};

struct PS_OUTPUT {
    float4 color_0 : COLOR0;
    float4 mark : COLOR1;   // forward shadow mark (Includes/ForwardShadow.hlsl)
};

#ifdef PS

sampler2D BaseMap[7]:register(s0);
sampler2D NormalMap[7]:register(s7);

float4 AmbientColor : register(c1);
float4 SunColor : register(c3);
float4 SunDir : register(c18);

float4 LandSpec[2] : register(c32);
float4 LandHeight[2] : register(c34);
float4 FogParam : register(c36);
float4 FogColor : register(c37);

#ifdef NUM_PT_LIGHTS
float4 PointLightColor[NUM_PT_LIGHTS] : register(c39);
float4 PointLightPosition[NUM_PT_LIGHTS] : register(c63);
float PointLightCount : register(c88);
#endif

#if TERRAIN_BLEND
// Terrain Blending (p84 port, HeightEdge 0): where an object sticks into the land, the land fades out over the part just below its surface.
float4 TESR_TerrainBlendData : register(c176);	// x active, y 1/BlendDistance, z MaxDistance
float4 TESR_TerrainBlendExtra : register(c177);	// x,y 1/size, z noise offset, w Smooth
float4 TESR_TerrainBlendShape : register(c178);	// x GroundWidth, y HeightBlend, z SlopeBlend, w MinPixels
float4 TESR_TerrainBlendProj : register(c179);	// x projection _33, y _43
sampler2D TESR_TerrainBlendDepth : register(s15) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };

float terrainBlendViewDepth(float depth) {
    return abs(TESR_TerrainBlendProj.y / (depth - TESR_TerrainBlendProj.x));
}

struct TerrainBlendGap {
    float covered;
    float width;
    float tangent;
};

float3 terrainBlendObject(float2 uv, float3 landPos, float landViewDepth, float3 eye) {
    float sceneViewDepth = terrainBlendViewDepth(tex2Dlod(TESR_TerrainBlendDepth, float4(uv, 0.0f, 0.0f)).x);
    return eye + (landPos - eye) * (sceneViewDepth / max(landViewDepth, 1e-3f));
}

TerrainBlendGap terrainBlendGap(float2 screenPos, float3 landPos, float landViewDepth, float3 dPx, float3 dPy, float dZx, float dZy, float3 eye, float3 normal) {
    TerrainBlendGap gap;
    gap.width = 0.0f;
    gap.tangent = 0.0f;
    float2 texel = TESR_TerrainBlendExtra.xy;
    float2 uv = (screenPos + 0.5f) * texel;
    float3 o = terrainBlendObject(uv, landPos, landViewDepth, eye);
    gap.covered = dot(landPos - o, normal);
    float tolerance = 1.0f + landViewDepth * 0.001f;
    float blendDistance = 1.0f / TESR_TerrainBlendData.y;
    float limit = blendDistance * 4.0f * max(1.0f, TESR_TerrainBlendShape.z);
    [branch] if (TESR_TerrainBlendData.x > 0.0f && gap.covered > -tolerance && gap.covered < limit) {
        gap.covered = max(gap.covered, 0.0f);
        float3 oR = terrainBlendObject(uv + float2(texel.x, 0.0f), landPos + dPx, landViewDepth + dZx, eye);
        float3 oL = terrainBlendObject(uv - float2(texel.x, 0.0f), landPos - dPx, landViewDepth - dZx, eye);
        float3 oD = terrainBlendObject(uv + float2(0.0f, texel.y), landPos + dPy, landViewDepth + dZy, eye);
        float3 oU = terrainBlendObject(uv - float2(0.0f, texel.y), landPos - dPy, landViewDepth - dZy, eye);
        float3 eR = oR - o, eL = o - oL, eD = oD - o, eU = o - oU;
        float3 ex = length(eR) < length(eL) ? eR : eL;
        float3 ey = length(eD) < length(eU) ? eD : eU;
        float3 ex2 = (length(eR) < 2.0f * length(eL) && length(eL) < 2.0f * length(eR)) ? (length(eR) < length(eL) ? eL : eR) : ex;
        float3 ey2 = (length(eD) < 2.0f * length(eU) && length(eU) < 2.0f * length(eD)) ? (length(eD) < length(eU) ? eU : eD) : ey;
        float3 facet = normalize(cross(dPx, dPy));
        float3 n1 = normalize(cross(ex, ey)), n2 = normalize(cross(ex2, ey)), n3 = normalize(cross(ex, ey2)), n4 = normalize(cross(ex2, ey2));
        float sineFacet = min(min(length(cross(n1, facet)), length(cross(n2, facet))), min(length(cross(n3, facet)), length(cross(n4, facet))));
        float sineNormal = min(min(length(cross(n1, normal)), length(cross(n2, normal))), min(length(cross(n3, normal)), length(cross(n4, normal))));
        float sine = min(sineFacet, sineNormal);
        gap.tangent = sine / max(sqrt(saturate(1.0f - sine * sine)), 1e-3f);
        gap.width = abs(dot(dPx - ex, normal)) + abs(dot(dPy - ey, normal));
    }
    return gap;
}

float getTerrainBlend(TerrainBlendGap gap, float landViewDepth, float slope) {
    float maxDistance = TESR_TerrainBlendData.z;
    if (landViewDepth > maxDistance || gap.covered < 0.0f) return -1.0f;
    float distance = (1.0f / TESR_TerrainBlendData.y) * lerp(1.0f, TESR_TerrainBlendShape.z, saturate(slope * 2.0f));
    distance = min(distance, TESR_TerrainBlendShape.x * gap.tangent);
    if (distance < 0.05f) return -1.0f;
    float range = clamp(gap.width * TESR_TerrainBlendShape.w, distance, distance * 4.0f);
    float keep = saturate(gap.covered / range);
    return lerp(keep, 1.0f, saturate((landViewDepth / maxDistance - 0.75f) * 4.0f));
}

float terrainBlendEdge(float keep, float height) {	// HeightEdge 0: the land texture's height nudges the edge
    return saturate(keep + (height - 0.5f) * TESR_TerrainBlendShape.y * 4.0f * keep * (1.0f - keep));
}

float terrainBlendHeight(float2 uv, float2 dx, float2 dy, int texCount, sampler2D tex[7], float weights[7], float heightStatus[7]) {
    float height = 0.0f;
    [unroll] for (int i = 0; i < texCount; i++)
        height += (heightStatus[i] > 0.0f ? tex2Dgrad(tex[i], uv, dx, dy).a : 0.5f) * weights[i];
    return height;
}

float terrainBlendNoise(float2 screenPos) {
    float2 p = screenPos + 5.588238f * TESR_TerrainBlendExtra.z;
    return frac(52.9829189f * frac(dot(p, float2(0.06711056f, 0.00583715f))));
}
#endif

PS_OUTPUT main(PS_INPUT IN) {
    PS_OUTPUT OUT;

#if TERRAIN_BLEND
    float terrainKeep = -1.0f;
    float3 blendLandPos = IN.lPosition.xyz;
    float blendViewDepth = IN.lPosition.w;
    float3 blendNormal = normalize(IN.normal.xyz);
    TerrainBlendGap blendGap = terrainBlendGap(IN.screenPos, blendLandPos, blendViewDepth, ddx(blendLandPos), ddy(blendLandPos),
        ddx(blendViewDepth), ddy(blendViewDepth), IN.viewPosition.xyz, blendNormal);
    [branch] if (TESR_TerrainBlendData.x > 0.0f) {
        terrainKeep = getTerrainBlend(blendGap, blendViewDepth, 1.0f - blendNormal.z);
        if (TESR_TerrainBlendExtra.w > 0.5f && terrainKeep >= 0.0f && terrainKeep < 0.004f)
            clip(-1.0f);
    }
#endif
    
    int texCount = TEX_COUNT;  // Macro.
    float3 tangent = normalize(IN.tangent.xyz);
    float3 binormal = normalize(IN.binormal.xyz);
    float3 normal = normalize(IN.normal.xyz);
    float3x3 tbn = float3x3(tangent, binormal, normal);
    float3 eyeDir = normalize(mul(tbn, IN.viewPosition.xyz - IN.lPosition.xyz));
    float dist = length(IN.viewPosition.xyz - IN.lPosition.xyz);

    float2 dx, dy;
    dx = ddx(IN.uv.xy);
    dy = ddy(IN.uv.xy);
    
    float weights[7] = { 0, 0, 0, 0, 0, 0, 0 };
    float blends[7] = { IN.blend_0.x, IN.blend_0.y, IN.blend_0.z, IN.blend_0.w, IN.blend_1.x, IN.blend_1.y, IN.blend_1.z };
    float spec[7] = { LandSpec[0].x, LandSpec[0].y, LandSpec[0].z, LandSpec[0].w, LandSpec[1].x, LandSpec[1].y, LandSpec[1].z };
    float heightStatus[7] = { LandHeight[0].x, LandHeight[0].y, LandHeight[0].z, LandHeight[0].w, LandHeight[1].x, LandHeight[1].y, LandHeight[1].z };
    float2 offsetUV = getParallaxCoords(dist, IN.uv.xy, dx, dy, eyeDir, texCount, BaseMap, blends, heightStatus, weights);

    float gloss = 0.0f;
    float specExponent = 0.0f;
#if TERRAIN_VARIATION
    StochasticOffsets stochastic = ComputeStochasticOffsets(IN.uv.xy, TESR_TerrainVariationData.x);
    stochastic.tap1Weight = lerp(1.0f, stochastic.tap1Weight, saturate((dist - TESR_TerrainVariationData.z) / max(TESR_TerrainVariationData.w, 1.0f)));
    float tapWeights[7] = { 1, 1, 1, 1, 1, 1, 1 };
    float3 baseColor = blendDiffuseMapsVaried(IN.vertex_color, offsetUV, dx, dy, texCount, BaseMap, weights, stochastic, tapWeights);
    StochasticOffsets stochasticNormals = stochastic;
    stochasticNormals.tap1Weight = lerp(1.0f, stochastic.tap1Weight, saturate(TESR_TerrainVariationExtra.x));
    float3 combinedNormal = blendNormalMapsVaried(offsetUV, dx, dy, texCount, NormalMap, weights, spec, stochasticNormals, tapWeights, gloss, specExponent);
#else
    float3 baseColor = blendDiffuseMaps(IN.vertex_color, offsetUV, dx, dy, texCount, BaseMap, weights);
    float3 combinedNormal = blendNormalMaps(offsetUV, dx, dy, texCount, NormalMap, weights, spec, gloss, specExponent);
#endif

#if TERRAIN_BLEND
    [branch] if (terrainKeep >= 0.0f && terrainKeep < 1.0f && TESR_TerrainBlendShape.y != 0.0f)
        terrainKeep = terrainBlendEdge(terrainKeep, terrainBlendHeight(offsetUV, dx, dy, texCount, BaseMap, weights, heightStatus));
    if (TESR_TerrainBlendExtra.w <= 0.5f && terrainKeep >= 0.0f && terrainKeep < 1.0f)
        clip(terrainKeep - terrainBlendNoise(IN.screenPos));
#endif

    float3 lightTS = mul(tbn, SunDir.xyz);
    float parallaxShadowMultiplier = getParallaxShadowMultipler(dist, offsetUV, dx, dy, lightTS, texCount, blends, heightStatus, BaseMap);
    
    float3 lighting = getSunLighting(lightTS, SunColor.rgb, eyeDir, combinedNormal, AmbientColor.rgb, baseColor, gloss, specExponent, 1.0, parallaxShadowMultiplier);
    const float3 sunLit = lighting - getTerrainAmbient(AmbientColor.rgb, baseColor);	// forward sun share

    #if defined(NUM_PT_LIGHTS)
        [loop] for (int i = 0; i < PointLightCount; i++) {
            float3 pointlightDir = PointLightPosition[i].xyz - IN.lPosition.xyz;
            float att = vanillaAtt(pointlightDir, PointLightPosition[i].w);
        
            [branch]
            if (att > 0.001) {
                pointlightDir = mul(tbn, pointlightDir);
                lighting += getPointLightLighting(pointlightDir, att, PointLightColor[i].rgb, eyeDir, combinedNormal, baseColor, gloss, specExponent);
            }
        }
    #endif
    
    // Per pixel fog.
    float4 fog;
    float3 fogPos = IN.projectionPosition.xyz;
    #ifdef REVERSED_DEPTH
        fogPos.z = IN.projectionPosition.w - IN.projectionPosition.z;
    #endif
    float fogStrength = 1 - saturate((FogParam.x - length(fogPos)) / FogParam.y);
    fog.rgb = FogColor.rgb;
    fog.a = pow(fogStrength, FogParam.z);
    
    const float sunShare = ForwardSunShare(sunLit, lighting);
    float3 finalColor = lighting;
    finalColor = lerp(finalColor, fog.rgb, fog.a); // Apply fog.

    OUT.color_0.a = 1;
#if TERRAIN_BLEND
    if (TESR_TerrainBlendExtra.w > 0.5f && terrainKeep >= 0.0f) OUT.color_0.a = terrainKeep;
#endif
    OUT.color_0.rgb = finalColor;
    OUT.color_0 = ForwardDebugColor(float4(IN.tangent.w, IN.binormal.w, IN.normal.w, 1.0f), sunShare, OUT.color_0);
    OUT.mark = ForwardMark(float4(IN.tangent.w, IN.binormal.w, IN.normal.w, 1.0f), sunShare);

    return OUT;
};

#endif  // Pixel shader.
