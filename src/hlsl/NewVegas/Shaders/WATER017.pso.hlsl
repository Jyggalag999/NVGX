// wading (displacement) water surface shader

float4 EyePos : register(c1);
float4 ShallowColor : register(c2);
float4 DeepColor : register(c3);
float4 ReflectionColor : register(c4);
float4 FresnelRI : register(c5);
float4 BlendRadius : register(c6);
float4 VarAmounts : register(c8);
float4 FogParam : register(c9);
float4 FogColor : register(c10);
float2 DepthFalloff : register(c11);
float4 SunDir : register(c12);
float4 SunColor : register(c13);
float4 TESR_WaveParams : register(c14); // x: choppiness, y:wave width, z: wave speed, w: reflectivity?
float4 TESR_WaterVolume : register(c15); // x: caustic strength, y:shoreFactor, w: turbidity, z: caustic strength S ?
float4 TESR_WaterSettings : register(c16); // x: caustic strength, y:depthDarkness, w: turbidity, z: caustic strength S ?

float4 TESR_GameTime : register(c17);
float4 TESR_HorizonColor : register(c18);
float4 TESR_SunDirection : register(c19);
float4 TESR_WetWorldData : register(c20);
float4 TESR_WaterShorelineParams : register(c21);
float4 TESR_WaterLODColor : register(c22);
float4 TESR_DebugVar : register(c23);
float4 TESR_SunAmount : register(c24);
float4 TESR_WaterIce : register(c25);
float4 TESR_SunAmbient : register(c26);
float4 TESR_CameraPosition : register(c27);

sampler2D ReflectionMap : register(s0);
sampler2D RefractionMap : register(s1);
sampler2D NoiseMap : register(s2);
sampler2D DisplacementMap : register(s3);
sampler2D DepthMap : register(s4);
sampler2D TESR_samplerWater : register(s5) < string ResourceName = "Water\water_NRM.dds"; > = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; ADDRESSW = WRAP; MAGFILTER = ANISOTROPIC; MINFILTER = ANISOTROPIC; MIPFILTER = ANISOTROPIC; } ;
sampler2D TESR_RippleSampler : register(s6) < string ResourceName = "Precipitations\ripples.dds"; > = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };

#include "Includes/Helpers.hlsl"
float4 TESR_WaterFlow : register(c28); // xy: current (units/s), zw: where the wind blows to
float4 TESR_WaterSwell : register(c29); // x: swell strength, y: swell size, z: caustics from above
float4 TESR_WaterOcean : register(c30); // x: FFT ocean strength, y: foam, zw: drift

#define WATER_FLOW
#include "Includes/Water.hlsl"
#include "Includes/WaterCaustics.hlsl"
#include "Includes/SkyDome.hlsl"
#include "Includes/WaterIce.hlsl"
#define SSPR_SCENE(uv) tex2Dlod(RefractionMap, float4(uv, 0, 0))
#include "Includes/WaterSSPR.hlsl"
#if defined(SSPR_MODE)
#define ICE_REFLECTION ((TESR_WaterSSPR.x > 0.5) ? reflection.rgb : getIceReflection(ReflectionMap, reflectionPos, ice))
#else
#define ICE_REFLECTION getIceReflection(ReflectionMap, reflectionPos, ice)
#endif

PS_OUTPUT main(PS_INPUT IN) {
    PS_OUTPUT OUT;

    float4 linSunColor = linearize(SunColor);
    float4 linShallowColor = linearize(ShallowColor);
    float4 linDeepColor = linearize(DeepColor);
    float4 linHorizonColor = linearize(TESR_HorizonColor);

    float3 eyeVector = EyePos.xyz - IN.LTEXCOORD_0.xyz; // vector of camera position to point being shaded
    float3 eyeDirection = normalize(eyeVector);         // normalized eye to world vector (for lighting)
    float distance = length(eyeVector.xy);              // surface distance to eye
    float depth = length(eyeVector);                    // depth distance to eye

    // calculate fog coeffs
    float4 screenPos = getScreenpos(IN);                // point coordinates in screen space for water surface

    float2 waterDepth = tex2Dproj(DepthMap, screenPos).xy;  // x= shallowfog, y = deepfog?
    float depthFog = saturate(invlerp(DepthFalloff.x, DepthFalloff.y, waterDepth.y));
    
    float2 fadedDepth = saturate(lerp(waterDepth, 1, invlerp(0, 4096, distance)));

    IceSurface ice = (IceSurface)0;
    float2 iceWorld = IN.LTEXCOORD_0.xy + TESR_CameraPosition.xy;
    float2 iceDx = ddx(iceWorld);
    float2 iceDy = ddy(iceWorld);
    float iceDepth = lerp(saturate(waterDepth.x * 3), 1, saturate(smoothstep(4096, 4096 * 2, distance)));
    if (TESR_WaterIce.x > 0) ice = getIceSurface(iceWorld, iceDx, iceDy, iceDepth, distance);

    float3 surfaceNormal = getWaveTexture(IN, distance, TESR_WaveParams).xyz;
    surfaceNormal = getRipples(IN, TESR_RippleSampler, surfaceNormal, distance, TESR_WetWorldData.x);
    surfaceNormal = getDisplacement(IN, BlendRadius.w, surfaceNormal);
    if (ice.amount > 0) surfaceNormal = getIceNormal(surfaceNormal, ice);

    float LODfade = saturate(smoothstep(4096,4096 * 2, distance));
    float isDayTime = smoothstep(0, 0.5, TESR_SunAmount.x);
    float sunLuma = luma(linSunColor) * isDayTime;
    float exteriorRefractionModifier = TESR_WaterSettings.w;		// reduce refraction because of the way interior depth is encoded
    float exteriorDepthModifier = 1;			// reduce depth value for fog because of the way interior depth is encoded

    float refractionCoeff = (waterDepth.y * depthFog) * ((saturate(distance * 0.002) * (-4 + VarAmounts.w)) + 4);
    float4 reflectionPos = getReflectionSamplePosition(IN, surfaceNormal, refractionCoeff * exteriorRefractionModifier);
    float4 reflection = addSkyDome(linearize(tex2Dproj(ReflectionMap, reflectionPos)), surfaceNormal, eyeDirection);
#ifdef SSPR_MODE
    [branch] if (TESR_WaterSSPR.x > 0.5) reflection = addSkyDome(getScreenReflection(IN.LTEXCOORD_0.xyz - EyePos.xyz, surfaceNormal, eyeDirection), surfaceNormal, eyeDirection);
#endif
    float4 refractionPos = reflectionPos;
    refractionPos.y = refractionPos.w - reflectionPos.y;
    float3 refractedDepth = tex2Dproj(DepthMap, refractionPos).rgb;

    float4 color = linearize(tex2Dproj(RefractionMap, refractionPos));
    float caustic = getSurfaceCaustics(iceWorld, iceDx, iceDy, eyeDirection, refractedDepth.x, TESR_WaveParams.z, TESR_SunDirection.xyz, saturate(sunLuma * 1.5) * (1 - LODfade));
    float4 plain = color;
    float4 lit = float4(color.rgb * caustic, 1);    // the bed again with the caustics on it, added after the reflection
    color = getLightTravel(refractedDepth, linShallowColor, linDeepColor, sunLuma, TESR_WaterSettings, color);
    lit = getTurbidityFog(refractedDepth, linShallowColor, TESR_WaterVolume, sunLuma, getLightTravel(refractedDepth, linShallowColor, linDeepColor, sunLuma, TESR_WaterSettings, lit));
    color = lerp(getTurbidityFog(refractedDepth, linShallowColor, TESR_WaterVolume, sunLuma, color), linearize(TESR_WaterLODColor) * sunLuma, LODfade); // fade to full fog to hide LOD seam
    // color = getTurbidityFog(refractedDepth, linShallowColor, TESR_WaterVolume, sunLuma, color); // fade to full fog to hide LOD seam
    // color = lerp(getDiffuse(surfaceNormal, TESR_SunDirection.xyz, eyeDirection, distance, linHorizonColor, color), linShallowColor,LODfade);
    float3 causticLight = 0;
    [branch] if (caustic > 1) {
        float3 bed = getTurbidityFog(refractedDepth, linShallowColor, TESR_WaterVolume, sunLuma, getLightTravel(refractedDepth, linShallowColor, linDeepColor, sunLuma, TESR_WaterSettings, plain)).rgb;
        causticLight = max(lit.rgb - bed, 0) * (1 - LODfade) * getCausticShare(surfaceNormal, eyeDirection, reflection.rgb, TESR_WaveParams.w, color.rgb, refractedDepth.x);
    }
    color = lerp(color, getFresnel(surfaceNormal, eyeDirection, reflection, TESR_WaveParams.w, color), smoothstep(0, 0.2, refractedDepth.x)); // reduce fresnel in low depths
    color.rgb += causticLight;
    color = getSpecular(surfaceNormal, TESR_SunDirection.xyz, eyeDirection, linSunColor.rgb, color);
    color = lerp(getShoreFade(IN, waterDepth.x, TESR_WaterShorelineParams.x, TESR_WaterVolume.y, color), color, LODfade);
    if (ice.amount > 0) {
        float3 below = linearize(tex2Dlod(RefractionMap, float4(refractionPos.xy / refractionPos.w, 0, 0)).rgb);
        color.rgb = getIceColor(ice, color.rgb, below, ICE_REFLECTION, eyeDirection, TESR_SunDirection.xyz, linSunColor.rgb, isDayTime, iceDepth);
        float shore = smoothstep(0, 0.03 + ice.grain * 0.02, waterDepth.x);
        color.a = lerp(color.a, shore, ice.amount);
    }

    color.rgb = addOceanFoam(color.rgb, linSunColor.rgb, linearize(TESR_HorizonColor).rgb, smoothstep(0, 0.5, TESR_SunAmount.x), ice.amount);
    color = delinearize(color); //delinearise
    
    // Standard fog.
    float fogStrength = pow(1 - saturate((FogParam.x - depth) / FogParam.y), FresnelRI.y);
    
    OUT.color_0.rgb = fogStrength * (FogColor.rgb - color.rgb) + color.rgb;
    OUT.color_0.a = lerp(color.a, 1, LODfade); // fade to full opacity to hide LOD seam
    return OUT;
};