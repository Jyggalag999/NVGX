// UNOFFICIAL: Lightning. Our own strikes (see Lightning.h and _PLAN/LIGHTNING_PLAN.md). Original code, no ported shader.
#include "Lightning.h"
#include "CloudCommon.h"
#include "../core/GpuProfiler.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <functional>
#include <map>

namespace {
	const float kUnitsPerMetre = 70.0f;
	const float kSoundSpeed = 343.0f;		// metres per second
	const DWORD kRibbonFVF = D3DFVF_XYZ | D3DFVF_TEX2 | D3DFVF_TEXCOORDSIZE2(0) | D3DFVF_TEXCOORDSIZE2(1);

	std::string Lower(std::string s) { for (char& c : s) c = (char)tolower((unsigned char)c); return s; }

	float Clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

	// The kinds the plan lists (2.2). Bolts.toml may change any value of these or add kinds.
	std::vector<LightningEffect::Kind> DefaultKinds() {
		using K = LightningEffect::Kind;
		std::vector<K> list;
		auto add = [&](const char* name, float w1, float w2, float w3, int shape) -> K& {
			K k; k.name = name; k.weight[0] = w1; k.weight[1] = w2; k.weight[2] = w3; k.shape = shape;
			list.push_back(k);
			return list.back();
		};
		{	// single: one clean channel, few branches
			K& k = add("single", 20, 22, 16, 0);
			k.levels = 6; k.jag = 0.18f; k.branchChance = 0.08f; k.branchDepth = 1; k.strokesMin = 1; k.strokesMax = 2;
		}
		{	// forked: the main channel splits near the ground into 2-3 strikes
			K& k = add("forked", 8, 12, 14, 1);
			k.levels = 6; k.jag = 0.20f; k.branchChance = 0.10f; k.branchDepth = 1; k.strokesMin = 1; k.strokesMax = 3; k.brightness = 1.1f;
		}
		{	// branched: many dim branches, a tree under the cloud
			K& k = add("branched", 5, 8, 12, 0);
			k.levels = 7; k.jag = 0.22f; k.branchChance = 0.34f; k.branchDepth = 3; k.branchLength = 0.45f; k.strokesMin = 1; k.strokesMax = 2; k.brightness = 0.95f;
		}
		{	// multi-stroke: 3-5 restrikes, strong flicker
			K& k = add("multistroke", 8, 12, 16, 0);
			k.levels = 6; k.jag = 0.16f; k.branchChance = 0.06f; k.strokesMin = 3; k.strokesMax = 5; k.gapMs = 85.0f; k.strokeMs = 45.0f; k.glowMs = 260.0f;
		}
		{	// bolt from the blue: leaves the cloud edge, long slanted path to clear ground (rare)
			K& k = add("blue", 3, 2, 1, 2);
			k.levels = 7; k.jag = 0.14f; k.branchChance = 0.05f; k.strokesMin = 1; k.strokesMax = 2; k.brightness = 1.2f; k.glowMs = 300.0f;
			k.distMin = 0.15f; k.distMax = 1.0f;
		}
		{	// positive: rare, very bright, long, from far towers, longer glow
			K& k = add("positive", 1, 1, 1, 3);
			k.levels = 7; k.jag = 0.12f; k.branchChance = 0.04f; k.strokesMin = 1; k.strokesMax = 1; k.brightness = 2.2f; k.widthM = 2.2f;
			k.strokeMs = 140.0f; k.glowMs = 650.0f; k.leaderMs = 60.0f; k.distMin = 0.25f; k.distMax = 1.0f; k.lightRadiusM = 160.0f;
		}
		{	// cloud to cloud: horizontal, under the cloud base, no ground hit
			K& k = add("cloudtocloud", 8, 12, 14, 4);
			k.levels = 7; k.jag = 0.22f; k.branchChance = 0.12f; k.branchDepth = 2; k.strokesMin = 1; k.strokesMax = 2; k.brightness = 0.9f;
			k.groundHit = false; k.leaderMs = 110.0f; k.lightRadiusM = 400.0f; k.skyShare = 1.3f; k.distMin = 0.1f; k.distMax = 1.0f;
		}
		{	// spider: slow crawling branches along the cloud base
			K& k = add("spider", 2, 4, 6, 5);
			k.levels = 6; k.jag = 0.25f; k.branchChance = 0.16f; k.branchDepth = 1; k.strokesMin = 1; k.strokesMax = 2; k.brightness = 0.8f;
			k.groundHit = false; k.leaderMs = 650.0f; k.strokeMs = 160.0f; k.glowMs = 700.0f; k.lightRadiusM = 500.0f; k.skyShare = 1.4f; k.widthM = 1.6f;
			k.distMin = 0.1f; k.distMax = 1.0f;
		}
		{	// sheet / in-cloud: no visible bolt, only the clouds and the sky light up (most frequent, cheapest)
			K& k = add("sheet", 30, 26, 24, 6);
			k.strokesMin = 1; k.strokesMax = 3; k.gapMs = 70.0f; k.strokeMs = 90.0f; k.glowMs = 320.0f; k.brightness = 0.75f; k.groundHit = false;
			k.lightRadiusM = 1500.0f; k.skyShare = 1.6f; k.distMin = 0.0f; k.distMax = 1.0f; k.leaderMs = 20.0f;
		}
		{	// heat lightning: far, no thunder, faint glow on the horizon
			K& k = add("heat", 15, 6, 2, 7);
			k.strokesMin = 1; k.strokesMax = 2; k.gapMs = 110.0f; k.strokeMs = 120.0f; k.glowMs = 450.0f; k.brightness = 0.5f; k.groundHit = false; k.thunder = false;
			k.lightRadiusM = 2500.0f; k.skyShare = 1.2f; k.distMin = 0.85f; k.distMax = 1.4f; k.leaderMs = 20.0f;
		}
		return list;
	}

	int ShapeFromName(const std::string& n, int fallback) {
		const std::string s = Lower(n);
		if (s == "vertical") return 0; if (s == "fork") return 1; if (s == "blue") return 2; if (s == "positive") return 3;
		if (s == "cloud" || s == "cloudtocloud") return 4; if (s == "spider") return 5; if (s == "sheet") return 6; if (s == "heat") return 7;
		return fallback;
	}

	struct Sound12 { UInt32 key = 0xFFFFFFFF; UInt8 b = 0; UInt8 pad[3] = {}; UInt32 unk = 0; };	// BSSoundHandle (12 bytes)
}

// ---- settings ----

void LightningEffect::UpdateSettings() {
	const char* main = "Shaders.Lightning.Main";
	Settings.Quality = std::clamp(TheSettingManager->GetSettingI(main, "Quality"), 0, 1);
	Settings.Rate = std::clamp(TheSettingManager->GetSettingF(main, "Rate"), 0.0f, 10.0f);
	Settings.Brightness = std::clamp(TheSettingManager->GetSettingF(main, "Brightness"), 0.0f, 10.0f);
	Settings.LightStrength = std::clamp(TheSettingManager->GetSettingF(main, "LightStrength"), 0.0f, 10.0f);
	Settings.MinDistance = std::clamp(TheSettingManager->GetSettingF(main, "MinDistance"), 1500.0f, 20000.0f);
	Settings.MaxDistance = std::clamp(TheSettingManager->GetSettingF(main, "MaxDistance"), Settings.MinDistance + 100.0f, 40000.0f);
	Settings.ThunderVolume = std::clamp(TheSettingManager->GetSettingF(main, "ThunderVolume"), 0.0f, 2.0f);
	Settings.YieldToWeatherMods = TheSettingManager->GetSettingI(main, "YieldToWeatherMods") != 0;
	Settings.StormOverride = std::clamp(TheSettingManager->GetSettingI(main, "StormOverride"), -1, 3);
	Settings.MaxBoltAngle = std::clamp(TheSettingManager->GetSettingF(main, "MaxBoltAngle"), 5.0f, 80.0f);
	Settings.ForceDistance = std::clamp(TheSettingManager->GetSettingF(main, "ForceDistance"), 50.0f, 40000.0f);
	Settings.ExposureFreeze = TheSettingManager->GetSettingI(main, "ExposureFreeze") != 0;
	Settings.HoldStroke = std::clamp(TheSettingManager->GetSettingF(main, "HoldStroke"), 0.0f, 10.0f);
	Settings.InCloud = TheSettingManager->GetSettingI(main, "InCloud") != 0;
	Settings.ForceStorm = std::clamp(TheSettingManager->GetSettingF(main, "ForceStorm"), 0.0f, 600.0f);
	Settings.NightFlashCap = std::clamp(TheSettingManager->GetSettingF(main, "NightFlashCap"), 0.0f, 1.0f);
	Settings.HaloPx = std::clamp(TheSettingManager->GetSettingF(main, "HaloPx"), 4.0f, 200.0f);
	Settings.Thickness = std::clamp(TheSettingManager->GetSettingF(main, "Thickness"), 0.25f, 2.0f);
	Settings.HaloGain = std::clamp(TheSettingManager->GetSettingF(main, "HaloGain"), 0.0f, 100.0f);
	{
		const char* colour = "Shaders.Lightning.Colour";
		Settings.ColourMode = std::clamp(TheSettingManager->GetSettingI(colour, "Mode"), 0, 2);
		Settings.Variation = std::clamp(TheSettingManager->GetSettingF(colour, "Variation"), 0.0f, 1.0f);
		Settings.CoreTint = std::clamp(TheSettingManager->GetSettingF(colour, "CoreTint"), 0.0f, 1.0f);
		for (int i = 0; i < 4; i++) {
			const std::string slot = "Colour" + std::to_string(i + 1), weight = "Weight" + std::to_string(i + 1);
			const char* channel = "RGB";
			for (int c = 0; c < 3; c++) (&Settings.Palette[i].x)[c] = std::clamp(TheSettingManager->GetSettingF(colour, (slot + channel[c]).c_str()), 0.0f, 255.0f);
			Settings.PaletteWeight[i] = std::clamp(TheSettingManager->GetSettingF(colour, weight.c_str()), 0.0f, 100.0f);
		}
	}
	auto text = [&](const char* key, std::string& out, const char* fallback) {
		char buffer[128] = {};
		TheSettingManager->GetSettingS(main, key, buffer);
		out = buffer;
		out.erase(std::remove(out.begin(), out.end(), '"'), out.end());
		if (out.empty()) out = fallback;
	};
	text("StormLook", Settings.StormLook, "overcast_low");
	text("StormKind", Settings.StormKind, "random");
	{	// ForceStrike (testing / the menu): a kind name or "random", consumed (and the setting cleared) by the next UpdateConstants
		// (b508a5a dropped this read when the settings block was rewritten, so no forced strike ever fired)
		char force[128] = {};
		TheSettingManager->GetSettingS(main, "ForceStrike", force);
		std::string f = force;
		f.erase(std::remove(f.begin(), f.end(), '"'), f.end());
		Settings.ForceStrike = f;
		if (!f.empty()) pendingForceKind = f;
	}
	{	// ForceStorm: the storm cloud look is shown (the clouds' ForceLook), and cleared again when it ends. Set only on a change: a set asks for a settings reload.
		const char* clouds = "Shaders.VolumetricClouds.Main";
		char current[160] = {};
		TheSettingManager->GetSettingS(clouds, "ForceLook", current);
		const std::string now = current[0] == '"' ? std::string() : std::string(current);
		if (Settings.ForceStorm > 0.0f) {
			if (now != Settings.StormLook) {
				std::vector<char> look(Settings.StormLook.begin(), Settings.StormLook.end());
				look.push_back(0);
				TheSettingManager->SetSettingS(clouds, "ForceLook", look.data());
			}
			stormLookForced = true;
		}
		else if (stormLookForced) {
			stormLookForced = false;
			if (now == Settings.StormLook) {
				char empty[1] = { 0 };
				TheSettingManager->SetSettingS(clouds, "ForceLook", empty);
			}
		}
	}
	if (!kindsTried) LoadKinds();
}

// ---- the kind library ----

void LightningEffect::LoadKinds() {
	if (kindsTried) return;
	kindsTried = true;
	kinds = DefaultKinds();
	const std::string file = "Data\\Lightning\\Bolts.toml";
	std::ifstream probe(file, std::ios::binary);
	if (!probe.good()) { Logger::Log("Lightning: no %s: the built-in kinds only (%u)", file.c_str(), (unsigned)kinds.size()); return; }
	probe.close();
	try {
		auto parsed = toml::parse<toml::discard_comments, std::map>((std::string_view)file);
		const auto& root = parsed.as_table();
		auto number = [](const auto& table, const char* key, float& out) {
			auto it = table.find(key);
			if (it == table.end()) return;
			if (it->second.is_floating()) out = (float)it->second.as_floating();
			else if (it->second.is_integer()) out = (float)it->second.as_integer();
		};
		auto whole = [&](const auto& table, const char* key, int& out) { float v = (float)out; number(table, key, v); out = (int)std::lround(v); };
		auto flag = [](const auto& table, const char* key, bool& out) {
			auto it = table.find(key);
			if (it != table.end() && it->second.is_boolean()) out = it->second.as_boolean();
			else if (it != table.end() && it->second.is_integer()) out = it->second.as_integer() != 0;
		};
		auto triple = [](const auto& table, const char* key, float* out, int n) {
			auto it = table.find(key);
			if (it == table.end() || !it->second.is_array() || (int)it->second.as_array().size() != n) return;
			for (int i = 0; i < n; i++) {
				const auto& c = it->second.as_array()[i];
				out[i] = c.is_floating() ? (float)c.as_floating() : c.is_integer() ? (float)c.as_integer() : out[i];
			}
		};
		auto table = root.find("Kind");
		unsigned changed = 0, added = 0;
		if (table != root.end() && table->second.is_table()) {
			for (const auto& entry : table->second.as_table()) {
				if (!entry.second.is_table()) continue;
				const auto& t = entry.second.as_table();
				Kind* k = nullptr;
				for (Kind& existing : kinds) if (Lower(existing.name) == Lower(entry.first)) k = &existing;
				if (!k) { kinds.push_back(Kind()); k = &kinds.back(); k->name = entry.first; k->shape = 0; added++; } else changed++;
				triple(t, "Weight", k->weight, 3);
				whole(t, "Levels", k->levels); k->levels = std::clamp(k->levels, 2, 8);
				number(t, "Jaggedness", k->jag); number(t, "BranchChance", k->branchChance); whole(t, "BranchDepth", k->branchDepth);
				k->branchDepth = std::clamp(k->branchDepth, 0, 3);
				number(t, "BranchAngle", k->branchAngle); number(t, "BranchLength", k->branchLength);
				float strokes[2] = { (float)k->strokesMin, (float)k->strokesMax };
				triple(t, "Strokes", strokes, 2);
				k->strokesMin = std::clamp((int)strokes[0], 1, 8); k->strokesMax = std::clamp((int)strokes[1], k->strokesMin, 8);
				number(t, "GapMs", k->gapMs); number(t, "LeaderMs", k->leaderMs); number(t, "StrokeMs", k->strokeMs); number(t, "GlowMs", k->glowMs);
				number(t, "Brightness", k->brightness); number(t, "Width", k->widthM); number(t, "Halo", k->halo);
				triple(t, "ColourShift", k->tint, 3);
				float dist[2] = { k->distMin, k->distMax };
				triple(t, "Distance", dist, 2); k->distMin = dist[0]; k->distMax = dist[1];
				auto shape = t.find("Shape");
				if (shape != t.end() && shape->second.is_string()) k->shape = ShapeFromName(std::string(shape->second.as_string()), k->shape);
				flag(t, "Thunder", k->thunder); flag(t, "GroundHit", k->groundHit);
				number(t, "LightRadius", k->lightRadiusM); number(t, "SkyShare", k->skyShare);
			}
		}
		Logger::Log("Lightning: %s: %u kinds changed, %u added, %u in all", file.c_str(), changed, added, (unsigned)kinds.size());
	}
	catch (const std::exception& e) {
		Logger::Log("[ERROR] Lightning: %s: %s: the built-in kinds only", file.c_str(), e.what());
		kinds = DefaultKinds();
	}
}

const LightningEffect::Kind* LightningEffect::FindKind(const std::string& name) const {
	const std::string wanted = Lower(name);
	for (const Kind& k : kinds) if (Lower(k.name) == wanted) return &k;
	return nullptr;
}

std::vector<std::string> LightningEffect::KindNames() const {
	std::vector<std::string> names;
	for (const Kind& k : kinds) names.push_back(k.name);
	return names;
}

// ---- the photo atlas (tools/Bolts) ----

void LightningEffect::LoadAtlas() {
	if (atlasTried) return;
	atlasTried = true;
	photos.clear();
	const std::string toml = "Data\\Lightning\\BoltTextures.toml";
	std::ifstream probe(toml, std::ios::binary);
	if (!probe.good()) { Logger::Log("Lightning: no photo bolt list (%s): the generated bolts are used", toml.c_str()); return; }
	probe.close();
	try {
		auto parsed = toml::parse<toml::discard_comments, std::map>((std::string_view)toml);
		const auto& root = parsed.as_table();
		auto numbers = [](const auto& table, const char* key, float* out, size_t count) {
			auto it = table.find(key);
			if (it == table.end() || !it->second.is_array() || it->second.as_array().size() != count) return false;
			for (size_t i = 0; i < count; i++) {
				const auto& c = it->second.as_array()[i];
				if (c.is_floating()) out[i] = (float)c.as_floating(); else if (c.is_integer()) out[i] = (float)c.as_integer(); else return false;
			}
			return true;
		};
		auto bolts = root.find("Bolt");
		if (bolts != root.end() && bolts->second.is_table()) {
			for (const auto& entry : bolts->second.as_table()) {
				if (!entry.second.is_table()) continue;
				const auto& t = entry.second.as_table();
				PhotoBolt b;
				auto kind = t.find("Kind");
				if (kind == t.end() || !kind->second.is_string()) continue;
				b.kind = Lower(std::string(kind->second.as_string()));
				auto file = t.find("File");
				if (file == t.end() || !file->second.is_string()) continue;
				b.file = "Data\\Lightning\\" + std::string(file->second.as_string());
				auto photo = t.find("Photo");
				if (photo != t.end() && photo->second.is_integer()) b.photo = (int)photo->second.as_integer();
				float flat[32];
				if (!numbers(t, "Rect", b.rect, 4) || !numbers(t, "Top", b.top, 2) || !numbers(t, "Ground", b.ground, 2) || !numbers(t, "Points", flat, 32)) continue;
				for (int i = 0; i < 16; i++) { b.pts[i][0] = flat[2 * i]; b.pts[i][1] = flat[2 * i + 1]; }
				b.landscape = b.kind == "c2c";
				b.texW = b.landscape ? 2048.0f : 1024.0f; b.texH = b.landscape ? 1024.0f : 2048.0f;	// distance-field textures (DXT5) 1024x2048
				{ std::ifstream f(b.file, std::ios::binary); if (!f.good()) { Logger::Log("Lightning: %s is missing, bolt skipped", b.file.c_str()); continue; } }
				photos.push_back(b);
			}
		}
	}
	catch (const std::exception& e) {
		Logger::Log("[ERROR] Lightning: %s: %s: the generated bolts are used", toml.c_str(), e.what());
		photos.clear();
		return;
	}
	if (photos.empty()) { Logger::Log("Lightning: %s lists no bolts: the generated bolts are used", toml.c_str()); return; }
	Logger::Log("Lightning: photo bolts: %u (one texture each, loaded on first use)", (unsigned)photos.size());
}

// The atlas kind a bolt kind draws.
static const char* PhotoKindFor(const LightningEffect::Kind& k) {
	const std::string n = Lower(k.name);
	if (k.shape == 4 || k.shape == 5) return "c2c";
	if (n == "forked") return "forked";
	if (n == "branched") return "branched";
	if (n == "multistroke") return "multi";
	return "single";
}

int LightningEffect::PickPhoto(const Kind& kind, std::mt19937& rng) {
	if (photos.empty() || kind.shape >= 6) return -1;
	std::vector<int> pool;
	const std::string want = PhotoKindFor(kind);
	for (size_t i = 0; i < photos.size(); i++) if (photos[i].kind == want) pool.push_back((int)i);
	if (pool.empty()) for (size_t i = 0; i < photos.size(); i++) if (photos[i].landscape == (want == "c2c")) pool.push_back((int)i);
	if (pool.empty()) return -1;
	int pick = pool[rng() % pool.size()];
	if (pool.size() > 1 && pick == lastPhoto) pick = pool[(rng() + 1) % pool.size()];
	if (pool.size() > 1 && pick == lastPhoto) pick = pool[0] == lastPhoto ? pool[1] : pool[0];
	PhotoBolt& chosen = photos[(size_t)pick];
	if (!chosen.texture) chosen.texture = TheTextureManager->GetFileTexture(chosen.file, TextureRecord::TextureRecordType::PlanarBuffer);
	if (!chosen.texture) {	// could not load: this bolt is not used again
		photos.erase(photos.begin() + pick);
		lastPhoto = -1;
		return -1;
	}
	lastPhoto = pick;
	return pick;
}

// world position of an atlas point (u, v): the quad is upright, `right` is the horizontal direction across it
D3DXVECTOR3 LightningEffect::PhotoToWorld(const StrikeData& s, float u, float v, const D3DXVECTOR3& right) const {
	const PhotoBolt& b = photos[(size_t)s.photo];
	const float side = (u - s.anchorUV[0]) * b.texW * s.unitsPerPixel * s.stretch * (s.mirror ? -1.0f : 1.0f);
	return s.anchorWorld + right * side + D3DXVECTOR3(0, 0, 1) * (-(v - s.anchorUV[1]) * b.texH * s.unitsPerPixel);
}

static D3DXVECTOR3 RightOf(const D3DXVECTOR3& from, const D3DXVECTOR3& to) {
	D3DXVECTOR3 d = to - from;
	d.z = 0.0f;
	const float len = sqrtf(d.x * d.x + d.y * d.y);
	if (len < 1e-3f) return D3DXVECTOR3(1, 0, 0);
	return D3DXVECTOR3(d.y / len, -d.x / len, 0.0f);	// facing (dx, dy), x east, y north, z up: right = (dy, -dx)
}

// Hangs the photo on the strike: scale from the strike's height (or the wanted width for a sideways bolt), mirror and stretch at random, the top and the
// light points in world units. s.top / s.ground are already set (top inside the cloud).
void LightningEffect::BuildPhotoGeometry(StrikeData& s, std::mt19937& rng) {
	auto U = [&]() { return (rng() & 0xFFFFFF) / 16777216.0f; };
	const PhotoBolt& b = photos[(size_t)s.photo];
	const D3DXVECTOR4 camw = TheRenderManager->CameraPosition;
	const D3DXVECTOR3 cam(camw.x, camw.y, camw.z);
	const float baseZ = CloudBaseUnits();
	s.mirror = (rng() & 1) != 0;
	s.stretch = 0.85f + 0.3f * U();
	if (!b.landscape) {
		const float spanPx = (std::max)((b.ground[1] - b.top[1]) * b.texH, 64.0f);
		s.unitsPerPixel = (std::max)(s.top.z - s.ground.z, 300.0f) / spanPx;
		s.anchorUV[0] = b.ground[0]; s.anchorUV[1] = b.ground[1];
		s.anchorWorld = s.ground;
		s.axisU = false; s.axisStart = b.top[1]; s.axisEnd = b.ground[1];
		// the part of the bolt above the cloud's base is inside the cloud: it fades in over that share of the height
		const float inside = (std::max)(s.top.z - baseZ, 0.0f), total = (std::max)(s.top.z - s.ground.z, 1.0f);
		s.fadeLength = std::clamp((std::max)(inside / total, 0.3f), 0.0f, 0.6f);	// at least a soft top (a capped bolt ends below the cloud base)
	}
	else {
		const float spanPx = (std::max)(fabsf(b.ground[0] - b.top[0]) * b.texW, 64.0f);
		const float gdx = s.ground.x - cam.x, gdy = s.ground.y - cam.y;
		const float distM = sqrtf(gdx * gdx + gdy * gdy) / kUnitsPerMetre;	// distant strikes stay small: the width follows the distance
		const float widthWorld = (std::min)(2500.0f + 3500.0f * U(), distM * (0.30f + 0.25f * U())) * kUnitsPerMetre;
		s.unitsPerPixel = widthWorld / spanPx / s.stretch;
		s.anchorUV[0] = b.pts[8][0]; s.anchorUV[1] = b.pts[8][1];
		s.anchorWorld = D3DXVECTOR3(s.ground.x, s.ground.y, baseZ - 60.0f * kUnitsPerMetre);
		s.axisU = true; s.axisStart = b.top[0]; s.axisEnd = b.ground[0];
		s.fadeLength = 0.0f;
	}
	// the right-hand direction as seen now fixes the light points and the top (the quad itself turns to the camera every frame)
	const D3DXVECTOR3 right = RightOf(cam, s.anchorWorld);
	s.lightPts.clear();
	const int want = Settings.Quality >= 1 ? 16 : 8;
	for (int i = 0; i < want; i++) {
		const int at = (int)std::lround((double)i / (want - 1) * 15.0);
		s.lightPts.push_back(PhotoToWorld(s, b.pts[at][0], b.pts[at][1], right));
	}
	s.top = PhotoToWorld(s, b.top[0], b.top[1], right);
	if (b.landscape) s.ground = PhotoToWorld(s, b.ground[0], b.ground[1], right);
	float length = 0.0f;
	for (size_t i = 0; i + 1 < s.lightPts.size(); i++) { const D3DXVECTOR3 d = s.lightPts[i + 1] - s.lightPts[i]; length += D3DXVec3Length(&d); }
	s.channelLength = (std::max)(length, 1.0f);
}

// ---- constants ----

void LightningEffect::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_LightningData", &Constants.Data);
	TheShaderManager->RegisterConstant("TESR_LightningColour", &Constants.Colour);
	TheShaderManager->RegisterConstant("TESR_LightningImpact", &Constants.Impact);
	TheShaderManager->RegisterConstant("TESR_LightningSky", &Constants.Sky);
	TheShaderManager->RegisterConstant("TESR_LightningLight", &Constants.Light);
	TheShaderManager->RegisterConstant("TESR_LightningPhoto", &Constants.Photo);
	TheShaderManager->RegisterConstant("TESR_LightningPhoto2", &Constants.Photo2);
	TheShaderManager->RegisterConstant("TESR_LightningPoints", &Constants.Points[0]);
}

// ---- weather link ----

// 0 none, 1 rare and far, 2 normal, 3 heavy. A cloud look's Storminess key wins; with no key rain gives 2, snow 1. A weather with its
// own lightning data counts as at least 2.
int LightningEffect::Storminess() {
	dryStorm = false;
	if (Settings.StormOverride >= 0) return Settings.StormOverride;
	Sky* sky = Tes ? Tes->sky : nullptr;
	if (!sky || !TheShaderManager->GameState.isExterior) return 0;
	int s = -1;
	VolumetricCloudsEffect* clouds = TheShaderManager->Effects.VolumetricClouds;
	if (clouds && clouds->Enabled && !CloudCommon::HorizonActive) s = clouds->CurrentStorminess();	// (its looks don't run then)
	if (s < 0) s = TheShaderManager->GameState.isRainy ? 2 : (TheShaderManager->GameState.isSnow ? 1 : 0);
	TESWeather* weather = sky->firstWeather;
	if (weather && weather->lightningFrequency > 0 && weather->lightningFrequency < 255) s = (std::max)(s, 2);	// 255 = no lightning
	SandstormEffect* sand = TheShaderManager->Effects.Sandstorm;
	if (sand && sand->Enabled && sand->Intensity > 0.5f && sand->Settings.DryLightning > (std::max)(s, 0)) {
		s = sand->Settings.DryLightning;
		dryStorm = true;
	}
	return std::clamp(s, 0, 3);
}

// The weather brings its own flashes: a thunder sound and a lightning frequency (the engine's flash, or a weather mod's).
static bool WeatherHasOwnLightning() {
	Sky* sky = Tes ? Tes->sky : nullptr;
	TESWeather* weather = sky ? sky->firstWeather : nullptr;
	if (!weather || weather->lightningFrequency == 0 || weather->lightningFrequency >= 255) return false;
	for (auto it = weather->sounds.Begin(); !it.End(); ++it) {
		const TESWeather::SoundData* data = it.Get();
		if (data && data->type == 3) return true;
	}
	return false;
}

const LightningEffect::Kind* LightningEffect::PickKind(int storm, std::mt19937& rng) {
	if (kinds.empty()) return nullptr;
	const int level = std::clamp(storm, 1, 3) - 1;
	float total = 0.0f;
	for (const Kind& k : kinds) total += (std::max)(k.weight[level], 0.0f);
	if (total <= 0.0f) return &kinds[0];
	float roll = (rng() & 0xFFFFFF) / 16777216.0f * total;
	for (const Kind& k : kinds) {
		roll -= (std::max)(k.weight[level], 0.0f);
		if (roll <= 0.0f) return &k;
	}
	return &kinds.back();
}

// ---- engine calls ----

float LightningEffect::GroundHeight(float x, float y, bool& found) {
	struct P3 { float x, y, z; } point = { x, y, 0.0f };
	float height = 0.0f;
	found = Tes && (UInt8)ThisCall(0x004572E0, Tes, &point, &height) != 0;	// TES::GetLandHeight
	return height;
}

float LightningEffect::CloudBaseUnits() {
	VolumetricCloudsEffect* clouds = TheShaderManager->Effects.VolumetricClouds;
	if (clouds && (clouds->Enabled || CloudCommon::HorizonActive) && clouds->Constants.Shape.x > 1.0f) return clouds->Constants.Shape.x * kUnitsPerMetre;
	return TheRenderManager->CameraPosition.z + 1500.0f * kUnitsPerMetre;
}

float LightningEffect::CloudTopUnits() {
	VolumetricCloudsEffect* clouds = TheShaderManager->Effects.VolumetricClouds;
	if (clouds && (clouds->Enabled || CloudCommon::HorizonActive) && clouds->Constants.Shape.y > 1.0f) return CloudBaseUnits() + clouds->Constants.Shape.y * kUnitsPerMetre;
	return CloudBaseUnits() + 1800.0f * kUnitsPerMetre;
}

// While ours runs, the engine's own weather flash is switched off (its two colour multipliers set to 0), so the scene does not flash twice.
// The values are the Setting objects' float at +4 (gs_fWeatherFlashAmbient 0x011CCBC0, gs_fWeatherFlashDirectional 0x011CCCCC).
void LightningEffect::UpdateEngineFlash(bool ours) {
	float* ambient = (float*)(0x011CCBC0 + 4);
	float* directional = (float*)(0x011CCCCC + 4);
	if (ours && !engineFlashMuted) {
		savedFlashAmbient = *ambient; savedFlashDirectional = *directional;
		*ambient = 0.0f; *directional = 0.0f;
		engineFlashMuted = true;
	}
	else if (!ours && engineFlashMuted) {
		*ambient = savedFlashAmbient; *directional = savedFlashDirectional;
		engineFlashMuted = false;
	}
}

// ---- strikes ----

bool LightningEffect::PickStrikePoint(const Kind& kind, std::mt19937& rng, D3DXVECTOR3& groundOut, bool& hasGround, float forcedDistanceM) {
	auto U = [&]() { return (rng() & 0xFFFFFF) / 16777216.0f; };
	const D3DXVECTOR4 cam = TheRenderManager->CameraPosition;
	VolumetricCloudsEffect* clouds = TheShaderManager->Effects.VolumetricClouds;
	const bool useCover = (forcedDistanceM <= 0.0f ? !dryStorm : Settings.InCloud) && clouds && clouds->Enabled && !CloudCommon::HorizonActive;
	float fx = TheRenderManager->CameraForward.x, fy = TheRenderManager->CameraForward.y;
	const float flen = sqrtf(fx * fx + fy * fy);
	const float forwardAz = flen > 1e-3f ? atan2f(fy, fx) : 0.0f;
	for (int attempt = 0; attempt < 14; attempt++) {
		float distM;
		if (forcedDistanceM > 0.0f) distM = forcedDistanceM;
		else {
			const float u = sqrtf(U());		// more far strikes than near ones (area-uniform)
			const float range = kind.distMin + (kind.distMax - kind.distMin) * u;
			distM = Settings.MinDistance + (Settings.MaxDistance - Settings.MinDistance) * range;
		}
		float az;
		if (forcedDistanceM > 0.0f)		// straight ahead; with InCloud, widening to either side until there is cloud above the ground there
			az = forwardAz + (attempt == 0 ? 0.0f : ((attempt & 1) ? 1.0f : -1.0f) * 0.14f * (float)((attempt + 1) / 2));
else if (U() < 0.5f) az = forwardAz + (U() - 0.5f) * 1.9f;		// half of them in front of the camera
		else az = U() * 6.2831853f;
		const float xm = cam.x / kUnitsPerMetre + cosf(az) * distM, ym = cam.y / kUnitsPerMetre + sinf(az) * distM;
		if (useCover && !clouds->CoverAt(xm, ym)) continue;
		bool found = false;
		float z = GroundHeight(xm * kUnitsPerMetre, ym * kUnitsPerMetre, found);
		if (!found) z = cam.z - 200.0f * kUnitsPerMetre;	// no land loaded there: the plan's fallback (the depth test cuts the bolt at the ground)
		groundOut = D3DXVECTOR3(xm * kUnitsPerMetre, ym * kUnitsPerMetre, z);
		hasGround = found;
		return true;
	}
	if (forcedDistanceM > 0.0f && useCover) Logger::Log("Lightning: forced strike skipped: no cloud above the ground within 55 degrees of straight ahead at %.0f m (InCloud = 1)", forcedDistanceM);
	return false;
}

void LightningEffect::StartStrike(const Kind* kind, float forcedDistanceM, unsigned seed) {
	if (!kind) return;
	std::mt19937 rng(seed);
	auto U = [&]() { return (rng() & 0xFFFFFF) / 16777216.0f; };
	StrikeData s;
	s.kind = kind;
	s.seed = seed;
	D3DXVECTOR3 ground;
	bool hasGround = false;
	if (!PickStrikePoint(*kind, rng, ground, hasGround, forcedDistanceM)) return;	// no cloud over any candidate spot: skipped
	s.ground = ground;
	s.hasGround = hasGround;
	const D3DXVECTOR4 cam = TheRenderManager->CameraPosition;
	const float baseZ = CloudBaseUnits(), topZ = CloudTopUnits();
	s.top = D3DXVECTOR3(ground.x, ground.y, baseZ + 0.30f * (topZ - baseZ));	// the bolt starts inside the cloud layer (base + 30% of its thickness)
	if (s.top.z < ground.z + 300.0f) s.top.z = ground.z + 300.0f;
	{	// distant strikes stay small: the top of the bolt is at most MaxBoltAngle degrees above the horizon as seen from the camera
		const float dx = ground.x - cam.x, dy = ground.y - cam.y;
		const float cap = sqrtf(dx * dx + dy * dy) * tanf(Settings.MaxBoltAngle * 0.01745329f);
		if (s.top.z - ground.z > cap) s.top.z = ground.z + (std::max)(cap, 300.0f * kUnitsPerMetre);
	}
	// colour: the weather's lightning colour (0x00BBGGRR) mixed with a cool white, shifted a little per strike, brightest component 1
	{
		D3DXVECTOR3 base(0.80f, 0.86f, 1.0f);
		Sky* sky = Tes ? Tes->sky : nullptr;
		TESWeather* weather = sky ? sky->firstWeather : nullptr;
		if (weather && weather->lightningColor != 0) {
			const DWORD c = weather->lightningColor;
			const D3DXVECTOR3 w((float)(c & 0xFF) / 255.0f, (float)((c >> 8) & 0xFF) / 255.0f, (float)((c >> 16) & 0xFF) / 255.0f);
			base = base * 0.8f + w * 0.2f;
		}
		for (int i = 0; i < 3; i++) (&base.x)[i] = (std::max)(0.05f, (&base.x)[i] + (U() - 0.5f) * 2.0f * kind->tint[i]);
		base.x = (std::min)(base.x, base.z * 0.88f);		// cold blue-white, never warm or pink
		base.y = (std::min)(base.y, base.z * 0.94f);
		const float peak = (std::max)(base.x, (std::max)(base.y, base.z));
		s.colour = base / peak;
	}
	if (Settings.ColourMode != 0) ApplyColourMode(s, seed);
	s.brightness = kind->brightness * (0.85f + 0.3f * U());
	s.leader = (std::max)(0.012f, kind->leaderMs / 1000.0f * (0.8f + 0.4f * U()));
	s.decay = (std::max)(0.01f, kind->strokeMs / 1000.0f);
	s.glow = (std::max)(0.05f, kind->glowMs / 1000.0f);
	const int strokes = kind->strokesMin + (int)(rng() % (unsigned)(kind->strokesMax - kind->strokesMin + 1));
	float at = s.leader;
	for (int i = 0; i < strokes; i++) {
		s.strokeAt.push_back(at);
		s.strokePeak.push_back(i == 0 ? 1.0f : 0.35f + 0.55f * U());
		at += kind->gapMs / 1000.0f * (0.6f + 0.8f * U());
	}
	s.total = (std::min)(at + 5.0f * s.glow, 4.0f);
	LoadAtlas();
	s.photo = PickPhoto(*kind, rng);
	if (s.photo >= 0) BuildPhotoGeometry(s, rng);
	else BuildPaths(s, rng);
	// the point the light, the glow and the thunder come from
	if (s.photo >= 0 && (kind->shape == 4 || kind->shape == 5)) s.centre = s.anchorWorld;
	else if (kind->shape == 4 || kind->shape == 5) s.centre = s.paths.empty() || s.paths[0].pts.empty() ? s.top : s.paths[0].pts[s.paths[0].pts.size() / 2];
	else if (kind->shape >= 6) s.centre = D3DXVECTOR3(ground.x, ground.y, baseZ + 0.35f * (topZ - baseZ));
	else s.centre = s.ground;
	const D3DXVECTOR3 camPos(cam.x, cam.y, cam.z);
	const D3DXVECTOR3 diff = s.centre - camPos;
	s.distanceM = D3DXVec3Length(&diff) / kUnitsPerMetre;
	s.start = clock;
	s.live = true;
	holdLeft = 0.0f; holdDone = false;
	strike = s;
	Logger::Log("Lightning: strike #%u '%s' at %.0f m (%s, %u stroke%s, %s, seed %u, top %.0f m up)", counter, kind->name.c_str(), s.distanceM,
		hasGround ? "land found" : "no land: fallback ground", (unsigned)strokes, strokes == 1 ? "" : "s",
		s.photo >= 0 ? (std::string("photo bolt ") + std::to_string(s.photo + 1)).c_str() : "generated bolt", seed, (s.top.z - s.ground.z) / kUnitsPerMetre);
	counter++;
	QueueThunder(strike);
}

// Colour modes 1 (the weather's lightning colour) and 2 (the palette, one slot per strike by weight): no blue-white clamp. Its own random
// numbers, so the bolt's shape for a seed is the same in every mode. A mode with nothing to pick from keeps the stock colour.
void LightningEffect::ApplyColourMode(StrikeData& s, unsigned seed) {
	std::mt19937 rng(seed ^ 0x9E3779B9u);
	auto U = [&]() { return (rng() & 0xFFFFFF) / 16777216.0f; };
	D3DXVECTOR3 base;
	float shift[3] = {};
	int slot = -1;
	if (Settings.ColourMode == 1) {
		Sky* sky = Tes ? Tes->sky : nullptr;
		TESWeather* weather = sky ? sky->firstWeather : nullptr;
		if (!weather || weather->lightningColor == 0) return;
		const DWORD c = weather->lightningColor;		// 0x00BBGGRR
		base = D3DXVECTOR3((float)(c & 0xFF) / 255.0f, (float)((c >> 8) & 0xFF) / 255.0f, (float)((c >> 16) & 0xFF) / 255.0f);
		for (int i = 0; i < 3; i++) shift[i] = (U() - 0.5f) * 2.0f * s.kind->tint[i];
	}
	else {
		float total = 0.0f;
		for (float w : Settings.PaletteWeight) total += w;
		if (total <= 0.0f) return;
		float roll = U() * total;
		for (int i = 0; i < 4; i++) {
			if (Settings.PaletteWeight[i] <= 0.0f) continue;
			slot = i;
			roll -= Settings.PaletteWeight[i];
			if (roll < 0.0f) break;
		}
		base = Settings.Palette[slot] / 255.0f;
		for (int i = 0; i < 3; i++) shift[i] = (U() - 0.5f) * 0.7f * Settings.Variation;
	}
	// the picked colour is what the screen shows (sRGB); the light is added in linear
	for (int i = 0; i < 3; i++) (&base.x)[i] = powf(Clamp01((&base.x)[i] + shift[i]), 2.2f);
	const float peak = (std::max)(base.x, (std::max)(base.y, base.z));
	s.colour = peak > 0.001f ? base / peak : D3DXVECTOR3(1, 1, 1);
	Logger::Log("Lightning: colour mode %d, slot %d: %.2f %.2f %.2f (linear)", Settings.ColourMode, slot + 1, s.colour.x, s.colour.y, s.colour.z);
}

void LightningEffect::Strike(const std::string& kind, float distanceMetres) {
	pendingForceKind = kind.empty() ? "random" : kind;
	pendingForceDistance = distanceMetres;
}

// ---- the bolt shape ----

void LightningEffect::BuildPaths(StrikeData& s, std::mt19937& rng) {
	const Kind& k = *s.kind;
	auto U = [&]() { return (rng() & 0xFFFFFF) / 16777216.0f; };
	const bool full = Settings.Quality >= 1;
	const int levels = (std::min)(k.levels, full ? 7 : 5);
	int budget = full ? 380 : 140;		// segments over all paths (each is 12 vertices with its halo)
	s.paths.clear();

	auto randomUnit = [&]() {
		D3DXVECTOR3 v;
		do { v = D3DXVECTOR3(U() * 2.0f - 1.0f, U() * 2.0f - 1.0f, U() * 2.0f - 1.0f); } while (D3DXVec3LengthSq(&v) > 1.0f || D3DXVec3LengthSq(&v) < 0.01f);
		D3DXVec3Normalize(&v, &v);
		return v;
	};
	// midpoint displacement a -> b: `lv` halvings, each moving the midpoint sideways by up to jag x the segment's length
	auto channel = [&](D3DXVECTOR3 a, D3DXVECTOR3 b, int lv, float jag, float verticalDamp) {
		std::vector<D3DXVECTOR3> p = { a, b };
		for (int l = 0; l < lv; l++) {
			std::vector<D3DXVECTOR3> q;
			q.reserve(p.size() * 2);
			for (size_t i = 0; i + 1 < p.size(); i++) {
				const D3DXVECTOR3 d = p[i + 1] - p[i];
				const float len = D3DXVec3Length(&d);
				D3DXVECTOR3 axis = len > 1e-3f ? d / len : D3DXVECTOR3(0, 0, 1);
				D3DXVECTOR3 r = randomUnit();
				r -= axis * D3DXVec3Dot(&r, &axis);
				D3DXVec3Normalize(&r, &r);
				r.z *= verticalDamp;
				D3DXVECTOR3 mid = (p[i] + p[i + 1]) * 0.5f + r * (len * jag * (0.35f + 0.65f * U()));
				q.push_back(p[i]); q.push_back(mid);
			}
			q.push_back(p.back());
			p.swap(q);
		}
		return p;
	};
	auto addPath = [&](std::vector<D3DXVECTOR3>&& pts, float width, float bright, float startAt, float endAt) {
		const int segs = (int)pts.size() - 1;
		if (segs < 1 || budget < segs) return false;
		budget -= segs;
		Path path; path.pts = std::move(pts); path.width = width; path.bright = bright; path.startAt = startAt; path.endAt = endAt;
		s.paths.push_back(std::move(path));
		return true;
	};
	// branches off the path with index `at` in s.paths: a few per vertex chance, each its own channel, growing after its parent passes
	std::function<void(size_t, int, float)> branch = [&](size_t at, int depth, float chance) {
		const std::vector<D3DXVECTOR3> parent = s.paths[at].pts;		// copy: the vector below may reallocate
		const float width = s.paths[at].width, bright = s.paths[at].bright, startAt = s.paths[at].startAt, endAt = s.paths[at].endAt;
		const int n = (int)parent.size();
		for (int i = 2; i < n - 2 && budget > 4; i++) {
			if (U() >= chance) continue;
			D3DXVECTOR3 dir = parent[i + 1] - parent[i - 1];
			D3DXVec3Normalize(&dir, &dir);
			D3DXVECTOR3 side = randomUnit();
			side -= dir * D3DXVec3Dot(&side, &dir);
			D3DXVec3Normalize(&side, &side);
			const float angle = k.branchAngle * (0.6f + 0.8f * U()) * 0.0174533f;
			D3DXVECTOR3 out = dir * cosf(angle) + side * sinf(angle);
			if (k.shape <= 3) out.z -= 0.2f;			// bolts that come down: branches lean down
			D3DXVec3Normalize(&out, &out);
			const D3DXVECTOR3 rest = parent.back() - parent[i];
			const float len = D3DXVec3Length(&rest) * k.branchLength * (0.4f + 0.6f * U());
			if (len < 300.0f) continue;
			std::vector<D3DXVECTOR3> pts = channel(parent[i], parent[i] + out * len, (std::max)(2, levels - 3), k.jag * 1.25f, 1.0f);
			const float frac = (float)i / (float)(n - 1);
			const float from = startAt + (endAt - startAt) * frac;
			const float to = (std::min)(endAt, from + 0.4f * (endAt - startAt));
			if (!addPath(std::move(pts), width * 0.55f, bright * 0.5f, from, (std::max)(to, from + 0.02f))) return;
			if (depth < k.branchDepth) branch(s.paths.size() - 1, depth + 1, chance * 0.6f);
		}
	};

	const D3DXVECTOR3 top = s.top, ground = s.ground;
	const float baseZ = CloudBaseUnits();
	switch (k.shape) {
	case 0: default: {	// vertical: top to the ground
		addPath(channel(top, ground, levels, k.jag, 0.5f), 1.0f, 1.0f, 0.0f, 1.0f);
		if (!s.paths.empty()) branch(0, 1, k.branchChance);
		break;
	}
	case 1: {			// forked: the channel splits into 2-3 strikes near the ground
		const float forkHeight = 0.18f + 0.2f * U();
		const float shift = 40.0f * kUnitsPerMetre * (U() - 0.5f);
		const D3DXVECTOR3 fork(ground.x + shift, ground.y + shift * 0.6f, ground.z + (top.z - ground.z) * forkHeight);
		addPath(channel(top, fork, (std::max)(2, levels - 1), k.jag, 0.5f), 1.0f, 1.0f, 0.0f, 0.75f);
		const int forks = 2 + (int)(rng() % 2);
		for (int i = 0; i < forks; i++) {
			const float a = U() * 6.2831853f, d = (60.0f + 330.0f * U()) * kUnitsPerMetre;
			const D3DXVECTOR3 end(ground.x + cosf(a) * d, ground.y + sinf(a) * d, ground.z);
			addPath(channel(fork, end, (std::max)(2, levels - 2), k.jag * 1.1f, 0.6f), 0.85f, 0.9f, 0.7f, 1.0f);
		}
		if (!s.paths.empty()) branch(0, 1, k.branchChance);
		break;
	}
	case 2: {			// from the blue: leaves the cloud edge, a long slanted path to the ground
		const float a = U() * 6.2831853f, d = (2000.0f + 3000.0f * U()) * kUnitsPerMetre;
		const D3DXVECTOR3 start(ground.x + cosf(a) * d, ground.y + sinf(a) * d, top.z);
		addPath(channel(start, ground, levels, k.jag, 0.6f), 1.0f, 1.0f, 0.0f, 1.0f);
		if (!s.paths.empty()) branch(0, 1, k.branchChance);
		s.top = start;
		break;
	}
	case 3: {			// positive: from the anvil, far above and to the side, long and thick
		const float a = U() * 6.2831853f, d = (3000.0f + 3500.0f * U()) * kUnitsPerMetre;
		const D3DXVECTOR3 start(ground.x + cosf(a) * d, ground.y + sinf(a) * d, CloudTopUnits());
		addPath(channel(start, ground, levels, k.jag, 0.6f), 1.0f, 1.0f, 0.0f, 1.0f);
		if (!s.paths.empty()) branch(0, 1, k.branchChance);
		s.top = start;
		break;
	}
	case 4: {			// cloud to cloud: horizontal under the cloud base
		const float a = U() * 6.2831853f, half = (1500.0f + 2500.0f * U()) * kUnitsPerMetre;
		const D3DXVECTOR3 centre(ground.x, ground.y, baseZ - 40.0f * kUnitsPerMetre);
		const D3DXVECTOR3 axis(cosf(a), sinf(a), 0.0f);
		addPath(channel(centre - axis * half, centre + axis * half, levels, k.jag, 0.7f), 1.0f, 1.0f, 0.0f, 1.0f);
		if (!s.paths.empty()) branch(0, 1, k.branchChance);
		s.top = centre;
		break;
	}
	case 5: {			// spider: long arms crawling out along the cloud base
		const D3DXVECTOR3 centre(ground.x, ground.y, baseZ - 25.0f * kUnitsPerMetre);
		const int arms = 5 + (int)(rng() % 5);
		for (int i = 0; i < arms; i++) {
			const float a = (float)i / (float)arms * 6.2831853f + (U() - 0.5f) * 0.6f, len = (1200.0f + 3000.0f * U()) * kUnitsPerMetre;
			const D3DXVECTOR3 end = centre + D3DXVECTOR3(cosf(a), sinf(a), (U() - 0.5f) * 0.12f) * len;
			addPath(channel(centre, end, levels - 1, k.jag, 0.7f), 0.9f, 0.9f, 0.0f, 0.55f + 0.45f * U());
			if (!s.paths.empty()) branch(s.paths.size() - 1, 1, k.branchChance);
		}
		s.top = centre;
		break;
	}
	case 6: case 7:		// sheet / heat: nothing to draw
		break;
	}

	// the light pass follows the first path (a few points); no path: a short vertical stub inside the cloud
	s.lightPts.clear();
	if (!s.paths.empty()) {
		const std::vector<D3DXVECTOR3>& p = s.paths[0].pts;
		const int want = full ? 16 : 8;
		for (int i = 0; i < want; i++) s.lightPts.push_back(p[(size_t)((double)i / (want - 1) * (double)(p.size() - 1))]);
	}
	else {
		const D3DXVECTOR3 c(s.ground.x, s.ground.y, baseZ + 0.35f * (CloudTopUnits() - baseZ));
		s.lightPts.push_back(c - D3DXVECTOR3(0, 0, 3000.0f));
		s.lightPts.push_back(c + D3DXVECTOR3(0, 0, 3000.0f));
	}
	float length = 0.0f;
	for (size_t i = 0; i + 1 < s.lightPts.size(); i++) { const D3DXVECTOR3 d = s.lightPts[i + 1] - s.lightPts[i]; length += D3DXVec3Length(&d); }
	s.channelLength = (std::max)(length, 1.0f);
}

// ---- timeline ----

void LightningEffect::UpdateTimeline() {
	flashNow = boltNow = growthNow = 0.0f;
	if (!strike.live) return;
	const float t = (float)(clock - strike.start);
	if (t > strike.total) { strike.live = false; return; }
	const float firstAt = strike.strokeAt.empty() ? strike.leader : strike.strokeAt[0];
	growthNow = Clamp01(t / strike.leader);
	float bolt = t < firstAt ? 0.14f : 0.0f;		// the dim leader
	float flash = 0.0f;
	for (size_t i = 0; i < strike.strokeAt.size(); i++) {
		const float dt = t - strike.strokeAt[i];
		if (dt < 0.0f) continue;
		const float rise = Clamp01(dt / 0.004f);
		const float v = strike.strokePeak[i] * expf(-dt / strike.decay) * rise;
		bolt = (std::max)(bolt, v);
		flash = (std::max)(flash, v);
	}
	if (!holdDone && Settings.HoldStroke > 0.0f && t >= firstAt + 0.008f) { holdDone = true; holdLeft = Settings.HoldStroke; }
	if (t >= firstAt) {
		const float after = expf(-(t - firstAt) / strike.glow);
		bolt = (std::max)(bolt, 0.12f * after);			// the channel's afterglow
		flash = (std::max)(flash, 0.28f * after);		// the sky and clouds linger
	}
	flashNow = flash * strike.brightness;
	boltNow = bolt * strike.brightness;
	if (flashNow > 0.03f) holdUntil = (float)clock + 0.4f;
}

bool LightningEffect::Active() const { return strike.live; }

bool LightningEffect::FreezesExposure() const {
	return Enabled && Settings.ExposureFreeze && (strike.live && flashNow > 0.03f || (float)clock < holdUntil);
}

bool LightningEffect::ShouldRender() {
	return !TheSettingManager->Original() && strike.live && TheShaderManager->GameState.isExterior && !TheShaderManager->GameState.isUnderwater &&
		(flashNow > 0.004f || !vertices.empty());
}

// ---- the glow the clouds get (VolumetricClouds reads GlowState) ----

void LightningEffect::UpdateGlow(const StrikeData* s) {
	GlowStateStruct g;
	if (s && s->live) {
		const float first = s->strokeAt.empty() ? s->leader : s->strokeAt[0], since = (float)(clock - s->start);
		const float slowTail = since > first ? expf(-(since - first) / (s->glow * 1.8f)) : 0.0f;
		g.intensity = (std::max)(flashNow, 0.4f * slowTail * s->brightness) * Settings.Brightness * 1.4f;
		const float baseZ = CloudBaseUnits(), topZ = CloudTopUnits();
		// in the cloud: from the top of the bolt when it has one (inside the layer), otherwise above where the sheet / heat flash sits
		if (s->photo >= 0 || (!s->paths.empty() && s->kind && s->kind->shape < 4)) g.position = s->top / kUnitsPerMetre;
		else g.position = D3DXVECTOR3(s->centre.x, s->centre.y, baseZ + 0.3f * (topZ - baseZ)) / kUnitsPerMetre;
		const bool wide = s->kind && s->kind->shape >= 4;
		g.radius = wide ? 2800.0f : 2200.0f;
		if (wide) g.intensity *= 0.45f;		// a sideways bolt would light the whole deck: keep it to a part of it
		g.colour = s->colour;
		const float dist = s->distanceM;
		g.global = 0.0f;		// no uniform share: the cloud glows from inside around the bolt top, through its own density
	}
	GlowState = g;
}

// ---- thunder ----

void LightningEffect::ScanThunder() {
	if (thunderScanned) return;
	thunderScanned = true;
	const char* folder = "Data\\Sound\\fx\\NVR\\Thunder\\";
	unsigned count = 0;
	for (const char* pattern : { "*.wav", "*.ogg", "*.mp3" }) {
		WIN32_FIND_DATAA data;
		HANDLE h = FindFirstFileA((std::string(folder) + pattern).c_str(), &data);
		if (h == INVALID_HANDLE_VALUE) continue;
		do {
			const std::string name = data.cFileName;
			const std::string lower = Lower(name);
			int cls = 1;
			if (lower.compare(0, 5, "near_") == 0) cls = 0; else if (lower.compare(0, 4, "far_") == 0) cls = 2;
			thunderFiles[cls].push_back("fx\\NVR\\Thunder\\" + name);
			count++;
		} while (FindNextFileA(h, &data));
		FindClose(h);
	}
	if (!count) Logger::Log("Lightning: no thunder files in %s (near_*, mid_*, far_*): strikes are silent. See the README there.", folder);
	else Logger::Log("Lightning: %u thunder files (near %u, mid %u, far %u)", count, (unsigned)thunderFiles[0].size(), (unsigned)thunderFiles[1].size(), (unsigned)thunderFiles[2].size());
}

void LightningEffect::QueueThunder(const StrikeData& s) {
	ScanThunder();
	if (!s.kind || !s.kind->thunder || Settings.ThunderVolume <= 0.0f) return;
	if (thunderFiles[0].empty() && thunderFiles[1].empty() && thunderFiles[2].empty()) return;
	const float dist = s.distanceM;
	Thunder t;
	t.at = clock + (s.strokeAt.empty() ? s.leader : s.strokeAt[0]) + dist / kSoundSpeed;
	t.position = s.centre;
	t.volume = std::clamp(1.0f - 0.75f * Clamp01(dist / 10000.0f), 0.2f, 1.0f) * Settings.ThunderVolume;
	t.cls = dist < 1000.0f ? 0 : (dist < 4000.0f ? 1 : 2);
	t.played = false;
	thunderQueue.push_back(t);
	if (s.strokeAt.size() >= 3 && dist > 600.0f) {		// a multi-stroke bolt rumbles on
		Thunder more = t; more.at += 0.9f + dist / kSoundSpeed * 0.04f; more.volume *= 0.6f; more.cls = (std::min)(2, t.cls + 1);
		thunderQueue.push_back(more);
	}
}

// BSAudioManager (0x011F6EF0) InitSoundPath 0x00AE5A50, then the handle's SetPosition / SetVolume / SetMinMaxDistance / Play (JIP-LN calls the
// same). The sound is put at most 4000 units from the camera in the strike's direction (a 3D sound 7 km away would be inaudible) and its
// volume is set from the distance here.
void LightningEffect::PlayThunder(const Thunder& t) {
	int cls = t.cls;
	for (int step = 0; step < 3 && thunderFiles[cls].empty(); step++) cls = (cls + 1) % 3;
	if (thunderFiles[cls].empty()) return;
	const std::vector<std::string>& files = thunderFiles[cls];
	static unsigned pick = 0;
	pick = pick * 1664525u + 1013904223u + (unsigned)(clock * 1000.0);
	const std::string& file = files[(pick >> 8) % files.size()];
	const D3DXVECTOR4 cam = TheRenderManager->CameraPosition;
	D3DXVECTOR3 to = t.position - D3DXVECTOR3(cam.x, cam.y, cam.z);
	const float distUnits = D3DXVec3Length(&to);
	if (distUnits > 1.0f) to /= distUnits; else to = D3DXVECTOR3(0, 0, 1);
	const float placeDist = (std::min)(distUnits, 4000.0f);
	Sound12 sound;
	ThisCall(0x00AE5A50, (void*)0x011F6EF0, &sound, file.c_str(), (UInt32)2, (void*)nullptr);	// BSAudioManager::GetSoundHandleByFilePath, 3D
	if (sound.key == 0xFFFFFFFF) { Logger::Log("[ERROR] Lightning: the game's audio refused %s", file.c_str()); return; }
	ThisCall(0x00AD8B60, &sound, cam.x + to.x * placeDist, cam.y + to.y * placeDist, cam.z + to.z * placeDist);	// SetPosition
	ThisCall(0x00AD89E0, &sound, t.volume);														// SetVolume
	ThisCall(0x00AD8BE0, &sound, 6000.0f, 60000.0f);											// SetMinMaxDistance
	ThisCall(0x00AD8830, &sound, 0);															// Play
	Logger::Log("Lightning: thunder %s at volume %.2f (%.0f m away)", file.c_str(), t.volume, distUnits / kUnitsPerMetre);
}

// ---- the menu page (MenuUI.cpp) ----

std::vector<std::string> LightningKindNames() {
	LightningEffect* l = TheShaderManager->Effects.Lightning;
	return l ? l->KindNames() : std::vector<std::string>();
}

void LightningStrikeNow(const std::string& kind, float metres) {
	LightningEffect* l = TheShaderManager->Effects.Lightning;
	if (l && l->Enabled) l->Strike(kind, metres);
}

bool LightningInfo(std::string& line) {
	LightningEffect* l = TheShaderManager->Effects.Lightning;
	if (!l || !l->Enabled) return false;
	line = l->Describe();
	return true;
}

// ---- per frame ----

void LightningEffect::UpdateConstants() {
	const double now = TheFrameRateManager->Time;
	const float dt = lastTime < 0.0 ? 0.0f : std::clamp((float)(now - lastTime), 0.0f, 0.1f);
	lastTime = now;
	clock += dt;
	if (!kindsTried) LoadKinds();
	const bool exterior = TheShaderManager->GameState.isExterior;
	const bool yield = Settings.YieldToWeatherMods && WeatherHasOwnLightning();
	UpdateEngineFlash(!yield);

	// a forced strike (ForceStrike setting, the menu): one kind (or "random") straight ahead
	if (!pendingForceKind.empty()) {
		const std::string wanted = pendingForceKind;
		const float distance = pendingForceDistance > 0.0f ? pendingForceDistance : Settings.ForceDistance;
		pendingForceKind.clear(); pendingForceDistance = -1.0f;
		if (!Settings.ForceStrike.empty()) {
			char empty[1] = { 0 };
			TheSettingManager->SetSettingS("Shaders.Lightning.Main", "ForceStrike", empty);	// one-shot
			Settings.ForceStrike.clear();
		}
		if (exterior) {
			std::mt19937 rng((unsigned)(counter * 2654435761u + 12345u));
			const Kind* kind = Lower(wanted) == "random" ? PickKind((std::max)(Storminess(), 2), rng) : FindKind(wanted);
			if (!kind) Logger::Log("[ERROR] Lightning: ForceStrike '%s' names no kind", wanted.c_str());
			else StartStrike(kind, distance, (unsigned)(now * 1000.0) ^ (counter * 7919u));
		}
		else Logger::Log("Lightning: ForceStrike '%s' ignored: not outdoors", wanted.c_str());
	}

	// ForceStorm (testing): the storm look is forced (UpdateSettings) and a strike comes straight ahead every N seconds, nothing else
	const bool forcedStorm = Settings.ForceStorm > 0.0f;
	if (forcedStorm && exterior && !TheShaderManager->GameState.isUnderwater && !strike.live && clock >= nextForcedStorm) {
		nextForcedStorm = clock + Settings.ForceStorm;
		std::mt19937 rng((unsigned)(counter * 2654435761u + 777u));
		const Kind* kind = Lower(Settings.StormKind) == "random" ? PickKind(3, rng) : FindKind(Settings.StormKind);
		if (kind) StartStrike(kind, Settings.ForceDistance, (unsigned)(now * 1000.0) ^ (counter * 7919u));
	}
	if (!forcedStorm) nextForcedStorm = clock + 2.0f;

	// the random strikes of the weather
	const int storm = exterior && !yield && !forcedStorm && !TheShaderManager->GameState.isUnderwater ? Storminess() : 0;
	static const float perMinute[4] = { 0.0f, 1.5f, 5.0f, 12.0f };
	if (storm <= 0 || Settings.Rate <= 0.0f) {
		nextStrike = clock + 4.0f;		// a storm that starts waits a few seconds for its first strike
	}
	else if (!strike.live && clock >= nextStrike) {
		std::mt19937 rng((unsigned)((now * 1000.0) + counter * 977u));
		const Kind* kind = PickKind(storm, rng);
		StartStrike(kind, -1.0f, (unsigned)rng());
		const float mean = 60.0f / (perMinute[storm] * Settings.Rate);
		const float u = ((rng() & 0xFFFFFF) + 1) / 16777217.0f;
		nextStrike = clock + std::clamp(-logf(u) * mean, 1.5f, 240.0f);
	}
	if (!exterior && strike.live) strike.live = false;

	// thunder due
	for (Thunder& t : thunderQueue) if (!t.played && clock >= t.at) { t.played = true; PlayThunder(t); }
	thunderQueue.erase(std::remove_if(thunderQueue.begin(), thunderQueue.end(), [](const Thunder& t) { return t.played; }), thunderQueue.end());

	if (strike.live && holdLeft > 0.0f) { strike.start += dt; holdLeft -= dt; }	// HoldStroke: the timeline stands still
	UpdateTimeline();
	UpdateGlow(strike.live ? &strike : nullptr);

	// constants for the shader
	vertices.clear();
	Constants.Data = D3DXVECTOR4(0, 0, 0, 0);
	photoDraw = false;
	if (strike.live) {
		const D3DXVECTOR4 cam = TheRenderManager->CameraPosition;
		const Kind& k = *strike.kind;
		const float dist = strike.distanceM;
		const float skyDist = 0.12f + 0.88f / (1.0f + (dist / 3500.0f) * (dist / 3500.0f));
		// in the dark the eye adaptation lifts the picture, so the same flash blows out: cap it (full at day)
		const float day = std::clamp(TheShaderManager->ShaderConst.SunAmount.x, 0.0f, 1.0f);
		const float cap = Settings.NightFlashCap + (1.0f - Settings.NightFlashCap) * day;
		Constants.Data = D3DXVECTOR4(flashNow * Settings.LightStrength * cap, (float)strike.lightPts.size(), Settings.LightStrength, 0.0f);
		Constants.Colour = D3DXVECTOR4(strike.colour.x, strike.colour.y, strike.colour.z, Settings.Brightness);
		Constants.Sky = D3DXVECTOR4(0, 0, 1, (std::min)(flashNow * Settings.Brightness * k.skyShare * skyDist * 0.5f * cap, 0.45f));	// capped: a near strike must not wash the sky out
		{
			D3DXVECTOR3 d = strike.centre - D3DXVECTOR3(cam.x, cam.y, cam.z);
			if (D3DXVec3LengthSq(&d) > 1.0f) { D3DXVec3Normalize(&d, &d); Constants.Sky.x = d.x; Constants.Sky.y = d.y; Constants.Sky.z = d.z; }
		}
		Constants.Light = D3DXVECTOR4(k.lightRadiusM * kUnitsPerMetre, strike.channelLength, Settings.Thickness, Settings.ColourMode != 0 ? Settings.CoreTint : 0.0f);
		for (int i = 0; i < 17; i++) Constants.Points[i] = D3DXVECTOR4(0, 0, 0, 0);
		for (size_t i = 0; i < strike.lightPts.size() && i < 16; i++) {
			const D3DXVECTOR3 p = strike.lightPts[i] - D3DXVECTOR3(cam.x, cam.y, cam.z);
			Constants.Points[i] = D3DXVECTOR4(p.x, p.y, p.z, 1.0f);
		}
		// the ground impact: a bright patch while the return stroke is on
		if (strike.hasGround && k.groundHit) {
			const D3DXVECTOR3 p = strike.ground - D3DXVECTOR3(cam.x, cam.y, cam.z);
			Constants.Impact = D3DXVECTOR4(p.x, p.y, p.z, flashNow * 1.5f);
		}
		else Constants.Impact = D3DXVECTOR4(0, 0, 0, 0);
		if (strike.photo >= 0 && !photos.empty()) {
			Constants.Photo = D3DXVECTOR4(strike.axisStart, strike.axisEnd, strike.fadeLength, strike.axisU ? 1.0f : 0.0f);
			const PhotoBolt& pb = photos[(size_t)strike.photo];
			Constants.Photo2 = D3DXVECTOR4(pb.texW, pb.texH, Settings.HaloPx * Settings.Thickness, Settings.HaloGain);
			BuildPhotoQuad();
		}
		else BuildRibbons();
	}
}

// One upright quad per strike, turned about the vertical axis to face the camera. Vertex: position relative to the camera, (u, v), (brightness, reveal).
void LightningEffect::BuildPhotoQuad() {
	vertices.clear();
	photoDraw = false;
	if (!strike.live || strike.photo < 0 || boltNow < 0.004f) return;
	const PhotoBolt& b = photos[(size_t)strike.photo];
	const D3DXVECTOR4 camw = TheRenderManager->CameraPosition;
	const D3DXVECTOR3 cam(camw.x, camw.y, camw.z);
	const D3DXVECTOR3 right = RightOf(cam, strike.anchorWorld);
	const float haze = 1.0f - 0.55f * Clamp01(strike.distanceM / 9000.0f);
	const bool leaderOnly = (float)(clock - strike.start) < (strike.strokeAt.empty() ? strike.leader : strike.strokeAt[0]);
	const float bright = boltNow * haze * (leaderOnly ? 0.85f : 1.0f);
	const float reveal = growthNow;
	const float corner[4][2] = { { b.rect[0], b.rect[1] }, { b.rect[2], b.rect[1] }, { b.rect[2], b.rect[3] }, { b.rect[0], b.rect[3] } };
	Vertex v[4];
	for (int i = 0; i < 4; i++) {
		const D3DXVECTOR3 p = PhotoToWorld(strike, corner[i][0], corner[i][1], right) - cam;
		v[i].x = p.x; v[i].y = p.y; v[i].z = p.z;
		v[i].side = corner[i][0]; v[i].bright = corner[i][1]; v[i].halo = bright; v[i].pad = reveal;
	}
	vertices.push_back(v[0]); vertices.push_back(v[1]); vertices.push_back(v[2]);
	vertices.push_back(v[0]); vertices.push_back(v[2]); vertices.push_back(v[3]);
	photoDraw = true;
}

// Camera-facing ribbons (core + halo) along every path, grown along the leader, brightness by the timeline. Triangle lists, camera-relative.
void LightningEffect::BuildRibbons() {
	vertices.clear();
	if (!strike.live || boltNow < 0.004f || strike.paths.empty()) return;
	const D3DXVECTOR4 camw = TheRenderManager->CameraPosition;
	const D3DXVECTOR3 cam(camw.x, camw.y, camw.z);
	const D3DXVECTOR4 fwd4 = TheRenderManager->CameraForward;
	const D3DXVECTOR3 forward(fwd4.x, fwd4.y, fwd4.z);
	const float tanHalf = tanf(TheRenderManager->FOVData.w * 0.5f);
	const float pixel = 2.0f * tanHalf * TheShaderManager->ShaderConst.ReciprocalResolution.y;	// world size of one pixel per unit of depth
	const float thick = Settings.Thickness;
	const float corePx = (std::max)(1.7f * thick, 1.0f), haloPx = 7.0f * thick;	// pixel minimums (thickness 1 = 1.7 / 7); the core keeps a floor so thin bolts do not vanish or shimmer
	const float coreWorld = strike.kind->widthM * kUnitsPerMetre * thick;
	const float haze = 1.0f - 0.55f * Clamp01(strike.distanceM / 9000.0f);
	const bool leaderOnly = (float)(clock - strike.start) < (strike.strokeAt.empty() ? strike.leader : strike.strokeAt[0]);
	vertices.reserve(2048);

	for (const Path& path : strike.paths) {
		// how much of this path is drawn: growth runs top to bottom along the leader, then all of it
		float shown = 1.0f;
		if (leaderOnly || growthNow < 1.0f) shown = Clamp01((growthNow - path.startAt) / (std::max)(path.endAt - path.startAt, 0.02f));
		if (shown <= 0.0f) continue;
		const int n = (int)path.pts.size();
		float total = 0.0f;
		std::vector<float> acc((size_t)n, 0.0f);
		for (int i = 1; i < n; i++) { const D3DXVECTOR3 d = path.pts[i] - path.pts[i - 1]; total += D3DXVec3Length(&d); acc[(size_t)i] = total; }
		if (total < 1.0f) continue;
		const float limit = total * shown;
		// offsets at each point: perpendicular to the path and to the view, so adjacent quads share their edges
		struct Pt { D3DXVECTOR3 pos, side; float coreHalf, haloHalf, bright; };
		std::vector<Pt> pts;
		pts.reserve((size_t)n);
		for (int i = 0; i < n; i++) {
			float at = acc[(size_t)i];
			D3DXVECTOR3 p = path.pts[(size_t)i];
			if (at > limit) {		// the growing tip stops part-way along its segment
				if (i == 0) break;
				const float prev = acc[(size_t)i - 1];
				if (prev >= limit) break;
				p = path.pts[(size_t)i - 1] + (path.pts[(size_t)i] - path.pts[(size_t)i - 1]) * ((limit - prev) / (at - prev));
				at = limit;
			}
			const D3DXVECTOR3 a = path.pts[(size_t)(i > 0 ? i - 1 : i)], b = path.pts[(size_t)(i < n - 1 ? i + 1 : i)];
			D3DXVECTOR3 tangent = b - a;
			if (D3DXVec3LengthSq(&tangent) < 1e-4f) tangent = D3DXVECTOR3(0, 0, 1);
			D3DXVec3Normalize(&tangent, &tangent);
			const D3DXVECTOR3 rel = p - cam;
			const float depth = (std::max)(D3DXVec3Dot(&rel, &forward), 50.0f);
			D3DXVECTOR3 side;
			D3DXVec3Cross(&side, &tangent, &rel);
			if (D3DXVec3LengthSq(&side) < 1e-6f) D3DXVec3Cross(&side, &tangent, &forward);
			D3DXVec3Normalize(&side, &side);
			const float frac = at / total;
			const float width = path.width * (1.0f - 0.35f * frac);
			Pt q;
			q.pos = rel; q.side = side;
			q.coreHalf = (std::max)(coreWorld * width, corePx * pixel * depth) * 0.5f;
			q.haloHalf = (std::max)(coreWorld * width * strike.kind->halo, haloPx * pixel * depth) * 0.5f;
			q.bright = path.bright * (1.0f - 0.45f * frac) * haze * (leaderOnly ? 0.85f : 1.0f);
			pts.push_back(q);
			if (at >= limit) break;
		}
		for (size_t i = 0; i + 1 < pts.size(); i++) {
			for (int halo = 0; halo < 2; halo++) {
				const float h0 = halo ? pts[i].haloHalf : pts[i].coreHalf, h1 = halo ? pts[i + 1].haloHalf : pts[i + 1].coreHalf;
				const float b0 = pts[i].bright, b1 = pts[i + 1].bright;
				auto v = [&](const Pt& p, float h, float sideSign, float b) {
					Vertex out;
					out.x = p.pos.x + p.side.x * h * sideSign; out.y = p.pos.y + p.side.y * h * sideSign; out.z = p.pos.z + p.side.z * h * sideSign;
					out.side = sideSign; out.bright = b * boltNow; out.halo = (float)halo; out.pad = 0.0f;
					return out;
				};
				const Vertex a0 = v(pts[i], h0, -1.0f, b0), a1 = v(pts[i], h0, 1.0f, b0), c0 = v(pts[i + 1], h1, -1.0f, b1), c1 = v(pts[i + 1], h1, 1.0f, b1);
				vertices.push_back(a0); vertices.push_back(a1); vertices.push_back(c0);
				vertices.push_back(a1); vertices.push_back(c1); vertices.push_back(c0);
			}
		}
	}
}

// ---- drawing ----
// Two passes in the frame chain: Light (full screen: the strike's light on the scene and the sky flash), then Bolt (the ribbons, added with a
// depth test made by hand against TESR_DepthBuffer). Each only when it has something to show; otherwise the effect costs nothing.

void LightningEffect::Render(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget, IDirect3DSurface9* RenderedSurface, UINT techniqueIndex, bool ClearRenderTarget, IDirect3DSurface9* SourceBuffer) {
	if (!Enabled || !Effect) {
		if (engineFlashMuted) UpdateEngineFlash(false);		// switched off while ours muted the engine's flash
		renderTime = 0.0f;
		return;
	}
	if (!ShouldRender()) { renderTime = 0.0f; return; }
	const bool lightOn = flashNow > 0.004f && Settings.LightStrength > 0.0f;
	const bool boltOn = !vertices.empty() && Settings.Brightness > 0.0f && (!photoDraw || (strike.photo >= 0 && strike.photo < (int)photos.size() && photos[(size_t)strike.photo].texture));
	if (!lightOn && !boltOn) { renderTime = 0.0f; return; }

	auto timer = TimeLogger();
	GpuScope gpuScope(Device, Name);
	FrameChain& chain = TheShaderManager->Chain;
	const bool chained = chain.Owns(RenderTarget, RenderedSurface);

	auto run = [&](const char* technique, bool bolt) {
		if (bolt && photoDraw) technique = "Photo";
		D3DXHANDLE handle = Effect->GetTechniqueByName(technique);
		if (!handle) return;
		Effect->SetTechnique(handle);
		SetCT();
		IDirect3DSurface9* destination = chained ? chain.Output() : RenderTarget;
		if (chained && bolt) Device->StretchRect(TheTextureManager->RenderedSurface, NULL, destination, NULL, D3DTEXF_NONE);	// the ribbons are added over a copy
		Device->SetRenderTarget(0, destination);
		UINT passes = 0;
		if (SUCCEEDED(BeginEffect(&passes))) {
			Effect->BeginPass(0);
			if (chained) RebindSlotTextures();
			IDirect3DBaseTexture9* previous = nullptr;
			if (bolt && photoDraw) {		// the atlas on stage 3; whatever was there is put back afterwards
				Device->GetTexture(3, &previous);
				Device->SetTexture(3, photos[(size_t)strike.photo].texture);
			}
			if (bolt) {
				Device->SetFVF(kRibbonFVF);
				Device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, (UINT)vertices.size() / 3, vertices.data(), sizeof(Vertex));
				if (photoDraw) { Device->SetTexture(3, previous); if (previous) previous->Release(); }
				Device->SetStreamSource(0, TheShaderManager->FrameVertex, 0, sizeof(FrameVS));
				Device->SetFVF(FrameFVF);
			}
			else Device->DrawPrimitive(D3DPT_TRIANGLESTRIP, 0, 2);
			Effect->EndPass();
			EndEffect();
		}
		if (chained) chain.Commit();
		else if (RenderedSurface && RenderedSurface != RenderTarget) Device->StretchRect(RenderTarget, NULL, RenderedSurface, NULL, D3DTEXF_LINEAR);
	};
	if (lightOn) { GpuScope gpu(Device, "Lightning.Light"); run("Light", false); }
	if (boltOn) { GpuScope gpu(Device, "Lightning.Bolt"); run("Bolt", true); }
	Device->SetRenderTarget(0, RenderTarget);
	renderTime = timer.LogTime("EffectRecord::Render Lightning");
}

std::string LightningEffect::Describe() const {
	char text[220];
	if (strike.live && strike.kind)
		snprintf(text, sizeof(text), "Striking: %s at %.0f m (flash %.2f). Strikes so far: %u.", strike.kind->name.c_str(), strike.distanceM, flashNow, counter);
	else
		snprintf(text, sizeof(text), "No strike showing. Strikes so far: %u. %s", counter, kinds.empty() ? "No kinds loaded." : "");
	return text;
}
