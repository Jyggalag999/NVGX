// SkyPreview only: a flat wavy water plane below the horizon that reflects the sky dome through the game's own
// SkyDome.hlsl, to check the dome mapping. Loaded with the Effects folder as the current directory.
#include "../Shaders/Includes/SkyDome.hlsl"

float4x4 TESR_ViewTransform;
float4x4 TESR_ProjectionTransform;
float4 WaterData;	// x: wave strength, y: time

sampler2D Scene : register(s0) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; };

struct VSOUT { float4 vertPos : POSITION; float2 UVCoord : TEXCOORD0; };
VSOUT FrameVS(float4 p : POSITION0, float2 uv : TEXCOORD0) { VSOUT o; o.vertPos = p; o.UVCoord = uv; return o; }

float4 WaterPS(VSOUT IN) : COLOR0 {
	float4 scene = tex2D(Scene, IN.UVCoord);
	float3 view = float3((2.0f * IN.UVCoord.x - 1.0f) / TESR_ProjectionTransform._11, (1.0f - 2.0f * IN.UVCoord.y) / TESR_ProjectionTransform._22, 1.0f);
	float3 dir = normalize(mul((float3x3)TESR_ViewTransform, view));
	if (dir.z > -0.02f) return scene;
	float2 at = dir.xy / -dir.z;	// on the plane, one unit below the eye
	float2 wave = float2(sin(at.x * 7.0f + WaterData.y) + sin(at.y * 11.0f + at.x * 3.0f), cos(at.y * 8.0f - WaterData.y) + sin(at.x * 13.0f)) * WaterData.x;
	float3 normal = normalize(float3(wave, 1.0f));
	float3 eye = -dir;
	float3 reflection = addSkyDome(float4(0.004f, 0.006f, 0.010f, 1.0f), normal, eye).rgb;
	float fresnel = saturate(pow(1.0f - saturate(dot(eye, normal)), 5.0f) * 0.8f + 0.2f);
	float3 color = lerp(float3(0.002f, 0.004f, 0.006f), reflection, fresnel);
	return float4(pow(max(color, 0.0f), 1.0f / 2.2f), 1.0f);
}

technique {
	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 WaterPS();
	}
}
