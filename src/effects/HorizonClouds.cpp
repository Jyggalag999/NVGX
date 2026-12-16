// UNOFFICIAL: HorizonClouds, see HorizonClouds.h.
#include "HorizonClouds.h"
#include "../core/GpuProfiler.h"
#include "../core/WeatherClass.h"
#include "../core/Locations/LocationApply.h"
#include <fstream>
#include <map>

static const char* kSection = "Shaders.HorizonClouds.Main";
static const char* kDir = "Data\\Textures\\Effects\\HorizonClouds\\";

// ---- cloud presets ----
static const char* kPresetDir = "Data\\NVGX\\CloudPresets\\";
static std::string LowerText(const std::string& a) { std::string r = a; for (char& c : r) c = (char)tolower((unsigned char)c); return r; }
static std::string KeyId(const char* section, const char* key) { return LowerText(section) + "|" + LowerText(key); }

std::string HorizonCloudsEffect::PresetFolder() { return kPresetDir; }

std::string HorizonCloudsEffect::CleanPresetName(const std::string& name) {
	std::string r;
	for (char c : name) if (c >= 32 && !strchr("\\/:*?\"<>|", c)) r += c;
	r.erase(0, r.find_first_not_of(" ."));
	const size_t end = r.find_last_not_of(" .");
	r.erase(end == std::string::npos ? 0 : end + 1);
	if (r.size() > 60) r.resize(60);
	return r;
}

std::vector<std::string> HorizonCloudsEffect::PresetNames() {
	std::vector<std::string> out;
	WIN32_FIND_DATAA f;
	HANDLE h = FindFirstFileA((std::string(kPresetDir) + "*.ini").c_str(), &f);
	if (h == INVALID_HANDLE_VALUE) return out;
	do { std::string n = f.cFileName; if (n.size() > 4) out.push_back(n.substr(0, n.size() - 4)); } while (FindNextFileA(h, &f));
	FindClose(h);
	std::sort(out.begin(), out.end(), [](const std::string& a, const std::string& b) { return _stricmp(a.c_str(), b.c_str()) < 0; });
	return out;
}

bool HorizonCloudsEffect::LoadPresetFile(const std::string& name, PresetFile& out) {
	out = PresetFile();
	const std::string clean = CleanPresetName(name);
	if (clean.empty()) return false;
	Locations::IniFile ini;
	if (!ini.Load(std::string(kPresetDir) + clean + ".ini")) return false;
	out.name = clean;
	for (const Locations::IniFile::Section& sec : ini.sections) {
		if (_strnicmp(sec.name.c_str(), "Shaders.HorizonClouds.", 22)) continue;
		for (const Locations::IniFile::Entry& e : sec.entries) {
			const std::string id = KeyId(sec.name.c_str(), e.key.c_str());
			if (out.index.count(id)) continue;
			out.index[id] = out.rows.size();
			out.rows.push_back({ sec.name, e.key, e.value });
		}
	}
	return true;
}

bool HorizonCloudsEffect::SavePresetFile(const std::string& name, const std::vector<PresetRow>& rows, std::string& message) {
	const std::string clean = CleanPresetName(name);
	if (clean.empty()) { message = "That name cannot be a file name."; return false; }
	CreateDirectoryA("Data\\NVGX", nullptr);
	CreateDirectoryA(kPresetDir, nullptr);
	std::ofstream f(std::string(kPresetDir) + clean + ".ini", std::ios::binary | std::ios::trunc);
	if (!f) { message = "Could not write " + clean + ".ini."; return false; }
	f << "; NVGX cloud preset: " << clean << "\r\n; Pick it with CloudPreset = " << clean << " in [Shaders.HorizonClouds.Main] (the Clouds page, or any location or weather preset).\r\n";
	std::string last;
	for (const PresetRow& r : rows) {
		if (_stricmp(last.c_str(), r.section.c_str())) { f << "\r\n[" << r.section << "]\r\n"; last = r.section; }
		f << r.key << " = " << r.value << "\r\n";
	}
	message = "Saved " + clean + ".ini.";
	return true;
}

// One value of the active preset, changed from the menu: only that line of the file is rewritten (its comments stay).
bool HorizonCloudsEffect::SetPresetValue(const char* section, const char* key, const char* value) {
	const auto it = curPreset.index.find(KeyId(section, key));
	if (curPreset.name.empty() || it == curPreset.index.end()) return false;
	const std::string path = std::string(kPresetDir) + curPreset.name + ".ini";
	std::ifstream in(path, std::ios::binary);
	if (!in) return false;
	const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
	in.close();
	std::string out;
	bool inSection = false, done = false;
	for (size_t a = 0; a < text.size();) {
		size_t b = text.find('\n', a);
		b = b == std::string::npos ? text.size() : b + 1;
		std::string line = text.substr(a, b - a);
		a = b;
		const size_t first = line.find_first_not_of(" \t");
		if (first != std::string::npos && line[first] == '[') {
			const size_t end = line.find(']', first);
			inSection = end != std::string::npos && !_stricmp(line.substr(first + 1, end - first - 1).c_str(), section);
		}
		else if (!done && inSection && first != std::string::npos && line[first] != ';' && line[first] != '#') {
			const size_t eq = line.find('=');
			if (eq != std::string::npos) {
				std::string name = line.substr(first, eq - first);
				name.erase(name.find_last_not_of(" \t") + 1);
				if (!_stricmp(name.c_str(), key)) {
					const size_t tail = line.find_last_not_of("\r\n") + 1;
					line = name + " = " + value + line.substr(tail);
					done = true;
				}
			}
		}
		out += line;
	}
	if (!done) return false;
	std::ofstream f(path, std::ios::binary | std::ios::trunc);
	if (!f || !(f << out)) { Logger::Log("[ERROR] Clouds: could not write %s", path.c_str()); return false; }
	curPreset.rows[it->second].value = value;
	presetEdited = true;
	return true;
}

std::vector<std::string> HorizonCloudsEffect::LookKeys() {
	std::vector<std::string> k;
	for (const char* key : { "Breaks", "BreakSize", "CoverageSwing", "SwingHours", "AirDrift", "CoverageScale", "CoverageBias", "CoverageFloor", "CoverageChannel", "TypeBias", "Density", "AnvilBias", "Erosion", "EdgeSharpness", "StrayClouds", "CloudBase", "CloudTop",
		"AltoStrength", "AltoCoverage", "AltoAltitude", "AltoPatchSize", "AltoTexture", "CirrusStrength", "CirrusCoverage", "CirrusAltitude",
		"MidCoverage", "MidDensity", "MidBase", "MidTop" })
		k.push_back(std::string("Shaders.HorizonClouds.Main|") + key);
	for (const char* sec : { "Rain", "Snow" })
		for (const char* key : { "RainCover", "RainRadius", "RainType", "RainBaseDrop" })
			k.push_back(std::string("Shaders.HorizonClouds.") + sec + "|" + key);
	return k;
}

// True when a location or weather preset of the stack on screen (not the default preset) sets this key: it wins over a cloud preset.
static bool PresetOwnsKey(const char* section, const char* key) {
	if (!TheLocationManager) return false;
	const Locations::Resolution& r = TheLocationManager->GetStatus().Features[Locations::FeatureNVR];
	if (!r.valid) return false;
	for (const Locations::ResolvedValue& v : r.values)
		if (!_stricmp(v.key.c_str(), key) && !_stricmp(v.section.c_str(), section) && _stricmp(v.source.c_str(), r.defaultPreset.c_str())) return true;
	return false;
}

const std::string* HorizonCloudsEffect::PresetText(const PresetFile& p, const char* section, const char* key) const {
	if (p.name.empty()) return nullptr;
	const auto it = p.index.find(KeyId(section, key));
	if (it == p.index.end() || PresetOwnsKey(section, key)) return nullptr;
	return &p.rows[it->second].value;
}

namespace {
	struct OwnedKey { const char* section; const char* key; const char* value[2]; };	// Soft decks, Crisp cumulus
	const OwnedKey kOwned[] = {
		{ "Shaders.HorizonClouds.Main", "ScatterOctaves", { "1", "3" } },
		{ "Shaders.HorizonClouds.Main", "BackScatter", { "0", "0.2" } },
		{ "Shaders.HorizonClouds.Main", "EdgeSharpness", { "0", "0.6" } },
		{ "Shaders.HorizonClouds.Main", "Erosion", { "0.4", "0.55" } },
		{ "Shaders.HorizonClouds.Main", "HazeDistance", { "40000", "90000" } },
		{ "Shaders.HorizonClouds.Main", "StrayClouds", { "1", "0.15" } },
		{ "Shaders.HorizonClouds.Pleasant", "Maps", {
			"hz_scattered_cells_a,hz_scattered_cells_b,hz_scattered_cells_c,hz_scattered_cells_d,hz_sat_cumulus_a,hz_sat_cumulus_c,hz_streets_a,hz_streets_c",
			"hz_scattered_cells_a,hz_scattered_cells_b,hz_scattered_cells_c,hz_scattered_cells_d,hz_sat_cumulus_a,hz_sat_cumulus_c" } },
	};
}

const char* HorizonCloudsEffect::LookName(int look) {
	static const char* const names[kLookCount] = { "Soft decks", "Crisp cumulus", "Custom" };
	return names[std::clamp(look, 0, kLookCount - 1)];
}

const char* HorizonCloudsEffect::LookText(int look) {
	static const char* const text[kLookCount] = {
		"Broad, soft, wind-sheared decks with plenty of cover and the sky's colour soaked into them.\nSmooth edges, coarser detail noise, old single-bounce light (no physical-sky ambient).",
		"Lumpier, sharper-edged cumulus with more blue between them.\nMulti-bounce light, physical-sky ambient, finer detail noise, far clouds stay visible longer.",
		"The look owns nothing: every value comes from the cloud preset, location and weather presets and settings.\nDetail noise and physical-sky light as in Crisp cumulus." };
	return text[std::clamp(look, 0, kLookCount - 1)];
}

const char* HorizonCloudsEffect::LookValue(int look, const char* section, const char* key) {
	if (look < 0 || look > 1) return nullptr;
	for (const OwnedKey& o : kOwned)
		if (!_stricmp(o.key, key) && !_stricmp(o.section, section)) return o.value[look];
	return nullptr;
}

// A setting with the cloud preset layered in: settings file, then the preset's value, then (already in the setting) a location or weather
// preset's own value. While the preset changes the number slides from the old one to the new one.
float HorizonCloudsEffect::Val(const char* section, const char* key) {
	if (const char* owned = LookValue(activeLook, section, key)) return (float)atof(owned);
	const float base = TheSettingManager->GetSettingF(section, key);
	const std::string* a = PresetText(prevPreset, section, key);
	const std::string* b = PresetText(curPreset, section, key);
	if (!a && !b) return base;
	const float va = a ? (float)atof(a->c_str()) : base, vb = b ? (float)atof(b->c_str()) : base;
	return std::lerp(va, vb, presetFade);
}

std::string HorizonCloudsEffect::ValS(const char* section, const char* key) {
	if (const char* owned = LookValue(activeLook, section, key)) return owned;
	const std::string* p = PresetText(presetFade >= 0.5f ? curPreset : prevPreset, section, key);
	if (p) { std::string v = *p; if (v.size() >= 2 && v.front() == '"' && v.back() == '"') v = v.substr(1, v.size() - 2); return v; }
	char v[512] = {};
	TheSettingManager->GetSettingS(section, key, v, sizeof(v));
	return v[0] == '"' ? std::string() : std::string(v);
}

bool HorizonCloudsEffect::LiveValue(const char* section, const char* key, std::string& out) {
	const std::string* p = PresetText(curPreset, section, key);
	if (!p) return false;
	out = *p;
	return true;
}

void HorizonCloudsEffect::UpdateSettings() {
	const char* s = kSection;
	bool lookMayChange = false;
	// which cloud preset is asked for (empty / "none" = none): a change fades from the old look to the new one over 8 s
	{
		char v[512] = {};
		TheSettingManager->GetSettingS(s, "CloudPreset", v, sizeof(v));
		std::string want = v[0] == '"' ? std::string() : std::string(v);
		if (!_stricmp(want.c_str(), "none")) want.clear();
		// with the hold on a preset switch waits as a whole for a snap point (a loading screen, a wait, an edit in the menu)
		if (Settings.HoldUntilLoad && presetInit && !presetReload && !snapping) want = activePreset;
		lookMayChange = presetReload || !presetInit || snapping;
		if (presetReload || want != activePreset) {
			const bool instant = !presetInit || presetReload;
			prevPreset = instant ? PresetFile() : curPreset;
			curPreset = PresetFile();
			if (!want.empty() && !LoadPresetFile(want, curPreset)) Logger::Log("[ERROR] Clouds: cloud preset %s not found in %s", want.c_str(), kPresetDir);
			else if (!want.empty() && want != activePreset) Logger::Log("Clouds: cloud preset %s (%u values)", want.c_str(), (unsigned)curPreset.rows.size());
			activePreset = want;
			presetFade = instant ? 1.0f : 0.0f;
			presetReload = false;
			presetInit = true;
		}
	}
	auto F = [&](const char* key, float lo, float hi) { return std::clamp(Val(s, key), lo, hi); };
	auto I = [&](const char* key, int lo, int hi) { return std::clamp((int)floorf(Val(s, key) + 0.5f), lo, hi); };
	// the look first: the keys it owns are read through it below. A switch waits like a cloud preset's.
	wantLook = I("Look", 0, kLookCount - 1);
	if (activeLook < 0 || lookMayChange || !Settings.HoldUntilLoad) activeLook = wantLook;
	Settings.RenderScale = F("RenderScale", 0.25f, 1.0f);
	Settings.ReflectionMapSize = I("ReflectionMapSize", 0, 1024);
	Settings.CloudBase = F("CloudBase", 200.0f, 8000.0f);
	Settings.CloudTop = F("CloudTop", 400.0f, 12000.0f);
	Settings.MaxDistance = F("MaxDistance", 5000.0f, 150000.0f);
	Settings.HorizonStart = F("HorizonStart", 1000.0f, 100000.0f);
	Settings.ShapeSize = F("ShapeSize", 500.0f, 60000.0f);
	Settings.DetailSize = F("DetailSize", 50.0f, 10000.0f);
	Settings.CurlSize = F("CurlSize", 500.0f, 60000.0f);
	Settings.CurlStrength = F("CurlStrength", 0.0f, 2.0f);
	Settings.WeatherSize = F("WeatherSize", 8000.0f, 200000.0f);
	Settings.RegionSize = F("RegionSize", 10000.0f, 1000000.0f);
	Settings.TopSkew = F("TopSkew", 0.0f, 5000.0f);
	Settings.CoverageChannel = F("CoverageChannel", 0.0f, 1.0f);
	Settings.AnvilBias = F("AnvilBias", 0.0f, 1.0f);
	Settings.CoverageScale = F("CoverageScale", 0.0f, 3.0f);
	Settings.CoverageBias = F("CoverageBias", -1.0f, 1.0f);
	Settings.TypeBias = F("TypeBias", -1.0f, 1.0f);
	Settings.Density = F("Density", 0.05f, 5.0f);
	Settings.Precipitation = F("Precipitation", 0.0f, 1.0f);
	Settings.Absorption = F("Absorption", 0.001f, 0.5f);
	Settings.RainAbsorption = F("RainAbsorption", 0.0f, 5.0f);
	Settings.Forward = F("ForwardScattering", 0.0f, 0.95f);
	Settings.Powder = F("Powder", 0.0f, 1.0f);
	Settings.HistoryPad = F("HistoryPad", 0.0f, 3.0f);
	Settings.ConeRadius = F("ConeRadius", 0.0f, 1.5f);
	Settings.SunStrength = F("SunStrength", 0.0f, 50.0f);
	Settings.AmbientStrength = F("AmbientStrength", 0.0f, 10.0f);
	Settings.HazeDistance = F("HazeDistance", 1000.0f, 400000.0f);
	Settings.Brightness = F("Brightness", 0.0f, 5.0f);
	Settings.StepsUp = I("StepsUp", 8, 128);
	Settings.StepsHorizon = I("StepsHorizon", 8, 160);
	Settings.EmptyRun = I("EmptyRun", 1, 16);
	Settings.WindSpeed = F("WindSpeed", 0.0f, 20.0f);
	Settings.Evolution = F("Evolution", 0.0f, 50.0f);
	Settings.GameTime = TheSettingManager->GetSettingI(s, "GameTime") != 0;
	Settings.HoldUntilLoad = TheSettingManager->GetSettingI(s, "HoldUntilLoad") != 0;
	Settings.ChangeMinutes = F("ChangeMinutes", 1.0f, 30.0f);
	Settings.AltoStrength = F("AltoStrength", 0.0f, 2.0f);
	Settings.CirrusStrength = F("CirrusStrength", 0.0f, 2.0f);
	Settings.AltoAltitude = F("AltoAltitude", 3000.0f, 12000.0f);
	Settings.CirrusAltitude = F("CirrusAltitude", 5000.0f, 20000.0f);
	Settings.AltoSize = F("AltoSize", 2000.0f, 200000.0f);
	Settings.CirrusSize = F("CirrusSize", 2000.0f, 400000.0f);
	Settings.AltoDrift = F("AltoDrift", 0.0f, 2.0f);
	Settings.AltoCoverage = F("AltoCoverage", 0.0f, 1.0f);
	Settings.AltoPatchSize = F("AltoPatchSize", 3000.0f, 100000.0f);
	Settings.AltoTexture = ValS(s, "AltoTexture");
	Settings.CirrusCoverage = F("CirrusCoverage", 0.0f, 1.0f);
	Settings.Erosion = F("Erosion", 0.0f, 1.0f);
	Settings.EdgeSharpness = F("EdgeSharpness", 0.0f, 1.0f);
	Settings.EdgeDefinition = F("EdgeDefinition", 0.0f, 1.0f);
	Settings.MaxStep = F("MaxStep", 10.0f, 200.0f);
	Settings.StrayClouds = F("StrayClouds", 0.0f, 1.0f);
	Settings.SharpBias = F("SharpBias", 0.0f, 2.0f);
	Settings.SkipHidden = TheSettingManager->GetSettingI(s, "SkipHidden") != 0;
	Settings.SkipClearSky = TheSettingManager->GetSettingI(s, "SkipClearSky") != 0;
	Settings.LightWeatherReuse = TheSettingManager->GetSettingI(s, "LightWeatherReuse") != 0;
	Settings.DeepLightSamples = TheSettingManager->GetSettingI(s, "DeepLightSamples") != 0;
	Settings.SkipFarDetail = TheSettingManager->GetSettingI(s, "SkipFarDetail") != 0;
	Settings.EarlyRayEnd = TheSettingManager->GetSettingI(s, "EarlyRayEnd") != 0;
	Settings.Layers = TheSettingManager->GetSettingI(s, "Layers") != 0;
	Settings.MidCoverage = F("MidCoverage", 0.0f, 1.0f);
	Settings.MidDensity = F("MidDensity", 0.0f, 5.0f);
	Settings.MidBase = F("MidBase", 2000.0f, 9000.0f);
	Settings.MidTop = F("MidTop", 2200.0f, 10000.0f);
	Settings.CirrusDrift = F("CirrusDrift", 0.0f, 2.0f);
	Settings.CirrusStretch = F("CirrusStretch", 1.0f, 12.0f);
	Settings.AmbientTint = F("AmbientTint", 0.0f, 1.0f);
	Settings.ShadowFloor = F("ShadowFloor", 0.0f, 1.0f);
	Settings.ScatterOctaves = I("ScatterOctaves", 1, 4);
	Settings.OctaveAttenuation = F("OctaveAttenuation", 0.1f, 0.9f);
	Settings.OctavePhase = F("OctavePhase", 0.1f, 0.9f);
	Settings.BackScatter = F("BackScatter", 0.0f, 0.5f);
	Settings.GroundBounce = F("GroundBounce", 0.0f, 1.0f);
	Settings.TintR = F("TintR", 0.0f, 255.0f);
	Settings.TintG = F("TintG", 0.0f, 255.0f);
	Settings.TintB = F("TintB", 0.0f, 255.0f);
	Settings.ShadeTintR = F("ShadeTintR", 0.0f, 255.0f);
	Settings.ShadeTintG = F("ShadeTintG", 0.0f, 255.0f);
	Settings.ShadeTintB = F("ShadeTintB", 0.0f, 255.0f);
	Settings.TintStrength = F("TintStrength", 0.0f, 1.0f);
	Settings.ForceVariant = I("ForceVariant", -1, 64);
	Settings.CoverageFloor = F("CoverageFloor", 0.0f, 1.0f);
	Settings.Breaks = F("Breaks", 0.0f, 1.0f);
	Settings.BreakSize = F("BreakSize", 5000.0f, 100000.0f);
	Settings.CoverageSwing = F("CoverageSwing", 0.0f, 0.5f);
	Settings.SwingHours = F("SwingHours", 1.0f, 48.0f);
	Settings.AirDrift = F("AirDrift", 0.0f, 1.0f);
	auto text = [&](const char* section, const char* key) { return ValS(section, key); };
	Settings.WeatherMap = text(s, "WeatherMap");
	Settings.ForceClass = text(s, "ForceClass");
	// the five weather classes: their sections hold the map pool and the pushes
	static const char* const kClassSections[5] = { "Shaders.HorizonClouds.Pleasant", "Shaders.HorizonClouds.Cloudy", "Shaders.HorizonClouds.Rain", "Shaders.HorizonClouds.Snow", "Shaders.HorizonClouds.Clearing" };
	for (int i = 0; i < 5; i++) {
		const char* cs = kClassSections[i];
		ClassLook& k = Classes[i];
		k.maps.clear();
		const std::string list = text(cs, "Maps");
		for (size_t a = 0; a < list.size();) {
			size_t b = list.find(',', a);
			if (b == std::string::npos) b = list.size();
			std::string name = list.substr(a, b - a);
			name.erase(0, name.find_first_not_of(" \t"));
			name.erase(name.find_last_not_of(" \t") + 1);
			if (!name.empty()) k.maps.push_back(name);
			a = b + 1;
		}
		if (k.maps.empty()) k.maps.push_back("hz_scattered_cells_a");
		k.coverage = std::clamp(Val(cs, "Coverage"), -1.0f, 1.0f);
		k.type = std::clamp(Val(cs, "Type"), -1.0f, 1.0f);
		k.precip = std::clamp(Val(cs, "Precipitation"), 0.0f, 1.0f);
		k.channel = std::clamp(Val(cs, "Channel"), -1.0f, 1.0f);
		k.anvil = std::clamp(Val(cs, "Anvil"), 0.0f, 1.0f);
		k.density = std::clamp(Val(cs, "Density"), 0.1f, 4.0f);
		k.wind = std::clamp(Val(cs, "Wind"), 0.0f, 4.0f);
		k.alto = std::clamp(Val(cs, "Alto"), 0.0f, 4.0f);
		k.cirrus = std::clamp(Val(cs, "Cirrus"), 0.0f, 4.0f);
		k.erosion = std::clamp(Val(cs, "Erosion"), 0.0f, 3.0f);
		k.mid = std::clamp(Val(cs, "MidCoverage"), 0.0f, 1.0f);
		if (i == 4) k.hours = std::clamp(Val(cs, "Hours"), 0.0f, 24.0f);
		if (i == 2 || i == 3) {	// the rain cover follows the camera: Rain and Snow only
			k.rainCover = std::clamp(Val(cs, "RainCover"), 0.0f, 1.0f);
			k.rainRadius = std::clamp(Val(cs, "RainRadius"), 1000.0f, 40000.0f);
			k.rainType = std::clamp(Val(cs, "RainType"), 0.0f, 1.0f);
			k.rainDrop = std::clamp(Val(cs, "RainBaseDrop"), 0.0f, 1500.0f);
		}
	}
}

void HorizonCloudsEffect::RegisterConstants() {
	TheShaderManager->RegisterConstant("TESR_HZDLayer", &Constants.Layer);
	TheShaderManager->RegisterConstant("TESR_HZDNoise", &Constants.Shape);
	TheShaderManager->RegisterConstant("TESR_HZDWeather", &Constants.Weather);
	TheShaderManager->RegisterConstant("TESR_HZDLight", &Constants.Light);
	TheShaderManager->RegisterConstant("TESR_HZDMarch", &Constants.March);
	TheShaderManager->RegisterConstant("TESR_HZDWind", &Constants.Wind);
	TheShaderManager->RegisterConstant("TESR_HZDDir", &Constants.Dir);
	TheShaderManager->RegisterConstant("TESR_HZDColour", &Constants.Colour);
	TheShaderManager->RegisterConstant("TESR_HZDState", &Constants.State);
	TheShaderManager->RegisterConstant("TESR_HZDLayout", &Constants.Layout);
	TheShaderManager->RegisterConstant("TESR_HZDBlocks", &Constants.Blocks);
	TheShaderManager->RegisterConstant("TESR_HZDPrevViewProj", (D3DXVECTOR4*)&PrevViewProj);
	TheShaderManager->RegisterConstant("TESR_HZDHigh", &Constants.High);
	TheShaderManager->RegisterConstant("TESR_HZDHigh2", &Constants.High2);
	TheShaderManager->RegisterConstant("TESR_HZDRain", &Constants.Rain);
	TheShaderManager->RegisterConstant("TESR_HZDVary", &Constants.Vary);
	TheShaderManager->RegisterConstant("TESR_HZDDrift", &Constants.Drift);
	TheShaderManager->RegisterConstant("TESR_HZDFine", &Constants.Fine);
	TheShaderManager->RegisterConstant("TESR_HZDMid", &Constants.Mid);
	TheShaderManager->RegisterConstant("TESR_HZDPerf", &Constants.Perf);
	TheShaderManager->RegisterConstant("TESR_HZDMapA", &Constants.MapA);
	TheShaderManager->RegisterConstant("TESR_HZDMapB", &Constants.MapB);
	TheShaderManager->RegisterConstant("TESR_HZDExtra", &Constants.Extra);
	TheShaderManager->RegisterConstant("TESR_HZDMore", &Constants.More);
	TheShaderManager->RegisterConstant("TESR_HZDTone", &Constants.Tone);
	TheShaderManager->RegisterConstant("TESR_HZDScatter", &Constants.Scatter);
	TheShaderManager->RegisterConstant("TESR_HZDSkyTop", &Constants.SkyTop);
	TheShaderManager->RegisterConstant("TESR_HZDSkyLow", &Constants.SkyLow);
	TheShaderManager->RegisterConstant("TESR_HZDTint", &Constants.Tint);
	TheShaderManager->RegisterConstant("TESR_HZDTint2", &Constants.Tint2);
	TheShaderManager->RegisterConstant("TESR_HZDReflectInvVP", (D3DXVECTOR4*)&ReflectInvVP);
	TheShaderManager->RegisterConstant("TESR_HZDReflectVP", (D3DXVECTOR4*)&ReflectHistoryVP);
	TheShaderManager->RegisterConstant("TESR_HZDReflectData", &Constants.ReflectData);
	TheShaderManager->RegisterConstant("TESR_HZDSkyData", &Constants.SkyData);
}

// A weather map by file name (cached). The default map when it is missing.
IDirect3DBaseTexture9* HorizonCloudsEffect::MapTexture(const std::string& name) {
	auto found = mapCache.find(name);
	if (found != mapCache.end()) return found->second;
	std::string path = kDir + std::string("Weather\\") + name + ".dds";
	// the shipped maps are named hz_* (never the classic clouds' names): an old preset naming one without the prefix still finds it
	if (!std::ifstream(path, std::ios::binary).good() && name.rfind("hz_", 0) != 0)
		path = kDir + std::string("Weather\\hz_") + name + ".dds";
	if (!std::ifstream(path, std::ios::binary).good()) {
		Logger::Log("[ERROR] Clouds: weather map %s not found", path.c_str());
		path = std::string(kDir) + "Weather\\hz_scattered_cells_a.dds";
	}
	IDirect3DBaseTexture9* map = TheTextureManager->GetFileTexture(path.c_str(), TextureRecord::TextureRecordType::PlanarBuffer);
	mapCache[name] = map;
	return map;
}

// The weather's class: 0 pleasant, 1 cloudy, 2 rainy, 3 snow. A weather that rains is rainy whatever its type (CloudyWeather2 is typed
// Cloudy and rains); snow by the shared snow rule.
static UInt32 Mix(UInt32 a) { a ^= a >> 16; a *= 0x7feb352du; a ^= a >> 15; a *= 0x846ca68bu; a ^= a >> 16; return a; }

static int WeatherClassOf(TESWeather* weather) {
	if (!weather) return 0;
	if (WeatherClass::DetectionOn() && WeatherClass::SnowReason(weather)) return 3;
	if (WeatherClass::RainReason(weather)) return 2;
	switch (weather->GetWeatherType()) {
	case TESWeather::WeatherType::kType_Cloudy: return 1;
	case TESWeather::WeatherType::kType_Snow: return 3;
	default: return 0;
	}
}

// The look library: every weather gets a weather map from its class's pool (the same map every time for the same weather, picked by its
// form ID, or the ForceVariant entry) and the class's pushes on coverage, cloud type and precipitation. The classes are the sections
// Pleasant / Cloudy / Rain / Snow; ForceClass makes every weather use one. Rain builds storm clouds (precipitation 1: the shader fills
// the weather map's cells to cloud-top height and darkens them).
HorizonCloudsEffect::WeatherPick HorizonCloudsEffect::PickWeather(TESWeather* weather) {
	static const char* const names[5] = { "pleasant", "cloudy", "rain", "snow", "clearing" };
	const int own = WeatherClassOf(weather);
	int cls = own;
	const std::string& fc = Settings.ForceClass;
	for (int i = 0; i < 5; i++) if (!_stricmp(fc.c_str(), names[i])) cls = i;
	const ClassLook& k = Classes[cls];
	// after a rain the fair and cloudy classes lean toward the Clearing class by the clearing weight (ForceClass = clearing is all of it)
	const float cw = cls == 4 ? 1.0f : (cls == own && cls <= 1) ? clearW : 0.0f;
	const ClassLook& cl = Classes[4];
	const UInt32 id = weather ? weather->refID : 0;
	// by form ID and game day: the same weather gives the same sky all day, and a different one on another day. The turn and offset of
	// the map come from the same number, so even a repeated map looks new.
	const TimeGlobals* clock = TimeGlobals::Get();
	const UInt32 day = clock && clock->GameDaysPassed ? (UInt32)(std::max)(0.0f, clock->GameDaysPassed->data) : 0u;
	const UInt32 seed = Mix(id ^ Mix(day + 0x9e3779b9u));
	const ClassLook& pool = cw > 0.5f ? cl : k;
	const size_t n = pool.maps.size();
	const size_t at = Settings.ForceVariant >= 0 ? (size_t)Settings.ForceVariant % n : seed % n;
	WeatherPick p;
	p.map = pool.maps[at];
	p.key = Mix(seed + (UInt32)at);
	p.ox = (Mix(seed + 1) & 0xFFFF) / 65536.0f; p.oy = (Mix(seed + 2) & 0xFFFF) / 65536.0f;
	const float turn = (Mix(seed + 3) & 0xFFFF) / 65536.0f * 6.2831853f;
	p.cosR = cosf(turn); p.sinR = sinf(turn);
	p.coverage = k.coverage; p.type = k.type; p.precip = k.precip; p.channel = k.channel; p.anvil = k.anvil;
	p.density = k.density; p.wind = k.wind; p.alto = k.alto; p.cirrus = k.cirrus; p.erosion = k.erosion; p.mid = k.mid;
	p.rainCover = k.rainCover; p.rainRadius = k.rainRadius; p.rainType = k.rainType; p.rainDrop = k.rainDrop;
	p.cls = cls; p.weatherId = id;
	if (cw > 0.0f && cw < 1.0f) {
		p.coverage = std::lerp(p.coverage, cl.coverage, cw); p.type = std::lerp(p.type, cl.type, cw); p.precip = std::lerp(p.precip, cl.precip, cw);
		p.channel = std::lerp(p.channel, cl.channel, cw); p.anvil = std::lerp(p.anvil, cl.anvil, cw); p.density = std::lerp(p.density, cl.density, cw);
		p.erosion = std::lerp(p.erosion, cl.erosion, cw); p.wind = std::lerp(p.wind, cl.wind, cw); p.alto = std::lerp(p.alto, cl.alto, cw);
		p.cirrus = std::lerp(p.cirrus, cl.cirrus, cw); p.mid = std::lerp(p.mid, cl.mid, cw);
	}
	if (weather == (Tes && Tes->sky ? Tes->sky->firstWeather : nullptr)) {
		Current.cls = cls; Current.poolSize = (int)n; Current.variant = (int)at; Current.map = p.map;
		Current.clearing = cw;
		Current.forcedClass = cls != own || (!fc.empty() && fc != "auto");
		Current.forcedMap = Settings.ForceVariant >= 0;
	}
	return p;
}

std::vector<std::string> HorizonCloudsEffect::MapFiles(const char* folder) {
	std::vector<std::string> out;
	WIN32_FIND_DATAA f;
	HANDLE h = FindFirstFileA((std::string(kDir) + folder + "\\*.dds").c_str(), &f);
	if (h == INVALID_HANDLE_VALUE) return out;
	do { std::string n = f.cFileName; if (n.size() > 4) out.push_back(n.substr(0, n.size() - 4)); } while (FindNextFileA(h, &f));
	FindClose(h);
	std::sort(out.begin(), out.end());
	return out;
}

void HorizonCloudsEffect::RegisterTextures() {
	// RenderScale (read once, at start): the cloud buffer as a share of the screen size each way, 0.25 (quarter) to 1 (full).
	const float scale = std::clamp(Settings.RenderScale, 0.25f, 1.0f);
	bufferWidth = (std::max)(2u, (UINT)ceilf(TheRenderManager->width * scale));
	bufferHeight = (std::max)(2u, (UINT)ceilf(TheRenderManager->height * scale));
	TheTextureManager->InitTexture("NVGX_HZDHistory0", &Textures.HistoryTexture[0], &Textures.HistorySurface[0], bufferWidth, bufferHeight, D3DFMT_A16B16G16R16F);
	TheTextureManager->InitTexture("NVGX_HZDHistory1", &Textures.HistoryTexture[1], &Textures.HistorySurface[1], bufferWidth, bufferHeight, D3DFMT_A16B16G16R16F);
	Textures.HistoryRead = Textures.HistoryTexture[0];
	const UINT marchWidth = (bufferWidth + 3) / 4, marchHeight = (bufferHeight + 3) / 4;
	TheTextureManager->InitTexture("NVGX_HZDCurrent", &Textures.CurrentTexture, &Textures.CurrentSurface, marchWidth, marchHeight, D3DFMT_A16B16G16R16F);
	TheTextureManager->RegisterTexture("TESR_HZDCurrent", (IDirect3DBaseTexture9**)&Textures.CurrentTexture);
	Constants.Blocks.x = 1.0f / marchWidth;
	Constants.Blocks.y = 1.0f / marchHeight;
	D3DXMatrixIdentity(&lastViewProj);
	D3DXMatrixIdentity(&PrevViewProj);
	TheTextureManager->RegisterTexture("TESR_HZDHistory", (IDirect3DBaseTexture9**)&Textures.HistoryRead);
	Textures.Shape = TheTextureManager->GetFileTexture((std::string(kDir) + "Shape.dds").c_str(), TextureRecord::TextureRecordType::VolumeBuffer);
	Textures.DetailFine = TheTextureManager->GetFileTexture((std::string(kDir) + "Detail.dds").c_str(), TextureRecord::TextureRecordType::VolumeBuffer);
	Textures.DetailSoft = TheTextureManager->GetFileTexture((std::string(kDir) + "DetailSoft.dds").c_str(), TextureRecord::TextureRecordType::VolumeBuffer);
	if (!Textures.DetailSoft) Logger::Log("[ERROR] Clouds: %sDetailSoft.dds is missing, Soft decks uses Detail.dds", kDir);
	Textures.Detail = Textures.DetailFine;
	Textures.Curl = TheTextureManager->GetFileTexture((std::string(kDir) + "Curl.dds").c_str(), TextureRecord::TextureRecordType::PlanarBuffer);
	TheTextureManager->RegisterTexture("TESR_HZDShape", &Textures.Shape);
	TheTextureManager->RegisterTexture("TESR_HZDDetail", &Textures.Detail);
	TheTextureManager->RegisterTexture("TESR_HZDCurl", &Textures.Curl);
	Textures.WeatherA = Textures.WeatherB = MapTexture("hz_scattered_cells_a");
	TheTextureManager->RegisterTexture("TESR_HZDWeatherMap", &Textures.WeatherA);
	TheTextureManager->RegisterTexture("TESR_HZDWeatherMapB", &Textures.WeatherB);
	altoName = "alto_cells2";
	Textures.Alto = TheTextureManager->GetFileTexture((std::string(kDir) + "High\\alto_cells2.dds").c_str(), TextureRecord::TextureRecordType::PlanarBuffer);
	Textures.Cirrus = TheTextureManager->GetFileTexture((std::string(kDir) + "High\\wisps.dds").c_str(), TextureRecord::TextureRecordType::PlanarBuffer);
	TheTextureManager->RegisterTexture("TESR_HZDAlto", &Textures.Alto);
	TheTextureManager->RegisterTexture("TESR_HZDCirrus", &Textures.Cirrus);
	if (FAILED(TheRenderManager->device->CreateTexture(128, 128, 1, D3DUSAGE_DYNAMIC, D3DFMT_R32F, D3DPOOL_DEFAULT, &Textures.Sdf, nullptr))) {
		Textures.Sdf = nullptr;
		Logger::Log("[ERROR] Clouds: no distance texture, SkipClearSky stays off");
	}
	TheTextureManager->RegisterTexture("TESR_HZDSdf", (IDirect3DBaseTexture9**)&Textures.Sdf);
	Constants.Layout.x = 1.0f / bufferWidth;
	// The water reflection's sky map (technique 5): ReflectionMapSize x half that, refreshed 1 texel in 16 a frame.
	if (Settings.ReflectionMapSize >= 64) {
		const UINT w = (UINT)Settings.ReflectionMapSize, h = (std::max)(2u, w / 2);
		TheTextureManager->InitTexture("NVGX_HZDSkyMap", &Textures.SkyTexture, &Textures.SkySurface, w, h, D3DFMT_A16B16G16R16F);
		TheTextureManager->RegisterTexture("TESR_HZDSkyMap", (IDirect3DBaseTexture9**)&Textures.SkyTexture);
		Constants.SkyData = D3DXVECTOR4(0.0f, (float)w, (float)h, 1.0f);
		IDirect3D9* d3d = nullptr;
		if (SUCCEEDED(TheRenderManager->device->GetDirect3D(&d3d)) && d3d) {
			skyMapBlend = SUCCEEDED(d3d->CheckDeviceFormat(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, D3DFMT_X8R8G8B8, D3DUSAGE_RENDERTARGET | D3DUSAGE_QUERY_POSTPIXELSHADER_BLENDING, D3DRTYPE_TEXTURE, D3DFMT_A16B16G16R16F));
			d3d->Release();
		}
		Logger::Log("Clouds: water reflection sky map %ux%u, %.2f MB, blending %s", w, h, 8.0 * w * h / (1024.0 * 1024.0), skyMapBlend ? "on" : "off (replace)");
	}
	Constants.Layout.y = 1.0f / bufferHeight;
	Logger::Log("Clouds: the two cloud buffers take %.1f MB of video memory", 2.0 * 8.0 * bufferWidth * bufferHeight / (1024.0 * 1024.0));
	Logger::Log("Clouds: cloud buffer %ux%u (RenderScale %.2f); shape %s, detail %s, curl %s", bufferWidth, bufferHeight, scale,
		Textures.Shape ? "ok" : "MISSING", Textures.Detail ? "ok" : "MISSING", Textures.Curl ? "ok" : "MISSING");
}

// The Clearing class: the sky after rain. Counts game hours from the last time a weather that rains showed (a blend toward or from one counts);
// the weight is 1 right after the rain and eases to 0 over the Clearing class's Hours. Only fair and cloudy weather clear; snow does not start it.
// Nothing is saved: a loaded game starts with no clearing, and time moving backwards (a load) resets it.
void HorizonCloudsEffect::StepClearing() {
	float w = 0.0f;
	Sky* sky = Tes ? Tes->sky : nullptr;
	const TimeGlobals* clock = TimeGlobals::Get();
	if (sky && sky->firstWeather && clock && clock->GameDaysPassed) {
		const double hours = (double)clock->GameDaysPassed->data * 24.0;
		if (hours < lastRainEnd) lastRainEnd = -1e9;
		const bool blending = sky->secondWeather && sky->secondWeather != sky->firstWeather && sky->weatherPercent < 0.99f;
		const int a = WeatherClassOf(sky->firstWeather), b = blending ? WeatherClassOf(sky->secondWeather) : a;
		const float span = Classes[4].hours;
		if (a == 2 || b == 2) lastRainEnd = hours;
		else if (span > 0.0f && a <= 1) {
			const float t = std::clamp(1.0f - (float)((hours - lastRainEnd) / span), 0.0f, 1.0f);
			w = t * t * (3.0f - 2.0f * t);
		}
	}
	if (w > 0.0f && clearW <= 0.0f) Logger::Log("Clouds: clearing after rain starts (%.1f game hours)", Classes[4].hours);
	else if (w <= 0.0f && clearW > 0.0f) Logger::Log("Clouds: clearing after rain ends");
	clearW = w;
}

// The cover's swing over the day: a smooth 1D value noise of game hours (-1..1), one value every `period` hours, seeded by the weather's
// form ID so each weather swings its own way. Waiting and sleeping move it on; the same date gives the same value.
static float SwingNoise(UInt32 seed, double hours, float period) {
	const double at = hours / (std::max)(period, 1.0f);
	const double whole = floor(at);
	const float f = (float)(at - whole);
	auto v = [&](double i) { return (Mix(Mix(seed + 0x6a09e667u) ^ (UInt32)(long long)i) & 0xFFFF) / 65535.0f; };
	return std::lerp(v(whole), v(whole + 1.0), f * f * (3.0f - 2.0f * f)) * 2.0f - 1.0f;
}

// Snap points: a loading screen (seen, or its traces: another worldspace, in or out of an interior, a jump of a cell or more in one
// frame), a wait or sleep, a jump of the game clock, the first frame, and an edit in the NVGX menu. Cell changes while walking are not
// one. All reads: LoadingMenu's singleton pointer (0x11DA0C0) is alive only while the screen is up and frames may not reach us then,
// hence the traces.
bool HorizonCloudsEffect::FindSnap(double now) {
	const TimeGlobals* clock = TimeGlobals::Get();
	const double hours = clock && clock->GameDaysPassed ? (double)clock->GameDaysPassed->data * 24.0 : -1.0;
	const char* why = nullptr;
	if (*reinterpret_cast<void* const volatile*>(0x11DA0C0)) why = "a loading screen";
	TESObjectCELL* cell = Player ? Player->parentCell : nullptr;
	if (cell) {
		TESWorldSpace* world = Player->GetWorldSpace();
		const bool interior = cell->IsInterior();
		const float x = Player->pos.x, y = Player->pos.y;
		if (seenCell && cell != seenCell && (interior != seenInterior || world != seenWorld || hypotf(x - seenX, y - seenY) > 4096.0f)) why = "a loading screen";
		seenCell = cell; seenWorld = world; seenInterior = interior; seenX = x; seenY = y;
	}
	if (hours >= 0.0) {
		if (InterfaceManager->IsActive(Menu::MenuType::kMenuType_SleepWait)) {	// the hours pass inside the menu: snap when it closes
			if (waitFrom < 0.0) waitFrom = seenHours >= 0.0 ? seenHours : hours;
		}
		else if (waitFrom >= 0.0) {
			if (hours - waitFrom > 0.5) why = "a wait or sleep";
			waitFrom = -1.0;
		}
		else if (seenHours >= 0.0 && (hours - seenHours > 0.5 || hours - seenHours < -0.01)) why = "a jump of the game clock";
		seenHours = hours;
	}
	if (!haveShown && !why) why = "the first draw";
	if (why) {
		if (now > snapUntil) resetHistory = true;
		snapUntil = now + 2.0;	// weather and location presets settle for a moment after a load
		snapResets = true;
	}
	else if (TheSettingManager->SettingsChanged && TheGameMenuManager->Enabled) {	// editing in the menu: show it at once
		why = "a menu change";
		snapUntil = (std::max)(snapUntil, now + 0.25);
	}
	if (why) { snapWhy = why; snapHours = (std::max)(hours, 0.0); }
	const bool snap = now <= snapUntil;
	if (!snap && snapResets) { snapResets = false; resetHistory = true; }
	return snap;
}

// Every constant that changes what the clouds look like, in a fixed order. Kind: Ease = moves at most 1 / (ChangeMinutes * 60) of its
// range a second, and waits for a snap when it is more than kHoldThreshold of the range away; Hold = a pattern size or direction
// (easing it would slide the whole sky), only at a snap; Light = lighting, eased over 30 s.
void HorizonCloudsEffect::ApplyHold(bool snap, float dt) {
	const float kHoldThreshold = 0.35f;
	enum Kind { Ease, Hold, Light };
	ConstantsStruct& c = Constants;
	const struct { float* at; float range; Kind kind; } rows[] = {
		{ &c.Layer.x, 4000.0f, Ease }, { &c.Layer.y, 4000.0f, Ease }, { &c.Layer.z, 100000.0f, Ease }, { &c.Layer.w, 100000.0f, Ease },
		{ &c.Shape.x, 1.0f, Hold }, { &c.Shape.y, 1.0f, Hold }, { &c.Shape.z, 1.0f, Hold }, { &c.Shape.w, 2.0f, Ease },
		{ &c.Weather.x, 2.0f, Ease }, { &c.Weather.y, 1.0f, Ease }, { &c.Weather.z, 1.0f, Ease }, { &c.Weather.w, 1.0f, Hold },
		{ &c.Light.x, 0.1f, Light }, { &c.Light.y, 5.0f, Light }, { &c.Light.z, 1.0f, Light }, { &c.Light.w, 1.0f, Light },
		{ &c.Dir.x, 2.0f, Hold }, { &c.Dir.y, 2.0f, Hold }, { &c.Dir.z, 5000.0f, Ease },
		{ &c.Colour.x, 50.0f, Light }, { &c.Colour.y, 10.0f, Light }, { &c.Colour.z, 400000.0f, Light }, { &c.Colour.w, 2.0f, Ease },
		{ &c.High.x, 2.0f, Ease }, { &c.High.y, 2.0f, Ease }, { &c.High.z, 9000.0f, Ease }, { &c.High.w, 15000.0f, Ease },
		{ &c.State.x, 1.0f, Ease }, { &c.State.z, 1.5f, Light }, { &c.State.w, 5.0f, Light },
		{ &c.Vary.x, 1.0f, Ease }, { &c.Vary.y, 1.0f, Ease }, { &c.Vary.z, 1.0f, Hold }, { &c.Vary.w, 1.0f, Hold },
		{ &c.Extra.x, 1.0f, Hold }, { &c.Extra.y, 1.0f, Ease }, { &c.Extra.z, 1.0f, Ease }, { &c.Extra.w, 1.0f, Hold },
		{ &c.High2.x, 1.0f, Hold }, { &c.High2.y, 1.0f, Hold }, { &c.High2.z, 1.0f, Hold }, { &c.High2.w, 1.0f, Hold },
		{ &c.More.y, 1.0f, Ease }, { &c.More.z, 1.0f, Ease }, { &c.More.w, 1.0f, Ease }, { &c.Wind.w, 1.0f, Ease }, { &c.Tint2.w, 1.0f, Ease },
		{ &c.Mid.x, 1.0f, Ease }, { &c.Mid.y, 2.0f, Ease }, { &c.Mid.z, 4000.0f, Ease }, { &c.Mid.w, 4000.0f, Ease },
		{ &c.Rain.x, 1.0f, Ease }, { &c.Rain.y, 40000.0f, Ease }, { &c.Rain.z, 1.0f, Ease }, { &c.Rain.w, 1500.0f, Ease },
		{ &c.Tone.x, 1.0f, Light }, { &c.Tone.y, 1.0f, Light }, { &c.Tone.z, 1.0f, Light },
		{ &c.Scatter.y, 1.0f, Light }, { &c.Scatter.z, 1.0f, Light }, { &c.Scatter.w, 0.5f, Light },
		{ &c.Tint.x, 1.0f, Light }, { &c.Tint.y, 1.0f, Light }, { &c.Tint.z, 1.0f, Light }, { &c.Tint.w, 1.0f, Light },
		{ &c.Tint2.x, 1.0f, Light }, { &c.Tint2.y, 1.0f, Light }, { &c.Tint2.z, 1.0f, Light },
	};
	static_assert(_countof(rows) <= _countof(shown), "shown is too small");
	for (size_t i = 0; i < _countof(rows); i++) {
		const float live = *rows[i].at;
		float& s = shown[i];
		if (snap) s = live;
		else if (live != s) {
			const float away = fabsf(live - s);
			if (rows[i].kind == Hold) waiting = waiting || away > 0.05f * rows[i].range;	// a slight wind turn is not worth a notice
			else if (rows[i].kind == Ease && away > kHoldThreshold * rows[i].range) waiting = true;
			else {
				const float step = rows[i].range * dt / (rows[i].kind == Light ? 30.0f : Settings.ChangeMinutes * 60.0f);
				s = away <= step ? live : s + (live > s ? step : -step);
			}
		}
		*rows[i].at = s;
	}
	haveShown = true;
}

std::string HorizonCloudsEffect::HoldStatus() const {
	if (!Settings.HoldUntilLoad) return std::string();
	const int minutes = (int)(fmod(snapHours, 24.0) * 60.0);
	char text[200];
	snprintf(text, sizeof(text), "Held since %s at %02d:%02d (map %s) - %s", snapWhy, minutes / 60, minutes % 60, heldPick.map.c_str(),
		waiting ? "a bigger change is waiting for the next loading screen" : "small changes ease in, big ones at a loading screen");
	return text;
}

void HorizonCloudsEffect::UpdateConstants() {
	VolumetricCloudsEffect* old = TheShaderManager->Effects.VolumetricClouds;
	if (!loggedBoth && old && old->Enabled) {
		loggedBoth = true;
		Logger::Log("Clouds: the classic clouds are also on; the new Clouds draw, the classic ones skip.");
	}
	Sky* sky = Tes ? Tes->sky : nullptr;
	const double now = TheFrameRateManager->Time;
	const float dt = lastUpdateTime >= 0.0 ? (float)std::clamp(now - lastUpdateTime, 0.0, 0.25) : 0.0f;
	lastUpdateTime = now;
	const bool snap = FindSnap(now);
	waiting = false;
	const bool hold = Settings.HoldUntilLoad;
	snapping = snap;
	{	// the cloud preset: a new one is picked up here, and a change slides in over 8 s (the settings are re-read every frame while it does)
		char v[512] = {};
		TheSettingManager->GetSettingS(kSection, "CloudPreset", v, sizeof(v));
		std::string want = v[0] == '"' ? std::string() : std::string(v);
		if (!_stricmp(want.c_str(), "none")) want.clear();
		if (presetFade < 1.0f) presetFade = (std::min)(1.0f, presetFade + dt / 8.0f);
		// with the hold on there is no 8 s preset fade: a switch waits for a snap point and applies at once there
		const bool presetWaits = hold && presetInit && !snap && want != activePreset;
		if (hold && !snap && wantLook != activeLook) waiting = true;
		else if (wantLook != activeLook) presetReload = true;
		if (presetWaits) waiting = true;
		else if (hold && (presetFade < 1.0f || want != activePreset)) presetReload = true;
		if (presetFade < 1.0f || presetReload || presetEdited || (want != activePreset && !presetWaits)) UpdateSettings();
		presetEdited = false;
	}
	StepClearing();
	// the alto cell texture, loaded when the setting (or the cloud preset) names another one
	const std::string alto = Settings.AltoTexture.empty() ? std::string("alto_cells2") : Settings.AltoTexture;
	if (alto != altoName && (snap || !Settings.HoldUntilLoad)) {
		altoName = alto;
		std::string path = std::string(kDir) + "High\\" + alto + ".dds";
		if (!std::ifstream(path, std::ios::binary).good()) {
			Logger::Log("[ERROR] Clouds: alto texture %s not found", path.c_str());
			path = std::string(kDir) + "High\\alto_cells2.dds";
		}
		Textures.Alto = TheTextureManager->GetFileTexture(path.c_str(), TextureRecord::TextureRecordType::PlanarBuffer);
	}
	// Weather library: A is the weather being left, B the one now (the sky's blend runs A -> B). WeatherMap names one file to force it.
	float blend = 1.0f, biasA = 0.0f, biasB = 0.0f, typeA = 0.0f, typeB = 0.0f, precipA = 0.0f, precipB = 0.0f;
	float chA = 0.0f, chB = 0.0f, anvA = 0.0f, anvB = 0.0f, denA = 1.0f, denB = 1.0f, windA = 1.0f, windB = 1.0f, altoA = 1.0f, altoB = 1.0f, cirA = 1.0f, cirB = 1.0f, eroA = 1.0f, eroB = 1.0f, midA = 0.35f, midB = 0.35f;
	Constants.MapA = Constants.MapB = D3DXVECTOR4(0.0f, 0.0f, 1.0f, 0.0f);
	Constants.Rain = D3DXVECTOR4(0.0f, 8000.0f, 0.3f, 0.0f);
	const TimeGlobals* gameTime = TimeGlobals::Get();
	const double gameHours = gameTime && gameTime->GameDaysPassed ? (double)gameTime->GameDaysPassed->data * 24.0 : 0.0;
	float swing = 0.0f;		// CoverageSwing, ramped with the weather blend; not in rain or snow
	const bool forced = !Settings.WeatherMap.empty() && Settings.WeatherMap != "auto";
	if (!Settings.HoldUntilLoad) heldPick = WeatherPick();
	float livePrecip = -1.0f;	// the sky's own rain, for the light (the clouds' precipitation can be held)
	if (forced && !Settings.HoldUntilLoad) {
		// a preset (or the menu) that names a different map: the map shown fades into it over 8 s, like the sky's own weather change
		IDirect3DBaseTexture9* target = MapTexture(Settings.WeatherMap);
		if (forcedName != Settings.WeatherMap) {
			forcedFrom = Textures.WeatherB ? Textures.WeatherB : target;
			forcedFade = forcedName.empty() ? 1.0f : 0.0f;
			forcedName = Settings.WeatherMap;
		}
		forcedFade = (std::min)(1.0f, forcedFade + dt / 8.0f);
		Textures.WeatherB = target;
		Textures.WeatherA = forcedFade < 1.0f ? forcedFrom : target;
		Constants.MapA = Constants.MapB = D3DXVECTOR4(0.0f, 0.0f, 1.0f, 0.0f);
		blend = forcedFade;
		const UInt32 id = sky && sky->firstWeather ? sky->firstWeather->refID : 0;
		swing = SwingNoise(id, gameHours, Settings.SwingHours) * Settings.CoverageSwing;
	}
	else if (forced || (sky && sky->firstWeather)) {
		forcedName.clear();
		TESWeather* weather = sky ? sky->firstWeather : nullptr;
		WeatherPick now;
		if (forced) { now.map = Settings.WeatherMap; now.cls = -1; now.weatherId = weather ? weather->refID : 0; }
		else now = PickWeather(weather);
		bool blending = !forced && sky->secondWeather && sky->secondWeather != weather && sky->weatherPercent < 0.99f;
		WeatherPick before = blending ? PickWeather(sky->secondWeather) : now;
		if (weather) { const char* eid = ((TESForm*)weather)->GetEditorName(); Current.weather = eid ? eid : ""; }
		if (Settings.HoldUntilLoad) {
			// no A / B blend in view: one map is shown, the incoming weather's as of the last snap point. Another map or class waits.
			livePrecip = std::lerp(before.precip, now.precip, blending ? std::clamp(sky->weatherPercent, 0.0f, 1.0f) : 1.0f);
			if (snap || heldPick.map.empty()) heldPick = now;
			else if (now.map == heldPick.map && now.cls == heldPick.cls) {	// the pushes moved (clearing, a setting): ApplyHold eases them
				const WeatherPick kept = heldPick;
				heldPick = now;
				heldPick.key = kept.key; heldPick.ox = kept.ox; heldPick.oy = kept.oy; heldPick.cosR = kept.cosR; heldPick.sinR = kept.sinR; heldPick.weatherId = kept.weatherId;
			}
			else waiting = true;
			now = before = heldPick;
			blending = false;
			pickFade = 1.0f; shownPick = now;
		}
		Textures.WeatherB = MapTexture(now.map);
		Textures.WeatherA = blending ? MapTexture(before.map) : Textures.WeatherB;
		blend = blending ? std::clamp(sky->weatherPercent, 0.0f, 1.0f) : 1.0f;
		// a changed variant / class / pool (a setting, not the sky): the look shown fades into the new one over 8 s
		if (!blending) {
			if (!shownPick.map.empty() && shownPick.key != now.key && pickFade >= 1.0f) { fromPick = shownPick; fromMap = MapTexture(shownPick.map); pickFade = 0.0f; }
			if (pickFade < 1.0f) {
				pickFade = (std::min)(1.0f, pickFade + dt / 8.0f);
				before = fromPick; Textures.WeatherA = fromMap; blend = pickFade;
			}
		}
		else pickFade = 1.0f;
		shownPick = now;
		biasA = before.coverage; biasB = now.coverage; typeA = before.type; typeB = now.type; precipA = before.precip; precipB = now.precip;
		chA = before.channel; chB = now.channel; anvA = before.anvil; anvB = now.anvil; denA = before.density; denB = now.density;
		windA = before.wind; windB = now.wind; altoA = before.alto; altoB = now.alto; cirA = before.cirrus; cirB = now.cirrus; eroA = before.erosion; eroB = now.erosion; midA = before.mid; midB = now.mid;
		{	// the swing of the weather being left and of the one now, blended as their classes are
			const float sa = SwingNoise(before.weatherId, gameHours, Settings.SwingHours), sb = SwingNoise(now.weatherId, gameHours, Settings.SwingHours);
			const float wet = std::lerp(before.cls == 2 || before.cls == 3 ? 1.0f : 0.0f, now.cls == 2 || now.cls == 3 ? 1.0f : 0.0f, blend);
			swing = std::lerp(sa, sb, blend) * Settings.CoverageSwing * (1.0f - wet);
		}
		{	// the rain cover eases in and out with the weather blend; radius and type are weighted by each side's cover
			const float wa = before.rainCover * (1.0f - blend), wb = now.rainCover * blend, w = (std::max)(wa + wb, 1e-3f);
			Constants.Rain = D3DXVECTOR4(wa + wb, (before.rainRadius * wa + now.rainRadius * wb) / w, (before.rainType * wa + now.rainType * wb) / w,
				std::lerp(before.rainDrop * (before.rainCover > 0.0f), now.rainDrop * (now.rainCover > 0.0f), blend));
		}
		Constants.MapA = D3DXVECTOR4(before.ox, before.oy, before.cosR, before.sinR);
		Constants.MapB = D3DXVECTOR4(now.ox, now.oy, now.cosR, now.sinR);
		if (currentMapName != now.map) { currentMapName = now.map; Logger::Log("Clouds: weather %08X -> map %s (class %d)", weather ? weather->refID : 0, now.map.c_str(), now.cls); }
	}

	// Wind: the sky's own direction and speed (as VolumetricClouds), on the shared game-clock wind
	const float windSpeed = sky ? std::clamp(sky->windSpeed, 0.0f, 1.0f) : 0.2f;
	const float windAngle = sky ? sky->windDirection : 0.0f;
	const float speed = Settings.WindSpeed * std::lerp(windA, windB, blend) * (15.0f + 45.0f * windSpeed);	// metres per second
	bool cut = false;
	double moveX = 0.0, moveY = 0.0;
	windClock.Step(dt, windAngle, speed, Settings.Evolution, Settings.GameTime, cut, moveX, moveY);
	if (cut) resetHistory = true;
	Constants.Vary = D3DXVECTOR4(Settings.CoverageFloor, Settings.Breaks, Settings.BreakSize, Settings.AltoPatchSize);
	Constants.Tone = D3DXVECTOR4(Settings.AmbientTint, Settings.ShadowFloor, Settings.GroundBounce, Settings.MaxStep);
	if (!TheShaderManager->Shaders.Sky->PhysicalLight(Constants.SkyTop, Constants.SkyLow))
		Constants.SkyTop = Constants.SkyLow = D3DXVECTOR4(0.0f, 0.0f, 0.0f, 0.0f);
	// the look's detail noise and ambient: Soft decks keeps the 32-texel detail and the sky / horizon colours (no physical-sky share)
	Textures.Detail = activeLook == 0 && Textures.DetailSoft ? Textures.DetailSoft : Textures.DetailFine;
	Constants.SkyLow.w = activeLook == 0 && Textures.DetailSoft ? 32.0f : 64.0f;
	if (activeLook == 0) Constants.SkyTop.w = 0.0f;
	// the mid deck: the weather class's cover, scaled by MidCoverage against its default (0.35 = the classes as written)
	Constants.Mid = D3DXVECTOR4(Settings.Layers ? std::clamp(std::lerp(midA, midB, blend) * Settings.MidCoverage / 0.35f, 0.0f, 1.0f) : 0.0f,
		Settings.MidDensity, Settings.MidBase, (std::max)(Settings.MidTop, Settings.MidBase + 100.0f));
	Constants.Fine = D3DXVECTOR4(Settings.SharpBias, 0.0f, 0.0f, 0.0f);
	Constants.Scatter = D3DXVECTOR4((float)Settings.ScatterOctaves, Settings.OctaveAttenuation, Settings.OctavePhase, Settings.BackScatter);
	// the keys are sRGB 0-255, the shader multiplies them into linear light
	auto lin = [](float v) { const float c = v / 255.0f; return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f); };
	Constants.Tint = D3DXVECTOR4(lin(Settings.TintR), lin(Settings.TintG), lin(Settings.TintB), Settings.TintStrength);
	Constants.Tint2 = D3DXVECTOR4(lin(Settings.ShadeTintR), lin(Settings.ShadeTintG), lin(Settings.ShadeTintB), Settings.StrayClouds);
	Constants.Layer = D3DXVECTOR4(Settings.CloudBase, Settings.CloudTop, Settings.MaxDistance, Settings.HorizonStart);
	Constants.Shape = D3DXVECTOR4(Settings.ShapeSize, Settings.DetailSize, Settings.CurlSize, Settings.CurlStrength);
	Constants.Weather = D3DXVECTOR4(Settings.CoverageScale, Settings.CoverageBias + std::lerp(biasA, biasB, blend) + swing, Settings.TypeBias + std::lerp(typeA, typeB, blend), Settings.WeatherSize);
	Constants.Light = D3DXVECTOR4(Settings.Absorption, Settings.RainAbsorption, Settings.Forward, Settings.Powder);
	Constants.March = D3DXVECTOR4((float)Settings.StepsUp, (float)Settings.StepsHorizon, (float)(frame % 1024), (float)Settings.EmptyRun);
	Constants.Wind = D3DXVECTOR4((float)windClock.windX, (float)windClock.windY, (float)windClock.windZ,
		Settings.EdgeSharpness + Settings.EdgeDefinition * (1.0f - Settings.EdgeSharpness));	// EdgeDefinition closes the gap to 1
	Constants.Dir = D3DXVECTOR4(cosf(windAngle), sinf(windAngle), Settings.TopSkew, 0.0f);
	Constants.Colour = D3DXVECTOR4(Settings.SunStrength, Settings.AmbientStrength, Settings.HazeDistance, Settings.Density * std::lerp(denA, denB, blend));
	Constants.High = D3DXVECTOR4(Settings.AltoStrength * std::lerp(altoA, altoB, blend), Settings.CirrusStrength * std::lerp(cirA, cirB, blend), Settings.AltoAltitude, Settings.CirrusAltitude);
	VolumetricCloudsEffect* shared = TheShaderManager->Effects.VolumetricClouds;
	if (shared) {
		// the lightning glow state lives in VolumetricClouds (its constants are the ones SunShadows and the water read): with VolumetricClouds
		// off nobody updates it, so it is stepped from here
		Constants.More = D3DXVECTOR4(shared->Settings.GlowCap, std::clamp(Settings.AltoCoverage + 0.25f * (std::lerp(altoA, altoB, blend) - 1.0f), 0.0f, 1.0f),
			std::clamp(Settings.CirrusCoverage + 0.25f * (std::lerp(cirA, cirB, blend) - 1.0f), 0.0f, 1.0f),
				std::clamp(Settings.Erosion * std::lerp(eroA, eroB, blend), 0.0f, 1.0f));
	}
	Constants.Extra = D3DXVECTOR4(Settings.RegionSize, std::clamp(Settings.CoverageChannel + std::lerp(chA, chB, blend), 0.0f, 1.0f), std::clamp(Settings.AnvilBias + std::lerp(anvA, anvB, blend), 0.0f, 1.0f), Settings.CirrusStretch);
	Constants.High2 = D3DXVECTOR4(Settings.AltoSize, Settings.CirrusSize, Settings.AltoDrift, Settings.CirrusDrift);
	Constants.State = D3DXVECTOR4((std::max)(Settings.Precipitation, std::lerp(precipA, precipB, blend)), blend, Settings.ConeRadius, Settings.Brightness);

	const float rainTarget = livePrecip >= 0.0f ? (std::max)(Settings.Precipitation, livePrecip) : Constants.State.x;
	rainLight = snap || !Settings.HoldUntilLoad ? rainTarget : rainLight + std::clamp(rainTarget - rainLight, -dt / 30.0f, dt / 30.0f);
	if (snap) waiting = false;
	ApplyHold(snap || !Settings.HoldUntilLoad, dt);
	Constants.Dir.w = rainLight;	// the rain's darkening of the light (the shader's cover uses State.x)

	// the speed-ups. Clear-sky skip: only where nothing but the map can make cover (no rain, floor or rain cover, no A / B blend).
	// Cover is saturate(raw * scale + bias), so below -bias / scale there is none.
	bool clear = false;
	if (Settings.SkipClearSky && Constants.State.x <= 0.0f && Constants.Vary.x <= 0.0f && Constants.Rain.x <= 0.0f && Constants.State.y >= 0.999f && Constants.Weather.x > 0.0f) {
		const float threshold = floorf((-Constants.Weather.y / Constants.Weather.x - 0.01f) * 50.0f) / 50.0f;
		const std::string& map = heldPick.map.empty() ? currentMapName : heldPick.map;
		const std::string shownMap = !Settings.WeatherMap.empty() && Settings.WeatherMap != "auto" && !Settings.HoldUntilLoad ? Settings.WeatherMap : map;
		clear = threshold > 0.0f && UpdateSdf(shownMap, Constants.Extra.y, threshold);
	}
	Constants.Perf = D3DXVECTOR4(Settings.SkipHidden ? 1.0f : 0.0f, clear ? 1.0f : 0.0f, Settings.LightWeatherReuse ? 1.0f : 0.0f, Settings.DeepLightSamples ? 1.0f : 0.0f);
	Constants.Fine.y = Settings.SkipFarDetail ? 1.0f : 0.0f;
	Constants.Fine.z = Settings.EarlyRayEnd ? 0.02f : 0.01f;

	// VolumetricClouds skips its work while this is the renderer (on or off), so the constants others read are kept here: the cloud
	// base for the shadow lookups and lightning, the shadow strength (SunShadows, VolumetricLight) and the lightning glow.
	if (shared) {
		shared->Constants.Shape.x = Constants.Layer.x; shared->Constants.Shape.y = Constants.Layer.y - Constants.Layer.x;
		const bool shadows = shared->Settings.Shadows > 0.0f && ShouldRender();
		shared->Constants.Shadow = D3DXVECTOR4(shadows ? shared->ShadowStrength() : 0.0f, shared->Settings.ShadowRange, (float)shared->shadowMapSize, 0.0f);
		shared->UpdateLightningGlow(dt);
	}

	// the air-mass and break fields drift with a share of the wind (each wraps at its own tile, so the wrap never shows); with the
	// hold on the breaks move with the clouds' own wind, so they pass by instead of opening and closing in place
	const double breakShare = Settings.HoldUntilLoad ? 1.0 : 0.35;
	airX = fmod(airX + moveX * Settings.AirDrift, (double)(std::max)(Constants.Extra.x, 1.0f));
	airY = fmod(airY + moveY * Settings.AirDrift, (double)(std::max)(Constants.Extra.x, 1.0f));
	breakX = fmod(breakX + moveX * breakShare, (double)(std::max)(Constants.Vary.z, 1.0f));
	breakY = fmod(breakY + moveY * breakShare, (double)(std::max)(Constants.Vary.z, 1.0f));
	Constants.Drift = D3DXVECTOR4((float)airX, (float)airY, (float)breakX, (float)breakY);
}

// The distance field of a weather map (128 x 128, tiling): for each cell, the distance to the nearest cell that can hold cloud, as a
// share of the map's tile, less a margin, so a ray may jump that far and miss nothing.
bool HorizonCloudsEffect::UpdateSdf(const std::string& map, float channel, float threshold) {
	const int N = 128;
	if (!Textures.Sdf || map.empty()) return false;
	if (map == sdfMap && channel == sdfChannel && threshold == sdfThreshold) return true;
	auto found = coverGrids.find(map);
	if (found == coverGrids.end()) {
		CoverGrid grid;
		std::ifstream in(std::string(kDir) + "Weather\\" + map + ".dds", std::ios::binary);
		if (!in && map.rfind("hz_", 0) != 0) { in.clear(); in.open(std::string(kDir) + "Weather\\hz_" + map + ".dds", std::ios::binary); }	// as MapTexture
		unsigned char head[128] = {};
		if (in && in.read((char*)head, sizeof(head)) && !memcmp(head, "DDS ", 4)) {
			const unsigned height = *(const UInt32*)(head + 12), width = *(const UInt32*)(head + 16), bits = *(const UInt32*)(head + 88);
			if (bits == 32 && width >= N && height >= N && width <= 4096 && height <= 4096) {
				std::vector<unsigned char> pixels((size_t)width * height * 4);
				if (in.read((char*)pixels.data(), pixels.size())) {
					grid.r.assign(N * N, 0); grid.g.assign(N * N, 0);
					for (unsigned y = 0; y < height; y++)
						for (unsigned x = 0; x < width; x++) {
							const size_t at = (size_t)(y * N / height) * N + x * N / width, p = ((size_t)y * width + x) * 4;	// B G R A
							grid.r[at] = (std::max)(grid.r[at], pixels[p + 2]);
							grid.g[at] = (std::max)(grid.g[at], pixels[p + 1]);
						}
				}
			}
		}
		if (grid.r.empty()) Logger::Log("Clouds: %s: not a 32-bit weather map, no clear-sky skip with it", map.c_str());
		found = coverGrids.emplace(map, std::move(grid)).first;
	}
	const CoverGrid& grid = found->second;
	if (grid.r.empty()) return false;
	// two-pass distance transform on the wrapped grid (run twice so it crosses the edges); steps 1 and 1.414 cells
	std::vector<float> d(N * N);
	for (int i = 0; i < N * N; i++) d[i] = grid.r[i] + (grid.g[i] - grid.r[i]) * channel > threshold * 255.0f ? 0.0f : (float)N;
	auto at = [&](int x, int y) -> float& { return d[((y + N) % N) * N + (x + N) % N]; };
	for (int pass = 0; pass < 2; pass++) {
		for (int y = 0; y < N; y++)
			for (int x = 0; x < N; x++)
				at(x, y) = (std::min)({ at(x, y), at(x - 1, y) + 1.0f, at(x, y - 1) + 1.0f, at(x - 1, y - 1) + 1.414f, at(x + 1, y - 1) + 1.414f });
		for (int y = N - 1; y >= 0; y--)
			for (int x = N - 1; x >= 0; x--)
				at(x, y) = (std::min)({ at(x, y), at(x + 1, y) + 1.0f, at(x, y + 1) + 1.0f, at(x + 1, y + 1) + 1.414f, at(x - 1, y + 1) + 1.414f });
	}
	D3DLOCKED_RECT rect;
	if (FAILED(Textures.Sdf->LockRect(0, &rect, nullptr, D3DLOCK_DISCARD))) return false;
	// 0.92: the two-step distance runs long; 1.5 cells: the map is filtered and this texture is read unfiltered
	for (int y = 0; y < N; y++) {
		float* row = (float*)((BYTE*)rect.pBits + y * rect.Pitch);
		for (int x = 0; x < N; x++) row[x] = (std::max)(0.0f, d[y * N + x] * 0.92f - 1.5f) / N;
	}
	Textures.Sdf->UnlockRect(0);
	sdfMap = map; sdfChannel = channel; sdfThreshold = threshold;
	return true;
}

bool HorizonCloudsEffect::ShouldRender() {
	return !TheSettingManager->Original() && TheShaderManager->GameState.isExterior && !TheShaderManager->GameState.isUnderwater &&
		Textures.HistorySurface[0] && Textures.CurrentSurface && Textures.Shape && Textures.Detail && Textures.Curl && Textures.WeatherA && Textures.Alto && Textures.Cirrus;
}

// Cloud shadows: the sun's light under a cloud dims (SunShadows.fx.hlsl CloudShadowAt reads VolumetricClouds' TESR_CloudShadow map and
// constants). The strength, range and map are VolumetricClouds' settings (Shadows, ShadowRange, ShadowResolution); the map is drawn
// here from the same clouds the main view shows.
bool HorizonCloudsEffect::HasSkyMap() const {
	VolumetricCloudsEffect* shared = TheShaderManager->Effects.VolumetricClouds;
	return Textures.SkyTexture && Textures.SkySurface && Effect && RecentlyDrawn() && shared && shared->Settings.WaterReflections > 0.0f && skyMapTime >= 0.0;
}
bool HorizonCloudsEffect::RecentlyDrawn() const { return lastRenderTime >= 0.0 && TheFrameRateManager->Time - lastRenderTime < 0.25; }

void HorizonCloudsEffect::SetReflectionCamera(const D3DXMATRIX& invVP, float strength, float width, float height, float farDepth) {
	ReflectInvVP = invVP;
	ReflectHistoryVP = lastViewProj;
	Constants.SkyData.x = (Textures.SkySurface && skyMapTime >= 0.0 && TheFrameRateManager->Time - skyMapTime < 0.25) ? 1.0f : 0.0f;
	Constants.ReflectData = D3DXVECTOR4(strength, width, height, farDepth);
}

void HorizonCloudsEffect::RenderShadowMap(IDirect3DDevice9* Device) {
	VolumetricCloudsEffect* shared = TheShaderManager->Effects.VolumetricClouds;
	if (!shared || !Enabled || !Effect || !ShouldRender() || !shared->Textures.ShadowSurface || shared->Settings.Shadows <= 0.0f) return;
	const float strength = shared->ShadowStrength();
	shared->Constants.Shadow = D3DXVECTOR4(strength, shared->Settings.ShadowRange, (float)shared->shadowMapSize, 0.0f);
	if (strength <= 0.0f || shadowMapFrame == frame) return;
	GpuScope gpu(Device, "HZD.ShadowMap");
	TheShaderManager->RenderEffectToRT(shared->Textures.ShadowSurface, this, false, 3);
	shadowMapFrame = frame;
}

void HorizonCloudsEffect::RenderClouds(IDirect3DDevice9* Device, IDirect3DSurface9* RenderTarget,
	IDirect3DSurface9* RenderedSurface, IDirect3DSurface9* SourceSurface) {
	if (!Enabled || !Effect || !ShouldRender()) return;
	GpuScope gpuAll(Device, Name);
	// The cloud buffer (a quarter of the screen) is marched one pixel in 16 per frame, in a spread-out order, then rebuilt from last
	// frame's picture moved by the camera's turn. History starts over after a pause (indoors, a menu), a wind-clock cut or a switch-on.
	const D3DXMATRIX viewProj = TheRenderManager->ViewProjMatrix;
	const double now = TheFrameRateManager->Time;
	const bool continuous = lastRenderTime >= 0.0 && now - lastRenderTime < 0.25 && !resetHistory;
	static const float order[16][2] = { {0,0},{2,2},{2,0},{0,2},{1,1},{3,3},{3,1},{1,3},{1,0},{3,2},{3,0},{1,2},{0,1},{2,3},{2,1},{0,3} };
	PrevViewProj = continuous ? lastViewProj : viewProj;
	Constants.Layout.z = continuous ? 0.9f : 0.0f;
	Constants.Layout.w = Settings.HistoryPad;
	resetHistory = false;
	Constants.Blocks.z = order[frame % 16][0];
	Constants.Blocks.w = order[frame % 16][1];
	Constants.March.z = (float)((frame / 16) % 1024);	// a pixel's own update count: its jitter walks the golden-ratio sequence
	Textures.HistoryRead = Textures.HistoryTexture[read];
	{
		GpuScope gpu(Device, "HZD.March");
		TheShaderManager->RenderEffectToRT(Textures.CurrentSurface, this, false, 1);
	}
	{
		GpuScope gpu(Device, "HZD.Temporal");
		TheShaderManager->RenderEffectToRT(Textures.HistorySurface[1 - read], this, false, 2);
	}
	read = 1 - read;
	Textures.HistoryRead = Textures.HistoryTexture[read];
	// TESR_CloudHistory (GodRays and SunGlare: how much of the sun the clouds let through, in alpha) follows this cloud buffer
	if (VolumetricCloudsEffect* classic = TheShaderManager->Effects.VolumetricClouds) classic->Textures.HistoryRead = Textures.HistoryRead;
	Device->SetRenderTarget(0, RenderTarget);
	{
		GpuScope gpu(Device, "HZD.Composite");
		Render(Device, RenderTarget, RenderedSurface, 0, false, SourceSurface);
	}
	// The water reflection's sky map: one texel in 16 a frame (the main march's order), a whole redraw after a break. Only while
	// the reflection will use it (VolumetricClouds' WaterReflections > 0, outside).
	VolumetricCloudsEffect* shared = TheShaderManager->Effects.VolumetricClouds;
	if (Textures.SkySurface && shared && shared->Settings.WaterReflections > 0.0f) {
		GpuScope gpu(Device, "HZD.SkyMap");
		const bool whole = skyMapTime < 0.0 || now - skyMapTime >= 0.25;
		Constants.SkyData.w = whole ? 1.0f : 0.0f;
		TheShaderManager->RenderEffectToRT(Textures.SkySurface, this, false, (whole || !skyMapBlend) ? 6 : 5);
		skyMapTime = now;
		Device->SetRenderTarget(0, RenderTarget);
	}
	lastViewProj = viewProj;
	lastRenderTime = now;
	frame++;
}
