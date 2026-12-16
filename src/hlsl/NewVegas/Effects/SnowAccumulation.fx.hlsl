// Snow accumulation fullscreen shader for Oblivion Reloaded

float4x4 TESR_WorldViewProjectionTransform;
float4x4 TESR_ShadowCameraToLightTransformOrtho;
float4 TESR_ReciprocalResolution;
float4 TESR_SunDirection;
float4 TESR_SunColor;
float4 TESR_SunAmbient;
float4 TESR_SnowAccumulationParams; // x:BlurNormDropThreshhold, y:BlurRadiusMultiplier, z:SunPower, w:SnowAmount 
float4 TESR_SnowAccumulationColor;
float4 TESR_WaterSettings;
float4 TESR_ShadowFade;
float4 TESR_ShadowData;
float4 TESR_ShadowScreenSpaceData;
float4 TESR_OrthoData;

// Tier B (snow depth map). Params: x 1/range, y range/2, z parallax, w 1 = read the map. Rate: x piling this frame, y plain melt this frame,
// z max depth, w drift. Flags: x 1 = refill from the global amount, y sun melt, z light melt, w world units per ortho depth zScale.
// Wind: xy where the wind blows to, z speed. The map holds one depth per world texel, wrapped (texel = world position modulo range).
float4 TESR_SnowDepthParams;
float4 TESR_SnowDepthRate;
float4 TESR_SnowDepthFlags;
float4 TESR_SnowDepthWind;
float4 TESR_SnowPrintParams;	// x 1 = footprints are read, y 1 / print map range, z print depth (look), w 1 = clear the print map
float4 TESR_SnowTrail;		// deep trails: x depth in world units (0 = off), y distance, z march steps, w rim height share
float4 TESR_SnowTrailDebug;	// x 1 = show the trail data
float4 TESR_SnowPrintUpdate;	// x how much prints fill this update, y half length, z half width (world units), w stamp count
float4 TESR_SnowPrintStamps[16];	// x, y world position; z, w walking direction scaled by the actor's size
float4 TESR_SnowObjectParams;	// x snow on object tops (0 = off), y actor count, z blood strength (0 = none), w blood colour packed r + g*256 + b*65536
float4 TESR_SnowActors[16];		// actors kept free of object snow: x, y, feet z, radius
float4 TESR_SnowNightParams;	// x brightness of the snow at night (1 = as lit by the sky and moon)
float4 TESR_SunAmount;		// x daytime 0..1
float4 TESR_SnowGroundParams;	// x 1 = textured snow (the ground textures are loaded), y crack fill, z grain strength, w sparkle
float4 TESR_SandPileParams;	// x 1 = sand is drawn instead of snow, y wall coat strength, z wall height, w share on walls facing away
float4 TESR_SandPileNoise;	// x how patchy the wall coat is, y share of open ground covered at full storm, z dune length (units), w 1 = debug: show the sand cover

float4 TESR_ShadowLightPosition[12];
float4 TESR_LightPosition[12];
float4 TESR_LightColor[24];

sampler2D TESR_RenderedBuffer : register(s0) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_SourceBuffer : register(s1) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_DepthBuffer : register(s2) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_OrthoMapBuffer : register(s3) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_NormalsBuffer : register(s4) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_PointShadowBuffer : register(s5) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_SnowNormSampler : register(s6) < string ResourceName = "Precipitations\snow_NRM.dds"; > = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_BlueNoiseSampler : register(s7) < string ResourceName = "Effects\bluenoise256.dds"; > = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
// NOTE: the engine binds samplers by their order in the effect (TESR_ names), so this one must stay LAST: index 8 = register s8.
sampler2D TESR_SnowDepthMap : register(s8) = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
// Ground snow textures (also bound by order: keep after the depth map). Colour: rgb albedo (centred on 0.8), a height. Normal: r roughness, g normal y (OpenGL), a normal x.
sampler2D TESR_SnowGroundSampler : register(s9) < string ResourceName = "Effects\SnowGround\snow_ground.dds"; > = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_SnowGroundNormSampler : register(s10) < string ResourceName = "Effects\SnowGround\snow_ground_n.dds"; > = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
// Footprint map (keep after the ground textures): r print 0..1 (1 = fresh), g which world tile the texel holds.
sampler2D TESR_SnowPrintMap : register(s11) = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
static const float PrintRes = 1024.0f;	// must equal SnowAccumulationEffect::PrintRes
// Blood stain map (BloodStains; keep after the print map): r amount, g world tile, b age, a ground height. Same range as the prints.
sampler2D TESR_BloodStainMap : register(s12) = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
static const float BloodRes = 1024.0f;	// must equal BloodStainsEffect::MapRes
// Sand ground textures (keep after the blood map), laid out like the snow's.
sampler2D TESR_SandGroundSampler : register(s13) < string ResourceName = "Effects\SandGround\sand_ground.dds"; > = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_SandGroundNormSampler : register(s14) < string ResourceName = "Effects\SandGround\sand_ground_n.dds"; > = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
// The ground mask after DxvkExt::DepthBlur (technique 3, our DXVK build; keep last): r ground mask, g water near, b its height.
sampler2D TESR_SnowBlurred : register(s15) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; };
static const float groundTile = 175.0f;	// world units one texture covers (the set is 2.5 m x 2.5 m, about 70 units per metre)
static const float sandTile = 140.0f;	// the sand set is a 2 m x 2 m photo
static const float2x2 sandTurn = float2x2(0.7986f, 0.6018f, -0.6018f, 0.7986f);	// 37 degrees: the wide sand sample, so the photo does not repeat in a grid
static const float3 sandMean = float3(0.27f, 0.155f, 0.09f);	// the photo's mean albedo (linear), for sand without textures

static const int KernelSize = 24;
static const float diffusePower = 0.56f * TESR_SnowAccumulationParams.z;
static const float specularPower = 1.0f * TESR_SnowAccumulationParams.z;
static const float fresnelPower = 0.65f * TESR_SnowAccumulationParams.z;
static const float DARKNESS = 1-TESR_ShadowData.y;
static const float orthoRadius = TESR_SnowAccumulationParams.x; // radius of the area to sample ortho from
static const float noiseSize = 200; // scale for the noise used for snow coverage
static const float useShadows = TESR_ShadowScreenSpaceData.x || TESR_ShadowFade.y;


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

#include "Includes/Helpers.hlsl"
#include "Includes/Depth.hlsl"
#include "Includes/Normals.hlsl"
#include "Includes/BlurDepth.hlsl"
#include "Includes/WaterPlanes.hlsl"


float GetOrtho(float4 worldPos){
    float thickness = 0.002f; // thickness of the valid areas around the ortho map depth that will receive the effect (cancels out too far above or below ortho value)

	// get puddle mask from ortho map
	float4 ortho_pos = mul(worldPos, TESR_ShadowCameraToLightTransformOrtho);

	// apply perspective (perspective division) and convert from -1/1 to range to 0/1 (shadowMap range);
	ortho_pos.xyz /= ortho_pos.w;
	ortho_pos.x = ortho_pos.x * 0.5f + 0.5f;
	ortho_pos.y = ortho_pos.y * -0.5f + 0.5f;

	float outOfBounds = (saturate(ortho_pos.x) != ortho_pos.x) || (saturate(ortho_pos.y) != ortho_pos.y);

	// the map is coarse (tens of world units per texel): test the four nearest texels and blend the results, or the
	// edge of the cover steps in blocks. TESR_OrthoData.y = 1 / map resolution.
	float2 p = ortho_pos.xy / TESR_OrthoData.y - 0.5f;
	float2 f = frac(p);
	float2 u0 = (floor(p) + 0.5f) * TESR_OrthoData.y;
	float4 tops = float4(tex2Dlod(TESR_OrthoMapBuffer, float4(u0, 0.0f, 0.0f)).r,
		tex2Dlod(TESR_OrthoMapBuffer, float4(u0 + float2(TESR_OrthoData.y, 0.0f), 0.0f, 0.0f)).r,
		tex2Dlod(TESR_OrthoMapBuffer, float4(u0 + float2(0.0f, TESR_OrthoData.y), 0.0f, 0.0f)).r,
		tex2Dlod(TESR_OrthoMapBuffer, float4(u0 + TESR_OrthoData.yy, 0.0f, 0.0f)).r);
	float4 on = (ortho_pos.z < tops + thickness) * (ortho_pos.z > tops - thickness);
	float ground = lerp(lerp(on.x, on.y, f.x), lerp(on.z, on.w, f.x), f.y);

	return outOfBounds ? 1.0f : ground;
}


// hash based 3d value noise
// function taken from https://www.shadertoy.com/view/XslGRr
// Created by inigo quilez - iq/2013
// License Creative Commons Attribution-NonCommercial-ShareAlike 3.0 Unported License.
// ported from GLSL to HLSL by https://stackoverflow.com/questions/15628039/simplex-noise-shader

float hash( float n )
{
    return frac(sin(n)*43758.5453);
}

float noise( float3 x )
{
    // The noise function returns a value in the range -1.0f -> 1.0f

    float3 p = floor(x);
    float3 f = frac(x);

    f       = f*f*(3.0-2.0*f);
    float n = p.x + p.y*57.0 + 113.0*p.z;

    return lerp(lerp(lerp( hash(n+0.0), hash(n+1.0),f.x),
            lerp( hash(n+57.0), hash(n+58.0),f.x),f.y),
            lerp(lerp( hash(n+113.0), hash(n+114.0),f.x),
            lerp( hash(n+170.0), hash(n+171.0),f.x),f.y),f.z);
}

// returns a point light contribution with no shadow map sampling
float GetPointLightContribution(float4 worldPos, float4 LightPos, float4 normal){
	if (LightPos.w == 0) return 0;

	float3 LightDir = LightPos.xyz - worldPos.xyz;
	float Distance = length(LightDir) / LightPos.w; // normalize distance over light range
	float4 light = float4(LightDir, Distance);

	// radius based attenuation based on https://lisyarus.github.io/blog/graphics/2022/07/30/point-light-attenuation.html
	float s = Distance * Distance; 
	float atten = saturate((1 - s) / (1 + s));

	LightDir = normalize(LightDir); // normalize
	float diffuse = dot(LightDir, normal.xyz);

	float3 eyeDir = normalize(TESR_CameraPosition.xyz - worldPos.xyz);
	float3 Halfway = normalize(LightDir + eyeDir);
	float spec = pows(shade(Halfway, normal.xyz), 20);

	return saturate((diffuse + spec) * atten);
}


// Compute the areas of the screen that must be covered with snow
float4 SnowCoverage( VSOUT IN ) : COLOR0
{
	// compute at quarter scale
    float2 uv = IN.UVCoord * 4;
	// two texels past the edge repeat it: the scale back up reads them, and white there broke the water height (snow on water along the screen's right and bottom edge)
	if (any(uv > 1.0f + 8.0f * TESR_ReciprocalResolution.xy)) return white;
	uv = min(uv, 1.0f);
	
    float depth;
    float4 world = reconstructWorldPosition(uv, depth);

	float2 water = NearestWater(world.xyz, 64.0f + (depth / farZ) * 200);	// in green and blue, for the last pass: 1 and the surface's height
	if (depth > TESR_OrthoData.x) return float4(1.0f, water, 1.0f); // early out for the sky pixels

	// sample an average ortho
    float ortho = GetOrtho(world);
    ortho += GetOrtho(world + float4(-1, 0, 0, 0) * orthoRadius);
    ortho += GetOrtho(world + float4(1, 0, 0, 0) * orthoRadius);
    ortho += GetOrtho(world + float4(0, -1, 0, 0) * orthoRadius);
    ortho += GetOrtho(world + float4(0, 1, 0, 0) * orthoRadius);
    ortho += GetOrtho(world + float4(-0.7, -0.7, 0, 0) * orthoRadius);
    ortho += GetOrtho(world + float4(-0.7, 0.7, 0, 0) * orthoRadius);
    ortho += GetOrtho(world + float4(0.7, -0.7, 0, 0) * orthoRadius);
    ortho += GetOrtho(world + float4(0.7, 0.7, 0, 0) * orthoRadius);
    ortho += GetOrtho(world + float4(-0.3, 0, 0, 0) * orthoRadius);
    ortho += GetOrtho(world + float4(0.3, 0, 0, 0) * orthoRadius);
    ortho += GetOrtho(world + float4(0, -0.3, 0, 0) * orthoRadius);
    ortho += GetOrtho(world + float4(0, 0.3, 0, 0) * orthoRadius);
	ortho /= 13;

	ortho = smoothstep(0.1, 0.9, ortho); // reduce glitches by removing outlier values 
    ortho = lerp(ortho, 1, smoothstep(0.6 * TESR_OrthoData.x, TESR_OrthoData.x, depth)); // fade out ortho with distance


	return float4(ortho, water, 1);
}


// ---- Tier B helpers. Map: DepthRes texels across (must equal SnowAccumulationEffect::DepthRes), RG32F: r depth, g packed tile id.
static const float DepthRes = 512.0f;

// bilinear depth at a world position (point taps, wrapped)
float SnowDepthAt(float2 wxy)
{
	float2 p = wxy * TESR_SnowDepthParams.x * DepthRes - 0.5f;
	float2 i0 = floor(p);
	float2 f = p - i0;
	float2 u0 = (i0 + 0.5f) / DepthRes;
	float d00 = tex2Dlod(TESR_SnowDepthMap, float4(u0, 0.0f, 0.0f)).r;
	float d10 = tex2Dlod(TESR_SnowDepthMap, float4(u0 + float2(1.0f / DepthRes, 0.0f), 0.0f, 0.0f)).r;
	float d01 = tex2Dlod(TESR_SnowDepthMap, float4(u0 + float2(0.0f, 1.0f / DepthRes), 0.0f, 0.0f)).r;
	float d11 = tex2Dlod(TESR_SnowDepthMap, float4(u0 + float2(1.0f, 1.0f) / DepthRes, 0.0f, 0.0f)).r;
	return lerp(lerp(d00, d10, f.x), lerp(d01, d11, f.x), f.y);
}

// how far a position is inside the map: 1 = well inside, 0 = at the edge (there the overlay is back on the global amount)
float SnowDepthInside(float2 wxy)
{
	float2 d = abs(wxy - TESR_CameraPosition.xy);
	return 1.0f - smoothstep(0.72f, 0.92f, max(d.x, d.y) / TESR_SnowDepthParams.y);
}


// Footprints at a world position: bilinear value (return) and its slope per world unit. A texel still holding another place counts as 0.
float SnowPrintTexel(float2 texel)
{
	float2 uv = (texel + 0.5f) / PrintRes;
	float2 v = tex2Dlod(TESR_SnowPrintMap, float4(uv, 0.0f, 0.0f)).rg;
	float2 k = floor((texel + 0.5f) / PrintRes);
	return v.g == (k.x + 512.0f) * 1024.0f + (k.y + 512.0f) ? v.r : 0.0f;
}

float SnowPrintAt(float2 wxy, out float2 slope)
{
	float2 p = wxy * TESR_SnowPrintParams.y * PrintRes - 0.5f;
	float2 i0 = floor(p);
	float2 f = p - i0;
	float d00 = SnowPrintTexel(i0);
	float d10 = SnowPrintTexel(i0 + float2(1.0f, 0.0f));
	float d01 = SnowPrintTexel(i0 + float2(0.0f, 1.0f));
	float d11 = SnowPrintTexel(i0 + float2(1.0f, 1.0f));
	float2 d = abs(wxy - TESR_CameraPosition.xy) * (2.0f * TESR_SnowPrintParams.y);
	float inside = 1.0f - smoothstep(0.8f, 0.95f, max(d.x, d.y));
	slope = 0.0f;
	[branch] if (d00 + d10 + d01 + d11 > 0.0f) {
		// slope from central differences at the four corners, then blended: it changes smoothly across texels. The plain
		// bilinear slope is flat inside each texel and showed every texel of the print as a hard-edged block.
		float dm0 = SnowPrintTexel(i0 + float2(-1.0f, 0.0f)), d20 = SnowPrintTexel(i0 + float2(2.0f, 0.0f));
		float dm1 = SnowPrintTexel(i0 + float2(-1.0f, 1.0f)), d21 = SnowPrintTexel(i0 + float2(2.0f, 1.0f));
		float d0m = SnowPrintTexel(i0 + float2(0.0f, -1.0f)), d1m = SnowPrintTexel(i0 + float2(1.0f, -1.0f));
		float d02 = SnowPrintTexel(i0 + float2(0.0f, 2.0f)), d12 = SnowPrintTexel(i0 + float2(1.0f, 2.0f));
		float gx = lerp(lerp(d10 - dm0, d20 - d00, f.x), lerp(d11 - dm1, d21 - d01, f.x), f.y);
		float gy = lerp(lerp(d01 - d0m, d11 - d1m, f.x), lerp(d02 - d00, d12 - d10, f.x), f.y);
		slope = float2(gx, gy) * (0.5f * TESR_SnowPrintParams.y * PrintRes * inside);
	}
	return lerp(lerp(d00, d10, f.x), lerp(d01, d11, f.x), f.y) * inside;
}


// ---- Deep trails: the prints as real dips (TESR_SnowTrail.x > 0), near the camera only. A parallax march: the pixel's surface
// point is the top of the snow, the view ray goes on below it until it meets the trampled height. Nothing is moved: the
// outline of the ground and the actors' feet stay as they are.
float SnowPrintValue(float2 wxy)
{
	float2 p = wxy * TESR_SnowPrintParams.y * PrintRes - 0.5f;
	float2 i0 = floor(p);
	float2 f = p - i0;
	float2 d = abs(wxy - TESR_CameraPosition.xy) * (2.0f * TESR_SnowPrintParams.y);
	float inside = 1.0f - smoothstep(0.8f, 0.95f, max(d.x, d.y));
	return lerp(lerp(SnowPrintTexel(i0), SnowPrintTexel(i0 + float2(1.0f, 0.0f)), f.x),
		lerp(SnowPrintTexel(i0 + float2(0.0f, 1.0f)), SnowPrintTexel(i0 + float2(1.0f, 1.0f)), f.x), f.y) * inside;
}

// pushed-up snow just outside a print, as a share of the trail depth
float SnowRim(float p)
{
	return saturate(p * 5.0f) * saturate(1.0f - p * 2.5f);
}

// Where the view ray from the surface point meets the floor of a print. deep = trail depth in world units,
// lit = 0..1 sun reaching that point past the print's walls.
float2 SnowTrailHit(float2 start, float3 dir, float deep, out float lit)
{
	lit = 1.0f;
	float2 hit = start;
	float depth0 = SnowPrintValue(start) * deep;
	[branch] if (depth0 > 0.05f) {	// untouched snow: the ray ends at the surface
		float down = max(-dir.z, 0.25f);	// grazing views would march a very long way
		float stepLength = deep / down / TESR_SnowTrail.z;
		float prevGap = depth0, prevT = 0.0f, hitT = -1.0f;
		int steps = (int)TESR_SnowTrail.z;
		[loop] for (int i = 1; i <= steps; i++) {
			float t = stepLength * i;
			float gap = SnowPrintValue(start + dir.xy * t) * deep - down * t;	// floor below the ray
			if (gap <= 0.0f) {
				hitT = lerp(prevT, t, prevGap / max(prevGap - gap, 0.0001f));
				break;
			}
			prevGap = gap;
			prevT = t;
		}
		if (hitT < 0.0f) hitT = prevT;
		hit = start + dir.xy * hitT;

		// toward the sun: is a wall of the print in the way?
		float3 sun = normalize(TESR_SunDirection.xyz);
		float floorDepth = SnowPrintValue(hit) * deep;
		float reach = floorDepth / max(sun.z, 0.2f);
		[unroll] for (int k = 1; k <= 3; k++) {
			float s = reach * k / 3.5f;
			float over = (floorDepth - sun.z * s) - SnowPrintValue(hit + sun.xy * s) * deep;	// wall above the sun ray
			lit = min(lit, 1.0f - 0.75f * saturate(over / (0.3f * deep)));
		}
	}
	return hit;
}


// Blood stains at a world position: x amount, y age. A texel holding another place, or a stain on another floor, counts as none.
float2 BloodTexel(float2 texel, float height)
{
	float4 v = tex2Dlod(TESR_BloodStainMap, float4((texel + 0.5f) / BloodRes, 0.0f, 0.0f));
	float2 k = floor((texel + 0.5f) / BloodRes);
	return v.g == (k.x + 512.0f) * 1024.0f + (k.y + 512.0f) && height - v.a < 22.0f && v.a - height < 70.0f ? float2(v.r, v.b * v.r) : float2(0.0f, 0.0f);
}

float2 BloodAt(float3 world)
{
	float2 p = world.xy * TESR_SnowPrintParams.y * BloodRes - 0.5f;
	float2 i0 = floor(p);
	float2 f = p - i0;
	float2 v = lerp(lerp(BloodTexel(i0, world.z), BloodTexel(i0 + float2(1.0f, 0.0f), world.z), f.x),
		lerp(BloodTexel(i0 + float2(0.0f, 1.0f), world.z), BloodTexel(i0 + float2(1.0f, 1.0f), world.z), f.x), f.y);
	return float2(v.x, v.y / max(v.x, 0.001f));
}


// Textured snow only: look around the pixel. Snow fills narrow cracks, seams and ruts, so their steep normals and sun shadows
// should not cut sharp dark lines through the cover. A pixel counts as a crevice only between two up-facing neighbours on opposite
// sides at about the same height, with the pixel not standing above them (so the sides of kerbs, bases and poles stay bare).
// Returns 0..1; also the smoothed surface normal and shadow of the accepted neighbours.
float SnowSurround(float2 uv, float depth, float height, float3 norm, out float3 baseNormal, out float shadowAround)
{
	const float2 axes[4] = { float2(1, 0), float2(0, 1), float2(0.7, 0.7), float2(-0.7, 0.7) };
	float2 proj = 0.5f * float2(TESR_ProjectionTransform[0][0], TESR_ProjectionTransform[1][1]) / max(depth, 1.0f);
	float3 sumN = norm;
	float sumS = 0.0f, sumW = 0.001f, fill = 0.0f;
	[unroll]
	for (int i = 0; i < 8; i++) {
		float radius = i < 4 ? 9.0f : 20.0f;	// world units
		float2 off = axes[i % 4] * min(proj * radius, 0.04f);
		float2 qa = uv + off, qb = uv - off;
		float da = readDepthLod(qa), db = readDepthLod(qb);
		float za = TESR_CameraPosition.z + toWorld(qa).z * da;
		float zb = TESR_CameraPosition.z + toWorld(qb).z * db;
		float3 na = GetWorldNormalLod(qa), nb = GetWorldNormalLod(qb);
		float pair = min(smoothstep(0.5f, 0.8f, na.z), smoothstep(0.5f, 0.8f, nb.z));
		pair *= (abs(da - depth) < radius * 4.0f && abs(db - depth) < radius * 4.0f) ? 1.0f : 0.0f;
		pair *= 1.0f - smoothstep(2.0f, 5.0f, abs(za - zb));		// level with each other
		pair *= 1.0f - smoothstep(0.5f, 2.0f, height - (za + zb) * 0.5f);	// and the pixel is not above them
		sumN += (na + nb) * pair;
		sumS += (tex2Dlod(TESR_PointShadowBuffer, float4(qa, 0.0f, 0.0f)).r + tex2Dlod(TESR_PointShadowBuffer, float4(qb, 0.0f, 0.0f)).r) * pair;
		sumW += 2.0f * pair;
		// a low step (kerb joint): up-facing ground on two levels with the pixel between them; snow banks over its thin face
		float rise = abs(za - zb);
		float step3 = min(smoothstep(0.5f, 0.8f, na.z), smoothstep(0.5f, 0.8f, nb.z));
		step3 *= smoothstep(1.0f, 2.5f, rise) * (1.0f - smoothstep(7.0f, 10.0f, rise));
		step3 *= (height > min(za, zb) - 1.0f && height < max(za, zb) + 1.0f && i < 4) ? 1.0f : 0.0f;
		step3 *= (abs(da - depth) < radius * 4.0f && abs(db - depth) < radius * 4.0f) ? 1.0f : 0.0f;
		sumN += (na + nb) * step3;
		sumS += (tex2Dlod(TESR_PointShadowBuffer, float4(qa, 0.0f, 0.0f)).r + tex2Dlod(TESR_PointShadowBuffer, float4(qb, 0.0f, 0.0f)).r) * step3;
		sumW += 2.0f * step3;
		// the wide ring only fills up-facing pixels: on the foot of a base or wall its separate taps drew stair steps
		fill = max(fill, i < 4 ? max(pair, step3) : pair * smoothstep(0.3f, 0.6f, norm.z));
	}
	baseNormal = normalize(sumN);
	shadowAround = sumS / sumW;
	return fill;
}

// Textured snow only: low kerbs. Their faces are wider than the crevice search, so a steep pixel looks over its own face (behind
// and above, in front and below) for the first up-facing ground: a top just above and a bottom just below, one low step apart
// (not walls, bases or poles). Snow banks over such a face. Returns 0..1; also the normal and shadow to shade it with, and the open-sky coverage at the foot.
float SnowKerb(float2 uv, float depth, float3 world, float3 norm, out float3 bankNormal, out float bankShadow, out float open, uniform sampler2D maskBuffer)
{
	float4 top = 0.0f, bottom = 0.0f;	// xy uv, z height, w found
	// one step of ~5 units over the face, projected to the screen (right and up are the camera's axes in world space)
	float3 w = float3(-normalize(norm.xy), 1.0f) * 3.5f;
	float3 right = float3(TESR_ViewTransform[0][0], TESR_ViewTransform[1][0], TESR_ViewTransform[2][0]);
	float3 up = float3(TESR_ViewTransform[0][1], TESR_ViewTransform[1][1], TESR_ViewTransform[2][1]);
	float3 forward = float3(TESR_ViewTransform[0][2], TESR_ViewTransform[1][2], TESR_ViewTransform[2][2]);
	float2 stepUp = (float2(0.5f * TESR_ProjectionTransform[0][0] * dot(w, right), -0.5f * TESR_ProjectionTransform[1][1] * dot(w, up)) - (uv - 0.5f) * dot(w, forward)) / max(depth, 1.0f);
	float2 q = uv;
	float2 r = uv;
	[loop]
	for (int i = 0; i < 6; i++) {
		q += stepUp;
		r -= stepUp;
		float d = readDepthLod(q);
		float3 p = TESR_CameraPosition.xyz + toWorld(q) * d;
		if (top.w < 0.5f && GetWorldNormalLod(q).z > 0.75f && length(p.xy - world.xy) < 40.0f) top = float4(q, p.z, 1.0f);
		d = readDepthLod(r);
		p = TESR_CameraPosition.xyz + toWorld(r) * d;
		if (bottom.w < 0.5f && GetWorldNormalLod(r).z > 0.75f && length(p.xy - world.xy) < 40.0f) bottom = float4(r, p.z, 1.0f);
	}
	float rise = top.z - bottom.z;
	float bank = top.w * bottom.w * smoothstep(1.0f, 2.5f, rise) * (1.0f - smoothstep(14.0f, 18.0f, rise));
	bank *= step(bottom.z - 1.0f, world.z) * step(world.z, top.z + 1.0f);
	bankNormal = normalize(GetWorldNormalLod(top.xy) + GetWorldNormalLod(bottom.xy));
	bankShadow = max(tex2Dlod(TESR_PointShadowBuffer, float4(top.xy, 0.0f, 0.0f)).r, tex2Dlod(TESR_PointShadowBuffer, float4(bottom.xy, 0.0f, 0.0f)).r);
	open = tex2Dlod(maskBuffer, float4(bottom.xy, 0.0f, 0.0f)).x;
	return bank;
}

// Snow on object tops. The ground mask needs the height map to match all around (13 taps 120 units out), which car roofs, rocks,
// rails and bases never do. Here a surface only needs to face up with nothing above it in the top-down map.
float SnowSkyOpen(float4 world)
{
	const float2 offs[9] = { float2(0, 0), float2(18, 0), float2(-18, 0), float2(0, 18), float2(0, -18), float2(32, 32), float2(-32, 32), float2(32, -32), float2(-32, -32) };
	float open = 0.0f;
	[unroll]
	for (int i = 0; i < 9; i++) {
		float4 o = mul(world + float4(offs[i], 0.0f, 0.0f), TESR_ShadowCameraToLightTransformOrtho);
		o.xyz /= o.w;
		float2 uv = float2(o.x * 0.5f + 0.5f, o.y * -0.5f + 0.5f);
		bool outside = saturate(uv.x) != uv.x || saturate(uv.y) != uv.y;
		float top = tex2Dlod(TESR_OrthoMapBuffer, float4(uv, 0.0f, 0.0f)).r;
		open += (outside || o.z < top + 0.0025f) ? 1.0f / 9.0f : 0.0f;	// one-sided: only something clearly above counts as a roof
	}
	return smoothstep(0.2f, 0.95f, open);	// a soft edge under roof lines
}

// 0 on the listed people and creatures (upright cylinders), 1 elsewhere
float SnowActorFree(float3 world)
{
	float free = 1.0f;
	[loop]	// unrolled it overflows the effect compiler's constant registers
	for (int i = 0; i < 16; i++) {
		float4 a = TESR_SnowActors[i];
		float inside = 1.0f - smoothstep(a.w * 0.8f, a.w, length(world.xy - a.xy));
		inside *= smoothstep(4.0f, 12.0f, world.z - a.z) * step(world.z - a.z, a.w * 4.0f);
		if (i < TESR_SnowObjectParams.y) free *= 1.0f - inside;
	}
	return free;
}

float SnowObjectMask(float4 world, float4 ortho_world, float3 norm, float viewDepth)
{
	float mask = smoothstep(0.6f, 0.85f, norm.z);		// fades out as the surface tilts
	mask *= smoothstep(70.0f, 110.0f, viewDepth);		// the first-person weapon and hands
	mask *= SnowActorFree(world.xyz);					// not on people and creatures
	return mask * SnowSkyOpen(ortho_world) * TESR_SnowObjectParams.x;
}

// Height of the ortho map (depth: smaller is higher) at a place given relative to the camera.
float OrthoTop(float2 rel, out float valid)
{
	float4 o = mul(float4(rel, 0.0f, 1.0f), TESR_ShadowCameraToLightTransformOrtho);
	o.xyz /= o.w;
	float2 uv = float2(o.x * 0.5f + 0.5f, o.y * -0.5f + 0.5f);
	valid = (saturate(uv.x) == uv.x && saturate(uv.y) == uv.y) ? 1.0f : 0.0f;
	return tex2Dlod(TESR_OrthoMapBuffer, float4(uv, 0.0f, 0.0f)).r;
}

// Sand blown against a near upright surface: strongest facing the wind and at its foot, gone WallHeight above the ground just
// outside it. 0..about 2, before the patchiness.
float SandWall(float3 world, float3 rel, float3 norm, float viewDepth)
{
	float2 out2 = normalize(norm.xy + 0.00001f);
	float share = lerp(TESR_SandPileParams.w, 1.0f, smoothstep(0.05f, 0.75f, dot(out2, -TESR_SnowDepthWind.xy)));
	float base = TESR_SandPileParams.y * share * (1.0f - smoothstep(0.35f, 0.55f, abs(norm.z))) * smoothstep(70.0f, 110.0f, viewDepth);
	[branch] if (base > 0.0f) {
		float v0, v1;
		float t0 = OrthoTop(rel.xy + out2 * 35.0f, v0);
		float t1 = OrthoTop(rel.xy + out2 * 90.0f, v1);
		float ground = max(v0 * t0, v1 * t1);	// the lower of the two
		float4 o = mul(float4(rel, 1.0f), TESR_ShadowCameraToLightTransformOrtho);
		float above = (ground - o.z / o.w) * TESR_SnowDepthFlags.w;
		base *= (v0 + v1 > 0.5f ? 1.0f : 0.0f) * saturate(1.0f - above / TESR_SandPileParams.z) * smoothstep(-40.0f, -10.0f, above);
		[branch] if (base > 0.0f) base *= SnowActorFree(world);
	}
	return base;
}


float4 Snow( VSOUT IN, uniform sampler2D maskBuffer ) : COLOR0
{
	float4 color = tex2D(TESR_SourceBuffer, IN.UVCoord);
	float3 world = toWorld(IN.UVCoord);
	
	float depth = readDepth(IN.UVCoord);
	float3 camera_vector = world * depth;
	float3 eyeDirection = -1 * normalize(world);
	float4 worldPos = float4(TESR_CameraPosition.xyz + camera_vector, 1.0f);

	float3 mask = tex2D(maskBuffer, IN.UVCoord).xyz;
	float ortho = mask.x;
	float3 norm = GetWorldNormal(IN.UVCoord);

	// early out for the character gun, water surfaces/areas and surfaces above the ortho map (such as actors)
	// early out for water. The first pass finds the height of the water near here; it is the same for all pixels around, so the
	// blur and the quarter size do not matter, and each pixel compares its own height with it. (Testing the height in the first
	// pass left snow on shores and far water, and it flickered.) Water planes are not in the height map: where the map's
	// surface is at the pixel's own height it is solid ground, unless the pixel is exactly at the water's height (a shallow shore).
	float waterGap = abs(camera_vector.z - mask.z / max(mask.y, 0.001f)) / (1.0f + depth * 0.001f);	// 1 = about as exact as the depth is
	float isWaterSurface = norm.z > 0.5f && mask.y > 0.001f && waterGap < 6.0f;
	float topValid;
	float top = OrthoTop(camera_vector.xy, topValid);
	float4 own = mul(float4(camera_vector, 1.0f), TESR_ShadowCameraToLightTransformOrtho);
	isWaterSurface *= (topValid < 0.5f || waterGap < 1.0f || (top - own.z / own.w) * TESR_SnowDepthFlags.w > 6.0f);
	// Debug 3: which test rejects a pixel. r = ground mask from the height map, g = the surface faces up, b = nothing
	// overhead in the height map; magenta = taken for water. White passes everything.
	[branch] if (TESR_SnowDepthWind.w > 2.5f) {
		if (isWaterSurface) return float4(1.0f, 0.0f, 1.0f, 1.0f);
		return float4(ortho, smoothstep(0.5f, 0.8f, norm.z), topValid < 0.5f || own.z / own.w < top + 0.0025f, 1.0f);
	}
	float objectMask = 0.0f;
	if (TESR_SnowObjectParams.x > 0.0f && !isWaterSurface && depth < TESR_OrthoData.x)
		objectMask = SnowObjectMask(worldPos, float4(camera_vector, 1.0f), norm, depth);
	float3 bankNormal = norm;
	float bank = 0.0f, bankShadow = 0.0f;
	[branch]
	if (TESR_SnowGroundParams.x > 0.5f && !isWaterSurface && norm.z < 0.6f && depth > 60.0f && depth < 2000.0f) {
		float open;
		bank = SnowKerb(IN.UVCoord, depth, worldPos.xyz, norm, bankNormal, bankShadow, open, maskBuffer) * open * TESR_SnowGroundParams.y;
	}
	const bool sand = TESR_SandPileParams.x > 0.5f;
	float wall = 0.0f;
	[branch] if (TESR_SandPileParams.y > 0.0f && !isWaterSurface && abs(norm.z) < 0.55f && depth < TESR_OrthoData.x)
		wall = SandWall(worldPos.xyz, camera_vector, norm, depth);
	if (isWaterSurface || !(ortho > 0 || objectMask > 0 || bank > 0 || wall > 0)) return color;
	
    color = linearize(color);
	float3 sunColor = linearize(TESR_SunColor).rgb;

	// amount of snow here: the global amount, or inside the depth map this place's own depth (blended to the global one at the map's edge)
	float amount = TESR_SnowAccumulationParams.w;
	float mapDepth = 0.0f;
	if (TESR_SnowDepthParams.w > 0.5f) {
		float inside = SnowDepthInside(worldPos.xy);
		mapDepth = lerp(amount, SnowDepthAt(worldPos.xy), inside);
		amount = saturate(mapDepth);
		if (TESR_SnowDepthWind.w > 1.5f) {	// Debug 2: the raw texel under the pixel: r = depth, g = lamp/fire heat the last update saw, b = drift factor / 2
			float4 raw = tex2Dlod(TESR_SnowDepthMap, float4(worldPos.xy * TESR_SnowDepthParams.x, 0.0f, 0.0f));
			return float4(saturate(raw.r), saturate(raw.b), saturate(raw.a * 0.5f), 1.0f);
		}
		if (TESR_SnowDepthWind.w > 0.5f) return float4(saturate(SnowDepthAt(worldPos.xy)), inside, saturate(TESR_SnowAccumulationParams.w), 1.0f);	// Debug view
	}

	// a banked kerb face is vertical: a plain top-down mapping would smear the snow textures into streaks, so slope it out
	float2 texPos = worldPos.xy;
	if (bank > 0.5f) texPos -= normalize(norm.xy) * worldPos.z;
	else if (wall > 0.0f) texPos = float2(dot(worldPos.xy, normalize(float2(-norm.y, norm.x))), worldPos.z);	// along the wall and up it
	// deep trails: where the eye really meets the trampled snow
	float trail = 0.0f, trailDeep = 0.0f, trailLit = 1.0f;
	float2 trailXY = worldPos.xy;
	[branch] if (TESR_SnowTrail.x > 0.0f && TESR_SnowPrintParams.x > 0.5f && wall <= 0.0f && bank <= 0.0f && norm.z > 0.8f) {
		float dist = length(camera_vector);
		trail = 1.0f - smoothstep(0.7f * TESR_SnowTrail.y, TESR_SnowTrail.y, dist);
		trailDeep = TESR_SnowTrail.x * saturate(amount);
		[branch] if (trail > 0.0f && trailDeep > 0.5f) {
			trailXY = SnowTrailHit(worldPos.xy, camera_vector / dist, trailDeep * trail, trailLit);
			texPos += trailXY - worldPos.xy;	// the floor's grain shifts with the view
		}
		else trail = 0.0f;
	}

	float2 uv = texPos / 200.0f;
	if (TESR_SnowDepthParams.w > 0.5f) uv += eyeDirection.xy * (mapDepth * TESR_SnowDepthParams.z * 0.06f);	// the layer sits above the ground: its detail shifts with the view
	float3 localNorm = expand(tex2D(TESR_SnowNormSampler, uv).xyz);
	float3 surfaceNormal = normalize(float3(localNorm.xy + norm.xy, localNorm.z * norm.z));

	// ground snow textures: grain (albedo, normal, height), a second larger sample against visible tiling, cracks filled in
	const bool textured = TESR_SnowGroundParams.x > 0.5f;
	float2 guv = texPos / (sand ? sandTile : groundTile);
	if (TESR_SnowDepthParams.w > 0.5f) guv += eyeDirection.xy * (mapDepth * TESR_SnowDepthParams.z * 0.05f);
	float2 guvWide = guv * 0.23f + 0.37f;
	if (sand) guvWide = mul(sandTurn, guv * 0.23f) + 0.37f;
	float4 ground = sand ? tex2D(TESR_SandGroundSampler, guv) : tex2D(TESR_SnowGroundSampler, guv);
	float4 groundWide = sand ? tex2D(TESR_SandGroundSampler, guvWide) : tex2D(TESR_SnowGroundSampler, guvWide);
	float4 groundN = sand ? tex2D(TESR_SandGroundNormSampler, guv) : tex2D(TESR_SnowGroundNormSampler, guv);
	float4 groundNWide = sand ? tex2D(TESR_SandGroundNormSampler, guvWide) : tex2D(TESR_SnowGroundNormSampler, guvWide);
	float3 baseNormal = norm;
	float shadowAround = 0.0f;
	float crevice = 0.0f;
	if (textured) {
		crevice = SnowSurround(IN.UVCoord, depth, worldPos.z, norm, baseNormal, shadowAround);
		if (bank > crevice) { baseNormal = bankNormal; shadowAround = bankShadow; crevice = bank; }
		float3 flatNormal = normalize(lerp(norm, baseNormal, TESR_SnowGroundParams.y * crevice));
		// OpenGL-style normal map on a world XY projection: +x = world +x, +y = image up = world -y
		float2 bumpWide = float2(groundNWide.a * 2.0f - 1.0f, -(groundNWide.g * 2.0f - 1.0f));
		if (sand) bumpWide = mul(bumpWide, sandTurn);	// turned back from the turned sample
		float2 bump = float2(groundN.a * 2.0f - 1.0f, -(groundN.g * 2.0f - 1.0f)) + 0.6f * bumpWide;
		surfaceNormal = normalize(flatNormal + float3(bump, 0.0f) * (1.8f * TESR_SnowGroundParams.z));
	}
	float leeFace = 0.0f;	// sand: the face of a heap that slopes down away from the wind
	if (TESR_SnowDepthParams.w > 0.5f && (TESR_SnowDepthParams.z > 0.0f || sand)) {
		// drifts take their shape from the depth: bump from the depth gradient (a drift catches the light on one side, shades the other)
		const float gstep = 1.0f / (TESR_SnowDepthParams.x * DepthRes) * 1.5f;
		float gx = SnowDepthAt(worldPos.xy + float2(gstep, 0.0f)) - SnowDepthAt(worldPos.xy - float2(gstep, 0.0f));
		float gy = SnowDepthAt(worldPos.xy + float2(0.0f, gstep)) - SnowDepthAt(worldPos.xy - float2(0.0f, gstep));
		float strength = TESR_SnowDepthParams.z * 1.6f;
		[branch] if (sand) {	// heaps look like heaps whatever Parallax says
			float heap = smoothstep(1.15f, 1.5f, mapDepth) * (wall > 0.0f ? 0.0f : 1.0f);
			strength = lerp(strength, 1.6f, heap);
			gx = clamp(gx, -0.6f, 0.6f);
			gy = clamp(gy, -0.6f, 0.6f);
			leeFace = heap * saturate(dot(float2(-gx, -gy), TESR_SnowDepthWind.xy) * 2.5f);
		}
		surfaceNormal = normalize(surfaceNormal + float3(-gx, -gy, 0.0f) * strength);
	}
	// footprints: a dent in the surface
	float print = 0.0f;
	if (TESR_SnowPrintParams.x > 0.5f && wall <= 0.0f) {
		float2 slope;
		float raw = SnowPrintAt(trailXY, slope);
		print = saturate(raw * TESR_SnowPrintParams.z);
		surfaceNormal = normalize(lerp(surfaceNormal, norm, 0.8f * print));	// trodden snow is packed flat: no grain inside the print
		float2 bend = slope * (4.5f * TESR_SnowPrintParams.z);
		[branch] if (trail > 0.0f) {	// the normal of the dented surface itself, with the pushed up rim
			float rimSlope = (SnowRim(raw + 0.02f) - SnowRim(raw - 0.02f)) / 0.04f;
			bend = lerp(bend, slope * (0.5f * trailDeep * (1.0f - TESR_SnowTrail.w * rimSlope)), trail);
		}
		surfaceNormal = normalize(surfaceNormal + float3(bend, 0.0f));	// the surface is lower where the print is
		[branch] if (TESR_SnowTrailDebug.x > 0.5f && trail > 0.0f) return float4(raw, trail * 0.3f, trailLit * raw, 1.0f);
	}
	const float height = textured ? lerp(ground.a, groundWide.a, 0.35f) : 0.5f;	// of the snow texture's grain
	// blood: warm, so it sinks into the snow. conc = how much of it a spot holds, uneven inside a pool
	float2 blood = 0.0f;
	float conc = 0.0f;
	[branch] if (TESR_SnowObjectParams.z > 0.0f && wall <= 0.0f) {
		// the snow's own grain bends the lookup, so outlines are ragged instead of following the map's squares
		float2 warp = (float2(groundN.g, groundN.a) - 0.5f) * 10.0f + (float2(groundNWide.g, groundNWide.a) - 0.5f) * 7.0f;
		float3 at = worldPos.xyz + float3(warp, 0.0f);
		blood = BloodAt(at);
		[branch] if (blood.x > 0.0f) {
			// it settles in the hollows of the grain first, and soaks in patchily
			float patchy = noise(worldPos.xyz * 0.075f) * 0.65f + noise(worldPos.xyz * 0.21f) * 0.35f;
			conc = smoothstep(0.02f, 0.95f, blood.x + (0.5f - height) * 0.4f + (patchy - 0.5f) * 0.55f * (1.0f - 0.5f * blood.x));
			conc = saturate(conc * TESR_SnowObjectParams.z) * lerp(0.7f, 1.15f, patchy);
			// the hollow: tilt toward its middle along the stain's edge, a soft rim
			const float e = 4.0f;
			float2 slope = float2(smoothstep(0.05f, 0.8f, BloodAt(at + float3(e, 0, 0)).x) - smoothstep(0.05f, 0.8f, BloodAt(at - float3(e, 0, 0)).x),
				smoothstep(0.05f, 0.8f, BloodAt(at + float3(0, e, 0)).x) - smoothstep(0.05f, 0.8f, BloodAt(at - float3(0, e, 0)).x)) / (2.0f * e);
			surfaceNormal = normalize(lerp(surfaceNormal, norm, 0.2f * saturate(conc)) + float3(slope * (5.0f * saturate(TESR_SnowObjectParams.z)), 0.0f));
		}
	}
	if (wall > 0.0f) surfaceNormal = norm;	// a thin coat: the wall's own shape
	float4 normal =  float4(surfaceNormal, 1);

	float3 snow_tex = TESR_SnowAccumulationColor.rgb;	// sand: only a tint, the colour is the photo's
	[branch] if (sand) {
		float3 photo = textured ? pows(lerp(ground.rgb, groundWide.rgb, 0.35f), 2.2f) : sandMean;
		snow_tex *= photo * (1.0f + 0.16f * (noise(float3(worldPos.xy / 900.0f, 3.7f)) - 0.5f)) * (1.0f - 0.18f * leeFace);
		snow_tex = lerp(luma(snow_tex), snow_tex, 0.65f);	// the photo is a strong orange: thick sand read as a saturated patch
	}
	else if (textured) {
		float3 grain = ground.rgb * groundWide.rgb / 0.64f;	// both centred on 0.8
		snow_tex *= max(0.0f, lerp(1.0f, pows(grain, 3.5f), TESR_SnowGroundParams.z)) * max(0.0f, lerp(1.0f, lerp(0.6f, 1.15f, height), TESR_SnowGroundParams.z));
	}

	// blood soaked into the snow: it tints the snow (every grain stays visible through it), pink where thin, deep red where thick,
	// darker and browner as it dries
	float bloody = saturate(conc);
	[branch] if (conc > 0.0f) {
		float packed = TESR_SnowObjectParams.w;
		float b = floor(packed / 65536.0f);
		float g = floor((packed - b * 65536.0f) / 256.0f);
		float3 stain = float3(packed - b * 65536.0f - g * 256.0f, g, b) / 255.0f;
		stain = lerp(stain, stain * float3(0.38f, 1.0f, 1.0f) + float3(0.0f, 0.028f, 0.012f), blood.y);
		snow_tex *= pows(max(stain, 0.012f), conc);	// light through a dyed layer: a little turns it pink, a lot dark red
		snow_tex *= lerp(1.0f, lerp(0.75f, 1.2f, height), bloody);	// crystals standing out of it stay lighter
	}

	snow_tex *= 1.0f - print * float3(0.62f, 0.58f, 0.52f);	// darker, slightly blue, as shaded snow is	// trodden snow: shaded inside the dent

	snow_tex *= 1.0f - trail * print * saturate(trailDeep / 12.0f) * float3(0.2f, 0.16f, 0.1f);	// less sky light on the floor of a deep print

	float fresnelCoeff = saturate(pow(1 - shade(eyeDirection, surfaceNormal), 5));
	float3 snowSpec = pows(shades(normalize(TESR_SunDirection.xyz + eyeDirection), surfaceNormal), 20) * fresnelCoeff;

	float3 ambient = snow_tex * pows(TESR_SunAmbient.rgb,2.2); // linearise
	float2 shadow = tex2D(TESR_PointShadowBuffer, IN.UVCoord).rg;
	shadow.r = lerp(1.0f, shadow.r, useShadows); // disable shadow sampling if shadows are disabled in game
	if (textured && useShadows) shadow.r = lerp(shadow.r, max(shadow.r, shadowAround), TESR_SnowGroundParams.y * crevice);	// thin crevice shadows filled by snow
	shadow.r *= lerp(1.0f, trailLit, trail);	// the print's own wall
	shadow.r = lerp(shadow.r, 1.0f, TESR_ShadowFade.x);	// fade shadows to light when sun is low

	float3 diffuse = snow_tex * shade(TESR_SunDirection, normal) * sunColor * diffusePower * shadow.r;
	float3 spec = snowSpec * sunColor * specularPower * shadow.r;
	float3 fresnel = (0.25f * fresnelCoeff + 0.12f) * sunColor * fresnelPower;	// mostly view independent: snow looks alike from above and along it
	float3 sparkles = pows(shades(eyeDirection, normalize(expand(tex2D(TESR_BlueNoiseSampler, worldPos.xy / 200).rgb))), 1000) * 0.2 * shadow.r;
	if (sand) {	// dry sand is rough: hardly any shine, no glints
		spec *= 0.12f;
		fresnel *= 0.1f;
		sparkles = 0.0f;
	}

	if (textured) {
		// glints: single grains catching the sun, more on the smoother (icier) ones
		float3 glintDir = normalize(expand(tex2D(TESR_BlueNoiseSampler, worldPos.xy / 61.0f).rgb));
		float facing = saturate(dot(glintDir, normalize(TESR_SunDirection.xyz + eyeDirection)));
		sparkles += pows(facing, 400.0f) * (1.0f - groundN.r) * TESR_SnowGroundParams.w * sunColor * shadow.r;
	}

	// float4 snowColor = float4(ambient + diffuse + spec + fresnel, 1);
	float4 snowColor = float4(ambient + diffuse + spec + fresnel * (1.0f - 0.5f * bloody) + sparkles * (1.0f - 0.6f * bloody), 1);
	snowColor.rgb *= lerp(sand ? 1.0f : TESR_SnowNightParams.x, 1.0f, saturate(TESR_SunAmount.x));	// before the lamps: they light it as before
	float pointLightsPower = 0.5;

	shadow.g = 1; // disable point light shadows for debug

	for (int i = 0; i<12; i++){
		snowColor.rgb += GetPointLightContribution(worldPos, TESR_ShadowLightPosition[i], normal) * linearize(float4(TESR_LightColor[i].rgb * TESR_LightColor[i].a, 1)) * pointLightsPower * shadow.g;
		snowColor.rgb += GetPointLightContribution(worldPos, TESR_LightPosition[i], normal) * linearize(float4(TESR_LightColor[12 + i].rgb * TESR_LightColor[12 + i].a, 1)) * pointLightsPower * shadow.g;
	}

	float coverage, solid = 1.0f;	// solid (sand): 0 a thin film that only stains the ground, 1 sand that hides it
	[branch] if (sand) {
		// where sand lies: the depth map's drifts (0..3: heaps and tails high, scoured spots near 0), low dunes across the
		// wind and the photo's own relief. The level it has to reach rises with the storm's sand, so at first only heaps and
		// tails show and at the full amount open ground is patchy (Coverage).
		float all = saturate(TESR_SnowAccumulationParams.w);
		float2 wind = TESR_SnowDepthWind.xy;
		float2 q = float2(dot(worldPos.xy, wind) / (TESR_SandPileNoise.z * 0.25f), dot(worldPos.xy, float2(-wind.y, wind.x)) / TESR_SandPileNoise.z);
		q.x += noise(float3(q.y * 1.7f, q.x * 0.3f, 7.3f)) * 0.9f;	// bent ridges
		float dunes = smoothstep(0.3f, 0.7f, noise(float3(q, 0.5f)));
		// the ground under it: its darker spots (cracks, gaps between stones) count as low and fill first, its bright high
		// points poke through at the edges: its brightness against the ground around it (same surface: depth within 2.5%).
		// Four corner taps, one at a time. The shader is at the temp and constant register limits: only numbers it already
		// uses here, and nothing worked out from the settings alone (each such value takes a constant register).
		float relief = 0.0f;
		{
			const float near = clamp(1000.0f / depth, 1.5f, 4.0f);
			const float2 px = abs(float2(ddx(IN.UVCoord.x), ddy(IN.UVCoord.y))) * near;	// one pixel: gradients of an input are allowed in a branch
			const float4 o = IN.UVCoord.xyxy + float4(px, -px);
			float sum = 0.0f, n = 0.0f;
			[unroll] for (int k = 0; k < 4; k++) {
				float2 uvk = k == 0 ? o.xy : (k == 1 ? o.zw : (k == 2 ? o.xw : o.zy));
				float w = step(abs(readDepthLod(uvk) - depth), depth * 0.025f);	// lod taps: inside a branch
				sum += luma(tex2Dlod(TESR_SourceBuffer, float4(uvk, 0.0f, 0.0f))) * w;
				n += w;
			}
			if (n > 0.5f) relief = clamp(log2(max(luma(tex2Dlod(TESR_SourceBuffer, float4(IN.UVCoord, 0.0f, 0.0f))), 0.005f) * n / max(sum, 0.005f)), -1.0f, 1.0f);
			// fine detail only: farther out a pixel covers more ground than the texture grain and the taps flicker as
			// the view moves. Full up to 400 units, gone at about 670 (only numbers the shader already has).
			relief *= saturate(near - 1.5f);
		}
		float deep = (TESR_SnowDepthParams.w > 0.5f ? mapDepth : all) + 0.35f * dunes + 0.3f * (height - 0.5f) - 0.18f * relief;
		float level = lerp(0.45f, 1.175f + (0.5f - TESR_SandPileNoise.y) * 0.5f, all);
		coverage = smoothstep(level - 0.2f, level + 0.12f, deep) * saturate(all * 8.0f + deep);	// a wide, grainy edge, not a contour line
		solid = smoothstep(level - 0.02f, level + 0.4f, deep);
	}
	else {
		// create a noisy pattern of accumulation over time
		coverage = saturate(pows(noise(worldPos.xyz / (noiseSize * 0.5)) * noise(worldPos.xyz / (noiseSize * 3)) * noise(worldPos.xyz / noiseSize), 2 - 2 * amount));
		if (textured) coverage += (0.5f - height) * 0.12f;	// height blend: the hollows of the snow texture fill first, patch edges follow the grain
		coverage = saturate(smoothstep(0.2, 0.4, coverage));
	}
	float vertical = smoothstep(0.5, 0.8, shade(float3(0, 0, 1), norm));
	if (textured) vertical = max(vertical, TESR_SnowGroundParams.y * smoothstep(0.2f, 0.7f, crevice) * smoothstep(0.3f, 0.7f, amount));	// cracks fill as the cover thickens

	if (!sand && TESR_SnowDepthParams.w > 0.5f && TESR_SnowDepthParams.z > 0.0f && wall <= 0.0f) {
		// thickness cues: deep snow reads brighter and softer; the thin edge of a patch is shaded (its side), a rim where the cover ends
		float edge = 4.0f * coverage * (1.0f - coverage);
		snowColor.rgb *= 1.0f - TESR_SnowDepthParams.z * (0.3f * edge);
		snowColor.rgb *= 1.0f + TESR_SnowDepthParams.z * 0.12f * saturate(mapDepth - 1.0f);
	}

	ortho = saturate(ortho + (height - 0.5f) * 3.0f * ortho * (1.0f - ortho));	// the cover's edge follows the grain
	coverage *= 1.0f - 0.65f * print * saturate(1.5f - mapDepth);	// in a thin cover a step goes through to the ground

	float alpha = coverage * max(max(min(vertical, ortho), objectMask), bank * smoothstep(0.3f, 0.7f, amount));
	[branch] if (wall > 0.0f) {	// patchy, denser at the foot: the photo's hollows fill first
		float n = textured ? lerp(ground.a, groundWide.a, 0.4f) : 0.5f;
		float coat = smoothstep(0.0f, 0.4f, wall - (n - 0.3f) * 0.9f * TESR_SandPileNoise.x) * saturate(wall * 4.0f) * 0.9f;
		if (coat > alpha) { alpha = coat; solid = 0.75f; }
	}
	[branch] if (sand) {
		if (TESR_SandPileNoise.w > 0.5f) return float4(alpha, alpha * solid, alpha * solid, 1.0f);	// debug: red thin sand, white solid
		// thin sand is dust on the ground: its colours greyed and warmed a little toward the sand's, its light and shape kept
		// (the road shows through). Deep sand replaces it.
		float3 tone = snow_tex / max(luma(snow_tex), 0.005f);
		float3 dusty = lerp(color.rgb, luma(color.rgb) * lerp(1.0f, tone, 0.35f), 0.65f);
		snowColor.rgb = lerp(lerp(dusty, snowColor.rgb, 0.35f), snowColor.rgb, solid);
	}
	color = lerp(color, snowColor, alpha);
	color.a = 1;

    color.rgb = delinearize(color);
	return color;
}


technique
{
	pass
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 SnowCoverage();
	}
	pass
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 Scale(TESR_RenderedBuffer, 4);
	}
	pass
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 DepthBlur(TESR_RenderedBuffer, OffsetMaskH, TESR_SnowAccumulationParams.y, 3500, TESR_OrthoData.x);
	}
	pass
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 DepthBlur(TESR_RenderedBuffer, OffsetMaskV, TESR_SnowAccumulationParams.y, 3500, TESR_OrthoData.x);
	}
	pass
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 Snow(TESR_RenderedBuffer);
	}
}


// ---- Technique 1: the depth map update (one texel per map texel, ping-pong).
// Texel -> the world position nearest the camera that shares its wrapped address. A texel the camera's movement has handed to a new
// tile (or after a time jump, or when the map was not drawn for a while) restarts from the global amount.
VSOUT DepthVS(float4 position : POSITION)
{
	VSOUT o;
	position.xy = sign(position.xy);
	o.vertPos = float4(position.xy, 0.0f, 1.0f);
	o.UVCoord = float2(0.5f * (1.0f + position.x), 0.5f * (1.0f - position.y)) + 0.5f / DepthRes;
	return o;
}

float4 DepthUpdate(VSOUT IN) : COLOR0
{
	const float range = 1.0f / TESR_SnowDepthParams.x;
	float2 t = IN.UVCoord * range;
	float2 k = round((TESR_CameraPosition.xy - t) / range);
	float2 w = t + k * range;
	float tile = (k.x + 512.0f) * 1024.0f + (k.y + 512.0f);

	float G = TESR_SnowAccumulationParams.w;
	float2 prev = tex2Dlod(TESR_SnowDepthMap, float4(IN.UVCoord, 0.0f, 0.0f)).rg;
	const bool fresh = TESR_SnowDepthFlags.x > 0.5f || prev.g != tile;
	float d = fresh ? G : prev.r;

	float2 rel = w - TESR_CameraPosition.xy;
	float zScale = TESR_SnowDepthFlags.w;
	float v0, vu, vd, vs, vs2;
	float h0 = OrthoTop(rel, v0);
	float2 wind = TESR_SnowDepthWind.xy;
	float windPower = 0.3f + 0.7f * TESR_SnowDepthWind.z;
	float2 sunFlat = TESR_SunDirection.xy;
	float sunLen = length(sunFlat);
	float2 sunDir = sunLen > 0.001f ? sunFlat / sunLen : float2(0.0f, 0.0f);
	float tanSun = TESR_SunDirection.z / max(sunLen, 0.001f);

	// wind: more snow in the lee of an obstacle (it is higher upwind), less on its windward side and on exposed high spots
	float f = 1.0f;
	float shaded = 0.0f;
	if (v0 > 0.5f) {
		float hu = OrthoTop(rel - wind * 150.0f, vu);
		float hd = OrthoTop(rel + wind * 150.0f, vd);
		hu = vu > 0.5f ? hu : h0;
		hd = vd > 0.5f ? hd : h0;
		float lee = saturate((h0 - hu) * zScale / 160.0f);
		float windward = saturate((h0 - hd) * zScale / 160.0f);
		float exposed = saturate(((hu + hd) * 0.5f - h0) * zScale / 120.0f);
		[branch] if (TESR_SandPileParams.x > 0.5f) {
			// sand: a heap sloping 1 to 1.5 m up to the foot of a wall the wind blows into, long tails behind big obstacles,
			// and exposed spots swept nearly bare. 0 .. 3
			static const float3 Reach = float3(30.0f, 60.0f, 100.0f), Share = float3(1.0f, 0.75f, 0.45f);
			float heap = 0.0f;
			[unroll] for (int k = 0; k < 3; k++) {
				float vh;
				float top = OrthoTop(rel + wind * Reach[k], vh);
				if (vh > 0.5f) heap = max(heap, Share[k] * saturate((h0 - top) * zScale / 100.0f));
			}
			float vf;
			float far = OrthoTop(rel - wind * 350.0f, vf);
			if (vf > 0.5f) lee = max(lee, 0.7f * saturate((h0 - far) * zScale / 160.0f));
			f = clamp(1.0f + TESR_SnowDepthRate.w * windPower * (1.5f * lee + 2.0f * heap - 1.0f * exposed), 0.0f, 3.0f);
		}
		else f = clamp(1.0f + TESR_SnowDepthRate.w * windPower * (1.0f * lee - 0.6f * windward - 0.5f * exposed), 0.3f, 2.0f);	// the ortho depth is coarse (1 unit = about 15000 world units): only walls and the like count

		// sun shade: something toward the sun taller than the sun's slope allows blocks it
		float hs = OrthoTop(rel + sunDir * 70.0f, vs);
		float hs2 = OrthoTop(rel + sunDir * 200.0f, vs2);
		float b1 = (vs > 0.5f) ? (h0 - hs) * zScale - 70.0f * tanSun : -1.0f;
		float b2 = (vs2 > 0.5f) ? (h0 - hs2) * zScale - 200.0f * tanSun : -1.0f;
		shaded = (b1 > 0.0f || b2 > 0.0f) ? 1.0f : 0.0f;
	}

	// sun: strong light, high sun, in the open
	float sun = saturate(TESR_SunDirection.z * 3.0f) * saturate(dot(TESR_SunColor.rgb, float3(0.3333f, 0.3333f, 0.3333f)) * 1.2f);
	bool snowing = TESR_SnowDepthRate.x > 0.0f;

	// lights: lamps and fires within reach melt the snow, most at the light
	float heat = 0.0f;
	[unroll]
	for (int i = 0; i < 12; i++) {
		float4 lp = TESR_LightPosition[i];
		float4 sp = TESR_ShadowLightPosition[i];
		if (lp.w > 0.0f) { float q = saturate(1.0f - length(lp.xy - w) / min(lp.w * 0.5f, 350.0f)); heat += q * q; }
		if (sp.w > 0.0f) { float q = saturate(1.0f - length(sp.xy - w) / min(sp.w * 0.5f, 350.0f)); heat += q * q; }
	}
	heat = saturate(heat);

	[branch] if (TESR_SandPileParams.x > 0.5f) {
		// sand settles toward the place's own share: a fresh texel gets it at once (a load, a wait, a forced amount), and
		// piling stops there instead of filling the open ground to the brim
		if (fresh) d = G * f;
		float before = d;
		d += TESR_SnowDepthRate.x * f;
		if (snowing) d = min(d, max(f, before));
	}
	else d += TESR_SnowDepthRate.x * f;
	if (!snowing) d -= TESR_SnowDepthRate.y * (1.0f + 2.0f * TESR_SnowDepthFlags.y * sun * (1.0f - shaded));
	d -= TESR_SnowDepthRate.y * 40.0f * TESR_SnowDepthFlags.z * heat;
	d = clamp(d, 0.0f, TESR_SnowDepthRate.z);
	return float4(d, tile, heat, f);	// b, a: the lamp heat and drift factor the last update saw (shown by Debug 2)
}

technique
{
	pass
	{
		VertexShader = compile vs_3_0 DepthVS();
		PixelShader = compile ps_3_0 DepthUpdate();
	}
}


// ---- Technique 2: the footprint map update (ping-pong). Runs only when there are new prints or they have filled a little.
VSOUT PrintVS(float4 position : POSITION)
{
	VSOUT o;
	position.xy = sign(position.xy);
	o.vertPos = float4(position.xy, 0.0f, 1.0f);
	o.UVCoord = float2(0.5f * (1.0f + position.x), 0.5f * (1.0f - position.y)) + 0.5f / PrintRes;
	return o;
}

float4 PrintUpdate(VSOUT IN) : COLOR0
{
	const float range = 1.0f / TESR_SnowPrintParams.y;
	float2 t = IN.UVCoord * range;
	float2 k = round((TESR_CameraPosition.xy - t) / range);
	float2 w = t + k * range;
	float tile = (k.x + 512.0f) * 1024.0f + (k.y + 512.0f);

	float2 prev = tex2Dlod(TESR_SnowPrintMap, float4(IN.UVCoord, 0.0f, 0.0f)).rg;
	float p = (TESR_SnowPrintParams.w > 0.5f || prev.g != tile) ? 0.0f : max(0.0f, prev.r - TESR_SnowPrintUpdate.x);

	[unroll]
	for (int i = 0; i < 16; i++) {
		float4 s = TESR_SnowPrintStamps[i];
		float size = length(s.zw);
		float2 along = s.zw / max(size, 0.001f);
		float2 d = w - s.xy;
		float2 local = float2(dot(d, along), dot(d, float2(-along.y, along.x)));
		float r = length(local / (TESR_SnowPrintUpdate.yz * max(size, 0.001f)));
		if (i < TESR_SnowPrintUpdate.w) p = max(p, 1.0f - smoothstep(0.55f, 1.25f, r));
	}
	return float4(p, tile, 0.0f, 1.0f);
}

technique
{
	pass
	{
		VertexShader = compile vs_3_0 PrintVS();
		PixelShader = compile ps_3_0 PrintUpdate();
	}
}

// Technique 3: technique 0 with the two blur passes done in compute before the last pass (our DXVK build).
technique
{
	pass
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 SnowCoverage();
	}
	pass
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 Scale(TESR_RenderedBuffer, 4);
	}
	pass
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 Snow(TESR_SnowBlurred);
	}
}
