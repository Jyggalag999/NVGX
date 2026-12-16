// Motion Blur fullscreen shader for Oblivion/Skyrim Reloaded

#define BlurSamples 24

float4 TESR_ReciprocalResolution;
float4 TESR_MotionBlurParams;
float4 TESR_MotionBlurData;

float4 TESR_MotionBlurVelocity;		// x = motion to blur radius, y = camera move scale, z = longest radius (pixels), w = samples
float4 TESR_MotionBlurTiles;		// x, y = velocity buffer size, z = tile size (velocity texels), w = debug view
float4 TESR_MotionBlurTileCount;	// x, y = tile buffer size
float4 TESR_MotionBlurPrevProjection;
float4 TESR_MotionBlurCameraDelta;
float4x4 TESR_MotionBlurPrevViewTransform;

sampler2D TESR_RenderedBuffer : register(s0) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
sampler2D TESR_DepthBuffer : register(s1) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_DepthBufferViewModel : register(s2) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
// this effect's own buffers, bound by MotionBlurEffect::Render
sampler2D NVR_MotionBlurVelocity : register(s3) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D NVR_MotionBlurTile : register(s4) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D NVR_MotionBlurNeighbour : register(s5) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };

#include "Includes/Depth.hlsl"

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

float4 MotionBlurPS(VSOUT IN) : COLOR0
{
    float2 offsetBlurDirection;
    float3 blurredColor = 0;
	float gaussianSum = 0;
	
    offsetBlurDirection.x = clamp(TESR_MotionBlurData.x, -TESR_MotionBlurParams.z, TESR_MotionBlurParams.z);
    offsetBlurDirection.y = clamp(TESR_MotionBlurData.y, -TESR_MotionBlurParams.z, TESR_MotionBlurParams.z);

    for(int i = 0; i < BlurSamples / 2; i++)
    {
        float2 lookup;
        float4 offsetColor;
        float weight = exp((i*i) / (5.0 * TESR_MotionBlurParams.x * TESR_MotionBlurParams.x)) / TESR_MotionBlurParams.x;
 
        lookup = offsetBlurDirection * TESR_ReciprocalResolution.xy * TESR_MotionBlurParams.y;
        lookup = lookup * i / BlurSamples + IN.UVCoord; 
        offsetColor = tex2D(TESR_RenderedBuffer, lookup);
        gaussianSum += weight;
        blurredColor += (offsetColor.rgb * weight);
 
        lookup = -offsetBlurDirection * TESR_ReciprocalResolution.xy * TESR_MotionBlurParams.y;
        lookup = lookup * i / BlurSamples + IN.UVCoord;
        offsetColor = tex2D(TESR_RenderedBuffer, lookup);
        gaussianSum += weight;
        blurredColor += (offsetColor.rgb * weight);
    }
 
	blurredColor = blurredColor / gaussianSum;
	return float4(blurredColor, 1);
}

// ---------------------------------------------------------------------------------------------------------------
// Mode 1: McGuire et al. 2012, "A Reconstruction Filter for Plausible Motion Blur". Camera motion only: velocity comes
// from depth reprojection (as TAA does), the engine has no per-object velocity. Velocities are blur radii in pixels.
// ---------------------------------------------------------------------------------------------------------------

float isViewModel(float2 uv)
{
	return tex2Dlod(TESR_DepthBufferViewModel, float4(uv, 0.0f, 0.0f)).x > 0.0f ? 1.0f : 0.0f;
}

// Pass 0, half resolution.
float4 VelocityPS(float2 vpos : VPOS) : COLOR0
{
	float2 uv = (vpos + 0.5f) / TESR_MotionBlurTiles.xy;
	if (isViewModel(uv) > 0.0f) return 0.0f;	// the first-person weapon stays sharp

	float3 fromPrevCamera = toWorld(uv) * readDepthLod(uv) + TESR_MotionBlurCameraDelta.xyz * TESR_MotionBlurVelocity.y;
	float3 prevRight   = float3(TESR_MotionBlurPrevViewTransform[0][0], TESR_MotionBlurPrevViewTransform[1][0], TESR_MotionBlurPrevViewTransform[2][0]);
	float3 prevUp      = float3(TESR_MotionBlurPrevViewTransform[0][1], TESR_MotionBlurPrevViewTransform[1][1], TESR_MotionBlurPrevViewTransform[2][1]);
	float3 prevForward = float3(TESR_MotionBlurPrevViewTransform[0][2], TESR_MotionBlurPrevViewTransform[1][2], TESR_MotionBlurPrevViewTransform[2][2]);
	float viewZ = dot(fromPrevCamera, prevForward);
	if (viewZ <= 0.0f) return 0.0f;

	float2 ndc = float2(dot(fromPrevCamera, prevRight) * TESR_MotionBlurPrevProjection.x,
	                    dot(fromPrevCamera, prevUp) * TESR_MotionBlurPrevProjection.y) / viewZ;
	float2 prevUV = float2(ndc.x * 0.5f + 0.5f, 0.5f - ndc.y * 0.5f);

	float2 velocity = (uv - prevUV) / TESR_ReciprocalResolution.xy * TESR_MotionBlurVelocity.x;
	float size = length(velocity);
	if (size > TESR_MotionBlurVelocity.z) velocity *= TESR_MotionBlurVelocity.z / size;
	return float4(velocity, 0.0f, 0.0f);
}

float2 longer(float2 a, float2 b)
{
	return dot(b, b) > dot(a, a) ? b : a;
}

// Pass 1: longest velocity of each tile's row (tiles x velocity rows).
float4 TileXPS(float2 vpos : VPOS) : COLOR0
{
	float2 best = 0.0f;
	int count = (int)TESR_MotionBlurTiles.z;
	[loop] for (int i = 0; i < count; i++) {
		float2 texel = float2(vpos.x * TESR_MotionBlurTiles.z + i, vpos.y);
		best = longer(best, tex2Dlod(NVR_MotionBlurVelocity, float4((texel + 0.5f) / TESR_MotionBlurTiles.xy, 0.0f, 0.0f)).xy);
	}
	return float4(best, 0.0f, 0.0f);
}

// Pass 2: longest of those down the tile.
float4 TileYPS(float2 vpos : VPOS) : COLOR0
{
	float2 best = 0.0f;
	int count = (int)TESR_MotionBlurTiles.z;
	float2 size = float2(TESR_MotionBlurTileCount.x, TESR_MotionBlurTiles.y);
	[loop] for (int i = 0; i < count; i++) {
		float2 texel = float2(vpos.x, vpos.y * TESR_MotionBlurTiles.z + i);
		best = longer(best, tex2Dlod(NVR_MotionBlurTile, float4((texel + 0.5f) / size, 0.0f, 0.0f)).xy);
	}
	return float4(best, 0.0f, 0.0f);
}

// Pass 3: longest of the 3x3 neighbouring tiles, so a fast edge can blur into the next tile.
float4 NeighbourPS(float2 vpos : VPOS) : COLOR0
{
	float2 best = 0.0f;
	[unroll] for (int y = -1; y <= 1; y++)
		[unroll] for (int x = -1; x <= 1; x++)
			best = longer(best, tex2Dlod(NVR_MotionBlurTile, float4((vpos + float2(x, y) + 0.5f) / TESR_MotionBlurTileCount.xy, 0.0f, 0.0f)).xy);
	return float4(best, 0.0f, 0.0f);
}

float cone(float distance, float radius)
{
	return saturate(1.0f - distance / radius);
}

float cylinder(float distance, float radius)
{
	return 1.0f - smoothstep(0.95f * radius, 1.05f * radius, distance);
}

// Pass 4, full resolution: gather along the neighbourhood's longest velocity, weighting by depth and by who moves.
float4 GatherPS(VSOUT IN, float2 vpos : VPOS) : COLOR0
{
	float2 uv = IN.UVCoord;
	float4 color = tex2Dlod(TESR_RenderedBuffer, float4(uv, 0.0f, 0.0f));
	float2 texel = TESR_ReciprocalResolution.xy;

	float2 tile = floor(floor(vpos * 0.5f) / TESR_MotionBlurTiles.z);
	float2 direction = tex2Dlod(NVR_MotionBlurNeighbour, float4((tile + 0.5f) / TESR_MotionBlurTileCount.xy, 0.0f, 0.0f)).xy;
	float2 centreVelocity = tex2Dlod(NVR_MotionBlurVelocity, float4(uv, 0.0f, 0.0f)).xy;

	[branch] if (TESR_MotionBlurTiles.w > 0.5f)	// debug: red/green = direction, brightness = blur length, black = still
		return float4(saturate(length(centreVelocity) / TESR_MotionBlurVelocity.z) * float3(normalize(centreVelocity + 1e-5f) * 0.5f + 0.5f, 0.25f), 1.0f);

	[branch] if (dot(direction, direction) <= 0.25f || isViewModel(uv) > 0.0f) return color;

	float centreDepth = readDepthLod(uv);
	float centreSpeed = max(length(centreVelocity), 0.5f);
	float directionLength = length(direction);
	float jitter = frac(52.9829189f * frac(dot(vpos, float2(0.06711056f, 0.00583715f)))) - 0.5f;

	float weight = 1.0f / centreSpeed;
	float3 sum = color.rgb * weight;
	float samples = TESR_MotionBlurVelocity.w;
	int count = (int)samples;
	[loop] for (int i = 0; i < count; i++) {
		float t = lerp(-1.0f, 1.0f, (i + jitter + 1.0f) / (samples + 1.0f));
		float2 sampleUV = uv + floor(direction * t + 0.5f) * texel;
		if (isViewModel(sampleUV) > 0.0f) continue;	// never smear the weapon into the scene

		float distance = abs(t) * directionLength;
		float depth = readDepthLod(sampleUV);
		float speed = max(length(tex2Dlod(NVR_MotionBlurVelocity, float4(sampleUV, 0.0f, 0.0f)).xy), 0.5f);

		float extent = 0.03f * min(centreDepth, depth) + 1.0f;
		float inFront = saturate(1.0f - (depth - centreDepth) / extent);
		float behind = saturate(1.0f - (centreDepth - depth) / extent);

		float a = inFront * cone(distance, speed)				// a moving foreground smears over this pixel
		        + behind * cone(distance, centreSpeed)			// this pixel moves: show what is behind it
		        + cylinder(distance, speed) * cylinder(distance, centreSpeed) * 2.0f;	// both move together

		sum += tex2Dlod(TESR_RenderedBuffer, float4(sampleUV, 0.0f, 0.0f)).rgb * a;
		weight += a;
	}

	return float4(sum / weight, color.a);
}

technique
{
	pass
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 MotionBlurPS();
	}
 
	pass
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 MotionBlurPS();
	}
}

technique Reconstruct
{
	pass Velocity
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 VelocityPS();
	}
	pass TileX
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 TileXPS();
	}
	pass TileY
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 TileYPS();
	}
	pass Neighbour
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 NeighbourPS();
	}
	pass Gather
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 GatherPS();
	}
}
