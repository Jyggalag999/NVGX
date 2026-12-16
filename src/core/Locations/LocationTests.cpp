#ifdef NVR_DEV
// DEV ONLY - remove before publishing (see _PLAN/TEST_RUNNER.md).
// Test runner commands for Locations, weather presets, time slots and the LUT effect.
#include "LocationApply.h"
#include "../TestRunner.h"
#include "../Occlusion/Occlusion.h"
#include "../GameMenuManager.h"
#include "../Menu/MenuUI.h"
#include "../Menu/PresetsPage.h"
#include "../Menu/MenuBackend.h"
#include "../OurFeatures.h"
#include "../SkyColors.h"
#include "../WeatherClass.h"
#include "../CommandManager.h"
#include "../Menu/MenuWidgets.h"
#include <fstream>

using namespace Locations;

namespace {
	typedef std::vector<std::string> Args;

	std::string Join(const std::vector<std::string>& v) {
		std::string s;
		for (auto& x : v) s += (s.empty() ? "" : " > ") + x;
		return s.empty() ? "-" : s;
	}

	const char* WeatherTypeName(UInt8 t) {
		switch (t) {
		case TESWeather::WeatherType::kType_Pleasant: return "pleasant";
		case TESWeather::WeatherType::kType_Cloudy: return "cloudy";
		case TESWeather::WeatherType::kType_Rainy: return "rainy";
		case TESWeather::WeatherType::kType_Snow: return "snow";
		}
		return "none";
	}

	std::string CurrentWeather() { return TheLocationManager ? TheLocationManager->GetStatus().Weather : std::string(); }

	// Paths for writefile / deletefile: only under the Cartographer config and KEYWORDS folders.
	bool SafePath(const std::string& asPath) {
		std::string l = asPath;
		for (char& c : l) { c = (char)tolower((unsigned char)c); if (c == '/') c = '\\'; }
		if (l.find("..") != std::string::npos || l.find(':') != std::string::npos) return false;
		return l.rfind("config\\cartographer\\", 0) == 0 || l.rfind("keywords\\", 0) == 0;
	}
}

void RegisterLocationTests() {
	// occlusion on|off: built-in occlusion hiding, like its hotkey
	TestRunner::Register("occlusion", [](const Args& a, std::string& m) {
		if (a.empty()) { m = "usage: occlusion on|off"; return false; }
		Occlusion::SetCulling(_stricmp(a[0].c_str(), "off") != 0);
		m = "occlusion " + a[0];
		return true;
	});
	// lookseq: logs the next 30 cloud-look picks per pool + usage counts ([LookSeq])
	// editbench <section> <key> [value]: what one tick of a menu slider costs, full reload against the live path (20 each),
	// then leaves [value] set through the live path.
	TestRunner::Register("editbench", [](const Args& a, std::string& m) {
		SettingManager::Configuration::ConfigNode n;
		if (a.size() < 2 || !TheSettingManager->Config.FillNode(&n, a[0].c_str(), a[1].c_str())) { m = "editbench <section> <key> [value]"; return false; }
		auto effectsReread = [] {
			TheGameMenuManager->UpdateSettings();
			for (const auto& [name, effect] : TheShaderManager->EffectsNames) (*effect)->UpdateSettings();
			for (const auto& [name, shader] : TheShaderManager->ShaderNames) (*shader)->UpdateSettings();
			SkyColors::UpdateSettings();
		};
		LARGE_INTEGER f, t0, t1;
		QueryPerformanceFrequency(&f);
		double ms[2] = { 0.0, 0.0 };
		bool live = true;
		for (int mode = 0; mode < 2; mode++) {
			TheSettingManager->LoadSettings(); effectsReread();	// both start with the cache warm
			for (int i = 0; i < 20; i++) {
				QueryPerformanceCounter(&t0);
				if (mode == 0) { TheSettingManager->SetSetting(&n); TheSettingManager->LoadSettings(); }
				else live = TheSettingManager->SetSettingLive(&n);
				effectsReread();
				QueryPerformanceCounter(&t1);
				ms[mode] += 1000.0 * (t1.QuadPart - t0.QuadPart) / f.QuadPart / 20.0;
			}
		}
		if (a.size() > 2) { strncpy(n.Value, a[2].c_str(), sizeof(n.Value) - 1); n.Value[sizeof(n.Value) - 1] = 0; TheSettingManager->SetSettingLive(&n); }
		char line[200];
		snprintf(line, sizeof(line), "%s %s: one edit %.2f ms with the full reload, %.2f ms live (live path used: %d)", a[0].c_str(), a[1].c_str(), ms[0], ms[1], live ? 1 : 0);
		Logger::Log("[Test] editbench %s", line);
		m = line;
		return true;
	});

	TestRunner::Register("lookseq", [](const Args&, std::string& m) {
		if (!TheShaderManager->Effects.VolumetricClouds) { m = "no clouds effect"; return false; }
		m = TheShaderManager->Effects.VolumetricClouds->LookSequenceReport();
		return true;
	});
	// forceweather <editorID>
	TestRunner::Register("forceweather", [](const Args& a, std::string& m) {
		if (a.empty()) { m = "usage: forceweather <editorID> [pleasant|cloudy|rainy|snow]"; return false; }
		TESWeather* w = (TESWeather*)DataHandler->GetFormByName(a[0].c_str(), TESForm::FormType::kFormType_Weather);
		if (!w || !Tes || !Tes->sky) { m = "no weather " + a[0]; return false; }
		Tes->sky->ForceWeather(w);
		const char* got = WeatherTypeName(w->GetWeatherType());
		char buf[256];
		sprintf_s(buf, "%s form %08X '%s' type %s", a[0].c_str(), ((TESForm*)w)->refID, ((TESForm*)w)->GetEditorName() ? ((TESForm*)w)->GetEditorName() : "", got);
		m = buf;
		if (a.size() > 1 && _stricmp(a[1].c_str(), got) != 0) {
			m += std::string(" WARNING: expected type ") + a[1] + ", so the game will not treat it as that (isRainy/isSnow follow the type)";
			Logger::Log("[Test] WARNING: forceweather %s", m.c_str());
		}
		return true;
	});
	// listweathers <pleasant|cloudy|rainy|snow|all>: every weather of that type with its form ID (log)
	TestRunner::Register("listweathers", [](const Args& a, std::string& m) {
		if (!DataHandler) { m = "no data"; return false; }
		const std::string want = a.empty() ? "all" : a[0];
		unsigned n = 0;
		for (TList<TESWeather>::Iterator Itr = DataHandler->weathers.Begin(); !Itr.End() && Itr.Get(); ++Itr) {
			TESWeather* w = Itr.Get();
			const char* t = WeatherTypeName(w->GetWeatherType());
			if (_stricmp(want.c_str(), "all") != 0 && _stricmp(want.c_str(), t) != 0) continue;
			const char* id = ((TESForm*)w)->GetEditorName();
			Logger::Log("[Test] weather %08X %s type %s", ((TESForm*)w)->refID, id && *id ? id : "(no editor id)", t);
			n++;
		}
		char buf[64];
		sprintf_s(buf, "%u weathers of type %s", n, want.c_str());
		m = buf;
		return true;
	});
	// snowdetect: every loaded weather with its type, precipitation model and the snow / rain verdict (stock rule and snow detection).
	// One [Test] line per weather that snows by either rule or has a model; summary in the message.
	TestRunner::Register("snowdetect", [](const Args&, std::string& m) {
		if (!DataHandler) { m = "no data"; return false; }
		unsigned all = 0, byType = 0, byModel = 0, snowRainy = 0, withModel = 0;
		for (TList<TESWeather>::Iterator Itr = DataHandler->weathers.Begin(); !Itr.End() && Itr.Get(); ++Itr) {
			TESWeather* w = Itr.Get();
			all++;
			char model[260];
			const bool hasModel = WeatherClass::PrecipitationModel(w, model, sizeof(model));
			const int snow = WeatherClass::SnowReason(w);
			const bool rainyType = w->GetWeatherType() == TESWeather::WeatherType::kType_Rainy;
			if (hasModel) withModel++;
			if (snow == 1) byType++;
			if (snow == 2) byModel++;
			if (snow && rainyType) snowRainy++;
			if (!snow && !hasModel) continue;
			const char* id = ((TESForm*)w)->GetEditorName();
			Logger::Log("[Test] snowdetect %08X %-32s type %-8s model '%s' -> stock: %s, detection: %s (%s)%s", ((TESForm*)w)->refID, id && *id ? id : "(no editor id)",
				WeatherTypeName(w->GetWeatherType()), model, snow == 1 ? "snow" : (rainyType ? "rainy" : "-"), snow ? "snow" : (rainyType ? "rainy" : "-"),
				snow ? WeatherClass::SnowReasonName(snow) : WeatherClass::RainReasonName(WeatherClass::RainReason(w)), snow && rainyType ? " [snow model wins over Rainy]" : "");
		}
		char buf[256];
		sprintf_s(buf, "%u weathers, %u with a precipitation model: %u snow by type, %u more by snow model (%u of them typed Rainy); detection is %s",
			all, withModel, byType, byModel, snowRainy, WeatherClass::DetectionOn() ? "on" : "off");
		m = buf;
		return true;
	});
	// forcesnow 1|0: hold a snow weather (the menu's Force snow button) or release to the climate
	TestRunner::Register("forcesnow", [](const Args& a, std::string& m) {
		const bool on = a.empty() || a[0] != "0";
		return CommandManager::ForceSnow(on, m);
	});
	// locslots: location slot presets (<preset>_<slot>) in the resolver, on a synthetic config (no game state needed)
	TestRunner::Register("locslots", [](const Args&, std::string& m) {
		int bad = 0, n = 0;
		auto check = [&](bool ok, const char* what) { n++; if (!ok) bad++; Logger::Log("[Test] locslots %s: %s", ok ? "ok  " : "FAIL", what); };
		auto build = [](bool withSlotFiles) {
			LocationConfig cfg;
			FeatureConfig& fc = cfg.Features[FeatureNVR];
			fc.SwitchOn = true;
			fc.HasIni = true;
			fc.Ini.Parse("[Main]\nExterior=Exterior\nInterior=Interior\n[Overrides]\nWastelandNV=MojaveExt\nCasino1=Casino\n");
			auto add = [&](const char* name, const char* text) { Preset p; p.name = name; p.ini.Parse(text); fc.Presets[Lower(name)] = p; };
			add("Exterior", "[Shaders.Sky.Main]\nTintDayB=1\n");
			add("Interior", "[Shaders.Bloom.Main]\nStrength=1\n");
			add("MojaveExt", "[Shaders.Sky.Main]\nTintDayB=1.1\n");
			add("Casino", "[Shaders.Bloom.Main]\nStrength=1.5\n");
			add("Weather_Clear", "[Shaders.Sky.Main]\nTintDayB=1.5\n");
			if (withSlotFiles) {
				add("MojaveExt_Dawn", "[Shaders.Sky.Main]\nTintDayB=1.3\n");
				add("Weather_Clear_Dawn", "[Shaders.Sky.Main]\nTintDayB=1.7\n");
				add("Interior_Night", "[Shaders.Bloom.Main]\nStrength=2\n");
				add("Casino_Dusk", "[Shaders.Bloom.Main]\nStrength=3\n");
			}
			return cfg;
		};
		auto value = [](const Resolution& r, const char* key) -> std::string {
			for (auto& v : r.values) if (v.key == key) return v.value + "@" + v.source;
			return "";
		};
		const LocationConfig with = build(true), without = build(false);
		const std::vector<std::string> wx = { "Weather_Clear", "Weather_Clear_Dawn" };
		// stack order: the location slot sits right above its preset, under the weather layer; a weather slot file still wins
		Resolution r = Resolve(with, FeatureNVR, "WastelandNV", false, wx, "Dawn");
		check(r.valid && Join(r.stack) == "Exterior > MojaveExt > MojaveExt_Dawn > Weather_Clear > Weather_Clear_Dawn", ("order: " + Join(r.stack)).c_str());
		check(value(r, "TintDayB") == "1.7@Weather_Clear_Dawn", ("weather slot wins: " + value(r, "TintDayB")).c_str());
		r = Resolve(with, FeatureNVR, "WastelandNV", false, std::vector<std::string>(), "Dawn");
		check(value(r, "TintDayB") == "1.3@MojaveExt_Dawn", ("location slot only: " + value(r, "TintDayB")).c_str());
		r = Resolve(with, FeatureNVR, "WastelandNV", false, std::vector<std::string>(), "Day");
		check(value(r, "TintDayB") == "1.1@MojaveExt" && r.locationSlotPresets.empty(), "a slot with no file changes nothing");
		// interiors: the default Interior preset and the cell's preset have their own slot files
		r = Resolve(with, FeatureNVR, "Casino1", true, std::vector<std::string>(), "Night");
		check(Join(r.stack) == "Interior > Interior_Night > Casino" && value(r, "Strength") == "1.5@Casino", ("interior night: " + Join(r.stack)).c_str());
		r = Resolve(with, FeatureNVR, "Casino1", true, std::vector<std::string>(), "Dusk");
		check(Join(r.stack) == "Interior > Casino > Casino_Dusk" && value(r, "Strength") == "3@Casino_Dusk", ("interior dusk: " + Join(r.stack)).c_str());
		// helpers the slot track relies on
		check(HasLocationSlotPresets(with, FeatureNVR, "WastelandNV", false) && HasLocationSlotPresets(with, FeatureNVR, "Casino1", true), "slot files found (exterior, interior)");
		check(!HasLocationSlotPresets(without, FeatureNVR, "WastelandNV", false) && !HasLocationSlotPresets(without, FeatureNVR, "Casino1", true), "no slot files: nothing to slot");
		check(LocationTopPreset(with, FeatureNVR, "WastelandNV", false) == "MojaveExt" && LocationTopPreset(with, FeatureNVR, "Casino1", true) == "Casino", "top preset");
		// no slot files: every slot resolves exactly like the plain stack (same as TimeSlots off)
		bool same = true;
		for (const char* slot : { "Dawn", "Day", "Midday", "Dusk", "Night", "LateNight" }) {
			Resolution a = Resolve(without, FeatureNVR, "WastelandNV", false, wx, slot), p = Resolve(without, FeatureNVR, "WastelandNV", false, wx);
			if (Join(a.stack) != Join(p.stack) || a.values.size() != p.values.size()) { same = false; continue; }
			for (size_t i = 0; i < a.values.size(); i++) if (a.values[i].key != p.values[i].key || a.values[i].value != p.values[i].value || a.values[i].source != p.values[i].source) same = false;
		}
		check(same, "no slot files: slot resolutions equal the plain one");
		char buf[64];
		snprintf(buf, sizeof(buf), "locslots: %d checks, %d failed", n, bad);
		m = buf;
		return bad == 0;
	});
	// savepreset <weather|current> [slot|-] [ws]
	TestRunner::Register("savepreset", [](const Args& a, std::string& m) {
		std::string weather = a.empty() || a[0] == "current" ? CurrentWeather() : a[0];
		std::string slot = a.size() > 1 && a[1] != "-" ? a[1] : std::string();
		bool ws = a.size() > 2 && a[2] == "ws";
		return TheLocationManager->SaveWeatherPreset(weather, slot, ws, m);
	});
	TestRunner::Register("dumpweathers", [](const Args&, std::string& m) { return TheLocationManager->DumpWeathers(m); });
	// slot <Dawn|Day|...|plain|none>: the slot preview (stays on while the runner runs, no menu needed)
	TestRunner::Register("slot", [](const Args& a, std::string& m) {
		std::string s = a.empty() || a[0] == "none" ? std::string() : (a[0] == "plain" ? std::string("Plain") : a[0]);
		TheLocationManager->SetSlotPreview(s);
		m = s.empty() ? "preview off" : s;
		return true;
	});
	// testhour <hour|off>: the hour time slots use, without touching the game clock (setting GameHour made the
	// game re-run every NPC schedule at once and crashed in its task queue during the first test run)
	TestRunner::Register("testhour", [](const Args& a, std::string& m) {
		float h = a.empty() || a[0] == "off" ? -1.0f : (float)atof(a[0].c_str());
		TheLocationManager->SetTestHour(h);
		m = h < 0.0f ? "off (game hour)" : a[0];
		return true;
	});
	// baseline: "the menu opened now" (values changed after this count as user edits for savepreset)
	TestRunner::Register("baseline", [](const Args&, std::string& m) { TheLocationManager->BeginEdit(); m = "taken"; return true; });
	TestRunner::Register("lutsave", [](const Args&, std::string& m) { return TheLocationManager->SaveLutToWeatherPreset(m); });
	TestRunner::Register("bake", [](const Args& a, std::string& m) {
		if (!TheShaderManager->Effects.Lut) { m = "no Lut effect"; return false; }
		return TheShaderManager->Effects.Lut->Bake(a.empty() ? std::string() : a[0], m);
	});
	TestRunner::Register("lutreset", [](const Args&, std::string& m) {
		if (TheShaderManager->Effects.Lut) TheShaderManager->Effects.Lut->ResetGrade();
		m = "grade neutral";
		return true;
	});
	// status: what Locations resolved, for the report
	TestRunner::Register("status", [](const Args&, std::string& m) {
		const LocationStatus& s = TheLocationManager->GetStatus();
		char buf[256];
		snprintf(buf, sizeof(buf), "target %s%s, weather %s (%s), blending %d %.0f%%, slots %s->%s %.0f%%%s",
			s.Target.c_str(), s.Interior ? " (interior)" : "", s.Weather.empty() ? "-" : s.Weather.c_str(), s.WeatherPlugin.c_str(),
			s.WeatherBlending ? 1 : 0, s.WeatherBlendT * 100.0f, s.TimeSlotsOn ? s.SlotA.c_str() : "-", s.TimeSlotsOn ? s.SlotB.c_str() : "-",
			s.TimeT * 100.0f, s.Preview.empty() ? "" : " (preview)");
		m = std::string(buf) + ", NVR stack " + Join(s.Features[FeatureNVR].stack) + ", weather presets " + Join(s.WeatherPresets) +
			", slot presets " + Join(s.SlotPresetsA);
		return true;
	});
	// menu <page>|close: opens the settings menu on a page ("@OurFeatures", "Shaders.Bloom", ...) so a screenshot shows it
	TestRunner::Register("menu", [](const Args& a, std::string& m) {
		if (a.empty()) { m = "usage: menu <page>|close"; return false; }
		if (a[0] == "close") { TheGameMenuManager->Enabled = false; m = "menu closed"; return true; }
		TheGameMenuManager->ActiveWindow = GameMenuManager::Window::Settings;
		TheGameMenuManager->Enabled = true;
		MenuUI::SelectPage(a[0].c_str());
		m = "menu open on " + a[0];
		return true;
	});
	// features: logs OurFeatures::Active() of every registry row (1 = the feature is active now)
	TestRunner::Register("features", [](const Args&, std::string& m) {
		int n;
		const OurFeatures::Feature* t = OurFeatures::Table(n);
		m = std::string("OriginalBehaviour=") + (TheSettingManager->Original() ? "1" : "0") + ", one [Test] feature line per row";
		for (int i = 0; i < n; i++) {
			char value[512];
			const bool has = TheSettingManager->Config.GetValue(t[i].keys[0].section, t[i].keys[0].key, value);
			Logger::Log("[Test] feature %s = %d%s", t[i].name, has ? (OurFeatures::Active(t[i].id) ? 1 : 0) : -1, has ? "" : " (key not on this branch)");
		}
		return true;
	});
	// effect <Name> on|off: like the menu's toggle (loads the effect when needed)
	TestRunner::Register("effect", [](const Args& a, std::string& m) {
		if (a.size() < 2) { m = "usage: effect <Name> on|off"; return false; }
		EffectRecord* e = TheShaderManager->GetEffectByName(a[0].c_str());
		if (!e) { m = "no effect " + a[0]; return false; }
		const bool want = a[1] == "on" || a[1] == "1" || a[1] == "true";
		if (e->Enabled != want) TheShaderManager->SwitchShaderStatus(a[0].c_str());
		m = a[0] + (e->Enabled ? " on" : " off");
		return e->Enabled == want;
	});
	// shader <Name> on|off: like the menu's toggle for a shader collection (PBR, Terrain, ...)
	TestRunner::Register("shader", [](const Args& a, std::string& m) {
		if (a.size() < 2) { m = "usage: shader <Name> on|off"; return false; }
		ShaderCollection* s = TheShaderManager->GetShaderCollectionByName(a[0].c_str());
		if (!s) { m = "no shader collection " + a[0]; return false; }
		const bool want = a[1] == "on" || a[1] == "1" || a[1] == "true";
		if (s->Enabled != want) TheShaderManager->SwitchShaderStatus(a[0].c_str());
		m = a[0] + (s->Enabled ? " on" : " off");
		return s->Enabled == want;
	});
	// menustate <Name>: the menu's switch state (GetMenuShaderEnabled, what the menu draws), the live effect/shader record, HasUserKey, one [Test] line
	TestRunner::Register("menustate", [](const Args& a, std::string& m) {
		if (a.empty()) { m = "usage: menustate <Name>"; return false; }
		EffectRecord* e = TheShaderManager->GetEffectByName(a[0].c_str());
		ShaderCollection* s = e ? nullptr : TheShaderManager->GetShaderCollectionByName(a[0].c_str());
		if (!e && !s) { m = "no effect or shader " + a[0]; return false; }
		const std::string st = "Shaders." + a[0] + ".Status";
		const bool menu = TheSettingManager->GetMenuShaderEnabled(a[0].c_str());
		const bool rec = e ? e->Enabled : s->Enabled;
		char buf[200];
		snprintf(buf, sizeof(buf), "%s menu=%d record=%d userkey=%d %s", a[0].c_str(), menu, rec, TheSettingManager->HasUserKey(st.c_str(), "Enabled") ? 1 : 0, menu == rec ? "OK" : "MISMATCH");
		m = buf;
		return menu == rec;
	});
	// menuaudit [Name...]: for every effect/shader on the menu (or the named ones): toggle twice like the menu switch and compare the menu state with the record each time
	TestRunner::Register("menuaudit", [](const Args& a, std::string& m) {
		StringList names;
		if (a.empty()) TheSettingManager->FillMenuSections(&names, "Shaders");
		else for (auto& n : a) names.push_back(n);
		int bad = 0, n = 0;
		for (const std::string& name : names) {
			EffectRecord* e = TheShaderManager->GetEffectByName(name.c_str());
			ShaderCollection* s = e ? nullptr : TheShaderManager->GetShaderCollectionByName(name.c_str());
			if (!e && !s) { Logger::Log("[Test] audit %s: not an effect or shader collection (skipped)", name.c_str()); continue; }
			n++;
			bool ok = true; char line[400]; int len = 0;
			for (int step = 0; step < 3; step++) {
				if (step) TheShaderManager->SwitchShaderStatus(name.c_str());
				const bool menu = TheSettingManager->GetMenuShaderEnabled(name.c_str());
				const bool rec = e ? e->Enabled : s->Enabled;
				len += snprintf(line + len, sizeof(line) - len, "%s menu=%d rec=%d%s", step ? " ->" : "", menu, rec, menu == rec ? "" : " MISMATCH");
				if (menu != rec) ok = false;
			}
			len += snprintf(line + len, sizeof(line) - len, " userkey=%d", TheSettingManager->HasUserKey(("Shaders." + name + ".Status").c_str(), "Enabled") ? 1 : 0);
			Logger::Log("[Test] audit %s %s: %s", e ? "effect" : "shader", name.c_str(), line);
			if (!ok) bad++;
		}
		char buf[80]; snprintf(buf, sizeof(buf), "%d checked, %d mismatches", n, bad);
		m = buf;
		return bad == 0;
	});
	// menuroundtrip pages|features|sun|style|lut: writes through the menu's own Commit path, reads back after reopening the page and after a reload, restores
	TestRunner::Register("menuroundtrip", [](const Args& a, std::string& m) {
		std::vector<std::string> lines;
		const bool ok = MenuUI::DevRoundTrip(a.empty() ? "" : a[0], lines);
		for (const std::string& l : lines) Logger::Log("[Test] roundtrip %s", l.c_str());
		m = ok ? "round trip OK" : "round trip FAILED";
		return ok;
	});
	// menuset <Section> <Key> <value>: a value written the way the menu's sliders write it (applied next frame)
	TestRunner::Register("menuset", [](const Args& a, std::string& m) {
		if (a.size() < 3) { m = "usage: menuset <Section> <Key> <value>"; return false; }
		const bool ok = MenuUI::DevSet(a[0], a[1], a[2]);
		m = a[0] + " " + a[1] + (ok ? " = " + a[2] : std::string(": unknown setting"));
		return ok;
	});
	// seethrough on|off: the menu's see-through edit mode (same as KeySeeThrough while the menu is open)
	TestRunner::Register("seethrough", [](const Args& a, std::string& m) {
		const bool want = !a.empty() && _stricmp(a[0].c_str(), "off") != 0;
		if (MenuBackend::SeeThrough() != want) MenuBackend::ToggleSeeThrough();
		m = std::string("see-through ") + (MenuBackend::SeeThrough() ? "on" : "off");
		return true;
	});
	// presetedit format|run|check|show|showempty|cleanup: the preset editor's NVR settings picker and typed values (PresetsPage.cpp)
	TestRunner::Register("presetedit", [](const Args& a, std::string& m) {
		const std::string mode = a.empty() ? "" : a[0];
		if (mode == "show" || mode == "showempty") TheGameMenuManager->Enabled = true;
		std::vector<std::string> lines;
		const bool ok = PresetsPage::DevTest(mode, lines);
		for (const std::string& l : lines) Logger::Log("[Test] presetedit %s", l.c_str());
		m = "presetedit " + mode + (ok ? " OK" : " FAILED");
		return ok;
	});
	// setplayerz <Section> <Key> [offset]: set a float setting to the player's height + offset (e.g. the fog base height)
	TestRunner::Register("setplayerz", [](const Args& a, std::string& m) {
		if (a.size() < 2 || !Player) { m = "usage: setplayerz <Section> <Key> [offset]"; return false; }
		float z = Player->pos.z + (a.size() > 2 ? (float)atof(a[2].c_str()) : 0.0f);
		TheSettingManager->SetSettingF(a[0].c_str(), a[1].c_str(), z);
		char buf[64];
		snprintf(buf, sizeof(buf), " = %g (player z %g)", z, Player->pos.z);
		m = a[0] + " " + a[1] + buf;
		return true;
	});
	// skycolors [label]: log Sky's colours as the frame uses them (0-255), mode, weathers, time, flash (Shaders.SkyColors tests)
	TestRunner::Register("skycolors", [](const Args& a, std::string& m) {
		Sky* sky = Tes ? Tes->sky : nullptr;
		if (!sky) { m = "no sky"; return false; }
		char buf[1400];
		int n = snprintf(buf, sizeof(buf), "%s mode=%u active=%d weather=%08X last=%08X pct=%.3f hour=%.3f flash=%.3f c=",
			a.empty() ? "-" : a[0].c_str(), *(UInt32*)((UInt8*)sky + 0x0F8), SkyColors::Active() ? 1 : 0,
			sky->firstWeather ? ((TESForm*)sky->firstWeather)->refID : 0, sky->secondWeather ? ((TESForm*)sky->secondWeather)->refID : 0,
			sky->weatherPercent, sky->gameHour, sky->lightningFxPerc);
		const NiColor* c = &sky->skyUpper;
		for (int i = 0; i < 10 && n < (int)sizeof(buf) - 40; i++) n += snprintf(buf + n, sizeof(buf) - n, "%s%.1f,%.1f,%.1f", i ? ";" : "", c[i].r * 255.0f, c[i].g * 255.0f, c[i].b * 255.0f);
		n += snprintf(buf + n, sizeof(buf) - n, " sunfog=%.1f,%.1f,%.1f cl=", sky->sunFog.r * 255.0f, sky->sunFog.g * 255.0f, sky->sunFog.b * 255.0f);
		const int layers = sky->clouds ? sky->clouds->numLayers : 0;
		for (int l = 0; l < layers && l < 4 && n < (int)sizeof(buf) - 40; l++) {
			const NiColor* cc = (const NiColor*)ThisCall(0x00634850, sky->clouds, l);	// Clouds::GetColor
			n += snprintf(buf + n, sizeof(buf) - n, "%s%.1f,%.1f,%.1f", l ? ";" : "", cc->r * 255.0f, cc->g * 255.0f, cc->b * 255.0f);
		}
		m = buf;
		return true;
	});
	// skycopy: Sky colours "Copy from current weather"
	TestRunner::Register("skycopy", [](const Args&, std::string& m) { return SkyColors::CopyFromWeather(m); });
	// sliderstep <lo> <hi>: the menu's float slider step for a range
	TestRunner::Register("sliderstep", [](const Args& a, std::string& m) {
		if (a.size() < 2) { m = "usage: sliderstep <lo> <hi>"; return false; }
		char buf[96];
		snprintf(buf, sizeof(buf), "%s..%s step=%g", a[0].c_str(), a[1].c_str(), MenuWidgets::FloatSliderStep((float)atof(a[0].c_str()), (float)atof(a[1].c_str())));
		m = buf;
		return true;
	});
	// value <Section> <Key>: log a setting's current value
	TestRunner::Register("value", [](const Args& a, std::string& m) {
		if (a.size() < 2) { m = "usage: value <Section> <Key>"; return false; }
		char v[512];
		TheSettingManager->GetSettingS(a[0].c_str(), a[1].c_str(), v, sizeof(v));
		int type = TheSettingManager->GetSettingType(a[0].c_str(), a[1].c_str());
		if (type != SettingManager::Configuration::NodeType::String) snprintf(v, sizeof(v), "%g", TheSettingManager->GetSettingF(a[0].c_str(), a[1].c_str()));
		m = a[0] + " " + a[1] + " = " + v;
		return true;
	});
	// menuedit <Section> <Key> <number>: a change as the menu makes it, remembered for the menu's Save
	TestRunner::Register("menuedit", [](const Args& a, std::string& m) {
		if (a.size() < 3) { m = "usage: menuedit <Section> <Key> <number>"; return false; }
		if (TheSettingManager->GetSettingType(a[0].c_str(), a[1].c_str()) < 0) { m = "no setting " + a[0] + " " + a[1]; return false; }
		TheSettingManager->SetSettingF(a[0].c_str(), a[1].c_str(), (float)atof(a[2].c_str()));
		TheLocationManager->NoteMenuEdit(a[0].c_str(), a[1].c_str());
		const std::string target = TheLocationManager->EditTarget(a[0].c_str(), a[1].c_str());
		m = a[0] + " " + a[1] + " = " + a[2] + ", saves to " + (target.empty() ? "the settings toml" : target + ".ini");
		return true;
	});
	// menusave: the menu's Save button
	TestRunner::Register("menusave", [](const Args& a, std::string& m) {
		return TheLocationManager->SaveMenuEdits(m);
	});
	// writefile <path under Data> <text, \n = new line> / deletefile <path>: test presets and KEYWORDS files
	TestRunner::Register("writefile", [](const Args& a, std::string& m) {
		if (a.size() < 2 || !SafePath(a[0])) { m = "usage: writefile Config\\Cartographer\\... or KEYWORDS\\... <text>"; return false; }
		std::string text;
		for (size_t i = 1; i < a.size(); i++) text += (i > 1 ? " " : "") + a[i];
		for (size_t p; (p = text.find("\\n")) != std::string::npos;) text.replace(p, 2, "\r\n");
		std::ofstream f("Data\\" + a[0], std::ios::binary | std::ios::trunc);
		if (!f) { m = "could not write Data\\" + a[0]; return false; }
		f << text << "\r\n";
		m = "wrote Data\\" + a[0];
		return true;
	});
	TestRunner::Register("deletefile", [](const Args& a, std::string& m) {
		if (a.empty() || !SafePath(a[0])) { m = "usage: deletefile Config\\Cartographer\\... or KEYWORDS\\..."; return false; }
		const bool ok = DeleteFileA(("Data\\" + a[0]).c_str()) != 0;
		m = (ok ? "deleted Data\\" : "not found Data\\") + a[0];
		return true;
	});
}
#endif // NVR_DEV
