// Volumetric Fog fullscreen shader for Oblivion/Skyrim Reloaded

float4 TESR_FogColor;
float4 TESR_FogData;  // weather values : x: fogNear, y:fogFar, z: sunglare, w:fogpower
float4 TESR_ReciprocalResolution;
float4 TESR_SunDirection;
float4 TESR_SunPosition;
float4 TESR_SunColor;
float4 TESR_SunDiskColor;
float4 TESR_SunAmbient;
float4 TESR_HorizonColor;
float4 TESR_SkyLowColor;
float4 TESR_SkyColor; // top sky color
float4 TESR_SkyData; // x: athmosphere thickness, y: sun influence, z: sun strength w: sky strength
float4 TESR_DebugVar; 
float4 TESR_SunsetColor; // color boost for sun when near the horizon
float4 TESR_SunAmount; // x: isDaytime
float4 TESR_VolumetricFogLow; // Low Fog
float4 TESR_VolumetricFogHigh; // General Fog
float4 TESR_VolumetricFogSimple; // Simple Fog
float4 TESR_VolumetricFogBlend; // Blend factor for each Fog
float4 TESR_VolumetricFogHeight; // Height of each Fog
float4 TESR_VolumetricFogData; // General shader settings
float4 TESR_VolumetricFogScatter; // Scatter fog: x amount (0 = off), y density, z height falloff, w base height
float4 TESR_VolumetricFogScatter2; // Scatter fog: x sun scatter, y anisotropy, z start distance
float4 TESR_GameTime; // y: game hour
float4 TESR_VolumetricFogModern;  // p84 fog model: x on (0 = off), y BaseDensity, z MorningFogDip, w SunriseSunsetBoost
float4 TESR_VolumetricFogModern2; // x HeightFalloff, y MaxHeight, z HeightInfluence, w MinDensityFloor
float4 TESR_VolumetricFogModern3; // x Extinction, y Inscattering, z NoiseStrength, w NoiseScale
float4 TESR_VolumetricFogModern4; // xy wind (direction * speed), z PhaseAsymmetry, w SunGlow
float4 TESR_VolumetricFogModern5; // x AerialStrength, y AerialRangeStart, z AerialDayFadeStart, w EdgeAA
float4 TESR_VolumetricFogModern6; // x SkyExclusion, y NightDensityScale, z NightAmountScale, w NightAmbientStrength
float4 TESR_WaterSettings;
float4 TESR_ShadowData;
float4 TESR_ShadowFade;
float4 TESR_AmbientOcclusionAOData;
float4 TESR_AmbientOcclusionData;
float4 NVR_CompositeFlags;
float4 TESR_VolumetricFogMist;  // mist pockets: x strength (0 = off), y layer depth, z unused, w pull towards water height
float4 TESR_VolumetricFogMist2; // x range of the mist, game units
float4 TESR_VolumetricFogTint;    // fog colour setting: rgb (linear), a strength (0 = the weather's fog colour)
float4 TESR_VolumetricFogDense;   // dense fog bank: x amount (0 = off), y extinction per metre, z top (world Z), w fade above the top (m)
float4 TESR_VolumetricFogDense2;  // x sky share, y noise, z sun glow, w longest distance counted for sky pixels (m)
float4x4 TESR_ShadowCameraToLightTransformOrtho;

sampler2D TESR_SourceBuffer : register(s0) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_RenderedBuffer : register(s1) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_DepthBuffer : register(s2) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_PointShadowBuffer : register(s3) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_NormalsBuffer : register(s4) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D NVR_CompositeAO : register(s5) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; };
sampler2D TESR_OrthoMapBuffer : register(s6) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; };

/*Height-based fog settings*/
static const float FOG_GROUND =	-10000;
static const float SUNINFLUENCE = 1/TESR_SkyData.y;
static const float nearFog = TESR_FogData.x;
static const float farFog = TESR_FogData.y;
static const float SunGlare = TESR_FogData.z;
static const float FogPower = TESR_FogData.w;

// scale settings for easier tuning
static const float BaseFogStrength = max(0, TESR_VolumetricFogData.x);
static const float FogAmount = max(0, TESR_VolumetricFogData.z);

static const float FogSaturation = max(0, TESR_VolumetricFogLow.x);
static const float WeatherImpact = max(0, TESR_VolumetricFogLow.y);
// static const float DistantFogRange = clamp(TESR_VolumetricFogLow.z, 0.00000001, 1.0);
static const float DistantFogRange = exp(-4 * TESR_VolumetricFogLow.z);
static const float SunPower = max(0, TESR_VolumetricFogLow.w);

static const float HeightFogDensity = max(0, TESR_VolumetricFogHigh.x);
static const float HeightFogFalloff = max(0, TESR_VolumetricFogHigh.y);
static const float HeightFogDist = TESR_VolumetricFogHigh.z;
static const float HeightFogSkyColor = 2 * TESR_VolumetricFogHigh.w;

static const float DistantFogHeight = TESR_VolumetricFogHeight.x;
static const float HeightFogHeight = TESR_VolumetricFogHeight.y;
static const float SimpleFogHeight = TESR_VolumetricFogHeight.z * 1.5;
static const float isExterior = TESR_VolumetricFogHeight.w; // 0 or 1 to activate/cancel fog in interiors

static const float Extinction = max(0.0, TESR_VolumetricFogSimple.x) * 0.1;
static const float Inscattering = max(0.0, TESR_VolumetricFogSimple.y) * 0.1;
static const float FogNight = max(0.0, TESR_VolumetricFogSimple.z);
static const float SimpleFogSkyColor = max(0, TESR_VolumetricFogSimple.w);

static const float DistantFogBlend = TESR_VolumetricFogBlend.x;
static const float HeightFogBlend = TESR_VolumetricFogBlend.y;
static const float HeightFogRolloff = TESR_VolumetricFogBlend.z;
static const float SimpleFogBlend = TESR_VolumetricFogBlend.w;

//static const float4x4 ditherMat = {{0.0588, 0.5294, 0.1765, 0.6471},
//									{0.7647, 0.2941, 0.8824, 0.4118},
//									{0.2353, 0.7059, 0.1176, 0.5882},
//									{0.9412, 0.4706, 0.8235, 0.3259}};

#include "Includes/Depth.hlsl"
#include "Includes/Helpers.hlsl"
#include "Includes/Sky.hlsl"
#include "Includes/Normals.hlsl"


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


// The fog's own colour (linear): the weather's, moved toward FogColorR/G/B by FogColorStrength.
float4 PureFogColor() {
	float4 weather = linearize(TESR_FogColor);
	return float4(lerp(weather.rgb, TESR_VolumetricFogTint.rgb, TESR_VolumetricFogTint.a), weather.a);
}

float3 getFog(float distance, float3 density){
	return 1 - exp(-distance * density * 0.0001);
}

#define stepnum 32
// exponential fog based on https://iquilezles.org/articles/fog/
//  (a/b) * exp(-ro.y*b) * (1.0-exp(-t*rd.y*b))/rd.y;
float getHeightFog(float distance, float falloff, float3 worldPos, float heightOffset){
	float3 eyeVector = worldPos - TESR_CameraPosition.xyz;
	float3 step = eyeVector / stepnum;
	float stepDist = length(step);

	float3 pos = TESR_CameraPosition.xyz - float3(0, 0, FOG_GROUND + heightOffset * 1000);
	float fog = 0;
	[unroll]
	for (int i = 0; i < stepnum; i++){
		pos += step;
		fog += exp(-falloff * pos.z) * stepDist;
	}
	
	// return fog; // apply distance modifiers from weather/settings
	return fog * (length(eyeVector) / distance); // apply distance modifiers from weather/settings
}

float3 mixFog(float3 color, float3 fogColor, float3 extinctionColor, float3 inscatteringColor, float distance, float density){
	float3 extColor = getFog(distance, density * extinctionColor);
	float3 insColor = getFog(distance, density * inscatteringColor);
	return color * saturate(1 - extColor) + fogColor * saturate(insColor);
}

float3 mixHeightFog(float3 color, float3 fogColor, float3 extinctionColor, float3 inscatteringColor, float distance, float density, float falloff, float3 worldPos, float offset){
	float fog = density * 0.00000001 * getHeightFog(distance, falloff * 0.0001, worldPos, offset);
	// float fog = density * 0.00001 * getHeightFog(distance, falloff * 0.000000005f, worldPos, offset);
	float3 extColor = fog * extinctionColor;
	float3 insColor = fog * inscatteringColor;
	return color * saturate(1 - extColor) + fogColor * saturate(insColor);
}


// Optional analytic exponential height fog (exteriors), integrated along the view ray (https://iquilezles.org/articles/fog/),
// lit by the sky/fog color plus a Henyey-Greenstein sun lobe. Off when TESR_VolumetricFogScatter.x is 0.
float3 applyScatterFog(float3 color, float3 eyeVector, float3 rd, float3 skyColor, float3 pureFogColor, float isDayTime) {
	float t = length(eyeVector);
	float start = min(max(TESR_VolumetricFogScatter2.z, 0), t);
	float a = max(TESR_VolumetricFogScatter.y, 0) * 0.0001;
	float b = max(TESR_VolumetricFogScatter.z, 0.0001) * 0.001;
	float oz = TESR_CameraPosition.z + rd.z * start - TESR_VolumetricFogScatter.w;
	float len = t - start;
	float k = rd.z * b;
	float base = a * exp(min(-b * oz, 30));
	float tau = (abs(k) > 0.000001) ? base * (1 - exp(min(-len * k, 30))) / k : base * len;
	float trans = exp(-max(tau, 0));

	float sunHeight = shade(TESR_SunPosition.xyz, blue.xyz);
	float3 sunColor = GetSunColor(sunHeight, 1, TESR_SunAmount.x, TESR_SunDiskColor.rgb, TESR_SunsetColor.rgb) * isDayTime;
	float g = clamp(TESR_VolumetricFogScatter2.y, -0.95, 0.95);
	float cosT = dot(rd, TESR_SunPosition.xyz);
	float phase = (1 - g * g) / pow(max(1 + g * g - 2 * g * cosT, 0.0001), 1.5);	// HG times 4 pi: 1 when g = 0
	float3 inscatter = lerp(skyColor, pureFogColor, lerp(0.5, 1.0, TESR_VolumetricFogTint.a)) + sunColor * max(TESR_VolumetricFogScatter2.x, 0) * phase;

	float3 fogged = color * trans + inscatter * (1 - trans);
	return lerp(color, fogged, saturate(TESR_VolumetricFogScatter.x));
}

float getSky(float2 uv) {
	float4 color = linearize(tex2D(TESR_SourceBuffer, uv));

	float distance = 0.5 * TESR_ReciprocalResolution.xy;
	distance *= 1;

	float3 coeffs = float3(float2(1, -1) * distance, 0.9961);
    float depth = readDepth(uv) / farZ >= coeffs.z;
    float depth1 = readDepth(uv + coeffs.xx) / farZ >= coeffs.z;
    float depth2 = readDepth(uv + coeffs.xy) / farZ >= coeffs.z;
    float depth3 = readDepth(uv + coeffs.yx) / farZ >= coeffs.z;
    float depth4 = readDepth(uv + coeffs.yy) / farZ >= coeffs.z;

	float total = (depth || depth1 || depth2 || depth3 || depth4) * luma(color); // we scale the resutlt with the point luma since sky tends to be brighter

	return saturate(total);
}

// scale the fog color between sky, purefog, and sun contribution
float4 fogColor (float4 skyColor, float4 pureFogColor, float fogStrength, float skyColorCoeff, float4 sunScattering, float saturation){
	// modulate between sky and pure fog color if strength is high (a set fog color takes over by its own strength)
	float4 fogColor = lerp(skyColor, pureFogColor, max(saturate(pows(fogStrength, skyColorCoeff)), TESR_VolumetricFogTint.a));
	fogColor += sunScattering;                              									   // add sun influence
	fogColor = lerp(luma(fogColor), fogColor, saturation/(1 + fogStrength));                       // boost fog color saturation
	return fogColor;
}



// ---- p84 fog model (ported from "NVR Unofficial Optimized (p84)" VolumetricFog.fx.hlsl, native D3D9 only) ----
// Time-of-day density, wind-animated noise, flat/height blend, extinction as 1 - exp, aerial perspective,
// moon-lit night ambient and silhouette feathering. Their shadow-coupled sun scattering, froxel fog volume,
// physical-sky and SH ambient paths are not ported (needs systems this fork does not have). Off unless
// TESR_VolumetricFogModern.x > 0.5.
float FogHash(float n) { return frac(sin(n) * 43758.5453); }
float FogNoise(float3 x)
{
	float3 p = floor(x);
	float3 f = frac(x);
	f = f * f * (3.0 - 2.0 * f);
	float n = p.x + p.y * 57.0 + 113.0 * p.z;
	return lerp(lerp(lerp(FogHash(n + 0.0), FogHash(n + 1.0), f.x), lerp(FogHash(n + 57.0), FogHash(n + 58.0), f.x), f.y),
		lerp(lerp(FogHash(n + 113.0), FogHash(n + 114.0), f.x), lerp(FogHash(n + 170.0), FogHash(n + 171.0), f.x), f.y), f.z);
}
float FogFbm3(float3 p)
{
	float n = FogNoise(p) * 0.55 + FogNoise(p * 2.13) * 0.3 + FogNoise(p * 4.7) * 0.15;
	return saturate(n * 1.4 - 0.2);
}

// closed-form version of the height fog integral (their getHeightFog)
float getHeightFogM(float distance, float falloff, float3 worldPos, float heightOffset)
{
	float3 eyeVector = worldPos - TESR_CameraPosition.xyz;
	float3 step = eyeVector / stepnum;
	float stepDist = length(step);
	float z0 = TESR_CameraPosition.z - (FOG_GROUND + heightOffset * 1000);
	float x = falloff * step.z;
	const float n = stepnum;
	float series;
	[branch] if (abs(x) < 0.01) {
		float a = n * x;
		float numerator = 1 - a / 2 + a * a / 6 - a * a * a / 24 + a * a * a * a / 120;
		float denominator = 1 - x / 2 + x * x / 6 - x * x * x / 24 + x * x * x * x / 120;
		series = n * numerator / denominator;
	}
	else series = (1 - exp(-n * x)) / (1 - exp(-x));
	float fog = stepDist * exp(-falloff * (z0 + step.z)) * series;
	return fog * saturate(distance / max(length(eyeVector), 0.0001));
}

// Sky seen from an interior cell that shows it (Caesar's tent and the like): the cell's fog colour and its very short
// interior fog distance are meant for walls, and the height fog keyed on the far sky point's height darkened the sky
// more the lower you looked. Stock NVR does the same. Sky pixels (far plane) in interiors are left unfogged.
float InteriorSky(float depth) {
	return (1.0f - isExterior) * (depth / farZ >= 0.9961f);
}

// gradient-free sky test for the p84 path (it sits inside a forced branch)
float getSkyM(float2 uv, float3 linearColor) {
	float d = 0.5 * TESR_ReciprocalResolution.xy;
	float3 coeffs = float3(float2(1, -1) * d, 0.9961);
	float depth = readDepthLod(uv) / farZ >= coeffs.z;
	float depth1 = readDepthLod(uv + coeffs.xx) / farZ >= coeffs.z;
	float depth2 = readDepthLod(uv + coeffs.xy) / farZ >= coeffs.z;
	float depth3 = readDepthLod(uv + coeffs.yx) / farZ >= coeffs.z;
	float depth4 = readDepthLod(uv + coeffs.yy) / farZ >= coeffs.z;
	return saturate((depth || depth1 || depth2 || depth3 || depth4) * luma(float4(linearColor, 1)));
}

// returns the fogged linear colour (fog Amount is applied by the caller); skyOut = the fog's sky colour for the scatter fog
float3 ModernFog(float3 color, float2 uv, float depth, float isSky, out float3 skyOut)
{
	float4 pureFogColor = PureFogColor();
	float isDayTime = smoothstep(0.4, 0.8, TESR_SunAmount.x);
	float isDayTimeFog = smoothstep(0.1, 0.6, TESR_SunAmount.x);
	float nightFactor = isExterior * (1 - isDayTime);

	float3 eyeVector = toWorld(uv);
	float3 eyeDirection = normalize(eyeVector);
	eyeVector *= depth;
	float3 worldPos = eyeVector + TESR_CameraPosition.xyz;
	float normalizedDepth = length(eyeVector) / farZ;
	float fogPower = lerp(1, FogPower, saturate(WeatherImpact));
	float fogDepth = pows(normalizedDepth, fogPower) * farZ;

	float skyExclusion = saturate(TESR_VolumetricFogModern6.x);
	float skyMask = lerp(1.0, 1.0 - isSky, skyExclusion);
	float isSkyDome = depth / farZ >= 0.9961;

	float vanillaStrength = pows((saturate(1 - farFog / farZ) + saturate(1 - nearFog / farZ)) / 2, 2) / (FogPower + 1);
	float sunsetBump = sin(saturate(TESR_SunAmount.x) * PI) * isExterior;
	float noonTrough = 1 - saturate(abs(TESR_GameTime.y - 12) / 6);
	float timeOfDayScale = lerp(1.0, lerp(1.0, 1.0 - saturate(TESR_VolumetricFogModern.z), noonTrough), isExterior);
	float nightDensity = lerp(1.0, max(0, TESR_VolumetricFogModern6.y), nightFactor);

	float3 windOffset = float3(TESR_VolumetricFogModern4.xy * TESR_GameTime.x * 0.002, 0);
	float noiseScale = max(0.0001, TESR_VolumetricFogModern3.w);
	float noiseStrength = saturate(TESR_VolumetricFogModern3.z);
	float noiseVal = 0.5;
	[branch] if (noiseStrength > 0) noiseVal = FogFbm3((worldPos + windOffset) / (1500 * noiseScale));
	float density = max(0, TESR_VolumetricFogModern.y) * timeOfDayScale * nightDensity * lerp(1.0, noiseVal, noiseStrength * (1 - isSkyDome));
	density += max(0, TESR_VolumetricFogModern.w) * sunsetBump;
	float strength = max(0, density + max(WeatherImpact, 0) * vanillaStrength);

	float distantFog = 0, distantHeightFade = 0;
	float4 skyColor = pureFogColor;
	float4 sun = black;
	float phaseAsym = saturate(TESR_VolumetricFogModern4.z);
	if (isExterior) {
		float sunHeight = shade(TESR_SunPosition.xyz, blue.xyz);
		float sunDir = dot(eyeDirection, TESR_SunPosition.xyz);
		float sunInfluence = pows(compress(sunDir), SUNINFLUENCE);
		float4 sunColorV = float4(GetSunColor(sunHeight, 1, TESR_SunAmount.x, TESR_SunDiskColor.rgb, TESR_SunsetColor.rgb), 1);
		sunColorV *= isDayTime;
		skyColor.rgb = GetSkyColor(0.5, 1, sunHeight, sunInfluence, TESR_SkyData.z, TESR_SkyColor.rgb, TESR_SkyLowColor.rgb, TESR_HorizonColor.rgb, black.rgb) * TESR_SunsetColor.w;

		float sunStrength = SunGlare / (1 + 2 * strength);
		sunStrength = lerp(sunStrength, max(sunStrength * 2, 10), normalizedDepth);
		float sunScattering = pows(compress(sunDir), lerp(8.0, 1.0, phaseAsym) + sunStrength);
		sunScattering *= pow(1 - sunHeight, 2) * isDayTimeFog * SunGlare;
		sun = sunColorV * sunScattering * 100 * max(0, TESR_VolumetricFogModern4.w);

		distantFog = pows(smoothstep(DistantFogRange, 1.0, normalizedDepth), 0.5);
		distantHeightFade = (DistantFogHeight == 0) ? (1.0 - isSky) : exp(-worldPos.z / (80000 * DistantFogHeight));
	}

	float3 ambientColor = linearize(TESR_SkyColor).rgb;
	float3 nightAmbient = linearize(TESR_SunAmbient).rgb * max(0, TESR_VolumetricFogModern6.w) * nightFactor;
	ambientColor = max(ambientColor, nightAmbient);
	float4 ambientSkyColor = float4(lerp(ambientColor, skyColor.rgb, saturate(WeatherImpact)), 1);
	float4 fogColorFinal = fogColor(ambientSkyColor, pureFogColor, strength, 6.0, sun, FogSaturation);

	float extinction = max(0, TESR_VolumetricFogModern3.x) * 0.1;
	float inscattering = max(0, TESR_VolumetricFogModern3.y) * 0.1;
	float heightFalloff = max(0.0001, TESR_VolumetricFogModern2.x);
	float heightInfluence = saturate(TESR_VolumetricFogModern2.z);

	float3 flatExt = getFog(fogDepth, strength * extinction);
	float3 flatIns = getFog(fogDepth, strength * inscattering);
	float hFog = strength * 0.00001 * getHeightFogM(fogDepth, (1.5 / (fogPower * heightFalloff)) * 0.0001, worldPos, TESR_VolumetricFogModern2.y);
	float3 heightExt = 1 - exp(-hFog * extinction);
	float3 heightIns = 1 - exp(-hFog * inscattering);
	float floorK = saturate(TESR_VolumetricFogModern2.w);
	float3 finalExt = max(lerp(flatExt, heightExt, heightInfluence), flatExt * floorK);
	float3 finalIns = max(lerp(flatIns, heightIns, heightInfluence), flatIns * floorK);

	float3 fogMul = lerp(1.0, saturate(1 - finalExt), skyMask);
	float3 fogAdd = fogColorFinal.rgb * saturate(finalIns) * skyMask;

	// aerial perspective: distance tint on terrain
	float aerialDayFade = smoothstep(0.1, saturate(TESR_VolumetricFogModern5.z), TESR_SunAmount.x);
	float aerialFactor = smoothstep(saturate(TESR_VolumetricFogModern5.y), 1.0, normalizedDepth) * (1.0 - isSkyDome) * isExterior;
	float3 aerialScale = lerp(1.0, saturate(ambientColor), aerialFactor * max(0, TESR_VolumetricFogModern5.x) * skyMask * aerialDayFade);
	fogMul *= aerialScale;
	fogAdd *= aerialScale;

	float distantBlend = distantFog * saturate(DistantFogBlend) * distantHeightFade * isExterior;
	fogMul *= 1 - distantBlend;
	fogAdd = lerp(fogAdd, skyColor.rgb, distantBlend);
	float edgeBlend = isSky * max(0, TESR_VolumetricFogModern5.w) * isExterior;
	fogMul *= 1 - edgeBlend;
	fogAdd = lerp(fogAdd, skyColor.rgb, edgeBlend);

	float amountScale = lerp(1.0, max(0, TESR_VolumetricFogModern6.z), nightFactor);
	skyOut = skyColor.rgb;
	return lerp(color, color * fogMul + fogAdd, amountScale);
}

// ---- Mist pockets: patchy ground mist that sits in low ground (off unless TESR_VolumetricFogMist.x > 0) ----
// Ground heights come from the ortho (top-down) map, so the mist only exists inside the map's range around the camera.
static const float MISTRADIUS = 900.0;		// how far apart the ground is compared to find a hollow, game units
static const float MISTHOLLOW = 120.0;		// this far below the ground around = a full hollow
#define MISTSTEPS 5

// ground height (game units, arbitrary zero) for a stored ortho depth; the same maths as WetWorld's OrthoHeight
float MistHeight(float2 uv, float depthValue)
{
	float4x4 M = TESR_ShadowCameraToLightTransformOrtho;
	float2 jx = float2(0.5 * M._11, -0.5 * M._12);
	float2 jy = float2(0.5 * M._21, -0.5 * M._22);
	float det = jx.x * jy.y - jx.y * jy.x;
	float a = (M._13 * jy.y - jx.y * M._23) / det;
	float b = (jx.x * M._23 - jy.x * M._13) / det;
	float cz = M._33 - a * 0.5 * M._31 + b * 0.5 * M._32;
	return (depthValue - a * uv.x - b * uv.y) / cz;
}

// mist density (0..1) at a camera relative position
float MistDensity(float3 rel)
{
	float4 p = mul(float4(rel, 1.0), TESR_ShadowCameraToLightTransformOrtho);
	p.xyz /= p.w;
	float2 uv = float2(p.x * 0.5 + 0.5, p.y * -0.5 + 0.5);
	float2 edge = saturate((0.5 - abs(uv - 0.5)) * 10.0);
	float inside = edge.x * edge.y;
	float groundDepth = tex2Dlod(TESR_OrthoMapBuffer, float4(uv, 0, 0)).r;
	if (groundDepth >= 0.9999) return 0.0;
	float ground = MistHeight(uv, groundDepth);
	float above = MistHeight(uv, p.z) - ground;

	// uv per game unit
	float texel = 0.5 * length(float2(TESR_ShadowCameraToLightTransformOrtho._11, TESR_ShadowCameraToLightTransformOrtho._21)) * MISTRADIUS;
	float2 offs[4] = { float2(1, 0), float2(-1, 0), float2(0, 1), float2(0, -1) };
	float rise = 0.0;
	for (int i = 0; i < 4; i++) {
		float2 q = uv + offs[i] * texel;
		float d = tex2Dlod(TESR_OrthoMapBuffer, float4(q, 0, 0)).r;
		// a roof or a cliff beside the point counts only so much
		rise += (d < 0.9999) ? clamp(MistHeight(q, d) - ground, -MISTHOLLOW, 2.0 * MISTHOLLOW) : 0.0;
	}
	float hollow = saturate(rise * 0.25 / MISTHOLLOW);

	float3 world = rel + TESR_CameraPosition.xyz;
	float nearWater = saturate(1.0 - abs(world.z - above - TESR_WaterSettings.x) / 600.0);
	float pocket = saturate(hollow + nearWater * TESR_VolumetricFogMist.w);

	float layer = exp(-max(above, 0.0) / max(TESR_VolumetricFogMist.y, 1.0));
	float3 drift = float3(1.0, 0.6, 0.0) * (TESR_GameTime.x * 0.03);
	float patches = FogFbm3((world + drift) / float3(700.0, 700.0, 250.0));
	return inside * pocket * layer * patches;
}

float3 applyMist(float3 color, float2 uv, float depth, float3 skyRgb)
{
	float3 eyeVector = toWorld(uv);
	float dist = length(eyeVector) * depth;
	float3 dir = normalize(eyeVector);
	float range = min(dist, TESR_VolumetricFogMist2.x);
	float stepLength = range / MISTSTEPS;
	float sum = 0.0;
	[loop] for (int i = 0; i < MISTSTEPS; i++) {
		// samples bunch near the far end of the ray, where it meets the ground
		float t = (i + 0.5) / MISTSTEPS;
		t = 1.0 - (1.0 - t) * (1.0 - t);
		float weight = 2.0 * (1.0 - (i + 0.5) / MISTSTEPS);
		sum += MistDensity(dir * (range * t)) * weight * stepLength;
	}
	float alpha = (1.0 - exp(-sum * TESR_VolumetricFogMist.x * 0.002)) * 0.9;
	float3 mistColor = lerp(PureFogColor().rgb, skyRgb, lerp(0.5, 0.0, TESR_VolumetricFogTint.a));
	float sunUp = saturate(TESR_SunAmount.x);
	float towardSun = pows(saturate(dot(dir, TESR_SunPosition.xyz)), 4.0);
	mistColor *= 1.0 + towardSun * sunUp * 0.6;
	return lerp(color, mistColor, alpha);
}

float3 ModernFinish(float3 color, float3 fogged, float3 skyRgb, float2 uv, float depth)
{
	float3 eyeVector = toWorld(uv);
	float3 eyeDirection = normalize(eyeVector);
	eyeVector *= depth;
	float isDayTime = smoothstep(0.4, 0.8, TESR_SunAmount.x);
	[branch] if (isExterior && TESR_VolumetricFogScatter.x > 0) fogged = applyScatterFog(fogged, eyeVector, eyeDirection, skyRgb, PureFogColor().rgb, isDayTime);
	float3 result = max(lerp(color, fogged, FogAmount), 0.0f);
	[branch] if (TESR_VolumetricFogMist.x > 0) result = applyMist(result, uv, depth, skyRgb);
	return result;
}

float4 VolumetricFog(VSOUT IN) : COLOR0 
{
	float4 color = linearize(tex2D(TESR_SourceBuffer, IN.UVCoord));
	[branch] if (TESR_VolumetricFogModern.x > 0.5) {
		float modernDepth = readDepthLod(IN.UVCoord);
		float3 modernSky;
		float3 fogged = ModernFog(color.rgb, IN.UVCoord, modernDepth, getSkyM(IN.UVCoord, color.rgb), modernSky);
		return delinearize(float4(lerp(ModernFinish(color.rgb, fogged, modernSky, IN.UVCoord, modernDepth), color.rgb, InteriorSky(modernDepth)), 1));
	}
	float4 pureFogColor = PureFogColor();

    float depth = readDepth(IN.UVCoord);
    float isDayTime = smoothstep(0.4, 0.8, TESR_SunAmount.x);
    float isDayTimeFog = smoothstep(0.1, 0.6, TESR_SunAmount.x);
	float SunsetFog = sin(TESR_SunAmount.x * PI) * 0.001 * isExterior;

	float3 eyeVector = toWorld(IN.UVCoord);
	float3 eyeDirection = normalize(eyeVector);
	eyeVector *= depth;
	float3 worldPos = eyeVector + TESR_CameraPosition.xyz;
    float pointHeight = worldPos.z;
	
	float normalizedDepth = length(eyeVector) / farZ; 											// make sure depth is the same at the center and edges of the screen
	float fogPower = lerp(1, FogPower, saturate(WeatherImpact)) / lerp(HeightFogRolloff, 1/FogNight, (1 - isDayTimeFog) * isExterior);    	// boost fog power at night to allow it to show up better
	float fogDepth = pows(normalizedDepth, fogPower);		// apply a curve to the distance to simulate pushing back fog
	fogDepth = fogDepth * farZ / (HeightFogDist * lerp(0.005, 1, isExterior));     // scale distances > shorter distances = further out fog

	float strength = pows((saturate(1 - farFog/farZ) + saturate(1 - nearFog/farZ)) / 2, 2) / (FogPower + 1); // deduce a strength of density from near/far and power values
	strength = BaseFogStrength + max(WeatherImpact, 0) * strength + SunsetFog;     			    // scale strength so that strength 0 = no fog and strength 1 = fully fogged scene
	float heightFade = exp( -pointHeight / (80000 * SimpleFogHeight));            			    // height fade to ensure we don't shade the sky
   
	// default values used by interiors
	float isSky, distantFog, distantHeightFade = 0.0; 
	float4 skyColor = pureFogColor;
	float inScattering = Inscattering;
	float extinction = Extinction;
	float4 sun = black;
	float4 finalColor = color;

	// sun/sky/distant fog coloring specific to exteriors
	if (isExterior){
		// calculate sun & sky color
		float3 up = blue.xyz;
		float sunHeight = shade(TESR_SunPosition.xyz, up);
		float sunDir = dot(eyeDirection, TESR_SunPosition.xyz);
		float sunInfluence = pows(compress(sunDir), SUNINFLUENCE);
		float4 sunColor = float4(GetSunColor(sunHeight, 1, TESR_SunAmount.x, TESR_SunDiskColor.rgb, TESR_SunsetColor.rgb), 1);
		sunColor *= isDayTime * isExterior; // set nighttime sun color

		skyColor.rgb = GetSkyColor(0.5, 1, sunHeight, sunInfluence, TESR_SkyData.z, TESR_SkyColor.rgb, TESR_SkyLowColor.rgb, TESR_HorizonColor.rgb, black.rgb) * TESR_SunsetColor.w; // remove the sun influence as we add it in the scattering

		// add sun influence/scattering. Influence is wider with distance to simulate scattering. Influence is stronger when the sun is low
		float sunStrength = SunGlare / (1 + 2 * strength);                            // scale sun contribution with sunglare param and fog thickness
		sunStrength = lerp(sunStrength, max(sunStrength * 2, 10), normalizedDepth);   // modulate sun strength with distance

		float sunScattering = pows(compress(sunDir), 2 + sunStrength); 				  // more scattering looking towards the sun direction
		sunScattering *= pow(1 - sunHeight, 2) * isDayTimeFog * SunGlare;             // more scattering when sun is low or sunglare is high
		sun = sunColor * sunScattering * SunPower * 100; 

		isSky = getSky(IN.UVCoord);

		// enforce some level of fog on the horizon to hide Z fighting & sky transition
		distantFog = pows(smoothstep(DistantFogRange, 1.0, normalizedDepth), 0.5); 	  // simple curve between a custom distance and the horizon
		distantHeightFade = (DistantFogHeight == 0) ? (!isSky) : exp( -pointHeight / (80000 * DistantFogHeight)); 	// at HeightFade set to 0, filter out the sky

		isSky = 0;
		inScattering = inScattering * lerp(1, 0.5, isSky) + SunsetFog;        // lower inscattering in the sky
		extinction *= (!isSky) * (1 - distantFog * isDayTimeFog);             // only apply extinction on No sky zones, and not in the range of distant fog during the day
	}

	float4 simpleFogColor = fogColor(skyColor, pureFogColor, strength, SimpleFogSkyColor, black, FogSaturation);
	float3 simpleFog = mixFog(finalColor.rgb, simpleFogColor.rgb, extinction, inScattering, fogDepth, strength * heightFade);
	finalColor = lerp(finalColor, float4(simpleFog, 1), saturate(SimpleFogBlend) * (1 - isSky));

	finalColor = lerp (finalColor, skyColor, distantFog * saturate(DistantFogBlend) * distantHeightFade * isExterior);

	float4 heightFogColor = fogColor(skyColor, pureFogColor, strength, HeightFogSkyColor, sun, FogSaturation);
	float3 heightFog = mixHeightFog(finalColor.rgb, heightFogColor.rgb, extinction, inScattering, fogDepth, strength * HeightFogDensity, 1.5 / (fogPower * HeightFogFalloff), worldPos, HeightFogHeight);
	finalColor = lerp(finalColor, float4(heightFog, 1), saturate(HeightFogBlend));

	[branch] if (isExterior && TESR_VolumetricFogScatter.x > 0) finalColor.rgb = applyScatterFog(finalColor.rgb, eyeVector, eyeDirection, skyColor.rgb, pureFogColor.rgb, isDayTime);

	finalColor = lerp(finalColor, color, InteriorSky(depth));
    finalColor = max(lerp(color, finalColor, FogAmount), 0.0f);
	[branch] if (TESR_VolumetricFogMist.x > 0) finalColor.rgb = applyMist(finalColor.rgb, IN.UVCoord, depth, skyColor.rgb);

	return delinearize(finalColor);
}

technique
{
	pass
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader  = compile ps_3_0 VolumetricFog();
	}
}


float4 CompositeSunShadow(float2 uv, float4 color)
{
	[branch] if (TESR_WaterSettings.z == 1) {
		float depth = readDepthLod(uv);
		float3 camera_vector = toWorld(uv) * depth;
		float4 world_pos = float4(TESR_CameraPosition.xyz + camera_vector, 1.0f);
		float3 world_normal = GetWorldNormalLod(uv);
		if (world_pos.z < (TESR_WaterSettings.x + 2) && world_pos.z > (TESR_WaterSettings.x - 2) && dot(world_normal, float3(0, 0, -1)) > 0.999) return color;
	}

	float DARKNESS = max(0.0,1-TESR_ShadowData.y);
	float2 Shadow = tex2Dlod(TESR_PointShadowBuffer, float4(uv, 0, 0)).rg;
	Shadow.r = lerp(TESR_ShadowFade.x, 1.0f, Shadow.r);

	float ambient = lerp(1, luma(TESR_SunAmbient), DARKNESS * TESR_ShadowFade.z);
	Shadow.r = lerp(0, ambient, Shadow.r);
	Shadow.r += Shadow.g;

	Shadow.r = lerp(DARKNESS, 1.0, Shadow.r);

	Shadow.r = saturate(Shadow.r);

    color.rgb = pows(color.rgb, 2.2);
    float4 skyColor = float4(pows(TESR_SkyColor.rgb, 2.2),TESR_SkyColor.w);
	float4 colorShadow = luma(color.rgb) * Shadow.r * skyColor;
	colorShadow.rgb = lerp(colorShadow, color * Shadow.r, saturate(Shadow.r + 0.5)).rgb;
    colorShadow.rgb = pows(max(0.0,colorShadow.rgb), 1.0/2.2);
	return float4(colorShadow.rgb, 1.0);
}

float4 CompositeAO(float4 inputColor, float aoTerm)
{
	float AOclamp = TESR_AmbientOcclusionAOData.z;
	float AOlumThreshold = TESR_AmbientOcclusionData.y;
	float3 color = inputColor.rgb;
	color = pows(color,2.2);
	float ao = lerp(AOclamp, 1.0, aoTerm);

	float luminance = luma(color);
	float lt = luminance - AOlumThreshold;
	luminance = saturate(lt * 3.0);
	ao = lerp(ao, 1.0, luminance);
	color *= ao;

	color.rgb = pows(color.rgb,1.0/2.2);
	return float4(color.rgb, 1.0f);
}

float getSkyFromColor(float2 uv, float4 color) {

	float distance = 0.5 * TESR_ReciprocalResolution.xy;
	distance *= 1;

	float3 coeffs = float3(float2(1, -1) * distance, 0.9961);
    float depth = readDepth(uv) / farZ >= coeffs.z;
    float depth1 = readDepth(uv + coeffs.xx) / farZ >= coeffs.z;
    float depth2 = readDepth(uv + coeffs.xy) / farZ >= coeffs.z;
    float depth3 = readDepth(uv + coeffs.yx) / farZ >= coeffs.z;
    float depth4 = readDepth(uv + coeffs.yy) / farZ >= coeffs.z;

	float total = (depth || depth1 || depth2 || depth3 || depth4) * luma(color);

	return saturate(total);
}


float4 VolumetricFogOnColor(float2 uv, float4 inputColor) 
{
	float4 color = linearize(inputColor);
	[branch] if (TESR_VolumetricFogModern.x > 0.5) {
		float modernDepth = readDepthLod(uv);
		float3 modernSky;
		float3 fogged = ModernFog(color.rgb, uv, modernDepth, getSkyM(uv, color.rgb), modernSky);
		return delinearize(float4(lerp(ModernFinish(color.rgb, fogged, modernSky, uv, modernDepth), color.rgb, InteriorSky(modernDepth)), 1));
	}
	float4 pureFogColor = PureFogColor();

    float depth = readDepth(uv);
    float isDayTime = smoothstep(0.4, 0.8, TESR_SunAmount.x);
    float isDayTimeFog = smoothstep(0.1, 0.6, TESR_SunAmount.x);
	float SunsetFog = sin(TESR_SunAmount.x * PI) * 0.001 * isExterior;

	float3 eyeVector = toWorld(uv);
	float3 eyeDirection = normalize(eyeVector);
	eyeVector *= depth;
	float3 worldPos = eyeVector + TESR_CameraPosition.xyz;
    float pointHeight = worldPos.z;
	
	float normalizedDepth = length(eyeVector) / farZ;
	float fogPower = lerp(1, FogPower, saturate(WeatherImpact)) / lerp(HeightFogRolloff, 1/FogNight, (1 - isDayTimeFog) * isExterior);
	float fogDepth = pows(normalizedDepth, fogPower);
	fogDepth = fogDepth * farZ / (HeightFogDist * lerp(0.005, 1, isExterior));

	float strength = pows((saturate(1 - farFog/farZ) + saturate(1 - nearFog/farZ)) / 2, 2) / (FogPower + 1);
	strength = BaseFogStrength + max(WeatherImpact, 0) * strength + SunsetFog;
	float heightFade = exp( -pointHeight / (80000 * SimpleFogHeight));
   
	float isSky, distantFog, distantHeightFade = 0.0; 
	float4 skyColor = pureFogColor;
	float inScattering = Inscattering;
	float extinction = Extinction;
	float4 sun = black;
	float4 finalColor = color;

	if (isExterior){
		float3 up = blue.xyz;
		float sunHeight = shade(TESR_SunPosition.xyz, up);
		float sunDir = dot(eyeDirection, TESR_SunPosition.xyz);
		float sunInfluence = pows(compress(sunDir), SUNINFLUENCE);
		float4 sunColor = float4(GetSunColor(sunHeight, 1, TESR_SunAmount.x, TESR_SunDiskColor.rgb, TESR_SunsetColor.rgb), 1);
		sunColor *= isDayTime * isExterior;

		skyColor.rgb = GetSkyColor(0.5, 1, sunHeight, sunInfluence, TESR_SkyData.z, TESR_SkyColor.rgb, TESR_SkyLowColor.rgb, TESR_HorizonColor.rgb, black.rgb) * TESR_SunsetColor.w;

		float sunStrength = SunGlare / (1 + 2 * strength);
		sunStrength = lerp(sunStrength, max(sunStrength * 2, 10), normalizedDepth);

		float sunScattering = pows(compress(sunDir), 2 + sunStrength);
		sunScattering *= pow(1 - sunHeight, 2) * isDayTimeFog * SunGlare;
		sun = sunColor * sunScattering * SunPower * 100; 

		isSky = getSkyFromColor(uv, color);

		distantFog = pows(smoothstep(DistantFogRange, 1.0, normalizedDepth), 0.5);
		distantHeightFade = (DistantFogHeight == 0) ? (!isSky) : exp( -pointHeight / (80000 * DistantFogHeight));

		isSky = 0;
		inScattering = inScattering * lerp(1, 0.5, isSky) + SunsetFog;
		extinction *= (!isSky) * (1 - distantFog * isDayTimeFog);
	}

	float4 simpleFogColor = fogColor(skyColor, pureFogColor, strength, SimpleFogSkyColor, black, FogSaturation);
	float3 simpleFog = mixFog(finalColor.rgb, simpleFogColor.rgb, extinction, inScattering, fogDepth, strength * heightFade);
	finalColor = lerp(finalColor, float4(simpleFog, 1), saturate(SimpleFogBlend) * (1 - isSky));

	finalColor = lerp (finalColor, skyColor, distantFog * saturate(DistantFogBlend) * distantHeightFade * isExterior);

	float4 heightFogColor = fogColor(skyColor, pureFogColor, strength, HeightFogSkyColor, sun, FogSaturation);
	float3 heightFog = mixHeightFog(finalColor.rgb, heightFogColor.rgb, extinction, inScattering, fogDepth, strength * HeightFogDensity, 1.5 / (fogPower * HeightFogFalloff), worldPos, HeightFogHeight);
	finalColor = lerp(finalColor, float4(heightFog, 1), saturate(HeightFogBlend));

	[branch] if (isExterior && TESR_VolumetricFogScatter.x > 0) finalColor.rgb = applyScatterFog(finalColor.rgb, eyeVector, eyeDirection, skyColor.rgb, pureFogColor.rgb, isDayTime);

	finalColor = lerp(finalColor, color, InteriorSky(depth));
    finalColor = max(lerp(color, finalColor, FogAmount), 0.0f);
	[branch] if (TESR_VolumetricFogMist.x > 0) finalColor.rgb = applyMist(finalColor.rgb, uv, depth, skyColor.rgb);

	return delinearize(finalColor);
}


float4 CompositeFogPS(VSOUT IN) : COLOR0
{
	float2 uv = IN.UVCoord;
	float4 color = tex2Dlod(TESR_RenderedBuffer, float4(uv, 0, 0));
	[branch] if (NVR_CompositeFlags.x) color = CompositeSunShadow(uv, color);
	[branch] if (NVR_CompositeFlags.y) color = CompositeAO(color, tex2Dlod(NVR_CompositeAO, float4(uv, 0, 0)).r);
	return VolumetricFogOnColor(uv, color);
}

technique CompositeFog
{
	pass
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader  = compile ps_3_0 CompositeFogPS();
	}
}


// ---- Dense fog bank (exteriors) ----
// Its own technique, drawn after the fog only while TESR_VolumetricFogDense.x > 0: the fused composite above has too few constant
// registers left (ps_3_0 has 224) to carry it.
// Full density below the top, smoothstep down to nothing over the fade band above it. This is that density summed from the top up to
// `above` metres (negative below the top), in closed form, so a ray needs no march.
float DenseColumn(float above) {
	float fade = max(TESR_VolumetricFogDense.w, 1.0);
	float s = saturate(above / fade);
	return min(above, 0.0) + fade * (s - s * s * s + 0.5 * s * s * s * s);
}

float4 DenseFogPS(VSOUT IN) : COLOR0
{
	float2 uv = IN.UVCoord;
	float4 color = linearize(tex2Dlod(TESR_RenderedBuffer, float4(uv, 0, 0)));
	float depth = readDepthLod(uv);
	float3 eyeVector = toWorld(uv);
	float3 rd = normalize(eyeVector);
	float isSky = depth / farZ >= 0.9961f;
	float from = (TESR_CameraPosition.z - TESR_VolumetricFogDense.z) / 70.0;   // metres above the bank's top
	float fade = max(TESR_VolumetricFogDense.w, 1.0);
	float len = length(eyeVector) * depth / 70.0;
	if (isSky) {
		// the sky counts up to where the ray leaves the bank, or a few visibilities when it runs along it
		float leave = rd.z > 0.0001 ? max(fade - from, 0.0) / rd.z : TESR_VolumetricFogDense2.w;
		len = min(leave, TESR_VolumetricFogDense2.w);
	}
	float rise = rd.z * len;
	float column = abs(rise) > 0.01 ? (DenseColumn(from + rise) - DenseColumn(from)) * len / rise
		: len * (1.0 - smoothstep(0.0, fade, from));
	float tau = TESR_VolumetricFogDense.y * max(column, 0.0);

	[branch] if (TESR_VolumetricFogDense2.y > 0.0) {
		// the modern fog's drifting noise, read part of the way along the ray; its mean leaves the visibility as set
		float3 at = TESR_CameraPosition.xyz + rd * (min(len, TESR_VolumetricFogDense2.w * 0.25) * 35.0);
		float3 wind = float3(TESR_VolumetricFogModern4.xy * TESR_GameTime.x * 0.002, 0);
		float noise = FogFbm3((at + wind) / (1500.0 * max(0.0001, TESR_VolumetricFogModern3.w)));
		tau *= lerp(1.0, 2.0 * noise, saturate(TESR_VolumetricFogDense2.y));
	}
	float trans = exp(-tau);

	float isDayTime = smoothstep(0.4, 0.8, TESR_SunAmount.x);
	float sunHeight = shade(TESR_SunPosition.xyz, blue.xyz);
	float sunDir = dot(rd, TESR_SunPosition.xyz);
	float3 skyRgb = GetSkyColor(0.5, 1, sunHeight, pows(compress(sunDir), SUNINFLUENCE), TESR_SkyData.z, TESR_SkyColor.rgb, TESR_SkyLowColor.rgb, TESR_HorizonColor.rgb, black.rgb) * TESR_SunsetColor.w;
	float3 sunColor = GetSunColor(sunHeight, 1, TESR_SunAmount.x, TESR_SunDiskColor.rgb, TESR_SunsetColor.rgb) * isDayTime;
	float g = clamp(TESR_VolumetricFogScatter2.y, -0.95, 0.95);
	float phase = (1 - g * g) / pow(max(1 + g * g - 2 * g * sunDir, 0.0001), 1.5);
	float3 fogRgb = lerp(skyRgb, PureFogColor().rgb, lerp(0.5, 1.0, TESR_VolumetricFogTint.a));
	// as the modern fog: the night ambient keeps it from going black after dark
	fogRgb = max(fogRgb, linearize(TESR_SunAmbient).rgb * max(0.0, TESR_VolumetricFogModern6.w) * (1.0 - isDayTime));
	fogRgb += sunColor * TESR_VolumetricFogDense2.z * phase;

	float alpha = (1.0 - trans) * saturate(TESR_VolumetricFogDense.x) * (isSky ? saturate(TESR_VolumetricFogDense2.x) : 1.0);
	return delinearize(float4(lerp(color.rgb, fogRgb, alpha), color.a));
}

technique DenseFog
{
	pass
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader  = compile ps_3_0 DenseFogPS();
	}
}
