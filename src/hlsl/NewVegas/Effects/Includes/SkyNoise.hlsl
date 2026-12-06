// Shared by Aurora.fx and FantasySky.fx: value noise from a 256x256 random texture (made by AuroraEffect::RegisterTextures).
// Channel G holds channel R of the texel (37, 17) further on and A is B shifted the same way: that makes the 3D lookup one fetch.

float2 SkyNoise2(float2 p) {	// two independent smooth values
	float2 i = floor(p);
	float2 f = frac(p);
	f = f * f * (3.0f - 2.0f * f);
	return tex2Dlod(TESR_SkyNoise, float4((i + f + 0.5f) / 256.0f, 0.0f, 0.0f)).rb;
}

float SkyNoise3(float3 p) {
	float3 i = floor(p);
	float3 f = frac(p);
	f = f * f * (3.0f - 2.0f * f);
	float2 uv = (i.xy + float2(37.0f, 17.0f) * i.z + f.xy + 0.5f) / 256.0f;
	float2 v = tex2Dlod(TESR_SkyNoise, float4(uv, 0.0f, 0.0f)).rg;
	return lerp(v.x, v.y, f.z);
}

float SkyHash(float2 p) {
	float3 p3 = frac(float3(p.xyx) * 0.1031f);
	p3 += dot(p3, p3.yzx + 33.33f);
	return frac((p3.x + p3.y) * p3.z);
}

// The sky dome the water reflects (Shaders/Includes/SkyDome.hlsl reads it back): u around the horizon, v = sqrt(height),
// so the low sky, which water shows most, gets the most texels.
float3 SkyDomeDir(float2 uv) {
	float z = uv.y * uv.y;
	float a = (uv.x - 0.5f) * 6.2831853f;
	return float3(float2(cos(a), sin(a)) * sqrt(saturate(1.0f - z * z)), z);
}

// 1 where this pixel or a neighbour is sky (so the half-size passes cover the sky's edge)
float SkyNearby(float2 uv, float2 texel) {
	float d = tex2Dlod(TESR_DepthBuffer, float4(uv, 0.0f, 0.0f)).x;
	d = max(d, tex2Dlod(TESR_DepthBuffer, float4(uv + texel, 0.0f, 0.0f)).x);
	d = max(d, tex2Dlod(TESR_DepthBuffer, float4(uv - texel, 0.0f, 0.0f)).x);
	d = max(d, tex2Dlod(TESR_DepthBuffer, float4(uv + float2(texel.x, -texel.y), 0.0f, 0.0f)).x);
	d = max(d, tex2Dlod(TESR_DepthBuffer, float4(uv + float2(-texel.x, texel.y), 0.0f, 0.0f)).x);
	return d >= 0.996f ? 1.0f : 0.0f;
}
