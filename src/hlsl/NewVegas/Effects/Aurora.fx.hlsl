// Aurora (NVGX): curtains of light in the night sky, added in linear light.
// Drawn into the frame chain just before the volumetric clouds' composite (src/effects/Aurora.cpp), so clouds cover it.
// Technique 0 marches the emission layer into a half-size HDR buffer; technique 1 adds it to the picture.
// Four long, folding curtains hang along field lines that lean south, so their rays converge overhead (the "corona").
// Height gives the colour: a thin pink fringe at the foot, green above it, faint red-violet tops.

float4 TESR_AuroraData;      // x: intensity * night, y: animation time (s * Speed), z: steps, w: band scale
float4 TESR_AuroraShape;     // x: height, y: thickness (share of the height), z: horizon fade, w: cloud fade
float4 TESR_AuroraActivity;  // x: activity 0..1, y: ground light * night, zw: half-size texel
float4 TESR_AuroraColorLow;    // rgb, linear
float4 TESR_AuroraColorHigh;   // rgb, linear
float4 TESR_AuroraColorFringe; // rgb, linear

sampler2D TESR_RenderedBuffer : register(s0) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_DepthBuffer : register(s1) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_SkyNoise : register(s2) = sampler_state { ADDRESSU = WRAP; ADDRESSV = WRAP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; };
sampler2D TESR_AuroraBuffer : register(s3) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; };

#include "Includes/Depth.hlsl"
#include "Includes/Helpers.hlsl"
#include "Includes/SkyNoise.hlsl"

struct VSOUT { float4 vertPos : POSITION; float2 UVCoord : TEXCOORD0; };
struct VSIN { float4 vertPos : POSITION0; float2 UVCoord : TEXCOORD0; };
VSOUT FrameVS(VSIN IN) { VSOUT OUT = (VSOUT)0.0f; OUT.vertPos = IN.vertPos; OUT.UVCoord = IN.UVCoord; return OUT; }

static const float EARTH = 40.0f;	// planet radius in pattern units: curtains sink behind the horizon

// the curtains' light seen along dir (above the horizon); jitter -0.5..0.5 moves the samples
float3 AuroraLight(float3 dir, float jitter) {
	const float t = TESR_AuroraData.y;
	const float act = TESR_AuroraActivity.x;
	const float hb = TESR_AuroraShape.x * 3.0f;
	const float thick = hb * TESR_AuroraShape.y;
	const float steps = TESR_AuroraData.z;
	const float2 drift = TESR_CameraPosition.xy * 2.0e-6f;	// a little parallax as the player travels

	const float4 arcY = float4(2.6f, 0.5f, 5.5f, -1.3f);	// north (+Y) of the player; the last one only in a strong show
	const float4 arcAmp = float4(1.0f, 0.55f + 0.35f * act, 0.7f, 0.6f * act * act);

	float3 light = 0.0f;
	float2 prev = 0.0f;

	[loop]
	for (int i = 0; i < 48; i++) {
		if (i >= steps) break;
		const float s = saturate((i + 0.5f + jitter) / steps);
		const float u = s * sqrt(s);				// 0 at the curtain's foot, 1 at its top; samples bunch at the foot
		const float du = 1.5f * sqrt(s) / steps;
		const float h = hb + thick * u;
		const float dist = -EARTH * dir.z + sqrt(EARTH * EARTH * dir.z * dir.z + 2.0f * EARTH * h + h * h);

		float2 q = dir.xy * dist;
		q.y += 0.28f * (h - hb);					// field lines lean south going up
		q = q * TESR_AuroraData.w + drift;
		q += (SkyNoise2(q * 0.55f + float2(t * 0.021f, 3.7f - t * 0.013f)) - 0.5f) * (1.1f + 1.4f * act);	// folds
		q += (SkyNoise2(q * 1.9f + float2(-t * 0.06f, t * 0.04f)) - 0.5f) * (0.12f + 0.3f * act);			// small curls
		const float footprint = i == 0 ? 0.0f : min(abs(q.y - prev.y), 1.5f);
		const float travel = i == 0 ? 0.0f : length(q - prev);	// along the curtain too: for the fine rays
		prev = q;

		// thin bundles of field lines: seen from underneath they are the streaks that meet overhead
		const float grain = lerp(0.45f + 1.1f * SkyNoise2(q * 13.0f + float2(t * 0.35f, -t * 0.27f)).y, 1.0f, saturate(travel * 7.0f));

		float sheet = 0.0f, halo = 0.0f, tall = 0.0f;
		float a = 0.0f;
		float4 pick = float4(1.0f, 0.0f, 0.0f, 0.0f);
		[loop]
		for (int k = 0; k < 4; k++) {
			const float x = q.x + a * 19.3f;
			const float n1 = SkyNoise2(float2(x * 0.23f, t * 0.011f + a * 7.1f)).x;
			const float n2 = SkyNoise2(float2(x * 0.81f - t * 0.03f, a * 13.0f + t * 0.025f)).x;
			const float d = q.y - (dot(arcY, pick) + (n1 - 0.5f) * 3.6f + (n2 - 0.5f) * (0.7f + 1.2f * act));
			const float glow = exp(-d * d * 2.2f);
			const float width = 0.045f + 0.07f * n1;
			const float fw = max(width, footprint * 1.15f);		// a sheet thinner than a step is widened and dimmed
			float core = width / fw * exp(-d * d / (fw * fw));
			// the sheet is brighter on one face and trails off on the other
			core += 0.22f * exp(-d * d / (fw * fw * 14.0f)) * (d > 0.0f ? 1.0f : 0.35f);
			[branch] if (core > 0.004f) {
				const float along = x + (n2 - 0.5f) * 1.3f;
				const float2 r1 = SkyNoise2(float2(along * 6.5f + t * 0.22f, a * 3.0f + t * 0.05f));
				const float2 r2 = SkyNoise2(float2(along * 21.0f - t * 0.6f, a * 5.0f + t * 0.11f));
				const float soft = saturate(travel * 5.0f);	// no fine rays where a step skips past them
				const float r3 = SkyNoise2(float2(along * 58.0f + t * 0.9f, a * 17.0f + t * 0.3f)).x;
				const float fine = lerp((0.2f + 1.6f * r2.x) * (0.6f + 0.8f * r3), 1.0f, soft);
				const float rays = 0.14f + 2.4f * r1.x * r1.x * fine;
				const float patch = smoothstep(0.22f, 0.72f, SkyNoise2(float2(x * 0.42f + t * 0.045f, a * 29.0f - t * 0.018f)).x);
				const float wave = 0.75f + 0.5f * SkyNoise2(float2(x * 2.2f - t * 0.9f, a * 11.0f)).y;	// brightness running along the arc
				const float c = core * rays * (0.12f + 1.25f * patch) * wave * dot(arcAmp, pick);
				sheet += c;
				tall += c * r1.y;
			}
			halo += glow * dot(arcAmp, pick);
			a += 1.0f;
			pick = pick.wxyz;
		}

		const float top = sheet > 1e-4f ? tall / sheet : 0.5f;	// how high this ray reaches
		sheet *= grain;
		tall *= grain;
		const float foot = smoothstep(0.0f, 0.035f, u);
		const float body = foot * (exp(-u * (6.0f - 4.2f * top)) + 0.8f * exp(-u * 26.0f));
		const float pink = exp(-sqr((u - 0.014f) / 0.016f)) * (0.15f + 0.85f * act);
		const float high = smoothstep(0.12f, 0.6f, u) * exp(-u * 1.7f) * (0.35f + top);

		float3 emit = TESR_AuroraColorLow.rgb * body + TESR_AuroraColorFringe.rgb * pink * 0.95f + TESR_AuroraColorHigh.rgb * high * 0.5f;
		emit *= sheet;
		emit += (TESR_AuroraColorLow.rgb * body + TESR_AuroraColorHigh.rgb * high * 0.7f) * halo * 0.035f;	// diffuse glow
		light += emit * du;
	}

	// longer path through the layer towards the horizon
	light *= min(1.0f / (dir.z + 0.32f), 2.2f) * 2.4f;
	light *= smoothstep(0.0f, max(TESR_AuroraShape.z, 1e-3f), dir.z);
	light *= TESR_AuroraData.x * (0.55f + 0.65f * act);

	// bright cores wash out towards white-green, like on film, instead of clipping to a flat colour
	const float l = dot(light, float3(0.2126f, 0.7152f, 0.0722f));
	light += l * l * 0.55f;
	light /= 1.0f + l * 0.55f;
	return light;
}

float4 MarchPS(VSOUT IN) : COLOR0 {
	[branch] if (SkyNearby(IN.UVCoord, TESR_AuroraActivity.zw) < 0.5f) return 0.0f;
	float3 dir = normalize(toWorld(IN.UVCoord));
	[branch] if (dir.z < 0.005f) return 0.0f;
	// ordered noise: the composite's blur averages it out completely
	const float2 pixel = floor(IN.UVCoord / TESR_AuroraActivity.zw);
	return float4(AuroraLight(dir, frac(52.9829189f * frac(dot(pixel, float2(0.06711056f, 0.00583715f)))) - 0.5f), 1.0f);
}

// added onto the sky dome for the water's reflection
float4 DomePS(VSOUT IN) : COLOR0 {
	const float3 dir = SkyDomeDir(IN.UVCoord);
	[branch] if (dir.z < 0.005f) return 0.0f;
	return float4(AuroraLight(dir, 0.0f), 0.0f);
}

float4 CompositePS(VSOUT IN) : COLOR0 {
	float4 color = tex2D(TESR_RenderedBuffer, IN.UVCoord);
	const float depth = tex2D(TESR_DepthBuffer, IN.UVCoord).x;
	float3 lin = linearize(color.rgb);

	[branch] if (depth < 0.996f) {
		// faint light on the landscape, strongest on ground facing the sky
		const float g = TESR_AuroraActivity.y;
		[branch] if (g > 0.0f) {
			const float3 tint = TESR_AuroraColorLow.rgb * 0.8f + TESR_AuroraColorHigh.rgb * 0.2f;
			const float near = saturate(1.0f - depth * 1.4f);
			lin += (lin * tint * 1.6f + tint * 0.0012f) * g * near;
			color.rgb = delinearize(lin);
		}
		return color;
	}

	const float2 o = TESR_AuroraActivity.zw;
	float3 light = tex2D(TESR_AuroraBuffer, IN.UVCoord).rgb * 4.0f
		+ (tex2D(TESR_AuroraBuffer, IN.UVCoord + float2(o.x, 0.0f)).rgb + tex2D(TESR_AuroraBuffer, IN.UVCoord - float2(o.x, 0.0f)).rgb
		+ tex2D(TESR_AuroraBuffer, IN.UVCoord + float2(0.0f, o.y)).rgb + tex2D(TESR_AuroraBuffer, IN.UVCoord - float2(0.0f, o.y)).rgb) * 2.0f
		+ tex2D(TESR_AuroraBuffer, IN.UVCoord + o).rgb + tex2D(TESR_AuroraBuffer, IN.UVCoord - o).rgb
		+ tex2D(TESR_AuroraBuffer, IN.UVCoord + float2(o.x, -o.y)).rgb + tex2D(TESR_AuroraBuffer, IN.UVCoord + float2(-o.x, o.y)).rgb;
	light /= 16.0f;
	// the stock cloud layer at night is brighter than the clear sky: fade behind it (stars are too small to matter)
	// the median of three spots: a single star does not punch a hole in it, and a bright edge stays sharp
	// (the darkest of the three left a rim of full aurora inside the moon's and the clouds' edges)
	const float3 w = float3(0.2126f, 0.7152f, 0.0722f);
	const float2 far = TESR_AuroraActivity.zw * 2.0f;
	const float here = dot(lin, w);
	const float one = dot(linearize(tex2D(TESR_RenderedBuffer, IN.UVCoord + far).rgb), w);
	const float two = dot(linearize(tex2D(TESR_RenderedBuffer, IN.UVCoord - far).rgb), w);
	const float lum = max(min(here, one), min(max(here, one), two));
	light *= 1.0f - TESR_AuroraShape.w * smoothstep(0.02f, 0.12f, lum);
	light += (SkyHash(IN.UVCoord * 3517.0f) - 0.5f) * 0.0025f * saturate(light * 40.0f);	// no banding

	color.rgb = delinearize(max(lin + light, 0.0f));
	return color;
}

technique {
	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 MarchPS();
	}
}

technique {
	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 CompositePS();
	}
}

technique {
	pass {
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 DomePS();
		AlphaBlendEnable = TRUE;
		SrcBlend = ONE;
		DestBlend = ONE;
		BlendOp = ADD;
		SeparateAlphaBlendEnable = FALSE;
		ColorWriteEnable = RED | GREEN | BLUE;
	}
}
