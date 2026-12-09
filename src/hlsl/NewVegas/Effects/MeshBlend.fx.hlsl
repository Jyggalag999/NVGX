// Mesh edge blending: softens the hard line where two meshes cut into each other (rock into rock, wall into ground).
// A crease is a place where depth carries on but the surface turns sharply inward. Colour from the other side of it is
// mixed in, up to half at the line itself. Nothing is mixed across a silhouette (a depth step), on the sky, the view model,
// a scope lens or water.

float4 TESR_MeshBlendData;		// x radius (units), y strength, z cos of the normal threshold, w max distance
float4 TESR_MeshBlendDebug;		// x debug view
float4 TESR_ReciprocalResolution;
float4 TESR_WaterSettings;

sampler2D TESR_RenderedBuffer : register(s0) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; };
sampler2D TESR_DepthBuffer : register(s1) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_NormalsBuffer : register(s2) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_BlueNoiseSampler : register(s3) < string ResourceName = "Effects\\bluenoise256.dds"; > = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_DepthBufferViewModel : register(s4) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };

struct VSOUT { float4 vertPos : POSITION; float2 UVCoord : TEXCOORD0; };
struct VSIN { float4 vertPos : POSITION0; float2 UVCoord : TEXCOORD0; };

VSOUT FrameVS(VSIN IN) {
	VSOUT OUT = (VSOUT)0.0f;
	OUT.vertPos = IN.vertPos;
	OUT.UVCoord = IN.UVCoord;
	return OUT;
}

#include "Includes/Helpers.hlsl"
#include "Includes/Depth.hlsl"
#include "Includes/ScopeLens.hlsl"
#include "Includes/WaterPlanes.hlsl"

static const int TAPS = 12;

bool IsViewModel(float2 uv) {
	float d = tex2Dlod(TESR_DepthBufferViewModel, float4(uv, 0.0f, 0.0f)).x;
	return (TESR_DepthConstants.z == 0 && d < 0.9f) || (TESR_DepthConstants.z > 0 && d > 0.01f);
}

float3 ViewPosition(float2 uv, float viewZ) {
	return float3((uv.x * 2.0f - 1.0f) / TESR_ProjectionTransform[0][0], (1.0f - uv.y * 2.0f) / TESR_ProjectionTransform[1][1], 1.0f) * viewZ;
}

float3 ViewNormal(float2 uv) {
	return normalize(tex2Dlod(TESR_NormalsBuffer, float4(uv, 0.0f, 0.0f)).xyz * 2.0f - 1.0f);
}

float4 MeshBlendPS(VSOUT IN) : COLOR0 {
	float2 uv = IN.UVCoord;
	float4 color = tex2Dlod(TESR_RenderedBuffer, float4(uv, 0.0f, 0.0f));
	float debug = TESR_MeshBlendDebug.x;
	float4 none = debug > 0.5f ? float4(0.0f, 0.0f, 0.0f, 1.0f) : color;

	float boost = 1.0f + 0.5f * max(TESR_MeshBlendData.y - 1.0f, 0.0f);	// above 1, Strength also widens the blend
	float radius = TESR_MeshBlendData.x * boost;
	float reach = TESR_MeshBlendData.w;
	float depth = readDepthLod(uv);
	[branch] if (depth < 20.0f || depth > reach || depth > farZ * 0.95f || IsViewModel(uv) || IsScopeLens(uv)) return none;

	// the radius on screen (uv), never wider than 32 pixels (more above Strength 1)
	float2 screen = radius * float2(TESR_ProjectionTransform[0][0], TESR_ProjectionTransform[1][1]) / (2.0f * depth);
	float pixels = screen.x / TESR_ReciprocalResolution.x;
	[branch] if (pixels < 1.5f) return none;
	screen *= min(1.0f, 32.0f * boost / pixels);

	float3 position = ViewPosition(uv, depth);
	float3 world = mul(float4(position, 1.0f), TESR_InvViewTransform).xyz;	// relative to the camera
	[branch] if (OnWaterPlane(world, 6.0f) > 0.5f) return none;
	float3 normal = ViewNormal(uv);

	float angle = tex2Dlod(TESR_BlueNoiseSampler, float4(uv / (256.0f * TESR_ReciprocalResolution.xy), 0.0f, 0.0f)).x * 6.2831853f;
	float3 sum = 0.0f;
	float total = 0.0f;
	float strongest = 0.0f;
	float gaps = 0.0f;	// taps that fall off the surface: leaves and grass are full of them, a seam has next to none
	[unroll] for (int i = 0; i < TAPS; i++) {
		float along = sqrt((i + 0.5f) / TAPS);
		float a = angle + i * 2.3999632f;
		float2 tap = uv + float2(cos(a), sin(a)) * screen * along;
		float tapDepth = readDepthLod(tap);
		float3 delta = ViewPosition(tap, tapDepth) - position;
		float3 tapNormal = ViewNormal(tap);
		// continuous surface: close in space (a silhouette is not)
		float close = saturate(2.0f - length(delta) / radius);
		gaps += close <= 0.0f ? 1.0f : 0.0f;
		float turn = saturate((TESR_MeshBlendData.z - dot(normal, tapNormal)) * 6.0f);
		// inward corners only: the two sides face each other, so a box's outer edge stays crisp
		float inward = step(dot(delta, tapNormal - normal), -0.1f * radius);
		float weight = close * turn * inward;
		sum += tex2Dlod(TESR_RenderedBuffer, float4(tap, 0.0f, 0.0f)).rgb * weight * (1.0f - 0.6f * along);
		total += weight * (1.0f - 0.6f * along);
		strongest = max(strongest, weight * saturate(1.25f - along));
	}

	float amount = saturate(strongest * 1.5f) * (1.0f - smoothstep(reach * 0.6f, reach, depth));
	amount *= 1.0f - saturate((gaps / TAPS - 0.08f) * 6.0f);
	[branch] if (debug > 0.5f) return float4(amount.xxx, 1.0f);
	[branch] if (total <= 0.0f) return color;
	return float4(lerp(color.rgb, sum / total, saturate(0.5f * TESR_MeshBlendData.y * amount)), color.a);
}

technique {
	pass { VertexShader = compile vs_3_0 FrameVS(); PixelShader = compile ps_3_0 MeshBlendPS(); }
}
