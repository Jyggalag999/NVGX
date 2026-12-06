// Sun glare (NVGX): what a lens and the eye do with the sun in view: a veiling glow round it, diffraction spikes from the
// aperture, a faint ring and a few ghosts mirrored through the middle of the picture. Added in linear light.
// Technique 0 measures how much of the sun's disc shows (hills, buildings, volumetric clouds) into a 1x1 target that eases
// towards the new value; technique 1 adds the glare, scaled by it.

float4 TESR_SunGlareData;    // x: strength (0 = none), y: glow, z: spikes, w: number of spikes
float4 TESR_SunGlareLens;    // x: ghosts, y: ring, z: horizontal streak, w: ease for this frame (0..1)
float4 TESR_SunGlareColor;   // rgb: the sun's colour, linear; w: 1 = the volumetric clouds' buffer is current
float4 TESR_SunDirection;

sampler2D TESR_RenderedBuffer : register(s0) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_DepthBuffer : register(s1) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_CloudHistory : register(s2) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; };
sampler2D TESR_SunGlareVisibility : register(s3) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };

#include "Includes/Depth.hlsl"
#include "Includes/Helpers.hlsl"

struct VSOUT { float4 vertPos : POSITION; float2 UVCoord : TEXCOORD0; };
struct VSIN { float4 vertPos : POSITION0; float2 UVCoord : TEXCOORD0; };
VSOUT FrameVS(VSIN IN) { VSOUT OUT = (VSOUT)0.0f; OUT.vertPos = IN.vertPos; OUT.UVCoord = IN.UVCoord; return OUT; }

// the sun on the screen (the inverse of toWorld); z <= 0: behind the camera
float3 SunOnScreen() {
	const float3 forward = float3(TESR_ViewTransform[0][2], TESR_ViewTransform[1][2], TESR_ViewTransform[2][2]);
	const float3 right = float3(TESR_ViewTransform[0][0], TESR_ViewTransform[1][0], TESR_ViewTransform[2][0]);
	const float3 up = float3(TESR_ViewTransform[0][1], TESR_ViewTransform[1][1], TESR_ViewTransform[2][1]);
	const float3 sun = TESR_SunDirection.xyz;
	const float z = dot(sun, forward);
	const float2 ndc = float2(dot(sun, right) * TESR_ProjectionTransform[0][0], dot(sun, up) * TESR_ProjectionTransform[1][1]) / max(z, 0.05f);
	return float3(ndc.x * 0.5f + 0.5f, 0.5f - ndc.y * 0.5f, z);
}

float Aspect() { return TESR_ProjectionTransform[1][1] / TESR_ProjectionTransform[0][0]; }

float4 VisibilityPS(VSOUT IN) : COLOR0 {
	const float3 sun = SunOnScreen();
	float shown = 0.0f;
	[branch] if (sun.z > 0.1f) {
		const float2 size = float2(0.012f / Aspect(), 0.012f);
		[unroll] for (int i = 0; i < 16; i++) {
			const float r = sqrt((i + 0.5f) / 16.0f), a = i * 2.3999632f;
			const float2 at = saturate(sun.xy + float2(cos(a), sin(a)) * r * size);
			float open = step(0.996f, tex2Dlod(TESR_DepthBuffer, float4(at, 0.0f, 0.0f)).x);
			if (TESR_SunGlareColor.w > 0.5f) open *= saturate(tex2Dlod(TESR_CloudHistory, float4(at, 0.0f, 0.0f)).a);
			shown += open / 16.0f;
		}
		// it still reaches into the lens a little way past the edge of the picture
		const float2 out_ = max(abs(sun.xy - 0.5f) - 0.5f, 0.0f);
		shown *= saturate(1.0f - max(out_.x, out_.y) / 0.12f) * smoothstep(0.1f, 0.35f, sun.z);
	}
	return float4(shown.xxx, TESR_SunGlareLens.w);
}

// a soft disc of the lens' aperture (a hexagon-ish blob), brighter at its rim
float Ghost(float2 p, float radius) {
	const float angle = atan2(p.y, p.x);
	const float r = length(p) / (radius * (1.0f - 0.07f * (0.5f - 0.5f * cos(angle * 6.0f))));
	return smoothstep(1.0f, 0.8f, r) * (0.45f + 0.55f * smoothstep(0.35f, 0.95f, r));
}

float4 GlarePS(VSOUT IN) : COLOR0 {
	float4 color = tex2D(TESR_RenderedBuffer, IN.UVCoord);
	const float shown = tex2Dlod(TESR_SunGlareVisibility, float4(0.5f, 0.5f, 0.0f, 0.0f)).r * TESR_SunGlareData.x;
	[branch] if (shown < 0.002f) return color;

	const float3 sun = SunOnScreen();
	[branch] if (sun.z <= 0.1f) return color;
	const float2 stretch = float2(Aspect(), 1.0f);
	const float2 p = (IN.UVCoord - sun.xy) * stretch;	// in screen heights, from the sun
	const float r = length(p);

	// veiling glow: a tight core and a wide soft wash
	float light = (0.55f * exp(-r * 16.0f) + 0.10f * exp(-r * 3.6f)) * TESR_SunGlareData.y;

	// diffraction spikes: long thin rays, with fainter fine ones between
	const float angle = atan2(p.y, p.x) + 0.26f;
	const float n = TESR_SunGlareData.w;
	const float main_ = pows(abs(cos(angle * n * 0.5f)), 220.0f);
	const float fine = pows(abs(cos(angle * n * 2.5f + 1.3f)), 60.0f) * (0.5f + 0.5f * sin(angle * 17.0f));
	light += (main_ * exp(-r * 5.0f) * 0.45f + fine * exp(-r * 11.0f) * 0.12f) * smoothstep(0.004f, 0.03f, r) * TESR_SunGlareData.z;

	float3 glare = light.xxx;

	// the ring, split a little into colours
	glare += float3(exp(-sqr((r - 0.232f) * 60.0f)), exp(-sqr((r - 0.240f) * 60.0f)), exp(-sqr((r - 0.250f) * 60.0f))) * 0.035f * TESR_SunGlareLens.y;

	// horizontal streak (anamorphic look)
	glare += float3(0.55f, 0.7f, 1.0f) * exp(-abs(p.y) * 220.0f) * exp(-abs(p.x) * 2.2f) * 0.35f * TESR_SunGlareLens.z;

	// ghosts: on the line from the sun through the middle of the picture, fading as the sun nears the middle
	[branch] if (TESR_SunGlareLens.x > 0.0f) {
		const float2 q = (IN.UVCoord - 0.5f) * stretch;
		const float2 s = (sun.xy - 0.5f) * stretch;
		const float away = smoothstep(0.04f, 0.25f, length(s));
		float3 ghosts = float3(0.35f, 0.8f, 0.45f) * Ghost(q + s * 0.35f, 0.045f) * 0.030f;
		ghosts += float3(0.4f, 0.55f, 1.0f) * Ghost(q + s * 0.65f, 0.025f) * 0.050f;
		ghosts += float3(1.0f, 0.6f, 0.3f) * Ghost(q + s * 1.15f, 0.085f) * 0.022f;
		ghosts += float3(0.8f, 0.4f, 1.0f) * Ghost(q - s * 0.30f, 0.018f) * 0.060f;
		ghosts += float3(0.3f, 0.7f, 0.9f) * Ghost(q + s * 1.70f, 0.140f) * 0.012f;
		glare += ghosts * away * TESR_SunGlareLens.x;
	}

	float3 lin = linearize(color.rgb) + glare * TESR_SunGlareColor.rgb * shown;
	color.rgb = delinearize(lin);
	return color;
}

technique {
	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 VisibilityPS();
		AlphaBlendEnable = TRUE;
		SrcBlend = SRCALPHA;
		DestBlend = INVSRCALPHA;
		BlendOp = ADD;
		SeparateAlphaBlendEnable = FALSE;
	}
}

technique {
	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 GlarePS();
	}
}
