#if defined(__INTELLISENSE__)
    #include "Pointlights.hlsl"
    #include "PBR.hlsl"
#else
    #include "includes/Pointlights.hlsl"
    #include "includes/PBR.hlsl"
#endif

float4 TESR_PBRData : register(c32);
float4 TESR_PBRExtraData : register(c33);
// x HemisphereStrength, y AmbientSpecular, z LinearLighting, w exterior factor (1 outside, 0 inside).
float4 TESR_PBRAmbientData : register(c34);
float4 TESR_SkyColor : register(c35);
float4 TESR_HorizonColor : register(c36);
float4 TESR_ToneMapping : register(c29); // .w = Linearization (gamma exponent of the image before tonemapping)

// Metal and per-texture material rules (ported from NVR Unofficial Optimized p84, GPL). PBR_METAL is defined when
// [Shaders.PBR.Metal] MetalOn or [Shaders.PBR.MaterialRules] Enabled is on; MATERIAL_RULES with the rules.
float4 NVR_SkinSurface : register(c196); // x least roughness of this draw when it is character skin, else 0
#ifdef PBR_METAL
float4 TESR_PBRMetal     : register(c200); // x strength for textures no rule covers, y grey metal, z colour start, w colour end
float4 TESR_PBRMetalLook : register(c201); // x bare-metal roughness, y polished roughness, z reflections
#ifdef MATERIAL_RULES
float4 TESR_MaterialRule  : register(c197); // x rule found, y metal strength, z 2 = full metal, w reflections
float4 TESR_MaterialRough : register(c198); // x,y roughness range (x < 0: none), z debug view
float4 TESR_MaterialTint  : register(c199); // debug colour of the class
#endif
static float PBRMetalness = 0.0f;
static float PBRReflections = 1.0f;

float getMetalMask(float specMask) {
    return smoothstep(0.05f, 0.45f, specMask);
}

float getMetalStrength() {
    #ifdef MATERIAL_RULES
        if (TESR_MaterialRule.x > 0.0f) return TESR_MaterialRule.y;
    #endif
    return TESR_PBRMetal.x;
}

float getDerivedMetallic(float specMask, float3 albedo) {
    float peak = max(max(albedo.r, albedo.g), albedo.b);
    float chroma = (peak - min(min(albedo.r, albedo.g), albedo.b)) / max(peak, 0.001f);
    float greyness = 1.0f - smoothstep(TESR_PBRMetal.z, max(TESR_PBRMetal.w, TESR_PBRMetal.z + 0.001f), chroma);
    #ifdef MATERIAL_RULES
        [branch] if (TESR_MaterialRule.x > 0.0f && TESR_MaterialRule.z > 1.5f) return TESR_MaterialRule.y;
    #endif
    return saturate(greyness * lerp(TESR_PBRMetal.y, 1.0f, getMetalMask(specMask)) * getMetalStrength());
}

float getMetalRoughness(float specMask) {
    float roughness = lerp(TESR_PBRMetalLook.x, TESR_PBRMetalLook.y, getMetalMask(specMask));
    #ifdef MATERIAL_RULES
        [flatten] if (TESR_MaterialRule.x > 0.0f && TESR_MaterialRough.x >= 0.0f)
            roughness = lerp(TESR_MaterialRough.y, TESR_MaterialRough.x, getMetalMask(specMask));
    #endif
    return roughness;
}

// Sets PBRMetalness / PBRReflections for this pixel and moves the roughness to the rule's or the metal's. Metal only where the pass has a
// specular lobe (a diffuse-only pass would turn a metal black).
void PBRMaterial(float specMask, float3 albedo, inout float roughness) {
    PBRMetalness = 0.0f;
    PBRReflections = 1.0f;
    #ifdef MATERIAL_RULES
        [flatten] if (TESR_MaterialRule.x > 0.0f) {
            PBRReflections = TESR_MaterialRule.w;
            [flatten] if (TESR_MaterialRough.x >= 0.0f)
                roughness = lerp(TESR_MaterialRough.x, TESR_MaterialRough.y, saturate(1.0f - specMask));
        }
    #endif
    // Not in the added specular passes (2x_SPECULAR*): they have no base map, so the albedo is white, which reads as grey metal and
    // gave the whole surface a white mirror sheen in the multi-pass path (the same surface drawn in one pass used its real colour).
    #if defined(SPECULAR) && !defined(ONLY_SPECULAR)
        PBRMetalness = getDerivedMetallic(specMask, albedo);
        roughness = lerp(roughness, getMetalRoughness(specMask), PBRMetalness);
        PBRReflections *= lerp(1.0f, TESR_PBRMetalLook.z, PBRMetalness);
    #endif
}

float3 PBRMaterialDebug(float3 color, float3 albedo) {
    #ifdef MATERIAL_RULES
        [branch] if (TESR_MaterialRough.z > 0.5f) {
            #ifdef ONLY_LIGHT
                return 0.0f;
            #else
                float dim = luma(albedo) * 0.35f;
                return TESR_MaterialRule.x > 0.0f ? lerp(dim.xxx, TESR_MaterialTint.rgb, 0.7f) : dim.xxx;
            #endif
        }
    #endif
    return color;
}
#else
#define PBRMetalness 0.0f
#define PBRReflections 1.0f
#define PBRMaterial(specMask, albedo, roughness)
#define PBRMaterialDebug(color, albedo) (color)
#endif

// Material inputs from what FNV assets hold.
// specMask: the normal map's alpha, vanilla's specular strength mask ("how shiny"), which maps to reflectance, not roughness.
// glossExp: the mesh's Blinn-Phong exponent (Toggles.z). The code uses alpha = roughness^2, so roughness = (2 / (n + 2))^0.25.
// TESR_PBRExtraData: y = DebugView, z = SpecularLevel, w = GlossInfluence (0 = old rule: roughness from the mask alone).
float getRoughness(float specMask) {
    return saturate(max(0.043, 1 - specMask) * TESR_PBRData.y);
}

float getRoughness(float specMask, float glossExp) {
    float fromMask = max(0.043, 1 - specMask);
    float fromGloss = pow(2.0 / (max(glossExp, 0.0) + 2.0), 0.25);
    // A weak mask means a rough surface whatever the exponent says.
    float fromBoth = lerp(1.0, fromGloss, sqrt(saturate(specMask)));
    return saturate(max(0.043, lerp(fromMask, fromBoth, TESR_PBRExtraData.w)) * TESR_PBRData.y);
}

// Dielectric reflectance at normal incidence: 0.04 for a full mask times SpecularLevel, never fully matte.
float getF0(float specMask) {
    return clamp(0.04 * saturate(specMask) * TESR_PBRExtraData.z, 0.02, 0.2);
}

// Vanilla
float3 getVanillaLighting(float3 lightDir, float radius, float3 lightColor, float3 viewDir, float3 normal, float3 albedo, float gloss, float glossPower) {
    float att = vanillaAtt(lightDir, radius);
    
    lightDir = safeNormalize(lightDir);
    viewDir = safeNormalize(viewDir);
    float3 halfwayDir = safeNormalize(lightDir + viewDir);
    
    float NdotL = shades(normal.xyz, lightDir.xyz);
    
    #if defined(ONLY_SPECULAR)
        float specStrength = gloss * pow(abs(shades(normal.xyz, halfwayDir.xyz)), glossPower);
        float3 lighting = saturate(((0.2 >= NdotL ? (specStrength * saturate(NdotL + 0.5)) : specStrength) * lightColor.rgb) * att);
    #elif defined(SPECULAR)
        float specStrength = gloss * pow(abs(shades(normal.xyz, halfwayDir.xyz)), glossPower);
        float3 lighting = albedo.rgb * NdotL * lightColor.rgb * att;
        lighting += saturate(((0.2 >= NdotL ? (specStrength * saturate(NdotL + 0.5)) : specStrength) * lightColor.rgb) * att);
    #else
        float3 lighting = albedo.rgb * NdotL * lightColor.rgb * att;
    #endif
    
    return lighting;
}

float3 getVanillaLightingAtt(float3 lightDir, float att, float3 lightColor, float3 viewDir, float3 normal, float3 albedo, float gloss, float glossPower) {
    lightDir = safeNormalize(lightDir);
    viewDir = safeNormalize(viewDir);
    float3 halfwayDir = safeNormalize(lightDir + viewDir);
    
    float NdotL = shades(normal.xyz, lightDir.xyz);
    
    #if defined(ONLY_SPECULAR)
        float specStrength = gloss * pow(abs(shades(normal.xyz, halfwayDir.xyz)), glossPower);
        float3 lighting = saturate(((0.2 >= NdotL ? (specStrength * saturate(NdotL + 0.5)) : specStrength) * lightColor.rgb) * att);
    #elif defined(SPECULAR)
        float specStrength = gloss * pow(abs(shades(normal.xyz, halfwayDir.xyz)), glossPower);
        float3 lighting = albedo.rgb * NdotL * lightColor.rgb * att;
        lighting += saturate(((0.2 >= NdotL ? (specStrength * saturate(NdotL + 0.5)) : specStrength) * lightColor.rgb) * att);
    #else
        float3 lighting = albedo.rgb * NdotL * lightColor.rgb * att;
    #endif
    
    return lighting;
}

// PBR
// Least roughness of the direct-light specular. The scene target is fp16 (max 65504) and the game's light passes add up (ONE/ONE).
// With the old 0.043 floor, a high gloss exponent with a strong mask (polished floors, bar tops) gave GGX peaks of 10^4-10^5 per light:
// two passes on one pixel overflowed to +inf, the tonemap turned that into NaN and the surface went black (interiors, many lamps).
// 0.089 is the floor Filament uses for half-precision targets (MIN_PERCEPTUAL_ROUGHNESS, mediump). Ambient and DebugView keep the real value.
#define PBR_MIN_ROUGHNESS 0.089

float3 getPointLightLighting(float3 lightDir, float radius, float3 lightColor, float3 viewDir, float3 normal, float3 albedo, float2 material) {
    material.x = max(material.x, PBR_MIN_ROUGHNESS);
    lightColor = lightColor * TESR_PBRData.z;
    albedo = lerp(luma(albedo), albedo, TESR_PBRExtraData.x);
    
    float att = vanillaAtt(lightDir, radius);
    
    #if defined(ONLY_SPECULAR)
        return att * PBRSpecular(PBRMetalness, material.x, material.y, albedo, normal, viewDir, lightDir, lightColor);
    #elif defined(SPECULAR)
        return att * PBR(PBRMetalness, material.x, material.y, albedo, normal, viewDir, lightDir, lightColor);
    #else
        return att * PBRDiffuse(PBRMetalness, material.x, material.y, albedo, normal, viewDir, lightDir, lightColor);
    #endif
}

float3 getPointLightLightingAtt(float3 lightDir, float att, float3 lightColor, float3 viewDir, float3 normal, float3 albedo, float2 material) {
    material.x = max(material.x, PBR_MIN_ROUGHNESS);
    lightColor = lightColor * TESR_PBRData.z;
    albedo = lerp(luma(albedo), albedo, TESR_PBRExtraData.x);
    
    #if defined(ONLY_SPECULAR)
        return att * PBRSpecular(PBRMetalness, material.x, material.y, albedo, normal, viewDir, lightDir, lightColor);
    #elif defined(SPECULAR)
        return att * PBR(PBRMetalness, material.x, material.y, albedo, normal, viewDir, lightDir, lightColor);
    #else
    return att * PBRDiffuse(PBRMetalness, material.x, material.y, albedo, normal, viewDir, lightDir, lightColor);
    #endif
}

float3 getSunLighting(float3 lightDir, float3 lightColor, float3 viewDir, float3 normal, float3 albedo, float2 material) {
    material.x = max(material.x, PBR_MIN_ROUGHNESS);
    lightColor = lightColor * TESR_PBRData.z;
    albedo = lerp(luma(albedo), albedo, TESR_PBRExtraData.x);
    
    #if defined(ONLY_SPECULAR)
        return PBRSunSpecular(PBRMetalness, material.x, material.y, albedo, normal, viewDir, lightDir, lightColor);
    #elif defined(SPECULAR)
        return PBRSun(PBRMetalness, material.x, material.y, albedo, normal, viewDir, lightDir, lightColor);
    #else
        return PBRDiffuse(PBRMetalness, material.x, material.y, albedo, normal, viewDir, lightDir, lightColor);
    #endif
}

float3 getAmbientLighting(float3 ambient, float3 albedo) {
    return ambient * TESR_PBRData.w * albedo;
}

// Linear lighting (optional). The scene is lit in gamma space and linearized once, later, by the HDR blend pass.
// With LinearLighting on, the PBR math runs in linear colour and each pass is converted back to gamma encoding.
float PBRGamma() {
    return max(TESR_ToneMapping.w, 1.0);
}

float3 PBRToLinear(float3 color) {
    if (TESR_PBRAmbientData.z > 0.5)
        return pows(color, PBRGamma());
    return color;
}

float3 PBRToGamma(float3 color) {
    if (TESR_PBRAmbientData.z > 0.5)
        return pows(color, 1.0 / PBRGamma());
    return color;
}

// Environment BRDF (the scale and bias applied to F0), a closed-form fit of the split-sum integral.
// Source: Brian Karis, "Physically Based Shading on Mobile" (2014), https://www.unrealengine.com/blog/physically-based-shading-on-mobile
// (based on Lazarov 2013). Our own code layout; the fit constants are the published ones. Result: x = scale, y = bias.
float2 EnvBRDFApprox(float roughness, float NdotV) {
    const float4 fitA = float4(-1.0, -0.0275, -0.572, 0.022);
    const float4 fitB = float4(1.0, 0.0425, 1.04, -0.04);
    float4 r = roughness * fitA + fitB;
    float a004 = min(r.x * r.x, exp2(-9.28 * NdotV)) * r.x + r.y;
    return float2(-1.04, 1.04) * a004 + r.zw;
}

// Specular occlusion from the ambient occlusion and view angle.
// Source: Filament material documentation 5.6.2 (computeSpecularAO), https://google.github.io/filament/main/filament.html
// Filament is Apache-2.0 (Copyright Google LLC). Used for indirect specular only.
float computeSpecularAO(float NoV, float ao, float roughness) {
    return clamp(pow(NoV + ao, exp2(-16.0 * roughness - 1.0)) - 1.0 + ao, 0.0, 1.0);
}

// Ambient light with a sky/ground split and, on specular surfaces, a reflection of the sky gradient. First (ambient) pass only.
// All vectors are in tangent space, like the rest of the lighting: `up` is world up in that space (VS: mul(tbn, (0, 0, 1)),
// exact for yaw-only objects), so dot(normal, up) is the "faces the sky" cosine.
//   Diffuse:  flat ambient redistributed over the hemisphere, average unchanged (ground (1 - s), sky (1 + s)), sky colour tinted in
//             outdoors; times (1 - F) for energy. Our own simplification of the Filament irradiance term (5.3: indirect diffuse = irradiance * Fd_Lambert).
//   Specular: sky gradient (horizon -> sky above, -> ground below) along the reflection vector, blurred toward its average by roughness,
//             times the environment BRDF, a horizon fade (Filament 5.6.2, credit Jeff Russell 2015) and the specular occlusion above.
float3 getAmbientLightingPBR(float3 ambient, float3 albedo, float3 normal, float3 viewDir, float3 up, float2 material, float ao) {
    normal = safeNormalize(normal);
    viewDir = safeNormalize(viewDir);
    up = safeNormalize(up);
    
    const float hemi = saturate(TESR_PBRAmbientData.x);
    const float ext = TESR_PBRAmbientData.w;
    const float ground = 1.0 - hemi;
    
    const float roughness = material.x;
    const float NdotV = max(dot(normal, viewDir), 1e-4);
    const float2 envAB = EnvBRDFApprox(roughness, NdotV);
    // Ambient must not change with the camera angle (the user saw whole rock faces brighten and darken as they turned): non-metals
    // lose only their F0 share (view-independent) and reflect no sky; the angle-dependent sky reflection is for metals only.
    const float fresnel = material.y;
    const float3 metalFresnel = saturate(albedo * envAB.x + envAB.y) * PBRMetalness;
    
    // Diffuse.
    const float nUp = dot(normal, up);
    #if PBR_MODE == 1
    // Mode 1 (ours): no sky-colour tint (the weather's ambient colour is the authored light colour; the sky colour is stylised, purple at night).
    // Darken-only: sky-facing keeps the vanilla ambient, ground-facing gets (1 - s). Never brighter than vanilla.
    const float3 upColor = ambient;
    #else
    // No sky-colour tint here either: the old tint (sky colour divided by its luma) blew a dark blue night sky up into
    // strong blue/purple, so every sky-facing surface turned purple at night (and pale blue by day). Sky-facing gets (1 + s).
    const float3 upColor = ambient * (1.0 + hemi);
    #endif
    const float3 downColor = ambient * ground;
    float3 result = lerp(downColor, upColor, nUp * 0.5 + 0.5) * (1.0 - fresnel) * albedo * (1.0 - PBRMetalness);
    
    #ifdef SPECULAR
        const float3 reflectDir = 2.0 * dot(normal, viewDir) * normal - viewDir;
        const float rUp = dot(reflectDir, up);
        
        const float3 horizonColor = TESR_HorizonColor.rgb;
        const float3 zenithColor = TESR_SkyColor.rgb;
        const float3 groundColor = ambient * ground;
        const float3 skyEnv = lerp(lerp(horizonColor, groundColor, saturate(-rUp)), lerp(horizonColor, zenithColor, sqrt(saturate(rUp))), step(0.0, rUp));
        const float3 indoorEnv = lerp(downColor, upColor, rUp * 0.5 + 0.5);
        float3 env = lerp(indoorEnv, skyEnv, ext);
        
        const float3 skyAverage = (zenithColor + 2.0 * horizonColor + groundColor) * 0.25;
        env = lerp(env, lerp(ambient, skyAverage, ext), saturate(roughness * 1.25));
        
        float horizon = min(1.0 + dot(reflectDir, normal), 1.0);
        horizon *= horizon;
        
        // Metals only (metalFresnel is 0 for non-metals): a sky reflection on rock, wood or sand made them change colour as the camera turned.
        result +=env * metalFresnel * horizon * computeSpecularAO(NdotV, ao, roughness) * TESR_PBRAmbientData.y * PBRReflections;
    #endif
    
    return result * TESR_PBRData.w;
}

// Debug view (Shaders.PBR.Main DebugView): 0 off, 1 roughness, 2 specular level (F0), 3 metallic, 4 normal,
// 5 ambient only, 6 direct only. Views 1-4 only draw in the first (ambient) pass so additive passes add nothing.
bool PBRDebugActive() {
    return TESR_PBRExtraData.y > 0.5;
}

float3 PBRDebugView(float3 lighting, float3 ambientLit, bool firstPass, float roughness, float f0, float metallic, float3 normal) {
    int view = (int)(TESR_PBRExtraData.y + 0.5);
    if (view == 5)
        return ambientLit;
    if (view == 6)
        return lighting - ambientLit;
    if (!firstPass)
        return 0;
    if (view == 1)
        return roughness.xxx;
    if (view == 2)
        return f0.xxx;
    if (view == 3)
        return metallic.xxx;
    return normal * 0.5 + 0.5;
}
