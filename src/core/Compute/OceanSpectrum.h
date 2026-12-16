#pragma once

// Starting spectrum of the FFT ocean (Tessendorf 2004, JONSWAP with a spread round the wind). Shared by Water.cpp and the
// compute harness. The patch repeats every OceanPatch game units (about 29 m); Water.hlsl uses the same figure.

#include <cmath>
#include <random>
#include <vector>

static const int	OceanSize = 256;
static const float	OceanPatch = 2048.0f;
static const float	OceanGravity = 687.0f;	// game units per second squared
static const float	OceanPeriod = 200.0f;	// seconds after which the waves repeat
static const float	OceanSlope = 0.15f;		// root mean square slope of the finished sea

// out: OceanSize^2 texels of (h0(k), conj(h0(-k))), k of texel (x,y) in FFT order. windX/Y: where the wind blows to.
static inline void OceanSpectrum(float* out, float windX, float windY) {
	const int N = OceanSize;
	const float dk = 6.2831853f / OceanPatch, wind = 420.0f, fetch = 700000.0f;
	const float peak = 22.0f * powf(OceanGravity * OceanGravity / (wind * fetch), 1.0f / 3.0f);
	const float windAngle = atan2f(windY, windX);
	std::mt19937 random(1234);	// the same sea every time
	std::vector<float> h(N * N * 2);
	for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
		const float u = ((random() >> 8) + 1) / 16777217.0f, v = (random() >> 8) / 16777216.0f;
		const float gauss = sqrtf(-2.0f * logf(u));
		const float kx = (x < N / 2 ? x : x - N) * dk, ky = (y < N / 2 ? y : y - N) * dk;
		const float k = sqrtf(kx * kx + ky * ky);
		float amplitude = 0.0f;
		if (k > 0.0f && x != N / 2 && y != N / 2) {
			const float w = sqrtf(OceanGravity * k), sigma = w <= peak ? 0.07f : 0.09f;
			const float r = expf(-(w - peak) * (w - peak) / (2.0f * sigma * sigma * peak * peak));
			const float s = OceanGravity * OceanGravity / powf(w, 5.0f) * expf(-1.25f * powf(peak / w, 4.0f)) * powf(3.3f, r);
			const float half = 0.5f * (atan2f(ky, kx) - windAngle);
			const float spread = powf(cosf(half) * cosf(half), 8.0f) + 0.02f;
			const float shortCut = expf(-k * k * 144.0f);	// no waves near the texel size
			// S(w) -> S(k): dw/dk / k
			amplitude = sqrtf(s * spread * 0.5f * OceanGravity / w / k * 0.5f) * dk * shortCut;
		}
		h[(y * N + x) * 2] = gauss * cosf(6.2831853f * v) * amplitude;
		h[(y * N + x) * 2 + 1] = gauss * sinf(6.2831853f * v) * amplitude;
	}
	double variance = 0.0;	// of the slope, over time
	for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
		const float kx = (x < N / 2 ? x : x - N) * dk, ky = (y < N / 2 ? y : y - N) * dk;
		const int a = (y * N + x) * 2, b = (((N - y) % N) * N + (N - x) % N) * 2;
		variance += (double)(kx * kx + ky * ky) * (h[a] * h[a] + h[a + 1] * h[a + 1] + h[b] * h[b] + h[b + 1] * h[b + 1]);
	}
	const float scale = variance > 0.0 ? (float)(OceanSlope / sqrt(variance)) : 0.0f;
	for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
		const int a = (y * N + x) * 2, b = (((N - y) % N) * N + (N - x) % N) * 2;
		float* t = out + (y * N + x) * 4;
		t[0] = h[a] * scale; t[1] = h[a + 1] * scale; t[2] = h[b] * scale; t[3] = -h[b + 1] * scale;
	}
}
