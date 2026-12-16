// Alpha-tested foliage that keeps its shape (objects: [Shaders.PBR.Foliage], grass: [Shaders.GrassLighting.Foliage]).
// settings: x mip coverage scale, y assumed texture size in texels (SM3 cannot ask), z mode (0 off, 1 mip fix,
// 2 mip fix + hashed alpha), w TAA jitter frame (0 without TAA).
#ifndef FOLIAGE_INCLUDED
#define FOLIAGE_INCLUDED

// Alpha averages down in the small mips, so leaves thin out and vanish far away: scale it back up per mip level
// (Ben Golus, "Anti-aliased Alpha Test"). dx, dy: screen derivatives of uv.
float FoliageMipAlpha(float alpha, float2 dx, float2 dy, float4 settings) {
	float texels = max(dot(dx, dx), dot(dy, dy)) * settings.y * settings.y;
	float mip = max(0.5f * log2(max(texels, 1e-8f)), 0.0f);
	return saturate(alpha * (1.0f + mip * settings.x));
}

float FoliageHash(float3 p) {
	p = frac(p * 0.1031f);
	p += dot(p, p.yzx + 33.33f);
	return frac((p.x + p.y) * p.z);
}

// Hashed alpha testing (Wyman & McGuire 2017): a threshold fixed to the surface, in cells about a pixel wide (two
// neighbouring cell sizes blended, so nothing pops with distance). p: a position on the surface, footprint: how much
// p changes over one pixel. With TAA the threshold moves every frame and averages into smooth edges.
float FoliageHashThreshold(float3 p, float footprint, float frame) {
	float scale = log2(1.0f / max(footprint, 1e-6f));
	float blend = frac(scale);
	float a = FoliageHash(floor(exp2(floor(scale)) * p));
	float b = FoliageHash(floor(exp2(floor(scale) + 1.0f) * p));
	float x = lerp(a, b, blend);
	float w = max(min(blend, 1.0f - blend), 1e-4f);
	// the blend of two uniform values is not uniform: map it back through its distribution
	float t = x < w ? x * x / (2.0f * w * (1.0f - w))
		: (x < 1.0f - w ? (x - 0.5f * w) / (1.0f - w)
		: 1.0f - (1.0f - x) * (1.0f - x) / (2.0f * w * (1.0f - w)));
	t = frac(t + frame * 0.6180339887f);
	return clamp(t, 1.0f / 255.0f, 1.0f);
}

#endif
