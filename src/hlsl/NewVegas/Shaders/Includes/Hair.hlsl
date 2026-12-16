// Hair lighting ([Shaders.PBR.Hair], object shaders with HAIR): two shifted Kajiya-Kay highlight lobes (Scheuermann,
// "Practical real-time hair rendering and shading", 2004) and a soft wrapped diffuse. All vectors are in tangent space,
// where the strands run along a constant axis: V (the second axis) on FNV and Character Kit Remake hair textures.
// TESR_HairData:  x primary shift, y secondary shift, z primary gloss, w secondary gloss.
// TESR_HairData2: x primary strength, y secondary strength, z softness, w mode: 0 off, 1 strands along V, 2 along U,
//                 negative = the same, showing the highlights only (debug view).
#ifndef HAIR_INCLUDED
#define HAIR_INCLUDED

float4 TESR_HairData  : register(c202);
float4 TESR_HairData2 : register(c203);

static float3 HairT1 = float3(0, 1, 0);
static float3 HairT2 = float3(0, 1, 0);
static float HairSparkle = 1.0f;
static float HairSpecMask = 1.0f;

#define HairEnabled (abs(TESR_HairData2.w) > 0.5f)
#define HairDebug (TESR_HairData2.w < -0.5f)

float HairNoise(float2 p) {
    const float2 i = floor(p);
    float2 f = frac(p);
    f = f * f * (3.0f - 2.0f * f);
    const float4 h = frac(sin(float4(dot(i, float2(127.1f, 311.7f)), dot(i + float2(1, 0), float2(127.1f, 311.7f)),
        dot(i + float2(0, 1), float2(127.1f, 311.7f)), dot(i + float2(1, 1), float2(127.1f, 311.7f)))) * 43758.5453f);
    return lerp(lerp(h.x, h.y, f.x), lerp(h.z, h.w, f.x), f.y);
}

// Shifted strand directions and the sparkle for this pixel. Takes derivatives: call outside dynamic branches.
// specMask: the normal map's alpha, as the PBR lobes use it.
void HairSetup(float2 uv, float3 normal, float specMask) {
    // FNV and Character Kit hair masks are nearly empty (median 0), so it scales the highlights from a floor up
    HairSpecMask = lerp(0.35f, 1.0f, saturate(specMask * 4.0f));
    const bool alongU = abs(TESR_HairData2.w) > 1.5f;
    const float3 T = alongU ? float3(1, 0, 0) : float3(0, 1, 0);
    const float2 p = alongU ? uv.yx : uv;    // x across the strands, y along them
    const float2 cells = p * float2(160.0f, 6.0f);
    // the noise fades out once its cells get smaller than a pixel (no crawling hair in the distance)
    const float fade = saturate(2.0f - 2.0f * max(abs(ddx(cells.x)), abs(ddy(cells.x))));
    const float n = (HairNoise(cells) - 0.5f) * 0.25f * fade;
    HairT1 = normalize(T + (TESR_HairData.x + n) * normal);
    HairT2 = normalize(T + (TESR_HairData.y + n) * normal);
    HairSparkle = lerp(1.0f, 2.0f * HairNoise(cells * float2(2.0f, 4.0f) + 17.0f), fade);
}

float HairLobe(float3 T, float3 halfway, float gloss) {
    const float TdotH = dot(T, halfway);
    return smoothstep(-1.0f, 0.0f, TdotH) * pow(max(1.0f - TdotH * TdotH, 1e-4f), 0.5f * max(gloss, 1.0f));
}

// One light on hair. Diffuse in the passes that light with diffuse, highlights in the passes that have specular (the
// same split as the PBR lobes they replace, so nothing is added twice).
float3 HairLight(float3 lightDir, float3 lightColor, float3 viewDir, float3 normal, float3 albedo, float f0) {
    lightDir = safeNormalize(lightDir);
    viewDir = safeNormalize(viewDir);
    normal = safeNormalize(normal);
    lightColor *= TESR_PBRData.z;
    // wet hair: strands stick together, so it is darker with tighter and stronger highlights
    float shine = 1.0f, strength = 1.0f, mask = HairSpecMask;
    #ifdef ACTOR_WET
        albedo *= 1.0f - 0.45f * ActorWetDraw.x;
        shine = 1.0f + 1.2f * ActorWetDraw.x;
        strength = 1.0f + 1.2f * ActorWetDraw.x;
        mask = lerp(mask, 1.0f, ActorWetDraw.x);
    #endif
    albedo = lerp(luma(albedo), albedo, TESR_PBRExtraData.x);
    const float NdotL = dot(normal, lightDir);

    float3 result = 0.0f;
    #if !defined(ONLY_SPECULAR)
        const float soft = saturate(TESR_HairData2.z);
        const float diffuse = lerp(saturate(NdotL), lerp(0.25f, 1.0f, saturate(NdotL)), soft);
        if (!HairDebug)
            result += (1.0f - f0) * albedo * diffuse * lightColor;
    #endif

    #if defined(SPECULAR)
        const bool highlights = true;
    #else
        const bool highlights = HairDebug;
    #endif
    if (highlights) {
        const float3 halfway = safeNormalize(viewDir + lightDir);
        float3 spec = HairLobe(HairT1, halfway, TESR_HairData.z * shine) * TESR_HairData2.x;
        // the tinted lobe needs the hair colour, which the specular-only passes don't have
        #if !defined(ONLY_SPECULAR)
            spec += HairLobe(HairT2, halfway, TESR_HairData.w * shine) * TESR_HairData2.y * HairSparkle * albedo;
        #endif
        // no highlight from a light behind the hair
        result += spec * (mask * strength) * saturate(NdotL + 0.25f) * lightColor;
    }
    return result;
}

float3 getHairSunLighting(float3 lightDir, float3 lightColor, float3 viewDir, float3 normal, float3 albedo, float2 material) {
    [branch] if (HairEnabled)
        return HairLight(lightDir, lightColor, viewDir, normal, albedo, material.y);
    return getSunLighting(lightDir, lightColor, viewDir, normal, albedo, material);
}

float3 getHairPointLighting(float3 lightDir, float radius, float3 lightColor, float3 viewDir, float3 normal, float3 albedo, float2 material) {
    [branch] if (HairEnabled)
        return vanillaAtt(lightDir, radius) * HairLight(lightDir, lightColor, viewDir, normal, albedo, material.y);
    return getPointLightLighting(lightDir, radius, lightColor, viewDir, normal, albedo, material);
}

#endif
