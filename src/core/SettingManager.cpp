#define TOML11_PRESERVE_COMMENTS_BY_DEFAULT
#include "CellProfiler.h"
#include "Occlusion/Occlusion.h"
#include "Locations/LocationApply.h"

/*
* The Config Class holds, accesses and maintains the current instance of config document and its keys.
*/
namespace {
	struct PresetSummary { unsigned used = 0, unused = 0, wrongType = 0, wholeNumbers = 0; };

	// Compares the user's file with the defaults, key by key, for the one-line report in the log.
	template <class Value> void CompareTables(const Value& user, const Value* defaults, const std::string& path, PresetSummary& out) {
		for (const auto& [key, value] : user.as_table()) {
			const std::string name = path.empty() ? key : path + "." + key;
			const Value* known = NULL;
			if (defaults && defaults->is_table()) {
				auto it = defaults->as_table().find(key);
				if (it != defaults->as_table().end()) known = &it->second;
			}
			if (value.is_table()) { CompareTables(value, known, name, out); continue; }
			if (!known) {
				if (++out.unused <= 20) Logger::Log("preset: %s is not a setting of this version, ignored", name.c_str());
			}
			else if (known->type() == value.type()) out.used++;
			else if (known->is_floating() && value.is_integer()) { out.used++; out.wholeNumbers++; }
			else if (known->is_integer() && value.is_boolean()) out.used++;
			else if (known->is_integer() && value.is_floating() && value.as_floating() == (double)(toml::integer)value.as_floating()) { out.used++; out.wholeNumbers++; }
			else {
				out.wrongType++;
				Logger::Log("preset: %s has the wrong type, the default is used", name.c_str());
			}
		}
	}

	template <class Value> void LogPresetSummary(const Value& user, const Value& defaults) {
		if (!user.is_table()) return;
		PresetSummary s;
		CompareTables(user, &defaults, "", s);
		Logger::Log("preset: %u settings read, %u not used by this version, %u wrong type, %u numbers converted (1 <-> 1.0)",
			s.used, s.unused, s.wrongType, s.wholeNumbers);
	}
}

// Drops the keys a read copied from the defaults and nobody changed since. A key the menu touched stays: that is a choice.
void SettingManager::Configuration::StripDefaults(tomlValue& Out) {
	for (const auto& [id, filled] : DefaultFilled) {
		const std::string& path = id.first;
		if (MenuWritten.count(path.substr(1) + "|" + id.second)) continue;
		tomlValue* table = Locations::TomlTable(Out, path);
		if (!table || !table->is_table() || !table->contains(id.second)) continue;
		if (table->at(id.second) == filled) table->as_table().erase(id.second);
	}
	// tables that are empty now and were not in the user's file
	std::function<void(tomlValue&, const tomlValue*)> prune = [&](tomlValue& table, const tomlValue* mine) {
		auto& entries = table.as_table();
		for (auto it = entries.begin(); it != entries.end();) {
			const tomlValue* child = NULL;
			if (mine && mine->is_table()) {
				auto found = mine->as_table().find(it->first);
				if (found != mine->as_table().end()) child = &found->second;
			}
			if (it->second.is_table()) {
				prune(it->second, child);
				if (it->second.as_table().empty() && !child) { it = entries.erase(it); continue; }
			}
			++it;
		}
	};
	if (Out.is_table()) prune(Out, &UserSnapshot);
}

void SettingManager::Configuration::Init() {

	ValueCache.clear();
	TypeCache.clear();
	PresetState = -1;
	char TomlFilename[MAX_PATH];
	char DefaultsFilename[MAX_PATH];

	configLoaded = false;
	GetCurrentDirectoryA(MAX_PATH, TomlFilename);
	GetCurrentDirectoryA(MAX_PATH, DefaultsFilename);
	strcat(TomlFilename, TomlSettingsFile);
	strcat(DefaultsFilename, DefaultsSettingsFile);

	try {
		Logger::Log("Loading defaults from file %s", DefaultsFilename);
		DefaultConfig = toml::parse<toml::preserve_comments, std::map>((std::string_view)DefaultsFilename).as_table();

		//// log config file contents
		//std::stringstream buffer;
		//buffer << DefaultConfig << std::endl;
		//Logger::Log("%s", buffer.str().c_str());
	}
	catch (const std::exception& e) {
		Logger::Log("error loading defaults toml: %s", e.what());
		// Every setting falls back to this file; without it LoadSettings dies with no message. Say why and exit.
		Logger::Log("[Startup] ERROR: defaults toml missing or broken, exiting");
		char text[2048];
		_snprintf_s(text, sizeof(text), _TRUNCATE,
			"NewVegasReloaded.dll.defaults.toml could not be loaded.\n\n%s\n\n"
			"It must be in Data\\NVSE\\Plugins, next to NVGX.dll.\n"
			"Reinstall NVGX: for a manual install, everything in the zip goes inside the Data folder.",
			e.what());
		MessageBoxA(NULL, text, "NVGX", MB_OK | MB_ICONERROR);
		ExitProcess(0);
	}

	try {
		Logger::Log("Loading settings from file %s", TomlFilename);
		TomlConfig = toml::parse<toml::discard_comments, std::map>((std::string_view)TomlFilename).as_table();

		//// log config file contents
		//std::stringstream buffer;
		//buffer << toml::format(TomlConfig, /*width = */ 0, /*prec = */ 4) << std::endl;
		//Logger::Log("%s", buffer.str().c_str());

	}
	catch(const std::exception& e){
		Logger::Log("error loading toml: %s, new config will be created from defaults.", e.what());
		TomlConfig = toml::table();
	}

	UserSnapshot = TomlConfig;
	MenuWritten.clear();
	DefaultFilled.clear();
	LogPresetSummary(UserSnapshot, DefaultConfig);
	configLoaded = true;
	Logger::Log("Loading configs finished");
}


/*
* Looks one key up in a table path ("_Main.Main.Performance") of the given config. Returns NULL when missing.
*/
static const tomlValue* FindKeyIn(SettingManager::Configuration* Config, tomlValue* Root, const char* Path, const char* Key) {
	StringList keys;
	SettingManager::SplitString(Path, ".", &keys);
	tomlValue* section = Config->FindSection(Root, &keys);
	if (!section || !section->is_table()) return NULL;
	const auto& table = section->as_table();
	auto it = table.find(Key);
	return it == table.end() ? NULL : &it->second;
}

/*
* Performance preset switch. The user's value wins over the defaults file.
*/
bool SettingManager::Configuration::PresetActive() {
	if (PresetState < 0) {
		PresetState = 0;
		const tomlValue* v = FindKeyIn(this, &TomlConfig, "_Main.Main.Performance", "PerformancePreset");
		if (!v || !v->is_boolean()) v = FindKeyIn(this, &DefaultConfig, "_Main.Main.Performance", "PerformancePreset");
		if (v && v->is_boolean() && v->as_boolean()) PresetState = 1;
	}
	return PresetState == 1;
}

/*
* The preset overlay: while the preset is on, a key listed under _Preset.Performance.<Section> reads that value
* (a user toml may override the preset's own values, same user-over-defaults rule as everywhere else).
* Defaults are never written to TomlConfig by this; only SetPresetValue (an explicit edit in the menu) stores a
* user override of a preset value, under _Preset.Performance.<Section>.
*/
bool SettingManager::Configuration::PresetLookup(const char* Section, const char* Key, tomlValue& Out) {
	if (!PresetActive()) return false;
	std::string path = std::string("_Preset.Performance.") + Section;
	const tomlValue* v = FindKeyIn(this, &TomlConfig, path.c_str(), Key);
	if (!v) v = FindKeyIn(this, &DefaultConfig, path.c_str(), Key);
	if (!v) return false;
	Out = *v;
	return true;
}

/*
* Gets the value and type for the node based on section and key. If the section and key isn't found, value will be obtained from defaults.
*/
bool SettingManager::Configuration::FillNode(ConfigNode* Node, const char* Section, const char* Key) {
	
	//Logger::Log("Config.FillNode %s %s", Section, Key);
	std::string value; //at the moment settings are always stored as string. Should fix as it results in lots of conversions
	char path[MAX_PATH] = "_";
	strcat(path, Section);
	
	bool fromDefault = false;
	bool missing = false;	// the user's file has no such key (as opposed to one of the wrong type)

	StringList keys;
	SplitString(path, ".", &keys);
	tomlValue* settingSection = FindSection(&TomlConfig, &keys);
	SplitString(path, ".", &keys);
	tomlValue* defaultSettingSection = FindSection(&DefaultConfig, &keys);

	if (!defaultSettingSection) return false;  // setting doesn't exist in defaults

	// contains() checks instead of at() + catch: a thrown exception costs tens of microseconds, and this runs for every key of a preset.
	if (!defaultSettingSection->contains(Key)) return false;	// setting doesn't exist in defaults

	try {
		tomlValue defaultSetting = defaultSettingSection->at(Key);
		tomlValue setting = defaultSetting;

		// attempt to get the setting from the user config
		if (settingSection) {
			if (settingSection->contains(Key)) {
				setting = settingSection->at(Key);
			}
			else {
				Logger::Log("Setting %s.%s not found in user config, getting from defaults", Section, Key);
				fromDefault = true;
				missing = true;
			}
		}
		else {
			fromDefault = true;
			missing = true;
		}

		// first comment of the value, if any
		Node->Description = defaultSetting.comments().size() ? defaultSetting.comments().at(0) : "";

		// base type on defaults
		if (defaultSetting.is_integer()) {
			if (setting.is_boolean()) setting = (toml::integer)(setting.as_boolean() ? 1 : 0); // old configs wrote true/false for settings that became integers
			if (setting.is_floating() && setting.as_floating() == (double)(toml::integer)setting.as_floating()) setting = (toml::integer)setting.as_floating();
			if (!setting.is_integer()) {
				Logger::Log("Setting %s.%s has wrong type in user config: Should be an int.", Section, Key);
				setting = defaultSetting;
				fromDefault = true;
			}

			Node->Type = NodeType::Integer;
			value = toml::format(setting);
		}
		else if (defaultSetting.is_floating()) {
			if (setting.is_integer()) setting = (double)setting.as_integer(); // "1" written for "1.0": the author's value counts
			if (!setting.is_floating()) {
				Logger::Log("Setting %s.%s has wrong type in user config: Should be a float.", Section, Key);
				setting = defaultSetting;
				fromDefault = true;
			}

			Node->Type = NodeType::Float;
			value = toml::format(setting, 0, 5);
		}
		else if (defaultSetting.is_boolean()) {
			if (!setting.is_boolean()) {
				Logger::Log("Setting %s.%s has wrong type in user config: Should be a bool.", Section, Key);
				setting = defaultSetting;
				fromDefault = true;
			}

			Node->Type = NodeType::Boolean;
			value = ToString<bool>((bool)setting.as_boolean());
		}
		else if (defaultSetting.is_string()) {
			if (!setting.is_string()) {
				Logger::Log("Setting %s.%s has wrong type in user config: Should be a string.", Section, Key);
				setting = defaultSetting;
				fromDefault = true;
			}

			Node->Type = NodeType::String;
			value = setting.as_string();
		}
		else {
			// Key was not included in defaults, ignore
			return false;
		}
	}
	catch (std::out_of_range) {
		//Logger::Log("Key %s not found in default section %s", Key, path);
		return false;
	}

	// populate node fields
	strcpy(Node->Section, Section);
	strcpy(Node->Key, Key);
	if (value.size() >= sizeof(Node->Value)) Logger::Log("[ERROR] Setting %s.%s is %u characters, the most is %u: cut", Section, Key, (unsigned)value.size(), (unsigned)sizeof(Node->Value) - 1);
	strncpy(Node->Value, value.c_str(), sizeof(Node->Value) - 1);
	Node->Value[sizeof(Node->Value) - 1] = 0;
	Node->Reboot = 0;

	// Find midsection (usually the shader name)
	const char* PositionStart = NULL;
	const char* PositionEnd = NULL;
	int Size = 0;

	PositionStart = strstr(Section, ".");
	PositionStart++;
	PositionEnd = strstr(PositionStart, ".");
	Size = PositionEnd - PositionStart;
	strncpy(Node->MidSection, PositionStart, Size);
	Node->MidSection[Size] = NULL;

	//Logger::Log("FillNode %s.%s value: %s (from defaults? %i)", path, Key, value.c_str(), fromDefault);

	// write the value in case it was obtained from defaults
	if (fromDefault) {
		SetValue(Node);
		if (missing) {
			const tomlValue* stored = FindKeyIn(this, &TomlConfig, path, Key);
			if (stored) DefaultFilled[{ path, Key }] = *stored;
		}
	}

	// Performance preset overlay (read only, after the write above so the preset's default never reaches TomlConfig)
	tomlValue presetValue;
	if (PresetLookup(Section, Key, presetValue)) {
		std::string pv;
		bool ok = false;
		switch (Node->Type) {
		case NodeType::Integer:
			if (presetValue.is_integer()) { pv = std::to_string((int)presetValue.as_integer()); ok = true; }
			else if (presetValue.is_floating()) { pv = std::to_string((int)presetValue.as_floating()); ok = true; }
			break;
		case NodeType::Float:
			if (presetValue.is_floating()) { pv = toml::format(presetValue, 0, 5); ok = true; }
			else if (presetValue.is_integer()) { pv = toml::format(tomlValue((double)presetValue.as_integer()), 0, 5); ok = true; }
			break;
		case NodeType::Boolean:
			if (presetValue.is_boolean()) { pv = ToString<bool>((bool)presetValue.as_boolean()); ok = true; }
			break;
		case NodeType::String:
			if (presetValue.is_string()) { pv = presetValue.as_string(); ok = true; }
			break;
		}
		if (ok && pv.size() < sizeof(Node->Value)) strcpy(Node->Value, pv.c_str());
	}

	return true;
}

/*
* Cached version of FillNode: returns the node's value string for a section and key.
*/
bool SettingManager::Configuration::GetValue(const char* Section, const char* Key, char* Value) {
	std::string CacheKey = std::string(Section) + '\x1f' + Key;

	auto it = ValueCache.find(CacheKey);
	if (it != ValueCache.end()) {
		strcpy(Value, it->second.second.c_str());
		return it->second.first;
	}

	ConfigNode Node;
	bool found = FillNode(&Node, Section, Key);
	// store after FillNode: it may call SetValue, which clears the cache
	ValueCache[CacheKey] = { found, found ? std::string(Node.Value) : std::string() };
	strcpy(Value, found ? Node.Value : "");
	return found;
}

/*
* Gathers the sub sections for a given parent section.
*/
void SettingManager::Configuration::FillSections(StringList* Sections, const char* ParentSection) {

	char path[256] = "_";
	tomlValue* sectionsTable = NULL;

	if (ParentSection == NULL) {
		sectionsTable = &DefaultConfig;
	}
	else{
		strcat(path, ParentSection); // add leading "_" TODO: Remove reliance on this leading "_"
		StringList keys;
		SplitString(path, ".", &keys);
		sectionsTable = FindSection(&DefaultConfig, &keys);

		if (!sectionsTable) return; // table not found
	}

	// iterate through the found keys in the table and adds the results to the list
	Sections->clear();

	for (const auto& [key, value] : sectionsTable->as_table()) {
		const char* name = key.c_str();
		//if (!memcmp(name, "Status", 6)) continue; // Ignore status subsections (TODO: breaks Menu, needs fixing)
		if (!memcmp(name, "_", 1)) name = name + 1; //discard first "_"
		Sections->push_back(name);
	}

}

// finds a section recursively from a list of keys. This function will alter the contents of the keys Stringlist.
tomlValue* SettingManager::Configuration::FindSection(tomlValue* table, StringList* keys) {

	try {
		tomlValue* sub = &table->at(keys->front().c_str());
		if (keys->size() == 1) return sub;

		keys->erase(keys->begin()); // remove first element
		return FindSection(sub, std::move(keys));
	}
	catch (std::out_of_range e) {
		return NULL;
	}
}

/*
* Creates a list of settings node values from a given section
*/
void SettingManager::Configuration::FillSettings(SettingList* Nodes, const char* Section) {

	char path[256] = "_";
	strcat(path, Section);

	StringList keys;
	SplitString(path, ".", &keys);
	tomlValue* settingsTable = FindSection(&DefaultConfig, &keys);
	if (!settingsTable) return; // table not found

	Nodes->clear();
	for (const auto& [key, value] : settingsTable->as_table()) {
		ConfigNode Node;
		FillNode(&Node, Section, key.data());
		Nodes->push_back(Node);
	}
}

/*
* Add the changes described by the node to the config. Will create the entry in the config if it only exists in defaults
*/
void SettingManager::Configuration::SetValue(ConfigNode* Node, bool abKeepCache) {
	if (abKeepCache) ValueCache.erase(std::string(Node->Section) + '' + Node->Key);
	else {
		ValueCache.clear();
		PresetState = -1;
	}

	char path[256] = "_";
	strcat(path, Node->Section);

	StringList keys;
	SplitString(path, ".", &keys);
	tomlValue* section = FindSection(&TomlConfig, &keys);
	SplitString(path, ".", &keys);
	tomlValue* defaultSection = FindSection(&DefaultConfig, &keys);

	if (!defaultSection) return; // setting not in defaults, ignore

	//setting values that don't exist in the config require building the section first.
	if (!section) {
		SplitString(path, ".", &keys);

		// create the table
		tomlValue* table = &TomlConfig;
		for (auto address : keys) {
			// create table if not found
			if (!table->contains(address)) (*table)[address] = toml::table();
			table = &table->at(address);
		}
		section = table;
	}

	// setting value based on type
	if (Node->Type == NodeType::Integer) {
		int value = atoi(Node->Value);
		(*section)[Node->Key] = value;
	} else if (Node->Type == NodeType::Float) {
		float value = atof(Node->Value);
		(*section)[Node->Key] = value;
	} else if (Node->Type == NodeType::String) {
		char* value = Node->Value;
		(*section)[Node->Key] = value;
	} else if (Node->Type == NodeType::Boolean) {
		bool value = (bool)atoi(Node->Value);
		(*section)[Node->Key] = value;
	}
}


/*
* Writes the user's override of a Performance preset value. Same type rules as SetValue; the section path is
* "_Preset.Performance.<Section>" and must exist in the defaults (a preset key is only editable if the preset lists it).
*/
void SettingManager::Configuration::SetPresetValue(ConfigNode* Node) {
	ValueCache.clear();
	PresetState = -1;

	const std::string path = std::string("_Preset.Performance.") + Node->Section;
	StringList keys;
	SplitString(path.c_str(), ".", &keys);
	tomlValue* defaultSection = FindSection(&DefaultConfig, &keys);
	if (!defaultSection || !defaultSection->is_table() || !defaultSection->contains(Node->Key)) return;

	SplitString(path.c_str(), ".", &keys);
	tomlValue* table = &TomlConfig;
	for (const std::string& address : keys) {
		if (!table->contains(address)) (*table)[address] = toml::table();
		table = &table->at(address);
	}

	if (Node->Type == NodeType::Integer) (*table)[Node->Key] = atoi(Node->Value);
	else if (Node->Type == NodeType::Float) (*table)[Node->Key] = (double)atof(Node->Value);
	else if (Node->Type == NodeType::String) (*table)[Node->Key] = std::string(Node->Value);
	else if (Node->Type == NodeType::Boolean) (*table)[Node->Key] = (bool)atoi(Node->Value);
}

bool SettingManager::Configuration::RemovePresetValue(const char* Section, const char* Key) {
	ValueCache.clear();
	PresetState = -1;

	const std::string path = std::string("_Preset.Performance.") + Section;
	StringList keys;
	SplitString(path.c_str(), ".", &keys);
	tomlValue* section = FindSection(&TomlConfig, &keys);
	if (!section || !section->is_table()) return false;
	return section->as_table().erase(Key) > 0;
}


void SettingManager::Configuration::CreateWeatherSection(const char* WeatherName, TESWeather* Weather) {
	// TODO: replace with toml

	/*
	char Section[4096];
	char SectionNode[256];
	char Value[80] = { NULL };
	SettingManager::Configuration::SectionPosition SectionPosition = GoToSection("Weathers");

	if (SectionPosition.Found) {
		strcpy(Section, "<");
		strcat(Section, WeatherName);
		strcat(Section, ">");
		strcat(Section, "<Colors>");
		for (UInt32 x = 0; x < TESWeather::kNumColorTypes; x++) {
			Value[0] = NULL;
			for (UInt32 y = 0; y < TESWeather::kNumTimeOfDay; y++) {
				strcat(Value, ToString(Weather->colors[x].colors[y].r).c_str());
				strcat(Value, ",");
				strcat(Value, ToString(Weather->colors[x].colors[y].g).c_str());
				strcat(Value, ",");
				strcat(Value, ToString(Weather->colors[x].colors[y].b).c_str());
				if (y < TESWeather::kNumTimeOfDay - 1) strcat(Value, " ");
			}
			sprintf(SectionNode, "<Color%i Value=\"%s\" Type=\"3\" Reboot=\"0\" Info=\"\" />", x, Value); strcat(Section, SectionNode);
		}
		strcat(Section, "</Colors>");
		strcat(Section, "<HDR>");
		Value[0] = NULL;
		for (UInt32 i = 0; i < 14; i++) {
			strcat(Value, ToString(Weather->GetHDR(i)).c_str());
			if (i < 13) strcat(Value, " ");
		}
		sprintf(SectionNode, "<HDR Value=\"%s\" Type=\"3\" Reboot=\"0\" Info=\"\" />", Value); strcat(Section, SectionNode);
		strcat(Section, "</HDR>");
		strcat(Section, "<Main>");
		sprintf(SectionNode, "<CloudSpeedLower Value=\"%i\" Type=\"1\" Reboot=\"0\" Info=\"\" />", Weather->GetCloudSpeedLower()); strcat(Section, SectionNode);
		sprintf(SectionNode, "<CloudSpeedUpper Value=\"%i\" Type=\"1\" Reboot=\"0\" Info=\"\" />", Weather->GetCloudSpeedUpper()); strcat(Section, SectionNode);
		sprintf(SectionNode, "<FogFarDay Value=\"%.1f\" Type=\"2\" Reboot=\"0\" Info=\"\" />", Weather->GetFogDayFar()); strcat(Section, SectionNode);
		sprintf(SectionNode, "<FogFarNight Value=\"%.1f\" Type=\"2\" Reboot=\"0\" Info=\"\" />", Weather->GetFogNightFar()); strcat(Section, SectionNode);
		sprintf(SectionNode, "<FogNearDay Value=\"%.1f\" Type=\"2\" Reboot=\"0\" Info=\"\" />", Weather->GetFogDayNear()); strcat(Section, SectionNode);
		sprintf(SectionNode, "<FogNearNight Value=\"%.1f\" Type=\"2\" Reboot=\"0\" Info=\"\" />", Weather->GetFogNightNear()); strcat(Section, SectionNode);
		sprintf(SectionNode, "<SunDamage Value=\"%i\" Type=\"1\" Reboot=\"0\" Info=\"\" />", Weather->GetSunDamage()); strcat(Section, SectionNode);
		sprintf(SectionNode, "<SunGlare Value=\"%i\" Type=\"1\" Reboot=\"0\" Info=\"\" />", Weather->GetSunGlare()); strcat(Section, SectionNode);
		sprintf(SectionNode, "<TransDelta Value=\"%i\" Type=\"1\" Reboot=\"0\" Info=\"\" />", Weather->GetTransDelta()); strcat(Section, SectionNode);
		sprintf(SectionNode, "<WindSpeed Value=\"%i\" Type=\"1\" Reboot=\"0\" Info=\"\" />", Weather->GetWindSpeed()); strcat(Section, SectionNode);
		sprintf(SectionNode, "<UpperLayer Value=\"%s\" Type=\"3\" Reboot=\"0\" Info=\"\" />", Weather->textureLayers[0].ddsPath.m_data); strcat(Section, SectionNode);
		sprintf(SectionNode, "<LowerLayer Value=\"%s\" Type=\"3\" Reboot=\"0\" Info=\"\" />", Weather->textureLayers[1].ddsPath.m_data); strcat(Section, SectionNode);
		strcat(Section, "</Main>");
		strcat(Section, "</");
		strcat(Section, WeatherName);
		strcat(Section, ">");
		strncpy(ConfigB, Config, SectionPosition.End - Config);
		strcat(ConfigB, Section);
		strncat(ConfigB, SectionPosition.End, Config + strlen(Config) - SectionPosition.End);
		strcpy(Config, ConfigB);
		memset(ConfigB, NULL, FileSize);
	}*/

}

void SettingManager::Initialize() {

	Logger::Log("Starting the settings manager...");
	TheSettingManager = new SettingManager();

	TheSettingManager->GameLoading = false;
	TheSettingManager->SettingsChanged = true;
	TheSettingManager->hasUnsavedChanges = false;
	TheSettingManager->ReloadPending = false;
}

void SettingManager::LoadSettings() {
	CellProfiler::Scope profileReload(CellProfiler::Scope::Reload);

	auto timer = TimeLogger();
	ReloadPending = false; // this call rebuilds everything, so any deferred reload is covered

	StringList List;
	StringList InnerList;
	SettingsWaterStruct SW{};
	SettingsColoringStruct SC{};
	SettingsWeatherStruct SE{};
	char Value[80];

	if (!Config.configLoaded) Config.Init();

	SettingsMain.Main.RemoveUnderwater = GetSettingI("Main.Main.Water", "RemoveUnderwater");
	SettingsMain.Main.RemovePrecipitations = GetSettingI("Main.Main.Precipitations", "RemovePrecipitations");
	SettingsMain.Main.ForceReflections = GetSettingI("Main.Main.Water", "ForceReflections");
	SettingsMain.Main.MemoryHeapManagement = GetSettingI("Main.Main.Memory", "HeapManagement");
	SettingsMain.Main.MemoryTextureManagement = GetSettingI("Main.Main.Memory", "TextureManagement");
	SettingsMain.Main.AnisotropicFilter = GetSettingI("Main.Main.Misc", "AnisotropicFilter");
	SettingsMain.Main.FarPlaneDistance = GetSettingF("Main.Main.Misc", "FarPlaneDistance");
	SettingsMain.Main.ScreenshotKey = GetSettingI("Main.Main.Misc", "ScreenshotKey");
	SettingsMain.Main.HDRScreenshot = GetSettingI("Main.Main.Misc", "HDRScreenshot");
	SettingsMain.Main.ReplaceIntro = GetSettingI("Main.Main.Misc", "ReplaceIntro");
	SettingsMain.Main.ForceMSAA = GetSettingI("Main.Main.Misc", "ForceMSAA");
	SettingsMain.Main.DisableTMSAAWithDXVK = GetSettingI("Main.Main.Misc", "DisableTMSAAWithDXVK");
	SettingsMain.Main.SkipFog = GetSettingI("Main.Main.Misc", "SkipFog");
	SettingsMain.Main.RenderEffects = GetSettingI("Main.Main.Misc", "RenderEffects");
	SettingsMain.Main.RenderPreTonemapping = GetSettingI("Main.Main.Misc", "RenderPreTonemapping");
	SettingsMain.Main.FrameChain = GetSettingI("Main.Main.Performance", "FrameChain");
	SettingsMain.Main.ChainUsesGameTexture = GetSettingI("Main.Main.Performance", "ChainUsesGameTexture");
	SettingsMain.Main.OriginalBehaviour = GetSettingI("Main.Main.Compat", "OriginalBehaviour");
	SettingsMain.Main.DedicatedGodRays = GetSettingI("Main.Main.Performance", "DedicatedGodRays");
	SettingsMain.Main.SlimDepthBuffer = GetSettingI("Main.Main.Performance", "SlimDepthBuffer");
	SettingsMain.Main.DedicatedAO = GetSettingI("Main.Main.Performance", "DedicatedAO");
	SettingsMain.Main.CompositeFog = GetSettingI("Main.Main.Performance", "CompositeFog");
	SettingsMain.Main.MergedPointShadows = GetSettingI("Main.Main.Performance", "MergedPointShadows");
	SettingsMain.Main.CubeMapFaceCulling = GetSettingI("Main.Main.Performance", "CubeMapFaceCulling");
	SettingsMain.Main.SkipUnusedCubeMap = GetSettingI("Main.Main.Performance", "SkipUnusedCubeMap");
	SettingsMain.Main.CubeMapCameraCulling = GetSettingI("Main.Main.Performance", "CubeMapCameraCulling");
	SettingsMain.Main.LampShadowSplit = GetSettingI("Main.Main.Performance", "LampShadowSplit");
	SettingsMain.Main.LampShadowFarEveryOther = GetSettingI("Main.Main.Performance", "LampShadowFarEveryOther");
	SettingsMain.Main.LampShadowNearDistance = std::clamp(GetSettingI("Main.Main.Performance", "LampShadowNearDistance"), 128, 8192);
	SettingsMain.Main.NormalsPacked10 = GetSettingI("Main.Main.Performance", "NormalsPacked10");
	SettingsMain.Main.NormalsSinglePass = GetSettingI("Main.Main.Performance", "NormalsSinglePass");
	SettingsMain.Main.WaterReflectionSkip = GetSettingI("Main.Main.Performance", "WaterReflectionSkip");
	SettingsMain.Main.WaterReflectionSkipFrames = std::clamp(GetSettingI("Main.Main.Performance", "WaterReflectionSkipFrames"), 1, 60);
	SettingsMain.Main.WaterReflectionHalfRate = GetSettingI("Main.Main.Performance", "WaterReflectionHalfRate");
	SettingsMain.Main.WaterReflectionSmallShare = std::clamp(GetSettingF("Main.Main.Performance", "WaterReflectionSmallShare"), 0.0f, 1.0f);
	SettingsMain.Main.LampShadowSplitStableFrames = GetSettingI("Main.Main.Performance", "LampShadowSplitStableFrames");
	SettingsMain.Main.LampShadowSplitRebuildFaces = GetSettingI("Main.Main.Performance", "LampShadowSplitRebuildFaces");
	SettingsMain.Main.LampShadowSplitRefreshFrames = GetSettingI("Main.Main.Performance", "LampShadowSplitRefreshFrames");
	SettingsMain.Main.LampShadowSplitPool = GetSettingI("Main.Main.Performance", "LampShadowSplitPool");
	SettingsMain.Main.PartialShadowAtlasUpdate = GetSettingI("Main.Main.Performance", "PartialShadowAtlasUpdate");
	SettingsMain.Main.StaggeredSunShadows = GetSettingI("Main.Main.Performance", "StaggeredSunShadows");
	SettingsMain.Main.SkipRedundantConstants = GetSettingI("Main.Main.Performance", "SkipRedundantConstants");
	SettingsMain.Main.SharedShadowWalk = GetSettingI("Main.Main.Performance", "SharedShadowWalk");
	SettingsMain.Main.BatchScriptSettings = GetSettingI("Main.Main.Performance", "BatchScriptSettings");
	SettingsMain.Main.PortalLightPriority = GetSettingI("Main.Main.Performance", "PortalLightPriority");
	SettingsMain.Main.PortalCullUnshadowed = GetSettingI("Main.Main.Performance", "PortalCullUnshadowed");
	SettingsMain.Main.HiddenObjectCulling = GetSettingI("Main.Main.Performance", "HiddenObjectCulling");
	SettingsMain.Main.HiddenObjectCullingMaxAge = (UInt8)std::clamp(GetSettingI("Main.Main.Performance", "HiddenObjectCullingMaxAge"), 1, 7);
	if (SettingsMain.Main.OriginalBehaviour) {	// stock NVR: none of our performance ports (Terrain and POM keys are gated where they are read)
		SettingsMain.Main.FrameChain = SettingsMain.Main.ChainUsesGameTexture = SettingsMain.Main.DedicatedGodRays = false;
		SettingsMain.Main.SlimDepthBuffer = SettingsMain.Main.DedicatedAO = SettingsMain.Main.CompositeFog = SettingsMain.Main.MergedPointShadows = false;
		SettingsMain.Main.CubeMapFaceCulling = SettingsMain.Main.SkipUnusedCubeMap = SettingsMain.Main.CubeMapCameraCulling = false;
		SettingsMain.Main.LampShadowSplit = false;
		SettingsMain.Main.PartialShadowAtlasUpdate = SettingsMain.Main.SharedShadowWalk = SettingsMain.Main.BatchScriptSettings = false;
		SettingsMain.Main.PortalLightPriority = SettingsMain.Main.PortalCullUnshadowed = SettingsMain.Main.HiddenObjectCulling = false;
	}

	SettingsMain.FrameRate.SmartControl = GetSettingI("Main.FrameRate.SmartControl", "SmartControl");
	SettingsMain.FrameRate.SmartControlFPS = GetSettingI("Main.FrameRate.SmartControl", "SmartControlFPS");
	SettingsMain.FrameRate.FlowControl = GetSettingF("Main.FrameRate.SmartControl", "FlowControl");
	SettingsMain.FrameRate.SmartBackgroundProcess = GetSettingI("Main.FrameRate.Stuttering", "SmartBackgroundProcess");
	SettingsMain.FrameRate.BackgroundThreadPriority = GetSettingI("Main.FrameRate.Stuttering", "BackgroundThreadPriority");

	SettingsMain.CullingProcess.EnableCulling = GetSettingI("Main.CullingProcess.Main", "EnableCulling");
	SettingsMain.CullingProcess.EnableReflectionCulling = GetSettingI("Main.CullingProcess.Main", "EnableReflectionCulling");
	SettingsMain.CullingProcess.CullMinSize = GetSettingF("Main.CullingProcess.Main", "CullMinSize");
	SettingsMain.CullingProcess.CullMinSizeReflection = GetSettingF("Main.CullingProcess.Main", "CullMinSizeReflection");

	SettingsMain.OcclusionCulling.Enabled = GetSettingI("Main.OcclusionCulling.Main", "Enabled");
	SettingsMain.OcclusionCulling.OcclusionMapRatio = GetSettingI("Main.OcclusionCulling.Main", "OcclusionMapRatio");
	SettingsMain.OcclusionCulling.OccludingStatic = GetSettingI("Main.OcclusionCulling.Main", "OccludingStatic");
	SettingsMain.OcclusionCulling.OccludedStatic = GetSettingI("Main.OcclusionCulling.Main", "OccludedStatic");
	SettingsMain.OcclusionCulling.OccludedDistantStatic = GetSettingI("Main.OcclusionCulling.Main", "OccludedDistantStatic");
	SettingsMain.OcclusionCulling.OccludedDistantStaticIC = GetSettingI("Main.OcclusionCulling.Main", "OccludedDistantStaticIC");
	SettingsMain.OcclusionCulling.OccludingStaticMin = GetSettingF("Main.OcclusionCulling.Main", "OccludingStaticMin");
	SettingsMain.OcclusionCulling.OccludedStaticMin = GetSettingF("Main.OcclusionCulling.Main", "OccludedStaticMin");
	SettingsMain.OcclusionCulling.OccludedStaticMax = GetSettingF("Main.OcclusionCulling.Main", "OccludedStaticMax");
	SettingsMain.OcclusionCulling.OccludedDistantStaticMax = GetSettingF("Main.OcclusionCulling.Main", "OccludedDistantStaticMax");

	SettingsMain.CameraMode.Enabled = GetSettingI("Main.CameraMode.Main", "Enabled");
	SettingsMain.CameraMode.Crosshair = GetSettingI("Main.CameraMode.Main", "Crosshair");
	SettingsMain.CameraMode.ChasingFirst = GetSettingI("Main.CameraMode.Main", "ChasingFirst");
	SettingsMain.CameraMode.ChasingThird = GetSettingI("Main.CameraMode.Main", "ChasingThird");
	SettingsMain.CameraMode.FoV = GetSettingF("Main.CameraMode.Main", "FoV");
	SettingsMain.CameraMode.Offset.x = GetSettingF("Main.CameraMode.Positioning", "OffsetX");
	SettingsMain.CameraMode.Offset.y = GetSettingF("Main.CameraMode.Positioning", "OffsetY");
	SettingsMain.CameraMode.Offset.z = GetSettingF("Main.CameraMode.Positioning", "OffsetZ");
	SettingsMain.CameraMode.DialogOffset.x = GetSettingF("Main.CameraMode.Positioning", "DialogOffsetX");
	SettingsMain.CameraMode.DialogOffset.y = GetSettingF("Main.CameraMode.Positioning", "DialogOffsetY");
	SettingsMain.CameraMode.DialogOffset.z = GetSettingF("Main.CameraMode.Positioning", "DialogOffsetZ");
	SettingsMain.CameraMode.AimingOffset.x = GetSettingF("Main.CameraMode.Positioning", "AimingOffsetX");
	SettingsMain.CameraMode.AimingOffset.y = GetSettingF("Main.CameraMode.Positioning", "AimingOffsetY");
	SettingsMain.CameraMode.AimingOffset.z = GetSettingF("Main.CameraMode.Positioning", "AimingOffsetZ");

	SettingsMain.IKFoot.Enabled = GetSettingI("Main.IKFoot.Main", "Enabled");
	SettingsMain.IKFoot.Coeff = GetSettingF("Main.IKFoot.Main", "Coeff");
	SettingsMain.IKFoot.CoeffThigh = GetSettingF("Main.IKFoot.Main", "CoeffThigh");
	SettingsMain.IKFoot.CoeffCalf = GetSettingF("Main.IKFoot.Main", "CoeffCalf");
	SettingsMain.IKFoot.CoeffFoot = GetSettingF("Main.IKFoot.Main", "CoeffFoot");
	SettingsMain.IKFoot.CoeffToe = GetSettingF("Main.IKFoot.Main", "CoeffToe");

	SettingsMain.EquipmentMode.Enabled = GetSettingI("Main.EquipmentMode.Main", "Enabled");
	SettingsMain.EquipmentMode.TorchKey = GetSettingI("Main.EquipmentMode.Main", "TorchKey");
	SettingsMain.EquipmentMode.SleepingEquipment = GetSettingI("Main.EquipmentMode.Main", "SleepingEquipment");
	SettingsMain.EquipmentMode.SwimmingEquipment = GetSettingI("Main.EquipmentMode.Main", "SwimmingEquipment");
	SettingsMain.EquipmentMode.CombatEquipmentKey = GetSettingI("Main.EquipmentMode.Main", "CombatEquipmentKey");
	SettingsMain.EquipmentMode.DualBlockDelay = GetSettingF("Main.EquipmentMode.Main", "DualBlockDelay");
	SettingsMain.EquipmentMode.ShieldOnBackPos.x = GetSettingF("Main.EquipmentMode.Positioning", "ShieldOnBackPosX");
	SettingsMain.EquipmentMode.ShieldOnBackPos.y = GetSettingF("Main.EquipmentMode.Positioning", "ShieldOnBackPosY");
	SettingsMain.EquipmentMode.ShieldOnBackPos.z = GetSettingF("Main.EquipmentMode.Positioning", "ShieldOnBackPosZ");
	SettingsMain.EquipmentMode.ShieldOnBackRot.x = GetSettingF("Main.EquipmentMode.Positioning", "ShieldOnBackRotX");
	SettingsMain.EquipmentMode.ShieldOnBackRot.y = GetSettingF("Main.EquipmentMode.Positioning", "ShieldOnBackRotY");
	SettingsMain.EquipmentMode.ShieldOnBackRot.z = GetSettingF("Main.EquipmentMode.Positioning", "ShieldOnBackRotZ");
	SettingsMain.EquipmentMode.WeaponOnBackPos.x = GetSettingF("Main.EquipmentMode.Positioning", "WeaponOnBackPosX");
	SettingsMain.EquipmentMode.WeaponOnBackPos.y = GetSettingF("Main.EquipmentMode.Positioning", "WeaponOnBackPosY");
	SettingsMain.EquipmentMode.WeaponOnBackPos.z = GetSettingF("Main.EquipmentMode.Positioning", "WeaponOnBackPosZ");
	SettingsMain.EquipmentMode.WeaponOnBackRot.x = GetSettingF("Main.EquipmentMode.Positioning", "WeaponOnBackRotX");
	SettingsMain.EquipmentMode.WeaponOnBackRot.y = GetSettingF("Main.EquipmentMode.Positioning", "WeaponOnBackRotY");
	SettingsMain.EquipmentMode.WeaponOnBackRot.z = GetSettingF("Main.EquipmentMode.Positioning", "WeaponOnBackRotZ");
	SettingsMain.EquipmentMode.TwoHandWeaponOnBackPos.x = GetSettingF("Main.EquipmentMode.Positioning", "TwoHandWeaponOnBackPosX");
	SettingsMain.EquipmentMode.TwoHandWeaponOnBackPos.y = GetSettingF("Main.EquipmentMode.Positioning", "TwoHandWeaponOnBackPosY");
	SettingsMain.EquipmentMode.TwoHandWeaponOnBackPos.z = GetSettingF("Main.EquipmentMode.Positioning", "TwoHandWeaponOnBackPosZ");
	SettingsMain.EquipmentMode.TwoHandWeaponOnBackRot.x = GetSettingF("Main.EquipmentMode.Positioning", "TwoHandWeaponOnBackRotX");
	SettingsMain.EquipmentMode.TwoHandWeaponOnBackRot.y = GetSettingF("Main.EquipmentMode.Positioning", "TwoHandWeaponOnBackRotY");
	SettingsMain.EquipmentMode.TwoHandWeaponOnBackRot.z = GetSettingF("Main.EquipmentMode.Positioning", "TwoHandWeaponOnBackRotZ");
	SettingsMain.EquipmentMode.BowOnBackPos.x = GetSettingF("Main.EquipmentMode.Positioning", "BowOnBackPosX");
	SettingsMain.EquipmentMode.BowOnBackPos.y = GetSettingF("Main.EquipmentMode.Positioning", "BowOnBackPosY");
	SettingsMain.EquipmentMode.BowOnBackPos.z = GetSettingF("Main.EquipmentMode.Positioning", "BowOnBackPosZ");
	SettingsMain.EquipmentMode.BowOnBackRot.x = GetSettingF("Main.EquipmentMode.Positioning", "BowOnBackRotX");
	SettingsMain.EquipmentMode.BowOnBackRot.y = GetSettingF("Main.EquipmentMode.Positioning", "BowOnBackRotY");
	SettingsMain.EquipmentMode.BowOnBackRot.z = GetSettingF("Main.EquipmentMode.Positioning", "BowOnBackRotZ");
	SettingsMain.EquipmentMode.StaffOnBackPos.x = GetSettingF("Main.EquipmentMode.Positioning", "StaffOnBackPosX");
	SettingsMain.EquipmentMode.StaffOnBackPos.y = GetSettingF("Main.EquipmentMode.Positioning", "StaffOnBackPosY");
	SettingsMain.EquipmentMode.StaffOnBackPos.z = GetSettingF("Main.EquipmentMode.Positioning", "StaffOnBackPosZ");
	SettingsMain.EquipmentMode.StaffOnBackRot.x = GetSettingF("Main.EquipmentMode.Positioning", "StaffOnBackRotX");
	SettingsMain.EquipmentMode.StaffOnBackRot.y = GetSettingF("Main.EquipmentMode.Positioning", "StaffOnBackRotY");
	SettingsMain.EquipmentMode.StaffOnBackRot.z = GetSettingF("Main.EquipmentMode.Positioning", "StaffOnBackRotZ");
	SettingsMain.EquipmentMode.TorchOnBeltPos.x = GetSettingF("Main.EquipmentMode.Positioning", "TorchOnBeltPosX");
	SettingsMain.EquipmentMode.TorchOnBeltPos.y = GetSettingF("Main.EquipmentMode.Positioning", "TorchOnBeltPosY");
	SettingsMain.EquipmentMode.TorchOnBeltPos.z = GetSettingF("Main.EquipmentMode.Positioning", "TorchOnBeltPosZ");
	SettingsMain.EquipmentMode.TorchOnBeltRot.x = GetSettingF("Main.EquipmentMode.Positioning", "TorchOnBeltRotX");
	SettingsMain.EquipmentMode.TorchOnBeltRot.y = GetSettingF("Main.EquipmentMode.Positioning", "TorchOnBeltRotY");
	SettingsMain.EquipmentMode.TorchOnBeltRot.z = GetSettingF("Main.EquipmentMode.Positioning", "TorchOnBeltRotZ");

	SettingsMain.MountedCombat.Enabled = GetSettingI("Main.MountedCombat.Main", "Enabled");
	SettingsMain.MountedCombat.WeaponOnBackPos.x = GetSettingF("Main.MountedCombat.Positioning", "WeaponOnBackPosX");
	SettingsMain.MountedCombat.WeaponOnBackPos.y = GetSettingF("Main.MountedCombat.Positioning", "WeaponOnBackPosY");
	SettingsMain.MountedCombat.WeaponOnBackPos.z = GetSettingF("Main.MountedCombat.Positioning", "WeaponOnBackPosZ");
	SettingsMain.MountedCombat.WeaponOnBackRot.x = GetSettingF("Main.MountedCombat.Positioning", "WeaponOnBackRotX");
	SettingsMain.MountedCombat.WeaponOnBackRot.y = GetSettingF("Main.MountedCombat.Positioning", "WeaponOnBackRotY");
	SettingsMain.MountedCombat.WeaponOnBackRot.z = GetSettingF("Main.MountedCombat.Positioning", "WeaponOnBackRotZ");
	SettingsMain.MountedCombat.TwoHandWeaponOnBackPos.x = GetSettingF("Main.MountedCombat.Positioning", "TwoHandWeaponOnBackPosX");
	SettingsMain.MountedCombat.TwoHandWeaponOnBackPos.y = GetSettingF("Main.MountedCombat.Positioning", "TwoHandWeaponOnBackPosY");
	SettingsMain.MountedCombat.TwoHandWeaponOnBackPos.z = GetSettingF("Main.MountedCombat.Positioning", "TwoHandWeaponOnBackPosZ");
	SettingsMain.MountedCombat.TwoHandWeaponOnBackRot.x = GetSettingF("Main.MountedCombat.Positioning", "TwoHandWeaponOnBackRotX");
	SettingsMain.MountedCombat.TwoHandWeaponOnBackRot.y = GetSettingF("Main.MountedCombat.Positioning", "TwoHandWeaponOnBackRotY");
	SettingsMain.MountedCombat.TwoHandWeaponOnBackRot.z = GetSettingF("Main.MountedCombat.Positioning", "TwoHandWeaponOnBackRotZ");
	SettingsMain.MountedCombat.BowOnBackPos.x = GetSettingF("Main.MountedCombat.Positioning", "BowOnBackPosX");
	SettingsMain.MountedCombat.BowOnBackPos.y = GetSettingF("Main.MountedCombat.Positioning", "BowOnBackPosY");
	SettingsMain.MountedCombat.BowOnBackPos.z = GetSettingF("Main.MountedCombat.Positioning", "BowOnBackPosZ");
	SettingsMain.MountedCombat.BowOnBackRot.x = GetSettingF("Main.MountedCombat.Positioning", "BowOnBackRotX");
	SettingsMain.MountedCombat.BowOnBackRot.y = GetSettingF("Main.MountedCombat.Positioning", "BowOnBackRotY");
	SettingsMain.MountedCombat.BowOnBackRot.z = GetSettingF("Main.MountedCombat.Positioning", "BowOnBackRotZ");
	SettingsMain.MountedCombat.StaffOnBackPos.x = GetSettingF("Main.MountedCombat.Positioning", "StaffOnBackPosX");
	SettingsMain.MountedCombat.StaffOnBackPos.y = GetSettingF("Main.MountedCombat.Positioning", "StaffOnBackPosY");
	SettingsMain.MountedCombat.StaffOnBackPos.z = GetSettingF("Main.MountedCombat.Positioning", "StaffOnBackPosZ");
	SettingsMain.MountedCombat.StaffOnBackRot.x = GetSettingF("Main.MountedCombat.Positioning", "StaffOnBackRotX");
	SettingsMain.MountedCombat.StaffOnBackRot.y = GetSettingF("Main.MountedCombat.Positioning", "StaffOnBackRotY");
	SettingsMain.MountedCombat.StaffOnBackRot.z = GetSettingF("Main.MountedCombat.Positioning", "StaffOnBackRotZ");

	SettingsMain.GrassMode.Enabled = GetSettingI("Main.GrassMode.Main", "Enabled");

	SettingsMain.SleepingMode.Enabled = GetSettingI("Main.SleepingMode.Main", "Enabled");
	SettingsMain.SleepingMode.Mode = GetSettingI("Main.SleepingMode.Main", "Mode");

	SettingsMain.WeatherMode.Enabled = GetSettingI("Main.WeatherMode.Main", "Enabled");
	SettingsMain.WeatherMode.CoeffNight.x = GetSettingF("Main.WeatherMode.General", "CoeffNightR");
	SettingsMain.WeatherMode.CoeffNight.y = GetSettingF("Main.WeatherMode.General", "CoeffNightG");
	SettingsMain.WeatherMode.CoeffNight.z = GetSettingF("Main.WeatherMode.General", "CoeffNightB");
	SettingsMain.WeatherMode.CoeffFog.x = GetSettingF("Main.WeatherMode.General", "CoeffFogR");
	SettingsMain.WeatherMode.CoeffFog.y = GetSettingF("Main.WeatherMode.General", "CoeffFogG");
	SettingsMain.WeatherMode.CoeffFog.z = GetSettingF("Main.WeatherMode.General", "CoeffFogB");
	SettingsMain.WeatherMode.CoeffSun.x = GetSettingF("Main.WeatherMode.General", "CoeffSunR");
	SettingsMain.WeatherMode.CoeffSun.y = GetSettingF("Main.WeatherMode.General", "CoeffSunG");
	SettingsMain.WeatherMode.CoeffSun.z = GetSettingF("Main.WeatherMode.General", "CoeffSunB");

	SettingsMain.ShadowMode.NearQuality = GetSettingF("Main.ShadowMode.Main", "NearQuality");

	SettingsMain.Menu.KeyEnable = GetSettingI("Main.Menu.Keys", "KeyEnable");
	SettingsMain.Menu.KeySave = GetSettingI("Main.Menu.Keys", "KeySave");
	SettingsMain.Menu.KeyLocations = GetSettingI("Main.Menu.Keys", "KeyLocations");
	SettingsMain.Menu.KeySeeThrough = GetSettingI("Main.Menu.Keys", "KeySeeThrough");
	SettingsMain.Menu.EditOpacity = std::clamp(GetSettingF("Main.Menu.Style", "EditOpacity"), 0.0f, 1.0f);
	{
		// A user toml written before the black-and-blue style holds the old default accent and none of the new keys.
		// Treat that as unset (the file is left alone until the user saves from the Style page).
		auto userHas = [&](const char* Key) {
			StringList keys;
			SplitString("_Main.Menu.Style", ".", &keys);
			tomlValue* section = Config.FindSection(&Config.TomlConfig, &keys);
			if (!section) return false;
			try { section->at(Key); return true; } catch (const std::exception&) { return false; }
		};
		char accent[80];
		strcpy(accent, GetSettingS("Main.Menu.Style", "AccentColor", Value));
		static const char* newKeys[] = { "BackgroundColor", "PanelColor", "FrameColor", "TextColor", "CursorColor", "CursorMatchesAccent" };
		bool anyNew = false;
		for (const char* k : newKeys) anyNew = anyNew || userHas(k);
		if (!strcmp(accent, "212,166,94") && !anyNew) strcpy(accent, "240,188,100"); // keep in sync with the defaults toml
		FillFromString(accent, ",", SettingsMain.Menu.AccentColor);
		FillFromString(GetSettingS("Main.Menu.Style", "BackgroundColor", Value), ",", SettingsMain.Menu.BackgroundColor);
		FillFromString(GetSettingS("Main.Menu.Style", "PanelColor", Value), ",", SettingsMain.Menu.PanelColor);
		FillFromString(GetSettingS("Main.Menu.Style", "FrameColor", Value), ",", SettingsMain.Menu.FrameColor);
		FillFromString(GetSettingS("Main.Menu.Style", "TextColor", Value), ",", SettingsMain.Menu.TextColor);
		FillFromString(GetSettingS("Main.Menu.Style", "CursorColor", Value), ",", SettingsMain.Menu.CursorColor);
		SettingsMain.Menu.CursorMatchesAccent = GetSettingI("Main.Menu.Style", "CursorMatchesAccent");
		SettingsMain.Menu.PlainFont = GetSettingI("Main.Menu.Style", "PlainFont");

		// A user toml that holds exactly the old black and blue colors, and was never saved by the western Style page
		// (which writes Palette), had them written by the old defaults: show the western colors instead. Memory only.
		UInt8* colors[5] = { SettingsMain.Menu.AccentColor, SettingsMain.Menu.BackgroundColor, SettingsMain.Menu.PanelColor, SettingsMain.Menu.FrameColor, SettingsMain.Menu.TextColor };
		static const UInt8 blackBlue[5][3] = { { 40, 140, 255 }, { 8, 9, 12 }, { 14, 17, 24 }, { 22, 28, 40 }, { 226, 232, 242 } };
		static const UInt8 western[5][3] = { { 240, 188, 100 }, { 28, 14, 8 }, { 45, 24, 14 }, { 74, 43, 22 }, { 255, 244, 214 } };	// keep in sync with the defaults toml
		bool oldDefaults = !userHas("Palette");
		// keys the user's file lacks already read as the western defaults, so those count too
		for (int i = 0; i < 5; i++) oldDefaults = oldDefaults && (!memcmp(colors[i], blackBlue[i], 3) || !memcmp(colors[i], western[i], 3));
		if (oldDefaults) for (int i = 0; i < 5; i++) memcpy(colors[i], western[i], 3);
	}

	SettingsMain.Purger.Enabled = GetSettingI("Main.Purger.Main", "Enabled");
	SettingsMain.Purger.Time = GetSettingI("Main.Purger.Main", "Time");
	SettingsMain.Purger.PurgeTextures = GetSettingI("Main.Purger.Main", "PurgeTextures");
	SettingsMain.Purger.PurgeCells = GetSettingI("Main.Purger.Main", "PurgeCells");
	SettingsMain.Purger.Key = GetSettingI("Main.Purger.Main", "Key");

	SettingsMain.Gravity.Enabled = GetSettingI("Main.Gravity.Main", "Enabled");
	SettingsMain.Gravity.Value = GetSettingF("Main.Gravity.Main", "Value");

	SettingsMain.Dodge.Enabled = GetSettingI("Main.Dodge.Main", "Enabled");
	SettingsMain.Dodge.AcrobaticsLevel = GetSettingI("Main.Dodge.Main", "AcrobaticsLevel");
	SettingsMain.Dodge.DoubleTap = GetSettingI("Main.Dodge.Main", "DoubleTap");
	SettingsMain.Dodge.DoubleTapTime = GetSettingF("Main.Dodge.Main", "DoubleTapTime");

	SettingsMain.FlyCam.Enabled = GetSettingI("Main.FlyCam.Main", "Enabled");
	SettingsMain.FlyCam.ScrollMultiplier = GetSettingF("Main.FlyCam.Main", "ScrollMultiplier");
	SettingsMain.FlyCam.KeyAdd = GetSettingI("Main.FlyCam.Main", "KeyAdd");
	SettingsMain.FlyCam.KeySubtract = GetSettingI("Main.FlyCam.Main", "KeySubtract");
	SettingsMain.FlyCam.StepValue = GetSettingF("Main.FlyCam.Main", "StepValue");

	static bool oldLocationsKeyLogged = false;
	if (!oldLocationsKeyLogged && FindKeyIn(&Config, &Config.TomlConfig, "_Main.Main.Locations", "Enabled")) {
		oldLocationsKeyLogged = true;
		Logger::Log("[Locations] [_Main.Main.Locations] Enabled in your toml is no longer used: Locations always runs unless Cartographer.esp is loaded.");
	}
	SettingsMain.Locations.BlendSeconds = GetSettingF("Main.Main.Locations", "BlendSeconds");
	SettingsMain.Locations.BlendHz = GetSettingF("Main.Main.Locations", "BlendHz");
	SettingsMain.Locations.DebugLog = GetSettingI("Main.Main.Locations", "DebugLog");
	SettingsMain.Locations.PresetEditor = GetSettingI("Main.Main.Locations", "PresetEditor");
	SettingsMain.WeatherPresets.Enabled = GetSettingI("Main.Main.WeatherPresets", "Enabled");
	SettingsMain.WeatherPresets.FollowGameTransition = GetSettingI("Main.Main.WeatherPresets", "FollowGameTransition");
	SettingsMain.WeatherPresets.BlendSeconds = GetSettingF("Main.Main.WeatherPresets", "BlendSeconds");
	SettingsMain.WeatherPresets.TimeSlots = GetSettingI("Main.Main.WeatherPresets", "TimeSlots");
	SettingsMain.WeatherPresets.DawnStart = GetSettingF("Main.Main.WeatherPresets", "DawnStart");
	SettingsMain.WeatherPresets.DayStart = GetSettingF("Main.Main.WeatherPresets", "DayStart");
	SettingsMain.WeatherPresets.MiddayStart = GetSettingF("Main.Main.WeatherPresets", "MiddayStart");
	SettingsMain.WeatherPresets.DuskStart = GetSettingF("Main.Main.WeatherPresets", "DuskStart");
	SettingsMain.WeatherPresets.NightStart = GetSettingF("Main.Main.WeatherPresets", "NightStart");
	SettingsMain.WeatherPresets.LateNightStart = GetSettingF("Main.Main.WeatherPresets", "LateNightStart");
	SettingsMain.Profiler.Enabled = GetSettingI("Main.Main.Profiler", "Enabled");
	SettingsMain.Profiler.IntervalSeconds = GetSettingF("Main.Main.Profiler", "IntervalSeconds");
	SettingsMain.Profiler.AutoBenchmark = GetSettingI("Main.Main.Profiler", "AutoBenchmark");
	SettingsMain.Profiler.AutoBenchmarkSeconds = GetSettingF("Main.Main.Profiler", "AutoBenchmarkSeconds");
	SettingsMain.Profiler.CellChangeTiming = GetSettingI("Main.Main.Profiler", "CellChangeTiming");
	SettingsMain.Profiler.WorldBreakdown = GetSettingI("Main.Main.Profiler", "WorldBreakdown");
	SettingsMain.Profiler.StartupLog = GetSettingI("Main.Main.Profiler", "StartupLog");
	SettingsMain.Profiler.MemoryLog = GetSettingI("Main.Main.Profiler", "MemoryLog");
	SettingsMain.Profiler.MemoryLogSeconds = GetSettingF("Main.Main.Profiler", "MemoryLogSeconds");
	SettingsMain.Profiler.Csv = GetSettingI("Main.Main.Profiler", "Csv");
#ifdef NVGX_PROFILE_BUILD
	// Profiling build for one player's machine: measure everything with no toml edits (old tomls may hold Enabled = false).
	SettingsMain.Profiler.Enabled = true;
	SettingsMain.Profiler.Csv = true;
	SettingsMain.Profiler.WorldBreakdown = true;
	SettingsMain.Profiler.CellChangeTiming = true;
	SettingsMain.Profiler.StartupLog = true;
	SettingsMain.Profiler.AutoBenchmark = false;
	if (SettingsMain.Profiler.IntervalSeconds < 5.0f) SettingsMain.Profiler.IntervalSeconds = 10.0f;
#endif

	SettingsMain.Develop.DebugMode = GetSettingI("Main.Develop.Main", "DebugMode");
	SettingsMain.Develop.TraceShaders = GetSettingI("Main.Develop.Main", "TraceShaders");


	Config.FillSections(&List, "Weathers"); // get the list of weathers
	for (StringList::iterator Iter = List.begin(); Iter != List.end(); ++Iter) {
		const char* WeatherSection = Iter->c_str();
		char SectionName[80];
		char Key[12];
		UInt8 Color[3];
		strcpy(SectionName, "Weathers.");
		strcat(SectionName, WeatherSection);
		strcat(SectionName, ".Colors");
		for (int x = 0; x < TESWeather::kNumColorTypes; x++) {
			sprintf(Key, "Color%i", x);
			SplitString(GetSettingS(SectionName, Key, Value), " ", &InnerList);
			for (int y = 0; y < TESWeather::kNumTimeOfDay; y++) {
				FillFromString(InnerList[y].c_str(), ",", Color);
				SE.Colors[x].colors[y].r = Color[0];
				SE.Colors[x].colors[y].g = Color[1];
				SE.Colors[x].colors[y].b = Color[2];
			}
		}
		strcpy(SectionName, "Weathers.");
		strcat(SectionName, WeatherSection);
		strcat(SectionName, ".HDR");
		FillFromString(GetSettingS(SectionName, "HDR", Value), " ", SE.HDR);
		strcpy(SectionName, "Weathers.");
		strcat(SectionName, WeatherSection);
		strcat(SectionName, ".Main");
		SE.FogNearDay = GetSettingF(SectionName, "FogNearDay");
		SE.FogNearNight = GetSettingF(SectionName, "FogNearNight");
		SE.FogFarDay = GetSettingF(SectionName, "FogFarDay");
		SE.FogFarNight = GetSettingF(SectionName, "FogFarNight");
		SE.WindSpeed = GetSettingI(SectionName, "WindSpeed");
		SE.CloudSpeedLower = GetSettingI(SectionName, "CloudSpeedLower");
		SE.CloudSpeedUpper = GetSettingI(SectionName, "CloudSpeedUpper");
		SE.TransDelta = GetSettingI(SectionName, "TransDelta");
		SE.SunGlare = GetSettingI(SectionName, "SunGlare");
		SE.SunDamage = GetSettingI(SectionName, "SunDamage");
		strcpy(SE.LowerLayer, GetSettingS(SectionName, "LowerLayer", Value));
		strcpy(SE.UpperLayer, GetSettingS(SectionName, "UpperLayer", Value));
		SettingsWeather[WeatherSection] = SE;
	}

	Config.FillSections(&List, "Shaders.Coloring"); // get the list of coloring sections
	for (StringList::iterator Iter = List.begin(); Iter != List.end(); ++Iter) {
		const char* ColoringSection = Iter->c_str();
		if (strcmp(ColoringSection, "Status")) {
			char SectionName[80];
			strcpy(SectionName, "Shaders.Coloring.");
			strcat(SectionName, ColoringSection);
			SC.Strength = GetSettingF(SectionName, "Strength");
			SC.BaseGamma = GetSettingF(SectionName, "BaseGamma");
			SC.Fade = GetSettingF(SectionName, "Fade");
			SC.Contrast = GetSettingF(SectionName, "Contrast");
			SC.Saturation = GetSettingF(SectionName, "Saturation");
			SC.Bleach = GetSettingF(SectionName, "Bleach");
			SC.BleachLuma = GetSettingF(SectionName, "BleachLuma");
			SC.ColorCurve = GetSettingF(SectionName, "ColorCurve");
			SC.ColorCurveR = GetSettingF(SectionName, "ColorCurveR");
			SC.ColorCurveG = GetSettingF(SectionName, "ColorCurveG");
			SC.ColorCurveB = GetSettingF(SectionName, "ColorCurveB");
			SC.EffectGamma = GetSettingF(SectionName, "EffectGamma");
			SC.EffectGammaR = GetSettingF(SectionName, "EffectGammaR");
			SC.EffectGammaG = GetSettingF(SectionName, "EffectGammaG");
			SC.EffectGammaB = GetSettingF(SectionName, "EffectGammaB");
			SC.Linearization = GetSettingF(SectionName, "Linearization");
			SettingsColoring[ColoringSection] = SC;
		}
	}

	Config.FillSections(&List, "Shaders.Water"); // get the list of waters
	for (StringList::iterator Iter = List.begin(); Iter != List.end(); ++Iter) {
		const char* WaterSection = Iter->c_str();
		if (strcmp(WaterSection, "Status") && strcmp(WaterSection, "Ice")) {	// Ice: its own keys, read by WaterShaders
			char SectionName[80];
			strcpy(SectionName, "Shaders.Water.");
			strcat(SectionName, WaterSection);
			SW.choppiness = GetSettingF(SectionName, "choppiness");
			SW.waveWidth = GetSettingF(SectionName, "waveWidth");
			SW.waveSpeed = GetSettingF(SectionName, "waveSpeed");
			SW.reflectivity = GetSettingF(SectionName, "reflectivity");
			SW.causticsStrength = GetSettingF(SectionName, "causticsStrength");
			SW.causticsStrengthS = GetSettingF(SectionName, "causticsStrengthS");
			SW.shoreFactor = GetSettingF(SectionName, "shoreFactor");
			SW.shoreMovement = GetSettingF(SectionName, "shoreMovement");
			SW.turbidity = GetSettingF(SectionName, "turbidity");
			SW.inScattCoeff = GetSettingF(SectionName, "inScattCoeff");
			SW.inExtCoeff_R = GetSettingF(SectionName, "inExtCoeff_R");
			SW.inExtCoeff_G = GetSettingF(SectionName, "inExtCoeff_G");
			SW.inExtCoeff_B = GetSettingF(SectionName, "inExtCoeff_B");
			SW.depthDarkness = GetSettingF(SectionName, "depthDarkness");
			SettingsWater[WaterSection] = SW;
		}
	}

	SettingsChanged = true;
	OcclusionBridge::OnSettingsLoaded();	// built-in occlusion culling: live settings (no-op until it is installed)
	timer.LogTime("SettingsManager::LoadSettings");

}


/*
* Fills in a list of FormID from settings
*/
void SettingManager::GetFormList(const char* SectionName, FormsList* SettingList) {
	StringList List;
	Config.FillSections(&List, SectionName); // get the list of excluded formIDs
	if (List.size()) SettingList->reserve(List.size());
	for (StringList::iterator Iter = List.begin(); Iter != List.end(); ++Iter) {
		SettingList->push_back(strtol(Iter->c_str(), NULL, 16));
	}
	if (List.size()) std::sort(SettingList->begin(), SettingList->end());
}

/*
* Saves the state of the config to the config file
*/
bool SettingManager::SaveSettings() {

	char Filename[MAX_PATH];

	GetCurrentDirectoryA(MAX_PATH, Filename);
	strcat(Filename, TomlSettingsFile);

	// Location presets write into the live config; what they supplied must not end up in the user's file.
	auto out = Config.TomlConfig;
	if (TheLocationManager) {
		auto disk = Config.UserSnapshot;
		try { disk = toml::parse<toml::discard_comments, std::map>((std::string_view)Filename).as_table(); }
		catch (const std::exception& e) { Logger::Log("save: could not re-read the toml (%s), using it as it was loaded", e.what()); }
		TheLocationManager->PrepareToml(out, disk);
	}
	Config.StripDefaults(out);

	std::ofstream ConfigurationFile(Filename, std::ios::trunc | std::ios::binary);

	// log config file contents
	//std::stringstream buffer;
	//buffer << Config.TomlConfig << std::endl;
	//Logger::Log("%s", buffer.str().c_str());

	ConfigurationFile << out << std::endl;
	ConfigurationFile.close();

	// open, write or close failed (read-only file, antivirus, folder protection, full disk): keep the changes unsaved
	if (ConfigurationFile.fail()) {
		Logger::Log("save: ERROR, could not write %s", Filename);
		return false;
	}

	hasUnsavedChanges = false;
	return true;
}

int SettingManager::GetSettingI(const char* Section, const char* Key) {
	Configuration::ConfigNode Node;
	int Value = 0; //default in case the setting doesn't exist

	if (Config.GetValue(Section, Key, Node.Value)) Value = atoi(Node.Value); // convert back from string to final type (TODO: store as native type)
	return Value;
}

float SettingManager::GetSettingF(const char* Section, const char* Key) {
	Configuration::ConfigNode Node;
	float Value = 0.0f; //default in case the setting doesn't exist

	if (Config.GetValue(Section, Key, Node.Value)) Value = atof(Node.Value); // convert back from string to final type (TODO: store as native type)
	return Value;
}

char* SettingManager::GetSettingS(const char* Section, const char* Key, char* Value) {
	return GetSettingS(Section, Key, Value, 80);
}

char* SettingManager::GetSettingS(const char* Section, const char* Key, char* Value, size_t Size) {
	Configuration::ConfigNode Node;
	if (Size == 0) return Value;
	strcpy(Node.Value, "\""); //default in case the setting doesn't exist
	if (!Config.GetValue(Section, Key, Node.Value)) strcpy(Node.Value, "\"");
	strncpy(Value, Node.Value, Size - 1);
	Value[Size - 1] = 0;
	return Value;
}


float SettingManager::GetSettingTransition(const char* Section, const char* Key, bool isExterior, float isDayTime) {
	char mainSection[50];
	char nightSection[50];
	strcpy(mainSection, Section);

	if (isExterior) {
		strcat(mainSection, ".Main");
		strcpy(nightSection, Section);
		strcat(nightSection, ".Night");
		return std::lerp(GetSettingF(nightSection, Key), GetSettingF(mainSection, Key), isDayTime);
	}
	else {
		strcat(mainSection, ".Interiors");

		return GetSettingF(mainSection, Key);
	}
}


void SettingManager::SetSetting(const char* Section, const char* Key, int Value) {

	Configuration::ConfigNode Node;
	CreateNode(&Node, Section, Key, Value, false);
	SetSetting(&Node);
}

void SettingManager::SetSetting(const char* Section, const char* Key, bool Value) {

	Configuration::ConfigNode Node;
	CreateNode(&Node, Section, Key, Value, false);
	SetSetting(&Node);
}

void SettingManager::SetSetting(const char* Section, const char* Key, float Value) {

	Configuration::ConfigNode Node;
	CreateNode(&Node, Section, Key, Value, false);
	SetSetting(&Node);
}

/*
* Builds a node and sets the value
*/
void SettingManager::SetSettingS(const char* Section, const char* Key, char* Value) {

	Configuration::ConfigNode Node;

	Config.FillNode(&Node, Section, Key);
	if (strlen(Value) >= sizeof(Node.Value)) { Logger::Log("[ERROR] Setting %s.%s: the text is %u characters, the most is %u: not written", Section, Key, (unsigned)strlen(Value), (unsigned)sizeof(Node.Value) - 1); return; }
	strcpy(Node.Value, Value);
	SetSetting(&Node);
	ReloadPending = true; // like SetSettingF: effects see the new text value on the next settings refresh

}

/*
* Set a setting from a float value
*/
void SettingManager::SetSettingF(const char* Section, const char* Key, float Value) {

	Configuration::ConfigNode Node;
	Config.FillNode(&Node, Section, Key); // guess the type based on defaults/current setting

	// convert the value from the string to the given type and back to the string to ensure the right type format
	switch (Node.Type) {
	case SettingManager::Configuration::NodeType::Boolean:
		
		// Handle switching shaders if the setting is Shader.<ShaderName>.Status.Enabled
		if (!memcmp(Section, "Shaders", 7) && !memcmp(Section + strlen(Section) - 6, "Status", 6) && !memcmp(Key, "Enabled", 7)) {
			if (((_stricmp(Node.Value, "true") == 0 || atof(Node.Value) != 0.0) != (bool)Value) && ((bool)Value || !IsShaderForced(Node.MidSection))) TheShaderManager->SwitchShaderStatus(Node.MidSection);
		}
		strcpy(Node.Value, ToString<bool>(Value).c_str());

		break;
	case SettingManager::Configuration::NodeType::Integer:
		strcpy(Node.Value, ToString<int>(Value).c_str());
		break;
	case SettingManager::Configuration::NodeType::Float:
		strcpy(Node.Value, ToString<float>(Value).c_str());
		break;
	default:
		break;
	}

	SetSetting(&Node);
	ReloadPending = true; // refresh the settings structs once, at the start of the next UpdateConstants (FlushPendingReload)
}

void SettingManager::SetSettingFast(const char* Section, const char* Key, float Value) {
	if (strncmp(Section, "Shaders.", 8) || !strncmp(Section, "Shaders.Coloring", 16) || !strncmp(Section, "Shaders.Water", 13)) {
		SetSettingF(Section, Key, Value);
		return;
	}
	Configuration::ConfigNode Node;
	if (!Config.FillNode(&Node, Section, Key) || Node.Type != Configuration::NodeType::Float) {
		SetSettingF(Section, Key, Value);
		return;
	}
	strcpy(Node.Value, ToString<float>(Value).c_str());
	hasUnsavedChanges = true;
	Config.SetValue(&Node, true);
	SettingsChanged = true;	// the effects re-read their settings this frame (ShaderManager::UpdateConstants)
	FastCount++;
}

static const tomlValue* UserKey(SettingManager::Configuration* Config, const char* Section, const char* Key) {
	std::string path = std::string("_") + Section;
	return FindKeyIn(Config, &Config->TomlConfig, path.c_str(), Key);
}

// True when the user set this key: it was in the toml when loaded, or its value now differs from the default (menu, Locations).
// A default that a read copied into TomlConfig doesn't count.
bool SettingManager::HasUserKey(const char* Section, const char* Key) {
	if (Config.MenuWritten.count(std::string(Section) + "|" + Key)) return true;	// a runtime switch (menu, hotkey) is the user's choice; the p84 alias is only a load-time fallback
	std::string path = std::string("_") + Section;
	if (FindKeyIn(&Config, &Config.UserSnapshot, path.c_str(), Key)) return true;
	const tomlValue* now = FindKeyIn(&Config, &Config.TomlConfig, path.c_str(), Key);
	if (!now) return false;
	const tomlValue* def = FindKeyIn(&Config, &Config.DefaultConfig, path.c_str(), Key);
	if (!def) return true;
	try { return toml::format(*now) != toml::format(*def); } catch (...) { return true; }
}

bool SettingManager::GetAliasF(const char* Section, const char* Key, float& Out) {
	const tomlValue* v = UserKey(&Config, Section, Key);
	if (!v) return false;
	if (v->is_floating()) Out = (float)v->as_floating();
	else if (v->is_integer()) Out = (float)v->as_integer();
	else return false;
	return true;
}

bool SettingManager::GetAliasB(const char* Section, const char* Key, bool& Out) {
	const tomlValue* v = UserKey(&Config, Section, Key);
	if (!v || !v->is_boolean()) return false;
	Out = v->as_boolean();
	return true;
}

bool SettingManager::GetAliasS(const char* Section, const char* Key, std::string& Out) {
	const tomlValue* v = UserKey(&Config, Section, Key);
	if (!v || !v->is_string()) return false;
	Out = v->as_string();
	return true;
}

int SettingManager::GetSettingType(const char* Section, const char* Key) {
	std::string CacheKey = std::string(Section) + '' + Key;
	auto it = Config.TypeCache.find(CacheKey);
	if (it != Config.TypeCache.end()) return it->second;

	Configuration::ConfigNode Node;
	int Type = Config.FillNode(&Node, Section, Key) ? (int)Node.Type : -1;
	Config.TypeCache[CacheKey] = Type;
	return Type;
}

/*
* Sets many values at once. Only the in-memory config is touched here; the settings structs are rebuilt
* once by FlushPendingReload at the start of the next UpdateConstants, however many values changed.
*/
UInt32 SettingManager::SetSettingBatch(const std::vector<SettingChange>& Changes) {
	UInt32 Count = 0;
	for (const SettingChange& Change : Changes) {
		if (GetSettingType(Change.Section.c_str(), Change.Key.c_str()) < 0) continue;
		SetSettingF(Change.Section.c_str(), Change.Key.c_str(), Change.Value);
		Count++;
	}
	return Count;
}

/*
* Rebuilds the settings structs if SetSettingF changed anything since the last rebuild.
* A script that sets N values in one frame now costs one LoadSettings instead of N.
*/
void SettingManager::FlushPendingReload() {
	if (!ReloadPending) return;
	auto timer = TimeLogger();
	LoadSettings(); // also clears ReloadPending
	float ms = timer.LogTime("SettingManager::FlushPendingReload");
	ReloadCount++;
	ReloadMsTotal += ms;
	if (ms > ReloadMsMax) ReloadMsMax = ms;
}



/*
* A menu slider writes on every tick of a drag. SetSetting empties the whole value cache and the menu then rebuilds every
* setting, so each tick re-read all of them (the stutter while adjusting). A number under Shaders.* is only read by the
* effects' UpdateSettings: drop that one cache entry and let them re-read. Water and colouring are rebuilt by LoadSettings,
* and switches, text and quality levels keep the full path too.
*/
bool SettingManager::SetSettingLive(Configuration::ConfigNode* Node) {
	if (strncmp(Node->Section, "Shaders.", 8) || !strncmp(Node->Section, "Shaders.Coloring", 16) || !strncmp(Node->Section, "Shaders.Water", 13)) return false;
	if (Node->Type != Configuration::NodeType::Float && Node->Type != Configuration::NodeType::Integer) return false;
	if (!strcmp(Node->Key, "Quality") || !strcmp(Node->Key, "PerformancePreset")) return false;
	hasUnsavedChanges = true;
	Config.SetValue(Node, true);
	SettingsChanged = true;	// the effects re-read their settings next frame (ShaderManager::UpdateConstants)
	return true;
}

/*
* Applies the changes made to the node value into the actual setting saving system
*/
void SettingManager::SetSetting(Configuration::ConfigNode* Node) {
	hasUnsavedChanges = true;

	Config.SetValue(Node);
}

void SettingManager::SetPresetSetting(Configuration::ConfigNode* Node) {
	hasUnsavedChanges = true;

	Config.SetPresetValue(Node);
}

void SettingManager::RemovePresetSetting(const char* Section, const char* Key) {
	if (Config.RemovePresetValue(Section, Key)) hasUnsavedChanges = true;
}

/*
* True while the Performance preset supplies the value of this key.
*/
bool SettingManager::IsPresetOverridden(const char* Section, const char* Key) {
	tomlValue v;
	return Config.PresetLookup(Section, Key, v);
}

void SettingManager::Increment(const char* Section, const char* Key) {
	Configuration::ConfigNode Node;
	Config.FillNode(&Node, Section, Key);
	float value = 0;
	bool boolValue = false;
	switch (Node.Type) {
	case Configuration::NodeType::Integer:
		SetSetting(Section, Key, GetSettingI(Section, Key) + 1);
		break;
	case Configuration::NodeType::Float:
		// handle the float precision issue by clamping precision and treating the operation as int
		//Logger::Log("Incrementing float Value %f", GetSettingF(Section, Key));
		value = (int)(GetSettingF(Section, Key) * 10000) + 1000;
		SetSetting(Section, Key, value / 10000);
		break;
	case Configuration::NodeType::Boolean:
		boolValue = (bool)GetSettingI(Section, Key);
		if (!boolValue) SetSetting(Section, Key, !boolValue); // only switch to true if value is false
		break;
	default:
		Logger::Log("Node %s is of a type that can't be incremented", Key);
	}
}


void SettingManager::Decrement(const char* Section, const char* Key) {
	Configuration::ConfigNode Node;
	Config.FillNode(&Node, Section, Key);
	float value = 0;
	bool boolValue = false;
	switch (Node.Type) {
	case Configuration::NodeType::Integer:
		SetSetting(Section, Key, GetSettingI(Section, Key) - 1);
		break;
	case Configuration::NodeType::Float:
		// handle the float precision issue by clamping precision and treating the operation as int
		//Logger::Log("Decrementing float Value %f", GetSettingF(Section, Key));
		value = (int)(GetSettingF(Section, Key) * 10000) - 1000;
		SetSetting(Section, Key, value / 10000);
		break;
	case Configuration::NodeType::Boolean:
		boolValue = (bool)GetSettingI(Section, Key);
		if (boolValue) SetSetting(Section, Key, !boolValue); // only switch to false if value is true
		break;
	default:
		Logger::Log("Node %s is of a type that can't be decremented");
	}
}


void SettingManager::SetSettingWeather(const char* Section, const char* Key, float Value) {

	Configuration::ConfigNode Node;
	SettingsWeatherStruct* SettingsWeather = NULL;
	const char* WeatherName = NULL;
	TESWeather* Weather = NULL;
	StringList Values;
	char AttributeValue[80] = { NULL };
	char ColorSection[40];
	char ColorNode[8];

	SplitString(Section, ".", &Values);
	if (Values.size() < 3 || !DataHandler) return;	// expects Weathers.<editor id>.<page>
	WeatherName = Values[1].c_str();
	Weather = (TESWeather*)DataHandler->GetFormByName(WeatherName, TESForm::FormType::kFormType_Weather);
	if (!Weather) return;
	SettingsWeather = GetSettingsWeather(WeatherName);
	if (!SettingsWeather) {
		Config.CreateWeatherSection(WeatherName, Weather);
		SettingsWeather = GetSettingsWeather(WeatherName);
	}
	if (Values[2] == "Main") {
		Config.FillNode(&Node, Section, Key);
		switch (Node.Type) {
		case Configuration::NodeType::Boolean:
			strcpy(Node.Value, ToString<bool>(Value).c_str());
			break;
		case Configuration::NodeType::Integer:
			strcpy(Node.Value, ToString<int>(Value).c_str());
			break;
		case Configuration::NodeType::Float:
			strcpy(Node.Value, ToString<float>(Value).c_str());
			break;
		}
	}
	else if (Values[2] == "HDR") {
		AttributeValue[0] = NULL;
		for (UInt32 i = 0; i < 14; i++) {
			if (!strcmp(WeatherHDRTypes[i], Key))
				strcat(AttributeValue, ToString(Value).c_str());
			else
				strcat(AttributeValue, ToString(SettingsWeather->HDR[i]).c_str());
			if (i < 13) strcat(AttributeValue, " ");
		}
		CreateNodeS(&Node, Section, "HDR", AttributeValue, 0);
	}
	else {
		AttributeValue[0] = NULL;
		for (UInt32 x = 0; x < TESWeather::kNumColorTypes; x++) {
			if (Values[2] == WeatherColorTypes[x]) {
				for (UInt32 y = 0; y < TESWeather::kNumTimeOfDay; y++) {
					if (strstr(Key, WeatherTimesOfDay[y])) {
						if (!memcmp(Key + strlen(Key) - 1, "R", 1)) {
							strcat(AttributeValue, ToString(Value).c_str());
							strcat(AttributeValue, ",");
							strcat(AttributeValue, ToString(SettingsWeather->Colors[x].colors[y].g).c_str());
							strcat(AttributeValue, ",");
							strcat(AttributeValue, ToString(SettingsWeather->Colors[x].colors[y].b).c_str());
						}
						else if (!memcmp(Key + strlen(Key) - 1, "G", 1)) {
							strcat(AttributeValue, ToString(SettingsWeather->Colors[x].colors[y].r).c_str());
							strcat(AttributeValue, ",");
							strcat(AttributeValue, ToString(Value).c_str());
							strcat(AttributeValue, ",");
							strcat(AttributeValue, ToString(SettingsWeather->Colors[x].colors[y].b).c_str());
						}
						else if (!memcmp(Key + strlen(Key) - 1, "B", 1)) {
							strcat(AttributeValue, ToString(SettingsWeather->Colors[x].colors[y].r).c_str());
							strcat(AttributeValue, ",");
							strcat(AttributeValue, ToString(SettingsWeather->Colors[x].colors[y].g).c_str());
							strcat(AttributeValue, ",");
							strcat(AttributeValue, ToString(Value).c_str());
						}
					}
					else {
						strcat(AttributeValue, ToString(SettingsWeather->Colors[x].colors[y].r).c_str());
						strcat(AttributeValue, ",");
						strcat(AttributeValue, ToString(SettingsWeather->Colors[x].colors[y].g).c_str());
						strcat(AttributeValue, ",");
						strcat(AttributeValue, ToString(SettingsWeather->Colors[x].colors[y].b).c_str());
					}
					if (y < TESWeather::kNumTimeOfDay - 1) strcat(AttributeValue, " ");
				}
				strcpy(ColorSection, Values[0].c_str());
				strcat(ColorSection, ".");
				strcat(ColorSection, Values[1].c_str());
				strcat(ColorSection, ".");
				strcat(ColorSection, "Colors");
				sprintf(ColorNode, "Color%i", x);
				CreateNodeS(&Node, ColorSection, ColorNode, AttributeValue, 0);
				break;
			}
		}
	}
	SetSetting(&Node);
	SetSettingsWeather(Weather);

}

/*
* Gets the subsections for a given section, used by the menu to list the children of a section.
*/
void SettingManager::FillMenuSections(StringList* Sections, const char* ParentSection) {

	if (ParentSection == NULL || memcmp(ParentSection, "Weathers", 8)) {
		Config.FillSections(Sections, ParentSection);

		// the preset tables are not shown in the menu: overridden rows are shown disabled instead
		if (ParentSection == NULL)
			Sections->erase(std::remove(Sections->begin(), Sections->end(), std::string("Preset")), Sections->end());

		FilterMenuSections(Sections, ParentSection);
	}
	else {
		if (strlen(ParentSection) == 8) {
			Sections->clear();
			if (DataHandler) DataHandler->FillNames(Sections, TESForm::FormType::kFormType_Weather);
			std::sort(Sections->begin(), Sections->end());
		}
		else {
			Sections->clear();
			Sections->push_back("Main");
			for (UInt32 i = 0; i < TESWeather::kNumColorTypes; i++) {
				Sections->push_back(WeatherColorTypes[i]);
			}
			Sections->push_back("HDR");
		}
	}

}

/*
* Gathers the settings values for a given section of the menu, in order to display them in the menu.
*/
void SettingManager::FillMenuSettings(Configuration::SettingList* Settings, const char* Section) {

	SettingsWeatherStruct* SettingsWeather = NULL;
	Configuration::ConfigNode Node;
	StringList Values;

	Settings->clear();
	if (memcmp(Section, "Weathers", 8)) {
		// not weather, simply gather key/value pairs for each settings of the section
		Config.FillSettings(Settings, Section);
	}
	else {
		// handle generated values from game data for weather sections
		SplitString(Section, ".", &Values);
		if (Values.size() < 3) return;	// expects Weathers.<editor id>.<page>
		SettingsWeather = GetSettingsWeather(Values[1].c_str());
		if (SettingsWeather) {
			if (Values[2] == "Main") {
				Config.FillSettings(Settings, Section);
			}
			else if (Values[2] == "HDR") {
				for (UInt32 i = 0; i < 14; i++) {
					CreateNode(&Node, Section, WeatherHDRTypes[i], SettingsWeather->HDR[i], 0);
					Settings->push_back(Node);
				}
			}
			else {
				for (UInt32 i = 0; i < TESWeather::kNumColorTypes; i++) {
					if (Values[2] == WeatherColorTypes[i]) {
						CreateNode(&Node, Section, "DayR", SettingsWeather->Colors[i].colors[TESWeather::eTime_Day].r, 0);
						Settings->push_back(Node);
						CreateNode(&Node, Section, "DayG", SettingsWeather->Colors[i].colors[TESWeather::eTime_Day].g, 0);
						Settings->push_back(Node);
						CreateNode(&Node, Section, "DayB", SettingsWeather->Colors[i].colors[TESWeather::eTime_Day].b, 0);
						Settings->push_back(Node);
						CreateNode(&Node, Section, "NightR", SettingsWeather->Colors[i].colors[TESWeather::eTime_Night].r, 0);
						Settings->push_back(Node);
						CreateNode(&Node, Section, "NightG", SettingsWeather->Colors[i].colors[TESWeather::eTime_Night].g, 0);
						Settings->push_back(Node);
						CreateNode(&Node, Section, "NightB", SettingsWeather->Colors[i].colors[TESWeather::eTime_Night].b, 0);
						Settings->push_back(Node);
						CreateNode(&Node, Section, "SunriseR", SettingsWeather->Colors[i].colors[TESWeather::eTime_Sunrise].r, 0);
						Settings->push_back(Node);
						CreateNode(&Node, Section, "SunriseG", SettingsWeather->Colors[i].colors[TESWeather::eTime_Sunrise].g, 0);
						Settings->push_back(Node);
						CreateNode(&Node, Section, "SunriseB", SettingsWeather->Colors[i].colors[TESWeather::eTime_Sunrise].b, 0);
						Settings->push_back(Node);
						CreateNode(&Node, Section, "SunsetR", SettingsWeather->Colors[i].colors[TESWeather::eTime_Sunset].r, 0);
						Settings->push_back(Node);
						CreateNode(&Node, Section, "SunsetG", SettingsWeather->Colors[i].colors[TESWeather::eTime_Sunset].g, 0);
						Settings->push_back(Node);
						CreateNode(&Node, Section, "SunsetB", SettingsWeather->Colors[i].colors[TESWeather::eTime_Sunset].b, 0);
						Settings->push_back(Node);
					}
				}
			}
		}
		else {
			TESWeather* Weather = DataHandler ? (TESWeather*)DataHandler->GetFormByName(Values[1].c_str(), TESForm::FormType::kFormType_Weather) : NULL;
			if (!Weather) return;
			if (Values[2] == "Main") {
				CreateNode(&Node, Section, "CloudSpeedLower", Weather->GetCloudSpeedLower(), 0);
				Settings->push_back(Node);
				CreateNode(&Node, Section, "CloudSpeedUpper", Weather->GetCloudSpeedUpper(), 0);
				Settings->push_back(Node);
				CreateNode(&Node, Section, "FogFarDay", Weather->GetFogDayFar(), 0);
				Settings->push_back(Node);
				CreateNode(&Node, Section, "FogFarNight", Weather->GetFogNightFar(), 0);
				Settings->push_back(Node);
				CreateNode(&Node, Section, "FogNearDay", Weather->GetFogDayNear(), 0);
				Settings->push_back(Node);
				CreateNode(&Node, Section, "FogNearNight", Weather->GetFogNightNear(), 0);
				Settings->push_back(Node);
				CreateNode(&Node, Section, "SunDamage", Weather->GetSunDamage(), 0);
				Settings->push_back(Node);
				CreateNode(&Node, Section, "SunGlare", Weather->GetSunGlare(), 0);
				Settings->push_back(Node);
				CreateNode(&Node, Section, "TransDelta", Weather->GetTransDelta(), 0);
				Settings->push_back(Node);
				CreateNode(&Node, Section, "WindSpeed", Weather->GetWindSpeed(), 0);
				Settings->push_back(Node);
			}
			else if (Values[2] == "HDR") {
				for (UInt32 i = 0; i < 14; i++) {
					CreateNode(&Node, Section, WeatherHDRTypes[i], Weather->GetHDR(i), 0);
					Settings->push_back(Node);
				}
			}
			else {
				for (UInt32 i = 0; i < TESWeather::kNumColorTypes; i++) {
					if (Values[2] == WeatherColorTypes[i]) {
						CreateNode(&Node, Section, "DayR", Weather->colors[i].colors[TESWeather::eTime_Day].r, 0);
						Settings->push_back(Node);
						CreateNode(&Node, Section, "DayG", Weather->colors[i].colors[TESWeather::eTime_Day].g, 0);
						Settings->push_back(Node);
						CreateNode(&Node, Section, "DayB", Weather->colors[i].colors[TESWeather::eTime_Day].b, 0);
						Settings->push_back(Node);
						CreateNode(&Node, Section, "NightR", Weather->colors[i].colors[TESWeather::eTime_Night].r, 0);
						Settings->push_back(Node);
						CreateNode(&Node, Section, "NightG", Weather->colors[i].colors[TESWeather::eTime_Night].g, 0);
						Settings->push_back(Node);
						CreateNode(&Node, Section, "NightB", Weather->colors[i].colors[TESWeather::eTime_Night].b, 0);
						Settings->push_back(Node);
						CreateNode(&Node, Section, "SunriseR", Weather->colors[i].colors[TESWeather::eTime_Sunrise].r, 0);
						Settings->push_back(Node);
						CreateNode(&Node, Section, "SunriseG", Weather->colors[i].colors[TESWeather::eTime_Sunrise].g, 0);
						Settings->push_back(Node);
						CreateNode(&Node, Section, "SunriseB", Weather->colors[i].colors[TESWeather::eTime_Sunrise].b, 0);
						Settings->push_back(Node);
						CreateNode(&Node, Section, "SunsetR", Weather->colors[i].colors[TESWeather::eTime_Sunset].r, 0);
						Settings->push_back(Node);
						CreateNode(&Node, Section, "SunsetG", Weather->colors[i].colors[TESWeather::eTime_Sunset].g, 0);
						Settings->push_back(Node);
						CreateNode(&Node, Section, "SunsetB", Weather->colors[i].colors[TESWeather::eTime_Sunset].b, 0);
						Settings->push_back(Node);
					}
				}
			}
		}
	}

}


/*
* Creates a Config Node to hold the info for a given setting, based on section, key, type and value.
*/
void SettingManager::CreateNode(Configuration::ConfigNode* Node, const char* Section, const char* Key, float Value, bool Reboot) {
	strcpy(Node->Section, Section);
	strcpy(Node->Key, Key);
	strcpy(Node->Value, ToString<float>(Value).c_str()); // convert to string to store value (TODO: store values in native format)
	Node->Reboot = Reboot;
	Node->Type = Configuration::NodeType::Float;
}


/*
* Creates a Config Node to hold the info for a given setting, based on section, key, type and value.
*/
void SettingManager::CreateNode(Configuration::ConfigNode* Node, const char* Section, const char* Key, int Value, bool Reboot) {
	strcpy(Node->Section, Section);
	strcpy(Node->Key, Key);
	strcpy(Node->Value, ToString<int>(Value).c_str()); // convert to string to store value (TODO: store values in native format)
	Node->Reboot = Reboot;
	Node->Type = Configuration::NodeType::Integer;
}

/*
* Creates a Config Node to hold the info for a given setting, based on section, key, type and value.
*/
void SettingManager::CreateNode(Configuration::ConfigNode* Node, const char* Section, const char* Key, bool Value, bool Reboot) {
	strcpy(Node->Section, Section);
	strcpy(Node->Key, Key);
	strcpy(Node->Value, ToString<bool>(Value).c_str()); // convert to string to store value (TODO: store values in native format)
	Node->Reboot = Reboot;
	Node->Type = Configuration::NodeType::Boolean;
}

/*
* Creates a Config Node to hold the info for a given setting, based on section, key, type and value.
*/
void SettingManager::CreateNodeS(Configuration::ConfigNode* Node, const char* Section, const char* Key, const char* Value, bool Reboot) {
	strcpy(Node->Section, Section);
	strcpy(Node->Key, Key);
	strncpy(Node->Value, Value, sizeof(Node->Value) - 1);
	Node->Value[sizeof(Node->Value) - 1] = 0;
	Node->Reboot = Reboot;
	Node->Type = Configuration::NodeType::String;
}


bool SettingManager::GetMenuShaderEnabled(const char* Name) {
	char settingString[256];
	strcpy(settingString, "Shaders.");
	strcat(settingString, Name);

	// handle enabling shaders that don't appear in settings (always on)
	char path[256] = "_";
	strcat(path, settingString);
	StringList keys;
	SplitString(path, ".", &keys);
	auto section = Config.FindSection(&Config.TomlConfig, &keys);

	SplitString(path, ".", &keys);
	auto defaultSection = Config.FindSection(&Config.DefaultConfig, &keys);

	if (!section && !defaultSection) {
		Logger::Log("No Shader setting for %s, defaults to true", settingString);
		return true;
	}

	strcat(settingString, ".Status");
	bool enabled = (bool*)GetSettingI(settingString, "Enabled");
	if (!_stricmp(Name, "Lut") && !HasUserKey(settingString, "Enabled") && !Original()) {	// p84 preset: [Shaders.LUT.Status] Enabled
		bool alias;
		if (GetAliasB("Shaders.LUT.Status", "Enabled", alias)) enabled = alias;
	}
	if (!enabled && IsShaderForced(Name)) {
		SetMenuShaderEnabled(Name, true);
		enabled = true;
	}
	return enabled;
}


void SettingManager::SetMenuShaderEnabled(const char* Name, bool enabled) {
	char settingString[256];
	strcpy(settingString, "Shaders.");
	strcat(settingString, Name);
	strcat(settingString, ".Status");
	Config.MenuWritten.insert(std::string(settingString) + "|Enabled");
	SetSetting(settingString, "Enabled", enabled);
}

bool SettingManager::GetMenuMiscEnabled(const char* Name) {
	char settingString[256];
	strcpy(settingString, "Main.Main.Misc");
	return (bool*)GetSettingI(settingString, Name);
}


void SettingManager::SetMenuMiscEnabled(const char* Name, bool enabled) {
	char settingString[256];
	strcpy(settingString, "Main.Main.Misc");
	SetSetting(settingString, Name, enabled);
}


SettingsWaterStruct* SettingManager::GetSettingsWater(const char* PlayerLocation) {

	SettingsWaterMap::iterator v = SettingsWater.find(std::string(PlayerLocation));
	if (v == SettingsWater.end())
		return NULL;
	else
		return &v->second;

}

SettingsColoringStruct* SettingManager::GetSettingsColoring(const char* PlayerLocation) {

	if (!PlayerLocation) return NULL;	// forms without an editor ID give a null name

	SettingsColoringMap::iterator v = SettingsColoring.find(std::string(PlayerLocation));
	if (v == SettingsColoring.end())
		return NULL;
	else
		return &v->second;

}

SettingsWeatherStruct* SettingManager::GetSettingsWeather(const char* WeatherName) {

	if (!WeatherName) return NULL;	// weathers without an editor ID give a null name

	SettingsWeatherMap::iterator v = SettingsWeather.find(std::string(WeatherName));
	if (v == SettingsWeather.end())
		return NULL;
	else
		return &v->second;

}

void SettingManager::SetSettingsWeather(TESWeather* Weather) {

	if (!Weather) return;
	TESWeatherEx* WeatherEx = (TESWeatherEx*)Weather;
	SettingsWeatherStruct* SettingsWeather = GetSettingsWeather(WeatherEx->GetEditorName());

	if (SettingsWeather) {
		SetTextureAndHDR(WeatherEx, SettingsWeather->UpperLayer, SettingsWeather->LowerLayer, SettingsWeather->HDR);
		WeatherEx->SetWindSpeed(SettingsWeather->WindSpeed);
		WeatherEx->SetCloudSpeedLower(SettingsWeather->CloudSpeedLower);
		WeatherEx->SetCloudSpeedUpper(SettingsWeather->CloudSpeedUpper);
		WeatherEx->SetTransDelta(SettingsWeather->TransDelta);
		WeatherEx->SetSunGlare(SettingsWeather->SunGlare);
		WeatherEx->SetSunDamage(SettingsWeather->SunDamage);
		WeatherEx->SetFogDayNear(SettingsWeather->FogNearDay);
		WeatherEx->SetFogDayFar(SettingsWeather->FogFarDay);
		WeatherEx->SetFogNightNear(SettingsWeather->FogNearNight);
		WeatherEx->SetFogNightFar(SettingsWeather->FogFarNight);
		memcpy(WeatherEx->colors, SettingsWeather->Colors, TESWeather::kNumColorTypes * TESWeather::kNumTimeOfDay * 4);
		memcpy(WeatherEx->colorsb, SettingsWeather->Colors, TESWeather::kNumColorTypes * TESWeather::kNumTimeOfDay * 4);
	}
	for (int c = 0; c < TESWeatherEx::eColor_Lighting; c++) {
		WeatherEx->colors[c].colors[TESWeatherEx::eTime_Night].r = WeatherEx->colorsb[c].colors[TESWeatherEx::eTime_Night].r * SettingsMain.WeatherMode.CoeffNight.x;
		WeatherEx->colors[c].colors[TESWeatherEx::eTime_Night].g = WeatherEx->colorsb[c].colors[TESWeatherEx::eTime_Night].g * SettingsMain.WeatherMode.CoeffNight.y;
		WeatherEx->colors[c].colors[TESWeatherEx::eTime_Night].b = WeatherEx->colorsb[c].colors[TESWeatherEx::eTime_Night].b * SettingsMain.WeatherMode.CoeffNight.z;
	}
	for (int t = 0; t < TESWeatherEx::eTime_Night; t++) {
		WeatherEx->colors[TESWeatherEx::eColor_Fog].colors[t].r = WeatherEx->colorsb[TESWeatherEx::eColor_Fog].colors[t].r * SettingsMain.WeatherMode.CoeffFog.x;
		WeatherEx->colors[TESWeatherEx::eColor_Fog].colors[t].g = WeatherEx->colorsb[TESWeatherEx::eColor_Fog].colors[t].g * SettingsMain.WeatherMode.CoeffFog.y;
		WeatherEx->colors[TESWeatherEx::eColor_Fog].colors[t].b = WeatherEx->colorsb[TESWeatherEx::eColor_Fog].colors[t].b * SettingsMain.WeatherMode.CoeffFog.z;
		WeatherEx->colors[TESWeatherEx::eColor_Sunlight].colors[t].r = WeatherEx->colorsb[TESWeatherEx::eColor_Sunlight].colors[t].r * SettingsMain.WeatherMode.CoeffSun.x;
		WeatherEx->colors[TESWeatherEx::eColor_Sunlight].colors[t].g = WeatherEx->colorsb[TESWeatherEx::eColor_Sunlight].colors[t].g * SettingsMain.WeatherMode.CoeffSun.y;
		WeatherEx->colors[TESWeatherEx::eColor_Sunlight].colors[t].b = WeatherEx->colorsb[TESWeatherEx::eColor_Sunlight].colors[t].b * SettingsMain.WeatherMode.CoeffSun.z;
		WeatherEx->colors[TESWeatherEx::eColor_Sun].colors[t].r = WeatherEx->colorsb[TESWeatherEx::eColor_Sun].colors[t].r * SettingsMain.WeatherMode.CoeffSun.x;
		WeatherEx->colors[TESWeatherEx::eColor_Sun].colors[t].g = WeatherEx->colorsb[TESWeatherEx::eColor_Sun].colors[t].g * SettingsMain.WeatherMode.CoeffSun.y;
		WeatherEx->colors[TESWeatherEx::eColor_Sun].colors[t].b = WeatherEx->colorsb[TESWeatherEx::eColor_Sun].colors[t].b * SettingsMain.WeatherMode.CoeffSun.z;
	}

}

template<typename T>
std::string SettingManager::ToString(const T Value) {

	std::ostringstream os;

	os << (float)Value;
	return os.str();

}

template<typename T>
T SettingManager::FromString(const char* Value) {

	float Result = 0.0f;
	std::istringstream is(Value);

	is >> Result;
	return Result;

}

void SettingManager::SplitString(const char* String, const char* Delimiter, StringList* Values) {

	char StringB[256];
	char* Finder = NULL;
	strcpy(StringB, String);

	Finder = strtok(StringB, Delimiter);
	Values->clear();
	while (Finder != NULL) {
		Values->push_back(Finder);
		Finder = strtok(NULL, Delimiter);
	}
}

template<typename T>
void SettingManager::FillFromString(const char* String, const char* Delimiter, T* Values) {

	char StringB[256];
	char* Finder = NULL;
	UInt32 c = 0;

	strcpy(StringB, String);
	Finder = strtok(StringB, Delimiter);
	while (Finder != NULL) {
		Values[c] = FromString<T>(Finder);
		Finder = strtok(NULL, Delimiter);
		c++;
	}

}

bool SettingManager::IsShaderForced(const char* Name) {
	return false;
}

void SettingManager::FilterMenuSections(StringList* Sections, const char* ParentSection) {
	if (!ParentSection)
		return;

	if (!memcmp(ParentSection, "Shaders.ShadowsExteriors", 24)) {
		// Filter sections based on quality level.
		int quality = GetSettingI("Shaders.ShadowsExteriors.Main", "Quality");

		// If Quality is not set to Custom (4), filter out advanced sections
		if (quality >= 0 && quality < 4) {
			// Create a new filtered list
			StringList filteredSections;

			// Only keep sections that aren't in our hide list
			for (const auto& section : *Sections) {
				if (strcmp(section.c_str(), "FormsNear") != 0 &&
					strcmp(section.c_str(), "FormsMiddle") != 0 &&
					strcmp(section.c_str(), "FormsFar") != 0 &&
					strcmp(section.c_str(), "FormsLod") != 0 &&
					strcmp(section.c_str(), "ShadowMaps") != 0) {
					filteredSections.push_back(section);
				}
			}

			// Replace the original sections with our filtered list
			*Sections = filteredSections;
		}
	}
}
