#include "MenuData.h"
#include "MenuBackend.h"
#include "MenuInput.h"
#include "../Occlusion/Occlusion.h"
#include "../Locations/LocationApply.h"
#include "../GameMenuManager.h"
#include "../DxvkKind.h"
#include "../DxvkExt.h"
#include "../SkyColors.h"
#include "../../effects/HorizonClouds.h"
#include <algorithm>

// The game headers define min/max macros.
#undef min
#undef max

// The menu's data from the running game: the only menu file that talks to the engine singletons.

using ConfigNode = SettingManager::Configuration::ConfigNode;

namespace {
	std::string Low(std::string s) {
		std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)tolower(c); });
		return s;
	}

	MenuNode ToMenu(const ConfigNode& n) {
		MenuNode m;
		strncpy(m.Section, n.Section, sizeof(m.Section) - 1);
		strncpy(m.Key, n.Key, sizeof(m.Key) - 1);
		strncpy(m.Value, n.Value, sizeof(m.Value) - 1);
		m.Description = n.Description;
		m.Type = n.Type;
		return m;
	}

	// The engine node for a menu node (looked up again so every internal field is right).
	ConfigNode ToConfig(const MenuNode& m) {
		ConfigNode n = ConfigNode();
		if (!TheSettingManager->Config.FillNode(&n, m.Section, m.Key)) {
			strncpy(n.Section, m.Section, sizeof(n.Section) - 1);
			strncpy(n.Key, m.Key, sizeof(n.Key) - 1);
			n.Type = m.Type;
		}
		strncpy(n.Value, m.Value, sizeof(n.Value) - 1);
		n.Value[sizeof(n.Value) - 1] = 0;
		return n;
	}

	class GameData : public IMenuData {
	public:
		void MenuSections(std::vector<std::string>& out, const char* parent) override {
			out.clear();
			StringList l;
			TheSettingManager->FillMenuSections(&l, parent);
			out.assign(l.begin(), l.end());
		}

		void MenuSettings(std::vector<MenuNode>& out, const std::string& section) override {
			out.clear();
			SettingManager::Configuration::SettingList list;
			TheSettingManager->FillMenuSettings(&list, section.c_str());
			for (const ConfigNode& n : list) out.push_back(ToMenu(n));
		}

		bool FillNode(MenuNode& out, const std::string& section, const std::string& key) override {
			ConfigNode n;
			if (!TheSettingManager->Config.FillNode(&n, section.c_str(), key.c_str())) return false;
			out = ToMenu(n);
			return true;
		}

		void SearchIndex(std::vector<std::pair<std::string, std::string>>& out) override {
			out.clear();
			try {
				for (const auto& [k1, v1] : TheSettingManager->Config.DefaultConfig.as_table()) {
					if (!v1.is_table() || k1 == "_Preset") continue;
					const std::string cat = (k1.size() && k1[0] == '_') ? k1.substr(1) : k1;
					for (const auto& [k2, v2] : v1.as_table()) {
						if (!v2.is_table()) continue;
						std::string blob = Low(k2) + "|";
						for (const auto& [k3, v3] : v2.as_table()) {
							blob += Low(k3) + "|";
							if (v3.is_table())
								for (const auto& [k4, v4] : v3.as_table()) blob += Low(k4) + "|";
						}
						out.push_back({ cat + "." + k2, blob });
					}
				}
			}
			catch (const std::exception& e) {
				Logger::Log("Menu: could not build the search index: %s", e.what());
			}
		}

		bool DefaultValue(const MenuNode& node, bool preset, std::string& out) override {
			char path[256] = "_";
			if (preset) strcat(path, "Preset.Performance.");
			strncat(path, node.Section, sizeof(path) - strlen(path) - 1);
			StringList keys;
			SettingManager::SplitString(path, ".", &keys);
			tomlValue* section = TheSettingManager->Config.FindSection(&TheSettingManager->Config.DefaultConfig, &keys);
			if (!section) return false;
			try {
				const tomlValue& v = section->at(node.Key);
				char buf[64];
				if (v.is_boolean()) { out = v.as_boolean() ? "1" : "0"; return true; }
				if (v.is_integer()) { snprintf(buf, sizeof(buf), "%d", (int)v.as_integer()); out = buf; return true; }
				if (v.is_floating()) { snprintf(buf, sizeof(buf), "%.6g", (double)v.as_floating()); out = buf; return true; }
				if (v.is_string()) { out = std::string(v.as_string()); return true; }
			}
			catch (const std::exception&) {}
			return false;
		}

		bool IsPresetOverridden(const char* section, const char* key) override { return TheSettingManager->IsPresetOverridden(section, key); }

		void SetSetting(const MenuNode& node) override { TheSettingManager->Config.MenuWritten.insert(std::string(node.Section) + "|" + node.Key); ConfigNode n = ToConfig(node); TheSettingManager->SetSetting(&n); TheLocationManager->NoteMenuEdit(node.Section, node.Key); }
		bool SetLiveSetting(const MenuNode& node) override {
			ConfigNode n = ToConfig(node);
			if (!TheSettingManager->SetSettingLive(&n)) return false;
			TheSettingManager->Config.MenuWritten.insert(std::string(node.Section) + "|" + node.Key);
			TheLocationManager->NoteMenuEdit(node.Section, node.Key);
			return true;
		}
		void SetPresetSetting(const MenuNode& node) override { ConfigNode n = ToConfig(node); TheSettingManager->SetPresetSetting(&n); }
		void RemovePresetSetting(const char* section, const char* key) override { TheSettingManager->RemovePresetSetting(section, key); }
		void SetBool(const char* section, const char* key, bool value) override { TheSettingManager->Config.MenuWritten.insert(std::string(section) + "|" + key); TheSettingManager->SetSetting(section, key, value); TheLocationManager->NoteMenuEdit(section, key); }

		void ApplyChanges() override {
			TheSettingManager->LoadSettings();
			MenuBackend::RequestStyleRefresh(); // menu colors may have changed
		}

		bool HasUnsaved() override { return TheSettingManager->hasUnsavedChanges; }

		bool Save() override {
			std::string message;
			const bool saved = TheLocationManager->SaveMenuEdits(message);
			InterfaceManager->ShowMessage(message.c_str());
			return saved;
		}

		std::string SaveDestination() override { return TheLocationManager->SaveDestination(); }

		void Revert(const std::set<std::string>& toggledShaders) override {
			TheSettingManager->Config.Init();
			for (const std::string& name : toggledShaders) TheShaderManager->SwitchShaderStatus(name.c_str()); // puts the live effect back
			TheSettingManager->LoadSettings();
			TheLocationManager->ForgetMenuEdits();
			TheLocationManager->Reload();	// the file was read again: put the location's presets back on
			TheSettingManager->hasUnsavedChanges = false;
			MenuBackend::RequestStyleRefresh();
		}

		bool ShaderEnabled(const std::string& name) override { return TheSettingManager->GetMenuShaderEnabled(name.c_str()); }
		void ToggleShader(const std::string& name) override { TheShaderManager->SwitchShaderStatus(name.c_str()); TheLocationManager->NoteMenuEdit(("Shaders." + name + ".Status").c_str(), "Enabled"); }

		void Timings(std::vector<MenuTiming>& rows, float& shadowMaps) override {
			rows.clear();
			StringList names;
			TheSettingManager->FillMenuSections(&names, "Shaders");
			for (const std::string& n : names) {
				EffectRecord* e = TheShaderManager->GetEffectByName(n.c_str());
				if (!e || !e->Enabled) continue;
				float update = std::max(e->constantUpdateTime, 0.0f);
				float render = std::max(e->renderTime, 0.0f);
				// the sun, point and shadow map passes are drawn for the shadow effects
				if ((e == TheShaderManager->Effects.ShadowsExteriors && TheShaderManager->GameState.isExterior) ||
					(e == TheShaderManager->Effects.ShadowsInteriors && !TheShaderManager->GameState.isExterior)) {
					render += TheShaderManager->Effects.PointShadows->renderTime + TheShaderManager->Effects.PointShadows2->renderTime +
						TheShaderManager->Effects.SunShadows->renderTime + TheShadowManager->shadowMapsRenderTime;
				}
				if (!TheSettingManager->SettingsMain.Main.RenderEffects) render = 0;
				rows.push_back({ n, update, render, update + render });
			}
			shadowMaps = TheShadowManager->shadowMapsRenderTime;
		}

		std::string OcclusionStatus() override { return Occlusion::StatusText(); }
		std::string DxvkStatus() override { return DxvkStatusText(); }
		bool DxvkCompute() override { return DxvkExt::Get() != NULL; }
		std::string DxvkPath(const char* key) override { return DxvkExt::PathText(key); }

		void ForceWeather(const std::string& name) override {
			TESWeather* weather = (TESWeather*)DataHandler->GetFormByName(name.c_str(), TESForm::FormType::kFormType_Weather);
			if (weather && Tes && Tes->sky) Tes->sky->ForceWeather(weather);
		}
		bool ForceRain(bool on, std::string& message) override { return CommandManager::ForceRain(on, message); }
		bool ForceSnow(bool on, std::string& message) override { return CommandManager::ForceSnow(on, message); }
		std::string CurrentWeather() override {
			const char* id = (Tes && Tes->sky && Tes->sky->firstWeather) ? ((TESForm*)Tes->sky->firstWeather)->GetEditorName() : nullptr;
			return id ? id : "";
		}
		bool SaveWeatherPreset(const std::string& weather, const std::string& slot, bool worldspace, std::string& message) override { return TheLocationManager->SaveWeatherPreset(weather, slot, worldspace, message); }
		std::string WeatherPresetPath(const std::string& weather, const std::string& slot, bool worldspace) override { return TheLocationManager->WeatherPresetPath(weather, slot, worldspace); }
		std::string WeatherFileName(const std::string& weather, const std::string& slot, bool worldspace) override { return TheLocationManager->WeatherFileName(weather, slot, worldspace); }
		bool SaveLocationSlotPreset(const std::string& slot, std::string& message) override { return TheLocationManager->SaveLocationSlotPreset(slot, message); }
		void SetSlotPreview(const std::string& slot) override { TheLocationManager->SetSlotPreview(slot); }
		bool TimeSlotsEnabled() override { return TheSettingManager->SettingsMain.WeatherPresets.TimeSlots; }
		std::vector<std::string> LutFiles() override {
			std::vector<std::string> out;
			WIN32_FIND_DATAA fd;
			HANDLE h = FindFirstFileA((std::string(LutEffect::Folder()) + "*.dds").c_str(), &fd);
			if (h == INVALID_HANDLE_VALUE) return out;
			do { if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) out.push_back(fd.cFileName); } while (FindNextFileA(h, &fd));
			FindClose(h);
			std::sort(out.begin(), out.end());
			return out;
		}
		std::string LutFile() override { char v[80]; TheSettingManager->GetSettingS("Shaders.Lut.Main", "File", v); return v[0] == '"' ? std::string() : std::string(v); }
		void SetLutFile(const std::string& file) override { if (file.size() < 80) { TheSettingManager->Config.MenuWritten.insert("Shaders.Lut.Main|File"); std::string c = file; TheSettingManager->SetSettingS("Shaders.Lut.Main", "File", &c[0]); TheLocationManager->NoteMenuEdit("Shaders.Lut.Main", "File"); } }
		bool SaveLutToWeatherPreset(std::string& message) override { return TheLocationManager->SaveLutToWeatherPreset(message); }
		bool BakeLut(const std::string& name, std::string& message) override {
			if (!TheShaderManager->Effects.Lut) { message = "The Lut effect is not loaded."; return false; }
			return TheShaderManager->Effects.Lut->Bake(name, message);
		}
		void ResetLutGrade() override { if (TheShaderManager->Effects.Lut) TheShaderManager->Effects.Lut->ResetGrade(); }
		bool WeatherPresetsEnabled() override { return TheSettingManager->SettingsMain.WeatherPresets.Enabled; }
		bool DumpWeathers(std::string& message) override { return TheLocationManager->DumpWeathers(message); }
		void CloudLooks(MenuCloudLooks& out) override {
			VolumetricCloudsEffect* c = TheShaderManager->Effects.VolumetricClouds;
			if (!c) return;
			VolumetricCloudsEffect::LooksStatus s; c->GetLooksStatus(s);
			out.loaded = s.loaded; out.enabled = s.enabled; out.a = s.a; out.b = s.b; out.forced = s.forced; out.t = s.t; out.names = s.names;
		}
		void CloudLooksNext() override { if (TheShaderManager->Effects.VolumetricClouds) TheShaderManager->Effects.VolumetricClouds->RequestNextLook(); }
		void CloudPresets(MenuCloudPresetInfo& out) override {
			HorizonCloudsEffect* c = TheShaderManager->Effects.HorizonClouds;
			if (!c) return;
			out.names = HorizonCloudsEffect::PresetNames();
			out.active = c->ActivePreset();
			out.folder = HorizonCloudsEffect::PresetFolder();
			out.source = "settings";
			const Locations::Resolution& r = TheLocationManager->GetStatus().Features[Locations::FeatureNVR];
			if (r.valid) for (const Locations::ResolvedValue& v : r.values)
				if (!_stricmp(v.key.c_str(), "CloudPreset") && !_stricmp(v.section.c_str(), "Shaders.HorizonClouds.Main") && !v.value.empty()) {
					const bool weather = !_strnicmp(v.source.c_str(), "Weather_", 8);
					out.source = std::string(weather ? "weather preset " : !_stricmp(v.source.c_str(), r.defaultPreset.c_str()) ? "default preset " : "location preset ") + v.source;
				}
			HorizonCloudsEffect::PresetFile file;
			if (!out.active.empty() && HorizonCloudsEffect::LoadPresetFile(out.active, file)) for (const auto& row : file.rows) out.rows.push_back({ row.section, row.key, row.value });
			for (const std::string& id : HorizonCloudsEffect::LookKeys()) {
				const size_t bar = id.find('|');
				const std::string section = id.substr(0, bar), key = id.substr(bar + 1);
				char text[64];
				if (key == "AltoTexture") snprintf(text, sizeof(text), "%s", c->EffectiveText(section.c_str(), key.c_str()).c_str());
				else snprintf(text, sizeof(text), "%g", c->Effective(section.c_str(), key.c_str()));
				out.look.push_back({ section, key, text });
			}
		}
		bool SaveCloudPreset(const std::string& name, const std::vector<MenuCloudPresetRow>& rows, std::string& message) override {
			std::vector<HorizonCloudsEffect::PresetRow> out;
			for (const auto& r : rows) out.push_back({ r.section, r.key, r.value });
			if (!HorizonCloudsEffect::SavePresetFile(name, out, message)) return false;
			if (TheShaderManager->Effects.HorizonClouds) { TheShaderManager->Effects.HorizonClouds->ReloadPreset(); TheSettingManager->SettingsChanged = true; }
			return true;
		}
		bool CloudPresetValue(const char* section, const char* key, std::string& value, std::string& preset) override {
			HorizonCloudsEffect* c = TheShaderManager->Effects.HorizonClouds;
			if (!c || !c->LiveValue(section, key, value)) return false;
			if (value.size() >= 2 && value.front() == '"' && value.back() == '"') value = value.substr(1, value.size() - 2);
			preset = c->ActivePreset();
			return true;
		}
		bool SetCloudPresetValue(const char* section, const char* key, const char* value) override {
			HorizonCloudsEffect* c = TheShaderManager->Effects.HorizonClouds;
			return c && c->SetPresetValue(section, key, value);
		}
		bool CloudLookValue(const char* section, const char* key, std::string& value, std::string& look) override {
			HorizonCloudsEffect* c = TheShaderManager->Effects.HorizonClouds;
			const char* v = c ? HorizonCloudsEffect::LookValue(c->ActiveLook(), section, key) : nullptr;
			if (!v) return false;
			value = v;
			look = HorizonCloudsEffect::LookName(c->ActiveLook());
			return true;
		}
		std::string CloudLookName(int look) override { return HorizonCloudsEffect::LookName(look); }
		std::string CloudLookText(int look) override { return HorizonCloudsEffect::LookText(look); }
		void CloudsInfo(MenuCloudsInfo& out) override {
			HorizonCloudsEffect* c = TheShaderManager->Effects.HorizonClouds;
			if (!c) return;
			out.available = true;
			out.weather = c->Current.weather; out.map = c->Current.map; out.cls = c->Current.cls; out.poolSize = c->Current.poolSize; out.variant = c->Current.variant;
			out.clearing = c->Current.clearing; out.forcedClass = c->Current.forcedClass; out.forcedVariant = c->Current.forcedMap;
			out.hold = c->HoldStatus();
			out.on = c->Enabled;
			out.maps = HorizonCloudsEffect::MapFiles();
			out.altoMaps = HorizonCloudsEffect::MapFiles("High");
			for (int i = 0; i < 5; i++) out.pool[i] = c->Classes[i].maps;
		}
		bool SkyColorsActive() override { return SkyColors::Active(); }
		bool SkyColorsCopyWeather(std::string& message) override { return SkyColors::CopyFromWeather(message); }
		bool SkyColorsCopyCurrent(int time, std::string& message) override { return SkyColors::CopyCurrent(time, message); }
		void SetForceLook(const std::string& name) override {
			if (name.size() >= 160) return;
			TheSettingManager->Config.MenuWritten.insert("Shaders.VolumetricClouds.Main|ForceLook");
			std::string c = name.empty() ? std::string("\"\"") : name;
			TheSettingManager->SetSettingS("Shaders.VolumetricClouds.Main", "ForceLook", &c[0]);
			if (TheShaderManager->Effects.VolumetricClouds) TheShaderManager->Effects.VolumetricClouds->Settings.ForceLook = name;
		}
		std::string WeatherLookPool(const std::string& weatherEditorId, std::vector<std::string>& pool) override {
			VolumetricCloudsEffect* c = TheShaderManager->Effects.VolumetricClouds;
			TESWeather* weather = (TESWeather*)DataHandler->GetFormByName(weatherEditorId.c_str(), TESForm::FormType::kFormType_Weather);
			std::string source;
			if (c && weather) c->PoolFor(weather, pool, source);
			return source;
		}

		void StyleRgb(const char* key, unsigned char out[3]) override {
			const auto& m = TheSettingManager->SettingsMain.Menu;
			const UInt8* c = m.AccentColor;
			if (!strcmp(key, "BackgroundColor")) c = m.BackgroundColor;
			else if (!strcmp(key, "PanelColor")) c = m.PanelColor;
			else if (!strcmp(key, "FrameColor")) c = m.FrameColor;
			else if (!strcmp(key, "TextColor")) c = m.TextColor;
			else if (!strcmp(key, "CursorColor")) c = m.CursorColor;
			memcpy(out, c, 3);
		}
		bool CursorMatchesAccent() override { return TheSettingManager->SettingsMain.Menu.CursorMatchesAccent; }

		void CloseMenu() override { TheGameMenuManager->Enabled = false; }
		void OpenLocationsWindow() override { TheGameMenuManager->ActiveWindow = GameMenuManager::Window::Locations; }
		std::string KeyName(int scancode) override { return TheGameMenuManager->GetKeyName(scancode); }
		void BeginKeyCapture() override { MenuInput::BeginKeyCapture(); }
		void CancelKeyCapture() override { MenuInput::CancelKeyCapture(); }
		bool KeyCaptureActive() override { return MenuInput::KeyCaptureActive(); }
		int PollCapturedKey() override { return MenuInput::PollCapturedKey(); }
		std::string LocationsKeyName() override { return TheGameMenuManager->GetKeyName(TheSettingManager->SettingsMain.Menu.KeyLocations); }
		float SettingF(const char* section, const char* key) override { return TheSettingManager->GetSettingF(section, key); }
		int SettingType(const char* section, const char* key) override { return TheSettingManager->GetSettingType(section, key); }

		bool PresetEditor() override { return TheSettingManager->SettingsMain.Locations.PresetEditor; }
		const LocationStatus& LocStatus() override { return TheLocationManager->GetStatus(); }
		const Locations::LocationConfig& LocConfig() override { return TheLocationManager->GetConfig(); }
		void LocReload() override { TheLocationManager->Reload(); }
		void LocPreviewPreset(const std::string& path, const std::string& text) override { TheLocationManager->PreviewPreset(path, text); }
		void LocEndPreview(const std::string& path) override { TheLocationManager->EndPreview(path); }
		bool LocCommitPreview(const std::string& path, const std::string& text) override { return TheLocationManager->CommitPreview(path, text); }
		bool LocPresetActive(const std::string& path) override { return TheLocationManager->PresetActive(path); }

		const MenuInstalled* FindInstalled(const std::string& editorId) override {
			const LocationManager::InstalledInfo* i = TheLocationManager->FindInstalled(editorId);
			if (!i) return nullptr;
			MenuInstalled& m = Installed[Low(editorId)];
			m.worldspace = i->Worldspace;
			m.plugin = i->Plugin;
			return &m;
		}
		bool CanGoTo() override { return LocationManager::CanGoTo(); }
		bool RequestGoTo(const std::string& editorId) override { return TheLocationManager->RequestGoTo(editorId); }
		std::string GoStatus() override { return TheLocationManager->GoStatus(); }
		const char* FeatureName(int feature) override { return TheLocationManager->FeatureName(feature); }

	private:
		std::map<std::string, MenuInstalled> Installed;
	};
}

IMenuData& Data() {
	static GameData data;
	return data;
}
