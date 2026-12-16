#include "MenuUI.h"
#include "MenuBackend.h"
#include "MenuTheme.h"
#include "MenuData.h"
#include "MenuWidgets.h"
#include "PresetsPage.h"
#include "LocationsWindow.h"
#include "../Locations/IniDocument.h"
#include "../OurFeatures.h"
#include "../../../lib/imgui/imgui.h"
#include <set>
#include <map>
#include <algorithm>
#include <cmath>

// The game headers define min/max macros.
#undef min
#undef max

using ConfigNode = MenuNode;
namespace NodeType = MenuNodeType;
using MenuWidgets::Tip;
using MenuWidgets::ToggleSwitch;

bool VolumetricCloudsSkyTexConflict();	// VolumetricClouds.cpp
std::vector<std::string> LightningKindNames();					// Lightning.cpp
void LightningStrikeNow(const std::string& kind, float metres);
bool LightningInfo(std::string& line);							// false when the effect is off

namespace {
	// ------------------------------------------------------------------ data

	struct Item {
		std::string		path;		// "Shaders.Bloom"
		std::string		name;		// "Bloom"
		bool			isShader;
		bool			isWeather;
	};

	struct Category {
		std::string			name;
		std::vector<Item>	items;
	};

	struct Cell {
		bool		present = false;
		ConfigNode	node;
		bool		hasDefault = false;
		bool		preset = false;	// value comes from the Performance preset: shown, not editable
		bool		inPreset = false;	// preset editor: the INI sets this key (else the row shows the value in the game now)
		std::string	live;			// preset editor: the value in the game now
		std::string	def;
		std::string	cloud;			// Clouds page: the cloud preset this value comes from ("" = the setting itself)
		bool				look = false;	// cloud holds the name of the Look that owns this value
		char		text[512] = {};	// edit buffer for string settings (long enough for a comma list)
	};

	// One table = sections that share the same keys, shown as one column per section.
	struct Table {
		std::string							title;
		std::vector<std::string>			cols;
		std::vector<std::string>			keys;
		std::vector<std::vector<Cell>>		rows;	// [key][col]
		bool								anyPreset = false;	// some value comes from the Performance preset: every value gets the badge slot
	};

	struct Model {
		std::string			path;
		std::string			description;
		bool				readOnly = false;
		std::vector<Table>	tables;
	};

	struct SearchEntry {
		std::string path;
		std::string blob;	// lower case names of everything below the item
	};

	constexpr const char* kPerformance = "@Performance";
	constexpr const char* kLocations = "@Locations";
	constexpr const char* kStyle = "@Style";
	constexpr const char* kSun = "@Sun";	// Sun page: the sun disk and god ray colour (Sky.Main SunDiskForce keys)
	constexpr const char* kKeybinds = "@Keybinds";
	constexpr const char* kFileKeys = "@FileKeys";	// preset editor: every key of the INI as text (add / remove any key)
	constexpr const char* kToggles = "OurFeatures.Main.Toggles";	// on/off keys without a section of their own: shown on their effect's page
	constexpr const char* kSkyColors = "@SkyColors";	// Sky colours page (Shaders.SkyColors: presets own the weather colours)
	constexpr const char* kWeather = "@Weather";	// Weather page; a "Weathers.<id>" selection shows on it too

	std::vector<Category>		gCategories;
	std::vector<SearchEntry>	gSearchIndex;
	std::vector<std::string>	gWeatherNames;		// the load order's weathers, read from game data on each open (not from the toml)
	bool						gBuilt = false;
	std::string					gSelected;
	std::string					gWeatherMsg;		// result of the last "Save NVR preset for this weather"
	std::string					gWeatherMsgFor;		// weather page it belongs to
	bool						gWeatherMsgError = false;
	std::string					gWeatherReturn;		// Weather page selection to go back to (set by its effect shortcuts)
	std::string					gWeatherShortcut;	// effect page the shortcut opened; it shows a Back button
	Model						gModel;
	Model						gWeatherSettings;	// Weather page, Settings tab (Main.Main.WeatherPresets)
	char						gWeatherFilter[64] = {};
	bool						gModelDirty = true;
	bool						gNeedLoad = false;
	char						gSearch[64] = {};
	std::string					gEditId;
	char						gEditBuf[64] = {};
	bool						gEditFocus = false;
	std::string					gFieldId;					// number box next to a slider being typed into
	char						gFieldBuf[64] = {};
	std::set<std::string>		gToggledShaders;			// toggled since the last save/revert
	std::map<std::string, bool>	gShaderEnabled;				// cached for the sidebar
	int							gShaderCacheAge = 1000;
	bool						gStockNow = false;			// Compat.OriginalBehaviour, refreshed with the shader cache

	struct ClickMemory { ImGuiID id = 0; double time = -10; float startValue = 0; } gClick;

	// Preset editor: the same sidebar and pages, reading and writing a preset INI instead of the settings (DrawPresetBody).
	Locations::IniDocument*		gPreset = nullptr;			// set only while the preset editor is being drawn
	const void*					gPresetDoc = nullptr;		// the file shown last
	std::string					gPresetSelected;			// its page (the settings window keeps its own gSelected)
	std::string					gPresetText;				// the INI text the model was built from
	std::string					gPresetForced;				// SelectPresetPage: the page to open the next file on
	bool						gModelIsPreset = false;
	char						gPresetSearch[64] = {};

	// ------------------------------------------------------------------ helpers

	std::string Lower(std::string s) {
		std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)tolower(c); });
		return s;
	}

	bool IsShaderPath(const std::string& p) { return p.compare(0, 8, "Shaders.") == 0; }
	bool IsWeatherPath(const std::string& p) { return p.compare(0, 9, "Weathers.") == 0; }

	// Interim slider range rule (ranges are not decided yet): everything about a slider's range is in this
	// one function so it can be swapped for the final rule. Typing a value (Ctrl+click or double click)
	// always allows any number.
	void GetSliderRange(const ConfigNode& node, const std::string& def, bool isInt, float& lo, float& hi) {
		const float d = (float)atof(def.empty() ? node.Value : def.c_str());
		const float m = std::max(isInt ? 10.0f : 1.0f, 3.0f * fabsf(d));
		lo = (d < 0.0f) ? -m : 0.0f;
		hi = m;
		// A range written in the description ("[-2.0-2.0] ..." or "[0.0-60.0] ...") wins over the guess.
		const size_t open = node.Description.find('[');
		if (open != std::string::npos) {
			const char* p = node.Description.c_str() + open + 1;
			char* end = nullptr;
			const float a = strtof(p, &end);
			if (end != p && *end == '-') {
				const char* q = end + 1;
				char* end2 = nullptr;
				const float b = strtof(q, &end2);
				if (end2 != q && *end2 == ']' && b > a) { lo = a; hi = b; }
			}
		}
		const float cur = (float)atof(node.Value); // never pin the slider if the value is already outside
		lo = std::min(lo, cur);
		hi = std::max(hi, cur);
	}

	bool GetDefaultValue(const ConfigNode& node, std::string& out, bool preset = false) { return Data().DefaultValue(node, preset, out); }

	bool IsChanged(const Cell& c) {
		if (gPreset) return c.present && c.inPreset;	// the dot marks what the preset sets
		if (!c.present || !c.hasDefault) return false;
		if (c.node.Type == NodeType::String) return c.def != c.node.Value;
		const double a = atof(c.node.Value), b = atof(c.def.c_str());
		return fabs(a - b) > 1e-5 * std::max(1.0, fabs(b));
	}

	bool ParseBool(const std::string& v) {
		const std::string l = Lower(v);
		return l == "true" || l == "yes" || l == "on" || atof(l.c_str()) != 0.0;
	}

	// The text a preset INI gets: bool true/false, int %d, float %.6g, text as it is.
	std::string PresetValue(unsigned type, const std::string& value) {
		char t[64];
		if (type == NodeType::Boolean) return ParseBool(value) ? "true" : "false";
		if (type == NodeType::Integer) snprintf(t, sizeof(t), "%d", (int)floor(atof(value.c_str()) + 0.5));
		else if (type == NodeType::Float) snprintf(t, sizeof(t), "%.6g", atof(value.c_str()));
		else return value;
		return t;
	}

	bool gCloudPresetEdited = false;	// a table wrote into the active cloud preset: its value list reads the file again

	// A cloud preset's keys override the settings, so the cell shows the preset's value while one does (and the setting again when it stops).
	void SyncCloudPreset(Cell& c) {
		if (gPreset || c.preset || !c.present || strncmp(c.node.Section, "Shaders.HorizonClouds.", 22)) return;
		std::string value, name;
		c.look = Data().CloudLookValue(c.node.Section, c.node.Key, value, name);
		if (c.look || Data().CloudPresetValue(c.node.Section, c.node.Key, value, name)) {
			if (c.node.Type == NodeType::Boolean) value = ParseBool(value) ? "1" : "0";
			c.cloud = name;
		}
		else {
			if (c.cloud.empty()) return;
			c.cloud.clear();
			MenuNode node;
			if (!Data().FillNode(node, c.node.Section, c.node.Key)) return;
			value = node.Value;
		}
		if (value == c.node.Value) return;
		strncpy(c.node.Value, value.c_str(), sizeof(c.node.Value) - 1);
		c.node.Value[sizeof(c.node.Value) - 1] = 0;
		strncpy(c.text, c.node.Value, sizeof(c.text) - 1);
	}

	// Writes a new value into the settings (preset editor: into the INI; a value of the active cloud preset: into its file). LoadSettings
	// runs once per frame afterwards (gNeedLoad).
	void Commit(Cell& c, const std::string& value) {
		if (c.look) return;	// set by the cloud look: pick Custom to change it
		ConfigNode n = c.node;
		strncpy(n.Value, value.c_str(), sizeof(n.Value) - 1);
		n.Value[sizeof(n.Value) - 1] = 0;
		if (gPreset) {
			gPreset->Set(n.Section, n.Key, PresetValue(n.Type, n.Value));
			c.inPreset = true;
			strcpy(c.node.Value, n.Value);
			strncpy(c.text, n.Value, sizeof(c.text) - 1);
			return;
		}
		if (!c.cloud.empty() && Data().SetCloudPresetValue(n.Section, n.Key, n.Value)) {
			strcpy(c.node.Value, n.Value);
			strncpy(c.text, n.Value, sizeof(c.text) - 1);
			gCloudPresetEdited = true;
			return;
		}
		bool live = false;	// a drag writes every tick: most numbers need no full reload
		if (c.preset) Data().SetPresetSetting(n);
		else if (!(live = Data().SetLiveSetting(n))) Data().SetSetting(n);
		if (!strcmp(n.Key, "Quality") || !strcmp(n.Key, "PerformancePreset")) gModelDirty = true; // some sections appear or hide with the quality level
		strcpy(c.node.Value, n.Value);
		strncpy(c.text, n.Value, sizeof(c.text) - 1);
		if (!live) gNeedLoad = true;
	}

	std::string FormatNumber(double v, bool isInt) {
		char buf[48];
		if (isInt) snprintf(buf, sizeof(buf), "%d", (int)floor(v + 0.5));
		else snprintf(buf, sizeof(buf), "%.6g", v);
		return buf;
	}

	bool IsShaderEnabledCached(const std::string& name) {
		auto it = gShaderEnabled.find(name);
		return it != gShaderEnabled.end() && it->second;
	}

	// The features we added are forced off by Compat.OriginalBehaviour: their switches show that instead of looking on.
	bool IsStockForced(const std::string& name) {
		static const char* const names[] = { "AmbientLight", "VolumetricLight", "HeatHaze", "VolumetricClouds", "HorizonClouds", "Sandstorm", "SnowLens", "Lightning", "BloodStains", "HandBlood", "ActorWetness", "Skin", "GrassLighting", "TAA", "SkyDither", "Aurora", "FantasySky", "SunGlare", "MeshBlend" };
		if (!gStockNow) return false;
		for (const char* n : names) if (name == n) return true;
		return false;
	}

	// What the sidebar and the page title call an effect (the toml names stay, so presets keep working).
	std::string DisplayName(const std::string& name) {
		if (name == "HorizonClouds") return "Clouds";
		if (name == "VolumetricClouds") return "Clouds (classic)";
		return name;
	}

	void RefreshShaderCache() {
		gShaderEnabled.clear();
		{ MenuNode m; gStockNow = Data().FillNode(m, "Main.Main.Compat", "OriginalBehaviour") && atoi(m.Value) != 0; }
		for (const Category& c : gCategories)
			if (c.name == "Shaders")
				for (const Item& i : c.items) gShaderEnabled[i.name] = Data().ShaderEnabled(i.name);
		gShaderCacheAge = 0;
	}

	void SwitchShader(const std::string& name) {
		Data().ToggleShader(name);
		if (!gToggledShaders.erase(name)) gToggledShaders.insert(name);
		gNeedLoad = true;
		RefreshShaderCache();
	}

	// ------------------------------------------------------------------ model building

	void FillDefaults(Table& t) {
		for (auto& row : t.rows)
			for (Cell& c : row)
				if (c.present) c.hasDefault = GetDefaultValue(c.node, c.def, c.preset);
	}

	Cell MakeCell(const MenuNode& node) {
		Cell cell;
		cell.present = true;
		cell.node = node;
		cell.preset = Data().IsPresetOverridden(cell.node.Section, cell.node.Key);
		if (gPreset) {
			cell.live = cell.node.Value;
			if (const std::string* v = gPreset->Get(cell.node.Section, cell.node.Key)) {
				cell.inPreset = true;
				const std::string shown = cell.node.Type == NodeType::Boolean ? std::string(ParseBool(*v) ? "1" : "0") : *v;
				strncpy(cell.node.Value, shown.c_str(), sizeof(cell.node.Value) - 1);
				cell.node.Value[sizeof(cell.node.Value) - 1] = 0;
			}
		}
		strncpy(cell.text, cell.node.Value, sizeof(cell.text) - 1);
		return cell;
	}

	// sections = (display name, full section path). Sections with identical keys share one table.
	void AddTables(Model& m, const std::vector<std::pair<std::string, std::string>>& sections) {
		struct Group { std::string sig; std::vector<std::string> names; std::vector<std::vector<MenuNode>> lists; };
		std::vector<Group> groups;

		for (const auto& [name, full] : sections) {
			std::vector<MenuNode> list;
			Data().MenuSettings(list, full);
			if (name == "Status") // the switch in the header replaces Status.Enabled
				list.erase(std::remove_if(list.begin(), list.end(), [](const ConfigNode& n) { return !strcmp(n.Key, "Enabled"); }), list.end());
#ifndef NVR_DEV
			list.erase(std::remove_if(list.begin(), list.end(), [](const ConfigNode& n) { return !strcmp(n.Key, "ForceRainy") || !strcmp(n.Key, "ForceSnowy") || !strcmp(n.Key, "TestScript"); }), list.end());	// dev-build settings
#endif
			if (list.empty()) continue;

			std::string sig;
			for (const ConfigNode& n : list) { sig += n.Key; sig += '|'; }
			auto g = std::find_if(groups.begin(), groups.end(), [&](const Group& x) { return x.sig == sig; });
			if (g == groups.end()) { groups.push_back({ sig, {}, {} }); g = groups.end() - 1; }
			g->names.push_back(name);
			g->lists.push_back(std::move(list));
		}

		for (Group& g : groups) {
			Table t;
			if (g.names.size() == 1) t.title = g.names[0];
			t.cols = g.names;
			for (const ConfigNode& n : g.lists[0]) t.keys.push_back(n.Key);
			t.rows.resize(t.keys.size());
			for (size_t k = 0; k < t.keys.size(); k++) {
				t.rows[k].resize(g.names.size());
				for (size_t c = 0; c < g.names.size(); c++) t.rows[k][c] = MakeCell(g.lists[c][k]);
			}
			FillDefaults(t);
			for (const auto& row : t.rows) for (const Cell& c : row) t.anyPreset = t.anyPreset || c.preset;
			m.tables.push_back(std::move(t));
		}
	}

	// Sandstorm page: the long Main table split into what each setting belongs to.
	void SplitSandstormTable(Model& m) {
		struct Group { const char* title; std::vector<const char*> keys; };
		static const Group groups[] = {
			{ "Wall (storm front)", { "Front", "FrontDistance", "FrontHeight", "WallDensity", "ForceFront" } },
			{ "Inside the storm", { "Visibility", "HeightFalloff", "Plumes", "PlumeScale", "Stretch", "Churn", "WindSpeed", "MinWindSpeed", "GustStrength", "GustPeriod",
				"DustColorR", "DustColorG", "DustColorB", "Warmth", "FogTint", "MaxSaturation",
				"SunDim", "SunScattering", "Brightness", "GradeInStorm", "LightScattering", "LampBeams", "DryLightning", "FadeSpeed" } },
			{ "Ground", { "GroundSand" } },
		};
		if (m.tables.size() != 1 || m.tables[0].cols.size() != 1) return;
		const Table main = m.tables[0];
		std::vector<bool> used(main.keys.size(), false);
		std::vector<Table> split;
		auto add = [&](Table& t, size_t k) { t.keys.push_back(main.keys[k]); t.rows.push_back(main.rows[k]); used[k] = true; };
		auto start = [&](const char* title) { Table t; t.title = title; t.cols = main.cols; t.anyPreset = main.anyPreset; return t; };
		for (const Group& g : groups) {
			Table t = start(g.title);
			for (const char* key : g.keys)
				for (size_t k = 0; k < main.keys.size(); k++) if (!used[k] && main.keys[k] == key) add(t, k);
			if (!t.keys.empty()) split.push_back(std::move(t));
		}
		Table rest = start("Detail, speed and testing");
		for (size_t k = 0; k < main.keys.size(); k++) if (!used[k]) add(rest, k);
		if (!rest.keys.empty()) split.push_back(std::move(rest));
		m.tables = std::move(split);
	}

	// Clouds page: Main split into the groups General, Shape, Lighting, High layers, Weather & variants, Performance; the four weather
	// classes sit side by side in one table; Extras (shadows, water reflection, lightning glow) come from the classic clouds' section,
	// which they share.
	void SplitCloudsTable(Model& m) {
		struct Group { const char* title; std::vector<const char*> keys; };
		static const Group groups[] = {
			{ "General", { "Look", "Density", "Brightness", "WindSpeed", "Evolution", "HoldUntilLoad", "ChangeMinutes", "GameTime" } },
			{ "Shape", { "CloudBase", "CloudTop", "ShapeSize", "SharpBias", "DetailSize", "Erosion", "EdgeSharpness", "EdgeDefinition", "StrayClouds", "CurlSize", "CurlStrength", "TopSkew", "AnvilBias", "CoverageChannel" } },
			{ "Lighting", { "SunStrength", "AmbientStrength", "AmbientTint", "GroundBounce", "ShadowFloor", "TintStrength", "TintR", "TintG", "TintB", "ShadeTintR", "ShadeTintG", "ShadeTintB", "Absorption", "RainAbsorption", "ForwardScattering", "BackScatter", "ScatterOctaves", "OctaveAttenuation", "OctavePhase", "Powder", "ConeRadius", "HazeDistance" } },
			{ "High layers", { "Layers", "MidCoverage", "MidDensity", "MidBase", "MidTop", "AltoStrength", "AltoCoverage", "AltoTexture", "AltoPatchSize", "AltoAltitude", "AltoSize", "AltoDrift", "CirrusStrength", "CirrusCoverage", "CirrusAltitude", "CirrusSize", "CirrusStretch", "CirrusDrift" } },
			{ "Weather and variants (the class tables are below)", { "CloudPreset", "ForceClass", "ForceVariant", "WeatherMap", "WeatherSize", "RegionSize", "CoverageScale", "CoverageBias", "CoverageFloor", "Breaks", "BreakSize", "CoverageSwing", "SwingHours", "AirDrift", "TypeBias", "Precipitation" } },
			{ "Performance", { "RenderScale", "StepsUp", "StepsHorizon", "MaxStep", "EmptyRun", "MaxDistance", "HorizonStart", "HistoryPad", "SkipHidden", "SkipClearSky", "LightWeatherReuse", "DeepLightSamples", "SkipFarDetail", "EarlyRayEnd" } },
		};
		if (m.tables.empty() || m.tables[0].cols.size() != 1) return;
		const Table main = m.tables[0];
		std::vector<bool> used(main.keys.size(), false);
		if (!gPreset) for (size_t k = 0; k < main.keys.size(); k++) if (main.keys[k] == "Look") used[k] = true;	// its slider is at the top (DrawCloudsTools)
		std::vector<Table> split;
		auto start = [&](const char* title) { Table t; t.title = title; t.cols = main.cols; t.anyPreset = main.anyPreset; return t; };
		for (const Group& g : groups) {
			Table t = start(g.title);
			for (const char* key : g.keys)
				for (size_t k = 0; k < main.keys.size(); k++) if (!used[k] && main.keys[k] == key) { t.keys.push_back(main.keys[k]); t.rows.push_back(main.rows[k]); used[k] = true; }
			if (!t.keys.empty()) split.push_back(std::move(t));
		}
		Table rest = start("Other");
		for (size_t k = 0; k < main.keys.size(); k++) if (!used[k]) { rest.keys.push_back(main.keys[k]); rest.rows.push_back(main.rows[k]); }
		if (!rest.keys.empty()) split.push_back(std::move(rest));
		for (size_t i = 1; i < m.tables.size(); i++) {	// the class tables: Pleasant, Cloudy, Rain, Snow in one
			if (m.tables[i].title.empty()) m.tables[i].title = "Weather classes: the look of each (Maps = the variants it picks from)";
			split.push_back(std::move(m.tables[i]));
		}
		Table extras = start("Extras: cloud shadows, water reflection, lightning glow (shared with Clouds (classic))");
		extras.cols = { "Main" };
		for (const char* key : { "Shadows", "ShadowRange", "WaterReflections", "GlowCap" }) {
			MenuNode node;
			if (!Data().FillNode(node, "Shaders.VolumetricClouds.Main", key)) continue;
			extras.keys.push_back(key);
			extras.rows.push_back({ MakeCell(node) });
		}
		if (!extras.keys.empty()) { FillDefaults(extras); for (const auto& row : extras.rows) for (const Cell& c : row) extras.anyPreset = extras.anyPreset || c.preset; split.push_back(std::move(extras)); }
		m.tables = std::move(split);
	}

	// The switches of features that have no section of their own, on the page of the effect they belong to.
	void AddToggleTable(Model& m, const std::string& path) {
		Table t;
		t.title = "Switches";
		t.cols = { "Switches" };
		int n;
		const OurFeatures::Feature* f = OurFeatures::Table(n);
		for (int i = 0; i < n; i++) {
			const OurFeatures::KeyRef& k = f[i].keys[0];
			if (path != f[i].page || strcmp(k.section, kToggles)) continue;
			MenuNode node;
			if (!Data().FillNode(node, k.section, k.key)) continue;
			t.keys.push_back(node.Key);
			t.rows.push_back({ MakeCell(node) });
		}
		if (t.keys.empty()) return;
		FillDefaults(t);
		for (const auto& row : t.rows) for (const Cell& c : row) t.anyPreset = t.anyPreset || c.preset;
		m.tables.insert(m.tables.begin(), std::move(t));
	}

	void BuildItemModel(const std::string& path) {
		gModel = Model();
		gModel.path = path;
		gModel.readOnly = IsWeatherPath(path);

		std::vector<std::string> sections;
		Data().MenuSections(sections, path.c_str());
		std::vector<std::pair<std::string, std::string>> secs;
		for (const std::string& s : sections) {
			if (path == "Shaders.Lightning" && s == "Colour") continue;	// its own block (DrawLightningColours)
			secs.push_back({ s, path + "." + s });
		}
		AddTables(gModel, secs);
		if (path == "Shaders.Sandstorm") SplitSandstormTable(gModel);
		if (path == "Shaders.HorizonClouds") SplitCloudsTable(gModel);
		AddToggleTable(gModel, path);

		if (IsShaderPath(path)) {
			ConfigNode status;
			if (Data().FillNode(status, path + ".Status", "Enabled")) gModel.description = status.Description;
		}
		gModelDirty = false;
	}

	void BuildPerformanceModel() {
		gModel = Model();
		gModel.path = kPerformance;
		AddTables(gModel, { { "Switches", "Main.Main.Performance" }, { "Occlusion culling", "Main.Main.Occlusion" }, { "Profiler and benchmark", "Main.Main.Profiler" }, { "Debug", "Main.Develop.Main" } });
		gModelDirty = false;
	}

	void BuildLocationsModel() {
		gModel = Model();
		gModel.path = kLocations;
		AddTables(gModel, { { "Settings", "Main.Main.Locations" } });
		gModelDirty = false;
	}

	void BuildWeatherSettingsModel() {
		gWeatherSettings = Model();
		gWeatherSettings.path = kWeather;
		AddTables(gWeatherSettings, { { "Weather presets", "Main.Main.WeatherPresets" } });
	}

	void BuildSidebar() {
		gCategories.clear();
		gSearchIndex.clear();
		Data().MenuSections(gWeatherNames, "Weathers");

		std::vector<std::string> top;
		Data().MenuSections(top, nullptr);
		for (const std::string& cat : top) {
			Category c;
			c.name = cat;
			std::vector<std::string> items;
			Data().MenuSections(items, cat.c_str());
			for (const std::string& i : items) {
				if (cat == "Shaders" && i == "SkyColors") { c.items.push_back({ kSkyColors, i, false, false }); continue; }	// its own page, no effect to switch
				c.items.push_back({ cat + "." + i, i, cat == "Shaders" && i != "StormAudio" && i != "SandAccumulation", cat == "Weathers" });	// no effect of their own to switch (sound only; sand is drawn by SnowAccumulation)
			}
			gCategories.push_back(std::move(c));
		}

		// The toml category OurFeatures only holds switches shown on their effects' pages: no sidebar entry.
		gCategories.erase(std::remove_if(gCategories.begin(), gCategories.end(), [](const Category& c) { return c.name == "OurFeatures"; }), gCategories.end());

		// Search index over the defaults (names only, no value lookups).
		std::vector<std::pair<std::string, std::string>> idx;
		Data().SearchIndex(idx);
		for (auto& e : idx) {
			if (e.first.compare(0, 11, "OurFeatures") == 0) continue;
			gSearchIndex.push_back({ e.first == "Shaders.SkyColors" ? std::string(kSkyColors) : e.first, e.second });
		}
		{
			int n;
			const OurFeatures::Feature* f = OurFeatures::Table(n);
			for (int i = 0; i < n; i++)
				for (SearchEntry& s : gSearchIndex)
					if (s.path == f[i].page) s.blob += "|" + Lower(f[i].name) + "|" + Lower(f[i].keys[0].key);
		}

		RefreshShaderCache();
		gBuilt = true;
	}

	void StopRebind();

	void Select(const std::string& path) {
		if (gSelected == path) return;
		StopRebind();
		gSelected = path;
		gModelDirty = true;
		gEditId.clear();
	}

	// ------------------------------------------------------------------ widgets

	float NumberTextWidth() { return ImGui::CalcTextSize("-00000.000").x + ImGui::GetStyle().FramePadding.x * 2.0f; }	// value box incl. its frame

	// Number editing by typing: Ctrl+click on a slider (ImGui) or double click (here).
	bool DrawNumber(Cell& c, const std::string& id, float width) {
		const bool isInt = c.node.Type == NodeType::Integer;
		bool changed = false;
		ImGui::SetNextItemWidth(width);

		if (gEditId == id) {
			if (gEditFocus) { ImGui::SetKeyboardFocusHere(); gEditFocus = false; }
			const bool enter = ImGui::InputText("##edit", gEditBuf, sizeof(gEditBuf),
				ImGuiInputTextFlags_CharsDecimal | ImGuiInputTextFlags_AutoSelectAll | ImGuiInputTextFlags_EnterReturnsTrue);
			const bool escape = ImGui::IsKeyPressed(ImGuiKey_Escape, false);
			if (enter || (ImGui::IsItemDeactivated() && !escape)) {
				char* end = nullptr;
				const double v = strtod(gEditBuf, &end);
				if (end != gEditBuf) { Commit(c, FormatNumber(v, isInt)); changed = true; }
				gEditId.clear();
			}
			else if (escape || ImGui::IsItemDeactivated()) {
				gEditId.clear();
			}
			return changed;
		}

		float lo, hi;
		GetSliderRange(c.node, c.def, isInt, lo, hi);
		const double cur = atof(c.node.Value);

		// The value is written in its own field after the slider, so the text never sits under the grab.
		const float valW = NumberTextWidth();
		bool edited;
		float f = (float)cur;
		int iv = (int)floor(cur + 0.5);
		const float step = isInt ? 1.0f : MenuWidgets::FloatSliderStep(lo, hi);
		ImGui::SetNextItemWidth(std::max(30.0f, width - valW - ImGui::GetStyle().ItemSpacing.x));
		if (isInt) {
			edited = ImGui::SliderInt("##v", &iv, (int)lo, (int)hi, "");
			float fi = (float)iv;
			if (MenuWidgets::ArrowStep(&fi, 1.0f, lo, hi)) { iv = (int)fi; edited = true; }
		}
		else edited = MenuWidgets::SliderStepped("##v", &f, lo, hi, "", step);	// drag/arrows in steps; typing stays exact

		const ImGuiID itemId = ImGui::GetItemID();
		const bool itemActivated = ImGui::IsItemActivated();
		const bool itemHovered = ImGui::IsItemHovered();
		ImGui::SameLine();

		// The value box: click it and type any number (Enter or clicking away applies it, Esc cancels). Not limited
		// to the slider range.
		{
			const bool typing = gFieldId == id;
			char shown[64];
			if (!isInt && MenuWidgets::OnStepGrid(f, step)) snprintf(shown, sizeof(shown), MenuWidgets::StepFormat(f, step, "%g"), f);	// 1.0, 1.1 / 0.25
			else snprintf(shown, sizeof(shown), "%s", FormatNumber(isInt ? (double)iv : (double)f, isInt).c_str());
			ImGui::SetNextItemWidth(valW);
			const bool enter = ImGui::InputText("##num", typing ? gFieldBuf : shown, typing ? sizeof(gFieldBuf) : sizeof(shown),
				ImGuiInputTextFlags_CharsScientific | ImGuiInputTextFlags_AutoSelectAll | ImGuiInputTextFlags_EnterReturnsTrue);
			if (ImGui::IsItemActivated() && !typing) {	// start typing: keep our own copy of the text from now on
				gFieldId = id;
				snprintf(gFieldBuf, sizeof(gFieldBuf), "%s", shown);
			}
			else if (typing) {
				const bool escape = ImGui::IsKeyPressed(ImGuiKey_Escape, false);
				if (enter || (ImGui::IsItemDeactivated() && !escape)) {
					char* end = nullptr;
					const double v = strtod(gFieldBuf, &end);
					if (end != gFieldBuf) { Commit(c, FormatNumber(v, isInt)); changed = true; }
					gFieldId.clear();
				}
				else if (escape || ImGui::IsItemDeactivated()) gFieldId.clear();
			}
			Tip("Click and type a value (any number, also outside the slider range). Enter applies it, Esc cancels.");
		}
		const double now = ImGui::GetTime();
		if (itemActivated) {
			// keep the value from before the first click of a double click, so the click does not move it
			if (!(gClick.id == itemId && now - gClick.time < ImGui::GetIO().MouseDoubleClickTime)) gClick.startValue = (float)cur;
			gClick.id = itemId;
			gClick.time = now;
		}
		if (itemHovered && ImGui::IsMouseDoubleClicked(0) && gClick.id == itemId) {
			Commit(c, FormatNumber(gClick.startValue, isInt));
			gEditId = id;
			snprintf(gEditBuf, sizeof(gEditBuf), "%s", c.node.Value);
			gEditFocus = true;
			return true;
		}
		if (edited) { Commit(c, FormatNumber(isInt ? (double)iv : (double)f, isInt)); changed = true; }
		return changed;
	}

	// Settings that only do something through our DXVK build's compute extension: greyed out without it.
	bool NeedsDxvkCompute(const char* key) {
		return !strcmp(key, "HiZCompute") || !strcmp(key, "SsrCompute") || !strcmp(key, "ContactCompute")
			|| !strcmp(key, "BloomCompute") || !strcmp(key, "BlurCompute") || !strcmp(key, "GICompute") || !strcmp(key, "OceanFFT");
	}

	void DrawCell(Cell& c, const std::string& id, bool readOnly, bool badgeSlot) {
		ImGui::PushID(id.c_str());
		const ImGuiStyle& style = ImGui::GetStyle();
		const float resetW = ImGui::CalcTextSize(gPreset ? "Remove" : "Reset").x + style.FramePadding.x * 2.0f;
		const float badgeW = MenuWidgets::BadgeWidth("PRESET");
		const float x0 = ImGui::GetCursorPosX();
		const float availW = ImGui::GetContentRegionAvail().x;
		const float width = std::max(40.0f, availW - resetW - style.ItemSpacing.x - (badgeSlot ? badgeW + style.ItemSpacing.x : 0.0f));

		if (badgeSlot) {
			// Small outlined badge: this row's value belongs to the Performance preset. Every row of a table that
			// has one keeps the slot, so the values line up.
			if (c.preset) MenuWidgets::Badge("PRESET"); else ImGui::Dummy(ImVec2(badgeW, 0));
			ImGui::SameLine();
		}

		const bool locked = readOnly || c.look || (gPreset && c.preset)	// presets cannot change what the Performance preset sets
			|| (NeedsDxvkCompute(c.node.Key) && !Data().DxvkCompute());
		const bool faded = gPreset && !c.inPreset;
		if (faded) ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * 0.55f);
		ImGui::BeginDisabled(locked);
		switch (c.node.Type) {
		case NodeType::Boolean: {
			bool b = atoi(c.node.Value) != 0;
			if (ToggleSwitch("##v", &b)) Commit(c, b ? "1" : "0");
			break;
		}
		case NodeType::Integer:
		case NodeType::Float:
			DrawNumber(c, id, width);
			break;
		default:
			ImGui::SetNextItemWidth(width);
			ImGui::InputText("##v", c.text, sizeof(c.text));
			if (ImGui::IsItemDeactivatedAfterEdit()) Commit(c, c.text);
			break;
		}
		ImGui::EndDisabled();
		if (faded) ImGui::PopStyleVar();
		if (gPreset) {
			std::string tip = c.preset ? std::string("Set by the Performance preset: location presets cannot change it.")
				: c.inPreset ? std::string("Set by this preset. In the game now: ") + PresetValue(c.node.Type, c.live)
				: std::string("Not in this preset (this is the value in the game now). Change it to add it.");
			if (!c.node.Description.empty()) tip += "\n\n" + c.node.Description;
			Tip(tip);
			ImGui::SameLine();
			ImGui::SetCursorPosX(x0 + availW - resetW);	// not SameLine(x): inside a table that adds the column offset twice
			if (c.preset) ImGui::Dummy(ImVec2(resetW, 0));
			else if (c.inPreset) {
				if (MenuWidgets::Button("Remove", ImVec2(resetW, 0))) { gPreset->Remove(c.node.Section, c.node.Key); gEditId.clear(); }
				Tip("Take this setting out of the preset.");
			}
			else {
				if (MenuWidgets::Button("Add", ImVec2(resetW, 0))) Commit(c, c.node.Value);
				Tip("Add this setting to the preset with the value shown.");
			}
			ImGui::PopID();
			return;
		}
		Tip(c.preset ? std::string("Value used while the Performance preset is on. Edits change the preset's value; Reset goes back to the preset default.\n\n") + c.node.Description : c.node.Description);

		// The Reset slot sits at the right edge of the column and is always reserved, so controls start at the
		// same x in every row and nothing jumps when a row changes.
		ImGui::SameLine();
		ImGui::SetCursorPosX(x0 + availW - resetW);	// not SameLine(x): inside a table that adds the column offset twice
		if (!readOnly && c.cloud.empty() && IsChanged(c)) {	// no Reset on a preset's value: it would write the default into the preset file
			if (MenuWidgets::Button("Reset", ImVec2(resetW, 0))) {
				if (c.preset) {
					// Back to the preset's own value: drop the user's override instead of storing the default.
					Data().RemovePresetSetting(c.node.Section, c.node.Key);
					strncpy(c.node.Value, c.def.c_str(), sizeof(c.node.Value) - 1);
					strncpy(c.text, c.node.Value, sizeof(c.text) - 1);
					gNeedLoad = true;
				}
				else Commit(c, c.def);
				gEditId.clear();
			}
			Tip("Back to the default value: " + c.def);
		}
		else {
			ImGui::Dummy(ImVec2(resetW, 0));
		}
		ImGui::PopID();
	}

	bool NeedsRestart(const char* section, const char* key) {
		int n;
		const OurFeatures::Feature* f = OurFeatures::Table(n);
		for (int i = 0; i < n; i++) {
			if (!f[i].restart) continue;
			for (const OurFeatures::KeyRef& k : f[i].keys)
				if (k.section && !strcmp(k.section, section) && !strcmp(k.key, key)) return true;
		}
		return false;
	}

	void DrawTable(Table& t, int tableIndex, bool readOnly) {
		if (!t.title.empty()) ImGui::SeparatorText(t.title.c_str());
		size_t fromCloud = 0;	// rows with a second label line
		for (auto& row : t.rows) {
			bool any = false;
			for (Cell& c : row) { SyncCloudPreset(c); any = any || !c.cloud.empty(); }
			fromCloud += any;
		}

		const float s = MenuBackend::Scale();
		const ImGuiStyle& style = ImGui::GetStyle();
		const int ncol = (int)t.cols.size();
		const bool multi = ncol > 1;
		const float total = ImGui::GetContentRegionAvail().x;
		const float pad = style.CellPadding.x * 2.0f;
		const float dot = ImGui::GetFontSize() * 0.55f + 4.0f;

		// Label column: as wide as the longest key (plus the changed-dot), 30-50% of the width.
		float keyW = 0.0f;
		for (const std::string& k : t.keys) keyW = std::max(keyW, ImGui::CalcTextSize(k.c_str()).x);
		const float labelW = std::min(std::max(keyW + dot + pad, total * 0.30f), total * 0.50f);
		// Value columns: never narrower than 170*scale; when they do not fit the table scrolls sideways.
		const float overhead = ImGui::CalcTextSize(gPreset ? "Remove" : "Reset").x + style.FramePadding.x * 2.0f + style.ItemSpacing.x * 2.0f + pad
			+ (t.anyPreset ? MenuWidgets::BadgeWidth("PRESET") + style.ItemSpacing.x : 0.0f);
		bool anyNumber = false;
		for (const auto& row : t.rows) for (const Cell& c : row) anyNumber = anyNumber || (c.present && c.node.Type != NodeType::Boolean);
		const float valueMin = anyNumber ? 100.0f * s + NumberTextWidth() + style.ItemSpacing.x : MenuWidgets::ToggleSwitchWidth();
		const float colW = multi ? std::max(valueMin + overhead, (total - labelW - pad) / ncol) : 0.0f;
		ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_PadOuterX | ImGuiTableFlags_SizingFixedFit;
		if (multi && labelW + colW * ncol > total - pad + 0.5f) flags |= ImGuiTableFlags_ScrollX;

		const std::string tid = "##table" + std::to_string(tableIndex);
		// A table that scrolls sideways gets exactly the height of its rows plus the scroll bar, so it never scrolls
		// vertically inside the page's own scroll area.
		ImVec2 outer(0.0f, 0.0f);
		if (flags & ImGuiTableFlags_ScrollX) {
			const float rowH = ImGui::GetFrameHeight() + style.CellPadding.y * 2.0f;
			outer.y = (ImGui::GetTextLineHeight() + style.CellPadding.y * 2.0f) + rowH * (float)t.keys.size() + style.ScrollbarSize + 3.0f
				+ ImGui::GetTextLineHeightWithSpacing() * (float)fromCloud;
		}
		if (!ImGui::BeginTable(tid.c_str(), 1 + ncol, flags, outer)) return;

		ImGui::TableSetupColumn("Setting", ImGuiTableColumnFlags_WidthFixed, labelW);
		for (const std::string& c : t.cols) {
			if (multi) ImGui::TableSetupColumn(c.c_str(), ImGuiTableColumnFlags_WidthFixed, colW);
			else ImGui::TableSetupColumn(c.c_str(), ImGuiTableColumnFlags_WidthStretch, 1.0f);
		}
		if (flags & ImGuiTableFlags_ScrollX) ImGui::TableSetupScrollFreeze(1, 0);
		if (multi) MenuWidgets::TableHeadersRow();

		for (size_t k = 0; k < t.keys.size(); k++) {
			if (gSelected == "Shaders.Tonemapping" && t.keys[k] == "TonemappingMode") continue;	// shown as named pickers at the top (DrawTonemapModes)
			if ((gSelected == "Shaders.FantasySky" && t.keys[k] == "Style") || (gSelected == "Shaders.Aurora" && t.keys[k] == "Colors")) continue;	// DrawNamedChoices
			ImGui::TableNextRow();
			ImGui::TableSetColumnIndex(0);

			bool changed = false;
			std::string desc;
			for (const Cell& c : t.rows[k]) {
				changed = changed || IsChanged(c);
				if (desc.empty() && c.present) desc = c.node.Description;
			}

			ImGui::AlignTextToFramePadding();
			if (changed) {
				const ImVec2 p = ImGui::GetCursorScreenPos();
				ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(p.x + dot * 0.4f, p.y + ImGui::GetFrameHeight() * 0.5f), dot * 0.28f, ImGui::GetColorU32(MenuTheme::Accent()));
			}
			ImGui::Indent(dot);
			// "restart" badge: the on/off switch of a feature that only changes at startup.
			bool restart = false;
			for (const Cell& c : t.rows[k]) if (c.present) { restart = NeedsRestart(c.node.Section, c.node.Key); break; }
			const float badgeSpace = restart ? MenuWidgets::BadgeWidth("restart") + style.ItemSpacing.x : 0.0f;
			const bool cut = MenuWidgets::Ellipsized(t.keys[k], ImGui::GetContentRegionAvail().x - badgeSpace);
			Tip(cut ? t.keys[k] + (desc.empty() ? "" : "\n\n" + desc) : desc);
			if (restart) {
				ImGui::SameLine();
				MenuWidgets::Badge("restart", true);
				Tip("Changing this needs a restart of the game.");
			}
			{	// which value comes from the cloud preset (and in which column)
				std::string preset, cols;
				bool byLook = false;
				for (int c = 0; c < ncol; c++) if (!t.rows[k][c].cloud.empty()) { preset = t.rows[k][c].cloud; byLook = t.rows[k][c].look; cols += (cols.empty() ? "" : ", ") + t.cols[c]; }
				if (byLook) {
					const std::string note = "(set by the look " + preset + ")";
					ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted());
					MenuWidgets::Ellipsized(note, ImGui::GetContentRegionAvail().x);
					ImGui::PopStyleColor();
					Tip(note + "\n\nThe Look slider at the top of this page sets this value and wins over presets and settings. Look = Custom hands it back.");
				}
				else if (!preset.empty()) {
					const std::string note = "(from preset " + preset + (multi ? ": " + cols : std::string()) + ")";
					ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted());
					const bool noteCut = MenuWidgets::Ellipsized(note, ImGui::GetContentRegionAvail().x);
					ImGui::PopStyleColor();
					Tip((noteCut ? note + "\n\n" : std::string()) + "The cloud preset " + preset + " sets this value and wins over the settings. A change here is written into " + preset + ".ini at once.");
				}
			}
			for (const Cell& c : t.rows[k]) if (c.present && NeedsDxvkCompute(c.node.Key) && !Data().DxvkCompute()) {
				ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted());
				ImGui::TextWrapped("needs the NVGX DXVK build");
				ImGui::PopStyleColor();
				break;
			}
			// X1: what ran in the last moments (the switch says what was asked, this says what happened)
			for (const Cell& c : t.rows[k]) if (c.present && NeedsDxvkCompute(c.node.Key) && Data().DxvkCompute()) {
				const std::string path = Data().DxvkPath(c.node.Key);
				const bool asked = atoi(c.node.Value) != 0;
				ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted());
				ImGui::TextWrapped("%s", path.empty() ? (asked ? "now: idle (nothing is using it right now)" : "now: off") : ("now: " + path).c_str());
				ImGui::PopStyleColor();
				break;
			}
			// what this setting did this session: it depends on the d3d9.dll that is running
			for (const Cell& c : t.rows[k]) if (c.present && !strcmp(c.node.Key, "DisableTMSAAWithDXVK")) {
				ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted());
				ImGui::TextWrapped("%s", Data().DxvkStatus().c_str());
				ImGui::PopStyleColor();
				break;
			}
			ImGui::Unindent(dot);

			for (int c = 0; c < ncol; c++) {
				ImGui::TableSetColumnIndex(1 + c);
				Cell& cell = t.rows[k][c];
				if (cell.present) DrawCell(cell, std::to_string(tableIndex) + "_" + std::to_string(k) + "_" + std::to_string(c), readOnly, t.anyPreset);
			}
		}
		ImGui::EndTable();
	}

	void DrawPageTitle(const char* title) {
		MenuWidgets::PageHeader(title);
	}

	// Lightning page: a test strike (kind + distance) and what the last one was.
	void DrawLightningTools() {
		static std::vector<std::string> kinds;
		static int pick = 0;
		static float metres = 2000.0f;
		if (kinds.empty()) { kinds = LightningKindNames(); kinds.insert(kinds.begin(), "random"); }
		std::string info;
		const bool on = LightningInfo(info);
		ImGui::SetNextItemWidth(180.0f);
		if (ImGui::BeginCombo("##lkind", kinds[(size_t)pick].c_str())) {
			for (size_t i = 0; i < kinds.size(); i++) if (ImGui::Selectable(kinds[i].c_str(), (int)i == pick)) pick = (int)i;
			ImGui::EndCombo();
		}
		ImGui::SameLine();
		ImGui::SetNextItemWidth(160.0f);
		ImGui::SliderFloat("##ldist", &metres, 100.0f, 9000.0f, "%.0f m", ImGuiSliderFlags_Logarithmic);
		ImGui::SameLine();
		ImGui::BeginDisabled(!on);
		if (MenuWidgets::Button("Strike now")) LightningStrikeNow(kinds[(size_t)pick], metres);
		ImGui::EndDisabled();
		Tip("One strike of this kind straight ahead of the camera, at this distance. Outdoors only. Needs Lightning switched on.");
		ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted());
		ImGui::TextUnformatted(on ? info.c_str() : "Lightning is off: switch it on above.");
		ImGui::PopStyleColor();
	}

	void DrawLightningColours();	// below the sky colour helpers it uses
	void DrawSandstormColours();

	// Lut page: pick a LUT file from the folder, save it to the current weather preset.
	void DrawLutTools() {
		static std::vector<std::string> files;
		static bool listed = false;
		static std::string msg;
		static bool msgError = false;
		if (!listed) { files = Data().LutFiles(); listed = true; }
		const std::string current = Data().LutFile();
		ImGui::SetNextItemWidth(260.0f);
		if (ImGui::BeginCombo("##lutfile", current.empty() ? "(none)" : current.c_str())) {
			for (const std::string& f : files) if (ImGui::Selectable(f.c_str(), !_stricmp(f.c_str(), current.c_str()))) { Data().SetLutFile(f); gModelDirty = true; }
			ImGui::EndCombo();
		}
		Tip("LUT files in Data\\Textures\\Effects\\LUT. Changing it crossfades over FadeSeconds.");
		ImGui::SameLine();
		if (MenuWidgets::Button("Rescan")) listed = false;
		ImGui::SameLine();
		if (MenuWidgets::Button("Save LUT to current weather preset")) msgError = !Data().SaveLutToWeatherPreset(msg);
		Tip("Writes the LUT values you changed in this menu (File, Strength, Grade) to Weather_<current weather>.ini (or the slot picked on the weather page while Time slots is on). Other places keep your previous values.");

		// In-game grade (Grade table below): bake it into a LUT file, or reset it.
		static char bakeName[64] = "";
		ImGui::SetNextItemWidth(260.0f);
		ImGui::InputTextWithHint("##bakename", "new LUT name", bakeName, sizeof(bakeName));
		ImGui::SameLine();
		if (MenuWidgets::Button("Bake grade to LUT file")) {
			msgError = !Data().BakeLut(bakeName, msg);
			if (!msgError) { listed = false; bakeName[0] = 0; gModelDirty = true; }
		}
		Tip("Saves File + the Grade sliders as a new LUT in Data\\Textures\\Effects\\LUT, switches File to it and resets the sliders (the picture stays the same). The file works anywhere a LUT does: presets, other players, the converter's mod folders.");
		ImGui::SameLine();
		if (MenuWidgets::Button("Reset grade")) { Data().ResetLutGrade(); gModelDirty = true; msg.clear(); }
		Tip("Grade sliders back to neutral.");
		if (!msg.empty()) {
			ImGui::PushTextWrapPos(0.0f);
			if (msgError) ImGui::TextColored(MenuTheme::Warning(), "%s", msg.c_str());
			else ImGui::TextUnformatted(msg.c_str());
			ImGui::PopTextWrapPos();
		}
	}

	// VolumetricClouds page: the cloud looks (what is showing, a Next look button, a ForceLook list). The LooksEnabled toggle and
	// LookQuality are ordinary settings in the tables below.
	void DrawCloudLooks() {
		MenuCloudLooks s;
		Data().CloudLooks(s);
		ImGui::SeparatorText("Cloud looks");
		ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted());
		ImGui::PushTextWrapPos(0.0f);
		if (!s.enabled) ImGui::TextUnformatted("Looks are off (LooksEnabled below): the one default sky.");
		else if (!s.loaded || s.names.empty()) ImGui::TextUnformatted("No look library found (Textures\\Effects\\Clouds\\CloudLooks.toml): the one default sky.");
		else {
			if (s.b.empty()) ImGui::Text("Showing: %s", s.a.c_str());
			else ImGui::Text("Look A: %s  ->  look B: %s  (fade %.0f%%)", s.a.c_str(), s.b.c_str(), s.t * 100.0f);
		}
		ImGui::PopTextWrapPos();
		ImGui::PopStyleColor();
		const bool usable = s.enabled && s.loaded && !s.names.empty();
		ImGui::BeginDisabled(!usable || !s.forced.empty());
		if (MenuWidgets::Button("Next look")) Data().CloudLooksNext();
		ImGui::EndDisabled();
		Tip(s.forced.empty() ? "Pick another look from the current weather's pool now and fade to it (LookFadeSeconds)."
			: std::string("A look is forced below: pick (none) there first."));
		ImGui::SameLine();
		ImGui::SetNextItemWidth(220.0f * MenuBackend::Scale());
		ImGui::BeginDisabled(!usable);
		if (ImGui::BeginCombo("Force look", s.forced.empty() ? "(none: by weather)" : s.forced.c_str())) {
			if (ImGui::Selectable("(none: by weather)", s.forced.empty())) Data().SetForceLook("");
			for (const std::string& n : s.names)
				if (ImGui::Selectable(n.c_str(), n == s.forced)) Data().SetForceLook(n);
			ImGui::EndCombo();
		}
		ImGui::EndDisabled();
		Tip("Show this look at once whatever the weather (nothing is picked while it is set). For testing and screenshots; (none) goes back to picking by weather.");
		ImGui::Spacing();
	}

	Cell* FindCell(const char* section, const char* key) {
		for (Table& t : gModel.tables)
			for (size_t k = 0; k < t.keys.size(); k++)
				if (t.keys[k] == key)
					for (Cell& c : t.rows[k]) if (c.present && !strcmp(c.node.Section, section)) return &c;
		return nullptr;
	}

	// Clouds page: cloud presets (named looks, one file each) and where they are used.
	void DrawCloudPresets() {
		MenuCloudPresetInfo ci;
		Data().CloudPresets(ci);
		ImGui::SeparatorText("Cloud presets");
		Cell* cp = FindCell("Shaders.HorizonClouds.Main", "CloudPreset");
		ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted());
		ImGui::Text("In use: %s  (from %s)", ci.active.empty() ? "none" : ci.active.c_str(), ci.source.c_str());
		ImGui::PopStyleColor();
		Tip("A cloud preset is a named look (heavy cumulus, overcast, storm...). A location or weather preset can name one with CloudPreset; keys that preset sets itself win over the cloud preset.");
		if (cp) {
			static std::string chosen;	// the name picked in the list (so Assign knows what to write)
			if (chosen.empty()) chosen = ci.active.empty() ? "none" : ci.active;
			ImGui::SetNextItemWidth(220.0f * MenuBackend::Scale());
			if (ImGui::BeginCombo("Preview preset", chosen.c_str())) {
				if (ImGui::Selectable("none", chosen == "none")) { chosen = "none"; Commit(*cp, "none"); }
				for (const std::string& n : ci.names)
					if (ImGui::Selectable(n.c_str(), n == chosen)) { chosen = n; Commit(*cp, n); }
				ImGui::EndCombo();
			}
			Tip("Shows this preset now (it fades in over 8 seconds). Not saved until you press Save or Assign.");
			ImGui::SameLine();
			if (MenuWidgets::Button("Assign to this location")) { Commit(*cp, chosen); MenuUI::Save(); }
			Tip("Writes CloudPreset = this preset into this location's most specific preset (the same place Save puts any other effect setting), and saves any other changes too. With no location preset here it goes to the settings file.");
		}
		// save the current look under a name
		static char newName[64] = {};
		static std::string message;
		ImGui::SetNextItemWidth(220.0f * MenuBackend::Scale());
		ImGui::InputTextWithHint("##newcp", "name for a new preset", newName, sizeof(newName));
		ImGui::SameLine();
		if (MenuWidgets::Button("Save current as") && newName[0]) {
			std::vector<MenuCloudPresetRow> rows;
			for (const MenuCloudPresetRow& r : ci.look) rows.push_back(r);
			if (Data().SaveCloudPreset(newName, rows, message)) newName[0] = 0;
		}
		Tip("Writes the cloud values now in use (cover, heights, high layers, rain cover) to a new file in " + ci.folder + ". Pick it afterwards in the list.");
		if (!message.empty()) { ImGui::SameLine(); ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted()); ImGui::TextUnformatted(message.c_str()); ImGui::PopStyleColor(); }
		// edit the active preset's values: they save back to its own file
		if (!ci.active.empty()) {
			static std::string editing;
			static std::vector<MenuCloudPresetRow> rows;
			if (editing != ci.active || gCloudPresetEdited) { editing = ci.active; rows = ci.rows; gCloudPresetEdited = false; }
			if (ImGui::TreeNode("##cpvalues", "Values in %s.ini  (Save preset writes %s%s.ini)", ci.active.c_str(), ci.folder.c_str(), ci.active.c_str())) {
				ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted());
				ImGui::TextUnformatted("These values belong to the cloud preset. The tables below mark them (from preset ...) and write them here too.");
				ImGui::PopStyleColor();
				for (size_t i = 0; i < rows.size(); i++) {
					ImGui::PushID((int)i);
					char buf[48];
					strncpy(buf, rows[i].value.c_str(), sizeof(buf) - 1); buf[sizeof(buf) - 1] = 0;
					ImGui::SetNextItemWidth(120.0f * MenuBackend::Scale());
					if (ImGui::InputText("##v", buf, sizeof(buf), ImGuiInputTextFlags_CharsScientific)) rows[i].value = buf;
					ImGui::SameLine();
					ImGui::TextUnformatted((rows[i].section.substr(rows[i].section.rfind('.') + 1) + "  " + rows[i].key).c_str());
					ImGui::PopID();
				}
				ImGui::SetNextItemWidth(220.0f * MenuBackend::Scale());
				if (ImGui::BeginCombo("##addkey", "Add a value...")) {
					for (const MenuCloudPresetRow& l : ci.look) {
						bool have = false;
						for (const MenuCloudPresetRow& r : rows) have = have || (!_stricmp(r.section.c_str(), l.section.c_str()) && !_stricmp(r.key.c_str(), l.key.c_str()));
						if (!have && ImGui::Selectable((l.section.substr(l.section.rfind('.') + 1) + "  " + l.key).c_str())) rows.push_back(l);
					}
					ImGui::EndCombo();
				}
				ImGui::SameLine();
				if (MenuWidgets::Button("Save preset")) { Data().SaveCloudPreset(ci.active, rows, message); editing.clear(); }
				ImGui::TreePop();
			}
		}
		ImGui::Spacing();
	}

	// Clouds page: the renderer, what the weather maps to right now, and the pickers that force a class, a variant or a map.
	void DrawCloudsTools() {
		MenuCloudsInfo info;
		Data().CloudsInfo(info);
		DrawCloudPresets();
		static const char* const kClasses[] = { "Pleasant", "Cloudy", "Rain", "Snow", "Clearing" };
		ImGui::SeparatorText("Renderer and weather");
		const bool newOn = IsShaderEnabledCached("HorizonClouds"), classicOn = IsShaderEnabledCached("VolumetricClouds");
		const char* now = newOn ? "Clouds" : classicOn ? "Clouds (classic)" : "(off)";
		ImGui::SetNextItemWidth(200.0f * MenuBackend::Scale());
		if (ImGui::BeginCombo("Renderer", now)) {
			if (ImGui::Selectable("Clouds", newOn) && !newOn) SwitchShader("HorizonClouds");
			if (ImGui::Selectable("Clouds (classic)", !newOn && classicOn)) { if (newOn) SwitchShader("HorizonClouds"); if (!IsShaderEnabledCached("VolumetricClouds")) SwitchShader("VolumetricClouds"); }
			ImGui::EndCombo();
		}
		Tip("Clouds is the new weather-driven renderer; Clouds (classic) is the older one. Only one draws at a time.");
		if (!info.available) return;
		MenuNode lookNode;
		if (Data().FillNode(lookNode, "Shaders.HorizonClouds.Main", "Look")) {
			Cell lc = MakeCell(lookNode);
			SyncCloudPreset(lc);	// a cloud preset can name the look
			int look = (std::clamp)((int)floor(atof(lc.node.Value) + 0.5), 0, 2);
			ImGui::SetNextItemWidth(200.0f * MenuBackend::Scale());
			const std::string name = Data().CloudLookName(look);
			if (ImGui::SliderInt("Look", &look, 0, 2, name.c_str())) Commit(lc, std::to_string(look));
			ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted());
			ImGui::TextWrapped("%s", Data().CloudLookText(look).c_str());
			ImGui::PopStyleColor();
		}
		ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted());
		if (info.weather.empty()) ImGui::TextUnformatted("No exterior weather right now.");
		else {
			char clear[32] = "";
			if (info.clearing > 0.0f) snprintf(clear, sizeof(clear), ", clearing %d%%", (int)floorf(info.clearing * 100.0f + 0.5f));
			ImGui::Text("Weather %s: %s%s%s, map %s (variant %d of %d)", info.weather.c_str(), kClasses[(std::clamp)(info.cls, 0, 4)], info.forcedClass ? " (forced)" : "", clear, info.map.c_str(), info.variant + 1, (std::max)(info.poolSize, 1));
		}
		if (!info.hold.empty()) ImGui::TextWrapped("%s", info.hold.c_str());
		ImGui::PopStyleColor();
		Cell* fc = FindCell("Shaders.HorizonClouds.Main", "ForceClass");
		Cell* fv = FindCell("Shaders.HorizonClouds.Main", "ForceVariant");
		Cell* wm = FindCell("Shaders.HorizonClouds.Main", "WeatherMap");
		Cell* at = FindCell("Shaders.HorizonClouds.Main", "AltoTexture");
		for (Cell* c : { fc, fv, wm, at }) if (c) SyncCloudPreset(*c);
		if (fc) {
			std::string cur = fc->node.Value;
			if (cur.empty() || cur[0] == '"') cur = "auto";
			ImGui::SetNextItemWidth(200.0f * MenuBackend::Scale());
			if (ImGui::BeginCombo("Force class", cur.c_str())) {
				for (const char* n : { "auto", "pleasant", "cloudy", "rain", "snow", "clearing" })
					if (ImGui::Selectable(n, cur == n)) Commit(*fc, n);
				ImGui::EndCombo();
			}
			Tip(fc->node.Description);
		}
		if (fv) {
			int v = (int)floor(atof(fv->node.Value) + 0.5);
			ImGui::SameLine();
			if (MenuWidgets::Button("<") && v > -1) Commit(*fv, std::to_string(v - 1));
			ImGui::SameLine();
			if (v < 0) ImGui::TextUnformatted("variant: auto"); else ImGui::Text("variant %d: %s", v + 1, info.map.c_str());
			ImGui::SameLine();
			if (MenuWidgets::Button(">") && v < 64) Commit(*fv, std::to_string(v + 1));
			Tip(fv->node.Description);
		}
		if (wm) {
			std::string cur = wm->node.Value;
			if (cur.empty() || cur[0] == '"') cur = "auto";
			ImGui::SetNextItemWidth(260.0f * MenuBackend::Scale());
			if (ImGui::BeginCombo("Weather map", cur.c_str())) {
				if (ImGui::Selectable("auto", cur == "auto")) Commit(*wm, "auto");
				for (const std::string& n : info.maps) if (ImGui::Selectable(n.c_str(), n == cur)) Commit(*wm, n);
				ImGui::EndCombo();
			}
			Tip(wm->node.Description);
		}
		if (at) {
			const std::string cur = at->node.Value;
			ImGui::SetNextItemWidth(260.0f * MenuBackend::Scale());
			if (ImGui::BeginCombo("Alto texture", cur.c_str())) {
				for (const std::string& n : info.altoMaps) if (ImGui::Selectable(n.c_str(), n == cur)) Commit(*at, n);
				ImGui::EndCombo();
			}
			Tip(at->node.Description);
			if (!at->cloud.empty()) {
				ImGui::SameLine();
				ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted());
				ImGui::Text("(from preset %s)", at->cloud.c_str());
				ImGui::PopStyleColor();
			}
		}
		ImGui::Spacing();
	}

	// one number setting shown as a list of names; label null = the tonemapper's per-column labels
	void DrawNamedKey(const char* name, const char* const* kModes, int count, const char* title) {
		for (Table& t : gModel.tables) {
			const auto key = std::find(t.keys.begin(), t.keys.end(), std::string(name));
			if (key == t.keys.end()) continue;
			std::vector<Cell>& row = t.rows[key - t.keys.begin()];
			for (size_t c = 0; c < row.size() && c < t.cols.size(); c++) {
				Cell& cell = row[c];
				const std::string& col = t.cols[c];
				if (!cell.present || (!title && col == "Night")) continue;
				const char* label = title ? title : col == "Main" ? "Tonemapper (exteriors)" : col == "Interiors" ? "Tonemapper (interiors)" : col.c_str();
				const int v = (int)floor(atof(cell.node.Value) + 0.5);
				const bool known = v >= 0 && v < count;
				ImGui::PushID(("tmmode" + col).c_str());
				ImGui::AlignTextToFramePadding();
				ImGui::TextUnformatted(label);
				ImGui::SameLine(ImGui::GetFontSize() * 11.0f);
				ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14.0f);
				ImGui::BeginDisabled(gModel.readOnly || (gPreset && cell.preset));
				if (ImGui::BeginCombo("##mode", known ? kModes[v] : "(unknown mode)")) {
					for (int i = 0; i < count; i++)
						if (ImGui::Selectable(kModes[i], i == v)) Commit(cell, std::to_string(i));
					ImGui::EndCombo();
				}
				ImGui::EndDisabled();
				Tip(cell.node.Description);
				if (!gPreset && !gModel.readOnly && IsChanged(cell)) {
					ImGui::SameLine();
					const int d = (int)floor(atof(cell.def.c_str()) + 0.5);
					if (MenuWidgets::Button("Reset")) Commit(cell, cell.def);
					Tip(std::string("Back to the default: ") + (d >= 0 && d < count ? kModes[d] : cell.def.c_str()));
				}
				ImGui::PopID();
			}
		}
	}

	// Tonemapping page: the tonemapper as named pickers under the page title, instead of a 0-11 number in the table.
	// Only Main (exteriors, day and night) and Interiors are read by Tonemapping.cpp; Night's mode is unused, so it is not shown.
	void DrawTonemapModes() {
		static const char* const kModes[] = { "None (vanilla, for DXVK HDR)", "VT Lottes", "NVR Lottes", "Reinhard", "Reinhard Jodie",
			"ACES Filmic", "ACES Fitted", "Uncharted 2", "Uchimura (GT)", "AgX", "DICE", "PBR Neutral" };
		DrawNamedKey("TonemappingMode", kModes, (int)(sizeof(kModes) / sizeof(kModes[0])), nullptr);
	}

	// Sky effects: their style and colour set by name. The order is FantasyStyles (FantasySky.cpp) and AuroraSets (Aurora.cpp).
	void DrawNamedChoices() {
		static const char* const kStyles[] = { "Nebulae (your two colours)", "Galaxy core", "Violet void", "Ember storm", "Frozen light", "Radiation",
			"Mojave Milky Way (real)", "Pillars", "Cosmic cliffs", "Emission nebula", "Neighbour galaxy", "Galactic heart" };
		static const char* const kColors[] = { "Custom (your colours)", "Classic green", "Red storm", "Violet", "Ice blue", "Radioactive", "Shifting" };
		if (gSelected == "Shaders.FantasySky") DrawNamedKey("Style", kStyles, 12, "Sky style");
		if (gSelected == "Shaders.Aurora") DrawNamedKey("Colors", kColors, 7, "Colours");
	}


	void DrawItem() {
		if (gModelDirty || gModel.path != gSelected) BuildItemModel(gSelected);

		const bool shader = IsShaderPath(gSelected) && gSelected != "Shaders.StormAudio" && gSelected != "Shaders.SandAccumulation";
		const std::string name = gSelected.substr(gSelected.find('.') + 1);

		if (!gPreset && !gWeatherReturn.empty() && gSelected == gWeatherShortcut) {
			const bool toWeather = IsWeatherPath(gWeatherReturn);
			const std::string label = toWeather ? "< Back to " + gWeatherReturn.substr(9) : std::string("< Back to Weather");
			if (MenuWidgets::Button(label.c_str())) { const std::string back = gWeatherReturn; Select(back); return; }
			Tip("Back to the Weather page, to save these values to the weather's preset.");
		}
		DrawPageTitle(DisplayName(name).c_str());
		if (NeedsRestart((gSelected + ".Status").c_str(), "Enabled")) {
			ImGui::SameLine();
			MenuWidgets::Badge("restart", true);
			Tip("Switching this effect needs a restart of the game.");
		}
		if (shader && gPreset) {
			const std::string section = gSelected + ".Status";
			const std::string* v = gPreset->Get(section, "Enabled");
			const bool had = v != nullptr;
			bool on = had ? ParseBool(*v) : IsShaderEnabledCached(name);
			const float removeW = ImGui::CalcTextSize("Remove").x + ImGui::GetStyle().FramePadding.x * 2.0f;
			ImGui::SameLine(ImGui::GetContentRegionMax().x - MenuWidgets::ToggleSwitchWidth() - (had ? removeW + ImGui::GetStyle().ItemSpacing.x : 0.0f));
			if (ToggleSwitch("##enable", &on)) gPreset->Set(section, "Enabled", on ? "true" : "false");
			Tip(had ? "This preset turns the effect on or off." : "The preset leaves the switch alone (shown: the game now). Click to make the preset set it.");
			if (had) {
				ImGui::SameLine();
				if (MenuWidgets::Button("Remove", ImVec2(removeW, 0))) gPreset->Remove(section, "Enabled");
				Tip("Take the on/off switch out of the preset.");
			}
		}
		else if (shader) {
			ImGui::SameLine(ImGui::GetContentRegionMax().x - MenuWidgets::ToggleSwitchWidth());
			const bool forced = IsStockForced(name);
			bool on = IsShaderEnabledCached(name) && !forced;
			ImGui::BeginDisabled(forced);
			if (ToggleSwitch("##enable", &on)) SwitchShader(name);
			ImGui::EndDisabled();
			Tip(forced ? "Forced off by Compat.OriginalBehaviour (Main > Main)." : "Turn this effect on or off");
		}
		if (!gModel.description.empty()) {
			ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted());
			ImGui::PushTextWrapPos(0.0f);
			ImGui::TextUnformatted(gModel.description.c_str());
			ImGui::PopTextWrapPos();
			ImGui::PopStyleColor();
		}
		if (gSelected == "Shaders.VolumetricClouds") {
			MenuCloudsInfo horizon;
			Data().CloudsInfo(horizon);
			if (horizon.on) {
				ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Warning());
				ImGui::TextWrapped("Off while Horizon Clouds is on: nothing here is drawn. The shadow and water reflection settings still apply to Horizon Clouds.");
				ImGui::PopStyleColor();
			}
		}
		if (gSelected == "Shaders.VolumetricClouds" && VolumetricCloudsSkyTexConflict())
			ImGui::TextColored(MenuTheme::Warning(), "Another mod's SKYTEX shader wins (it has no TESR_CloudsHide), so the game's flat clouds are hidden by culling their layers. Remove that file in MO2 or put NVR above it.");
		if (!gPreset) {	// these act on the game now, not on a file
			if (gSelected == "Shaders.Lut") DrawLutTools();
			if (gSelected == "Shaders.HorizonClouds") DrawCloudsTools();
			if (gSelected == "Shaders.VolumetricClouds") DrawCloudLooks();
			if (gSelected == "Shaders.Lightning") DrawLightningTools();
		}
		DrawNamedChoices();
		if (gSelected == "Shaders.Tonemapping") DrawTonemapModes();
		else if (!gModel.tables.empty()) {
			if (MenuWidgets::Button("Add all on this page")) {
				for (Table& table : gModel.tables)
					for (auto& row : table.rows)
						for (Cell& c : row) if (c.present && !c.inPreset && !c.preset) Commit(c, c.node.Value);
			}
			Tip("Puts every setting below that is not in the preset yet into it, with the value shown.");
		}

		ImGui::Spacing();
		ImGui::BeginChild("##scroll", ImVec2(0, 0), ImGuiChildFlags_None);
		if (gSelected == "Shaders.Lightning") DrawLightningColours();
		if (gSelected == "Shaders.Sandstorm") DrawSandstormColours();
		for (size_t i = 0; i < gModel.tables.size(); i++) DrawTable(gModel.tables[i], (int)i, gModel.readOnly);
		if (gModel.tables.empty()) {
			ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted());
			ImGui::TextUnformatted("No settings here.");
			ImGui::PopStyleColor();
		}
		ImGui::EndChild();
	}

	// ---- Weather page: everything about weathers in one place. Top: current weather, Dump, shortcuts to the
	// effects that are usually set per weather. "Weathers" tab: the load order's weathers (left) and the picked
	// one's preset tools and read-only values (right). "Settings" tab: the WeatherPresets section.
	bool gWeatherScrollTo = false;	// scroll the weather list to the selected row once

	void DrawWeatherMessage(const std::string& forPage) {
		if (gWeatherMsgFor != forPage || gWeatherMsg.empty()) return;
		ImGui::PushTextWrapPos(0.0f);
		if (gWeatherMsgError) ImGui::TextColored(MenuTheme::Warning(), "%s", gWeatherMsg.c_str());
		else ImGui::TextUnformatted(gWeatherMsg.c_str());
		ImGui::PopTextWrapPos();
	}

	// Force / slot picker / Save NVR preset / Only in this worldspace / Open preset for one weather.
	void DrawWeatherTools(const std::string& name) {
		if (MenuWidgets::Button("Force this weather")) Data().ForceWeather(name);
		Tip("Switch the sky to this weather now, so you see what you edit.");

		// Time slots on: a slot picker shows one slot's values while the menu is open, and Save writes that slot.
		const LocationStatus& lst = Data().LocStatus();
		static std::string slotPick;	// "" = time of day (no preview), "Plain", or a slot name
		const bool slots = Data().TimeSlotsEnabled() && lst.TimeSlotsOn;
		if (!slots && !slotPick.empty()) { slotPick.clear(); Data().SetSlotPreview(""); }
		if (!slotPick.empty() && lst.Preview.empty()) slotPick.clear();	// the preview ended when the menu closed
		else if (slotPick.empty() && !lst.Preview.empty()) slotPick = lst.Preview;	// picked in the Locations window (one shared preview)
		ImGui::SameLine();
		if (slots) {
			ImGui::SetNextItemWidth(160.0f);
			if (ImGui::BeginCombo("##slot", slotPick.empty() ? "Time of day" : slotPick.c_str())) {
				std::vector<std::string> items = { "", "Plain" };
				items.insert(items.end(), lst.SlotNames.begin(), lst.SlotNames.end());
				for (const std::string& it : items) {
					if (ImGui::Selectable(it.empty() ? "Time of day" : it.c_str(), it == slotPick)) { slotPick = it; Data().SetSlotPreview(it); }
				}
				ImGui::EndCombo();
			}
			Tip("Time slots: pick Plain (the weather preset) or a slot to show its values while the menu is open, change values, then save to that preset. Time of day = normal, nothing to save.");
			ImGui::SameLine();
		}
		const std::string slotSuffix = slotPick == "Plain" ? std::string() : slotPick;
		static bool wsOnly = false;	// Weather_<id>@<worldspace>: this weather in this worldspace only
		const bool canWs = !lst.Interior && !lst.Target.empty();
		const std::string fileName = Data().WeatherFileName(name, slotSuffix, wsOnly && canWs);
		ImGui::BeginDisabled(slots && slotPick.empty());
		if (MenuWidgets::Button(slots ? "Save NVR preset" : "Save NVR preset for this weather")) {
			std::string msg;
			gWeatherMsgError = !Data().SaveWeatherPreset(name, slotSuffix, wsOnly && canWs, msg);
			gWeatherMsg = msg;
			gWeatherMsgFor = gSelected;
		}
		ImGui::EndDisabled();
		Tip(slots && slotPick.empty() ? std::string("Pick Plain or a slot first.") : "Writes " + fileName + ".ini in the NVR preset folder with the current NVR values that differ from the presets below it (keys already in the file are updated too). Values you changed in this menu that no preset lists are saved too; other places keep your previous value. Force this weather first, set the values (any effect page), then save. Values switch or blend with the weather when Weather presets is on (Settings tab).");
		ImGui::SameLine();
		ImGui::BeginDisabled(!canWs);
		MenuWidgets::Checkbox(canWs ? ("Only in " + lst.Target).c_str() : "Only in this worldspace", &wsOnly);
		ImGui::EndDisabled();
		Tip("Save as Weather_<weather>@<worldspace>: used only in this worldspace, on top of the plain weather preset (e.g. rain in Zion looks different from rain in the Mojave).");
		const std::string presetPath = Data().WeatherPresetPath(name, slotSuffix, wsOnly && canWs);
		if (!presetPath.empty()) {
			ImGui::SameLine();
			ImGui::BeginDisabled(!Data().PresetEditor());
			if (MenuWidgets::Button("Open preset")) {
				PresetsPage::OpenFile(presetPath, fileName, 0, fileName);	// 0 = NVR feature
				LocationsWindow::ShowTab(0);
				Data().OpenLocationsWindow();
			}
			ImGui::EndDisabled();
			Tip(Data().PresetEditor() ? "Open " + fileName + ".ini in the Locations window's Presets tab." : std::string("The preset editor is off (Locations PresetEditor)."));
		}
		DrawWeatherMessage(gSelected);
	}

	void DrawWeatherList(const std::string& current) {
		ImGui::SetNextItemWidth(-FLT_MIN);
		ImGui::InputTextWithHint("##wfilter", "Filter weathers", gWeatherFilter, sizeof(gWeatherFilter));
		ImGui::BeginChild("##wlist", ImVec2(0, 0), ImGuiChildFlags_None);
		const std::string q = Lower(gWeatherFilter);
		for (const std::string& name : gWeatherNames) {
			if (!q.empty() && Lower(name).find(q) == std::string::npos) continue;
			const std::string path = "Weathers." + name;
			const bool isCurrent = !current.empty() && !_stricmp(name.c_str(), current.c_str());
			const bool selected = gSelected == path;
			ImGui::PushID(path.c_str());
			if (isCurrent) ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Accent());
			if (ImGui::Selectable(name.c_str(), selected)) Select(path);
			if (isCurrent) ImGui::PopStyleColor();
			if (isCurrent) Tip("Current weather");
			if (selected && gWeatherScrollTo) { ImGui::SetScrollHereY(0.3f); gWeatherScrollTo = false; }
			ImGui::PopID();
		}
		ImGui::EndChild();
	}

	void DrawWeatherPage() {
		const bool dirty = gModelDirty;
		if (dirty || gWeatherSettings.path.empty()) BuildWeatherSettingsModel();
		const bool weather = IsWeatherPath(gSelected);
		if (weather && (dirty || gModel.path != gSelected)) BuildItemModel(gSelected);
		gModelDirty = false;

		DrawPageTitle("Weather");
		const LocationStatus& ls = Data().LocStatus();
		const std::string current = Data().CurrentWeather();

		ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted());
		ImGui::PushTextWrapPos(0.0f);
		if (current.empty()) ImGui::TextUnformatted("No current weather (no sky loaded).");
		else if (ls.TimeSlotsOn && !ls.Weather.empty()) ImGui::Text("Current weather: %s, time slots %s -> %s (%.0f%%)%s", current.c_str(), ls.SlotA.c_str(), ls.SlotB.c_str(), ls.TimeT * 100.0f, ls.Preview.empty() ? "" : ", menu preview");
		else ImGui::Text("Current weather: %s", current.c_str());
		if (!Data().WeatherPresetsEnabled()) ImGui::TextUnformatted("Weather presets are off: saved weather presets do nothing until Enabled is on (Settings tab).");
		ImGui::PopTextWrapPos();
		ImGui::PopStyleColor();

		ImGui::BeginDisabled(current.empty());
		if (MenuWidgets::Button("Show current weather")) { gWeatherFilter[0] = 0; Select("Weathers." + current); gWeatherScrollTo = true; }
		ImGui::EndDisabled();
		Tip("Pick the weather the sky shows now in the list below.");
		ImGui::SameLine();
		if (MenuWidgets::Button("Dump weathers")) {
			std::string msg;
			gWeatherMsgError = !Data().DumpWeathers(msg);
			gWeatherMsg = msg;
			gWeatherMsgFor = kWeather;
		}
		Tip("Write every weather of the load order to Data\\KEYWORDS\\NVR_Weathers.ini, grouped by the plugin that created it (WeatherID=Weather_WeatherID). Edit the right side to point many weathers at one NVR preset (keyword = preset name). A re-dump keeps every line and only adds new weathers.");
		ImGui::SameLine();
		if (MenuWidgets::Button("Force rain")) {
			std::string msg;
			gWeatherMsgError = !Data().ForceRain(true, msg);
			gWeatherMsg = msg;
			gWeatherMsgFor = kWeather;
		}
		Tip("Hold a rainy weather (one of this climate's, else any rainy one) to test rain and WetWorld.");
		ImGui::SameLine();
		if (MenuWidgets::Button("Force snow")) {
			std::string msg;
			gWeatherMsgError = !Data().ForceSnow(true, msg);
			gWeatherMsg = msg;
			gWeatherMsgFor = kWeather;
		}
		Tip("Hold a snow weather (typed Snow, or with a snow particle model) to test the snow effects and the snow lens. Vanilla New Vegas has almost none: it needs a weather mod with snow.");
		ImGui::SameLine();
		if (MenuWidgets::Button("Release")) {
			std::string msg;
			gWeatherMsgError = !Data().ForceRain(false, msg);
			gWeatherMsg = msg;
			gWeatherMsgFor = kWeather;
		}
		Tip("Release a forced weather back to the climate's own.");
		ImGui::SameLine();
		bool forceStorm = Data().SettingF("Shaders.Sandstorm.Main", "ForceStorm") != 0.0f;
		if (MenuWidgets::Checkbox("Force sandstorm", &forceStorm)) { Data().SetBool("Shaders.Sandstorm.Main", "ForceStorm", forceStorm); gNeedLoad = true; }
		Tip("Show the full sandstorm outdoors in any weather (the Sandstorm effect must be on). Same as Sandstorm > ForceStorm. Turn it off again before saving if you only wanted a look.");
		// Shortcuts to the effect pages people usually change per weather.
		static const char* const kWeatherEffects[][2] = { { "LUT", "Shaders.Lut" }, { "Fog", "Shaders.VolumetricFog" }, { "Sky", "Shaders.Sky" }, { "Sun", "@Sun" }, { "Clouds", "Shaders.VolumetricClouds" }, { "Tonemapping", "Shaders.Tonemapping" }, { "Lightning", "Shaders.Lightning" } };
		for (const auto& e : kWeatherEffects) {
			// on to the next line when the button would not fit
			ImGui::PushFont(MenuTheme::HeadingFont());
			const float w = ImGui::CalcTextSize(e[0]).x + ImGui::GetStyle().FramePadding.x * 2.0f;
			ImGui::PopFont();
			if (ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + w <= ImGui::GetWindowPos().x + ImGui::GetContentRegionMax().x) ImGui::SameLine();
			if (MenuWidgets::Button(e[0])) { gWeatherReturn = gSelected; gWeatherShortcut = e[1]; Select(e[1]); }
			Tip(std::string("Open the ") + e[0] + " page. Change values there, then come back here and save them to the weather's preset.");
		}
		DrawWeatherMessage(kWeather);

		ImGui::Spacing();
		if (ImGui::BeginTabBar("##weathertabs")) {
			if (MenuWidgets::BeginTabItem("Weathers")) {
				const float listW = std::min(240.0f * MenuBackend::Scale(), ImGui::GetContentRegionAvail().x * 0.4f);
				ImGui::BeginChild("##wleft", ImVec2(listW, 0), ImGuiChildFlags_None);
				DrawWeatherList(current);
				ImGui::EndChild();
				ImGui::SameLine();
				ImGui::BeginChild("##wright", ImVec2(0, 0), ImGuiChildFlags_None);
				if (weather) {
					ImGui::PushFont(MenuBackend::FontSemiBold());
					ImGui::TextUnformatted(gSelected.c_str() + 9);
					ImGui::PopFont();
					DrawWeatherTools(gSelected.substr(9));
					{
						// the cloud looks this weather draws from (CloudLooks.toml)
						std::vector<std::string> pool;
						const std::string source = Data().WeatherLookPool(gSelected.substr(9), pool);
						if (!source.empty()) {
							std::string list;
							for (const std::string& n : pool) list += (list.empty() ? "" : ", ") + n;
							ImGui::Spacing();
							ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted());
							ImGui::PushTextWrapPos(0.0f);
							ImGui::Text("Cloud looks (from %s): %s", source.c_str(), list.empty() ? "none" : list.c_str());
							ImGui::PopTextWrapPos();
							ImGui::PopStyleColor();
						}
					}
					ImGui::Spacing();
					ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted());
					ImGui::TextUnformatted("The weather's own values, for reference (read-only).");
					ImGui::PopStyleColor();
					for (size_t i = 0; i < gModel.tables.size(); i++) DrawTable(gModel.tables[i], (int)i, true);
				}
				else {
					ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted());
					ImGui::TextWrapped("Pick a weather on the left (the current one is in the accent color).");
					ImGui::PopStyleColor();
				}
				ImGui::EndChild();
				ImGui::EndTabItem();
			}
			if (MenuWidgets::BeginTabItem("Settings")) {
				ImGui::BeginChild("##wsettings", ImVec2(0, 0), ImGuiChildFlags_None);
				for (size_t i = 0; i < gWeatherSettings.tables.size(); i++) DrawTable(gWeatherSettings.tables[i], (int)i, false);
				ImGui::EndChild();
				ImGui::EndTabItem();
			}
			ImGui::EndTabBar();
		}
	}

	void DrawLocations() {
		if (gModelDirty || gModel.path != gSelected) BuildLocationsModel();

		DrawPageTitle("Locations");
		ImGui::Spacing();
		ImGui::BeginChild("##scroll", ImVec2(0, 0), ImGuiChildFlags_None);

		ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted());
		ImGui::Text("Presets and teleport: press %s for the Locations window.", Data().LocationsKeyName().c_str());
		ImGui::PopStyleColor();
		ImGui::Spacing();

		const LocationStatus& st = Data().LocStatus();
		if (!st.Warning.empty()) {
			ImGui::PushTextWrapPos(0.0f);
			ImGui::TextColored(MenuTheme::Warning(), "%s", st.Warning.c_str());
			ImGui::PopTextWrapPos();
			ImGui::Spacing();
		}

		for (size_t i = 0; i < gModel.tables.size(); i++) DrawTable(gModel.tables[i], (int)i, false);

		ImGui::EndChild();
	}

	// ---- Style page: the menu colors. Each change writes all style keys so the file is complete and the
	// old-default migration in SettingManager never mistakes a half-written section for an untouched one.
	struct StyleColor { const char* key; const char* label; const char* tip; const char* def; };
	const StyleColor kStyleColors[] = {
		{ "AccentColor", "Accent", "Checkmarks, sliders, selection and highlights.", "240,188,100" },
		{ "BackgroundColor", "Background", "The menu window.", "28,14,8" },
		{ "PanelColor", "Panels", "Sidebar, content area and popups.", "45,24,14" },
		{ "FrameColor", "Fields and buttons", "Input fields, buttons and table rows. Hover and pressed shades are derived from it.", "74,43,22" },
		{ "TextColor", "Text", "Text color. The muted and disabled shades are derived from it.", "255,244,214" },
		{ "CursorColor", "Cursor", "Mouse cursor color, used only when 'Cursor matches accent' is off.", "255,255,255" },
	};

	void CommitStyleString(const char* key, const std::string& value) {
		ConfigNode n;
		if (!Data().FillNode(n, "Main.Menu.Style", key)) return;
		strncpy(n.Value, value.c_str(), sizeof(n.Value) - 1);
		n.Value[sizeof(n.Value) - 1] = 0;
		Data().SetSetting(n);
	}

	std::string RgbString(const unsigned char* c) {
		char b[24];
		snprintf(b, sizeof(b), "%d,%d,%d", c[0], c[1], c[2]);
		return b;
	}

	// The colors before the western theme, kept as a second preset. Order of kStyleColors.
	const char* const kBlackBlue[] = { "40,140,255", "8,9,12", "14,17,24", "22,28,40", "226,232,242", "255,255,255" };

	// Writes the current values (with one replaced) and asks for a reload + theme refresh.
	void CommitStyle(const char* changedKey, const std::string& changedValue, bool cursorMatches) {
		for (const StyleColor& s : kStyleColors) {
			unsigned char cur[3];
			Data().StyleRgb(s.key, cur);
			CommitStyleString(s.key, !strcmp(s.key, changedKey) ? changedValue : RgbString(cur));
		}
		Data().SetBool("Main.Menu.Style", "CursorMatchesAccent", cursorMatches);
		CommitStyleString("Palette", "2");	// these colors were chosen: do not treat them as the old defaults
		gNeedLoad = true;
	}

	void DrawStyle() {
		DrawPageTitle("Style");
		ImGui::Spacing();
		ImGui::BeginChild("##scroll", ImVec2(0, 0), ImGuiChildFlags_None);
		ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted());
		ImGui::TextWrapped("Changes show right away. Save writes them to your settings file; Revert goes back to the last saved colors.");
		ImGui::PopStyleColor();
		ImGui::Spacing();

		const float labelW = 190.0f * MenuBackend::Scale();
		bool plain = Data().SettingF("Main.Menu.Style", "PlainFont") != 0.0f;
		if (MenuWidgets::Checkbox("Plain body font", &plain)) {
			Data().SetBool("Main.Menu.Style", "PlainFont", plain);
			gNeedLoad = true;
		}
		Tip("Body text in a plain font instead of Rye. Titles, buttons and tabs stay in Rye.");
		bool matches = Data().CursorMatchesAccent();
		for (const StyleColor& s : kStyleColors) {
			const bool cursorRow = !strcmp(s.key, "CursorColor");
			if (cursorRow) {
				if (MenuWidgets::Checkbox("Cursor matches accent", &matches)) CommitStyle("", "", matches);
				Tip("Draw the mouse cursor in the accent color. Turn off to pick its own color below.");
			}
			unsigned char c[3];
			Data().StyleRgb(s.key, c);
			float col[3] = { c[0] / 255.0f, c[1] / 255.0f, c[2] / 255.0f };
			ImGui::AlignTextToFramePadding();
			ImGui::TextUnformatted(s.label);
			Tip(s.tip);
			ImGui::SameLine(labelW);
			ImGui::SetNextItemWidth(-1);
			if (cursorRow && matches) ImGui::BeginDisabled();
			if (ImGui::ColorEdit3((std::string("##") + s.key).c_str(), col, ImGuiColorEditFlags_DisplayRGB | ImGuiColorEditFlags_InputRGB | ImGuiColorEditFlags_Uint8)) {
				unsigned char v[3] = { (unsigned char)(col[0] * 255.0f + 0.5f), (unsigned char)(col[1] * 255.0f + 0.5f), (unsigned char)(col[2] * 255.0f + 0.5f) };
				CommitStyle(s.key, RgbString(v), matches);
			}
			if (cursorRow && matches) ImGui::EndDisabled();
		}
		{
			float opacity = Data().SettingF("Main.Menu.Style", "EditOpacity");
			ImGui::AlignTextToFramePadding();
			ImGui::TextUnformatted("See-through opacity");
			Tip("Background opacity in see-through edit mode (" + Data().KeyName((int)Data().SettingF("Main.Menu.Keys", "KeySeeThrough")) + " while the menu is open): low values show the picture behind the menu as you edit.");
			ImGui::SameLine(labelW);
			ImGui::SetNextItemWidth(-1);
			if (MenuWidgets::SliderStepped("##EditOpacity", &opacity, 0.0f, 1.0f, "%.1f", MenuWidgets::FloatSliderStep(0.0f, 1.0f))) {
				char v[16];
				snprintf(v, sizeof(v), "%.2f", opacity);
				CommitStyleString("EditOpacity", v);
				gNeedLoad = true;
			}
		}

		ImGui::Spacing();
		ImGui::Separator();
		ImGui::Spacing();
		const float bw = 190.0f * MenuBackend::Scale();
		auto usePalette = [](const char* const* values) {
			int i = 0;
			for (const StyleColor& c : kStyleColors) CommitStyleString(c.key, values ? values[i++] : c.def);
			Data().SetBool("Main.Menu.Style", "CursorMatchesAccent", true);
			CommitStyleString("Palette", "2");
			gNeedLoad = true;
		};
		if (MenuWidgets::Button("Reset to western", ImVec2(bw, 0))) usePalette(nullptr);
		Tip("Puts all menu colors back to the western defaults (not saved until you press Save).");
		ImGui::SameLine();
		if (MenuWidgets::Button("Black & blue", ImVec2(bw, 0))) usePalette(kBlackBlue);
		Tip("The black and blue colors the menu had before (not saved until you press Save).");
		ImGui::TextDisabled("Save and Revert are in the bar at the top.");
		ImGui::EndChild();
	}

	// ---- Sun page: the sun disk colour (also the god rays' colour). Abide by weather = the weather's own sun colour;
	// Set manually = this colour whatever the weather says (Shaders.Sky.Main SunDiskForce / SunDiskForceR/G/B).
	void SetSunValue(const char* key, const std::string& value) {
		ConfigNode n;
		if (!Data().FillNode(n, "Shaders.Sky.Main", key)) return;
		strncpy(n.Value, value.c_str(), sizeof(n.Value) - 1);
		n.Value[sizeof(n.Value) - 1] = 0;
		Data().SetSetting(n);
		gNeedLoad = true;
	}

	void SetSunBool(const char* key, bool value) {
		Data().SetBool("Shaders.Sky.Main", key, value);
		gNeedLoad = true;
	}

	void DrawSun() {
		if (!gWeatherReturn.empty() && gSelected == gWeatherShortcut) {
			const bool toWeather = IsWeatherPath(gWeatherReturn);
			const std::string label = toWeather ? "< Back to " + gWeatherReturn.substr(9) : std::string("< Back to Weather");
			if (MenuWidgets::Button(label.c_str())) { const std::string back = gWeatherReturn; Select(back); return; }
			Tip("Back to the Weather page, to save these values to the weather's preset.");
		}
		DrawPageTitle("Sun");
		ImGui::Spacing();
		ImGui::BeginChild("##scroll", ImVec2(0, 0), ImGuiChildFlags_None);
		ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted());
		ImGui::TextWrapped("The colour of the sun disk and of the god rays. Abide by weather uses each weather's own sun colour. Set manually uses the colour below whatever the weather says. To keep a colour for one weather, force that weather on the Weather page, open this page from its Sun button, then save the NVR preset there.");
		ImGui::PopStyleColor();
		ImGui::Spacing();

		const bool forced = Data().SettingF("Shaders.Sky.Main", "SunDiskForce") != 0.0f;
		if (!forced) { ImGui::PushStyleColor(ImGuiCol_Button, MenuTheme::Accent()); ImGui::PushStyleColor(ImGuiCol_ButtonHovered, MenuTheme::Accent()); ImGui::PushStyleColor(ImGuiCol_ButtonActive, MenuTheme::Accent()); ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Background()); }
		if (MenuWidgets::Button("Abide by weather")) SetSunBool("SunDiskForce", false);
		if (!forced) ImGui::PopStyleColor(4);
		Tip("The sun disk and god rays take the weather's own sun colour.");
		ImGui::SameLine();
		if (forced) { ImGui::PushStyleColor(ImGuiCol_Button, MenuTheme::Accent()); ImGui::PushStyleColor(ImGuiCol_ButtonHovered, MenuTheme::Accent()); ImGui::PushStyleColor(ImGuiCol_ButtonActive, MenuTheme::Accent()); ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Background()); }
		if (MenuWidgets::Button("Set manually (ignore weather)")) SetSunBool("SunDiskForce", true);
		if (forced) ImGui::PopStyleColor(4);
		Tip("The sun disk and god rays use the colour below, whatever the weather says.");
		ImGui::Spacing();

		float col[3] = { Data().SettingF("Shaders.Sky.Main", "SunDiskForceR") / 255.0f, Data().SettingF("Shaders.Sky.Main", "SunDiskForceG") / 255.0f, Data().SettingF("Shaders.Sky.Main", "SunDiskForceB") / 255.0f };
		const float labelW = 190.0f * MenuBackend::Scale();
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted("Sun colour");
		ImGui::SameLine(labelW);
		ImGui::SetNextItemWidth(-1);
		ImGui::BeginDisabled(!forced);
		if (ImGui::ColorEdit3("##suncolor", col, ImGuiColorEditFlags_DisplayRGB | ImGuiColorEditFlags_InputRGB | ImGuiColorEditFlags_Uint8)) {
			SetSunValue("SunDiskForceR", std::to_string((int)(col[0] * 255.0f + 0.5f)));
			SetSunValue("SunDiskForceG", std::to_string((int)(col[1] * 255.0f + 0.5f)));
			SetSunValue("SunDiskForceB", std::to_string((int)(col[2] * 255.0f + 0.5f)));
		}
		ImGui::EndDisabled();
		Tip("Used while Set manually is on. Click the swatch for the colour picker.");

		// hex code: type or paste #RRGGBB (Enter applies), Copy puts the current code on the clipboard
		{
			static char hex[16] = "";
			char now[16];
			snprintf(now, sizeof(now), "#%02X%02X%02X", (int)(col[0] * 255.0f + 0.5f), (int)(col[1] * 255.0f + 0.5f), (int)(col[2] * 255.0f + 0.5f));
			ImGui::AlignTextToFramePadding();
			ImGui::TextUnformatted("Hex code");
			ImGui::SameLine(labelW);
			ImGui::SetNextItemWidth(140.0f * MenuBackend::Scale());
			ImGui::BeginDisabled(!forced);
			static bool editing = false;
			if (!editing) strcpy(hex, now);
			if (ImGui::InputText("##sunhex", hex, sizeof(hex), ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CharsUppercase)) {
				unsigned r = 0, g = 0, b = 0;
				const char* h = hex[0] == '#' ? hex + 1 : hex;
				if (strlen(h) == 6 && sscanf(h, "%2x%2x%2x", &r, &g, &b) == 3) {
					SetSunValue("SunDiskForceR", std::to_string(r));
					SetSunValue("SunDiskForceG", std::to_string(g));
					SetSunValue("SunDiskForceB", std::to_string(b));
				}
				strcpy(hex, now);
			}
			editing = ImGui::IsItemActive();
			Tip("Type or paste a hex colour such as #F08214 and press Enter.");
			ImGui::SameLine();
			if (MenuWidgets::Button("Copy")) ImGui::SetClipboardText(now);
			Tip("Copy this colour's hex code.");
			ImGui::EndDisabled();
		}
		ImGui::Spacing();

		bool mojave = Data().SettingF("Shaders.Sky.Main", "SunDiskWeatherColor") != 0.0f;
		if (MenuWidgets::Checkbox("Tint disk with weather colour", &mojave)) SetSunBool("SunDiskWeatherColor", mojave);
		Tip("Draw the disk tinted with the weather's sun colour at all times instead of NVR's sunset colour boost. Turned on by Set manually too.");
		ImGui::TextDisabled("Save and Revert are in the bar at the top.");
		ImGui::EndChild();
	}

	// ---- Sky colours page (Shaders.SkyColors): presets own the outdoor colours the weather normally sets.
	// Keys and order match SkyColors.cpp (TESWeather colour order; tables in the record's ColorTime order).
	const char* const kSkyMain = "Shaders.SkyColors.Main";
	const char* const kSkyTypeKeys[10] = { "SkyUpper", "Fog", "CloudsLower", "Ambient", "Sunlight", "Sun", "Stars", "SkyLower", "Horizon", "CloudsUpper" };
	const char* const kSkyTypeNames[10] = { "Sky (upper)", "Fog", "Clouds lower", "Ambient light", "Sunlight", "Sun disk", "Stars", "Sky (lower)", "Horizon", "Clouds upper" };
	const char* const kSkyTypeTips[10] = {
		"Top of the sky dome.",
		"Distant fog and the background colour. Underwater the game still uses the water's fog.",
		"The weather's 'clouds lower' colour (NVR's sky shader reads it).",
		"Ambient light: the shaded sides of everything outdoors.",
		"Sunlight: the colour of the sun's light on everything outdoors (and of the moon light at night).",
		"The sun disk.",
		"Stars.",
		"Lower part of the sky dome.",
		"Horizon band.",
		"The weather's 'clouds upper' colour (NVR's sky shader reads it)." };
	const char* const kSkyTimeSections[5] = { "Shaders.SkyColors.Sunrise", "Shaders.SkyColors.Day", "Shaders.SkyColors.Sunset", "Shaders.SkyColors.Night", "Shaders.SkyColors.HighNoon" };
	const char* const kSkyTimeNames[5] = { "Sunrise", "Day", "High noon", "Sunset", "Night" };	// tabs, in day order
	const int kSkyTimeOrder[5] = { 0, 1, 4, 2, 3 };	// tab -> table index
	int gSkyTab = 1;				// Day
	std::string gSkyMsg;
	bool gSkyMsgError = false;

	// A number as the page shows it: the preset's value when it sets the key, else the game's.
	float ValueF(const char* section, const char* key) {
		if (gPreset) if (const std::string* v = gPreset->Get(section, key)) return ParseBool(*v) && atof(v->c_str()) == 0.0 ? 1.0f : (float)atof(v->c_str());
		return Data().SettingF(section, key);
	}

	void SetBoolValue(const char* section, const char* key, bool value) {
		if (gPreset) { gPreset->Set(section, key, value ? "true" : "false"); return; }
		Data().SetBool(section, key, value);
		gNeedLoad = true;
	}

	void SetSkyValue(const char* section, const char* key, const std::string& value) {
		ConfigNode n;
		if (!Data().FillNode(n, section, key)) return;
		if (gPreset) { gPreset->Set(section, key, PresetValue(n.Type, value)); return; }
		strncpy(n.Value, value.c_str(), sizeof(n.Value) - 1);
		n.Value[sizeof(n.Value) - 1] = 0;
		Data().SetSetting(n);
		gNeedLoad = true;
	}

	// One colour row: the three 0-255 keys <prefix>R/G/B of a section.
	void SkyColorRow(const char* section, const std::string& prefix, const char* label, const char* tip, float labelW) {
		const std::string r = prefix + "R", g = prefix + "G", b = prefix + "B";
		float col[3] = { ValueF(section, r.c_str()) / 255.0f, ValueF(section, g.c_str()) / 255.0f, ValueF(section, b.c_str()) / 255.0f };
		const bool had = gPreset && (gPreset->Get(section, r) || gPreset->Get(section, g) || gPreset->Get(section, b));
		const float removeW = gPreset ? ImGui::CalcTextSize("Remove").x + ImGui::GetStyle().FramePadding.x * 2.0f : 0.0f;
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted(label);
		Tip(tip);
		ImGui::SameLine(labelW);
		ImGui::SetNextItemWidth(gPreset ? -(removeW + ImGui::GetStyle().ItemSpacing.x) : -1.0f);
		ImGui::PushID(prefix.c_str());
		if (ImGui::ColorEdit3("##c", col, ImGuiColorEditFlags_DisplayRGB | ImGuiColorEditFlags_InputRGB | ImGuiColorEditFlags_Uint8)) {
			SetSkyValue(section, r.c_str(), std::to_string((int)(col[0] * 255.0f + 0.5f)));
			SetSkyValue(section, g.c_str(), std::to_string((int)(col[1] * 255.0f + 0.5f)));
			SetSkyValue(section, b.c_str(), std::to_string((int)(col[2] * 255.0f + 0.5f)));
		}
		if (had) {
			ImGui::SameLine();
			if (MenuWidgets::Button("Remove", ImVec2(removeW, 0))) { gPreset->Remove(section, r); gPreset->Remove(section, g); gPreset->Remove(section, b); }
			Tip("Take this colour out of the preset.");
		}
		else if (gPreset) { ImGui::SameLine(); ImGui::Dummy(ImVec2(removeW, 0)); }
		ImGui::PopID();
	}

	// Sandstorm page: ready dust colours (they fill DustColor, each grain's single scattering albedo).
	void DrawSandstormColours() {
		static const char* const section = "Shaders.Sandstorm.Main";
		struct Dust { const char* name; float colour[3]; };
		static const Dust dusts[] = {
			{ "Mojave sand",  { 0.97f, 0.89f, 0.83f } },	// from the sand photos
			{ "Red dust",     { 0.96f, 0.80f, 0.72f } },
			{ "Grey ash",     { 0.78f, 0.77f, 0.76f } },
			{ "Pale gypsum",  { 0.97f, 0.95f, 0.91f } },
			{ "Night dust",   { 0.74f, 0.77f, 0.86f } },
		};
		char number[32];
		auto set = [&](const char* key, float value) { snprintf(number, sizeof(number), "%g", value); SetSkyValue(section, key, number); };

		ImGui::SeparatorText("Dust colours");
		for (int p = 0; p < IM_ARRAYSIZE(dusts); p++) {
			if (p) ImGui::SameLine();
			if (!MenuWidgets::Button(dusts[p].name)) continue;
			set("DustColorR", dusts[p].colour[0]); set("DustColorG", dusts[p].colour[1]); set("DustColorB", dusts[p].colour[2]);
		}
		ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted());
		ImGui::TextWrapped("A button fills the dust's colour. Warmth and MaxSaturation set how strongly it shows. Per weather: force the weather on the Weather page, pick a colour here, then save that weather's NVR preset there.");
		ImGui::PopStyleColor();
	}

	// Lightning page: the colour mode, the four palette colours with their weights, and ready palettes (they fill the slots).
	void DrawLightningColours() {
		static const char* const section = "Shaders.Lightning.Colour";
		static const char* const modes[3] = { "Stock blue-white", "Weather's lightning colour", "Palette (random per strike)" };
		struct Palette { const char* name; int colour[4][3]; float weight[4]; };
		static const Palette palettes[] = {
			{ "Classic",           { { 225, 232, 255 }, { 170, 195, 255 }, { 255, 255, 255 }, { 140, 170, 255 } }, { 3, 2, 1, 1 } },
			{ "Violet storm",      { { 170, 110, 255 }, { 210, 150, 255 }, { 120, 100, 255 }, { 235, 225, 255 } }, { 3, 2, 2, 1 } },
			{ "Red wasteland",     { { 255,  70,  50 }, { 255, 120,  70 }, { 200,  30,  40 }, { 255, 200, 180 } }, { 3, 2, 1, 1 } },
			{ "Radioactive green", { { 110, 255,  80 }, { 170, 255,  60 }, {  60, 230, 140 }, { 220, 255, 210 } }, { 3, 2, 1, 1 } },
			{ "Dust orange",       { { 255, 150,  50 }, { 255, 190,  90 }, { 230, 110,  40 }, { 255, 225, 180 } }, { 3, 2, 1, 1 } },
		};
		char number[32];
		auto set = [&](const std::string& key, float value) { snprintf(number, sizeof(number), "%g", value); SetSkyValue(section, key.c_str(), number); };
		const float labelW = 190.0f * MenuBackend::Scale();

		ImGui::SeparatorText("Lightning colours");
		int mode = (int)ValueF(section, "Mode");
		if (mode < 0 || mode > 2) mode = 0;
		ImGui::SetNextItemWidth(260.0f * MenuBackend::Scale());
		if (ImGui::Combo("Mode##lcolour", &mode, modes, 3)) set("Mode", (float)mode);
		Tip("Stock blue-white: the cold white of before. Weather's lightning colour: the colour the weather itself sets. Palette: each strike picks one of the four colours below by weight.");

		for (int p = 0; p < IM_ARRAYSIZE(palettes); p++) {
			if (p) ImGui::SameLine();
			if (!MenuWidgets::Button(palettes[p].name)) continue;
			set("Mode", 2.0f);
			set("CoreTint", 0.5f);
			for (int i = 0; i < 4; i++) {
				const std::string slot = "Colour" + std::to_string(i + 1);
				set(slot + "R", (float)palettes[p].colour[i][0]);
				set(slot + "G", (float)palettes[p].colour[i][1]);
				set(slot + "B", (float)palettes[p].colour[i][2]);
				set("Weight" + std::to_string(i + 1), palettes[p].weight[i]);
			}
		}
		ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted());
		ImGui::TextWrapped("A palette button fills the four colours and switches to Palette. Per weather: force the weather on the Weather page, set the colours here, then save that weather's NVR preset there.");
		ImGui::PopStyleColor();

		ImGui::BeginDisabled(mode != 2);
		for (int i = 0; i < 4; i++) {
			const std::string n = std::to_string(i + 1);
			SkyColorRow(section, "Colour" + n, ("Colour " + n).c_str(), "A colour a strike can take. The brightness of the strike comes from the settings, not from how dark the colour is.", labelW);
			float weight = ValueF(section, ("Weight" + n).c_str());
			ImGui::AlignTextToFramePadding();
			ImGui::TextUnformatted(("Weight " + n).c_str());
			ImGui::SameLine(labelW);
			ImGui::SetNextItemWidth(-1);
			if (ImGui::SliderFloat(("##lweight" + n).c_str(), &weight, 0.0f, 10.0f, "%.1f")) set("Weight" + n, weight);
			Tip("How often this colour is picked compared with the others. 0 leaves it out.");
		}
		float variation = ValueF(section, "Variation");
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted("Variation");
		ImGui::SameLine(labelW);
		ImGui::SetNextItemWidth(-1);
		if (ImGui::SliderFloat("##lvariation", &variation, 0.0f, 1.0f, "%.2f")) set("Variation", variation);
		Tip("Random shift of the colour for each strike.");
		ImGui::EndDisabled();
		ImGui::BeginDisabled(mode == 0);
		float coreTint = ValueF(section, "CoreTint");
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted("Core tint");
		ImGui::SameLine(labelW);
		ImGui::SetNextItemWidth(-1);
		if (ImGui::SliderFloat("##lcoretint", &coreTint, 0.0f, 1.0f, "%.2f")) set("CoreTint", coreTint);
		Tip("How far the bolt's white core takes the strike's colour. 0 keeps the core near white.");
		ImGui::EndDisabled();
		ImGui::Spacing();
	}

	void DrawSkyColors() {
		DrawPageTitle("Sky colours");
		ImGui::Spacing();
		ImGui::BeginChild("##scroll", ImVec2(0, 0), ImGuiChildFlags_None);
		ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted());
		ImGui::TextWrapped("The outdoor colours the weather normally sets: sky, fog, ambient light, sunlight, sun, stars, horizon and the vanilla cloud layers. "
			"With 'Use the weather's colours' off, the tables below set them instead, and everything follows: lighting, fog, sky, NVR's shaders. "
			"Exteriors only. The tables blend through location, weather and time presets like any other NVR value. "
			"Per-weather colours (stormy skies for storms): force the weather on the Weather page, copy or edit here, then save that weather's NVR preset there.");
		ImGui::PopStyleColor();
		ImGui::Spacing();

		bool useWeather = ValueF(kSkyMain, "UseWeatherColours") != 0.0f;
		if (ToggleSwitch("##useweather", &useWeather)) SetBoolValue(kSkyMain, "UseWeatherColours", useWeather);
		Tip("On (default): colours come from the weather, stock picture, nothing is changed. Off: from the tables below. Empty tables are filled from the current weather the first time they are used, so turning this off looks the same until you edit a colour.");
		ImGui::SameLine();
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted("Use the weather's colours");
		MenuNode stockNode;
		const bool stockOn = Data().FillNode(stockNode, "Main.Main.Compat", "OriginalBehaviour") && atoi(stockNode.Value) != 0;
		if (!useWeather && stockOn) ImGui::TextColored(MenuTheme::Warning(), "Stock NVR (Compat.OriginalBehaviour) is on: the tables are not used.");

		const float labelW = 190.0f * MenuBackend::Scale();
		ImGui::BeginDisabled(useWeather);
		{
			float strength = ValueF(kSkyMain, "Strength");
			ImGui::AlignTextToFramePadding();
			ImGui::TextUnformatted("Strength");
			ImGui::SameLine(labelW);
			ImGui::SetNextItemWidth(-1);
			if (ImGui::SliderFloat("##strength", &strength, 0.0f, 1.0f, "%.2f")) {
				char v[32];
				snprintf(v, sizeof(v), "%.3f", strength);
				SetSkyValue(kSkyMain, "Strength", v);
			}
			Tip("0 = the weather's colours, 1 = the tables. 0.2 is a nudge toward the tables.");
			bool flash = ValueF(kSkyMain, "KeepLightningFlash") != 0.0f;
			if (MenuWidgets::Checkbox("Keep the lightning flash", &flash)) SetBoolValue(kSkyMain, "KeepLightningFlash", flash);
			Tip("Add the weather's lightning flash on top of the table's sunlight, ambient and lowest cloud layer.");
		}
		ImGui::EndDisabled();
		ImGui::Spacing();

		if (!gPreset) {	// the copy buttons write the settings in the game
			if (MenuWidgets::Button("Copy from current weather")) {
				gSkyMsgError = !Data().SkyColorsCopyWeather(gSkyMsg);
				gNeedLoad = true;
			}
			Tip("Fill all five tables with the current weather's own colours (from its record). Save to keep them.");
			ImGui::SameLine();
			if (MenuWidgets::Button("Copy current colours into this time")) {
				gSkyMsgError = !Data().SkyColorsCopyCurrent(kSkyTimeOrder[gSkyTab], gSkyMsg);
				gNeedLoad = true;
			}
			Tip("Copy the colours on screen right now (weather, time of day and Strength blended) into the time table below.");
			if (!gSkyMsg.empty()) {
				if (gSkyMsgError) ImGui::TextColored(MenuTheme::Warning(), "%s", gSkyMsg.c_str());
				else ImGui::TextDisabled("%s", gSkyMsg.c_str());
			}
			ImGui::Spacing();
		}

		if (ImGui::BeginTabBar("##skytimes")) {
			for (int i = 0; i < 5; i++) {
				if (!MenuWidgets::BeginTabItem(kSkyTimeNames[i])) continue;
				gSkyTab = i;
				const char* section = kSkyTimeSections[kSkyTimeOrder[i]];
				ImGui::PushID(i);
				for (int c = 0; c < 10; c++) SkyColorRow(section, kSkyTypeKeys[c], kSkyTypeNames[c], kSkyTypeTips[c], labelW);
				ImGui::Spacing();
				for (int l = 0; l < 4; l++) {
					const std::string prefix = "Cloud" + std::to_string(l);
					const std::string label = "Cloud layer " + std::to_string(l);
					SkyColorRow(section, prefix, label.c_str(), "A vanilla cloud layer (the weather's cloud texture colour). Layer 0 is the lowest.", labelW);
				}
				ImGui::PopID();
				ImGui::EndTabItem();
			}
			ImGui::EndTabBar();
		}
		ImGui::TextDisabled("The game blends Sunrise -> Day -> High noon -> Day -> Sunset -> Night with the climate's times. Save and Revert are at the top.");
		ImGui::EndChild();
	}

	// ---- Keybinds page: every setting that holds a DirectInput scancode. Rebind captures the next key press from the
	// same DirectInput snapshot the game reads, so the stored numbers are exactly what the settings expect.
	struct Binding { const char* group; const char* section; const char* key; const char* tip; bool canClear; };
	const Binding kBindings[] = {
		{ "Menu", "Main.Menu.Keys", "KeyEnable", "Opens and closes this menu.", false },	// 0 would lock the menu away
		{ "Menu", "Main.Menu.Keys", "KeyLocations", "Opens and closes the Locations window.", true },
		{ "Menu", "Main.Menu.Keys", "KeySeeThrough", "While the menu is open: see-through edit mode (faint backgrounds, so you see the picture change as you edit). Opacity: Style page, EditOpacity.", true },
		{ "Menu", "Main.Menu.Keys", "KeySave", "Saves the settings while the menu is open.", true },
		{ "Occlusion culling", "Main.Main.Occlusion", "ToggleKey", "With DevTools: turns occlusion culling on and off while you play.", true },
		{ "Occlusion culling", "Main.Main.OcclusionTuning", "CompareKey", "With DevTools: switches one occlusion feature at a time.", true },
		{ "Tools", "Main.Main.Misc", "ScreenshotKey", "Screenshot without the HUD (saved as jpg).", true },
		{ "Tools", "Main.Develop.Main", "TraceShaders", "With DebugMode: prints the used shaders to the log.", true },
		{ "Tools", "Main.FlyCam.Main", "KeyAdd", "Fly camera: raise the speed step.", true },
		{ "Tools", "Main.FlyCam.Main", "KeySubtract", "Fly camera: lower the speed step.", true },
	};
	constexpr int kBindingCount = (int)(sizeof(kBindings) / sizeof(kBindings[0]));
	int gRebind = -1;	// binding waiting for a key

	int BindingValue(const Binding& b) {
		ConfigNode n;
		return Data().FillNode(n, b.section, b.key) ? atoi(n.Value) : 0;
	}

	int BindingDefault(const Binding& b) {
		ConfigNode n;
		std::string d;
		if (!Data().FillNode(n, b.section, b.key) || !Data().DefaultValue(n, false, d)) return 0;
		return atoi(d.c_str());
	}

	void SetBinding(const Binding& b, int value) {
		ConfigNode n;
		if (!Data().FillNode(n, b.section, b.key)) return;
		snprintf(n.Value, sizeof(n.Value), "%d", value);
		Data().SetSetting(n);
		gNeedLoad = true;
	}

	void StopRebind() {
		if (gRebind >= 0) Data().CancelKeyCapture();
		gRebind = -1;
	}

	void DrawKeybinds() {
		if (gRebind >= 0) {
			const int k = Data().PollCapturedKey();
			if (k >= 0) {
				if (k != 1) SetBinding(kBindings[gRebind], k);	// 1 = Esc: cancel
				gRebind = -1;
			}
		}

		MenuWidgets::PageHeader("Keybinds", "Rebind, then press the new key (Esc cancels). Keys apply at once; Save keeps them.");
		ImGui::Spacing();
		ImGui::BeginChild("##scroll", ImVec2(0, 0), ImGuiChildFlags_None);

		const ImGuiStyle& style = ImGui::GetStyle();
		const float s = MenuBackend::Scale();
		const float btnPad = style.FramePadding.x * 2.0f + 8.0f * s;
		const float rebindW = ImGui::CalcTextSize("Rebind").x + btnPad;
		const float clearW = ImGui::CalcTextSize("Clear").x + btnPad;
		const float resetW = ImGui::CalcTextSize("Reset").x + btnPad;
		float nameW = 0.0f;
		for (const Binding& b : kBindings) nameW = std::max(nameW, ImGui::CalcTextSize(b.key).x);

		int value[kBindingCount];
		for (int i = 0; i < kBindingCount; i++) value[i] = BindingValue(kBindings[i]);

		const char* group = "";
		for (int i = 0; i < kBindingCount; i++) {
			const Binding& b = kBindings[i];
			if (strcmp(group, b.group)) {
				group = b.group;
				ImGui::SeparatorText(group);
			}
			const bool capturing = gRebind == i;
			const int def = BindingDefault(b);
			ImGui::PushID(i);

			ImGui::AlignTextToFramePadding();
			ImGui::TextUnformatted(b.key);
			ImGui::SameLine(nameW + 28.0f * s);

			// key name
			ImGui::AlignTextToFramePadding();
			const float keyX = nameW + 28.0f * s;
			const float keyW = 150.0f * s;
			if (capturing) ImGui::TextColored(MenuTheme::Accent(), "Press a key...");
			else if (value[i] == 0) { ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted()); ImGui::TextUnformatted("None"); ImGui::PopStyleColor(); }
			else ImGui::Text("%s", Data().KeyName(value[i]).c_str());
			ImGui::SameLine(keyX + keyW);
			if (!capturing && value[i] != 0) {
				ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted());
				ImGui::Text("(%d)", value[i]);
				ImGui::PopStyleColor();
				ImGui::SameLine(keyX + keyW + 56.0f * s);
			}
			else ImGui::SameLine(keyX + keyW + 56.0f * s);

			// buttons
			if (capturing) {
				if (MenuWidgets::Button("Cancel", ImVec2(rebindW, 0))) StopRebind();
			}
			else if (MenuWidgets::Button("Rebind", ImVec2(rebindW, 0))) {
				StopRebind();
				gRebind = i;
				Data().BeginKeyCapture();
			}
			Tip(std::string(b.tip) + "\n\nSetting: " + b.section + "." + b.key);
			ImGui::SameLine();
			ImGui::BeginDisabled(!b.canClear || value[i] == 0 || capturing);
			if (MenuWidgets::Button("Clear", ImVec2(clearW, 0))) SetBinding(b, 0);
			ImGui::EndDisabled();
			Tip(b.canClear ? "Unbind this key (0)." : "This key cannot be cleared: without it the menu could not be opened.");
			ImGui::SameLine();
			ImGui::BeginDisabled(value[i] == def || capturing);
			if (MenuWidgets::Button("Reset", ImVec2(resetW, 0))) SetBinding(b, def);
			ImGui::EndDisabled();
			Tip("Back to the default: " + (def ? Data().KeyName(def) : std::string("None")));

			// the same key on another binding: allowed, but said out loud
			std::string also;
			if (value[i] != 0)
				for (int j = 0; j < kBindingCount; j++)
					if (j != i && value[j] == value[i]) also += (also.empty() ? "" : ", ") + std::string(kBindings[j].key);
			if (!also.empty()) {
				ImGui::SameLine();
				ImGui::AlignTextToFramePadding();
				ImGui::TextColored(MenuTheme::Warning(), "Also used by %s", also.c_str());
				Tip("Both bindings react to this key. That is allowed, but usually not what you want.");
			}
			ImGui::PopID();
		}
		ImGui::EndChild();
	}

	void DrawPerformance() {
		if (gModelDirty || gModel.path != gSelected) BuildPerformanceModel();

		DrawPageTitle("Performance");
		ImGui::Spacing();
		ImGui::BeginChild("##scroll", ImVec2(0, 0), ImGuiChildFlags_None);

		for (size_t i = 0; i < gModel.tables.size(); i++) {
			DrawTable(gModel.tables[i], (int)i, false);
			if (gModel.tables[i].title == "Occlusion culling") {	// state of the built-in module (Enabled and the Throttle switches need a restart)
				ImGui::TextDisabled("%s Enabled needs a restart; the other rows apply at once.", Data().OcclusionStatus().c_str());
			}
		}

		ImGui::SeparatorText("Timings (ms per frame)");
		std::vector<MenuTiming> rows;
		float shadowMaps = 0;
		Data().Timings(rows, shadowMaps);
		std::sort(rows.begin(), rows.end(), [](const MenuTiming& a, const MenuTiming& b) { return a.total > b.total; });

		if (ImGui::BeginTable("##timings", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_PadOuterX)) {
			const float numW = ImGui::CalcTextSize("0.0000").x + ImGui::GetStyle().CellPadding.x * 2.0f + 28.0f * MenuBackend::Scale();
			ImGui::TableSetupColumn("Effect", ImGuiTableColumnFlags_WidthStretch, 1.0f);
			ImGui::TableSetupColumn("Constants", ImGuiTableColumnFlags_WidthFixed, numW);
			ImGui::TableSetupColumn("Render", ImGuiTableColumnFlags_WidthFixed, numW);
			ImGui::TableSetupColumn("Total", ImGuiTableColumnFlags_WidthFixed, numW);
			MenuWidgets::TableHeadersRow();
			auto num = [](float v) {
				char buf[24];
				snprintf(buf, sizeof(buf), "%.4f", v);
				ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(buf).x));
				ImGui::TextUnformatted(buf);
			};
			float sum = 0;
			for (const MenuTiming& r : rows) {
				ImGui::TableNextRow();
				ImGui::TableNextColumn(); ImGui::TextUnformatted(r.name.c_str());
				ImGui::TableNextColumn(); num(r.update);
				ImGui::TableNextColumn(); num(r.render);
				ImGui::TableNextColumn(); num(r.total);
				sum += r.total;
			}
			ImGui::TableNextRow();
			ImGui::TableNextColumn(); ImGui::TextColored(MenuTheme::Accent(), "Shadow maps");
			ImGui::TableNextColumn();
			ImGui::TableNextColumn(); num(shadowMaps);
			ImGui::TableNextColumn(); num(shadowMaps);
			ImGui::TableNextRow();
			ImGui::TableNextColumn(); ImGui::TextColored(MenuTheme::Accent(), "Sum of the above");
			ImGui::TableNextColumn();
			ImGui::TableNextColumn();
			ImGui::TableNextColumn(); num(sum);
			ImGui::EndTable();
		}
		ImGui::EndChild();
	}

#ifdef NVR_DEV
	// One key: a row the Performance preset overrides is written into the preset (as the normal pages do).
	void WriteFeatureKey(const OurFeatures::KeyRef& k, const char* value) {
		MenuNode n;
		if (!Data().FillNode(n, k.section, k.key)) return;
		strncpy(n.Value, value, sizeof(n.Value) - 1);
		n.Value[sizeof(n.Value) - 1] = 0;
		if (Data().IsPresetOverridden(k.section, k.key)) Data().SetPresetSetting(n);
		else Data().SetSetting(n);
		gNeedLoad = true;
	}
#endif

	// ------------------------------------------------------------------ sidebar

	bool DrawItemRow(const Item& item, bool showSwitch) {
		const bool selected = gSelected == item.path || (item.path == kWeather && IsWeatherPath(gSelected));
		// preset editor: how many of the preset's keys belong to this entry
		int used = 0;
		if (gPreset) {
			const std::string prefix = Lower(item.path == kSkyColors ? std::string("Shaders.SkyColors") : item.path) + ".";
			for (const Locations::IniDocument::Item& i : gPreset->Items()) if (Lower(i.section + ".").compare(0, prefix.size(), prefix) == 0) used++;
		}
		ImGui::PushID(item.path.c_str());
		bool clicked = false;

		const float switchW = MenuWidgets::ToggleSwitchWidth();
		const float rowW = ImGui::GetContentRegionAvail().x;
		const float pad = ImGui::GetStyle().FramePadding.x + 2.0f;

		const float x0 = ImGui::GetCursorPosX();	// SameLine offsets count from the window edge, not from the padding
		ImGui::SetNextItemAllowOverlap();
		if (ImGui::Selectable("##row", selected, ImGuiSelectableFlags_None, ImVec2(0, ImGui::GetFrameHeight()))) clicked = true;
		const ImVec2 after = ImGui::GetCursorPos();
		if (selected) ImGui::GetWindowDrawList()->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), ImGui::GetColorU32(MenuTheme::Accent()), ImGui::GetStyle().FrameRounding);

		ImGui::SameLine(x0 + pad);
		ImGui::AlignTextToFramePadding();
		const float textW = rowW - pad - 4.0f - (showSwitch ? switchW + ImGui::GetStyle().ItemSpacing.x : 0.0f);
		if (used) ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Accent());
		const std::string label = used ? DisplayName(item.name) + "  (" + std::to_string(used) + ")" : DisplayName(item.name);
		if (MenuWidgets::Ellipsized(label, textW)) Tip(label);
		if (used) ImGui::PopStyleColor();

		if (showSwitch && gPreset) {
			ImGui::SameLine(x0 + rowW - switchW - 2.0f);
			const std::string section = item.path + ".Status";
			const std::string* v = gPreset->Get(section, "Enabled");
			bool on = v ? ParseBool(*v) : IsShaderEnabledCached(item.name);
			if (!v) ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * 0.45f);
			if (ToggleSwitch("##sw", &on)) gPreset->Set(section, "Enabled", on ? "true" : "false");
			if (!v) ImGui::PopStyleVar();
			Tip(v ? "This preset turns the effect on or off." : "The preset leaves this switch alone (faded). Click to make the preset set it.");
		}
		else if (showSwitch) {
			ImGui::SameLine(x0 + rowW - switchW - 2.0f);
			const bool forced = IsStockForced(item.name);
			bool on = IsShaderEnabledCached(item.name) && !forced;
			ImGui::BeginDisabled(forced);
			if (ToggleSwitch("##sw", &on)) SwitchShader(item.name);
			ImGui::EndDisabled();
			if (forced) Tip("Forced off by Compat.OriginalBehaviour (Main > Main).");
		}
		ImGui::SetCursorPos(after);
		ImGui::PopID();
		if (clicked) Select(item.path);
		return clicked;
	}

	void DrawSidebar() {
		const ImGuiStyle& style = ImGui::GetStyle();
		// The general pages stay in a footer so they never scroll away.
		const float footerRows = gPreset ? 1.0f : 7.0f;
		const float footerH = ImGui::GetFrameHeight() * footerRows + style.ItemSpacing.y * (footerRows + 1.0f) + 2.0f;
		ImGui::BeginChild("##list", ImVec2(0, -footerH), ImGuiChildFlags_None);

		const std::string q = Lower(gPreset ? gPresetSearch : gSearch);
		if (!q.empty()) {
			bool any = false;
			for (const Category& c : gCategories) {
				if (gPreset && c.name != "Shaders") continue;
				for (const Item& i : c.items) {
					bool match = Lower(i.name).find(q) != std::string::npos;
					if (!match && !c.items.empty()) {
						auto e = std::find_if(gSearchIndex.begin(), gSearchIndex.end(), [&](const SearchEntry& s) { return s.path == i.path; });
						match = e != gSearchIndex.end() && e->blob.find(q) != std::string::npos;
					}
					if (!match) continue;
					any = true;
					ImGui::PushID(i.path.c_str());
					if (ImGui::Selectable("##r", gSelected == i.path, ImGuiSelectableFlags_None, ImVec2(0, ImGui::GetFrameHeight() * 1.6f))) Select(i.path);
					ImGui::SameLine(style.FramePadding.x + 2.0f);
					ImGui::BeginGroup();
					MenuWidgets::Ellipsized(i.name, ImGui::GetContentRegionAvail().x - 4.0f);
					ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted());
					ImGui::TextUnformatted(c.name.c_str());
					ImGui::PopStyleColor();
					ImGui::EndGroup();
					ImGui::PopID();
				}
			}
			if (!any) {
				ImGui::PushStyleColor(ImGuiCol_Text, MenuTheme::Muted());
				ImGui::TextUnformatted("Nothing found.");
				ImGui::PopStyleColor();
			}
		}
		else {
			for (const Category& c : gCategories) {
				if (c.name == "Weathers") continue;	// on the Weather page (search still finds them)
				if (gPreset && c.name != "Shaders") continue;	// location presets set effect settings
				ImGui::SetNextItemOpen(true, ImGuiCond_Once);
				ImGui::PushFont(MenuBackend::FontSemiBold());
				const bool open = MenuWidgets::SectionHeader(c.name.c_str());
				ImGui::PopFont();
				if (!open) continue;
				for (const Item& i : c.items) DrawItemRow(i, i.isShader);
				ImGui::Spacing();
			}
		}
		ImGui::EndChild();

		ImGui::Separator();
		if (gPreset) {
			static const Item fileKeys = { kFileKeys, "All keys in the file", false, false };
			if (ImGui::Selectable(fileKeys.name.c_str(), gSelected == kFileKeys)) Select(fileKeys.path);
			Tip("Every key of the INI as text, also ones no page shows: add or remove any key or section.");
			return;
		}
		static const Item pinned[7] = {
			{ kPerformance, "Performance", false, false },
			{ kLocations, "Locations", false, false },
			{ kSun, "Sun", false, false },
			{ kWeather, "Weather", false, false },
			{ "Shaders.HorizonClouds", "Clouds", false, false },
			{ kKeybinds, "Keybinds", false, false },
			{ kStyle, "Style", false, false },
		};
		for (const Item& i : pinned) DrawItemRow(i, false);
	}

	void Revert() {
		Data().Revert(gToggledShaders);
		gToggledShaders.clear();
		gNeedLoad = false;
		gModelDirty = true;
		gEditId.clear();
		RefreshShaderCache();
	}

}

void MenuUI::Save() {
	if (Data().Save()) gToggledShaders.clear();	// failed: Revert still has to switch them back
}

void MenuUI::BeginRebind(const char* key) {
	Select(kKeybinds);
	for (int i = 0; i < kBindingCount; i++)
		if (!strcmp(kBindings[i].key, key)) { StopRebind(); gRebind = i; Data().BeginKeyCapture(); }
}

void MenuUI::SelectPage(const char* path) {
	Select(path);
}

void MenuUI::OnOpened() {
	StopRebind();
	gBuilt = false;
	gModelDirty = true;
	gEditId.clear();
	if (gSelected.empty()) gSelected = "";
}

namespace {
	// Fixed bar across the top: title, search, unsaved indicator, Revert and Save (always there, greyed out when
	// nothing changed), so the body below never changes size.
	void DrawHeaderBar(bool unsaved) {
		const ImGuiStyle& style = ImGui::GetStyle();
		const float s = MenuBackend::Scale();
		const float barH = ImGui::GetFrameHeight() + style.WindowPadding.y * 2.0f;
		ImGui::BeginChild("##hdr", ImVec2(0, barH), ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
		{
			const ImVec2 a = ImGui::GetWindowPos(), size = ImGui::GetWindowSize();
			const float in = std::floor(4.0f * s);
			ImGui::GetWindowDrawList()->AddRect(ImVec2(a.x + in, a.y + in), ImVec2(a.x + size.x - in, a.y + size.y - in), ImGui::GetColorU32(MenuTheme::Accent()), style.ChildRounding);
		}

		MenuTheme::Heading("NVGX: New Vegas Graphics Extender");	// the name, in the menu colours

		const float total = ImGui::GetContentRegionMax().x;
		ImGui::PushFont(MenuTheme::HeadingFont());	// the buttons are in Rye
		const float bw = std::max(ImGui::CalcTextSize("Revert").x, ImGui::CalcTextSize("Save").x) + style.FramePadding.x * 2.0f + 24.0f * s;
		ImGui::PopFont();
		const std::string destination = unsaved ? Data().SaveDestination() : std::string();
		// where Save writes, when it is not only the settings file (long lists: the tooltip has them all)
		const std::string unsavedLine = destination.empty() ? std::string("Unsaved changes") : "Save -> " + (destination.size() > 34 ? destination.substr(0, 32) + ".." : destination);
		const char* unsavedText = unsavedLine.c_str();
		const float dotW = ImGui::GetFontSize() * 0.9f;
		const float unsavedW = dotW + ImGui::CalcTextSize(unsavedText).x;
		const float right = bw * 2.0f + style.ItemSpacing.x + (unsaved ? unsavedW + style.ItemSpacing.x * 2.0f : 0.0f);

		ImGui::SameLine(0.0f, 28.0f * s);
		const float searchW = std::max(120.0f * s, std::min(320.0f * s, total - ImGui::GetCursorPosX() - right - 20.0f * s));
		ImGui::SetNextItemWidth(searchW);
		ImGui::InputTextWithHint("##search", "Search settings", gSearch, sizeof(gSearch));

		ImGui::SameLine(total - right);
		if (unsaved) {
			const ImVec2 p = ImGui::GetCursorScreenPos();
			ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(p.x + dotW * 0.4f, p.y + ImGui::GetFrameHeight() * 0.5f), dotW * 0.22f, ImGui::GetColorU32(MenuTheme::Warning()));
			ImGui::Dummy(ImVec2(dotW, 0));
			ImGui::SameLine(0, 0);
			ImGui::AlignTextToFramePadding();
			ImGui::TextColored(MenuTheme::Warning(), "%s", unsavedText);
			MenuWidgets::Tip(destination.empty() ? "Unsaved changes are lost when the game closes." : ("Save writes: " + destination + ". Unsaved changes are lost when the game closes.").c_str());
			ImGui::SameLine(0, style.ItemSpacing.x * 2.0f);
		}
		const char* labels[2] = { "Revert", "Save" };
		const bool enabled[2] = { unsaved, unsaved };
		// two fixed-width buttons at the right end
		for (int i = 0; i < 2; i++) {
			if (i) ImGui::SameLine();
			ImGui::BeginDisabled(!enabled[i]);
			if (i == 1) {
				ImGui::PushStyleColor(ImGuiCol_Button, MenuTheme::AccentDim());
				ImGui::PushStyleColor(ImGuiCol_ButtonHovered, MenuTheme::AccentHover());
				ImGui::PushStyleColor(ImGuiCol_ButtonActive, MenuTheme::Accent());
			}
			if (MenuWidgets::Button(labels[i], ImVec2(bw, 0))) { if (i == 0) Revert(); else MenuUI::Save(); }
			if (i == 1) ImGui::PopStyleColor(3);
			ImGui::EndDisabled();
			MenuWidgets::Tip(i == 0 ? "Discards every unsaved change and goes back to the last saved settings." : "Writes your changes to the preset INI active here; without one, to your settings file.");
		}
		ImGui::EndChild();
	}

	float gSideUnits = 260.0f;	// sidebar width at 1080p, kept across frames (the splitter changes it)
}

void MenuUI::Draw() {
	if (!gBuilt) BuildSidebar();
	if (gModelIsPreset) { gModelIsPreset = false; gModelDirty = true; }	// the preset editor used the model
	if (gSelected.empty()) {
		for (const Category& c : gCategories)
			if (!c.items.empty()) { gSelected = c.items[0].path; break; }
	}
	if (++gShaderCacheAge > 30) RefreshShaderCache();

	ImGuiIO& io = ImGui::GetIO();
	const float s = MenuBackend::Scale();

	// Escape closes the menu unless a text field is in use.
	if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !io.WantTextInput && gEditId.empty() && !Data().KeyCaptureActive()) {
		Data().CloseMenu();
		return;
	}

	ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
	ImGui::SetNextWindowSize(ImVec2(io.DisplaySize.x * 0.70f, io.DisplaySize.y * 0.80f), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSizeConstraints(ImVec2(std::min(900.0f * s, io.DisplaySize.x), std::min(560.0f * s, io.DisplaySize.y)), ImVec2(io.DisplaySize.x, io.DisplaySize.y));

	ImGui::Begin("NVGX: New Vegas Graphics Extender - Settings", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

	DrawHeaderBar(Data().HasUnsaved());

	const ImVec2 avail = ImGui::GetContentRegionAvail();
	const float maxSide = std::max(120.0f, std::min(420.0f * s, avail.x * 0.5f));
	const float minSide = std::min(200.0f * s, maxSide);
	float sideW = std::max(minSide, std::min(maxSide, gSideUnits * s));

	ImGui::BeginChild("##side", ImVec2(sideW, avail.y), ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);	// the list inside scrolls
	DrawSidebar();
	ImGui::EndChild();

	if (MenuWidgets::SplitterV("##split", &sideW, minSide, maxSide, avail.y)) gSideUnits = sideW / s;

	ImGui::BeginChild("##content", ImVec2(0, avail.y), ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding);
	if (gSelected == kPerformance) DrawPerformance();
	else if (gSelected == kLocations) DrawLocations();
	else if (gSelected == kKeybinds) DrawKeybinds();
	else if (gSelected == kStyle) DrawStyle();
	else if (gSelected == kSun) DrawSun();
	else if (gSelected == kSkyColors) DrawSkyColors();
	else if (gSelected == kWeather || IsWeatherPath(gSelected)) DrawWeatherPage();
	else if (!gSelected.empty()) DrawItem();
	ImGui::EndChild();

	ImGui::End();

	// Apply the values written this frame once (rebuilds the settings structs the effects read).
	if (gNeedLoad) {
		Data().ApplyChanges();
		gNeedLoad = false;
	}
}

void MenuUI::SelectPresetPage(const char* path) {
	gPresetForced = path;
	gPresetDoc = nullptr;
}

void MenuUI::DrawPresetBody(Locations::IniDocument& doc, const std::function<void()>& drawFileKeys) {
	if (!gBuilt) BuildSidebar();
	if (++gShaderCacheAge > 30) RefreshShaderCache();

	std::swap(gSelected, gPresetSelected);
	gPreset = &doc;

	if (gPresetDoc != &doc) {
		gPresetDoc = &doc;
		gPresetSearch[0] = 0;
		gEditId.clear();
		gFieldId.clear();
		// stay on the current page when the file sets that effect too, else the first effect it does set
		bool inFile = false;
		std::string first;
		for (const std::string& s : doc.Sections()) {
			if (s.compare(0, 8, "Shaders.") != 0) continue;
			const std::string effect = s.substr(0, s.find('.', 8));
			if (first.empty()) first = effect == "Shaders.SkyColors" ? std::string(kSkyColors) : effect;
			inFile = inFile || effect == gSelected;
		}
		if (gSelected.empty() || (!first.empty() && !inFile && gSelected != kFileKeys)) gSelected = first;
		if (gSelected.empty())
			for (const Category& c : gCategories)
				if (c.name == "Shaders" && !c.items.empty()) { gSelected = c.items[0].path; break; }
		if (!gPresetForced.empty()) { gSelected = gPresetForced; gPresetForced.clear(); }
		gModelDirty = true;
	}
	const std::string text = doc.Text();
	if (!gModelIsPreset || text != gPresetText) { gPresetText = text; gModelDirty = true; }
	gModelIsPreset = true;

	const float s = MenuBackend::Scale();
	const ImVec2 avail = ImGui::GetContentRegionAvail();
	const float maxSide = std::max(120.0f, std::min(420.0f * s, avail.x * 0.5f));
	const float minSide = std::min(200.0f * s, maxSide);
	float sideW = std::max(minSide, std::min(maxSide, gSideUnits * s));

	ImGui::BeginChild("##side", ImVec2(sideW, avail.y), ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
	ImGui::SetNextItemWidth(-FLT_MIN);
	ImGui::InputTextWithHint("##search", "Search settings", gPresetSearch, sizeof(gPresetSearch));
	DrawSidebar();
	ImGui::EndChild();

	if (MenuWidgets::SplitterV("##split", &sideW, minSide, maxSide, avail.y)) gSideUnits = sideW / s;

	ImGui::BeginChild("##content", ImVec2(0, avail.y), ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding);
	if (gSelected == kFileKeys) drawFileKeys();
	else if (gSelected == kSkyColors) DrawSkyColors();
	else if (IsShaderPath(gSelected)) DrawItem();
	ImGui::EndChild();

	gPreset = nullptr;
	std::swap(gSelected, gPresetSelected);
}

#ifdef NVR_DEV
bool MenuUI::DevSet(const std::string& section, const std::string& key, const std::string& value) {
	ConfigNode n;
	if (!Data().FillNode(n, section, key)) return false;
	strncpy(n.Value, value.c_str(), sizeof(n.Value) - 1);
	n.Value[sizeof(n.Value) - 1] = 0;
	if (Data().IsPresetOverridden(n.Section, n.Key)) Data().SetPresetSetting(n);
	else Data().SetSetting(n);
	gNeedLoad = true;
	gModelDirty = true;
	return true;
}

// DEV ONLY (NVR_DEV): drives the menu's own write path (Commit, WriteFeatureKey, SetSunValue, CommitStyle, SetLutFile) and reads back
// through the same model builders the pages use ("reopen the page"), then reloads (ApplyChanges) and reads again, then restores.
#include <cstdarg>
namespace {
	struct RtCount { int cells = 0, skipped = 0, preset = 0, badOpen = 0, badReload = 0, badRestore = 0; };

	void RtLine(std::vector<std::string>& out, const char* fmt, ...) {
		char b[400]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof(b), fmt, a); va_end(a); out.push_back(b);
	}

	bool RtSame(const char* a, const char* b, unsigned type) {
		if (type == NodeType::String) return !strcmp(a, b);
		const double x = atof(a), y = atof(b);
		return fabs(x - y) <= 1e-4 * std::max(1.0, fabs(y));
	}

	bool RtSkip(const ConfigNode& n) {
		const std::string s = n.Section, k = n.Key;
		if (s.find("Develop") != std::string::npos || s.find("Compat") != std::string::npos || s.compare(0, 9, "Main.Menu") == 0) return true;
		return k == "TestScript" || k == "ForceRainy" || k == "ForceSnowy" || k == "Quality" || k == "PerformancePreset" || k == "OriginalBehaviour";
	}

	// A new value for a cell, or false to skip it: bool flips; int/float only when the description gives an explicit [a-b] range.
	bool RtNewValue(const Cell& c, std::string& out) {
		const ConfigNode& n = c.node;
		if (!c.present || RtSkip(n)) return false;
		if (n.Type == NodeType::Boolean) { out = atoi(n.Value) ? "0" : "1"; return true; }
		if (n.Type != NodeType::Integer && n.Type != NodeType::Float) return false;
		const size_t open = n.Description.find('[');
		if (open == std::string::npos) return false;
		const char* p = n.Description.c_str() + open + 1; char* e1 = nullptr;
		const float a = strtof(p, &e1);
		if (e1 == p || *e1 != '-') return false;
		char* e2 = nullptr; const float b = strtof(e1 + 1, &e2);
		if (e2 == e1 + 1 || *e2 != ']' || b <= a) return false;
		const bool isInt = n.Type == NodeType::Integer;
		const double v = atof(n.Value); const double step = isInt ? 1.0 : 0.1 * (b - a);
		double nv = v + step <= b ? v + step : v - step;
		if (nv < a || nv > b) return false;
		out = FormatNumber(nv, isInt);
		return true;
	}

	// Walks every cell of a model: apply NewValue through Commit, reopen, reload, restore.
	void RtPage(std::vector<std::string>& out, const char* label, RtCount& tot, Model& (*build)(const std::string&), const std::string& arg) {
		struct Pos { size_t t, r, c; std::string sec, key, orig, now; };
		std::vector<Pos> list;
		{
			Model& m = build(arg);
			for (size_t t = 0; t < m.tables.size(); t++) for (size_t r = 0; r < m.tables[t].rows.size(); r++) for (size_t c = 0; c < m.tables[t].rows[r].size(); c++) {
				Cell& cell = m.tables[t].rows[r][c]; std::string nv;
				if (!cell.present) continue;
				if (!RtNewValue(cell, nv)) { tot.skipped++; continue; }
				list.push_back({ t, r, c, cell.node.Section, cell.node.Key, cell.node.Value, nv });
				if (cell.preset) tot.preset++;
				Commit(cell, nv);
			}
		}
		if (list.empty()) return;
		auto check = [&](bool useNow, int& bad, const char* stage) {
			Model& m = build(arg);
			for (const Pos& p : list) {
				const std::string& want = useNow ? p.now : p.orig;
				bool ok = p.t < m.tables.size() && p.r < m.tables[p.t].rows.size() && p.c < m.tables[p.t].rows[p.r].size();
				const Cell* cell = ok ? &m.tables[p.t].rows[p.r][p.c] : nullptr;
				ok = ok && !strcmp(cell->node.Key, p.key.c_str()) && RtSame(cell->node.Value, want.c_str(), cell->node.Type);
				if (!ok) { bad++; RtLine(out, "  %s %s %s.%s: want %s got %s", stage, label, p.sec.c_str(), p.key.c_str(), want.c_str(), cell ? cell->node.Value : "(row gone)"); }
			}
		};
		check(true, tot.badOpen, "REOPEN");
		Data().ApplyChanges();
		check(true, tot.badReload, "RELOAD");
		{
			Model& m = build(arg);
			for (const Pos& p : list) if (p.t < m.tables.size() && p.r < m.tables[p.t].rows.size() && p.c < m.tables[p.t].rows[p.r].size()) Commit(m.tables[p.t].rows[p.r][p.c], p.orig);
		}
		Data().ApplyChanges();
		check(false, tot.badRestore, "RESTORE");
		tot.cells += (int)list.size();
		RtLine(out, "page %s: %d cells written", label, (int)list.size());
	}

	Model& RtBuildItem(const std::string& path) { BuildItemModel(path); return gModel; }
	Model& RtBuildPerf(const std::string&) { BuildPerformanceModel(); return gModel; }
	Model& RtBuildLoc(const std::string&) { BuildLocationsModel(); return gModel; }
	Model& RtBuildWeather(const std::string&) { BuildWeatherSettingsModel(); return gWeatherSettings; }

	bool RtNode(const char* sec, const char* key, std::string& v) { MenuNode n; if (!Data().FillNode(n, sec, key)) return false; v = n.Value; return true; }
}

bool MenuUI::DevRoundTrip(const std::string& what, std::vector<std::string>& out) {
	bool good = true;
	if (!gBuilt) BuildSidebar();
	if (what == "pages") {
		RtCount tot;
		std::set<std::string> seen;
		for (const Category& cat : gCategories) for (const Item& it : cat.items) {
			if (it.isWeather || it.path[0] == '@' || !seen.insert(it.path).second) continue;
			RtPage(out, it.path.c_str(), tot, RtBuildItem, it.path);
		}
		RtPage(out, "@Performance", tot, RtBuildPerf, "");
		RtPage(out, "@Locations", tot, RtBuildLoc, "");
		RtPage(out, "@WeatherSettings", tot, RtBuildWeather, "");
		RtLine(out, "pages total: %d cells written via Commit (%d of them preset rows), %d skipped (no explicit range / string / dev); bad after reopen %d, after reload %d, after restore %d", tot.cells, tot.preset, tot.skipped, tot.badOpen, tot.badReload, tot.badRestore);
		good = !tot.badOpen && !tot.badReload && !tot.badRestore && tot.cells > 0;
	}
	else if (what == "features") {
		int n; const OurFeatures::Feature* t = OurFeatures::Table(n); int bad = 0, done = 0;
		for (int i = 0; i < n; i++) {
			if (t[i].isEffect) continue;
			for (const OurFeatures::KeyRef& k : t[i].keys) {
				if (!k.section) break;
				std::string orig, now, got; if (!RtNode(k.section, k.key, orig)) continue;
				if (!strcmp(k.key, "OriginalBehaviour")) continue;
				const bool isMode = t[i].id == OurFeatures::PbrMode;
				now = isMode ? (atoi(orig.c_str()) == 1 ? "2" : "1") : (atoi(orig.c_str()) ? "0" : "1");
				WriteFeatureKey(k, now.c_str());
				bool ok1 = RtNode(k.section, k.key, got) && RtSame(got.c_str(), now.c_str(), NodeType::Float);
				Data().ApplyChanges();
				bool ok2 = RtNode(k.section, k.key, got) && RtSame(got.c_str(), now.c_str(), NodeType::Float);
				WriteFeatureKey(k, orig.c_str()); Data().ApplyChanges();
				bool ok3 = RtNode(k.section, k.key, got) && RtSame(got.c_str(), orig.c_str(), NodeType::Float);
				done++; if (!(ok1 && ok2 && ok3)) { bad++; RtLine(out, "  FEATURE %s %s.%s: open=%d reload=%d restore=%d", t[i].name, k.section, k.key, ok1, ok2, ok3); }
			}
		}
		RtLine(out, "features: %d key rows written (WriteFeatureKey), %d bad", done, bad);
		good = bad == 0 && done > 0;
	}
	else if (what == "sun") {
		const char* keys[] = { "SunDiskForceR", "SunDiskForceG", "SunDiskForceB" }; const char* vals[] = { "201", "102", "53" };
		std::string o[3], ob; bool force0 = false; RtNode("Shaders.Sky.Main", "SunDiskForce", ob); force0 = atoi(ob.c_str()) != 0;
		int bad = 0;
		for (int i = 0; i < 3; i++) { RtNode("Shaders.Sky.Main", keys[i], o[i]); SetSunValue(keys[i], vals[i]); }
		SetSunBool("SunDiskForce", true); Data().ApplyChanges();
		for (int i = 0; i < 3; i++) { std::string g; if (!RtNode("Shaders.Sky.Main", keys[i], g) || atoi(g.c_str()) != atoi(vals[i])) { bad++; RtLine(out, "  SUN %s want %s got %s", keys[i], vals[i], g.c_str()); } }
		{ std::string g; if (!RtNode("Shaders.Sky.Main", "SunDiskForce", g) || atoi(g.c_str()) != 1) { bad++; RtLine(out, "  SUN SunDiskForce want 1 got %s", g.c_str()); } }
		for (int i = 0; i < 3; i++) SetSunValue(keys[i], o[i]);
		SetSunBool("SunDiskForce", force0); Data().ApplyChanges();
		for (int i = 0; i < 3; i++) { std::string g; if (!RtNode("Shaders.Sky.Main", keys[i], g) || atoi(g.c_str()) != atoi(o[i].c_str())) { bad++; RtLine(out, "  SUN restore %s want %s got %s", keys[i], o[i].c_str(), g.c_str()); } }
		RtLine(out, "sun: R/G/B + SunDiskForce written (SetSunValue/SetSunBool), restored, %d bad", bad);
		good = bad == 0;
	}
	else if (what == "style") {
		unsigned char cur[6][3]; int bad = 0, i = 0;
		for (const StyleColor& s : kStyleColors) Data().StyleRgb(s.key, cur[i++]);
		const bool matches0 = Data().CursorMatchesAccent();
		CommitStyle("AccentColor", "11,22,33", matches0); Data().ApplyChanges();
		{ unsigned char g[3]; Data().StyleRgb("AccentColor", g); if (g[0] != 11 || g[1] != 22 || g[2] != 33) { bad++; RtLine(out, "  STYLE accent got %d,%d,%d", g[0], g[1], g[2]); } }
		{ unsigned char g[3]; Data().StyleRgb("TextColor", g); if (memcmp(g, cur[4], 3)) { bad++; RtLine(out, "  STYLE text changed by the accent write"); } }
		CommitStyle("AccentColor", RgbString(cur[0]), matches0); Data().ApplyChanges();
		i = 0; for (const StyleColor& s : kStyleColors) { unsigned char g[3]; Data().StyleRgb(s.key, g); if (memcmp(g, cur[i++], 3)) { bad++; RtLine(out, "  STYLE restore %s", s.key); } }
		RtLine(out, "style: AccentColor written via CommitStyle, other colours kept, restored, %d bad", bad);
		good = bad == 0;
	}
	else if (what == "lut") {
		std::vector<std::string> files = Data().LutFiles(); const std::string orig = Data().LutFile();
		std::string pick; for (const std::string& f : files) if (_stricmp(f.c_str(), orig.c_str())) { pick = f; break; }
		int bad = 0;
		RtLine(out, "lut files: %d, current '%s'", (int)files.size(), orig.c_str());
		if (pick.empty()) { RtLine(out, "  LUT no second file to switch to"); bad++; }
		else {
			Data().SetLutFile(pick); Data().ApplyChanges();
			if (_stricmp(Data().LutFile().c_str(), pick.c_str())) { bad++; RtLine(out, "  LUT file want %s got %s", pick.c_str(), Data().LutFile().c_str()); }
			std::string msg; const bool sv = Data().SaveLutToWeatherPreset(msg); RtLine(out, "  save to weather preset: %s | %s", sv ? "ok" : "FAILED", msg.c_str()); if (!sv) bad++;
			const bool bk = Data().BakeLut("zz_menutest_bake", msg); RtLine(out, "  bake: %s | %s", bk ? "ok" : "FAILED", msg.c_str()); if (!bk) bad++;
			Data().ResetLutGrade();
			Data().SetLutFile(orig); Data().ApplyChanges();
			if (_stricmp(Data().LutFile().c_str(), orig.c_str())) { bad++; RtLine(out, "  LUT restore want %s got %s", orig.c_str(), Data().LutFile().c_str()); }
		}
		good = bad == 0;
	}
	else { RtLine(out, "usage: menuroundtrip pages|features|sun|style|lut"); good = false; }
	return good;
}
#endif // NVR_DEV
