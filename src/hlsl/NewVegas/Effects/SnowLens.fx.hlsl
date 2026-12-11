// SnowLens (NVGX): soft snowflakes that land on the lens, melt into blurry refracting drops and fade, and frost that creeps in
// from the screen edges during a snowstorm. Technique 0: the composite (full screen). 1: the cell update (one texel per cell:
// r big flake life, g its seed, b small flake life, a its seed). 2: the frost level (1 x 1). All procedural, no texture files.

float4 TESR_ReciprocalResolution;
float4 TESR_SnowLensRate;	// x spawn chance per cell this frame, y melt this frame, z frost growth this frame, w frost clear this frame
float4 TESR_SnowLensGrid;	// x cells across, y cells down, z 1/x, w 1/y
float4 TESR_SnowLensFlags;	// x 1 = start empty, y 1 = shelter test with the ortho map, z 1 = snow can reach the lens, w frame seed 0..1
float4 TESR_SnowLensLook;	// x flake size, y frost strength, z drop refraction, w aspect (cells across / cells down)
float4x4 TESR_ShadowCameraToLightTransformOrtho;

sampler2D TESR_RenderedBuffer : register(s0) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = NONE; };
sampler2D TESR_SnowLensState : register(s1) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_SnowLensFrost : register(s2) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };
sampler2D TESR_OrthoMapBuffer : register(s3) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = POINT; MINFILTER = POINT; MIPFILTER = NONE; };

struct VSOUT {
	float4 pos : POSITION;
	float2 uv : TEXCOORD0;
};

// full-screen quad; texel offset = half a texel of the target (D3D9)
VSOUT ScreenVS(float4 position : POSITION) {
	VSOUT o;
	position.xy = sign(position.xy);
	o.pos = float4(position.xy, 0.0f, 1.0f);
	o.uv = float2(0.5f * (1.0f + position.x), 0.5f * (1.0f - position.y)) + 0.5f * TESR_ReciprocalResolution.xy;
	return o;
}

VSOUT GridVS(float4 position : POSITION) {
	VSOUT o;
	position.xy = sign(position.xy);
	o.pos = float4(position.xy, 0.0f, 1.0f);
	o.uv = float2(0.5f * (1.0f + position.x), 0.5f * (1.0f - position.y)) + 0.5f * TESR_SnowLensGrid.zw;
	return o;
}

VSOUT OneVS(float4 position : POSITION) {
	VSOUT o;
	position.xy = sign(position.xy);
	o.pos = float4(position.xy, 0.0f, 1.0f);
	o.uv = float2(0.5f, 0.5f);
	return o;
}

float Hash12(float2 p) {
	float3 p3 = frac(float3(p.xyx) * 0.1031f);
	p3 += dot(p3, p3.yzx + 33.33f);
	return frac((p3.x + p3.y) * p3.z);
}

float ValueNoise(float2 p) {
	float2 i = floor(p);
	float2 f = frac(p);
	f = f * f * (3.0f - 2.0f * f);
	float a = Hash12(i);
	float b = Hash12(i + float2(1.0f, 0.0f));
	float c = Hash12(i + float2(0.0f, 1.0f));
	float d = Hash12(i + float2(1.0f, 1.0f));
	return lerp(lerp(a, b, f.x), lerp(c, d, f.x), f.y);
}

// How open the sky is above the camera: 8 points in a ring around it (70 units out, so the player's own body is not the roof),
// 40 units up, tested against the ortho map (top-down depth). 1 = open, 0 = under cover.
float OpenSky() {
	if (TESR_SnowLensFlags.y < 0.5f) return 1.0f;
	float open = 0.0f;
	[unroll]
	for (int i = 0; i < 8; i++) {
		float a = i * 0.7853982f;
		float4 o = mul(float4(cos(a) * 70.0f, sin(a) * 70.0f, 40.0f, 1.0f), TESR_ShadowCameraToLightTransformOrtho);
		o.xyz /= o.w;
		float2 uv = float2(o.x * 0.5f + 0.5f, o.y * -0.5f + 0.5f);
		float outside = (saturate(uv.x) != uv.x || saturate(uv.y) != uv.y) ? 1.0f : 0.0f;
		float top = tex2Dlod(TESR_OrthoMapBuffer, float4(uv, 0.0f, 0.0f)).r;
		open += (outside > 0.5f || top > o.z - 0.0005f) ? 1.0f : 0.0f;
	}
	return saturate((open - 2.0f) / 4.0f);	// 6 of 8 open = open, 2 or fewer = covered
}

// ---- technique 1: one texel per cell
float4 UpdatePS(VSOUT IN) : COLOR0 {
	float4 s = TESR_SnowLensFlags.x > 0.5f ? float4(0.0f, 0.0f, 0.0f, 0.0f) : tex2Dlod(TESR_SnowLensState, float4(IN.uv, 0.0f, 0.0f));
	float2 cell = floor(IN.uv * TESR_SnowLensGrid.xy);
	float exposure = TESR_SnowLensFlags.z * OpenSky();
	float seed = TESR_SnowLensFlags.w * 61.0f;

	// melting: out of the snow (cover, indoors) twice as fast; small flakes go first
	float melt = TESR_SnowLensRate.y * (2.0f - exposure);
	s.r = max(0.0f, s.r - melt);
	s.b = max(0.0f, s.b - melt * 1.4f);

	// a new flake lands in an empty cell. The per-frame chance is tiny and one float hash is too coarse for it, so it is split into
	// two draws: (chance x 64) and (1 / 64).
	float spawn = TESR_SnowLensRate.x * exposure * 64.0f;
	if (s.r <= 0.0f && Hash12(cell + seed * 1.37f) < spawn && Hash12(cell.yx * 3.11f + seed * 2.09f + 7.7f) < 0.015625f) {
		s.r = 1.0f;
		s.g = Hash12(cell * 1.91f + seed + 5.17f);
	}
	if (s.b <= 0.0f && Hash12(cell * 1.71f + seed * 0.71f + 17.0f) < spawn * 1.6f && Hash12(cell.yx * 2.57f + seed * 1.61f + 29.3f) < 0.015625f) {
		s.b = 1.0f;
		s.a = Hash12(cell * 2.33f + seed * 0.53f + 41.3f);
	}
	return s;
}

// ---- technique 2: the frost level (grows while snow reaches the lens, clears out of it)
float4 FrostPS(VSOUT IN) : COLOR0 {
	float f = TESR_SnowLensFlags.x > 0.5f ? 0.0f : tex2Dlod(TESR_SnowLensFrost, float4(0.5f, 0.5f, 0.0f, 0.0f)).r;
	float exposure = TESR_SnowLensFlags.z * OpenSky();
	// half the ring or more open: it keeps growing (a wall beside you is not a roof); it only clears well under cover
	f = saturate(f + TESR_SnowLensRate.z * exposure - TESR_SnowLensRate.w * saturate(1.0f - 2.0f * exposure));
	return float4(f, f, f, 1.0f);
}

// ---- technique 0: the composite
// One flake, life 1 -> 0: it lands (a quick pop), sits as a soft white clump, melts (life 0.62 -> 0.42) into a blurry drop that
// bends the picture behind it, slides down a little and fades. p and cell in cell units (square cells).
// flake = white cover; drop = xy picture offset (cells), z drop cover; light = x bright edge and glint, y dark edge.
void Flake(float2 p, float2 cell, float life, float seed, float scale, inout float flake, inout float3 drop, inout float2 light) {
	if (life <= 0.0f) return;
	float2 jitter = float2(frac(seed * 17.13f), frac(seed * 31.71f));
	float wet = saturate((0.62f - life) * 5.0f);
	float land = saturate((1.0f - life) * 25.0f);
	float size = TESR_SnowLensLook.x * scale * lerp(0.30f, 0.56f, frac(seed * 7.77f));	// radius in cells
	float2 slide = float2(0.0f, wet * saturate((0.62f - life) * 1.6f) * 0.3f * frac(seed * 3.31f));
	float2 d = p - (cell + 0.2f + 0.6f * jitter + slide);
	float len = length(d);
	if (len >= size * 1.45f) return;
	float2 n = d / max(len, 1e-4f);

	// the flake: ragged soft clump, grainy, with a faint six-armed heart; shrinks and thins while it melts
	if (wet < 1.0f) {
		float r = size * lerp(1.25f, 1.0f, land) * lerp(1.0f, 0.75f, wet);
		float ragged = ValueNoise(n * 2.6f + seed * 53.0f);
		float t = len / (r * (0.72f + 0.6f * ragged));
		if (t < 1.0f) {
			float grain = ValueNoise(d / size * 5.5f + seed * 97.0f);
			float angle = atan2(n.y, n.x) + seed * 6.2831853f;
			float arms = pow(abs(cos(angle * 3.0f)), 10.0f);
			float body = smoothstep(1.0f, 0.3f, t) * (0.55f + 0.75f * grain) + arms * 0.3f * saturate(1.0f - t) + smoothstep(0.55f, 0.0f, t) * 0.25f;
			flake = max(flake, saturate(body) * 0.9f * land * (1.0f - wet));
		}
	}

	// the drop
	float water = wet * saturate(life * 3.5f);
	if (water > 0.0f) {
		float r = size * 0.85f * lerp(0.7f, 1.0f, saturate(life * 2.5f));
		float2 e = d / r;
		e.y *= 0.9f;	// a little taller than wide
		float t = length(e) * (0.9f + 0.2f * ValueNoise(n * 1.8f + seed * 11.0f));
		if (t < 1.0f) {
			float cover = smoothstep(1.0f, 0.82f, t) * water;
			if (cover > drop.z) drop = float3(-d * (0.8f + 0.9f * t * t), cover);	// a small lens flips and bends what is behind it
			float ring = smoothstep(0.5f, 0.82f, t) * smoothstep(1.0f, 0.86f, t);
			float glint = smoothstep(0.24f, 0.08f, length(e - float2(-0.32f, -0.4f)));
			light.x = max(light.x, (ring * saturate(e.y * 1.3f + 0.15f) * 0.32f + glint * 0.55f) * water);
			light.y = max(light.y, smoothstep(0.65f, 0.92f, t) * smoothstep(1.0f, 0.9f, t) * saturate(-e.y + 0.5f) * 0.16f * water);
		}
	}
}

float3 Blur4(float2 uv, float pixels) {
	const float2 b = TESR_ReciprocalResolution.xy * pixels;
	return 0.25f * (tex2Dlod(TESR_RenderedBuffer, float4(uv + float2(b.x, b.y * 0.4f), 0.0f, 0.0f)).rgb +
		tex2Dlod(TESR_RenderedBuffer, float4(uv - float2(b.x, b.y * 0.4f), 0.0f, 0.0f)).rgb +
		tex2Dlod(TESR_RenderedBuffer, float4(uv + float2(-b.x * 0.4f, b.y), 0.0f, 0.0f)).rgb +
		tex2Dlod(TESR_RenderedBuffer, float4(uv - float2(-b.x * 0.4f, b.y), 0.0f, 0.0f)).rgb);
}

// short ice needles in three directions: stretched noise, only its peaks
float Needles(float2 q) {
	float2 a = float2(q.x * 0.498f + q.y * 0.867f, q.y * 0.498f - q.x * 0.867f);
	float2 b = float2(q.x * 0.498f - q.y * 0.867f, q.y * 0.498f + q.x * 0.867f);
	float2 c = float2(q.x * 0.995f + q.y * 0.0998f, q.y * 0.995f - q.x * 0.0998f);
	float n = max(ValueNoise(a * float2(28.0f, 190.0f)), ValueNoise(b * float2(28.0f, 190.0f) + 19.0f));
	return smoothstep(0.62f, 0.95f, max(n, ValueNoise(c * float2(28.0f, 190.0f) + 41.0f)));
}

float4 LensPS(VSOUT IN) : COLOR0 {
	float2 uv = IN.uv;
	float2 p = uv * TESR_SnowLensGrid.xy;
	float2 base = floor(p);
	float flake = 0.0f;
	float3 drop = 0.0f;
	float2 shine = 0.0f;

	// [loop] on both: one Flake pair in the code instead of 18 (compile 3.1 s -> 0.5 s; same maths)
	[loop]
	for (int y = -1; y <= 1; y++) {
		[loop]
		for (int x = -1; x <= 1; x++) {
			float2 cell = base + float2(x, y);
			if (cell.x < 0.0f || cell.y < 0.0f || cell.x >= TESR_SnowLensGrid.x || cell.y >= TESR_SnowLensGrid.y) continue;
			float4 s = tex2Dlod(TESR_SnowLensState, float4((cell + 0.5f) * TESR_SnowLensGrid.zw, 0.0f, 0.0f));
			Flake(p, cell, s.r, s.g, 1.0f, flake, drop, shine);
			Flake(p, cell, s.b, s.a, 0.5f, flake, drop, shine);
		}
	}

	float3 color = tex2Dlod(TESR_RenderedBuffer, float4(uv, 0.0f, 0.0f)).rgb;

	// local light level (flakes and frost are lit by what is around them, with a floor so they never read as dark specks)
	float3 around = Blur4(uv, 28.0f);
	float lit = saturate(0.34f + dot(around, float3(0.2126f, 0.7152f, 0.0722f)) * 1.1f);
	float3 snowColor = float3(0.92f, 0.95f, 1.0f) * lit;

	// a little thinner in the middle of the screen, to stay playable
	float centre = lerp(0.7f, 1.0f, smoothstep(0.08f, 0.42f, length(uv - 0.5f)));

	if (drop.z > 0.0f) {
		float3 bent = Blur4(uv + drop.xy * TESR_SnowLensGrid.zw * TESR_SnowLensLook.z, 5.0f);
		color = lerp(color, bent * 1.05f + snowColor * 0.07f, drop.z);
	}
	color *= 1.0f - shine.y;
	color += shine.x * lit * centre;
	color = lerp(color, snowColor, flake * centre);

	// frost: creeps in from the edges (corners first) as a blurred, whitened layer of ice needles
	float level = tex2Dlod(TESR_SnowLensFrost, float4(0.5f, 0.5f, 0.0f, 0.0f)).r;
	if (level > 0.001f && TESR_SnowLensLook.y > 0.001f) {
		float aspect = TESR_SnowLensLook.w;
		float ex = min(uv.x, 1.0f - uv.x) * aspect;
		float ey = min(uv.y, 1.0f - uv.y);
		float edge = min(ex, ey) * lerp(0.55f, 1.0f, smoothstep(0.0f, 0.4f, max(ex, ey)));	// in screen heights
		float reach = level * (0.04f + 0.12f * TESR_SnowLensLook.y);
		if (edge < reach * 1.6f + 0.08f) {
			float2 q = uv * float2(aspect, 1.0f);
			float n = 0.6f * ValueNoise(q * 6.0f) + 0.28f * ValueNoise(q * 15.0f) + 0.12f * ValueNoise(q * 37.0f);
			float2 warp = float2(ValueNoise(q * 11.0f), ValueNoise(q * 11.0f + 7.0f)) - 0.5f;
			float needles = Needles(q + warp * 0.06f);
			float front = reach * (0.3f + 1.4f * n) - edge;	// > 0 inside the frost
			float cover = saturate((front + needles * 0.03f) * 14.0f);
			if (cover > 0.0f) {
				float grain = 0.6f * ValueNoise(q * 320.0f) + 0.4f * ValueNoise(q * 110.0f);
				float thick = saturate(front * 9.0f);
				color = lerp(color, Blur4(uv, 9.0f), cover * 0.85f);
				float white = cover * (0.08f + 0.36f * needles * (0.4f + 0.6f * grain) + 0.16f * grain * grain + 0.34f * thick * (0.6f + 0.4f * grain));
				color = lerp(color, snowColor, saturate(white) * saturate(0.45f + 0.6f * TESR_SnowLensLook.y));
			}
		}
	}
	return float4(color, 1.0f);
}

technique
{
	pass
	{
		VertexShader = compile vs_3_0 ScreenVS();
		PixelShader = compile ps_3_0 LensPS();
	}
}

technique
{
	pass
	{
		VertexShader = compile vs_3_0 GridVS();
		PixelShader = compile ps_3_0 UpdatePS();
	}
}

technique
{
	pass
	{
		VertexShader = compile vs_3_0 OneVS();
		PixelShader = compile ps_3_0 FrostPS();
	}
}
