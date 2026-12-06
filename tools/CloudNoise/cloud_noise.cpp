// Ported from Vegas Shaders (adeesababa), commit 2bf51104. Source of resource\Texturesffects\CloudShape.dds,
// CloudDetail.dds, CloudWeather.dds and NoiseVolume.dds (GPL-3.0-or-later, see License.md).
// UNOFFICIAL: builds the noise textures of the volumetric clouds (Effects\VolumetricClouds.fx.hlsl) as DDS files, so
// they are made the same way every time instead of drawn by hand. All three tile in every direction.
//   CloudShape.dds    128^3 L8 volume, full mip chain: the clouds' big shapes. Perlin-Worley noise (Perlin fbm lifted
//                     where Worley cells are bright, so it reads as billows) eroded by a finer Worley fbm, as in
//                     "The real-time volumetric cloudscapes of Horizon Zero Dawn" (Schneider, SIGGRAPH 2015).
//   CloudDetail.dds   32^3 L8 volume, full mip chain: a Worley fbm that wears away the shapes' edges into wisps.
//   CloudWeather.dds  512^2 A8R8G8B8, full mip chain: r where clouds may form (thresholded by the weather's coverage),
//                     g cloud type (0 flat layers .. 1 tall heaps), b local density.
//   NoiseVolume.dds   64^3 A8R8G8B8, full mip chain: general smooth noise for the fog and the gun smoke. r one octave of
//                     gradient noise (8 cells across the tile, like a value noise of period 1 scaled by 1/8), g four
//                     octaves of it (fbm), b a Worley fbm (billows), a another single octave, independent of r. Each is
//                     stretched so 1 % .. 99 % of its values span 0 .. 1 (mean about 0.5), as the shaders' old noise did.
// Usage: build\cloud-noise\cloud_noise.exe <output folder>   (writes the three files into it)
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <atomic>
#include <thread>
#include <functional>

static uint32_t Hash(uint32_t x, uint32_t y, uint32_t z, uint32_t seed) {
	uint32_t h = seed * 0x9E3779B9u + 0x7F4A7C15u;
	h ^= x * 0x85EBCA6Bu; h = (h << 13) | (h >> 19); h *= 5u; h += 0xE6546B64u;
	h ^= y * 0xC2B2AE35u; h = (h << 13) | (h >> 19); h *= 5u; h += 0xE6546B64u;
	h ^= z * 0x27D4EB2Fu; h = (h << 13) | (h >> 19); h *= 5u; h += 0xE6546B64u;
	h ^= h >> 16; h *= 0x85EBCA6Bu; h ^= h >> 13; h *= 0xC2B2AE35u; h ^= h >> 16;
	return h;
}
static float Unit(uint32_t h) { return (h & 0xFFFFFFu) / 16777216.0f; }
static int Wrap(int i, int period) { return ((i % period) + period) % period; }
static float Saturate(float v) { return std::min(std::max(v, 0.0f), 1.0f); }
static float Remap(float v, float lo, float hi, float newLo, float newHi) {
	return newLo + (v - lo) / std::max(hi - lo, 1e-6f) * (newHi - newLo);
}

// Distance to the nearest feature point (one per cell, period cells across the tile), in cells; 0 .. about 0.9.
static float Worley(float x, float y, float z, int period, uint32_t seed) {
	const float px = x * period, py = y * period, pz = z * period;
	const int cx = (int)std::floor(px), cy = (int)std::floor(py), cz = (int)std::floor(pz);
	float best = 1e9f;
	for (int dz = -1; dz <= 1; dz++) for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
		const int nx = cx + dx, ny = cy + dy, nz = cz + dz;
		const uint32_t wx = Wrap(nx, period), wy = Wrap(ny, period), wz = Wrap(nz, period);
		const float fx = nx + Unit(Hash(wx, wy, wz, seed)) - px;
		const float fy = ny + Unit(Hash(wx, wy, wz, seed + 101)) - py;
		const float fz = nz + Unit(Hash(wx, wy, wz, seed + 202)) - pz;
		best = std::min(best, fx * fx + fy * fy + fz * fz);
	}
	return std::sqrt(best);
}
// Bright cell centres, dark borders: the billowy look.
static float WorleyCells(float x, float y, float z, int period, uint32_t seed) {
	return 1.0f - Saturate(Worley(x, y, z, period, seed));
}
static float WorleyFbm(float x, float y, float z, int period, uint32_t seed) {
	return WorleyCells(x, y, z, period, seed) * 0.625f + WorleyCells(x, y, z, period * 2, seed + 7) * 0.25f +
		WorleyCells(x, y, z, period * 4, seed + 13) * 0.125f;
}

static float Fade(float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); }
static float Gradient(uint32_t h, float x, float y, float z) {
	switch (h & 15u) {
	case 0: return x + y; case 1: return -x + y; case 2: return x - y; case 3: return -x - y;
	case 4: return x + z; case 5: return -x + z; case 6: return x - z; case 7: return -x - z;
	case 8: return y + z; case 9: return -y + z; case 10: return y - z; case 11: return -y - z;
	case 12: return x + y; case 13: return -x + y; case 14: return -y + z; default: return -y - z;
	}
}
// Gradient noise tiling every period cells; about -1 .. 1.
static float Perlin(float x, float y, float z, int period, uint32_t seed) {
	const float px = x * period, py = y * period, pz = z * period;
	const int ix = (int)std::floor(px), iy = (int)std::floor(py), iz = (int)std::floor(pz);
	const float fx = px - ix, fy = py - iy, fz = pz - iz;
	float corner[8];
	for (int c = 0; c < 8; c++) {
		const int ox = c & 1, oy = (c >> 1) & 1, oz = (c >> 2) & 1;
		const uint32_t h = Hash(Wrap(ix + ox, period), Wrap(iy + oy, period), Wrap(iz + oz, period), seed);
		corner[c] = Gradient(h, fx - ox, fy - oy, fz - oz);
	}
	const float u = Fade(fx), v = Fade(fy), w = Fade(fz);
	const float x00 = corner[0] + (corner[1] - corner[0]) * u, x10 = corner[2] + (corner[3] - corner[2]) * u;
	const float x01 = corner[4] + (corner[5] - corner[4]) * u, x11 = corner[6] + (corner[7] - corner[6]) * u;
	const float y0 = x00 + (x10 - x00) * v, y1 = x01 + (x11 - x01) * v;
	return y0 + (y1 - y0) * w;
}
// 0 .. 1 fbm of octaves Perlin layers, each twice the frequency and half the weight of the last.
static float PerlinFbm(float x, float y, float z, int period, int octaves, uint32_t seed) {
	float sum = 0.0f, weight = 0.5f, total = 0.0f;
	for (int o = 0; o < octaves; o++) {
		sum += Perlin(x, y, z, period << o, seed + o * 31) * weight;
		total += weight;
		weight *= 0.5f;
	}
	return Saturate(sum / total * 0.75f + 0.5f);
}

// ---- DDS writing (uncompressed; volume or 2D; full mip chain) ----
struct DdsPixelFormat { uint32_t size, flags, fourCC, bits, r, g, b, a; };
struct DdsHeader {
	uint32_t size, flags, height, width, pitch, depth, mips, reserved[11];
	DdsPixelFormat format;
	uint32_t caps, caps2, caps3, caps4, reserved2;
};

static bool WriteDds(const std::string& path, int width, int height, int depth, int bytesPerPixel,
	const std::vector<std::vector<uint8_t>>& levels) {
	DdsHeader h = {};
	h.size = 124;
	h.flags = 0x1 | 0x2 | 0x4 | 0x8 | 0x1000 | 0x20000 | (depth > 1 ? 0x800000 : 0);
	h.width = width; h.height = height; h.depth = depth > 1 ? depth : 0;
	h.pitch = width * bytesPerPixel;
	h.mips = (uint32_t)levels.size();
	h.format.size = 32;
	if (bytesPerPixel == 1) { h.format.flags = 0x20000; h.format.bits = 8; h.format.r = 0xFF; }	// luminance
	else { h.format.flags = 0x40 | 0x1; h.format.bits = 32; h.format.r = 0xFF0000; h.format.g = 0xFF00; h.format.b = 0xFF; h.format.a = 0xFF000000u; }
	h.caps = 0x1000 | 0x8 | 0x400000;
	h.caps2 = depth > 1 ? 0x200000 : 0;
	FILE* f = std::fopen(path.c_str(), "wb");
	if (!f) return false;
	const uint32_t magic = 0x20534444;	// "DDS "
	std::fwrite(&magic, 4, 1, f);
	std::fwrite(&h, sizeof(h), 1, f);
	for (const auto& level : levels) std::fwrite(level.data(), 1, level.size(), f);
	std::fclose(f);
	return true;
}

// Box-filtered mip chain of a channels-per-texel volume (depth 1 for a 2D texture).
static std::vector<std::vector<uint8_t>> MipChain(std::vector<uint8_t> top, int w, int h, int d, int channels) {
	std::vector<std::vector<uint8_t>> levels;
	levels.push_back(top);
	while (w > 1 || h > 1 || d > 1) {
		const int nw = std::max(w / 2, 1), nh = std::max(h / 2, 1), nd = std::max(d / 2, 1);
		std::vector<uint8_t> next((size_t)nw * nh * nd * channels);
		const std::vector<uint8_t>& prev = levels.back();
		for (int z = 0; z < nd; z++) for (int y = 0; y < nh; y++) for (int x = 0; x < nw; x++) for (int c = 0; c < channels; c++) {
			int sum = 0, count = 0;
			for (int dz = 0; dz < (d > 1 ? 2 : 1); dz++) for (int dy = 0; dy < (h > 1 ? 2 : 1); dy++) for (int dx = 0; dx < (w > 1 ? 2 : 1); dx++) {
				sum += prev[(((size_t)(z * 2 + dz) * h + (y * 2 + dy)) * w + (x * 2 + dx)) * channels + c];
				count++;
			}
			next[(((size_t)z * nh + y) * nw + x) * channels + c] = (uint8_t)((sum + count / 2) / count);
		}
		levels.push_back(std::move(next));
		w = nw; h = nh; d = nd;
	}
	return levels;
}

static uint8_t Byte(float v) { return (uint8_t)std::lround(Saturate(v) * 255.0f); }

// Linear stretch so the 1st .. 99th percentiles of values span 0 .. 1.
static void Stretch(std::vector<float>& values) {
	std::vector<float> sorted = values;
	std::sort(sorted.begin(), sorted.end());
	const float lo = sorted[sorted.size() / 100], hi = sorted[sorted.size() * 99 / 100];
	for (float& v : values) v = Saturate((v - lo) / std::max(hi - lo, 1e-6f));
}

// Variant generators (cloud looks). Seed 0 gives exactly the default textures below; another seed gives another pattern of the same kind.
static bool MakeShape(const std::string& file, uint32_t seed) {
	const int n = 128;
	std::vector<uint8_t> voxels((size_t)n * n * n);
	for (int z = 0; z < n; z++) for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) {
		const float u = (x + 0.5f) / n, v = (y + 0.5f) / n, w = (z + 0.5f) / n;
		const float perlin = PerlinFbm(u, v, w, 4, 3, 11 + seed);
		const float worley = WorleyFbm(u, v, w, 4, 23 + seed);
		const float perlinWorley = Saturate(Remap(perlin, 0.0f, 1.0f, worley, 1.0f));
		const float erosion = WorleyFbm(u, v, w, 4, 37 + seed);
		voxels[((size_t)z * n + y) * n + x] = Byte(Remap(perlinWorley, erosion - 1.0f, 1.0f, 0.0f, 1.0f));
	}
	return WriteDds(file, n, n, n, 1, MipChain(voxels, n, n, n, 1));
}
static bool MakeDetail(const std::string& file, uint32_t seed) {
	const int n = 32;
	std::vector<uint8_t> voxels((size_t)n * n * n);
	for (int z = 0; z < n; z++) for (int y = 0; y < n; y++) for (int x = 0; x < n; x++)
		voxels[((size_t)z * n + y) * n + x] = Byte(WorleyFbm((x + 0.5f) / n, (y + 0.5f) / n, (z + 0.5f) / n, 2, 53 + seed));
	return WriteDds(file, n, n, n, 1, MipChain(voxels, n, n, n, 1));
}
// cells: Worley cells per tile (3 = the default pattern); perlinShare: how much of the coverage is the smooth Perlin (1) vs the cells (0 at the pattern's low end)
static bool MakeMap(const std::string& file, uint32_t seed, int cells, float cellWeight) {
	const int n = 512;
	std::vector<uint8_t> texels((size_t)n * n * 4);
	for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) {
		const float u = (x + 0.5f) / n, v = (y + 0.5f) / n;
		const float perlin = PerlinFbm(u, v, 0.37f, 4, 6, 71 + seed);
		const float c = WorleyFbm(u, v, 0.61f, cells, 83 + seed);
		const float coverage = Saturate(Remap(perlin, 0.0f, 1.0f, c * cellWeight, 1.0f));
		const float type = PerlinFbm(u, v, 0.13f, 2, 3, 97 + seed);
		const float density = PerlinFbm(u, v, 0.83f, 8, 3, 109 + seed);
		uint8_t* t = &texels[((size_t)y * n + x) * 4];
		t[0] = Byte(density); t[1] = Byte(type); t[2] = Byte(coverage); t[3] = 255;
	}
	return WriteDds(file, n, n, 1, 4, MipChain(texels, n, n, 1, 4));
}

// ==============================================================================================================// Cloud look library (cloud_noise --library): the weather maps, shape sets and cirrus textures of CloudLooks.toml.
// Everything here is a function of (u, v[, w]) in 0..1 of the tile, so the 2K and 4K maps (and the 128^3 and 256^3 shapes)
// are the same pattern at two resolutions (the bigger one adds a couple of finer octaves). Fixed seeds: same files every run.
// Maps: A8R8G8B8 1K (the 4K ones BC1), r coverage, g cloud type, b density, alpha opaque (the shader reads the alpha as 1). Shapes: L8 volumes.
// =====================================================================================================================
static void ParallelFor(int count, const std::function<void(int)>& fn) {
	std::atomic<int> next(0);
	const unsigned n = std::max(1u, std::min(std::thread::hardware_concurrency(), 32u));
	std::vector<std::thread> pool;
	for (unsigned t = 0; t < n; t++) pool.emplace_back([&]() { for (int i; (i = next++) < count;) fn(i); });
	for (auto& t : pool) t.join();
}

static float Smooth(float a, float b, float v) { const float t = Saturate((v - a) / std::max(b - a, 1e-6f)); return t * t * (3.0f - 2.0f * t); }

// 2D versions (cells px by py across the tile; px != py stretches the pattern).
static float Worley2(float x, float y, int px, int py, uint32_t seed) {
	const float fx = x * px, fy = y * py;
	const int cx = (int)std::floor(fx), cy = (int)std::floor(fy);
	float best = 1e9f;
	for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
		const int nx = cx + dx, ny = cy + dy;
		const uint32_t wx = Wrap(nx, px), wy = Wrap(ny, py);
		const float ox = nx + Unit(Hash(wx, wy, 5, seed)) - fx, oy = ny + Unit(Hash(wx, wy, 5, seed + 101)) - fy;
		best = std::min(best, ox * ox + oy * oy);
	}
	return std::sqrt(best);
}
static float WorleyCells2(float x, float y, int px, int py, uint32_t seed) { return 1.0f - Saturate(Worley2(x, y, px, py, seed)); }
static float WorleyFbm2(float x, float y, int px, int py, uint32_t seed) {
	return WorleyCells2(x, y, px, py, seed) * 0.625f + WorleyCells2(x, y, px * 2, py * 2, seed + 7) * 0.25f + WorleyCells2(x, y, px * 4, py * 4, seed + 13) * 0.125f;
}
static float Perlin2(float x, float y, int px, int py, uint32_t seed) {
	static float gx[16], gy[16]; static bool init = false;
	if (!init) { for (int i = 0; i < 16; i++) { gx[i] = std::cos(i * 0.39269908f); gy[i] = std::sin(i * 0.39269908f); } init = true; }
	const float fx = x * px, fy = y * py;
	const int ix = (int)std::floor(fx), iy = (int)std::floor(fy);
	const float tx = fx - ix, ty = fy - iy;
	float c[4];
	for (int k = 0; k < 4; k++) {
		const int ox = k & 1, oy = k >> 1;
		const uint32_t h = Hash(Wrap(ix + ox, px), Wrap(iy + oy, py), 9, seed) & 15u;
		c[k] = gx[h] * (tx - ox) + gy[h] * (ty - oy);
	}
	const float u = Fade(tx), v = Fade(ty);
	const float a = c[0] + (c[1] - c[0]) * u, b = c[2] + (c[3] - c[2]) * u;
	return a + (b - a) * v;
}
// 0 .. 1 fbm, spread so most of the range is used. extra: finer octaves added by the 4K maps (tiny weight).
static float Fb(float x, float y, int px, int py, int oct, uint32_t seed) {
	float sum = 0.0f, weight = 1.0f, total = 0.0f;
	for (int o = 0; o < oct; o++) { sum += Perlin2(x, y, px << o, py << o, seed + o * 31) * weight; total += weight; weight *= 0.5f; }
	return Saturate(sum / total * 1.7f + 0.5f);
}
static float FbI(float x, float y, int p, int oct, uint32_t seed) { return Fb(x, y, p, p, oct, seed); }

struct MapRecipe { const char* name; int kind; uint32_t seed; };
enum { K_CELLS, K_SPARSE, K_STREETS, K_BANDS, K_CLUSTERS, K_BROKEN, K_OVERCAST, K_OVERCAST_SOFT, K_TOWERS, K_MACKEREL, K_FRONTAL };
// The procedural maps of CloudLooks.toml (see the notes there). The seed fixes a map's pattern: keep it with its name.
static const MapRecipe MapTable[] = {
	{ "scattered_cells_a", K_CELLS, 1 }, { "scattered_cells_b", K_CELLS, 2 },
	{ "streets_a", K_STREETS, 5 }, { "streets_b", K_STREETS, 6 },
	{ "broken_a", K_BROKEN, 10 }, { "broken_b", K_BROKEN, 11 },
	{ "overcast_low", K_OVERCAST, 12 }, { "overcast_soft", K_OVERCAST_SOFT, 13 },
	{ "frontal_edge_a", K_FRONTAL, 16 },
};

// r coverage, g type (0 flat layers .. 1 tall heaps), b density. extra = finer octaves (0 for 2K, 2 for 4K).
static void EvalMap(const MapRecipe& m, float u, float v, int extra, float out[3]) {
	const uint32_t s = m.seed * 1000u;
	float r = 0.0f, type = 0.5f;
	const int E = extra;
	switch (m.kind) {
	case K_CELLS: {
		const int cells = (m.seed % 2) ? 14 : 5;
		const float p = FbI(u, v, (m.seed % 2) ? 16 : 9, 6 + E, s + 71), c = WorleyFbm2(u, v, cells, cells, s + 83);
		r = Saturate(Remap(p, 0.0f, 1.0f, c * 0.6f, 1.0f));
		type = FbI(u, v, 8, 3, s + 97);
		break; }
	case K_SPARSE: {
		const int cells = (m.seed % 2) ? 11 : 5;
		const float c = WorleyFbm2(u + 0.03f * (FbI(u, v, 6, 3, s + 5) - 0.5f), v, cells, cells, s + 83);
		const float blob = Saturate(Remap(c, 0.40f, 0.95f, 0.0f, 1.0f));
		r = std::pow(blob, 1.3f) * (0.55f + 0.45f * FbI(u, v, 28, 4 + E, s + 71));
		type = 0.55f + 0.35f * FbI(u, v, 8, 3, s + 97);
		break; }
	case K_STREETS: {
		const int px = (m.seed % 2) ? 3 : 2, py = (m.seed % 2) ? 42 : 14;
		const float wv = v + 0.012f * (FbI(u, v, 5, 3, s + 3) - 0.5f);
		const float c = WorleyFbm2(u, wv, px, py, s + 83);
		r = Saturate(0.85f * Saturate(Remap(c, 0.25f, 1.0f, 0.0f, 1.0f)) + 0.2f * FbI(u, v, 20, 5 + E, s + 71) - 0.05f);
		type = 0.45f + 0.2f * FbI(u, v, 6, 3, s + 97);
		break; }
	case K_BANDS: {
		const float warp = 0.4f * (FbI(u, v, 3, 3, s + 7) - 0.5f);
		const float vb = 5.0f * v + 2.0f * u + warp;
		const float band = Smooth(0.2f, 0.85f, 0.5f + 0.5f * std::cos(6.2831853f * vb));
		r = band * (0.5f + 0.5f * FbI(u, v, 22, 5 + E, s + 71));
		type = 0.2f + 0.25f * FbI(u, v, 6, 3, s + 97);
		break; }
	case K_CLUSTERS: {
		const int cells = (m.seed % 2) ? 6 : 3;
		const float big = WorleyFbm2(u + 0.04f * (FbI(u, v, 4, 3, s + 5) - 0.5f), v, cells, cells, s + 83);
		const float mask = Smooth(0.35f, 0.85f, big);
		r = mask * (0.35f + 0.65f * FbI(u, v, 24, 6 + E, s + 71));
		type = 0.4f + 0.3f * FbI(u, v, 10, 3, s + 97);
		break; }
	case K_BROKEN: {
		const float p = FbI(u, v, (m.seed % 2) ? 5 : 8, 6 + E, s + 71);
		const float holes = FbI(u, v, (m.seed % 2) ? 5 : 12, 4, s + 13);
		r = Saturate(Remap(p, 0.25f, 0.8f, 0.3f, 1.0f)) * Smooth(0.2f, 0.45f, holes);
		type = 0.35f + 0.3f * FbI(u, v, 8, 3, s + 97);
		break; }
	case K_OVERCAST: {
		r = 0.72f + 0.28f * FbI(u, v, 10, 6 + E, s + 71);
		type = 0.08f + 0.22f * FbI(u, v, 6, 3, s + 97);
		break; }
	case K_OVERCAST_SOFT: {
		r = 0.82f + 0.18f * FbI(u, v, 6, 4 + E, s + 71);
		type = 0.05f + 0.1f * FbI(u, v, 4, 3, s + 97);
		break; }
	case K_TOWERS: {
		const float c = WorleyFbm2(u + 0.02f * (FbI(u, v, 5, 3, s + 5) - 0.5f), v, 6, 6, s + 83);
		r = std::pow(Saturate(Remap(c, 0.45f, 1.0f, 0.0f, 1.0f)), 0.8f);
		type = Saturate(0.78f + 0.22f * c + 0.1f * (FbI(u, v, 8, 3, s + 97) - 0.5f));
		break; }
	case K_MACKEREL: {
		const float w1 = 5.0f * (FbI(u, v, 4, 3, s + 5) - 0.5f), w2 = 3.0f * (FbI(u, v, 5, 3, s + 9) - 0.5f);
		const float ripple = (0.5f + 0.5f * std::cos(6.2831853f * (26.0f * u + w1))) * (0.5f + 0.5f * std::cos(6.2831853f * (11.0f * v + w2)));
		const float patch = Smooth(0.38f, 0.62f, FbI(u, v, 5, 4, s + 71));
		r = Saturate(std::pow(ripple, 0.7f) * patch * (0.7f + 0.3f * FbI(u, v, 40, 3 + E, s + 13)));
		type = 0.2f + 0.15f * FbI(u, v, 6, 3, s + 97);
		break; }
	case K_FRONTAL: {
		const float edge = 0.5f + 0.5f * std::cos(6.2831853f * (u + 0.1f) + 2.2f * (FbI(u, v, 3, 3, s + 7) - 0.5f));
		const float g = Smooth(0.2f, 0.8f, edge);
		r = g * (0.4f + 0.6f * WorleyFbm2(u, v, 14, 14, s + 83)) * (0.7f + 0.3f * FbI(u, v, 18, 5 + E, s + 71));
		type = 0.35f + 0.4f * g;
		break; }
	}
	const float density = 0.3f + 0.7f * FbI(u, v, 12, 4 + E, s + 109);
	out[0] = Saturate(r); out[1] = Saturate(type); out[2] = Saturate(m.kind == K_TOWERS ? 0.6f + 0.4f * density : density);
}

// ---- BC1 (DXT1) ----
static uint16_t Pack565(int r, int g, int b) { return (uint16_t)(((r * 31 + 127) / 255) << 11 | ((g * 63 + 127) / 255) << 5 | ((b * 31 + 127) / 255)); }
static void Unpack565(uint16_t c, int out[3]) {
	const int r = c >> 11, g = (c >> 5) & 63, b = c & 31;
	out[0] = (r << 3) | (r >> 2); out[1] = (g << 2) | (g >> 4); out[2] = (b << 3) | (b >> 2);
}
// rgba: w x h texels (alpha ignored). Returns the 8 byte blocks. The two endpoints are always c0 > c1 (or equal with all indices 0): four opaque colours.
static std::vector<uint8_t> EncodeBC1(const std::vector<uint8_t>& rgba, int w, int h, std::atomic<uint64_t>* err, std::atomic<uint64_t>* worst) {
	const int bw = std::max((w + 3) / 4, 1), bh = std::max((h + 3) / 4, 1);
	std::vector<uint8_t> out((size_t)bw * bh * 8);
	ParallelFor(bh, [&](int by) {
		uint64_t localErr[3] = { 0, 0, 0 }, localWorst = 0;
		for (int bx = 0; bx < bw; bx++) {
			int px[16][3];
			int lo[3] = { 255, 255, 255 }, hi[3] = { 0, 0, 0 };
			for (int i = 0; i < 16; i++) {
				const int x = std::min(bx * 4 + (i & 3), w - 1), y = std::min(by * 4 + (i >> 2), h - 1);
				for (int c = 0; c < 3; c++) { px[i][c] = rgba[((size_t)y * w + x) * 4 + c]; lo[c] = std::min(lo[c], px[i][c]); hi[c] = std::max(hi[c], px[i][c]); }
			}
			for (int c = 0; c < 3; c++) { const int inset = (hi[c] - lo[c]) / 16; lo[c] += inset; hi[c] -= inset; }
			uint16_t c0 = Pack565(hi[0], hi[1], hi[2]), c1 = Pack565(lo[0], lo[1], lo[2]);
			if (c0 < c1) std::swap(c0, c1);
			uint32_t bits = 0;
			if (c0 != c1) {
				int pal[4][3], e0[3], e1[3];
				Unpack565(c0, e0); Unpack565(c1, e1);
				for (int c = 0; c < 3; c++) { pal[0][c] = e0[c]; pal[1][c] = e1[c]; pal[2][c] = (2 * e0[c] + e1[c]) / 3; pal[3][c] = (e0[c] + 2 * e1[c]) / 3; }
				for (int i = 0; i < 16; i++) {
					int best = 0, bestD = 1 << 30;
					for (int k = 0; k < 4; k++) {
						int d = 0; for (int c = 0; c < 3; c++) d += (px[i][c] - pal[k][c]) * (px[i][c] - pal[k][c]);
						if (d < bestD) { bestD = d; best = k; }
					}
					bits |= (uint32_t)best << (2 * i);
					for (int c = 0; c < 3; c++) { const int d = std::abs(px[i][c] - pal[best][c]); localErr[c] += d; localWorst = std::max<uint64_t>(localWorst, d); }
				}
			}
			else {
				int e[3]; Unpack565(c0, e);
				for (int i = 0; i < 16; i++) for (int c = 0; c < 3; c++) { const int d = std::abs(px[i][c] - e[c]); localErr[c] += d; localWorst = std::max<uint64_t>(localWorst, d); }
			}
			uint8_t* b = &out[((size_t)by * bw + bx) * 8];
			b[0] = c0 & 255; b[1] = c0 >> 8; b[2] = c1 & 255; b[3] = c1 >> 8;
			std::memcpy(b + 4, &bits, 4);
		}
		if (err) { for (int c = 0; c < 3; c++) err[c] += localErr[c]; }
		if (worst) { uint64_t cur = worst->load(); while (localWorst > cur && !worst->compare_exchange_weak(cur, localWorst)) {} }
	});
	return out;
}

static bool WriteDds2D(const std::string& path, int width, int height, uint32_t fourCC, int bytesPerPixel, uint32_t topSize,
	const std::vector<std::vector<uint8_t>>& levels) {
	DdsHeader h = {};
	h.size = 124;
	h.flags = 0x1 | 0x2 | 0x4 | 0x1000 | 0x20000 | (fourCC ? 0x80000 : 0x8);
	h.width = width; h.height = height; h.pitch = fourCC ? topSize : width * bytesPerPixel;
	h.mips = (uint32_t)levels.size();
	h.format.size = 32;
	if (fourCC) { h.format.flags = 0x4; h.format.fourCC = fourCC; }
	else { h.format.flags = 0x20000; h.format.bits = 8; h.format.r = 0xFF; }
	h.caps = 0x1000 | 0x8 | 0x400000;
	FILE* f = std::fopen(path.c_str(), "wb");
	if (!f) return false;
	const uint32_t magic = 0x20534444;
	std::fwrite(&magic, 4, 1, f); std::fwrite(&h, sizeof(h), 1, f);
	for (const auto& level : levels) std::fwrite(level.data(), 1, level.size(), f);
	std::fclose(f);
	return true;
}

// 2D box mip chain, multithreaded.
static std::vector<std::vector<uint8_t>> MipChain2D(std::vector<uint8_t> top, int w, int h, int channels) {
	std::vector<std::vector<uint8_t>> levels;
	levels.push_back(std::move(top));
	while (w > 1 || h > 1) {
		const int nw = std::max(w / 2, 1), nh = std::max(h / 2, 1);
		std::vector<uint8_t> next((size_t)nw * nh * channels);
		const std::vector<uint8_t>& prev = levels.back();
		const int cw = w, ch = h;
		ParallelFor(nh, [&](int y) {
			for (int x = 0; x < nw; x++) for (int c = 0; c < channels; c++) {
				int sum = 0, count = 0;
				for (int dy = 0; dy < (ch > 1 ? 2 : 1); dy++) for (int dx = 0; dx < (cw > 1 ? 2 : 1); dx++) { sum += prev[((size_t)(y * 2 + dy) * cw + (x * 2 + dx)) * channels + c]; count++; }
				next[((size_t)y * nw + x) * channels + c] = (uint8_t)((sum + count / 2) / count);
			}
		});
		levels.push_back(std::move(next));
		w = nw; h = nh;
	}
	return levels;
}

// bc1 false: A8R8G8B8 (smooth cloud edges: BC1's 4 x 4 blocks showed as stair-steps on them); true: BC1 (the 4K maps, and the MapsBC1 copies for the A/B).
static bool WriteLookMap(const std::string& file, std::vector<uint8_t> texels, int size, bool report, bool bc1, bool writeCov);
static bool MakeLookMap(const std::string& file, const MapRecipe& m, int size, bool report, bool bc1, bool writeCov) {
	const int extra = size >= 4096 ? 2 : 0;
	std::vector<uint8_t> texels((size_t)size * size * 4);
	ParallelFor(size, [&](int y) {
		for (int x = 0; x < size; x++) {
			float o[3];
			EvalMap(m, (x + 0.5f) / size, (y + 0.5f) / size, extra, o);
			uint8_t* t = &texels[((size_t)y * size + x) * 4];
			t[0] = Byte(o[0]); t[1] = Byte(o[1]); t[2] = Byte(o[2]); t[3] = 255;	// RGBA order: the BC1 encoder reads r g b
		}
	});
	return WriteLookMap(file, std::move(texels), size, report, bc1, writeCov);
}
// texels: size x size RGBA (r coverage, g type, b density).
static bool WriteLookMap(const std::string& file, std::vector<uint8_t> texels, int size, bool report, bool bc1, bool writeCov) {
	// CPU coverage copy for Lightning / VolumetricClouds::CoverAt: <map>.cov, 64 x 64 bytes of R (coverage), row 0 = v 0.
	// Written for the shipped maps only (the game reads Maps\<name>.cov for both qualities; same pattern at both sizes).
	if (writeCov) {
		const int cell = size / 64;
		std::vector<uint8_t> cover(64 * 64);
		for (int cy = 0; cy < 64; cy++) for (int cx = 0; cx < 64; cx++) {
			uint64_t sum = 0;
			for (int dy = 0; dy < cell; dy++) for (int dx = 0; dx < cell; dx++) sum += texels[((size_t)(cy * cell + dy) * size + (cx * cell + dx)) * 4];
			cover[(size_t)cy * 64 + cx] = (uint8_t)(sum / ((uint64_t)cell * cell));
		}
		std::string cov = file; const size_t dot = cov.rfind('.'); if (dot != std::string::npos) cov.resize(dot); cov += ".cov";
		FILE* o = std::fopen(cov.c_str(), "wb");
		if (!o) return false;
		std::fwrite(cover.data(), 1, cover.size(), o); std::fclose(o);
	}
	auto levels = MipChain2D(texels, size, size, 4);
	if (!bc1) {
		for (auto& level : levels) for (size_t i = 0; i + 3 < level.size(); i += 4) std::swap(level[i], level[i + 2]);	// RGBA -> BGRA (A8R8G8B8)
		return WriteDds(file, size, size, 1, 4, levels);
	}
	std::vector<std::vector<uint8_t>> blocks;
	std::atomic<uint64_t> err[3]; std::atomic<uint64_t> worst(0);
	for (int c = 0; c < 3; c++) err[c] = 0;
	int w = size, h = size;
	for (size_t i = 0; i < levels.size(); i++) {
		blocks.push_back(EncodeBC1(levels[i], w, h, i == 0 ? err : nullptr, i == 0 ? &worst : nullptr));
		w = std::max(w / 2, 1); h = std::max(h / 2, 1);
	}
	if (report) {
		const double n = (double)size * size;
		std::printf("  BC1 error vs source (level 0): mean abs r %.2f g %.2f b %.2f of 255, worst %llu\n", err[0] / n, err[1] / n, err[2] / n, (unsigned long long)worst.load());
	}
	return WriteDds2D(file, size, size, 0x31545844u /* DXT1 */, 0, (uint32_t)blocks[0].size(), blocks);
}

// ---- maps from satellite scenes (tools\CloudSat\sat_to_map.py) ----
// A binary 8 bit PGM (P5, maxval 255) of exactly size x size.
static bool ReadPgm(const std::string& path, int size, std::vector<uint8_t>& out) {
	FILE* f = std::fopen(path.c_str(), "rb");
	if (!f) return false;
	int w = 0, h = 0, top = 0;
	bool ok = std::fscanf(f, "P5 %d %d %d", &w, &h, &top) == 3 && w == size && h == size && top == 255 && std::fgetc(f) != EOF;
	if (ok) { out.resize((size_t)size * size); ok = std::fread(out.data(), 1, out.size(), f) == out.size(); }
	std::fclose(f);
	return ok;
}
// cloud_noise --frommap <out root> <name> <pgm folder>: <name>_1024_r|g|b.pgm -> Maps\<name>.dds + .cov, <name>_4096_* -> Maps4K\<name>.dds,
// in the formats of --library (Maps\ A8R8G8B8, Maps4K\ BC1).
static int MakeFromMap(const std::string& root, const std::string& name, const std::string& folder) {
	for (int pass = 0; pass < 2; pass++) {
		const int size = pass == 0 ? 1024 : 4096;
		std::vector<uint8_t> channel[3];
		for (int c = 0; c < 3; c++) {
			const std::string in = folder + "\\" + name + "_" + std::to_string(size) + "_" + "rgb"[c] + ".pgm";
			if (!ReadPgm(in, size, channel[c])) { std::printf("cannot read %s\n", in.c_str()); return 1; }
		}
		std::vector<uint8_t> texels((size_t)size * size * 4);
		for (size_t i = 0; i < (size_t)size * size; i++) {
			for (int c = 0; c < 3; c++) texels[i * 4 + c] = channel[c][i];
			texels[i * 4 + 3] = 255;
		}
		const std::string maps = root + (pass == 0 ? "\\Maps" : "\\Maps4K");
		const std::string cmd = "mkdir \"" + maps + "\" 2>nul"; std::system(cmd.c_str());
		std::printf("map %s %d^2\n", name.c_str(), size);
		if (!WriteLookMap(maps + "\\" + name + ".dds", std::move(texels), size, true, pass == 1, pass == 0)) { std::puts("write failed"); return 1; }
	}
	return 0;
}

// ---- shape sets ----
struct ShapeRecipe { const char* name; int kind; uint32_t seed; };
static const ShapeRecipe ShapeTable[] = { { "billow", 0, 0 }, { "soft", 1, 200 }, { "crisp", 2, 300 } };

static float EvalShape(int kind, uint32_t seed, float u, float v, float w) {
	if (kind == 0) {	// the default recipe (seed 0 = the default CloudShape.dds)
		const float perlin = PerlinFbm(u, v, w, 4, 3, 11 + seed);
		const float worley = WorleyFbm(u, v, w, 4, 23 + seed);
		const float pw = Saturate(Remap(perlin, 0.0f, 1.0f, worley, 1.0f));
		const float erosion = WorleyFbm(u, v, w, 4, 37 + seed);
		return Saturate(Remap(pw, erosion - 1.0f, 1.0f, 0.0f, 1.0f));
	}
	if (kind == 1) {	// soft: mostly Perlin (smooth, stratiform), a little Worley, weak erosion
		const float perlin = PerlinFbm(u, v, w, 3, 4, 11 + seed);
		const float worley = WorleyFbm(u, v, w, 3, 23 + seed);
		const float pw = Saturate(Remap(perlin, 0.0f, 1.0f, worley * 0.4f, 1.0f));
		const float erosion = WorleyFbm(u, v, w, 5, 37 + seed) * 0.55f;
		return Saturate(Remap(pw, erosion - 0.55f, 1.0f, 0.0f, 1.0f));
	}
	// crisp: Worley dominated, hard contrast, stronger erosion: towering, sharp-edged heaps
	const float perlin = PerlinFbm(u, v, w, 5, 2, 11 + seed);
	const float worley = WorleyFbm(u, v, w, 5, 23 + seed);
	const float pw = Saturate(Remap(perlin, 0.0f, 1.0f, worley, 1.0f));
	const float erosion = WorleyFbm(u, v, w, 7, 37 + seed);
	return std::pow(Saturate(Remap(pw, erosion * 0.9f - 0.45f, 1.0f, 0.0f, 1.0f)), 1.8f);
}
static float EvalDetail(int kind, uint32_t seed, float u, float v, float w) {
	if (kind == 0) return WorleyFbm(u, v, w, 2, 53 + seed);
	if (kind == 1) return 0.5f * WorleyFbm(u, v, w, 2, 53 + seed) + 0.5f * PerlinFbm(u, v, w, 4, 3, 61 + seed);
	return Saturate(WorleyFbm(u, v, w, 3, 53 + seed) * 1.2f - 0.1f);
}
static bool MakeShapeSet(const std::string& folder, const ShapeRecipe& r, int n, int detailN) {
	std::vector<uint8_t> voxels((size_t)n * n * n);
	ParallelFor(n, [&](int z) {
		for (int y = 0; y < n; y++) for (int x = 0; x < n; x++)
			voxels[((size_t)z * n + y) * n + x] = Byte(EvalShape(r.kind, r.seed, (x + 0.5f) / n, (y + 0.5f) / n, (z + 0.5f) / n));
	});
	if (r.kind != 0) {	// bring each set to the default set's median (so a look keeps its coverage) with its own spread: the shader's thresholds are tuned to the default
		std::vector<uint8_t> sorted = voxels; std::sort(sorted.begin(), sorted.end());
		const float p10 = sorted[sorted.size() / 10], p50 = sorted[sorted.size() / 2], p90 = sorted[sorted.size() * 9 / 10];
		const float want = r.kind == 1 ? 0.075f * 255.0f : 0.13f * 255.0f, gain = want / std::max((p90 - p10) * 0.5f, 1.0f);
		for (uint8_t& b : voxels) b = (uint8_t)std::lround(std::min(std::max(0.83f * 255.0f + (b - p50) * gain, 0.0f), 255.0f));
	}
	double sum = 0.0; for (uint8_t b : voxels) sum += b;
	{ std::vector<uint8_t> sorted = voxels; std::sort(sorted.begin(), sorted.end()); std::printf("  shape %s %d^3 mean %.3f, p10 %.2f p50 %.2f p90 %.2f\n", r.name, n, sum / voxels.size() / 255.0, sorted[sorted.size() / 10] / 255.0, sorted[sorted.size() / 2] / 255.0, sorted[sorted.size() * 9 / 10] / 255.0); }
	if (!WriteDds(folder + "\\CloudShape.dds", n, n, n, 1, MipChain(voxels, n, n, n, 1))) return false;
	std::vector<uint8_t> detail((size_t)detailN * detailN * detailN);
	ParallelFor(detailN, [&](int z) {
		for (int y = 0; y < detailN; y++) for (int x = 0; x < detailN; x++)
			detail[((size_t)z * detailN + y) * detailN + x] = Byte(EvalDetail(r.kind, r.seed, (x + 0.5f) / detailN, (y + 0.5f) / detailN, (z + 0.5f) / detailN));
	});
	return WriteDds(folder + "\\CloudDetail.dds", detailN, detailN, detailN, 1, MipChain(detail, detailN, detailN, detailN, 1));
}

// ---- cirrus: thin high-altitude layer, one L8 texture each (density), tiling ----
// Fibres, not stripes: sparse bright seeds are smeared along a flow field (line integral convolution), so every strand follows a curved
// streamline of a low-frequency angle field (direction changes from place to place, strands bend), the angle field curls hard where the
// strand patches thin out (the hooked ends of mares' tails), and a patch mask breaks the layer up into gaps. Few strands, one or two
// texels wide (the shader's 0.42 opacity and the horizon fade do the rest). All of it tiles.
struct CirrusRecipe { const char* name; int kind; uint32_t seed; };
static const CirrusRecipe CirrusTable[] = { { "wisps", 0, 400 }, { "streaks", 1, 500 }, { "mackerel", 2, 600 } };

static float BilinearWrap(const std::vector<float>& g, int gn, float u, float v) {
	const float x = u * gn - 0.5f, y = v * gn - 0.5f;
	const int x0 = (int)std::floor(x), y0 = (int)std::floor(y);
	const float fx = x - x0, fy = y - y0;
	auto at = [&](int ix, int iy) { return g[(size_t)Wrap(iy, gn) * gn + Wrap(ix, gn)]; };
	return (at(x0, y0) * (1 - fx) + at(x0 + 1, y0) * fx) * (1 - fy) + (at(x0, y0 + 1) * (1 - fx) + at(x0 + 1, y0 + 1) * fx) * fy;
}

static std::vector<float> CirrusImage(int kind, uint32_t s, int n) {
	const int gn = 128;
	std::vector<float> theta((size_t)gn * gn), mask((size_t)gn * gn);
	// kind 0 wisps (mares' tails: short, curved, hooked, denser), 1 streaks (long, gentle, fibrous, sparse), 2 mackerel (handled below)
	const float swing = kind == 0 ? 1.7f : 0.9f, curl = kind == 0 ? 1.3f : 0.35f, hook = kind == 0 ? 2.2f : 0.9f;
	for (int y = 0; y < gn; y++) for (int x = 0; x < gn; x++) {
		const float u = (x + 0.5f) / gn, v = (y + 0.5f) / gn;
		const float patch = Smooth(0.40f, 0.62f, FbI(u, v, 3, 4, s + 3)) * (0.6f + 0.4f * FbI(u, v, 7, 3, s + 5));
		const float edge = 1.0f - Smooth(0.15f, 0.7f, patch);	// 1 outside / at the patch rim, 0 deep inside
		const float sign = FbI(u, v, 5, 3, s + 9) > 0.5f ? 1.0f : -1.0f;
		theta[(size_t)y * gn + x] = 0.4f + (FbI(u, v, 3, 3, s + 1) - 0.5f) * 2.0f * swing + (FbI(u, v, 7, 3, s + 2) - 0.5f) * 2.0f * curl + sign * hook * edge * edge;
		mask[(size_t)y * gn + x] = patch;
	}
	// Strands: seeds at fixed positions of the tile (so the same strands at every texture size), each walked both ways along the flow field and
	// splatted (max) as a thin tapered line. The patch mask decides where seeds are kept.
	const int seedCount = kind == 0 ? 3000 : 800;
	const int L = kind == 0 ? 40 : 90;
	const float stepUv = (kind == 0 ? 1.3f : 1.5f) / 1024.0f;
	std::vector<float> out((size_t)n * n, 0.0f);
	auto splat = [&](float u, float v, float value) {
		const float x = u * n - 0.5f, y = v * n - 0.5f;
		const int x0 = (int)std::floor(x), y0 = (int)std::floor(y);
		const float fx = x - x0, fy = y - y0;
		const float wts[4] = { (1 - fx) * (1 - fy), fx * (1 - fy), (1 - fx) * fy, fx * fy };
		for (int k = 0; k < 4; k++) {
			float& px = out[(size_t)Wrap(y0 + (k >> 1), n) * n + Wrap(x0 + (k & 1), n)];
			px = std::max(px, value * std::min(1.0f, wts[k] * 1.6f));
		}
	};
	for (int i = 0; i < seedCount; i++) {
		const float u0 = Unit(Hash(i, 1, 77, s + 17)), v0 = Unit(Hash(i, 2, 77, s + 17));
		const float m = BilinearWrap(mask, gn, u0, v0);
		if (Unit(Hash(i, 3, 77, s + 17)) > 0.05f + 1.6f * m * m * m) continue;
		const float bright = 0.4f + 0.6f * Unit(Hash(i, 4, 77, s + 17));
		const int length = (int)(L * (0.4f + 0.9f * Unit(Hash(i, 5, 77, s + 17))));
		for (int dirn = -1; dirn <= 1; dirn += 2) {
			float u = u0, v = v0;
			for (int k = 0; k <= length; k++) {
				const float taper = 1.0f - (float)k / (length + 1);
				splat(u, v, bright * taper * Smooth(0.0f, 0.3f, m + 0.2f));
				const float t = BilinearWrap(theta, gn, u, v);
				u += dirn * std::cos(t) * stepUv; v += dirn * std::sin(t) * stepUv;
				u -= std::floor(u); v -= std::floor(v);
			}
		}
	}
	if (kind == 2) {	// mackerel: irregular cloudlets (random cells, stretched and warped), not rows: no cosine grid
		ParallelFor(n, [&](int y) {
			for (int x = 0; x < n; x++) {
				const float u0 = (x + 0.5f) / n, v0 = (y + 0.5f) / n;
				const float m = BilinearWrap(mask, gn, u0, v0);
				const float wu = u0 + 0.05f * (FbI(u0, v0, 4, 3, s + 5) - 0.5f), wv = v0 + 0.05f * (FbI(u0, v0, 5, 3, s + 9) - 0.5f);
				const float cells = WorleyCells2(wu, wv, 38, 15, s + 41) * 0.7f + WorleyCells2(wu, wv, 76, 30, s + 43) * 0.3f;
				out[(size_t)y * n + x] = Saturate(Smooth(0.5f, 0.82f, cells) * m * (0.6f + 0.4f * FbI(u0, v0, 18, 3, s + 13)));
			}
		});
	}
	else {	// one 3 x 3 blur: strands a few texels wide and softer (the first version read as hair-thin contrails)
		std::vector<float> soft(out.size());
		ParallelFor(n, [&](int y) {
			for (int x = 0; x < n; x++) {
				float sum = 0.0f;
				for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) sum += out[(size_t)Wrap(y + dy, n) * n + Wrap(x + dx, n)] * ((dx == 0 ? 2.0f : 1.0f) * (dy == 0 ? 2.0f : 1.0f));
				soft[(size_t)y * n + x] = std::min(1.0f, sum / 16.0f * 2.2f);
			}
		});
		out.swap(soft);
	}
	if (kind != 2) ParallelFor(n, [&](int y) {
		for (int x = 0; x < n; x++) {	// a faint haze in the patches so the gaps between strands are not dead black
			const float u0 = (x + 0.5f) / n, v0 = (y + 0.5f) / n;
			out[(size_t)y * n + x] = Saturate(out[(size_t)y * n + x] + 0.05f * BilinearWrap(mask, gn, u0, v0) * FbI(u0, v0, 9, 3, s + 23));
		}
	});
	return out;
}
static bool MakeCirrus(const std::string& file, const CirrusRecipe& c, int n) {
	const std::vector<float> img = CirrusImage(c.kind, c.seed, n);
	std::vector<uint8_t> texels((size_t)n * n);
	for (size_t i = 0; i < texels.size(); i++) texels[i] = Byte(img[i]);
	return WriteDds2D(file, n, n, 0, 1, 0, MipChain2D(texels, n, n, 1));
}

// ---- PNG contact sheet (stored deflate, no dependency) for looking at the library ----
static uint32_t Crc32(const uint8_t* d, size_t n, uint32_t crc = 0) {
	static uint32_t table[256]; static bool init = false;
	if (!init) { for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; table[i] = c; } init = true; }
	crc = ~crc; for (size_t i = 0; i < n; i++) crc = table[(crc ^ d[i]) & 255] ^ (crc >> 8); return ~crc;
}
static void PngChunk(FILE* f, const char* type, const std::vector<uint8_t>& data) {
	auto be = [&](uint32_t v) { uint8_t b[4] = { (uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v }; std::fwrite(b, 1, 4, f); };
	be((uint32_t)data.size());
	std::vector<uint8_t> buf(type, type + 4); buf.insert(buf.end(), data.begin(), data.end());
	std::fwrite(buf.data(), 1, buf.size(), f);
	be(Crc32(buf.data(), buf.size()));
}
static bool WritePng(const std::string& path, const std::vector<uint8_t>& rgb, int w, int h) {
	std::vector<uint8_t> raw; raw.reserve((size_t)(w * 3 + 1) * h);
	for (int y = 0; y < h; y++) { raw.push_back(0); raw.insert(raw.end(), rgb.begin() + (size_t)y * w * 3, rgb.begin() + (size_t)(y + 1) * w * 3); }
	std::vector<uint8_t> z = { 0x78, 0x01 };
	for (size_t pos = 0; pos < raw.size();) {
		const size_t n = std::min<size_t>(65535, raw.size() - pos);
		z.push_back(pos + n >= raw.size() ? 1 : 0); z.push_back(n & 255); z.push_back(n >> 8); z.push_back(~n & 255); z.push_back((~n >> 8) & 255);
		z.insert(z.end(), raw.begin() + pos, raw.begin() + pos + n); pos += n;
	}
	uint32_t a = 1, b = 0; for (uint8_t v : raw) { a = (a + v) % 65521; b = (b + a) % 65521; }
	const uint32_t ad = (b << 16) | a; for (int i = 3; i >= 0; i--) z.push_back((ad >> (8 * i)) & 255);
	FILE* f = std::fopen(path.c_str(), "wb"); if (!f) return false;
	const uint8_t sig[8] = { 0x89, 'P', 'N', 'G', 13, 10, 26, 10 }; std::fwrite(sig, 1, 8, f);
	std::vector<uint8_t> ihdr = { (uint8_t)(w >> 24), (uint8_t)(w >> 16), (uint8_t)(w >> 8), (uint8_t)w, (uint8_t)(h >> 24), (uint8_t)(h >> 16), (uint8_t)(h >> 8), (uint8_t)h, 8, 2, 0, 0, 0 };
	PngChunk(f, "IHDR", ihdr); PngChunk(f, "IDAT", z); PngChunk(f, "IEND", {});
	std::fclose(f); return true;
}
// 4 x 4 sheet of the 16 maps (r = coverage shown as grey, with the type in the green tint), 256^2 each, plus one row of cirrus and one of shape slices.
static bool MakeSheet(const std::string& file) {
	const int cell = 256, cols = 4, tableN = (int)(sizeof(MapTable) / sizeof(MapTable[0]));
	const int rows = (tableN + cols - 1) / cols + 2;
	const int W = cols * cell, H = rows * cell;
	std::vector<uint8_t> img((size_t)W * H * 3, 0);
	std::vector<float> cirrusImages[3];
	for (int k = 0; k < 3; k++) cirrusImages[k] = CirrusImage(CirrusTable[k].kind, CirrusTable[k].seed, cell);
	ParallelFor(rows * cols, [&](int idx) {
		const int cx = idx % cols, cy = idx / cols;
		for (int y = 0; y < cell; y++) for (int x = 0; x < cell; x++) {
			float c[3] = { 0, 0, 0 };
			const float u = (x + 0.5f) / cell, v = (y + 0.5f) / cell;
			if (cy < rows - 2) { const int i = cy * cols + cx; if (i < tableN) { float o[3]; EvalMap(MapTable[i], u, v, 0, o); c[0] = o[0]; c[1] = o[0] * 0.8f + 0.2f * o[1]; c[2] = o[0]; } }
			else if (cy == rows - 2) { if (cx < 3) { const float d = cirrusImages[cx][(size_t)y * cell + x]; c[0] = c[1] = c[2] = d; } else { const float d = EvalShape(2, 300, u, v, 0.5f); c[0] = c[1] = c[2] = d; } }
			else { if (cx < 3) { const float d = EvalShape(ShapeTable[cx].kind, ShapeTable[cx].seed, u, v, 0.5f); c[0] = c[1] = c[2] = d; } }
			uint8_t* p = &img[((size_t)(cy * cell + y) * W + cx * cell + x) * 3];
			for (int k = 0; k < 3; k++) p[k] = Byte(c[k]);
		}
	});
	return WritePng(file, img, W, H);
}

// cloud_noise --library <out root> [0 = 2K only | 1 = 4K only | 2 = both (default)] [<bc1 root>]: writes Maps\ (2K, uncompressed), Shapes\<set>\, Cirrus\ and Maps4K\ (4K, BC1),
// Shapes4K\<set>\. With a bc1 root also writes <bc1 root>\MapsBC1\ (the old 2K BC1 maps) and \MapsRaw2K\ (2K uncompressed, 22 MB each), for the LookMapFormat A/B (not shipped).
static int MakeLibrary(const std::string& root, int which, const std::string& bc1Root) {
	auto dir = [](const std::string& p) { std::string cmd = "mkdir \"" + p + "\" 2>nul"; std::system(cmd.c_str()); };
	dir(root);
	const bool q2k = which != 1, q4k = which != 0;
	for (int pass = 0; pass < 2; pass++) {
		if ((pass == 0 && !q2k) || (pass == 1 && !q4k)) continue;
		const int mapSize = pass == 0 ? 1024 : 4096, shapeN = pass == 0 ? 128 : 256, detailN = pass == 0 ? 32 : 64;
		const std::string maps = root + (pass == 0 ? "\\Maps" : "\\Maps4K"), shapes = root + (pass == 0 ? "\\Shapes" : "\\Shapes4K");
		dir(maps); dir(shapes);
		std::printf("== %s ==\n", pass == 0 ? "1K uncompressed maps, 128^3 shapes" : "4K BC1 maps, 256^3 shapes");
		for (const MapRecipe& m : MapTable) {
			std::printf("map %s %d^2\n", m.name, mapSize);
			if (!MakeLookMap(maps + "\\" + m.name + ".dds", m, mapSize, true, pass == 1, true)) { std::puts("write failed"); return 1; }
		}
		if (pass == 0 && !bc1Root.empty()) {
			dir(bc1Root); dir(bc1Root + "\\MapsBC1"); dir(bc1Root + "\\MapsRaw2K");
			for (const MapRecipe& m : MapTable) {
				std::printf("map %s 2K BC1 and 2K uncompressed copies\n", m.name);
				if (!MakeLookMap(bc1Root + "\\MapsBC1\\" + m.name + ".dds", m, 2048, true, true, false)) { std::puts("write failed"); return 1; }
				if (!MakeLookMap(bc1Root + "\\MapsRaw2K\\" + m.name + ".dds", m, 2048, false, false, false)) { std::puts("write failed"); return 1; }
			}
		}
		for (const ShapeRecipe& r : ShapeTable) {
			dir(shapes + "\\" + r.name);
			if (!MakeShapeSet(shapes + "\\" + r.name, r, shapeN, detailN)) { std::puts("write failed"); return 1; }
		}
	}
	if (q2k) {
		dir(root + "\\Cirrus");
		for (const CirrusRecipe& c : CirrusTable) {
			std::printf("cirrus %s\n", c.name);
			if (!MakeCirrus(root + "\\Cirrus\\" + c.name + ".dds", c, 1024)) { std::puts("write failed"); return 1; }
		}
	}
	std::puts("done");
	return 0;
}

// ---- coverage copy for the CPU (lightning picks strike points under cloud) ----
// cloud_noise --cover <map.dds> [out.cov]: the weather map's coverage channel (R of the 512 x 512 top level) averaged down to 64 x 64 bytes,
// row 0 first (v = 0). The game cannot read the GPU copy of the map; Lightning / VolumetricClouds::CoverAt read this file instead.
static bool MakeCover(const std::string& mapFile, const std::string& outFile) {
	FILE* f = std::fopen(mapFile.c_str(), "rb");
	if (!f) return false;
	std::vector<uint8_t> bytes(128 + 512 * 512 * 4);
	const size_t got = std::fread(bytes.data(), 1, bytes.size(), f);
	std::fclose(f);
	if (got < bytes.size() || std::memcmp(bytes.data(), "DDS ", 4) != 0) return false;
	std::vector<uint8_t> cover(64 * 64);
	for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
		int sum = 0;
		for (int dy = 0; dy < 8; dy++) for (int dx = 0; dx < 8; dx++) sum += bytes[128 + ((size_t)(y * 8 + dy) * 512 + (size_t)(x * 8 + dx)) * 4 + 2];	// BGRA: R is byte 2
		cover[(size_t)y * 64 + x] = (uint8_t)(sum / 64);
	}
	FILE* o = std::fopen(outFile.c_str(), "wb");
	if (!o) return false;
	std::fwrite(cover.data(), 1, cover.size(), o);
	std::fclose(o);
	return true;
}

int main(int argc, char** argv) {
	if (argc >= 3 && !std::strcmp(argv[1], "--cover")) {
		std::string out = argc > 3 ? argv[3] : std::string(argv[2]);
		if (argc <= 3) { const size_t dot = out.rfind('.'); if (dot != std::string::npos) out.resize(dot); out += ".cov"; }
		const bool ok = MakeCover(argv[2], out);
		std::puts(ok ? "done" : "failed (not a 512 x 512 A8R8G8B8 map?)"); return ok ? 0 : 1;
	}
	// cloud_noise --map <out.dds> <seed> [cells=3] [cellWeight=0.6]   one weather map (seed 0, 3, 0.6 = the default CloudWeather.dds)
	// cloud_noise --shapes <out folder> <seed>                         CloudShape.dds + CloudDetail.dds of another seed (0 = the default pair)
	// cloud_noise --library <out root> [0|1|2]    the whole look library: 16 weather maps, 3 shape sets, 3 cirrus textures (0 = 2K, 1 = 4K, 2 = both)
	// cloud_noise --sheet <out.png>               contact sheet of the library's patterns, for looking at them
	// cloud_noise --frommap <out root> <name> <pgm folder>   a map from tools\CloudSat\sat_to_map.py's channels
	if (argc == 5 && !std::strcmp(argv[1], "--frommap")) return MakeFromMap(argv[2], argv[3], argv[4]);
	if (argc >= 3 && !std::strcmp(argv[1], "--library")) return MakeLibrary(argv[2], argc > 3 ? std::atoi(argv[3]) : 2, argc > 4 ? argv[4] : "");
	if (argc >= 3 && !std::strcmp(argv[1], "--sheet")) { const bool ok = MakeSheet(argv[2]); std::puts(ok ? "done" : "write failed"); return ok ? 0 : 1; }
	if (argc >= 4 && !std::strcmp(argv[1], "--map")) {
		const bool ok = MakeMap(argv[2], (uint32_t)std::atoi(argv[3]), argc > 4 ? std::atoi(argv[4]) : 3, argc > 5 ? (float)std::atof(argv[5]) : 0.6f);
		std::puts(ok ? "done" : "write failed"); return ok ? 0 : 1;
	}
	if (argc >= 4 && !std::strcmp(argv[1], "--shapes")) {
		const std::string folder = argv[2]; const uint32_t seed = (uint32_t)std::atoi(argv[3]);
		const bool ok = MakeShape(folder + "\\CloudShape.dds", seed) && MakeDetail(folder + "\\CloudDetail.dds", seed);
		std::puts(ok ? "done" : "write failed"); return ok ? 0 : 1;
	}
	if (argc != 2) { std::puts("usage: cloud_noise <output folder>   |   --library <out root> [0|1|2]   |   --sheet <out.png>   |   --map <out.dds> <seed> [cells] [cellWeight]   |   --shapes <folder> <seed>   |   --frommap <out root> <name> <pgm folder>"); return 2; }
	const std::string out = argv[1];

	// Shape: Perlin-Worley, then eroded by a lower-frequency Worley fbm.
	{
		const int n = 128;
		std::vector<uint8_t> voxels((size_t)n * n * n);
		double sum = 0.0;
		for (int z = 0; z < n; z++) {
			for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) {
				const float u = (x + 0.5f) / n, v = (y + 0.5f) / n, w = (z + 0.5f) / n;
				const float perlin = PerlinFbm(u, v, w, 4, 3, 11);
				const float worley = WorleyFbm(u, v, w, 4, 23);
				const float perlinWorley = Saturate(Remap(perlin, 0.0f, 1.0f, worley, 1.0f));
				const float erosion = WorleyFbm(u, v, w, 4, 37);
				const float shape = Saturate(Remap(perlinWorley, erosion - 1.0f, 1.0f, 0.0f, 1.0f));
				voxels[((size_t)z * n + y) * n + x] = Byte(shape);
				sum += shape;
			}
			if (z % 16 == 15) std::printf("shape %d/%d\n", z + 1, n);
		}
		std::printf("shape mean %.3f\n", sum / ((double)n * n * n));
		if (!WriteDds(out + "\\CloudShape.dds", n, n, n, 1, MipChain(voxels, n, n, n, 1))) { std::puts("write failed"); return 1; }
	}
	// Detail: Worley fbm.
	{
		const int n = 32;
		std::vector<uint8_t> voxels((size_t)n * n * n);
		for (int z = 0; z < n; z++) for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) {
			const float u = (x + 0.5f) / n, v = (y + 0.5f) / n, w = (z + 0.5f) / n;
			voxels[((size_t)z * n + y) * n + x] = Byte(WorleyFbm(u, v, w, 2, 53));
		}
		if (!WriteDds(out + "\\CloudDetail.dds", n, n, n, 1, MipChain(voxels, n, n, n, 1))) { std::puts("write failed"); return 1; }
	}
	// Weather map: coverage pattern, cloud type, density. BGRA byte order (A8R8G8B8).
	{
		const int n = 512;
		std::vector<uint8_t> texels((size_t)n * n * 4);
		for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) {
			const float u = (x + 0.5f) / n, v = (y + 0.5f) / n;
			const float perlin = PerlinFbm(u, v, 0.37f, 4, 6, 71);
			const float cells = WorleyFbm(u, v, 0.61f, 3, 83);
			const float coverage = Saturate(Remap(perlin, 0.0f, 1.0f, cells * 0.6f, 1.0f));
			const float type = PerlinFbm(u, v, 0.13f, 2, 3, 97);
			const float density = PerlinFbm(u, v, 0.83f, 8, 3, 109);
			uint8_t* t = &texels[((size_t)y * n + x) * 4];
			t[0] = Byte(density); t[1] = Byte(type); t[2] = Byte(coverage); t[3] = 255;
		}
		if (!WriteDds(out + "\\CloudWeather.dds", n, n, 1, 4, MipChain(texels, n, n, 1, 4))) { std::puts("write failed"); return 1; }
	}
	// General noise volume for the fog and the smoke.
	{
		const int n = 64;
		const size_t count = (size_t)n * n * n;
		std::vector<float> smooth(count), fbm(count), billows(count), second(count);
		for (int z = 0; z < n; z++) for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) {
			const float u = (float)x / n, v = (float)y / n, w = (float)z / n;
			const size_t i = ((size_t)z * n + y) * n + x;
			smooth[i] = Perlin(u, v, w, 8, 131);
			fbm[i] = PerlinFbm(u, v, w, 4, 4, 137);
			billows[i] = WorleyFbm(u, v, w, 4, 149);
			second[i] = Perlin(u, v, w, 8, 151);
		}
		Stretch(smooth); Stretch(fbm); Stretch(billows); Stretch(second);
		std::vector<uint8_t> texels(count * 4);
		for (size_t i = 0; i < count; i++) {
			texels[i * 4 + 0] = Byte(billows[i]);	// b
			texels[i * 4 + 1] = Byte(fbm[i]);		// g
			texels[i * 4 + 2] = Byte(smooth[i]);	// r
			texels[i * 4 + 3] = Byte(second[i]);	// a
		}
		if (!WriteDds(out + "\\NoiseVolume.dds", n, n, n, 4, MipChain(texels, n, n, n, 4))) { std::puts("write failed"); return 1; }
	}
	std::puts("done");
	return 0;
}
