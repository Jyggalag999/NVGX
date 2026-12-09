// BloodLens fullscreen shader for Oblivion/Skyrim Reloaded

float4 TESR_BloodLensParams;
float4 TESR_BloodLensColor;

sampler2D TESR_RenderedBuffer : register(s0) = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };
// 4x4 atlas (R coverage, G thickness, B 1): rows 0-1 splashes, row 2 runs, row 3 spray. Without the file the
// sampler reads black and the procedural splatter below is used.
sampler2D TESR_BloodSplats : register(s1) < string ResourceName = "Effects\bloodsplats.dds"; > = sampler_state { ADDRESSU = CLAMP; ADDRESSV = CLAMP; MAGFILTER = LINEAR; MINFILTER = LINEAR; MIPFILTER = LINEAR; };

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

// Procedural splatter: every hit gets its own seed (Params.x), size and wetness mix (Params.y) and side (Params.z),
// so no two splashes look alike. Params.w is the opacity, Color.w the seconds since the hit.
float Hash(float2 p)
{
	float3 p3 = frac(float3(p.xyx) * 0.1031);
	p3 += dot(p3, p3.yzx + 33.33);
	return frac((p3.x + p3.y) * p3.z);
}

float Noise(float2 p)
{
	float2 i = floor(p), f = frac(p);
	f = f * f * (3.0 - 2.0 * f);
	return lerp(lerp(Hash(i), Hash(i + float2(1, 0)), f.x), lerp(Hash(i + float2(0, 1)), Hash(i + float2(1, 1)), f.x), f.y);
}

// the same, built from the atlas: two splashes, a run and three sprays, each picked, turned and mirrored per hit
float BloodAtlas(float2 p, float aspect, float height)
{
	float seed = TESR_BloodLensParams.x * 317.0;
	float age = TESR_BloodLensColor.w;
	float t = 0.0;
	[loop] for (int i = 0; i < 6; i++)
	{
		float2 k = float2(seed + i * 17.3, i * 5.7);
		bool splash = i < 2, run = i == 2;
		float cell = splash ? floor(Hash(k + 6.6) * 8.0) : (run ? 8.0 : 12.0) + floor(Hash(k + 6.6) * 4.0);
		float angle = TESR_BloodLensParams.z * 1.57 + (Hash(k) - 0.5) * (i == 0 ? 1.4 : 5.0);
		float2 c = float2(cos(angle) * aspect, sin(angle)) * lerp(0.30, 0.46, Hash(k + 1.1));
		float size = lerp(0.45, 0.75, Hash(k + 2.2)) * lerp(0.85, 1.25, TESR_BloodLensParams.y);
		if (splash && cell > 3.5) size *= 0.7;	// the solid pools cover more of the view
		if (run) { c.y = lerp(-0.3, -0.05, Hash(k + 3.3)); size *= 1.1; }
		float turn = run ? 0.0 : (Hash(k + 4.4) - 0.5) * (splash ? 1.2 : 6.28);
		float2 d = p - c;
		float2 q = float2(d.x * cos(turn) + d.y * sin(turn), d.y * cos(turn) - d.x * sin(turn)) / size;
		if (Hash(k + 5.5) > 0.5) q.x = -q.x;
		q += 0.5;
		if (all(saturate(q) == q))
		{
			float2 at = (float2(fmod(cell, 4.0), floor(cell / 4.0)) + q) * 0.25;
			float2 s = tex2Dlod(TESR_BloodSplats, float4(at, 0, max(0.0, log2(512.0 / (size * height))))).rg;
			float cover = s.r * lerp(0.6, 1.0, s.g);
			if (run) cover *= smoothstep(0.06, -0.02, q.y - (0.2 + 0.85 * saturate(age / 2.5)));	// creeps down
			t = max(t, cover);
		}
	}
	return t;
}

// thickness of the blood at p (screen centre 0, height 1), 0 = none
float Blood(float2 p, float aspect)
{
	float seed = TESR_BloodLensParams.x * 317.0;
	float age = TESR_BloodLensColor.w;
	float rough = (Noise(p * 14.0 + seed) - 0.5) + (Noise(p * 41.0 - seed) - 0.5) * 0.5;
	float t = 0.0, near = 0.0;
	[loop] for (int i = 0; i < 6; i++)
	{
		float2 k = float2(seed + i * 17.3, i * 5.7);
		// round the edge of the screen, mostly on one side
		float angle = TESR_BloodLensParams.z * 1.57 + (Hash(k) - 0.5) * (i < 4 ? 2.2 : 6.28);
		float2 c = float2(cos(angle) * aspect * 0.5, sin(angle) * 0.5) * lerp(0.55, 1.0, Hash(k + 1.1));
		float r = lerp(0.025, 0.11, Hash(k + 2.2) * Hash(k + 2.2)) * lerp(0.8, 1.5, TESR_BloodLensParams.y) * (i == 0 ? 1.5 : 1.0);
		float2 d = p - c;
		float len = length(d);
		// streaked away from the middle of the view, as if flung across the glass
		float2 away = c / max(length(c), 0.0001);
		float2 across = float2(-away.y, away.x);
		float stretched = length(float2(dot(d, away) * lerp(0.45, 0.8, Hash(k + 4.4)), dot(d, across) * 1.15));
		float2 dir = d / max(len, 0.0001);
		float spikes = pow(Noise(dir * 7.0 + k), 4.0) * 0.7;	// thrown tongues
		float shape = stretched / (r * (1.0 + spikes)) + rough * 1.5;
		float body = smoothstep(1.25, 0.2, shape) * lerp(0.35, 1.25, Noise(p * 11.0 + k));	// pooled in places, thin in others
		t = max(t, saturate(body));
		near = max(near, saturate(1.0 - len / (r * 5.0)));
		// a run that creeps down from the bigger splats
		float run = r * 4.0 * Hash(k + 3.3) * saturate(age / 2.5) * step(0.045, r);
		float down = d.y;
		float wobble = (Noise(float2(down * 18.0, k.x)) - 0.5) * 0.02;
		float width = r * 0.11 * (1.0 + smoothstep(run - r * 0.4, run, down));	// bead at the tip
		float trail = smoothstep(width, width * 0.4, abs(d.x + wobble)) * step(0.0, down) * smoothstep(run + 0.012, run - 0.012, down) * step(0.001, run);
		t = max(t, trail * 0.75);
	}
	// fine spray around the splats
	[loop] for (int j = 0; j < 2; j++)
	{
		float2 g = p * (j == 0 ? 22.0 : 55.0) + seed + j * 9.0;
		float2 cell = floor(g);
		float2 o = frac(g) - 0.5 - (float2(Hash(cell + 3.0), Hash(cell + 8.0)) - 0.5) * 0.55;
		float size = lerp(0.06, 0.22, Hash(cell + 5.0));
		float drop = smoothstep(size, size * 0.5, length(o) + rough * 0.08);
		t = max(t, drop * step(Hash(cell), near * 0.45) * 0.8);
	}
	return t;
}

float4 BloodLensPS (VSOUT IN) : COLOR
{
	float2 uv = IN.UVCoord;
	float aspect = abs(ddy(uv.y)) / max(abs(ddx(uv.x)), 0.000001);
	float2 p = (uv - 0.5) * float2(aspect, 1.0);
	float e = 0.0025;
	float height = 1.0 / max(abs(ddy(uv.y)), 0.000001);
	float t;
	float2 slope;
	[branch] if (tex2Dlod(TESR_BloodSplats, float4(0, 0, 0, 0)).b > 0.5)
	{
		t = BloodAtlas(p, aspect, height);
		slope = float2(BloodAtlas(p + float2(e, 0), aspect, height), BloodAtlas(p + float2(0, e), aspect, height)) - t;
	}
	else
	{
		t = Blood(p, aspect);
		slope = float2(Blood(p + float2(e, 0), aspect), Blood(p + float2(0, e), aspect)) - t;
	}
	float opacity = saturate(TESR_BloodLensParams.w * 1.6);

	float3 scene = tex2D(TESR_RenderedBuffer, uv - slope * 0.012 * opacity).rgb;	// the wet film bends the view
	float3 red = TESR_BloodLensColor.rgb;
	float3 film = scene * lerp(1.0, red * 0.9, saturate(t * 2.0));				// thin blood tints
	// thick blood is near black-red, clotted unevenly, with a little of the view still coming through
	float3 thick = red * float3(0.17, 0.05, 0.05) * (0.45 + 0.8 * Noise(p * 9.0) + 0.35 * Noise(p * 33.0)) + scene * float3(0.18, 0.02, 0.02);
	float3 blood = lerp(film, thick, smoothstep(0.35, 0.95, t));
	float shine = pow(saturate(dot(normalize(float3(-slope * 3.0, 0.35)), normalize(float3(-0.5, -0.7, 0.6)))), 24.0);
	blood += shine * saturate(length(slope) * 6.0) * 0.35;

	float cover = lerp(0.55, 0.66, smoothstep(0.55, 0.95, t));	// thin blood stays sheer, thick clots stay readable
	float3 result = lerp(scene, blood, saturate(t * 1.8) * opacity * cover);
	// the first moment of the hit: the edges flush red
	float flush = saturate(1.0 - TESR_BloodLensColor.w / 0.6) * smoothstep(0.35, 1.0, length(uv - 0.5) * 1.6) * TESR_BloodLensParams.w;
	result = lerp(result, result * red, flush);
	return float4(result, 1);
}

technique
{
	pass
	{
		VertexShader = compile vs_3_0 FrameVS();
		PixelShader = compile ps_3_0 BloodLensPS();
	}
}